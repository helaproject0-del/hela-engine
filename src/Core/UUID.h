#pragma once

#include <cstdint>
#include <string>
#include <functional>

namespace Hela {

class UUID {
public:
    UUID();
    UUID(uint64_t uuid);
    UUID(const UUID&) = default;

    operator uint64_t() const noexcept { return m_UUID; }
    [[nodiscard]] uint64_t Get() const noexcept { return m_UUID; }
    [[nodiscard]] bool IsValid() const noexcept { return m_UUID != 0; }
    [[nodiscard]] std::string ToString() const;
    static UUID FromString(const std::string& str);

    bool operator==(const UUID& other) const noexcept { return m_UUID == other.m_UUID; }
    bool operator!=(const UUID& other) const noexcept { return m_UUID != other.m_UUID; }
    bool operator<(const UUID& other) const noexcept { return m_UUID < other.m_UUID; }

private:
    uint64_t m_UUID = 0;
};

} // namespace Hela

namespace std {
    template<>
    struct hash<Hela::UUID> {
        size_t operator()(const Hela::UUID& uuid) const noexcept {
            return std::hash<uint64_t>()(static_cast<uint64_t>(uuid));
        }
    };
}
