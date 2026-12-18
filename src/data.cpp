#include "campus/data.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <utility>

#include "campus/finance.h"
#include "campus/people.h"

namespace campus {


// ---- Vehicle ----
std::string Vehicle::normalizePlate(const std::string& plate) {
    const auto first = plate.find_first_not_of(" \t");
    if (first == std::string::npos) return "";
    const auto last = plate.find_last_not_of(" \t");
    std::string out = plate.substr(first, last - first + 1);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    // "abc 1234", "ABC  1234" and "ABC-1234" are the same plate: every run of spaces and dashes becomes one dash.
    std::string joined;
    for (const char c : out) {
        const bool separator = c == ' ' || c == '\t' || c == '-';
        if (separator && !joined.empty() && joined.back() == '-') continue;
        joined += separator ? '-' : c;
    }
    return joined;
}

Vehicle::Vehicle(const std::string& licensePlate, std::string licenseProof, VehicleStatus registrationStatus)
    : vehicleId_{nextId_++},
      licensePlate_{normalizePlate(licensePlate)},
      licenseProof_{std::move(licenseProof)},
      registrationStatus_{registrationStatus} {
    if (licensePlate_.empty()) throw ValidationError("a vehicle needs a license plate");
}

bool Vehicle::isApproved() const { return registrationStatus_ == VehicleStatus::Approved; }
void Vehicle::updateStatus(VehicleStatus status) { registrationStatus_ = status; }

// ---- Visitor ----
Visitor::Visitor(std::string identityNumber, std::vector<std::string> passengerIds)
    : visitorId_{nextId_++}, identityNumber_{std::move(identityNumber)}, passengerIds_{std::move(passengerIds)} {
    if (identityNumber_.empty()) throw ValidationError("a visitor needs a national ID or a license ID");
}

void Visitor::addSession(std::shared_ptr<ParkingSession> session) { sessions_.push_back(std::move(session)); }
void Visitor::updatePassengerIds(std::vector<std::string> ids) { passengerIds_ = std::move(ids); }

// ---- AuthorizedGuest ----
AuthorizedGuest::AuthorizedGuest(std::string fullName, std::string nationalId, std::string photo)
    : guestId_{nextId_++}, fullName_{std::move(fullName)}, nationalId_{std::move(nationalId)}, photo_{std::move(photo)} {
    if (fullName_.empty() || nationalId_.empty()) throw ValidationError("a guest needs a name and a national ID");
}

void AuthorizedGuest::addPermit(std::shared_ptr<GuestPermit> permit) { permits_.push_back(std::move(permit)); }

std::shared_ptr<GuestPermit> AuthorizedGuest::validPermit() const {
    const auto found = std::find_if(permits_.begin(), permits_.end(),
                                    [](const auto& permit) { return permit->isValid(); });
    return found == permits_.end() ? nullptr : *found;
}

void AuthorizedGuest::updatePhoto(std::string photo) { photo_ = std::move(photo); }

// ---- Notification ----
Notification::Notification(RegisteredDriver& recipient, std::string message)
    : notificationId_{nextId_++}, recipient_{&recipient}, message_{std::move(message)} {
    if (message_.empty()) throw ValidationError("a notification needs a message");
}

bool Notification::send() {
    sentAt_ = now();
    sent_ = true;
    recipient_->receiveNotification(*this);              // the driver keeps its own copy
    return true;
}

void Notification::markAsRead() { isRead_ = true; }

Notification Notification::restored(RegisteredDriver& recipient, std::string message, TimePoint sentAt, bool read) {
    Notification n{recipient, std::move(message)};
    n.sentAt_ = sentAt;
    n.sent_ = true;
    n.isRead_ = read;
    return n;
}

// ---- StaffInbox ----
void StaffInbox::post(const std::string& username, const std::string& message) {
    if (username.empty() || message.empty()) throw ValidationError("a staff message needs a person and a text");
    auto& list = notices_[username];
    list.push_back(StaffNotice{message, now(), false});
    if (list.size() > maxPerPerson) list.erase(list.begin());
}

const std::vector<StaffNotice>& StaffInbox::noticesOf(const std::string& username) const {
    static const std::vector<StaffNotice> none;
    const auto found = notices_.find(username);
    return found == notices_.end() ? none : found->second;
}

std::size_t StaffInbox::unreadCount(const std::string& username) const {
    const auto& list = noticesOf(username);
    return static_cast<std::size_t>(std::count_if(list.begin(), list.end(), [](const StaffNotice& n) { return !n.read; }));
}

void StaffInbox::markAllRead(const std::string& username) {
    const auto found = notices_.find(username);
    if (found == notices_.end()) return;
    for (auto& notice : found->second) notice.read = true;
}

void StaffInbox::restore(const std::string& username, StaffNotice notice) { notices_[username].push_back(std::move(notice)); }

// ---- Report ----
Report::Report(ReportType reportType) : reportId_{nextId_++}, reportType_{reportType} {}

void Report::addRecipient(SecurityGuard& guard) {
    if (std::find(recipients_.begin(), recipients_.end(), &guard) == recipients_.end()) {
        recipients_.push_back(&guard);
    }
}

void Report::generate(TimePoint startDate, TimePoint endDate) {
    std::ostringstream text;
    if (reportType_ == ReportType::Occupancy) {
        for (const auto& zone : ParkingZone::all()) {
            const int free = static_cast<int>(zone->getAvailableSlots().size());
            text << zone->zoneName() << ": " << zone->capacity() - free << "/" << zone->capacity()
                 << " occupied, " << free << " free\n";
        }
        content_ = text.str().empty() ? "No zones defined." : text.str();
    } else {
        const std::vector<ViolationStatus> all = {ViolationStatus::Pending, ViolationStatus::Approved,
                                                  ViolationStatus::Rejected, ViolationStatus::Paid};
        const auto violations = Violation::all();         // one copy, so begin() and end() match
        for (const auto status : all) {
            const auto count = std::count_if(violations.begin(), violations.end(), [&](const auto& v) {
                return v->status() == status && v->violationDate() >= startDate && v->violationDate() <= endDate;
            });
            text << toString(status) << ": " << count << "\n";
        }
        for (const auto& v : violations) {
            if (v->violationDate() < startDate || v->violationDate() > endDate) continue;
            text << "#" << v->violationId() << " " << v->vehicle()->getLicensePlate() << " " << toString(v->status())
                 << " - " << v->description() << " - camera proof: " << v->cameraEvidence() << "\n";    // FR76
        }
        content_ = text.str();
    }
    generatedAt_ = now();
}

// ---- AuditLog ----
AuditLog::AuditLog(User& actor, std::string action)
    : logId_{nextId_++}, actor_{&actor}, action_{std::move(action)} {
    if (action_.empty()) throw ValidationError("an audit entry needs an action");
}

void AuditLog::record() {
    if (recorded_) return;
    recorded_ = true;
    performedAt_ = now();
    registerSelf();
    actor_->addAuditEntry(shared_from_this());
}

std::shared_ptr<AuditLog> AuditLog::restored(User& actor, std::string action, TimePoint performedAt) {
    auto entry = std::make_shared<AuditLog>(actor, std::move(action));
    entry->performedAt_ = performedAt;
    entry->recorded_ = true;
    entry->registerSelf();
    actor.addAuditEntry(entry);
    return entry;
}

std::string AuditLog::getDetails() const {
    const std::string when = performedAt_ == TimePoint{} ? "not recorded" : formatDateTime(performedAt_);
    return "[" + when + "] " + actor_->username() + ": " + action_;
}

}  // namespace campus
