#pragma once

#include "RealityTypes.h"
#include "VisualOdometry.h"
#include <vector>
#include <string>
#include <memory>
#include <atomic>
#include <functional>

namespace Hela::RealityForge {

struct DepthBackendStatus {
    bool OnnxDllFound = false;
    bool DirectMLEnabled = false;
    bool ModelFileFound = false;
    std::string OnnxDllPath;
    std::string ModelPath;
    std::string Description = "Pure C++ Multi-View Plane-Sweep Stereo";
};

class DepthEstimator {
public:
    DepthEstimator();
    ~DepthEstimator();

    DepthEstimator(const DepthEstimator&) = delete;
    DepthEstimator& operator=(const DepthEstimator&) = delete;

    // Inspects disk for ONNX Runtime DirectML + Depth-Anything-V2 model
    static DepthBackendStatus ProbeHardwareAndModels();

    // Initializes DirectML / CPU ONNX session if configured & available
    bool Initialize(bool useAIDepthIfAvailable);
    void Shutdown();

    [[nodiscard]] const DepthBackendStatus& GetStatus() const noexcept { return m_Status; }

    // Estimates aligned metric depth maps, confidence masks, and camera-space normals for all keyframes
    bool EstimateKeyframesDepth(std::vector<RealityKeyframe>& keyframes,
                                const VisualOdometryOutput& vo,
                                const std::atomic<bool>* cancelFlag = nullptr,
                                const std::function<void(float fraction, const RealityKeyframe& latest)>& onProgress = nullptr);

private:
    struct Impl;
    std::unique_ptr<Impl> m_Impl;
    DepthBackendStatus m_Status;

    bool InferOnnxInverseDepth(const RealityImage& rgb, std::vector<float>& outInvDepth, int& outW, int& outH);

    // Joint Bilateral RGB-guided upsampling (transfers sharp RGB edges onto depth map)
    static void JointBilateralUpsample(const std::vector<float>& lowDepth, int lw, int lh,
                                       const RealityImage& highRGB,
                                       std::vector<float>& outHighDepth);

    // Pure C++ Epipolar Plane-Sweep Stereo depth fallback (zero AI dependencies)
    static void ComputePlaneSweepStereoDepth(const std::vector<RealityKeyframe>& keyframes,
                                             size_t targetIdx,
                                             std::vector<float>& outDepth,
                                             std::vector<float>& outConf);

    // Calibrate relative inverse depth to global metric Z using triangulated SfM landmarks
    static void CalibrateMetricDepthWithLandmarks(const std::vector<float>& rawInvDepth,
                                                  int w, int h,
                                                  const CameraPose& pose,
                                                  const std::vector<FrameLandmarkObservation>& obs,
                                                  const std::vector<SparseLandmark>& landmarks,
                                                  std::vector<float>& outMetricDepth,
                                                  float fallbackMedianDepth = 2.8f);

    // Suppresses depth-silhouette flying pixels and computes smooth camera-space surface normals
    static void FilterEdgesAndComputeNormals(RealityKeyframe& kf);
};

} // namespace Hela::RealityForge
