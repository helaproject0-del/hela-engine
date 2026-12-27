#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace Hela {

// Persistent, zero-per-frame-allocation worker pool for parallel culling,
// bounding-sphere/LOD evaluation, meshlet transforms, and draw sorting.
class JobSystem {
public:
    static JobSystem& Get();

    // Initializes worker threads (0 = hardware_concurrency - 1, clamped [1..15]).
    // Calling Initialize() multiple times is safe and idempotent.
    void Initialize(uint32_t workerCount = 0);
    void Shutdown();

    [[nodiscard]] bool IsInitialized() const noexcept { return m_Initialized.load(std::memory_order_acquire); }
    [[nodiscard]] uint32_t GetWorkerCount() const noexcept { return m_WorkerCount.load(std::memory_order_acquire); }
    [[nodiscard]] uint32_t GetTotalThreadCount() const noexcept { return m_WorkerCount.load(std::memory_order_acquire) + 1u; }
    [[nodiscard]] uint64_t GetDispatchedBatchCount() const noexcept { return m_DispatchedBatches.load(std::memory_order_relaxed); }

    // Dispatches [0, itemCount) in chunks of grainSize across worker threads + calling thread.
    // Inline fast-path when itemCount <= grainSize, pool inactive, or called recursively from a worker.
    template <typename Func>
    void ParallelFor(size_t itemCount, size_t grainSize, const Func& fn) {
        if (itemCount == 0) return;
        const size_t safeGrain = (grainSize > 0) ? grainSize : 1;
        if (!m_Initialized.load(std::memory_order_acquire)) {
            Initialize(0);
        }
        if (itemCount <= safeGrain || m_WorkerCount.load(std::memory_order_acquire) == 0u || IsOnWorkerThread()) {
            fn(0, itemCount);
            return;
        }

        // Wrapper passes raw type-erased context pointer (zero heap allocation!)
        struct Context {
            const Func* Fn;
        } ctx{ &fn };

        auto invoke = [](void* rawCtx, size_t begin, size_t end) {
            (*static_cast<const Context*>(rawCtx)->Fn)(begin, end);
        };
        DispatchParallelFor(itemCount, safeGrain, invoke, &ctx);
    }

    // Multi-threaded merge sort over random-access range [first, last).
    // Falls back to std::sort for small ranges to avoid sync overhead.
    template <typename RandomIt, typename Compare>
    void ParallelSort(RandomIt first, RandomIt last, const Compare& comp, size_t minParallelSize = 512) {
        const ptrdiff_t diff = last - first;
        if (diff <= 1) return;
        const size_t count = static_cast<size_t>(diff);
        if (!m_Initialized.load(std::memory_order_acquire)) {
            Initialize(0);
        }
        const size_t threads = static_cast<size_t>(GetTotalThreadCount());
        if (count < minParallelSize || threads <= 1 || IsOnWorkerThread()) {
            std::sort(first, last, comp);
            return;
        }

        // Stack-allocated partition bounds (workers clamped <= 15, so numSlices <= 16 -> zero heap churn!)
        static constexpr size_t kMaxSlices = 16;
        const size_t numSlices = std::min<size_t>(
            std::min<size_t>(threads, kMaxSlices),
            std::max<size_t>(2, count / 256));
        std::array<size_t, kMaxSlices + 1> bounds{};
        for (size_t s = 0; s <= numSlices; ++s) {
            bounds[s] = (count * s) / numSlices;
        }

        // 1. Sort each partition in parallel
        ParallelFor(numSlices, 1, [&](size_t sBegin, size_t sEnd) {
            for (size_t s = sBegin; s < sEnd; ++s) {
                std::sort(first + static_cast<ptrdiff_t>(bounds[s]),
                          first + static_cast<ptrdiff_t>(bounds[s + 1]), comp);
            }
        });

        // 2. Parallel bottom-up pairwise merge
        size_t activeRuns = numSlices;
        while (activeRuns > 1) {
            const size_t pairs = activeRuns / 2;
            if (pairs >= 2) {
                ParallelFor(pairs, 1, [&](size_t pBegin, size_t pEnd) {
                    for (size_t p = pBegin; p < pEnd; ++p) {
                        const size_t lo = bounds[p * 2];
                        const size_t mid = bounds[p * 2 + 1];
                        const size_t hi = bounds[p * 2 + 2];
                        std::inplace_merge(first + static_cast<ptrdiff_t>(lo),
                                           first + static_cast<ptrdiff_t>(mid),
                                           first + static_cast<ptrdiff_t>(hi), comp);
                    }
                });
            } else {
                const size_t lo = bounds[0];
                const size_t mid = bounds[1];
                const size_t hi = bounds[2];
                std::inplace_merge(first + static_cast<ptrdiff_t>(lo),
                                   first + static_cast<ptrdiff_t>(mid),
                                   first + static_cast<ptrdiff_t>(hi), comp);
            }

            // Compact partition boundaries in-place on stack for next merge level
            std::array<size_t, kMaxSlices + 1> nextBounds{};
            size_t nextCount = 0;
            for (size_t p = 0; p < pairs; ++p) {
                nextBounds[nextCount++] = bounds[p * 2];
            }
            if (activeRuns & 1u) {
                nextBounds[nextCount++] = bounds[activeRuns - 1];
            }
            nextBounds[nextCount++] = bounds[activeRuns];
            bounds = nextBounds;
            activeRuns = nextCount - 1;
        }
    }

private:
    JobSystem() = default;
    ~JobSystem();
    JobSystem(const JobSystem&) = delete;
    JobSystem& operator=(const JobSystem&) = delete;

    using ChunkInvokeFn = void (*)(void* ctx, size_t begin, size_t end);

    void DispatchParallelFor(size_t itemCount, size_t grainSize, ChunkInvokeFn invoke, void* ctx);
    void ExecuteActiveWork();
    void WorkerLoop(uint32_t workerIndex);
    static bool IsOnWorkerThread() noexcept;

    std::vector<std::thread> m_Workers;
    std::mutex m_DispatchMutex;
    std::mutex m_WakeMutex;
    std::mutex m_ExceptionMutex;
    std::condition_variable m_WakeCV;
    std::condition_variable m_DoneCV;

    std::atomic<bool> m_Initialized{ false };
    std::atomic<bool> m_Stopping{ false };
    std::atomic<uint32_t> m_WorkerCount{ 0 };
    std::atomic<uint64_t> m_Epoch{ 0 };
    std::atomic<uint64_t> m_DispatchedBatches{ 0 };

    // Active batch state (protected by m_DispatchMutex across callers, lock-free during execution)
    ChunkInvokeFn m_ActiveFn = nullptr;
    void* m_ActiveCtx = nullptr;
    size_t m_ActiveItemCount = 0;
    size_t m_ActiveGrainSize = 1;
    std::exception_ptr m_ActiveException;
    std::atomic<size_t> m_NextIndex{ 0 };
    std::atomic<uint32_t> m_ActiveWorkersRemaining{ 0 };
};

} // namespace Hela
