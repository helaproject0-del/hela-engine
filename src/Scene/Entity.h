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

public:
    Entity() = default;
    Entity(uint32_t id, Scene* scene) : m_ID(id), m_Scene(scene) {}

    [[nodiscard]] uint32_t GetID() const noexcept { return m_ID; }
    [[nodiscard]] bool IsValid() const noexcept { return m_ID != 0 && m_Scene != nullptr; }

    [[nodiscard]] bool operator==(const Entity& other) const noexcept {
        return m_ID == other.m_ID && m_Scene == other.m_Scene;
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
};

} // namespace Hela
