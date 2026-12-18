#include "campus/app.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>

#include "campus/security.h"

namespace campus {

namespace {

constexpr std::size_t maxSessions = 500;
constexpr std::size_t maxQrCodes = 500;
constexpr std::size_t maxPendingEntries = 500;
constexpr auto sessionIdleLimit = std::chrono::minutes{30};
constexpr std::size_t auditLimit = 200;

// A request the caller got wrong (missing field, unknown word): answered with 400, never with a crash.
class BadInput : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

std::string trimmed(std::string text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    text.erase(0, first);
    text.erase(text.find_last_not_of(" \t\r\n") + 1);
    return text;
}

// A licence plate is letters (any script), digits, spaces and dashes, 2 to 15 characters. Anything else is a typing mistake, not a plate.
std::string checkedPlate(const std::string& raw) {
    const std::string plate = Vehicle::normalizePlate(raw);
    if (plate.size() < 2 || plate.size() > 15) throw BadInput("a licence plate must have 2 to 15 characters");
    for (const unsigned char c : plate) {
        const bool allowed = c >= 0x80 || std::isalnum(c) || c == ' ' || c == '-';
        if (!allowed) throw BadInput("a licence plate may contain only letters, digits, spaces and dashes");
    }
    return plate;
}

std::string lowered(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

// The only files the server will ever send: the URL, the file name inside the web folder, and the content type.
struct StaticFile { const char* url; const char* file; const char* type; };
constexpr StaticFile kStaticFiles[] = {
    {"/", "index.html", "text/html; charset=utf-8"},
    {"/index.html", "index.html", "text/html; charset=utf-8"},
    {"/app.js", "app.js", "text/javascript; charset=utf-8"},
    {"/style.css", "style.css", "text/css; charset=utf-8"},
    {"/logo.png", "logo.png", "image/png"},
    {"/manifest.webmanifest", "manifest.webmanifest", "application/manifest+json"},   // makes the site installable (PWA)
    {"/theme.js", "theme.js", "text/javascript; charset=utf-8"},                           // sets dark or light before the page is drawn
    {"/sw.js", "sw.js", "text/javascript; charset=utf-8"},                           // the service worker: keeps the page files for offline start
    {"/icon-192.png", "icon-192.png", "image/png"},
    {"/icon-512.png", "icon-512.png", "image/png"},
};

Json vehicleJson(const Vehicle& vehicle) {
    Json out = Json::object();
    out.set("plate", vehicle.getLicensePlate()).set("status", toString(vehicle.registrationStatus()));
    return out;
}

Json permitJson(const Permit& permit) {
    Json out = Json::object();
    out.set("id", permit.permitId()).set("status", toString(permit.status())).set("issued", formatDate(permit.issueDate()))
        .set("expires", formatDate(permit.expiryDate())).set("fee", permit.fee().toString());
    out.set("paid", permit.payment() != nullptr);
    return out;
}

Json violationJson(const Violation& violation) {
    Json out = Json::object();
    out.set("id", violation.violationId()).set("plate", violation.vehicle()->getLicensePlate())
        .set("driver", violation.driver().username()).set("description", violation.description())
        .set("status", toString(violation.status())).set("fine", violation.fineAmount().toString())
        .set("date", formatDate(violation.violationDate()));
    return out;
}

}  // namespace

// ======================= construction =======================
CampusApp::CampusApp(AppOptions options)
    : options_{std::move(options)},
      university_{std::make_shared<InMemoryUniversityDatabase>()},
      drivers_{std::make_shared<InMemoryDriverRepository>()},
      campus_{std::make_shared<CampusParking>(options_.campusCapacity)},
      admin_{std::make_shared<Administrator>(1, "Administrator", "admin01", options_.adminPassword, "E-100", university_)},
      guard_{std::make_shared<SecurityGuard>(2, "Security Guard", "guard01", options_.guardPassword, "E-200", campus_, drivers_, university_)},
      entry_{std::make_shared<Gate>(1, "North entry")},
      exit_{std::make_shared<Gate>(2, "North exit")} {
    // The university is a simulated service (Phase 1 assumption): it knows the people in the CSV file,
    // or three demo people when no file is given.
    if (options_.universityCsv.empty()) {
        university_->addRecord("20240001", DriverCategory::Student, "Sara Ahmed");
        university_->addRecord("20240002", DriverCategory::Student, "Youssef Adel");
        university_->addRecord("30001001", DriverCategory::Professor, "Dr. Omar Khaled");
    } else {
        university_->loadCsv(options_.universityCsv);
    }

    accounts_ = std::make_unique<AccountController>(accountView_, university_, drivers_, std::vector<std::shared_ptr<User>>{admin_, guard_});
    permits_ = std::make_unique<PermitController>(permitView_);
    gates_ = std::make_unique<GateController>(gateView_, campus_, entry_, exit_, options_.clock);
    visitors_ = std::make_unique<VisitorController>(visitorView_, campus_, entry_, exit_, options_.clock);
    violations_ = std::make_unique<ViolationController>(violationView_, drivers_);
    vehicles_ = std::make_unique<VehicleController>(vehicleView_);
    parking_ = std::make_unique<ParkingController>(parkingView_, campus_);
    guests_ = std::make_unique<GuestController>(guestView_, campus_, entry_, exit_);

    if (options_.databasePath.empty()) return;
    store_ = std::make_unique<SqliteCampusStore>(options_.databasePath);
    const CampusSnapshot snapshot = store_->load({admin_, guard_});
    for (const auto& driver : snapshot.drivers) drivers_->add(driver);
    accounts_->continueIdsAfter(snapshot.highestUserId);
    if (snapshot.campus) campus_->restoreFrom(*snapshot.campus);
    if (snapshot.staffInbox) staffInbox_ = snapshot.staffInbox;
}

void CampusApp::save() {
    if (!store_) return;
    store_->save(takeSnapshot(*drivers_, campus_, staffInbox_));
}

// ======================= the route table =======================
const std::map<std::string, CampusApp::Route>& CampusApp::routes() {
    static const std::map<std::string, Route> table{
        {"GET /api/health", {Role::Anyone, false, &CampusApp::health}},
        {"POST /api/register", {Role::Anyone, true, &CampusApp::registerAccount}},
        {"POST /api/login", {Role::Anyone, false, &CampusApp::login}},
        {"POST /api/logout", {Role::SignedIn, false, &CampusApp::logout}},
        {"GET /api/me", {Role::SignedIn, false, &CampusApp::me}},
        {"GET /api/campus", {Role::SignedIn, false, &CampusApp::campusStatus}},

        {"POST /api/permits/apply", {Role::Driver, true, &CampusApp::applyForPermit}},
        {"POST /api/permits/pay", {Role::Driver, true, &CampusApp::payPermit}},
        {"POST /api/qr", {Role::Driver, false, &CampusApp::requestQr}},
        {"GET /api/slots", {Role::Driver, false, &CampusApp::freeSlots}},
        {"POST /api/slots/closest", {Role::Driver, false, &CampusApp::closestSlot}},
        {"POST /api/vehicles/second", {Role::Driver, true, &CampusApp::requestSecondCar}},
        {"POST /api/permits/request", {Role::Driver, true, &CampusApp::requestPermit}},
        {"POST /api/permits/renew", {Role::Driver, true, &CampusApp::renewPermit}},
        {"POST /api/violations/pay", {Role::Driver, true, &CampusApp::payViolation}},
        {"GET /api/notifications", {Role::SignedIn, false, &CampusApp::notifications}},
        {"POST /api/notifications/read", {Role::SignedIn, true, &CampusApp::markNotificationsRead}},

        {"GET /api/admin/pending", {Role::Admin, false, &CampusApp::adminPending}},
        {"GET /api/admin/drivers", {Role::Admin, false, &CampusApp::adminDrivers}},
        {"POST /api/admin/permits/review", {Role::Admin, true, &CampusApp::adminReviewPermit}},
        {"POST /api/admin/permits/suspend", {Role::Admin, true, &CampusApp::adminSuspendPermit}},
        {"POST /api/admin/vehicles/decide", {Role::Admin, true, &CampusApp::adminDecideCar}},
        {"POST /api/admin/violations/review", {Role::Admin, true, &CampusApp::adminReviewViolation}},
        {"POST /api/admin/zones", {Role::Admin, true, &CampusApp::adminConfigureZone}},
        {"POST /api/admin/announce", {Role::Admin, true, &CampusApp::adminAnnounce}},
        {"GET /api/admin/audit", {Role::Admin, false, &CampusApp::adminAudit}},
        {"POST /api/admin/guests", {Role::Admin, true, &CampusApp::adminIssueGuest}},
        {"GET /api/admin/guests", {Role::Admin, false, &CampusApp::adminListGuests}},

        {"POST /api/guard/scan", {Role::Guard, true, &CampusApp::guardScan}},
        {"POST /api/guard/lookup", {Role::Guard, false, &CampusApp::guardLookupQr}},
        {"POST /api/guard/guest-lookup", {Role::Guard, false, &CampusApp::guardLookupGuest}},
        {"POST /api/guard/manual-lookup", {Role::Guard, false, &CampusApp::guardLookupManual}},
        {"POST /api/guard/manual-entry", {Role::Guard, true, &CampusApp::guardManualEntry}},
        {"POST /api/guard/visitors/enter", {Role::Guard, false, &CampusApp::guardVisitorEnter}},
        {"POST /api/guard/visitors/leave", {Role::Guard, false, &CampusApp::guardVisitorLeave}},
        {"GET /api/guard/visitors", {Role::Guard, false, &CampusApp::guardVisitors}},
        {"POST /api/guard/visitor-lookup", {Role::Guard, false, &CampusApp::guardVisitorLookup}},
        {"POST /api/guard/violations", {Role::Guard, true, &CampusApp::guardReportViolation}},
        {"POST /api/guard/guests/enter", {Role::Guard, false, &CampusApp::guardGuestEnter}},
        {"POST /api/guard/guests/exit", {Role::Guard, false, &CampusApp::guardGuestExit}},
        {"POST /api/guard/camera", {Role::Guard, true, &CampusApp::guardCameraUpdate}},
    };
    return table;
}

// ======================= request handling =======================
HttpResponse CampusApp::reply(int status, const Json& body) const {
    HttpResponse response;
    response.status = status;
    response.body = body.dump();
    return response;
}

HttpResponse CampusApp::serveStatic(const std::string& path) const {
    // Only the files in kStaticFiles can ever be served: no path from the client is ever opened.
    const StaticFile* found = nullptr;
    for (const auto& entry : kStaticFiles) if (path == entry.url) found = &entry;
    if (path == "/favicon.ico") return HttpResponse{204, "image/x-icon", ""};          // no icon: say so quietly
    if (found == nullptr) return reply(404, Json::object().set("ok", false).set("error", "Not Found"));
    const std::string file = found->file;
    std::ifstream in{options_.webRoot + "/" + file, std::ios::binary};
    if (!in) return reply(404, Json::object().set("ok", false).set("error", "the web page files were not found"));
    HttpResponse response;
    response.contentType = found->type;
    response.body.assign(std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{});
    return response;
}

// One person can be signed in from several tabs. Ending one session must not log the person out of the others,
// so the shared user object is logged out only when this was the last session.
void CampusApp::endSessionOf(std::map<std::string, Session>::iterator found) {
    const auto user = found->second.user;
    sessions_.erase(found);
    const bool another = std::any_of(sessions_.begin(), sessions_.end(), [&](const auto& entry) { return entry.second.user == user; });
    if (!another) user->logout();
}

std::shared_ptr<User> CampusApp::authenticate(const HttpRequest& request) {
    const auto header = request.headers.find("authorization");
    if (header == request.headers.end()) return nullptr;
    const std::string prefix = "Bearer ";
    if (header->second.compare(0, prefix.size(), prefix) != 0) return nullptr;
    const auto found = sessions_.find(header->second.substr(prefix.size()));
    if (found == sessions_.end()) return nullptr;
    const TimePoint current = options_.clock();
    if (current - found->second.lastSeen > sessionIdleLimit) {            // idle too long: the token dies
        endSessionOf(found);
        return nullptr;
    }
    found->second.lastSeen = current;
    found->second.user->keepAlive(options_.clock);                        // the token is valid, so the account session is too
    return found->second.user;
}

HttpResponse CampusApp::handle(const HttpRequest& request) {
    if (request.path.compare(0, 5, "/api/") != 0) {
        if (request.method != "GET") return reply(405, Json::object().set("ok", false).set("error", "Method Not Allowed"));
        return serveStatic(request.path);
    }
    const auto route = routes().find(request.method + " " + request.path);
    if (route == routes().end()) return reply(404, Json::object().set("ok", false).set("error", "Not Found"));
    return dispatch(route->second, request);
}

HttpResponse CampusApp::dispatch(const Route& route, const HttpRequest& request) {
    std::shared_ptr<User> user;
    if (route.role != Role::Anyone) {
        user = authenticate(request);
        if (!user) return reply(401, Json::object().set("ok", false).set("error", "Please log in first."));
        const bool isAdmin = std::dynamic_pointer_cast<Administrator>(user) != nullptr;
        const bool isGuard = std::dynamic_pointer_cast<SecurityGuard>(user) != nullptr;
        const bool isDriver = std::dynamic_pointer_cast<RegisteredDriver>(user) != nullptr;
        const bool allowed = route.role == Role::SignedIn || (route.role == Role::Admin && isAdmin) ||
                             (route.role == Role::Guard && isGuard) || (route.role == Role::Driver && isDriver);
        if (!allowed) return reply(403, Json::object().set("ok", false).set("error", "Your account type cannot do this."));
    }
    Json body = Json::object();
    if (request.method == "POST" && !request.body.empty()) {
        try {
            body = Json::parse(request.body);
        } catch (const JsonError& error) {
            return reply(400, Json::object().set("ok", false).set("error", std::string{"Bad request body: "} + error.what()));
        }
        if (!body.isObject()) return reply(400, Json::object().set("ok", false).set("error", "The request body must be a JSON object."));
    }

    sink_.str("");
    sink_.clear();
    Json data;
    try {
        data = (this->*route.handler)(Context{body, user});
    } catch (const BadInput& error) {
        return reply(400, Json::object().set("ok", false).set("error", error.what()));
    } catch (const JsonError& error) {
        return reply(400, Json::object().set("ok", false).set("error", error.what()));
    } catch (const ParkingError& error) {
        return reply(422, Json::object().set("ok", false).set("error", error.what()));
    }

    // The views printed their lines into sink_: lines starting with [!] are refusals, the rest are information.
    Json messages = Json::array();
    Json errors = Json::array();
    std::istringstream lines{sink_.str()};
    for (std::string line; std::getline(lines, line);) {
        line = trimmed(line);
        if (line.empty()) continue;
        if (line.compare(0, 3, "[!]") == 0) errors.push(trimmed(line.substr(3)));
        else messages.push(line);
    }
    const bool ok = errors.items().empty();
    Json out = Json::object();
    out.set("ok", ok).set("messages", messages).set("errors", errors).set("data", data);
    if (ok && route.changesData) {
        try {
            save();
        } catch (const std::exception& error) {
            std::cerr << "[unexpected] could not save: " << error.what() << '\n';
            out.set("warning", "The change was made but could not be saved to disk.");
        }
    }
    return reply(ok ? 200 : 422, out);
}

// ======================= helpers =======================
std::string CampusApp::need(const Json& body, const std::string& key) {
    const std::string value = trimmed(body.text(key));
    if (value.empty()) throw BadInput("'" + key + "' is required");
    if (value.size() > 200) throw BadInput("'" + key + "' is too long");
    return value;
}

PaymentMethod CampusApp::methodFrom(const std::string& word) {
    const std::string w = lowered(word);
    if (w == "cash") return PaymentMethod::Cash;
    if (w == "card") return PaymentMethod::Card;
    if (w == "wallet") return PaymentMethod::OnlineWallet;
    if (w == "fawry") return PaymentMethod::Fawry;
    throw BadInput("method must be cash, card, wallet or fawry");
}

PermitDuration CampusApp::durationFrom(const std::string& word) {
    const std::string w = lowered(word);
    if (w == "monthly") return PermitDuration::Monthly;
    if (w == "semester") return PermitDuration::Semester;
    if (w == "annual") return PermitDuration::Annual;
    throw BadInput("duration must be monthly, semester or annual");
}

RegisteredDriver& CampusApp::driverOf(const Context& ctx) const { return *std::dynamic_pointer_cast<RegisteredDriver>(ctx.user); }
Administrator& CampusApp::adminOf(const Context& ctx) const { return *std::dynamic_pointer_cast<Administrator>(ctx.user); }
SecurityGuard& CampusApp::guardOf(const Context& ctx) const { return *std::dynamic_pointer_cast<SecurityGuard>(ctx.user); }

std::shared_ptr<RegisteredDriver> CampusApp::findDriver(const std::string& username) const {
    auto driver = drivers_->findByUsername(username);
    if (!driver) throw BadInput("no driver with that username");
    return driver;
}

Json CampusApp::driverSummary(const RegisteredDriver& driver) const {
    Json out = Json::object();
    out.set("username", driver.username()).set("fullName", driver.fullName()).set("category", toString(driver.category()))
        .set("universityId", driver.universityId()).set("phone", driver.phoneNumber()).set("inside", driver.isInside());
    Json cars = Json::array();
    for (const auto& v : driver.vehicles()) cars.push(vehicleJson(*v));
    Json permitList = Json::array();
    for (const auto& p : driver.permits()) permitList.push(permitJson(*p));
    out.set("vehicles", cars).set("permits", permitList);
    // a permit request that is waiting for the admin (with a new car, or for a car that is already approved)
    Json waiting = Json::object().set("waiting", false);
    if (const auto asked = pendingPermitRequests_.find(driver.username()); asked != pendingPermitRequests_.end())
        waiting = Json::object().set("waiting", true).set("duration", toString(asked->second.duration)).set("plate", asked->second.plate);
    else if (const auto applied = pendingApplications_.find(driver.username()); applied != pendingApplications_.end())
        waiting = Json::object().set("waiting", true).set("duration", toString(applied->second->requestedDuration())).set("plate", std::string{});
    if (waiting.find("waiting")->dump() == "true") {
        const auto duration = pendingPermitRequests_.count(driver.username()) ? pendingPermitRequests_.at(driver.username()).duration
                                                                              : pendingApplications_.at(driver.username())->requestedDuration();
        waiting.set("fee", driver.calculatePermitFee(duration).toString()).set("paid", paidInAdvance_.count(driver.username()) > 0)
            .set("method", paidInAdvance_.count(driver.username()) ? toString(paidInAdvance_.at(driver.username())) : std::string{});
    }
    out.set("request", waiting);
    return out;
}

std::string CampusApp::startSession(const std::shared_ptr<User>& user) {
    if (sessions_.size() >= maxSessions) {                               // drop the idlest session so the table cannot grow without limit
        const auto oldest = std::min_element(sessions_.begin(), sessions_.end(),
                                             [](const auto& a, const auto& b) { return a.second.lastSeen < b.second.lastSeen; });
        endSessionOf(oldest);
    }
    const std::string token = randomHex(32);
    sessions_[token] = Session{user, options_.clock()};
    return token;
}

// ======================= public routes =======================
Json CampusApp::health(const Context&) { return Json::object().set("status", "running"); }

Json CampusApp::registerAccount(const Context& ctx) {
    const std::string kind = lowered(need(ctx.body, "category"));
    if (kind != "student" && kind != "professor") throw BadInput("category must be student or professor");
    static const char* const keys[] = {"full_name", "phone_number", "username", "password", "university_id",
                                       "license_plate", "license_proof", "photo", "national_id", "department"};
    FormData form;
    for (const char* key : keys) {
        const std::string value = trimmed(ctx.body.text(key));
        if (value.size() > 200) throw BadInput(std::string{"'"} + key + "' is too long");
        if (!value.empty()) form[key] = value;
    }
    if (form.count("license_plate")) form["license_plate"] = checkedPlate(form["license_plate"]);     // the page itself sends no plate at sign-up; the car is asked for with the permit
    const auto driver = accounts_->registerDriver(kind == "student" ? DriverCategory::Student : DriverCategory::Professor, form);
    if (!driver) return Json{};
    tellAdmin("New " + kind + " account: " + driver->fullName() + (form.count("license_plate") ? ". Their car " + form["license_plate"] + " is waiting for review." : "."));
    return Json::object().set("username", driver->username());
}

Json CampusApp::login(const Context& ctx) {
    const auto user = accounts_->login(need(ctx.body, "username"), ctx.body.text("password"));
    if (!user) return Json{};
    std::string role = "driver";
    if (std::dynamic_pointer_cast<Administrator>(user)) role = "admin";
    else if (std::dynamic_pointer_cast<SecurityGuard>(user)) role = "guard";
    return Json::object().set("token", startSession(user)).set("role", role).set("username", user->username()).set("fullName", user->fullName());
}

// ======================= any signed-in user =======================
Json CampusApp::logout(const Context& ctx) {
    ctx.user->logout();
    for (auto it = sessions_.begin(); it != sessions_.end();) {
        if (it->second.user == ctx.user) it = sessions_.erase(it);
        else ++it;
    }
    return Json::object().set("loggedOut", true);
}

Json CampusApp::me(const Context& ctx) {
    const auto driver = std::dynamic_pointer_cast<RegisteredDriver>(ctx.user);
    if (!driver) return Json::object().set("username", ctx.user->username()).set("fullName", ctx.user->fullName()).set("role", ctx.user->role());
    Json out = driverSummary(*driver);
    out.set("role", "driver");
    Json notes = Json::array();
    for (const auto& n : driver->notifications()) {
        notes.push(Json::object().set("message", n.message()).set("sentAt", formatDateTime(n.sentAt())).set("read", n.isRead()));
    }
    Json fines = Json::array();
    for (const auto& v : driver->viewViolations()) fines.push(violationJson(*v));
    out.set("notifications", notes).set("unread", driver->unreadCount()).set("violations", fines);
    return out;
}

Json CampusApp::campusStatus(const Context&) {
    Json zones = Json::array();
    for (const auto& zone : ParkingZone::all()) {
        Json buildings = Json::array();
        for (const auto& b : zone->nearbyBuildings()) buildings.push(b);
        zones.push(Json::object().set("name", zone->zoneName()).set("capacity", zone->capacity())
                       .set("free", zone->getAvailableSlots().size()).set("category", toString(zone->assignedCategory()))
                       .set("buildings", buildings));
    }
    return Json::object().set("freeSlots", campus_->getFreeSlotCount()).set("capacity", campus_->totalCapacity()).set("zones", zones);
}

// ======================= drivers =======================
Json CampusApp::applyForPermit(const Context& ctx) {
    auto& driver = driverOf(ctx);
    const auto application = permits_->apply(driver, durationFrom(need(ctx.body, "duration")));
    if (!application) return Json{};
    if (pendingApplications_.size() >= maxPendingEntries && pendingApplications_.count(driver.username()) == 0)
        throw BadInput("too many applications are waiting; try again later");
    pendingApplications_[driver.username()] = application;
    tellAdmin(driver.fullName() + " applied for a " + toString(application->requestedDuration()) + " permit.");
    return Json::object().set("applicationId", application->applicationId()).set("status", toString(application->status()));
}

// The student pays right after applying. The money is taken when the administrator approves; a declined application costs nothing.
Json CampusApp::payPermit(const Context& ctx) {
    const auto student = std::dynamic_pointer_cast<Student>(ctx.user);
    if (!student) throw BadInput("only students pay for permits online; professors' permits are free");
    const std::string& user = student->username();
    if (pendingApplications_.count(user) || pendingPermitRequests_.count(user)) {
        const PaymentMethod method = methodFrom(need(ctx.body, "method"));
        if (!isOnlineMethod(method)) throw BusinessRuleError("cash is paid face to face to the administrator");
        if (paidInAdvance_.count(user)) throw BusinessRuleError("you already paid: the administrator is checking your request");
        paidInAdvance_[user] = method;
        tellAdmin(student->fullName() + " paid the permit fee (" + toString(method) + "). Ready for your approval.");
        return Json::object().set("paid", true).set("charged", false);
    }
    if (student->permits().empty()) throw BadInput("you have no permit to pay for");
    const bool paid = permits_->payOnline(*student, *student->permits().back(), methodFrom(need(ctx.body, "method")));
    return Json::object().set("paid", paid).set("charged", paid);
}

Json CampusApp::requestQr(const Context& ctx) {
    if (ctx.body.find("distance") == nullptr) throw BadInput("distance (in metres) is required");
    const long long distance = ctx.body.integer("distance", -1);
    if (distance < 0 || distance > 100000) throw BadInput("distance must be between 0 and 100000 metres");
    const auto qr = gates_->requestQR(driverOf(ctx), static_cast<int>(distance));
    if (!qr) return Json{};
    if (qrCodes_.size() >= maxQrCodes) { qrOwners_.erase(qrCodes_.begin()->first); qrCodes_.erase(qrCodes_.begin()); }
    qrCodes_[qr->codeId()] = qr;
    qrOwners_[qr->codeId()] = driverOf(ctx).username();
    return Json::object().set("code", qr->codeId()).set("type", toString(qr->codeType())).set("validMinutes", config::qrValidMinutes);
}

Json CampusApp::freeSlots(const Context& ctx) {
    Json list = Json::array();
    for (const auto& slot : parking_->freeSlots(driverOf(ctx))) list.push(Json::object().set("id", slot->slotId()).set("location", slot->location()));
    return Json::object().set("slots", list);
}

Json CampusApp::closestSlot(const Context& ctx) {
    const auto slot = parking_->closestSlot(driverOf(ctx), need(ctx.body, "building"));
    if (!slot) return Json{};
    return Json::object().set("id", slot->slotId()).set("location", slot->location());
}

namespace {
// The first car (or a new request after a declined one) when the driver has no live car yet; otherwise a second car.
std::string carRequestText(const RegisteredDriver& driver, const std::string& plate, bool hadLiveCar) {
    return driver.fullName() + (hadLiveCar ? " asked to add a second car (" : " asked to register a car (") + plate + ").";
}
bool hasLiveCar(const RegisteredDriver& driver) {
    return std::any_of(driver.vehicles().begin(), driver.vehicles().end(),
                       [](const auto& v) { return v->registrationStatus() != VehicleStatus::Rejected; });
}
}  // namespace

Json CampusApp::requestSecondCar(const Context& ctx) {
    auto& driver = driverOf(ctx);
    const bool hadLiveCar = hasLiveCar(driver);
    const std::string secondPlate = checkedPlate(need(ctx.body, "plate"));
    requirePlateNotOfAnotherDriver(secondPlate, driver);
    const auto car = vehicles_->requestSecond(driver, secondPlate, trimmed(ctx.body.text("license_proof", "licence.jpg")));
    if (!car) return Json{};
    tellAdmin(carRequestText(driver, car->getLicensePlate(), hadLiveCar));
    return vehicleJson(*car);
}

// One form: duration + car details, sent to the admin together. A car that is already approved is not asked for again.
Json CampusApp::requestPermit(const Context& ctx) {
    auto& driver = driverOf(ctx);
    const PermitDuration duration = durationFrom(need(ctx.body, "duration"));
    const std::string plate = checkedPlate(need(ctx.body, "plate"));
    requirePlateNotOfAnotherDriver(plate, driver);
    const std::string proof = trimmed(ctx.body.text("license_proof", "licence.jpg"));
    const bool hasOpenPermit = std::any_of(driver.permits().begin(), driver.permits().end(), [](const auto& permit) {
        return permit->status() == PermitStatus::Active || permit->status() == PermitStatus::Pending || permit->status() == PermitStatus::Suspended;
    });
    if (hasOpenPermit) throw BusinessRuleError("you already have a permit (use renewal)");
    if (pendingApplications_.count(driver.username()) || pendingPermitRequests_.count(driver.username()))
        throw BusinessRuleError("you already have a request waiting for the admin");
    if (pendingApplications_.size() + pendingPermitRequests_.size() >= maxPendingEntries)
        throw BadInput("too many requests are waiting; try again later");
    const auto approved = std::find_if(driver.vehicles().begin(), driver.vehicles().end(),
                                       [&](const auto& v) { return v->isApproved() && v->getLicensePlate() == plate; });
    if (approved != driver.vehicles().end()) {                          // this car is already approved: only the permit goes to the admin
        const auto application = permits_->apply(driver, duration);
        if (!application) return Json{};
        pendingApplications_[driver.username()] = application;
        tellAdmin(driver.fullName() + " applied for a " + toString(duration) + " permit.");
        return Json::object().set("applicationId", application->applicationId()).set("status", toString(application->status()));
    }
    const bool hadLiveCar = hasLiveCar(driver);
    const auto car = vehicles_->requestSecond(driver, plate, proof);
    if (!car) return Json{};
    pendingPermitRequests_[driver.username()] = PermitRequest{duration, car->getLicensePlate()};
    tellAdmin(driver.fullName() + " asked for a " + toString(duration) + " permit with " + (hadLiveCar ? "a second car (" : "a new car (") + car->getLicensePlate() + ").");
    return Json::object().set("plate", car->getLicensePlate()).set("status", toString(car->registrationStatus())).set("duration", toString(duration));
}

// Renewal: only the duration is asked for; it goes to the admin like a new application and extends the same permit.
Json CampusApp::renewPermit(const Context& ctx) {
    auto& driver = driverOf(ctx);
    const PermitDuration duration = durationFrom(need(ctx.body, "duration"));
    if (pendingApplications_.count(driver.username()) || pendingPermitRequests_.count(driver.username()))
        throw BusinessRuleError("you already have a request waiting for the admin");
    if (pendingApplications_.size() + pendingPermitRequests_.size() >= maxPendingEntries)
        throw BadInput("too many requests are waiting; try again later");
    const auto application = permits_->renew(driver, duration);
    if (!application) return Json{};
    pendingApplications_[driver.username()] = application;
    tellAdmin(driver.fullName() + " asked to renew their permit for " + toString(duration) + ".");
    return Json::object().set("applicationId", application->applicationId()).set("status", toString(application->status()));
}

Json CampusApp::payViolation(const Context& ctx) {
    auto& driver = driverOf(ctx);
    const PaymentMethod method = methodFrom(need(ctx.body, "method"));
    for (const auto& violation : driver.viewViolations()) {
        if (violation->status() != ViolationStatus::Approved) continue;
        return Json::object().set("paid", violations_->payFine(driver, *violation, method));
    }
    throw BadInput("you have no fine to pay");
}

Json CampusApp::notifications(const Context& ctx) {
    constexpr std::size_t shown = 50;                                  // the newest 50 are listed; the count covers all
    Json list = Json::array();
    std::size_t unread = 0;
    if (const auto driver = std::dynamic_pointer_cast<RegisteredDriver>(ctx.user)) {
        const auto& all = driver->notifications();
        unread = driver->unreadCount();
        for (std::size_t i = all.size(), n = 0; i > 0 && n < shown; --i, ++n)
            list.push(Json::object().set("message", all[i - 1].message()).set("sentAt", formatDateTime(all[i - 1].sentAt())).set("read", all[i - 1].isRead()));
    } else {
        const auto& all = staffInbox_->noticesOf(ctx.user->username());
        unread = staffInbox_->unreadCount(ctx.user->username());
        for (std::size_t i = all.size(), n = 0; i > 0 && n < shown; --i, ++n)
            list.push(Json::object().set("message", all[i - 1].message).set("sentAt", formatDateTime(all[i - 1].sentAt)).set("read", all[i - 1].read));
    }
    return Json::object().set("unread", unread).set("notifications", list);
}

Json CampusApp::markNotificationsRead(const Context& ctx) {
    if (const auto driver = std::dynamic_pointer_cast<RegisteredDriver>(ctx.user)) {
        for (std::size_t i = 0; i < driver->notifications().size(); ++i) driver->markNotificationRead(i);
        return Json::object().set("unread", driver->unreadCount());
    }
    staffInbox_->markAllRead(ctx.user->username());
    return Json::object().set("unread", staffInbox_->unreadCount(ctx.user->username()));
}

// ======================= administrator =======================
Json CampusApp::adminPending(const Context&) {
    Json applications = Json::array();
    for (const auto& entry : pendingApplications_) {
        applications.push(Json::object().set("username", entry.first).set("fullName", entry.second->applicant().fullName())
                              .set("type", toString(entry.second->applicationType())).set("duration", toString(entry.second->requestedDuration())).set("submitted", formatDate(entry.second->submissionDate()))
                              .set("payment", entry.second->applicant().category() != DriverCategory::Student ? std::string{"free"}
                                              : paidInAdvance_.count(entry.first) ? "paid, " + toString(paidInAdvance_.at(entry.first)) : std::string{"not paid yet"}));
    }
    Json cars = Json::array();
    for (const auto& driver : drivers_->all()) {
        for (const auto& v : driver->vehicles()) {
            if (v->registrationStatus() == VehicleStatus::Pending)
            {
                const auto asked = pendingPermitRequests_.find(driver->username());
                const bool withPermit = asked != pendingPermitRequests_.end() && asked->second.plate == v->getLicensePlate();
                cars.push(Json::object().set("username", driver->username()).set("plate", v->getLicensePlate())
                              .set("permit", withPermit ? toString(asked->second.duration) : std::string{}));
            }
        }
    }
    Json fines = Json::array();
    for (const auto& v : violations_->pending()) fines.push(violationJson(*v));
    return Json::object().set("applications", applications).set("vehicles", cars).set("violations", fines);
}

Json CampusApp::adminDrivers(const Context&) {
    Json list = Json::array();
    for (const auto& driver : drivers_->all()) list.push(driverSummary(*driver));
    return Json::object().set("drivers", list);
}

// Approves one waiting application: checks the student paid, checks the university record, issues the permit and takes the payment.
std::shared_ptr<Permit> CampusApp::approveWaiting(const Context& ctx, const std::string& username) {
    const auto waiting = pendingApplications_.find(username);
    if (waiting == pendingApplications_.end()) throw BadInput("that driver has no application waiting");
    const auto application = waiting->second;
    const auto student = std::dynamic_pointer_cast<Student>(findDriver(username));
    const auto paid = paidInAdvance_.find(username);
    if (student && paid == paidInAdvance_.end()) throw BusinessRuleError("this student has not paid the permit fee yet");
    const auto permit = permits_->review(adminOf(ctx), *application);
    const PaymentMethod method = paid == paidInAdvance_.end() ? PaymentMethod::Card : paid->second;
    pendingApplications_.erase(username);
    paidInAdvance_.erase(username);
    if (!permit) {                                                       // declined: nothing was charged
        if (student) Notification{*student, "Your permit application was declined. You were not charged."}.send();
        return nullptr;
    }
    if (student && permit->fee() > Money{}) {
        // The student paid earlier and may be logged out now: the money is taken without her session.
        const auto payment = std::make_shared<Payment>(permit->fee(), method, *permit);
        payment->confirm();
    }
    return permit;
}

Json CampusApp::adminReviewPermit(const Context& ctx) {
    const auto permit = approveWaiting(ctx, need(ctx.body, "username"));
    if (!permit) return Json{};
    return permitJson(*permit);
}

Json CampusApp::adminSuspendPermit(const Context& ctx) {
    const auto driver = findDriver(need(ctx.body, "username"));
    if (driver->permits().empty()) throw BadInput("that driver has no permit");
    return Json::object().set("suspended", permits_->suspend(adminOf(ctx), *driver->permits().back()));
}

Json CampusApp::adminDecideCar(const Context& ctx) {
    const auto driver = findDriver(need(ctx.body, "username"));
    const std::string plate = Vehicle::normalizePlate(need(ctx.body, "plate"));
    const std::string decision = lowered(need(ctx.body, "decision"));
    if (decision != "accept" && decision != "decline") throw BadInput("decision must be accept or decline");
    for (const auto& car : driver->vehicles()) {
        if (car->getLicensePlate() != plate || car->registrationStatus() != VehicleStatus::Pending) continue;
        const bool accept = decision == "accept";
        const bool decided = vehicles_->decide(adminOf(ctx), *driver, *car, accept);
        Json out = Json::object().set("decided", decided);
        const auto request = pendingPermitRequests_.find(driver->username());
        if (request == pendingPermitRequests_.end() || request->second.plate != plate) return out;
        const PermitDuration duration = request->second.duration;
        pendingPermitRequests_.erase(request);                          // the request is answered either way
        if (!decided || !accept) {
            if (paidInAdvance_.erase(driver->username())) Notification{*driver, "Your request was declined. You were not charged."}.send();
            return out;
        }
        // The driver asked for the permit together with this car: the same approval carries on to the permit
        // (a student who has not paid yet stays in the list until she pays).
        const auto application = adminOf(ctx).createApplication(*driver, ApplicationType::New, duration);
        pendingApplications_[driver->username()] = application;
        const bool owes = std::dynamic_pointer_cast<Student>(driver) && !paidInAdvance_.count(driver->username());
        if (owes) {
            Notification{*driver, "Your car was approved. Pay the permit fee to finish your application."}.send();
            return out;
        }
        if (const auto permit = approveWaiting(ctx, driver->username())) out.set("permit", permit->permitId());
        return out;
    }
    throw BadInput("no pending car with that plate");
}

Json CampusApp::adminReviewViolation(const Context& ctx) {
    const long long id = ctx.body.integer("id", -1);
    const std::string decision = lowered(need(ctx.body, "decision"));
    if (decision != "approve" && decision != "decline") throw BadInput("decision must be approve or decline");
    const long long fineEgp = ctx.body.integer("fineEgp", 0);
    if (fineEgp < 0 || fineEgp > 100000) throw BadInput("fineEgp must be between 0 and 100000");
    for (const auto& violation : violations_->pending()) {
        if (violation->violationId() != id) continue;
        const bool approve = decision == "approve";
        const std::string plate = violation->vehicle()->getLicensePlate();
        const bool reviewed = violations_->review(adminOf(ctx), *violation, approve, approve ? Money::fromPiasters(fineEgp * 100) : Money{});
        tellGuard("Your violation report for " + plate + " was " + (approve ? "approved." : "declined."));
        return Json::object().set("reviewed", reviewed);
    }
    throw BadInput("no pending violation with that id");
}

Json CampusApp::adminConfigureZone(const Context& ctx) {
    const std::string category = lowered(need(ctx.body, "category"));
    DriverCategory kind = DriverCategory::General;
    if (category == "student") kind = DriverCategory::Student;
    else if (category == "professor") kind = DriverCategory::Professor;
    else if (category != "general") throw BadInput("category must be student, professor or general");
    const long long capacity = ctx.body.integer("capacity", 0);
    if (capacity < 1 || capacity > 500) throw BadInput("capacity must be between 1 and 500");
    std::vector<std::string> buildings;
    const std::string building = trimmed(ctx.body.text("building"));
    if (!building.empty()) buildings.push_back(building);
    const auto zone = parking_->configureZone(adminOf(ctx), need(ctx.body, "name"), static_cast<int>(capacity), kind, buildings);
    if (!zone) return Json{};
    return Json::object().set("name", zone->zoneName()).set("capacity", zone->capacity());
}

Json CampusApp::adminAnnounce(const Context& ctx) {
    const int count = adminOf(ctx).announceToAll(drivers_->all(), need(ctx.body, "message"));
    tellGuard("Announcement: " + need(ctx.body, "message"));
    return Json::object().set("sentTo", count);
}

Json CampusApp::adminAudit(const Context& ctx) {
    const auto entries = adminOf(ctx).viewAuditLog();
    Json list = Json::array();
    const std::size_t from = entries.size() > auditLimit ? entries.size() - auditLimit : 0;
    for (std::size_t i = entries.size(); i > from; --i) {              // newest first
        const auto& e = entries[i - 1];
        list.push(Json::object().set("time", formatDateTime(e->performedAt())).set("user", e->actor().username()).set("action", e->action()));
    }
    return Json::object().set("entries", list);
}

// A plate that already belongs to someone else cannot be used again: not by a second driver, a guest or a visitor.
void CampusApp::requirePlateNotOfAnotherDriver(const std::string& plate, const RegisteredDriver& self) const {
    const auto owner = drivers_->findByPlate(plate);
    if (owner && owner->username() != self.username()) throw BusinessRuleError("This plate is already registered to another driver.");
}

void CampusApp::requirePlateNotKnown(const std::string& plate, const std::string& guestNationalId) const {
    if (drivers_->findByPlate(plate)) throw BusinessRuleError("This plate belongs to a registered driver, who enters with the QR code.");
    for (const auto& entry : guestPlates_) {
        if (entry.first == guestNationalId) continue;
        const auto guest = guestsById_.find(entry.first);
        const bool active = guest != guestsById_.end() && guest->second->validPermit() != nullptr;
        if (active && std::find(entry.second.begin(), entry.second.end(), plate) != entry.second.end())
            throw BusinessRuleError("This plate is registered for an authorized guest.");
    }
    for (std::size_t i = 0; i < visitorSessions_.size(); ++i)
        if (!guestNationalId.empty() && visitorSessions_[i]->status() == SessionStatus::Active && visitorPlates_[i] == plate)
            throw BusinessRuleError("A visitor with this plate is inside right now.");
}

// The admin registers the guest's car plate(s) together with the permit. The guard then picks one of these plates and cannot type another.
namespace {
std::vector<std::string> parsePlates(const std::string& text) {
    std::vector<std::string> plates;
    std::string current;
    const auto flush = [&] {
        const std::string plate = trimmed(current).empty() ? std::string{} : checkedPlate(current);
        if (!plate.empty() && std::find(plates.begin(), plates.end(), plate) == plates.end()) plates.push_back(plate);
        current.clear();
    };
    for (const char c : text) {
        if (c == ',' || c == ';' || c == '\n') flush();
        else current += c;
    }
    flush();
    return plates;
}
}  // namespace

Json CampusApp::adminIssueGuest(const Context& ctx) {
    const std::string nationalId = need(ctx.body, "nationalId");
    const int vehicles = static_cast<int>(ctx.body.integer("vehicles", 1));
    const auto plates = parsePlates(need(ctx.body, "plates"));
    if (plates.empty()) throw BadInput("type the plate of the guest's car");
    if (static_cast<int>(plates.size()) > vehicles) throw BadInput("the permit allows " + std::to_string(vehicles) + " car(s) but " + std::to_string(plates.size()) + " plates were typed");
    if (const auto known = guestsById_.find(nationalId); known != guestsById_.end() && known->second->validPermit())
        throw BusinessRuleError("This guest already has an active permit. Suspend or wait for it to end before issuing another.");
    for (const auto& plate : plates) requirePlateNotKnown(plate, nationalId);
    auto guest = std::make_shared<AuthorizedGuest>(need(ctx.body, "name"), nationalId, trimmed(ctx.body.text("photo", "photo.jpg")));
    const auto permit = guests_->issue(adminOf(ctx), *guest, need(ctx.body, "reason"), vehicles);
    if (!permit) return Json{};
    guestsById_[nationalId] = guest;
    guestPlates_[nationalId] = plates;
    guests_->sendToGuard(adminOf(ctx), guest, *guard_);
    tellGuard("Authorized guest added: " + guest->fullName() + " (national ID " + nationalId + ", permit " + permit->permitId() + ").");
    Json list = Json::array();
    for (const auto& plate : plates) list.push(plate);
    return Json::object().set("nationalId", nationalId).set("permitId", permit->permitId()).set("plates", list);
}

Json CampusApp::adminListGuests(const Context&) {
    Json list = Json::array();
    for (const auto& entry : guestsById_) {
        const auto& guest = entry.second;
        if (guest->permits().empty()) continue;
        const auto permit = guest->validPermit() ? guest->validPermit() : guest->permits().back();
        Json plates = Json::array();
        for (const auto& plate : guestPlates_[entry.first]) plates.push(plate);
        list.push(Json::object().set("name", guest->fullName()).set("nationalId", entry.first).set("permitId", permit->permitId())
                      .set("plates", plates).set("expires", formatDate(permit->expiryDate())).set("status", toString(permit->status())));
    }
    return Json::object().set("guests", list);
}

// ======================= security guard =======================
Json CampusApp::guardScan(const Context& ctx) {
    const auto driver = findDriver(need(ctx.body, "username"));
    const auto found = qrCodes_.find(need(ctx.body, "code"));
    if (found == qrCodes_.end()) throw BadInput("that QR code is not known");
    const bool allowed = gates_->scan(guardOf(ctx), *driver, *found->second, ctx.body.text("decision", "ok") != "decline");
    return Json::object().set("allowed", allowed);
}

// The guard types or scans a code and sees who holds it and whether the permit is active. Nothing is changed here.
Json CampusApp::guardLookupQr(const Context& ctx) {
    const auto found = qrCodes_.find(trimmed(need(ctx.body, "code")));
    const auto owner = found == qrCodes_.end() ? qrOwners_.end() : qrOwners_.find(found->first);
    if (owner == qrOwners_.end()) throw BadInput("that QR code is not known");
    const auto driver = findDriver(owner->second);
    const auto& qr = *found->second;
    std::string codeState = "valid";
    if (qr.isUsed()) codeState = "already used";
    else if (qr.isExpiredAt(options_.clock())) codeState = "expired";
    return driverDetails(*driver).set("codeState", codeState).set("codeType", toString(qr.codeType()));
}

// What the guard needs to see about a driver: who, which cars, and whether the permit is active.
Json CampusApp::driverDetails(const RegisteredDriver& driver) const {
    const auto permit = std::find_if(driver.permits().rbegin(), driver.permits().rend(), [](const auto& p) { return p->isValid(); });
    const bool active = permit != driver.permits().rend();
    Json plates = Json::array();
    for (const auto& car : driver.vehicles()) if (car->isApproved()) plates.push(car->getLicensePlate());
    return Json::object().set("kind", "driver").set("username", driver.username()).set("name", driver.fullName())
        .set("universityId", driver.universityId()).set("category", toString(driver.category())).set("plates", plates)
        .set("permitActive", active)
        .set("permitId", active ? (*permit)->permitId() : std::string{})
        .set("expires", active ? formatDate((*permit)->expiryDate()) : std::string{});
}

// The guard types the username or the full name given at sign-up, and the university ID. They must belong to the same driver.
std::shared_ptr<RegisteredDriver> CampusApp::findDriverForGate(const std::string& who, const std::string& universityId) const {
    const std::string key = lowered(trimmed(who));
    const std::string id = trimmed(universityId);
    bool named = false;
    for (const auto& driver : drivers_->all()) {
        if (lowered(driver->username()) != key && lowered(driver->fullName()) != key) continue;
        named = true;
        if (driver->universityId() == id) return driver;
    }
    if (!named) throw BadInput("no driver with that username or name");
    throw BadInput("the username or name and the university ID do not match");
}

Json CampusApp::guardLookupManual(const Context& ctx) {
    return driverDetails(*findDriverForGate(need(ctx.body, "username"), need(ctx.body, "university_id")));
}

// The guard asks an authorized guest for the permit number (or national ID) and sees the guest and whether the permit is active.
Json CampusApp::guardLookupGuest(const Context& ctx) {
    const std::string key = trimmed(need(ctx.body, "permit"));
    std::shared_ptr<AuthorizedGuest> guest;
    if (const auto byId = guestsById_.find(key); byId != guestsById_.end()) guest = byId->second;
    for (const auto& entry : guestsById_) {
        for (const auto& permit : entry.second->permits()) if (!guest && permit->permitId() == key) guest = entry.second;
    }
    if (!guest) throw BadInput("no authorized guest with that permit number or national ID");
    const auto valid = guest->validPermit();
    const auto shown = valid ? valid : (guest->permits().empty() ? nullptr : guest->permits().back());
    return Json::object().set("kind", "guest").set("name", guest->fullName()).set("nationalId", guest->getNationalId())
        .set("photo", guest->photo()).set("permitActive", valid != nullptr).set("plates", guestPlatesJson(guest->getNationalId()))
        .set("permitId", shown ? shown->permitId() : std::string{}).set("reason", shown ? shown->getVisitReason() : std::string{})
        .set("vehicleLimit", shown ? shown->vehicleLimit() : 0).set("expires", shown ? formatDate(shown->expiryDate()) : std::string{})
        .set("permitStatus", shown ? toString(shown->status()) : std::string{"NONE"});
}

Json CampusApp::guardManualEntry(const Context& ctx) {
    const auto driver = findDriverForGate(need(ctx.body, "username"), need(ctx.body, "university_id"));
    const bool entering = ctx.body.text("direction", "entry") != "exit";
    return Json::object().set("allowed", gates_->manualAccess(guardOf(ctx), *driver, entering));
}

Json CampusApp::guardVisitorEnter(const Context& ctx) {
    std::vector<std::string> passengers;
    const Json* given = ctx.body.find("passengers");
    if (given != nullptr) {
        if (given->kind() != Json::Kind::Array || given->items().size() > 10) throw BadInput("passengers must be a list of at most 10 IDs");
        for (const auto& id : given->items()) {
            if (id.kind() != Json::Kind::String) throw BadInput("each passenger must be an ID text");
        }
        for (const auto& id : given->items()) passengers.push_back(id.asText());
    }
    // One visit per person and per car at a time: the same ID or the same plate cannot be inside twice.
    const std::string identity = trimmed(need(ctx.body, "identity"));
    const std::string plate = checkedPlate(need(ctx.body, "plate"));
    requirePlateNotKnown(plate, "");
    for (std::size_t i = 0; i < visitorSessions_.size(); ++i) {
        if (visitorSessions_[i]->status() != SessionStatus::Active) continue;
        if (visitorSessions_[i]->visitor().getIdentityNumber() == identity)
            throw BusinessRuleError("A visitor with this ID is already inside (visit " + std::to_string(i + 1) + "). Let that visit end first.");
        if (visitorPlates_[i] == plate)
            throw BusinessRuleError("A car with this plate is already inside (visit " + std::to_string(i + 1) + "). Let that visit end first.");
    }
    const auto session = visitors_->admit(guardOf(ctx), identity, passengers, plate);
    if (!session) return Json{};
    visitorSessions_.push_back(session);
    visitorPlates_.push_back(plate);
    return Json::object().set("session", visitorSessions_.size());
}

// The guard types a visitor's ID, a plate or a visit number. An active visit is shown with the fee so far (to collect before leaving);
// otherwise the guard is told nobody with that ID or plate is inside, and may admit them.
Json CampusApp::guardVisitorLookup(const Context& ctx) {
    const std::string typed = trimmed(need(ctx.body, "key"));
    const std::string plate = Vehicle::normalizePlate(typed);
    for (std::size_t i = visitorSessions_.size(); i-- > 0;) {
        const auto& s = visitorSessions_[i];
        if (s->status() != SessionStatus::Active) continue;
        if (s->visitor().getIdentityNumber() == typed || visitorPlates_[i] == plate || std::to_string(i + 1) == typed) {
            return Json::object().set("inside", true).set("session", i + 1).set("identity", s->visitor().getIdentityNumber())
                .set("plate", visitorPlates_[i]).set("minutes", s->getDuration()).set("feeNow", s->calculateVisitorFee().toString());
        }
    }
    return Json::object().set("inside", false).set("key", typed);
}

Json CampusApp::guardVisitorLeave(const Context& ctx) {
    const long long number = ctx.body.integer("session", 0);
    if (number < 1 || number > static_cast<long long>(visitorSessions_.size())) throw BadInput("no such visitor session");
    const auto& session = visitorSessions_[static_cast<std::size_t>(number - 1)];
    const PaymentMethod method = methodFrom(need(ctx.body, "method"));
    return Json::object().set("left", visitors_->leave(guardOf(ctx), *session, method));
}

Json CampusApp::guardVisitors(const Context&) {
    Json list = Json::array();
    for (std::size_t i = 0; i < visitorSessions_.size(); ++i) {
        const auto& s = visitorSessions_[i];
        list.push(Json::object().set("session", i + 1).set("identity", s->visitor().getIdentityNumber()).set("plate", visitorPlates_[i]).set("status", toString(s->status()))
                      .set("minutes", s->getDuration()).set("feeNow", s->calculateVisitorFee().toString()));
    }
    return Json::object().set("sessions", list);
}

Json CampusApp::guardReportViolation(const Context& ctx) {
    const auto violation = violations_->report(guardOf(ctx), checkedPlate(need(ctx.body, "plate")), need(ctx.body, "description"), trimmed(ctx.body.text("proof")));
    if (!violation) return Json{};
    tellAdmin("Guard report: " + violation->vehicle()->getLicensePlate() + " - " + violation->description() + ". It waits for your review.");
    return violationJson(*violation);
}

// The plate must be one the admin registered for this guest: the guard picks it, the guard cannot change it.
std::string CampusApp::registeredGuestPlate(const std::string& nationalId, const std::string& typed) {
    const std::string wanted = Vehicle::normalizePlate(typed);
    const auto found = guestPlates_.find(nationalId);
    if (found == guestPlates_.end() || std::find(found->second.begin(), found->second.end(), wanted) == found->second.end())
        throw BusinessRuleError("This plate is not registered for this guest permit. Only the admin can add a plate.");
    return wanted;
}

Json CampusApp::guestPlatesJson(const std::string& nationalId) const {
    Json list = Json::array();
    const auto found = guestPlates_.find(nationalId);
    if (found != guestPlates_.end()) for (const auto& plate : found->second) list.push(plate);
    return list;
}

Json CampusApp::guardGuestEnter(const Context& ctx) {
    const std::string nationalId = need(ctx.body, "nationalId");
    return Json::object().set("allowed", guests_->enter(guardOf(ctx), nationalId, registeredGuestPlate(nationalId, need(ctx.body, "plate"))));
}

Json CampusApp::guardGuestExit(const Context& ctx) {
    const std::string nationalId = need(ctx.body, "nationalId");
    return Json::object().set("allowed", guests_->exit(guardOf(ctx), nationalId, registeredGuestPlate(nationalId, need(ctx.body, "plate"))));
}

Json CampusApp::guardCameraUpdate(const Context& ctx) {
    const long long slot = ctx.body.integer("slotId", -1);
    const Json* occupied = ctx.body.find("occupied");
    if (slot < 0 || occupied == nullptr || occupied->kind() != Json::Kind::Bool) throw BadInput("slotId and occupied (true/false) are required");
    return Json::object().set("updated", parking_->cameraUpdate(static_cast<int>(slot), occupied->dump() == "true"));
}

}  // namespace campus
