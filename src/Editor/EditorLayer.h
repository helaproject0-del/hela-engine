#pragma once

#include <string>
#include <vector>
#include <memory>
#include "../Renderer/Renderer.h"
#include "../Renderer/Camera.h"
#include "../Renderer/Texture.h"
#include "Gizmo.h"
#include "../Asset/PolyHavenBridge.h"
#include "../AI/GeminiBlueprintSystem.h"
#include "../Renderer/CinematicSequencer.h"

struct GLFWwindow;

namespace Hela {

class Renderer3D;
class Camera3D;
class AudioEngine;
class Scene;

enum class SelectedActorType {
    None,
    SkyAtmosphere,
    FloorPlatform,
    Altar,
    Columns,
    BrazierNW,
    BrazierNE,
    BrazierSW,
    BrazierSE,
    CyberRelic,
    Foliage,
    Particles,
    PlayerHero
};

class EditorLayer {
private:
    bool m_Visible = false; // Starts in 100% Pure Fullscreen Cinematic Game Mode!
    bool m_ShowInGamePauseMenu = false; // Standalone In-Game Pause Menu [ESC]

    uint32_t m_SelectedEntityID = 4; // Defaults to Cyber Relic
    char m_EntitySearchFilter[64] = "";
    Gizmo m_Gizmo;

    // Editable Environment Properties
    float m_CustomTimeOfDay = 17.5f;
    float m_CustomSunIntensity = 1.35f;
    float m_CustomWindStrength = 1.25f;
    float m_CustomGodRayDensity = 0.055f;
    bool m_BrazierFiresEnabled = true;

    // Profiler metrics history
    float m_FrameTimeHistory[60] = {0};
    int m_FrameTimeIndex = 0;
    float m_AverageFPS = 60.0f;

    // Content Drawer & Console Output Log (Unreal Engine 5 Style)
    bool m_ShowContentDrawer = true;
    float m_ContentDrawerHeight = 295.0f;
    int m_SelectedDrawerTab = -1; // 0: Content Browser, 1: PolyHaven, 2: Gemini Studio, 3: Output Log
    std::string m_ContentBrowserPath = "assets/models";
    std::vector<std::string> m_RecentProjectPaths;

    // Pro Viewport & Studio Settings
    bool m_ShowEditorGrid = true;
    bool m_ShowOrientationCompass = true;
    bool m_ShowViewportStats = true;
    float m_CameraFlySpeed = 1.0f;
    int m_CameraSpeedPreset = 4; // Unreal Engine 5 Speed Preset [1 - 8]
    float m_CameraSpeedToastTimer = 0.0f;
    static constexpr float s_CameraSpeedPresets[8] = { 0.15f, 0.35f, 0.70f, 1.00f, 2.00f, 4.00f, 8.00f, 16.00f };
    int m_OutlinerFilterType = 0; // 0: All, 1: Meshes, 2: Lights, 3: Relics
    char m_ContentSearchFilter[64] = "";
    char m_DetailsSearchFilter[64] = "";

    // Central Viewport Geometry Bounds
    float m_ViewportX = 310.0f;
    float m_ViewportY = 26.0f;
    float m_ViewportW = 630.0f;
    float m_ViewportH = 668.0f;
    bool m_ViewportHovered = false;

    struct LogMessage {
        std::string Level;
        std::string Text;
        ImVec4 Color;
        std::string Time;
    };
    std::vector<LogMessage> m_LogMessages;
    bool m_LogAutoScroll = true;

    // Poly Haven Asset Hub & Gemini AI Blueprint System
    std::unique_ptr<PolyHavenBridge> m_PolyHaven;
    std::unique_ptr<GeminiBlueprintSystem> m_GeminiAI;
    std::unique_ptr<CinematicSequencer> m_CinematicSequencer;
    char m_GeminiPromptBuffer[512] = "Create an ancient Greek boss arena with pillars, altar, and fire torches";
    char m_GeminiKeyBuffer[128] = "";
    bool m_ShowGeminiBlueprintModal = false;
    int m_GeminiGenMode = 0; // 0: Complete 3D Level (PolyHaven Auto-Builder), 1: Micro System
    bool m_GeminiClearSceneOnBuild = true;

    // Universal 3D Model Importer (.obj, .gltf, .glb)
    bool m_ShowImportModelModal = false;
    char m_ImportModelPathBuf[512] = "";

    // Scene Level Serialization & Management
    bool m_ShowSceneDialog = false;
    bool m_ShowAboutDialog = false;
    char m_SceneSaveNameBuf[64] = "my_custom_level.hela";
    std::string m_StatusMessage = "";
    float m_StatusMessageTimer = 0.0f;

    // Engine Branding & Logo
    std::shared_ptr<Texture2D> m_LogoTexture;
    std::shared_ptr<Texture2D> m_DevPhoto;

    // Cinematic Splash Screen & Startup Branding
    bool m_ShowSplashScreen = false;
    float m_SplashScreenTimer = 3.6f;
    float m_SplashScreenTotalTime = 3.6f;

    // Dedicated Unreal/Godot-Style Project Manager Hub
    bool m_ShowProjectManager = false;
    int m_ProjectManagerTab = 1; // 0: Recent Projects, 1: New Project & Templates, 2: Engine Settings
    char m_NewProjectNameBuf[64] = "FirstPersonGame";
    char m_NewProjectPathBuf[256] = "C:/Users/Risidu/Desktop/HelaProjects";
    int m_SelectedTemplateIndex = 0; // 0: First Person, 1: Third Person, 2: Blank

    // Modern High-DPI Fonts (Godot & Unreal Studio Standard)
    ImFont* m_FontRegular = nullptr;
    ImFont* m_FontBold = nullptr;
    ImFont* m_FontHeader = nullptr;
    ImFont* m_FontMono = nullptr;

    int m_LogFilterLevel = 0; // 0: All, 1: OK, 2: INFO, 3: WARN, 4: ERROR
    int m_ActiveWorkspaceTab = 0; // 0: 3D Scene, 1: Script, 2: AssetLib, 3: NodeGraph

    // Unreal Engine 5 Editor States
    int m_EditorMode = 0; // 0: Select, 1: Landscape, 2: Foliage, 3: Modeling, 4: Animation
    bool m_TerrainPaintMode = false;
    int m_TerrainPaintLayer = 1; // Grass, Dirt, Rock, Snow
    float m_TerrainBrushRadius = 5.0f;
    float m_TerrainBrushStrength = 2.5f;
    int m_SelectedMobility = 0; // 0: Static, 1: Stationary, 2: Movable
    bool m_ShowAtmospherePopup = false;

    void ApplyGodotStudioTheme();
    void ApplyOneUITheme() { ApplyGodotStudioTheme(); }
    void ApplyUnrealEngineTheme() { ApplyGodotStudioTheme(); }
    void DrawMainMenuBar(Renderer3D& renderer, Camera3D& camera, Scene* scene = nullptr);
    void DrawLeftSidebar(Scene* scene, Camera3D& camera, float deltaTime, Renderer3D* renderer = nullptr);
    void DrawRightSidebar(Scene* scene, Renderer3D& renderer, Camera3D& camera, AudioEngine* audio);
    void DrawBottomStatusBar(Scene* scene, float deltaTime);
    void DrawContentDrawer(Scene* scene, Camera3D& camera, float deltaTime);
    void DrawViewportToolbar(float vx, float vy, float vw, float vh, Camera3D& camera, Scene* scene);
    void DrawViewportOrientationCompass(float vx, float vy, float vw, float vh, const Camera3D& camera);
    void DrawEditorGrid(float vx, float vy, float vw, float vh, const Camera3D& camera);
    void DrawQuickAddMenu(Scene* scene, const Camera3D& camera);
    void DrawHUD(Renderer3D& renderer, const Camera3D& camera, Scene* scene = nullptr);
    void DrawSceneDialog(Scene* scene);
    void DrawImportModelDialog(Scene* scene, const Camera3D& camera);
    void DrawSplashScreen(float deltaTime);
    void DrawAboutDialog();
    void DrawProjectManager(Scene* scene, Renderer3D* renderer, Camera3D& camera);
    void RememberProjectPath(const std::string& scenePath);

public:
    EditorLayer() = default;
    ~EditorLayer() = default;

    bool Initialize(GLFWwindow* window);
    void BeginFrame();
    void RenderUI(Renderer3D& renderer, Camera3D& camera, float deltaTime, AudioEngine* audio = nullptr, Scene* scene = nullptr);
    void EndFrame();
    void Shutdown();

    void AddLog(const std::string& level, const std::string& text, const ImVec4& color = ImVec4(0.9f, 0.95f, 1.0f, 1.0f));

    void ToggleVisibility() noexcept { m_Visible = !m_Visible; }
    void UpdateViewportBounds(float windowWidth, float windowHeight) noexcept {
        if (!m_Visible) {
            m_ViewportX = 0.0f;
            m_ViewportY = 0.0f;
            m_ViewportW = windowWidth;
            m_ViewportH = windowHeight;
            return;
        }
        float topBarH = 32.0f;
        float botBarH = 28.0f;
        float leftSideW = 320.0f;
        float rightSideW = 350.0f;
        float drawerH = m_ShowContentDrawer ? m_ContentDrawerHeight : 0.0f;

        m_ViewportX = leftSideW;
        m_ViewportY = topBarH;
        m_ViewportW = std::max(windowWidth - leftSideW - rightSideW, 100.0f);
        m_ViewportH = std::max(windowHeight - topBarH - botBarH - drawerH, 100.0f);
    }

    [[nodiscard]] float GetViewportX() const noexcept { return m_Visible ? m_ViewportX : 0.0f; }
    [[nodiscard]] float GetViewportY() const noexcept { return m_Visible ? m_ViewportY : 0.0f; }
    [[nodiscard]] float GetViewportWidth(float defaultW) const noexcept { return m_Visible ? m_ViewportW : defaultW; }
    [[nodiscard]] float GetViewportHeight(float defaultH) const noexcept { return m_Visible ? m_ViewportH : defaultH; }
    [[nodiscard]] bool IsViewportHovered() const noexcept { return m_ViewportHovered; }
    [[nodiscard]] bool IsGizmoInteracting() const noexcept { return m_Gizmo.IsInteracting(); }

    void SetVisible(bool vis) noexcept { m_Visible = vis; }
    [[nodiscard]] bool IsVisible() const noexcept { return m_Visible; }

    void SetPauseMenu(bool pause) noexcept { m_ShowInGamePauseMenu = pause; }
    [[nodiscard]] bool IsPauseMenuOpen() const noexcept { return m_ShowInGamePauseMenu; }
    void TogglePauseMenu() noexcept { m_ShowInGamePauseMenu = !m_ShowInGamePauseMenu; }

    void OpenProjectManager() noexcept { m_ShowProjectManager = true; m_Visible = true; }
    void OpenSplashScreen() noexcept { m_ShowSplashScreen = true; m_SplashScreenTimer = 4.0f; }
    [[nodiscard]] bool IsSplashScreenActive() const noexcept { return m_ShowSplashScreen; }

    [[nodiscard]] bool IsContentDrawerOpen() const noexcept { return m_ShowContentDrawer; }
    void ToggleContentDrawer() noexcept { m_ShowContentDrawer = !m_ShowContentDrawer; }
    void SetContentDrawerOpen(bool open) noexcept { m_ShowContentDrawer = open; }

    [[nodiscard]] bool IsEditorGridEnabled() const noexcept { return m_ShowEditorGrid; }
    void ToggleEditorGrid() noexcept { m_ShowEditorGrid = !m_ShowEditorGrid; }

    [[nodiscard]] float GetCameraFlySpeed() const noexcept { return m_CameraFlySpeed; }
    [[nodiscard]] int GetCameraSpeedPreset() const noexcept { return m_CameraSpeedPreset; }

    void TriggerCameraSpeedToast() noexcept {
        m_CameraSpeedToastTimer = 1.8f;
    }

    void SetCameraSpeedPreset(int preset) {
        preset = std::clamp(preset, 1, 8);
        m_CameraSpeedPreset = preset;
        m_CameraFlySpeed = s_CameraSpeedPresets[preset - 1];
        TriggerCameraSpeedToast();
    }

    void SetCameraFlySpeed(float speed) noexcept {
        m_CameraFlySpeed = std::clamp(speed, 0.10f, 24.0f);
        int closest = 1;
        float minDiff = 9999.0f;
        for (int i = 0; i < 8; ++i) {
            float diff = std::abs(m_CameraFlySpeed - s_CameraSpeedPresets[i]);
            if (diff < minDiff) {
                minDiff = diff;
                closest = i + 1;
            }
        }
        m_CameraSpeedPreset = closest;
    }

    void AdjustCameraFlySpeedScroll(float wheelDelta) {
        if (wheelDelta == 0.0f) return;
        // Unreal Engine smooth exponential speed progression per scroll notch
        float factor = std::pow(1.22f, wheelDelta);
        m_CameraFlySpeed = std::clamp(m_CameraFlySpeed * factor, 0.10f, 24.0f);

        int closest = 1;
        float minDiff = 9999.0f;
        for (int i = 0; i < 8; ++i) {
            float diff = std::abs(m_CameraFlySpeed - s_CameraSpeedPresets[i]);
            if (diff < minDiff) {
                minDiff = diff;
                closest = i + 1;
            }
        }
        m_CameraSpeedPreset = closest;
        TriggerCameraSpeedToast();
    }

    void AdjustCameraFlySpeed(float delta) noexcept {
        AdjustCameraFlySpeedScroll(delta > 0.0f ? 1.0f : -1.0f);
    }

    [[nodiscard]] float GetWindStrength() const noexcept { return m_CustomWindStrength; }
    [[nodiscard]] bool AreBraziersLit() const noexcept { return m_BrazierFiresEnabled; }

    [[nodiscard]] Gizmo& GetGizmo() noexcept { return m_Gizmo; }
    [[nodiscard]] const Gizmo& GetGizmo() const noexcept { return m_Gizmo; }
    [[nodiscard]] uint32_t GetSelectedEntityID() const noexcept { return m_SelectedEntityID; }
    [[nodiscard]] PolyHavenBridge* GetPolyHaven() noexcept { return m_PolyHaven.get(); }
    [[nodiscard]] GeminiBlueprintSystem* GetGeminiAI() noexcept { return m_GeminiAI.get(); }
    [[nodiscard]] CinematicSequencer* GetCinematicSequencer() noexcept { return m_CinematicSequencer.get(); }
    void SetSelectedEntityID(uint32_t id) noexcept { m_SelectedEntityID = id; }

    void DuplicateEntity(Scene* scene);
    void FocusOnEntity(Scene* scene, Camera3D& camera);

    void ShowStatusMessage(const std::string& msg) { m_StatusMessage = msg; m_StatusMessageTimer = 3.5f; }
};

} // namespace Hela
