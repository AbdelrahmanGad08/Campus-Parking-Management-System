// Composition root: builds the model, the views and the controllers and runs a short walkthrough.
// Each step below is one use case from Phase 2 (SD1-SD5). Controllers call the model,
// views print the result; main.cpp contains no business rules.
#include <cstdio>
#include <iostream>
#include <memory>

#include "campus/controllers.h"
#include "campus/storage.h"

using namespace campus;   // allowed here: main.cpp is not a header (SF.7)

namespace {

// Everything the walkthrough needs, built once. One member function per use case keeps each step short.
class Demo {
public:
    Demo() {
        university->addRecord("20240001", DriverCategory::Student);
        university->addRecord("P-7788", DriverCategory::Professor);
    }

    void run() {
        accountsAndZones();
        permitsStep();
        qrEntryAndExit();
        visitorStep();
        violationStep();
        secondCarStep();
        parkingStep();
        guestStep();
        notificationsStep();
        saveAndReload();
    }

private:
    // ---- model + services ----
    std::shared_ptr<InMemoryUniversityDatabase> university = std::make_shared<InMemoryUniversityDatabase>();
    std::shared_ptr<InMemoryDriverRepository> drivers = std::make_shared<InMemoryDriverRepository>();
    std::shared_ptr<CampusParking> campusCounter = std::make_shared<CampusParking>(5);
    std::shared_ptr<Administrator> admin = std::make_shared<Administrator>(1, "Dina Admin", "admin01", "admin-pass1", "E-100", university);
    std::shared_ptr<SecurityGuard> guard = std::make_shared<SecurityGuard>(2, "Gamal Guard", "guard01", "guard-pass1", "E-200", campusCounter, drivers);
    std::shared_ptr<Gate> entryGate = std::make_shared<Gate>(1, "North entry");
    std::shared_ptr<Gate> exitGate = std::make_shared<Gate>(2, "North exit");
    std::shared_ptr<TimePoint> fakeNow = std::make_shared<TimePoint>(now());   // lets the demo "wait" 25 minutes without sleeping
    Clock clock = [t = fakeNow] { return *t; };

    // ---- views + controllers (MVC) ----
    AccountView accountView;
    PermitView permitView;
    GateView gateView;
    VisitorView visitorView;
    ViolationView violationView;
    VehicleView vehicleView;
    ParkingView parkingView;
    GuestView guestView;
    AccountController accounts{accountView, university, drivers, {admin, guard}};
    PermitController permits{permitView};
    GateController gates{gateView, campusCounter, entryGate, exitGate};
    VisitorController visitors{visitorView, campusCounter, entryGate, exitGate, clock};
    ViolationController violations{violationView, drivers};
    VehicleController vehicles{vehicleView};
    ParkingController parking{parkingView, campusCounter};
    GuestController guests{guestView, campusCounter, entryGate, exitGate};

    // ---- people created in the first step and used by the later ones ----
    std::shared_ptr<Student> sara;
    std::shared_ptr<RegisteredDriver> omar;

    void accountsAndZones() {
    std::cout << "### SD1: create account and log in\n";
    accounts.registerDriver(DriverCategory::Student, {{"full_name", "Sara Ali"}});                 // missing information
    sara = std::dynamic_pointer_cast<Student>(accounts.registerDriver(
        DriverCategory::Student,
        {{"full_name", "Sara Ali"}, {"phone_number", "01000000001"}, {"username", "sara"}, {"password", "sara-pass1"},
         {"university_id", "20240001"}, {"license_plate", "abc 1234"}, {"license_proof", "licence.jpg"}}));
    omar = accounts.registerDriver(
        DriverCategory::Professor,
        {{"full_name", "Dr. Omar"}, {"phone_number", "01000000002"}, {"username", "omar"}, {"password", "omar-pass1"},
         {"university_id", "P-7788"}, {"national_id", "29001010000000"}, {"department", "CS"},
         {"license_plate", "XYZ 9"}, {"license_proof", "licence2.jpg"}});
    accounts.login("sara", "wrong");
    accounts.login("sara", "sara-pass1");
    accounts.login("omar", "omar-pass1");
    accounts.login("admin01", "admin-pass1");                  // same call, different menu (polymorphism)
    accounts.login("guard01", "guard-pass1");                  // staff must log in before they can act (use case preconditions)
    auto zoneA = std::make_shared<ParkingZone>("Zone A", 3, DriverCategory::Student, std::vector<std::string>{"Engineering"});
    auto zoneB = std::make_shared<ParkingZone>("Zone B", 2, DriverCategory::Professor, std::vector<std::string>{"Library"});
    admin->configureParkingZone(*zoneA);
    admin->configureParkingZone(*zoneB);

    }

    void permitsStep() {
    std::cout << "\n### SD3: permits\n";
    admin->reviewVehicleRequest(*sara->vehicles().front());
    admin->reviewVehicleRequest(*omar->vehicles().front());
    auto application = permits.apply(*sara, PermitDuration::Semester);
    auto permit = permits.review(*admin, *application);       // a student permit waits for payment
    permits.payOnline(*sara, *permit);
    permits.apply(*sara, PermitDuration::Monthly);            // refused: one active permit
    permits.review(*admin, *permits.apply(*omar, PermitDuration::Annual));   // professor: free, active at once
    permits.apply(*omar, PermitDuration::Monthly);            // refused: already holds an active permit (FR78)

    }

    void qrEntryAndExit() {
    std::cout << "\n### SD2: QR entry and exit\n";
    auto qr = gates.requestQR(*sara);
    gates.scan(*guard, *sara, *qr);
    gates.scan(*guard, *sara, *qr);                           // same code again -> invalid
    gates.scan(*guard, *sara, *gates.requestQR(*sara));       // she is inside, so this is an exit code
    gates.manualAccess(*guard, *omar);                        // scanner failure -> manual entry, audit log
    std::cout << "  audit: " << guard->auditEntries().back()->getDetails() << '\n';

    }

    void visitorStep() {
    std::cout << "\n### SD4: visitor\n";
    auto session = visitors.admit(*guard, "29501011234567", {"30001015555555"}, "DEF 5678");
    *fakeNow += std::chrono::minutes{25};                     // 25 min -> 45 EGP
    visitors.leave(*guard, *session);

    }

    void violationStep() {
    std::cout << "\n### SD5: violation\n";
    violations.report(*guard, "XYZ 9", "Parked in a no-parking area");                       // no proof -> refused
    auto violation = violations.report(*guard, "XYZ 9", "Parked in a no-parking area", "cam-12.mp4");
    violations.pending();
    violations.review(*admin, *violation, true, Money{200});
    violations.payFine(*omar, *violation, PaymentMethod::Fawry);
    }

    void secondCarStep() {
    std::cout << "\n### UC-04: second car\n";
    auto secondCar = vehicles.requestSecond(*sara, "KLM 55", "licence-2nd.jpg");
    vehicles.decide(*admin, *sara, *secondCar, true);

    }

    void parkingStep() {
    std::cout << "\n### Parking: zones, free slots, closest slot\n";
    parking.freeSlots(*sara);
    auto engineering = parking.configureZone(*admin, "Zone E", 4, DriverCategory::General, {"Engineering"});
    parking.freeSlots(*sara);                                  // students do not get the last 2 slots near a building
    parking.closestSlot(*sara, "Engineering");
    parking.cameraUpdate(engineering->slots().front()->slotId(), true);   // a camera sees a car arrive
    parking.freeSlots(*sara);

    }

    void guestStep() {
    std::cout << "\n### UC-07: authorized guest\n";
    auto guest = std::make_shared<AuthorizedGuest>("Kareem Adel", "29001011234567", "kareem.jpg");
    guests.issue(*admin, *guest, "Building works", 1);
    guests.sendToGuard(*admin, guest, *guard);
    guests.enter(*guard, "29001011234567", "GST 11");
    guests.exit(*guard, "29001011234567", "GST 11");

    }

    void notificationsStep() {
    std::cout << "\n### Notifications\n";
    admin->announceToAll(drivers->all(), "Gate B is closed on Friday.");
    std::cout << "  Sara has " << sara->unreadCount() << " unread notification(s)\n";
    sara->markNotificationRead(0);
    std::cout << "  after reading one: " << sara->unreadCount() << " unread\n";
    parking.sendOccupancyReport(*admin, *guard);
    parking.violationReport(*admin);

    std::cout << "  professor notifications: " << omar->notifications().size() << " ("
              << omar->notifications().front().message() << ")\n";
    }

    void saveAndReload() {
    std::cout << "\n### Data management: save, restart, load (SQLite)\n";
    const std::string dbPath = "campus_demo.db";
    std::remove(dbPath.c_str());
    {
        SqliteCampusStore store{dbPath};
        store.save(takeSnapshot(*drivers, campusCounter));
        std::cout << "  saved " << drivers->all().size() << " drivers, " << ParkingZone::all().size() << " zones, "
                  << Violation::all().size() << " violations, " << AuditLog::all().size() << " audit entries\n";
    }
    {   // "restart": a fresh repository and a fresh store object, only the file is shared
        SqliteCampusStore store{dbPath};
        auto restored = std::make_shared<InMemoryDriverRepository>();
        const auto snapshot = store.load({admin, guard});
        for (const auto& d : snapshot.drivers) restored->add(d);
        accounts.continueIdsAfter(snapshot.highestUserId);
        const auto again = restored->findByUsername("sara");
        std::cout << "  loaded " << snapshot.drivers.size() << " drivers; sara has " << again->vehicles().size()
                  << " cars and " << again->unreadCount() << " unread notification(s); free slots "
                  << snapshot.campus->getFreeSlotCount() << "\n";
        std::cout << "  sara logs in with her old password: " << (again->login("sara", "sara-pass1") ? "yes" : "no") << "\n";
    }
    std::remove(dbPath.c_str());
    }
};

}  // namespace

int main() {
    Demo{}.run();
    return 0;
}
