#include "RenderHealth.h"

#include <cmath>

namespace Hela {

RenderHealthStatus ClassifyRenderHealth(float fps, float frameTimeMs) noexcept {
    if (!std::isfinite(fps) || !std::isfinite(frameTimeMs) || fps <= 0.0f || frameTimeMs <= 0.0f) {
        return RenderHealthStatus::Unavailable;
    }
    if (fps < 20.0f || frameTimeMs >= 50.0f) {
        return RenderHealthStatus::Critical;
    }
    // 33.34 ms avoids warning at a measured 30 FPS (33.333 ms) due to rounding.
    if (fps < 30.0f || frameTimeMs > 33.34f) {
        return RenderHealthStatus::Warning;
    }
    return RenderHealthStatus::Healthy;
}

const char* RenderHealthLabel(RenderHealthStatus status) noexcept {
    switch (status) {
        case RenderHealthStatus::Healthy: return "Healthy";
        case RenderHealthStatus::Warning: return "Performance warning";
        case RenderHealthStatus::Critical: return "Low performance";
        case RenderHealthStatus::Unavailable: return "Waiting for frame data";
        default: return "Unknown";
    }
}

const char* RenderHealthAdvice(RenderHealthStatus status) noexcept {
    switch (status) {
        case RenderHealthStatus::Healthy:
            return "Frame rate is within the 30 FPS target. This does not validate image quality.";
        case RenderHealthStatus::Warning:
            return "Try reducing viewport resolution or a heavy post effect, one setting at a time.";
        case RenderHealthStatus::Critical:
            return "Check the GPU driver, then lower resolution, shadows, or post effects.";
        case RenderHealthStatus::Unavailable:
            return "A valid frame-time sample is not available yet.";
        default:
            return "No recommendation is available for this state.";
    }
}

} // namespace Hela
