// Shared test fixture: a small campus with an administrator, a guard, two gates and a fake clock.
#ifndef CAMPUS_TEST_WORLD_H
#define CAMPUS_TEST_WORLD_H
#include <functional>
#include <iostream>
#include <sstream>
#include "campus/controllers.h"
#include "campus/security.h"

namespace testing_support {
using namespace campus;

struct World {
    std::stringstream sink;
    std::shared_ptr<InMemoryUniversityDatabase> uni = std::make_shared<InMemoryUniversityDatabase>();
    std::shared_ptr<InMemoryDriverRepository> drivers = std::make_shared<InMemoryDriverRepository>();
    std::shared_ptr<CampusParking> counter = std::make_shared<CampusParking>(5);
    std::shared_ptr<Administrator> admin;
    std::shared_ptr<SecurityGuard> guard;
    std::shared_ptr<Gate> entry = std::make_shared<Gate>(1, "in");
    std::shared_ptr<Gate> exit = std::make_shared<Gate>(2, "out");
    std::shared_ptr<TimePoint> t = std::make_shared<TimePoint>(now());
    Clock clock = [this] { return *t; };
    AccountView av{sink}; PermitView pv{sink}; GateView gv{sink}; VisitorView vv{sink}; ViolationView xv{sink};
    VehicleView vhv{sink}; ParkingView kv{sink}; GuestView guv{sink};
    std::unique_ptr<AccountController> accounts;
    World() {
        Registry<Violation>::clear();
        Registry<AuditLog>::clear();
        Registry<ParkingZone>::clear();
        uni->addRecord("20240001", DriverCategory::Student);
        admin = std::make_shared<Administrator>(1, "A", "admin01", "admin-pass1", "E1", uni);
        guard = std::make_shared<SecurityGuard>(2, "G", "guard01", "guard-pass1", "E2", counter, drivers, uni);
        accounts = std::make_unique<AccountController>(av, uni, drivers, std::vector<std::shared_ptr<User>>{admin, guard});
    }
    FormData student(const std::string& username = "sara") {
        return {{"full_name", "Sara"}, {"phone_number", "010"}, {"username", username}, {"password", "sara-pass1"},
                {"university_id", "20240001"}, {"license_plate", "abc 1"}, {"license_proof", "p.jpg"}};
    }
};


}  // namespace testing_support
#endif  // CAMPUS_TEST_WORLD_H
