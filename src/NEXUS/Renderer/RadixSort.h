#pragma once

#include <cstdint>
#include <cstddef>
#include <cstring>
#include <cmath>
#include <vector>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <functional>
#include <algorithm>
#include <memory>

namespace Hela::NEXUS {

// Compact 8-byte key-index pair for high-performance depth sorting.
// Fits 8 items per 64-byte CPU cache line to maximize memory throughput.
struct RadixItem {
    uint32_t Key;   // Monotonic descending depth key
    uint32_t Index; // Source instance index in unsorted array
};

static_assert(sizeof(RadixItem) == 8, "RadixItem must be exactly 8 bytes");

// Converts an IEEE-754 32-bit float to a strictly monotonic unsigned 32-bit key.
// Preserves total ordering across the entire floating-point domain (-inf to +inf).
inline uint32_t FloatToMonotonicKey(float f) noexcept {
    uint32_t u;
    std::memcpy(&u, &f, sizeof(u));
    // If sign bit is 1 (negative), invert all bits; otherwise invert only the sign bit.
    uint32_t mask = (u & 0x80000000u) ? 0xFFFFFFFFu : 0x80000000u;
    return u ^ mask;
}

// Converts a positive camera depth (distance in meters) to a monotonic descending key.
// Furthest Gaussian (greatest depth) maps to the smallest integer key (sorted first, index 0).
// Nearest Gaussian (smallest depth) maps to the largest integer key (sorted last, index N-1).
// This guarantees strict back-to-front rendering order for alpha blending.
inline uint32_t DepthToBackToFrontKey(float depth) noexcept {
    return 0xFFFFFFFFu - FloatToMonotonicKey(depth);
}

// Validates that depth is a finite, strictly positive floating-point number.
inline bool IsValidDepth(float depth) noexcept {
    return std::isfinite(depth) && depth > 0.0f;
}

// Manages preallocated scratch buffers for radix sorting passes to eliminate frame-time allocations.
class RadixSortScratch {
public:
    void EnsureCapacity(size_t capacity) {
        if (capacity > m_Capacity) {
            // Expand geometrically to amortize future reallocations
            size_t newCap = std::max(capacity * 3 / 2, size_t(65536));
            m_Buffer.resize(newCap);
            m_Capacity = newCap;
        }
    }

    [[nodiscard]] RadixItem* Data() noexcept { return m_Buffer.data(); }
    [[nodiscard]] const RadixItem* Data() const noexcept { return m_Buffer.data(); }
    [[nodiscard]] size_t Capacity() const noexcept { return m_Capacity; }

    void Clear() noexcept {
        m_Buffer.clear();
        m_Capacity = 0;
    }

private:
    std::vector<RadixItem> m_Buffer;
    size_t m_Capacity = 0;
};

// Minimal, persistent worker thread pool for synchronous data-parallel CPU tasks.
// Threads are spawned once at initialization and kept alive across frames to eliminate
// per-frame thread creation overhead. Never calls OpenGL functions.
class NexusThreadPool {
public:
    explicit NexusThreadPool(size_t threadCount = 0) {
        if (threadCount == 0) {
            unsigned int hw = std::thread::hardware_concurrency();
            threadCount = (hw > 0) ? hw : 4;
        }
        m_ThreadCount = threadCount;
        m_Workers.reserve(m_ThreadCount);
        for (size_t i = 0; i < m_ThreadCount; ++i) {
            m_Workers.emplace_back([this, i]() {
                WorkerLoop(i);
            });
        }
    }

    ~NexusThreadPool() {
        Shutdown();
    }

    NexusThreadPool(const NexusThreadPool&) = delete;
    NexusThreadPool& operator=(const NexusThreadPool&) = delete;

    void Shutdown() {
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            if (m_Stopping) return;
            m_Stopping = true;
        }
        m_CvWork.notify_all();
        for (auto& w : m_Workers) {
            if (w.joinable()) {
                w.join();
            }
        }
        m_Workers.clear();
    }

    [[nodiscard]] size_t GetThreadCount() const noexcept { return m_ThreadCount; }

    // Resizes the pool if needed (e.g. for comparative benchmarking of 2, 4, 6, 12 workers)
    void SetThreadCount(size_t newCount) {
        if (newCount == 0) {
            unsigned int hw = std::thread::hardware_concurrency();
            newCount = (hw > 0) ? hw : 4;
        }
        if (newCount == m_ThreadCount) return;
        Shutdown();
        m_Stopping = false;
        m_ThreadCount = newCount;
        m_Workers.reserve(m_ThreadCount);
        for (size_t i = 0; i < m_ThreadCount; ++i) {
            m_Workers.emplace_back([this, i]() {
                WorkerLoop(i);
            });
        }
    }

    // Executes a task function fn(threadIdx, activeCount) across activeWorkers.
    // Blocks the calling thread until all workers have completed their assigned slice.
    template <typename F>
    void Run(size_t activeWorkers, F&& fn) {
        if (activeWorkers <= 1 || m_ThreadCount <= 1) {
            fn(0, 1);
            return;
        }

        using FnType = std::remove_reference_t<F>;
        TaskThunk thunk = +[](void* ctx, size_t threadIdx, size_t threadCount) {
            (*static_cast<FnType*>(ctx))(threadIdx, threadCount);
        };

        size_t count = std::min(activeWorkers, m_ThreadCount);
        std::unique_lock<std::mutex> lock(m_Mutex);
        m_TaskFn = thunk;
        m_TaskCtx = const_cast<void*>(static_cast<const void*>(&fn));
        m_ActiveWorkers = count;
        m_RemainingWorkers = count;
        m_TaskGeneration++;
        m_CvWork.notify_all();

        m_CvDone.wait(lock, [this]() {
            return m_RemainingWorkers == 0;
        });
        m_TaskFn = nullptr;
        m_TaskCtx = nullptr;
    }

private:
    using TaskThunk = void(*)(void*, size_t, size_t);

    void WorkerLoop(size_t threadIdx) {
        uint64_t lastGeneration = 0;
        while (true) {
            TaskThunk taskFn = nullptr;
            void* taskCtx = nullptr;
            size_t activeCount = 0;
            {
                std::unique_lock<std::mutex> lock(m_Mutex);
                m_CvWork.wait(lock, [this, &lastGeneration, threadIdx]() {
                    return m_Stopping || (m_TaskGeneration > lastGeneration && threadIdx < m_ActiveWorkers);
                });

                if (m_Stopping) return;

                lastGeneration = m_TaskGeneration;
                taskFn = m_TaskFn;
                taskCtx = m_TaskCtx;
                activeCount = m_ActiveWorkers;
            }

            if (taskFn) {
                try {
                    taskFn(taskCtx, threadIdx, activeCount);
                } catch (...) {
                    // Gracefully absorb worker exceptions to protect render loop
                }
            }

            {
                std::unique_lock<std::mutex> lock(m_Mutex);
                m_RemainingWorkers--;
                if (m_RemainingWorkers == 0) {
                    m_CvDone.notify_one();
                }
            }
        }
    }

private:
    std::vector<std::thread> m_Workers;
    size_t m_ThreadCount = 0;
    std::mutex m_Mutex;
    std::condition_variable m_CvWork;
    std::condition_variable m_CvDone;
    TaskThunk m_TaskFn = nullptr;
    void* m_TaskCtx = nullptr;
    size_t m_ActiveWorkers = 0;
    size_t m_RemainingWorkers = 0;
    uint64_t m_TaskGeneration = 0;
    bool m_Stopping = false;
};

// Single-threaded 4-pass 8-bit LSD Radix Sort.
// Strictly stable: preserves relative ordering of equal keys.
// Output is guaranteed to be in `inOut` after 4 passes (inOut -> temp -> inOut -> temp -> inOut).
inline void RadixSortLSD(RadixItem* inOut, RadixItem* temp, size_t count) {
    if (count <= 1) return;

    RadixItem* src = inOut;
    RadixItem* dst = temp;

    for (uint32_t pass = 0; pass < 4; ++pass) {
        const uint32_t shift = pass * 8;
        uint32_t countBucket[256] = { 0 };

        // 1. Histogram
        for (size_t i = 0; i < count; ++i) {
            uint32_t b = (src[i].Key >> shift) & 0xFFu;
            countBucket[b]++;
        }

        // 2. Exclusive prefix sums
        uint32_t offset[256];
        offset[0] = 0;
        for (uint32_t b = 1; b < 256; ++b) {
            offset[b] = offset[b - 1] + countBucket[b - 1];
        }

        // 3. Stable scatter in forward order
        for (size_t i = 0; i < count; ++i) {
            uint32_t b = (src[i].Key >> shift) & 0xFFu;
            dst[offset[b]++] = src[i];
        }

        // Ping-pong buffer pointers
        std::swap(src, dst);
    }
}

// Parallel multi-threaded 4-pass 8-bit LSD Radix Sort.
// Strictly stable: partition-based private histograms and global prefix offsets guarantee
// that input order is deterministically preserved for all equal keys across all threads.
// Each worker writes exclusively to non-overlapping destination memory ranges (zero contention).
inline void ParallelRadixSortLSD(RadixItem* inOut, RadixItem* temp, size_t count,
                                 NexusThreadPool& pool, size_t requestedThreads = 0) {
    if (count <= 1) return;
    if (count < 1024 || pool.GetThreadCount() <= 1) {
        RadixSortLSD(inOut, temp, count);
        return;
    }

    size_t threads = (requestedThreads > 0) ? std::min(requestedThreads, pool.GetThreadCount()) : pool.GetThreadCount();
    threads = std::min(threads, count / 256); // Ensure at least 256 items per thread
    if (threads <= 1) {
        RadixSortLSD(inOut, temp, count);
        return;
    }

    // Align per-thread histogram state to 64 bytes to eliminate false sharing
    struct alignas(64) ThreadHistogram {
        uint32_t Buckets[256];
        uint32_t Offsets[256];
    };

    thread_local static std::vector<ThreadHistogram> t_ThreadHistograms;
    if (t_ThreadHistograms.size() < threads) {
        t_ThreadHistograms.resize(threads);
    }
    ThreadHistogram* threadHistograms = t_ThreadHistograms.data();

    RadixItem* src = inOut;
    RadixItem* dst = temp;

    for (uint32_t pass = 0; pass < 4; ++pass) {
        const uint32_t shift = pass * 8;

        // Phase 1: Parallel local histogram construction
        pool.Run(threads, [&](size_t threadIdx, size_t threadCount) {
            std::memset(threadHistograms[threadIdx].Buckets, 0, sizeof(threadHistograms[threadIdx].Buckets));
            size_t start = (threadIdx * count) / threadCount;
            size_t end   = ((threadIdx + 1) * count) / threadCount;

            for (size_t i = start; i < end; ++i) {
                uint32_t b = (src[i].Key >> shift) & 0xFFu;
                threadHistograms[threadIdx].Buckets[b]++;
            }
        });

        // Phase 2: Compute global exclusive prefix offsets across all thread buckets.
        // Thread 0's bucket b items come first, then Thread 1's, etc.
        // This guarantees strict global stability matching single-threaded LSD radix sort.
        uint32_t runningSum = 0;
        for (uint32_t b = 0; b < 256; ++b) {
            for (size_t t = 0; t < threads; ++t) {
                threadHistograms[t].Offsets[b] = runningSum;
                runningSum += threadHistograms[t].Buckets[b];
            }
        }

        // Phase 3: Parallel non-overlapping scatter into dst buffer
        pool.Run(threads, [&](size_t threadIdx, size_t threadCount) {
            size_t start = (threadIdx * count) / threadCount;
            size_t end   = ((threadIdx + 1) * count) / threadCount;

            uint32_t localOffsets[256];
            std::memcpy(localOffsets, threadHistograms[threadIdx].Offsets, sizeof(localOffsets));

            for (size_t i = start; i < end; ++i) {
                uint32_t b = (src[i].Key >> shift) & 0xFFu;
                dst[localOffsets[b]++] = src[i];
            }
        });

        // Ping-pong buffer pointers
        std::swap(src, dst);
    }
}

} // namespace Hela::NEXUS
