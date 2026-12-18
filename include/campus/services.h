#ifndef CAMPUS_SERVICES_H
#define CAMPUS_SERVICES_H
// Abstractions for things outside the domain model (Dependency Inversion).
// The Administrator and the Guard depend on these interfaces, not on a concrete database.
// The in-memory versions let the prototype run; a SQLite version can replace them later.
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "enums.h"

namespace campus {

class RegisteredDriver;

// The university's own records: the only source of student/professor data (Phase 1 constraint).
class UniversityDatabase {
public:
    virtual ~UniversityDatabase() = default;
    // STUDENT or PROFESSOR for a known person, nothing when there is no match.
    virtual std::optional<DriverCategory> verify(const std::string& universityId) const = 0;
    // FR7: the name given at registration must be the name on the record (a record without a name accepts any).
    virtual bool nameMatches(const std::string& universityId, const std::string& fullName) const = 0;
};

// Where registered driver accounts are kept.
class DriverRepository {
public:
    virtual ~DriverRepository() = default;
    virtual void add(std::shared_ptr<RegisteredDriver> driver) = 0;
    virtual std::shared_ptr<RegisteredDriver> findByUniversityId(const std::string& universityId) const = 0;
    virtual std::shared_ptr<RegisteredDriver> findByUsername(const std::string& username) const = 0;
    virtual std::shared_ptr<RegisteredDriver> findByPlate(const std::string& plate) const = 0;
    virtual std::vector<std::shared_ptr<RegisteredDriver>> all() const = 0;
};

class InMemoryUniversityDatabase : public UniversityDatabase {
public:
    InMemoryUniversityDatabase() = default;
    void addRecord(const std::string& universityId, DriverCategory category, const std::string& fullName = "");
    // Reads "id,name,category" lines (category: student or professor). Throws std::runtime_error naming the line on bad data.
    void loadCsv(const std::string& path);
    std::size_t size() const { return records_.size(); }
    std::optional<DriverCategory> verify(const std::string& universityId) const override;
    bool nameMatches(const std::string& universityId, const std::string& fullName) const override;

private:
    struct Record {
        DriverCategory category;
        std::string fullName;
    };
    std::map<std::string, Record> records_;
};

class InMemoryDriverRepository : public DriverRepository {
public:
    void add(std::shared_ptr<RegisteredDriver> driver) override;
    std::shared_ptr<RegisteredDriver> findByUniversityId(const std::string& universityId) const override;
    std::shared_ptr<RegisteredDriver> findByUsername(const std::string& username) const override;
    std::shared_ptr<RegisteredDriver> findByPlate(const std::string& plate) const override;
    std::vector<std::shared_ptr<RegisteredDriver>> all() const override { return drivers_; }

private:
    std::vector<std::shared_ptr<RegisteredDriver>> drivers_;
};

}  // namespace campus

#endif  // CAMPUS_SERVICES_H
