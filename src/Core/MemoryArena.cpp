#include "MemoryArena.h"
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace Hela {

LinearArena::LinearArena(size_t capacityBytes)
    : m_Capacity(capacityBytes), m_Offset(0), m_PeakUsage(0), m_AllocationCount(0) {
    if (m_Capacity > 0) {
        // Allocate raw block
        m_Buffer = static_cast<uint8_t*>(std::malloc(m_Capacity));
        if (!m_Buffer) {
            std::cerr << "[HELA ERROR] Failed to allocate " << m_Capacity << " bytes for LinearArena!" << std::endl;
        } else {
            std::memset(m_Buffer, 0, m_Capacity);
        }
    }
}

LinearArena::~LinearArena() {
    if (m_Buffer) {
        std::free(m_Buffer);
        m_Buffer = nullptr;
    }
    m_Capacity = 0;
    m_Offset = 0;
}

void* LinearArena::Allocate(size_t size, size_t alignment) {
    if (!m_Buffer || size == 0) return nullptr;
    // Alignment must be a non-zero power of two.
    if (alignment == 0 || (alignment & (alignment - 1)) != 0) {
        std::cerr << "[HELA ERROR] LinearArena: invalid alignment " << alignment << std::endl;
        return nullptr;
    }

    uintptr_t currentAddress = reinterpret_cast<uintptr_t>(m_Buffer + m_Offset);
    size_t misalignment = currentAddress & (alignment - 1);
    size_t padding = misalignment ? (alignment - misalignment) : 0;

    // Overflow-safe capacity check.
    size_t available = m_Capacity - m_Offset;
    if (padding > available || size > available - padding) {
        std::cerr << "[HELA FATAL] LinearArena Out-of-Memory! Requested: " << size
                  << " bytes (+" << padding << " padding), Available: " << available << " bytes." << std::endl;
        return nullptr;
    }

    uint8_t* alignedAddress = m_Buffer + m_Offset + padding;
    m_Offset += padding + size;
    m_AllocationCount++;

    if (m_Offset > m_PeakUsage) {
        m_PeakUsage = m_Offset;
    }

    return alignedAddress;
}
void LinearArena::Reset() {
    m_Offset = 0;
    m_AllocationCount = 0;
}

} // namespace Hela
