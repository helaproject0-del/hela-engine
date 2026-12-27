#include "EngineToolDispatcher.h"
#include "../Core/Log.h"
#include "../Scene/Scene.h"
#include "../Scene/Entity.h"
#include "../Scene/SceneSerializer.h"
#include "../Renderer/Renderer.h"
#include "../Renderer/Terrain.h"
#include "../Renderer/Foliage.h"
#include "../Renderer/Water.h"
#include "../Renderer/PostProcessing.h"
#include "../Renderer/Model.h"
#include "../Scripting/ScriptEngine.h"
#include "../Gameplay/GameplayManager.h"
#include "../Gameplay/QuestSystem.h"
#include "../Gameplay/DialogueSystem.h"
#include "../Asset/AssetRegistry.h"
#include "../Asset/MaterialAsset.h"
#include "../Asset/PolyHavenBridge.h"
#include "../Network/HttpUtility.h"
#include "../UI/Canvas.h"
#include "../Editor/EditorLayer.h"
#include "../Procedural/ProceduralBiomeGenerator.h"
#include "../Procedural/WaveFunctionCollapse.h"

extern "C" {
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
}

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace Hela {
namespace {

inline void MaybePushUndo(EngineToolContext& ctx) {
    if (ctx.ScenePtr && !ctx.SuppressInternalUndo) {
        ctx.ScenePtr->PushUndoState();
    }
}

std::string ToLower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool ContainsICase(const std::string& haystack, const std::string& needle) {
    if (needle.empty()) return true;
    return ToLower(haystack).find(ToLower(needle)) != std::string::npos;
}

bool ReadVec3Arg(const JsonValue& val, Vec3& out) {
    if (val.IsArray() && val.Size() >= 3) {
        out = { static_cast<float>(val.At(0).AsDouble(0.0)),
                static_cast<float>(val.At(1).AsDouble(0.0)),
                static_cast<float>(val.At(2).AsDouble(0.0)) };
        return true;
    }
    if (val.IsObject()) {
        out = { static_cast<float>(val.Get("x").AsDouble(0.0)),
                static_cast<float>(val.Get("y").AsDouble(0.0)),
                static_cast<float>(val.Get("z").AsDouble(0.0)) };
        return true;
    }
    return false;
}

JsonValue Vec3ToJson(const Vec3& v) {
    return JsonValue::Array({ JsonValue(v.x), JsonValue(v.y), JsonValue(v.z) });
}

JsonValue Vec2ToJson(const Vec2& v) {
    return JsonValue::Array({ JsonValue(v.x), JsonValue(v.y) });
}

bool ReadVec2Arg(const JsonValue& val, Vec2& out) {
    if (val.IsArray() && val.Size() >= 2) {
        out = { static_cast<float>(val.At(0).AsDouble(0.0)),
                static_cast<float>(val.At(1).AsDouble(0.0)) };
        return true;
    }
    if (val.IsObject()) {
        out = { static_cast<float>(val.Get("x").AsDouble(0.0)),
                static_cast<float>(val.Get("y").AsDouble(0.0)) };
        return true;
    }
    return false;
}

bool ReadVec4Arg(const JsonValue& val, Vec4& out) {
    if (val.IsArray() && val.Size() >= 4) {
        out = { static_cast<float>(val.At(0).AsDouble(1.0)),
                static_cast<float>(val.At(1).AsDouble(1.0)),
                static_cast<float>(val.At(2).AsDouble(1.0)),
                static_cast<float>(val.At(3).AsDouble(1.0)) };
        return true;
    }
    return false;
}

// =============================================================================
// Enum string <-> enum helpers (uniform tables)
// =============================================================================
MeshShape ParseMeshShape(const std::string& s) {
    const std::string k = ToLower(s);
    if (k == "cube" || k == "box") return MeshShape::Cube;
    if (k == "cylinder" || k == "pillar") return MeshShape::Cylinder;
    if (k == "sphere" || k == "orb") return MeshShape::Sphere;
    if (k == "custom" || k == "custom_model" || k == "model") return MeshShape::CustomModel;
    return MeshShape::None;
}

std::string MeshShapeToString(MeshShape s) {
    switch (s) {
        case MeshShape::Cube:        return "cube";
        case MeshShape::Cylinder:    return "cylinder";
        case MeshShape::Sphere:      return "sphere";
        case MeshShape::CustomModel: return "custom";
        default:                     return "none";
    }
}

PBRMaterialType ParseMaterialType(const std::string& s) {
    const std::string k = ToLower(s);
    if (k == "gold" || k == "cyber_gold" || k == "relic_gold") return PBRMaterialType::RelicCyberGold;
    if (k == "marble" || k == "pillar_marble" || k == "stone") return PBRMaterialType::PillarMarble;
    if (k == "wood" || k == "teak" || k == "teak_wood") return PBRMaterialType::TeakWood;
    return PBRMaterialType::FloorCobblestone;
}

std::string MaterialTypeToString(PBRMaterialType m) {
    switch (m) {
        case PBRMaterialType::RelicCyberGold:   return "gold";
        case PBRMaterialType::PillarMarble:     return "marble";
        case PBRMaterialType::TeakWood:         return "wood";
        default:                                return "cobblestone";
    }
}

ColliderType ParseColliderType(const std::string& s) {
    const std::string k = ToLower(s);
    if (k == "sphere") return ColliderType::Sphere;
    if (k == "mesh" || k == "mesh_aabb" || k == "aabb") return ColliderType::MeshAABB;
    return ColliderType::Box;
}

PhysicsColliderType ParsePhysicsCollider(const std::string& s) {
    const std::string k = ToLower(s);
    if (k == "sphere") return PhysicsColliderType::Sphere;
    if (k == "capsule") return PhysicsColliderType::Capsule;
    if (k == "plane") return PhysicsColliderType::Plane;
    if (k == "terrain") return PhysicsColliderType::Terrain;
    return PhysicsColliderType::Box;
}

InteractiveType ParseInteractiveType(const std::string& s) {
    const std::string k = ToLower(s);
    if (k == "door") return InteractiveType::Door;
    if (k == "chest") return InteractiveType::Chest;
    if (k == "switch" || k == "lever") return InteractiveType::Switch;
    if (k == "pickup" || k == "pickup_item" || k == "item") return InteractiveType::PickupItem;
    if (k == "destructible" || k == "crate") return InteractiveType::Destructible;
    if (k == "brazier") return InteractiveType::Brazier;
    if (k == "relic" || k == "cyber_relic") return InteractiveType::CyberRelic;
    if (k == "urn" || k == "destructible_urn") return InteractiveType::DestructibleUrn;
    if (k == "dummy" || k == "target_dummy") return InteractiveType::TargetDummy;
    if (k == "ladder") return InteractiveType::Ladder;
    if (k == "note" || k == "story_note") return InteractiveType::StoryNote;
    if (k == "none") return InteractiveType::None;
    return InteractiveType::Generic;
}

TriggerAction ParseTriggerAction(const std::string& s) {
    const std::string k = ToLower(s);
    if (k == "notification" || k == "show_notification") return TriggerAction::ShowNotification;
    if (k == "load_level") return TriggerAction::LoadLevel;
    if (k == "execute_script" || k == "script") return TriggerAction::ExecuteScript;
    if (k == "awaken_boss") return TriggerAction::AwakenBoss;
    if (k == "lock_gate") return TriggerAction::LockGate;
    if (k == "pickup_sword") return TriggerAction::PickupSword;
    if (k == "heal_hero" || k == "heal") return TriggerAction::HealHero;
    if (k == "victory_gate" || k == "victory") return TriggerAction::VictoryGate;
    if (k == "checkpoint") return TriggerAction::Checkpoint;
    if (k == "play_cutscene" || k == "cutscene") return TriggerAction::PlayCutscene;
    if (k == "start_dialogue" || k == "dialogue") return TriggerAction::StartDialogue;
    return TriggerAction::None;
}

AIState ParseAIState(const std::string& s) {
    const std::string k = ToLower(s);
    if (k == "idle") return AIState::Idle;
    if (k == "alert") return AIState::Alert;
    if (k == "chase") return AIState::Chase;
    if (k == "attack") return AIState::Attack;
    if (k == "flee") return AIState::Flee;
    return AIState::Patrol;
}

std::string AIStateToString(AIState s) {
    switch (s) {
        case AIState::Idle:   return "idle";
        case AIState::Alert:  return "alert";
        case AIState::Chase:  return "chase";
        case AIState::Attack: return "attack";
        case AIState::Flee:   return "flee";
        default:              return "patrol";
    }
}

EmitterEffectType ParseEmitterType(const std::string& s) {
    const std::string k = ToLower(s);
    if (k == "embers" || k == "torch" || k == "torch_embers") return EmitterEffectType::TorchEmbers;
    if (k == "portal" || k == "magic_portal") return EmitterEffectType::MagicPortal;
    if (k == "dust" || k == "ambient_dust") return EmitterEffectType::AmbientDust;
    if (k == "smoke" || k == "smoke_plume") return EmitterEffectType::SmokePlume;
    return EmitterEffectType::CampfireFlame;
}

GameplayMode ParseGameplayMode(const std::string& s) {
    const std::string k = ToLower(s);
    if (k == "first_person" || k == "fps") return GameplayMode::FirstPerson;
    if (k == "third_person" || k == "tps") return GameplayMode::ThirdPerson;
    if (k == "action_rpg" || k == "rpg") return GameplayMode::ActionRPG;
    if (k == "survival" || k == "tlou") return GameplayMode::Survival;
    if (k == "battle_royale" || k == "br") return GameplayMode::BattleRoyale;
    return GameplayMode::Standard;
}

std::string GameplayModeToString(GameplayMode m) {
    switch (m) {
        case GameplayMode::FirstPerson:  return "first_person";
        case GameplayMode::ThirdPerson:  return "third_person";
        case GameplayMode::ActionRPG:    return "action_rpg";
        case GameplayMode::Survival:     return "survival";
        case GameplayMode::BattleRoyale: return "battle_royale";
        default:                         return "standard";
    }
}

WeatherType ParseWeatherType(const std::string& s) {
    const std::string k = ToLower(s);
    if (k == "overcast" || k == "cloudy") return WeatherType::Overcast;
    if (k == "rain") return WeatherType::Rain;
    if (k == "storm" || k == "thunderstorm") return WeatherType::Storm;
    if (k == "snow") return WeatherType::Snow;
    return WeatherType::Clear;
}

std::string WeatherTypeToString(WeatherType w) {
    switch (w) {
        case WeatherType::Overcast: return "overcast";
        case WeatherType::Rain:     return "rain";
        case WeatherType::Storm:    return "storm";
        case WeatherType::Snow:     return "snow";
        default:                    return "clear";
    }
}

std::string SceneStateToString(SceneState s) {
    switch (s) {
        case SceneState::Play:     return "play";
        case SceneState::Pause:    return "pause";
        case SceneState::Simulate: return "simulate";
        default:                   return "edit";
    }
}

UIAnchor ParseUIAnchor(const std::string& s) {
    const std::string k = ToLower(s);
    if (k == "top_left") return UIAnchor::TopLeft;
    if (k == "top_center") return UIAnchor::TopCenter;
    if (k == "top_right") return UIAnchor::TopRight;
    if (k == "center_left") return UIAnchor::CenterLeft;
    if (k == "center_right") return UIAnchor::CenterRight;
    if (k == "bottom_left") return UIAnchor::BottomLeft;
    if (k == "bottom_center") return UIAnchor::BottomCenter;
    if (k == "bottom_right") return UIAnchor::BottomRight;
    return UIAnchor::Center;
}

UIElementType ParseUIElementType(const std::string& s) {
    const std::string k = ToLower(s);
    if (k == "text" || k == "label") return UIElementType::Text;
    if (k == "progress_bar" || k == "bar" || k == "health_bar") return UIElementType::ProgressBar;
    if (k == "crosshair") return UIElementType::Crosshair;
    if (k == "button") return UIElementType::Button;
    if (k == "image") return UIElementType::Image;
    return UIElementType::Panel;
}

// =============================================================================
// Terrain sampling & synchronization (works both Live & Headless)
// =============================================================================
float SampleSnapshotHeight(const TerrainSnapshot& snap, float x, float z) {
    if (!snap.HasData || snap.Resolution < 2 || snap.Heights.size() < static_cast<size_t>(snap.Resolution * snap.Resolution)) {
        return -0.5f;
    }
    const int res = snap.Resolution;
    const float half = snap.WorldSize * 0.5f;
    const float u = std::clamp((x + half) / std::max(0.001f, snap.WorldSize), 0.0f, 1.0f) * static_cast<float>(res - 1);
    const float v = std::clamp((z + half) / std::max(0.001f, snap.WorldSize), 0.0f, 1.0f) * static_cast<float>(res - 1);
    const int x0 = std::min(res - 2, static_cast<int>(std::floor(u)));
    const int z0 = std::min(res - 2, static_cast<int>(std::floor(v)));
    const float tx = u - static_cast<float>(x0);
    const float tz = v - static_cast<float>(z0);

    const float h00 = snap.Heights[static_cast<size_t>(z0 * res + x0)];
    const float h10 = snap.Heights[static_cast<size_t>(z0 * res + x0 + 1)];
    const float h01 = snap.Heights[static_cast<size_t>((z0 + 1) * res + x0)];
    const float h11 = snap.Heights[static_cast<size_t>((z0 + 1) * res + x0 + 1)];

    const float hx0 = h00 + (h10 - h00) * tx;
    const float hx1 = h01 + (h11 - h01) * tx;
    return hx0 + (hx1 - hx0) * tz;
}

float SampleTerrainHeight(const EngineToolContext& ctx, float x, float z) {
    if (ctx.RendererPtr && ctx.RendererPtr->GetTerrain() && ctx.RendererPtr->GetTerrain()->IsInitialized()) {
        return ctx.RendererPtr->GetTerrain()->GetHeightAt(x, z);
    }
    if (ctx.ScenePtr) {
        if (const Terrain* t = ctx.ScenePtr->GetTerrain(); t && t->IsInitialized()) {
            return t->GetHeightAt(x, z);
        }
        return SampleSnapshotHeight(ctx.ScenePtr->GetTerrainSnapshot(), x, z);
    }
    return -0.5f;
}

void SyncTerrainToScene(EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return;
    Terrain* terrain = (ctx.RendererPtr && ctx.RendererPtr->GetTerrain())
        ? ctx.RendererPtr->GetTerrain()
        : nullptr;
    if (!terrain || !terrain->IsInitialized()) return;

    ctx.ScenePtr->BindTerrain(terrain);
    TerrainSnapshot snap = ctx.ScenePtr->GetTerrainSnapshot();
    snap.HasData = true;
    snap.Resolution = terrain->GetResolution();
    snap.WorldSize = terrain->GetWorldWidth();
    snap.HeightScale = terrain->GetHeightScale();
    snap.Heights = terrain->GetHeightSamples();
    snap.PaintedWeights = terrain->GetPaintedLayerWeights();
    snap.PaintCoverage = terrain->GetPaintCoverage();
    snap.UseDevGrid = terrain->GetUseDevGrid();
    for (int i = 0; i < 4; ++i) {
        const auto& lay = terrain->GetLayer(i);
        snap.LayerAlbedo[i] = lay.AlbedoPath;
        snap.LayerNormal[i] = lay.NormalPath;
        snap.LayerTiling[i] = lay.Tiling;
        snap.LayerRoughness[i] = lay.Roughness;
        snap.LayerTint[i] = lay.TintColor;
    }
    ctx.ScenePtr->SetTerrainSnapshot(snap);

    bool foundTerrainEntity = false;
    for (auto& rec : ctx.ScenePtr->GetEntities()) {
        if (rec.HasTerrainComponent) {
            rec.TerrainData.Enabled = true;
            rec.TerrainData.Resolution = snap.Resolution;
            rec.TerrainData.WorldSize = snap.WorldSize;
            rec.TerrainData.HeightScale = snap.HeightScale;
            rec.TerrainData.Heights = snap.Heights;
            rec.TerrainData.PendingRestore = false;
            foundTerrainEntity = true;
        }
    }
    if (!foundTerrainEntity) {
        Entity tEnt = ctx.ScenePtr->CreateEntity("Terrain");
        if (EntityRecord* rec = ctx.ScenePtr->FindRecord(tEnt.GetID())) {
            rec->HasTerrainComponent = true;
            rec->TerrainData.Enabled = true;
            rec->TerrainData.Resolution = snap.Resolution;
            rec->TerrainData.WorldSize = snap.WorldSize;
            rec->TerrainData.HeightScale = snap.HeightScale;
            rec->TerrainData.Heights = snap.Heights;
            rec->TerrainData.PendingRestore = false;
        }
    }
}

void GenerateDeterministicHeights(int res, float worldSize, float heightScale, int seed, const std::string& preset,
                                  float flatHeight, std::vector<float>& outHeights) {
    outHeights.assign(static_cast<size_t>(res * res), flatHeight);
    if (preset == "flat") return;

    const float half = worldSize * 0.5f;
    const float seedPhase = static_cast<float>(seed % 997) * 0.137f;
    for (int z = 0; z < res; ++z) {
        for (int x = 0; x < res; ++x) {
            const float wx = (static_cast<float>(x) / static_cast<float>(res - 1)) * worldSize - half;
            const float wz = (static_cast<float>(z) / static_cast<float>(res - 1)) * worldSize - half;
            const float nx = wx * 0.035f + seedPhase;
            const float nz = wz * 0.035f - seedPhase * 0.7f;

            float h = 0.0f;
            if (preset == "alpine" || preset == "volcanic") {
                const float r = std::sqrt(wx * wx + wz * wz);
                const float ridge = std::abs(std::sin(nx * 1.4f + std::cos(nz * 0.9f)));
                const float detail = 0.35f * std::sin(nx * 3.1f) * std::cos(nz * 2.7f);
                h = (1.0f - ridge * 0.65f + detail) * heightScale * 0.55f;
                if (preset == "volcanic" && r < worldSize * 0.16f) {
                    h -= (1.0f - r / (worldSize * 0.16f)) * heightScale * 0.45f;
                }
            } else { // rolling_hills / wilderness
                h = (std::sin(nx) * std::cos(nz * 0.85f) * 0.5f + 0.3f * std::sin(nx * 2.3f + nz * 1.9f)) * (heightScale * 0.35f);
            }
            outHeights[static_cast<size_t>(z * res + x)] = h;
        }
    }
}

// =============================================================================
// Entity Lookup & Serialization
// =============================================================================
EntityRecord* FindTargetEntity(Scene* scene, const JsonValue& args) {
    if (!scene) return nullptr;
    if (args.Has("id")) {
        const uint32_t id = static_cast<uint32_t>(args.Get("id").AsInt(0));
        if (id != 0) {
            if (auto* rec = scene->FindRecord(id)) return rec;
        }
    }
    const std::string name = args.Get("name").AsString();
    if (!name.empty()) {
        for (auto& rec : scene->GetEntities()) {
            if (rec.Tag.Tag == name) return &rec;
        }
        for (auto& rec : scene->GetEntities()) {
            if (ContainsICase(rec.Tag.Tag, name)) return &rec;
        }
    }
    return nullptr;
}

JsonValue EntityToJson(const Scene* scene, const EntityRecord& rec, bool includeDetails) {
    auto obj = JsonValue::Object();
    obj.Set("id", static_cast<int64_t>(rec.ID));
    obj.Set("name", rec.Tag.Tag);
    obj.Set("active", rec.Tag.Active);
    obj.Set("is_player", rec.IsPlayer);
    obj.Set("position", Vec3ToJson(rec.Transform.Position));
    if (rec.ParentID != 0 && scene) {
        obj.Set("parent_id", static_cast<int64_t>(rec.ParentID));
        obj.Set("world_position", Vec3ToJson(scene->GetWorldPosition(rec.ID)));
    }
    obj.Set("rotation", Vec3ToJson(rec.Transform.Rotation));
    obj.Set("scale", Vec3ToJson(rec.Transform.Scale));

    auto comps = JsonValue::Array();
    if (rec.HasMesh) comps.PushBack("mesh");
    if (rec.HasSkeletalMesh) comps.PushBack("skeletal_mesh");
    if (rec.HasPointLight) comps.PushBack("light");
    if (rec.HasCollider) comps.PushBack("collider");
    if (rec.HasRigidBody) comps.PushBack("rigidbody");
    if (rec.HasScript) comps.PushBack("script");
    if (rec.HasInteractive) comps.PushBack("interactive");
    if (rec.HasTriggerVolume) comps.PushBack("trigger");
    if (rec.HasAIController) comps.PushBack("ai");
    if (rec.HasParticleEmitter) comps.PushBack("particle");
    if (rec.HasAudioSource) comps.PushBack("audio");
    if (rec.HasCamera) comps.PushBack("camera");
    if (rec.HasTerrainComponent) comps.PushBack("terrain");
    if (rec.HasUICanvas) comps.PushBack("ui_canvas");
    obj.Set("components", comps);

    if (!includeDetails) {
        if (rec.HasMesh && !rec.Mesh.ModelPath.empty()) obj.Set("model_path", rec.Mesh.ModelPath);
        if (rec.HasScript && !rec.Script.Path.empty()) obj.Set("script_path", rec.Script.Path);
        return obj;
    }

    obj.Set("health", rec.Health);
    obj.Set("max_health", rec.MaxHealth);
    if (!rec.Tag.Tags.empty()) {
        auto tagArr = JsonValue::Array();
        for (const auto& t : rec.Tag.Tags) tagArr.PushBack(t);
        obj.Set("tags", tagArr);
    }

    if (rec.HasMesh) {
        auto m = JsonValue::Object();
        m.Set("shape", MeshShapeToString(rec.Mesh.Shape));
        m.Set("material", MaterialTypeToString(rec.Mesh.MaterialType));
        if (!rec.Mesh.ModelPath.empty()) m.Set("model_path", rec.Mesh.ModelPath);
        if (!rec.Mesh.MaterialAssetPath.empty()) m.Set("material_asset", rec.Mesh.MaterialAssetPath);
        if (!rec.Mesh.AlbedoTexturePath.empty()) m.Set("albedo_texture", rec.Mesh.AlbedoTexturePath);
        m.Set("base_color", Vec3ToJson(rec.Mesh.BaseColor));
        m.Set("metallic", rec.Mesh.Metallic);
        m.Set("roughness", rec.Mesh.Roughness);
        m.Set("emissive", rec.Mesh.Emissive);
        obj.Set("mesh", m);
    }
    if (rec.HasPointLight) {
        auto l = JsonValue::Object();
        l.Set("color", Vec3ToJson(rec.PointLight.Color));
        l.Set("intensity", rec.PointLight.Intensity);
        l.Set("radius", rec.PointLight.Radius);
        l.Set("flickers", rec.PointLight.Flickers);
        l.Set("is_spot", rec.PointLight.IsSpotLight);
        l.Set("cast_shadows", rec.PointLight.CastShadows);
        obj.Set("light", l);
    }
    if (rec.HasCollider) {
        auto c = JsonValue::Object();
        c.Set("enabled", rec.Collider.Enabled);
        const char* ctName = (rec.Collider.Type == ColliderType::Sphere) ? "sphere" :
                             (rec.Collider.Type == ColliderType::MeshAABB) ? "mesh_aabb" : "box";
        c.Set("type", ctName);
        c.Set("box_size", Vec3ToJson(rec.Collider.BoxSize));
        c.Set("sphere_radius", rec.Collider.SphereRadius);
        c.Set("is_walkable", rec.Collider.IsWalkable);
        c.Set("is_trigger", rec.Collider.IsTrigger);
        obj.Set("collider", c);
    }
    if (rec.HasRigidBody) {
        auto rb = JsonValue::Object();
        rb.Set("is_dynamic", rec.RigidBody.IsDynamic);
        rb.Set("mass", rec.RigidBody.Mass);
        rb.Set("gravity_scale", rec.RigidBody.GravityScale);
        obj.Set("rigidbody", rb);
    }
    if (rec.HasScript) {
        auto sc = JsonValue::Object();
        sc.Set("enabled", rec.Script.Enabled);
        sc.Set("path", rec.Script.Path);
        obj.Set("script", sc);
    }
    if (rec.HasInteractive) {
        auto inter = JsonValue::Object();
        inter.Set("prompt", rec.Interactive.PromptText);
        inter.Set("custom_tag", rec.Interactive.CustomTag);
        inter.Set("is_lit", rec.Interactive.IsLit);
        obj.Set("interactive", inter);
    }
    if (rec.HasAIController) {
        auto ai = JsonValue::Object();
        ai.Set("enabled", rec.AIController.Enabled);
        ai.Set("state", AIStateToString(rec.AIController.State));
        ai.Set("patrol_speed", rec.AIController.PatrolSpeed);
        ai.Set("chase_speed", rec.AIController.ChaseSpeed);
        ai.Set("attack_range", rec.AIController.AttackRange);
        obj.Set("ai", ai);
    }
    return obj;
}

// Shared entity configurator used by spawn_entity, batch_spawn_entities, and update_entity.
bool ApplyEntitySpec(Scene* scene, EntityRecord* rec, const JsonValue& spec,
                     EngineToolContext& ctx, std::string& outError) {
    if (!scene || !rec) {
        outError = "Invalid scene or entity record.";
        return false;
    }

    if (spec.Has("name") && spec.Get("name").IsString()) {
        rec->Tag.Tag = spec.Get("name").AsString();
    } else if (spec.Has("tag") && spec.Get("tag").IsString()) {
        rec->Tag.Tag = spec.Get("tag").AsString();
    }
    if (spec.Has("active")) rec->Tag.Active = spec.Get("active").AsBool(rec->Tag.Active);
    if (spec.Has("is_player")) rec->IsPlayer = spec.Get("is_player").AsBool(rec->IsPlayer);
    if (spec.Has("max_health")) rec->MaxHealth = static_cast<float>(spec.Get("max_health").AsDouble(rec->MaxHealth));
    if (spec.Has("health")) rec->Health = static_cast<float>(spec.Get("health").AsDouble(rec->Health));
    if (spec.Has("parent_id")) rec->ParentID = static_cast<uint32_t>(spec.Get("parent_id").AsInt(0));

    if (spec.Has("tags") && spec.Get("tags").IsArray()) {
        rec->Tag.Tags.clear();
        for (const auto& t : spec.Get("tags").AsArray()) {
            if (!t.AsString().empty()) rec->Tag.Tags.push_back(t.AsString());
        }
    }

    if (spec.Has("position")) {
        ReadVec3Arg(spec.Get("position"), rec->Transform.Position);
    }
    if (spec.Get("snap_to_ground").AsBool(false)) {
        const float yOff = static_cast<float>(spec.Get("y_offset").AsDouble(0.0));
        rec->Transform.Position.y = SampleTerrainHeight(ctx, rec->Transform.Position.x, rec->Transform.Position.z) + yOff;
    }
    if (spec.Has("rotation")) {
        ReadVec3Arg(spec.Get("rotation"), rec->Transform.Rotation);
    }
    if (spec.Has("scale")) {
        const JsonValue& sc = spec.Get("scale");
        if (sc.IsNumber()) {
            const float u = static_cast<float>(sc.AsDouble(1.0));
            rec->Transform.Scale = { u, u, u };
        } else {
            ReadVec3Arg(sc, rec->Transform.Scale);
        }
    }

    if (spec.Has("mesh") && spec.Get("mesh").IsObject()) {
        const JsonValue& m = spec.Get("mesh");
        if (m.Has("enabled") && !m.Get("enabled").AsBool(true)) {
            rec->HasMesh = false;
        } else {
            if (!rec->HasMesh) {
                rec->Mesh = MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble);
                rec->HasMesh = true;
            }
            if (m.Has("model_path") && !m.Get("model_path").AsString().empty()) {
                std::string relPath;
                if (!EngineToolDispatcher::ResolveSafeWorkspacePath(m.Get("model_path").AsString(), relPath, outError)) {
                    return false;
                }
                rec->Mesh.Shape = MeshShape::CustomModel;
                rec->Mesh.ModelPath = relPath;
                rec->Mesh.MaterialAssetPath.clear();
            } else if (m.Has("shape")) {
                rec->Mesh.Shape = ParseMeshShape(m.Get("shape").AsString());
            }
            if (m.Has("material")) rec->Mesh.MaterialType = ParseMaterialType(m.Get("material").AsString());
            if (m.Has("material_asset")) {
                const std::string rawMat = m.Get("material_asset").AsString();
                if (rawMat.empty()) {
                    rec->Mesh.MaterialAssetPath.clear();
                } else {
                    std::string relMat;
                    if (!EngineToolDispatcher::ResolveSafeWorkspacePath(rawMat, relMat, outError)) return false;
                    rec->Mesh.MaterialAssetPath = relMat;
                }
            }
            if (m.Has("albedo_texture")) rec->Mesh.AlbedoTexturePath = m.Get("albedo_texture").AsString();
            if (m.Has("normal_texture")) rec->Mesh.NormalTexturePath = m.Get("normal_texture").AsString();
            if (m.Has("roughness_texture")) rec->Mesh.RoughnessTexturePath = m.Get("roughness_texture").AsString();
            if (m.Has("base_color")) ReadVec3Arg(m.Get("base_color"), rec->Mesh.BaseColor);
            if (m.Has("metallic")) rec->Mesh.Metallic = static_cast<float>(m.Get("metallic").AsDouble(rec->Mesh.Metallic));
            if (m.Has("roughness")) rec->Mesh.Roughness = static_cast<float>(m.Get("roughness").AsDouble(rec->Mesh.Roughness));
            if (m.Has("ao")) rec->Mesh.AO = static_cast<float>(m.Get("ao").AsDouble(rec->Mesh.AO));
            if (m.Has("emissive")) rec->Mesh.Emissive = static_cast<float>(m.Get("emissive").AsDouble(rec->Mesh.Emissive));
            if (m.Has("triplanar")) rec->Mesh.UseTriplanar = m.Get("triplanar").AsBool(rec->Mesh.UseTriplanar);
            if (m.Has("triplanar_scale")) rec->Mesh.TriplanarScale = static_cast<float>(m.Get("triplanar_scale").AsDouble(rec->Mesh.TriplanarScale));
            if (m.Has("uv_scale")) ReadVec2Arg(m.Get("uv_scale"), rec->Mesh.UVScale);
        }
    }

    if (spec.Has("light") && spec.Get("light").IsObject()) {
        const JsonValue& l = spec.Get("light");
        if (l.Has("enabled") && !l.Get("enabled").AsBool(true)) {
            rec->HasPointLight = false;
        } else {
            if (!rec->HasPointLight) {
                rec->PointLight = PointLightComponent();
                rec->HasPointLight = true;
            }
            if (l.Has("color")) ReadVec3Arg(l.Get("color"), rec->PointLight.Color);
            if (l.Has("intensity")) rec->PointLight.Intensity = static_cast<float>(l.Get("intensity").AsDouble(rec->PointLight.Intensity));
            if (l.Has("radius")) rec->PointLight.Radius = static_cast<float>(l.Get("radius").AsDouble(rec->PointLight.Radius));
            if (l.Has("flickers")) rec->PointLight.Flickers = l.Get("flickers").AsBool(rec->PointLight.Flickers);
            if (l.Has("is_spot")) rec->PointLight.IsSpotLight = l.Get("is_spot").AsBool(rec->PointLight.IsSpotLight);
            if (l.Has("inner_cone")) rec->PointLight.InnerConeAngle = static_cast<float>(l.Get("inner_cone").AsDouble(rec->PointLight.InnerConeAngle));
            if (l.Has("outer_cone")) rec->PointLight.OuterConeAngle = static_cast<float>(l.Get("outer_cone").AsDouble(rec->PointLight.OuterConeAngle));
            if (l.Has("cast_shadows")) rec->PointLight.CastShadows = l.Get("cast_shadows").AsBool(rec->PointLight.CastShadows);
        }
    }

    if (spec.Has("collider") && spec.Get("collider").IsObject()) {
        const JsonValue& c = spec.Get("collider");
        if (c.Has("enabled") && !c.Get("enabled").AsBool(true)) {
            if (!rec->HasCollider) {
                rec->Collider = ColliderComponent();
                rec->HasCollider = true;
            }
            rec->Collider.Enabled = false;
        } else {
            if (!rec->HasCollider) {
                rec->Collider = ColliderComponent();
                rec->HasCollider = true;
            }
            rec->Collider.Enabled = true;
            if (c.Has("type")) rec->Collider.Type = ParseColliderType(c.Get("type").AsString());
            if (c.Has("center")) ReadVec3Arg(c.Get("center"), rec->Collider.CenterOffset);
            if (c.Has("box_size")) ReadVec3Arg(c.Get("box_size"), rec->Collider.BoxSize);
            if (c.Has("sphere_radius")) rec->Collider.SphereRadius = static_cast<float>(c.Get("sphere_radius").AsDouble(rec->Collider.SphereRadius));
            if (c.Has("is_walkable")) rec->Collider.IsWalkable = c.Get("is_walkable").AsBool(rec->Collider.IsWalkable);
            if (c.Has("is_trigger")) rec->Collider.IsTrigger = c.Get("is_trigger").AsBool(rec->Collider.IsTrigger);
            if (c.Has("align_bottom")) rec->Collider.AlignBottom = c.Get("align_bottom").AsBool(rec->Collider.AlignBottom);
            if (c.Get("fit_to_mesh").AsBool(false)) {
                Entity ent(rec->ID, scene);
                ent.FitColliderToMesh();
            }
        }
    }

    if (spec.Has("rigidbody") && spec.Get("rigidbody").IsObject()) {
        const JsonValue& rb = spec.Get("rigidbody");
        if (rb.Has("enabled") && !rb.Get("enabled").AsBool(true)) {
            rec->HasRigidBody = false;
        } else {
            if (!rec->HasRigidBody) {
                rec->RigidBody = RigidBodyComponent();
                rec->HasRigidBody = true;
            }
            if (rb.Has("is_dynamic")) rec->RigidBody.IsDynamic = rb.Get("is_dynamic").AsBool(rec->RigidBody.IsDynamic);
            if (rb.Has("collider")) rec->RigidBody.Collider = ParsePhysicsCollider(rb.Get("collider").AsString());
            if (rb.Has("mass")) rec->RigidBody.Mass = static_cast<float>(rb.Get("mass").AsDouble(rec->RigidBody.Mass));
            if (rb.Has("restitution")) rec->RigidBody.Restitution = static_cast<float>(rb.Get("restitution").AsDouble(rec->RigidBody.Restitution));
            if (rb.Has("friction")) rec->RigidBody.Friction = static_cast<float>(rb.Get("friction").AsDouble(rec->RigidBody.Friction));
            if (rb.Has("gravity_scale")) rec->RigidBody.GravityScale = static_cast<float>(rb.Get("gravity_scale").AsDouble(rec->RigidBody.GravityScale));
            if (rb.Has("box_extents")) ReadVec3Arg(rb.Get("box_extents"), rec->RigidBody.BoxExtents);
            if (rb.Has("sphere_radius")) rec->RigidBody.SphereRadius = static_cast<float>(rb.Get("sphere_radius").AsDouble(rec->RigidBody.SphereRadius));
        }
    }

    if (spec.Has("script") && spec.Get("script").IsObject()) {
        const JsonValue& sc = spec.Get("script");
        if (sc.Has("enabled") && !sc.Get("enabled").AsBool(true) && !sc.Has("path")) {
            rec->Script.Enabled = false;
        } else {
            if (!rec->HasScript) {
                rec->Script = ScriptComponent();
                rec->HasScript = true;
            }
            rec->Script.Enabled = sc.Get("enabled").AsBool(true);
            if (sc.Has("path")) {
                std::string relScript;
                if (!EngineToolDispatcher::ResolveSafeWorkspacePath(sc.Get("path").AsString(), relScript, outError)) {
                    return false;
                }
                rec->Script.Path = relScript;
            }
            if (ctx.ScriptsPtr && rec->Script.Enabled && !rec->Script.Path.empty() && sc.Get("hot_reload").AsBool(true)) {
                ctx.ScriptsPtr->AttachOrReloadScript(rec->ID, rec->Script.Path);
            }
        }
    }

    if (spec.Has("interactive") && spec.Get("interactive").IsObject()) {
        const JsonValue& in = spec.Get("interactive");
        if (in.Has("enabled") && !in.Get("enabled").AsBool(true)) {
            rec->HasInteractive = false;
        } else {
            if (!rec->HasInteractive) {
                rec->Interactive = InteractiveComponent();
                rec->HasInteractive = true;
            }
            if (in.Has("type")) rec->Interactive.Type = ParseInteractiveType(in.Get("type").AsString());
            if (in.Has("prompt")) rec->Interactive.PromptText = in.Get("prompt").AsString();
            if (in.Has("custom_tag")) rec->Interactive.CustomTag = in.Get("custom_tag").AsString();
            if (in.Has("index")) rec->Interactive.Index = static_cast<int>(in.Get("index").AsInt(0));
            if (in.Has("is_lit")) rec->Interactive.IsLit = in.Get("is_lit").AsBool(true);
            if (in.Has("note_title")) rec->Interactive.NoteTitle = in.Get("note_title").AsString();
            if (in.Has("note_body")) rec->Interactive.NoteBody = in.Get("note_body").AsString();
        }
    }

    if (spec.Has("trigger") && spec.Get("trigger").IsObject()) {
        const JsonValue& tr = spec.Get("trigger");
        if (tr.Has("enabled") && !tr.Get("enabled").AsBool(true)) {
            rec->HasTriggerVolume = false;
        } else {
            if (!rec->HasTriggerVolume) {
                rec->TriggerVolume = TriggerVolumeComponent();
                rec->HasTriggerVolume = true;
            }
            if (tr.Has("action")) rec->TriggerVolume.Action = ParseTriggerAction(tr.Get("action").AsString());
            if (tr.Has("center")) ReadVec3Arg(tr.Get("center"), rec->TriggerVolume.Center);
            if (tr.Has("extents")) ReadVec3Arg(tr.Get("extents"), rec->TriggerVolume.Extents);
            if (tr.Has("trigger_once")) rec->TriggerVolume.TriggerOnce = tr.Get("trigger_once").AsBool(true);
            if (tr.Has("cooldown")) rec->TriggerVolume.Cooldown = static_cast<float>(tr.Get("cooldown").AsDouble(0.0));
            if (tr.Has("event_message")) rec->TriggerVolume.EventMessage = tr.Get("event_message").AsString();
            if (tr.Has("target_level")) rec->TriggerVolume.TargetLevel = tr.Get("target_level").AsString();
            if (tr.Has("script_event")) rec->TriggerVolume.ScriptEvent = tr.Get("script_event").AsString();
        }
    }

    if (spec.Has("ai") && spec.Get("ai").IsObject()) {
        const JsonValue& ai = spec.Get("ai");
        if (ai.Has("enabled") && !ai.Get("enabled").AsBool(true) && !ai.Has("state")) {
            rec->HasAIController = false;
        } else {
            if (!rec->HasAIController) {
                rec->AIController = AIControllerComponent();
                rec->HasAIController = true;
            }
            rec->AIController.Enabled = ai.Get("enabled").AsBool(true);
            if (ai.Has("state")) rec->AIController.State = ParseAIState(ai.Get("state").AsString());
            if (ai.Has("patrol_speed")) rec->AIController.PatrolSpeed = static_cast<float>(ai.Get("patrol_speed").AsDouble(rec->AIController.PatrolSpeed));
            if (ai.Has("chase_speed")) rec->AIController.ChaseSpeed = static_cast<float>(ai.Get("chase_speed").AsDouble(rec->AIController.ChaseSpeed));
            if (ai.Has("attack_range")) rec->AIController.AttackRange = static_cast<float>(ai.Get("attack_range").AsDouble(rec->AIController.AttackRange));
            if (ai.Has("attack_cooldown")) rec->AIController.AttackCooldown = static_cast<float>(ai.Get("attack_cooldown").AsDouble(rec->AIController.AttackCooldown));
            if (ai.Has("behavior_tree")) rec->AIController.BehaviorTreeName = ai.Get("behavior_tree").AsString();
            if (ai.Has("waypoints") && ai.Get("waypoints").IsArray()) {
                rec->AIController.PatrolWaypoints.clear();
                for (const auto& wp : ai.Get("waypoints").AsArray()) {
                    Vec3 p{};
                    if (ReadVec3Arg(wp, p)) rec->AIController.PatrolWaypoints.push_back(p);
                }
            }
        }
    }

    if (spec.Has("particle") && spec.Get("particle").IsObject()) {
        const JsonValue& pe = spec.Get("particle");
        if (pe.Has("enabled") && !pe.Get("enabled").AsBool(true)) {
            rec->HasParticleEmitter = false;
        } else {
            if (!rec->HasParticleEmitter) {
                rec->ParticleEmitter = ParticleEmitterComponent();
                rec->HasParticleEmitter = true;
            }
            rec->ParticleEmitter.Enabled = true;
            if (pe.Has("type")) rec->ParticleEmitter.Type = ParseEmitterType(pe.Get("type").AsString());
            if (pe.Has("spawn_rate")) rec->ParticleEmitter.SpawnRate = static_cast<float>(pe.Get("spawn_rate").AsDouble(rec->ParticleEmitter.SpawnRate));
            if (pe.Has("tint")) ReadVec3Arg(pe.Get("tint"), rec->ParticleEmitter.TintColor);
            if (pe.Has("size")) rec->ParticleEmitter.ParticleSize = static_cast<float>(pe.Get("size").AsDouble(rec->ParticleEmitter.ParticleSize));
            if (pe.Has("lifetime")) rec->ParticleEmitter.Lifetime = static_cast<float>(pe.Get("lifetime").AsDouble(rec->ParticleEmitter.Lifetime));
            if (pe.Has("speed")) rec->ParticleEmitter.Speed = static_cast<float>(pe.Get("speed").AsDouble(rec->ParticleEmitter.Speed));
            if (pe.Has("radius")) rec->ParticleEmitter.SpawnRadius = static_cast<float>(pe.Get("radius").AsDouble(rec->ParticleEmitter.SpawnRadius));
        }
    }

    if (spec.Has("audio") && spec.Get("audio").IsObject()) {
        const JsonValue& au = spec.Get("audio");
        if (au.Has("enabled") && !au.Get("enabled").AsBool(true)) {
            rec->HasAudioSource = false;
        } else {
            if (!rec->HasAudioSource) {
                rec->AudioSource = AudioSourceComponent();
                rec->HasAudioSource = true;
            }
            if (au.Has("clip_path")) {
                std::string relClip;
                if (!au.Get("clip_path").AsString().empty() &&
                    !EngineToolDispatcher::ResolveSafeWorkspacePath(au.Get("clip_path").AsString(), relClip, outError)) {
                    return false;
                }
                rec->AudioSource.ClipPath = relClip;
            }
            if (au.Has("volume")) rec->AudioSource.Volume = static_cast<float>(au.Get("volume").AsDouble(rec->AudioSource.Volume));
            if (au.Has("pitch")) rec->AudioSource.Pitch = static_cast<float>(au.Get("pitch").AsDouble(rec->AudioSource.Pitch));
            if (au.Has("spatial_3d")) rec->AudioSource.Spatial3D = au.Get("spatial_3d").AsBool(rec->AudioSource.Spatial3D);
            if (au.Has("min_distance")) rec->AudioSource.MinDistance = static_cast<float>(au.Get("min_distance").AsDouble(rec->AudioSource.MinDistance));
            if (au.Has("max_distance")) rec->AudioSource.MaxDistance = static_cast<float>(au.Get("max_distance").AsDouble(rec->AudioSource.MaxDistance));
            if (au.Has("loop")) rec->AudioSource.Loop = au.Get("loop").AsBool(rec->AudioSource.Loop);
            if (au.Has("play_on_start")) rec->AudioSource.PlayOnStart = au.Get("play_on_start").AsBool(rec->AudioSource.PlayOnStart);
        }
    }

    if (spec.Has("camera") && spec.Get("camera").IsObject()) {
        const JsonValue& cam = spec.Get("camera");
        if (cam.Has("enabled") && !cam.Get("enabled").AsBool(true)) {
            rec->HasCamera = false;
        } else {
            if (!rec->HasCamera) {
                rec->Camera = CameraComponent();
                rec->HasCamera = true;
            }
            if (cam.Has("fov")) rec->Camera.FOV = static_cast<float>(cam.Get("fov").AsDouble(rec->Camera.FOV));
            if (cam.Has("near_plane")) rec->Camera.NearPlane = static_cast<float>(cam.Get("near_plane").AsDouble(rec->Camera.NearPlane));
            if (cam.Has("far_plane")) rec->Camera.FarPlane = static_cast<float>(cam.Get("far_plane").AsDouble(rec->Camera.FarPlane));
            if (cam.Has("is_primary")) rec->Camera.IsPrimary = cam.Get("is_primary").AsBool(rec->Camera.IsPrimary);
            if (cam.Has("is_orthographic")) rec->Camera.IsOrthographic = cam.Get("is_orthographic").AsBool(rec->Camera.IsOrthographic);
            if (cam.Has("ortho_size")) rec->Camera.OrthoSize = static_cast<float>(cam.Get("ortho_size").AsDouble(rec->Camera.OrthoSize));
        }
    }

    return true;
}

bool DownloadPolyHavenFilesSync(const std::string& assetId, std::string& outGltfPath, std::string& outErr) {
    const std::string assetDir = "assets/models/polyhaven/" + assetId;
    std::error_code ec;
    std::filesystem::create_directories(assetDir, ec);
    outGltfPath = assetDir + "/" + assetId + "_1k.gltf";

    if (std::filesystem::exists(outGltfPath) && std::filesystem::file_size(outGltfPath, ec) > 64) {
        return true;
    }

    const std::string apiUrl = "https://api.polyhaven.com/files/" + assetId;
    const std::string filesJsonStr = HttpUtility::HttpGetWithHeaders(apiUrl, "");
    if (!filesJsonStr.empty()) {
        std::string parseErr;
        JsonValue filesJson = JsonValue::Parse(filesJsonStr, &parseErr).value_or(JsonValue());
        if (filesJson.IsObject()) {
            const JsonValue& gltfRoot = filesJson.Get("gltf");
            const JsonValue* chosen = nullptr;
            for (const char* res : { "1k", "2k", "4k" }) {
                if (gltfRoot.Has(res) && gltfRoot.Get(res).Has("gltf")) {
                    chosen = &gltfRoot.Get(res).Get("gltf");
                    break;
                }
            }
            if (chosen && chosen->IsObject()) {
                const std::string mainUrl = chosen->Get("url").AsString();
                if (!mainUrl.empty() && HttpUtility::HttpDownloadFile(mainUrl, outGltfPath)) {
                    const JsonValue& inc = chosen->Get("include");
                    if (inc.IsObject()) {
                        for (const auto& [incRel, incInfo] : inc.AsObject()) {
                            std::string safeIncRel;
                            std::string dummyErr;
                            if (!EngineToolDispatcher::ResolveSafeWorkspacePath(assetDir + "/" + incRel, safeIncRel, dummyErr)) {
                                continue;
                            }
                            const std::string incUrl = incInfo.Get("url").AsString();
                            if (incUrl.empty()) continue;
                            std::filesystem::create_directories(std::filesystem::path(safeIncRel).parent_path(), ec);
                            HttpUtility::HttpDownloadFile(incUrl, safeIncRel);
                            const size_t diffPos = incRel.find("_diff_1k.jpg");
                            if (diffPos != std::string::npos) {
                                std::string alphaRel = incRel;
                                alphaRel.replace(diffPos, 12, "_alpha_1k.jpg");
                                std::string safeAlphaPath;
                                if (EngineToolDispatcher::ResolveSafeWorkspacePath(assetDir + "/" + alphaRel, safeAlphaPath, dummyErr)) {
                                    const std::string alphaName = std::filesystem::path(alphaRel).filename().string();
                                    if (!HttpUtility::HttpDownloadFile("https://dl.polyhaven.org/file/ph-assets/Models/jpg/1k/" + assetId + "/" + alphaName, safeAlphaPath)) {
                                        std::filesystem::remove(safeAlphaPath, ec);
                                    }
                                }
                            }
                        }
                    }
                    if (std::filesystem::exists(outGltfPath)) return true;
                }
            }
        }
    }

    // Fallback direct PolyHaven CDN URLs
    const std::string baseUrl = "https://dl.polyhaven.org/file/ph-assets/Models/gltf/1k/" + assetId + "/";
    if (HttpUtility::HttpDownloadFile(baseUrl + assetId + "_1k.gltf", outGltfPath)) {
        HttpUtility::HttpDownloadFile(baseUrl + assetId + ".bin", assetDir + "/" + assetId + ".bin");
        std::filesystem::create_directories(assetDir + "/textures", ec);
        for (const char* suffix : { "_diff_1k.jpg", "_nor_gl_1k.jpg", "_arm_1k.jpg", "_rough_1k.jpg" }) {
            const std::string fname = assetId + suffix;
            HttpUtility::HttpDownloadFile(baseUrl + "textures/" + fname, assetDir + "/textures/" + fname);
        }
        if (std::filesystem::exists(outGltfPath)) return true;
    }

    outErr = "Failed to download PolyHaven asset '" + assetId + "' (network offline or invalid asset ID).";
    return false;
}

ToolExecutionResult ErrorResult(const std::string& msg) {
    ToolExecutionResult r;
    r.Success = false;
    r.Data = JsonValue::Object();
    r.Data.Set("error", msg);
    r.TextSummary = msg;
    return r;
}

ToolExecutionResult OkResult(JsonValue data, const std::string& summary) {
    ToolExecutionResult r;
    r.Success = true;
    r.Data = std::move(data);
    r.TextSummary = summary;
    return r;
}

// Schema builder helpers
JsonValue PropStr(const std::string& desc) {
    auto o = JsonValue::Object();
    o.Set("type", "string");
    o.Set("description", desc);
    return o;
}

JsonValue PropNum(const std::string& desc) {
    auto o = JsonValue::Object();
    o.Set("type", "number");
    o.Set("description", desc);
    return o;
}

JsonValue PropInt(const std::string& desc) {
    auto o = JsonValue::Object();
    o.Set("type", "integer");
    o.Set("description", desc);
    return o;
}

JsonValue PropBool(const std::string& desc) {
    auto o = JsonValue::Object();
    o.Set("type", "boolean");
    o.Set("description", desc);
    return o;
}

JsonValue PropVec3(const std::string& desc) {
    auto item = JsonValue::Object();
    item.Set("type", "number");
    auto o = JsonValue::Object();
    o.Set("type", "array");
    o.Set("items", item);
    o.Set("description", desc);
    return o;
}

JsonValue PropStringArray(const std::string& desc) {
    auto item = JsonValue::Object();
    item.Set("type", "string");
    auto o = JsonValue::Object();
    o.Set("type", "array");
    o.Set("items", item);
    o.Set("description", desc);
    return o;
}

JsonValue MakeObjectSchema(std::vector<std::pair<std::string, JsonValue>> props,
                           std::vector<std::string> required = {}) {
    auto pObj = JsonValue::Object();
    for (auto& [k, v] : props) pObj.Set(k, std::move(v));
    auto schema = JsonValue::Object();
    schema.Set("type", "object");
    schema.Set("properties", pObj);
    if (!required.empty()) {
        auto reqArr = JsonValue::Array();
        for (const auto& r : required) reqArr.PushBack(r);
        schema.Set("required", reqArr);
    }
    return schema;
}

JsonValue EntityComponentSchemaProps() {
    auto p = JsonValue::Object();
    p.Set("name", PropStr("Entity display name / tag"));
    p.Set("active", PropBool("Whether entity is active"));
    p.Set("is_player", PropBool("Mark entity as player spawn / actor"));
    p.Set("parent_id", PropInt("Optional parent entity ID for hierarchy"));
    p.Set("health", PropNum("Current health"));
    p.Set("max_health", PropNum("Max health"));
    p.Set("tags", PropStringArray("Gameplay tags"));
    p.Set("position", PropVec3("[x, y, z] world/local position"));
    p.Set("snap_to_ground", PropBool("Snap Y onto terrain surface height at X,Z"));
    p.Set("y_offset", PropNum("Vertical offset added when snap_to_ground=true"));
    p.Set("rotation", PropVec3("[rx, ry, rz] Euler degrees"));
    p.Set("scale", PropVec3("[sx, sy, sz] scale"));
    p.Set("mesh", MakeObjectSchema({
        {"enabled", PropBool("Attach/remove mesh")},
        {"shape", PropStr("cube | cylinder | sphere | custom | none")},
        {"material", PropStr("cobblestone | marble | wood | gold")},
        {"model_path", PropStr("Relative path to .obj/.gltf/.glb/.fbx")},
        {"material_asset", PropStr("Relative path to .hela_mat")},
        {"albedo_texture", PropStr("Relative path to albedo texture")},
        {"base_color", PropVec3("[r, g, b] 0..1")},
        {"metallic", PropNum("0..1")},
        {"roughness", PropNum("0..1")},
        {"emissive", PropNum("Emissive glow multiplier")},
        {"triplanar", PropBool("Enable triplanar mapping")},
        {"triplanar_scale", PropNum("Triplanar texture tiling")},
        {"uv_scale", MakeObjectSchema({{"x", PropNum("U")}, {"y", PropNum("V")}})}
    }));
    p.Set("light", MakeObjectSchema({
        {"enabled", PropBool("Attach/remove light")},
        {"color", PropVec3("[r, g, b] 0..1")},
        {"intensity", PropNum("Light brightness")},
        {"radius", PropNum("Attenuation radius")},
        {"flickers", PropBool("Torch fire flicker effect")},
        {"is_spot", PropBool("Spot light mode")},
        {"inner_cone", PropNum("Inner cone degrees")},
        {"outer_cone", PropNum("Outer cone degrees")},
        {"cast_shadows", PropBool("Dynamic shadows")}
    }));
    p.Set("collider", MakeObjectSchema({
        {"enabled", PropBool("Enable/disable collider (false explicitly disables automatic mesh collision)")},
        {"type", PropStr("box | sphere | mesh_aabb (mesh_aabb uses exact Jolt 3D MeshShape for custom models)")},
        {"fit_to_mesh", PropBool("Auto-fit exact 3D mesh collider from model")},
        {"center", PropVec3("[x, y, z] local offset")},
        {"box_size", PropVec3("[x, y, z] local size relative to actor scale (use [1,1,1] for scaled cubes!)")},
        {"sphere_radius", PropNum("Radius for sphere")},
        {"is_walkable", PropBool("Player can walk on top")},
        {"is_trigger", PropBool("Overlap only, non-blocking")},
        {"align_bottom", PropBool("Base sits flush at position.y")}
    }));
    p.Set("rigidbody", MakeObjectSchema({
        {"enabled", PropBool("Attach/remove physics RigidBody")},
        {"is_dynamic", PropBool("True = movable physics body; false = static")},
        {"collider", PropStr("box | sphere | capsule | plane | terrain")},
        {"mass", PropNum("Mass in kg")},
        {"restitution", PropNum("Bounciness 0..1")},
        {"friction", PropNum("Friction 0..1")},
        {"gravity_scale", PropNum("Gravity multiplier")},
        {"box_extents", PropVec3("[hx, hy, hz] half-extents")},
        {"sphere_radius", PropNum("Sphere radius")}
    }));
    p.Set("script", MakeObjectSchema({
        {"enabled", PropBool("Enable Lua script")},
        {"path", PropStr("Relative .lua path (e.g. assets/scripts/my_enemy.lua)")},
        {"hot_reload", PropBool("Compile/reload immediately if engine is live")}
    }));
    p.Set("interactive", MakeObjectSchema({
        {"enabled", PropBool("Attach/remove interactive")},
        {"type", PropStr("generic | door | chest | switch | pickup | destructible | brazier | relic | urn | dummy | ladder | note")},
        {"prompt", PropStr("Interaction HUD prompt text")},
        {"custom_tag", PropStr("Custom identifier")},
        {"is_lit", PropBool("Lit state (e.g. braziers)")},
        {"note_title", PropStr("Story note title")},
        {"note_body", PropStr("Story note text")}
    }));
    p.Set("trigger", MakeObjectSchema({
        {"enabled", PropBool("Attach/remove trigger volume")},
        {"action", PropStr("none | notification | load_level | execute_script | awaken_boss | lock_gate | pickup_sword | heal_hero | victory_gate | checkpoint | play_cutscene | start_dialogue")},
        {"center", PropVec3("[x, y, z] offset")},
        {"extents", PropVec3("[hx, hy, hz] half-extents")},
        {"trigger_once", PropBool("Fire only once")},
        {"cooldown", PropNum("Seconds before re-trigger")},
        {"event_message", PropStr("Notification text / dialogue start node")},
        {"target_level", PropStr("Scene / dialogue / cutscene path")},
        {"script_event", PropStr("Lua event name")}
    }));
    p.Set("ai", MakeObjectSchema({
        {"enabled", PropBool("Attach/remove AI controller")},
        {"state", PropStr("idle | patrol | alert | chase | attack | flee")},
        {"patrol_speed", PropNum("Patrol speed m/s")},
        {"chase_speed", PropNum("Chase speed m/s")},
        {"attack_range", PropNum("Attack range meters")},
        {"attack_cooldown", PropNum("Attack cooldown seconds")},
        {"behavior_tree", PropStr("Behavior tree name")}
    }));
    p.Set("particle", MakeObjectSchema({
        {"enabled", PropBool("Attach/remove particle emitter")},
        {"type", PropStr("campfire | embers | portal | dust | smoke")},
        {"spawn_rate", PropNum("Particles/sec")},
        {"tint", PropVec3("[r, g, b]")},
        {"size", PropNum("Particle size")},
        {"lifetime", PropNum("Seconds")},
        {"speed", PropNum("Speed")},
        {"radius", PropNum("Spawn radius")}
    }));
    p.Set("audio", MakeObjectSchema({
        {"enabled", PropBool("Attach/remove AudioSource")},
        {"clip_path", PropStr("Relative .wav/.mp3 path")},
        {"volume", PropNum("0..1")},
        {"spatial_3d", PropBool("3D positional audio")},
        {"loop", PropBool("Loop playback")},
        {"play_on_start", PropBool("Autoplay")}
    }));
    return p;
}

// =============================================================================
// Tool Handlers
// =============================================================================
ToolExecutionResult HandleGetEngineStatus(const JsonValue&, EngineToolContext& ctx) {
    auto d = JsonValue::Object();
    d.Set("mode", ctx.IsLiveEditor ? "live_editor" : "headless");
    d.Set("runtime_initialized", ctx.IsRuntimeInitialized);
    d.Set("working_directory", std::filesystem::current_path().generic_string());
    if (ctx.ScenePtr) {
        d.Set("scene_title", ctx.ScenePtr->GetSettings().Title);
        d.Set("scene_path", ctx.ScenePtr->GetCurrentScenePath());
        d.Set("scene_state", SceneStateToString(ctx.ScenePtr->GetState()));
        d.Set("gameplay_mode", GameplayModeToString(ctx.ScenePtr->GetGameplayMode()));
        d.Set("entity_count", static_cast<int64_t>(ctx.ScenePtr->GetEntities().size()));
        d.Set("time_of_day", ctx.ScenePtr->GetTimeOfDay());
        d.Set("fog_density", ctx.ScenePtr->GetFogDensity());
        d.Set("sun_intensity", ctx.ScenePtr->GetSunIntensity());
        d.Set("hud_enabled", ctx.ScenePtr->IsHUDCanvasEnabled());
        d.Set("has_terrain", ctx.ScenePtr->HasAnyTerrain());
    }
    if (ctx.CameraPtr) {
        auto cam = JsonValue::Object();
        cam.Set("position", Vec3ToJson(ctx.CameraPtr->GetPosition()));
        cam.Set("yaw", ctx.CameraPtr->GetYaw());
        cam.Set("pitch", ctx.CameraPtr->GetPitch());
        cam.Set("fly_mode", ctx.CameraPtr->IsFlyMode());
        cam.Set("third_person", ctx.CameraPtr->IsThirdPerson());
        d.Set("camera", cam);
    }
    if (ctx.RendererPtr) {
        auto ren = JsonValue::Object();
        ren.Set("weather", WeatherTypeToString(ctx.RendererPtr->GetWeather()));
        ren.Set("draw_calls", static_cast<int64_t>(ctx.RendererPtr->GetDrawCallCount()));
        ren.Set("drawn_entities", static_cast<int64_t>(ctx.RendererPtr->GetDrawnEntityCount()));
        ren.Set("triangles", static_cast<int64_t>(ctx.RendererPtr->GetRenderedTriangles()));
        if (auto* fsr = ctx.RendererPtr->GetFSRSystem()) {
            const auto& st = fsr->GetStats();
            ren.Set("fps", st.BaseFPS);
            ren.Set("effective_fps", st.EffectiveFPS);
            ren.Set("frame_time_ms", st.FrameLatencyMs);
            ren.Set("render_width", static_cast<int64_t>(st.RenderWidth));
            ren.Set("render_height", static_cast<int64_t>(st.RenderHeight));
            ren.Set("display_width", static_cast<int64_t>(st.DisplayWidth));
            ren.Set("display_height", static_cast<int64_t>(st.DisplayHeight));
        }
        if (auto* w = ctx.RendererPtr->GetWaterSystem()) {
            ren.Set("water_enabled", w->IsEnabled());
        }
        if (auto* f = ctx.RendererPtr->GetFoliageSystem()) {
            ren.Set("foliage_count", f->GetInstanceCount());
        }
        d.Set("renderer", ren);
    }
    return OkResult(std::move(d), "Engine status retrieved.");
}

ToolExecutionResult HandleGetSceneOverview(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene loaded.");
    const std::string filter = args.Get("filter").AsString();
    const bool includeDetails = args.Get("include_details").AsBool(false);
    const int limit = std::clamp(static_cast<int>(args.Get("limit").AsInt(120)), 1, 500);

    auto d = JsonValue::Object();
    d.Set("title", ctx.ScenePtr->GetSettings().Title);
    d.Set("scene_path", ctx.ScenePtr->GetCurrentScenePath());
    d.Set("state", SceneStateToString(ctx.ScenePtr->GetState()));
    d.Set("gameplay_mode", GameplayModeToString(ctx.ScenePtr->GetGameplayMode()));
    d.Set("weapons_enabled", ctx.ScenePtr->AreWeaponsEnabled());
    d.Set("first_person", ctx.ScenePtr->IsFirstPerson());
    d.Set("time_of_day", ctx.ScenePtr->GetTimeOfDay());
    d.Set("fog_density", ctx.ScenePtr->GetFogDensity());
    d.Set("sun_intensity", ctx.ScenePtr->GetSunIntensity());
    d.Set("total_entities", static_cast<int64_t>(ctx.ScenePtr->GetEntities().size()));

    const TerrainSnapshot& snap = ctx.ScenePtr->GetTerrainSnapshot();
    auto ter = JsonValue::Object();
    ter.Set("has_data", snap.HasData || ctx.ScenePtr->HasAnyTerrain());
    ter.Set("resolution", snap.Resolution);
    ter.Set("world_size", snap.WorldSize);
    ter.Set("height_scale", snap.HeightScale);
    d.Set("terrain", ter);

    auto entities = JsonValue::Array();
    int added = 0;
    for (const auto& rec : ctx.ScenePtr->GetEntities()) {
        if (!filter.empty() && !ContainsICase(rec.Tag.Tag, filter)) continue;
        if (added++ >= limit) break;
        entities.PushBack(EntityToJson(ctx.ScenePtr, rec, includeDetails));
    }
    d.Set("entities", entities);
    return OkResult(std::move(d), "Scene overview retrieved.");
}

ToolExecutionResult HandleListEntities(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene loaded.");
    const std::string tagContains = args.Get("tag_contains").AsString();
    const std::string comp = ToLower(args.Get("component").AsString());
    const int limit = std::clamp(static_cast<int>(args.Get("limit").AsInt(100)), 1, 500);
    Vec3 nearPos{};
    const bool useRadius = args.Has("near_position") && ReadVec3Arg(args.Get("near_position"), nearPos);
    const float radius = static_cast<float>(args.Get("radius").AsDouble(10.0));

    auto arr = JsonValue::Array();
    for (const auto& rec : ctx.ScenePtr->GetEntities()) {
        if (!tagContains.empty() && !ContainsICase(rec.Tag.Tag, tagContains)) continue;
        if (!comp.empty()) {
            bool match = false;
            if (comp == "mesh") match = rec.HasMesh;
            else if (comp == "light") match = rec.HasPointLight;
            else if (comp == "collider") match = rec.HasCollider;
            else if (comp == "rigidbody") match = rec.HasRigidBody;
            else if (comp == "script") match = rec.HasScript;
            else if (comp == "interactive") match = rec.HasInteractive;
            else if (comp == "trigger") match = rec.HasTriggerVolume;
            else if (comp == "ai") match = rec.HasAIController;
            else if (comp == "particle") match = rec.HasParticleEmitter;
            else if (comp == "audio") match = rec.HasAudioSource;
            else if (comp == "player") match = rec.IsPlayer;
            if (!match) continue;
        }
        if (useRadius) {
            if ((rec.Transform.Position - nearPos).Length() > radius) continue;
        }
        arr.PushBack(EntityToJson(ctx.ScenePtr, rec, false));
        if (static_cast<int>(arr.Size()) >= limit) break;
    }

    auto res = JsonValue::Object();
    res.Set("count", static_cast<int64_t>(arr.Size()));
    res.Set("entities", arr);
    return OkResult(std::move(res), "Listed " + std::to_string(arr.Size()) + " entities.");
}

ToolExecutionResult HandleGetEntity(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene loaded.");
    const EntityRecord* rec = FindTargetEntity(ctx.ScenePtr, args);
    if (!rec) return ErrorResult("Entity not found.");
    return OkResult(EntityToJson(ctx.ScenePtr, *rec, true), "Retrieved entity '" + rec->Tag.Tag + "'.");
}

ToolExecutionResult HandleSpawnEntity(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene loaded.");
    MaybePushUndo(ctx);

    const std::string name = args.Get("name").AsString("Entity");
    Entity ent = ctx.ScenePtr->CreateEntity(name);
    EntityRecord* rec = ctx.ScenePtr->FindRecord(ent.GetID());
    std::string err;
    if (!ApplyEntitySpec(ctx.ScenePtr, rec, args, ctx, err)) {
        ctx.ScenePtr->DestroyEntity(ent);
        return ErrorResult(err);
    }
    return OkResult(EntityToJson(ctx.ScenePtr, *rec, true),
                    "Spawned entity '" + rec->Tag.Tag + "' (ID " + std::to_string(rec->ID) + ").");
}

ToolExecutionResult HandleBatchSpawnEntities(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene loaded.");
    const JsonValue& items = args.Get("entities");
    if (!items.IsArray() || items.Size() == 0) {
        return ErrorResult("'entities' must be a non-empty array of entity specs.");
    }
    if (items.Size() > 250) {
        return ErrorResult("batch_spawn_entities supports up to 250 entities per call.");
    }

    MaybePushUndo(ctx);
    auto spawned = JsonValue::Array();
    for (size_t i = 0; i < items.Size(); ++i) {
        const JsonValue& spec = items.At(i);
        const std::string name = spec.Get("name").AsString("Entity_" + std::to_string(i + 1));
        Entity ent = ctx.ScenePtr->CreateEntity(name);
        EntityRecord* rec = ctx.ScenePtr->FindRecord(ent.GetID());
        std::string err;
        if (!ApplyEntitySpec(ctx.ScenePtr, rec, spec, ctx, err)) {
            ctx.ScenePtr->DestroyEntity(ent);
            return ErrorResult("Entity #" + std::to_string(i) + " failed: " + err);
        }
        spawned.PushBack(EntityToJson(ctx.ScenePtr, *rec, false));
    }

    auto out = JsonValue::Object();
    out.Set("spawned_count", static_cast<int64_t>(spawned.Size()));
    out.Set("entities", spawned);
    return OkResult(std::move(out), "Batch-spawned " + std::to_string(spawned.Size()) + " entities.");
}

ToolExecutionResult HandleUpdateEntity(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene loaded.");
    EntityRecord* rec = FindTargetEntity(ctx.ScenePtr, args);
    if (!rec) return ErrorResult("Target entity not found.");
    MaybePushUndo(ctx);

    // Support both flat fields on args and nested args.updates
    const JsonValue& spec = (args.Has("updates") && args.Get("updates").IsObject()) ? args.Get("updates") : args;
    std::string err;
    if (!ApplyEntitySpec(ctx.ScenePtr, rec, spec, ctx, err)) {
        return ErrorResult(err);
    }
    return OkResult(EntityToJson(ctx.ScenePtr, *rec, true), "Updated entity '" + rec->Tag.Tag + "'.");
}

ToolExecutionResult HandleDeleteEntity(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene loaded.");
    EntityRecord* rec = FindTargetEntity(ctx.ScenePtr, args);
    if (!rec) return ErrorResult("Entity not found.");
    const uint32_t id = rec->ID;
    const std::string name = rec->Tag.Tag;
    MaybePushUndo(ctx);
    ctx.ScenePtr->DestroyEntity(Entity(id, ctx.ScenePtr));

    auto d = JsonValue::Object();
    d.Set("deleted_id", static_cast<int64_t>(id));
    d.Set("deleted_name", name);
    return OkResult(std::move(d), "Deleted entity '" + name + "'.");
}

ToolExecutionResult HandleCloneEntity(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene loaded.");
    EntityRecord* src = FindTargetEntity(ctx.ScenePtr, args);
    if (!src) return ErrorResult("Source entity not found.");
    MaybePushUndo(ctx);

    Entity cloned = ctx.ScenePtr->CloneEntity(src->ID);
    EntityRecord* rec = ctx.ScenePtr->FindRecord(cloned.GetID());
    if (!rec) return ErrorResult("Failed to clone entity.");
    if (args.Has("new_name") && !args.Get("new_name").AsString().empty()) {
        rec->Tag.Tag = args.Get("new_name").AsString();
    }
    if (args.Has("position")) {
        ReadVec3Arg(args.Get("position"), rec->Transform.Position);
    }
    return OkResult(EntityToJson(ctx.ScenePtr, *rec, true),
                    "Cloned entity '" + src->Tag.Tag + "' -> '" + rec->Tag.Tag + "' (ID " + std::to_string(rec->ID) + ").");
}

ToolExecutionResult HandleCreateScene(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene container.");
    if (ctx.EnsureRuntimeInitializedFn) ctx.EnsureRuntimeInitializedFn();

    const std::string tmpl = ToLower(args.Get("template").AsString("blank"));
    const std::string title = args.Get("title").AsString("AI Generated World");

    if (tmpl == "tactical_shooter" || tmpl == "shooter" || tmpl == "arena") ctx.ScenePtr->CreateTacticalShooterSandboxScene();
    else if (tmpl == "courtyard") ctx.ScenePtr->CreateDefaultCourtyardScene();
    else if (tmpl == "outdoor" || tmpl == "highlands") ctx.ScenePtr->CreateForgottenHighlandsScene();
    else if (tmpl == "action_rpg" || tmpl == "rpg") ctx.ScenePtr->CreateActionRPGTemplate();
    else if (tmpl == "first_person" || tmpl == "fps") ctx.ScenePtr->CreateFirstPersonStarterTemplate();
    else if (tmpl == "third_person") ctx.ScenePtr->CreateThirdPersonStarterTemplate();
    else if (tmpl == "dungeon") ctx.ScenePtr->CreateFirstPersonDungeonTemplate();
    else if (tmpl == "survival" || tmpl == "qz") ctx.ScenePtr->CreateTheLastOfUsQZTemplate();
    else if (tmpl == "battle_royale" || tmpl == "br") ctx.ScenePtr->CreateBattleRoyaleIslandTemplate();
    else if (tmpl == "sanctuary" || tmpl == "serendib") ctx.ScenePtr->CreateSerendibSanctuaryScene();
    else if (tmpl == "citadel" || tmpl == "aetherfall") ctx.ScenePtr->CreateAetherfallCitadelScene();
    else if (tmpl == "alpine") ctx.ScenePtr->CreateAlpineValleyTemplate();
    else if (tmpl == "showcase") ctx.ScenePtr->CreateStudioShowcaseRoomLevel();
    else if (tmpl == "empty") ctx.ScenePtr->CreateEmptySandboxScene();
    else ctx.ScenePtr->CreateBlankPlaygroundTemplate();

    ctx.ScenePtr->GetSettings().Title = title;
    if (ctx.RendererPtr) {
        ctx.RendererPtr->SyncSceneTerrains(*ctx.ScenePtr);
    }

    std::string savedPath;
    if (args.Has("save_path") && !args.Get("save_path").AsString().empty()) {
        std::string relPath, err;
        if (!EngineToolDispatcher::ResolveSafeWorkspacePath(args.Get("save_path").AsString(), relPath, err)) {
            return ErrorResult(err);
        }
        if (SceneSerializer::Save(relPath, *ctx.ScenePtr)) {
            ctx.ScenePtr->SetCurrentScenePath(relPath);
            savedPath = relPath;
        }
    }

    auto d = JsonValue::Object();
    d.Set("title", title);
    d.Set("template", tmpl);
    d.Set("entity_count", static_cast<int64_t>(ctx.ScenePtr->GetEntities().size()));
    if (!savedPath.empty()) d.Set("saved_path", savedPath);
    return OkResult(std::move(d), "Created scene '" + title + "' (template: " + tmpl + ").");
}

ToolExecutionResult HandleLoadScene(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene container.");
    if (ctx.EnsureRuntimeInitializedFn) ctx.EnsureRuntimeInitializedFn();

    std::string relPath, err;
    if (!EngineToolDispatcher::ResolveSafeWorkspacePath(args.Get("path").AsString(), relPath, err)) {
        return ErrorResult(err);
    }
    if (!std::filesystem::exists(relPath)) {
        return ErrorResult("Scene file not found: " + relPath);
    }

    if (ctx.RendererPtr) {
        if (auto* t = ctx.RendererPtr->GetTerrain()) ctx.ScenePtr->BindTerrain(t);
        if (auto* f = ctx.RendererPtr->GetFoliageSystem()) ctx.ScenePtr->BindFoliage(f);
    }
    if (!SceneSerializer::Load(relPath, *ctx.ScenePtr)) {
        return ErrorResult("Failed to parse scene file: " + relPath);
    }
    ctx.ScenePtr->SetCurrentScenePath(relPath);
    if (ctx.RendererPtr) {
        ctx.RendererPtr->SyncSceneTerrains(*ctx.ScenePtr);
        ctx.RendererPtr->SyncPhysicsEnvironment();
        ctx.RendererPtr->PurgeUnusedSceneAssets();
    }

    auto d = JsonValue::Object();
    d.Set("scene_path", relPath);
    d.Set("title", ctx.ScenePtr->GetSettings().Title);
    d.Set("entity_count", static_cast<int64_t>(ctx.ScenePtr->GetEntities().size()));
    return OkResult(std::move(d), "Loaded scene '" + relPath + "'.");
}

ToolExecutionResult HandleSaveScene(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene.");
    std::string target = args.Get("path").AsString();
    if (target.empty()) target = ctx.ScenePtr->GetCurrentScenePath();
    if (target.empty()) target = "assets/scenes/ai_scene.hela";

    std::string relPath, err;
    if (!EngineToolDispatcher::ResolveSafeWorkspacePath(target, relPath, err)) {
        return ErrorResult(err);
    }
    if (relPath.size() < 5 || relPath.substr(relPath.size() - 5) != ".hela") {
        relPath += ".hela";
    }
    if (!SceneSerializer::Save(relPath, *ctx.ScenePtr)) {
        return ErrorResult("Failed to save scene to " + relPath);
    }
    ctx.ScenePtr->SetCurrentScenePath(relPath);

    auto d = JsonValue::Object();
    d.Set("saved_path", relPath);
    d.Set("entity_count", static_cast<int64_t>(ctx.ScenePtr->GetEntities().size()));
    return OkResult(std::move(d), "Saved scene to " + relPath);
}

ToolExecutionResult HandleSavePrefab(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene.");
    const EntityRecord* rec = FindTargetEntity(ctx.ScenePtr, args);
    if (!rec) return ErrorResult("Entity not found for save_prefab.");

    std::string path = args.Get("path").AsString();
    if (path.empty()) path = "assets/prefabs/" + rec->Tag.Tag + ".hela_prefab";
    std::string relPath, err;
    if (!EngineToolDispatcher::ResolveSafeWorkspacePath(path, relPath, err)) return ErrorResult(err);

    if (!SceneSerializer::SavePrefab(relPath, Entity(rec->ID, ctx.ScenePtr), *ctx.ScenePtr)) {
        return ErrorResult("Failed to save prefab: " + relPath);
    }
    auto d = JsonValue::Object();
    d.Set("prefab_path", relPath);
    d.Set("source_entity", rec->Tag.Tag);
    return OkResult(std::move(d), "Saved prefab '" + relPath + "'.");
}

ToolExecutionResult HandleInstantiatePrefab(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene.");
    std::string relPath, err;
    if (!EngineToolDispatcher::ResolveSafeWorkspacePath(args.Get("path").AsString(), relPath, err)) {
        return ErrorResult(err);
    }
    if (!std::filesystem::exists(relPath)) return ErrorResult("Prefab not found: " + relPath);

    Vec3 pos = { 0.0f, 0.0f, 0.0f };
    if (args.Has("position")) ReadVec3Arg(args.Get("position"), pos);
    if (args.Get("snap_to_ground").AsBool(false)) {
        pos.y = SampleTerrainHeight(ctx, pos.x, pos.z) + static_cast<float>(args.Get("y_offset").AsDouble(0.0));
    }

    MaybePushUndo(ctx);
    Entity e = SceneSerializer::InstantiatePrefab(relPath, *ctx.ScenePtr, pos);
    if (!e.IsValid()) return ErrorResult("Failed to instantiate prefab: " + relPath);
    if (args.Has("name") && !args.Get("name").AsString().empty()) {
        if (auto* r = ctx.ScenePtr->FindRecord(e.GetID())) r->Tag.Tag = args.Get("name").AsString();
    }
    const EntityRecord* rec = ctx.ScenePtr->FindRecord(e.GetID());
    return OkResult(EntityToJson(ctx.ScenePtr, *rec, true), "Instantiated prefab '" + relPath + "'.");
}

ToolExecutionResult HandleUndoRedo(bool isRedo, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene.");
    const bool ok = isRedo ? ctx.ScenePtr->Redo() : ctx.ScenePtr->Undo();
    if (!ok) return ErrorResult(isRedo ? "Nothing to redo." : "Nothing to undo.");
    auto d = JsonValue::Object();
    d.Set("action", isRedo ? "redo" : "undo");
    d.Set("entity_count", static_cast<int64_t>(ctx.ScenePtr->GetEntities().size()));
    return OkResult(std::move(d), isRedo ? "Redid last scene change." : "Undid last scene change.");
}

ToolExecutionResult HandleSetPlayMode(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene.");
    const std::string mode = ToLower(args.Get("mode").AsString("edit"));

    if (mode == "play") {
        if (ctx.EnsureRuntimeInitializedFn) ctx.EnsureRuntimeInitializedFn();
        if (ctx.ScenePtr->GetState() == SceneState::Edit) {
            ctx.ScenePtr->SavePlaySnapshot();
            for (const auto& rec : ctx.ScenePtr->GetEntities()) {
                if (rec.IsPlayer && ctx.CameraPtr) {
                    ctx.CameraPtr->SetPlayerFeetPosition(rec.Transform.Position);
                    break;
                }
            }
        }
        ctx.ScenePtr->SetState(SceneState::Play);
        if (ctx.CameraPtr) {
            ctx.CameraPtr->SetFlyMode(false);
            ctx.CameraPtr->SetThirdPerson(!ctx.ScenePtr->IsFirstPerson());
            ctx.CameraPtr->SetInputFrozen(false);
            ctx.CameraPtr->SetCutsceneCamera(false);
            ctx.CameraPtr->SetCrouching(false);
        }
        if (ctx.ScriptsPtr) ctx.ScriptsPtr->Start(ctx.ScenePtr);
    } else if (mode == "pause") {
        ctx.ScenePtr->SetState(SceneState::Pause);
    } else if (mode == "simulate") {
        if (ctx.ScenePtr->GetState() == SceneState::Edit) ctx.ScenePtr->SavePlaySnapshot();
        ctx.ScenePtr->SetState(SceneState::Simulate);
    } else { // edit / stop
        if (ctx.ScriptsPtr) ctx.ScriptsPtr->Stop();
        if (ctx.GameplayPtr) ctx.GameplayPtr->Reset();
        ctx.ScenePtr->RestorePlaySnapshot();
        ctx.ScenePtr->SetState(SceneState::Edit);
        if (ctx.CameraPtr) {
            ctx.CameraPtr->SetInputFrozen(false);
            ctx.CameraPtr->SetCutsceneCamera(false);
            ctx.CameraPtr->SetCrouching(false);
            ctx.CameraPtr->SetFlyMode(true);
        }
    }

    auto d = JsonValue::Object();
    d.Set("state", SceneStateToString(ctx.ScenePtr->GetState()));
    return OkResult(std::move(d), "Scene state set to '" + SceneStateToString(ctx.ScenePtr->GetState()) + "'.");
}

ToolExecutionResult HandleSetWorldSettings(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene.");
    auto& s = ctx.ScenePtr->GetSettings();

    if (args.Has("title")) s.Title = args.Get("title").AsString(s.Title);
    if (args.Has("gameplay_mode")) s.Mode = ParseGameplayMode(args.Get("gameplay_mode").AsString());
    if (args.Has("weapons_enabled")) s.WeaponsEnabled = args.Get("weapons_enabled").AsBool(s.WeaponsEnabled);
    if (args.Has("first_person")) s.FirstPerson = args.Get("first_person").AsBool(s.FirstPerson);
    if (args.Has("default_showcase_controls")) s.UseDefaultShowcaseControls = args.Get("default_showcase_controls").AsBool(s.UseDefaultShowcaseControls);
    if (args.Has("character_profile")) s.CharacterProfilePath = args.Get("character_profile").AsString();

    if (args.Has("time_of_day")) {
        const float tod = static_cast<float>(args.Get("time_of_day").AsDouble(s.TimeOfDay));
        ctx.ScenePtr->SetTimeOfDay(tod);
        if (ctx.RendererPtr) ctx.RendererPtr->SetTimeOfDay(tod);
    }
    if (args.Has("fog_density")) {
        const float fog = static_cast<float>(args.Get("fog_density").AsDouble(s.FogDensity));
        ctx.ScenePtr->SetFogDensity(fog);
        if (ctx.RendererPtr) ctx.RendererPtr->SetAtmosphericFogDensity(fog);
    }
    if (args.Has("sun_intensity")) {
        const float sun = static_cast<float>(args.Get("sun_intensity").AsDouble(s.SunIntensity));
        ctx.ScenePtr->SetSunIntensity(sun);
        if (ctx.RendererPtr) ctx.RendererPtr->SetSunIntensityMultiplier(sun);
    }

    if (ctx.RendererPtr) {
        if (args.Has("cycle_time")) ctx.RendererPtr->SetTimeCycle(args.Get("cycle_time").AsBool(false));
        if (args.Has("time_speed")) ctx.RendererPtr->SetTimeSpeed(static_cast<float>(args.Get("time_speed").AsDouble(0.35)));
        if (args.Has("weather")) {
            const float inten = static_cast<float>(args.Get("weather_intensity").AsDouble(1.0));
            ctx.RendererPtr->SetWeather(ParseWeatherType(args.Get("weather").AsString()), inten);
        }
        if (args.Has("wind_speed")) ctx.RendererPtr->SetWindSpeed(static_cast<float>(args.Get("wind_speed").AsDouble(1.0)));

        if (args.Has("post_process") && args.Get("post_process").IsObject() && ctx.RendererPtr->GetPostProcessing()) {
            const JsonValue& pp = args.Get("post_process");
            auto& pps = ctx.RendererPtr->GetPostProcessing()->GetSettings();
            if (pp.Has("bloom")) pps.EnableBloom = pp.Get("bloom").AsBool(pps.EnableBloom);
            if (pp.Has("bloom_intensity")) pps.BloomIntensity = static_cast<float>(pp.Get("bloom_intensity").AsDouble(pps.BloomIntensity));
            if (pp.Has("exposure")) pps.Exposure = static_cast<float>(pp.Get("exposure").AsDouble(pps.Exposure));
            if (pp.Has("contrast")) pps.Contrast = static_cast<float>(pp.Get("contrast").AsDouble(pps.Contrast));
            if (pp.Has("saturation")) pps.Saturation = static_cast<float>(pp.Get("saturation").AsDouble(pps.Saturation));
            if (pp.Has("vignette")) pps.EnableVignette = pp.Get("vignette").AsBool(pps.EnableVignette);
            if (pp.Has("vignette_strength")) pps.VignetteStrength = static_cast<float>(pp.Get("vignette_strength").AsDouble(pps.VignetteStrength));
        }
    }

    auto d = JsonValue::Object();
    d.Set("title", s.Title);
    d.Set("gameplay_mode", GameplayModeToString(s.Mode));
    d.Set("time_of_day", ctx.ScenePtr->GetTimeOfDay());
    d.Set("fog_density", ctx.ScenePtr->GetFogDensity());
    d.Set("sun_intensity", ctx.ScenePtr->GetSunIntensity());
    return OkResult(std::move(d), "Updated world & atmosphere settings.");
}

ToolExecutionResult HandleSetupTerrain(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene.");
    MaybePushUndo(ctx);

    const int res = std::clamp(static_cast<int>(args.Get("resolution").AsInt(128)), 16, 257);
    const float worldSize = std::clamp(static_cast<float>(args.Get("world_size").AsDouble(160.0)), 20.0f, 1000.0f);
    const float heightScale = std::clamp(static_cast<float>(args.Get("height_scale").AsDouble(18.0)), 1.0f, 150.0f);
    const int seed = static_cast<int>(args.Get("seed").AsInt(42));
    const float flatHeight = static_cast<float>(args.Get("flat_height").AsDouble(0.0));
    const std::string preset = ToLower(args.Get("preset").AsString("rolling_hills"));
    const bool devGrid = args.Get("dev_grid").AsBool(false);

    if (ctx.RendererPtr && ctx.RendererPtr->GetTerrain()) {
        Terrain* terrain = ctx.RendererPtr->GetTerrain();
        terrain->Initialize(res, worldSize, heightScale);
        if (preset == "flat") terrain->Flatten(flatHeight);
        else if (preset == "alpine") terrain->GenerateAlpineHighlands(seed);
        else if (preset == "volcanic") terrain->GenerateVolcanicValley(seed);
        else terrain->GenerateRollingHills(seed);

        terrain->SetUseDevGrid(devGrid);
        if (args.Get("apply_wilderness_textures").AsBool(preset == "wilderness" || preset == "rolling_hills" || preset == "alpine")) {
            terrain->ApplyWildernessPreset();
        }
        SyncTerrainToScene(ctx);
    } else {
        // Headless fallback: populate TerrainSnapshot mathematically so saving/height queries work!
        TerrainSnapshot snap = ctx.ScenePtr->GetTerrainSnapshot();
        snap.HasData = true;
        snap.Resolution = res;
        snap.WorldSize = worldSize;
        snap.HeightScale = heightScale;
        snap.UseDevGrid = devGrid;
        GenerateDeterministicHeights(res, worldSize, heightScale, seed, preset, flatHeight, snap.Heights);
        ctx.ScenePtr->SetTerrainSnapshot(snap);
    }

    auto d = JsonValue::Object();
    d.Set("preset", preset);
    d.Set("resolution", res);
    d.Set("world_size", worldSize);
    d.Set("height_scale", heightScale);
    return OkResult(std::move(d), "Terrain configured ('" + preset + "', " + std::to_string(static_cast<int>(worldSize)) + "m).");
}

ToolExecutionResult HandleSculptTerrain(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene.");
    Terrain* terrain = (ctx.RendererPtr && ctx.RendererPtr->GetTerrain() && ctx.RendererPtr->GetTerrain()->IsInitialized())
        ? ctx.RendererPtr->GetTerrain()
        : nullptr;
    if (!terrain) {
        return ErrorResult("Live terrain mesh is not initialized yet. Run setup_terrain inside live editor first.");
    }

    const JsonValue& strokes = args.Get("strokes");
    if (!strokes.IsArray() || strokes.Size() == 0) {
        return ErrorResult("'strokes' array is required.");
    }

    MaybePushUndo(ctx);
    int applied = 0;
    for (size_t i = 0; i < strokes.Size(); ++i) {
        const JsonValue& st = strokes.At(i);
        const float x = static_cast<float>(st.Get("x").AsDouble(0.0));
        const float z = static_cast<float>(st.Get("z").AsDouble(0.0));
        const std::string toolStr = ToLower(st.Get("tool").AsString("raise"));
        const float radius = static_cast<float>(st.Get("radius").AsDouble(8.0));
        const float strength = static_cast<float>(st.Get("strength").AsDouble(1.0));
        const float targetHeight = static_cast<float>(st.Get("target_height").AsDouble(0.0));
        const float dur = std::clamp(static_cast<float>(st.Get("duration").AsDouble(0.3)), 0.02f, 2.0f);

        int tool = 0;
        bool invert = false;
        if (toolStr == "lower" || toolStr == "dig") { tool = 0; invert = true; }
        else if (toolStr == "smooth") tool = 1;
        else if (toolStr == "flatten" || toolStr == "plateau") tool = 2;

        const int steps = std::max(1, static_cast<int>(std::ceil(dur / 0.04f)));
        const float stepDt = dur / static_cast<float>(steps);
        bool ok = false;
        for (int s = 0; s < steps; ++s) {
            if (terrain->SculptHeightAt(x, z, tool, radius, strength, stepDt, targetHeight, invert)) {
                ok = true;
            }
        }
        if (ok) ++applied;
    }

    SyncTerrainToScene(ctx);
    auto d = JsonValue::Object();
    d.Set("strokes_applied", applied);
    return OkResult(std::move(d), "Applied " + std::to_string(applied) + " terrain sculpt strokes.");
}

ToolExecutionResult HandleQueryTerrainHeight(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene.");
    Terrain* terrain = (ctx.RendererPtr && ctx.RendererPtr->GetTerrain() && ctx.RendererPtr->GetTerrain()->IsInitialized())
        ? ctx.RendererPtr->GetTerrain()
        : nullptr;

    if (args.Has("points") && args.Get("points").IsArray()) {
        auto outArr = JsonValue::Array();
        for (const auto& pt : args.Get("points").AsArray()) {
            const float x = static_cast<float>(pt.IsArray() ? pt.At(0).AsDouble(0.0) : pt.Get("x").AsDouble(0.0));
            const float z = static_cast<float>(pt.IsArray() ? pt.At(1).AsDouble(0.0) : pt.Get("z").AsDouble(0.0));
            auto item = JsonValue::Object();
            item.Set("x", x);
            item.Set("z", z);
            item.Set("height", SampleTerrainHeight(ctx, x, z));
            if (terrain) item.Set("normal", Vec3ToJson(terrain->GetNormalAt(x, z)));
            outArr.PushBack(item);
        }
        auto d = JsonValue::Object();
        d.Set("samples", outArr);
        return OkResult(std::move(d), "Sampled " + std::to_string(outArr.Size()) + " terrain points.");
    }

    const float x = static_cast<float>(args.Get("x").AsDouble(0.0));
    const float z = static_cast<float>(args.Get("z").AsDouble(0.0));
    auto d = JsonValue::Object();
    d.Set("x", x);
    d.Set("z", z);
    d.Set("height", SampleTerrainHeight(ctx, x, z));
    if (terrain) d.Set("normal", Vec3ToJson(terrain->GetNormalAt(x, z)));
    return OkResult(std::move(d), "Terrain height queried.");
}

ToolExecutionResult HandleConfigureWater(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene.");
    MaybePushUndo(ctx);

    TerrainSnapshot snap = ctx.ScenePtr->GetTerrainSnapshot();
    if (args.Has("enabled")) snap.WaterEnabled = args.Get("enabled").AsBool(snap.WaterEnabled);
    if (args.Has("center")) ReadVec3Arg(args.Get("center"), snap.WaterCenter);
    if (args.Has("size")) ReadVec2Arg(args.Get("size"), snap.WaterSize);
    if (args.Has("shallow_color")) ReadVec3Arg(args.Get("shallow_color"), snap.WaterShallowColor);
    if (args.Has("deep_color")) ReadVec3Arg(args.Get("deep_color"), snap.WaterDeepColor);
    ctx.ScenePtr->SetTerrainSnapshot(snap);

    if (ctx.RendererPtr) {
        ctx.RendererPtr->SetAllowTerrainWater(snap.WaterEnabled);
        if (auto* w = ctx.RendererPtr->GetWaterSystem()) {
            w->SetEnabled(snap.WaterEnabled);
            w->SetPosition(snap.WaterCenter);
            w->SetSize(snap.WaterSize);
            w->SetTint(snap.WaterShallowColor, snap.WaterDeepColor);
        }
    }

    auto d = JsonValue::Object();
    d.Set("enabled", snap.WaterEnabled);
    d.Set("center", Vec3ToJson(snap.WaterCenter));
    d.Set("size", Vec2ToJson(snap.WaterSize));
    return OkResult(std::move(d), snap.WaterEnabled ? "Water plane enabled & configured." : "Water plane disabled.");
}

ToolExecutionResult HandleScatterFoliage(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene.");
    FoliageSystem* foliage = ctx.RendererPtr ? ctx.RendererPtr->GetFoliageSystem() : nullptr;
    if (!foliage) {
        return ErrorResult("FoliageSystem requires the live editor renderer.");
    }
    Terrain* terrain = ctx.RendererPtr->GetTerrain();
    const std::string mode = ToLower(args.Get("mode").AsString("clump"));

    MaybePushUndo(ctx);
    if (mode == "clear") {
        foliage->ClearAllFoliage();
    } else if (mode == "remove_radius") {
        Vec3 c{};
        ReadVec3Arg(args.Get("center"), c);
        foliage->RemoveFoliageInRadius(c, static_cast<float>(args.Get("radius").AsDouble(10.0)));
    } else if (mode == "meadow") {
        const float area = static_cast<float>(args.Get("area_size").AsDouble(80.0));
        const int count = std::clamp(static_cast<int>(args.Get("count").AsInt(1200)), 1, 20000);
        foliage->QuickScatterMeadow(area, count, terrain);
    } else { // clump
        Vec3 c{};
        ReadVec3Arg(args.Get("center"), c);
        const float radius = static_cast<float>(args.Get("radius").AsDouble(12.0));
        const int count = std::clamp(static_cast<int>(args.Get("count").AsInt(120)), 1, 10000);
        const int type = std::clamp(static_cast<int>(args.Get("type").AsInt(0)), 0, 6);
        const float minScale = static_cast<float>(args.Get("min_scale").AsDouble(0.8));
        const float maxScale = static_cast<float>(args.Get("max_scale").AsDouble(1.35));
        foliage->PaintFoliageClump(c, radius, count, type, minScale, maxScale, terrain);
    }
    ctx.ScenePtr->BindFoliage(foliage);

    auto d = JsonValue::Object();
    d.Set("mode", mode);
    d.Set("total_instances", foliage->GetInstanceCount());
    return OkResult(std::move(d), "Foliage updated (" + std::to_string(foliage->GetInstanceCount()) + " total instances).");
}

ToolExecutionResult HandleGenerateBiomeWorld(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene.");
    MaybePushUndo(ctx);

    BiomeGenConfig cfg{};
    cfg.Seed = static_cast<int>(args.Get("seed").AsInt(1889));
    cfg.Preset = ProceduralBiomeGenerator::ParsePresetName(args.Get("preset").AsString("upcountry"));
    cfg.Resolution = std::clamp(static_cast<int>(args.Get("resolution").AsInt(128)), 32, 256);
    cfg.WorldSize = static_cast<float>(args.Get("world_size").AsDouble(140.0));
    cfg.HeightScale = static_cast<float>(args.Get("height_scale").AsDouble(18.0));
    cfg.WaterLevel = static_cast<float>(args.Get("water_level").AsDouble(-0.35));
    cfg.EnableWater = args.Get("enable_water").AsBool(true);
    cfg.FoliageDensity = static_cast<float>(args.Get("foliage_density").AsDouble(1.0));
    cfg.SpawnRockProps = args.Get("spawn_rocks").AsBool(true);
    cfg.ApplyAtmosphereMood = args.Get("apply_mood").AsBool(true);
    if (args.Has("flatten_pad")) {
        cfg.FlattenPad = args.Get("flatten_pad").AsBool(false);
        cfg.FlattenRadius = static_cast<float>(args.Get("flatten_radius").AsDouble(20.0));
        cfg.FlattenTargetHeight = -1000.0f;
    }

    BiomeGenResult res = ProceduralBiomeGenerator::Generate(cfg, *ctx.ScenePtr, ctx.RendererPtr);
    auto d = JsonValue::Object();
    d.Set("preset", ProceduralBiomeGenerator::GetPresetName(cfg.Preset));
    d.Set("seed", cfg.Seed);
    d.Set("foliage_count", res.FoliageCount);
    d.Set("rock_prop_count", res.RockPropCount);
    if (!res.BuildSites.empty()) {
        d.Set("best_build_site", Vec3ToJson(res.BuildSites[0].Center));
    }
    return OkResult(std::move(d), res.Summary);
}

ToolExecutionResult HandleGenerateWfcStructure(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene.");
    MaybePushUndo(ctx);

    WfcConfig cfg{};
    cfg.Seed = static_cast<int>(args.Get("seed").AsInt(2026));
    cfg.Kit = WaveFunctionCollapse::ParseKitName(args.Get("kit").AsString("outpost"));
    cfg.Width = static_cast<int>(args.Get("width").AsInt(8));
    cfg.Depth = static_cast<int>(args.Get("depth").AsInt(8));
    cfg.Floors = static_cast<int>(args.Get("floors").AsInt(2));
    cfg.TileSize = static_cast<float>(args.Get("tile_size").AsDouble(4.6));
    cfg.FloorHeight = static_cast<float>(args.Get("floor_height").AsDouble(3.4));
    if (args.Has("origin")) ReadVec3Arg(args.Get("origin"), cfg.Origin);
    cfg.SnapToTerrain = args.Get("snap_to_terrain").AsBool(true);
    cfg.FlattenTerrainPad = args.Get("flatten_pad").AsBool(true);
    cfg.PlacePlayerOnWalkable = args.Get("place_player").AsBool(true);
    cfg.SpawnPropsAndLights = args.Get("spawn_props").AsBool(true);

    WfcSolveResult res = WaveFunctionCollapse::GenerateAndSpawn(cfg, *ctx.ScenePtr, ctx.RendererPtr);
    if (!res.Success) return ErrorResult(res.Summary);

    auto d = JsonValue::Object();
    d.Set("kit", WaveFunctionCollapse::GetKitName(cfg.Kit));
    d.Set("seed", cfg.Seed);
    d.Set("width", res.Width);
    d.Set("depth", res.Depth);
    d.Set("floors", res.Floors);
    d.Set("attempts", res.AttemptsUsed);
    d.Set("entities_spawned", res.EntitiesSpawned);
    d.Set("lights_spawned", res.LightsSpawned);
    d.Set("player_spawn", Vec3ToJson(res.RecommendedPlayerSpawn));
    return OkResult(std::move(d), res.Summary);
}

ToolExecutionResult HandleGenerateCombinedWorld(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene.");
    MaybePushUndo(ctx);

    const int seed = static_cast<int>(args.Get("seed").AsInt(1889));
    BiomeGenConfig bCfg{};
    bCfg.Seed = seed;
    bCfg.Preset = ProceduralBiomeGenerator::ParsePresetName(args.Get("biome_preset").AsString("upcountry"));
    bCfg.WorldSize = static_cast<float>(args.Get("world_size").AsDouble(140.0));
    bCfg.HeightScale = static_cast<float>(args.Get("height_scale").AsDouble(18.0));
    bCfg.FoliageDensity = static_cast<float>(args.Get("foliage_density").AsDouble(1.0));

    WfcConfig wCfg{};
    wCfg.Seed = seed + 77;
    wCfg.Kit = WaveFunctionCollapse::ParseKitName(args.Get("wfc_kit").AsString("hamlet"));
    wCfg.Width = static_cast<int>(args.Get("wfc_width").AsInt(7));
    wCfg.Depth = static_cast<int>(args.Get("wfc_depth").AsInt(7));
    wCfg.Floors = static_cast<int>(args.Get("wfc_floors").AsInt(2));
    wCfg.TileSize = static_cast<float>(args.Get("tile_size").AsDouble(4.6));

    const float padR = std::max(wCfg.Width, wCfg.Depth) * wCfg.TileSize * 0.58f + 3.0f;
    auto sites = ProceduralBiomeGenerator::FindFlatBuildSites(bCfg, padR, 2);
    const Vec3 siteCenter = sites.empty() ? Vec3(0.0f, 1.2f, 0.0f) : sites[0].Center;

    bCfg.FlattenPad = true;
    bCfg.FlattenCenter = Vec2(siteCenter.x, siteCenter.z);
    bCfg.FlattenRadius = padR;
    bCfg.FlattenTargetHeight = std::max(siteCenter.y, bCfg.WaterLevel + 1.5f);
    BiomeGenResult bRes = ProceduralBiomeGenerator::Generate(bCfg, *ctx.ScenePtr, ctx.RendererPtr);

    wCfg.Origin = Vec3(siteCenter.x, bCfg.FlattenTargetHeight, siteCenter.z);
    wCfg.SnapToTerrain = true;
    wCfg.FlattenTerrainPad = false;
    WfcSolveResult wRes = WaveFunctionCollapse::GenerateAndSpawn(wCfg, *ctx.ScenePtr, ctx.RendererPtr);
    if (!wRes.Success) return ErrorResult(wRes.Summary);

    auto d = JsonValue::Object();
    d.Set("biome_preset", ProceduralBiomeGenerator::GetPresetName(bCfg.Preset));
    d.Set("wfc_kit", WaveFunctionCollapse::GetKitName(wCfg.Kit));
    d.Set("site_center", Vec3ToJson(wCfg.Origin));
    d.Set("player_spawn", Vec3ToJson(wRes.RecommendedPlayerSpawn));
    d.Set("foliage_count", bRes.FoliageCount);
    d.Set("rock_prop_count", bRes.RockPropCount);
    d.Set("wfc_entities", wRes.EntitiesSpawned);
    return OkResult(std::move(d), bRes.Summary + " | " + wRes.Summary);
}

ToolExecutionResult HandleListProjectAssets(const JsonValue& args, EngineToolContext&) {
    std::string sub = args.Get("subdirectory").AsString("assets");
    std::string safeDir, err;
    if (!EngineToolDispatcher::ResolveSafeWorkspacePath(sub, safeDir, err)) {
        return ErrorResult(err);
    }
    const std::string filterType = ToLower(args.Get("type").AsString("all"));
    const std::string query = args.Get("query").AsString();
    const int limit = std::clamp(static_cast<int>(args.Get("limit").AsInt(150)), 1, 600);

    auto extMatches = [&](const std::string& ext) -> std::string {
        const std::string e = ToLower(ext);
        if (e == ".hela") return "scene";
        if (e == ".hela_prefab") return "prefab";
        if (e == ".hela_mat") return "material";
        if (e == ".hela_quest") return "quest";
        if (e == ".hela_dlg") return "dialogue";
        if (e == ".hela_ui") return "ui";
        if (e == ".lua") return "script";
        if (e == ".obj" || e == ".gltf" || e == ".glb" || e == ".fbx") return "model";
        if (e == ".png" || e == ".jpg" || e == ".jpeg" || e == ".tga" || e == ".bmp") return "texture";
        if (e == ".wav" || e == ".mp3" || e == ".ogg") return "audio";
        return "";
    };

    auto arr = JsonValue::Array();
    std::error_code ec;
    if (std::filesystem::exists(safeDir, ec)) {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(safeDir, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            const std::string kind = extMatches(entry.path().extension().string());
            if (kind.empty()) continue;
            if (filterType != "all" && kind != filterType) continue;
            const std::string rel = entry.path().generic_string();
            if (!query.empty() && !ContainsICase(rel, query)) continue;

            auto item = JsonValue::Object();
            item.Set("path", rel);
            item.Set("type", kind);
            item.Set("size", static_cast<int64_t>(entry.file_size(ec)));
            arr.PushBack(item);
            if (static_cast<int>(arr.Size()) >= limit) break;
        }
    }

    auto d = JsonValue::Object();
    d.Set("count", static_cast<int64_t>(arr.Size()));
    d.Set("assets", arr);
    return OkResult(std::move(d), "Found " + std::to_string(arr.Size()) + " project assets.");
}

ToolExecutionResult HandleSearchPolyHaven(const JsonValue& args, EngineToolContext& ctx) {
    PolyHavenBridge localBridge;
    PolyHavenBridge* bridge = ctx.PolyHavenPtr ? ctx.PolyHavenPtr : &localBridge;
    const std::string query = args.Get("query").AsString();
    const std::string catFilter = ToLower(args.Get("category").AsString("all"));
    const int limit = std::clamp(static_cast<int>(args.Get("limit").AsInt(25)), 1, 100);

    auto arr = JsonValue::Array();
    for (const auto& a : bridge->GetCatalog()) {
        if (catFilter != "all" && ToLower(a.CategoryStr) != catFilter) continue;
        if (!query.empty() && !ContainsICase(a.ID, query) && !ContainsICase(a.Name, query) && !ContainsICase(a.CategoryStr, query)) {
            continue;
        }
        auto o = JsonValue::Object();
        o.Set("id", a.ID);
        o.Set("name", a.Name);
        o.Set("category", a.CategoryStr);
        o.Set("poly_count", a.PolyCount);
        o.Set("downloaded", std::filesystem::exists("assets/models/polyhaven/" + a.ID + "/" + a.ID + "_1k.gltf"));
        arr.PushBack(o);
        if (static_cast<int>(arr.Size()) >= limit) break;
    }

    auto d = JsonValue::Object();
    d.Set("count", static_cast<int64_t>(arr.Size()));
    d.Set("assets", arr);
    return OkResult(std::move(d), "Found " + std::to_string(arr.Size()) + " PolyHaven assets.");
}

ToolExecutionResult HandleDownloadAndSpawnPolyHaven(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene.");
    PolyHavenBridge localBridge;
    PolyHavenBridge* bridge = ctx.PolyHavenPtr ? ctx.PolyHavenPtr : &localBridge;

    const std::string query = args.Get("asset_id").AsString();
    if (query.empty()) return ErrorResult("'asset_id' is required.");

    const PolyHavenAsset* match = bridge->FindAsset(query);
    const std::string assetId = match ? match->ID : query;
    const std::string displayName = args.Get("name").AsString(match ? match->Name : assetId);

    std::string gltfPath;
    std::string dlErr;
    if (!DownloadPolyHavenFilesSync(assetId, gltfPath, dlErr)) {
        return ErrorResult(dlErr);
    }

    Vec3 pos{ 0.0f, 0.0f, 0.0f };
    if (args.Has("position")) ReadVec3Arg(args.Get("position"), pos);
    if (args.Get("snap_to_ground").AsBool(true)) {
        pos.y = SampleTerrainHeight(ctx, pos.x, pos.z) + static_cast<float>(args.Get("y_offset").AsDouble(0.0));
    }

    MaybePushUndo(ctx);
    Entity ent = ctx.ScenePtr->CreateEntity(displayName);
    EntityRecord* rec = ctx.ScenePtr->FindRecord(ent.GetID());
    rec->Transform.Position = pos;
    if (args.Has("rotation")) ReadVec3Arg(args.Get("rotation"), rec->Transform.Rotation);
    if (args.Has("scale")) {
        if (args.Get("scale").IsNumber()) {
            const float u = static_cast<float>(args.Get("scale").AsDouble(1.0));
            rec->Transform.Scale = { u, u, u };
        } else {
            ReadVec3Arg(args.Get("scale"), rec->Transform.Scale);
        }
    } else if (match) {
        rec->Transform.Scale = match->DefaultScale;
    }

    rec->HasMesh = true;
    rec->Mesh = MeshComponent(gltfPath, match ? match->DefaultMaterial : PBRMaterialType::FloorCobblestone);
    if (args.Get("add_collider").AsBool(true)) {
        ent.FitColliderToMesh();
    }

    return OkResult(EntityToJson(ctx.ScenePtr, *rec, true),
                    "Spawned PolyHaven model '" + assetId + "' as '" + rec->Tag.Tag + "'.");
}

ToolExecutionResult HandleGetLuaApiRef(const JsonValue&, EngineToolContext&) {
    auto d = JsonValue::Object();
    d.Set("callbacks", JsonValue::Array({
        "OnStart(self)",
        "OnUpdate(self, dt)",
        "OnInteract(self)",
        "OnDamage(self, amount, newHealth)",
        "OnTriggerEnter(self, other)",
        "OnTriggerExit(self, other)"
    }));
    d.Set("entity_methods", JsonValue::Array({
        "get_position() -> x,y,z", "set_position(x,y,z)", "get_rotation() -> rx,ry,rz", "set_rotation(rx,ry,rz)",
        "get_scale() -> sx,sy,sz", "set_scale(sx,sy,sz)", "translate(dx,dy,dz)", "rotate(drx,dry,drz)",
        "look_at(x,y,z)", "distance_to(otherOrX,y,z)", "move_to(x,y,z,speed)", "stop_movement()",
        "get_name()", "set_name(n)", "get_tag()", "set_tag(t)", "has_tag(t)",
        "is_active()", "set_active(bool)", "destroy()", "set_parent(parentOrId)", "get_parent()", "get_children()",
        "get_health()", "set_health(hp)", "set_max_health(hp)", "damage(amt)",
        "set_emissive(val)", "set_light(r,g,b,intensity,radius)", "set_texture(path)", "set_model(path)",
        "set_material(name)", "set_prompt(text)", "is_lit()", "set_lit(bool)",
        "set_velocity(vx,vy,vz)", "apply_impulse(ix,iy,iz)", "apply_force(fx,fy,fz)", "set_gravity_scale(g)",
        "play_animation(clipNameOrIdx, loop, speed)", "attach_socket(boneName, childOrId)",
        "play_sound(path, vol)", "set_script(path)"
    }));
    d.Set("global_hela_functions", JsonValue::Array({
        "hela.log(msg)", "hela.time() -> seconds",
        "hela.key_down(keyName)", "hela.mouse_down(btn)",
        "hela.is_action_pressed(action)", "hela.is_action_just_pressed(action)", "hela.get_axis(axisName)", "hela.bind_action(action, key)",
        "hela.find(name) -> entity", "hela.find_by_tag(tag) -> table",
        "hela.spawn(name, shapeOrModelPath, x, y, z) -> entity", "hela.clone(entity) -> entity",
        "hela.instantiate_prefab(path, x, y, z) -> entity", "hela.raycast(ox,oy,oz,dx,dy,dz,maxDist)",
        "hela.player_position() -> x,y,z", "hela.set_player_position(x,y,z)", "hela.push_player(vx,vy,vz)",
        "hela.player_velocity() -> vx,vy,vz", "hela.player_grounded() -> bool",
        "hela.camera_forward()", "hela.camera_position()", "hela.camera_shake(trauma)",
        "hela.set_third_person(bool)", "hela.set_weapons_enabled(bool)", "hela.equip_weapon(idx)",
        "hela.notify(msg, duration)", "hela.set_objective(text)", "hela.load_scene(path)",
        "hela.ui_panel(x,y,w,h,title,r,g,b,a)", "hela.ui_text(x,y,text,r,g,b,a)", "hela.ui_bar(x,y,w,h,val,label,r,g,b)",
        "hela.ui_banner(title,subtitle,r,g,b)", "hela.ui_button(x,y,w,h,label) -> clickedBool",
        "hela.canvas_set_progress(name,val)", "hela.canvas_set_text(name,text)", "hela.canvas_set_visible(name,bool)", "hela.canvas_notify(name,text,dur)",
        "hela.spawn_sparks(x,y,z)", "hela.spawn_explosion(x,y,z,radius)", "hela.spawn_shockwave(x,y,z)",
        "hela.set_time_of_day(hrs)", "hela.set_fog(density)", "hela.set_sun_intensity(val)",
        "hela.play_sound(path,vol)", "hela.play_music(path,vol)", "hela.stop_music()",
        "hela.load_quest(path)", "hela.start_quest(id)", "hela.advance_quest(id,objId,amt)", "hela.complete_quest(id)",
        "hela.start_dialogue(path,startNode)", "hela.save_game()", "hela.load_game()",
        "hela.save_data(key,val)", "hela.load_data(key,default)", "hela.set_global(key,val)", "hela.get_global(key,default)"
    }));
    return OkResult(std::move(d), "Returned HELA Lua 5.4 scripting API reference.");
}

ToolExecutionResult HandleReadProjectFile(const JsonValue& args, EngineToolContext&) {
    std::string relPath, err;
    if (!EngineToolDispatcher::ResolveSafeWorkspacePath(args.Get("path").AsString(), relPath, err)) {
        return ErrorResult(err);
    }
    if (!std::filesystem::exists(relPath)) return ErrorResult("File not found: " + relPath);
    std::error_code ec;
    const auto sz = std::filesystem::file_size(relPath, ec);
    if (sz > 512 * 1024) return ErrorResult("File exceeds 512 KB text read limit.");

    std::ifstream in(relPath, std::ios::binary);
    if (!in.is_open()) return ErrorResult("Failed to open file: " + relPath);
    std::ostringstream ss;
    ss << in.rdbuf();

    auto d = JsonValue::Object();
    d.Set("path", relPath);
    d.Set("content", ss.str());
    return OkResult(std::move(d), "Read '" + relPath + "' (" + std::to_string(sz) + " bytes).");
}

ToolExecutionResult HandleWriteLuaScript(const JsonValue& args, EngineToolContext& ctx) {
    std::string rawPath = args.Get("path").AsString();
    if (rawPath.empty()) return ErrorResult("'path' is required.");
    if (rawPath.find('/') == std::string::npos && rawPath.find('\\') == std::string::npos) {
        rawPath = "assets/scripts/" + rawPath;
    }
    if (rawPath.size() < 4 || rawPath.substr(rawPath.size() - 4) != ".lua") {
        rawPath += ".lua";
    }

    std::string relPath, err;
    if (!EngineToolDispatcher::ResolveSafeWorkspacePath(rawPath, relPath, err)) {
        return ErrorResult(err);
    }
    const std::string code = args.Get("code").AsString();
    if (code.empty()) return ErrorResult("'code' cannot be empty.");

    // Syntax check in an isolated Lua state before committing
    if (args.Get("validate_syntax").AsBool(true)) {
        lua_State* L = luaL_newstate();
        if (L) {
            const int loadStatus = luaL_loadbuffer(L, code.data(), code.size(), relPath.c_str());
            if (loadStatus != LUA_OK) {
                const char* errMsg = lua_tostring(L, -1);
                std::string syntaxErr = errMsg ? errMsg : "Unknown Lua syntax error";
                lua_close(L);
                return ErrorResult("Lua syntax check failed: " + syntaxErr);
            }
            lua_close(L);
        }
    }

    std::error_code ec;
    std::filesystem::path p(relPath);
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
    std::ofstream out(relPath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) return ErrorResult("Failed to write Lua script: " + relPath);
    out.write(code.data(), static_cast<std::streamsize>(code.size()));
    out.close();

    int attachedCount = 0;
    int reloadedCount = 0;
    if (ctx.ScenePtr) {
        if (args.Has("attach_entity_id")) {
            const uint32_t targetId = static_cast<uint32_t>(args.Get("attach_entity_id").AsInt(0));
            if (auto* rec = ctx.ScenePtr->FindRecord(targetId)) {
                rec->HasScript = true;
                rec->Script.Enabled = true;
                rec->Script.Path = relPath;
                ++attachedCount;
            }
        }
        if (ctx.ScriptsPtr && args.Get("hot_reload").AsBool(true)) {
            for (const auto& rec : ctx.ScenePtr->GetEntities()) {
                if (rec.HasScript && rec.Script.Enabled && rec.Script.Path == relPath) {
                    if (ctx.ScriptsPtr->AttachOrReloadScript(rec.ID, relPath)) {
                        ++reloadedCount;
                    }
                }
            }
        }
    }

    auto d = JsonValue::Object();
    d.Set("path", relPath);
    d.Set("bytes", static_cast<int64_t>(code.size()));
    d.Set("attached_count", attachedCount);
    d.Set("reloaded_count", reloadedCount);
    return OkResult(std::move(d), "Wrote Lua script '" + relPath + "' (syntax OK, reloaded " + std::to_string(reloadedCount) + ").");
}

ToolExecutionResult HandleCreateQuest(const JsonValue& args, EngineToolContext& ctx) {
    const std::string questId = args.Get("id").AsString();
    const std::string title = args.Get("title").AsString();
    if (questId.empty() || title.empty()) return ErrorResult("'id' and 'title' are required.");

    std::string rawPath = args.Get("path").AsString("assets/quests/" + questId + ".hela_quest");
    std::string relPath, err;
    if (!EngineToolDispatcher::ResolveSafeWorkspacePath(rawPath, relPath, err)) return ErrorResult(err);

    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(relPath).parent_path(), ec);
    std::ofstream out(relPath, std::ios::trunc);
    if (!out.is_open()) return ErrorResult("Failed to write quest file: " + relPath);

    out << "HELA_QUEST_FILE 1.0\n";
    out << "QUEST " << questId << "\n";
    out << "TITLE " << title << "\n";
    out << "DESCRIPTION " << args.Get("description").AsString("") << "\n";
    if (args.Get("reward_exp").AsInt(0) > 0) out << "REWARD_EXP " << args.Get("reward_exp").AsInt(0) << "\n";
    if (!args.Get("reward_item").AsString().empty()) out << "REWARD_ITEM " << args.Get("reward_item").AsString() << "\n";
    if (!args.Get("next_quest_id").AsString().empty()) out << "NEXT_QUEST " << args.Get("next_quest_id").AsString() << "\n";

    if (args.Has("objectives") && args.Get("objectives").IsArray()) {
        int idx = 1;
        for (const auto& obj : args.Get("objectives").AsArray()) {
            const std::string oid = obj.Get("id").AsString("obj_" + std::to_string(idx++));
            const std::string desc = obj.Get("description").AsString("Complete objective");
            const std::string type = obj.Get("type").AsString("Custom");
            const std::string target = obj.Get("target").AsString("Target");
            const int reqCount = std::max(1, static_cast<int>(obj.Get("required_count").AsInt(1)));
            out << "OBJECTIVE " << oid << " | " << desc << " | " << type << " | " << target << " | " << reqCount << "\n";
        }
    }
    out.close();

    bool loadedLive = false;
    if (ctx.GameplayPtr && ctx.GameplayPtr->GetQuestManager()) {
        loadedLive = ctx.GameplayPtr->GetQuestManager()->LoadQuest(relPath);
        if (loadedLive && args.Get("start_now").AsBool(false)) {
            ctx.GameplayPtr->GetQuestManager()->StartQuest(questId);
        }
    }

    auto d = JsonValue::Object();
    d.Set("path", relPath);
    d.Set("quest_id", questId);
    d.Set("loaded_live", loadedLive);
    return OkResult(std::move(d), "Created quest '" + title + "' at " + relPath);
}

ToolExecutionResult HandleCreateDialogue(const JsonValue& args, EngineToolContext&) {
    const std::string name = args.Get("name").AsString();
    if (name.empty()) return ErrorResult("'name' is required.");

    std::string rawPath = args.Get("path").AsString("assets/dialogues/" + ToLower(name) + ".hela_dlg");
    std::string relPath, err;
    if (!EngineToolDispatcher::ResolveSafeWorkspacePath(rawPath, relPath, err)) return ErrorResult(err);

    DialogueAsset dlg;
    dlg.Name = name;
    dlg.StartNodeId = args.Get("start_node_id").AsString("start");

    const JsonValue& nodes = args.Get("nodes");
    if (!nodes.IsArray() || nodes.Size() == 0) {
        return ErrorResult("'nodes' must be a non-empty array of dialogue nodes.");
    }
    for (const auto& n : nodes.AsArray()) {
        DialogueNode dn;
        dn.Id = n.Get("id").AsString();
        if (dn.Id.empty()) continue;
        dn.Speaker = n.Get("speaker").AsString(name);
        dn.Text = n.Get("text").AsString();
        dn.AudioFile = n.Get("audio_file").AsString();
        dn.NextNodeId = n.Get("next_node_id").AsString();
        dn.TriggerEvent = n.Get("trigger_event").AsString();
        if (n.Has("choices") && n.Get("choices").IsArray()) {
            for (const auto& c : n.Get("choices").AsArray()) {
                DialogueChoice dc;
                dc.Text = c.Get("text").AsString();
                dc.TargetNodeId = c.Get("target_node_id").AsString();
                dc.RequiredQuestId = c.Get("required_quest_id").AsString();
                dc.RequiredQuestState = static_cast<int>(c.Get("required_quest_state").AsInt(-1));
                dc.TriggerEvent = c.Get("trigger_event").AsString();
                dn.Choices.push_back(std::move(dc));
            }
        }
        dlg.Nodes[dn.Id] = std::move(dn);
    }

    if (!dlg.Save(relPath)) return ErrorResult("Failed to save dialogue asset: " + relPath);
    auto d = JsonValue::Object();
    d.Set("path", relPath);
    d.Set("node_count", static_cast<int64_t>(dlg.Nodes.size()));
    return OkResult(std::move(d), "Created dialogue '" + name + "' with " + std::to_string(dlg.Nodes.size()) + " nodes.");
}

ToolExecutionResult HandleCreateMaterial(const JsonValue& args, EngineToolContext&) {
    const std::string name = args.Get("name").AsString();
    if (name.empty()) return ErrorResult("'name' is required.");

    std::string rawPath = args.Get("path").AsString("assets/materials/" + ToLower(name) + ".hela_mat");
    std::string relPath, err;
    if (!EngineToolDispatcher::ResolveSafeWorkspacePath(rawPath, relPath, err)) return ErrorResult(err);

    MaterialAsset mat(name);
    if (args.Has("base_color")) ReadVec3Arg(args.Get("base_color"), mat.BaseColor);
    mat.Metallic = static_cast<float>(args.Get("metallic").AsDouble(0.0));
    mat.Roughness = static_cast<float>(args.Get("roughness").AsDouble(0.5));
    mat.AO = static_cast<float>(args.Get("ao").AsDouble(1.0));
    mat.Emissive = static_cast<float>(args.Get("emissive").AsDouble(0.0));
    if (args.Has("emissive_color")) ReadVec3Arg(args.Get("emissive_color"), mat.EmissiveColor);
    if (args.Has("uv_scale")) ReadVec2Arg(args.Get("uv_scale"), mat.UVScale);
    mat.UseTriplanar = args.Get("triplanar").AsBool(false);
    mat.TriplanarScale = static_cast<float>(args.Get("triplanar_scale").AsDouble(1.0));
    mat.DoubleSided = args.Get("double_sided").AsBool(false);
    mat.AlbedoMapPath = args.Get("albedo_map").AsString();
    mat.NormalMapPath = args.Get("normal_map").AsString();
    mat.MetallicRoughnessMapPath = args.Get("orm_map").AsString();
    mat.AOMapPath = args.Get("ao_map").AsString();
    mat.EmissiveMapPath = args.Get("emissive_map").AsString();

    if (!mat.Save(relPath)) return ErrorResult("Failed to save material: " + relPath);
    MaterialManager::Reload(relPath);

    auto d = JsonValue::Object();
    d.Set("path", relPath);
    d.Set("name", name);
    return OkResult(std::move(d), "Created material asset '" + relPath + "'.");
}

ToolExecutionResult HandleConfigureHUD(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.ScenePtr) return ErrorResult("No active scene.");
    MaybePushUndo(ctx);

    UICanvas& canvas = ctx.ScenePtr->GetHUDCanvas();
    if (args.Get("clear").AsBool(false)) canvas.Clear();
    if (args.Has("enabled")) ctx.ScenePtr->SetHUDCanvasEnabled(args.Get("enabled").AsBool(true));

    if (args.Has("elements") && args.Get("elements").IsArray()) {
        for (const auto& el : args.Get("elements").AsArray()) {
            const std::string name = el.Get("name").AsString();
            if (name.empty()) continue;
            const UIElementType type = ParseUIElementType(el.Get("type").AsString("text"));
            const UIAnchor anchor = ParseUIAnchor(el.Get("anchor").AsString("top_left"));
            UIElement& elem = canvas.AddElement(name, type, anchor);
            elem.Type = type;
            elem.Anchor = anchor;
            if (el.Has("position")) ReadVec2Arg(el.Get("position"), elem.Position);
            if (el.Has("size")) ReadVec2Arg(el.Get("size"), elem.Size);
            if (el.Has("visible")) elem.Visible = el.Get("visible").AsBool(true);
            if (el.Has("text")) elem.Text = el.Get("text").AsString();
            if (el.Has("value")) elem.Value = static_cast<float>(el.Get("value").AsDouble(elem.Value));
            if (el.Has("color")) ReadVec4Arg(el.Get("color"), elem.Color);
            if (el.Has("secondary_color")) ReadVec4Arg(el.Get("secondary_color"), elem.SecondaryColor);
        }
    }

    std::string savedPath;
    if (args.Has("save_path") && !args.Get("save_path").AsString().empty()) {
        std::string relPath, err;
        if (!EngineToolDispatcher::ResolveSafeWorkspacePath(args.Get("save_path").AsString(), relPath, err)) {
            return ErrorResult(err);
        }
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(relPath).parent_path(), ec);
        if (canvas.Save(relPath)) savedPath = relPath;
    }

    auto d = JsonValue::Object();
    d.Set("hud_enabled", ctx.ScenePtr->IsHUDCanvasEnabled());
    d.Set("element_count", static_cast<int64_t>(canvas.GetElements().size()));
    if (!savedPath.empty()) d.Set("saved_path", savedPath);
    return OkResult(std::move(d), "Updated HUD canvas (" + std::to_string(canvas.GetElements().size()) + " elements).");
}

ToolExecutionResult HandleSetCamera(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.CameraPtr) return ErrorResult("Camera is only available in live editor mode.");

    Vec3 pos = ctx.CameraPtr->GetPosition();
    if (args.Has("position")) ReadVec3Arg(args.Get("position"), pos);

    float yaw = ctx.CameraPtr->GetYaw();
    float pitch = ctx.CameraPtr->GetPitch();

    Vec3 lookAt{};
    if (args.Has("look_at") && ReadVec3Arg(args.Get("look_at"), lookAt)) {
        Vec3 dir = (lookAt - pos).Normalized();
        pitch = ToDegrees(std::asin(std::clamp(dir.y, -0.999f, 0.999f)));
        yaw = ToDegrees(std::atan2(dir.z, dir.x));
    } else {
        if (args.Has("yaw")) yaw = static_cast<float>(args.Get("yaw").AsDouble(yaw));
        if (args.Has("pitch")) pitch = static_cast<float>(args.Get("pitch").AsDouble(pitch));
    }

    if (args.Has("fly_mode")) ctx.CameraPtr->SetFlyMode(args.Get("fly_mode").AsBool(true));
    if (args.Has("third_person")) ctx.CameraPtr->SetThirdPerson(args.Get("third_person").AsBool(false));
    ctx.CameraPtr->SetPosition(pos);
    ctx.CameraPtr->SetPositionAndOrientation(pos, yaw, pitch);

    auto d = JsonValue::Object();
    d.Set("position", Vec3ToJson(pos));
    d.Set("yaw", yaw);
    d.Set("pitch", pitch);
    return OkResult(std::move(d), "Positioned camera.");
}

ToolExecutionResult HandleCaptureViewport(const JsonValue& args, EngineToolContext& ctx) {
    if (!ctx.CaptureViewportFn) {
        return ErrorResult("Viewport capture requires live editor mode (HelaEngine.exe).");
    }

    const bool includeUI = args.Get("include_ui").AsBool(false);
    std::string rawPath = args.Get("save_path").AsString();
    if (rawPath.empty()) {
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        rawPath = "artifacts/mcp_captures/capture_" + std::to_string(ms) + ".png";
    }
    std::string relPath, err;
    if (!EngineToolDispatcher::ResolveSafeWorkspacePath(rawPath, relPath, err)) {
        return ErrorResult(err);
    }

    std::vector<uint8_t> pngBytes;
    int w = 0, h = 0;
    if (!ctx.CaptureViewportFn(relPath, includeUI, pngBytes, w, h, err)) {
        return ErrorResult(err.empty() ? "Viewport capture failed." : err);
    }

    ToolExecutionResult res;
    res.Success = true;
    res.ImageBase64 = Base64Encode(pngBytes.data(), pngBytes.size());
    res.ImageMimeType = "image/png";
    res.Data = JsonValue::Object();
    res.Data.Set("path", relPath);
    res.Data.Set("width", w);
    res.Data.Set("height", h);
    res.Data.Set("bytes", static_cast<int64_t>(pngBytes.size()));
    res.TextSummary = "Captured " + std::to_string(w) + "x" + std::to_string(h) + " viewport PNG to " + relPath;
    return res;
}

ToolExecutionResult HandleReadLogs(const JsonValue& args, EngineToolContext&) {
    const uint64_t sinceSeq = static_cast<uint64_t>(std::max<int64_t>(0, args.Get("since_seq").AsInt(0)));
    const size_t limit = static_cast<size_t>(std::clamp<int64_t>(args.Get("limit").AsInt(80), 1, 500));
    const std::string lvlFilter = ToLower(args.Get("level").AsString("all"));
    const std::string queryFilter = (lvlFilter == "all") ? std::string() : lvlFilter;

    auto entries = Logger::GetRecentLogs(limit, queryFilter, sinceSeq);
    auto arr = JsonValue::Array();
    for (const auto& e : entries) {
        std::string lvl = "info";
        if (e.Level == LogLevel::Warning) lvl = "warning";
        else if (e.Level == LogLevel::Error) lvl = "error";
        else if (e.Level == LogLevel::Success) lvl = "success";

        auto o = JsonValue::Object();
        o.Set("seq", static_cast<int64_t>(e.Seq));
        o.Set("level", lvl);
        o.Set("timestamp", e.Time);
        o.Set("message", e.Message);
        arr.PushBack(o);
    }

    auto d = JsonValue::Object();
    d.Set("latest_seq", static_cast<int64_t>(Logger::GetLatestSequence()));
    d.Set("count", static_cast<int64_t>(arr.Size()));
    d.Set("logs", arr);
    return OkResult(std::move(d), "Returned " + std::to_string(arr.Size()) + " log entries.");
}

} // namespace

// =============================================================================
// Public API
// =============================================================================
bool EngineToolDispatcher::ResolveSafeWorkspacePath(const std::string& userPath, std::string& outRelPath, std::string& outError) {
    if (userPath.empty()) {
        outError = "Path cannot be empty.";
        return false;
    }
    for (unsigned char c : userPath) {
        if (c == '\0' || c < 0x20) {
            outError = "Path contains invalid control characters.";
            return false;
        }
    }
    if (userPath.find(':') != std::string::npos || userPath.find("://") != std::string::npos) {
        outError = "Absolute drive paths and URLs are not allowed.";
        return false;
    }

    std::string norm = userPath;
    std::replace(norm.begin(), norm.end(), '\\', '/');
    if (norm.front() == '/') {
        outError = "Absolute paths starting with '/' are not allowed.";
        return false;
    }

    std::vector<std::string> cleanParts;
    std::stringstream ss(norm);
    std::string seg;
    while (std::getline(ss, seg, '/')) {
        if (seg.empty() || seg == ".") continue;
        if (seg == "..") {
            outError = "Directory traversal ('..') is blocked.";
            return false;
        }
        cleanParts.push_back(seg);
    }
    if (cleanParts.empty()) {
        outError = "Path resolves to workspace root instead of a target path.";
        return false;
    }

    std::string joined;
    for (size_t i = 0; i < cleanParts.size(); ++i) {
        if (i > 0) joined += "/";
        joined += cleanParts[i];
    }

    const std::string low = ToLower(joined);
    if (low.find("gemini_api_key") != std::string::npos ||
        low.rfind(".git", 0) == 0 ||
        low.rfind(".env", 0) == 0) {
        outError = "Access to protected config/repository paths is denied.";
        return false;
    }

    outRelPath = std::move(joined);
    return true;
}

JsonValue EngineToolDispatcher::ConvertSchemaForGemini(const JsonValue& schema) {
    if (!schema.IsObject()) return schema;

    auto out = JsonValue::Object();
    for (const auto& [k, v] : schema.AsObject()) {
        if (k == "default" || k == "additionalProperties" || k == "minimum" || k == "maximum" ||
            k == "$schema" || k == "title") {
            continue;
        }
        if (k == "type" && v.IsString()) {
            std::string up = v.AsString();
            for (char& c : up) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            out.Set("type", up);
        } else if (k == "properties" && v.IsObject()) {
            auto props = JsonValue::Object();
            for (const auto& [pk, pv] : v.AsObject()) {
                props.Set(pk, ConvertSchemaForGemini(pv));
            }
            out.Set("properties", props);
        } else if (k == "items" && v.IsObject()) {
            out.Set("items", ConvertSchemaForGemini(v));
        } else {
            out.Set(k, v);
        }
    }
    return out;
}

const std::vector<ToolDefinition>& EngineToolDispatcher::GetTools() {
    static const std::vector<ToolDefinition> kTools = []() {
        std::vector<ToolDefinition> t;

        t.push_back({ "get_engine_status",
            "Inspect live/headless engine state, active scene metadata, camera pose, and renderer metrics.",
            MakeObjectSchema({}), true });

        t.push_back({ "get_scene_overview",
            "Get scene settings, terrain metadata, and entity list (optional name filter, details toggle, limit).",
            MakeObjectSchema({
                {"filter", PropStr("Optional case-insensitive entity name filter")},
                {"include_details", PropBool("Include component properties for every entity")},
                {"limit", PropInt("Max entities to return (default 120)")}
            }), true });

        t.push_back({ "list_entities",
            "List entities filtered by name/tag substring, component type, or proximity radius.",
            MakeObjectSchema({
                {"tag_contains", PropStr("Filter by entity name substring")},
                {"component", PropStr("mesh | light | collider | rigidbody | script | interactive | trigger | ai | particle | audio | player")},
                {"near_position", PropVec3("Filter near [x, y, z]")},
                {"radius", PropNum("Proximity radius in meters")},
                {"limit", PropInt("Max results (default 100)")}
            }), true });

        t.push_back({ "get_entity",
            "Inspect full transform, tags, health, and component details for one entity by id or name.",
            MakeObjectSchema({
                {"id", PropInt("Entity ID")},
                {"name", PropStr("Entity name (exact or substring)")}
            }), true });

        {
            auto propsObj = EntityComponentSchemaProps();
            auto schema = JsonValue::Object();
            schema.Set("type", "object");
            schema.Set("properties", propsObj);
            t.push_back({ "spawn_entity",
                "Create a 3D entity with transform, mesh/model, PBR material, light, collider, rigidbody, Lua script, AI, particles, interactive/trigger, or audio.",
                schema, false });
        }

        {
            auto itemSchema = JsonValue::Object();
            itemSchema.Set("type", "object");
            itemSchema.Set("properties", EntityComponentSchemaProps());
            auto arrSchema = JsonValue::Object();
            arrSchema.Set("type", "array");
            arrSchema.Set("items", itemSchema);
            arrSchema.Set("description", "Array of entity specs (same fields as spawn_entity)");
            t.push_back({ "batch_spawn_entities",
                "Spawn multiple entities in a single call (up to 250) with undo checkpoint. Ideal for architecture, props, torches, enemies, and level geometry.",
                MakeObjectSchema({{"entities", arrSchema}}, {"entities"}), false });
        }

        {
            auto propsObj = EntityComponentSchemaProps();
            propsObj.Set("id", PropInt("Target entity ID"));
            auto schema = JsonValue::Object();
            schema.Set("type", "object");
            schema.Set("properties", propsObj);
            t.push_back({ "update_entity",
                "Modify transform or attach/update/remove components on an existing entity (lookup by id or name).",
                schema, false });
        }

        t.push_back({ "delete_entity",
            "Destroy an entity from the active scene (supports undo).",
            MakeObjectSchema({ {"id", PropInt("Entity ID")}, {"name", PropStr("Entity name")} }), false });

        t.push_back({ "clone_entity",
            "Duplicate an existing entity (with all its components) to an optional new name and world position.",
            MakeObjectSchema({
                {"id", PropInt("Source entity ID")},
                {"name", PropStr("Source entity name")},
                {"new_name", PropStr("Optional cloned entity name")},
                {"position", PropVec3("Optional [x, y, z] position")}
            }), false });

        t.push_back({ "create_scene",
            "Create a fresh scene from a built-in template (blank, empty, courtyard, outdoor, action_rpg, first_person, third_person, dungeon, survival, battle_royale, sanctuary, citadel, alpine, showcase).",
            MakeObjectSchema({
                {"title", PropStr("Scene title")},
                {"template", PropStr("Template key (default blank)")},
                {"save_path", PropStr("Optional .hela file path to save immediately")}
            }, {"title"}), false });

        t.push_back({ "load_scene",
            "Load an existing .hela scene file into the engine.",
            MakeObjectSchema({ {"path", PropStr("Relative path to .hela file")} }, {"path"}), false });

        t.push_back({ "save_scene",
            "Save the active scene (entities, settings, terrain snapshot, water) to a .hela file.",
            MakeObjectSchema({ {"path", PropStr("Optional .hela path (defaults to current scene path)")} }), false });

        t.push_back({ "save_prefab",
            "Save an entity (and its hierarchy) as a reusable .hela_prefab asset.",
            MakeObjectSchema({
                {"id", PropInt("Entity ID")},
                {"name", PropStr("Entity name")},
                {"path", PropStr("Target .hela_prefab path")}
            }), false });

        t.push_back({ "instantiate_prefab",
            "Spawn a reusable .hela_prefab asset at a position (optionally snapped to terrain).",
            MakeObjectSchema({
                {"path", PropStr("Relative .hela_prefab path")},
                {"position", PropVec3("[x, y, z]")},
                {"snap_to_ground", PropBool("Snap Y onto terrain")},
                {"y_offset", PropNum("Vertical offset when snapped")},
                {"name", PropStr("Optional root name override")}
            }, {"path"}), false });

        t.push_back({ "undo", "Undo the last scene edit.", MakeObjectSchema({}), false });
        t.push_back({ "redo", "Redo the last undone scene edit.", MakeObjectSchema({}), false });

        t.push_back({ "set_play_mode",
            "Switch engine mode: 'edit' (stop & restore snapshot), 'play' (full gameplay + Lua), 'pause', or 'simulate'.",
            MakeObjectSchema({ {"mode", PropStr("edit | play | pause | simulate")} }, {"mode"}), false });

        t.push_back({ "set_world_settings",
            "Configure gameplay mode, time of day (0..24), dynamic weather, fog density, sun intensity, wind, and post-processing.",
            MakeObjectSchema({
                {"title", PropStr("Scene title")},
                {"gameplay_mode", PropStr("standard | first_person | third_person | action_rpg | survival | battle_royale")},
                {"weapons_enabled", PropBool("Enable player weapons")},
                {"first_person", PropBool("True = 1st person; false = 3rd person")},
                {"default_showcase_controls", PropBool("Use default showcase WASD controller")},
                {"character_profile", PropStr("Relative path to .hela_char")},
                {"time_of_day", PropNum("Hour 0.0 .. 24.0 (e.g. 17.2 golden sunset, 12.0 noon, 22.0 night)")},
                {"cycle_time", PropBool("Auto-advance day/night cycle")},
                {"time_speed", PropNum("Day/night cycle speed")},
                {"weather", PropStr("clear | overcast | rain | storm | snow")},
                {"weather_intensity", PropNum("0..1")},
                {"wind_speed", PropNum("Wind strength multiplier")},
                {"fog_density", PropNum("Atmospheric fog density")},
                {"sun_intensity", PropNum("Sun multiplier")},
                {"post_process", MakeObjectSchema({
                    {"bloom", PropBool("Enable bloom")},
                    {"bloom_intensity", PropNum("Bloom intensity")},
                    {"exposure", PropNum("Exposure")},
                    {"contrast", PropNum("Contrast")},
                    {"saturation", PropNum("Saturation")},
                    {"vignette", PropBool("Enable vignette")},
                    {"vignette_strength", PropNum("Vignette strength")}
                })}
            }), false });

        t.push_back({ "setup_terrain",
            "Initialize procedural heightmap terrain (flat, rolling_hills, alpine, volcanic, wilderness) with size and splatmap preset.",
            MakeObjectSchema({
                {"preset", PropStr("flat | rolling_hills | alpine | volcanic | wilderness")},
                {"resolution", PropInt("Grid resolution (default 128)")},
                {"world_size", PropNum("World width/depth in meters (default 160)")},
                {"height_scale", PropNum("Max elevation scale (default 18)")},
                {"seed", PropInt("Procedural noise seed")},
                {"flat_height", PropNum("Elevation when preset=flat")},
                {"dev_grid", PropBool("Show dev checker grid instead of textured terrain")},
                {"apply_wilderness_textures", PropBool("Apply realistic grass/rock/dirt textures")}
            }), false });

        {
            auto strokeSchema = MakeObjectSchema({
                {"x", PropNum("World X center")},
                {"z", PropNum("World Z center")},
                {"tool", PropStr("raise | lower | smooth | flatten")},
                {"radius", PropNum("Brush radius in meters")},
                {"strength", PropNum("Brush strength (default 1.0)")},
                {"target_height", PropNum("Target Y elevation when tool=flatten")},
                {"duration", PropNum("Simulated stroke duration in seconds (default 0.3)")}
            }, {"x", "z"});
            auto strokesArr = JsonValue::Object();
            strokesArr.Set("type", "array");
            strokesArr.Set("items", strokeSchema);
            t.push_back({ "sculpt_terrain",
                "Sculpt mountains, valleys, roads, or flat building pads onto the terrain with brush strokes.",
                MakeObjectSchema({ {"strokes", strokesArr} }, {"strokes"}), false });
        }

        {
            auto ptSchema = MakeObjectSchema({ {"x", PropNum("X")}, {"z", PropNum("Z")} }, {"x", "z"});
            auto ptsArr = JsonValue::Object();
            ptsArr.Set("type", "array");
            ptsArr.Set("items", ptSchema);
            t.push_back({ "query_terrain_height",
                "Sample terrain elevation Y and surface normal at (x, z) or an array of points.",
                MakeObjectSchema({
                    {"x", PropNum("World X")},
                    {"z", PropNum("World Z")},
                    {"points", ptsArr}
                }), true });
        }

        t.push_back({ "configure_water",
            "Enable, position, resize, and tint the real-time reflective water plane.",
            MakeObjectSchema({
                {"enabled", PropBool("Show/hide water")},
                {"center", PropVec3("[x, y, z] water surface center")},
                {"size", MakeObjectSchema({ {"x", PropNum("Width X")}, {"y", PropNum("Length Z")} })},
                {"shallow_color", PropVec3("[r, g, b] shallow tint")},
                {"deep_color", PropVec3("[r, g, b] deep tint")}
            }), false });

        t.push_back({ "scatter_foliage",
            "Scatter procedural animated grass, ferns, flowers, moss, saplings, pines, and oaks onto the terrain.",
            MakeObjectSchema({
                {"mode", PropStr("clump | meadow | remove_radius | clear")},
                {"center", PropVec3("[x, y, z] center for clump/remove_radius")},
                {"radius", PropNum("Brush radius")},
                {"area_size", PropNum("Square size for meadow scatter")},
                {"count", PropInt("Instance count")},
                {"type", PropInt("0=Grass, 1=Fern, 2=Flower, 3=Moss, 4=Sapling, 5=TallPine, 6=BroadleafOak")},
                {"min_scale", PropNum("Minimum scale")},
                {"max_scale", PropNum("Maximum scale")}
            }), false });

        t.push_back({ "generate_biome_world",
            "Generate a complete procedural biome terrain (heightmap, 4-layer biome splats, water, foliage, scanned rocks & atmosphere mood).",
            MakeObjectSchema({
                {"seed", PropInt("Deterministic noise seed")},
                {"preset", PropStr("upcountry | island | alpine | savanna | quarantine")},
                {"world_size", PropNum("World width/depth in meters (default 140)")},
                {"height_scale", PropNum("Peak elevation in meters (default 18)")},
                {"water_level", PropNum("Water plane Y elevation")},
                {"enable_water", PropBool("Enable water plane")},
                {"foliage_density", PropNum("Foliage multiplier (0..2.5)")},
                {"spawn_rocks", PropBool("Scatter scanned Poly Haven boulders/shrubs")},
                {"apply_mood", PropBool("Apply matching biome atmosphere lighting")}
            }), false });

        t.push_back({ "generate_wfc_structure",
            "Solve 3D Wave Function Collapse (WFC) and spawn a modular PBR settlement, hamlet, fort, or indoor horror dungeon.",
            MakeObjectSchema({
                {"seed", PropInt("Deterministic WFC seed")},
                {"kit", PropStr("outpost | hamlet | fort | dungeon")},
                {"width", PropInt("Grid width along X (default 8)")},
                {"depth", PropInt("Grid depth along Z (default 8)")},
                {"floors", PropInt("Vertical floors along Y (1..3)")},
                {"tile_size", PropNum("Tile width in meters (default 4.6)")},
                {"origin", PropVec3("[x, y, z] world center")},
                {"snap_to_terrain", PropBool("Snap to terrain elevation")},
                {"flatten_pad", PropBool("Flatten terrain smoothly under footprint")},
                {"place_player", PropBool("Move player onto a guaranteed walkable tile")}
            }), false });

        t.push_back({ "generate_combined_world",
            "1-Click combined Procedural Biome + 3D Wave Function Collapse world generator (auto-finds flat site, terraces terrain, spawns WFC settlement).",
            MakeObjectSchema({
                {"seed", PropInt("Deterministic world seed")},
                {"biome_preset", PropStr("upcountry | island | alpine | savanna | quarantine")},
                {"wfc_kit", PropStr("outpost | hamlet | fort | dungeon")},
                {"world_size", PropNum("Terrain size in meters (default 140)")},
                {"height_scale", PropNum("Peak elevation (default 18)")},
                {"wfc_width", PropInt("WFC grid width (default 7)")},
                {"wfc_depth", PropInt("WFC grid depth (default 7)")},
                {"wfc_floors", PropInt("WFC building floors (default 2)")}
            }), false });

        t.push_back({ "list_project_assets",
            "Browse local project assets (.hela, .lua, .obj/.gltf, .png, .hela_mat, .hela_quest, .hela_dlg, audio, prefabs).",
            MakeObjectSchema({
                {"subdirectory", PropStr("Relative folder inside workspace (default 'assets')")},
                {"type", PropStr("all | scene | model | texture | material | script | audio | prefab | quest | dialogue | ui")},
                {"query", PropStr("Optional substring filter")},
                {"limit", PropInt("Max items (default 150)")}
            }), true });

        t.push_back({ "search_polyhaven_assets",
            "Search HELA's curated + live PolyHaven CC0 3D model catalog (crates, barrels, lanterns, furniture, props, etc.).",
            MakeObjectSchema({
                {"query", PropStr("Search keyword")},
                {"category", PropStr("all | props | furniture | lighting | industrial | nature | containers")},
                {"limit", PropInt("Max results (default 25)")}
            }), true });

        t.push_back({ "download_and_spawn_polyhaven_asset",
            "Download a real PolyHaven CC0 GLTF 3D model + PBR textures into assets/models/polyhaven/ and spawn it into the scene.",
            MakeObjectSchema({
                {"asset_id", PropStr("PolyHaven asset ID (or search name from search_polyhaven_assets)")},
                {"name", PropStr("Optional spawned entity name")},
                {"position", PropVec3("[x, y, z]")},
                {"rotation", PropVec3("[rx, ry, rz]")},
                {"scale", PropVec3("[sx, sy, sz]")},
                {"snap_to_ground", PropBool("Snap onto terrain ground (default true)")},
                {"y_offset", PropNum("Vertical offset")},
                {"add_collider", PropBool("Auto-fit physics collider (default true)")}
            }, {"asset_id"}), false });

        t.push_back({ "get_lua_api_reference",
            "Get complete verified list of HELA Lua 5.4 lifecycle callbacks, Entity methods, and global hela.* engine APIs.",
            MakeObjectSchema({}), true });

        t.push_back({ "read_project_file",
            "Read a text file inside the project workspace (.lua, .hela, .hela_quest, .hela_dlg, .hela_mat, .hela_ui, .cfg).",
            MakeObjectSchema({ {"path", PropStr("Relative path inside project workspace")} }, {"path"}), true });

        t.push_back({ "write_lua_script",
            "Write a Lua 5.4 gameplay script under assets/scripts/, syntax-check it, optionally attach it to an entity, and hot-reload it.",
            MakeObjectSchema({
                {"path", PropStr("Relative path (e.g. assets/scripts/boss_ai.lua)")},
                {"code", PropStr("Complete Lua 5.4 script source code")},
                {"validate_syntax", PropBool("Compile-check syntax via Lua 5.4 before saving (default true)")},
                {"attach_entity_id", PropInt("Optional entity ID to attach this script to")},
                {"hot_reload", PropBool("Hot-reload on live entities using this script (default true)")}
            }, {"path", "code"}), false });

        t.push_back({ "create_quest",
            "Author and save a .hela_quest RPG quest definition with objectives and rewards.",
            MakeObjectSchema({
                {"id", PropStr("Unique quest ID")},
                {"title", PropStr("Display quest title")},
                {"description", PropStr("Quest description")},
                {"reward_exp", PropInt("XP reward")},
                {"reward_item", PropStr("Reward item name")},
                {"next_quest_id", PropStr("Chained follow-up quest ID")},
                {"path", PropStr("Output .hela_quest path (optional)")},
                {"start_now", PropBool("Start quest immediately if live")},
                {"objectives", [&]() {
                    auto objSchema = MakeObjectSchema({
                        {"id", PropStr("Objective ID")},
                        {"description", PropStr("HUD objective text")},
                        {"type", PropStr("Custom | TalkTo | Kill | Collect | ReachLocation")},
                        {"target", PropStr("Target tag or name")},
                        {"required_count", PropInt("Count needed")}
                    }, {"description"});
                    auto arr = JsonValue::Object();
                    arr.Set("type", "array");
                    arr.Set("items", objSchema);
                    return arr;
                }()}
            }, {"id", "title"}), false });

        t.push_back({ "create_dialogue",
            "Author and save a branching NPC .hela_dlg dialogue tree with speakers, choices, quest conditions, and events.",
            MakeObjectSchema({
                {"name", PropStr("Character / dialogue asset name")},
                {"path", PropStr("Output .hela_dlg path (optional)")},
                {"start_node_id", PropStr("Entry node ID (default 'start')")},
                {"nodes", [&]() {
                    auto choiceSchema = MakeObjectSchema({
                        {"text", PropStr("Choice label shown to player")},
                        {"target_node_id", PropStr("Target node ID")},
                        {"required_quest_id", PropStr("Optional prerequisite quest ID")},
                        {"required_quest_state", PropInt("-1=Any, 0=NotStarted, 1=Active, 2=Completed, 3=Failed")},
                        {"trigger_event", PropStr("Optional event string (e.g. start_quest:my_quest)")}
                    }, {"text", "target_node_id"});
                    auto choicesArr = JsonValue::Object();
                    choicesArr.Set("type", "array");
                    choicesArr.Set("items", choiceSchema);

                    auto nodeSchema = MakeObjectSchema({
                        {"id", PropStr("Node ID")},
                        {"speaker", PropStr("Speaker name")},
                        {"text", PropStr("Spoken line")},
                        {"audio_file", PropStr("Optional voice-over audio path")},
                        {"next_node_id", PropStr("Next node ID for linear advance")},
                        {"trigger_event", PropStr("Optional event dispatched on enter")},
                        {"choices", choicesArr}
                    }, {"id", "text"});
                    auto arr = JsonValue::Object();
                    arr.Set("type", "array");
                    arr.Set("items", nodeSchema);
                    return arr;
                }()}
            }, {"name", "nodes"}), false });

        t.push_back({ "create_material",
            "Create and save a .hela_mat PBR material asset with albedo/metallic/roughness/emissive and optional texture maps.",
            MakeObjectSchema({
                {"name", PropStr("Material name")},
                {"path", PropStr("Output .hela_mat path (optional)")},
                {"base_color", PropVec3("[r, g, b] 0..1")},
                {"metallic", PropNum("0..1")},
                {"roughness", PropNum("0..1")},
                {"ao", PropNum("0..1")},
                {"emissive", PropNum("Emissive strength")},
                {"emissive_color", PropVec3("[r, g, b]")},
                {"triplanar", PropBool("Enable triplanar mapping")},
                {"triplanar_scale", PropNum("Triplanar scale")},
                {"albedo_map", PropStr("Relative albedo texture path")},
                {"normal_map", PropStr("Relative normal map path")},
                {"orm_map", PropStr("Relative ORM packed map path")}
            }, {"name"}), false });

        t.push_back({ "configure_hud",
            "Create or modify the scene's in-game HUD UICanvas (panels, text labels, health/stamina bars, crosshairs, buttons) and optionally save .hela_ui.",
            MakeObjectSchema({
                {"clear", PropBool("Clear existing HUD elements first")},
                {"enabled", PropBool("Enable/disable HUD rendering")},
                {"save_path", PropStr("Optional .hela_ui file path")},
                {"elements", [&]() {
                    auto elemSchema = MakeObjectSchema({
                        {"name", PropStr("Unique element ID")},
                        {"type", PropStr("panel | text | progress_bar | crosshair | button | image")},
                        {"anchor", PropStr("top_left | top_center | top_right | center_left | center | center_right | bottom_left | bottom_center | bottom_right")},
                        {"position", MakeObjectSchema({{"x", PropNum("Pixel offset X")}, {"y", PropNum("Pixel offset Y")}})},
                        {"size", MakeObjectSchema({{"x", PropNum("Width px")}, {"y", PropNum("Height px")}})},
                        {"visible", PropBool("Visibility")},
                        {"text", PropStr("Label / title text")},
                        {"value", PropNum("0..1 value for progress_bar")},
                        {"color", [&]() {
                            auto item = JsonValue::Object();
                            item.Set("type", "number");
                            auto arr = JsonValue::Object();
                            arr.Set("type", "array");
                            arr.Set("items", item);
                            arr.Set("description", "[r, g, b, a] 0..1");
                            return arr;
                        }()},
                        {"secondary_color", [&]() {
                            auto item = JsonValue::Object();
                            item.Set("type", "number");
                            auto arr = JsonValue::Object();
                            arr.Set("type", "array");
                            arr.Set("items", item);
                            arr.Set("description", "[r, g, b, a] 0..1");
                            return arr;
                        }()}
                    }, {"name", "type"});
                    auto arr = JsonValue::Object();
                    arr.Set("type", "array");
                    arr.Set("items", elemSchema);
                    return arr;
                }()}
            }), false });

        t.push_back({ "set_camera",
            "Move and aim the live viewport camera (position, look_at or yaw/pitch, fly/third-person mode).",
            MakeObjectSchema({
                {"position", PropVec3("[x, y, z] eye position")},
                {"look_at", PropVec3("[x, y, z] target point to face")},
                {"yaw", PropNum("Yaw degrees (ignored if look_at set)")},
                {"pitch", PropNum("Pitch degrees (ignored if look_at set)")},
                {"fly_mode", PropBool("Editor fly camera mode")},
                {"third_person", PropBool("Third-person spring arm mode")}
            }), false });

        t.push_back({ "capture_viewport_screenshot",
            "Render & capture the live 3D viewport into a PNG image (returns image data so the AI can visually inspect what it built!).",
            MakeObjectSchema({
                {"save_path", PropStr("Optional output PNG path inside workspace")},
                {"include_ui", PropBool("Include editor/HUD UI overlay (default false = clean 3D viewport)")}
            }), true });

        t.push_back({ "read_logs",
            "Read recent engine, script [LUA], and editor log/error lines since a sequence cursor.",
            MakeObjectSchema({
                {"since_seq", PropInt("Only return logs with seq > since_seq")},
                {"limit", PropInt("Max log lines (default 80)")},
                {"level", PropStr("all | info | warning | error | debug")}
            }), true });

        return t;
    }();
    return kTools;
}

JsonValue EngineToolDispatcher::GetGeminiFunctionDeclarations() {
    auto arr = JsonValue::Array();
    for (const auto& t : GetTools()) {
        auto decl = JsonValue::Object();
        decl.Set("name", t.Name);
        decl.Set("description", t.Description);
        decl.Set("parameters", ConvertSchemaForGemini(t.ParametersSchema));
        arr.PushBack(decl);
    }
    return arr;
}

JsonValue EngineToolDispatcher::GetOpenAIToolsSchema() {
    auto arr = JsonValue::Array();
    for (const auto& t : GetTools()) {
        auto fn = JsonValue::Object();
        fn.Set("name", t.Name);
        fn.Set("description", t.Description);
        fn.Set("parameters", t.ParametersSchema);
        auto item = JsonValue::Object();
        item.Set("type", "function");
        item.Set("function", fn);
        arr.PushBack(item);
    }
    return arr;
}

JsonValue EngineToolDispatcher::GetMcpToolsListResult() {
    auto arr = JsonValue::Array();
    for (const auto& t : GetTools()) {
        auto item = JsonValue::Object();
        item.Set("name", t.Name);
        item.Set("description", t.Description);
        item.Set("inputSchema", t.ParametersSchema);
        auto ann = JsonValue::Object();
        ann.Set("readOnlyHint", t.ReadOnly);
        item.Set("annotations", ann);
        arr.PushBack(item);
    }
    auto res = JsonValue::Object();
    res.Set("tools", arr);
    return res;
}

ToolExecutionResult EngineToolDispatcher::Execute(const std::string& toolName, const JsonValue& args, EngineToolContext& ctx) {
    if (toolName == "get_engine_status") return HandleGetEngineStatus(args, ctx);
    if (toolName == "get_scene_overview") return HandleGetSceneOverview(args, ctx);
    if (toolName == "list_entities") return HandleListEntities(args, ctx);
    if (toolName == "get_entity") return HandleGetEntity(args, ctx);
    if (toolName == "spawn_entity") return HandleSpawnEntity(args, ctx);
    if (toolName == "batch_spawn_entities") return HandleBatchSpawnEntities(args, ctx);
    if (toolName == "update_entity") return HandleUpdateEntity(args, ctx);
    if (toolName == "delete_entity") return HandleDeleteEntity(args, ctx);
    if (toolName == "clone_entity") return HandleCloneEntity(args, ctx);
    if (toolName == "create_scene") return HandleCreateScene(args, ctx);
    if (toolName == "load_scene") return HandleLoadScene(args, ctx);
    if (toolName == "save_scene") return HandleSaveScene(args, ctx);
    if (toolName == "save_prefab") return HandleSavePrefab(args, ctx);
    if (toolName == "instantiate_prefab") return HandleInstantiatePrefab(args, ctx);
    if (toolName == "undo") return HandleUndoRedo(false, ctx);
    if (toolName == "redo") return HandleUndoRedo(true, ctx);
    if (toolName == "set_play_mode") return HandleSetPlayMode(args, ctx);
    if (toolName == "set_world_settings") return HandleSetWorldSettings(args, ctx);
    if (toolName == "setup_terrain") return HandleSetupTerrain(args, ctx);
    if (toolName == "sculpt_terrain") return HandleSculptTerrain(args, ctx);
    if (toolName == "query_terrain_height") return HandleQueryTerrainHeight(args, ctx);
    if (toolName == "configure_water") return HandleConfigureWater(args, ctx);
    if (toolName == "scatter_foliage") return HandleScatterFoliage(args, ctx);
    if (toolName == "generate_biome_world") return HandleGenerateBiomeWorld(args, ctx);
    if (toolName == "generate_wfc_structure") return HandleGenerateWfcStructure(args, ctx);
    if (toolName == "generate_combined_world") return HandleGenerateCombinedWorld(args, ctx);
    if (toolName == "list_project_assets") return HandleListProjectAssets(args, ctx);
    if (toolName == "search_polyhaven_assets") return HandleSearchPolyHaven(args, ctx);
    if (toolName == "download_and_spawn_polyhaven_asset") return HandleDownloadAndSpawnPolyHaven(args, ctx);
    if (toolName == "get_lua_api_reference") return HandleGetLuaApiRef(args, ctx);
    if (toolName == "read_project_file") return HandleReadProjectFile(args, ctx);
    if (toolName == "write_lua_script") return HandleWriteLuaScript(args, ctx);
    if (toolName == "create_quest") return HandleCreateQuest(args, ctx);
    if (toolName == "create_dialogue") return HandleCreateDialogue(args, ctx);
    if (toolName == "create_material") return HandleCreateMaterial(args, ctx);
    if (toolName == "configure_hud") return HandleConfigureHUD(args, ctx);
    if (toolName == "set_camera") return HandleSetCamera(args, ctx);
    if (toolName == "capture_viewport_screenshot") return HandleCaptureViewport(args, ctx);
    if (toolName == "read_logs") return HandleReadLogs(args, ctx);
    return ErrorResult("Unknown HELA Engine tool: '" + toolName + "'.");
}

} // namespace Hela
