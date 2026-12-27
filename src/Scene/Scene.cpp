#include "Scene.h"
#include "Entity.h"
#include "../Renderer/Renderer.h"
#include "../Animation/HumanoidIK.h"
#include "../RealityForge/SurfelFusion.h"
#include "../Physics/DestructibleSystem.h"
#include <iostream>
#include <cmath>
#include <algorithm>
#include <cctype>
#include <mutex>
#include <filesystem>

namespace Hela {

namespace {
std::mutex g_HcolCacheMutex;
std::unordered_map<std::string, std::vector<AABB>> g_HcolCache;
} // namespace

// =============================================================================
// Entity Method Implementations
// =============================================================================
TagComponent& Entity::GetTag() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->Tag;
}

const TagComponent& Entity::GetTag() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->Tag;
}

TransformComponent& Entity::GetTransform() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->Transform;
}

const TransformComponent& Entity::GetTransform() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->Transform;
}

bool Entity::HasMesh() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec ? rec->HasMesh : false;
}

MeshComponent& Entity::GetMesh() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->Mesh;
}

const MeshComponent& Entity::GetMesh() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->Mesh;
}

void Entity::AddMesh(const MeshComponent& mesh) {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->Mesh = mesh;
        rec->HasMesh = true;
    }
}

bool Entity::HasSkeletalMesh() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec ? rec->HasSkeletalMesh : false;
}

SkeletalMeshComponent& Entity::GetSkeletalMesh() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->SkeletalMesh;
}

const SkeletalMeshComponent& Entity::GetSkeletalMesh() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->SkeletalMesh;
}

void Entity::AddSkeletalMesh(const SkeletalMeshComponent& skel) {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->SkeletalMesh = skel;
        rec->HasSkeletalMesh = true;
    }
}

void Entity::RemoveSkeletalMesh() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->HasSkeletalMesh = false;
    }
}

bool Entity::HasPointLight() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec ? rec->HasPointLight : false;
}

PointLightComponent& Entity::GetPointLight() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->PointLight;
}

const PointLightComponent& Entity::GetPointLight() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->PointLight;
}

void Entity::AddPointLight(const PointLightComponent& light) {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->PointLight = light;
        rec->HasPointLight = true;
    }
}

bool Entity::HasInteractive() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec ? rec->HasInteractive : false;
}

InteractiveComponent& Entity::GetInteractive() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->Interactive;
}

const InteractiveComponent& Entity::GetInteractive() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->Interactive;
}

void Entity::AddInteractive(const InteractiveComponent& interactive) {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->Interactive = interactive;
        rec->HasInteractive = true;
        rec->Health = interactive.Health;
        rec->MaxHealth = interactive.MaxHealth;
    }
}

bool Entity::HasTriggerVolume() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec ? rec->HasTriggerVolume : false;
}

TriggerVolumeComponent& Entity::GetTriggerVolume() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->TriggerVolume;
}

const TriggerVolumeComponent& Entity::GetTriggerVolume() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->TriggerVolume;
}

void Entity::AddTriggerVolume(const TriggerVolumeComponent& trigger) {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->TriggerVolume = trigger;
        rec->HasTriggerVolume = true;
    }
}

bool Entity::HasRigidBody() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec ? rec->HasRigidBody : false;
}

RigidBodyComponent& Entity::GetRigidBody() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->RigidBody;
}

const RigidBodyComponent& Entity::GetRigidBody() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->RigidBody;
}

void Entity::AddRigidBody(const RigidBodyComponent& rb) {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->RigidBody = rb;
        rec->HasRigidBody = true;
    }
}

bool Entity::HasCollider() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec ? rec->HasCollider : false;
}

ColliderComponent& Entity::GetCollider() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->Collider;
}

const ColliderComponent& Entity::GetCollider() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->Collider;
}

void Entity::AddCollider(const ColliderComponent& col) {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->Collider = col;
        rec->HasCollider = true;
    }
}

void Entity::RemoveCollider() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->HasCollider = false;
    }
}

void Entity::FitColliderToMesh() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (!rec || !rec->HasMesh || rec->Mesh.Shape == MeshShape::None) return;

    Vec3 boxSize = {1.0f, 1.0f, 1.0f};
    Vec3 centerOffset = {0.0f, 0.0f, 0.0f};
    bool isWalkable = true;
    bool isTrigger = false;

    std::string tagLower = rec->Tag.Tag;
    for (char& c : tagLower) c = static_cast<char>(std::tolower(c));

    // Pure VFX/lights do not require physical collision
    if (tagLower.find("light") != std::string::npos ||
        tagLower.find("flame") != std::string::npos) {
        rec->HasCollider = false;
        return;
    }

    // Handheld weapons and items act as triggers rather than blocking solid walls
    if (tagLower.find("blade") != std::string::npos ||
        tagLower.find("sword") != std::string::npos ||
        tagLower.find("weapon") != std::string::npos) {
        isTrigger = true;
    }

    // Foliage grass/bushes/flowers: walkable trigger, does not block character walking
    if (tagLower.rfind("foliage_", 0) == 0 ||
        tagLower.find("grass") != std::string::npos ||
        tagLower.find("flower") != std::string::npos ||
        tagLower.find("fern") != std::string::npos ||
        tagLower.find("moss") != std::string::npos ||
        tagLower.find("dandelion") != std::string::npos ||
        tagLower.find("botany") != std::string::npos) {
        isTrigger = true;
    }

    ColliderType colType = ColliderType::Box;
    bool autoFitted = true;

    if (rec->Mesh.Shape == MeshShape::CustomModel && !rec->Mesh.ModelPath.empty()) {
        std::shared_ptr<Model> mdl = ModelManager::GetOrLoadModel(rec->Mesh.ModelPath);
        colType = ColliderType::MeshAABB;

        if (mdl && mdl->IsLoaded()) {
            const AABB& b = mdl->GetBounds();
            boxSize = b.max - b.min;
            centerOffset = (b.max + b.min) * 0.5f;

            // Tree detection: fit collision to TRUNK rather than wide upper leafy canopy!
            std::string pathLower = rec->Mesh.ModelPath;
            for (char& c : pathLower) c = static_cast<char>(std::tolower(c));
            bool isTree = (pathLower.find("tree") != std::string::npos ||
                           pathLower.find("pine") != std::string::npos ||
                           pathLower.find("fir") != std::string::npos ||
                           pathLower.find("oak") != std::string::npos ||
                           pathLower.find("birch") != std::string::npos ||
                           tagLower.find("tree") != std::string::npos);

            if (isTree) {
                float trunkRadius = std::clamp(boxSize.x * 0.16f, 0.22f, 0.55f);
                boxSize.x = trunkRadius * 2.0f;
                boxSize.z = trunkRadius * 2.0f;
                centerOffset.x = (b.max.x + b.min.x) * 0.5f;
                centerOffset.z = (b.max.z + b.min.z) * 0.5f;
                colType = ColliderType::Box;
                isTrigger = false; // Solid trunk blocks player
            }
            autoFitted = true;
        } else {
            autoFitted = false;
        }
    } else if (rec->Mesh.Shape == MeshShape::Cube) {
        boxSize = {1.0f, 1.0f, 1.0f};
        centerOffset = {0.0f, 0.0f, 0.0f};
        colType = ColliderType::Box;
    } else if (rec->Mesh.Shape == MeshShape::Sphere) {
        boxSize = {1.0f, 1.0f, 1.0f};
        centerOffset = {0.0f, 0.0f, 0.0f};
        colType = ColliderType::Sphere;
        rec->Collider.SphereRadius = 0.5f;
    } else if (rec->Mesh.Shape == MeshShape::Cylinder) {
        boxSize = {0.8f, 2.0f, 0.8f};
        centerOffset = {0.0f, 0.0f, 0.0f};
        colType = ColliderType::Box;
    }

    rec->Collider.Type = colType;
    rec->Collider.BoxSize = boxSize;
    rec->Collider.CenterOffset = centerOffset;
    rec->Collider.AlignBottom = false;
    rec->Collider.IsWalkable = isWalkable;
    rec->Collider.IsTrigger = isTrigger;
    rec->Collider.Enabled = true;
    rec->Collider.AutoFitted = autoFitted;
    rec->HasCollider = true;

    if (rec->HasRigidBody) {
        rec->RigidBody.BoxExtents = { boxSize.x * 0.5f, boxSize.y * 0.5f, boxSize.z * 0.5f };
    }
}

bool Entity::HasScript() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec ? rec->HasScript : false;
}

ScriptComponent& Entity::GetScript() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->Script;
}

const ScriptComponent& Entity::GetScript() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->Script;
}

void Entity::AddScript(const ScriptComponent& script) {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->Script = script;
        rec->HasScript = true;
    }
}

void Entity::RemoveScript() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->HasScript = false;
    }
}

bool Entity::HasAudioSource() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec ? rec->HasAudioSource : false;
}

AudioSourceComponent& Entity::GetAudioSource() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->AudioSource;
}

const AudioSourceComponent& Entity::GetAudioSource() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->AudioSource;
}

void Entity::AddAudioSource(const AudioSourceComponent& audio) {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->AudioSource = audio;
        rec->HasAudioSource = true;
    }
}

void Entity::RemoveAudioSource() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->HasAudioSource = false;
    }
}

bool Entity::HasCamera() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec ? rec->HasCamera : false;
}

CameraComponent& Entity::GetCamera() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->Camera;
}

const CameraComponent& Entity::GetCamera() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->Camera;
}

void Entity::AddCamera(const CameraComponent& cam) {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->Camera = cam;
        rec->HasCamera = true;
    }
}

void Entity::RemoveCamera() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->HasCamera = false;
    }
}

bool Entity::HasUICanvas() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec ? rec->HasUICanvas : false;
}

UICanvasComponent& Entity::GetUICanvas() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->UICanvasComp;
}

const UICanvasComponent& Entity::GetUICanvas() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->UICanvasComp;
}

void Entity::AddUICanvas(const UICanvasComponent& canvas) {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->UICanvasComp = canvas;
        rec->HasUICanvas = true;
    }
}

void Entity::RemoveUICanvas() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->HasUICanvas = false;
    }
}

bool Entity::HasVisualFlow() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec ? rec->HasVisualFlow : false;
}

VisualFlowComponent& Entity::GetVisualFlow() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->VisualFlow;
}

const VisualFlowComponent& Entity::GetVisualFlow() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->VisualFlow;
}

void Entity::AddVisualFlow(const VisualFlowComponent& flow) {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->VisualFlow = flow;
        rec->HasVisualFlow = true;
    }
}

void Entity::RemoveVisualFlow() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->HasVisualFlow = false;
    }
}

bool Entity::HasInventory() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec ? rec->HasInventory : false;
}

InventoryComponent& Entity::GetInventory() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->Inventory;
}

const InventoryComponent& Entity::GetInventory() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->Inventory;
}

void Entity::AddInventory(const InventoryComponent& inv) {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->Inventory = inv;
        rec->HasInventory = true;
    }
}

void Entity::RemoveInventory() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->HasInventory = false;
    }
}

bool Entity::HasAIController() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec ? rec->HasAIController : false;
}

AIControllerComponent& Entity::GetAIController() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->AIController;
}

const AIControllerComponent& Entity::GetAIController() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->AIController;
}

void Entity::AddAIController(const AIControllerComponent& ai) {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->AIController = ai;
        rec->HasAIController = true;
    }
}

void Entity::RemoveAIController() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->HasAIController = false;
    }
}

bool Entity::HasPostProcessVolume() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec ? rec->HasPostProcessVolume : false;
}

PostProcessVolumeComponent& Entity::GetPostProcessVolume() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->PostProcessVolume;
}

const PostProcessVolumeComponent& Entity::GetPostProcessVolume() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->PostProcessVolume;
}

void Entity::AddPostProcessVolume(const PostProcessVolumeComponent& pp) {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->PostProcessVolume = pp;
        rec->HasPostProcessVolume = true;
    }
}

void Entity::RemovePostProcessVolume() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->HasPostProcessVolume = false;
    }
}

bool Entity::HasParticleEmitter() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec ? rec->HasParticleEmitter : false;
}

ParticleEmitterComponent& Entity::GetParticleEmitter() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->ParticleEmitter;
}

const ParticleEmitterComponent& Entity::GetParticleEmitter() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->ParticleEmitter;
}

void Entity::AddParticleEmitter(const ParticleEmitterComponent& pe) {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->ParticleEmitter = pe;
        rec->HasParticleEmitter = true;
    }
}

void Entity::RemoveParticleEmitter() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->HasParticleEmitter = false;
    }
}

bool Entity::HasGaussianSplat() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec ? rec->HasGaussianSplat : false;
}

GaussianSplatComponent& Entity::GetGaussianSplat() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->GaussianSplat;
}

const GaussianSplatComponent& Entity::GetGaussianSplat() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->GaussianSplat;
}

void Entity::AddGaussianSplat(const GaussianSplatComponent& splat) {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->GaussianSplat = splat;
        rec->HasGaussianSplat = true;
    }
}

void Entity::RemoveGaussianSplat() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->HasGaussianSplat = false;
    }
}

bool Entity::HasSurfelModel() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec ? rec->HasSurfelModel : false;
}

SurfelComponent& Entity::GetSurfelModel() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->SurfelModel;
}

const SurfelComponent& Entity::GetSurfelModel() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->SurfelModel;
}

void Entity::AddSurfelModel(const SurfelComponent& comp) {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->SurfelModel = comp;
        rec->HasSurfelModel = true;
    }
}

void Entity::RemoveSurfelModel() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->HasSurfelModel = false;
    }
}

bool Entity::HasDecal() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec ? rec->HasDecal : false;
}

DecalComponent& Entity::GetDecal() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->Decal;
}

const DecalComponent& Entity::GetDecal() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->Decal;
}

void Entity::AddDecal(const DecalComponent& decal) {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->Decal = decal;
        rec->HasDecal = true;
    }
}

void Entity::RemoveDecal() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->HasDecal = false;
    }
}

// Destructible
bool Entity::HasDestructible() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec ? rec->HasDestructible : false;
}
DestructibleComponent& Entity::GetDestructible() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->Destructible;
}
const DestructibleComponent& Entity::GetDestructible() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->Destructible;
}
void Entity::AddDestructible(const DestructibleComponent& comp) {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->Destructible = comp;
        rec->HasDestructible = true;
    }
}
void Entity::RemoveDestructible() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) rec->HasDestructible = false;
}

// Debris
bool Entity::HasDebris() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec ? rec->HasDebris : false;
}
DebrisComponent& Entity::GetDebris() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->Debris;
}
const DebrisComponent& Entity::GetDebris() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->Debris;
}
void Entity::AddDebris(const DebrisComponent& comp) {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->Debris = comp;
        rec->HasDebris = true;
    }
}
void Entity::RemoveDebris() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) rec->HasDebris = false;
}

// LipSync
bool Entity::HasLipSync() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec ? rec->HasLipSync : false;
}
LipSyncComponent& Entity::GetLipSync() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->LipSync;
}
const LipSyncComponent& Entity::GetLipSync() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->LipSync;
}
void Entity::AddLipSync(const LipSyncComponent& comp) {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->LipSync = comp;
        rec->HasLipSync = true;
    }
}
void Entity::RemoveLipSync() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) rec->HasLipSync = false;
}

// RibbonTrail
bool Entity::HasRibbonTrail() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec ? rec->HasRibbonTrail : false;
}
RibbonTrailComponent& Entity::GetRibbonTrail() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->RibbonTrail;
}
const RibbonTrailComponent& Entity::GetRibbonTrail() const {
    const EntityRecord* rec = m_Scene->FindRecord(m_ID);
    return rec->RibbonTrail;
}
void Entity::AddRibbonTrail(const RibbonTrailComponent& comp) {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) {
        rec->RibbonTrail = comp;
        rec->HasRibbonTrail = true;
    }
}
void Entity::RemoveRibbonTrail() {
    EntityRecord* rec = m_Scene->FindRecord(m_ID);
    if (rec) rec->HasRibbonTrail = false;
}

namespace {
bool IsNonBlockingAutoTag(const std::string& rawTag, const std::string& lowerTag) {
    if (lowerTag.find("blade") != std::string::npos ||
        lowerTag.find("sword") != std::string::npos ||
        lowerTag.find("weapon") != std::string::npos ||
        lowerTag.rfind("vm_", 0) == 0 ||
        lowerTag.rfind("tp_wpn", 0) == 0 ||
        lowerTag.rfind("xeno_", 0) == 0 ||
        lowerTag.find("grenade") != std::string::npos ||
        lowerTag.find("laserdot") != std::string::npos ||
        lowerTag.find("flashlight") != std::string::npos ||
        lowerTag.find("light") != std::string::npos ||
        lowerTag.find("flame") != std::string::npos ||
        lowerTag.find("grass") != std::string::npos ||
        lowerTag.find("flower") != std::string::npos ||
        lowerTag.find("fern") != std::string::npos ||
        lowerTag.find("moss") != std::string::npos ||
        lowerTag.find("dandelion") != std::string::npos ||
        lowerTag.find("botany") != std::string::npos ||
        lowerTag.find("shrub") != std::string::npos ||
        lowerTag.find("bush") != std::string::npos ||
        lowerTag.rfind("item_", 0) == 0 ||
        lowerTag.rfind("note_", 0) == 0 ||
        lowerTag.rfind("pickup_", 0) == 0 ||
        lowerTag.rfind("medstim_", 0) == 0 ||
        lowerTag.rfind("battery_", 0) == 0) {
        return true;
    }
    if (rawTag.rfind("Foliage_", 0) == 0 &&
        lowerTag.find("tree") == std::string::npos &&
        lowerTag.find("boulder") == std::string::npos &&
        lowerTag.find("rock") == std::string::npos) {
        return true;
    }
    return false;
}

bool IsTreeModelEntity(const std::string& lowerTag, const std::string& modelPath) {
    std::string pathLower = modelPath;
    for (char& c : pathLower) c = static_cast<char>(std::tolower(c));
    return (pathLower.find("tree") != std::string::npos ||
            pathLower.find("pine") != std::string::npos ||
            pathLower.find("fir") != std::string::npos ||
            pathLower.find("oak") != std::string::npos ||
            pathLower.find("birch") != std::string::npos ||
            lowerTag.find("tree") != std::string::npos);
}

bool ModelHasExactCollisionTriangles(const std::string& modelPath) {
    auto mdl = ModelManager::GetOrLoadModel(modelPath);
    if (!mdl || !mdl->IsLoaded()) return false;
    for (const auto& sub : mdl->GetSubmeshes()) {
        if ((!sub.CollisionPositions.empty() && sub.CollisionIndices.size() >= 3) ||
            (!sub.CPUBuffers_Vertices.empty() && sub.CPUBuffers_Indices.size() >= 3)) {
            return true;
        }
    }
    return false;
}
} // namespace

bool ShouldUseExactMeshCollider(const EntityRecord& rec) {
    if (!rec.Tag.Active || IsPlayerEntity(rec)) return false;
    if (rec.HasSkeletalMesh) return false;
    if (rec.HasInteractive && rec.Interactive.Type == InteractiveType::Door && rec.Interactive.IsOpen) return false;
    if (rec.HasRigidBody) return false; // RigidBody pipeline handles its own Jolt body
    if (!rec.HasMesh || rec.Mesh.Shape != MeshShape::CustomModel || rec.Mesh.ModelPath.empty()) return false;

    if (rec.HasCollider) {
        if (!rec.Collider.Enabled) return false;
        return rec.Collider.Type == ColliderType::MeshAABB;
    }

    // Automatic exact 3D triangle mesh collision for static custom 3D models without an explicit collider!
    std::string lowerTag = rec.Tag.Tag;
    for (char& c : lowerTag) c = static_cast<char>(std::tolower(c));
    if (IsNonBlockingAutoTag(rec.Tag.Tag, lowerTag)) return false;
    if (IsTreeModelEntity(lowerTag, rec.Mesh.ModelPath)) return false; // Trees keep trunk-only Box collision
    return true;
}

std::vector<AABB> Scene::GetActiveColliders(bool includeRotatedBoxes, bool excludeExactMeshColliders) const {
    std::vector<AABB> colliders;
    colliders.reserve(m_Entities.size() * 2);
    for (const auto& rec : m_Entities) {
        if (!rec.Tag.Active) continue;
        if (IsPlayerEntity(rec)) continue;
        // Opened interactive doors allow passage through the doorway.
        if (rec.HasInteractive && rec.Interactive.Type == InteractiveType::Door && rec.Interactive.IsOpen) continue;

        // When Jolt Physics is syncing exact MeshShape bodies directly from 3D model triangles,
        // skip emitting a coarse bounding box for those entities so doorways/arches/hollows remain open.
        if (excludeExactMeshColliders && ShouldUseExactMeshCollider(rec) &&
            ModelHasExactCollisionTriangles(rec.Mesh.ModelPath)) {
            continue;
        }

        TransformComponent worldTf = rec.Transform;
        if (rec.ParentID != 0) {
            worldTf.Position = GetWorldPosition(rec.ID);
        }

        // 1. Explicit Collider Component
        if (rec.HasCollider) {
            // Lazy auto-fit if custom model collider was created before model loaded or deserialized with default 1x1x1 box
            if (rec.Collider.Enabled && rec.HasMesh && rec.Mesh.Shape == MeshShape::CustomModel && !rec.Mesh.ModelPath.empty() && !rec.Collider.AutoFitted) {
                const bool isDefaultBox = (std::abs(rec.Collider.BoxSize.x - 1.0f) < 1e-4f &&
                                           std::abs(rec.Collider.BoxSize.y - 1.0f) < 1e-4f &&
                                           std::abs(rec.Collider.BoxSize.z - 1.0f) < 1e-4f &&
                                           rec.Collider.CenterOffset.LengthSquared() < 1e-5f);
                if (isDefaultBox) {
                    Entity(rec.ID, const_cast<Scene*>(this)).FitColliderToMesh();
                    if (excludeExactMeshColliders && ShouldUseExactMeshCollider(rec) &&
                        ModelHasExactCollisionTriangles(rec.Mesh.ModelPath)) {
                        continue;
                    }
                } else {
                    const_cast<EntityRecord&>(rec).Collider.AutoFitted = true;
                }
            }

            if (rec.Collider.Enabled && !rec.Collider.IsTrigger) {
                bool emittedSubmeshes = false;
                if (rec.Collider.Type == ColliderType::MeshAABB && rec.HasMesh &&
                    rec.Mesh.Shape == MeshShape::CustomModel && !rec.Mesh.ModelPath.empty()) {
                    if (auto mdl = ModelManager::GetOrLoadModel(rec.Mesh.ModelPath)) {
                        if (mdl->IsLoaded() && mdl->GetSubmeshes().size() > 1) {
                            for (const auto& sub : mdl->GetSubmeshes()) {
                                if (sub.Bounds.max.x > sub.Bounds.min.x ||
                                    sub.Bounds.max.y > sub.Bounds.min.y ||
                                    sub.Bounds.max.z > sub.Bounds.min.z) {
                                    ColliderComponent subCol;
                                    subCol.Type = ColliderType::Box;
                                    subCol.BoxSize = sub.Bounds.max - sub.Bounds.min;
                                    subCol.CenterOffset = (sub.Bounds.max + sub.Bounds.min) * 0.5f;
                                    colliders.push_back(subCol.GetWorldAABB(worldTf));
                                    emittedSubmeshes = true;
                                }
                            }
                        }
                    }
                }
                const bool hasRotation = (std::abs(rec.Transform.Rotation.x) > 1e-3f ||
                                          std::abs(rec.Transform.Rotation.y) > 1e-3f ||
                                          std::abs(rec.Transform.Rotation.z) > 1e-3f);
                if (!emittedSubmeshes && (includeRotatedBoxes || rec.Collider.Type != ColliderType::Box || !hasRotation)) {
                    colliders.push_back(rec.Collider.GetWorldAABB(worldTf));
                }
            }
            continue;
        }

        // 2. RigidBody Component
        if (rec.HasRigidBody && !rec.RigidBody.IsDynamic) {
            Vec3 pos = worldTf.Position;
            Vec3 ext = {
                std::abs(rec.RigidBody.BoxExtents.x * worldTf.Scale.x),
                std::abs(rec.RigidBody.BoxExtents.y * worldTf.Scale.y),
                std::abs(rec.RigidBody.BoxExtents.z * worldTf.Scale.z)
            };
            colliders.push_back({ pos - ext, pos + ext });
            continue;
        }

        // 3. Automatic Solid Mesh Bounds for static world objects!
        // (Ensures all walls, pillars, altars, blocks, cubes, etc. in any loaded scene or legacy scene ALWAYS have solid collision!)
        if (rec.HasMesh && rec.Mesh.Shape != MeshShape::None) {
            std::string lowerTag = rec.Tag.Tag;
            for (char& c : lowerTag) c = static_cast<char>(std::tolower(c));
            if (IsNonBlockingAutoTag(rec.Tag.Tag, lowerTag)) {
                continue;
            }

            ColliderComponent autoCol;
            autoCol.Type = ColliderType::Box;
            autoCol.BoxSize = (rec.Mesh.Shape == MeshShape::Cylinder) ? Vec3{0.8f, 2.0f, 0.8f} : Vec3{1.0f, 1.0f, 1.0f};
            autoCol.CenterOffset = {0.0f, 0.0f, 0.0f};

            // Custom models: query actual loaded 3D mesh AABB first, fallback to known presets if missing on disk
            if (rec.Mesh.Shape == MeshShape::CustomModel && !rec.Mesh.ModelPath.empty()) {
                std::shared_ptr<Model> mdl = ModelManager::GetOrLoadModel(rec.Mesh.ModelPath);

                if (mdl && mdl->IsLoaded()) {
                    const AABB& b = mdl->GetBounds();
                    Vec3 localSize = b.max - b.min;
                    Vec3 localCenter = (b.max + b.min) * 0.5f;

                    std::string pathLower = rec.Mesh.ModelPath;
                    for (char& c : pathLower) c = static_cast<char>(std::tolower(c));
                    bool isTree = (pathLower.find("tree") != std::string::npos ||
                                   pathLower.find("pine") != std::string::npos ||
                                   pathLower.find("fir") != std::string::npos ||
                                   pathLower.find("oak") != std::string::npos ||
                                   pathLower.find("birch") != std::string::npos ||
                                   lowerTag.find("tree") != std::string::npos);

                    if (isTree) {
                        float trunkRadius = std::clamp(localSize.x * 0.16f, 0.22f, 0.55f);
                        autoCol.BoxSize = { trunkRadius * 2.0f, localSize.y, trunkRadius * 2.0f };
                        autoCol.CenterOffset = localCenter;
                    } else {
                        autoCol.BoxSize = localSize;
                        autoCol.CenterOffset = localCenter;
                    }
                } else if (rec.Mesh.ModelPath.find("greek_pillar") != std::string::npos) {
                    autoCol.BoxSize = { 1.3f, 5.6f, 1.3f };
                    autoCol.CenterOffset = { 0.0f, 2.8f, 0.0f };
                } else if (rec.Mesh.ModelPath.find("ruined_wall") != std::string::npos) {
                    autoCol.BoxSize = { 6.4f, 3.6f, 1.6f };
                    autoCol.CenterOffset = { 0.0f, 1.8f, 0.0f };
                } else if (rec.Mesh.ModelPath.find("temple_altar") != std::string::npos) {
                    autoCol.BoxSize = { 2.2f, 1.6f, 2.2f };
                    autoCol.CenterOffset = { 0.0f, 0.8f, 0.0f };
                } else if (rec.Mesh.ModelPath.find("statue_pedestal") != std::string::npos) {
                    autoCol.BoxSize = { 1.8f, 1.0f, 1.8f };
                    autoCol.CenterOffset = { 0.0f, 0.5f, 0.0f };
                }
            }

            colliders.push_back(autoCol.GetWorldAABB(worldTf));
        }

        // 4. RealityForge Scanned Environment 3D Collision Sidecar (.hcol)
        if (rec.HasGaussianSplat && rec.GaussianSplat.Enabled && rec.GaussianSplat.GenerateFloorCollider &&
            !rec.GaussianSplat.SplatPath.empty() && rec.GaussianSplat.SplatPath != "demo") {
            const std::string hcolPath = rec.GaussianSplat.SplatPath + ".hcol";

            std::vector<AABB> localBoxes;
            {
                std::lock_guard<std::mutex> lock(g_HcolCacheMutex);
                auto it = g_HcolCache.find(hcolPath);
                if (it == g_HcolCache.end()) {
                    std::vector<AABB> loaded;
                    std::error_code ec;
                    if (std::filesystem::exists(hcolPath, ec)) {
                        RealityForge::SurfelFusion::LoadCollisionMeta(hcolPath, loaded);
                    }
                    it = g_HcolCache.emplace(hcolPath, std::move(loaded)).first;
                }
                localBoxes = it->second;
            }

            if (!localBoxes.empty()) {
                const Mat4 worldMat = GetWorldTransform(rec.ID);
                const float yOff = rec.GaussianSplat.FloorHeightOffset;
                for (const AABB& lb : localBoxes) {
                    Vec3 corners[8] = {
                        {lb.min.x, lb.min.y + yOff, lb.min.z}, {lb.max.x, lb.min.y + yOff, lb.min.z},
                        {lb.min.x, lb.max.y + yOff, lb.min.z}, {lb.max.x, lb.max.y + yOff, lb.min.z},
                        {lb.min.x, lb.min.y + yOff, lb.max.z}, {lb.max.x, lb.min.y + yOff, lb.max.z},
                        {lb.min.x, lb.max.y + yOff, lb.max.z}, {lb.max.x, lb.max.y + yOff, lb.max.z}
                    };
                    AABB wb{{1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}};
                    for (const Vec3& c : corners) {
                        Vec3 wc = worldMat.TransformPoint(c);
                        wb.min.x = std::min(wb.min.x, wc.x); wb.min.y = std::min(wb.min.y, wc.y); wb.min.z = std::min(wb.min.z, wc.z);
                        wb.max.x = std::max(wb.max.x, wc.x); wb.max.y = std::max(wb.max.y, wc.y); wb.max.z = std::max(wb.max.z, wc.z);
                    }
                    colliders.push_back(wb);
                }
            }
        }
    }
    return colliders;
}

void Scene::InvalidateSplatColliderCache(const std::string& splatPath) {
    std::lock_guard<std::mutex> lock(g_HcolCacheMutex);
    if (splatPath.empty()) {
        g_HcolCache.clear();
    } else {
        g_HcolCache.erase(splatPath + ".hcol");
        g_HcolCache.erase(splatPath);
    }
}

bool Scene::GetGroundMaterialAt(float x, float feetY, float z, PBRMaterialType& outMat) const noexcept {
    float bestDiff = 0.75f;
    bool found = false;

    for (const auto& rec : m_Entities) {
        if (!rec.Tag.Active || !rec.HasMesh || rec.Mesh.Shape == MeshShape::None) continue;
        if (IsPlayerEntity(rec)) continue;

        AABB box;
        if (rec.HasCollider && rec.Collider.Enabled) {
            box = rec.Collider.GetWorldAABB(rec.Transform);
        } else {
            Vec3 half = {
                std::abs(rec.Transform.Scale.x * 0.5f),
                std::abs(rec.Transform.Scale.y * 0.5f),
                std::abs(rec.Transform.Scale.z * 0.5f)
            };
            box = { rec.Transform.Position - half, rec.Transform.Position + half };
        }

        if (x >= box.min.x - 0.35f && x <= box.max.x + 0.35f &&
            z >= box.min.z - 0.35f && z <= box.max.z + 0.35f) {
            float diff = std::abs(box.max.y - feetY);
            if (diff < bestDiff) {
                bestDiff = diff;
                outMat = rec.Mesh.MaterialType;
                found = true;
            }
        }
    }
    return found;
}

// =============================================================================
// Scene Method Implementations
// =============================================================================
// Entity IDs are monotonically increasing and entities are appended in order, so the vector
// stays sorted by ID: O(log n) binary search with a linear fallback for safety.
template <typename Vec>
static auto* FindRecordImpl(Vec& entities, uint32_t id) {
    using Ptr = decltype(&entities[0]);
    auto it = std::lower_bound(entities.begin(), entities.end(), id,
        [](const EntityRecord& r, uint32_t v) { return r.ID < v; });
    if (it != entities.end() && it->ID == id) return static_cast<Ptr>(&*it);
    for (auto& rec : entities) {
        if (rec.ID == id) return static_cast<Ptr>(&rec);
    }
    return static_cast<Ptr>(nullptr);
}

EntityRecord* Scene::FindRecord(uint32_t id) {
    if (id == 0) return nullptr;
    return FindRecordImpl(m_Entities, id);
}

const EntityRecord* Scene::FindRecord(uint32_t id) const {
    if (id == 0) return nullptr;
    return FindRecordImpl(m_Entities, id);
}

Entity::Entity(uint32_t id, Scene* scene)
    : m_ID(id), m_Scene(scene), m_Generation(scene ? scene->m_Generation : 0) {}

bool Entity::IsValid() const noexcept {
    return m_ID != 0 && m_Scene != nullptr
        && m_Generation == m_Scene->m_Generation
        && m_Scene->FindRecord(m_ID) != nullptr;
}
Entity Scene::CreateEntity(const std::string& name) {
    EntityRecord rec;
    rec.ID = m_NextEntityID++;
    rec.Tag.Tag = name;
    rec.Tag.Active = true;
    m_Entities.push_back(rec);
    return Entity(rec.ID, this);
}

Entity Scene::CloneEntity(uint32_t sourceID) {
    const EntityRecord* src = FindRecord(sourceID);
    if (!src) return Entity();
    EntityRecord copy = *src;
    copy.ID = m_NextEntityID++;
    m_Entities.push_back(std::move(copy));
    return Entity(m_Entities.back().ID, this);
}

bool Scene::ConsumeUIButtonClicked(const std::string& label) {
    auto it = std::find(m_ClickedUIButtons.begin(), m_ClickedUIButtons.end(), label);
    if (it == m_ClickedUIButtons.end()) return false;
    m_ClickedUIButtons.erase(it);
    return true;
}

void Scene::DestroyEntity(Entity entity) {
    if (!entity.IsValid()) return;
    uint32_t id = entity.GetID();
    for (auto& r : m_Entities) {
        if (r.ParentID == id) {
            r.Transform.SetFromMatrix(GetWorldTransform(r.ID));
            r.ParentID = 0;
        }
    }
    m_Entities.erase(
        std::remove_if(m_Entities.begin(), m_Entities.end(), [id](const EntityRecord& r) {
            return r.ID == id;
        }),
        m_Entities.end()
    );
}

Mat4 Scene::GetWorldTransform(uint32_t entityID) const noexcept {
    const EntityRecord* rec = FindRecord(entityID);
    if (!rec) return Mat4::Identity();
    Mat4 world = rec->Transform.GetTransform();
    uint32_t parentID = rec->ParentID;
    int depth = 0;
    while (parentID != 0 && depth < 16) {
        const EntityRecord* p = FindRecord(parentID);
        if (!p || p->ID == entityID) break;
        world = p->Transform.GetTransform() * world;
        parentID = p->ParentID;
        ++depth;
    }
    return world;
}

Vec3 Scene::GetWorldPosition(uint32_t entityID) const noexcept {
    const EntityRecord* rec = FindRecord(entityID);
    if (!rec) return {0.0f, 0.0f, 0.0f};
    if (rec->ParentID == 0) return rec->Transform.Position;
    Mat4 w = GetWorldTransform(entityID);
    return { w.m[12], w.m[13], w.m[14] };
}

Entity Scene::GetEntity(uint32_t id) {
    EntityRecord* rec = FindRecord(id);
    if (rec) return Entity(rec->ID, this);
    return Entity();
}

void Scene::SavePlaySnapshot() {
    m_PlaySnapshotData.Entities = m_Entities;
    m_PlaySnapshotData.NextEntityID = m_NextEntityID;
    m_PlaySnapshotData.Settings = m_Settings;
    m_PlaySnapshotData.CustomFlags = m_CustomFlags;
    m_PlaySnapshotData.GlobalVariables = m_GlobalVariables;
    m_PlaySnapshotData.Objective = m_Objective;
    m_PlaySnapshotData.HUDCanvas = m_HUDCanvas;
    m_PlaySnapshotData.HUDCanvasEnabled = m_HUDCanvasEnabled;
    m_HasPlaySnapshot = true;
}

void Scene::RestorePlaySnapshot() {
    if (!m_HasPlaySnapshot) return;
    PlaySnapshot snap = std::move(m_PlaySnapshotData);
    m_PlaySnapshotData = PlaySnapshot{};
    m_HasPlaySnapshot = false;
    m_Entities = std::move(snap.Entities);
    m_NextEntityID = snap.NextEntityID;
    m_Settings = snap.Settings;
    m_CustomFlags = snap.CustomFlags;
    m_GlobalVariables = snap.GlobalVariables;
    m_HUDCanvas = snap.HUDCanvas;
    m_HUDCanvasEnabled = snap.HUDCanvasEnabled;
    m_AtmosphereDirty = true;
    m_CursorVisibleRequest = false;
    m_HUDTheme.clear();
    m_ShowCrosshair = false;
    m_ShowInteractPrompt = true;
    m_CaptureTabInPlay = false;
    m_CaptureEscInPlay = false;
    m_StopPlayRequested = false;
    m_UISliderValues.clear();
    m_UISliderChanged.clear();
    m_UIHoveredIDs.clear();
    m_ActiveSliderDragID.clear();
    ++m_Generation;
    m_PendingEvents.clear();
    m_ActiveNotification.clear();
    m_Objective = snap.Objective;
    m_NotificationTimer = 0.0f;
    m_UICommands.clear();
    m_ClickedUIButtons.clear();
    m_PendingSceneLoadPath.clear();
    m_PhysicsDriven = false;
}

void Scene::PushUndoState() {
    UndoSnapshot snap;
    snap.Entities = m_Entities;
    snap.NextEntityID = m_NextEntityID;
    snap.Settings = m_Settings;
    snap.TerrainSnap = m_TerrainSnapshot;
    snap.HUDCanvas = m_HUDCanvas;
    snap.HUDCanvasEnabled = m_HUDCanvasEnabled;
    if (m_TerrainView && m_TerrainView->IsInitialized()) {
        snap.TerrainSnap.Heights = m_TerrainView->GetHeightSamples();
        snap.TerrainSnap.Resolution = m_TerrainView->GetResolution();
        snap.TerrainSnap.WorldSize = m_TerrainView->GetWorldWidth();
        snap.TerrainSnap.HeightScale = m_TerrainView->GetHeightScale();
        snap.TerrainSnap.UseDevGrid = m_TerrainView->GetUseDevGrid();
        snap.TerrainSnap.PaintedWeights = m_TerrainView->GetPaintedLayerWeights();
        snap.TerrainSnap.PaintCoverage = m_TerrainView->GetPaintCoverage();
    }
    if (m_FoliageView) {
        snap.HasFoliage = true;
        snap.FoliageInstances = m_FoliageView->GetInstances();
    }
    if (m_UndoStack.size() >= MAX_UNDO_STEPS) {
        m_UndoStack.erase(m_UndoStack.begin());
    }
    m_UndoStack.push_back(std::move(snap));
    m_RedoStack.clear();
}

bool Scene::Undo() {
    if (m_UndoStack.empty()) return false;
    UndoSnapshot cur;
    cur.Entities = std::move(m_Entities);
    cur.NextEntityID = m_NextEntityID;
    cur.Settings = m_Settings;
    cur.TerrainSnap = m_TerrainSnapshot;
    cur.HUDCanvas = m_HUDCanvas;
    cur.HUDCanvasEnabled = m_HUDCanvasEnabled;
    if (m_TerrainView && m_TerrainView->IsInitialized()) {
        cur.TerrainSnap.Heights = m_TerrainView->GetHeightSamples();
        cur.TerrainSnap.Resolution = m_TerrainView->GetResolution();
        cur.TerrainSnap.WorldSize = m_TerrainView->GetWorldWidth();
        cur.TerrainSnap.HeightScale = m_TerrainView->GetHeightScale();
        cur.TerrainSnap.UseDevGrid = m_TerrainView->GetUseDevGrid();
        cur.TerrainSnap.PaintedWeights = m_TerrainView->GetPaintedLayerWeights();
        cur.TerrainSnap.PaintCoverage = m_TerrainView->GetPaintCoverage();
    }
    if (m_FoliageView) {
        cur.HasFoliage = true;
        cur.FoliageInstances = m_FoliageView->GetInstances();
    }
    m_RedoStack.push_back(std::move(cur));

    UndoSnapshot prev = std::move(m_UndoStack.back());
    m_UndoStack.pop_back();
    m_Entities = std::move(prev.Entities);
    m_NextEntityID = prev.NextEntityID;
    m_Settings = prev.Settings;
    m_TerrainSnapshot = prev.TerrainSnap;
    m_HUDCanvas = std::move(prev.HUDCanvas);
    m_HUDCanvasEnabled = prev.HUDCanvasEnabled;
    if (m_TerrainView && m_TerrainView->IsInitialized() && !m_TerrainSnapshot.Heights.empty()) {
        m_TerrainView->SetHeightSamples(m_TerrainSnapshot.Heights, m_TerrainSnapshot.Resolution,
                                        m_TerrainSnapshot.WorldSize, m_TerrainSnapshot.HeightScale);
        m_TerrainView->SetUseDevGrid(m_TerrainSnapshot.UseDevGrid);
        m_TerrainView->SetPaintedWeights(m_TerrainSnapshot.PaintedWeights, m_TerrainSnapshot.PaintCoverage);
    }
    if (m_FoliageView && prev.HasFoliage) {
        m_FoliageView->SetInstances(std::move(prev.FoliageInstances));
    }
    m_AtmosphereDirty = true;
    ++m_Generation;
    return true;
}

bool Scene::Redo() {
    if (m_RedoStack.empty()) return false;
    UndoSnapshot cur;
    cur.Entities = std::move(m_Entities);
    cur.NextEntityID = m_NextEntityID;
    cur.Settings = m_Settings;
    cur.TerrainSnap = m_TerrainSnapshot;
    cur.HUDCanvas = m_HUDCanvas;
    cur.HUDCanvasEnabled = m_HUDCanvasEnabled;
    if (m_TerrainView && m_TerrainView->IsInitialized()) {
        cur.TerrainSnap.Heights = m_TerrainView->GetHeightSamples();
        cur.TerrainSnap.Resolution = m_TerrainView->GetResolution();
        cur.TerrainSnap.WorldSize = m_TerrainView->GetWorldWidth();
        cur.TerrainSnap.HeightScale = m_TerrainView->GetHeightScale();
        cur.TerrainSnap.UseDevGrid = m_TerrainView->GetUseDevGrid();
        cur.TerrainSnap.PaintedWeights = m_TerrainView->GetPaintedLayerWeights();
        cur.TerrainSnap.PaintCoverage = m_TerrainView->GetPaintCoverage();
    }
    if (m_FoliageView) {
        cur.HasFoliage = true;
        cur.FoliageInstances = m_FoliageView->GetInstances();
    }
    m_UndoStack.push_back(std::move(cur));

    UndoSnapshot next = std::move(m_RedoStack.back());
    m_RedoStack.pop_back();
    m_Entities = std::move(next.Entities);
    m_NextEntityID = next.NextEntityID;
    m_Settings = next.Settings;
    m_TerrainSnapshot = next.TerrainSnap;
    m_HUDCanvas = std::move(next.HUDCanvas);
    m_HUDCanvasEnabled = next.HUDCanvasEnabled;
    if (m_TerrainView && m_TerrainView->IsInitialized() && !m_TerrainSnapshot.Heights.empty()) {
        m_TerrainView->SetHeightSamples(m_TerrainSnapshot.Heights, m_TerrainSnapshot.Resolution,
                                        m_TerrainSnapshot.WorldSize, m_TerrainSnapshot.HeightScale);
        m_TerrainView->SetUseDevGrid(m_TerrainSnapshot.UseDevGrid);
        m_TerrainView->SetPaintedWeights(m_TerrainSnapshot.PaintedWeights, m_TerrainSnapshot.PaintCoverage);
    }
    if (m_FoliageView && next.HasFoliage) {
        m_FoliageView->SetInstances(std::move(next.FoliageInstances));
    }
    m_AtmosphereDirty = true;
    ++m_Generation;
    return true;
}

void Scene::Clear() {
    m_Entities.clear();
    m_NextEntityID = 1;
    ++m_Generation; // invalidate every handle created before this Clear()
    m_State = SceneState::Edit;
    m_PendingEvents.clear();
    m_ActiveNotification.clear();
    m_Objective.clear();
    m_NotificationTimer = 0.0f;
    m_CustomFlags.clear();
    m_Settings = SceneSettings{};
    m_Settings.WeaponsEnabled = true;
    m_CursorVisibleRequest = false;
    m_HUDTheme.clear();
    m_ShowCrosshair = false;
    m_ShowInteractPrompt = true;
    m_CaptureTabInPlay = false;
    m_CaptureEscInPlay = false;
    m_StopPlayRequested = false;
    m_UISliderValues.clear();
    m_UISliderChanged.clear();
    m_UIHoveredIDs.clear();
    m_ActiveSliderDragID.clear();
    m_UICommands.clear();
    m_ClickedUIButtons.clear();
    m_HUDCanvas.Clear();
    m_HUDCanvas.Name = "ViewportCanvas";
    m_HUDCanvas.FilePath.clear();
    m_HUDCanvasEnabled = true;
    m_PendingSceneLoadPath.clear();
    m_TerrainSnapshot = TerrainSnapshot{};
    m_PhysicsDriven = false;

    // Stale editor/play state from the previous scene must never leak into the next one.
    ClearUndoHistory();
    m_GlobalVariables.clear();
    m_GlobalRotation = 0.0f;
    m_FlameFlickerTimer = 0.0f;
    m_RelicOrbitPos = {0.0f, 1.4f, 0.0f};
    m_RelicOrbitAngle = 0.0f;
    m_ViewportMouseNorm = {0.5f, 0.5f};
    m_PlaySnapshotData = PlaySnapshot{};
    m_HasPlaySnapshot = false;
}

void Scene::OnUpdate(float deltaTime, const Camera3D& camera) {
    m_UICommands.clear();
    m_GlobalRotation += deltaTime * 40.0f;
    m_FlameFlickerTimer += deltaTime * 8.0f;

    // Handle Relic Levitation / Companion Orbit (ActionRPG mode or explicit carried relic)
    if (m_Settings.Mode == GameplayMode::ActionRPG || IsRelicCarried()) {
        if (IsRelicCarried()) {
            m_RelicOrbitAngle += deltaTime * 1.8f;
            float orbitDist = 1.35f;
            float bob = std::sin(m_RelicOrbitAngle * 2.5f) * 0.12f;
            Vec3 playerBase = camera.GetPlayerPosition();
            Vec3 targetPos = {
                playerBase.x + std::cos(m_RelicOrbitAngle) * orbitDist,
                playerBase.y + 1.70f + bob,
                playerBase.z + std::sin(m_RelicOrbitAngle) * orbitDist
            };
            m_RelicOrbitPos = m_RelicOrbitPos + (targetPos - m_RelicOrbitPos) * std::clamp(deltaTime * 10.0f, 0.0f, 1.0f);
        } else {
            float altarBob = std::sin(ToRadians(m_GlobalRotation * 2.0f)) * 0.12f;
            Vec3 altarPos = {0.0f, 1.4f + altarBob, 0.0f};
            m_RelicOrbitPos = m_RelicOrbitPos + (altarPos - m_RelicOrbitPos) * std::clamp(deltaTime * 8.0f, 0.0f, 1.0f);
        }
    }

    // Update in-game runtime UI canvases
    if (m_HUDCanvasEnabled) {
        m_HUDCanvas.Update(deltaTime);
    }
    for (auto& entity : m_Entities) {
        if (entity.Tag.Active && entity.HasUICanvas && entity.UICanvasComp.Enabled) {
            entity.UICanvasComp.Canvas.Update(deltaTime);
        }
        if (entity.Tag.Active && entity.HasLipSync && entity.LipSync.Enabled) {
            entity.LipSync.UpdateProceduralBlink(deltaTime);
        }
        if (entity.Tag.Active && entity.HasRibbonTrail && entity.RibbonTrail.Enabled) {
            entity.RibbonTrail.Update(deltaTime);
        }
    }

    // Update Debris Lifecycles
    DestructibleSystem::UpdateDebris(*this, deltaTime);

    // Update AI Controllers (Tactical Shooter AI, Squad Combat, Strafing, Burst Fire & Reloading)
    if (m_State == SceneState::Play) {
        Vec3 playerPos = camera.GetPlayerPosition();
        for (size_t idx = 0; idx < m_Entities.size(); ++idx) {
            auto& entity = m_Entities[idx];
            if (!entity.Tag.Active || !entity.HasAIController || !entity.AIController.Enabled) continue;
            auto& ai = entity.AIController;

            if (!ai.SpawnOriginInitialized) {
                ai.SpawnOrigin = entity.Transform.Position;
                ai.SpawnOriginInitialized = true;
            }

            // Decay transient combat timers
            ai.RecoilTimer = std::max(0.0f, ai.RecoilTimer - deltaTime * 5.2f);
            ai.HitFlinchTimer = std::max(0.0f, ai.HitFlinchTimer - deltaTime);

            // Check if character is rigged and whether its mesh faces +Z or -Z in local model space
            bool facesPosZ = true;
            if (entity.HasSkeletalMesh && !entity.SkeletalMesh.ModelPath.empty()) {
                if (auto skelMdl = ModelManager::GetOrLoadModel(entity.SkeletalMesh.ModelPath)) {
                    facesPosZ = skelMdl->FacesPositiveZ();
                }
            }
            const float yawModelOffset = facesPosZ ? 0.0f : 180.0f;

            auto setdesiredClip = [&](const std::string& clipSubstr, float speed, bool loop) {
                if (!entity.HasSkeletalMesh) return;
                if (entity.SkeletalMesh.ActiveClipName.find(clipSubstr) == std::string::npos) {
                    entity.SkeletalMesh.ActiveClipName = clipSubstr;
                    entity.SkeletalMesh.ActiveClipIndex = -1;
                    entity.SkeletalMesh.CurrentTime = 0.0f;
                    entity.SkeletalMesh.IsPlaying = true;
                }
                entity.SkeletalMesh.PlaybackSpeed = speed;
                entity.SkeletalMesh.Loop = loop;
            };

            // Handle Eliminated / Knockdown & Tactical Respawn
            if (entity.Health <= 0.0f) {
                setdesiredClip("falling to roll", 1.0f, false);
                ai.RespawnTimer += deltaTime;
                if (ai.RespawnTimer >= 4.2f) {
                    entity.Health = entity.MaxHealth > 0.0f ? entity.MaxHealth : 100.0f;
                    entity.Transform.Position = ai.SpawnOrigin;
                    ai.RespawnTimer = 0.0f;
                    ai.ReloadTimer = 0.0f;
                    ai.MagazineAmmo = ai.MaxMagazineAmmo;
                    ai.State = AIState::Patrol;
                    setdesiredClip("Idle_Loop", 1.0f, true);
                }
                continue;
            }

            Vec3 entityPos = entity.Transform.Position;

            // Find best target (Opposing Squad AI or Local Player)
            Vec3 targetPos = playerPos;
            int targetEntityIdx = -1;
            float bestTargetDist = (ai.SquadTeam == 0) ? 1e9f : (playerPos - entityPos).Length();

            for (size_t j = 0; j < m_Entities.size(); ++j) {
                if (j == idx) continue;
                const auto& other = m_Entities[j];
                if (!other.Tag.Active || !other.HasAIController || !other.AIController.Enabled) continue;
                if (other.Health <= 0.0f) continue;
                if (other.AIController.SquadTeam == ai.SquadTeam) continue;
                float d = (other.Transform.Position - entityPos).Length();
                if (d < bestTargetDist) {
                    bestTargetDist = d;
                    targetPos = other.Transform.Position;
                    targetEntityIdx = static_cast<int>(j);
                }
            }

            float actualYawRad = ToRadians(entity.Transform.Rotation.y - yawModelOffset);
            Vec3 forwardDir = { std::sin(actualYawRad), 0.0f, std::cos(actualYawRad) };
            if (forwardDir.LengthSquared() < 0.001f) forwardDir = {0.0f, 0.0f, 1.0f};

            // 1. Update Perception
            ai.Perception.Update(deltaTime, entityPos + Vec3(0.0f, 1.6f, 0.0f), forwardDir, targetPos, 0.8f, 1.0f, nullptr);

            // 2. Tactical Reloading State
            if (ai.ReloadTimer > 0.0f) {
                ai.ReloadTimer = std::max(0.0f, ai.ReloadTimer - deltaTime);
                setdesiredClip("Reloading", 1.25f, false);
                if (ai.ReloadTimer <= 0.0f) {
                    ai.MagazineAmmo = ai.MaxMagazineAmmo;
                    setdesiredClip("Idle_Loop", 1.0f, true);
                }
                continue;
            }

            // 3. Behavior State Transitions
            if (bestTargetDist <= 32.0f || ai.Perception.IsDetected() || ai.HitFlinchTimer > 0.0f) {
                ai.State = (bestTargetDist <= std::max(ai.AttackRange, 14.0f)) ? AIState::Attack : AIState::Chase;
            } else if (ai.Perception.IsSuspicious()) {
                ai.State = AIState::Alert;
            } else {
                ai.State = AIState::Patrol;
            }

            // Smoothly aim Yaw & Pitch toward target
            Vec3 toTarget = targetPos - entityPos;
            float horizDist = std::sqrt(toTarget.x * toTarget.x + toTarget.z * toTarget.z);
            ai.AimPitchDeg = std::clamp(ToDegrees(std::atan2(toTarget.y, std::max(0.5f, horizDist))), -32.0f, 32.0f);

            // 4. Tactical State Execution
            if (ai.State == AIState::Chase) {
                Vec3 flatToTarget = {toTarget.x, 0.0f, toTarget.z};
                float dist = flatToTarget.Length();
                if (dist > 0.5f) {
                    Vec3 moveDir = flatToTarget / dist;
                    entity.Transform.Position = entity.Transform.Position + moveDir * (ai.ChaseSpeed * deltaTime);
                    entity.Transform.Rotation.y = ToDegrees(std::atan2(moveDir.x, moveDir.z)) + yawModelOffset;
                    setdesiredClip("Jog_Fwd_Loop", 1.15f, true);
                }
            } else if (ai.State == AIState::Attack) {
                Vec3 flatToTarget = {toTarget.x, 0.0f, toTarget.z};
                float dist = flatToTarget.Length();
                Vec3 aimDir = (dist > 0.05f) ? (flatToTarget / dist) : forwardDir;
                Vec3 rightDir = {aimDir.z, 0.0f, -aimDir.x};

                // Face target while strafing
                entity.Transform.Rotation.y = ToDegrees(std::atan2(aimDir.x, aimDir.z)) + yawModelOffset;

                // Tactical Strafe & Cover Maneuver Cycling
                ai.StrafeTimer -= deltaTime;
                if (ai.StrafeTimer <= 0.0f) {
                    ai.StrafeTimer = 1.6f + static_cast<float>((idx * 37 + std::rand()) % 18) * 0.1f;
                    int tactic = (std::rand() + static_cast<int>(idx)) % 4;
                    if (tactic == 0)      { ai.StrafeDir = -1.0f; ai.IsCrouching = false; } // Left Strafe
                    else if (tactic == 1) { ai.StrafeDir =  1.0f; ai.IsCrouching = false; } // Right Strafe
                    else if (tactic == 2) { ai.StrafeDir =  0.0f; ai.IsCrouching = true;  } // Crouch / Cover Aim
                    else                  { ai.StrafeDir =  0.0f; ai.IsCrouching = false; } // Steady Over-the-Shoulder Aim
                }

                if (std::abs(ai.StrafeDir) > 0.1f) {
                    float strafeSpd = 1.85f;
                    Vec3 nextPos = entity.Transform.Position + rightDir * (ai.StrafeDir * strafeSpd * deltaTime);
                    if ((nextPos - ai.SpawnOrigin).Length() < 7.5f) {
                        entity.Transform.Position = nextPos;
                    } else {
                        ai.StrafeDir = -ai.StrafeDir;
                    }
                    setdesiredClip(ai.StrafeDir < 0.0f ? "left strafe walking" : "right strafe walking", 1.05f, true);
                } else if (ai.IsCrouching) {
                    setdesiredClip("Idle_Loop", 0.9f, true);
                } else {
                    setdesiredClip("Idle_Loop", 1.0f, true);
                }

                // Ballistic Burst Firing
                ai.AttackTimer -= deltaTime;
                if (ai.AttackTimer <= 0.0f) {
                    ai.AttackTimer = std::max(0.18f, ai.AttackCooldown);
                    ai.RecoilTimer = 1.0f;
                    ai.MagazineAmmo--;
                    ai.BlackboardStore.Set("LastAttackTime", deltaTime);

                    // Apply chip damage to opposing AI squad member during squad firefights
                    if (targetEntityIdx >= 0 && static_cast<size_t>(targetEntityIdx) < m_Entities.size()) {
                        auto& victim = m_Entities[static_cast<size_t>(targetEntityIdx)];
                        if (victim.Health > 0.0f) {
                            victim.Health = std::max(0.0f, victim.Health - 4.5f);
                            victim.AIController.HitFlinchTimer = 0.22f;
                        }
                    }

                    // Trigger Tactical Reload when magazine empties
                    if (ai.MagazineAmmo <= 0) {
                        ai.ReloadTimer = 2.15f;
                        setdesiredClip("Reloading", 1.25f, false);
                    }
                }
            } else if (ai.State == AIState::Patrol && !ai.PatrolWaypoints.empty()) {
                Vec3 targetWP = ai.PatrolWaypoints[ai.CurrentWaypointIndex];
                Vec3 toWP = targetWP - entityPos;
                toWP.y = 0.0f;
                float dist = toWP.Length();
                if (dist > 0.5f) {
                    Vec3 moveDir = toWP / dist;
                    entity.Transform.Position = entity.Transform.Position + moveDir * (ai.PatrolSpeed * deltaTime);
                    entity.Transform.Rotation.y = ToDegrees(std::atan2(moveDir.x, moveDir.z)) + yawModelOffset;
                    setdesiredClip("Walk_Loop", 1.0f, true);
                } else {
                    ai.CurrentWaypointIndex = (ai.CurrentWaypointIndex + 1) % ai.PatrolWaypoints.size();
                }
            } else {
                setdesiredClip("Idle_Loop", 1.0f, true);
            }
        }
    }

    // Update entity dynamic transforms
    for (auto& entity : m_Entities) {
        if (!entity.Tag.Active) continue;

        if (m_State == SceneState::Play && entity.HasMoveTarget) {
            Vec3 delta = entity.MoveTarget - entity.Transform.Position;
            float distSq = delta.LengthSquared();
            if (distSq <= 0.0225f) { // within 0.15m arrival tolerance
                entity.Transform.Position = entity.MoveTarget;
                entity.HasMoveTarget = false;
            } else {
                float dist = std::sqrt(distSq);
                float step = std::min(dist, std::max(0.01f, entity.MoveSpeed) * deltaTime);
                Vec3 dir = delta / dist;
                entity.Transform.Position = entity.Transform.Position + dir * step;
                if (std::abs(dir.x) > 1e-4f || std::abs(dir.z) > 1e-4f) {
                    entity.Transform.Rotation.y = ToDegrees(std::atan2(dir.x, dir.z));
                }
            }
        }

        if (entity.HasRigidBody && (!entity.RigidBody.IsDynamic || !m_PhysicsDriven) &&
            entity.RigidBody.LinearVelocity.LengthSquared() > 1e-6f) {
            entity.Transform.Position = entity.Transform.Position + entity.RigidBody.LinearVelocity * deltaTime;
        }

        // An attached Lua script takes over from the built-in C++ behaviour below.
        if (entity.HasInteractive && !entity.HasScript) {
            if (entity.Interactive.Type == InteractiveType::CyberRelic && (m_Settings.Mode == GameplayMode::ActionRPG || IsRelicCarried())) {
                entity.Transform.Position = m_RelicOrbitPos;
                entity.Transform.Rotation.y = m_GlobalRotation * (IsRelicCarried() ? 1.8f : 1.0f);
                entity.Transform.Rotation.x = m_GlobalRotation * 0.5f;
                float scale = IsRelicCarried() ? 0.75f : 1.25f;
                entity.Transform.Scale = {scale, scale, scale};
            } else if (entity.Interactive.Type == InteractiveType::Brazier) {
                entity.Transform.Rotation.y = m_GlobalRotation * 3.0f;
            }
        }
    }

    // Advance Skeletal Mesh animations and update Bone Sockets
    UpdateAnimations(deltaTime);

    // Process Trigger Volumes
    m_NotificationTimer = std::max(0.0f, m_NotificationTimer - deltaTime);

    Vec3 playerPos = camera.GetPlayerPosition();
    for (auto& entity : m_Entities) {
        if (!entity.Tag.Active) continue;

        if (entity.HasTriggerVolume) {
            auto& trig = entity.TriggerVolume;
            if (trig.CooldownTimer > 0.0f) {
                trig.CooldownTimer = std::max(0.0f, trig.CooldownTimer - deltaTime);
            }

            if (!trig.HasTriggered || !trig.TriggerOnce) {
                if (trig.CooldownTimer <= 0.0f && trig.Contains(playerPos)) {
                    trig.HasTriggered = true;
                    trig.CooldownTimer = trig.Cooldown > 0.0f ? trig.Cooldown : 1.5f;

                    TriggerEvent evt;
                    evt.Action = trig.Action;
                    evt.Message = trig.EventMessage;
                    evt.TargetLevel = trig.TargetLevel;
                    evt.ScriptEvent = trig.ScriptEvent;
                    evt.EntityID = entity.ID;
                    evt.Position = trig.Center;
                    m_PendingEvents.push_back(evt);

                    if (!trig.EventMessage.empty()) {
                        m_ActiveNotification = trig.EventMessage;
                        m_NotificationTimer = 4.5f;
                    }

                    if (trig.Action == TriggerAction::LoadLevel && !trig.TargetLevel.empty()) {
                        RequestLoadScene(trig.TargetLevel);
                    }

                    std::cout << "[HELA TRIGGER] Fired: " << trig.EventMessage << std::endl;
                }
            }
        }
    }
}

void Scene::UpdateAnimations(float deltaTime) {
    auto toLowerStr = [](std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        return s;
    };

    for (auto& entity : m_Entities) {
        if (!entity.Tag.Active) continue;

        if (entity.HasSkeletalMesh && entity.SkeletalMesh.Enabled && !entity.SkeletalMesh.ModelPath.empty()) {
            auto model = ModelManager::GetOrLoadModel(entity.SkeletalMesh.ModelPath);
            if (!model || !model->IsLoaded()) continue;

            // Automatically attach the Quaternius & UE5 Mocap Shooter Animation Library to any rigged FBX character
            if (model->GetAnimationCount() <= 2) {
                std::string ext = toLowerStr(std::filesystem::path(entity.SkeletalMesh.ModelPath).extension().string());
                if (ext == ".fbx") {
                    auto appendClipSource = [&](const char* relPath) {
                        if (std::filesystem::exists(relPath)) {
                            model->AddFBXAnimationSource(relPath);
                        } else {
                            std::string parentRel = std::string("../") + relPath;
                            if (std::filesystem::exists(parentRel)) {
                                model->AddFBXAnimationSource(parentRel);
                            }
                        }
                    };
                    appendClipSource("assets/animations/quaternius/UAL1_Standard.fbx");
                    appendClipSource("assets/animations/mocap_ue5/Reloading.fbx");
                    appendClipSource("assets/animations/mocap_ue5/left strafe walking.fbx");
                    appendClipSource("assets/animations/mocap_ue5/right strafe walking.fbx");
                    appendClipSource("assets/animations/mocap_ue5/stand to cover.fbx");
                    appendClipSource("assets/animations/mocap_ue5/cover to stand.fbx");
                    appendClipSource("assets/animations/mocap_ue5/falling to roll.fbx");
                    appendClipSource("assets/animations/mocap_ue5/running.fbx");
                    appendClipSource("assets/animations/mocap_ue5/walking.fbx");
                    appendClipSource("assets/animations/mocap_ue5/idle.fbx");
                }
            }

            if (model->HasSkeletalAnimation()) {
                size_t clipCount = model->GetAnimationCount();
                if (clipCount > 0) {
                    if (entity.SkeletalMesh.ActiveClipIndex < 0 && !entity.SkeletalMesh.ActiveClipName.empty()) {
                        std::string needle = toLowerStr(entity.SkeletalMesh.ActiveClipName);
                        for (size_t i = 0; i < clipCount; ++i) {
                            if (toLowerStr(model->GetAnimationName(i)).find(needle) != std::string::npos) {
                                entity.SkeletalMesh.ActiveClipIndex = static_cast<int>(i);
                                break;
                            }
                        }
                    }
                    if (entity.SkeletalMesh.ActiveClipIndex < 0 || static_cast<size_t>(entity.SkeletalMesh.ActiveClipIndex) >= clipCount) {
                        // Prefer Idle_Loop as default clip if available
                        int fallbackIdx = 0;
                        for (size_t i = 0; i < clipCount; ++i) {
                            std::string cname = toLowerStr(model->GetAnimationName(i));
                            if (cname.find("idle_loop") != std::string::npos && cname.find("talking") == std::string::npos) {
                                fallbackIdx = static_cast<int>(i);
                                break;
                            }
                        }
                        entity.SkeletalMesh.ActiveClipIndex = fallbackIdx;
                    }
                    entity.SkeletalMesh.ActiveClipName = model->GetAnimationName(entity.SkeletalMesh.ActiveClipIndex);
                    double duration = model->GetAnimationDuration(entity.SkeletalMesh.ActiveClipIndex);

                    if (entity.SkeletalMesh.IsPlaying && duration > 0.0) {
                        entity.SkeletalMesh.CurrentTime += deltaTime * entity.SkeletalMesh.PlaybackSpeed;
                        if (entity.SkeletalMesh.Loop) {
                            entity.SkeletalMesh.CurrentTime = static_cast<float>(std::fmod(entity.SkeletalMesh.CurrentTime, duration));
                            if (entity.SkeletalMesh.CurrentTime < 0.0f) entity.SkeletalMesh.CurrentTime += static_cast<float>(duration);
                        } else if (entity.SkeletalMesh.CurrentTime >= duration) {
                            entity.SkeletalMesh.CurrentTime = static_cast<float>(duration);
                            entity.SkeletalMesh.IsPlaying = false;
                        }
                    }

                    // Check if a 3D Firearm is attached to the character's hands
                    EntityRecord* weaponRec = (entity.SkeletalMesh.AttachedChildID != 0 && entity.SkeletalMesh.AttachedChildID != entity.ID)
                                              ? FindRecord(entity.SkeletalMesh.AttachedChildID) : nullptr;
                    std::string wpnPathLower = (weaponRec && weaponRec->HasMesh) ? toLowerStr(weaponRec->Mesh.ModelPath) : "";
                    const bool isFirearm = !wpnPathLower.empty() && (
                        wpnPathLower.find("ar7") != std::string::npos ||
                        wpnPathLower.find("sg12") != std::string::npos ||
                        wpnPathLower.find("pistol") != std::string::npos ||
                        wpnPathLower.find("rifle") != std::string::npos ||
                        wpnPathLower.find("sniper") != std::string::npos ||
                        wpnPathLower.find("wpn_") != std::string::npos ||
                        wpnPathLower.find("smg") != std::string::npos ||
                        wpnPathLower.find("shotgun") != std::string::npos ||
                        wpnPathLower.find("railgun") != std::string::npos
                    );
                    const bool isPistol = isFirearm && (wpnPathLower.find("pistol") != std::string::npos);
                    const bool isReloading = (entity.HasAIController && entity.AIController.ReloadTimer > 0.0f) ||
                                             (toLowerStr(entity.SkeletalMesh.ActiveClipName).find("reload") != std::string::npos);

                    // Evaluate pose once per frame (with Two-Handed Firearm Aiming IK & Recoil Kick)
                    AnimPose pose;
                    const bool needsSample = isFirearm ||
                                             entity.SkeletalMesh.CachedPoseData.empty() ||
                                             entity.SkeletalMesh.CachedClipIndex != entity.SkeletalMesh.ActiveClipIndex ||
                                             std::abs(entity.SkeletalMesh.CachedTime - entity.SkeletalMesh.CurrentTime) > 1e-6f ||
                                             entity.SkeletalMesh.CachedLoop != entity.SkeletalMesh.Loop;

                    HumanoidBoneMap boneMap;
                    if (isFirearm) {
                        boneMap.Resolve(*model);
                    }

                    if (needsSample) {
                        if (model->SampleAnimationPose(entity.SkeletalMesh.ActiveClipIndex, entity.SkeletalMesh.CurrentTime, entity.SkeletalMesh.Loop, pose)) {
                            // Apply Two-Handed Tactical Firearm Grip & Upper-Body Aiming IK when holding a gun
                            if (isFirearm && !isReloading && entity.Health > 0.0f && boneMap.HasArmChainR() && boneMap.HasArmChainL()) {
                                float aimPitchRad = entity.HasAIController
                                    ? ToRadians(std::clamp(entity.AIController.AimPitchDeg, -32.0f, 32.0f))
                                    : 0.0f;
                                float recoil = entity.HasAIController ? entity.AIController.RecoilTimer : 0.0f;
                                float flinch = (entity.HasAIController && entity.AIController.HitFlinchTimer > 0.0f)
                                    ? (std::sin(entity.AIController.HitFlinchTimer * 18.0f) * 0.22f)
                                    : 0.0f;
                                float effectivePitch = aimPitchRad + recoil * 0.16f;

                                ApplyMultiBoneAimOffset(*model, boneMap, pose, effectivePitch * 0.45f + flinch, 0.0f, 0.85f);

                                std::vector<Mat4> globals;
                                if (model->ComputeGlobalNodeTransforms(pose, globals) &&
                                    static_cast<size_t>(boneMap.UpperArmR) < globals.size() &&
                                    static_cast<size_t>(boneMap.UpperArmL) < globals.size()) {

                                    const Mat4& gShR = globals[static_cast<size_t>(boneMap.UpperArmR)];
                                    const Mat4& gShL = globals[static_cast<size_t>(boneMap.UpperArmL)];
                                    Vec3 shR{gShR.m[12], gShR.m[13], gShR.m[14]};
                                    Vec3 shL{gShL.m[12], gShL.m[13], gShL.m[14]};
                                    Vec3 chestCenter = (shR + shL) * 0.5f;
                                    float armSpan = std::clamp((shR - shL).Length(), 0.22f, 0.52f);

                                    const Vec3 modelFwd   = model->FacesPositiveZ() ? Vec3{ 0.0f, 0.0f,  1.0f} : Vec3{ 0.0f, 0.0f, -1.0f};
                                    const Vec3 modelRight = model->FacesPositiveZ() ? Vec3{-1.0f, 0.0f,  0.0f} : Vec3{ 1.0f, 0.0f,  0.0f};
                                    const Vec3 modelUp    = Vec3{0.0f, 1.0f, 0.0f};

                                    Vec3 aimFwdModel = (modelFwd * std::cos(effectivePitch) + modelUp * std::sin(effectivePitch)).Normalized();

                                    Vec3 gripModelPos;
                                    Vec3 foregripModelPos;
                                    if (isPistol) {
                                        gripModelPos = chestCenter + modelRight * (armSpan * 0.18f) - modelUp * (armSpan * 0.18f) +
                                                       aimFwdModel * (armSpan * (1.10f - recoil * 0.14f));
                                        foregripModelPos = gripModelPos - modelRight * (armSpan * 0.07f) - modelUp * (armSpan * 0.03f) +
                                                           aimFwdModel * (armSpan * 0.05f);
                                    } else {
                                        gripModelPos = chestCenter + modelRight * (armSpan * 0.38f) - modelUp * (armSpan * 0.34f) +
                                                       aimFwdModel * (armSpan * (0.74f - recoil * 0.12f));
                                        foregripModelPos = gripModelPos + aimFwdModel * (armSpan * 0.85f) -
                                                           modelRight * (armSpan * 0.05f) + modelUp * (armSpan * 0.02f);
                                    }

                                    Vec3 elbowPoleR = (modelRight * 0.65f - modelUp * 0.75f - modelFwd * 0.45f).Normalized();
                                    Vec3 elbowPoleL = (-modelRight * 0.65f - modelUp * 0.75f - modelFwd * 0.45f).Normalized();

                                    ApplyTwoBoneChainToPose(*model, pose, boneMap.UpperArmR, boneMap.LowerArmR, boneMap.HandR,
                                                            gripModelPos, elbowPoleR, 0.94f);
                                    ApplyTwoBoneChainToPose(*model, pose, boneMap.UpperArmL, boneMap.LowerArmL, boneMap.HandL,
                                                            foregripModelPos, elbowPoleL, 0.92f);
                                }
                            }

                            entity.SkeletalMesh.CachedPoseData = pose.Data;
                            entity.SkeletalMesh.CachedClipIndex = entity.SkeletalMesh.ActiveClipIndex;
                            entity.SkeletalMesh.CachedTime = entity.SkeletalMesh.CurrentTime;
                            entity.SkeletalMesh.CachedLoop = entity.SkeletalMesh.Loop;
                        }
                    } else {
                        pose.Data = entity.SkeletalMesh.CachedPoseData;
                    }
                    if (pose.Valid()) {
                        model->ApplyAnimationPose(pose);
                    }

                    // Bone Socket Attachments (primary + ExtraSockets): glue child actors to target skeleton bones
                    auto applySocket = [&](const std::string& boneName, uint32_t childId,
                                           const Vec3& offPos, const Vec3& offRot, const Vec3& offScale) {
                        if (childId == 0 || childId == entity.ID) return;
                        EntityRecord* childRec = FindRecord(childId);
                        if (!childRec) return;

                        Mat4 parentWorld = (entity.ParentID != 0) ? GetWorldTransform(entity.ID) : entity.Transform.GetTransform();

                        // Precision Two-Handed Firearm Mount (locks grip to Right Hand bone & aims barrel through Left Hand foregrip)
                        if (childId == entity.SkeletalMesh.AttachedChildID && isFirearm) {
                            Mat4 handRMat = Mat4::Identity();
                            Mat4 handLMat = Mat4::Identity();
                            bool gotR = (!boneName.empty() && model->GetBoneTransform(boneName, handRMat)) ||
                                        model->GetBoneTransform("hand_r", handRMat) ||
                                        model->GetBoneTransform("Hand R 1", handRMat) ||
                                        model->GetBoneTransform("mixamorig:RightHand", handRMat) ||
                                        model->GetBoneTransform("RightHand", handRMat);
                            bool gotL = model->GetBoneTransform("hand_l", handLMat) ||
                                        model->GetBoneTransform("Hand L 1", handLMat) ||
                                        model->GetBoneTransform("mixamorig:LeftHand", handLMat) ||
                                        model->GetBoneTransform("LeftHand", handLMat);

                            if (gotR) {
                                Vec3 handRLocal{handRMat.m[12], handRMat.m[13], handRMat.m[14]};
                                Vec3 gripWorld = parentWorld.TransformPoint(handRLocal);

                                const float yawModelOffset = model->FacesPositiveZ() ? 0.0f : 180.0f;
                                const float charYawRad = ToRadians(entity.Transform.Rotation.y - yawModelOffset);
                                Vec3 charFwdWorld{std::sin(charYawRad), 0.0f, std::cos(charYawRad)};
                                Vec3 worldUp{0.0f, 1.0f, 0.0f};

                                float pitchRad = entity.HasAIController
                                    ? ToRadians(std::clamp(entity.AIController.AimPitchDeg, -32.0f, 32.0f))
                                    : 0.0f;
                                float recoil = entity.HasAIController ? entity.AIController.RecoilTimer : 0.0f;
                                float effPitch = pitchRad + recoil * 0.16f + (isReloading ? 0.38f : 0.0f);

                                Vec3 gunFwd = (charFwdWorld * std::cos(effPitch) + worldUp * std::sin(effPitch)).Normalized();
                                if (!isPistol && !isReloading && gotL && entity.Health > 0.0f) {
                                    Vec3 handLLocal{handLMat.m[12], handLMat.m[13], handLMat.m[14]};
                                    Vec3 foregripWorld = parentWorld.TransformPoint(handLLocal);
                                    Vec3 handSpan = foregripWorld - gripWorld;
                                    if (handSpan.LengthSquared() > 0.005f) {
                                        gunFwd = handSpan.Normalized();
                                    }
                                }

                                Vec3 gunRight = Vec3::Cross(worldUp, gunFwd);
                                if (gunRight.LengthSquared() < 1e-4f) gunRight = {1.0f, 0.0f, 0.0f};
                                else gunRight = gunRight.Normalized();
                                Vec3 gunUp = Vec3::Cross(gunFwd, gunRight).Normalized();

                                Vec3 mountPos = gripWorld + gunRight * offPos.x + gunUp * offPos.y + gunFwd * offPos.z;
                                Mat4 weaponBasis;
                                weaponBasis.m[0]  = gunRight.x; weaponBasis.m[1]  = gunRight.y; weaponBasis.m[2]  = gunRight.z; weaponBasis.m[3]  = 0.0f;
                                weaponBasis.m[4]  = gunUp.x;    weaponBasis.m[5]  = gunUp.y;    weaponBasis.m[6]  = gunUp.z;    weaponBasis.m[7]  = 0.0f;
                                weaponBasis.m[8]  = gunFwd.x;   weaponBasis.m[9]  = gunFwd.y;   weaponBasis.m[10] = gunFwd.z;   weaponBasis.m[11] = 0.0f;
                                weaponBasis.m[12] = mountPos.x; weaponBasis.m[13] = mountPos.y; weaponBasis.m[14] = mountPos.z; weaponBasis.m[15] = 1.0f;

                                // Apply intrinsic 3D model grip-to-barrel alignment
                                Mat4 intrinsicAlign = Mat4::Identity();
                                if (wpnPathLower.find("ar7") != std::string::npos || wpnPathLower.find("sg12") != std::string::npos) {
                                    intrinsicAlign = Mat4::RotateX(ToRadians(-90.0f)) * Mat4::Translation({0.0f, 0.04f, 0.03f});
                                } else if (wpnPathLower.find("service_pistol") != std::string::npos) {
                                    intrinsicAlign = Mat4::RotateY(ToRadians(-90.0f)) * Mat4::Translation({0.02f, 0.01f, 0.0f}) * Mat4::Scale({1.15f, 1.15f, 1.15f});
                                } else if (wpnPathLower.find("bolt_action_rifle") != std::string::npos) {
                                    intrinsicAlign = Mat4::RotateY(ToRadians(-90.0f)) * Mat4::Translation({-0.16f, 0.01f, 0.0f});
                                } else if (wpnPathLower.find("wpn_") != std::string::npos) {
                                    intrinsicAlign = Mat4::RotateY(ToRadians(180.0f)) * Mat4::Translation({0.0f, 0.02f, -0.05f});
                                }

                                Mat4 userAdjust = Mat4::RotateY(ToRadians(offRot.y)) *
                                                  Mat4::RotateX(ToRadians(offRot.x)) *
                                                  Mat4::RotateZ(ToRadians(offRot.z)) *
                                                  Mat4::Scale(offScale);
                                childRec->Transform.SetFromMatrix(weaponBasis * intrinsicAlign * userAdjust);
                                return;
                            }
                        }

                        if (boneName.empty()) return;
                        Mat4 boneMat = Mat4::Identity();
                        if (model->GetBoneTransform(boneName, boneMat)) {
                            Mat4 socketOffset = Mat4::Translation(offPos) *
                                                Mat4::RotateY(ToRadians(offRot.y)) *
                                                Mat4::RotateX(ToRadians(offRot.x)) *
                                                Mat4::RotateZ(ToRadians(offRot.z)) *
                                                Mat4::Scale(offScale);
                            Mat4 finalSocketMat = parentWorld * boneMat * socketOffset;
                            childRec->Transform.SetFromMatrix(finalSocketMat);
                        }
                    };
                    applySocket(entity.SkeletalMesh.SocketBoneName, entity.SkeletalMesh.AttachedChildID,
                                entity.SkeletalMesh.SocketOffsetPos, entity.SkeletalMesh.SocketOffsetRot,
                                entity.SkeletalMesh.SocketOffsetScale);
                    for (const auto& extra : entity.SkeletalMesh.ExtraSockets) {
                        applySocket(extra.BoneName, extra.ChildID, extra.OffsetPos, extra.OffsetRot, extra.OffsetScale);
                    }
                }
            }
        }
    }
}

void Scene::RemoveBossEnemy() {
    m_Entities.erase(
        std::remove_if(m_Entities.begin(), m_Entities.end(), [](const EntityRecord& r) {
            return r.Tag.Tag.find("Spartan Boss") != std::string::npos ||
                   r.Tag.Tag.find("Guardian Spartan") != std::string::npos ||
                   r.Tag.Tag.find("Boss Awakening") != std::string::npos;
        }),
        m_Entities.end()
    );
    std::cout << "[HELA SCENE] Boss enemy removed from the world." << std::endl;
}

bool Scene::HasBossEnemy() const noexcept {
    for (const auto& r : m_Entities) {
        if (r.Tag.Tag.find("Spartan Boss") != std::string::npos) return true;
    }
    return false;
}

void Scene::SpawnBossEnemy() {
    if (HasBossEnemy()) return;

    Entity boss = CreateEntity("Spartan Boss: Rogue Guardian");
    boss.GetTransform().Position = {0.0f, -0.3f, -5.5f};
    boss.GetTransform().Rotation = {0.0f, 180.0f, 0.0f};
    boss.GetTransform().Scale = {1.25f, 1.25f, 1.25f};
    boss.AddMesh(MeshComponent("assets/models/mannequin.obj", PBRMaterialType::PillarMarble));

    Entity bossBlade = CreateEntity("Guardian Spartan Greatblade");
    bossBlade.GetTransform().Position = {0.6f, 0.5f, -5.5f};
    bossBlade.GetTransform().Rotation = {45.0f, 180.0f, 0.0f};
    bossBlade.GetTransform().Scale = {1.2f, 1.2f, 1.2f};
    auto m = MeshComponent("assets/models/arcane_blade.obj", PBRMaterialType::RelicCyberGold);
    m.Emissive = 2.0f;
    bossBlade.AddMesh(m);

    std::cout << "[HELA SCENE] Spartan Boss enemy spawned into the world." << std::endl;
}


} // namespace Hela
