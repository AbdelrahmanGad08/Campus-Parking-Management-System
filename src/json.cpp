#include "campus/json.h"

#include <cstdio>

namespace campus {

Json& Json::push(Json value) {
    if (kind_ != Kind::Array) throw JsonError("not an array");
    items_.push_back(std::move(value));
    return *this;
}

Json& Json::set(const std::string& key, Json value) {
    if (kind_ != Kind::Object) throw JsonError("not an object");
    for (auto& member : members_) {
        if (member.first == key) {
            member.second = std::move(value);
            return *this;
        }
    }
    members_.emplace_back(key, std::move(value));
    return *this;
}

const Json* Json::find(const std::string& key) const {
    if (kind_ != Kind::Object) return nullptr;
    for (const auto& member : members_) {
        if (member.first == key) return &member.second;
    }
    return nullptr;
}

std::string Json::text(const std::string& key, const std::string& fallback) const {
    const Json* value = find(key);
    if (value == nullptr) return fallback;
    if (value->kind_ != Kind::String) throw JsonError("'" + key + "' must be text");
    return value->string_;
}

long long Json::integer(const std::string& key, long long fallback) const {
    const Json* value = find(key);
    if (value == nullptr) return fallback;
    if (value->kind_ != Kind::Number) throw JsonError("'" + key + "' must be a number");
    return value->number_;
}

const std::string& Json::asText() const {
    if (kind_ != Kind::String) throw JsonError("not a text");
    return string_;
}

// ---- writing ----
static void escapeTo(std::string& out, const std::string& text) {
    out += '"';
    for (const unsigned char c : text) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buffer[8];
                    std::snprintf(buffer, sizeof buffer, "\\u%04x", c);
                    out += buffer;
                } else {
                    out += static_cast<char>(c);
                }
        }
    }
    out += '"';
}

void Json::dumpTo(std::string& out) const {
    switch (kind_) {
        case Kind::Null: out += "null"; break;
        case Kind::Bool: out += bool_ ? "true" : "false"; break;
        case Kind::Number: out += std::to_string(number_); break;
        case Kind::String: escapeTo(out, string_); break;
        case Kind::Array: {
            out += '[';
            for (std::size_t i = 0; i < items_.size(); ++i) {
                if (i > 0) out += ',';
                items_[i].dumpTo(out);
            }
            out += ']';
            break;
        }
        case Kind::Object: {
            out += '{';
            for (std::size_t i = 0; i < members_.size(); ++i) {
                if (i > 0) out += ',';
                escapeTo(out, members_[i].first);
                out += ':';
                members_[i].second.dumpTo(out);
            }
            out += '}';
            break;
        }
    }
}

std::string Json::dump() const {
    std::string out;
    dumpTo(out);
    return out;
}

// ---- reading ----
class JsonParser {
public:
    explicit JsonParser(const std::string& text) : text_{text} {}

    Json parseDocument() {
        if (text_.size() > Json::maxText) throw JsonError("request body too large");
        Json value = parseValue(0);
        skipSpace();
        if (pos_ != text_.size()) throw JsonError("unexpected text after the JSON value");
        return value;
    }

private:
    const std::string& text_;
    std::size_t pos_{0};

    void skipSpace() {
        while (pos_ < text_.size() && (text_[pos_] == ' ' || text_[pos_] == '\n' || text_[pos_] == '\t' || text_[pos_] == '\r')) ++pos_;
    }
    char peek() {
        skipSpace();
        if (pos_ >= text_.size()) throw JsonError("the JSON ends too early");
        return text_[pos_];
    }
    void expect(char c) {
        if (peek() != c) throw JsonError(std::string{"expected '"} + c + "'");
        ++pos_;
    }
    bool takeWord(const char* word) {
        const std::string w{word};
        if (text_.compare(pos_, w.size(), w) != 0) return false;
        pos_ += w.size();
        return true;
    }

    Json parseValue(std::size_t depth) {
        if (depth > Json::maxDepth) throw JsonError("the JSON is nested too deeply");
        const char c = peek();
        if (c == '{') return parseObject(depth);
        if (c == '[') return parseArray(depth);
        if (c == '"') return Json{parseString()};
        if (takeWord("true")) return Json{true};
        if (takeWord("false")) return Json{false};
        if (takeWord("null")) return Json{};
        if (c == '-' || (c >= '0' && c <= '9')) return parseNumber();
        throw JsonError("not valid JSON");
    }

    Json parseObject(std::size_t depth) {
        Json result = Json::object();
        expect('{');
        if (peek() == '}') { ++pos_; return result; }
        for (;;) {
            if (peek() != '"') throw JsonError("a key must be text");
            std::string key = parseString();
            expect(':');
            result.set(key, parseValue(depth + 1));
            const char next = peek();
            ++pos_;
            if (next == '}') return result;
            if (next != ',') throw JsonError("expected ',' or '}'");
        }
    }

    Json parseArray(std::size_t depth) {
        Json result = Json::array();
        expect('[');
        if (peek() == ']') { ++pos_; return result; }
        for (;;) {
            result.push(parseValue(depth + 1));
            const char next = peek();
            ++pos_;
            if (next == ']') return result;
            if (next != ',') throw JsonError("expected ',' or ']'");
        }
    }

    Json parseNumber() {
        const std::size_t start = pos_;
        if (text_[pos_] == '-') ++pos_;
        const std::size_t digitsFrom = pos_;
        while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') ++pos_;
        const std::size_t digits = pos_ - digitsFrom;
        if (digits == 0 || digits > 15) throw JsonError("a number is missing or too long (whole numbers only)");
        if (pos_ < text_.size() && (text_[pos_] == '.' || text_[pos_] == 'e' || text_[pos_] == 'E')) throw JsonError("only whole numbers are accepted");
        return Json{static_cast<long long>(std::stoll(text_.substr(start, pos_ - start)))};
    }

    std::string parseString() {
        expect('"');
        std::string out;
        for (;;) {
            if (pos_ >= text_.size()) throw JsonError("a text is not closed");
            const unsigned char c = static_cast<unsigned char>(text_[pos_++]);
            if (c == '"') return out;
            if (c < 0x20) throw JsonError("a control character inside a text");
            if (c != '\\') { out += static_cast<char>(c); continue; }
            if (pos_ >= text_.size()) throw JsonError("a text is not closed");
            const char escape = text_[pos_++];
            switch (escape) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'u': appendCodePoint(out); break;
                default: throw JsonError("unknown escape in a text");
            }
        }
    }

    // \uXXXX as UTF-8 (surrogate pairs are refused: the forms of this system do not need them).
    void appendCodePoint(std::string& out) {
        if (pos_ + 4 > text_.size()) throw JsonError("bad \\u escape");
        unsigned code = 0;
        for (int i = 0; i < 4; ++i) {
            const char h = text_[pos_++];
            code <<= 4;
            if (h >= '0' && h <= '9') code |= static_cast<unsigned>(h - '0');
            else if (h >= 'a' && h <= 'f') code |= static_cast<unsigned>(h - 'a' + 10);
            else if (h >= 'A' && h <= 'F') code |= static_cast<unsigned>(h - 'A' + 10);
            else throw JsonError("bad \\u escape");
        }
        if (code >= 0xD800 && code <= 0xDFFF) throw JsonError("surrogate pairs are not supported");
        if (code < 0x80) {
            out += static_cast<char>(code);
        } else if (code < 0x800) {
            out += static_cast<char>(0xC0 | (code >> 6));
            out += static_cast<char>(0x80 | (code & 0x3F));
        } else {
            out += static_cast<char>(0xE0 | (code >> 12));
            out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (code & 0x3F));
        }
    }
};

Json Json::parse(const std::string& text) { return JsonParser{text}.parseDocument(); }

}  // namespace campus
