#ifndef CAMPUS_SECURITY_H
#define CAMPUS_SECURITY_H
// Password hashing and random ids. The standard library has no hash function, so a small SHA-256 is
// included, with HMAC and PBKDF2 on top. Prototype level: a production system should use a vetted
// library (libsodium, Argon2). The functions are checked against published test vectors.
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace campus {

using Digest = std::array<std::uint8_t, 32>;

Digest sha256(const std::string& bytes);
std::string toHex(const Digest& digest);                              // lower-case hex
std::string sha256Hex(const std::string& text);
Digest hmacSha256(const std::string& key, const std::string& message);
Digest pbkdf2HmacSha256(const std::string& password, const std::string& salt, unsigned iterations);

// Random text from the operating system's entropy source (std::random_device on every call),
// because QR codes and salts must not be guessable.
std::string randomHex(std::size_t length);

std::string randomDigits(std::size_t length);                          // CSPRNG, for ids that must not be guessable
void requireStrongPassword(const std::string& password, const std::string& username);   // throws ValidationError
std::string hashPassword(const std::string& password);               // "pbkdf2-sha256$iterations$salt$digest"
bool passwordMatches(const std::string& password, const std::string& stored);

}  // namespace campus

#endif  // CAMPUS_SECURITY_H
