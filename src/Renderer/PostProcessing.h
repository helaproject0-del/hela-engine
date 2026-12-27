#pragma once

#include <vector>
#include <memory>
#include "../Math/HelaMath.h"

namespace Hela {

enum class TonemapperType {
    ACESFilm = 0,
    Reinhard,
    Uncharted2,
    Linear,
    AgX
};

struct PostProcessSettings {
    bool EnableBloom = true;
    float BloomIntensity = 0.085f;
    float BloomThreshold = 1.08f;
    float BloomSoftKnee = 0.55f;

    TonemapperType Tonemapper = TonemapperType::AgX;
    float Exposure = 1.08f;
    float Gamma = 2.2f;

    bool EnableVignette = true;
    float VignetteStrength = 0.06f;

    bool EnableChromaticAberration = false;
    float ChromaticAberration = 0.0f;

    // Screen-Space Ambient Occlusion (SSAO / GTAO-grade default)
    bool EnableSSAO = true;
    float SSAORadius = 0.68f;
    float SSAOBias = 0.018f;
    float SSAOIntensity = 1.48f;
    float SSAOPower = 1.80f;

    // Screen-Space Reflections (SSR) - Real-Time UE5 Lumen Screen Traces
    bool EnableSSR = true;
    float SSRIntensity = 0.46f;
    int SSRMaxSteps = 64;
    int SSRBinarySteps = 6;
    float SSRRayStep = 0.12f;
    float SSRThickness = 0.38f;

    // Cinematic Film Grain & Color Grading
    bool EnableFilmGrain = false;
    float FilmGrainIntensity = 0.0f;

    bool EnableColorGrade = true;
    float ShadowTealTint = 0.06f;
    float HighlightWarmTint = 0.07f;
    float Saturation = 1.06f;
    float Contrast = 1.08f;

    // Cinematic Optical Sun Glare & Camera Veiling Diffusion
    bool EnableLensFlare = true;
    float LensFlareIntensity = 0.32f;
    float AnamorphicStreakStrength = 0.22f;
    float LensGhostIntensity = 0.18f;
    float LensStarburstIntensity = 0.20f;

    // Vulkan AAA Phase 2: Temporal Anti-Aliasing, Bokeh Depth of Field, SSS & Contact Shadows
    bool EnableTAA = true;
    float TAASharpness = 0.38f;

    // Camera-only motion blur (no per-object velocity buffer on the GL 3.3 path)
    bool EnableMotionBlur = true;
    float MotionBlurStrength = 0.60f;
    bool EnableDOF = false;
    float DOFFocusDistance = 14.0f;
    float DOFFocalRange = 28.0f;
    float DOFMaxBlur = 1.15f;
    float SSSStrength = 0.65f;
    float ContactShadowStrength = 0.88f;

    // Vulkan Next-Gen Phase 6: Compute GTAO & 3D Volumetric Fog Froxel Grid
    bool UseComputeGTAO = true;
    bool EnableVolumetricFog = true;

    // Vulkan Next-Gen Boost Phase 3: Hybrid SSGI + 3D LightProbes & GPU Histogram Auto-Exposure
    bool EnableSSGI = true;
    float SSGIIntensity = 0.56f;
    bool EnableAutoExposure = true;
    float AutoExposureMinEV = -1.2f;
    float AutoExposureMaxEV = 0.85f;
    float AutoExposureSpeed = 2.2f;

    // Stylized Anime Color Grading & RX 580 Polaris 8GB Headroom Toggle (both false by default)
    bool AnimeGrading = false;
    bool RX580Headroom = false;

    [[nodiscard]] static PostProcessSettings CreateAnimePreset(bool rx580Headroom = false) noexcept {
        PostProcessSettings ps{};
        ps.Tonemapper = TonemapperType::AgX;
        ps.Exposure = 1.12f;
        ps.Gamma = 2.2f;
        ps.EnableColorGrade = true;
        ps.AnimeGrading = true;
        ps.ShadowTealTint = 0.10f;
        ps.HighlightWarmTint = 0.12f;
        ps.Saturation = 1.16f;
        ps.Contrast = 1.05f;
        ps.EnableBloom = true;
        ps.BloomIntensity = 0.095f;
        ps.BloomThreshold = 1.05f;
        ps.BloomSoftKnee = 0.55f;
        ps.EnableVignette = true;
        ps.VignetteStrength = 0.03f;
        ps.EnableChromaticAberration = false;
        ps.ChromaticAberration = 0.0f;
        ps.EnableFilmGrain = false;
        ps.FilmGrainIntensity = 0.0f;
        ps.EnableSSAO = true;
        ps.UseComputeGTAO = true;
        ps.EnableTAA = true;
        ps.EnableAutoExposure = true;
        ps.RX580Headroom = rx580Headroom;
        if (rx580Headroom) {
            ps.EnableSSGI = false;
            ps.EnableVolumetricFog = false;
            ps.EnableSSR = false;
        }
        return ps;
    }
};

struct BloomMip {
    unsigned int Texture = 0;
    int Width = 0;
    int Height = 0;
    unsigned int FBO = 0;
};

class PostProcessing {
private:
    static constexpr size_t BLOOM_MIP_COUNT = 5;

    int m_Width = 0;
    int m_Height = 0;

    // HDR Framebuffer & Color / Normal / Depth Targets
    unsigned int m_HDRFBO = 0;
    unsigned int m_HDRColorTexture = 0;  // GL_RGBA16F (Attachment 0)
    unsigned int m_HDRNormalTexture = 0; // GL_RGBA16F (Attachment 1)
    unsigned int m_HDRDepthTexture = 0;  // GL_DEPTH24_STENCIL8 (Depth Attachment)

    // Snapshot Copy of Opaque HDR Color & Depth (Eliminates GL Feedback Loops for Decals & Refractive Water)
    unsigned int m_SceneCopyFBO = 0;
    unsigned int m_SceneColorCopyTexture = 0;
    unsigned int m_SceneDepthCopyTexture = 0;

    // Intermediate Composite Target for FSR 3 Upscaling Pipeline
    unsigned int m_CompositeFBO = 0;
    unsigned int m_CompositeTexture = 0;

    // Screen-Space Ambient Occlusion (SSAO) Subsystem
    unsigned int m_SSAOFBO = 0;
    unsigned int m_SSAOColorTexture = 0;
    unsigned int m_SSAOBlurFBO = 0;
    unsigned int m_SSAOBlurTexture = 0;
    unsigned int m_SSAONoiseTexture = 0;
    std::vector<Vec3> m_SSAOKernel;

    unsigned int m_SSAOShader = 0;
    unsigned int m_SSAOBlurShader = 0;

    // SSAO Uniforms
    int m_LocSSAODepthTexture = -1;
    int m_LocSSAONormalTexture = -1;
    int m_LocSSAONoiseTexture = -1;
    int m_LocSSAOProjection = -1;
    int m_LocSSAOInvProjection = -1;
    int m_LocSSAOView = -1;
    int m_LocSSAONoiseScale = -1;
    int m_LocSSAORadius = -1;
    int m_LocSSAOBias = -1;
    int m_LocSSAOIntensity = -1;
    int m_LocSSAOSunViewDir = -1;
    int m_LocSSAOContactStrength = -1;
    int m_LocSSAOSamples[32];

    // SSAO Blur Uniforms
    int m_LocSSAOBlurTexture = -1;
    int m_LocSSAOBlurDepthTexture = -1;

    // Screen-Space Reflections (SSR) Subsystem
    unsigned int m_SSRFBO = 0;
    unsigned int m_SSRColorTexture = 0;
    unsigned int m_SSRHistoryFBO[2] = {0, 0};
    unsigned int m_SSRHistoryTexture[2] = {0, 0};
    int m_SSRHistoryIndex = 0;
    bool m_SSRHistoryValid = false;

    unsigned int m_SSRShader = 0;
    unsigned int m_SSRBlurShader = 0;

    // SSR Uniforms
    int m_LocSSRDepthTexture = -1;
    int m_LocSSRNormalTexture = -1;
    int m_LocSSRSceneTexture = -1;
    int m_LocSSRNoiseTexture = -1;
    int m_LocSSRProjection = -1;
    int m_LocSSRInvProjection = -1;
    int m_LocSSRView = -1;
    int m_LocSSRNoiseScale = -1;
    int m_LocSSRMaxSteps = -1;
    int m_LocSSRBinarySteps = -1;
    int m_LocSSRRayStep = -1;
    int m_LocSSRThickness = -1;
    int m_LocSSRIntensity = -1;
    int m_LocSSRFrameIndex = -1;

    // SSR Bilateral Blur + Temporal Reprojection Uniforms
    int m_LocSSRBlurTexture = -1;
    int m_LocSSRBlurDepthTexture = -1;
    int m_LocSSRBlurNormalTexture = -1;
    int m_LocSSRBlurHistoryTexture = -1;
    int m_LocSSRBlurInvProjection = -1;
    int m_LocSSRBlurInvViewProj = -1;
    int m_LocSSRBlurPrevViewProj = -1;
    int m_LocSSRBlurHistoryValid = -1;

    // Composite SSAO, Contact Shadows & SSR Uniforms
    int m_LocCompSSAOTexture = -1;
    int m_LocCompSSAOEnabled = -1;
    int m_LocCompSSAOIntensity = -1;
    int m_LocCompSSAOPower = -1;
    int m_LocCompContactShadowStrength = -1;
    int m_LocCompSSRTexture = -1;
    int m_LocCompSSREnabled = -1;
    int m_LocCompSSRIntensity = -1;

    // Dual-Filter Bloom Downsample & Upsample Mip Pyramid
    std::vector<BloomMip> m_BloomMips;

    // Shader Programs
    unsigned int m_DownsampleShader = 0;
    unsigned int m_UpsampleShader = 0;
    unsigned int m_CompositeShader = 0;

    // Downsample Uniforms
    int m_LocDownSrcTexture = -1;
    int m_LocDownSrcResolution = -1;
    int m_LocDownMipLevel = -1;
    int m_LocDownThreshold = -1;
    int m_LocDownSoftKnee = -1;

    // Upsample Uniforms
    int m_LocUpSrcTexture = -1;
    int m_LocUpFilterRadius = -1;

    // Composite Uniforms
    int m_LocCompSceneTexture = -1;
    int m_LocCompBloomTexture = -1;
    int m_LocCompBloomIntensity = -1;
    int m_LocCompBloomEnabled = -1;
    int m_LocCompExposure = -1;
    int m_LocCompTonemapper = -1;
    int m_LocCompVignette = -1;
    int m_LocCompChromaticAberration = -1;
    int m_LocCompGamma = -1;

    // Cinematic Film & Color Grading Uniforms
    int m_LocCompFilmGrainEnabled = -1;
    int m_LocCompFilmGrainIntensity = -1;
    int m_LocCompColorGradeEnabled = -1;
    int m_LocCompShadowTeal = -1;
    int m_LocCompHighlightWarm = -1;
    int m_LocCompSaturation = -1;
    int m_LocCompContrast = -1;

    // Cinematic Anamorphic Lens Flare & Sun Glare Uniforms
    int m_LocCompDepthTexture = -1;
    int m_LocCompLensFlareEnabled = -1;
    int m_LocCompSunOnScreen = -1;
    int m_LocCompSunScreenPos = -1;
    int m_LocCompSunColor = -1;
    int m_LocCompLensFlareIntensity = -1;
    int m_LocCompAnamorphicStreak = -1;
    int m_LocCompLensGhostIntensity = -1;
    int m_LocCompLensStarburst = -1;

    // ---------------------------------------------------------------------
    // Temporal Anti-Aliasing (Halton-jittered accumulation + motion blur)
    // ---------------------------------------------------------------------
    static constexpr int TEMPORAL_HISTORY = 2;
    unsigned int m_TemporalFBO[TEMPORAL_HISTORY] = {0, 0};
    unsigned int m_TemporalTexture[TEMPORAL_HISTORY] = {0, 0};
    unsigned int m_TemporalShader = 0;
    int m_TemporalIndex = 0;
    bool m_HistoryValid = false;
    Mat4 m_PrevView = Mat4::Identity();
    Mat4 m_PrevProjection = Mat4::Identity();
    Vec2 m_JitterNdc = {0.0f, 0.0f};
    float m_DeltaTime = 1.0f / 60.0f;
    unsigned long long m_FrameSerial = 0;

    int m_LocTACurrent = -1;
    int m_LocTAHistory = -1;
    int m_LocTADepth = -1;
    int m_LocTAInvViewProj = -1;
    int m_LocTAPrevViewProj = -1;
    int m_LocTATexelSize = -1;
    int m_LocTABlend = -1;
    int m_LocTAReset = -1;
    int m_LocTASharpness = -1;
    int m_LocTAMotionBlur = -1;

    // ---------------------------------------------------------------------
    // Auto-Exposure (32x32 log-luminance reduce -> 1x1 temporal adaptation)
    // ---------------------------------------------------------------------
    static constexpr int LUMA_SIZE = 32;
    unsigned int m_LumaFBO = 0;
    unsigned int m_LumaTexture = 0;
    unsigned int m_ExposureFBO[2] = {0, 0};
    unsigned int m_ExposureTexture[2] = {0, 0};
    unsigned int m_LuminanceShader = 0;
    unsigned int m_AdaptationShader = 0;
    int m_ExposureIndex = 0;
    bool m_ExposureValid = false;

    int m_LocLumSceneTexture = -1;
    int m_LocAdaptLumaTexture = -1;
    int m_LocAdaptPrevTexture = -1;
    int m_LocAdaptDeltaTime = -1;
    int m_LocAdaptSpeed = -1;
    int m_LocAdaptReset = -1;

    // Composite uniforms for the temporal resolve & auto-exposure result
    int m_LocCompTAAEnabled = -1;
    int m_LocCompAdaptTexture = -1;
    int m_LocCompAutoExposureEnabled = -1;
    int m_LocCompAutoExposureMinEV = -1;
    int m_LocCompAutoExposureMaxEV = -1;
    int m_LocCompSSGIEnabled = -1;
    int m_LocCompSSGIIntensity = -1;

    // Zero-VBO Fullscreen Triangle VAO (Core Profile requirement)
    unsigned int m_EmptyVAO = 0;

    PostProcessSettings m_Settings;

    PostProcessSettings m_CustomPreset{};
    bool m_UsingCustomPreset = false;

    void CreateHDRFramebuffer(int width, int height);
    void CreateBloomChain(int width, int height);
    void CreateSSAOBuffers(int width, int height);
    void CreateSSRBuffers(int width, int height);
    void CreateTemporalBuffers(int width, int height);
    void CreateExposureBuffers();
    void RunAutoExposure(const PostProcessSettings& ps);
    void RunTemporalResolve(const PostProcessSettings& ps, const Mat4& projection, const Mat4& view);
    void GenerateSSAOKernel();
    bool CompileShaders();
    void DestroyBuffers();

public:
    PostProcessing() = default;
    ~PostProcessing();

    PostProcessing(const PostProcessing&) = delete;
    PostProcessing& operator=(const PostProcessing&) = delete;

    bool Initialize(int width, int height);
    void Resize(int width, int height);

    // Advances the Halton jitter sequence. Call once per frame before building
    // the projection matrix; feed GetJitterNdc() into projection.m[8] / m[9].
    void BeginFrame(float deltaTime);
    [[nodiscard]] Vec2 GetJitterNdc() const noexcept { return m_JitterNdc; }
    void ResetHistory() noexcept { m_HistoryValid = false; m_ExposureValid = false; }

    // Binds the HDR Framebuffer and sets up viewport & clear
    void BeginScene(float r = 0.0f, float g = 0.0f, float b = 0.0f, float a = 1.0f);

    // Copies current HDR color and/or depth attachments to feedback-safe textures while keeping m_HDRFBO active
    void SnapshotSceneDepth();
    void SnapshotSceneColorAndDepth();

    // Unbinds HDR Framebuffer, executes SSAO + Bloom passes, and composites directly to target (screen / default FBO)
    void EndSceneAndComposite(float cameraTrauma = 0.0f, const Mat4& projection = Mat4::Identity(), const Mat4& view = Mat4::Identity(),
                              int targetWindowWidth = -1, int targetWindowHeight = -1,
                              float vpX = 0.0f, float vpY = 0.0f, float vpW = -1.0f, float vpH = -1.0f,
                              const Vec3& sunDir = Vec3(0.0f, 1.0f, 0.0f), const Vec3& sunColor = Vec3(1.0f, 1.0f, 1.0f),
                              bool renderToCompositeTexture = false);

    [[nodiscard]] PostProcessSettings& GetSettings() noexcept { return m_Settings; }
    [[nodiscard]] const PostProcessSettings& GetSettings() const noexcept { return m_Settings; }
    [[nodiscard]] const PostProcessSettings& GetEffectiveSettings() const noexcept { return m_UsingCustomPreset ? m_CustomPreset : m_Settings; }
    void ApplyAnimePreset(bool rx580Headroom = false) noexcept {
        m_Settings = PostProcessSettings::CreateAnimePreset(rx580Headroom);
        m_UsingCustomPreset = false;
    }

    // Custom preset override (set by renderer when a survival scene is active).
    // When active, these values override the corresponding m_Settings fields
    // in the post-processing composite pass, without permanently modifying m_Settings.
    void SetCustomPreset(const PostProcessSettings& settings) noexcept { m_CustomPreset = settings; m_UsingCustomPreset = true; }
    void ClearCustomPreset() noexcept { m_UsingCustomPreset = false; }

    [[nodiscard]] unsigned int GetHDRFBO() const noexcept { return m_HDRFBO; }
    [[nodiscard]] int GetWidth() const noexcept { return m_Width; }
    [[nodiscard]] int GetHeight() const noexcept { return m_Height; }
    [[nodiscard]] unsigned int GetCompositeFBO() const noexcept { return m_CompositeFBO; }
    [[nodiscard]] unsigned int GetCompositeTexture() const noexcept { return m_CompositeTexture; }
    [[nodiscard]] unsigned int GetHDRDepthTexture() const noexcept { return m_HDRDepthTexture; }
    [[nodiscard]] unsigned int GetSceneColorCopyTexture() const noexcept { return m_SceneColorCopyTexture; }
    [[nodiscard]] unsigned int GetSceneDepthCopyTexture() const noexcept { return m_SceneDepthCopyTexture; }
};

} // namespace Hela
