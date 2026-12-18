#include "campus/security.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <random>
#include <string_view>
#include <vector>

#include "campus/config.h"

namespace campus {

namespace {
constexpr std::array<std::uint32_t, 64> k = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

std::uint32_t rotr(std::uint32_t x, unsigned n) { return (x >> n) | (x << (32U - n)); }
}  // namespace

Digest sha256(const std::string& bytes) {
    std::array<std::uint32_t, 8> h = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                      0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::vector<std::uint8_t> data(bytes.begin(), bytes.end());
    const std::uint64_t bitLength = static_cast<std::uint64_t>(data.size()) * 8U;
    data.push_back(0x80);
    while (data.size() % 64 != 56) data.push_back(0);
    for (int shift = 56; shift >= 0; shift -= 8) {
        data.push_back(static_cast<std::uint8_t>(bitLength >> shift));
    }
    for (std::size_t block = 0; block < data.size(); block += 64) {
        std::array<std::uint32_t, 64> w{};
        for (std::size_t i = 0; i < 16; ++i) {
            w[i] = (static_cast<std::uint32_t>(data[block + 4 * i]) << 24) |
                   (static_cast<std::uint32_t>(data[block + 4 * i + 1]) << 16) |
                   (static_cast<std::uint32_t>(data[block + 4 * i + 2]) << 8) |
                   static_cast<std::uint32_t>(data[block + 4 * i + 3]);
        }
        for (std::size_t i = 16; i < 64; ++i) {
            const std::uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const std::uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        auto v = h;
        for (std::size_t i = 0; i < 64; ++i) {
            const std::uint32_t s1 = rotr(v[4], 6) ^ rotr(v[4], 11) ^ rotr(v[4], 25);
            const std::uint32_t ch = (v[4] & v[5]) ^ (~v[4] & v[6]);
            const std::uint32_t t1 = v[7] + s1 + ch + k[i] + w[i];
            const std::uint32_t s0 = rotr(v[0], 2) ^ rotr(v[0], 13) ^ rotr(v[0], 22);
            const std::uint32_t maj = (v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]);
            const std::uint32_t t2 = s0 + maj;
            v = {t1 + t2, v[0], v[1], v[2], v[3] + t1, v[4], v[5], v[6]};
        }
        for (std::size_t i = 0; i < 8; ++i) h[i] += v[i];
    }
    Digest out{};
    for (std::size_t i = 0; i < h.size(); ++i) {
        for (std::size_t b = 0; b < 4; ++b) out[i * 4 + b] = static_cast<std::uint8_t>(h[i] >> (24U - 8U * b));
    }
    return out;
}

std::string toHex(const Digest& digest) {
    static constexpr std::string_view digits = "0123456789abcdef";
    std::string out;
    out.reserve(digest.size() * 2);
    for (const std::uint8_t byte : digest) {
        out.push_back(digits[byte >> 4U]);
        out.push_back(digits[byte & 0xFU]);
    }
    return out;
}

std::string sha256Hex(const std::string& text) { return toHex(sha256(text)); }

namespace {
constexpr std::size_t sha256BlockSize = 64;

std::string asBytes(const Digest& digest) { return std::string(digest.begin(), digest.end()); }
}  // namespace

Digest hmacSha256(const std::string& key, const std::string& message) {
    std::string block = key.size() > sha256BlockSize ? asBytes(sha256(key)) : key;
    block.resize(sha256BlockSize, '\0');
    std::string inner(sha256BlockSize, '\0');
    std::string outer(sha256BlockSize, '\0');
    for (std::size_t i = 0; i < sha256BlockSize; ++i) {
        inner[i] = static_cast<char>(block[i] ^ 0x36);
        outer[i] = static_cast<char>(block[i] ^ 0x5c);
    }
    return sha256(outer + asBytes(sha256(inner + message)));
}

// RFC 8018, one 32-byte output block (the length of a SHA-256 digest).
Digest pbkdf2HmacSha256(const std::string& password, const std::string& salt, unsigned iterations) {
    if (iterations == 0) throw ValidationError("PBKDF2 needs at least one iteration");
    Digest u = hmacSha256(password, salt + std::string("\0\0\0\1", 4));
    Digest result = u;
    for (unsigned round = 1; round < iterations; ++round) {
        u = hmacSha256(password, asBytes(u));
        for (std::size_t i = 0; i < result.size(); ++i) result[i] = static_cast<std::uint8_t>(result[i] ^ u[i]);
    }
    return result;
}

std::string randomHex(std::size_t length) {
    static constexpr std::string_view digits = "0123456789ABCDEF";
    std::random_device device;                          // OS entropy, not a seeded pseudo-random engine
    std::string out;
    out.reserve(length);
    while (out.size() < length) {
        std::uint32_t word = device();
        for (int i = 0; i < 8 && out.size() < length; ++i) {
            out.push_back(digits[word & 0xFU]);
            word >>= 4U;
        }
    }
    return out;
}

namespace {
constexpr std::string_view passwordScheme = "pbkdf2-sha256";
constexpr unsigned maxStoredIterations = 10'000'000;    // a damaged record must not hang the login
}  // namespace

std::string randomDigits(std::size_t length) {
    std::random_device device;
    std::string out;
    out.reserve(length);
    while (out.size() < length) {
        const std::uint32_t word = device();
        if (word >= 4000000000U) continue;                  // reject the top slice so every digit is equally likely
        out.push_back(static_cast<char>('0' + word % 10U));
    }
    return out;
}

void requireStrongPassword(const std::string& password, const std::string& username) {
    const auto isLetter = [](unsigned char c) { return std::isalpha(c) != 0; };
    const auto isDigit = [](unsigned char c) { return std::isdigit(c) != 0; };
    const auto lower = [](std::string text) {
        std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return text;
    };
    if (password.size() < config::minPasswordLength) {
        throw ValidationError("the password must have at least " + std::to_string(config::minPasswordLength) + " characters");
    }
    if (!std::any_of(password.begin(), password.end(), isLetter) || !std::any_of(password.begin(), password.end(), isDigit)) {
        throw ValidationError("the password needs at least one letter and one digit");
    }
    if (lower(password) == lower(username)) throw ValidationError("the password must not be the username");
}

std::string hashPassword(const std::string& password) {
    const std::string salt = randomHex(config::saltLength);
    const unsigned rounds = config::passwordHashIterations;
    return std::string{passwordScheme} + "$" + std::to_string(rounds) + "$" + salt + "$" +
           toHex(pbkdf2HmacSha256(password, salt, rounds));
}

bool passwordMatches(const std::string& password, const std::string& stored) {
    // "scheme$iterations$salt$digest"
    const auto first = stored.find('$');
    const auto second = first == std::string::npos ? first : stored.find('$', first + 1);
    const auto third = second == std::string::npos ? second : stored.find('$', second + 1);
    if (third == std::string::npos || stored.compare(0, first, passwordScheme) != 0) return false;

    unsigned rounds = 0;
    const char* begin = stored.data() + first + 1;
    const char* end = stored.data() + second;
    const auto parsed = std::from_chars(begin, end, rounds);
    if (parsed.ec != std::errc{} || parsed.ptr != end || rounds == 0 || rounds > maxStoredIterations) return false;

    const std::string salt = stored.substr(second + 1, third - second - 1);
    const std::string expected = stored.substr(third + 1);
    const std::string actual = toHex(pbkdf2HmacSha256(password, salt, rounds));
    if (expected.size() != actual.size()) return false;
    unsigned char difference = 0;                      // compare every character: same time for any input
    for (std::size_t i = 0; i < expected.size(); ++i) {
        difference = static_cast<unsigned char>(difference | (expected[i] ^ actual[i]));
    }
    return difference == 0;
}

}  // namespace campus
