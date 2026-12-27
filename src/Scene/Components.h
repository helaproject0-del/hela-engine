#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include <string>
#include "../Math/HelaMath.h"
#include "../UI/Canvas.h"
#include "../Scripting/VisualFlow.h"
#include "../AI/BehaviorTree.h"

namespace Hela {

class Texture2D;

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
    std::vector<std::string> Tags;
    bool Active = true;

    TagComponent() = default;
    TagComponent(const std::string& tag) : Tag(tag) {}

    [[nodiscard]] bool HasTag(const std::string& query) const noexcept {
        if (query.empty()) return false;
        if (Tag == query) return true;
        for (const auto& t : Tags) {
            if (t == query) return true;
        }
        return false;
    }

    void SetPrimaryTag(const std::string& tag) {
        if (tag.empty()) return;
        if (Tags.empty()) Tags.push_back(tag);
        else Tags[0] = tag;
    }

    [[nodiscard]] const std::string& GetPrimaryTag() const noexcept {
        return Tags.empty() ? Tag : Tags[0];
    }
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
    bool Visible = true;

    // O3DE Atom Advanced Material Parameters
    float ClearCoat = 0.0f;           // 0.0 = off, 1.0 = full top specular lacquer/coat
    float ClearCoatRoughness = 0.1f;  // Top coat roughness (smooth lacquer ~0.04-0.15)
    float Anisotropy = 0.0f;          // -1.0 to 1.0 (0.0 = isotropic GGX, stretched highlights)
    float SSSStrength = 0.0f;         // 0.0 = off, 1.0 = skin / subsurface scattering

    // Shading Model & Anime Cel/MToon Overrides (0 = PBR, 6 = AnimeCel, 7 = AnimeFoliage)
    uint8_t ShadingModel = 0;
    Vec3 ShadeColor = {0.85f, 0.78f, 0.82f};
    float ShadingShift = -0.1f;
    float ShadingToony = 0.9f;
    Vec3 RimColor = {0.0f, 0.0f, 0.0f};
    float RimPower = 3.0f;
    float RimLift = 0.1f;
    float OutlineWidth = 0.0f;
    Vec3 OutlineColor = {0.05f, 0.04f, 0.06f};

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
    bool IsSpotLight = false;
    float InnerConeAngle = 22.0f; // degrees
    float OuterConeAngle = 38.0f; // degrees
    bool CastShadows = false;     // Studio / Local Key Light Dynamic Shadow Mapping
    float ShadowBias = 0.0025f;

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
    TargetDummy,
    Ladder,             // Climbable ladder (teleports or transitions player across TargetOffset)
    StoryNote           // Readable lore/narrative note or collectible journal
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
    VictoryGate,
    Checkpoint,         // Saves game checkpoint & Survival state
    PlayCutscene,       // Plays .hela_seq cutscene in TargetLevel (mid-game / story)
    StartDialogue,      // Opens .hela_dlg branching dialogue (TargetLevel = path, EventMessage = startNode)
    StartQuest,         // Starts/loads quest (TargetLevel = questId or .hela_quest path, ScriptEvent = questId)
    AdvanceQuest,       // Advances quest objective (TargetLevel = questId, ScriptEvent = objectiveId, Message = amount)
    ShowStoryNote       // Opens readable story note modal (Message = title, ScriptEvent = body)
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
    Vec3 TargetOffset = {0.0f, 4.0f, 0.0f}; // Ladder vertical/horizontal transition offset
    std::string NoteTitle = "";
    std::string NoteBody = "";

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
    Terrain,
    ConvexHull,
    Mesh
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
    bool AutoFitted = false; // True once custom model bounds have been fitted from loaded 3D mesh

    ColliderComponent() = default;
    ColliderComponent(ColliderType type, const Vec3& boxSize = {1.0f, 1.0f, 1.0f}, bool walkable = true, bool alignBottom = false)
        : Type(type), BoxSize(boxSize), IsWalkable(walkable), AlignBottom(alignBottom) {}
    ColliderComponent(ColliderType type, const Vec3& boxSize, const Vec3& offset, bool walkable = true)
        : Type(type), BoxSize(boxSize), CenterOffset(offset), IsWalkable(walkable), AlignBottom(false) {}

    [[nodiscard]] AABB GetWorldAABB(const TransformComponent& transform) const noexcept {
        Vec3 halfExtents;
        if (Type == ColliderType::Sphere) {
            float maxScale = std::max({std::abs(transform.Scale.x), std::abs(transform.Scale.y), std::abs(transform.Scale.z)});
            float r = std::abs(SphereRadius * maxScale);
            halfExtents = {r, r, r};
        } else {
            halfExtents = {
                std::abs(transform.Scale.x * BoxSize.x * 0.5f),
                std::abs(transform.Scale.y * BoxSize.y * 0.5f),
                std::abs(transform.Scale.z * BoxSize.z * 0.5f)
            };
        }
        Vec3 localOffset = {
            CenterOffset.x * transform.Scale.x,
            CenterOffset.y * transform.Scale.y,
            CenterOffset.z * transform.Scale.z
        };
        if (AlignBottom) {
            localOffset.y += halfExtents.y;
        }
        if (std::abs(transform.Rotation.x) > 1e-4f ||
            std::abs(transform.Rotation.y) > 1e-4f ||
            std::abs(transform.Rotation.z) > 1e-4f) {
            Mat4 R = Mat4::RotateY(ToRadians(transform.Rotation.y)) *
                     Mat4::RotateX(ToRadians(transform.Rotation.x)) *
                     Mat4::RotateZ(ToRadians(transform.Rotation.z));
            Vec3 worldCenter = transform.Position + R.TransformVector(localOffset);
            if (Type != ColliderType::Sphere) {
                Vec3 rotHalf = {
                    std::abs(R.m[0]) * halfExtents.x + std::abs(R.m[4]) * halfExtents.y + std::abs(R.m[8]) * halfExtents.z,
                    std::abs(R.m[1]) * halfExtents.x + std::abs(R.m[5]) * halfExtents.y + std::abs(R.m[9]) * halfExtents.z,
                    std::abs(R.m[2]) * halfExtents.x + std::abs(R.m[6]) * halfExtents.y + std::abs(R.m[10]) * halfExtents.z
                };
                return { worldCenter - rotHalf, worldCenter + rotHalf };
            }
            return { worldCenter - halfExtents, worldCenter + halfExtents };
        }
        Vec3 worldCenter = transform.Position + localOffset;
        return { worldCenter - halfExtents, worldCenter + halfExtents };
    }
};

struct RigidBodyComponent {
    bool IsDynamic = true;
    PhysicsColliderType Collider = PhysicsColliderType::Box;
    float Mass = 1.0f;
    float Restitution = 0.35f;
    float Friction = 0.55f;
    float GravityScale = 1.0f;
    Vec3 BoxExtents = {0.5f, 0.5f, 0.5f};
    float SphereRadius = 0.5f;
    float CapsuleRadius = 0.4f;
    float CapsuleHeight = 1.8f;
    bool IsTrigger = false;
    bool BuoyancyEnabled = false;
    float Buoyancy = 1.45f;
    float LinearDragInWater = 1.25f;
    float AngularDragInWater = 1.0f;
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

struct BoneSocketAttachment {
    std::string BoneName = "";
    uint32_t ChildID = 0;
    Vec3 OffsetPos = {0.0f, 0.0f, 0.0f};
    Vec3 OffsetRot = {0.0f, 0.0f, 0.0f};
    Vec3 OffsetScale = {1.0f, 1.0f, 1.0f};
};

struct SkeletalMeshComponent {
    bool Enabled = true;
    std::string ModelPath = "assets/animations/quaternius/UAL1_Standard.fbx";
    std::string AlbedoTexturePath = "";
    float Metallic = 0.15f;
    float Roughness = 0.50f;
    int ActiveClipIndex = 0;
    std::string ActiveClipName = "";
    float CurrentTime = 0.0f;
    float PlaybackSpeed = 1.0f;
    bool Loop = true;
    bool IsPlaying = true;
    bool CastsShadow = true;

    // Bone Socket attachment (e.g. attach a weapon/shield/anatomy part to a bone)
    std::string SocketBoneName = "";     // Target bone name (e.g. "RightHand", "head")
    uint32_t AttachedChildID = 0;        // Child entity ID pinned to this bone
    Vec3 SocketOffsetPos = {0.0f, 0.0f, 0.0f};
    Vec3 SocketOffsetRot = {0.0f, 0.0f, 0.0f};
    Vec3 SocketOffsetScale = {1.0f, 1.0f, 1.0f};
    std::vector<BoneSocketAttachment> ExtraSockets;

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

struct GaussianSplatComponent {
    bool Enabled = true;
    std::string SplatPath = "demo"; // "demo" or path to .ply file
    float SplatScale = 1.0f;
    float AlphaCutoff = 0.005f;
    bool GenerateFloorCollider = true;
    float FloorHeightOffset = 0.0f;
    bool PhysicsInitialized = false;

    // 3DGS Floater Cleaner & Bounding Crop Box (eliminates floating sky dots & void outliers)
    bool EnableBoundingCrop = false;
    Vec3 CropCenter = {0.0f, 0.0f, 0.0f};
    Vec3 CropHalfExtents = {10.0f, 10.0f, 10.0f};
    float MaxLocalSplatScale = 0.0f;  // 0 = off; >0 rejects stretched sky/cloud smear ellipsoids
    float MinFloaterOpacity = 0.0f;   // 0 = off; >0 rejects ghostly floating air dots

    GaussianSplatComponent() = default;
    GaussianSplatComponent(const std::string& path, float scale = 1.0f, bool generateFloor = true)
        : SplatPath(path), SplatScale(scale), GenerateFloorCollider(generateFloor) {}
};

// =============================================================================
// SurfelComponent (HELA 2D PBR Micro-Surfel Actor)
// Oriented solid surface discs with PBR albedo/normal/roughness & depth-buffer writing
// =============================================================================
struct SurfelComponent {
    bool Enabled = true;
    std::string SurfelPath = "demo"; // "demo", "procedural_rock", or path to .hsurf
    float SurfelScale = 1.0f;
    float RadiusMultiplier = 1.0f;
    bool GenerateCollider = true;
    float FloorHeightOffset = 0.0f;
    bool PhysicsInitialized = false;

    SurfelComponent() = default;
    explicit SurfelComponent(const std::string& path, float scale = 1.0f, bool generateCollider = true)
        : SurfelPath(path), SurfelScale(scale), GenerateCollider(generateCollider) {}
};

// =============================================================================
// DecalComponent (3D Projected Surface Decal Actor)
// Projects textures onto floors, walls, slopes, and terrain without Z-fighting
// =============================================================================
struct DecalComponent {
    std::string TexturePath = "assets/textures/rune_circle.png";
    std::shared_ptr<Texture2D> Texture = nullptr;
    Vec3 Color = {1.0f, 1.0f, 1.0f};
    float Opacity = 0.95f;
    float Emissive = 0.0f;
    Vec3 Size = {2.5f, 2.0f, 2.5f}; // 3D Projector Bounding Box (Width, Depth/Projection, Height)
    bool ProjectForward = false;    // false = downward (-Y), true = forward (-Z)
    float AngleFade = 0.2f;

    DecalComponent() = default;
    explicit DecalComponent(const std::string& texPath, const Vec3& size = {2.5f, 2.0f, 2.5f}, const Vec3& color = {1.0f, 1.0f, 1.0f})
        : TexturePath(texPath), Color(color), Size(size) {}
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
    float AttackRange = 18.0f;
    float AttackCooldown = 0.28f;
    float AttackTimer = 0.0f;

    // Tactical Shooter Combat & Animation State
    float AimPitchDeg = 0.0f;
    float RecoilTimer = 0.0f;
    float ReloadTimer = 0.0f;
    int MagazineAmmo = 18;
    int MaxMagazineAmmo = 18;
    float StrafeTimer = 0.0f;
    float StrafeDir = 1.0f;
    bool IsCrouching = false;
    float HitFlinchTimer = 0.0f;
    float RespawnTimer = 0.0f;
    Vec3 SpawnOrigin = {0.0f, 0.0f, 0.0f};
    bool SpawnOriginInitialized = false;
    int SquadTeam = 1; // 0 = Friendly Squad Ally, 1 = Hostile Tactical Unit

    AIControllerComponent() = default;
};

// UE5-Style Post Process Volume Component (Infinite Unbound or Local 3D Grading Box)
struct PostProcessVolumeComponent {
    bool Enabled = true;
    bool IsUnbound = false;              // Affects entire level globally like UE5 Infinite Extent
    Vec3 Extents = {6.0f, 4.0f, 6.0f};   // Half-extents of local box
    float Priority = 1.0f;               // Higher priority volumes override lower ones
    float BlendWeight = 1.0f;

    // Visual Grading Overrides
    float Exposure = 1.0f;
    float Contrast = 1.0f;
    float Saturation = 1.0f;

    bool EnableBloom = true;
    float BloomIntensity = 0.85f;
    float BloomThreshold = 1.10f;

    bool EnableVignette = true;
    float Vignette = 0.35f;

    bool EnableChromaticAberration = false;
    float ChromaticAberration = 0.005f;

    bool EnableFilmGrain = false;
    float FilmGrainIntensity = 0.04f;

    bool AnimeGrading = false;
    bool RX580Headroom = false;

    PostProcessVolumeComponent() = default;

    [[nodiscard]] bool Contains(const Vec3& volumePos, const Vec3& point) const noexcept {
        if (IsUnbound) return true;
        return (point.x >= volumePos.x - Extents.x && point.x <= volumePos.x + Extents.x &&
                point.y >= volumePos.y - Extents.y && point.y <= volumePos.y + Extents.y &&
                point.z >= volumePos.z - Extents.z && point.z <= volumePos.z + Extents.z);
    }
};

// Visual FX Emitter Types
enum class EmitterEffectType : int {
    CampfireFlame = 0,
    TorchEmbers = 1,
    MagicPortal = 2,
    AmbientDust = 3,
    SmokePlume = 4
};

// UE5-Style Niagara / Cascade Visual Particle Emitter Component
struct ParticleEmitterComponent {
    bool Enabled = true;
    EmitterEffectType Type = EmitterEffectType::CampfireFlame;
    float SpawnRate = 35.0f;             // Particles spawned per second
    Vec3 TintColor = {1.0f, 0.55f, 0.15f};
    float ParticleSize = 0.20f;
    float Lifetime = 1.2f;
    float Speed = 1.4f;
    float SpawnRadius = 0.40f;
    float SpawnTimer = 0.0f;

    ParticleEmitterComponent() = default;
};

// Jolt WheeledVehicle / Motorcycle Simulation Component
struct VehicleComponent {
    bool Enabled = true;
    bool IsMotorcycle = false; // false = 4-wheel car, true = 2-wheel motorcycle
    Vec3 ChassisHalfExtents = {0.95f, 0.38f, 2.05f};
    float Mass = 1400.0f;
    float WheelRadius = 0.36f;
    float WheelWidth = 0.24f;
    float WheelBaseHalf = 1.38f;
    float TrackHalfWidth = 0.85f;
    float SuspensionMinLength = 0.22f;
    float SuspensionMaxLength = 0.50f;
    float SuspensionFrequency = 1.8f;
    float SuspensionDamping = 0.65f;
    float MaxEngineTorque = 650.0f;
    float MaxSteerAngleDeg = 32.0f;
    bool AllWheelDrive = true;

    // Driver Inputs
    float Throttle = 0.0f;   // [-1..1]
    float Brake = 0.0f;      // [0..1]
    float Steering = 0.0f;   // [-1..1]
    float Handbrake = 0.0f;  // [0..1]

    // Simulation Readback
    float SpeedKmh = 0.0f;
    float EngineRPM = 850.0f;
    int CurrentGear = 1;
    uint8_t WheelCount = 4;
    std::array<Mat4, 4> WheelLocalTransforms = {
        Mat4::Identity(), Mat4::Identity(), Mat4::Identity(), Mat4::Identity()
    };

    VehicleComponent() = default;
};

// Jolt XPBD SoftBody Cloth / Banner Component
struct SoftBodyComponent {
    bool Enabled = true;
    int GridWidth = 8;
    int GridHeight = 8;
    Vec2 Size = {2.0f, 1.5f};
    float VertexCompliance = 0.0002f;
    float BendCompliance = 0.0025f;
    bool PinTopEdge = true;
    Vec3 WindVelocity = {0.0f, 0.0f, 0.0f};
    float GravityScale = 1.0f;
    std::vector<Vec3> DeformedVertices;

    SoftBodyComponent() = default;
};

// =============================================================================
// Chaos / Godot 4 Style Destructible & Debris Components
// =============================================================================
struct DestructibleComponent {
    bool Enabled = true;
    float Health = 50.0f;
    float MaxHealth = 50.0f;
    int FracturePieces = 10;
    float ExplosionImpulse = 8.0f;
    float DebrisLifetime = 6.0f;
    bool IsFractured = false;
    std::string SoundCue = "";

    DestructibleComponent() = default;
    DestructibleComponent(float health, int pieces = 10, float impulse = 8.0f, float lifetime = 6.0f)
        : Health(health), MaxHealth(health), FracturePieces(pieces), ExplosionImpulse(impulse), DebrisLifetime(lifetime) {}

    bool ApplyDamage(float amount) {
        if (!Enabled || IsFractured) return false;
        Health -= amount;
        if (Health <= 0.0f) {
            IsFractured = true;
            return true;
        }
        return false;
    }
};

struct DebrisComponent {
    float Lifetime = 5.0f;
    float Elapsed = 0.0f;
    Vec3 InitialScale = {1.0f, 1.0f, 1.0f};
    bool ShrinkOnFade = true;

    DebrisComponent() = default;
    explicit DebrisComponent(float lifetime, bool shrink = true)
        : Lifetime(lifetime), ShrinkOnFade(shrink) {}
};

// =============================================================================
// Audio-Driven Facial Visemes & Lip-Sync Component (MetaHuman / O3DE Style)
// =============================================================================
struct VisemeFrame {
    float A = 0.0f; // Open jaw (aa / ah)
    float I = 0.0f; // Wide smile (ee / ih)
    float U = 0.0f; // Pucker (oo / uw)
    float E = 0.0f; // Mid open (eh)
    float O = 0.0f; // Round open (oh)
    float BlinkLeft = 0.0f;
    float BlinkRight = 0.0f;
    float Smile = 0.0f;
    float Angry = 0.0f;
};

struct LipSyncComponent {
    bool Enabled = true;
    VisemeFrame CurrentVisemes;
    float MasterIntensity = 1.0f;
    float BlinkTimer = 0.0f;
    float NextBlinkInterval = 3.2f;
    float BlinkDuration = 0.16f;
    float CurrentBlinkWeight = 0.0f;
    bool IsTalking = false;
    float SpeechVolume = 0.0f;

    void UpdateProceduralBlink(float dt) {
        BlinkTimer += dt;
        if (BlinkTimer >= NextBlinkInterval) {
            float blinkProgress = (BlinkTimer - NextBlinkInterval) / BlinkDuration;
            if (blinkProgress <= 1.0f) {
                CurrentBlinkWeight = std::sin(blinkProgress * 3.14159265f);
            } else {
                CurrentBlinkWeight = 0.0f;
                BlinkTimer = 0.0f;
                NextBlinkInterval = 2.4f + (static_cast<float>(std::rand()) / RAND_MAX) * 2.2f;
            }
        }
        CurrentVisemes.BlinkLeft = CurrentBlinkWeight;
        CurrentVisemes.BlinkRight = CurrentBlinkWeight;
    }

    void ProcessAudioEnergy(float rmsVolume, float pitchHz, float dt) {
        SpeechVolume = rmsVolume;
        IsTalking = (rmsVolume > 0.035f);
        if (!IsTalking) {
            CurrentVisemes.A = std::max(0.0f, CurrentVisemes.A - 14.0f * dt);
            CurrentVisemes.I = std::max(0.0f, CurrentVisemes.I - 14.0f * dt);
            CurrentVisemes.U = std::max(0.0f, CurrentVisemes.U - 14.0f * dt);
            CurrentVisemes.E = std::max(0.0f, CurrentVisemes.E - 14.0f * dt);
            CurrentVisemes.O = std::max(0.0f, CurrentVisemes.O - 14.0f * dt);
            return;
        }

        float normVol = std::clamp((rmsVolume - 0.035f) * 4.5f, 0.0f, 1.0f) * MasterIntensity;
        if (pitchHz < 180.0f) {
            CurrentVisemes.O = std::clamp(CurrentVisemes.O + 18.0f * dt, 0.0f, normVol * 0.95f);
            CurrentVisemes.U = std::clamp(CurrentVisemes.U + 16.0f * dt, 0.0f, normVol * 0.75f);
        } else if (pitchHz < 360.0f) {
            CurrentVisemes.A = std::clamp(CurrentVisemes.A + 20.0f * dt, 0.0f, normVol * 1.0f);
            CurrentVisemes.E = std::clamp(CurrentVisemes.E + 16.0f * dt, 0.0f, normVol * 0.65f);
        } else {
            CurrentVisemes.I = std::clamp(CurrentVisemes.I + 22.0f * dt, 0.0f, normVol * 0.90f);
            CurrentVisemes.E = std::clamp(CurrentVisemes.E + 18.0f * dt, 0.0f, normVol * 0.80f);
        }
    }
};

// =============================================================================
// Weapon Ribbon Trail & Combat VFX Component (Godot / O3DE Style)
// =============================================================================
struct RibbonTrailPoint {
    Vec3 PositionBase;
    Vec3 PositionTip;
    float Time = 0.0f;
    float Lifetime = 0.35f;
    float Alpha = 1.0f;
};

struct RibbonTrailComponent {
    bool Enabled = true;
    bool Emitting = false;
    float Lifetime = 0.35f;
    float StartWidth = 1.0f;
    float EndWidth = 0.0f;
    Vec4 ColorStart = {1.0f, 0.85f, 0.3f, 0.85f};
    Vec4 ColorEnd   = {0.8f, 0.15f, 0.05f, 0.0f};
    Vec3 LocalOffsetBase = {0.0f, 0.0f, 0.0f};
    Vec3 LocalOffsetTip  = {0.0f, 1.0f, 0.0f};
    std::string AttachBoneName = "Weapon_R";

    std::vector<RibbonTrailPoint> Points;
    static constexpr size_t MAX_POINTS = 64;

    void AddPoint(const Vec3& baseWorld, const Vec3& tipWorld) {
        if (!Enabled) return;
        RibbonTrailPoint pt;
        pt.PositionBase = baseWorld;
        pt.PositionTip = tipWorld;
        pt.Time = 0.0f;
        pt.Lifetime = std::max(0.05f, Lifetime);
        pt.Alpha = 1.0f;

        if (Points.size() >= MAX_POINTS) {
            Points.erase(Points.begin());
        }
        Points.push_back(pt);
    }

    void Update(float dt) {
        for (auto it = Points.begin(); it != Points.end();) {
            it->Time += dt;
            if (it->Time >= it->Lifetime) {
                it = Points.erase(it);
            } else {
                it->Alpha = 1.0f - (it->Time / it->Lifetime);
                ++it;
            }
        }
    }

    void Clear() { Points.clear(); }
};

} // namespace Hela