#include "UUID.h"
#include <random>
#include <sstream>
#include <iomanip>

namespace Hela {

    static std::random_device s_RandomDevice;
    static std::mt19937_64 s_Engine(s_RandomDevice());
    static std::uniform_int_distribution<uint64_t> s_UniformDistribution;

    UUID::UUID()
        : m_UUID(s_UniformDistribution(s_Engine)) {
        if (m_UUID == 0) {
            m_UUID = s_UniformDistribution(s_Engine);
        }
    }

    UUID::UUID(uint64_t uuid)
        : m_UUID(uuid) {}

    std::string UUID::ToString() const {
        std::stringstream ss;
        ss << std::hex << std::setfill('0') << std::setw(16) << m_UUID;
        return ss.str();
    }

    UUID UUID::FromString(const std::string& str) {
        if (str.empty()) return UUID(0);
        try {
            uint64_t val = std::stoull(str, nullptr, 16);
            return UUID(val);
        } catch (...) {
            return UUID(0);
        }
    }

} // namespace Hela
