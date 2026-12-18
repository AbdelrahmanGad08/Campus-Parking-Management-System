#ifndef CAMPUS_BASE_H
#define CAMPUS_BASE_H
// Two small abstractions used by several model classes.
#include <algorithm>
#include <memory>
#include <vector>

namespace campus {

class Payment;

// Anything a Payment can settle: a Permit, a Violation or a ParkingSession (Phase 2 rule:
// a payment is linked to exactly one of them). Each one reacts in its own way (polymorphism).
class Payable {
public:
    virtual ~Payable() = default;
    virtual void onPaymentSettled(const std::shared_ptr<Payment>& payment) = 0;

    Payable(const Payable&) = delete;                  // C.67: a polymorphic class is not copied
    Payable& operator=(const Payable&) = delete;

protected:
    Payable() = default;
};

// Keeps every "official" object of a class in memory. Stand-in for the Data Management
// layer (requirement 3): JSON/SQLite repositories will replace it.
// T must be created with std::make_shared before registerSelf() is called.
// Known trade-off (C++ Core Guidelines I.2): this is shared, non-const static state. It is a
// deliberate stand-in until requirement 3 replaces it with repositories that are passed in.
// Until then, tests call clear() on each registry (Violation, ParkingZone, AuditLog) to start clean.
template <class T>
class Registry : public std::enable_shared_from_this<T> {
public:
    void registerSelf() {
        auto self = this->shared_from_this();
        if (std::find(instances_.begin(), instances_.end(), self) == instances_.end()) {
            instances_.push_back(std::move(self));
        }
    }
    static std::vector<std::shared_ptr<T>> all() { return instances_; }
    static void clear() { instances_.clear(); }

protected:
    Registry() = default;
    ~Registry() = default;

private:
    static inline std::vector<std::shared_ptr<T>> instances_;
};

}  // namespace campus

#endif  // CAMPUS_BASE_H
