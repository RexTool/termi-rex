#pragma once

#include <cstdint>
#include <expected>
#include <map>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace termi_rex::core {

class JsonValue {
public:
    using Array = std::vector<JsonValue>;
    using Object = std::map<std::string, JsonValue, std::less<>>;
    using Storage = std::variant<std::nullptr_t, bool, std::int64_t, double, std::string, Array, Object>;

    JsonValue() : value_(nullptr) {}
    JsonValue(std::nullptr_t) : value_(nullptr) {}
    JsonValue(bool value) : value_(value) {}
    JsonValue(int value) : value_(static_cast<std::int64_t>(value)) {}
    JsonValue(std::int64_t value) : value_(value) {}
    JsonValue(double value) : value_(value) {}
    JsonValue(std::string value) : value_(std::move(value)) {}
    JsonValue(std::string_view value) : value_(std::string(value)) {}
    JsonValue(const char* value) : value_(std::string(value ? value : "")) {}
    JsonValue(Array value) : value_(std::move(value)) {}
    JsonValue(Object value) : value_(std::move(value)) {}

    [[nodiscard]] bool isNull() const { return std::holds_alternative<std::nullptr_t>(value_); }
    [[nodiscard]] bool isBool() const { return std::holds_alternative<bool>(value_); }
    [[nodiscard]] bool isInt() const { return std::holds_alternative<std::int64_t>(value_); }
    [[nodiscard]] bool isDouble() const { return std::holds_alternative<double>(value_); }
    [[nodiscard]] bool isNumber() const { return isInt() || isDouble(); }
    [[nodiscard]] bool isString() const { return std::holds_alternative<std::string>(value_); }
    [[nodiscard]] bool isArray() const { return std::holds_alternative<Array>(value_); }
    [[nodiscard]] bool isObject() const { return std::holds_alternative<Object>(value_); }

    [[nodiscard]] bool asBool(bool fallback = false) const;
    [[nodiscard]] std::int64_t asInt(std::int64_t fallback = 0) const;
    [[nodiscard]] double asDouble(double fallback = 0.0) const;
    [[nodiscard]] std::string asString(std::string_view fallback = "") const;
    [[nodiscard]] const Array* asArray() const;
    [[nodiscard]] const Object* asObject() const;
    [[nodiscard]] Array* asArrayMutable();
    [[nodiscard]] Object* asObjectMutable();

    [[nodiscard]] const JsonValue* get(std::string_view key) const;
    [[nodiscard]] std::string getString(std::string_view key, std::string_view fallback = "") const;
    [[nodiscard]] bool getBool(std::string_view key, bool fallback = false) const;
    [[nodiscard]] std::int64_t getInt(std::string_view key, std::int64_t fallback = 0) const;
    [[nodiscard]] double getDouble(std::string_view key, double fallback = 0.0) const;

    [[nodiscard]] std::string dump(int indent = -1) const;
    static std::expected<JsonValue, std::string> parse(std::string_view input);

    bool operator==(const JsonValue&) const = default;

private:
    Storage value_;
};

}  // namespace termi_rex::core
