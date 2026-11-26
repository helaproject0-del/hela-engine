#pragma once

namespace Hela {

enum class RenderHealthStatus {
    Unavailable,
    Healthy,
    Warning,
    Critical
};

// Frame-interval thresholds are deliberately conservative so the editor can
// warn before a scene drops below the usual 30 FPS target.
[[nodiscard]] RenderHealthStatus ClassifyRenderHealth(float fps, float frameTimeMs) noexcept;
[[nodiscard]] const char* RenderHealthLabel(RenderHealthStatus status) noexcept;
[[nodiscard]] const char* RenderHealthAdvice(RenderHealthStatus status) noexcept;

} // namespace Hela
