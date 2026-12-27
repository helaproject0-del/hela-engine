#pragma once

#include <cstdint>
#include <string>
#include "Components.h"

namespace Hela {

class Scene;

class Entity {
private:
    uint32_t m_ID = 0;
    Scene* m_Scene = nullptr;
    uint32_t m_Generation = 0; // Scene generation at creation; stale after Scene::Clear()

public:
    Entity() = default;
    Entity(uint32_t id, Scene* scene); // defined in Scene.cpp (captures scene generation)

    [[nodiscard]] uint32_t GetID() const noexcept { return m_ID; }
    // True only if the entity still exists in the same scene generation (stale handles are rejected).
    [[nodiscard]] bool IsValid() const noexcept;

    [[nodiscard]] bool operator==(const Entity& other) const noexcept {
        return m_ID == other.m_ID && m_Scene == other.m_Scene && m_Generation == other.m_Generation;
    }

    [[nodiscard]] bool operator!=(const Entity& other) const noexcept {
        return !(*this == other);
    }

    explicit operator bool() const noexcept {
        return IsValid();
    }

    // Component accessors implemented via Scene
    TagComponent& GetTag();
    const TagComponent& GetTag() const;

    TransformComponent& GetTransform();
    const TransformComponent& GetTransform() const;

    bool HasMesh() const;
    MeshComponent& GetMesh();
    const MeshComponent& GetMesh() const;
    void AddMesh(const MeshComponent& mesh);

    bool HasSkeletalMesh() const;
    SkeletalMeshComponent& GetSkeletalMesh();
    const SkeletalMeshComponent& GetSkeletalMesh() const;
    void AddSkeletalMesh(const SkeletalMeshComponent& skel);
    void RemoveSkeletalMesh();

    bool HasPointLight() const;
    PointLightComponent& GetPointLight();
    const PointLightComponent& GetPointLight() const;
    void AddPointLight(const PointLightComponent& light);

    bool HasInteractive() const;
    InteractiveComponent& GetInteractive();
    const InteractiveComponent& GetInteractive() const;
    void AddInteractive(const InteractiveComponent& interactive);

    bool HasTriggerVolume() const;
    TriggerVolumeComponent& GetTriggerVolume();
    const TriggerVolumeComponent& GetTriggerVolume() const;
    void AddTriggerVolume(const TriggerVolumeComponent& trigger);

    bool HasRigidBody() const;
    RigidBodyComponent& GetRigidBody();
    const RigidBodyComponent& GetRigidBody() const;
    void AddRigidBody(const RigidBodyComponent& rb);

    bool HasCollider() const;
    ColliderComponent& GetCollider();
    const ColliderComponent& GetCollider() const;
    void AddCollider(const ColliderComponent& col);
    void RemoveCollider();
    void FitColliderToMesh();

    bool HasScript() const;
    ScriptComponent& GetScript();
    const ScriptComponent& GetScript() const;
    void AddScript(const ScriptComponent& script);
    void RemoveScript();

    bool HasAudioSource() const;
    AudioSourceComponent& GetAudioSource();
    const AudioSourceComponent& GetAudioSource() const;
    void AddAudioSource(const AudioSourceComponent& audio);
    void RemoveAudioSource();

    bool HasCamera() const;
    CameraComponent& GetCamera();
    const CameraComponent& GetCamera() const;
    void AddCamera(const CameraComponent& cam);
    void RemoveCamera();

    bool HasUICanvas() const;
    UICanvasComponent& GetUICanvas();
    const UICanvasComponent& GetUICanvas() const;
    void AddUICanvas(const UICanvasComponent& canvas);
    void RemoveUICanvas();

    bool HasVisualFlow() const;
    VisualFlowComponent& GetVisualFlow();
    const VisualFlowComponent& GetVisualFlow() const;
    void AddVisualFlow(const VisualFlowComponent& flow);
    void RemoveVisualFlow();

    bool HasInventory() const;
    InventoryComponent& GetInventory();
    const InventoryComponent& GetInventory() const;
    void AddInventory(const InventoryComponent& inv);
    void RemoveInventory();

    bool HasAIController() const;
    AIControllerComponent& GetAIController();
    const AIControllerComponent& GetAIController() const;
    void AddAIController(const AIControllerComponent& ai = AIControllerComponent());
    void RemoveAIController();

    bool HasPostProcessVolume() const;
    PostProcessVolumeComponent& GetPostProcessVolume();
    const PostProcessVolumeComponent& GetPostProcessVolume() const;
    void AddPostProcessVolume(const PostProcessVolumeComponent& pp = PostProcessVolumeComponent());
    void RemovePostProcessVolume();

    bool HasParticleEmitter() const;
    ParticleEmitterComponent& GetParticleEmitter();
    const ParticleEmitterComponent& GetParticleEmitter() const;
    void AddParticleEmitter(const ParticleEmitterComponent& pe = ParticleEmitterComponent());
    void RemoveParticleEmitter();

    bool HasGaussianSplat() const;
    GaussianSplatComponent& GetGaussianSplat();
    const GaussianSplatComponent& GetGaussianSplat() const;
    void AddGaussianSplat(const GaussianSplatComponent& splat = GaussianSplatComponent());
    void RemoveGaussianSplat();

    bool HasSurfelModel() const;
    SurfelComponent& GetSurfelModel();
    const SurfelComponent& GetSurfelModel() const;
    void AddSurfelModel(const SurfelComponent& comp = SurfelComponent());
    void RemoveSurfelModel();

    bool HasDecal() const;
    DecalComponent& GetDecal();
    const DecalComponent& GetDecal() const;
    void AddDecal(const DecalComponent& decal = DecalComponent());
    void RemoveDecal();

    bool HasDestructible() const;
    DestructibleComponent& GetDestructible();
    const DestructibleComponent& GetDestructible() const;
    void AddDestructible(const DestructibleComponent& comp = DestructibleComponent());
    void RemoveDestructible();

    bool HasDebris() const;
    DebrisComponent& GetDebris();
    const DebrisComponent& GetDebris() const;
    void AddDebris(const DebrisComponent& comp = DebrisComponent());
    void RemoveDebris();

    bool HasLipSync() const;
    LipSyncComponent& GetLipSync();
    const LipSyncComponent& GetLipSync() const;
    void AddLipSync(const LipSyncComponent& comp = LipSyncComponent());
    void RemoveLipSync();

    bool HasRibbonTrail() const;
    RibbonTrailComponent& GetRibbonTrail();
    const RibbonTrailComponent& GetRibbonTrail() const;
    void AddRibbonTrail(const RibbonTrailComponent& comp = RibbonTrailComponent());
    void RemoveRibbonTrail();
};

} // namespace Hela
