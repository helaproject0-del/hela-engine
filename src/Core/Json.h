#pragma once

#include <cstdint>
#include <initializer_list>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include "../Math/HelaMath.h"

namespace Hela {

// Lightweight RFC 8259 JSON value representation for AI tool calling,
// MCP JSON-RPC 2.0 transport, and structured engine data interchange.
class JsonValue {
public:
    enum class Type : uint8_t {
        Null = 0,
        Bool,
        Int,
        Double,
        String,
        Array,
        Object
    };

    using ArrayType  = std::vector<JsonValue>;
    using ObjectType = std::map<std::string, JsonValue>;

    JsonValue() = default;
    JsonValue(std::nullptr_t) : m_Type(Type::Null) {}
    JsonValue(bool v) : m_Type(Type::Bool), m_Bool(v) {}
    JsonValue(int v) : m_Type(Type::Int), m_Int(v) {}
    JsonValue(uint32_t v) : m_Type(Type::Int), m_Int(static_cast<int64_t>(v)) {}
    JsonValue(int64_t v) : m_Type(Type::Int), m_Int(v) {}
    JsonValue(size_t v) : m_Type(Type::Int), m_Int(static_cast<int64_t>(v)) {}
    JsonValue(double v) : m_Type(Type::Double), m_Double(v) {}
    JsonValue(float v) : m_Type(Type::Double), m_Double(static_cast<double>(v)) {}
    JsonValue(const char* v) : m_Type(Type::String), m_String(v ? v : "") {}
    JsonValue(std::string v) : m_Type(Type::String), m_String(std::move(v)) {}
    JsonValue(ArrayType v) : m_Type(Type::Array), m_Array(std::move(v)) {}
    JsonValue(ObjectType v) : m_Type(Type::Object), m_Object(std::move(v)) {}

    static JsonValue MakeObject() { return JsonValue(ObjectType{}); }
    static JsonValue MakeArray() { return JsonValue(ArrayType{}); }
    static JsonValue Object() { return MakeObject(); }
    static JsonValue Array() { return MakeArray(); }
    static JsonValue Array(std::initializer_list<JsonValue> items) { return JsonValue(ArrayType(items)); }
    static JsonValue FromVec2(const Vec2& v);
    static JsonValue FromVec3(const Vec3& v);
    static JsonValue FromVec4(const Vec4& v);

    [[nodiscard]] Type GetType() const noexcept { return m_Type; }
    [[nodiscard]] bool IsNull() const noexcept { return m_Type == Type::Null; }
    [[nodiscard]] bool IsBool() const noexcept { return m_Type == Type::Bool; }
    [[nodiscard]] bool IsInt() const noexcept { return m_Type == Type::Int; }
    [[nodiscard]] bool IsNumber() const noexcept { return m_Type == Type::Int || m_Type == Type::Double; }
    [[nodiscard]] bool IsString() const noexcept { return m_Type == Type::String; }
    [[nodiscard]] bool IsArray() const noexcept { return m_Type == Type::Array; }
    [[nodiscard]] bool IsObject() const noexcept { return m_Type == Type::Object; }

    [[nodiscard]] bool AsBool(bool fallback = false) const noexcept;
    [[nodiscard]] int AsInt(int fallback = 0) const noexcept;
    [[nodiscard]] int64_t AsInt64(int64_t fallback = 0) const noexcept;
    [[nodiscard]] double AsDouble(double fallback = 0.0) const noexcept;
    [[nodiscard]] float AsFloat(float fallback = 0.0f) const noexcept;
    [[nodiscard]] const std::string& AsString() const noexcept;
    [[nodiscard]] std::string AsString(const std::string& fallback) const { return AsStringOr(fallback); }
    [[nodiscard]] std::string AsStringOr(const std::string& fallback) const;
    [[nodiscard]] const ArrayType& AsArray() const noexcept;
    [[nodiscard]] ArrayType& AsArrayMut();
    [[nodiscard]] const ObjectType& AsObject() const noexcept;
    [[nodiscard]] ObjectType& AsObjectMut();

    [[nodiscard]] bool Contains(const std::string& key) const noexcept;
    [[nodiscard]] bool Has(const std::string& key) const noexcept { return Contains(key); }
    [[nodiscard]] size_t Size() const noexcept {
        return m_Type == Type::Array ? m_Array.size() : (m_Type == Type::Object ? m_Object.size() : 0);
    }
    [[nodiscard]] const JsonValue& At(size_t index) const noexcept { return (*this)[index]; }
    [[nodiscard]] const JsonValue& Get(const std::string& key) const noexcept;
    JsonValue& operator[](const std::string& key);
    const JsonValue& operator[](size_t index) const noexcept;

    void Set(const std::string& key, JsonValue value);
    void PushBack(JsonValue value);

    [[nodiscard]] std::string GetString(const std::string& key, const std::string& fallback = "") const;
    [[nodiscard]] bool GetBool(const std::string& key, bool fallback = false) const noexcept;
    [[nodiscard]] int GetInt(const std::string& key, int fallback = 0) const noexcept;
    [[nodiscard]] int64_t GetInt64(const std::string& key, int64_t fallback = 0) const noexcept;
    [[nodiscard]] double GetDouble(const std::string& key, double fallback = 0.0) const noexcept;
    [[nodiscard]] float GetFloat(const std::string& key, float fallback = 0.0f) const noexcept;
    [[nodiscard]] Vec2 GetVec2(const std::string& key, const Vec2& fallback = {0.0f, 0.0f}) const noexcept;
    [[nodiscard]] Vec3 GetVec3(const std::string& key, const Vec3& fallback = {0.0f, 0.0f, 0.0f}) const noexcept;
    [[nodiscard]] Vec4 GetVec4(const std::string& key, const Vec4& fallback = {0.0f, 0.0f, 0.0f, 1.0f}) const noexcept;

    [[nodiscard]] std::string Dump(int indent = -1) const;
    [[nodiscard]] std::string Dump(bool pretty) const { return Dump(pretty ? 2 : -1); }
    static std::optional<JsonValue> Parse(const std::string& text, std::string* outError = nullptr);

private:
    void DumpTo(std::string& out, int indent, int depth) const;

    Type m_Type = Type::Null;
    bool m_Bool = false;
    int64_t m_Int = 0;
    double m_Double = 0.0;
    std::string m_String;
    ArrayType m_Array;
    ObjectType m_Object;
};

[[nodiscard]] std::string Base64Encode(const uint8_t* data, size_t size);
[[nodiscard]] std::string Base64Encode(const std::vector<uint8_t>& bytes);

} // namespace Hela
