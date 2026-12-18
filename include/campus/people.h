#ifndef CAMPUS_PEOPLE_H
#define CAMPUS_PEOPLE_H
// People: User (abstract), Administrator, SecurityGuard, RegisteredDriver (abstract), Student, Professor.
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "common.h"
#include "data.h"
#include "enums.h"
#include "finance.h"
#include "parking.h"
#include "permits.h"
#include "services.h"

namespace campus {

// A password hash read back from storage (never a plain password). Used only when loading saved accounts.
struct StoredPasswordHash {
    std::string value;
};

class SqliteCampusStore;

// Abstract base of every account holder. You cannot create a plain User (Abstraction):
// role() and menuOptions() have no body here, so the compiler refuses `User u;`.
class User {
public:
    virtual ~User() = default;
    User(const User&) = delete;
    User& operator=(const User&) = delete;

    void createAccount(int userId, std::string fullName, std::string username, std::string passwordHash,
                       AccountStatus accountStatus);
    bool login(const std::string& username, const std::string& password);
    void logout();
    void requireLoggedIn() const;                               // throws BusinessRuleError: actions need a login (use case preconditions)
    void setClock(Clock clock) { clock_ = std::move(clock); }   // injected so tests can move time
    void keepAlive(const Clock& clock);                         // the web page's own session is still valid: the account session follows it
    bool isLocked() const { return clock_() < lockedUntil_; }   // too many wrong passwords: locked for a while

    int userId() const { return userId_; }
    const std::string& fullName() const { return fullName_; }
    const std::string& username() const { return username_; }
    AccountStatus accountStatus() const { return accountStatus_; }
    bool isLoggedIn() const;                                    // false once the session has been idle too long
    void activateAccount() { accountStatus_ = AccountStatus::Active; }
    void rejectAccount() { accountStatus_ = AccountStatus::Rejected; }
    const std::vector<std::shared_ptr<AuditLog>>& auditEntries() const { return auditEntries_; }
    void audit(const std::string& action);                      // write one entry to the audit log (FR60)

    virtual std::string role() const = 0;                       // each subclass names its own role
    virtual std::vector<std::string> menuOptions() const = 0;   // each role sees different actions

protected:
    User(int userId, std::string fullName, std::string username, const std::string& password,
         AccountStatus accountStatus);
    User(int userId, std::string fullName, std::string username, StoredPasswordHash stored, AccountStatus accountStatus);

private:
    int userId_{0};
    std::string fullName_;
    std::string username_;
    std::string passwordHash_;                                  // private: never readable from outside
    AccountStatus accountStatus_{AccountStatus::Pending};
    mutable bool loggedIn_{false};                              // mutable: a const check may end an idle session
    mutable TimePoint lastActivity_{};
    Clock clock_{now};
    int failedLogins_{0};
    TimePoint lockedUntil_{};
    void expireIfIdle() const;
    friend class SqliteCampusStore;                             // the only reader of the password hash, for saving
    friend class AuditLog;                                      // only a recorded entry may attach itself
    void addAuditEntry(std::shared_ptr<AuditLog> entry) { auditEntries_.push_back(std::move(entry)); }
    std::vector<std::shared_ptr<AuditLog>> auditEntries_;
};

// Reviews applications, vehicles and violations; manages permits, zones and reports.
class Administrator : public User {
public:
    Administrator(int userId, std::string fullName, std::string username, const std::string& password,
                  std::string employeeId, std::shared_ptr<UniversityDatabase> universityDb = nullptr);
    std::string role() const override { return "Administrator"; }
    std::vector<std::string> menuOptions() const override;
    const std::string& employeeId() const { return employeeId_; }

    bool reviewPermitApplication(PermitApplication& application);
    bool verifyEligibility(const RegisteredDriver& driver) const;
    std::shared_ptr<Permit> issuePermit(PermitApplication& application);
    void suspendPermit(Permit& permit);
    void revokePermit(Permit& permit);
    bool reviewVehicleRequest(Vehicle& vehicle);
    bool reviewViolation(Violation& violation, bool approve, Money fineAmount);
    void recordOfflinePayment(Payment& payment);
    std::shared_ptr<GuestPermit> issueGuestPermit(AuthorizedGuest& guest, const std::string& visitReason = "Official visit",
                                                  int vehicleLimit = 1, int days = 60);
    void configureParkingZone(ParkingZone& zone);
    std::shared_ptr<Report> generateReport(ReportType type);
    void sendOccupancyReport(const std::shared_ptr<Report>& report, SecurityGuard& guard);
    // FR14, FR13: messages to drivers. A permit warning is sent once per permit and day.
    void announce(RegisteredDriver& driver, const std::string& message);
    int announceToAll(const std::vector<std::shared_ptr<RegisteredDriver>>& drivers, const std::string& message);
    int warnExpiringPermits(const std::vector<std::shared_ptr<RegisteredDriver>>& drivers, TimePoint at, int withinDays);
    // FR51: accept or decline a second-car request; the driver is told. Accepting needs the license proof.
    void decideVehicleRequest(RegisteredDriver& owner, Vehicle& vehicle, bool accept);
    void assignZoneCategory(ParkingZone& zone, DriverCategory category);          // FR27
    void sendGuestToGuard(const std::shared_ptr<AuthorizedGuest>& guest, SecurityGuard& guard);   // FR63
    // FR46, FR48: the driver stands at the desk, so the administrator files the application.
    std::shared_ptr<PermitApplication> createApplication(RegisteredDriver& driver, ApplicationType type, PermitDuration duration);
    std::vector<std::shared_ptr<AuditLog>> viewAuditLog() const;   // everyone's entries; Administrator only

private:
    std::string employeeId_;
    std::shared_ptr<UniversityDatabase> universityDb_;          // an interface, injected (Dependency Inversion)
};

// Checks drivers at the gate, registers visitors and reports violations.
class SecurityGuard : public User {
public:
    SecurityGuard(int userId, std::string fullName, std::string username, const std::string& password,
                  std::string employeeId, std::shared_ptr<CampusParking> campus,
                  std::shared_ptr<DriverRepository> drivers = nullptr,
                  std::shared_ptr<UniversityDatabase> universityDb = nullptr);
    std::string role() const override { return "Security Guard"; }
    std::vector<std::string> menuOptions() const override;
    const std::string& employeeId() const { return employeeId_; }
    const std::vector<std::shared_ptr<Report>>& reports() const { return reports_; }

    bool verifyDriver(const RegisteredDriver& driver, const std::string& plate) const;
    // The guard presses OK: the counter changes and the gate opens together, or neither happens.
    bool authorizeEntry(const Vehicle& vehicle, Gate& gate);
    bool authorizeExit(const Vehicle& vehicle, Gate& gate);
    std::shared_ptr<RegisteredDriver> searchDriver(const std::string& id) const;   // [0..1]: may be null
    std::shared_ptr<RegisteredDriver> searchDriverByName(const std::string& fullName) const;
    void correctPlate(RegisteredDriver& driver, Vehicle& vehicle, const std::string& newPlate);   // FR59, audited
    std::optional<DriverCategory> lookUpUniversityRecord(const std::string& universityId) const;   // FR58
    void receiveGuestAuthorization(std::shared_ptr<AuthorizedGuest> guest);         // FR63
    std::shared_ptr<AuthorizedGuest> findAuthorizedGuest(const std::string& nationalId) const;
    void registerVisitor(std::shared_ptr<Visitor> visitor);
    bool verifyGuest(const AuthorizedGuest& guest) const;
    void submitViolation(const std::shared_ptr<Violation>& violation);
    void recordVisitorPayment(Payment& payment);
    void receiveReport(std::shared_ptr<Report> report);

private:
    std::string employeeId_;
    std::shared_ptr<CampusParking> campus_;                     // the guard updates the one campus counter
    std::shared_ptr<DriverRepository> drivers_;
    std::shared_ptr<UniversityDatabase> universityDb_;
    std::vector<std::shared_ptr<AuthorizedGuest>> authorizedGuests_;
    std::vector<std::shared_ptr<Visitor>> visitors_;
    std::vector<std::shared_ptr<Violation>> submittedViolations_;
    std::vector<std::shared_ptr<Report>> reports_;
};

// Abstract driver (Student or Professor). Category, university id and the fee rule differ per subclass.
class RegisteredDriver : public User {
public:
    const std::string& phoneNumber() const { return phoneNumber_; }
    const std::string& photo() const { return photo_; }
    const std::vector<std::shared_ptr<Vehicle>>& vehicles() const { return vehicles_; }
    const std::vector<std::shared_ptr<Permit>>& permits() const { return permits_; }
    const std::vector<Notification>& notifications() const { return notifications_; }
    const std::vector<std::shared_ptr<QRCode>>& qrCodes() const { return qrCodes_; }
    bool isInside() const { return isInside_; }
    void setInside(bool inside) { isInside_ = inside; }
    std::shared_ptr<Permit> activePermit() const;               // null when no valid permit
    std::shared_ptr<Permit> latestPermit() const;

    virtual DriverCategory category() const = 0;
    virtual const std::string& universityId() const = 0;
    virtual Money calculatePermitFee(PermitDuration duration) const = 0;

    std::string role() const override;
    std::vector<std::string> menuOptions() const override;

    std::shared_ptr<PermitApplication> applyForPermit(PermitDuration duration);
    std::shared_ptr<PermitApplication> requestRenewal(PermitDuration duration);
    void registerVehicle(std::shared_ptr<Vehicle> vehicle);
    void requestSecondVehicle(std::shared_ptr<Vehicle> vehicle);
    std::vector<std::shared_ptr<ParkingSlot>> viewAvailableSlots() const;
    std::vector<std::shared_ptr<Violation>> viewViolations() const { return violations_; }
    bool hasPastViolations() const;
    void payViolation(Violation& violation, PaymentMethod method);   // online methods only (FR15, FR17-19)
    int unreadCount() const;                                    // FR79
    void markNotificationRead(std::size_t index);
    bool hasNotification(const std::string& message) const;

    void addPermit(std::shared_ptr<Permit> permit) {
        permit->setOwner(*this);
        permits_.push_back(std::move(permit));
    }
    void receiveViolation(std::shared_ptr<Violation> violation) { violations_.push_back(std::move(violation)); }
    void receiveNotification(Notification notification) { notifications_.push_back(std::move(notification)); }
    void restoreVehicle(std::shared_ptr<Vehicle> vehicle) { vehicles_.push_back(std::move(vehicle)); }   // loading only: no rules
    void restoreNotification(const std::string& message, TimePoint sentAt, bool read);
    void receiveQRCode(std::shared_ptr<QRCode> code) { qrCodes_.push_back(std::move(code)); }
    bool ownsQRCode(const QRCode& code) const;

protected:
    RegisteredDriver(int userId, std::string fullName, std::string username, const std::string& password,
                     std::string phoneNumber, std::string photo);
    RegisteredDriver(int userId, std::string fullName, std::string username, StoredPasswordHash stored,
                     AccountStatus status, std::string phoneNumber, std::string photo);

private:
    friend class Administrator;                                 // files applications for a driver at the desk
    std::shared_ptr<PermitApplication> submit(ApplicationType type, PermitDuration duration);
    void requireApprovedVehicle() const;
    void ensureCanApply() const;
    void ensureCanRenew() const;

    std::string phoneNumber_;
    std::string photo_;
    std::vector<std::shared_ptr<Vehicle>> vehicles_;
    std::vector<std::shared_ptr<PermitApplication>> applications_;
    std::vector<std::shared_ptr<Permit>> permits_;
    std::vector<std::shared_ptr<Violation>> violations_;
    std::vector<Notification> notifications_;
    std::vector<std::shared_ptr<QRCode>> qrCodes_;
    bool isInside_{false};
};

// Students pay for permits (monthly, semester or annual).
class Student : public RegisteredDriver {
public:
    Student(int userId, std::string fullName, std::string username, const std::string& password,
            std::string phoneNumber, std::string studentId, std::string photo = "");
    Student(int userId, std::string fullName, std::string username, StoredPasswordHash stored, AccountStatus status,
            std::string phoneNumber, std::string studentId, std::string photo);
    DriverCategory category() const override { return DriverCategory::Student; }
    const std::string& universityId() const override { return studentId_; }
    Money calculatePermitFee(PermitDuration duration) const override;
    bool payPermitFee(Permit& permit, PaymentMethod method = PaymentMethod::Card);   // online methods only

private:
    std::string studentId_;
};

// Professors get the annual permit for free and have priority zones.
class Professor : public RegisteredDriver {
public:
    Professor(int userId, std::string fullName, std::string username, const std::string& password,
              std::string phoneNumber, std::string universityId, std::string nationalId, std::string department,
              std::string photo = "");
    Professor(int userId, std::string fullName, std::string username, StoredPasswordHash stored, AccountStatus status,
              std::string phoneNumber, std::string universityId, std::string nationalId, std::string department,
              std::string photo);
    DriverCategory category() const override { return DriverCategory::Professor; }
    const std::string& nationalId() const { return nationalId_; }
    const std::string& universityId() const override { return universityId_; }
    const std::string& department() const { return department_; }
    Money calculatePermitFee(PermitDuration duration) const override;
    std::vector<std::shared_ptr<ParkingZone>> getPreferredZones() const;

private:
    std::string universityId_;
    std::string nationalId_;
    std::string department_;
};

}  // namespace campus

#endif  // CAMPUS_PEOPLE_H
