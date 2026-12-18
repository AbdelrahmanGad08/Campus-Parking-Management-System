#include "campus/parking.h"

#include <utility>

#include "campus/config.h"
#include "campus/security.h"

namespace campus {

// ---- CampusParking ----
CampusParking::CampusParking(int freeSlotCount, int totalCapacity)
    : freeSlotCount_{freeSlotCount}, totalCapacity_{totalCapacity < 0 ? freeSlotCount : totalCapacity} {
    if (freeSlotCount < 0) throw ValidationError("free slot count cannot be negative");
    if (freeSlotCount_ > totalCapacity_) throw ValidationError("free slots cannot exceed the total capacity");
}

void CampusParking::increase() {
    if (freeSlotCount_ >= totalCapacity_) throw BusinessRuleError("the counter cannot go above the campus capacity");
    ++freeSlotCount_;
}

void CampusParking::decrease() {
    if (freeSlotCount_ <= 0) throw BusinessRuleError("no free slot left to take");
    --freeSlotCount_;
}

int CampusParking::getFreeSlotCount() const { return freeSlotCount_; }

// ---- ParkingSlot ----
ParkingSlot::ParkingSlot(std::string location, bool isOccupied)
    : slotId_{nextId_++}, location_{std::move(location)}, isOccupied_{isOccupied} {
    if (location_.empty()) throw ValidationError("a slot needs a location");
}

bool ParkingSlot::isAvailable() const { return !isOccupied_; }
void ParkingSlot::updateOccupancy(bool occupied) { isOccupied_ = occupied; }

// ---- ParkingZone ----
ParkingZone::ParkingZone(std::string zoneName, int capacity, DriverCategory assignedCategory,
                         std::vector<std::string> nearbyBuildings)
    : zoneId_{nextId_++},
      zoneName_{std::move(zoneName)},
      capacity_{capacity},
      assignedCategory_{assignedCategory},
      nearbyBuildings_{std::move(nearbyBuildings)} {
    if (zoneName_.empty()) throw ValidationError("a zone needs a name");
    if (capacity_ < 1) throw ValidationError("a zone must contain at least one slot");   // multiplicity 1..*
    for (int n = 1; n <= capacity_; ++n) {
        slots_.push_back(std::make_shared<ParkingSlot>(zoneName_ + "-" + std::to_string(n)));
    }
}

std::vector<std::shared_ptr<ParkingSlot>> ParkingZone::getAvailableSlots() const {
    std::vector<std::shared_ptr<ParkingSlot>> free;
    for (const auto& slot : slots_) {
        if (slot->isAvailable()) free.push_back(slot);
    }
    return free;
}

bool ParkingZone::isOpenTo(DriverCategory category) const {
    return assignedCategory_ == category || assignedCategory_ == DriverCategory::General;
}

std::vector<std::shared_ptr<ParkingSlot>> ParkingZone::freeSlotsFor(DriverCategory category) const {
    if (!isOpenTo(category)) return {};
    auto free = getAvailableSlots();
    if (category != DriverCategory::Professor && !nearbyBuildings_.empty()) {
        const auto reserved = static_cast<std::size_t>(config::professorReservedSlots);
        free.resize(free.size() > reserved ? free.size() - reserved : 0);
    }
    return free;
}

void ParkingZone::assignCategory(DriverCategory category) { assignedCategory_ = category; }

// ---- QRCode ----
std::string QRCode::generate(QRType type, const std::string& plate, TimePoint issuedAt) {
    codeId_ = randomHex(config::qrCodeLength);
    generatedAt_ = issuedAt;
    codeType_ = type;
    isUsed_ = false;
    plate_ = plate;
    return codeId_;
}

bool QRCode::validate() const { return !codeId_.empty() && !isUsed_; }

bool QRCode::isExpiredAt(TimePoint at) const {
    return codeType_ != QRType::Visitor && at - generatedAt_ > std::chrono::minutes{config::qrValidMinutes};
}
void QRCode::invalidate() { isUsed_ = true; }

// ---- Gate ----
Gate::Gate(int gateId, std::string location, GateStatus status)
    : gateId_{gateId}, location_{std::move(location)}, status_{status} {}

std::string SimulatedCameraFeed::liveView(const std::string& cameraId) const {
    for (const auto& camera : cameras_) {
        if (camera.id == cameraId) return "LIVE " + camera.id + " (" + camera.location + ")";
    }
    throw BusinessRuleError("there is no camera named " + cameraId);
}

bool Gate::validateQR(const QRCode& code, TimePoint at) const {
    return status_ == GateStatus::Available && code.validate() && !code.isExpiredAt(at);
}

void Gate::ensureAvailable() const {
    if (status_ == GateStatus::Unavailable) throw BusinessRuleError("the gate is unavailable");
}

void Gate::openGate() {
    ensureAvailable();
    isOpen_ = true;
}

void Gate::closeGate() { isOpen_ = false; }

}  // namespace campus
