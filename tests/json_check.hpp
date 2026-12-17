#pragma once
// Testler için küçük, SIKI bir JSON ayrıştırıcı (RFC 8259). Amaç yazıcının çıktısını bağımsız
// bir okuyucuyla doğrulamak: sondaki virgül, tek tırnak, kaçışsız kontrol karakteri, "NaN" gibi
// şeyleri reddeder. Üretim kodunda kullanılmaz.
#include <cstddef>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace meshkit::testing {

struct JsonValue {
    enum class Type { Null, Bool, Number, String, Array, Object } type = Type::Null;
    bool boolean = false;
    double number = 0.0;
    std::string string;
    std::vector<JsonValue> array;
    // Nesne: anahtarlar ve değerler paralel iki vektörde. std::vector<std::pair<std::string,
    // JsonValue>> kendi içinde tamamlanmamış bir tür taşırdı; GCC buna izin verir ama clang
    // (libstdc++ ile) derlemez.
    std::vector<std::string> objectKeys;
    std::vector<JsonValue> object;

    const JsonValue* get(std::string_view key) const {
        for (std::size_t i = 0; i < objectKeys.size(); ++i)
            if (objectKeys[i] == key) return &object[i];
        return nullptr;
    }
    bool isNull() const { return type == Type::Null; }
};

class JsonParser {
public:
    // Geçerliyse değeri, değilse std::nullopt döner. Sondaki çöp de hatadır.
    static std::optional<JsonValue> parse(std::string_view text) {
        JsonParser p(text);
        p.skipWs();
        auto v = p.parseValue(0);
        if (!v) return std::nullopt;
        p.skipWs();
        if (p.pos_ != p.s_.size()) return std::nullopt;
        return v;
    }

private:
    explicit JsonParser(std::string_view s) : s_(s) {}

    bool atEnd() const { return pos_ >= s_.size(); }
    char peek() const { return s_[pos_]; }

    void skipWs() {
        while (!atEnd() && (peek() == ' ' || peek() == '\n' || peek() == '\r' || peek() == '\t'))
            ++pos_;
    }

    bool consume(std::string_view lit) {
        if (s_.substr(pos_, lit.size()) != lit) return false;
        pos_ += lit.size();
        return true;
    }

    std::optional<JsonValue> parseValue(int depth) {
        if (depth > 64 || atEnd()) return std::nullopt;
        JsonValue v;
        switch (peek()) {
            case '{': return parseObject(depth);
            case '[': return parseArray(depth);
            case '"': {
                auto s = parseString();
                if (!s) return std::nullopt;
                v.type = JsonValue::Type::String;
                v.string = std::move(*s);
                return v;
            }
            case 't':
                if (!consume("true")) return std::nullopt;
                v.type = JsonValue::Type::Bool;
                v.boolean = true;
                return v;
            case 'f':
                if (!consume("false")) return std::nullopt;
                v.type = JsonValue::Type::Bool;
                return v;
            case 'n':
                if (!consume("null")) return std::nullopt;
                return v;
            default: return parseNumber();
        }
    }

    std::optional<JsonValue> parseNumber() {
        const std::size_t start = pos_;
        if (!atEnd() && peek() == '-') ++pos_;
        if (atEnd()) return std::nullopt;
        if (peek() == '0') {
            ++pos_;
        } else if (peek() >= '1' && peek() <= '9') {
            while (!atEnd() && isDigit(peek())) ++pos_;
        } else {
            return std::nullopt;
        }
        if (!atEnd() && peek() == '.') {
            ++pos_;
            if (atEnd() || !isDigit(peek())) return std::nullopt;
            while (!atEnd() && isDigit(peek())) ++pos_;
        }
        if (!atEnd() && (peek() == 'e' || peek() == 'E')) {
            ++pos_;
            if (!atEnd() && (peek() == '+' || peek() == '-')) ++pos_;
            if (atEnd() || !isDigit(peek())) return std::nullopt;
            while (!atEnd() && isDigit(peek())) ++pos_;
        }
        JsonValue v;
        v.type = JsonValue::Type::Number;
        v.number = std::strtod(std::string(s_.substr(start, pos_ - start)).c_str(), nullptr);
        return v;
    }

    static bool isDigit(char c) { return c >= '0' && c <= '9'; }

    static void appendUtf8(std::string& out, unsigned cp) {
        if (cp < 0x80) {
            out += static_cast<char>(cp);
        } else if (cp < 0x800) {
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (cp >> 18));
            out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }

    std::optional<unsigned> parseHex4() {
        if (pos_ + 4 > s_.size()) return std::nullopt;
        unsigned v = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = s_[pos_++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= static_cast<unsigned>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<unsigned>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= static_cast<unsigned>(c - 'A' + 10);
            else return std::nullopt;
        }
        return v;
    }

    std::optional<std::string> parseString() {
        ++pos_;   // açılış tırnağı
        std::string out;
        while (true) {
            if (atEnd()) return std::nullopt;
            const auto c = static_cast<unsigned char>(s_[pos_++]);
            if (c == '"') return out;
            if (c < 0x20) return std::nullopt;   // kaçışsız kontrol karakteri geçersiz
            if (c != '\\') {
                out += static_cast<char>(c);
                continue;
            }
            if (atEnd()) return std::nullopt;
            const char e = s_[pos_++];
            switch (e) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    auto cp = parseHex4();
                    if (!cp) return std::nullopt;
                    unsigned code = *cp;
                    if (code >= 0xD800 && code <= 0xDBFF) {   // üst vekil: alt vekil gelmeli
                        if (!consume("\\u")) return std::nullopt;
                        auto lo = parseHex4();
                        if (!lo || *lo < 0xDC00 || *lo > 0xDFFF) return std::nullopt;
                        code = 0x10000 + ((code - 0xD800) << 10) + (*lo - 0xDC00);
                    } else if (code >= 0xDC00 && code <= 0xDFFF) {
                        return std::nullopt;
                    }
                    appendUtf8(out, code);
                    break;
                }
                default: return std::nullopt;
            }
        }
    }

    std::optional<JsonValue> parseArray(int depth) {
        ++pos_;
        JsonValue v;
        v.type = JsonValue::Type::Array;
        skipWs();
        if (!atEnd() && peek() == ']') {
            ++pos_;
            return v;
        }
        while (true) {
            skipWs();
            auto item = parseValue(depth + 1);
            if (!item) return std::nullopt;
            v.array.push_back(std::move(*item));
            skipWs();
            if (atEnd()) return std::nullopt;
            if (peek() == ',') {
                ++pos_;
                continue;
            }
            if (peek() == ']') {
                ++pos_;
                return v;
            }
            return std::nullopt;
        }
    }

    std::optional<JsonValue> parseObject(int depth) {
        ++pos_;
        JsonValue v;
        v.type = JsonValue::Type::Object;
        skipWs();
        if (!atEnd() && peek() == '}') {
            ++pos_;
            return v;
        }
        while (true) {
            skipWs();
            if (atEnd() || peek() != '"') return std::nullopt;
            auto key = parseString();
            if (!key) return std::nullopt;
            skipWs();
            if (atEnd() || peek() != ':') return std::nullopt;
            ++pos_;
            skipWs();
            auto val = parseValue(depth + 1);
            if (!val) return std::nullopt;
            v.objectKeys.push_back(std::move(*key));
            v.object.push_back(std::move(*val));
            skipWs();
            if (atEnd()) return std::nullopt;
            if (peek() == ',') {
                ++pos_;
                continue;
            }
            if (peek() == '}') {
                ++pos_;
                return v;
            }
            return std::nullopt;
        }
    }

    std::string_view s_;
    std::size_t pos_ = 0;
};

inline std::optional<JsonValue> parseJson(std::string_view text) { return JsonParser::parse(text); }

} // namespace meshkit::testing
