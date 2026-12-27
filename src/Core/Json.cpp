#include "Json.h"
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <iomanip>

namespace Hela {

namespace {

const JsonValue& NullSingleton() {
    static const JsonValue kNull;
    return kNull;
}

const std::string& EmptyStringSingleton() {
    static const std::string kEmpty;
    return kEmpty;
}

const JsonValue::ArrayType& EmptyArraySingleton() {
    static const JsonValue::ArrayType kEmpty;
    return kEmpty;
}

const JsonValue::ObjectType& EmptyObjectSingleton() {
    static const JsonValue::ObjectType kEmpty;
    return kEmpty;
}

void EscapeStringTo(const std::string& s, std::string& out) {
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned int>(c));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    out.push_back('"');
}

void AppendCodepointUTF8(uint32_t cp, std::string& out) {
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
    explicit Parser(const std::string& src) : m_Src(src) {}

    std::optional<JsonValue> ParseRoot(std::string* err) {
        SkipWs();
        auto val = ParseValue(0);
        if (!val) {
            if (err) *err = m_Error;
            return std::nullopt;
        }
        SkipWs();
        if (m_Pos != m_Src.size()) {
            m_Error = "Unexpected trailing characters at offset " + std::to_string(m_Pos);
            if (err) *err = m_Error;
            return std::nullopt;
        }
        return val;
    }

private:
    const std::string& m_Src;
    size_t m_Pos = 0;
    std::string m_Error;

    void SkipWs() noexcept {
        while (m_Pos < m_Src.size()) {
            const char c = m_Src[m_Pos];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') ++m_Pos;
            else break;
        }
    }

    bool Fail(const std::string& msg) {
        if (m_Error.empty()) {
            m_Error = msg + " (at offset " + std::to_string(m_Pos) + ")";
        }
        return false;
    }

    std::optional<JsonValue> ParseValue(int depth) {
        if (depth > 256) {
            Fail("Maximum JSON nesting depth exceeded");
            return std::nullopt;
        }
        SkipWs();
        if (m_Pos >= m_Src.size()) {
            Fail("Unexpected end of JSON input");
            return std::nullopt;
        }

        const char c = m_Src[m_Pos];
        if (c == '{') return ParseObject(depth);
        if (c == '[') return ParseArray(depth);
        if (c == '"') {
            std::string s;
            if (!ParseString(s)) return std::nullopt;
            return JsonValue(std::move(s));
        }
        if (c == 't') {
            if (m_Src.compare(m_Pos, 4, "true") == 0) { m_Pos += 4; return JsonValue(true); }
            Fail("Invalid literal");
            return std::nullopt;
        }
        if (c == 'f') {
            if (m_Src.compare(m_Pos, 5, "false") == 0) { m_Pos += 5; return JsonValue(false); }
            Fail("Invalid literal");
            return std::nullopt;
        }
        if (c == 'n') {
            if (m_Src.compare(m_Pos, 4, "null") == 0) { m_Pos += 4; return JsonValue(nullptr); }
            Fail("Invalid literal");
            return std::nullopt;
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            return ParseNumber();
        }
        Fail(std::string("Unexpected character '") + c + "'");
        return std::nullopt;
    }

    bool ParseHex4(uint32_t& out) {
        if (m_Pos + 4 > m_Src.size()) {
            return Fail("Truncated \\u escape");
        }
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            char c = m_Src[m_Pos++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= static_cast<uint32_t>(c - 'A' + 10);
            else return Fail("Invalid hex digit in \\u escape");
        }
        out = v;
        return true;
    }

    bool ParseString(std::string& out) {
        if (m_Pos >= m_Src.size() || m_Src[m_Pos] != '"') return Fail("Expected '\"'");
        ++m_Pos;
        out.clear();
        while (m_Pos < m_Src.size()) {
            const char c = m_Src[m_Pos++];
            if (c == '"') return true;
            if (c == '\\') {
                if (m_Pos >= m_Src.size()) return Fail("Unterminated string escape");
                const char esc = m_Src[m_Pos++];
                switch (esc) {
                    case '"':  out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/':  out.push_back('/'); break;
                    case 'b':  out.push_back('\b'); break;
                    case 'f':  out.push_back('\f'); break;
                    case 'n':  out.push_back('\n'); break;
                    case 'r':  out.push_back('\r'); break;
                    case 't':  out.push_back('\t'); break;
                    case 'u': {
                        uint32_t cp = 0;
                        if (!ParseHex4(cp)) return false;
                        if (cp >= 0xD800 && cp <= 0xDBFF && m_Pos + 2 <= m_Src.size() &&
                            m_Src[m_Pos] == '\\' && m_Src[m_Pos + 1] == 'u') {
                            m_Pos += 2;
                            uint32_t low = 0;
                            if (!ParseHex4(low)) return false;
                            if (low >= 0xDC00 && low <= 0xDFFF) {
                                cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                            }
                        }
                        AppendCodepointUTF8(cp, out);
                        break;
                    }
                    default:
                        return Fail(std::string("Invalid escape \\") + esc);
                }
            } else {
                out.push_back(c);
            }
        }
        return Fail("Unterminated JSON string");
    }

    std::optional<JsonValue> ParseNumber() {
        const size_t start = m_Pos;
        if (m_Src[m_Pos] == '-') ++m_Pos;
        if (m_Pos >= m_Src.size() || !std::isdigit(static_cast<unsigned char>(m_Src[m_Pos]))) {
            Fail("Invalid number");
            return std::nullopt;
        }
        if (m_Src[m_Pos] == '0') {
            ++m_Pos;
        } else {
            while (m_Pos < m_Src.size() && std::isdigit(static_cast<unsigned char>(m_Src[m_Pos]))) ++m_Pos;
        }
        bool isFloat = false;
        if (m_Pos < m_Src.size() && m_Src[m_Pos] == '.') {
            isFloat = true;
            ++m_Pos;
            if (m_Pos >= m_Src.size() || !std::isdigit(static_cast<unsigned char>(m_Src[m_Pos]))) {
                Fail("Invalid decimal fraction");
                return std::nullopt;
            }
            while (m_Pos < m_Src.size() && std::isdigit(static_cast<unsigned char>(m_Src[m_Pos]))) ++m_Pos;
        }
        if (m_Pos < m_Src.size() && (m_Src[m_Pos] == 'e' || m_Src[m_Pos] == 'E')) {
            isFloat = true;
            ++m_Pos;
            if (m_Pos < m_Src.size() && (m_Src[m_Pos] == '+' || m_Src[m_Pos] == '-')) ++m_Pos;
            if (m_Pos >= m_Src.size() || !std::isdigit(static_cast<unsigned char>(m_Src[m_Pos]))) {
                Fail("Invalid exponent");
                return std::nullopt;
            }
            while (m_Pos < m_Src.size() && std::isdigit(static_cast<unsigned char>(m_Src[m_Pos]))) ++m_Pos;
        }

        const std::string token = m_Src.substr(start, m_Pos - start);
        if (!isFloat) {
            try {
                size_t idx = 0;
                long long v = std::stoll(token, &idx, 10);
                if (idx == token.size()) return JsonValue(static_cast<int64_t>(v));
            } catch (...) {
                // Fall through to double parsing for very large integers.
            }
        }
        char* endPtr = nullptr;
        double d = std::strtod(token.c_str(), &endPtr);
        if (endPtr == token.c_str() || !std::isfinite(d)) {
            Fail("Numeric overflow or invalid number");
            return std::nullopt;
        }
        return JsonValue(d);
    }

    std::optional<JsonValue> ParseArray(int depth) {
        ++m_Pos; // '['
        JsonValue arr = JsonValue::MakeArray();
        SkipWs();
        if (m_Pos < m_Src.size() && m_Src[m_Pos] == ']') {
            ++m_Pos;
            return arr;
        }
        for (;;) {
            auto elem = ParseValue(depth + 1);
            if (!elem) return std::nullopt;
            arr.PushBack(std::move(*elem));
            SkipWs();
            if (m_Pos >= m_Src.size()) {
                Fail("Unterminated array");
                return std::nullopt;
            }
            if (m_Src[m_Pos] == ']') {
                ++m_Pos;
                return arr;
            }
            if (m_Src[m_Pos] != ',') {
                Fail("Expected ',' or ']' in array");
                return std::nullopt;
            }
            ++m_Pos;
        }
    }

    std::optional<JsonValue> ParseObject(int depth) {
        ++m_Pos; // '{'
        JsonValue obj = JsonValue::MakeObject();
        SkipWs();
        if (m_Pos < m_Src.size() && m_Src[m_Pos] == '}') {
            ++m_Pos;
            return obj;
        }
        for (;;) {
            SkipWs();
            std::string key;
            if (!ParseString(key)) return std::nullopt;
            SkipWs();
            if (m_Pos >= m_Src.size() || m_Src[m_Pos] != ':') {
                Fail("Expected ':' after object key");
                return std::nullopt;
            }
            ++m_Pos;
            auto val = ParseValue(depth + 1);
            if (!val) return std::nullopt;
            obj.Set(key, std::move(*val));
            SkipWs();
            if (m_Pos >= m_Src.size()) {
                Fail("Unterminated object");
                return std::nullopt;
            }
            if (m_Src[m_Pos] == '}') {
                ++m_Pos;
                return obj;
            }
            if (m_Src[m_Pos] != ',') {
                Fail("Expected ',' or '}' in object");
                return std::nullopt;
            }
            ++m_Pos;
        }
    }
};

} // namespace

JsonValue JsonValue::FromVec2(const Vec2& v) {
    JsonValue arr = MakeArray();
    arr.PushBack(static_cast<double>(v.x));
    arr.PushBack(static_cast<double>(v.y));
    return arr;
}

JsonValue JsonValue::FromVec3(const Vec3& v) {
    JsonValue arr = MakeArray();
    arr.PushBack(static_cast<double>(v.x));
    arr.PushBack(static_cast<double>(v.y));
    arr.PushBack(static_cast<double>(v.z));
    return arr;
}

JsonValue JsonValue::FromVec4(const Vec4& v) {
    JsonValue arr = MakeArray();
    arr.PushBack(static_cast<double>(v.x));
    arr.PushBack(static_cast<double>(v.y));
    arr.PushBack(static_cast<double>(v.z));
    arr.PushBack(static_cast<double>(v.w));
    return arr;
}

bool JsonValue::AsBool(bool fallback) const noexcept {
    if (m_Type == Type::Bool) return m_Bool;
    if (m_Type == Type::Int) return m_Int != 0;
    return fallback;
}

int JsonValue::AsInt(int fallback) const noexcept {
    if (m_Type == Type::Int) return static_cast<int>(m_Int);
    if (m_Type == Type::Double) return static_cast<int>(m_Double);
    if (m_Type == Type::Bool) return m_Bool ? 1 : 0;
    return fallback;
}

int64_t JsonValue::AsInt64(int64_t fallback) const noexcept {
    if (m_Type == Type::Int) return m_Int;
    if (m_Type == Type::Double) return static_cast<int64_t>(m_Double);
    return fallback;
}

double JsonValue::AsDouble(double fallback) const noexcept {
    if (m_Type == Type::Double) return m_Double;
    if (m_Type == Type::Int) return static_cast<double>(m_Int);
    return fallback;
}

float JsonValue::AsFloat(float fallback) const noexcept {
    return static_cast<float>(AsDouble(static_cast<double>(fallback)));
}

const std::string& JsonValue::AsString() const noexcept {
    return (m_Type == Type::String) ? m_String : EmptyStringSingleton();
}

std::string JsonValue::AsStringOr(const std::string& fallback) const {
    return (m_Type == Type::String) ? m_String : fallback;
}

const JsonValue::ArrayType& JsonValue::AsArray() const noexcept {
    return (m_Type == Type::Array) ? m_Array : EmptyArraySingleton();
}

JsonValue::ArrayType& JsonValue::AsArrayMut() {
    if (m_Type != Type::Array) {
        m_Type = Type::Array;
        m_Array.clear();
        m_Object.clear();
        m_String.clear();
    }
    return m_Array;
}

const JsonValue::ObjectType& JsonValue::AsObject() const noexcept {
    return (m_Type == Type::Object) ? m_Object : EmptyObjectSingleton();
}

JsonValue::ObjectType& JsonValue::AsObjectMut() {
    if (m_Type != Type::Object) {
        m_Type = Type::Object;
        m_Object.clear();
        m_Array.clear();
        m_String.clear();
    }
    return m_Object;
}

bool JsonValue::Contains(const std::string& key) const noexcept {
    return m_Type == Type::Object && m_Object.find(key) != m_Object.end();
}

const JsonValue& JsonValue::Get(const std::string& key) const noexcept {
    if (m_Type != Type::Object) return NullSingleton();
    auto it = m_Object.find(key);
    return (it != m_Object.end()) ? it->second : NullSingleton();
}

JsonValue& JsonValue::operator[](const std::string& key) {
    if (m_Type != Type::Object) {
        m_Type = Type::Object;
        m_Object.clear();
        m_Array.clear();
        m_String.clear();
    }
    return m_Object[key];
}

const JsonValue& JsonValue::operator[](size_t index) const noexcept {
    if (m_Type != Type::Array || index >= m_Array.size()) return NullSingleton();
    return m_Array[index];
}

void JsonValue::Set(const std::string& key, JsonValue value) {
    (*this)[key] = std::move(value);
}

void JsonValue::PushBack(JsonValue value) {
    AsArrayMut().push_back(std::move(value));
}

std::string JsonValue::GetString(const std::string& key, const std::string& fallback) const {
    const auto& v = Get(key);
    return v.IsString() ? v.AsString() : fallback;
}

bool JsonValue::GetBool(const std::string& key, bool fallback) const noexcept {
    const auto& v = Get(key);
    return (v.IsBool() || v.IsInt()) ? v.AsBool(fallback) : fallback;
}

int JsonValue::GetInt(const std::string& key, int fallback) const noexcept {
    const auto& v = Get(key);
    return v.IsNumber() ? v.AsInt(fallback) : fallback;
}

int64_t JsonValue::GetInt64(const std::string& key, int64_t fallback) const noexcept {
    const auto& v = Get(key);
    return v.IsNumber() ? v.AsInt64(fallback) : fallback;
}

double JsonValue::GetDouble(const std::string& key, double fallback) const noexcept {
    const auto& v = Get(key);
    return v.IsNumber() ? v.AsDouble(fallback) : fallback;
}

float JsonValue::GetFloat(const std::string& key, float fallback) const noexcept {
    const auto& v = Get(key);
    return v.IsNumber() ? v.AsFloat(fallback) : fallback;
}

Vec2 JsonValue::GetVec2(const std::string& key, const Vec2& fallback) const noexcept {
    const auto& v = Get(key);
    if (v.IsArray() && v.AsArray().size() >= 2) {
        return { v[0].AsFloat(fallback.x), v[1].AsFloat(fallback.y) };
    }
    if (v.IsObject()) {
        return { v.GetFloat("x", fallback.x), v.GetFloat("y", fallback.y) };
    }
    return fallback;
}

Vec3 JsonValue::GetVec3(const std::string& key, const Vec3& fallback) const noexcept {
    const auto& v = Get(key);
    if (v.IsArray() && v.AsArray().size() >= 3) {
        return { v[0].AsFloat(fallback.x), v[1].AsFloat(fallback.y), v[2].AsFloat(fallback.z) };
    }
    if (v.IsObject()) {
        return { v.GetFloat("x", fallback.x), v.GetFloat("y", fallback.y), v.GetFloat("z", fallback.z) };
    }
    return fallback;
}

Vec4 JsonValue::GetVec4(const std::string& key, const Vec4& fallback) const noexcept {
    const auto& v = Get(key);
    if (v.IsArray() && v.AsArray().size() >= 4) {
        return { v[0].AsFloat(fallback.x), v[1].AsFloat(fallback.y), v[2].AsFloat(fallback.z), v[3].AsFloat(fallback.w) };
    }
    if (v.IsObject()) {
        return { v.GetFloat("x", fallback.x), v.GetFloat("y", fallback.y), v.GetFloat("z", fallback.z), v.GetFloat("w", fallback.w) };
    }
    return fallback;
}

std::string JsonValue::Dump(int indent) const {
    std::string out;
    out.reserve(256);
    DumpTo(out, indent, 0);
    return out;
}

void JsonValue::DumpTo(std::string& out, int indent, int depth) const {
    switch (m_Type) {
        case Type::Null:
            out += "null";
            break;
        case Type::Bool:
            out += (m_Bool ? "true" : "false");
            break;
        case Type::Int:
            out += std::to_string(m_Int);
            break;
        case Type::Double: {
            if (!std::isfinite(m_Double)) {
                out += "null";
            } else {
                std::ostringstream ss;
                ss << std::setprecision(10) << m_Double;
                out += ss.str();
            }
            break;
        }
        case Type::String:
            EscapeStringTo(m_String, out);
            break;
        case Type::Array: {
            if (m_Array.empty()) {
                out += "[]";
                break;
            }
            out.push_back('[');
            for (size_t i = 0; i < m_Array.size(); ++i) {
                if (i > 0) out.push_back(',');
                if (indent >= 0) {
                    out.push_back('\n');
                    out.append(static_cast<size_t>((depth + 1) * indent), ' ');
                }
                m_Array[i].DumpTo(out, indent, depth + 1);
            }
            if (indent >= 0) {
                out.push_back('\n');
                out.append(static_cast<size_t>(depth * indent), ' ');
            }
            out.push_back(']');
            break;
        }
        case Type::Object: {
            if (m_Object.empty()) {
                out += "{}";
                break;
            }
            out.push_back('{');
            bool first = true;
            for (const auto& kv : m_Object) {
                if (!first) out.push_back(',');
                first = false;
                if (indent >= 0) {
                    out.push_back('\n');
                    out.append(static_cast<size_t>((depth + 1) * indent), ' ');
                }
                EscapeStringTo(kv.first, out);
                out.push_back(':');
                if (indent >= 0) out.push_back(' ');
                kv.second.DumpTo(out, indent, depth + 1);
            }
            if (indent >= 0) {
                out.push_back('\n');
                out.append(static_cast<size_t>(depth * indent), ' ');
            }
            out.push_back('}');
            break;
        }
    }
}

std::optional<JsonValue> JsonValue::Parse(const std::string& text, std::string* outError) {
    Parser p(text);
    return p.ParseRoot(outError);
}

std::string Base64Encode(const uint8_t* data, size_t size) {
    static constexpr char kTable[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((size + 2) / 3) * 4);
    for (size_t i = 0; i < size; i += 3) {
        uint32_t octetA = data[i];
        uint32_t octetB = (i + 1 < size) ? data[i + 1] : 0;
        uint32_t octetC = (i + 2 < size) ? data[i + 2] : 0;
        uint32_t triple = (octetA << 16) | (octetB << 8) | octetC;
        out.push_back(kTable[(triple >> 18) & 0x3F]);
        out.push_back(kTable[(triple >> 12) & 0x3F]);
        out.push_back((i + 1 < size) ? kTable[(triple >> 6) & 0x3F] : '=');
        out.push_back((i + 2 < size) ? kTable[triple & 0x3F] : '=');
    }
    return out;
}

std::string Base64Encode(const std::vector<uint8_t>& bytes) {
    return Base64Encode(bytes.data(), bytes.size());
}

} // namespace Hela
