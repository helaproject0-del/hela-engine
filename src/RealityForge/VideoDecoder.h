#pragma once

#include "RealityTypes.h"
#include <vector>
#include <string>
#include <atomic>
#include <functional>

namespace Hela::RealityForge {

class VideoDecoder {
public:
    // Decodes sharp keyframes from either a video file (.mp4/.mov/.avi/.wmv)
    // or a directory of ordered images (.png/.jpg/.jpeg/.bmp).
    static bool ExtractKeyframes(const RealityCaptureConfig& config,
                                 std::vector<RealityKeyframe>& outKeyframes,
                                 std::string& outError,
                                 const std::atomic<bool>* cancelFlag = nullptr,
                                 const std::function<void(float fraction, int count, const RealityKeyframe& latest)>& onFrame = nullptr);

    // Image utilities shared across the RealityForge pipeline
    static RealityImage ResizeRGB(const RealityImage& src, int targetW, int targetH);
    static void ComputeGrayscaleFloat(const RealityImage& rgb, std::vector<float>& outGray);
    static float ComputeLaplacianSharpness(const std::vector<float>& gray, int w, int h);
    static std::vector<uint8_t> ColorizeDepthMap(const std::vector<float>& depth, int w, int h);
};

} // namespace Hela::RealityForge
