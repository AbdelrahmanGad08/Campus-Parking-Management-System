#include "campus/storage.h"

#include <fcntl.h>
#include <sqlite3.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <map>

namespace campus {

namespace {

constexpr int schemaVersion = 1;

const char* const schema = R"SQL(
CREATE TABLE IF NOT EXISTS drivers (
  username TEXT PRIMARY KEY, user_id INTEGER NOT NULL, full_name TEXT NOT NULL, password_hash TEXT NOT NULL,
  account_status INTEGER NOT NULL, category INTEGER NOT NULL, university_id TEXT NOT NULL, phone TEXT NOT NULL,
  photo TEXT NOT NULL, national_id TEXT NOT NULL, department TEXT NOT NULL, is_inside INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS vehicles (
  owner TEXT NOT NULL REFERENCES drivers(username), position INTEGER NOT NULL, plate TEXT NOT NULL,
  license_proof TEXT NOT NULL, status INTEGER NOT NULL, PRIMARY KEY (owner, position));
CREATE TABLE IF NOT EXISTS permits (
  permit_id TEXT PRIMARY KEY, owner TEXT NOT NULL REFERENCES drivers(username), issue_ts INTEGER NOT NULL,
  expiry_ts INTEGER NOT NULL, status INTEGER NOT NULL, fee_piasters INTEGER NOT NULL,
  pay_method INTEGER, pay_piasters INTEGER, pay_ts INTEGER);
CREATE TABLE IF NOT EXISTS violations (
  id INTEGER PRIMARY KEY, driver TEXT NOT NULL REFERENCES drivers(username), plate TEXT NOT NULL,
  description TEXT NOT NULL, camera_proof TEXT NOT NULL, occurred_ts INTEGER NOT NULL,
  fine_piasters INTEGER NOT NULL, status INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS notifications (
  owner TEXT NOT NULL REFERENCES drivers(username), position INTEGER NOT NULL, message TEXT NOT NULL,
  sent_ts INTEGER NOT NULL, is_read INTEGER NOT NULL, PRIMARY KEY (owner, position));
CREATE TABLE IF NOT EXISTS zones (
  name TEXT PRIMARY KEY, capacity INTEGER NOT NULL, category INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS zone_buildings (
  zone TEXT NOT NULL REFERENCES zones(name), position INTEGER NOT NULL, building TEXT NOT NULL, PRIMARY KEY (zone, position));
CREATE TABLE IF NOT EXISTS zone_slots (
  zone TEXT NOT NULL REFERENCES zones(name), position INTEGER NOT NULL, occupied INTEGER NOT NULL, PRIMARY KEY (zone, position));
CREATE TABLE IF NOT EXISTS audit_log (
  id INTEGER PRIMARY KEY, actor TEXT NOT NULL, action TEXT NOT NULL, performed_ts INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS staff_notices (
  owner TEXT NOT NULL, position INTEGER NOT NULL, message TEXT NOT NULL, sent_ts INTEGER NOT NULL, is_read INTEGER NOT NULL,
  PRIMARY KEY (owner, position));
CREATE TABLE IF NOT EXISTS campus (
  id INTEGER PRIMARY KEY CHECK (id = 1), free_slots INTEGER NOT NULL, capacity INTEGER NOT NULL);
)SQL";

// Children first, so foreign keys never complain while clearing.
const char* const clearAll =
    "DELETE FROM staff_notices; DELETE FROM audit_log; DELETE FROM campus; DELETE FROM zone_slots; DELETE FROM zone_buildings; DELETE FROM zones;"
    "DELETE FROM notifications; DELETE FROM violations; DELETE FROM permits; DELETE FROM vehicles; DELETE FROM drivers;";

long long toSeconds(TimePoint t) {
    return std::chrono::duration_cast<std::chrono::seconds>(t.time_since_epoch()).count();
}
TimePoint fromSeconds(long long s) { return TimePoint{std::chrono::seconds{s}}; }

// The driver a saved row belongs to; a row without a driver means the file is damaged.
template <class Owners>
RegisteredDriver& ownerOf(const Owners& owners, const std::string& username, const char* what) {
    const auto found = owners.find(username);
    if (found == owners.end()) throw StorageError(std::string{"the saved file has "} + what);
    return *found->second;
}

// A value read from the file must be a real enumerator, or the file is damaged.
template <class E>
E toEnum(long long value, long long highest, const char* what) {
    if (value < 0 || value > highest) throw StorageError(std::string{"the saved file has an impossible "} + what);
    return static_cast<E>(value);
}

}  // namespace

// ---- thin RAII wrappers: nothing here is ever built from user text, values are always bound ----
struct SqliteCampusStore::Impl {
    sqlite3* db{nullptr};

    explicit Impl(const std::string& path) {
        const int fd = ::open(path.c_str(), O_RDWR | O_CREAT, 0600);   // owner-only: the file holds password hashes
        if (fd >= 0) ::close(fd);
        if (sqlite3_open_v2(path.c_str(), &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) != SQLITE_OK) {
            const std::string why = db != nullptr ? sqlite3_errmsg(db) : "out of memory";
            sqlite3_close(db);
            throw StorageError("cannot open the database: " + why);
        }
        try {
            exec("PRAGMA foreign_keys = ON;");
            exec(schema);
            exec("PRAGMA user_version = " + std::to_string(schemaVersion) + ";");
        } catch (...) {
            sqlite3_close(db);
            throw;
        }
    }
    ~Impl() { sqlite3_close(db); }
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;

    void exec(const std::string& sql) const {                                // fixed text only (schema, BEGIN, COMMIT ...)
        char* message = nullptr;
        if (sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &message) != SQLITE_OK) {
            const std::string why = message != nullptr ? message : "unknown error";
            sqlite3_free(message);
            throw StorageError("database error: " + why);
        }
    }

    class Statement {
    public:
        Statement(sqlite3* db, const char* sql) : db_{db} {
            if (sqlite3_prepare_v2(db, sql, -1, &stmt_, nullptr) != SQLITE_OK) {
                throw StorageError(std::string{"database error: "} + sqlite3_errmsg(db));
            }
        }
        ~Statement() { sqlite3_finalize(stmt_); }
        Statement(const Statement&) = delete;
        Statement& operator=(const Statement&) = delete;

        Statement& text(int i, const std::string& v) {
            check(sqlite3_bind_text(stmt_, i, v.c_str(), static_cast<int>(v.size()), SQLITE_TRANSIENT));
            return *this;
        }
        Statement& integer(int i, long long v) { check(sqlite3_bind_int64(stmt_, i, v)); return *this; }
        Statement& null(int i) { check(sqlite3_bind_null(stmt_, i)); return *this; }
        void run() {                                                   // for INSERT
            if (sqlite3_step(stmt_) != SQLITE_DONE) throw StorageError(std::string{"database error: "} + sqlite3_errmsg(db_));
            sqlite3_reset(stmt_);
        }
        bool next() {                                                  // for SELECT
            const int rc = sqlite3_step(stmt_);
            if (rc == SQLITE_ROW) return true;
            if (rc == SQLITE_DONE) return false;
            throw StorageError(std::string{"database error: "} + sqlite3_errmsg(db_));
        }
        std::string str(int c) const {
            const auto* p = sqlite3_column_text(stmt_, c);
            return p != nullptr ? reinterpret_cast<const char*>(p) : std::string{};
        }
        long long num(int c) const { return sqlite3_column_int64(stmt_, c); }
        bool isNull(int c) const { return sqlite3_column_type(stmt_, c) == SQLITE_NULL; }

    private:
        void check(int rc) const { if (rc != SQLITE_OK) throw StorageError(std::string{"database error: "} + sqlite3_errmsg(db_)); }
        sqlite3* db_;
        sqlite3_stmt* stmt_{nullptr};
    };

    Statement prepare(const char* sql) const { return Statement{db, sql}; }
};

SqliteCampusStore::SqliteCampusStore(const std::string& path) : impl_{std::make_unique<Impl>(path)} {}
SqliteCampusStore::~SqliteCampusStore() = default;

CampusSnapshot takeSnapshot(const DriverRepository& drivers, std::shared_ptr<CampusParking> campus, std::shared_ptr<StaffInbox> staffInbox) {
    CampusSnapshot snapshot;
    snapshot.drivers = drivers.all();
    snapshot.zones = ParkingZone::all();
    snapshot.violations = Violation::all();
    snapshot.auditLog = AuditLog::all();
    snapshot.campus = std::move(campus);
    snapshot.staffInbox = std::move(staffInbox);
    return snapshot;
}

// ======================= save =======================
// One helper per group of tables; save() only opens the transaction and calls them in order.
void SqliteCampusStore::saveDrivers(Impl& d, const CampusSnapshot& s) {
    auto insertDriver = d.prepare("INSERT INTO drivers VALUES (?,?,?,?,?,?,?,?,?,?,?,?)");
    auto insertVehicle = d.prepare("INSERT INTO vehicles VALUES (?,?,?,?,?)");
    auto insertPermit = d.prepare("INSERT INTO permits VALUES (?,?,?,?,?,?,?,?,?)");
    auto insertNote = d.prepare("INSERT INTO notifications VALUES (?,?,?,?,?)");
    for (const auto& driver : s.drivers) {
        const auto professor = std::dynamic_pointer_cast<Professor>(driver);
        insertDriver.text(1, driver->username()).integer(2, driver->userId()).text(3, driver->fullName())
            .text(4, driver->passwordHash_).integer(5, static_cast<int>(driver->accountStatus()))
            .integer(6, static_cast<int>(driver->category())).text(7, driver->universityId())
            .text(8, driver->phoneNumber()).text(9, driver->photo())
            .text(10, professor ? professor->nationalId() : "").text(11, professor ? professor->department() : "")
            .integer(12, driver->isInside() ? 1 : 0).run();
        int position = 0;
        for (const auto& v : driver->vehicles()) {
            insertVehicle.text(1, driver->username()).integer(2, position++).text(3, v->getLicensePlate())
                .text(4, v->licenseProof()).integer(5, static_cast<int>(v->registrationStatus())).run();
        }
        for (const auto& p : driver->permits()) {
            insertPermit.text(1, p->permitId()).text(2, driver->username()).integer(3, toSeconds(p->issueDate()))
                .integer(4, toSeconds(p->expiryDate())).integer(5, static_cast<int>(p->status()))
                .integer(6, p->fee().piasters());
            if (p->payment()) {
                insertPermit.integer(7, static_cast<int>(p->payment()->getMethod()))
                    .integer(8, p->payment()->getAmount().piasters()).integer(9, toSeconds(p->payment()->paymentDate()));
            } else {
                insertPermit.null(7).null(8).null(9);
            }
            insertPermit.run();
        }
        position = 0;
        for (const auto& n : driver->notifications()) {
            insertNote.text(1, driver->username()).integer(2, position++).text(3, n.message())
                .integer(4, toSeconds(n.sentAt())).integer(5, n.isRead() ? 1 : 0).run();
        }
    }
}

void SqliteCampusStore::saveViolations(Impl& d, const CampusSnapshot& s) {
    auto insertViolation = d.prepare("INSERT INTO violations VALUES (?,?,?,?,?,?,?,?)");
    for (const auto& v : s.violations) {
        insertViolation.integer(1, v->violationId()).text(2, v->driver().username()).text(3, v->vehicle()->getLicensePlate())
            .text(4, v->description()).text(5, v->cameraEvidence()).integer(6, toSeconds(v->violationDate()))
            .integer(7, v->fineAmount().piasters()).integer(8, static_cast<int>(v->status())).run();
    }
}

void SqliteCampusStore::saveZones(Impl& d, const CampusSnapshot& s) {
    auto insertZone = d.prepare("INSERT INTO zones VALUES (?,?,?)");
    auto insertBuilding = d.prepare("INSERT INTO zone_buildings VALUES (?,?,?)");
    auto insertSlot = d.prepare("INSERT INTO zone_slots VALUES (?,?,?)");
    for (const auto& z : s.zones) {
        insertZone.text(1, z->zoneName()).integer(2, z->capacity()).integer(3, static_cast<int>(z->assignedCategory())).run();
        int position = 0;
        for (const auto& b : z->nearbyBuildings()) insertBuilding.text(1, z->zoneName()).integer(2, position++).text(3, b).run();
        position = 0;
        for (const auto& slot : z->slots()) insertSlot.text(1, z->zoneName()).integer(2, position++).integer(3, slot->isOccupied() ? 1 : 0).run();
    }
}

void SqliteCampusStore::saveAuditAndCounter(Impl& d, const CampusSnapshot& s) {
    auto insertAudit = d.prepare("INSERT INTO audit_log (actor, action, performed_ts) VALUES (?,?,?)");
    for (const auto& a : s.auditLog) insertAudit.text(1, a->actor().username()).text(2, a->action()).integer(3, toSeconds(a->performedAt())).run();
    if (s.campus) {
        d.prepare("INSERT INTO campus VALUES (1, ?, ?)").integer(1, s.campus->getFreeSlotCount()).integer(2, s.campus->totalCapacity()).run();
    }
}

void SqliteCampusStore::saveStaffNotices(Impl& d, const CampusSnapshot& s) {
    if (!s.staffInbox) return;
    auto insert = d.prepare("INSERT INTO staff_notices VALUES (?,?,?,?,?)");
    for (const auto& [owner, list] : s.staffInbox->all()) {
        int position = 0;
        for (const auto& n : list) insert.text(1, owner).integer(2, position++).text(3, n.message).integer(4, toSeconds(n.sentAt)).integer(5, n.read ? 1 : 0).run();
    }
}

void SqliteCampusStore::save(const CampusSnapshot& s) {
    Impl& d = *impl_;
    d.exec("BEGIN IMMEDIATE;");
    try {
        d.exec(clearAll);
        saveDrivers(d, s);
        saveViolations(d, s);
        saveZones(d, s);
        saveAuditAndCounter(d, s);
        saveStaffNotices(d, s);
        d.exec("COMMIT;");
    } catch (...) {
        sqlite3_exec(d.db, "ROLLBACK;", nullptr, nullptr, nullptr);       // keep the previous good save
        throw;
    }
}

// ======================= load =======================
// Order matters: drivers first, because every other table points at a driver.
void SqliteCampusStore::loadDrivers(Impl& d, CampusSnapshot& out, Owners& byName) {
    auto drivers = d.prepare("SELECT username,user_id,full_name,password_hash,account_status,category,university_id,phone,photo,"
                             "national_id,department,is_inside FROM drivers ORDER BY user_id");
    while (drivers.next()) {
        const auto status = toEnum<AccountStatus>(drivers.num(4), 2, "account status");
        const auto category = toEnum<DriverCategory>(drivers.num(5), 4, "driver category");
        const int id = static_cast<int>(drivers.num(1));
        std::shared_ptr<RegisteredDriver> driver;
        if (category == DriverCategory::Student) {
            driver = std::make_shared<Student>(id, drivers.str(2), drivers.str(0), StoredPasswordHash{drivers.str(3)}, status,
                                               drivers.str(7), drivers.str(6), drivers.str(8));
        } else if (category == DriverCategory::Professor) {
            driver = std::make_shared<Professor>(id, drivers.str(2), drivers.str(0), StoredPasswordHash{drivers.str(3)}, status,
                                                 drivers.str(7), drivers.str(6), drivers.str(9), drivers.str(10), drivers.str(8));
        } else {
            throw StorageError("the saved file has a driver of an unsupported category");
        }
        driver->setInside(drivers.num(11) != 0);
        byName[driver->username()] = driver;
        out.drivers.push_back(driver);
        out.highestUserId = std::max(out.highestUserId, id);
    }
}

void SqliteCampusStore::loadVehicles(Impl& d, const Owners& byName) {
    auto vehicles = d.prepare("SELECT owner,plate,license_proof,status FROM vehicles ORDER BY owner, position");
    while (vehicles.next()) {
        ownerOf(byName, vehicles.str(0), "a car without an owner")
            .restoreVehicle(std::make_shared<Vehicle>(vehicles.str(1), vehicles.str(2),
                                                      toEnum<VehicleStatus>(vehicles.num(3), 2, "vehicle status")));
    }
}

void SqliteCampusStore::loadPermits(Impl& d, const Owners& byName) {
    auto permits = d.prepare("SELECT owner,permit_id,issue_ts,expiry_ts,status,fee_piasters,pay_method,pay_piasters,pay_ts FROM permits ORDER BY issue_ts, permit_id");
    while (permits.next()) {
        auto& owner = ownerOf(byName, permits.str(0), "a permit without an owner");
        auto permit = std::make_shared<Permit>(permits.str(1), fromSeconds(permits.num(2)), fromSeconds(permits.num(3)),
                                               toEnum<PermitStatus>(permits.num(4), 4, "permit status"),
                                               Money::fromPiasters(permits.num(5)));
        if (!permits.isNull(6)) {
            permit->restorePayment(std::make_shared<Payment>(Money::fromPiasters(permits.num(7)),
                                                             toEnum<PaymentMethod>(permits.num(6), 3, "payment method"), *permit,
                                                             fromSeconds(permits.num(8))));
        }
        owner.addPermit(permit);
    }
}

void SqliteCampusStore::loadNotifications(Impl& d, const Owners& byName) {
    auto notes = d.prepare("SELECT owner,message,sent_ts,is_read FROM notifications ORDER BY owner, position");
    while (notes.next()) {
        ownerOf(byName, notes.str(0), "a notification without a recipient")
            .restoreNotification(notes.str(1), fromSeconds(notes.num(2)), notes.num(3) != 0);
    }
}

void SqliteCampusStore::loadViolations(Impl& d, CampusSnapshot& out, const Owners& byName) {
    Registry<Violation>::clear();
    auto violations = d.prepare("SELECT driver,plate,description,camera_proof,occurred_ts,fine_piasters,status FROM violations ORDER BY id");
    while (violations.next()) {
        auto& owner = ownerOf(byName, violations.str(0), "a violation without a driver");
        const auto car = std::find_if(owner.vehicles().begin(), owner.vehicles().end(),
                                      [&](const auto& v) { return v->getLicensePlate() == violations.str(1); });
        if (car == owner.vehicles().end()) throw StorageError("the saved file has a violation for an unknown car");
        const auto status = toEnum<ViolationStatus>(violations.num(6), 3, "violation status");
        auto violation = std::make_shared<Violation>(owner, *car, violations.str(2), violations.str(3),
                                                     fromSeconds(violations.num(4)), Money::fromPiasters(violations.num(5)), status);
        violation->registerSelf();
        if (status == ViolationStatus::Approved || status == ViolationStatus::Paid) owner.receiveViolation(violation);
        out.violations.push_back(violation);
    }
}

void SqliteCampusStore::loadZones(Impl& d, CampusSnapshot& out) {
    Registry<ParkingZone>::clear();
    auto zones = d.prepare("SELECT name,capacity,category FROM zones ORDER BY name");
    while (zones.next()) {
        std::vector<std::string> buildings;
        auto b = d.prepare("SELECT building FROM zone_buildings WHERE zone = ? ORDER BY position");
        b.text(1, zones.str(0));
        while (b.next()) buildings.push_back(b.str(0));
        auto zone = std::make_shared<ParkingZone>(zones.str(0), static_cast<int>(zones.num(1)),
                                                  toEnum<DriverCategory>(zones.num(2), 4, "zone category"), buildings);
        auto slots = d.prepare("SELECT position,occupied FROM zone_slots WHERE zone = ?");
        slots.text(1, zones.str(0));
        while (slots.next()) {
            const auto position = slots.num(0);
            if (position < 0 || position >= static_cast<long long>(zone->slots().size())) throw StorageError("the saved file has a slot outside its zone");
            zone->slots()[static_cast<std::size_t>(position)]->updateOccupancy(slots.num(1) != 0);
        }
        zone->registerSelf();
        out.zones.push_back(zone);
    }
}

void SqliteCampusStore::loadAuditLog(Impl& d, CampusSnapshot& out, const Owners& byName,
                                     const std::vector<std::shared_ptr<User>>& staff) {
    Registry<AuditLog>::clear();
    auto audit = d.prepare("SELECT actor,action,performed_ts FROM audit_log ORDER BY id");
    while (audit.next()) {
        std::shared_ptr<User> actor;
        const auto member = byName.find(audit.str(0));
        if (member != byName.end()) {
            actor = member->second;
        } else {
            const auto found = std::find_if(staff.begin(), staff.end(), [&](const auto& u) { return u->username() == audit.str(0); });
            if (found != staff.end()) actor = *found;
        }
        if (!actor) throw StorageError("the audit log names a user who does not exist: " + audit.str(0));
        out.auditLog.push_back(AuditLog::restored(*actor, audit.str(1), fromSeconds(audit.num(2))));
    }
}

void SqliteCampusStore::loadCounter(Impl& d, CampusSnapshot& out) {
    auto campus = d.prepare("SELECT free_slots,capacity FROM campus");
    if (!campus.next()) return;
    try {
        out.campus = std::make_shared<CampusParking>(static_cast<int>(campus.num(0)), static_cast<int>(campus.num(1)));
    } catch (const ValidationError&) {
        throw StorageError("the saved file has an impossible slot counter");
    }
}

void SqliteCampusStore::loadStaffNotices(Impl& d, CampusSnapshot& out) {
    out.staffInbox = std::make_shared<StaffInbox>();
    auto notices = d.prepare("SELECT owner,message,sent_ts,is_read FROM staff_notices ORDER BY owner, position");
    while (notices.next()) out.staffInbox->restore(notices.str(0), StaffNotice{notices.str(1), fromSeconds(notices.num(2)), notices.num(3) != 0});
}

CampusSnapshot SqliteCampusStore::load(const std::vector<std::shared_ptr<User>>& staff) {
    Impl& d = *impl_;
    CampusSnapshot out;
    Owners byName;
    loadDrivers(d, out, byName);
    loadVehicles(d, byName);
    loadPermits(d, byName);
    loadNotifications(d, byName);
    loadViolations(d, out, byName);
    loadZones(d, out);
    loadAuditLog(d, out, byName, staff);
    loadCounter(d, out);
    loadStaffNotices(d, out);
    return out;
}

}  // namespace campus
