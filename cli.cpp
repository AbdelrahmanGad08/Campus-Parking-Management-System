// Interactive console for manual testing (requirement 4).
// Type one command per line (or pipe a script into it). It uses the same controllers and views as the demo:
// this file only turns typed words into controller calls and holds no business rules.
// Spaces inside a name are written as '_' (for example Sara_Ali).
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "campus/controllers.h"
#include "campus/storage.h"

using namespace campus;   // allowed here: not a header (SF.7)

namespace {

std::string spaced(std::string text) {
    std::replace(text.begin(), text.end(), '_', ' ');
    return text;
}

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

bool parseMethod(const std::string& word, PaymentMethod& out) {
    const std::string w = lower(word);
    if (w == "cash") out = PaymentMethod::Cash;
    else if (w == "card") out = PaymentMethod::Card;
    else if (w == "wallet") out = PaymentMethod::OnlineWallet;
    else if (w == "fawry") out = PaymentMethod::Fawry;
    else return false;
    return true;
}

bool parseDuration(const std::string& word, PermitDuration& out) {
    const std::string w = lower(word);
    if (w == "monthly") out = PermitDuration::Monthly;
    else if (w == "semester") out = PermitDuration::Semester;
    else if (w == "annual") out = PermitDuration::Annual;
    else return false;
    return true;
}

bool parseCategory(const std::string& word, DriverCategory& out) {
    const std::string w = lower(word);
    if (w == "student") out = DriverCategory::Student;
    else if (w == "professor") out = DriverCategory::Professor;
    else if (w == "general") out = DriverCategory::General;
    else return false;
    return true;
}

class Shell {
public:
    Shell()
        : university_{std::make_shared<InMemoryUniversityDatabase>()},
          drivers_{std::make_shared<InMemoryDriverRepository>()},
          campus_{std::make_shared<CampusParking>(5)},
          admin_{std::make_shared<Administrator>(1, "Dina Admin", "admin01", "admin-pass1", "E-100", university_)},
          guard_{std::make_shared<SecurityGuard>(2, "Gamal Guard", "guard01", "guard-pass1", "E-200", campus_, drivers_)},
          entry_{std::make_shared<Gate>(1, "North entry")},
          exit_{std::make_shared<Gate>(2, "North exit")},
          fakeNow_{std::make_shared<TimePoint>(now())},
          clock_{[t = fakeNow_] { return *t; }},
          accounts_{accountView_, university_, drivers_, {admin_, guard_}},
          permits_{permitView_},
          gates_{gateView_, campus_, entry_, exit_, clock_},
          visitors_{visitorView_, campus_, entry_, exit_, clock_},
          violations_{violationView_, drivers_},
          vehicles_{vehicleView_},
          parking_{parkingView_, campus_},
          guests_{guestView_, campus_, entry_, exit_} {
        university_->addRecord("20240001", DriverCategory::Student);
        university_->addRecord("20240002", DriverCategory::Student);
        university_->addRecord("P-7788", DriverCategory::Professor);
    }

    void run() {
        std::cout << "Campus Parking console. Type 'help'. Staff: admin01/admin-pass1, guard01/guard-pass1.\n"
                     "University records: students 20240001, 20240002; professor P-7788.\n";
        std::string line;
        while (std::cout << "> " && std::getline(std::cin, line)) {
            if (line.empty() || line[0] == '#') {            // '#' lines are comments in a script
                if (!line.empty()) std::cout << line << '\n';
                continue;
            }
            if (!isatty_stdin()) std::cout << line << '\n';   // echo scripted input
            std::istringstream in{line};
            std::vector<std::string> w;
            for (std::string x; in >> x;) w.push_back(x);
            if (w.empty()) continue;
            if (w[0] == "quit" || w[0] == "exit") break;
            try {
                if (!dispatch(w)) std::cout << "  unknown or incomplete command (type 'help')\n";
            } catch (const std::exception& e) {
                std::cout << "  [error] " << e.what() << '\n';
            }
        }
        std::remove(dbPath_.c_str());
    }

private:
    static bool isatty_stdin() { return ::isatty(0) != 0; }

    std::shared_ptr<RegisteredDriver> driver(const std::string& username) {
        auto d = drivers_->findByUsername(username);
        if (!d) std::cout << "  no such driver: " << username << '\n';
        return d;
    }
    std::shared_ptr<RegisteredDriver> me() {
        auto d = std::dynamic_pointer_cast<RegisteredDriver>(current_);
        if (!d) std::cout << "  log in as a driver first\n";
        return d;
    }
    // Staff commands always act as the one Administrator / Security Guard. Whether that person is logged in
    // is checked by the model, so a command run before login must be refused there, not here.
    std::shared_ptr<Administrator> asAdmin() const { return admin_; }
    std::shared_ptr<SecurityGuard> asGuard() const { return guard_; }

    using Args = std::vector<std::string>;      // the typed words; Args[0] is the command itself
    using Handler = bool (Shell::*)(const Args&);   // false = the arguments were wrong

    // One row per command: how many words it needs (command word included) and who handles it.
    struct Command {
        std::size_t minWords;
        std::size_t maxWords;
        Handler handler;
    };
    static constexpr std::size_t anyCount = static_cast<std::size_t>(-1);

    static const std::map<std::string, Command>& commands() {
        static const std::map<std::string, Command> table{
            {"help", {1, anyCount, &Shell::cmdHelp}},
            {"wait", {2, 2, &Shell::cmdWait}},
            {"register", {6, anyCount, &Shell::cmdRegister}},
            {"login", {3, 3, &Shell::cmdLogin}},
            {"logout", {1, anyCount, &Shell::cmdLogout}},
            {"whoami", {1, anyCount, &Shell::cmdWhoami}},
            {"apply", {2, 2, &Shell::cmdApply}},
            {"review-permit", {2, 2, &Shell::cmdReviewPermit}},
            {"pay-permit", {2, 2, &Shell::cmdPayPermit}},
            {"permit-status", {2, 2, &Shell::cmdPermitStatus}},
            {"suspend", {2, 2, &Shell::cmdSuspend}},
            {"qr", {1, anyCount, &Shell::cmdQr}},
            {"scan", {2, 2, &Shell::cmdScan}},
            {"manual-entry", {2, 2, &Shell::cmdManualEntry}},
            {"second-car", {2, 2, &Shell::cmdSecondCar}},
            {"decide-car", {3, 3, &Shell::cmdDecideCar}},
            {"zone", {5, 5, &Shell::cmdZone}},
            {"free-slots", {1, anyCount, &Shell::cmdFreeSlots}},
            {"closest", {2, 2, &Shell::cmdClosest}},
            {"camera", {3, 3, &Shell::cmdCamera}},
            {"report-occupancy", {1, anyCount, &Shell::cmdReportOccupancy}},
            {"visitor-enter", {3, 3, &Shell::cmdVisitorEnter}},
            {"visitor-leave", {3, 3, &Shell::cmdVisitorLeave}},
            {"guest-issue", {4, 4, &Shell::cmdGuestIssue}},
            {"guest-send", {1, anyCount, &Shell::cmdGuestSend}},
            {"guest-enter", {3, 3, &Shell::cmdGuestEnter}},
            {"guest-exit", {3, 3, &Shell::cmdGuestExit}},
            {"violation-report", {3, anyCount, &Shell::cmdViolationReport}},
            {"violation-list", {1, anyCount, &Shell::cmdViolationList}},
            {"violation-review", {3, anyCount, &Shell::cmdViolationReview}},
            {"violation-pay", {2, 2, &Shell::cmdViolationPay}},
            {"notifications", {1, anyCount, &Shell::cmdNotifications}},
            {"audit", {1, anyCount, &Shell::cmdAudit}},
            {"save", {1, anyCount, &Shell::cmdSave}},
            {"load", {1, anyCount, &Shell::cmdLoad}},
        };
        return table;
    }

    bool dispatch(const Args& w) {
        const auto found = commands().find(w[0]);
        if (found == commands().end()) return false;
        const Command& command = found->second;
        if (w.size() < command.minWords || w.size() > command.maxWords) return false;
        return (this->*command.handler)(w);
    }

    // ---- general ----
    bool cmdHelp(const Args& /*words*/) { help(); return true; }

    bool cmdWait(const Args& w) {
        *fakeNow_ += std::chrono::minutes{std::stoi(w[1])};
        std::cout << "  " << w[1] << " minutes pass\n";
        return true;
    }

    bool cmdWhoami(const Args& /*words*/) {
        std::cout << "  " << (current_ ? current_->username() : "nobody") << '\n';
        return true;
    }

    // ---- accounts ----
    bool cmdRegister(const Args& w) {
        const bool professor = lower(w[1]) == "professor";
        FormData form{{"full_name", spaced(w[2])}, {"phone_number", "01000000000"}, {"username", w[2]}, {"password", w[3]},
                      {"university_id", w[4]}, {"license_plate", spaced(w[5])}, {"license_proof", "licence.jpg"}};
        if (professor) {
            if (w.size() < 8) return false;
            form["national_id"] = w[6];
            form["department"] = w[7];
        }
        accounts_.registerDriver(professor ? DriverCategory::Professor : DriverCategory::Student, form);
        return true;
    }

    bool cmdLogin(const Args& w) {
        if (auto user = accounts_.login(w[1], w[2])) current_ = user;
        return true;
    }

    bool cmdLogout(const Args& w) {
        logout(w.size() > 1 ? w[1] : "");
        return true;
    }

    // ---- permits ----
    bool cmdApply(const Args& w) {
        PermitDuration duration;
        if (!parseDuration(w[1], duration)) return false;
        if (auto driver = me()) {
            if (auto application = permits_.apply(*driver, duration)) lastApplication_[driver->username()] = application;
        }
        return true;
    }

    bool cmdReviewPermit(const Args& w) {
        auto admin = asAdmin();
        auto owner = driver(w[1]);
        if (!admin || !owner) return true;
        const auto application = lastApplication_.find(w[1]);
        if (application == lastApplication_.end()) std::cout << "  that driver has no application\n";
        else permits_.review(*admin, *application->second);
        return true;
    }

    bool cmdPayPermit(const Args& w) {
        PaymentMethod method;
        if (!parseMethod(w[1], method)) return false;
        const auto student = std::dynamic_pointer_cast<Student>(current_);
        if (!student) std::cout << "  log in as a student first\n";
        else if (student->permits().empty()) std::cout << "  no permit yet\n";
        else permits_.payOnline(*student, *student->permits().back(), method);
        return true;
    }

    bool cmdPermitStatus(const Args& w) {
        const auto owner = driver(w[1]);
        if (!owner) return true;
        for (const auto& permit : owner->permits()) std::cout << "  " << permit->permitId() << " " << toString(permit->status()) << '\n';
        if (owner->permits().empty()) std::cout << "  no permits\n";
        return true;
    }

    bool cmdSuspend(const Args& w) {
        auto admin = asAdmin();
        auto owner = driver(w[1]);
        if (admin && owner && !owner->permits().empty()) permits_.suspend(*admin, *owner->permits().back());
        return true;
    }

    // ---- gate ----
    bool cmdQr(const Args& w) {
        const auto driver = me();
        if (!driver) return true;
        lastQr_ = gates_.requestQR(*driver, w.size() > 1 ? std::stoi(w[1]) : 0);
        if (lastQr_) std::cout << "  QR " << lastQr_->codeId() << " sent\n";
        return true;
    }

    bool cmdScan(const Args& w) {
        auto guard = asGuard();
        auto owner = driver(w[1]);
        if (!guard || !owner) return true;
        if (!lastQr_) std::cout << "  no QR code yet\n";
        else gates_.scan(*guard, *owner, *lastQr_);
        return true;
    }

    bool cmdManualEntry(const Args& w) {
        auto guard = asGuard();
        auto owner = driver(w[1]);
        if (guard && owner) gates_.manualAccess(*guard, *owner, true);
        return true;
    }

    // ---- vehicles and parking ----
    bool cmdSecondCar(const Args& w) {
        if (auto owner = me()) vehicles_.requestSecond(*owner, spaced(w[1]), "licence-2.jpg");
        return true;
    }

    bool cmdDecideCar(const Args& w) {
        auto admin = asAdmin();
        auto owner = driver(w[1]);
        if (!admin || !owner) return true;
        for (const auto& car : owner->vehicles()) {
            if (car->registrationStatus() != VehicleStatus::Pending) continue;
            vehicles_.decide(*admin, *owner, *car, lower(w[2]) == "accept");
            return true;
        }
        std::cout << "  no pending car\n";
        return true;
    }

    bool cmdZone(const Args& w) {
        DriverCategory category;
        if (!parseCategory(w[3], category)) return false;
        if (auto admin = asAdmin()) parking_.configureZone(*admin, spaced(w[1]), std::stoi(w[2]), category, {spaced(w[4])});
        return true;
    }

    bool cmdFreeSlots(const Args& /*words*/) {
        if (auto driver = me()) parking_.freeSlots(*driver);
        return true;
    }

    bool cmdClosest(const Args& w) {
        if (auto driver = me()) parking_.closestSlot(*driver, spaced(w[1]));
        return true;
    }

    bool cmdCamera(const Args& w) {
        parking_.cameraUpdate(std::stoi(w[1]), w[2] == "1");
        return true;
    }

    bool cmdReportOccupancy(const Args& /*words*/) {
        if (auto admin = asAdmin()) parking_.sendOccupancyReport(*admin, *guard_);
        return true;
    }

    // ---- visitors and guests ----
    bool cmdVisitorEnter(const Args& w) {
        const auto guard = asGuard();
        if (!guard) return true;
        if (auto session = visitors_.admit(*guard, w[1], {}, spaced(w[2]))) {
            sessions_.push_back(session);
            std::cout << "  session #" << sessions_.size() << " opened\n";
        }
        return true;
    }

    bool cmdVisitorLeave(const Args& w) {
        PaymentMethod method;
        if (!parseMethod(w[2], method)) return false;
        const auto guard = asGuard();
        if (!guard) return true;
        const auto number = static_cast<std::size_t>(std::stoi(w[1]));
        if (number == 0 || number > sessions_.size()) std::cout << "  no such session\n";
        else visitors_.leave(*guard, *sessions_[number - 1], method);
        return true;
    }

    bool cmdGuestIssue(const Args& w) {
        const auto admin = asAdmin();
        if (!admin) return true;
        auto guest = std::make_shared<AuthorizedGuest>(spaced(w[1]), w[2], "photo.jpg");
        if (guests_.issue(*admin, *guest, spaced(w[3]), 1)) {
            guest_ = guest;
            std::cout << "  guest ready\n";
        }
        return true;
    }

    bool cmdGuestSend(const Args& /*words*/) {
        const auto admin = asAdmin();
        if (!admin) return true;
        if (guest_) guests_.sendToGuard(*admin, guest_, *guard_);
        else std::cout << "  issue a guest first\n";
        return true;
    }

    bool cmdGuestEnter(const Args& w) {
        if (auto guard = asGuard()) guests_.enter(*guard, w[1], spaced(w[2]));
        return true;
    }

    bool cmdGuestExit(const Args& w) {
        if (auto guard = asGuard()) guests_.exit(*guard, w[1], spaced(w[2]));
        return true;
    }

    // ---- violations ----
    bool cmdViolationReport(const Args& w) {
        const auto guard = asGuard();
        if (!guard) return true;
        std::string text;
        for (std::size_t i = 2; i < w.size(); ++i) text += (i > 2 ? " " : "") + w[i];
        violations_.report(*guard, spaced(w[1]), text, "cam1.mp4");
        return true;
    }

    bool cmdViolationList(const Args& /*words*/) {
        const auto pending = violations_.pending();
        std::cout << "  " << pending.size() << " pending\n";
        for (std::size_t i = 0; i < pending.size(); ++i)
            std::cout << "  [" << i + 1 << "] #" << pending[i]->violationId() << " " << pending[i]->description() << '\n';
        return true;
    }

    bool cmdViolationReview(const Args& w) {
        const auto admin = asAdmin();
        if (!admin) return true;
        const auto pending = violations_.pending();
        const auto number = static_cast<std::size_t>(std::stoi(w[1]));
        if (number == 0 || number > pending.size()) {
            std::cout << "  no such pending violation\n";
            return true;
        }
        const bool approve = lower(w[2]) == "approve";
        const long long fineEgp = w.size() > 3 ? std::stoll(w[3]) : 0;
        violations_.review(*admin, *pending[number - 1], approve, approve ? Money::fromPiasters(fineEgp * 100) : Money{});
        return true;
    }

    bool cmdViolationPay(const Args& w) {
        PaymentMethod method;
        if (!parseMethod(w[1], method)) return false;
        const auto owner = me();
        if (!owner) return true;
        for (const auto& violation : owner->viewViolations()) {
            if (violation->status() != ViolationStatus::Approved) continue;
            violations_.payFine(*owner, *violation, method);
            return true;
        }
        std::cout << "  nothing to pay\n";
        return true;
    }

    // ---- notifications, audit, data ----
    bool cmdNotifications(const Args& /*words*/) {
        const auto owner = me();
        if (!owner) return true;
        std::cout << "  " << owner->unreadCount() << " unread of " << owner->notifications().size() << '\n';
        for (const auto& note : owner->notifications()) std::cout << "  - " << note.message() << '\n';
        return true;
    }

    bool cmdAudit(const Args& /*words*/) {
        if (auto admin = asAdmin()) {
            for (const auto& entry : admin->viewAuditLog()) std::cout << "  " << entry->getDetails() << '\n';
        }
        return true;
    }

    bool cmdSave(const Args& /*words*/) {
        SqliteCampusStore store{dbPath_};
        store.save(takeSnapshot(*drivers_, campus_));
        std::cout << "  saved\n";
        return true;
    }

    bool cmdLoad(const Args& /*words*/) {
        SqliteCampusStore store{dbPath_};
        const auto snapshot = store.load({admin_, guard_});
        drivers_ = std::make_shared<InMemoryDriverRepository>();
        for (const auto& driver : snapshot.drivers) drivers_->add(driver);
        accounts_.continueIdsAfter(snapshot.highestUserId);
        std::cout << "  loaded " << snapshot.drivers.size() << " drivers (note: log in again)\n";
        current_.reset();
        return true;
    }

    void logout(const std::string& username) {
        std::shared_ptr<User> who = current_;
        if (username == admin_->username()) who = admin_;
        else if (username == guard_->username()) who = guard_;
        else if (!username.empty()) who = drivers_->findByUsername(username);
        if (!who) { std::cout << "  nobody to log out\n"; return; }
        who->logout();
        if (who == current_) current_.reset();
        std::cout << "  " << who->username() << " logged out\n";
    }

    static void help() {
        std::cout <<
            "  register student <username> <password> <university_id> <plate>\n"
            "  register professor <username> <password> <university_id> <plate> <national_id> <department>\n"
            "  login <user> <password> | logout [user] | whoami | wait <minutes>\n"
            "  apply monthly|semester|annual   (driver)    review-permit <username>   (admin)\n"
            "  pay-permit card|wallet|fawry|cash (student) permit-status <username>   suspend <username>   (admin)\n"
            "  qr [distance_m] (driver)   scan <username> (guard)   manual-entry <username> (guard)\n"
            "  second-car <plate> (driver)   decide-car <username> accept|decline (admin)\n"
            "  zone <name> <capacity> student|professor|general <building> (admin)   free-slots   closest <building>   camera <slotId> 0|1\n"
            "  visitor-enter <id> <plate> (guard)   visitor-leave <n> cash|card|... (guard)\n"
            "  guest-issue <name> <national_id> <reason> (admin)  guest-send (admin)  guest-enter|guest-exit <national_id> <plate> (guard)\n"
            "  violation-report <plate> <text...> (guard)  violation-list  violation-review <n> approve|decline [fine_egp] (admin)  violation-pay <method> (driver)\n"
            "  notifications (driver)   audit (admin)   report-occupancy (admin)   save   load   quit\n";
    }

    std::shared_ptr<InMemoryUniversityDatabase> university_;
    std::shared_ptr<InMemoryDriverRepository> drivers_;
    std::shared_ptr<CampusParking> campus_;
    std::shared_ptr<Administrator> admin_;
    std::shared_ptr<SecurityGuard> guard_;
    std::shared_ptr<Gate> entry_, exit_;
    std::shared_ptr<TimePoint> fakeNow_;
    Clock clock_;
    AccountView accountView_;
    PermitView permitView_;
    GateView gateView_;
    VisitorView visitorView_;
    ViolationView violationView_;
    VehicleView vehicleView_;
    ParkingView parkingView_;
    GuestView guestView_;
    AccountController accounts_;
    PermitController permits_;
    GateController gates_;
    VisitorController visitors_;
    ViolationController violations_;
    VehicleController vehicles_;
    ParkingController parking_;
    GuestController guests_;
    std::shared_ptr<User> current_;
    std::shared_ptr<QRCode> lastQr_;
    std::shared_ptr<AuthorizedGuest> guest_;
    std::map<std::string, std::shared_ptr<PermitApplication>> lastApplication_;
    std::vector<std::shared_ptr<ParkingSession>> sessions_;
    std::string dbPath_{"campus_cli.db"};
};

}  // namespace

int main() {
    Shell shell;
    shell.run();
    return 0;
}
