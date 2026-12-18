#ifndef CAMPUS_COMMON_H
#define CAMPUS_COMMON_H
// Domain data types shared by every layer: Money (the "Decimal" of the diagram),
// dates and times, and the exceptions the model throws.
#include <chrono>
#include <cstddef>
#include <functional>
#include <ratio>
#include <stdexcept>
#include <string>

namespace campus {

using TimePoint = std::chrono::system_clock::time_point;
using Clock = std::function<TimePoint()>;
using Days = std::chrono::duration<int, std::ratio<86400>>;

TimePoint now();
TimePoint startOfDay(TimePoint t);         // a "Date": a time point cut to midnight (UTC)
TimePoint today();
std::string formatDate(TimePoint t);       // 2026-12-14
std::string formatDateTime(TimePoint t);   // 2026-12-14 02:48:28
std::string zeroPad(long long value, std::size_t width);   // 42, 5 -> "00042" (no printf-style varargs)

// Money in EGP, stored as whole piasters so that arithmetic is exact (no double rounding).
class Money {
public:
    constexpr Money() = default;
    constexpr explicit Money(long long egp) : piasters_{egp * 100} {}
    static constexpr Money fromPiasters(long long piasters) {
        Money m;
        m.piasters_ = piasters;
        return m;
    }
    constexpr long long piasters() const { return piasters_; }
    std::string toString() const;          // "45" or "45.50"

    friend constexpr Money operator+(Money a, Money b) { return fromPiasters(a.piasters_ + b.piasters_); }
    friend constexpr Money operator-(Money a, Money b) { return fromPiasters(a.piasters_ - b.piasters_); }
    friend constexpr Money operator*(Money a, long long n) { return fromPiasters(a.piasters_ * n); }
    friend constexpr bool operator==(Money a, Money b) { return a.piasters_ == b.piasters_; }
    friend constexpr bool operator!=(Money a, Money b) { return !(a == b); }
    friend constexpr bool operator<(Money a, Money b) { return a.piasters_ < b.piasters_; }
    friend constexpr bool operator>(Money a, Money b) { return b < a; }
    friend constexpr bool operator<=(Money a, Money b) { return !(b < a); }
    friend constexpr bool operator>=(Money a, Money b) { return !(a < b); }

private:
    long long piasters_{0};
};

// ---- errors: thrown by the model, caught by controllers and turned into a message ----
class ParkingError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};
class ValidationError : public ParkingError {      // a value is not acceptable (empty name, capacity < 1 ...)
public:
    using ParkingError::ParkingError;
};
class StorageError : public ParkingError {         // the saved data cannot be read or written
public:
    using ParkingError::ParkingError;
};
class BusinessRuleError : public ParkingError {    // a Phase 1 rule forbids the operation
public:
    using ParkingError::ParkingError;
};

}  // namespace campus

#endif  // CAMPUS_COMMON_H
