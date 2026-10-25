#pragma once

#include <cstdint>
#include <cstddef>
#include <iostream>
#include <vector>

namespace Hela {

/**
 * @brief High-Performance Cache-Aligned Linear Memory Arena.
 * 
 * Inspired by Naughty Dog's memory architecture:
 * - Zero dynamic heap allocations during runtime frames.
 * - Zero memory fragmentation.
 * - 64-byte cache-line alignment for SIMD / AVX hardware acceleration.
 * - Instant O(1) deallocation by resetting the allocation offset.
 */
class LinearArena {
private:
    uint8_t* m_Buffer = nullptr;
    size_t m_Capacity = 0;
    size_t m_Offset = 0;
    size_t m_PeakUsage = 0;
    size_t m_AllocationCount = 0;

public:
    explicit LinearArena(size_t capacityBytes = 16 * 1024 * 1024); // Default 16MB
    ~LinearArena();

    // Non-copyable for safety
    LinearArena(const LinearArena&) = delete;
    LinearArena& operator=(const LinearArena&) = delete;

    /**
     * @brief Allocates a block of memory with strict alignment.
     * @param size Size in bytes.
     * @param alignment Byte alignment (default 64 bytes for CPU cache lines).
     * @return Pointer to aligned allocated memory, or nullptr if out of capacity.
     */
    void* Allocate(size_t size, size_t alignment = 64);

    /**
     * @brief Allocates typed memory for an object or array.
     */
    template <typename T>
    T* AllocateTyped(size_t count = 1, size_t alignment = alignof(T)) {
        return static_cast<T*>(Allocate(sizeof(T) * count, alignment));
    }

    /**
     * @brief Resets the arena pointer back to zero (Instant O(1) frame deallocation).
     */
    void Reset();

    [[nodiscard]] size_t GetUsedMemory() const noexcept { return m_Offset; }
    [[nodiscard]] size_t GetCapacity() const noexcept { return m_Capacity; }
    [[nodiscard]] size_t GetPeakUsage() const noexcept { return m_PeakUsage; }
    [[nodiscard]] size_t GetAllocationCount() const noexcept { return m_AllocationCount; }
    [[nodiscard]] float GetUsagePercentage() const noexcept {
        return (m_Capacity > 0) ? (static_cast<float>(m_Offset) / static_cast<float>(m_Capacity)) * 100.0f : 0.0f;
    }
};

} // namespace Hela
