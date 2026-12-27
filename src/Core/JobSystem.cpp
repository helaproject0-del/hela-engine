#include "JobSystem.h"
#include <algorithm>

namespace Hela {

namespace {
thread_local bool t_IsJobWorker = false;

struct ScopedJobExecutionGuard {
    bool Prev = false;
    ScopedJobExecutionGuard() noexcept : Prev(t_IsJobWorker) { t_IsJobWorker = true; }
    ~ScopedJobExecutionGuard() noexcept { t_IsJobWorker = Prev; }
};
} // namespace

JobSystem& JobSystem::Get() {
    static JobSystem instance;
    return instance;
}

JobSystem::~JobSystem() {
    Shutdown();
}

bool JobSystem::IsOnWorkerThread() noexcept {
    return t_IsJobWorker;
}

void JobSystem::Initialize(uint32_t workerCount) {
    std::lock_guard<std::mutex> dispLock(m_DispatchMutex);
    if (m_Initialized.load(std::memory_order_acquire)) {
        return;
    }

    if (workerCount == 0) {
        const unsigned int hw = std::thread::hardware_concurrency();
        if (hw > 1u) {
            workerCount = std::clamp<uint32_t>(hw - 1u, 1u, 15u);
        } else {
            workerCount = 1u;
        }
    } else {
        workerCount = std::clamp<uint32_t>(workerCount, 1u, 15u);
    }

    m_Stopping.store(false, std::memory_order_release);
    m_Epoch.store(0, std::memory_order_release);
    m_Workers.reserve(workerCount);
    for (uint32_t i = 0; i < workerCount; ++i) {
        m_Workers.emplace_back(&JobSystem::WorkerLoop, this, i);
    }
    m_WorkerCount.store(static_cast<uint32_t>(m_Workers.size()), std::memory_order_release);
    m_Initialized.store(true, std::memory_order_release);
}

void JobSystem::Shutdown() {
    std::lock_guard<std::mutex> dispLock(m_DispatchMutex);
    if (!m_Initialized.load(std::memory_order_acquire)) {
        return;
    }
    m_WorkerCount.store(0u, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lk(m_WakeMutex);
        m_Stopping.store(true, std::memory_order_release);
    }
    m_WakeCV.notify_all();
    for (auto& t : m_Workers) {
        if (t.joinable()) {
            t.join();
        }
    }
    m_Workers.clear();
    m_ActiveFn = nullptr;
    m_ActiveCtx = nullptr;
    m_ActiveItemCount = 0;
    m_ActiveException = nullptr;
    m_Initialized.store(false, std::memory_order_release);
}

void JobSystem::ExecuteActiveWork() {
    const size_t total = m_ActiveItemCount;
    const size_t grain = m_ActiveGrainSize;
    ChunkInvokeFn fn = m_ActiveFn;
    void* ctx = m_ActiveCtx;
    if (!fn || total == 0) return;

    try {
        while (true) {
            const size_t begin = m_NextIndex.fetch_add(grain, std::memory_order_relaxed);
            if (begin >= total) break;
            const size_t end = std::min(begin + grain, total);
            fn(ctx, begin, end);
        }
    } catch (...) {
        // Stop remaining workers from picking up new chunks and preserve the first thrown exception
        m_NextIndex.store(total, std::memory_order_relaxed);
        std::lock_guard<std::mutex> exLock(m_ExceptionMutex);
        if (!m_ActiveException) {
            m_ActiveException = std::current_exception();
        }
    }
}

void JobSystem::DispatchParallelFor(size_t itemCount, size_t grainSize, ChunkInvokeFn invoke, void* ctx) {
    std::lock_guard<std::mutex> dispLock(m_DispatchMutex);
    if (m_Workers.empty() || !m_Initialized.load(std::memory_order_acquire)) {
        invoke(ctx, 0, itemCount);
        return;
    }

    {
        std::lock_guard<std::mutex> lk(m_WakeMutex);
        m_ActiveFn = invoke;
        m_ActiveCtx = ctx;
        m_ActiveItemCount = itemCount;
        m_ActiveGrainSize = grainSize;
        m_ActiveException = nullptr;
        m_NextIndex.store(0, std::memory_order_relaxed);
        m_ActiveWorkersRemaining.store(static_cast<uint32_t>(m_Workers.size()), std::memory_order_relaxed);
        m_Epoch.fetch_add(1, std::memory_order_release);
    }
    m_WakeCV.notify_all();
    m_DispatchedBatches.fetch_add(1, std::memory_order_relaxed);

    // Calling thread actively helps drain chunks; mark as in-job so nested ParallelFor/Sort never deadlocks m_DispatchMutex.
    {
        ScopedJobExecutionGuard guard;
        ExecuteActiveWork();
    }

    // Always wait for all workers to finish before unwinding or clearing stack-bound ctx!
    for (int spin = 0; spin < 64; ++spin) {
        if (m_ActiveWorkersRemaining.load(std::memory_order_acquire) == 0u) {
            break;
        }
        std::this_thread::yield();
    }
    if (m_ActiveWorkersRemaining.load(std::memory_order_acquire) != 0u) {
        std::unique_lock<std::mutex> lk(m_WakeMutex);
        m_DoneCV.wait(lk, [&]() {
            return m_ActiveWorkersRemaining.load(std::memory_order_acquire) == 0u;
        });
    }

    std::exception_ptr rethrowEx = m_ActiveException;
    m_ActiveException = nullptr;
    m_ActiveFn = nullptr;
    m_ActiveCtx = nullptr;
    m_ActiveItemCount = 0;

    if (rethrowEx) {
        std::rethrow_exception(rethrowEx);
    }
}

void JobSystem::WorkerLoop(uint32_t /*workerIndex*/) {
    t_IsJobWorker = true;
    uint64_t seenEpoch = 0;

    while (true) {
        {
            std::unique_lock<std::mutex> lk(m_WakeMutex);
            m_WakeCV.wait(lk, [&]() {
                return m_Stopping.load(std::memory_order_acquire) ||
                       m_Epoch.load(std::memory_order_acquire) != seenEpoch;
            });
            if (m_Stopping.load(std::memory_order_acquire)) {
                break;
            }
            seenEpoch = m_Epoch.load(std::memory_order_acquire);
        }

        ExecuteActiveWork();

        if (m_ActiveWorkersRemaining.fetch_sub(1, std::memory_order_acq_rel) == 1u) {
            std::lock_guard<std::mutex> lk(m_WakeMutex);
            m_DoneCV.notify_one();
        }
    }

    t_IsJobWorker = false;
}

} // namespace Hela
