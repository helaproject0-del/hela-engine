#pragma once

#include <string>
#include <vector>
#include <memory>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include "../Math/HelaMath.h"

namespace Hela {

enum class FSR3QualityMode {
    Off = 0,             // Native 1.0x (100% resolution scale)
    UltraQuality,        // 1.3x upscaling (77% internal resolution scale)
    Quality,             // 1.5x upscaling (67% internal resolution scale)
    Balanced,            // 1.7x upscaling (58% internal resolution scale)
    Performance,         // 2.0x upscaling (50% internal resolution scale - 4x fillrate reduction)
    UltraPerformance     // 3.0x upscaling (33% internal resolution scale - 9x fillrate reduction)
};

struct FSR3Stats {
    float BaseFPS = 0.0f;
    float EffectiveFPS = 0.0f;
    float FrameLatencyMs = 0.0f;
    float RenderScale = 1.0f;
    float SavedFillratePct = 0.0f;
    int RenderWidth = 0;
    int RenderHeight = 0;
    int DisplayWidth = 0;
    int DisplayHeight = 0;
    bool FrameGenActive = false;
};

class FSRSystem {
public:
    FSRSystem();
    ~FSRSystem();

    FSRSystem(const FSRSystem&) = delete;
    FSRSystem& operator=(const FSRSystem&) = delete;

    bool Initialize(int initialDisplayW, int initialDisplayH);
    void Resize(int displayW, int displayH, int renderW, int renderH);

    // Main FSR 3 Reconstruction, Sharpening, Frame Generation & Presentation pass
    void ProcessAndPresent(unsigned int inputColorTex,
                           unsigned int depthTex,
                           const Mat4& currViewProj,
                           const Mat4& invCurrViewProj,
                           int targetWindowWidth, int targetWindowHeight,
                           float vpX, float vpY, float vpW, float vpH,
                           float deltaTime);

    // Present a specific FSR output texture (e.g. interpolated or real frame) to the viewport on FBO 0
    void PresentTextureToViewport(unsigned int texture,
                                  int targetWindowWidth, int targetWindowHeight,
                                  float vpX, float vpY, float vpW, float vpH);

    // Record a real buffer swap to compute honest measured EffectiveFPS
    void RecordPresentedFrame();
    void RecordPresentedFrameAt(double wallTimeSeconds) noexcept;
    void RecordExternalFrameMetrics(int displayW, int displayH, int renderW, int renderH, float deltaTime) noexcept;

    // Configuration
    void SetEnabled(bool enabled) noexcept;
    [[nodiscard]] bool IsEnabled() const noexcept { return m_Enabled; }
    void ToggleEnabled() noexcept { SetEnabled(!m_Enabled); }

    void SetQualityMode(FSR3QualityMode mode) noexcept;
    [[nodiscard]] FSR3QualityMode GetQualityMode() const noexcept { return m_QualityMode; }

    [[nodiscard]] float GetRenderScale() const noexcept;

    void SetSharpness(float sharpness) noexcept { m_Sharpness = std::clamp(sharpness, 0.0f, 1.0f); }
    [[nodiscard]] float GetSharpness() const noexcept { return m_Sharpness; }

    void SetEnableFrameGeneration(bool enabled) noexcept {
        m_EnableFrameGeneration = enabled;
        if (!enabled) {
            m_HasInterpolatedFrame = false;
            m_Stats.FrameGenActive = false;
        }
    }
    [[nodiscard]] bool IsFrameGenerationEnabled() const noexcept { return m_EnableFrameGeneration; }

    void SetDualFramePresentation(bool enabled) noexcept { m_DualFramePresentation = enabled; }
    [[nodiscard]] bool IsDualFramePresentation() const noexcept { return m_DualFramePresentation; }
    [[nodiscard]] bool HasInterpolatedFrame() const noexcept {
        return m_HasInterpolatedFrame && m_Stats.FrameGenActive && m_InterpolatedTexture != 0;
    }
    [[nodiscard]] unsigned int GetRCASTexture() const noexcept { return m_RCASTexture; }
    [[nodiscard]] unsigned int GetInterpolatedTexture() const noexcept { return m_InterpolatedTexture; }

    [[nodiscard]] const FSR3Stats& GetStats() const noexcept { return m_Stats; }

    // Static helper for testing and mathematical verification
    static float CalculateRenderScale(FSR3QualityMode mode) noexcept;
    static float ComputeRCASWeight(float minLuma, float maxLuma, float sharpness) noexcept;
    static Vec2 ComputeMotionVector(const Vec2& screenUV, float depth, const Mat4& invViewProj, const Mat4& prevViewProj) noexcept;

private:
    void CreateBuffers();
    void DestroyBuffers();
    bool CompileShaders();

    bool m_Enabled = false;
    FSR3QualityMode m_ActiveQualityMode = FSR3QualityMode::Quality;
    FSR3QualityMode m_QualityMode = FSR3QualityMode::Off;
    float m_Sharpness = 0.85f;
    bool m_EnableFrameGeneration = false;

    int m_DisplayWidth = 0;
    int m_DisplayHeight = 0;
    int m_RenderWidth = 0;
    int m_RenderHeight = 0;

    // FSR 3 EASU Upscaling Framebuffer
    unsigned int m_EASUFBO = 0;
    unsigned int m_EASUTexture = 0;

    // FSR 3 RCAS Sharpening Framebuffer
    unsigned int m_RCASFBO = 0;
    unsigned int m_RCASTexture = 0;

    // FSR 3 Frame Generation & History Framebuffers
    unsigned int m_PrevFrameFBO = 0;
    unsigned int m_PrevFrameTexture = 0;
    unsigned int m_InterpolatedFBO = 0;
    unsigned int m_InterpolatedTexture = 0;

    Mat4 m_PrevViewProj = Mat4::Identity();
    bool m_HasPrevFrame = false;
    bool m_HasInterpolatedFrame = false;
    bool m_DualFramePresentation = false;

    double m_PresentWindowStartSec = -1.0;
    uint32_t m_PresentedFramesInWindow = 0;
    float m_MeasuredPresentedFPS = 0.0f;
    bool m_HasRecordedPresentation = false;

    // Shaders
    unsigned int m_EASUShader = 0;
    unsigned int m_RCASShader = 0;
    unsigned int m_FrameGenShader = 0;
    unsigned int m_BlitShader = 0;

    // Uniform locations
    int m_LocEASUInputTex = -1;
    int m_LocEASUInputRes = -1;
    int m_LocEASUOutputRes = -1;

    int m_LocRCASInputTex = -1;
    int m_LocRCASOutputRes = -1;
    int m_LocRCASSharpness = -1;

    int m_LocFGCurrentTex = -1;
    int m_LocFGPrevTex = -1;
    int m_LocFGDepthTex = -1;
    int m_LocFGInvViewProj = -1;
    int m_LocFGPrevViewProj = -1;
    int m_LocFGBlendFactor = -1;

    int m_LocBlitTex = -1;

    unsigned int m_EmptyVAO = 0;
    FSR3Stats m_Stats{};
};

} // namespace Hela
