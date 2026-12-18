#include "campus/permits.h"

#include <algorithm>
#include <string>
#include <utility>

#include "campus/config.h"
#include "campus/security.h"

namespace campus {

namespace {
TimePoint plusDays(TimePoint date, int days) { return date + Days{days}; }
}  // namespace

// ---- AbstractPermit ----
AbstractPermit::AbstractPermit(std::string permitId, TimePoint issueDate, TimePoint expiryDate, PermitStatus status)
    : expiryDate_{expiryDate}, status_{status}, permitId_{std::move(permitId)}, issueDate_{issueDate} {
    if (permitId_.empty()) throw ValidationError("a permit needs an id");
    if (expiryDate_ < issueDate_) throw ValidationError("a permit cannot expire before it is issued");
}

bool AbstractPermit::isValid() const {
    return status_ == PermitStatus::Active && today() <= expiryDate_;
}

void AbstractPermit::suspend() {
    if (status_ != PermitStatus::Active) throw BusinessRuleError("only an active permit can be suspended");
    status_ = PermitStatus::Suspended;
}

void AbstractPermit::revoke() {
    if (status_ == PermitStatus::Revoked) throw BusinessRuleError("the permit is already revoked");
    status_ = PermitStatus::Revoked;
}

// ---- Permit ----

Permit::Permit(PermitDuration duration, Money fee, TimePoint issueDate)
    : AbstractPermit("P-" + zeroPad(nextNumber_++, 5), issueDate,
                     plusDays(issueDate, config::permitDays(duration)), PermitStatus::Pending),
      fee_{fee} {}

Permit::Permit(std::string permitId, TimePoint issueDate, TimePoint expiryDate, PermitStatus status, Money fee)
    : AbstractPermit(std::move(permitId), issueDate, expiryDate, status), fee_{fee} {
    const std::string& id = this->permitId();                    // keep new ids ahead of saved ones: "P-00007" -> next is 8
    if (id.rfind("P-", 0) == 0 && id.find_first_not_of("0123456789", 2) == std::string::npos && id.size() > 2 && id.size() < 12) {
        nextNumber_ = std::max(nextNumber_, std::stoi(id.substr(2)) + 1);
    }
}

void Permit::activate() {
    if (status_ == PermitStatus::Revoked || status_ == PermitStatus::Suspended) {
        throw BusinessRuleError("a revoked or suspended permit cannot be activated");
    }
    status_ = PermitStatus::Active;
}

void Permit::extendExpiry(PermitDuration duration, Money newFee) {
    if (!isValid()) throw BusinessRuleError("only a valid permit can be renewed");
    expiryDate_ = plusDays(expiryDate_, config::permitDays(duration));
    fee_ = newFee;
    payment_.reset();                                   // the new fee has not been paid yet
}

void Permit::onPaymentSettled(const std::shared_ptr<Payment>& payment) {
    payment_ = payment;
    if (status_ == PermitStatus::Pending) activate();
}

// ---- GuestPermit ----
GuestPermit::GuestPermit(std::string visitReason, int vehicleLimit, TimePoint issueDate, int days)
    : AbstractPermit(randomDigits(10), issueDate, plusDays(issueDate, days > 0 ? days : 1),
                     PermitStatus::Active),             // Phase 1: a guest permit has a 10-digit id
      visitReason_{std::move(visitReason)},
      vehicleLimit_{vehicleLimit} {
    if (vehicleLimit_ < config::guestVehicleLimitMin || vehicleLimit_ > config::guestVehicleLimitMax) {
        throw ValidationError("a guest permit allows 1 to 2 vehicles");
    }
    if (days < 1 || days > config::guestPermitMaxDays) throw ValidationError("a guest permit lasts at most 2 months");
    if (visitReason_.empty()) throw ValidationError("a guest permit needs a visit reason");
}

bool GuestPermit::isVehicleLimitReached(int vehicleCount) const { return vehicleCount >= vehicleLimit_; }

// ---- PermitApplication ----
PermitApplication::PermitApplication(RegisteredDriver& applicant, ApplicationType type,
                                     PermitDuration requestedDuration)
    : applicationId_{nextId_++},
      applicant_{&applicant},
      submissionDate_{now()},
      applicationType_{type},
      requestedDuration_{requestedDuration} {}

void PermitApplication::linkPermit(std::shared_ptr<Permit> permit) {
    if (permit_) throw BusinessRuleError("a permit was already issued for this application");
    permit_ = std::move(permit);
}

void PermitApplication::approve() { decide(ApplicationStatus::Approved); }
void PermitApplication::reject() { decide(ApplicationStatus::Rejected); }
bool PermitApplication::isApproved() const { return status_ == ApplicationStatus::Approved; }

void PermitApplication::decide(ApplicationStatus newStatus) {
    if (status_ != ApplicationStatus::Pending) throw BusinessRuleError("this application has already been decided");
    status_ = newStatus;
}

}  // namespace campus
