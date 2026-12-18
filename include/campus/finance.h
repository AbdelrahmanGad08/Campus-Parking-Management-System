#ifndef CAMPUS_FINANCE_H
#define CAMPUS_FINANCE_H
// Money-related classes: Payment, Violation, ParkingSession.
#include <memory>
#include <string>

#include "base.h"
#include "common.h"
#include "data.h"
#include "enums.h"
#include "parking.h"

namespace campus {

class RegisteredDriver;

// FR17-19: Fawry, online wallets and cards (Paymob). The prototype only names the gateway; no real money moves.
inline bool isOnlineMethod(PaymentMethod method) { return method != PaymentMethod::Cash; }
inline std::string gatewayName(PaymentMethod method) {
    switch (method) {
        case PaymentMethod::Cash: return "face to face";
        case PaymentMethod::Card: return "Paymob";
        case PaymentMethod::OnlineWallet: return "Vodafone Cash wallet";
        case PaymentMethod::Fawry: return "Fawry";
    }
    return "unknown";
}

// A successful transaction. It settles exactly one Permit, Violation or ParkingSession.
class Payment : public std::enable_shared_from_this<Payment> {
public:
    Payment(Money amount, PaymentMethod method, Payable& settles);
    // Loading only: a payment already confirmed on `paidAt`; nothing is triggered.
    Payment(Money amount, PaymentMethod method, Payable& settles, TimePoint paidAt);
    int paymentId() const { return paymentId_; }
    TimePoint paymentDate() const { return paymentDate_; }
    Payable& settles() const { return *settles_; }
    bool isConfirmed() const { return confirmed_; }
    Money getAmount() const { return amount_; }
    PaymentMethod getMethod() const { return method_; }
    void confirm();                                      // money received: the paid item reacts to it

private:
    static inline int nextId_ = 1;
    int paymentId_;
    Money amount_;
    TimePoint paymentDate_;
    PaymentMethod method_;
    Payable* settles_;                                   // non-owning
    bool confirmed_{false};
};

// A violation reported by the guard. The Administrator approves it and sets the fine.
class Violation : public Payable, public Registry<Violation> {
public:
    Violation(RegisteredDriver& driver, std::shared_ptr<Vehicle> vehicle, std::string description,
              std::string cameraEvidence = "");
    // Loading only: a violation exactly as it was saved.
    Violation(RegisteredDriver& driver, std::shared_ptr<Vehicle> vehicle, std::string description, std::string cameraEvidence,
              TimePoint date, Money fine, ViolationStatus status);
    int violationId() const { return violationId_; }
    RegisteredDriver& driver() const { return *driver_; }
    const std::shared_ptr<Vehicle>& vehicle() const { return vehicle_; }
    const std::string& description() const { return description_; }
    TimePoint violationDate() const { return violationDate_; }
    const std::string& cameraEvidence() const { return cameraEvidence_; }
    Money fineAmount() const { return fineAmount_; }
    ViolationStatus status() const { return status_; }
    void setFine(Money amount);
    void approve();
    void reject();
    void markAsPaid();
    bool isPaid() const;
    void onPaymentSettled(const std::shared_ptr<Payment>& payment) override;

private:
    static inline int nextId_ = 1;
    int violationId_;
    RegisteredDriver* driver_;                           // non-owning
    std::shared_ptr<Vehicle> vehicle_;
    std::string description_;
    TimePoint violationDate_;
    std::string cameraEvidence_;
    Money fineAmount_{};
    ViolationStatus status_{ViolationStatus::Pending};
};

// A visitor's stay (visitors only, Phase 2 decision). Registered drivers do not use sessions.
class ParkingSession : public Payable {
public:
    ParkingSession(Visitor& visitor, Gate& entryGate, TimePoint visitorFeeStart, Clock clock = now);
    int sessionId() const { return sessionId_; }
    Visitor& visitor() const { return *visitor_; }
    bool hasStarted() const { return started_; }
    SessionStatus status() const { return status_; }
    TimePoint entryTime() const { return entryTime_; }
    TimePoint exitTime() const { return exitTime_; }
    TimePoint visitorFeeStart() const { return visitorFeeStart_; }
    const std::shared_ptr<Payment>& payment() const { return payment_; }
    const std::shared_ptr<QRCode>& qrCode() const { return qrCode_; }
    void attachQRCode(std::shared_ptr<QRCode> code);
    void startSession();
    void endSession(Gate* exitGate = nullptr);
    int getDuration() const;                             // whole minutes since the fee timer started
    Money calculateVisitorFee() const;
    bool isActive() const;
    void onPaymentSettled(const std::shared_ptr<Payment>& payment) override;

private:
    static inline int nextId_ = 1;
    int sessionId_;
    Visitor* visitor_;                                   // non-owning
    Gate* entryGate_;                                    // non-owning
    Gate* exitGate_{nullptr};
    std::shared_ptr<QRCode> qrCode_;
    std::shared_ptr<Payment> payment_;
    Clock clock_;
    bool started_{false};
    TimePoint entryTime_{};
    TimePoint exitTime_{};
    TimePoint visitorFeeStart_;
    SessionStatus status_{SessionStatus::Active};
    bool hasFinalFee_{false};
    Money finalFee_{};
};

}  // namespace campus

#endif  // CAMPUS_FINANCE_H
