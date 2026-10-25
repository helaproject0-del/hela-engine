#pragma once

#include <string>
#include <vector>
#include <memory>
#include "../Renderer/Renderer.h"
#include "../Renderer/Camera.h"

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
    bool m_Visible = true;
    bool m_ShowProfiler = true;
    bool m_ShowOutliner = true;
    bool m_ShowDetails = true;
    bool m_ShowConsole = true;

    SelectedActorType m_SelectedActor = SelectedActorType::CyberRelic;
    uint32_t m_SelectedEntityID = 4; // Defaults to Cyber Relic
    char m_EntitySearchFilter[64] = "";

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

    void ApplyUnrealEngineTheme();
    void DrawMainMenuBar(Renderer3D& renderer, Camera3D& camera, Scene* scene = nullptr);
    void DrawToolbar(Scene* scene, Camera3D& camera);
    void DrawWorldOutliner(Scene* scene = nullptr);
    void DrawDetailsPanel(Scene* scene, Renderer3D& renderer, Camera3D& camera, AudioEngine* audio);
    void DrawConsoleAndProfiler(float deltaTime);
    void DrawHUD(Renderer3D& renderer, const Camera3D& camera, Scene* scene = nullptr);

public:
    EditorLayer() = default;
    ~EditorLayer() = default;

    bool Initialize(GLFWwindow* window);
    void BeginFrame();
    void RenderUI(Renderer3D& renderer, Camera3D& camera, float deltaTime, AudioEngine* audio = nullptr, Scene* scene = nullptr);
    void EndFrame();
    void Shutdown();

    void ToggleVisibility() { m_Visible = !m_Visible; }
    [[nodiscard]] bool IsVisible() const noexcept { return m_Visible; }

    [[nodiscard]] float GetWindStrength() const noexcept { return m_CustomWindStrength; }
    [[nodiscard]] bool AreBraziersLit() const noexcept { return m_BrazierFiresEnabled; }
};

} // namespace Hela
