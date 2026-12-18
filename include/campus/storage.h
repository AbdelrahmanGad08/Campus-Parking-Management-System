#ifndef CAMPUS_STORAGE_H
#define CAMPUS_STORAGE_H
// Data management (requirement 3): the system's data survives a restart.
// CampusStore is the interface (Dependency Inversion); SqliteCampusStore keeps it in one local SQLite file.
// A save writes a full snapshot inside one transaction: either all of it is stored or none of it.
// Not stored (on purpose): staff accounts (they are configuration), QR codes, visitor stays, guest permits,
// permit applications. See docs/DATA.md for the reason of each.
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "people.h"

namespace campus {

// Everything that is saved and loaded together.
struct CampusSnapshot {
    std::vector<std::shared_ptr<RegisteredDriver>> drivers;
    std::vector<std::shared_ptr<ParkingZone>> zones;
    std::vector<std::shared_ptr<Violation>> violations;
    std::vector<std::shared_ptr<AuditLog>> auditLog;
    std::shared_ptr<CampusParking> campus;   // null when nothing was saved yet
    std::shared_ptr<StaffInbox> staffInbox;  // admin and guard messages; null when the caller keeps none
    int highestUserId{0};                    // new accounts must start above this
};

// Collects the current objects (drivers from the repository, the rest from the registries).
CampusSnapshot takeSnapshot(const DriverRepository& drivers, std::shared_ptr<CampusParking> campus, std::shared_ptr<StaffInbox> staffInbox = nullptr);

class CampusStore {
public:
    virtual ~CampusStore() = default;
    CampusStore(const CampusStore&) = delete;
    CampusStore& operator=(const CampusStore&) = delete;
    virtual void save(const CampusSnapshot& snapshot) = 0;                       // throws StorageError
    // Zones, violations and audit entries are registered again as they load.
    // `staff` is needed because audit entries point at the staff member who acted.
    virtual CampusSnapshot load(const std::vector<std::shared_ptr<User>>& staff) = 0;

protected:
    CampusStore() = default;
};

class SqliteCampusStore : public CampusStore {
public:
    explicit SqliteCampusStore(const std::string& path);   // creates the file (owner-only permissions) and the tables
    ~SqliteCampusStore() override;
    void save(const CampusSnapshot& snapshot) override;
    CampusSnapshot load(const std::vector<std::shared_ptr<User>>& staff) override;

private:
    struct Impl;
    using Owners = std::map<std::string, std::shared_ptr<RegisteredDriver>>;   // username -> loaded driver

    // save() and load() only order these steps; each one handles one group of tables.
    static void saveDrivers(Impl& d, const CampusSnapshot& s);
    static void saveViolations(Impl& d, const CampusSnapshot& s);
    static void saveZones(Impl& d, const CampusSnapshot& s);
    static void saveAuditAndCounter(Impl& d, const CampusSnapshot& s);
    static void saveStaffNotices(Impl& d, const CampusSnapshot& s);
    static void loadDrivers(Impl& d, CampusSnapshot& out, Owners& byName);
    static void loadVehicles(Impl& d, const Owners& byName);
    static void loadPermits(Impl& d, const Owners& byName);
    static void loadNotifications(Impl& d, const Owners& byName);
    static void loadViolations(Impl& d, CampusSnapshot& out, const Owners& byName);
    static void loadZones(Impl& d, CampusSnapshot& out);
    static void loadAuditLog(Impl& d, CampusSnapshot& out, const Owners& byName, const std::vector<std::shared_ptr<User>>& staff);
    static void loadCounter(Impl& d, CampusSnapshot& out);
    static void loadStaffNotices(Impl& d, CampusSnapshot& out);

    std::unique_ptr<Impl> impl_;
};

}  // namespace campus

#endif  // CAMPUS_STORAGE_H
