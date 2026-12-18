// Point 2, part B: second vehicle (FR50-52), parking zones and slots (FR27-31, 61, 62, 74-76),
// authorized guests (FR25, 63-67, 80), guard checks (FR10, 36, 40, 58). Written first (RED).
#include "test_world.h"
using namespace campus;
using testing_support::World;

static int failures = 0;
#define CHECK(name, cond) do { bool ok_ = (cond); std::cout << (ok_ ? "PASS " : "FAIL ") << name << "\n"; if (!ok_) ++failures; } while (0)
static void tryRun(const char* name, const std::function<void()>& body) {
    try { body(); } catch (const std::exception& e) { std::cout << "FAIL " << name << " threw: " << e.what() << "\n"; ++failures; }
}
template <class F> static bool refused(F&& f) {
    try { f(); } catch (const BusinessRuleError&) { return true; } catch (...) { return false; }
    return false;
}
static bool has(const std::string& text, const std::string& word) { return text.find(word) != std::string::npos; }

static std::shared_ptr<Student> student(World& w, const std::string& username = "sara", const std::string& uid = "20240001",
                                        const std::string& plate = "ABC 1") {
    w.uni->addRecord(uid, DriverCategory::Student);
    FormData f = w.student(username);
    f["university_id"] = uid;
    f["license_plate"] = plate;
    auto s = std::dynamic_pointer_cast<Student>(w.accounts->registerDriver(DriverCategory::Student, f));
    w.admin->reviewVehicleRequest(*s->vehicles().front());
    return s;
}
static std::shared_ptr<Professor> professor(World& w) {
    w.uni->addRecord("P100", DriverCategory::Professor);
    FormData f{{"full_name", "Dr Omar"}, {"phone_number", "011"}, {"username", "omar"}, {"password", "omar-pass1"},
               {"university_id", "P100"}, {"national_id", "28001011234567"}, {"department", "Engineering"},
               {"license_plate", "PRF 1"}, {"license_proof", "p.jpg"}};
    auto p = std::dynamic_pointer_cast<Professor>(w.accounts->registerDriver(DriverCategory::Professor, f));
    w.admin->reviewVehicleRequest(*p->vehicles().front());
    return p;
}

int main() {
    // ---------- second vehicle ----------
    tryRun("second-vehicle", [] {
        World w; w.admin->login("admin01", "admin-pass1");
        auto sara = student(w); sara->login("sara", "sara-pass1");
        VehicleController vc{w.vhv};
        auto car = vc.requestSecond(*sara, "XYZ 9", "proof2.jpg");
        CHECK("V1 a second car request is pending", car && car->registrationStatus() == VehicleStatus::Pending);
        CHECK("V2 the admin accepts it", vc.decide(*w.admin, *sara, *car, true) && car->isApproved());
        CHECK("V3 the driver now has two cars with different plates",
              sara->vehicles().size() == 2 && sara->vehicles()[0]->getLicensePlate() != sara->vehicles()[1]->getLicensePlate());
        bool told = false;
        for (const auto& n : sara->notifications()) told = told || has(n.message(), "XYZ-9");
        CHECK("V4 the driver is told about the decision", told);
        CHECK("V5 a third car is refused", vc.requestSecond(*sara, "THR 3", "p3.jpg") == nullptr);
    });
    tryRun("second-vehicle-decline", [] {
        World w; w.admin->login("admin01", "admin-pass1");
        auto sara = student(w); sara->login("sara", "sara-pass1");
        VehicleController vc{w.vhv};
        auto car = vc.requestSecond(*sara, "XYZ 9", "proof2.jpg");
        vc.decide(*w.admin, *sara, *car, false);
        CHECK("V6 a declined car is rejected", car->registrationStatus() == VehicleStatus::Rejected);
        CHECK("V7 after a decline the driver can ask again", vc.requestSecond(*sara, "XYZ 8", "proof3.jpg") != nullptr);
    });
    tryRun("second-vehicle-rules", [] {
        World w; w.admin->login("admin01", "admin-pass1");
        auto sara = student(w); sara->login("sara", "sara-pass1");
        VehicleController vc{w.vhv};
        CHECK("V8 the same plate cannot be added twice", vc.requestSecond(*sara, "abc 1", "p.jpg") == nullptr);
        CHECK("V9 a request needs license proof", vc.requestSecond(*sara, "NEW 1", "") == nullptr);
    });

    // ---------- zones and slots ----------
    tryRun("zones", [] {
        World w; w.admin->login("admin01", "admin-pass1");
        ParkingController pc{w.kv, w.counter};
        auto zone = pc.configureZone(*w.admin, "Zone A", 3, DriverCategory::General, {"Engineering"});
        CHECK("S1 the admin defines a zone with capacity and buildings", zone && zone->slots().size() == 3 && zone->nearbyBuildings().size() == 1);
        CHECK("S2 the zone is registered", ParkingZone::all().size() == 1);
        w.admin->logout();
        CHECK("S3 defining a zone needs a login", pc.configureZone(*w.admin, "Zone B", 2, DriverCategory::General, {}) == nullptr);
    });
    tryRun("designate", [] {
        World w; w.admin->login("admin01", "admin-pass1");
        auto sara = student(w); sara->login("sara", "sara-pass1");
        auto omar = professor(w); omar->login("omar", "omar-pass1");
        ParkingController pc{w.kv, w.counter};
        auto zone = pc.configureZone(*w.admin, "Prof Row", 2, DriverCategory::General, {});
        pc.designate(*w.admin, *zone, DriverCategory::Professor);
        CHECK("S4 a professor-only zone is hidden from students", pc.freeSlots(*sara).empty());
        CHECK("S5 a professor sees it", pc.freeSlots(*omar).size() == 2);
    });
    tryRun("full", [] {
        World w; w.admin->login("admin01", "admin-pass1");
        auto sara = student(w); sara->login("sara", "sara-pass1");
        ParkingController pc{w.kv, w.counter};
        auto zone = pc.configureZone(*w.admin, "Zone A", 2, DriverCategory::General, {});
        for (const auto& s : zone->slots()) pc.cameraUpdate(s->slotId(), true);
        w.sink.str("");
        CHECK("S6 camera data fills the zone: nothing free", pc.freeSlots(*sara).empty());
        CHECK("S7 the app says all slots are occupied", has(w.sink.str(), "occupied"));
        pc.cameraUpdate(zone->slots()[0]->slotId(), false);
        CHECK("S8 a slot freed by the camera shows up", pc.freeSlots(*sara).size() == 1);
        CHECK("S9 an unknown slot id is refused", !pc.cameraUpdate(99999, true));
    });
    tryRun("closest", [] {
        World w; w.admin->login("admin01", "admin-pass1");
        auto sara = student(w); sara->login("sara", "sara-pass1");
        ParkingController pc{w.kv, w.counter};
        auto far = pc.configureZone(*w.admin, "Far", 4, DriverCategory::General, {"Library"});
        auto near = pc.configureZone(*w.admin, "Near", 4, DriverCategory::General, {"Science"});
        auto slot = pc.closestSlot(*sara, "Science");
        CHECK("S10 the closest slot is in the zone near the building", slot && slot->location().rfind("Near", 0) == 0);
        auto other = pc.closestSlot(*sara, "Nowhere");
        CHECK("S11 with no zone nearby, any free slot is offered", other != nullptr);
    });
    tryRun("professor-priority", [] {
        World w; w.admin->login("admin01", "admin-pass1");
        auto sara = student(w); sara->login("sara", "sara-pass1");
        auto omar = professor(w); omar->login("omar", "omar-pass1");
        ParkingController pc{w.kv, w.counter};
        auto zone = pc.configureZone(*w.admin, "Eng", 3, DriverCategory::General, {"Engineering"});
        CHECK("S12 a student can still park while the zone has spare slots", pc.freeSlots(*sara).size() == 1);
        pc.cameraUpdate(zone->slots()[0]->slotId(), true);
        CHECK("S13 the last slots near the building are kept for professors", pc.freeSlots(*sara).empty());
        CHECK("S14 a professor still gets them", pc.freeSlots(*omar).size() == 2);
    });
    tryRun("reports", [] {
        World w; w.admin->login("admin01", "admin-pass1"); w.guard->login("guard01", "guard-pass1");
        auto sara = student(w); sara->login("sara", "sara-pass1");
        ParkingController pc{w.kv, w.counter};
        pc.configureZone(*w.admin, "Zone A", 2, DriverCategory::General, {});
        CHECK("S15 the admin sends the occupancy report to the guard", pc.sendOccupancyReport(*w.admin, *w.guard) && w.guard->reports().size() == 1);
        CHECK("S16 the report names the zone", has(w.guard->reports().front()->getContent(), "Zone A"));
        ViolationController vc{w.xv, w.drivers};
        auto v = vc.report(*w.guard, "ABC 1", "double parking", "cam-77.mp4");
        vc.review(*w.admin, *v, true, Money{100});
        auto report = pc.violationReport(*w.admin);
        CHECK("S17 the violation report lists the camera proof", report && has(report->getContent(), "cam-77.mp4"));
    });

    // ---------- guard and gate details ----------
    tryRun("distance", [] {
        World w; w.guard->login("guard01", "guard-pass1"); w.admin->login("admin01", "admin-pass1");
        auto sara = student(w); sara->login("sara", "sara-pass1");
        PermitController pc{w.pv};
        pc.payOnline(*sara, *pc.review(*w.admin, *pc.apply(*sara, PermitDuration::Semester)));
        GateController gc{w.gv, w.counter, w.entry, w.exit, w.clock};
        CHECK("D1 no QR code when the driver is 300 m away", gc.requestQR(*sara, 300) == nullptr);
        CHECK("D2 a QR code at 150 m", gc.requestQR(*sara, 150) != nullptr);
    });
    tryRun("scan-details", [] {
        World w; w.guard->login("guard01", "guard-pass1"); w.admin->login("admin01", "admin-pass1");
        auto sara = student(w); sara->login("sara", "sara-pass1");
        PermitController pc{w.pv};
        pc.payOnline(*sara, *pc.review(*w.admin, *pc.apply(*sara, PermitDuration::Semester)));
        GateController gc{w.gv, w.counter, w.entry, w.exit, w.clock};
        auto qr = gc.requestQR(*sara);
        w.sink.str("");
        gc.scan(*w.guard, *sara, *qr);
        CHECK("D3 the guard sees the driver's name and plate after a scan", has(w.sink.str(), "Sara") && has(w.sink.str(), "ABC-1"));
    });
    tryRun("violation-details", [] {
        World w; w.admin->login("admin01", "admin-pass1"); w.guard->login("guard01", "guard-pass1");
        auto sara = student(w); sara->login("sara", "sara-pass1");
        ViolationController vc{w.xv, w.drivers};
        auto v1 = vc.report(*w.guard, "ABC 1", "double parking", "c1.mp4");
        vc.review(*w.admin, *v1, true, Money{100});
        w.sink.str("");
        vc.report(*w.guard, "ABC 1", "blocking gate", "c2.mp4");
        CHECK("D4 the request shows the car and the time", has(w.sink.str(), "ABC-1") && has(w.sink.str(), "Time:"));
        CHECK("D5 the request says the driver has past violations", has(w.sink.str(), "past violations: yes"));
    });
    tryRun("university-lookup", [] {
        World w;
        auto g = std::make_shared<SecurityGuard>(9, "G2", "guard02", "guard-pass2", "E9", w.counter, w.drivers, w.uni);
        g->login("guard02", "guard-pass2");
        CHECK("D6 the guard can confirm a student in the university database", g->lookUpUniversityRecord("20240001") == DriverCategory::Student);
        CHECK("D7 an unknown ID gives nothing", !g->lookUpUniversityRecord("nobody").has_value());
    });

    // ---------- authorized guests ----------
    tryRun("guest", [] {
        World w; w.admin->login("admin01", "admin-pass1"); w.guard->login("guard01", "guard-pass1");
        GuestController gc{w.guv, w.counter, w.entry, w.exit};
        auto guest = std::make_shared<AuthorizedGuest>("Kareem", "29001011234567", "kareem.jpg");
        auto permit = gc.issue(*w.admin, *guest, "Building works", 1);
        CHECK("G1 the guest permit id has 10 digits", permit && permit->permitId().size() == 10 &&
              permit->permitId().find_first_not_of("0123456789") == std::string::npos);
        CHECK("G2 the permit keeps the reason", permit->getVisitReason() == "Building works");
        CHECK("G3 an unannounced guest is refused", !gc.enter(*w.guard, "29001011234567", "GST 1"));
        CHECK("G4 the admin sends the guest to the guard", gc.sendToGuard(*w.admin, guest, *w.guard));
        const int before = w.counter->getFreeSlotCount();
        w.sink.str("");
        CHECK("G5 the guard records the ID and lets the guest in", gc.enter(*w.guard, "29001011234567", "GST 1"));
        CHECK("G6 entry lowers the counter by one", w.counter->getFreeSlotCount() == before - 1);
        CHECK("G7 the guard sees the guest's ID and photo", has(w.sink.str(), "29001011234567") && has(w.sink.str(), "kareem.jpg"));
        CHECK("G8 a second car is refused when the limit is one", !gc.enter(*w.guard, "29001011234567", "GST 2"));
        CHECK("G9 the guest leaves and the counter goes back up", gc.exit(*w.guard, "29001011234567", "GST 1") && w.counter->getFreeSlotCount() == before);
        CHECK("G10 leaving twice is refused", !gc.exit(*w.guard, "29001011234567", "GST 1"));
    });
    tryRun("guest-new-permit", [] {
        World w; w.admin->login("admin01", "admin-pass1"); w.guard->login("guard01", "guard-pass1");
        GuestController gc{w.guv, w.counter, w.entry, w.exit};
        auto guest = std::make_shared<AuthorizedGuest>("Kareem", "29001011234567");
        auto first = gc.issue(*w.admin, *guest, "Visit", 1);
        gc.sendToGuard(*w.admin, guest, *w.guard);
        gc.enter(*w.guard, "29001011234567", "GST 1");
        gc.exit(*w.guard, "29001011234567", "GST 1");
        first->revoke();
        gc.issue(*w.admin, *guest, "Second visit", 1);
        CHECK("G13 a new permit starts with a fresh car limit", gc.enter(*w.guard, "29001011234567", "GST 2"));
    });
    tryRun("vehicle-decided-twice", [] {
        World w; w.admin->login("admin01", "admin-pass1");
        auto sara = student(w);
        CHECK("V10 a decided car request cannot be reviewed again", refused([&] { w.admin->reviewVehicleRequest(*sara->vehicles().front()); }));
    });
    tryRun("guest-full", [] {
        World w; w.admin->login("admin01", "admin-pass1"); w.guard->login("guard01", "guard-pass1");
        GuestController gc{w.guv, w.counter, w.entry, w.exit};
        auto guest = std::make_shared<AuthorizedGuest>("Kareem", "29001011234567");
        gc.issue(*w.admin, *guest, "Visit", 2);
        gc.sendToGuard(*w.admin, guest, *w.guard);
        while (w.counter->getFreeSlotCount() > 0) w.counter->decrease();
        CHECK("G11 no entry when the campus is full", !gc.enter(*w.guard, "29001011234567", "GST 1"));
    });
    tryRun("guest-suspended", [] {
        World w; w.admin->login("admin01", "admin-pass1"); w.guard->login("guard01", "guard-pass1");
        GuestController gc{w.guv, w.counter, w.entry, w.exit};
        auto guest = std::make_shared<AuthorizedGuest>("Kareem", "29001011234567");
        auto permit = gc.issue(*w.admin, *guest, "Visit", 1);
        gc.sendToGuard(*w.admin, guest, *w.guard);
        permit->suspend();
        CHECK("G12 a suspended guest permit is refused", !gc.enter(*w.guard, "29001011234567", "GST 1"));
    });

    std::cout << (failures ? "\nFAILURES: " : "\nALL PASS: ") << failures << "\n";
    return failures ? 1 : 0;
}
