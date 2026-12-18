#ifndef CAMPUS_PARKING_H
#define CAMPUS_PARKING_H
// Parking space classes: CampusParking, ParkingSlot, ParkingZone, QRCode, Gate.
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

#include "base.h"
#include "common.h"
#include "enums.h"

namespace campus {

// The single campus-wide free-slot counter (FR32, FR33).
class CampusParking {
public:
    explicit CampusParking(int freeSlotCount, int totalCapacity = -1);
    void increase();
    void decrease();
    int getFreeSlotCount() const;
    int totalCapacity() const { return totalCapacity_; }
    void restoreFrom(const CampusParking& saved) { freeSlotCount_ = saved.freeSlotCount_; totalCapacity_ = saved.totalCapacity_; }   // after loading a save

private:
    int freeSlotCount_;
    int totalCapacity_;
};

// One physical slot. Occupancy comes from the cameras.
class ParkingSlot {
public:
    explicit ParkingSlot(std::string location, bool isOccupied = false);
    int slotId() const { return slotId_; }
    const std::string& location() const { return location_; }
    bool isOccupied() const { return isOccupied_; }
    bool isAvailable() const;
    void updateOccupancy(bool occupied);

private:
    static inline int nextId_ = 1;
    int slotId_;
    std::string location_;
    bool isOccupied_;
};

// A group of slots. The zone owns its slots (composition: no slot exists without a zone).
class ParkingZone : public Registry<ParkingZone> {
public:
    ParkingZone(std::string zoneName, int capacity,
                DriverCategory assignedCategory = DriverCategory::General,
                std::vector<std::string> nearbyBuildings = {});
    int zoneId() const { return zoneId_; }
    const std::string& zoneName() const { return zoneName_; }
    int capacity() const { return capacity_; }
    DriverCategory assignedCategory() const { return assignedCategory_; }
    const std::vector<std::string>& nearbyBuildings() const { return nearbyBuildings_; }
    const std::vector<std::shared_ptr<ParkingSlot>>& slots() const { return slots_; }
    std::vector<std::shared_ptr<ParkingSlot>> getAvailableSlots() const;
    // Free slots a driver of this category may use. Near a building, the last few stay free for professors (FR62).
    std::vector<std::shared_ptr<ParkingSlot>> freeSlotsFor(DriverCategory category) const;
    bool isOpenTo(DriverCategory category) const;
    void assignCategory(DriverCategory category);

private:
    static inline int nextId_ = 1;
    int zoneId_;
    std::string zoneName_;
    int capacity_;
    DriverCategory assignedCategory_;
    std::vector<std::string> nearbyBuildings_;
    std::vector<std::shared_ptr<ParkingSlot>> slots_;
};

// A one-use code for entry, exit or a visitor ticket.
class QRCode {
public:
    std::string generate(QRType type, const std::string& plate = "", TimePoint issuedAt = now());
    bool validate() const;
    bool isExpiredAt(TimePoint at) const;               // Entry/Exit codes live a few minutes; visitor codes do not
    void invalidate();
    const std::string& codeId() const { return codeId_; }
    QRType codeType() const { return codeType_; }
    TimePoint generatedAt() const { return generatedAt_; }
    bool isUsed() const { return isUsed_; }
    const std::string& plate() const { return plate_; }   // a visitor's plate is kept in the QR record

private:
    std::string codeId_;
    TimePoint generatedAt_{};
    QRType codeType_{QRType::Entry};
    bool isUsed_{false};
    std::string plate_;
};

// FR35: the guard can look at the cameras. The feed is an interface; the prototype has a simulated one.
struct CameraInfo {
    std::string id;
    std::string location;
};

class CameraFeed {
public:
    virtual ~CameraFeed() = default;
    virtual std::vector<CameraInfo> list() const = 0;
    virtual std::string liveView(const std::string& cameraId) const = 0;     // throws BusinessRuleError for an unknown camera
};

class SimulatedCameraFeed : public CameraFeed {
public:
    SimulatedCameraFeed(std::initializer_list<CameraInfo> cameras) : cameras_{cameras} {}
    std::vector<CameraInfo> list() const override { return cameras_; }
    std::string liveView(const std::string& cameraId) const override;

private:
    std::vector<CameraInfo> cameras_;
};

// An entry or exit gate. It opens for a valid QR code, or when the guard lets a driver in by hand.
class Gate {
public:
    Gate(int gateId, std::string location, GateStatus status = GateStatus::Available);
    int gateId() const { return gateId_; }
    const std::string& location() const { return location_; }
    GateStatus status() const { return status_; }
    void setStatus(GateStatus status) { status_ = status; }
    bool isOpen() const { return isOpen_; }
    bool validateQR(const QRCode& code, TimePoint at = now()) const;
    void ensureAvailable() const;                      // throws BusinessRuleError when the gate is out of service
    void openGate();
    void closeGate();

private:
    int gateId_;
    std::string location_;
    GateStatus status_;
    bool isOpen_{false};
};

}  // namespace campus

#endif  // CAMPUS_PARKING_H
