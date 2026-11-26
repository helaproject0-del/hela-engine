#pragma once

#include <memory>
#include <string>
#include <vector>
#include <glad/glad.h>
#include "../Math/HelaMath.h"
#include "../Renderer/Camera.h"

namespace Hela {

enum class VRMode {
    Disabled = 0,
    SideBySide,       // Split-screen stereo (Left Eye | Right Eye) for Meta Quest / PCVR streaming
    AnaglyphRedCyan,  // Red-Cyan 3D stereo for viewing with standard 3D glasses on any monitor
    TopBottom,        // Over-Under stereo format
    OpenXR            // Direct hardware headset frame submission (SteamVR / Meta Quest / Vive)
};

enum class VRTrackingState {
    Disconnected = 0,
    Simulated,        // 6-DoF desktop editor simulation
    Connected         // Hardware headset optical tracking active
};

struct EyeCamera {
    Vec3 Position;
    Mat4 ViewMatrix;
    Mat4 ProjectionMatrix;
    float Aspect = 1.0f;
    float FovY = 90.0f;
};

struct VRControllerState {
    bool Active = true;
    Vec3 Position = {0.0f, 0.0f, 0.0f};
    Vec3 Rotation = {0.0f, 0.0f, 0.0f}; // Pitch, Yaw, Roll (degrees)
    float Trigger = 0.0f;               // 0.0 to 1.0
    float Grip = 0.0f;                  // 0.0 to 1.0
    Vec2 Thumbstick = {0.0f, 0.0f};     // X, Y [-1, 1]
    bool PrimaryButton = false;
    bool SecondaryButton = false;
    bool ThumbstickClick = false;
    Vec3 LaserEnd = {0.0f, 0.0f, 0.0f};
    bool HitWorld = false;
};

struct VRConfig {
    VRMode Mode = VRMode::Disabled;
    float IPD = 0.0635f;            // Interpupillary distance in meters (default 63.5 mm)
    float ConvergenceDist = 3.2f;   // Focal convergence distance in meters
    float EyeFov = 92.0f;           // Field of View per eye (degrees)
    bool EnableDistortion = false;  // Barrel lens curvature warp for VR lenses
    float DistortionCoeff = 0.22f;  // Lens distortion factor k1
    bool EnableVRSandbox = true;    // 6-DoF head & controller simulation in editor
    Vec3 HeadOffset = {0.0f, 0.0f, 0.0f};
    Vec3 HeadRotation = {0.0f, 0.0f, 0.0f}; // Pitch, Yaw, Roll
    bool ShowControllers = true;
    bool ShowLaserPointers = true;
};

struct OpenXRRuntimeInfo {
    bool Available = false;
    bool SupportsVulkanXR = false;
    bool LoaderProbed = false;
    std::string RuntimeName = "None";
    std::string SystemName = "None";
    std::vector<std::string> VulkanExtensions;
    uint32_t TargetWidthPerEye = 1832;
    uint32_t TargetHeightPerEye = 1920;
    float TargetRefreshRate = 90.0f;
};

class VRSystem {
private:
    VRConfig m_Config;
    VRTrackingState m_TrackingState = VRTrackingState::Simulated;
    OpenXRRuntimeInfo m_OpenXRInfo;

    VRControllerState m_LeftController;
    VRControllerState m_RightController;

    // Dual-Eye Render Targets for Anaglyph & Lens Distortion Compositing
    unsigned int m_StereoFBO = 0;
    unsigned int m_LeftEyeColorTex = 0;
    unsigned int m_RightEyeColorTex = 0;
    unsigned int m_StereoDepthTex = 0;
    int m_StereoWidth = 0;
    int m_StereoHeight = 0;

    // Fullscreen Stereo Composite Shader (Side-by-Side & Anaglyph Red-Cyan with Lens Warp)
    unsigned int m_CompositeShader = 0;
    int m_LocLeftTex = -1;
    int m_LocRightTex = -1;
    int m_LocVRMode = -1;
    int m_LocDistortionEnabled = -1;
    int m_LocDistortionCoeff = -1;

    // Virtual Hand / Controller Gizmo Line VAO
    unsigned int m_GizmoVAO = 0;
    unsigned int m_GizmoVBO = 0;
    unsigned int m_GizmoShader = 0;
    int m_LocGizmoMVP = -1;
    int m_LocGizmoColor = -1;

    unsigned int m_FullscreenVAO = 0;

    void CreateStereoBuffers(int width, int height);
    void DestroyStereoBuffers();
    bool BuildCompositeShader();
    bool BuildGizmoShader();
    void DetectOpenXRRuntime();

public:
    VRSystem();
    ~VRSystem();

    VRSystem(const VRSystem&) = delete;
    VRSystem& operator=(const VRSystem&) = delete;

    bool Initialize(int width, int height);
    void Resize(int width, int height);
    void Update(float dt, const Camera3D& baseCamera);

    // Calculate Left and Right Eye cameras based on IPD, Convergence, and Head Tracking
    void CalculateEyeCameras(const Camera3D& baseCamera, float aspect, EyeCamera& outLeft, EyeCamera& outRight) const;

    // Viewport & Scissor setup for Side-by-Side direct rendering
    void SetupEyeViewport(int eyeIndex, int totalWidth, int totalHeight) const;

    // Off-screen dual-eye capture for Anaglyph Red-Cyan and Barrel Warp
    void BindEyeFBO(int eyeIndex);
    void UnbindEyeFBO();
    void CompositeStereo(int outputWidth, int outputHeight);

    // 3D Visual Gizmos for Virtual Hands & Laser Pointers
    void RenderVRControllers(const Mat4& view, const Mat4& projection);

    // Accessors & Controls
    [[nodiscard]] VRConfig& GetConfig() noexcept { return m_Config; }
    [[nodiscard]] const VRConfig& GetConfig() const noexcept { return m_Config; }
    [[nodiscard]] bool IsVREnabled() const noexcept { return m_Config.Mode != VRMode::Disabled; }

    [[nodiscard]] VRTrackingState GetTrackingState() const noexcept { return m_TrackingState; }
    [[nodiscard]] const OpenXRRuntimeInfo& GetOpenXRInfo() const noexcept { return m_OpenXRInfo; }

    [[nodiscard]] VRControllerState& GetLeftController() noexcept { return m_LeftController; }
    [[nodiscard]] const VRControllerState& GetLeftController() const noexcept { return m_LeftController; }

    [[nodiscard]] VRControllerState& GetRightController() noexcept { return m_RightController; }
    [[nodiscard]] const VRControllerState& GetRightController() const noexcept { return m_RightController; }

    void RecenterHeadPose() noexcept;
    void ToggleVRMode() noexcept;
};

} // namespace Hela
