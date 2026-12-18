#ifndef CAMPUS_JSON_H
#define CAMPUS_JSON_H
// A small JSON value for the web backend: build a reply, or read a request body.
// The parser is strict and bounded (size and nesting limits) because its input comes from the network.
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace campus {

class JsonError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class Json {
public:
    enum class Kind { Null, Bool, Number, String, Array, Object };
    using Member = std::pair<std::string, Json>;

    Json() = default;                                   // null
    Json(bool value) : kind_{Kind::Bool}, bool_{value} {}                        // NOLINT: implicit on purpose, builds replies tersely
    Json(int value) : kind_{Kind::Number}, number_{value} {}                     // NOLINT
    Json(long long value) : kind_{Kind::Number}, number_{value} {}               // NOLINT
    Json(std::size_t value) : kind_{Kind::Number}, number_{static_cast<long long>(value)} {}   // NOLINT
    Json(const char* value) : kind_{Kind::String}, string_{value} {}             // NOLINT
    Json(std::string value) : kind_{Kind::String}, string_{std::move(value)} {}  // NOLINT

    static Json array() { Json j; j.kind_ = Kind::Array; return j; }
    static Json object() { Json j; j.kind_ = Kind::Object; return j; }

    Kind kind() const { return kind_; }
    Json& push(Json value);                              // array: append
    Json& set(const std::string& key, Json value);       // object: add or replace

    // Reading (a wrong type or a missing key is a JsonError, never undefined behaviour).
    bool isObject() const { return kind_ == Kind::Object; }
    const Json* find(const std::string& key) const;      // null when absent
    std::string text(const std::string& key, const std::string& fallback = "") const;   // string member, or fallback
    long long integer(const std::string& key, long long fallback = 0) const;
    const std::vector<Json>& items() const { return items_; }
    const std::string& asText() const;                   // this value as text (JsonError when it is not text)

    std::string dump() const;                            // compact JSON, strings escaped
    static Json parse(const std::string& text);          // throws JsonError

    static constexpr std::size_t maxDepth = 16;
    static constexpr std::size_t maxText = 64 * 1024;

private:
    Kind kind_{Kind::Null};
    bool bool_{false};
    long long number_{0};
    std::string string_;
    std::vector<Json> items_;
    std::vector<Member> members_;
    void dumpTo(std::string& out) const;
    friend class JsonParser;
};

}  // namespace campus

#endif  // CAMPUS_JSON_H
