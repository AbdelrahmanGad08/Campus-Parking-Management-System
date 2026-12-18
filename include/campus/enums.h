#ifndef CAMPUS_ENUMS_H
#define CAMPUS_ENUMS_H
// The 13 enumerations of the Section 11 class diagram (page 06).
// Enumerators are written Pending, Active ... (C++ Core Guidelines Enum.5);
// toString() returns the upper-case names used in the diagram.
#include <array>
#include <cstddef>
#include <string>

namespace campus {

namespace detail {
template <std::size_t N>
std::string pick(std::size_t index, const std::array<const char*, N>& names) {
    return names.at(index);
}
}  // namespace detail

enum class AccountStatus { Pending, Active, Rejected };
enum class ApplicationType { New, Renewal };
enum class ApplicationStatus { Pending, Approved, Rejected };
enum class PermitDuration { Monthly, Semester, Annual };
enum class PermitStatus { Pending, Active, Expired, Suspended, Revoked };
enum class VehicleStatus { Pending, Approved, Rejected };
enum class QRType { Entry, Exit, Visitor };
enum class GateStatus { Available, Unavailable };
enum class SessionStatus { Active, Closed };
enum class ViolationStatus { Pending, Approved, Rejected, Paid };
enum class PaymentMethod { Cash, Card, OnlineWallet, Fawry };
enum class DriverCategory { Student, Professor, Guest, Visitor, General };
enum class ReportType { Occupancy, Violation };

inline std::string toString(AccountStatus v) {
    return detail::pick(static_cast<std::size_t>(v), std::array{"PENDING", "ACTIVE", "REJECTED"});
}
inline std::string toString(ApplicationType v) {
    return detail::pick(static_cast<std::size_t>(v), std::array{"NEW", "RENEWAL"});
}
inline std::string toString(ApplicationStatus v) {
    return detail::pick(static_cast<std::size_t>(v), std::array{"PENDING", "APPROVED", "REJECTED"});
}
inline std::string toString(PermitDuration v) {
    return detail::pick(static_cast<std::size_t>(v), std::array{"MONTHLY", "SEMESTER", "ANNUAL"});
}
inline std::string toString(PermitStatus v) {
    return detail::pick(static_cast<std::size_t>(v),
                        std::array{"PENDING", "ACTIVE", "EXPIRED", "SUSPENDED", "REVOKED"});
}
inline std::string toString(VehicleStatus v) {
    return detail::pick(static_cast<std::size_t>(v), std::array{"PENDING", "APPROVED", "REJECTED"});
}
inline std::string toString(QRType v) {
    return detail::pick(static_cast<std::size_t>(v), std::array{"ENTRY", "EXIT", "VISITOR"});
}
inline std::string toString(GateStatus v) {
    return detail::pick(static_cast<std::size_t>(v), std::array{"AVAILABLE", "UNAVAILABLE"});
}
inline std::string toString(SessionStatus v) {
    return detail::pick(static_cast<std::size_t>(v), std::array{"ACTIVE", "CLOSED"});
}
inline std::string toString(ViolationStatus v) {
    return detail::pick(static_cast<std::size_t>(v), std::array{"PENDING", "APPROVED", "REJECTED", "PAID"});
}
inline std::string toString(PaymentMethod v) {
    return detail::pick(static_cast<std::size_t>(v), std::array{"CASH", "CARD", "ONLINE_WALLET", "FAWRY"});
}
inline std::string toString(DriverCategory v) {
    return detail::pick(static_cast<std::size_t>(v),
                        std::array{"STUDENT", "PROFESSOR", "GUEST", "VISITOR", "GENERAL"});
}
inline std::string toString(ReportType v) {
    return detail::pick(static_cast<std::size_t>(v), std::array{"OCCUPANCY", "VIOLATION"});
}

}  // namespace campus

#endif  // CAMPUS_ENUMS_H
