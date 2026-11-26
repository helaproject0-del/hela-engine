#pragma once

#include "RealityTypes.h"
#include "DepthEstimator.h"
#include <memory>
#include <thread>
#include <atomic>
#include <mutex>

namespace Hela::RealityForge {

class RealityForgePipeline {
public:
    RealityForgePipeline() = default;
    ~RealityForgePipeline();

    RealityForgePipeline(const RealityForgePipeline&) = delete;
    RealityForgePipeline& operator=(const RealityForgePipeline&) = delete;

    // Inspects system & assets/ai/ for DirectML ONNX runtime + Depth-Anything-V2 model
    static DepthBackendStatus QueryBackendStatus();

    // Runs full Video/Image-Folder -> 3D Surfel/Gaussian PLY + Jolt .hcol pipeline synchronously
    static RealityReconstructionResult RunCaptureSync(const RealityCaptureConfig& config,
                                                    RealityProgressTracker* tracker = nullptr,
                                                    const std::atomic<bool>* cancelFlag = nullptr);

    // Asynchronous editor capture control
    bool StartCaptureAsync(const RealityCaptureConfig& config);
    bool StartAIDepthPackSetupAsync();
    void Cancel();
    bool IsBusy() const noexcept { return m_Busy.load(); }

    RealityProgressSnapshot GetProgress() const { return m_Tracker.GetSnapshot(); }

    // Retrieves finished result once (!IsBusy() && Progress.IsCompleted)
    bool ConsumeResult(RealityReconstructionResult& outResult);

    // Generates a multi-view perspective-projected textured 3D room image sequence for testing/benchmarking
    static bool GenerateSyntheticRoomSequence(const std::string& outputDir,
                                            int frameCount = 12,
                                            int width = 320,
                                            int height = 240);

private:
    void JoinWorker();

    RealityProgressTracker m_Tracker;
    std::atomic<bool> m_Busy{false};
    std::atomic<bool> m_Cancel{false};
    std::thread m_Worker;

    mutable std::mutex m_ResultMutex;
    bool m_HasResult = false;
    RealityReconstructionResult m_LastResult;
};

} // namespace Hela::RealityForge
