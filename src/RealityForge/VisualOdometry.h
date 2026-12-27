#pragma once

#include "RealityTypes.h"
#include <vector>
#include <atomic>
#include <functional>

namespace Hela::RealityForge {

struct SparseLandmark {
    Vec3 WorldPosition = {0.0f, 0.0f, 0.0f};
    int FirstFrame = 0;
    int LastFrame = 0;
    Vec2 LastPixel = {0.0f, 0.0f};
    int ObservationCount = 0;
    bool Valid = true;
};

struct FrameLandmarkObservation {
    int LandmarkIndex = -1;
    Vec2 Pixel = {0.0f, 0.0f};
};

struct VisualOdometryOutput {
    std::vector<SparseLandmark> Landmarks;
    // Per-keyframe visible triangulated landmarks (used later to calibrate monocular AI depth scale!)
    std::vector<std::vector<FrameLandmarkObservation>> FrameObservations;
    int ValidPoseCount = 0;
    float AverageReprojectionErrorPx = 0.0f;
};

class VisualOdometry {
public:
    // Estimates consistent 6-DOF camera poses and sparse 3D landmarks across extracted keyframes.
    static bool EstimateTrajectory(std::vector<RealityKeyframe>& keyframes,
                                   VisualOdometryOutput& outVO,
                                   const std::atomic<bool>* cancelFlag = nullptr,
                                   const std::function<void(float fraction, int landmarks)>& onProgress = nullptr);

    // Reusable 3-level Pyramidal Lucas-Kanade sparse optical flow tracker (Forward-Backward filtered)
    static void TrackSparseOpticalFlow(const std::vector<float>& grayA, const std::vector<float>& grayB,
                                       int w, int h,
                                       const std::vector<Vec2>& ptsA,
                                       std::vector<Vec2>& outPtsB,
                                       std::vector<uint8_t>& outValid,
                                       float maxFBErrorPx = 1.8f);

    // Dense grid optical flow magnitude between two grayscale frames (also used by stereo depth)
    static bool ComputeOpticalFlowGrid(const std::vector<float>& grayA, const std::vector<float>& grayB,
                                       int w, int h,
                                       std::vector<Vec2>& outFlow,
                                       std::vector<float>& outConfidence);
};

} // namespace Hela::RealityForge
