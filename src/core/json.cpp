#include "core/json.hpp"

#include <cctype>
#include <charconv>
#include <cmath>
#include <format>
#include <sstream>

namespace termi_rex::core {

namespace {

void appendUtf8(std::string& out, std::uint32_t cp) {
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | ((cp >> 6) & 0x1F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | ((cp >> 12) & 0x0F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0x10FFFF) {
        out.push_back(static_cast<char>(0xF0 | ((cp >> 18) & 0x07)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

class Parser {
public:
    explicit Parser(std::string_view input) : input_(input) {}

    std::expected<JsonValue, std::string> parseRoot() {
        skipWhitespace();
        auto val = parseValue(0);
        if (!val) return val;
        skipWhitespace();
        if (pos_ != input_.size()) {
            return std::unexpected(errorAt("unexpected trailing characters"));
        }
        return val;
    }

private:
    static constexpr int kMaxDepth = 256;

    std::string_view input_;
    std::size_t pos_ = 0;

    void skipWhitespace() {
        while (pos_ < input_.size() &&
               (input_[pos_] == ' ' || input_[pos_] == '\t' ||
                input_[pos_] == '\n' || input_[pos_] == '\r')) {
            ++pos_;
        }
    }

    std::string errorAt(std::string_view msg) const {
        return std::format("JSON parse error at offset {}: {}", pos_, msg);
    }

    std::expected<JsonValue, std::string> parseValue(int depth) {
        if (depth > kMaxDepth) {
            return std::unexpected(errorAt("maximum nesting depth exceeded"));
        }
        skipWhitespace();
        if (pos_ >= input_.size()) {
            return std::unexpected(errorAt("unexpected end of input"));
        }

        const char ch = input_[pos_];
        if (ch == 'n') return parseLiteral("null", JsonValue(nullptr));
        if (ch == 't') return parseLiteral("true", JsonValue(true));
        if (ch == 'f') return parseLiteral("false", JsonValue(false));
        if (ch == '"') {
            auto str = parseString();
            if (!str) return std::unexpected(str.error());
            return JsonValue(std::move(*str));
        }
        if (ch == '[') return parseArray(depth + 1);
        if (ch == '{') return parseObject(depth + 1);
        if (ch == '-' || std::isdigit(static_cast<unsigned char>(ch))) {
            return parseNumber();
        }
        return std::unexpected(errorAt("unexpected token"));
    }

    std::expected<JsonValue, std::string> parseLiteral(std::string_view lit, JsonValue value) {
        if (input_.substr(pos_, lit.size()) != lit) {
            return std::unexpected(errorAt("invalid literal"));
        }
        pos_ += lit.size();
        return value;
    }

    std::expected<std::uint32_t, std::string> parseHex4() {
        if (pos_ + 4 > input_.size()) {
            return std::unexpected(errorAt("incomplete unicode escape"));
        }
        std::uint32_t code = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = input_[pos_++];
            code <<= 4;
            if (c >= '0' && c <= '9') code |= static_cast<std::uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') code |= static_cast<std::uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') code |= static_cast<std::uint32_t>(c - 'A' + 10);
            else return std::unexpected(errorAt("invalid hex digit in unicode escape"));
        }
        return code;
    }

    std::expected<std::string, std::string> parseString() {
        if (pos_ >= input_.size() || input_[pos_] != '"') {
            return std::unexpected(errorAt("expected '\"'"));
        }
        ++pos_;
        std::string out;
        while (pos_ < input_.size()) {
            const char ch = input_[pos_++];
            if (ch == '"') {
                return out;
            }
            if (static_cast<unsigned char>(ch) < 0x20) {
                return std::unexpected(errorAt("unescaped control character in string"));
            }
            if (ch != '\\') {
                out.push_back(ch);
                continue;
            }
            if (pos_ >= input_.size()) {
                return std::unexpected(errorAt("unterminated escape sequence"));
            }
            const char esc = input_[pos_++];
            switch (esc) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    auto cp = parseHex4();
                    if (!cp) return std::unexpected(cp.error());
                    if (*cp >= 0xD800 && *cp <= 0xDBFF) {
                        if (pos_ + 2 <= input_.size() && input_[pos_] == '\\' && input_[pos_ + 1] == 'u') {
                            pos_ += 2;
                            auto low = parseHex4();
                            if (!low) return std::unexpected(low.error());
                            if (*low >= 0xDC00 && *low <= 0xDFFF) {
                                const std::uint32_t combined =
                                    0x10000 + (((*cp - 0xD800) << 10) | (*low - 0xDC00));
                                appendUtf8(out, combined);
                            } else {
                                return std::unexpected(errorAt("invalid low surrogate"));
                            }
                        } else {
                            return std::unexpected(errorAt("missing low surrogate"));
                        }
                    } else if (*cp >= 0xDC00 && *cp <= 0xDFFF) {
                        return std::unexpected(errorAt("unexpected low surrogate"));
                    } else {
                        appendUtf8(out, *cp);
                    }
                    break;
                }
                default:
                    return std::unexpected(errorAt("invalid escape character"));
            }
        }
        return std::unexpected(errorAt("unterminated string"));
    }

    std::expected<JsonValue, std::string> parseNumber() {
        const std::size_t start = pos_;
        if (input_[pos_] == '-') {
            ++pos_;
        }
        if (pos_ >= input_.size() || !std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
            return std::unexpected(errorAt("invalid number"));
        }
        if (input_[pos_] == '0') {
            ++pos_;
        } else {
            while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
                ++pos_;
            }
        }

        bool isFloat = false;
        if (pos_ < input_.size() && input_[pos_] == '.') {
            isFloat = true;
            ++pos_;
            if (pos_ >= input_.size() || !std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
                return std::unexpected(errorAt("invalid fractional part in number"));
            }
            while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
                ++pos_;
            }
        }

        if (pos_ < input_.size() && (input_[pos_] == 'e' || input_[pos_] == 'E')) {
            isFloat = true;
            ++pos_;
            if (pos_ < input_.size() && (input_[pos_] == '+' || input_[pos_] == '-')) {
                ++pos_;
            }
            if (pos_ >= input_.size() || !std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
                return std::unexpected(errorAt("invalid exponent in number"));
            }
            while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
                ++pos_;
            }
        }

        const std::string_view token = input_.substr(start, pos_ - start);
        if (!isFloat) {
            std::int64_t val = 0;
            const auto [ptr, ec] = std::from_chars(token.data(), token.data() + token.size(), val);
            if (ec == std::errc() && ptr == token.data() + token.size()) {
                return JsonValue(val);
            }
        }

        double dval = 0.0;
        const auto [ptr, ec] = std::from_chars(token.data(), token.data() + token.size(), dval);
        if (ec != std::errc() || ptr != token.data() + token.size() || !std::isfinite(dval)) {
            return std::unexpected(errorAt("number out of range"));
        }
        return JsonValue(dval);
    }

    std::expected<JsonValue, std::string> parseArray(int depth) {
        ++pos_;  // '['
        JsonValue::Array arr;
        skipWhitespace();
        if (pos_ < input_.size() && input_[pos_] == ']') {
            ++pos_;
            return JsonValue(std::move(arr));
        }

        while (true) {
            auto item = parseValue(depth);
            if (!item) return item;
            arr.push_back(std::move(*item));
            skipWhitespace();
            if (pos_ >= input_.size()) {
                return std::unexpected(errorAt("unterminated array"));
            }
            if (input_[pos_] == ']') {
                ++pos_;
                return JsonValue(std::move(arr));
            }
            if (input_[pos_] != ',') {
                return std::unexpected(errorAt("expected ',' or ']' in array"));
            }
            ++pos_;
        }
    }

    std::expected<JsonValue, std::string> parseObject(int depth) {
        ++pos_;  // '{'
        JsonValue::Object obj;
        skipWhitespace();
        if (pos_ < input_.size() && input_[pos_] == '}') {
            ++pos_;
            return JsonValue(std::move(obj));
        }

        while (true) {
            skipWhitespace();
            auto key = parseString();
            if (!key) return std::unexpected(key.error());
            skipWhitespace();
            if (pos_ >= input_.size() || input_[pos_] != ':') {
                return std::unexpected(errorAt("expected ':' after object key"));
            }
            ++pos_;
            auto val = parseValue(depth);
            if (!val) return val;
            obj.insert_or_assign(std::move(*key), std::move(*val));
            skipWhitespace();
            if (pos_ >= input_.size()) {
                return std::unexpected(errorAt("unterminated object"));
            }
            if (input_[pos_] == '}') {
                ++pos_;
                return JsonValue(std::move(obj));
            }
            if (input_[pos_] != ',') {
                return std::unexpected(errorAt("expected ',' or '}' in object"));
            }
            ++pos_;
        }
    }
};

void dumpString(std::string& out, std::string_view s) {
    out.push_back('"');
    for (unsigned char ch : s) {
        switch (ch) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (ch < 0x20) {
                    out += std::format("\\u{:04x}", static_cast<unsigned int>(ch));
                } else {
                    out.push_back(static_cast<char>(ch));
                }
                break;
        }
    }
    out.push_back('"');
}

void dumpValue(std::string& out, const JsonValue& val, int indent, int level) {
    const auto writeIndent = [&](int lvl) {
        if (indent >= 0) {
            out.push_back('\n');
            out.append(static_cast<std::size_t>(indent * lvl), ' ');
        }
    };

    if (val.isNull()) {
        out += "null";
    } else if (val.isBool()) {
        out += val.asBool() ? "true" : "false";
    } else if (val.isInt()) {
        out += std::to_string(val.asInt());
    } else if (val.isDouble()) {
        const double d = val.asDouble();
        if (!std::isfinite(d)) {
            out += "null";
        } else {
            std::ostringstream oss;
            oss << d;
            out += oss.str();
        }
    } else if (val.isString()) {
        dumpString(out, val.asString());
    } else if (const auto* arr = val.asArray()) {
        if (arr->empty()) {
            out += "[]";
            return;
        }
        out.push_back('[');
        for (std::size_t i = 0; i < arr->size(); ++i) {
            if (i > 0) out.push_back(',');
            if (indent >= 0) writeIndent(level + 1);
            dumpValue(out, (*arr)[i], indent, level + 1);
        }
        if (indent >= 0) writeIndent(level);
        out.push_back(']');
    } else if (const auto* obj = val.asObject()) {
        if (obj->empty()) {
            out += "{}";
            return;
        }
        out.push_back('{');
        std::size_t index = 0;
        for (const auto& [k, v] : *obj) {
            if (index++ > 0) out.push_back(',');
            if (indent >= 0) writeIndent(level + 1);
            dumpString(out, k);
            out.push_back(':');
            if (indent >= 0) out.push_back(' ');
            dumpValue(out, v, indent, level + 1);
        }
        if (indent >= 0) writeIndent(level);
        out.push_back('}');
    }
}

}  // namespace

bool JsonValue::asBool(bool fallback) const {
    if (const auto* p = std::get_if<bool>(&value_)) return *p;
    return fallback;
}

std::int64_t JsonValue::asInt(std::int64_t fallback) const {
    if (const auto* p = std::get_if<std::int64_t>(&value_)) return *p;
    if (const auto* d = std::get_if<double>(&value_)) return static_cast<std::int64_t>(*d);
    return fallback;
}

double JsonValue::asDouble(double fallback) const {
    if (const auto* d = std::get_if<double>(&value_)) return *d;
    if (const auto* p = std::get_if<std::int64_t>(&value_)) return static_cast<double>(*p);
    return fallback;
}

std::string JsonValue::asString(std::string_view fallback) const {
    if (const auto* p = std::get_if<std::string>(&value_)) return *p;
    return std::string(fallback);
}

const JsonValue::Array* JsonValue::asArray() const {
    return std::get_if<Array>(&value_);
}

const JsonValue::Object* JsonValue::asObject() const {
    return std::get_if<Object>(&value_);
}

JsonValue::Array* JsonValue::asArrayMutable() {
    return std::get_if<Array>(&value_);
}

JsonValue::Object* JsonValue::asObjectMutable() {
    return std::get_if<Object>(&value_);
}

const JsonValue* JsonValue::get(std::string_view key) const {
    const auto* obj = asObject();
    if (!obj) return nullptr;
    const auto it = obj->find(key);
    return it == obj->end() ? nullptr : &it->second;
}

std::string JsonValue::getString(std::string_view key, std::string_view fallback) const {
    if (const auto* v = get(key)) return v->asString(fallback);
    return std::string(fallback);
}

bool JsonValue::getBool(std::string_view key, bool fallback) const {
    if (const auto* v = get(key)) return v->asBool(fallback);
    return fallback;
}

std::int64_t JsonValue::getInt(std::string_view key, std::int64_t fallback) const {
    if (const auto* v = get(key)) return v->asInt(fallback);
    return fallback;
}

double JsonValue::getDouble(std::string_view key, double fallback) const {
    if (const auto* v = get(key)) return v->asDouble(fallback);
    return fallback;
}

std::string JsonValue::dump(int indent) const {
    std::string out;
    dumpValue(out, *this, indent, 0);
    return out;
}

std::expected<JsonValue, std::string> JsonValue::parse(std::string_view input) {
    Parser parser(input);
    return parser.parseRoot();
}

}  // namespace termi_rex::core
