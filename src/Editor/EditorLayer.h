#pragma once

#include <string>
#include <vector>
#include <memory>
#include "../Renderer/Renderer.h"
#include "../Renderer/Camera.h"
#include "Gizmo.h"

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

    // Scene Level Serialization & Management
    bool m_ShowSceneDialog = false;
    char m_SceneSaveNameBuf[64] = "my_custom_level.hela";
    std::string m_StatusMessage = "";
    float m_StatusMessageTimer = 0.0f;

    void ApplyUnrealEngineTheme();
    void DrawMainMenuBar(Renderer3D& renderer, Camera3D& camera, Scene* scene = nullptr);
    void DrawLeftSidebar(Scene* scene, float deltaTime);
    void DrawRightSidebar(Scene* scene, Renderer3D& renderer, Camera3D& camera, AudioEngine* audio);
    void DrawBottomStatusBar(Scene* scene, float deltaTime);
    void DrawHUD(Renderer3D& renderer, const Camera3D& camera, Scene* scene = nullptr);
    void DrawSceneDialog(Scene* scene);

public:
    EditorLayer() = default;
    ~EditorLayer() = default;

    bool Initialize(GLFWwindow* window);
    void BeginFrame();
    void RenderUI(Renderer3D& renderer, Camera3D& camera, float deltaTime, AudioEngine* audio = nullptr, Scene* scene = nullptr);
    void EndFrame();
    void Shutdown();

    void ToggleVisibility() noexcept { m_Visible = !m_Visible; }
    void SetVisible(bool vis) noexcept { m_Visible = vis; }
    [[nodiscard]] bool IsVisible() const noexcept { return m_Visible; }

    [[nodiscard]] float GetWindStrength() const noexcept { return m_CustomWindStrength; }
    [[nodiscard]] bool AreBraziersLit() const noexcept { return m_BrazierFiresEnabled; }

    [[nodiscard]] Gizmo& GetGizmo() noexcept { return m_Gizmo; }
    [[nodiscard]] const Gizmo& GetGizmo() const noexcept { return m_Gizmo; }
    [[nodiscard]] uint32_t GetSelectedEntityID() const noexcept { return m_SelectedEntityID; }
    void SetSelectedEntityID(uint32_t id) noexcept { m_SelectedEntityID = id; }

    void ShowStatusMessage(const std::string& msg) { m_StatusMessage = msg; m_StatusMessageTimer = 3.5f; }
};

} // namespace Hela
