#ifndef CAMPUS_PERMITS_H
#define CAMPUS_PERMITS_H
// Permits: AbstractPermit (shared base), Permit, GuestPermit, PermitApplication.
#include <memory>
#include <string>

#include "base.h"
#include "common.h"
#include "enums.h"

namespace campus {

class RegisteredDriver;

// What Permit and GuestPermit have in common (a refinement of the Phase 2 diagram).
// It is abstract: kind() has no body here, so only the two permit classes can exist.
class AbstractPermit {
public:
    virtual ~AbstractPermit() = default;
    AbstractPermit(const AbstractPermit&) = delete;
    AbstractPermit& operator=(const AbstractPermit&) = delete;

    const std::string& permitId() const { return permitId_; }
    TimePoint issueDate() const { return issueDate_; }
    TimePoint expiryDate() const { return expiryDate_; }
    PermitStatus status() const { return status_; }
    bool isValid() const;
    void suspend();
    void revoke();
    virtual std::string kind() const = 0;

protected:
    AbstractPermit(std::string permitId, TimePoint issueDate, TimePoint expiryDate, PermitStatus status);
    TimePoint expiryDate_;
    PermitStatus status_;

private:
    std::string permitId_;
    TimePoint issueDate_;
};

// A driver's permit. A student's permit becomes active only after payment.
class Permit : public AbstractPermit, public Payable {
public:
    Permit(PermitDuration duration, Money fee, TimePoint issueDate = today());
    // Loading only: a permit exactly as it was saved (its own id, dates and status).
    Permit(std::string permitId, TimePoint issueDate, TimePoint expiryDate, PermitStatus status, Money fee);
    void restorePayment(std::shared_ptr<Payment> payment) { payment_ = std::move(payment); }
    Money fee() const { return fee_; }
    const std::shared_ptr<Payment>& payment() const { return payment_; }
    void activate();
    RegisteredDriver* owner() const { return owner_; }          // null until a driver holds it
    void setOwner(RegisteredDriver& owner) { owner_ = &owner; }
    void extendExpiry(PermitDuration duration, Money newFee);   // renewal keeps the same permit (FR78)
    void onPaymentSettled(const std::shared_ptr<Payment>& payment) override;
    std::string kind() const override { return "Driver permit"; }

private:
    static inline int nextNumber_ = 1;
    Money fee_;
    std::shared_ptr<Payment> payment_;
    RegisteredDriver* owner_{nullptr};                  // non-owning: the driver outlives the permit
};

// A temporary permit for an authorized guest (maximum 2 months, 1-2 vehicles).
class GuestPermit : public AbstractPermit {
public:
    GuestPermit(std::string visitReason, int vehicleLimit, TimePoint issueDate = today(), int days = 60);
    int vehicleLimit() const { return vehicleLimit_; }
    const std::string& getVisitReason() const { return visitReason_; }
    bool isVehicleLimitReached(int vehicleCount) const;
    std::string kind() const override { return "Guest permit"; }

private:
    static inline int nextNumber_ = 1;
    std::string visitReason_;
    int vehicleLimit_;
};

// A driver's request for a new permit or a renewal. The Administrator decides it.
class PermitApplication {
public:
    PermitApplication(RegisteredDriver& applicant, ApplicationType type, PermitDuration requestedDuration);
    int applicationId() const { return applicationId_; }
    RegisteredDriver& applicant() const { return *applicant_; }
    ApplicationType applicationType() const { return applicationType_; }
    PermitDuration requestedDuration() const { return requestedDuration_; }
    ApplicationStatus status() const { return status_; }
    TimePoint submissionDate() const { return submissionDate_; }
    const std::shared_ptr<Permit>& permit() const { return permit_; }
    const std::string& createdBy() const { return createdBy_; }          // empty: the driver applied in the app
    void recordCreator(std::string staffUsername) { createdBy_ = std::move(staffUsername); }   // FR46: filed at the desk
    void linkPermit(std::shared_ptr<Permit> permit);    // an application results in at most one permit
    void approve();
    void reject();
    bool isApproved() const;

private:
    void decide(ApplicationStatus newStatus);
    static inline int nextId_ = 1;
    int applicationId_;
    RegisteredDriver* applicant_;                       // non-owning: the driver outlives the application
    TimePoint submissionDate_;
    ApplicationType applicationType_;
    PermitDuration requestedDuration_;
    ApplicationStatus status_{ApplicationStatus::Pending};
    std::shared_ptr<Permit> permit_;
    std::string createdBy_;
};

}  // namespace campus

#endif  // CAMPUS_PERMITS_H
