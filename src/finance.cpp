#include "campus/finance.h"

#include <utility>

#include "campus/config.h"
#include "campus/people.h"

namespace campus {

// ---- Payment ----
Payment::Payment(Money amount, PaymentMethod method, Payable& settles)
    : paymentId_{nextId_++}, amount_{amount}, paymentDate_{now()}, method_{method}, settles_{&settles} {
    if (amount_ <= Money{}) throw ValidationError("a payment must be more than zero");
}

Payment::Payment(Money amount, PaymentMethod method, Payable& settles, TimePoint paidAt)
    : paymentId_{nextId_++}, amount_{amount}, paymentDate_{paidAt}, method_{method}, settles_{&settles}, confirmed_{true} {
    if (amount_ <= Money{}) throw ValidationError("a payment must be more than zero");
}

void Payment::confirm() {
    if (confirmed_) throw BusinessRuleError("this payment is already recorded");
    confirmed_ = true;
    settles_->onPaymentSettled(shared_from_this());      // polymorphic: permit, violation or session
}

// ---- Violation ----
Violation::Violation(RegisteredDriver& driver, std::shared_ptr<Vehicle> vehicle, std::string description,
                     std::string cameraEvidence)
    : violationId_{nextId_++},
      driver_{&driver},
      vehicle_{std::move(vehicle)},
      description_{std::move(description)},
      violationDate_{now()},
      cameraEvidence_{std::move(cameraEvidence)} {
    if (description_.empty()) throw ValidationError("a violation needs a description");
}

Violation::Violation(RegisteredDriver& driver, std::shared_ptr<Vehicle> vehicle, std::string description,
                     std::string cameraEvidence, TimePoint date, Money fine, ViolationStatus status)
    : violationId_{nextId_++},
      driver_{&driver},
      vehicle_{std::move(vehicle)},
      description_{std::move(description)},
      violationDate_{date},
      cameraEvidence_{std::move(cameraEvidence)},
      fineAmount_{fine},
      status_{status} {
    if (description_.empty()) throw ValidationError("a violation needs a description");
}

void Violation::setFine(Money amount) {
    if (status_ != ViolationStatus::Pending) throw BusinessRuleError("the fine can only be set while the violation is pending");
    if (amount <= Money{}) throw ValidationError("the fine must be more than zero");
    fineAmount_ = amount;
}

void Violation::approve() {
    if (status_ != ViolationStatus::Pending) throw BusinessRuleError("only a pending violation can be approved");
    if (fineAmount_ <= Money{}) throw BusinessRuleError("set the fine before approving");
    status_ = ViolationStatus::Approved;
}

void Violation::reject() {
    if (status_ != ViolationStatus::Pending) throw BusinessRuleError("only a pending violation can be rejected");
    status_ = ViolationStatus::Rejected;
}

void Violation::markAsPaid() {
    if (status_ != ViolationStatus::Approved) throw BusinessRuleError("only an approved violation can be paid");
    status_ = ViolationStatus::Paid;
}

bool Violation::isPaid() const { return status_ == ViolationStatus::Paid; }
void Violation::onPaymentSettled(const std::shared_ptr<Payment>& /*payment*/) { markAsPaid(); }

// ---- ParkingSession ----
ParkingSession::ParkingSession(Visitor& visitor, Gate& entryGate, TimePoint visitorFeeStart, Clock clock)
    : sessionId_{nextId_++},
      visitor_{&visitor},
      entryGate_{&entryGate},
      clock_{std::move(clock)},
      visitorFeeStart_{visitorFeeStart} {}

void ParkingSession::attachQRCode(std::shared_ptr<QRCode> code) { qrCode_ = std::move(code); }

void ParkingSession::startSession() {
    if (started_) throw BusinessRuleError("this session has already started");
    started_ = true;
    entryTime_ = clock_();
    status_ = SessionStatus::Active;
}

void ParkingSession::endSession(Gate* exitGate) {
    if (!isActive()) throw BusinessRuleError("there is no active session to end");
    if (calculateVisitorFee() > Money{} && !payment_) {
        throw BusinessRuleError("the stay fee must be paid before the visitor leaves");
    }
    exitTime_ = clock_();
    exitGate_ = exitGate;
    finalFee_ = calculateVisitorFee();
    hasFinalFee_ = true;
    status_ = SessionStatus::Closed;
}

int ParkingSession::getDuration() const {
    const TimePoint end = status_ == SessionStatus::Closed ? exitTime_ : clock_();
    const auto minutes = std::chrono::duration_cast<std::chrono::minutes>(end - visitorFeeStart_).count();
    return minutes < 0 ? 0 : static_cast<int>(minutes);
}

// First 15 min free, then 30 EGP, then +15 EGP per completed 10 min after minute 15.
Money ParkingSession::calculateVisitorFee() const {
    if (hasFinalFee_) return finalFee_;
    const int minutes = getDuration();
    if (minutes <= config::visitorFreeMinutes) return Money{};
    const int extraBlocks = (minutes - config::visitorFreeMinutes) / config::visitorStepMinutes;
    return config::visitorFirstFee + config::visitorStepFee * extraBlocks;
}

bool ParkingSession::isActive() const { return started_ && status_ == SessionStatus::Active; }
void ParkingSession::onPaymentSettled(const std::shared_ptr<Payment>& payment) { payment_ = payment; }

}  // namespace campus
