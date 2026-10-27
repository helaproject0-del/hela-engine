#pragma once

#include <vector>
#include <string>
#include <memory>
#include <unordered_map>
#include "Components.h"
#include "Entity.h"

namespace Hela {

class Renderer3D;
class Camera3D;

enum class SceneState {
    Edit,
    Play,
    Pause
};

struct EntityRecord {
    uint32_t ID = 0;
    TagComponent Tag;
    TransformComponent Transform;
    bool HasMesh = false;
    MeshComponent Mesh;
    bool HasPointLight = false;
    PointLightComponent PointLight;
    bool HasInteractive = false;
    InteractiveComponent Interactive;
};

class Scene {
private:
    uint32_t m_NextEntityID = 1;
    std::vector<EntityRecord> m_Entities;
    SceneState m_State = SceneState::Edit;

    // Interaction & Animation timers
    float m_GlobalRotation = 0.0f;
    float m_FlameFlickerTimer = 0.0f;
    bool m_RelicCarried = false;
    Vec3 m_RelicOrbitPos = {0.0f, 1.4f, 0.0f};
    float m_RelicOrbitAngle = 0.0f;
    std::string m_CurrentScenePath = "assets/scenes/courtyard_benchmark.hela";

public:
    EntityRecord* FindRecord(uint32_t id);
    const EntityRecord* FindRecord(uint32_t id) const;

    Scene() = default;
    ~Scene() = default;

    Entity CreateEntity(const std::string& name = "Empty Actor");
    void DestroyEntity(Entity entity);
    Entity GetEntity(uint32_t id);

    [[nodiscard]] const std::vector<EntityRecord>& GetEntities() const noexcept { return m_Entities; }
    [[nodiscard]] std::vector<EntityRecord>& GetEntities() noexcept { return m_Entities; }

    [[nodiscard]] SceneState GetState() const noexcept { return m_State; }
    void SetState(SceneState state) noexcept { m_State = state; }
    [[nodiscard]] bool IsPlaying() const noexcept { return m_State == SceneState::Play; }
    [[nodiscard]] bool IsEditing() const noexcept { return m_State == SceneState::Edit; }

    void OnUpdate(float deltaTime, const Camera3D& camera);
    void RenderScene(Renderer3D& renderer, unsigned int shaderProgram, bool isShadowPass);

    // Scene Templates & Serialization
    void Clear();
    void CreateDefaultCourtyardScene();
    void CreateEmptySandboxScene();
    void CreateMonolithSanctuaryScene();
    void CreateActionRPGTemplate();
    void CreateArchVizShowcaseTemplate();
    void CreateFirstPersonDungeonTemplate();

    [[nodiscard]] const std::string& GetCurrentScenePath() const noexcept { return m_CurrentScenePath; }
    void SetCurrentScenePath(const std::string& path) { m_CurrentScenePath = path; }

    // Interaction Queries & Triggers
    [[nodiscard]] bool IsRelicCarried() const noexcept { return m_RelicCarried; }
    void SetRelicCarried(bool carried) noexcept { m_RelicCarried = carried; }
    [[nodiscard]] Vec3 GetRelicPosition() const noexcept { return m_RelicOrbitPos; }

    friend class Entity;
};

} // namespace Hela
