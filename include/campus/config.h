#ifndef CAMPUS_CONFIG_H
#define CAMPUS_CONFIG_H
// Prototype settings in one place.
// Values marked PLACEHOLDER are not in the Phase 1 SRS (it only says permit prices exist).
// Change them here; nothing else has to change.
#include <cstddef>

#include "common.h"
#include "enums.h"

namespace campus::config {

// PLACEHOLDER permit price (EGP) for students. Professors get the annual permit free (Phase 1).
constexpr Money permitFee(PermitDuration d) {
    switch (d) {
        case PermitDuration::Monthly: return Money{300};
        case PermitDuration::Semester: return Money{1000};
        case PermitDuration::Annual: return Money{2500};
    }
    return Money{};
}

// PLACEHOLDER permit length in days.
constexpr int permitDays(PermitDuration d) {
    switch (d) {
        case PermitDuration::Monthly: return 30;
        case PermitDuration::Semester: return 120;
        case PermitDuration::Annual: return 365;
    }
    return 0;
}

// Accounts and security. Not in the Phase 1 SRS: sensible prototype values, change them here.
constexpr std::size_t minPasswordLength = 8;         // length beats complexity (NIST 800-63B), plus one letter and one digit
constexpr int maxFailedLogins = 5;                   // then the account locks
constexpr int lockoutMinutes = 15;
constexpr int sessionIdleMinutes = 15;               // a session with no action for this long ends
constexpr int qrValidMinutes = 10;                   // an Entry/Exit QR code expires (visitor codes do not)
constexpr std::size_t saltLength = 16;               // hex characters of random salt per password
constexpr std::size_t qrCodeLength = 12;             // hex characters of a QR code id (48 random bits)
constexpr unsigned passwordHashIterations = 60000;   // PBKDF2 rounds. OWASP advises far more (600000) for production;
                                                     // the count is stored with each hash, so it can be raised later.
constexpr int firstDriverId = 1000;
constexpr int gateRangeMeters = 200;                // Phase 1 FR10/FR77: the QR appears within 200 m of the gate
constexpr int professorReservedSlots = 2;            // DESIGN DECISION (FR62): kept free for professors in zones near a building

constexpr std::size_t maxVehiclesPerDriver = 2;      // Phase 1: at most two cars
constexpr int guestPermitMaxDays = 60;               // Phase 1: at most 2 months
constexpr int guestVehicleLimitMin = 1;              // Phase 1: 1-2 vehicles
constexpr int guestVehicleLimitMax = 2;

// Visitor fee (Phase 1): first 15 min free, then 30 EGP, then +15 EGP per completed 10 min after minute 15.
constexpr int visitorFreeMinutes = 15;
constexpr Money visitorFirstFee{30};
constexpr int visitorStepMinutes = 10;
constexpr Money visitorStepFee{15};

}  // namespace campus::config

#endif  // CAMPUS_CONFIG_H
