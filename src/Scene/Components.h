#pragma once

#include <string>
#include "../Math/HelaMath.h"

namespace Hela {

enum class PBRMaterialType {
    FloorCobblestone,
    RelicCyberGold,
    PillarMarble,
    TeakWood
};

enum class MeshShape {
    None,
    Cube,
    Cylinder,
    Sphere,
    CustomModel
};

struct TagComponent {
    std::string Tag = "Entity";
    bool Active = true;

    TagComponent() = default;
    TagComponent(const std::string& tag) : Tag(tag) {}
};

struct TransformComponent {
    Vec3 Position = {0.0f, 0.0f, 0.0f};
    Vec3 Rotation = {0.0f, 0.0f, 0.0f}; // Euler angles in degrees (Pitch, Yaw, Roll)
    Vec3 Scale = {1.0f, 1.0f, 1.0f};

    TransformComponent() = default;
    TransformComponent(const Vec3& pos) : Position(pos) {}
    TransformComponent(const Vec3& pos, const Vec3& rot, const Vec3& scale)
        : Position(pos), Rotation(rot), Scale(scale) {}

    [[nodiscard]] Mat4 GetTransform() const {
        return Mat4::Translation(Position) *
               Mat4::RotateY(ToRadians(Rotation.y)) *
               Mat4::RotateX(ToRadians(Rotation.x)) *
               Mat4::RotateZ(ToRadians(Rotation.z)) *
               Mat4::Scale(Scale);
    }
};

struct MeshComponent {
    MeshShape Shape = MeshShape::Cube;
    PBRMaterialType MaterialType = PBRMaterialType::FloorCobblestone;
    float Metallic = 0.0f;
    float Roughness = 0.5f;
    float AO = 1.0f;
    float Emissive = 0.0f;
    bool UseTriplanar = true;
    float TriplanarScale = 1.0f;
    bool CastsShadow = true;
    std::string ModelPath = "";

    MeshComponent() = default;
    MeshComponent(MeshShape shape, PBRMaterialType mat, bool triplanar = true, float triScale = 1.0f)
        : Shape(shape), MaterialType(mat), UseTriplanar(triplanar), TriplanarScale(triScale) {}
    MeshComponent(const std::string& modelPath, PBRMaterialType mat)
        : Shape(MeshShape::CustomModel), MaterialType(mat), ModelPath(modelPath), UseTriplanar(false) {}
};

struct PointLightComponent {
    Vec3 Color = {1.0f, 1.0f, 1.0f};
    float Intensity = 1.5f;
    float Radius = 10.0f;
    bool Flickers = false;
    float FlickerSpeed = 8.0f;

    PointLightComponent() = default;
    PointLightComponent(const Vec3& color, float intensity, float radius, bool flickers = false, float flickerSpeed = 8.0f)
        : Color(color), Intensity(intensity), Radius(radius), Flickers(flickers), FlickerSpeed(flickerSpeed) {}
};

enum class InteractiveType {
    None,
    Brazier,
    CyberRelic,
    DestructibleUrn,
    TargetDummy
};

enum class TriggerAction {
    None,
    AwakenBoss,
    LockGate,
    PickupSword,
    HealHero,
    VictoryGate
};

struct TriggerVolumeComponent {
    TriggerAction Action = TriggerAction::None;
    Vec3 Center = {0.0f, 0.0f, 0.0f};
    Vec3 Extents = {2.0f, 2.0f, 2.0f}; // Half-extents for AABB trigger zone
    bool TriggerOnce = true;
    bool HasTriggered = false;
    std::string EventMessage = "";
    float Cooldown = 0.0f;
    float CooldownTimer = 0.0f;

    TriggerVolumeComponent() = default;
    TriggerVolumeComponent(TriggerAction action, const Vec3& center, const Vec3& extents, bool triggerOnce = true, const std::string& message = "")
        : Action(action), Center(center), Extents(extents), TriggerOnce(triggerOnce), EventMessage(message) {}

    [[nodiscard]] bool Contains(const Vec3& point) const noexcept {
        return (point.x >= Center.x - Extents.x && point.x <= Center.x + Extents.x &&
                point.y >= Center.y - Extents.y && point.y <= Center.y + Extents.y &&
                point.z >= Center.z - Extents.z && point.z <= Center.z + Extents.z);
    }
};

struct InteractiveComponent {
    InteractiveType Type = InteractiveType::None;
    int Index = 0; // 0..3 for braziers
    bool IsLit = true;
    bool IsCarried = false;
    float Health = 100.0f;
    float MaxHealth = 100.0f;
    std::string PromptText;

    InteractiveComponent() = default;
    InteractiveComponent(InteractiveType type, int index = 0, bool lit = true, float hp = 100.0f)
        : Type(type), Index(index), IsLit(lit), Health(hp), MaxHealth(hp) {}
};

enum class PhysicsColliderType {
    Box,
    Sphere,
    Capsule,
    Plane,
    Terrain
};

struct RigidBodyComponent {
    bool IsDynamic = true;
    PhysicsColliderType Collider = PhysicsColliderType::Box;
    float Mass = 1.0f;
    float Restitution = 0.35f;
    float Friction = 0.55f;
    Vec3 BoxExtents = {0.5f, 0.5f, 0.5f};
    float SphereRadius = 0.5f;
    Vec3 LinearVelocity = {0.0f, 0.0f, 0.0f};

    RigidBodyComponent() = default;
    RigidBodyComponent(bool isDynamic, PhysicsColliderType collider, float mass = 1.0f, float restitution = 0.35f)
        : IsDynamic(isDynamic), Collider(collider), Mass(mass), Restitution(restitution) {}
};

struct TerrainComponent {
    bool Enabled = true;
    int Resolution = 128;
    float WorldSize = 160.0f;
    float HeightScale = 18.0f;
    std::string HeightmapPath = "";

    TerrainComponent() = default;
    TerrainComponent(int res, float size, float scale)
        : Resolution(res), WorldSize(size), HeightScale(scale) {}
};

struct AnimationComponent {
    std::string ActiveClip = "Hero_Idle";
    float PlaybackSpeed = 1.0f;
    bool Loop = true;
    bool Playing = true;

    AnimationComponent() = default;
    AnimationComponent(const std::string& clip, float speed = 1.0f, bool loop = true)
        : ActiveClip(clip), PlaybackSpeed(speed), Loop(loop) {}
};

} // namespace Hela
