#include "campus/services.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <vector>

#include "campus/people.h"

namespace campus {

void InMemoryUniversityDatabase::addRecord(const std::string& universityId, DriverCategory category, const std::string& fullName) {
    records_[universityId] = Record{category, fullName};
}

std::optional<DriverCategory> InMemoryUniversityDatabase::verify(const std::string& universityId) const {
    const auto found = records_.find(universityId);
    if (found == records_.end()) return std::nullopt;
    return found->second.category;
}

namespace {
// Names are compared after a light clean-up so that typing differences do not lock a real person out:
// case, spaces ("Abdel Rahman" = "Abdelrahman"), doubled letters ("Mohammed" = "Mohamed"), and the Arabic
// spellings people mix freely (hamza on alef, ya/alef maqsura, ta marbuta/ha).
std::string foldedName(const std::string& text) {
    static const std::pair<const char*, const char*> arabic[] = {
        {"\xD8\xA3", "\xD8\xA7"}, {"\xD8\xA5", "\xD8\xA7"}, {"\xD8\xA2", "\xD8\xA7"},  // أ إ آ -> ا
        {"\xD9\x89", "\xD9\x8A"},                                                          // ى -> ي
        {"\xD8\xA9", "\xD9\x87"},                                                          // ة -> ه
        {"\xD9\x80", ""}};                                                                   // tatweel
    std::string out;
    for (std::size_t i = 0; i < text.size();) {
        bool replaced = false;
        for (const auto& [from, to] : arabic) {
            const std::string f{from};
            if (text.compare(i, f.size(), f) == 0) {
                out += to;
                i += f.size();
                replaced = true;
                break;
            }
        }
        if (replaced) continue;
        const auto c = static_cast<unsigned char>(text[i]);
        // Arabic marks (U+064B..U+0652, UTF-8 D9 8B..D9 92) are dropped
        if (c == 0xD9 && i + 1 < text.size() && static_cast<unsigned char>(text[i + 1]) >= 0x8B && static_cast<unsigned char>(text[i + 1]) <= 0x92) {
            i += 2;
            continue;
        }
        out += static_cast<char>(std::tolower(c));
        ++i;
    }
    std::string single;                                       // no spaces, no doubled letters
    for (const char ch : out) {
        if (std::isspace(static_cast<unsigned char>(ch))) continue;
        if (!single.empty() && single.back() == ch && std::isalpha(static_cast<unsigned char>(ch))) continue;
        single += ch;
    }
    return single;
}

// The folded words of a name, in order ("Hana  Mohamed" -> {"hana", "mohamed"}).
std::vector<std::string> foldedWords(const std::string& text) {
    std::vector<std::string> words;
    std::istringstream in{text};
    for (std::string word; in >> word;) {
        std::string folded = foldedName(word);
        if (!folded.empty()) words.push_back(std::move(folded));
    }
    return words;
}

// A short name is enough: at least two words, starting with the same first name as the record, and the
// other words appear in the record in the same order (words in between may be left out).
// "Hana Mohamed" and "Hana Mohamed Abdelwahed" both match "Hana Mohamed Ahmed Abdelwahed".
bool isShortFormOf(const std::string& typed, const std::string& officialName) {
    const auto mine = foldedWords(typed);
    const auto official = foldedWords(officialName);
    if (mine.size() < 2 || official.empty() || mine.front() != official.front()) return false;
    std::size_t at = 1;
    for (std::size_t i = 1; i < mine.size(); ++i) {
        while (at < official.size() && official[at] != mine[i]) ++at;
        if (at == official.size()) return false;
        ++at;
    }
    return true;
}
}  // namespace

bool InMemoryUniversityDatabase::nameMatches(const std::string& universityId, const std::string& fullName) const {
    const auto found = records_.find(universityId);
    if (found == records_.end()) return false;
    const std::string& official = found->second.fullName;
    return official.empty() || foldedName(official) == foldedName(fullName) || isShortFormOf(fullName, official);
}

void InMemoryUniversityDatabase::loadCsv(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot open the university file: " + path);
    std::string line;
    int lineNumber = 0;
    std::map<std::string, Record> loaded;
    while (std::getline(file, line)) {
        ++lineNumber;
        if (lineNumber == 1 && line.compare(0, 3, "\xEF\xBB\xBF") == 0) line.erase(0, 3);   // byte-order mark
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty()) continue;
        const auto fail = [&](const std::string& why) {
            return std::runtime_error(path + " line " + std::to_string(lineNumber) + ": " + why);
        };
        if (lineNumber == 1) {
            if (line != "id,name,category") throw fail("the first line must be: id,name,category");
            continue;
        }
        const auto first = line.find(',');
        const auto last = line.rfind(',');
        if (first == std::string::npos || first == last) throw fail("expected id,name,category");
        const std::string id = line.substr(0, first);
        const std::string name = line.substr(first + 1, last - first - 1);
        const std::string category = line.substr(last + 1);
        if (id.empty() || id.size() > 20 || !std::all_of(id.begin(), id.end(), [](unsigned char c) { return std::isdigit(c) != 0; }))
            throw fail("the id must be digits only");
        if (name.empty() || name.size() > 200) throw fail("the name must be 1 to 200 characters");
        if (category != "student" && category != "professor") throw fail("the category must be student or professor");
        if (!loaded.emplace(id, Record{category == "student" ? DriverCategory::Student : DriverCategory::Professor, name}).second)
            throw fail("the id " + id + " appears twice");
    }
    for (auto& [id, record] : loaded) records_[id] = std::move(record);
}

void InMemoryDriverRepository::add(std::shared_ptr<RegisteredDriver> driver) { drivers_.push_back(std::move(driver)); }

std::shared_ptr<RegisteredDriver> InMemoryDriverRepository::findByUniversityId(const std::string& universityId) const {
    const auto found = std::find_if(drivers_.begin(), drivers_.end(),
                                    [&](const auto& d) { return d->universityId() == universityId; });
    return found == drivers_.end() ? nullptr : *found;
}

std::shared_ptr<RegisteredDriver> InMemoryDriverRepository::findByUsername(const std::string& username) const {
    const auto found = std::find_if(drivers_.begin(), drivers_.end(),
                                    [&](const auto& d) { return d->username() == username; });
    return found == drivers_.end() ? nullptr : *found;
}

std::shared_ptr<RegisteredDriver> InMemoryDriverRepository::findByPlate(const std::string& plate) const {
    const Vehicle probe{plate};                                  // reuses the plate clean-up (trim, upper case)
    const auto found = std::find_if(drivers_.begin(), drivers_.end(), [&](const auto& d) {
        return std::any_of(d->vehicles().begin(), d->vehicles().end(),
                           [&](const auto& v) { return v->getLicensePlate() == probe.getLicensePlate(); });
    });
    return found == drivers_.end() ? nullptr : *found;
}

}  // namespace campus
