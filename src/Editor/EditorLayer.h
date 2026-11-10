#pragma once

#include <string>
#include <vector>
#include <memory>
#include <functional>
#include <cstddef>
#include <cstdint>
#include "../Renderer/Renderer.h"
#include "../Renderer/Camera.h"
#include "../Renderer/Texture.h"
#include "Gizmo.h"
#include "../Asset/PolyHavenBridge.h"
#include "../Asset/SketchfabBridge.h"
#include "../Asset/MaterialAsset.h"
#include "../Asset/AssetHub.h"
#include "../UI/Canvas.h"
#include "../AI/GeminiBlueprintSystem.h"
#include "../Renderer/CinematicSequencer.h"
#include "IconsFontAwesome5.h"

struct GLFWwindow;

namespace Hela {

class Renderer3D;
class Camera3D;
class AudioEngine;
class Scene;
class ScriptEngine;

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
    bool m_Visible = true; // Starts in Pure Professional Game Engine Editor Canvas!
    bool m_ShowInGamePauseMenu = false; // Standalone In-Game Pause Menu [ESC]
    bool m_ShowMainMenu = false;        // Standalone Generic Main Menu [Title Screen]
    bool m_ShowOptionsMenu = false;     // Generic Engine & Game Options Dialog
    float m_MasterVolumeSetting = 0.85f;
    float m_SFXVolumeSetting = 0.90f;
    float m_MusicVolumeSetting = 0.70f;
    float m_MouseSensitivitySetting = 0.12f;
    bool m_InvertYSetting = false;
    int m_GraphicsQualityIndex = 2;     // 0: Low, 1: Medium, 2: High
    bool m_VSyncSetting = true;
    int m_TargetFPS = 60;               // 0: Unlimited, 30, 60, 120, 144, 240
    bool m_MuteInEditor = true;         // Silence gameplay loops (wind, fire, relic) in Edit mode
    bool m_StandaloneGameMode = false;  // True when booted via game.manifest or --game
    std::string m_StandaloneGameTitle = "HELA STANDALONE GAME";

    // AMD FidelityFX Super Resolution 3 Settings
    bool m_FSREnabledSetting = false;
    int m_FSRQualitySetting = 2;        // 1: Ultra Quality, 2: Quality, 3: Balanced, 4: Performance, 5: Ultra Performance
    float m_FSRSharpnessSetting = 0.85f;
    bool m_FSRFrameGenSetting = false;
    bool m_FSRSettingsLoaded = false;
    Renderer3D* m_ActiveRenderer = nullptr;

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

    // Multi-Monitor & Resizable Window Layout System
    bool m_ShowLeftSidebar = true;
    bool m_ShowRightSidebar = true;
    bool m_OutlinerFloating = false;
    bool m_DetailsFloating = false;
    bool m_ContentBrowserFloating = false;
    bool m_SplitterLeftActive = false;
    bool m_SplitterRightActive = false;
    bool m_SplitterBottomActive = false;
    bool m_LayoutInitialized = false;

    // Content Drawer & Console Output Log
    bool m_ShowContentDrawer = true;
    float m_ContentDrawerHeight = 260.0f;
    float m_LeftDockWidth = 380.0f;
    float m_RightDockWidth = 320.0f;
    float m_OutlinerPanelHeight = 260.0f;
    int m_SelectedDrawerTab = -1; // 0: Content Browser, 1: PolyHaven, 2: Gemini Studio, 3: Output Log
    std::string m_ContentBrowserPath = "assets";
    std::vector<std::string> m_RecentProjectPaths;

    // Next-Gen Content Browser System
    bool m_ShowFolderTree = true;
    float m_FolderTreeWidth = 200.0f;
    float m_ContentThumbnailSize = 110.0f; // Slider 60.0f to 160.0f
    bool m_ContentListView = false;        // Toggle Grid vs Details List
    int m_ContentFilterType = 0;           // 0: All, 1: Meshes, 2: Materials, 3: Textures, 4: Maps, 5: UI Canvases, 6: Audio, 7: Scripts, 8: Animations
    std::vector<std::string> m_ContentHistory = {"assets"};
    int m_ContentHistoryIndex = 0;
    std::string m_ContentBrowserSelectedFile = "";

    // Content Browser Modals & Creation
    bool m_ShowCreateMaterialModal = false;
    bool m_ShowCreateCanvasModal = false;
    bool m_ShowCreateScriptModal = false;
    bool m_ShowCreateFolderModal = false;
    bool m_ShowRenameAssetModal = false;
    bool m_ShowDeleteAssetModal = false;
    char m_ContentItemNameBuf[128] = "";
    std::string m_ContextTargetAsset = "";
    bool m_ContextTargetIsDir = false;

    void NavigateContentTo(const std::string& path);

    // Pro Viewport & Studio Settings
    bool m_ShowEditorGrid = true;
    bool m_ShowOrientationCompass = true;
    bool m_ShowViewportStats = true;
    bool m_ShowActorBillboards = true;
    float m_CameraFlySpeed = 1.0f;
    int m_CameraSpeedPreset = 4; // Camera Speed Preset [1 - 8]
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

    // Poly Haven & Sketchfab Asset Hubs & Gemini AI Blueprint System
    std::unique_ptr<PolyHavenBridge> m_PolyHaven;
    std::unique_ptr<SketchfabBridge> m_Sketchfab;
    std::unique_ptr<AssetHub> m_AssetHub;
    bool m_ShowAssetHubWindow = false;
    std::unique_ptr<GeminiBlueprintSystem> m_GeminiAI;
    std::unique_ptr<CinematicSequencer> m_CinematicSequencer;
    ScriptEngine* m_ScriptEngine = nullptr;
    char m_GeminiPromptBuffer[512] = "Create an ancient Greek boss arena with pillars, altar, and fire torches";
    char m_GeminiKeyBuffer[128] = "";
    bool m_ShowGeminiBlueprintModal = false;
    int m_GeminiGenMode = 0; // 0: Complete 3D Level (PolyHaven Auto-Builder), 1: Micro System
    bool m_GeminiClearSceneOnBuild = true;

    struct GeminiChatMessage {
        bool IsUser = true;
        std::string Text;
        std::string Timestamp;
    };
    std::vector<GeminiChatMessage> m_GeminiChatHistory;
    char m_GeminiChatInput[512] = "";
    bool m_GeminiChatScrollToBottom = true;

    // Universal 3D Model Importer (.obj, .gltf, .glb)
    bool m_ShowImportModelModal = false;
    char m_ImportModelPathBuf[512] = "";
    char m_PlayerModelPathBuf[512] = "";

    // Scene Level Serialization & Management
    bool m_ShowSceneDialog = false;
    bool m_ShowAboutDialog = false;
    char m_SceneSaveNameBuf[64] = "my_custom_level.hela";
    std::string m_StatusMessage = "";
    float m_StatusMessageTimer = 0.0f;

    // Engine Branding & Logo
    std::shared_ptr<Texture2D> m_LogoTexture;
    std::shared_ptr<Texture2D> m_SplashLogoTexture;
    std::shared_ptr<Texture2D> m_DevPhoto;
    std::vector<std::shared_ptr<Texture2D>> m_ProjectPreviewTextures;

    // Cinematic Splash Screen & Startup Branding
    bool m_ShowSplashScreen = false;
    float m_SplashScreenTimer = 3.5f;
    float m_SplashScreenTotalTime = 3.5f;
    bool m_SplashAudioTriggered = false;
    float m_SplashProgressOverride = -1.0f;
    std::string m_SplashStatusOverride;
    std::string m_SplashProjectTitle;
    bool m_StartupSplashToProjectManager = false;

    // Deferred project launch state (eliminates ImGui re-entrancy crashes)
    bool m_PendingProjectLaunch = false;
    std::string m_PendingProjectPath;
    std::string m_PendingProjectTitle;
    int m_PendingProjectFocusID = -1;
    int m_PendingTemplateIdx = -1;
    bool m_PendingIsTemplate = false;
    int m_PendingLaunchStage = 0;
    float m_PendingStageTimer = 0.0f;

    // Standalone Game Exporter (Windows & Android)
    bool m_ShowPackageGameDialog = false;
    int m_PackagePlatform = 0; // 0: Windows x64, 1: Android
    char m_PackageGameName[64] = "MyHelaGame";
    char m_PackageAuthor[64] = "Hela Studio Developer";

    // Material Asset & In-Game UI Canvas System
    bool m_ShowMaterialEditor = false;
    bool m_ShowUICanvasEditor = false;
    bool m_ShowBlueprintCanvas = false;
    bool m_ShowMotionMatchingStudio = false;
    bool m_ShowVRStudio = false;
    bool m_ShowCutsceneTimelineEditor = false;
    int m_SelectedShotIndex = 0;
    char m_CutsceneFilePathBuf[256] = "assets/sequences/aetherfall_citadel.hela_seq";
    std::shared_ptr<MaterialAsset> m_ActiveEditingMaterial = nullptr;
    char m_MaterialPathBuf[256] = "assets/materials/NewMaterial.hela_mat";
    int m_SelectedUIElementIndex = -1;
    char m_PackageStartupScene[128] = "assets/scenes/third_person_starter.hela";
    char m_PackageOutputDir[256] = "Builds";
    char m_PackageAndroidAppId[128] = "com.hela.game";
    bool m_PackagePlayIntro = true;
    bool m_PackageFullscreen = true;
    bool m_PackageGenerateInstaller = true;
    std::string m_PackageBuildStatus = "";
    bool m_PackageBuildSuccess = false;

    // Dedicated Project Manager Hub
    bool m_ShowProjectManager = false;
    bool m_ProjectManagerStartupMode = false;
    bool m_ShowProjectPreferences = false;
    int m_RebindingActionIndex = -1;
    int m_ProjectManagerTab = 1; // 0: Recent Projects, 1: New Project & Templates, 2: Engine Settings
    bool m_RuntimeLoading = false;
    std::string m_RuntimeLoadingLabel;
    char m_NewProjectNameBuf[64] = "ThirdPersonGame";
    char m_NewProjectPathBuf[512] = "assets/projects";
    std::string m_HubSelectedPath;
    std::string m_HubSelectedTitle;
    int m_HubSelectedFocus = 1;
    int m_SelectedTemplateIndex = 0; // 0: Third Person (Default), 1: First Person, 2: Blank

    // Modern High-DPI Fonts (Studio Standard)
    ImFont* m_FontRegular = nullptr;
    ImFont* m_FontBold = nullptr;
    ImFont* m_FontHeader = nullptr;
    ImFont* m_FontMono = nullptr;
    ImFont* m_FontIcons = nullptr;

    int m_LogFilterLevel = 0; // 0: All, 1: OK, 2: INFO, 3: WARN, 4: ERROR
    int m_ActiveWorkspaceTab = 0; // 0: 3D Scene, 1: Script, 2: AssetLib, 3: NodeGraph

    // Editor Modes & States
    int m_EditorMode = 0; // 0: Select, 1: Landscape, 2: Foliage, 3: Modeling, 4: Animation
    int m_RequestLeftSidebarTab = -1; // 0: Details, 1: Landscape, 2: Foliage, 4: Animation (-1 = none)
    bool m_TerrainPaintMode = false;
    int m_TerrainToolMode = 0; // 0: Sculpt (Raise/Lower), 1: Smooth, 2: Flatten, 3: Paint Material
    int m_TerrainPaintLayer = 1; // Grass, Dirt, Rock, Snow
    float m_TerrainBrushRadius = 5.0f;
    float m_TerrainBrushStrength = 2.5f;
    float m_TerrainFlattenTargetHeight = 0.0f;

    // Foliage Painter States
    bool m_FoliagePaintMode = false;
    int m_FoliageType = 0; // 0: Grass, 1: Fern/Bush, 2: Wildflowers, 3: Velvet Moss, 4: Pine Sapling
    float m_FoliageBrushRadius = 4.5f;
    int m_FoliageBrushDensity = 8;
    float m_FoliageMinScale = 0.75f;
    float m_FoliageMaxScale = 1.35f;
    bool m_FoliageUseCustomMesh = false;
    std::string m_FoliageCustomMeshPath = "assets/models/polyhaven/island_tree_01/island_tree_01_1k.gltf";
    std::string m_FoliageCustomMeshName = "Island Tree";
    PBRMaterialType m_FoliageCustomMaterial = PBRMaterialType::FloorCobblestone;
    float m_FoliageCustomBaseScale = 1.0f;
    bool m_FoliageRandomYaw = true;
    float m_FoliageStrokeCooldown = 0.0f;
    int m_SelectedMobility = 0; // 0: Static, 1: Stationary, 2: Movable
    bool m_ShowAtmospherePopup = false;

    // Scratch-style visual game logic editor.
    enum class GameBlockType : uint8_t {
        MovePlayer, TurnPlayer, JumpPlayer, Wait, Repeat,
        ShowMessage, ChangeScore, SetGoal, SpawnCube, HealPlayer, IfKeyPressed
    };
    enum class GameScriptEvent : uint8_t { GameStart, KeyPressed };
    struct GameBlock {
        GameBlockType Type = GameBlockType::MovePlayer;
        float Value = 10.0f;
        int Key = 32; // GLFW_KEY_SPACE.
        std::string Text = "Hello, world!";
        std::vector<GameBlock> Children;
    };
    struct GameScript {
        GameScriptEvent Event = GameScriptEvent::GameStart;
        int Key = 32; // GLFW_KEY_SPACE; keep the header independent of GLFW.
        std::vector<GameBlock> Blocks;
        bool Started = false;
        bool KeyWasDown = false;
        bool Running = false;
        float WaitRemaining = 0.0f;
        struct RuntimeFrame {
            std::vector<size_t> ParentPath;
            size_t Index = 0;
            int RepeatRemaining = 1;
        };
        std::vector<RuntimeFrame> Execution;
    };
    GLFWwindow* m_Window = nullptr;
    int m_SavedWindowX = 50;
    int m_SavedWindowY = 50;
    int m_SavedWindowW = 1280;
    int m_SavedWindowH = 720;
    bool m_SavedWindowMaximized = true;
    bool m_ShowBlockCoding = false;
    bool m_BlockSelectTabNext = false;
    bool m_BlockWasPlaying = false;
    int m_ActiveBlockScript = 0;
    std::vector<size_t> m_SelectedBlockPath;
    std::vector<GameScript> m_GameScripts;
    std::string m_BlockProgramsLoadedFor;
    int m_BlockScore = 0;
    std::string m_BlockRunStatus = "Ready";

    void ApplyStudioTheme();
    void ApplyGodotStudioTheme() { ApplyStudioTheme(); }
    void ApplyOneUITheme() { ApplyStudioTheme(); }
    void DrawMainMenuBar(Renderer3D& renderer, Camera3D& camera, Scene* scene = nullptr);
    void DrawModeToolRail();
    void DrawBlockCodingWindow(Scene* scene);
    void UpdateGameScripts(float deltaTime, Scene* scene, Camera3D& camera, Renderer3D& renderer);
    void LoadGameScripts(const Scene* scene);
    bool SaveGameScripts(const Scene* scene) const;
    void DrawLeftSidebar(Scene* scene, Renderer3D& renderer, Camera3D& camera, float deltaTime, AudioEngine* audio = nullptr);
    void DrawLeftSidebarContent(Scene* scene, Renderer3D& renderer, Camera3D& camera, float deltaTime, AudioEngine* audio = nullptr);
    void DrawRightSidebar(Scene* scene, Camera3D& camera, float deltaTime, Renderer3D* renderer = nullptr);
    void DrawOutlinerContent(Scene* scene, Camera3D& camera, float deltaTime, Renderer3D* renderer = nullptr);
    void DrawLayoutSplitters(float windowW, float windowH);
    void DrawGeminiSideChat(Scene* scene, Camera3D& camera);
    void DrawPolyHavenSideHub(Scene* scene, Camera3D& camera);
    void DrawBottomStatusBar(Scene* scene, float deltaTime);
    void DrawContentDrawer(Scene* scene, Camera3D& camera, float deltaTime, AudioEngine* audio = nullptr);
    void DrawContentBrowser(Scene* scene, const Camera3D& camera);
    void DrawContentModals(Scene* scene);
    void DrawViewportToolbar(float vx, float vy, float vw, float vh, Camera3D& camera, Scene* scene);
    void DrawViewportOrientationCompass(float vx, float vy, float vw, float vh, const Camera3D& camera);
    void DrawEditorGrid(float vx, float vy, float vw, float vh, const Camera3D& camera);
    void DrawViewportActorBillboards(float vx, float vy, float vw, float vh, const Camera3D& camera, Scene* scene);
    void DrawViewportMotionMatchingTrajectory(float vx, float vy, float vw, float vh, const Camera3D& camera, Renderer3D& renderer);
    void DrawViewportUICanvases(float vx, float vy, float vw, float vh, Scene* scene, float deltaTime);
    void DrawViewportDropTarget(float vx, float vy, float vw, float vh, const Camera3D& camera, Scene* scene);
    void DrawMaterialEditorTab(Scene* scene);
    void DrawUICanvasEditorTab(Scene* scene);
    void DrawBlueprintCanvasWindow(Scene* scene, AudioEngine* audio = nullptr, ParticleSystem* particles = nullptr);
    void DrawCutsceneTimelineEditor(Camera3D& camera, Renderer3D& renderer, Scene* scene, float deltaTime);
    void DrawMotionMatchingStudio(Renderer3D& renderer, Camera3D& camera, Scene* scene = nullptr);
    void DrawVRStudio(Renderer3D& renderer, Camera3D& camera);
    void DrawAssetHubWindow(Scene* scene, Camera3D& camera, AudioEngine* audio = nullptr, float deltaTime = 0.016f);
    void DrawQuickAddMenu(Scene* scene, const Camera3D& camera);
    void DrawHUD(Renderer3D& renderer, Camera3D& camera, Scene* scene = nullptr);
    void DrawSceneDialog(Scene* scene);
    void DrawOptionsMenu(Renderer3D& renderer, AudioEngine* audio, Camera3D& camera);
    void DrawImportModelDialog(Scene* scene, const Camera3D& camera);
    void DrawAboutDialog();
    void DrawProjectManager(Scene* scene, Renderer3D* renderer, Camera3D& camera);
    void DrawProjectPreferencesDialog(Renderer3D& renderer);
    void DrawPackageGameDialog(Scene* scene);
    bool ExecutePackageWindows(Scene* scene);
    bool ExecutePackageAndroid(Scene* scene);

public:
    void DrawSplashScreen(float deltaTime, AudioEngine* audio = nullptr);
    void RememberProjectPath(const std::string& scenePath);
    EditorLayer() = default;
    ~EditorLayer() = default;

    bool Initialize(GLFWwindow* window);
    void BeginFrame();
    void RenderUI(Renderer3D& renderer, Camera3D& camera, float deltaTime, AudioEngine* audio = nullptr, Scene* scene = nullptr);
    void EndFrame();
    void Shutdown();

    void AddLog(const std::string& level, const std::string& text, const ImVec4& color = ImVec4(0.9f, 0.95f, 1.0f, 1.0f));

    void ToggleVisibility() noexcept { m_Visible = !m_Visible; }
    void ToggleFullscreen();
    [[nodiscard]] bool IsFullscreen() const noexcept;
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

        // Auto-scale default proportions on first boot / monitor resolution discovery
        if (!m_LayoutInitialized && windowWidth > 0.0f && windowHeight > 0.0f) {
            m_LeftDockWidth = std::clamp(windowWidth * 0.22f, 220.0f, 440.0f);
            m_RightDockWidth = std::clamp(windowWidth * 0.19f, 200.0f, 380.0f);
            m_ContentDrawerHeight = std::clamp(windowHeight * 0.30f, 180.0f, 380.0f);
            m_LayoutInitialized = true;
        }

        // Active dock dimensions based on visibility and pop-out state
        float actualLeftW = (m_ShowLeftSidebar && !m_DetailsFloating) ? m_LeftDockWidth : 0.0f;
        float actualRightW = (m_ShowRightSidebar && !m_OutlinerFloating) ? m_RightDockWidth : 0.0f;

        // Ensure docks don't crush the viewport on lower resolutions (keep minimum 200px or 30% width)
        float maxAvailableForDocks = std::max(windowWidth - 200.0f, 100.0f);
        if (actualLeftW + actualRightW > maxAvailableForDocks) {
            float scale = maxAvailableForDocks / (actualLeftW + actualRightW);
            actualLeftW *= scale;
            actualRightW *= scale;
        }

        const float workspaceHeight = std::max(windowHeight - topBarH - botBarH, 100.0f);
        const float drawerMax = workspaceHeight * 0.75f;
        const float drawerMin = 90.0f;
        m_ContentDrawerHeight = std::clamp(m_ContentDrawerHeight, drawerMin, drawerMax);
        const float actualDrawerH = (m_ShowContentDrawer && !m_ContentBrowserFloating) ? m_ContentDrawerHeight : 0.0f;
        const float viewportHeight = std::max(workspaceHeight - actualDrawerH, 60.0f);

        m_ViewportX = actualLeftW;
        m_ViewportY = topBarH;
        m_ViewportW = std::max(windowWidth - actualLeftW - actualRightW, 60.0f);
        m_ViewportH = viewportHeight;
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

    void SetMainMenu(bool show) noexcept { m_ShowMainMenu = show; }
    [[nodiscard]] bool IsMainMenuOpen() const noexcept { return m_ShowMainMenu; }
    void ToggleMainMenu() noexcept { m_ShowMainMenu = !m_ShowMainMenu; }

    [[nodiscard]] int GetTargetFPS() const noexcept { return m_TargetFPS; }
    void SetTargetFPS(int fps) noexcept { m_TargetFPS = fps; }
    [[nodiscard]] bool GetVSync() const noexcept { return m_VSyncSetting; }

    [[nodiscard]] bool IsMuteInEditor() const noexcept { return m_MuteInEditor; }
    void SetMuteInEditor(bool mute) noexcept { m_MuteInEditor = mute; }

    void SetStandaloneMode(bool standalone, const std::string& title = "") {
        m_StandaloneGameMode = standalone;
        if (!title.empty()) m_StandaloneGameTitle = title;
    }
    [[nodiscard]] bool IsStandaloneMode() const noexcept { return m_StandaloneGameMode; }

    void OpenProjectManager(bool startupMode = false);
    void CloseProjectManager();
    [[nodiscard]] bool IsProjectManagerOpen() const noexcept { return m_ShowProjectManager; }
    void OpenProjectPreferences() noexcept { m_ShowProjectPreferences = true; }
    void CloseProjectPreferences() noexcept { m_ShowProjectPreferences = false; }
    void ToggleProjectPreferences() noexcept { m_ShowProjectPreferences = !m_ShowProjectPreferences; }
    [[nodiscard]] bool IsProjectPreferencesOpen() const noexcept { return m_ShowProjectPreferences; }
    void SaveCurrentScene(Scene* scene);
    void SetRuntimeLoading(bool loading, const std::string& label = {}) {
        m_RuntimeLoading = loading;
        m_RuntimeLoadingLabel = label;
    }
    void OpenSplashScreen(const std::string& projectTitle = "", float duration = 2.5f) noexcept {
        m_ShowSplashScreen = true;
        m_SplashScreenTotalTime = duration > 0.0f ? duration : 2.5f;
        m_SplashScreenTimer = m_SplashScreenTotalTime;
        m_SplashAudioTriggered = false;
        m_SplashProgressOverride = -1.0f;
        m_SplashStatusOverride.clear();
        m_SplashProjectTitle = projectTitle;
    }
    void SetSplashProgress(float progress, const std::string& status = "") noexcept {
        m_ShowSplashScreen = true;
        m_SplashProgressOverride = std::clamp(progress, 0.0f, 1.0f);
        if (!status.empty()) m_SplashStatusOverride = status;
    }
    void SetSplashProjectTitle(const std::string& title) {
        m_SplashProjectTitle = title;
    }
    void CloseSplashScreen() noexcept {
        m_ShowSplashScreen = false;
        m_SplashProgressOverride = -1.0f;
        m_SplashStatusOverride.clear();
        m_SplashProjectTitle.clear();
    }
    [[nodiscard]] bool IsSplashScreenActive() const noexcept { return m_ShowSplashScreen; }
    void SetStartupSplashToProjectManager(bool enable) noexcept { m_StartupSplashToProjectManager = enable; }
    [[nodiscard]] bool HasPendingProjectLaunch() const noexcept { return m_PendingProjectLaunch; }

    void QueueProjectLaunch(const std::string& path, const std::string& title, int focusID = -1);
    void QueueTemplateLaunch(int templateIdx, const std::string& projectName, const std::string& fullPath);
    void ProcessPendingProjectLaunch(Scene* scene, Renderer3D* renderer, Camera3D& camera, std::function<void()> initRuntimeCallback);

    void SetEditorMode(int mode);
    [[nodiscard]] int GetEditorMode() const noexcept { return m_EditorMode; }

    [[nodiscard]] bool IsLeftSidebarOpen() const noexcept { return m_ShowLeftSidebar; }
    void SetLeftSidebarOpen(bool open) noexcept { m_ShowLeftSidebar = open; }
    [[nodiscard]] bool IsRightSidebarOpen() const noexcept { return m_ShowRightSidebar; }
    void SetRightSidebarOpen(bool open) noexcept { m_ShowRightSidebar = open; }
    [[nodiscard]] bool IsOutlinerFloating() const noexcept { return m_OutlinerFloating; }
    void SetOutlinerFloating(bool floating) noexcept { m_OutlinerFloating = floating; }
    [[nodiscard]] bool IsDetailsFloating() const noexcept { return m_DetailsFloating; }
    void SetDetailsFloating(bool floating) noexcept { m_DetailsFloating = floating; }
    [[nodiscard]] bool IsContentBrowserFloating() const noexcept { return m_ContentBrowserFloating; }
    void SetContentBrowserFloating(bool floating) noexcept { m_ContentBrowserFloating = floating; }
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
        // Smooth exponential speed progression per scroll notch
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
    [[nodiscard]] SketchfabBridge* GetSketchfab() noexcept { return m_Sketchfab.get(); }
    [[nodiscard]] AssetHub* GetAssetHub() noexcept { return m_AssetHub.get(); }
    [[nodiscard]] GeminiBlueprintSystem* GetGeminiAI() noexcept { return m_GeminiAI.get(); }
    [[nodiscard]] CinematicSequencer* GetCinematicSequencer() noexcept { return m_CinematicSequencer.get(); }
    [[nodiscard]] ScriptEngine* GetScriptEngine() noexcept { return m_ScriptEngine; }
    void SetScriptEngine(ScriptEngine* scriptEngine) noexcept { m_ScriptEngine = scriptEngine; }
    void SetSelectedEntityID(uint32_t id) noexcept { m_SelectedEntityID = id; }

    void DuplicateEntity(Scene* scene);
    void FocusOnEntity(Scene* scene, Camera3D& camera);

    void SaveEngineSettings(const std::string& path = "hela_settings.ini");
    void LoadEngineSettings(const std::string& path = "hela_settings.ini", Renderer3D* renderer = nullptr, AudioEngine* audio = nullptr, Camera3D* camera = nullptr);

    void ShowStatusMessage(const std::string& msg) { m_StatusMessage = msg; m_StatusMessageTimer = 3.5f; }
};

} // namespace Hela
