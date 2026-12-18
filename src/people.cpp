#include "campus/people.h"

#include <algorithm>
#include <utility>

#include "campus/config.h"
#include "campus/security.h"

namespace campus {

// ======================= User =======================
User::User(int userId, std::string fullName, std::string username, const std::string& password,
           AccountStatus accountStatus) {
    requireStrongPassword(password, username);
    createAccount(userId, std::move(fullName), std::move(username), hashPassword(password), accountStatus);
}

User::User(int userId, std::string fullName, std::string username, StoredPasswordHash stored, AccountStatus accountStatus) {
    if (stored.value.find('$') == std::string::npos) throw StorageError("a saved password hash is malformed");
    createAccount(userId, std::move(fullName), std::move(username), std::move(stored.value), accountStatus);
}

void User::createAccount(int userId, std::string fullName, std::string username, std::string passwordHash,
                         AccountStatus accountStatus) {
    if (fullName.empty() || username.empty()) throw ValidationError("a name and a username are required");
    userId_ = userId;
    fullName_ = std::move(fullName);
    username_ = std::move(username);
    passwordHash_ = std::move(passwordHash);
    accountStatus_ = accountStatus;
}

bool User::login(const std::string& username, const std::string& password) {
    if (isLocked()) return false;                               // locked: even the right password is refused
    const bool correct = accountStatus_ == AccountStatus::Active && username == username_ &&
                         passwordMatches(password, passwordHash_);
    if (correct) {                                              // a wrong guess never ends a session that is already open
        loggedIn_ = true;
        failedLogins_ = 0;
        lastActivity_ = clock_();
        return true;
    }
    if (++failedLogins_ >= config::maxFailedLogins) {
        failedLogins_ = 0;
        lockedUntil_ = clock_() + std::chrono::minutes{config::lockoutMinutes};
        audit("account locked after repeated wrong passwords");
    }
    return false;
}

void User::audit(const std::string& action) { std::make_shared<AuditLog>(*this, action)->record(); }

void User::logout() { loggedIn_ = false; }

// The web layer owns the idle timer (30 minutes, reset by every request, including the page's background polling).
// Without this, the account's own 15-minute timer ran out while the token was still valid, and the first click
// answered "please log in first" even though the page still looked signed in.
void User::keepAlive(const Clock& clock) {
    clock_ = clock;
    lastActivity_ = clock_();
    loggedIn_ = true;
}

void User::expireIfIdle() const {
    if (loggedIn_ && clock_() - lastActivity_ > std::chrono::minutes{config::sessionIdleMinutes}) loggedIn_ = false;
}

bool User::isLoggedIn() const {
    expireIfIdle();
    return loggedIn_;
}

void User::requireLoggedIn() const {
    expireIfIdle();
    if (!loggedIn_) throw BusinessRuleError("please log in first");
    lastActivity_ = clock_();                                   // every action keeps the session alive
}

// ======================= Administrator =======================
Administrator::Administrator(int userId, std::string fullName, std::string username, const std::string& password,
                             std::string employeeId, std::shared_ptr<UniversityDatabase> universityDb)
    : User(userId, std::move(fullName), std::move(username), password, AccountStatus::Active),
      employeeId_{std::move(employeeId)},
      universityDb_{std::move(universityDb)} {}

std::vector<std::string> Administrator::menuOptions() const {
    return {"Review permit applications", "Review vehicle requests", "Review violations",
            "Suspend or revoke permits",  "Manage parking zones",    "Generate reports",
            "Issue guest permits",        "Record offline payments"};
}

bool Administrator::reviewPermitApplication(PermitApplication& application) {
    requireLoggedIn();
    const bool eligible = verifyEligibility(application.applicant());
    if (eligible) {
        application.approve();
    } else {
        application.reject();
    }
    audit("permit application #" + std::to_string(application.applicationId()) + (eligible ? " approved" : " rejected"));
    return eligible;
}

bool Administrator::verifyEligibility(const RegisteredDriver& driver) const {
    if (!universityDb_) throw BusinessRuleError("no university database is connected");
    const auto found = universityDb_->verify(driver.universityId());
    return found.has_value() && *found == driver.category();
}

std::shared_ptr<Permit> Administrator::issuePermit(PermitApplication& application) {
    requireLoggedIn();
    if (!application.isApproved()) throw BusinessRuleError("only an approved application can get a permit");
    RegisteredDriver& driver = application.applicant();
    const PermitDuration duration = application.requestedDuration();
    const Money fee = driver.calculatePermitFee(duration);       // polymorphic: student pays, professor free
    std::shared_ptr<Permit> permit;
    if (application.applicationType() == ApplicationType::Renewal) {
        permit = driver.latestPermit();                          // renewal extends the same permit
        permit->extendExpiry(duration, fee);
    } else {
        permit = std::make_shared<Permit>(duration, fee);
        driver.addPermit(permit);
        if (fee == Money{}) permit->activate();                  // free permits need no payment
    }
    application.linkPermit(permit);
    Notification{driver, std::string{"Your permit application was approved: permit "} + permit->permitId() +
                             (fee == Money{} ? " is active." : " has been issued.")}.send();
    return permit;
}

void Administrator::suspendPermit(Permit& permit) {
    requireLoggedIn();
    permit.suspend();
    audit("suspended permit " + permit.permitId());
    if (permit.owner() != nullptr) Notification{*permit.owner(), "Your permit " + permit.permitId() + " has been suspended."}.send();
}

void Administrator::revokePermit(Permit& permit) {
    requireLoggedIn();
    permit.revoke();
    audit("revoked permit " + permit.permitId());
    if (permit.owner() != nullptr) Notification{*permit.owner(), "Your permit " + permit.permitId() + " has been revoked."}.send();
}

bool Administrator::reviewVehicleRequest(Vehicle& vehicle) {
    requireLoggedIn();
    if (vehicle.registrationStatus() != VehicleStatus::Pending) throw BusinessRuleError("this request was already decided");
    const bool approved = !vehicle.licenseProof().empty();       // a vehicle needs its license proof (FR50)
    vehicle.updateStatus(approved ? VehicleStatus::Approved : VehicleStatus::Rejected);
    audit("vehicle " + vehicle.getLicensePlate() + (approved ? " approved" : " rejected"));
    return approved;
}

bool Administrator::reviewViolation(Violation& violation, bool approve, Money fineAmount) {
    requireLoggedIn();
    if (approve) {
        violation.setFine(fineAmount);
        violation.approve();
        violation.driver().receiveViolation(violation.shared_from_this());   // the driver sees it once approved
        Notification{violation.driver(),
                     "Violation #" + std::to_string(violation.violationId()) + ": " + violation.description() + " (" +
                         formatDate(violation.violationDate()) + "), fine " + violation.fineAmount().toString() + " EGP"}.send();
    } else {
        violation.reject();
    }
    audit("violation #" + std::to_string(violation.violationId()) + (approve ? " approved" : " rejected"));
    return approve;
}

void Administrator::recordOfflinePayment(Payment& payment) {
    requireLoggedIn();
    if (payment.getMethod() != PaymentMethod::Cash) throw BusinessRuleError("only cash payments are recorded offline");
    payment.confirm();
    audit("recorded offline payment " + std::to_string(payment.paymentId()) + " of " + payment.getAmount().toString() + " EGP");
}

std::shared_ptr<GuestPermit> Administrator::issueGuestPermit(AuthorizedGuest& guest, const std::string& visitReason,
                                                             int vehicleLimit, int days) {
    requireLoggedIn();
    auto permit = std::make_shared<GuestPermit>(visitReason, vehicleLimit, today(), days);
    guest.addPermit(permit);
    audit("issued guest permit " + permit->permitId() + " to " + guest.fullName());
    return permit;
}

void Administrator::configureParkingZone(ParkingZone& zone) {
    requireLoggedIn();
    zone.registerSelf();
}

std::shared_ptr<Report> Administrator::generateReport(ReportType type) {
    requireLoggedIn();
    auto report = std::make_shared<Report>(type);
    const TimePoint end = now();
    report->generate(end - Days{30}, end);
    return report;
}

void Administrator::decideVehicleRequest(RegisteredDriver& owner, Vehicle& vehicle, bool accept) {
    requireLoggedIn();
    if (vehicle.registrationStatus() != VehicleStatus::Pending) throw BusinessRuleError("this request was already decided");
    if (accept && vehicle.licenseProof().empty()) throw BusinessRuleError("cannot accept a car without its license proof");
    vehicle.updateStatus(accept ? VehicleStatus::Approved : VehicleStatus::Rejected);
    audit("vehicle " + vehicle.getLicensePlate() + (accept ? " accepted" : " declined") + " for " + owner.username());
    Notification{owner, "Your car " + vehicle.getLicensePlate() + (accept ? " was accepted." : " was declined.")}.send();
}

void Administrator::assignZoneCategory(ParkingZone& zone, DriverCategory category) {
    requireLoggedIn();
    zone.assignCategory(category);
    audit("zone " + zone.zoneName() + " set to " + toString(category));
}

void Administrator::sendGuestToGuard(const std::shared_ptr<AuthorizedGuest>& guest, SecurityGuard& guard) {
    requireLoggedIn();
    if (!guest->validPermit()) throw BusinessRuleError("the guest has no valid permit to send");
    guard.receiveGuestAuthorization(guest);
    audit("sent guest " + guest->fullName() + " to the guard");
}

void Administrator::announce(RegisteredDriver& driver, const std::string& message) {
    requireLoggedIn();
    Notification{driver, message}.send();
}

int Administrator::announceToAll(const std::vector<std::shared_ptr<RegisteredDriver>>& drivers, const std::string& message) {
    requireLoggedIn();
    for (const auto& driver : drivers) Notification{*driver, message}.send();
    audit("announcement to " + std::to_string(drivers.size()) + " drivers: " + message);
    return static_cast<int>(drivers.size());
}

int Administrator::warnExpiringPermits(const std::vector<std::shared_ptr<RegisteredDriver>>& drivers, TimePoint at, int withinDays) {
    requireLoggedIn();
    int sent = 0;
    for (const auto& driver : drivers) {
        const auto permit = driver->activePermit();
        if (!permit || permit->expiryDate() < at || permit->expiryDate() > at + Days{withinDays}) continue;
        const std::string message = "Your permit " + permit->permitId() + " expires on " + formatDate(permit->expiryDate()) + ".";
        if (driver->hasNotification(message)) continue;           // one warning per permit and expiry date
        Notification{*driver, message}.send();
        ++sent;
    }
    return sent;
}

std::shared_ptr<PermitApplication> Administrator::createApplication(RegisteredDriver& driver, ApplicationType type,
                                                                    PermitDuration duration) {
    requireLoggedIn();
    if (type == ApplicationType::New) {
        driver.ensureCanApply();
    } else {
        driver.ensureCanRenew();
    }
    auto application = driver.submit(type, duration);
    application->recordCreator(username());
    audit("created " + toString(application->applicationType()) + " permit application #" +
          std::to_string(application->applicationId()) + " for " + driver.username() + " in person");
    return application;
}

std::vector<std::shared_ptr<AuditLog>> Administrator::viewAuditLog() const {
    requireLoggedIn();
    return AuditLog::all();
}

void Administrator::sendOccupancyReport(const std::shared_ptr<Report>& report, SecurityGuard& guard) {
    requireLoggedIn();
    if (report->reportType() != ReportType::Occupancy) {
        throw BusinessRuleError("only an occupancy report can be sent to the guard");
    }
    report->addRecipient(guard);
    guard.receiveReport(report);
}

// ======================= SecurityGuard =======================
SecurityGuard::SecurityGuard(int userId, std::string fullName, std::string username, const std::string& password,
                             std::string employeeId, std::shared_ptr<CampusParking> campus,
                             std::shared_ptr<DriverRepository> drivers, std::shared_ptr<UniversityDatabase> universityDb)
    : User(userId, std::move(fullName), std::move(username), password, AccountStatus::Active),
      employeeId_{std::move(employeeId)},
      campus_{std::move(campus)},
      drivers_{std::move(drivers)},
      universityDb_{std::move(universityDb)} {
    if (!campus_) throw ValidationError("a guard needs the campus counter");
}

std::vector<std::string> SecurityGuard::menuOptions() const {
    return {"Scan QR code",    "Authorize entry or exit",  "Register visitor",
            "Verify authorized guest", "Send violation request", "Record visitor payment"};
}

bool SecurityGuard::verifyDriver(const RegisteredDriver& driver, const std::string& plate) const {
    requireLoggedIn();
    const std::string wanted = Vehicle::normalizePlate(plate);
    const bool hasCar = std::any_of(driver.vehicles().begin(), driver.vehicles().end(), [&](const auto& v) {
        return v->getLicensePlate() == wanted && v->isApproved();
    });
    return hasCar && driver.activePermit() != nullptr;
}

bool SecurityGuard::authorizeEntry(const Vehicle& vehicle, Gate& gate) {
    requireLoggedIn();
    gate.ensureAvailable();                                      // checked first: a broken gate must not cost a slot
    if (!vehicle.isApproved() || campus_->getFreeSlotCount() == 0) return false;
    campus_->decrease();
    gate.openGate();
    return true;
}

bool SecurityGuard::authorizeExit(const Vehicle& /*vehicle*/, Gate& gate) {
    requireLoggedIn();
    gate.ensureAvailable();
    campus_->increase();                                         // FR77: exit is allowed even when no slot is free
    gate.openGate();
    return true;
}

std::shared_ptr<RegisteredDriver> SecurityGuard::searchDriverByName(const std::string& fullName) const {
    requireLoggedIn();
    if (!drivers_) return nullptr;
    const auto all = drivers_->all();
    const auto found = std::find_if(all.begin(), all.end(), [&](const auto& d) { return d->fullName() == fullName; });
    return found == all.end() ? nullptr : *found;
}

// FR59: the guard corrects a plate (for example a typing mistake). The old and the new plate are audited.
void SecurityGuard::correctPlate(RegisteredDriver& driver, Vehicle& vehicle, const std::string& newPlate) {
    requireLoggedIn();
    const auto owns = std::any_of(driver.vehicles().begin(), driver.vehicles().end(), [&](const auto& v) { return v.get() == &vehicle; });
    if (!owns) throw BusinessRuleError("that car does not belong to this driver");
    const std::string wanted = Vehicle::normalizePlate(newPlate);
    if (wanted.empty()) throw ValidationError("a plate cannot be empty");
    if (drivers_ && drivers_->findByPlate(wanted)) throw BusinessRuleError("that plate already belongs to a registered car");
    const std::string old = vehicle.getLicensePlate();
    vehicle.setPlate(wanted);
    audit("plate corrected for " + driver.username() + ": " + old + " -> " + wanted);
}

std::shared_ptr<RegisteredDriver> SecurityGuard::searchDriver(const std::string& id) const {
    requireLoggedIn();
    return drivers_ ? drivers_->findByUniversityId(id) : nullptr;
}

std::optional<DriverCategory> SecurityGuard::lookUpUniversityRecord(const std::string& universityId) const {
    requireLoggedIn();
    return universityDb_ ? universityDb_->verify(universityId) : std::nullopt;
}

void SecurityGuard::receiveGuestAuthorization(std::shared_ptr<AuthorizedGuest> guest) {
    authorizedGuests_.push_back(std::move(guest));
}

std::shared_ptr<AuthorizedGuest> SecurityGuard::findAuthorizedGuest(const std::string& nationalId) const {
    requireLoggedIn();
    const auto found = std::find_if(authorizedGuests_.begin(), authorizedGuests_.end(),
                                    [&](const auto& g) { return g->getNationalId() == nationalId; });
    return found == authorizedGuests_.end() ? nullptr : *found;
}

void SecurityGuard::registerVisitor(std::shared_ptr<Visitor> visitor) {
    requireLoggedIn();
    visitors_.push_back(std::move(visitor));
}

bool SecurityGuard::verifyGuest(const AuthorizedGuest& guest) const {
    requireLoggedIn(); return guest.validPermit() != nullptr; }

void SecurityGuard::submitViolation(const std::shared_ptr<Violation>& violation) {
    requireLoggedIn();
    if (violation->cameraEvidence().empty()) throw BusinessRuleError("attach camera proof before sending a violation");
    violation->registerSelf();                                   // now it waits for the Administrator
    submittedViolations_.push_back(violation);
}

void SecurityGuard::recordVisitorPayment(Payment& payment) {
    requireLoggedIn();
    if (dynamic_cast<ParkingSession*>(&payment.settles()) == nullptr) {
        throw BusinessRuleError("a visitor payment must settle a parking session");
    }
    payment.confirm();
    audit("visitor payment " + std::to_string(payment.paymentId()) + " of " + payment.getAmount().toString() + " EGP");
}

void SecurityGuard::receiveReport(std::shared_ptr<Report> report) { reports_.push_back(std::move(report)); }

// ======================= RegisteredDriver =======================
RegisteredDriver::RegisteredDriver(int userId, std::string fullName, std::string username,
                                   const std::string& password, std::string phoneNumber, std::string photo)
    : User(userId, std::move(fullName), std::move(username), password, AccountStatus::Pending),
      phoneNumber_{std::move(phoneNumber)},
      photo_{std::move(photo)} {
    if (phoneNumber_.empty()) throw ValidationError("a phone number is required");
}

std::string RegisteredDriver::role() const {
    std::string name = toString(category());                     // "STUDENT" -> "Student"
    std::transform(name.begin() + 1, name.end(), name.begin() + 1,
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return name;
}

std::vector<std::string> RegisteredDriver::menuOptions() const {
    return {"Register vehicle", "Apply for permit", "Renew permit", "View free slots",
            "Show my QR code",  "View violations",  "View notifications"};
}

std::shared_ptr<Permit> RegisteredDriver::activePermit() const {
    const auto found = std::find_if(permits_.begin(), permits_.end(), [](const auto& p) { return p->isValid(); });
    return found == permits_.end() ? nullptr : *found;
}

std::shared_ptr<Permit> RegisteredDriver::latestPermit() const {
    return permits_.empty() ? nullptr : permits_.back();
}

bool RegisteredDriver::ownsQRCode(const QRCode& code) const {
    return std::any_of(qrCodes_.begin(), qrCodes_.end(), [&](const auto& c) { return c.get() == &code; });
}

std::shared_ptr<PermitApplication> RegisteredDriver::applyForPermit(PermitDuration duration) {
    requireLoggedIn();
    ensureCanApply();
    return submit(ApplicationType::New, duration);
}

void RegisteredDriver::ensureCanApply() const {
    requireApprovedVehicle();
    if (activePermit()) throw BusinessRuleError("a driver can have only one active permit (use renewal)");
}

void RegisteredDriver::ensureCanRenew() const {
    if (!activePermit()) throw BusinessRuleError("only a valid permit can be renewed");
}

std::shared_ptr<PermitApplication> RegisteredDriver::requestRenewal(PermitDuration duration) {
    requireLoggedIn();
    ensureCanRenew();
    return submit(ApplicationType::Renewal, duration);
}

void RegisteredDriver::registerVehicle(std::shared_ptr<Vehicle> vehicle) {
    if (!vehicles_.empty()) throw BusinessRuleError("use a second-vehicle request to add another car");
    vehicles_.push_back(std::move(vehicle));
}

void RegisteredDriver::requestSecondVehicle(std::shared_ptr<Vehicle> vehicle) {
    requireLoggedIn();
    if (vehicle->licenseProof().empty()) throw BusinessRuleError("attach the proof of the car's license");
    const auto counted = std::count_if(vehicles_.begin(), vehicles_.end(),
                                       [](const auto& v) { return v->registrationStatus() != VehicleStatus::Rejected; });
    if (static_cast<std::size_t>(counted) >= config::maxVehiclesPerDriver) {      // a declined car does not count
        throw BusinessRuleError("a driver can register at most two vehicles");
    }
    // The first car (or a new request after a declined one) needs no approved car; a second car does.
    if (counted > 0 && std::none_of(vehicles_.begin(), vehicles_.end(), [](const auto& v) { return v->isApproved(); })) {
        throw BusinessRuleError("the first vehicle must be approved before adding a second");
    }
    if (std::any_of(vehicles_.begin(), vehicles_.end(), [&](const auto& v) {
            return v->getLicensePlate() == vehicle->getLicensePlate() && v->registrationStatus() != VehicleStatus::Rejected;
        })) {
        throw BusinessRuleError("this plate is already registered");
    }
    vehicles_.push_back(std::move(vehicle));
}

std::vector<std::shared_ptr<ParkingSlot>> RegisteredDriver::viewAvailableSlots() const {
    std::vector<std::shared_ptr<ParkingSlot>> slots;
    for (const auto& zone : ParkingZone::all()) {
        const auto free = zone->freeSlotsFor(category());
        slots.insert(slots.end(), free.begin(), free.end());
    }
    return slots;
}

void RegisteredDriver::payViolation(Violation& violation, PaymentMethod method) {
    requireLoggedIn();
    if (&violation.driver() != this) throw BusinessRuleError("this violation belongs to another driver");
    if (!isOnlineMethod(method)) throw BusinessRuleError("cash is paid face to face to the administrator");
    std::make_shared<Payment>(violation.fineAmount(), method, violation)->confirm();
}

int RegisteredDriver::unreadCount() const {
    return static_cast<int>(std::count_if(notifications_.begin(), notifications_.end(), [](const auto& n) { return !n.isRead(); }));
}

void RegisteredDriver::markNotificationRead(std::size_t index) {
    requireLoggedIn();
    if (index >= notifications_.size()) throw BusinessRuleError("there is no such notification");
    notifications_[index].markAsRead();
}

bool RegisteredDriver::hasNotification(const std::string& message) const {
    return std::any_of(notifications_.begin(), notifications_.end(), [&](const auto& n) { return n.message() == message; });
}

bool RegisteredDriver::hasPastViolations() const {
    return std::any_of(violations_.begin(), violations_.end(), [](const auto& v) {
        return v->status() == ViolationStatus::Approved || v->status() == ViolationStatus::Paid;
    });
}

void RegisteredDriver::requireApprovedVehicle() const {
    if (std::none_of(vehicles_.begin(), vehicles_.end(), [](const auto& v) { return v->isApproved(); })) {
        throw BusinessRuleError("register a vehicle and wait for approval first");
    }
}

std::shared_ptr<PermitApplication> RegisteredDriver::submit(ApplicationType type, PermitDuration duration) {
    if (std::any_of(applications_.begin(), applications_.end(),
                    [](const auto& a) { return a->status() == ApplicationStatus::Pending; })) {
        throw BusinessRuleError("an application is already waiting for review");
    }
    auto application = std::make_shared<PermitApplication>(*this, type, duration);
    applications_.push_back(application);
    return application;
}

RegisteredDriver::RegisteredDriver(int userId, std::string fullName, std::string username, StoredPasswordHash stored,
                                   AccountStatus status, std::string phoneNumber, std::string photo)
    : User(userId, std::move(fullName), std::move(username), std::move(stored), status),
      phoneNumber_{std::move(phoneNumber)},
      photo_{std::move(photo)} {}

void RegisteredDriver::restoreNotification(const std::string& message, TimePoint sentAt, bool read) {
    notifications_.push_back(Notification::restored(*this, message, sentAt, read));
}

// ======================= Student =======================
Student::Student(int userId, std::string fullName, std::string username, const std::string& password,
                 std::string phoneNumber, std::string studentId, std::string photo)
    : RegisteredDriver(userId, std::move(fullName), std::move(username), password, std::move(phoneNumber),
                       std::move(photo)),
      studentId_{std::move(studentId)} {}

Student::Student(int userId, std::string fullName, std::string username, StoredPasswordHash stored, AccountStatus status,
                 std::string phoneNumber, std::string studentId, std::string photo)
    : RegisteredDriver(userId, std::move(fullName), std::move(username), std::move(stored), status, std::move(phoneNumber),
                       std::move(photo)),
      studentId_{std::move(studentId)} {}

Money Student::calculatePermitFee(PermitDuration duration) const { return config::permitFee(duration); }

bool Student::payPermitFee(Permit& permit, PaymentMethod method) {
    requireLoggedIn();
    if (!isOnlineMethod(method)) throw BusinessRuleError("cash is paid face to face to the administrator");
    if (permit.fee() <= Money{}) throw BusinessRuleError("this permit has nothing to pay");
    if (permit.payment()) throw BusinessRuleError("this permit is already paid");
    std::make_shared<Payment>(permit.fee(), method, permit)->confirm();
    return true;
}

// ======================= Professor =======================
Professor::Professor(int userId, std::string fullName, std::string username, const std::string& password,
                     std::string phoneNumber, std::string universityId, std::string nationalId,
                     std::string department, std::string photo)
    : RegisteredDriver(userId, std::move(fullName), std::move(username), password, std::move(phoneNumber),
                       std::move(photo)),
      universityId_{std::move(universityId)},
      nationalId_{std::move(nationalId)},
      department_{std::move(department)} {}

Professor::Professor(int userId, std::string fullName, std::string username, StoredPasswordHash stored, AccountStatus status,
                     std::string phoneNumber, std::string universityId, std::string nationalId, std::string department,
                     std::string photo)
    : RegisteredDriver(userId, std::move(fullName), std::move(username), std::move(stored), status, std::move(phoneNumber),
                       std::move(photo)),
      universityId_{std::move(universityId)},
      nationalId_{std::move(nationalId)},
      department_{std::move(department)} {}

Money Professor::calculatePermitFee(PermitDuration duration) const {
    if (duration != PermitDuration::Annual) throw BusinessRuleError("professors receive the annual permit only");
    return Money{};
}

std::vector<std::shared_ptr<ParkingZone>> Professor::getPreferredZones() const {
    std::vector<std::shared_ptr<ParkingZone>> zones;
    for (const auto& zone : ParkingZone::all()) {
        if (zone->assignedCategory() == DriverCategory::Professor) zones.push_back(zone);
    }
    return zones;
}

}  // namespace campus
