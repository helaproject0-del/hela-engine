#pragma once

#include <vector>

#include <string>
#include "../Math/HelaMath.h"
#include "../UI/Canvas.h"
#include "../Scripting/VisualFlow.h"
#include "../AI/BehaviorTree.h"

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

    void SetFromMatrix(const Mat4& mat) noexcept {
        Position = { mat.m[12], mat.m[13], mat.m[14] };

        Vec3 col0 = { mat.m[0], mat.m[1], mat.m[2] };
        Vec3 col1 = { mat.m[4], mat.m[5], mat.m[6] };
        Vec3 col2 = { mat.m[8], mat.m[9], mat.m[10] };

        float sx = col0.Length();
        float sy = col1.Length();
        float sz = col2.Length();
        Scale = { sx > 1e-6f ? sx : 1.0f, sy > 1e-6f ? sy : 1.0f, sz > 1e-6f ? sz : 1.0f };

        if (sx > 1e-6f) col0 = col0 / sx;
        if (sy > 1e-6f) col1 = col1 / sy;
        if (sz > 1e-6f) col2 = col2 / sz;

        // Decompose R = RotateY(y) * RotateX(x) * RotateZ(z)
        float sinX = -col2.y;
        float pitchRad = std::asin(sinX < -1.0f ? -1.0f : (sinX > 1.0f ? 1.0f : sinX));
        float yawRad = 0.0f;
        float rollRad = 0.0f;

        if (std::abs(sinX) < 0.9999f) {
            yawRad  = std::atan2(col2.x, col2.z);
            rollRad = std::atan2(col0.y, col1.y);
        } else {
            yawRad  = std::atan2(-col0.z, col0.x);
            rollRad = 0.0f;
        }

        Rotation = { ToDegrees(pitchRad), ToDegrees(yawRad), ToDegrees(rollRad) };
    }
};

struct MeshComponent {
    MeshShape Shape = MeshShape::Cube;
    PBRMaterialType MaterialType = PBRMaterialType::FloorCobblestone;
    Vec3 BaseColor = {1.0f, 1.0f, 1.0f};
    float Metallic = 0.0f;
    float Roughness = 0.5f;
    float AO = 1.0f;
    float Emissive = 0.0f;
    Vec2 UVScale = {1.0f, 1.0f};
    bool UseTriplanar = true;
    float TriplanarScale = 1.0f;
    bool CastsShadow = true;
    std::string ModelPath = "";
    std::string AlbedoTexturePath = "";
    std::string NormalTexturePath = "";
    std::string RoughnessTexturePath = "";
    std::string MaterialAssetPath = "";

    MeshComponent() = default;
    MeshComponent(MeshShape shape, PBRMaterialType mat, bool triplanar = true, float triScale = 1.0f)
        : Shape(shape), MaterialType(mat), UseTriplanar(triplanar), TriplanarScale(triScale) {}
    MeshComponent(MeshShape shape, const std::string& matAssetPath, bool triplanar = true, float triScale = 1.0f)
        : Shape(shape), MaterialAssetPath(matAssetPath), UseTriplanar(triplanar), TriplanarScale(triScale) {}
    MeshComponent(const std::string& modelPath, PBRMaterialType mat)
        : Shape(MeshShape::CustomModel), MaterialType(mat), ModelPath(modelPath), UseTriplanar(false) {}
    MeshComponent(const std::string& modelPath, const std::string& matAssetPath)
        : Shape(MeshShape::CustomModel), ModelPath(modelPath), MaterialAssetPath(matAssetPath), UseTriplanar(false) {}

    [[nodiscard]] std::string GetEffectiveMaterialPath() const {
        if (!MaterialAssetPath.empty()) return MaterialAssetPath;
        switch (MaterialType) {
            case PBRMaterialType::RelicCyberGold: return "assets/materials/cyber_gold.hela_mat";
            case PBRMaterialType::PillarMarble:   return "assets/materials/marble.hela_mat";
            case PBRMaterialType::TeakWood:       return "assets/materials/teak_wood.hela_mat";
            case PBRMaterialType::FloorCobblestone:
            default:                              return "assets/materials/cobblestone.hela_mat";
        }
    }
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
    Generic,            // Custom generic interactable (switches, buttons, doors, chests)
    Door,
    Chest,
    Switch,
    PickupItem,
    Destructible,
    Brazier,            // Legacy demo support
    CyberRelic,
    DestructibleUrn,
    TargetDummy
};

enum class TriggerAction {
    None,
    ShowNotification,   // Generic onscreen HUD message
    LoadLevel,          // Generic level transition to TargetLevel
    ExecuteScript,      // Fires Lua trigger callback
    AwakenBoss,         // Legacy demo support
    LockGate,
    PickupSword,
    HealHero,
    VictoryGate
};

struct TriggerVolumeComponent {
    TriggerAction Action = TriggerAction::None;
    std::string TargetLevel = "";        // e.g. "assets/scenes/dungeon.hela"
    std::string ScriptEvent = "";        // Custom event/function name
    Vec3 Center = {0.0f, 0.0f, 0.0f};
    Vec3 Extents = {2.0f, 2.0f, 2.0f};   // Half-extents for AABB trigger zone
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
    std::string CustomTag = "";          // e.g. "TreasureChest", "PrisonCellGate"
    std::string PromptText = "Interact"; // e.g. "[E] Open Gate", "[E] Search Chest"
    float Health = 100.0f;
    float MaxHealth = 100.0f;
    bool DestroyOnInteract = false;
    int Index = 0; // 0..3 for legacy demo braziers
    bool IsLit = true;
    bool IsCarried = false;
    bool IsOpen = false;
    float OpenProgress = 0.0f;
    float ClosedYaw = 0.0f;
    std::string ItemReward = "";
    int ItemCount = 1;

    InteractiveComponent() = default;
    InteractiveComponent(InteractiveType type, int index = 0, bool lit = true, float hp = 100.0f)
        : Type(type), Index(index), IsLit(lit), Health(hp), MaxHealth(hp) {}
    InteractiveComponent(InteractiveType type, const std::string& prompt, float hp = 100.0f)
        : Type(type), PromptText(prompt), Health(hp), MaxHealth(hp) {}
};

struct InventoryItem {
    std::string ID = "";
    std::string Name = "";
    std::string Icon = "📦";
    int Count = 0;
    int MaxStack = 99;
    bool Usable = true;
    std::string Effect = "Heal";
    float EffectValue = 35.0f;
};

struct InventoryComponent {
    static constexpr size_t MAX_SLOTS = 5;
    InventoryItem Slots[MAX_SLOTS];
    int SelectedSlot = 0;

    InventoryComponent() {
        Slots[0] = {"potion_hp", "Health Potion", "🧪", 3, 10, true, "Heal", 40.0f};
        Slots[1] = {"potion_mana", "Mana Elixir", "✨", 2, 10, true, "Mana", 50.0f};
        Slots[2] = {"key_dungeon", "Iron Key", "🗝️", 1, 5, false, "Key", 0.0f};
        Slots[3] = {"bandage", "Sterile Bandage", "🩹", 2, 10, true, "Heal", 25.0f};
        Slots[4] = {"ammo_pack", "Ammo Pack", "📦", 1, 10, true, "Ammo", 30.0f};
    }

    bool AddItem(const std::string& name, int count = 1, const std::string& icon = "📦") {
        for (size_t i = 0; i < MAX_SLOTS; ++i) {
            if (Slots[i].Count > 0 && Slots[i].Name == name && Slots[i].Count < Slots[i].MaxStack) {
                Slots[i].Count += count;
                return true;
            }
        }
        for (size_t i = 0; i < MAX_SLOTS; ++i) {
            if (Slots[i].Count <= 0) {
                Slots[i].ID = name;
                Slots[i].Name = name;
                Slots[i].Icon = icon;
                Slots[i].Count = count;
                Slots[i].Usable = true;
                return true;
            }
        }
        return false;
    }

    bool ConsumeItem(size_t index) {
        if (index >= MAX_SLOTS || Slots[index].Count <= 0 || !Slots[index].Usable) return false;
        Slots[index].Count--;
        return true;
    }
};

enum class PhysicsColliderType {
    Box,
    Sphere,
    Capsule,
    Plane,
    Terrain
};

enum class ColliderType {
    Box,
    Sphere,
    MeshAABB
};

struct ColliderComponent {
    bool Enabled = true;
    ColliderType Type = ColliderType::Box;
    Vec3 CenterOffset = {0.0f, 0.0f, 0.0f};
    Vec3 BoxSize = {1.0f, 1.0f, 1.0f}; // Dimensions relative to actor scale
    float SphereRadius = 0.5f;
    bool IsWalkable = true; // Player can step-up and walk on top of it
    bool IsTrigger = false; // Overlap only, no blocking
    bool AlignBottom = false; // If true, collider base sits flush on transform.Position (floor)

    ColliderComponent() = default;
    ColliderComponent(ColliderType type, const Vec3& boxSize = {1.0f, 1.0f, 1.0f}, bool walkable = true, bool alignBottom = false)
        : Type(type), BoxSize(boxSize), IsWalkable(walkable), AlignBottom(alignBottom) {}
    ColliderComponent(ColliderType type, const Vec3& boxSize, const Vec3& offset, bool walkable = true)
        : Type(type), BoxSize(boxSize), CenterOffset(offset), IsWalkable(walkable), AlignBottom(false) {}

    [[nodiscard]] AABB GetWorldAABB(const TransformComponent& transform) const noexcept {
        Vec3 halfExtents = {
            std::abs(transform.Scale.x * BoxSize.x * 0.5f),
            std::abs(transform.Scale.y * BoxSize.y * 0.5f),
            std::abs(transform.Scale.z * BoxSize.z * 0.5f)
        };
        Vec3 worldCenter = transform.Position + Vec3(
            CenterOffset.x * transform.Scale.x,
            CenterOffset.y * transform.Scale.y,
            CenterOffset.z * transform.Scale.z
        );
        if (AlignBottom) {
            worldCenter.y += halfExtents.y;
        }
        return { worldCenter - halfExtents, worldCenter + halfExtents };
    }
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
    std::vector<float> Heights;      // baked heightmap samples (Resolution x Resolution)
    bool PendingRestore = false;     // set by the serializer when Heights came from disk
    bool Enabled = true;
    int Resolution = 128;
    float WorldSize = 160.0f;
    float HeightScale = 18.0f;
    std::string HeightmapPath = "";

    TerrainComponent() = default;
    TerrainComponent(int res, float size, float scale)
        : Resolution(res), WorldSize(size), HeightScale(scale) {}
};

struct SkeletalMeshComponent {
    bool Enabled = true;
    std::string ModelPath = "assets/animations/quaternius/UAL1_Standard.fbx";
    std::string AlbedoTexturePath = "";
    int ActiveClipIndex = 0;
    std::string ActiveClipName = "";
    float CurrentTime = 0.0f;
    float PlaybackSpeed = 1.0f;
    bool Loop = true;
    bool IsPlaying = true;
    bool CastsShadow = true;

    // Bone Socket attachment (e.g. attach a weapon/shield to a bone)
    std::string SocketBoneName = "";     // Target bone name (e.g. "RightHand", "head")
    uint32_t AttachedChildID = 0;        // Child entity ID pinned to this bone
    Vec3 SocketOffsetPos = {0.0f, 0.0f, 0.0f};
    Vec3 SocketOffsetRot = {0.0f, 0.0f, 0.0f};
    Vec3 SocketOffsetScale = {1.0f, 1.0f, 1.0f};

    // Runtime-cached local-space pose to avoid redundant FBX sampling across shadow cascades
    std::vector<float> CachedPoseData;
    int CachedClipIndex = -1;
    float CachedTime = -1.0f;
    bool CachedLoop = true;

    SkeletalMeshComponent() = default;
    explicit SkeletalMeshComponent(const std::string& modelPath)
        : ModelPath(modelPath) {}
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

// Lua script attached to an entity (see Scripting/ScriptEngine.h).
struct ScriptComponent {
    std::string Path;      // e.g. "assets/scripts/spin.lua"
    bool Enabled = true;
    bool HasOnInteract = false; // populated at runtime by ScriptEngine::Start

    ScriptComponent() = default;
    explicit ScriptComponent(const std::string& path) : Path(path) {}
};


struct AudioSourceComponent {
    std::string ClipPath = "";
    float Volume = 1.0f;
    float Pitch = 1.0f;
    bool Spatial3D = true;
    float MinDistance = 1.0f;
    float MaxDistance = 30.0f;
    bool Loop = false;
    bool PlayOnStart = false;
    bool IsPlaying = false;
    bool RequestPlay = false;
    bool RequestStop = false;

    AudioSourceComponent() = default;
    explicit AudioSourceComponent(const std::string& path, float vol = 1.0f, bool loop = false)
        : ClipPath(path), Volume(vol), Loop(loop) {}
    AudioSourceComponent(const std::string& path, float vol, float pitch, bool spatial, float minDist, float maxDist, bool loop, bool playOnStart)
        : ClipPath(path), Volume(vol), Pitch(pitch), Spatial3D(spatial), MinDistance(minDist), MaxDistance(maxDist), Loop(loop), PlayOnStart(playOnStart) {}
};

struct CameraComponent {
    float FOV = 60.0f;
    float NearPlane = 0.1f;
    float FarPlane = 500.0f;
    bool IsPrimary = true;
    bool IsOrthographic = false;
    float OrthoSize = 10.0f;

    CameraComponent() = default;
};

struct UICanvasComponent {
    bool Enabled = true;
    std::string CanvasAssetPath = "";
    UICanvas Canvas;

    UICanvasComponent() = default;
    explicit UICanvasComponent(const std::string& name) : Canvas(name) {}
};

enum class AIState : uint8_t {
    Idle = 0,
    Patrol = 1,
    Alert = 2,
    Chase = 3,
    Attack = 4,
    Flee = 5
};

struct AIControllerComponent {
    bool Enabled = true;
    AIState State = AIState::Patrol;
    AIPerception Perception;
    Blackboard BlackboardStore;
    std::string BehaviorTreeName = "DefaultEnemy_BT";

    // Navigation & Patrol parameters
    std::vector<Vec3> PatrolWaypoints;
    size_t CurrentWaypointIndex = 0;
    float PatrolSpeed = 2.0f;
    float ChaseSpeed = 4.5f;
    float AttackRange = 1.8f;
    float AttackCooldown = 1.2f;
    float AttackTimer = 0.0f;

    AIControllerComponent() = default;
};

} // namespace Hela