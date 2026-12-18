#include "campus/controllers.h"

#include <algorithm>
#include <functional>

namespace campus {

namespace {
std::string field(const FormData& data, const std::string& key) {
    const auto found = data.find(key);
    return found == data.end() ? "" : found->second;
}

using Builder = std::function<std::shared_ptr<RegisteredDriver>(int, const FormData&)>;

std::shared_ptr<RegisteredDriver> buildStudent(int id, const FormData& d) {
    return std::make_shared<Student>(id, field(d, "full_name"), field(d, "username"), field(d, "password"),
                                     field(d, "phone_number"), field(d, "university_id"), field(d, "photo"));
}

std::shared_ptr<RegisteredDriver> buildProfessor(int id, const FormData& d) {
    return std::make_shared<Professor>(id, field(d, "full_name"), field(d, "username"), field(d, "password"),
                                       field(d, "phone_number"), field(d, "university_id"), field(d, "national_id"),
                                       field(d, "department"), field(d, "photo"));
}

// Adding a new driver type means adding one entry here, not editing registerDriver (Open/Closed).
const std::map<DriverCategory, Builder>& builders() {
    static const std::map<DriverCategory, Builder> table = {{DriverCategory::Student, buildStudent},
                                                            {DriverCategory::Professor, buildProfessor}};
    return table;
}

const std::map<DriverCategory, std::vector<std::string>>& requiredFields() {
    static const std::map<DriverCategory, std::vector<std::string>> table = {
        {DriverCategory::Student, {"full_name", "phone_number", "username", "password", "university_id"}},
        {DriverCategory::Professor, {"full_name", "phone_number", "username", "password", "university_id", "national_id",
                                     "department"}}};
    return table;
}

std::shared_ptr<Vehicle> firstApprovedVehicle(const RegisteredDriver& driver) {
    const auto found = std::find_if(driver.vehicles().begin(), driver.vehicles().end(),
                                    [](const auto& v) { return v->isApproved(); });
    if (found == driver.vehicles().end()) throw BusinessRuleError("the driver has no approved vehicle");
    return *found;
}
}  // namespace

// ======================= AccountController (SD1) =======================
AccountController::AccountController(AccountView& view, std::shared_ptr<UniversityDatabase> universityDb,
                                     std::shared_ptr<DriverRepository> drivers,
                                     std::vector<std::shared_ptr<User>> staff)
    : Controller(view),
      view_{&view},
      universityDb_{std::move(universityDb)},
      drivers_{std::move(drivers)},
      staff_{std::move(staff)} {}

// A username belongs to one account only. Staff names count too, or a driver could register "admin01"
// and the real administrator's login would reach the driver's account instead.
bool AccountController::usernameTaken(const std::string& username) const {
    return drivers_->findByUsername(username) != nullptr ||
           std::any_of(staff_.begin(), staff_.end(), [&](const auto& s) { return s->username() == username; });
}

// The first reason a registration cannot go ahead, or an empty string when the form is fine.
std::string AccountController::registrationProblem(DriverCategory category, const FormData& data) const {
    const auto fields = requiredFields().find(category);
    if (fields == requiredFields().end()) throw ValidationError("this account type cannot register here");
    std::string missing;
    for (const auto& key : fields->second) {
        if (!field(data, key).empty()) continue;
        std::string label = key;
        std::replace(label.begin(), label.end(), '_', ' ');
        missing += (missing.empty() ? "" : ", ") + label;
    }
    if (!missing.empty()) return "Missing information, required: " + missing + ".";                       // A1
    if (drivers_->findByUniversityId(field(data, "university_id")))
        return "This university ID is already registered. Please log in instead.";                       // A2
    if (usernameTaken(field(data, "username"))) return "This username is already taken. Please choose another.";   // A2
    const auto verified = universityDb_->verify(field(data, "university_id"));
    if (!verified || *verified != category) return "Verification failed: check your details or contact the Administrator.";   // A3
    if (!universityDb_->nameMatches(field(data, "university_id"), field(data, "full_name")))
        return "The information does not match the university record.";                                  // FR7
    return "";
}

std::shared_ptr<RegisteredDriver> AccountController::registerDriver(DriverCategory category, const FormData& data) {
    return guarded([&]() -> std::shared_ptr<RegisteredDriver> {
        const std::string problem = registrationProblem(category, data);
        if (!problem.empty()) {
            view_->error(problem);
            return nullptr;
        }
        auto driver = builders().find(category)->second(++nextUserId_, data);
        // A car is not needed to have an account: it is asked for when the driver wants a permit.
        // (The console demo and old forms may still send one with the registration.)
        if (!field(data, "license_plate").empty())
            driver->registerVehicle(std::make_shared<Vehicle>(field(data, "license_plate"), field(data, "license_proof")));
        driver->activateAccount();
        drivers_->add(driver);
        view_->showRegistration(*driver);
        return driver;
    });
}

std::shared_ptr<User> AccountController::login(const std::string& username, const std::string& password) {
    return guarded([&]() -> std::shared_ptr<User> {
        std::shared_ptr<User> user = drivers_->findByUsername(username);
        if (!user) {
            const auto found = std::find_if(staff_.begin(), staff_.end(), [&](const auto& s) { return s->username() == username; });
            if (found != staff_.end()) user = *found;
        }
        if (!user || !user->login(username, password)) {
            view_->error("Incorrect username or password.");
            return nullptr;
        }
        view_->showLogin(*user);
        return user;
    });
}

// ======================= PermitController (SD3) =======================
std::shared_ptr<PermitApplication> PermitController::apply(RegisteredDriver& driver, PermitDuration duration) {
    return guarded([&] {
        auto application = driver.applyForPermit(duration);
        view_->showApplication(*application);
        return application;
    });
}

std::shared_ptr<PermitApplication> PermitController::renew(RegisteredDriver& driver, PermitDuration duration) {
    return guarded([&] {
        auto application = driver.requestRenewal(duration);
        view_->showApplication(*application);
        return application;
    });
}

// The Administrator checks eligibility; an approved application gets its permit.
std::shared_ptr<Permit> PermitController::review(Administrator& admin, PermitApplication& application) {
    return guarded([&]() -> std::shared_ptr<Permit> {
        if (!admin.reviewPermitApplication(application)) {
            view_->showApplication(application);
            view_->error("Declined: the university database has no matching record.");
            return nullptr;
        }
        auto permit = admin.issuePermit(application);
        view_->showPermit(*permit);
        return permit;
    });
}

std::shared_ptr<PermitApplication> PermitController::applyInPerson(Administrator& admin, RegisteredDriver& driver,
                                                                   PermitDuration duration) {
    return guarded([&] {
        auto application = admin.createApplication(driver, ApplicationType::New, duration);
        view_->showApplication(*application);
        return application;
    });
}

std::shared_ptr<PermitApplication> PermitController::renewInPerson(Administrator& admin, RegisteredDriver& driver,
                                                                   PermitDuration duration) {
    return guarded([&] {
        auto application = admin.createApplication(driver, ApplicationType::Renewal, duration);
        view_->showApplication(*application);
        return application;
    });
}

bool PermitController::payOnline(Student& student, Permit& permit, PaymentMethod method) {
    return guarded([&] {
        student.payPermitFee(permit, method);
        view_->showPayment(*permit.payment());
        view_->showPermit(permit);
        return true;
    });
}

bool PermitController::payFaceToFace(Administrator& admin, Permit& permit) {
    return guarded([&] {
        auto payment = std::make_shared<Payment>(permit.fee(), PaymentMethod::Cash, permit);
        admin.recordOfflinePayment(*payment);
        view_->showPayment(*payment);
        view_->showPermit(permit);
        return true;
    });
}

bool PermitController::suspend(Administrator& admin, Permit& permit) {
    return guarded([&] {
        admin.suspendPermit(permit);
        view_->showPermit(permit);
        return true;
    });
}

bool PermitController::revoke(Administrator& admin, Permit& permit) {
    return guarded([&] {
        admin.revokePermit(permit);
        view_->showPermit(permit);
        return true;
    });
}

// ======================= GateController (SD2) =======================
GateController::GateController(GateView& view, std::shared_ptr<CampusParking> campus, std::shared_ptr<Gate> entryGate,
                               std::shared_ptr<Gate> exitGate, Clock clock)
    : Controller(view),
      view_{&view},
      campus_{std::move(campus)},
      entryGate_{std::move(entryGate)},
      exitGate_{std::move(exitGate)},
      clock_{std::move(clock)} {}

Gate& GateController::gateFor(QRType type) const { return type == QRType::Entry ? *entryGate_ : *exitGate_; }

// The app creates an entry QR, or only an exit QR when the driver is already inside.
std::shared_ptr<QRCode> GateController::requestQR(RegisteredDriver& driver, int distanceMeters) {
    return guarded([&]() -> std::shared_ptr<QRCode> {
        driver.requireLoggedIn();
        if (distanceMeters > config::gateRangeMeters) {
            view_->error("You are too far from the gate: no QR code yet.");                   // FR10: within 200 m only
            return nullptr;
        }
        if (!driver.activePermit()) {
            Notification{driver, "Your permit is not active, so no QR code was created."}.send();
            view_->error("Permit not active: no QR code generated.");                           // A2
            return nullptr;
        }
        const QRType type = driver.isInside() ? QRType::Exit : QRType::Entry;
        if (type == QRType::Entry && campus_->getFreeSlotCount() == 0) {
            Notification{driver, "No free slots: no entry QR code was created."}.send();
            view_->error("No free slots: all slots are occupied, no entry QR code generated.");   // A1
            return nullptr;
        }
        for (const auto& old : driver.qrCodes()) old->invalidate();                              // one active code per driver
        auto qr = std::make_shared<QRCode>();
        qr->generate(type, "", clock_());
        driver.receiveQRCode(qr);
        view_->showQR(*qr);
        return qr;
    });
}

// The gate validates the code, then the guard decides with the driver's details in front of him.
bool GateController::scan(SecurityGuard& guard, RegisteredDriver& driver, QRCode& qr, bool guardPressesOk) {
    return guarded([&] {
        Gate& gate = gateFor(qr.codeType());
        if (!driver.ownsQRCode(qr) || !gate.validateQR(qr, clock_())) {                          // someone else's, used or expired
            view_->error("Invalid code: the gate stays closed.");                               // A4
            return false;
        }
        qr.invalidate();                                                                         // a code works once
        const auto vehicle = firstApprovedVehicle(driver);
        view_->showDriver(driver, *vehicle);                                                      // FR36
        bool allowed = guardPressesOk && guard.verifyDriver(driver, vehicle->getLicensePlate());
        if (allowed) {                                                      // counter and gate change together
            allowed = qr.codeType() == QRType::Entry ? guard.authorizeEntry(*vehicle, gate) : guard.authorizeExit(*vehicle, gate);
        }
        if (allowed) driver.setInside(qr.codeType() == QRType::Entry);
        view_->showDecision(qr.codeType() == QRType::Entry ? "entry by QR" : "exit by QR", allowed,
                            campus_->getFreeSlotCount());
        return allowed;
    });
}

// Scanner failed or no phone: the guard opens the gate by hand. It is written to the audit log.
bool GateController::manualAccess(SecurityGuard& guard, RegisteredDriver& driver, bool entering) {
    return guarded([&] {
        const auto vehicle = firstApprovedVehicle(driver);
        Gate& gate = gateFor(entering ? QRType::Entry : QRType::Exit);
        bool allowed = guard.verifyDriver(driver, vehicle->getLicensePlate());
        if (allowed) allowed = entering ? guard.authorizeEntry(*vehicle, gate) : guard.authorizeExit(*vehicle, gate);
        if (allowed) {
            driver.setInside(entering);
            guard.audit(std::string{"manual "} + (entering ? "entry" : "exit") + " for " + vehicle->getLicensePlate());
        }
        view_->showDecision(entering ? "manual entry" : "manual exit", allowed, campus_->getFreeSlotCount());
        return allowed;
    });
}

// ======================= VisitorController (SD4) =======================
VisitorController::VisitorController(VisitorView& view, std::shared_ptr<CampusParking> campus,
                                     std::shared_ptr<Gate> entryGate, std::shared_ptr<Gate> exitGate, Clock clock)
    : Controller(view),
      view_{&view},
      campus_{std::move(campus)},
      entryGate_{std::move(entryGate)},
      exitGate_{std::move(exitGate)},
      clock_{std::move(clock)} {}

std::shared_ptr<ParkingSession> VisitorController::admit(SecurityGuard& guard, const std::string& identityNumber,
                                                         const std::vector<std::string>& passengerIds,
                                                         const std::string& plate) {
    return guarded([&]() -> std::shared_ptr<ParkingSession> {
        if (campus_->getFreeSlotCount() == 0) {
            view_->error("No free place: please wait outside.");                                // A1
            return nullptr;
        }
        auto visitor = std::make_shared<Visitor>(identityNumber, passengerIds);   // throws if no ID can be shown (A2)
        auto qr = std::make_shared<QRCode>();
        qr->generate(QRType::Visitor, plate, clock_());                                   // printed: the fee timer starts now
        auto session = std::make_shared<ParkingSession>(*visitor, *entryGate_, clock_(), clock_);
        session->attachQRCode(qr);
        auto vehicle = std::make_shared<Vehicle>(plate, "", VehicleStatus::Approved);
        if (!guard.authorizeEntry(*vehicle, *entryGate_)) {                        // counter + gate, nothing recorded before this
            view_->error("Entry refused by the guard.");                                        // A4
            return nullptr;
        }
        guard.registerVisitor(visitor);
        session->startSession();
        visitor->addSession(session);
        vehicles_[session->sessionId()] = vehicle;
        view_->showTicket(*qr, *visitor);
        return session;
    });
}

bool VisitorController::leave(SecurityGuard& guard, ParkingSession& session, PaymentMethod method) {
    return guarded([&] {
        const auto vehicle = vehicles_.find(session.sessionId());
        if (vehicle == vehicles_.end()) throw BusinessRuleError("this visit was not registered at this gate");
        exitGate_->ensureAvailable();                    // before any money is taken or the session is closed
        const Money fee = session.calculateVisitorFee();
        view_->showFee(session.getDuration(), fee);
        if (fee > Money{} && !session.payment()) {
            auto payment = std::make_shared<Payment>(fee, method, session);
            guard.recordVisitorPayment(*payment);
        }
        session.endSession(exitGate_.get());
        session.qrCode()->invalidate();
        guard.authorizeExit(*vehicle->second, *exitGate_);
        view_->showExit(session.calculateVisitorFee(), campus_->getFreeSlotCount());
        return true;
    });
}

// ======================= VehicleController (UC-04) =======================
std::shared_ptr<Vehicle> VehicleController::requestSecond(RegisteredDriver& driver, const std::string& plate,
                                                          const std::string& licenseProof) {
    return guarded([&]() -> std::shared_ptr<Vehicle> {
        auto vehicle = std::make_shared<Vehicle>(plate, licenseProof);
        driver.requestSecondVehicle(vehicle);
        view_->showRequest(*vehicle);
        return vehicle;
    });
}

bool VehicleController::decide(Administrator& admin, RegisteredDriver& driver, Vehicle& vehicle, bool accept) {
    return guarded([&] {
        admin.decideVehicleRequest(driver, vehicle, accept);
        view_->showDecision(vehicle);
        return true;
    });
}

// ======================= ParkingController =======================
std::shared_ptr<ParkingZone> ParkingController::configureZone(Administrator& admin, const std::string& name, int capacity,
                                                              DriverCategory category, const std::vector<std::string>& buildings) {
    return guarded([&]() -> std::shared_ptr<ParkingZone> {
        auto zone = std::make_shared<ParkingZone>(name, capacity, category, buildings);
        admin.configureParkingZone(*zone);
        view_->showZone(*zone);
        return zone;
    });
}

bool ParkingController::designate(Administrator& admin, ParkingZone& zone, DriverCategory category) {
    return guarded([&] {
        admin.assignZoneCategory(zone, category);
        view_->showZone(zone);
        return true;
    });
}

std::vector<std::shared_ptr<ParkingSlot>> ParkingController::freeSlots(RegisteredDriver& driver) {
    return guarded([&] {
        auto slots = driver.viewAvailableSlots();
        view_->showFreeSlots(slots, campus_->getFreeSlotCount());
        return slots;
    });
}

// DESIGN DECISION: "closest" means the free slot in a zone near the building the driver is going to.
// With no such zone, any free slot the driver may use is offered.
std::shared_ptr<ParkingSlot> ParkingController::closestSlot(RegisteredDriver& driver, const std::string& building) {
    return guarded([&]() -> std::shared_ptr<ParkingSlot> {
        std::shared_ptr<ParkingSlot> fallback;
        for (const auto& zone : ParkingZone::all()) {
            const auto free = zone->freeSlotsFor(driver.category());
            if (free.empty()) continue;
            const auto& near = zone->nearbyBuildings();
            if (std::find(near.begin(), near.end(), building) != near.end()) {
                view_->showSlot(*free.front());
                return free.front();
            }
            if (!fallback) fallback = free.front();
        }
        if (fallback) {
            view_->showSlot(*fallback);
        } else {
            view_->error("All parking slots are occupied for you right now.");
        }
        return fallback;
    });
}

bool ParkingController::cameraUpdate(int slotId, bool occupied) {
    return guarded([&] {
        for (const auto& zone : ParkingZone::all()) {
            for (const auto& slot : zone->slots()) {
                if (slot->slotId() == slotId) {
                    slot->updateOccupancy(occupied);
                    view_->show("Camera update", {"Slot " + slot->location() + (occupied ? " is now occupied" : " is now free")});
                    return true;
                }
            }
        }
        view_->error("The camera reported a slot that does not exist.");
        return false;
    });
}

std::vector<CameraInfo> ParkingController::showCameras(SecurityGuard& guard, const CameraFeed& feed) {
    return guarded([&] {
        guard.requireLoggedIn();
        auto cameras = feed.list();
        std::vector<std::string> lines;
        lines.reserve(cameras.size());
        for (const auto& c : cameras) lines.push_back(c.id + ": " + c.location);
        view_->show("Cameras", lines);
        return cameras;
    });
}

std::string ParkingController::openLiveView(SecurityGuard& guard, const CameraFeed& feed, const std::string& cameraId) {
    return guarded([&] {
        guard.requireLoggedIn();
        const std::string picture = feed.liveView(cameraId);
        view_->show("Live view", {picture});
        return picture;
    });
}

bool ParkingController::sendOccupancyReport(Administrator& admin, SecurityGuard& guard) {
    return guarded([&] {
        const auto report = admin.generateReport(ReportType::Occupancy);
        admin.sendOccupancyReport(report, guard);
        view_->showReport(*report);
        view_->show("Report sent", {"The occupancy report was sent to guard " + guard.username()});
        return true;
    });
}

std::shared_ptr<Report> ParkingController::violationReport(Administrator& admin) {
    return guarded([&] {
        auto report = admin.generateReport(ReportType::Violation);
        view_->showReport(*report);
        return report;
    });
}

// ======================= GuestController (UC-07) =======================
std::shared_ptr<GuestPermit> GuestController::issue(Administrator& admin, AuthorizedGuest& guest, const std::string& reason,
                                                    int vehicleLimit) {
    return guarded([&] {
        auto permit = admin.issueGuestPermit(guest, reason, vehicleLimit);
        view_->showPermit(guest, *permit);
        return permit;
    });
}

bool GuestController::sendToGuard(Administrator& admin, const std::shared_ptr<AuthorizedGuest>& guest, SecurityGuard& guard) {
    return guarded([&] {
        admin.sendGuestToGuard(guest, guard);
        view_->show("Guest sent", {guest->fullName() + " is now on the list of guard " + guard.username()});
        return true;
    });
}

bool GuestController::enter(SecurityGuard& guard, const std::string& nationalId, const std::string& plate) {
    return guarded([&] {
        const auto guest = guard.findAuthorizedGuest(nationalId);                     // FR64: the guard records the national ID
        if (!guest) throw BusinessRuleError("No authorization was sent for this ID.");
        const auto permit = guest->validPermit();
        if (!permit) throw BusinessRuleError("The guest has no valid permit.");
        const std::string wanted = Vehicle::normalizePlate(plate);
        auto& used = carsUsed_[permit->permitId()];                 // the car limit belongs to one permit
        if (used.count(wanted) == 0 && permit->isVehicleLimitReached(static_cast<int>(used.size()))) {
            throw BusinessRuleError("The permit allows only " + std::to_string(permit->vehicleLimit()) + " vehicle(s).");
        }
        if (carsInside_[nationalId].count(wanted) != 0) throw BusinessRuleError("This car is already inside.");
        const Vehicle vehicle{wanted, "", VehicleStatus::Approved};
        const bool allowed = guard.authorizeEntry(vehicle, *entryGate_);              // counter and gate change together (FR32)
        view_->showArrival(*guest, wanted, allowed, campus_->getFreeSlotCount());     // FR67: ID and photo for the guard
        if (allowed) {
            used.insert(wanted);
            carsInside_[nationalId].insert(wanted);
        }
        return allowed;
    });
}

bool GuestController::exit(SecurityGuard& guard, const std::string& nationalId, const std::string& plate) {
    return guarded([&] {
        const auto guest = guard.findAuthorizedGuest(nationalId);
        if (!guest) throw BusinessRuleError("No authorization was sent for this ID.");
        const std::string wanted = Vehicle::normalizePlate(plate);
        auto& inside = carsInside_[nationalId];
        if (inside.count(wanted) == 0) throw BusinessRuleError("This car is not inside.");
        const Vehicle vehicle{wanted, "", VehicleStatus::Approved};
        if (!guard.authorizeExit(vehicle, *exitGate_)) return false;                  // FR33, FR80
        inside.erase(wanted);
        view_->showDeparture(*guest, wanted, campus_->getFreeSlotCount());
        return true;
    });
}

// ======================= ViolationController (SD5) =======================
std::shared_ptr<Violation> ViolationController::report(SecurityGuard& guard, const std::string& plate,
                                                       const std::string& description, const std::string& cameraProof) {
    return guarded([&]() -> std::shared_ptr<Violation> {
        const auto driver = drivers_->findByPlate(plate);
        if (!driver) throw BusinessRuleError("The car is not a registered driver's car: no request created.");   // A3/A4
        const std::string wanted = Vehicle::normalizePlate(plate);
        const auto car = std::find_if(driver->vehicles().begin(), driver->vehicles().end(),
                                      [&](const auto& v) { return v->getLicensePlate() == wanted; });
        if (car == driver->vehicles().end()) throw BusinessRuleError("The driver has no car with this plate: no request created.");
        auto violation = std::make_shared<Violation>(*driver, *car, description, cameraProof);
        guard.submitViolation(violation);                          // refuses a request without camera proof (A1)
        view_->showRequest(*violation);
        return violation;
    });
}

std::vector<std::shared_ptr<Violation>> ViolationController::pending() {
    std::vector<std::shared_ptr<Violation>> waiting;
    for (const auto& v : Violation::all()) {
        if (v->status() == ViolationStatus::Pending) waiting.push_back(v);
    }
    view_->showPending(waiting);
    return waiting;
}

bool ViolationController::review(Administrator& admin, Violation& violation, bool approve, Money fineAmount) {
    return guarded([&] {
        admin.reviewViolation(violation, approve, fineAmount);
        view_->showDecision(violation);
        return true;
    });
}

bool ViolationController::payFine(RegisteredDriver& driver, Violation& violation, PaymentMethod method) {
    return guarded([&] {
        driver.payViolation(violation, method);
        view_->showDecision(violation);
        return true;
    });
}

bool ViolationController::payFaceToFace(Administrator& admin, Violation& violation) {
    return guarded([&] {
        auto payment = std::make_shared<Payment>(violation.fineAmount(), PaymentMethod::Cash, violation);
        admin.recordOfflinePayment(*payment);
        view_->showDecision(violation);
        return true;
    });
}

}  // namespace campus
