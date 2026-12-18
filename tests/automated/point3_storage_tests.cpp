// Point 3: saving and loading the system's data with SQLite. Written first (RED), then the code.
#include <sys/stat.h>
#include <cstdio>
#include <fstream>
#include <sqlite3.h>
#include "campus/security.h"
#include "campus/storage.h"
#include "test_world.h"
using namespace campus;
using testing_support::World;

static int failures = 0;
#define CHECK(name, cond) do { bool ok_ = (cond); std::cout << (ok_ ? "PASS " : "FAIL ") << name << "\n"; if (!ok_) ++failures; } while (0)
static void tryRun(const char* name, const std::function<void()>& body) {
    try { body(); } catch (const std::exception& e) { std::cout << "FAIL " << name << " threw: " << e.what() << "\n"; ++failures; }
}
template <class E, class F> static bool throwsType(F&& f) {
    try { f(); } catch (const E&) { return true; } catch (...) { return false; }
    return false;
}

struct TempDb {
    std::string path = "/tmp/campus_test_" + randomHex(10) + ".db";
    ~TempDb() { std::remove(path.c_str()); }
};

// A campus with one of everything worth saving.
struct Populated {
    World w;
    std::shared_ptr<Student> sara;
    std::shared_ptr<Professor> omar;
    std::shared_ptr<Violation> pending, paid;
    std::shared_ptr<ParkingZone> zone;
    Populated() {
        w.admin->login("admin01", "admin-pass1"); w.guard->login("guard01", "guard-pass1");
        w.uni->addRecord("20240001", DriverCategory::Student);
        w.uni->addRecord("P100", DriverCategory::Professor);
        sara = std::dynamic_pointer_cast<Student>(w.accounts->registerDriver(DriverCategory::Student, w.student()));
        omar = std::dynamic_pointer_cast<Professor>(w.accounts->registerDriver(DriverCategory::Professor,
            {{"full_name", "Dr Omar"}, {"phone_number", "011"}, {"username", "omar"}, {"password", "omar-pass1"},
             {"university_id", "P100"}, {"national_id", "28001011234567"}, {"department", "Engineering"},
             {"license_plate", "PRF 1"}, {"license_proof", "p.jpg"}}));
        w.admin->reviewVehicleRequest(*sara->vehicles().front());
        w.admin->reviewVehicleRequest(*omar->vehicles().front());
        sara->login("sara", "sara-pass1");
        PermitController pc{w.pv};
        pc.payOnline(*sara, *pc.review(*w.admin, *pc.apply(*sara, PermitDuration::Semester)), PaymentMethod::Fawry);
        VehicleController vc{w.vhv};
        auto second = vc.requestSecond(*sara, "XYZ 9", "p2.jpg");
        vc.decide(*w.admin, *sara, *second, false);                      // a rejected car
        ParkingController parking{w.kv, w.counter};
        zone = parking.configureZone(*w.admin, "Zone A", 3, DriverCategory::Student, {"Engineering", "Library"});
        parking.cameraUpdate(zone->slots()[1]->slotId(), true);
        ViolationController xc{w.xv, w.drivers};
        paid = xc.report(*w.guard, "ABC 1", "double parking", "cam1.mp4");
        xc.review(*w.admin, *paid, true, Money{100});
        xc.payFine(*sara, *paid, PaymentMethod::Card);
        pending = xc.report(*w.guard, "ABC 1", "blocking a gate", "cam2.mp4");
        w.counter->decrease(); w.counter->decrease();
    }
    std::vector<std::shared_ptr<User>> staff() const { return {w.admin, w.guard}; }
};

int main() {
    tryRun("roundtrip", [] {
        Populated p; TempDb db;
        SqliteCampusStore store{db.path};
        store.save(takeSnapshot(*p.w.drivers, p.w.counter));
        World fresh;                                                     // a new program run: empty registries
        SqliteCampusStore again{db.path};
        auto snap = again.load({fresh.admin, fresh.guard});
        CHECK("R1 both drivers come back", snap.drivers.size() == 2);
        auto sara = std::find_if(snap.drivers.begin(), snap.drivers.end(), [](const auto& d) { return d->username() == "sara"; });
        auto omar = std::find_if(snap.drivers.begin(), snap.drivers.end(), [](const auto& d) { return d->username() == "omar"; });
        CHECK("R2 the right classes come back", sara != snap.drivers.end() && omar != snap.drivers.end() &&
              (*sara)->category() == DriverCategory::Student && (*omar)->category() == DriverCategory::Professor);
        CHECK("R3 the original password still works (hash restored)", (*sara)->login("sara", "sara-pass1"));
        CHECK("R4 a wrong password still fails", !(*omar)->login("omar", "nope-pass1"));
        CHECK("R5 university ID and phone come back", (*sara)->universityId() == "20240001" && (*sara)->phoneNumber() == "010");
        CHECK("R6 the professor's department comes back", std::dynamic_pointer_cast<Professor>(*omar)->department() == "Engineering");
        CHECK("R7 both of Sara's cars come back with their status",
              (*sara)->vehicles().size() == 2 && (*sara)->vehicles()[0]->isApproved() &&
              (*sara)->vehicles()[1]->registrationStatus() == VehicleStatus::Rejected);
        auto permit = (*sara)->activePermit();
        CHECK("R8 the active permit comes back", permit && permit->status() == PermitStatus::Active && permit->fee() == Money{1000});
        CHECK("R9 the permit remembers its payment", permit && permit->payment() && permit->payment()->getMethod() == PaymentMethod::Fawry);
        CHECK("R10 a paid permit cannot be paid twice after a reload",
              !PermitController{fresh.pv}.payOnline(*std::dynamic_pointer_cast<Student>(*sara), *permit));
        CHECK("R11 the counter comes back", snap.campus && snap.campus->getFreeSlotCount() == 3);
        CHECK("R12 the zone comes back with its buildings", snap.zones.size() == 1 && snap.zones[0]->nearbyBuildings().size() == 2 &&
              snap.zones[0]->assignedCategory() == DriverCategory::Student);
        CHECK("R13 the camera's occupied slot stays occupied", snap.zones[0]->slots()[1]->isOccupied() && !snap.zones[0]->slots()[0]->isOccupied());
        CHECK("R14 zones are registered again", ParkingZone::all().size() == 1);
        CHECK("R15 both violations come back", snap.violations.size() == 2 && Violation::all().size() == 2);
        int paidN = 0, pendingN = 0;
        for (const auto& v : snap.violations) { paidN += v->status() == ViolationStatus::Paid; pendingN += v->status() == ViolationStatus::Pending; }
        CHECK("R16 violation statuses come back", paidN == 1 && pendingN == 1);
        CHECK("R17 a paid violation is in the driver's list", (*sara)->viewViolations().size() == 1);
        bool proof = false; for (const auto& v : snap.violations) proof = proof || v->cameraEvidence() == "cam1.mp4";
        CHECK("R18 camera proof comes back", proof);
        CHECK("R19 the audit log comes back with its actors", !snap.auditLog.empty() && snap.auditLog.front()->actor().username() == "admin01");
        CHECK("R20 audit entries are attached to the admin again", !fresh.admin->auditEntries().empty());
        CHECK("R21 notifications come back", !(*sara)->notifications().empty());
    });
    tryRun("read-flag", [] {
        Populated p; TempDb db;
        p.sara->markNotificationRead(0);
        SqliteCampusStore{db.path}.save(takeSnapshot(*p.w.drivers, p.w.counter));
        World fresh;
        auto snap = SqliteCampusStore{db.path}.load({fresh.admin, fresh.guard});
        auto sara = *std::find_if(snap.drivers.begin(), snap.drivers.end(), [](const auto& d) { return d->username() == "sara"; });
        CHECK("R22 the read flag comes back", sara->notifications().front().isRead());
    });
    tryRun("twice", [] {
        Populated p; TempDb db;
        SqliteCampusStore store{db.path};
        store.save(takeSnapshot(*p.w.drivers, p.w.counter));
        store.save(takeSnapshot(*p.w.drivers, p.w.counter));
        World fresh;
        auto snap = store.load({fresh.admin, fresh.guard});
        CHECK("R23 saving twice does not duplicate anything", snap.drivers.size() == 2 && snap.violations.size() == 2);
    });
    tryRun("empty", [] {
        TempDb db; World fresh;
        auto snap = SqliteCampusStore{db.path}.load({fresh.admin, fresh.guard});
        CHECK("R24 a new empty database loads as nothing", snap.drivers.empty() && snap.campus == nullptr);
    });
    tryRun("injection", [] {
        World w; TempDb db;
        auto evil = std::make_shared<Student>(1000, "Eve", "x'); DROP TABLE drivers;--", "evil-pass1", "010", "20240077", "p.jpg");
        evil->activateAccount();
        w.drivers->add(evil);
        SqliteCampusStore store{db.path};
        store.save(takeSnapshot(*w.drivers, w.counter));
        World fresh;
        auto snap = store.load({fresh.admin, fresh.guard});
        CHECK("R25 SQL in a name is stored as plain text", snap.drivers.size() == 1 && snap.drivers[0]->username() == "x'); DROP TABLE drivers;--");
    });
    tryRun("corrupt-file", [] {
        TempDb db;
        { std::ofstream out(db.path); out << "this is not a database, just text, long enough to fill a header....................."; }
        World fresh;
        CHECK("R26 a damaged file gives a storage error, not a crash",
              throwsType<StorageError>([&] { SqliteCampusStore{db.path}.load({fresh.admin, fresh.guard}); }));
    });
    tryRun("bad-value", [] {
        Populated p; TempDb db;
        SqliteCampusStore{db.path}.save(takeSnapshot(*p.w.drivers, p.w.counter));
        sqlite3* raw = nullptr;
        sqlite3_open(db.path.c_str(), &raw);
        sqlite3_exec(raw, "UPDATE permits SET status = 99", nullptr, nullptr, nullptr);
        sqlite3_close(raw);
        World fresh;
        CHECK("R27 an impossible status value is refused", throwsType<StorageError>([&] { SqliteCampusStore{db.path}.load({fresh.admin, fresh.guard}); }));
    });
    tryRun("atomic", [] {
        Populated p; TempDb db;
        SqliteCampusStore store{db.path};
        store.save(takeSnapshot(*p.w.drivers, p.w.counter));
        auto clone = std::make_shared<Student>(5000, "Clone", "sara", "clone-pass1", "010", "20249999", "p.jpg");   // same username
        p.w.drivers->add(clone);
        CHECK("R28 saving broken data fails", throwsType<StorageError>([&] { store.save(takeSnapshot(*p.w.drivers, p.w.counter)); }));
        World fresh;
        auto snap = store.load({fresh.admin, fresh.guard});
        CHECK("R29 the earlier good save is still intact", snap.drivers.size() == 2);
    });
    tryRun("file-mode", [] {
        TempDb db;
        SqliteCampusStore store{db.path};
        struct stat st{};
        CHECK("R30 the database file is private to its owner", ::stat(db.path.c_str(), &st) == 0 && (st.st_mode & 077) == 0);
    });
    tryRun("ids", [] {
        Populated p; TempDb db;
        SqliteCampusStore{db.path}.save(takeSnapshot(*p.w.drivers, p.w.counter));
        World fresh;
        auto snap = SqliteCampusStore{db.path}.load({fresh.admin, fresh.guard});
        int top = 0; for (const auto& d : snap.drivers) top = std::max(top, d->userId());
        CHECK("R31 the highest saved user id is reported", snap.highestUserId == top && top >= config::firstDriverId);
    });

    std::cout << (failures ? "\nFAILURES: " : "\nALL PASS: ") << failures << "\n";
    return failures ? 1 : 0;
}
