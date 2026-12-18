// Point 5: automated acceptance tests. One test per AT-xx of the Phase 2 "Section 10: Acceptance Tests Plan",
// using the test data of that plan (Sara Ahmed, Youssef Adel, Dr. Omar Khaled, Zone A, ...).
// Written before the code that makes them pass (RED first). A line "GAP" marks a point where the Section 10
// text and the Phase 1 rules disagree and the team must decide; GAP lines are listed, never hidden.
#include <type_traits>

#include "test_world.h"
using namespace campus;
using testing_support::World;

static int failures = 0;
static int gaps = 0;
#define CHECK(name, cond) do { bool ok_ = (cond); std::cout << (ok_ ? "PASS " : "FAIL ") << name << "\n"; if (!ok_) ++failures; } while (0)
#define GAP(name, reason) do { std::cout << "GAP  " << name << " -- " << reason << "\n"; ++gaps; } while (0)
static void tryRun(const char* name, const std::function<void()>& body) {
    try { body(); } catch (const std::exception& e) { std::cout << "FAIL " << name << " threw: " << e.what() << "\n"; ++failures; }
}
static bool has(const std::string& text, const std::string& word) { return text.find(word) != std::string::npos; }
template <class F> static bool refused(F&& f) {
    try { f(); } catch (const ParkingError&) { return true; } catch (...) { return false; }
    return false;
}

// ---------- Section 10 test data ----------
static FormData saraForm() {
    return {{"full_name", "Sara Ahmed"}, {"phone_number", "01000000001"}, {"username", "sara"}, {"password", "sara-pass1"},
            {"university_id", "20251001"}, {"license_plate", "ABC-1234"}, {"license_proof", "lic1.jpg"}, {"photo", "sara.jpg"}};
}
static FormData youssefForm() {
    return {{"full_name", "Youssef Adel"}, {"phone_number", "01000000002"}, {"username", "youssef"}, {"password", "youssef-pass1"},
            {"university_id", "20251002"}, {"license_plate", "YSF-3030"}, {"license_proof", "lic2.jpg"}};
}
static FormData omarForm() {
    return {{"full_name", "Dr. Omar Khaled"}, {"phone_number", "01000000003"}, {"username", "omar"}, {"password", "omar-pass1"},
            {"university_id", "30001001"}, {"national_id", "28001011234567"}, {"department", "Engineering"},
            {"license_plate", "OMR-2020"}, {"license_proof", "lic3.jpg"}, {"photo", "omar.jpg"}};
}
static void loadUniversity(World& w) {
    w.uni->addRecord("20251001", DriverCategory::Student, "Sara Ahmed");
    w.uni->addRecord("20251002", DriverCategory::Student, "Youssef Adel");
    w.uni->addRecord("30001001", DriverCategory::Professor, "Dr. Omar Khaled");
}
static std::shared_ptr<Student> makeSara(World& w) {
    auto s = std::dynamic_pointer_cast<Student>(w.accounts->registerDriver(DriverCategory::Student, saraForm()));
    w.admin->reviewVehicleRequest(*s->vehicles().front());
    return s;
}
static std::shared_ptr<Student> makeYoussef(World& w) {
    auto s = std::dynamic_pointer_cast<Student>(w.accounts->registerDriver(DriverCategory::Student, youssefForm()));
    w.admin->reviewVehicleRequest(*s->vehicles().front());
    return s;
}
static std::shared_ptr<Professor> makeOmar(World& w) {
    auto p = std::dynamic_pointer_cast<Professor>(w.accounts->registerDriver(DriverCategory::Professor, omarForm()));
    w.admin->reviewVehicleRequest(*p->vehicles().front());
    return p;
}
// Applies, gets approved, pays: the driver then holds an active permit.
static std::shared_ptr<Permit> activate(World& w, RegisteredDriver& d, PermitDuration dur = PermitDuration::Semester) {
    d.login(d.username(), d.username() + "-pass1");           // every test driver's password is <username>-pass1
    auto app = d.applyForPermit(dur);
    w.admin->reviewPermitApplication(*app);
    auto permit = w.admin->issuePermit(*app);
    if (permit->fee() > Money{}) std::make_shared<Payment>(permit->fee(), PaymentMethod::Card, *permit)->confirm();   // professors' permits are free
    return permit;
}
static World& open(World& w) {
    loadUniversity(w);
    w.admin->login("admin01", "admin-pass1");
    w.guard->login("guard01", "guard-pass1");
    return w;
}
static std::shared_ptr<ParkingZone> zoneWithSlots(int capacity, const std::string& name = "A", bool nearEngineering = true) {
    return std::make_shared<ParkingZone>(name, capacity, DriverCategory::General,
                                         nearEngineering ? std::vector<std::string>{"Engineering"} : std::vector<std::string>{});
}

int main() {
    // AT-01 FR1
    tryRun("AT-01", [] {
        World w; loadUniversity(w);
        auto sara = w.accounts->registerDriver(DriverCategory::Student, saraForm());
        CHECK("AT-01 an account record for Sara Ahmed is created", sara && sara->fullName() == "Sara Ahmed" && w.drivers->findByUniversityId("20251001"));
        CHECK("AT-01 a confirmation message is shown", has(w.sink.str(), "Account created"));
    });
    // AT-02 FR2, FR53
    tryRun("AT-02", [] {
        World w; open(w); auto sara = makeSara(w);
        w.admin->logout(); w.guard->logout();
        auto d = w.accounts->login("sara", "sara-pass1");
        auto a = w.accounts->login("admin01", "admin-pass1");
        auto g = w.accounts->login("guard01", "guard-pass1");
        CHECK("AT-02 driver login accepted", d && d->role() == "Student" && d->isLoggedIn());
        CHECK("AT-02 administrator login accepted", a && a->role() == "Administrator" && a->isLoggedIn());
        CHECK("AT-02 guard login accepted", g && g->role() == "Security Guard" && g->isLoggedIn());
        sara->logout();
        CHECK("AT-02 a wrong password is rejected and no session is created", !w.accounts->login("sara", "wrong-pass1") && !sara->isLoggedIn());
        CHECK("AT-02 an error message is shown", has(w.sink.str(), "Incorrect username or password"));
    });
    // AT-03 FR3, FR4, FR5
    tryRun("AT-03", [] {
        World w; loadUniversity(w);
        auto sara = w.accounts->registerDriver(DriverCategory::Student, saraForm());
        auto omar = w.accounts->registerDriver(DriverCategory::Professor, omarForm());
        CHECK("AT-03 student: photo, plate and university ID are accepted",
              sara && sara->photo() == "sara.jpg" && !sara->vehicles().empty() && sara->universityId() == "20251001");
        CHECK("AT-03 professor: photo, plate and university ID are accepted",
              omar && omar->photo() == "omar.jpg" && !omar->vehicles().empty() && omar->universityId() == "30001001");
    });
    // AT-04 FR6, FR7
    tryRun("AT-04", [] {
        World w; loadUniversity(w);
        FormData wrong = saraForm(); wrong["full_name"] = "Mona Ali"; wrong["username"] = "mona";
        auto mona = w.accounts->registerDriver(DriverCategory::Student, wrong);
        CHECK("AT-04 B a name that does not match the university record is not activated", mona == nullptr && w.drivers->all().empty());
        CHECK("AT-04 B the user is told the information does not match", has(w.sink.str(), "does not match"));
        w.sink.str("");
        auto sara = w.accounts->registerDriver(DriverCategory::Student, saraForm());
        CHECK("AT-04 A matching data passes validation and the account is activated", sara && sara->accountStatus() == AccountStatus::Active);
    });
    // AT-05 FR8, FR9
    tryRun("AT-05", [] {
        World w; loadUniversity(w);
        // The car is no longer asked for at sign-up (it is asked for with the permit), so the "missing field" case uses the phone number.
        FormData noPhone = saraForm(); noPhone["phone_number"] = "";
        CHECK("AT-05 A a missing phone number is rejected", w.accounts->registerDriver(DriverCategory::Student, noPhone) == nullptr);
        CHECK("AT-05 A the message says the phone number is required", has(w.sink.str(), "phone number") && has(w.sink.str(), "required"));
        CHECK("AT-05 A no account is created", w.drivers->all().empty());
        {
            World w2; loadUniversity(w2);
            FormData noPlate = saraForm(); noPlate["license_plate"] = "";
            const auto noCar = w2.accounts->registerDriver(DriverCategory::Student, noPlate);
            CHECK("AT-05 A a missing plate no longer blocks sign-up: the account starts with no car", noCar && noCar->vehicles().empty());
        }
        w.accounts->registerDriver(DriverCategory::Student, saraForm());
        w.sink.str("");
        FormData again = saraForm(); again["username"] = "sara2";
        CHECK("AT-05 B a second registration with the same ID is rejected", w.accounts->registerDriver(DriverCategory::Student, again) == nullptr);
        CHECK("AT-05 B the message says the ID is already registered", has(w.sink.str(), "already registered"));
        CHECK("AT-05 B the ID still has exactly one account", w.drivers->all().size() == 1);
    });
    // AT-06 FR10, FR55
    tryRun("AT-06", [] {
        World w; open(w); auto sara = makeSara(w); activate(w, *sara); sara->login("sara", "sara-pass1");
        w.counter = std::make_shared<CampusParking>(5);
        GateController gc{w.gv, w.counter, w.entry, w.exit, w.clock};
        auto qr = gc.requestQR(*sara, 150);
        CHECK("AT-06 A at 150 m a QR code appears", qr != nullptr);
        auto guard = std::make_shared<SecurityGuard>(5, "G2", "guard02", "guard-pass2", "E5", w.counter, w.drivers);
        guard->login("guard02", "guard-pass2");
        CHECK("AT-06 A the first scan is accepted", qr && gc.scan(*guard, *sara, *qr));
        CHECK("AT-06 A the second scan of the same QR is rejected", qr && !gc.scan(*guard, *sara, *qr));
        sara->setInside(false);
        CHECK("AT-06 B at 250 m no QR code is generated", gc.requestQR(*sara, 250) == nullptr);
    });
    // AT-07 FR11, FR31
    tryRun("AT-07", [] {
        World w; open(w); auto sara = makeSara(w); activate(w, *sara); sara->login("sara", "sara-pass1");
        auto full = std::make_shared<CampusParking>(1);
        auto g2 = std::make_shared<SecurityGuard>(5, "G2", "guard02", "guard-pass2", "E5", full, w.drivers);
        g2->login("guard02", "guard-pass2");
        Vehicle filler{"FIL-001", "", VehicleStatus::Approved};
        g2->authorizeEntry(filler, *w.entry);                            // the last free slot is taken: 0 free
        GateController gc{w.gv, full, w.entry, w.exit, w.clock};
        CHECK("AT-07 the free-slot count is 0", full->getFreeSlotCount() == 0);
        CHECK("AT-07 no QR code is issued", gc.requestQR(*sara, 150) == nullptr);
        CHECK("AT-07 the app shows a 'no free slots' notification", sara->hasNotification("No free slots: no entry QR code was created."));
        CHECK("AT-07 the screen says all slots are occupied", has(w.sink.str(), "all slots are occupied"));
    });
    // AT-08 FR12
    tryRun("AT-08", [] {
        World w; open(w); auto sara = makeSara(w);
        auto v = std::make_shared<Violation>(*sara, sara->vehicles().front(), "parked in a reserved slot", "cam3_1105.jpg");
        w.admin->reviewViolation(*v, true, Money::fromPiasters(10000));
        bool full = false;
        for (const auto& n : sara->notifications())
            full = full || (has(n.message(), "#" + std::to_string(v->violationId())) && has(n.message(), "parked in a reserved slot") &&
                            has(n.message(), formatDate(v->violationDate())));
        CHECK("AT-08 Sara is notified with the violation number, the reason and the date", full);
    });
    // AT-09 FR13
    tryRun("AT-09", [] {
        World w; open(w); auto sara = makeSara(w); auto youssef = makeYoussef(w);
        auto ps = activate(w, *sara, PermitDuration::Monthly);
        auto py = activate(w, *youssef, PermitDuration::Annual);
        const TimePoint checkDay = ps->expiryDate() - Days{7};
        const int sent = w.admin->warnExpiringPermits(w.drivers->all(), checkDay, 7);
        CHECK("AT-09 Sara is told her permit expires in 7 days", sara->hasNotification("Your permit " + ps->permitId() + " expires on " + formatDate(ps->expiryDate()) + "."));
        CHECK("AT-09 Youssef (30 days or more left) gets no expiry warning", !youssef->hasNotification("Your permit " + py->permitId() + " expires on " + formatDate(py->expiryDate()) + ".") && sent == 1);
        (void)py;
    });
    // AT-10 FR14, FR49
    tryRun("AT-10", [] {
        World w; open(w); auto sara = makeSara(w); auto omar = makeOmar(w);
        auto ps = activate(w, *sara); auto po = activate(w, *omar, PermitDuration::Annual);
        w.admin->announce(*sara, "Gate B closed on Sunday");
        w.admin->suspendPermit(*ps); w.admin->revokePermit(*po);
        CHECK("AT-10 Sara receives the update", sara->hasNotification("Gate B closed on Sunday"));
        CHECK("AT-10 Sara receives 'permit suspended'", sara->hasNotification("Your permit " + ps->permitId() + " has been suspended."));
        CHECK("AT-10 Dr. Omar receives 'permit revoked'", omar->hasNotification("Your permit " + po->permitId() + " has been revoked."));
    });
    // AT-11 FR15-FR19
    tryRun("AT-11", [] {
        World w; open(w); auto sara = makeSara(w);
        sara->login("sara", "sara-pass1");
        auto app = sara->applyForPermit(PermitDuration::Semester); w.admin->reviewPermitApplication(*app);
        auto permit = w.admin->issuePermit(*app);
        const Money due = permit->fee();
        PermitController pc{w.pv};
        sara->login("sara", "sara-pass1");
        CHECK("AT-11 all three gateways exist: Paymob, Fawry, Vodafone Cash",
              gatewayName(PaymentMethod::Card) == "Paymob" && gatewayName(PaymentMethod::Fawry) == "Fawry" &&
              has(gatewayName(PaymentMethod::OnlineWallet), "Vodafone Cash"));
        Payment failed{due, PaymentMethod::Fawry, *permit};                         // the provider never confirms
        CHECK("AT-11 after a failed confirmation the due stays unpaid", permit->status() == PermitStatus::Pending && !permit->payment());
        CHECK("AT-11 the amount sent to the provider equals the due amount", failed.getAmount() == due);
        CHECK("AT-11 a successful online payment marks the permit paid", pc.payOnline(*sara, *permit, PaymentMethod::OnlineWallet) &&
              permit->status() == PermitStatus::Active && permit->payment()->getAmount() == due);
        auto v = std::make_shared<Violation>(*sara, sara->vehicles().front(), "blocking the gate");
        w.admin->reviewViolation(*v, true, Money::fromPiasters(10000));
        ViolationController vc{w.xv, w.drivers};
        CHECK("AT-11 a violation can be paid by card (Paymob)", vc.payFine(*sara, *v, PaymentMethod::Card) && v->isPaid());
        auto v2 = std::make_shared<Violation>(*sara, sara->vehicles().front(), "double parking");
        w.admin->reviewViolation(*v2, true, Money::fromPiasters(10000));
        CHECK("AT-11 a violation can be paid by Fawry", vc.payFine(*sara, *v2, PaymentMethod::Fawry) && v2->isPaid());
    });
    // AT-12 FR20-FR22
    tryRun("AT-12", [] {
        World w; open(w); auto sara = makeSara(w); auto omar = makeOmar(w);
        auto ps = activate(w, *sara); auto po = activate(w, *omar, PermitDuration::Annual);
        CHECK("AT-12 the Student Semester permit is Issued (active)", ps->status() == PermitStatus::Active);
        w.admin->suspendPermit(*ps); w.admin->revokePermit(*po);
        CHECK("AT-12 the statuses become Suspended and Revoked", ps->status() == PermitStatus::Suspended && po->status() == PermitStatus::Revoked);
        GateController gc{w.gv, w.counter, w.entry, w.exit, w.clock};
        sara->login("sara", "sara-pass1"); omar->login("omar", "omar-pass1");
        CHECK("AT-12 a suspended permit gives no QR code", gc.requestQR(*sara, 100) == nullptr);
        CHECK("AT-12 a revoked permit gives no QR code", gc.requestQR(*omar, 100) == nullptr);
    });
    // AT-13 FR23, FR24, FR40, FR71, FR72
    tryRun("AT-13", [] {
        World w; open(w); auto sara = makeSara(w);
        w.uni->addRecord("20259999", DriverCategory::Student, "Nour Hassan");
        FormData nf = saraForm(); nf["full_name"] = "Nour Hassan"; nf["username"] = "nour"; nf["university_id"] = "20259999"; nf["license_plate"] = "XYZ-5678";
        auto nour = w.accounts->registerDriver(DriverCategory::Student, nf);
        ViolationController vc{w.xv, w.drivers};
        auto v1 = vc.report(*w.guard, "ABC-1234", "parked in a reserved slot", "cam3_1105.jpg");
        auto v2 = vc.report(*w.guard, "XYZ-5678", "blocking a lane", "cam1_0930.jpg");
        CHECK("AT-13 the administrator sees each request with its camera proof", v1 && v2 && has(w.sink.str(), "cam3_1105.jpg") && has(w.sink.str(), "cam1_0930.jpg"));
        vc.review(*w.admin, *v1, true, Money::fromPiasters(10000));
        vc.review(*w.admin, *v2, false);
        CHECK("AT-13 V1 is sent to the driver's app", sara->viewViolations().size() == 1 && !sara->notifications().empty());
        CHECK("AT-13 V2 causes no notification and no fine", nour && nour->viewViolations().empty() && nour->notifications().size() <= 1 &&
              v2->fineAmount() == Money{});
    });
    // AT-14 FR25, FR63, FR65
    tryRun("AT-14", [] {
        World w; open(w);
        auto g1 = std::make_shared<AuthorizedGuest>("Mahmoud Ali", "29001011234567", "guest.jpg");
        auto g2 = std::make_shared<AuthorizedGuest>("Other Guest", "29001011234568", "g2.jpg");
        GuestController gc{w.guv, w.counter, w.entry, w.exit};
        auto p1 = gc.issue(*w.admin, *g1, "building maintenance", 1);
        auto p2 = gc.issue(*w.admin, *g2, "building maintenance", 1);
        gc.sendToGuard(*w.admin, g1, *w.guard);
        auto digits = [](const std::string& s) { return s.size() == 10 && s.find_first_not_of("0123456789") == std::string::npos; };
        CHECK("AT-14 the permit ID is a 10-digit number", p1 && digits(p1->permitId()));
        CHECK("AT-14 the visit reason is stored", p1 && p1->getVisitReason() == "building maintenance");
        CHECK("AT-14 the guard's terminal has the permission before the guest arrives", w.guard->findAuthorizedGuest("29001011234567") != nullptr);
        CHECK("AT-14 two permit IDs are different", p1 && p2 && p1->permitId() != p2->permitId());
    });
    // AT-15 FR26
    tryRun("AT-15", [] {
        World w; open(w); auto sara = makeSara(w);
        sara->login("sara", "sara-pass1");
        auto app = sara->applyForPermit(PermitDuration::Semester); w.admin->reviewPermitApplication(*app);
        auto permit = w.admin->issuePermit(*app);
        PermitController pc{w.pv};
        pc.payFaceToFace(*w.admin, *permit);
        CHECK("AT-15 the due is cleared", permit->status() == PermitStatus::Active);
        CHECK("AT-15 the record shows the amount and the type offline (cash)", permit->payment() && permit->payment()->getAmount() == permit->fee() &&
              permit->payment()->getMethod() == PaymentMethod::Cash);
        bool logged = false;
        for (const auto& e : w.admin->viewAuditLog()) logged = logged || (e->actor().username() == "admin01" && has(e->action(), "offline payment"));
        CHECK("AT-15 the administrator and the time are recorded", logged && permit->payment()->paymentDate() <= now() + Days{1});
    });
    // AT-16 FR27, FR61
    tryRun("AT-16", [] {
        World w; open(w);
        ParkingController pc{w.kv, w.counter};
        auto zone = pc.configureZone(*w.admin, "Zone A", 100, DriverCategory::Student, {"Engineering"});
        w.admin->logout(); w.admin->login("admin01", "admin-pass1");
        bool found = false;
        for (const auto& z : ParkingZone::all()) found = found || (z->zoneName() == "Zone A" && z->capacity() == 100 && z->nearbyBuildings().front() == "Engineering");
        CHECK("AT-16 Zone A keeps its capacity and building after the administrator logs out and in", zone && found);
        CHECK("AT-16 the zone is available for slot tracking", zone && zone->slots().size() == 100);
        GAP("AT-16 60/30/5/5 slot categories inside one zone", "the model gives a zone ONE category (FR27); per-slot categories are not modelled. Team decision needed");
    });

    // AT-17 FR28, FR30
    tryRun("AT-17", [] {
        World w; open(w); auto sara = makeSara(w);
        auto zone = zoneWithSlots(10); zone->registerSelf();
        ParkingController pc{w.kv, w.counter};
        for (int i = 4; i < 10; ++i) pc.cameraUpdate(zone->slots()[static_cast<std::size_t>(i)]->slotId(), true);
        auto free1 = ParkingZone::all().front()->slots();
        int n = 0; for (const auto& s : zone->slots()) if (!s->isOccupied()) ++n;
        CHECK("AT-17 the camera feed shows 4 free slots (A-1 to A-4)", n == 4);
        sara->login("sara", "sara-pass1");
        w.sink.str("");
        pc.freeSlots(*sara);
        CHECK("AT-17 the app lists the free slots with their locations (a student sees A-1 and A-2)", has(w.sink.str(), "Free: A-1") && has(w.sink.str(), "Free: A-2"));
        GAP("AT-17 the plan lists A-1 to A-4 for Sara", "2 slots of a zone near a building are reserved for professors (Phase 1), so a student sees only A-1 and A-2 when 4 are free. Fix the plan or the rule");
        pc.cameraUpdate(zone->slots()[1]->slotId(), true);
        int m = 0; for (const auto& s : zone->slots()) if (!s->isOccupied()) ++m;
        CHECK("AT-17 after the update 3 slots are free and A-2 is occupied", m == 3 && zone->slots()[1]->isOccupied());
        (void)free1;
    });
    // AT-18 FR29, FR62
    tryRun("AT-18", [] {
        World w; open(w); auto sara = makeSara(w); auto omar = makeOmar(w);
        auto a = zoneWithSlots(1, "A", true); a->registerSelf();
        auto c = zoneWithSlots(5, "C", false); c->registerSelf();
        ParkingController pc{w.kv, w.counter};
        sara->login("sara", "sara-pass1"); omar->login("omar", "omar-pass1");
        auto omarSlot = pc.closestSlot(*omar, "Engineering");
        auto saraSlot = pc.closestSlot(*sara, "Engineering");
        CHECK("AT-18 Dr. Omar is given A-1 near the Engineering building", omarSlot && omarSlot->location() == "A-1");
        CHECK("AT-18 Sara is shown the next closest slot (zone C)", saraSlot && has(saraSlot->location(), "C-"));
    });
    // AT-19 FR32, FR33
    tryRun("AT-19", [] {
        World w; open(w); auto sara = makeSara(w); activate(w, *sara); sara->login("sara", "sara-pass1");
        auto twenty = std::make_shared<CampusParking>(21);
        auto g = std::make_shared<SecurityGuard>(5, "G2", "guard02", "guard-pass2", "E5", twenty, w.drivers);
        g->login("guard02", "guard-pass2");
        Vehicle filler{"FIL-001", "", VehicleStatus::Approved};
        g->authorizeEntry(filler, *w.entry);                              // start at exactly 20 free
        GateController gc{w.gv, twenty, w.entry, w.exit, w.clock};
        CHECK("AT-19 the free-slot count starts at 20", twenty->getFreeSlotCount() == 20);
        auto in = gc.requestQR(*sara, 100); gc.scan(*g, *sara, *in);
        CHECK("AT-19 after entry the count is exactly 19", twenty->getFreeSlotCount() == 19);
        auto out = gc.requestQR(*sara, 100); gc.scan(*g, *sara, *out);
        CHECK("AT-19 after exit the count is exactly 20", twenty->getFreeSlotCount() == 20);
    });
    // AT-20 FR34
    tryRun("AT-20", [] {
        World w; open(w); auto sara = makeSara(w); activate(w, *sara);
        GateController gc{w.gv, w.counter, w.entry, w.exit, w.clock};
        const int before = w.counter->getFreeSlotCount();
        CHECK("AT-20 the guard opens the gate by hand", gc.manualAccess(*w.guard, *sara, true) && w.entry->isOpen());
        CHECK("AT-20 the counter changed", w.counter->getFreeSlotCount() == before - 1);
        bool logged = false;
        for (const auto& e : w.admin->viewAuditLog()) logged = logged || (has(e->action(), "manual entry") && has(e->action(), "ABC-1234"));
        CHECK("AT-20 the manual entry is recorded with guard, plate and time", logged);
    });
    // AT-21 FR35
    tryRun("AT-21", [] {
        World w; open(w);
        SimulatedCameraFeed feed{{"cam1", "North gate"}, {"cam2", "Zone A"}, {"cam3", "Library"}};
        ParkingController pc{w.kv, w.counter};
        const auto list = pc.showCameras(*w.guard, feed);
        CHECK("AT-21 the guard sees a list of 3 cameras", list.size() == 3);
        bool all = true;
        for (const auto& c : list) all = all && !pc.openLiveView(*w.guard, feed, c.id).empty();
        CHECK("AT-21 every camera opens a live view", all);
    });
    // AT-22 FR36, FR37
    tryRun("AT-22", [] {
        World w; open(w); auto sara = makeSara(w); activate(w, *sara); sara->login("sara", "sara-pass1");
        GateController gc{w.gv, w.counter, w.entry, w.exit, w.clock};
        auto qr = gc.requestQR(*sara, 100);
        w.sink.str("");
        const bool ok = gc.scan(*w.guard, *sara, *qr, true);
        CHECK("AT-22 the terminal shows photo, name, student ID, plate and phone",
              has(w.sink.str(), "sara.jpg") && has(w.sink.str(), "Sara Ahmed") && has(w.sink.str(), "20251001") &&
              has(w.sink.str(), "ABC-1234") && has(w.sink.str(), "01000000001"));
        CHECK("AT-22 A the guard presses OK: the gate opens", ok && w.entry->isOpen());
        w.entry->closeGate(); sara->setInside(false);
        auto qr2 = gc.requestQR(*sara, 100);
        const bool declined = gc.scan(*w.guard, *sara, *qr2, false);
        CHECK("AT-22 B the guard presses Decline: the gate stays closed", !declined && !w.entry->isOpen());
    });
    // AT-23 FR38, FR39
    tryRun("AT-23", [] {
        World w; open(w);
        auto visitor = std::make_shared<Visitor>("29501011234567");
        ParkingSession s{*visitor, *w.entry, w.clock(), w.clock};
        s.startSession();
        *w.t += std::chrono::minutes{30};
        CHECK("AT-23 the 30-minute fee is 45 EGP", s.calculateVisitorFee() == Money::fromPiasters(4500));
        CHECK("AT-23 exit cannot be authorized before the payment is recorded", refused([&] { s.endSession(w.exit.get()); }));
        auto pay = std::make_shared<Payment>(Money::fromPiasters(4500), PaymentMethod::Cash, s);
        w.guard->recordVisitorPayment(*pay);
        CHECK("AT-23 after the guard records 45 EGP the visitor can exit", !refused([&] { s.endSession(w.exit.get()); }));
    });
    // AT-24 FR41, FR68, FR69
    tryRun("AT-24", [] {
        World w; open(w);
        VisitorController vc{w.vv, w.counter, w.entry, w.exit, w.clock};
        auto s = vc.admit(*w.guard, "29501011234567", {"30001015555555", "30201016666666"}, "DEF-5678");
        CHECK("AT-24 a visitor QR is generated with the entry time and the plate", s && s->qrCode() && s->qrCode()->plate() == "DEF-5678");
        CHECK("AT-24 the QR carries the entry time", s && s->qrCode() && s->qrCode()->generatedAt() <= w.clock() && s->qrCode()->generatedAt() != TimePoint{});
        CHECK("AT-24 all three IDs are stored", s && s->visitor().getIdentityNumber() == "29501011234567" && s->visitor().passengerIds().size() == 2);
        CHECK("AT-24 the QR is sent to the printer", has(w.sink.str(), "Visitor ticket printed"));
        auto s2 = vc.admit(*w.guard, "LIC-99887766", {}, "GHI-1111");
        CHECK("AT-24 a license ID is accepted in place of the national ID", s2 != nullptr);
    });
    // AT-25 FR42, FR43, FR44
    tryRun("AT-25", [] {
        World w; open(w);
        auto fee = [&](int minutes) {
            auto v = std::make_shared<Visitor>("29501011234567");
            ParkingSession s{*v, *w.entry, w.clock(), w.clock};
            s.startSession();
            *w.t += std::chrono::minutes{minutes};
            const Money f = s.calculateVisitorFee();
            *w.t -= std::chrono::minutes{minutes};
            return f;
        };
        CHECK("AT-25 10 min = 0 EGP", fee(10) == Money{});
        CHECK("AT-25 15 min = 0 EGP", fee(15) == Money{});
        CHECK("AT-25 16 min = 30 EGP", fee(16) == Money::fromPiasters(3000));
        CHECK("AT-25 26 min = 45 EGP", fee(26) == Money::fromPiasters(4500));
        CHECK("AT-25 36 min = 60 EGP", fee(36) == Money::fromPiasters(6000));
        CHECK("AT-25 60 min = 90 EGP", fee(60) == Money::fromPiasters(9000));
        // Phase 1 (confirmed by the team): "24 min = 30 EGP, 25 min = 45 EGP". Section 10 says 25 min = 30 and 35 min = 45.
        CHECK("AT-25 Phase 1 rule: 24 min = 30 EGP and 25 min = 45 EGP", fee(24) == Money::fromPiasters(3000) && fee(25) == Money::fromPiasters(4500));
        GAP("AT-25 rows '25 min = 30 EGP' and '35 min = 45 EGP'", "contradict the Phase 1 rule (25 min = 45, 35 min = 60); the code follows Phase 1. Fix Section 10 or the rule");
    });
    // AT-26 FR45, FR46
    tryRun("AT-26", [] {
        World w; open(w); auto sara = makeSara(w); auto youssef = makeYoussef(w);
        PermitController pc{w.pv};
        sara->login("sara", "sara-pass1");
        auto a1 = pc.apply(*sara, PermitDuration::Semester);
        auto a2 = pc.applyInPerson(*w.admin, *youssef, PermitDuration::Semester);
        CHECK("AT-26 two applications are created with status Pending", a1 && a2 && a1->status() == ApplicationStatus::Pending && a2->status() == ApplicationStatus::Pending);
        CHECK("AT-26 one is linked to Sara and one to Youssef", a1 && a2 && &a1->applicant() == sara.get() && &a2->applicant() == youssef.get());
        CHECK("AT-26 Youssef's application shows it was created by the administrator", a2 && a2->createdBy() == "admin01" && a1->createdBy().empty());
    });
    // AT-27 FR47, FR48
    tryRun("AT-27", [] {
        World w; open(w); auto sara = makeSara(w); auto youssef = makeYoussef(w);
        auto ps = activate(w, *sara, PermitDuration::Monthly);
        auto py = activate(w, *youssef, PermitDuration::Monthly);
        PermitController pc{w.pv};
        sara->login("sara", "sara-pass1");
        const TimePoint oldA = ps->expiryDate();
        auto ra = pc.renew(*sara, PermitDuration::Monthly);
        pc.review(*w.admin, *ra);
        CHECK("AT-27 A Sara's renewal is accepted and the expiry moves forward", ra && ps->expiryDate() > oldA);
        const TimePoint oldB = py->expiryDate();
        auto rb = pc.renewInPerson(*w.admin, *youssef, PermitDuration::Monthly);
        pc.review(*w.admin, *rb);
        CHECK("AT-27 B the administrator renews Youssef's permit and the expiry moves forward", rb && py->expiryDate() > oldB);
        World w2; open(w2);
        auto late = makeSara(w2);
        late->addPermit(std::make_shared<Permit>("P-90001", today() - Days{100}, today() - Days{10}, PermitStatus::Active, Money::fromPiasters(100000)));
        late->login("sara", "sara-pass1");
        PermitController pc2{w2.pv};
        CHECK("AT-27 C a driver whose permit already expired cannot renew in the app", pc2.renew(*late, PermitDuration::Monthly) == nullptr);
    });
    // AT-28 FR50-FR52
    tryRun("AT-28", [] {
        World w; open(w); auto sara = makeSara(w); auto youssef = makeYoussef(w);
        sara->login("sara", "sara-pass1"); youssef->login("youssef", "youssef-pass1");
        VehicleController vc{w.vhv};
        auto car = vc.requestSecond(*sara, "GHI-9012", "lic-ghi.jpg");
        vc.decide(*w.admin, *sara, *car, true);
        auto ycar = vc.requestSecond(*youssef, "YSF-4040", "lic-y2.jpg");
        vc.decide(*w.admin, *youssef, *ycar, false);
        CHECK("AT-28 Sara has 2 cars after acceptance", sara->vehicles().size() == 2);
        CHECK("AT-28 Youssef still has 1 approved car", youssef->vehicles().size() == 2 && youssef->vehicles()[1]->registrationStatus() == VehicleStatus::Rejected);
        w.sink.str("");
        CHECK("AT-28 the third car is rejected", vc.requestSecond(*sara, "JKL-3456", "lic-jkl.jpg") == nullptr);
        CHECK("AT-28 the message says the maximum is two vehicles", has(w.sink.str(), "at most two vehicles"));
    });
    // AT-29 FR54
    tryRun("AT-29", [] {
        World w; open(w); auto sara = makeSara(w);
        auto has_ = [](const std::vector<std::string>& menu, const std::string& item) { return std::find(menu.begin(), menu.end(), item) != menu.end(); };
        const auto driverMenu = sara->menuOptions(), adminMenu = w.admin->menuOptions(), guardMenu = w.guard->menuOptions();
        CHECK("AT-29 the driver sees no permit management and no manual gate opening",
              !has_(driverMenu, "Suspend or revoke permits") && !has_(driverMenu, "Authorize entry or exit"));
        CHECK("AT-29 the administrator sees no manual gate opening", !has_(adminMenu, "Authorize entry or exit"));
        CHECK("AT-29 the guard sees no permit issuing", !has_(guardMenu, "Review permit applications") && !has_(guardMenu, "Suspend or revoke permits"));
        static_assert(!std::is_convertible<Student&, Administrator&>::value, "a driver is not an administrator");
        static_assert(!std::is_convertible<SecurityGuard&, Administrator&>::value, "a guard is not an administrator");
        static_assert(!std::is_convertible<Administrator&, SecurityGuard&>::value, "an administrator is not a guard");
        w.admin->logout();
        CHECK("AT-29 a staff member who is not logged in is blocked", refused([&] { w.admin->suspendPermit(*activate(w, *sara)); }));
    });
    // AT-30 FR56, FR57, FR58
    tryRun("AT-30", [] {
        World w; open(w); auto sara = makeSara(w); activate(w, *sara); sara->login("sara", "sara-pass1");
        GateController gc{w.gv, w.counter, w.entry, w.exit, w.clock};
        auto qr = gc.requestQR(*sara, 100); gc.scan(*w.guard, *sara, *qr);
        sara->setInside(false);
        w.sink.str("");
        CHECK("AT-30 A an already used QR alerts the guard", !gc.scan(*w.guard, *sara, *qr) && has(w.sink.str(), "Invalid code"));
        CHECK("AT-30 A the guard finds Sara's record by university ID", w.guard->searchDriver("20251001") == sara);
        CHECK("AT-30 A the guard finds Sara's record by name", w.guard->searchDriverByName("Sara Ahmed") == sara);
        const auto record = w.guard->lookUpUniversityRecord("20251001");
        CHECK("AT-30 B the university lookup confirms an active student", record && *record == DriverCategory::Student && sara->accountStatus() == AccountStatus::Active);
    });
    // AT-31 FR59, FR60
    tryRun("AT-31", [] {
        World w; open(w); auto sara = makeSara(w); auto ps = activate(w, *sara);
        GateController gc{w.gv, w.counter, w.entry, w.exit, w.clock};
        gc.manualAccess(*w.guard, *sara, true);
        w.guard->correctPlate(*sara, *sara->vehicles().front(), "MNO-7788");
        w.admin->suspendPermit(*ps);
        CHECK("AT-31 Sara's plate is MNO-7788", sara->vehicles().front()->getLicensePlate() == "MNO-7788");
        int entries = 0; bool oldNew = false, manual = false, susp = false;
        for (const auto& e : w.admin->viewAuditLog()) {
            if (has(e->action(), "plate")) { oldNew = has(e->action(), "ABC-1234") && has(e->action(), "MNO-7788"); ++entries; }
            if (has(e->action(), "manual entry")) { manual = true; ++entries; }
            if (has(e->action(), "suspended permit")) { susp = true; ++entries; }
        }
        CHECK("AT-31 the audit log has the plate edit (old and new value), the manual entry and the suspension", oldNew && manual && susp && entries == 3);
        CHECK("AT-31 each entry has the user and the time", [&] { for (const auto& e : w.admin->viewAuditLog()) if (e->actor().username().empty() || e->performedAt() == TimePoint{}) return false; return true; }());
    });
    // AT-32 FR66
    tryRun("AT-32", [] {
        World w; open(w);
        auto g = std::make_shared<AuthorizedGuest>("Mahmoud Ali", "29001011234567", "guest.jpg");
        CHECK("AT-32 (1) 1 month, 1 vehicle is accepted", !refused([&] { w.admin->issueGuestPermit(*g, "works", 1, 30); }));
        CHECK("AT-32 (2) 2 months, 2 vehicles is accepted", !refused([&] { w.admin->issueGuestPermit(*g, "works", 2, 60); }));
        CHECK("AT-32 (3) 2 months plus 1 day is rejected", refused([&] { w.admin->issueGuestPermit(*g, "works", 1, 61); }));
        CHECK("AT-32 (4) 3 vehicles is rejected", refused([&] { w.admin->issueGuestPermit(*g, "works", 3, 30); }));
        CHECK("AT-32 (5) 0 vehicles is rejected", refused([&] { w.admin->issueGuestPermit(*g, "works", 0, 30); }));
        std::string why;
        try { w.admin->issueGuestPermit(*g, "works", 3, 30); } catch (const ParkingError& e) { why = e.what(); }
        CHECK("AT-32 the message states the violated limit", has(why, "1 to 2 vehicles"));
    });
    // AT-33 FR70, FR73
    tryRun("AT-33", [] {
        World w; open(w); auto sara = makeSara(w);
        auto visitor = std::make_shared<Visitor>("29501011234567");
        ParkingSession s{*visitor, *w.entry, w.clock(), w.clock}; s.startSession();
        sara->login("sara", "sara-pass1");
        auto app = sara->applyForPermit(PermitDuration::Semester); w.admin->reviewPermitApplication(*app);
        auto permit = w.admin->issuePermit(*app);
        auto v = std::make_shared<Violation>(*sara, sara->vehicles().front(), "blocking the gate");
        w.admin->reviewViolation(*v, true, Money::fromPiasters(10000));
        auto p1 = std::make_shared<Payment>(Money::fromPiasters(4500), PaymentMethod::Cash, s); p1->confirm();
        auto p2 = std::make_shared<Payment>(permit->fee(), PaymentMethod::Card, *permit); p2->confirm();
        auto p3 = std::make_shared<Payment>(Money::fromPiasters(10000), PaymentMethod::Fawry, *v); p3->confirm();
        CHECK("AT-33 three payment records are stored and confirmed", p1->isConfirmed() && p2->isConfirmed() && p3->isConfirmed());
        CHECK("AT-33 each links to the right visitor stay, permit or violation",
              dynamic_cast<ParkingSession*>(&p1->settles()) && dynamic_cast<Permit*>(&p2->settles()) && dynamic_cast<Violation*>(&p3->settles()));
        CHECK("AT-33 each payment has its amount, method and status Paid", p2->getMethod() == PaymentMethod::Card && p3->getMethod() == PaymentMethod::Fawry &&
              permit->status() == PermitStatus::Active && v->isPaid() && s.payment() != nullptr);
    });
    // AT-34 FR74, FR75
    tryRun("AT-34", [] {
        World w; open(w);
        auto zone = zoneWithSlots(100, "A", true); zone->registerSelf();
        ParkingController pc{w.kv, w.counter};
        for (int i = 0; i < 70; ++i) pc.cameraUpdate(zone->slots()[static_cast<std::size_t>(i)]->slotId(), true);
        w.sink.str("");
        pc.sendOccupancyReport(*w.admin, *w.guard);
        CHECK("AT-34 the report shows capacity 100, occupied 70, free 30", has(w.sink.str(), "70/100 occupied, 30 free"));
        CHECK("AT-34 guard01 receives the same report", w.guard->reports().size() == 1 && has(w.guard->reports().front()->getContent(), "70/100 occupied, 30 free"));
    });
    // AT-35 FR76
    tryRun("AT-35", [] {
        World w; open(w); auto sara = makeSara(w); auto youssef = makeYoussef(w);
        auto v1 = std::make_shared<Violation>(*sara, sara->vehicles().front(), "reserved slot", "cam3_1105.jpg");
        auto v4 = std::make_shared<Violation>(*youssef, youssef->vehicles().front(), "double parking", "cam1_0930.jpg");
        v1->registerSelf(); v4->registerSelf();
        w.admin->reviewViolation(*v1, true, Money::fromPiasters(10000)); w.admin->reviewViolation(*v4, true, Money::fromPiasters(10000));
        ParkingController pc{w.kv, w.counter};
        auto report = pc.violationReport(*w.admin);
        CHECK("AT-35 the report lists both violations with their camera proof",
              report && has(report->getContent(), "cam3_1105.jpg") && has(report->getContent(), "cam1_0930.jpg"));
    });
    // AT-36 FR64, FR67
    tryRun("AT-36", [] {
        World w; open(w);
        auto g1 = std::make_shared<AuthorizedGuest>("Mahmoud Ali", "29001011234567", "guest.jpg");
        auto g2 = std::make_shared<AuthorizedGuest>("No Photo", "29001011234999", "");
        GuestController gc{w.guv, w.counter, w.entry, w.exit};
        gc.issue(*w.admin, *g1, "building maintenance", 1); gc.issue(*w.admin, *g2, "building maintenance", 1);
        gc.sendToGuard(*w.admin, g1, *w.guard); gc.sendToGuard(*w.admin, g2, *w.guard);
        w.sink.str("");
        gc.enter(*w.guard, "29001011234567", "GST-11");
        CHECK("AT-36 the guard sees the guest's ID and photo", has(w.sink.str(), "29001011234567") && has(w.sink.str(), "guest.jpg"));
        w.sink.str("");
        CHECK("AT-36 a guest with no photo is shown without a photo and without an error", gc.enter(*w.guard, "29001011234999", "GST-22") && has(w.sink.str(), "not provided"));
    });

    std::cout << "\nGAP lines: " << gaps << " (open decisions, see docs/ACCEPTANCE_TESTS.md)\n";
    std::cout << (failures == 0 ? "ALL PASS: 0\n" : "FAILURES: ") << failures << "\n";
    return failures == 0 ? 0 : 1;
}
