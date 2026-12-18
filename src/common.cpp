#include "campus/common.h"

#include <ctime>

namespace campus {

TimePoint now() { return std::chrono::system_clock::now(); }

TimePoint startOfDay(TimePoint t) {
    return std::chrono::floor<Days>(t);
}

TimePoint today() { return startOfDay(now()); }

namespace {
std::tm utcParts(std::time_t raw) {
    std::tm parts{};
#ifdef _WIN32
    gmtime_s(&parts, &raw);                              // Windows (MSVC and MinGW-w64) has no gmtime_r
#else
    gmtime_r(&raw, &parts);
#endif
    return parts;
}

std::string format(TimePoint t, const char* pattern) {
    const std::tm parts = utcParts(std::chrono::system_clock::to_time_t(t));
    std::string buffer(32, '\0');
    const std::size_t written = std::strftime(buffer.data(), buffer.size(), pattern, &parts);
    buffer.resize(written);
    return buffer;
}
}  // namespace

std::string formatDate(TimePoint t) { return format(t, "%Y-%m-%d"); }
std::string formatDateTime(TimePoint t) { return format(t, "%Y-%m-%d %H:%M:%S"); }

std::string zeroPad(long long value, std::size_t width) {
    std::string digits = std::to_string(value < 0 ? -value : value);
    if (digits.size() < width) digits.insert(0, width - digits.size(), '0');
    return value < 0 ? "-" + digits : digits;
}

std::string Money::toString() const {
    const long long whole = piasters_ / 100;
    const long long cents = (piasters_ < 0 ? -piasters_ : piasters_) % 100;
    if (cents == 0) return std::to_string(whole);
    return std::to_string(whole) + "." + zeroPad(cents, 2);
}

}  // namespace campus
