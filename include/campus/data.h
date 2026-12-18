#ifndef CAMPUS_DATA_H
#define CAMPUS_DATA_H
// Smaller data classes: Vehicle, Visitor, AuthorizedGuest, Notification, Report, AuditLog.
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "base.h"
#include "common.h"
#include "enums.h"
#include "permits.h"

namespace campus {

class User;
class RegisteredDriver;
class SecurityGuard;
class ParkingSession;

class SecurityGuard;

// A driver's car. Only the Security Guard can correct a plate (FR59, audited); nobody else has a setter.
class Vehicle {
public:
    explicit Vehicle(const std::string& licensePlate, std::string licenseProof = "",
                     VehicleStatus registrationStatus = VehicleStatus::Pending);
    int vehicleId() const { return vehicleId_; }
    const std::string& licenseProof() const { return licenseProof_; }
    VehicleStatus registrationStatus() const { return registrationStatus_; }
    bool isApproved() const;
    void updateStatus(VehicleStatus status);
    const std::string& getLicensePlate() const { return licensePlate_; }
    static std::string normalizePlate(const std::string& plate);   // " abc  1 " -> "ABC-1": the form used for every comparison

private:
    friend class SecurityGuard;
    void setPlate(const std::string& normalizedPlate) { licensePlate_ = normalizedPlate; }
    static inline int nextId_ = 1;
    int vehicleId_;
    std::string licensePlate_;
    std::string licenseProof_;
    VehicleStatus registrationStatus_;
};

// A visitor has no account. Only the ID and the passengers' IDs are recorded.
class Visitor {
public:
    explicit Visitor(std::string identityNumber, std::vector<std::string> passengerIds = {});
    int visitorId() const { return visitorId_; }
    const std::vector<std::string>& passengerIds() const { return passengerIds_; }
    const std::vector<std::shared_ptr<ParkingSession>>& sessions() const { return sessions_; }
    void addSession(std::shared_ptr<ParkingSession> session);
    const std::string& getIdentityNumber() const { return identityNumber_; }
    void updatePassengerIds(std::vector<std::string> ids);

private:
    static inline int nextId_ = 1;
    int visitorId_;
    std::string identityNumber_;
    std::vector<std::string> passengerIds_;
    std::vector<std::shared_ptr<ParkingSession>> sessions_;
};

// A guest (for example a constructor) who holds temporary guest permits. No user account.
class AuthorizedGuest {
public:
    AuthorizedGuest(std::string fullName, std::string nationalId, std::string photo = "");
    int guestId() const { return guestId_; }
    const std::string& fullName() const { return fullName_; }
    const std::string& photo() const { return photo_; }
    const std::vector<std::shared_ptr<GuestPermit>>& permits() const { return permits_; }
    void addPermit(std::shared_ptr<GuestPermit> permit);
    std::shared_ptr<GuestPermit> validPermit() const;     // null when the guest holds no valid permit
    const std::string& getNationalId() const { return nationalId_; }
    void updatePhoto(std::string photo);

private:
    static inline int nextId_ = 1;
    int guestId_;
    std::string fullName_;
    std::string nationalId_;
    std::string photo_;
    std::vector<std::shared_ptr<GuestPermit>> permits_;
};

// An in-app message for a registered driver, with a read/unread state (FR79).
class Notification {
public:
    Notification(RegisteredDriver& recipient, std::string message);
    const std::string& message() const { return message_; }
    TimePoint sentAt() const { return sentAt_; }
    bool isSent() const { return sent_; }
    bool isRead() const { return isRead_; }
    bool send();
    void markAsRead();
    static Notification restored(RegisteredDriver& recipient, std::string message, TimePoint sentAt, bool read);   // loading only

private:
    static inline int nextId_ = 1;
    int notificationId_;
    RegisteredDriver* recipient_;                         // non-owning
    std::string message_;
    TimePoint sentAt_{};
    bool sent_{false};
    bool isRead_{false};
};

// A message for a staff member (administrator or guard). Staff are not RegisteredDrivers, so their messages
// are kept together in one inbox, keyed by username, with the same read/unread idea as Notification.
struct StaffNotice {
    std::string message;
    TimePoint sentAt{};
    bool read{false};
};

class StaffInbox {
public:
    static constexpr std::size_t maxPerPerson = 100;                  // the oldest message is dropped after this
    void post(const std::string& username, const std::string& message);
    const std::vector<StaffNotice>& noticesOf(const std::string& username) const;      // oldest first
    std::size_t unreadCount(const std::string& username) const;
    void markAllRead(const std::string& username);
    void restore(const std::string& username, StaffNotice notice);                      // loading only
    const std::map<std::string, std::vector<StaffNotice>>& all() const { return notices_; }

private:
    std::map<std::string, std::vector<StaffNotice>> notices_;
};

// An occupancy or violation report built from the data the system holds.
class Report {
public:
    explicit Report(ReportType reportType);
    int reportId() const { return reportId_; }
    ReportType reportType() const { return reportType_; }
    TimePoint generatedAt() const { return generatedAt_; }
    const std::vector<SecurityGuard*>& recipients() const { return recipients_; }
    void addRecipient(SecurityGuard& guard);
    void generate(TimePoint startDate, TimePoint endDate);
    const std::string& getContent() const { return content_; }

private:
    static inline int nextId_ = 1;
    int reportId_;
    ReportType reportType_;
    TimePoint generatedAt_{};
    std::string content_;
    std::vector<SecurityGuard*> recipients_;              // non-owning
};

// Who did a sensitive action and when (FR60): manual entries, suspensions, revocations.
class AuditLog : public Registry<AuditLog> {
public:
    AuditLog(User& actor, std::string action);
    const std::string& action() const { return action_; }
    User& actor() const { return *actor_; }
    TimePoint performedAt() const { return performedAt_; }
    void record();                                        // only the first call counts
    static std::shared_ptr<AuditLog> restored(User& actor, std::string action, TimePoint performedAt);   // loading only
    std::string getDetails() const;

private:
    static inline int nextId_ = 1;
    int logId_;
    User* actor_;                                         // non-owning
    std::string action_;
    TimePoint performedAt_{};
    bool recorded_{false};
};

}  // namespace campus

#endif  // CAMPUS_DATA_H
