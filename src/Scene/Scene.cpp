#include "Scene.h"
#include "Entity.h"
#include "../Renderer/Renderer.h"
#include <iostream>
#include <cmath>
#include <algorithm>

namespace Hela {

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

    if (rec->Mesh.Shape == MeshShape::CustomModel && !rec->Mesh.ModelPath.empty()) {
        std::shared_ptr<Model> mdl;
        const auto& loaded = ModelManager::GetLoadedModels();
        auto it = loaded.find(rec->Mesh.ModelPath);
        if (it != loaded.end()) {
            mdl = it->second;
        } else if (glad_glGenVertexArrays != nullptr) {
            mdl = ModelManager::GetOrLoadModel(rec->Mesh.ModelPath);
        }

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
                isTrigger = false; // Solid trunk blocks player
            }
        }
    } else if (rec->Mesh.Shape == MeshShape::Cube) {
        boxSize = {1.0f, 1.0f, 1.0f};
        centerOffset = {0.0f, 0.0f, 0.0f};
    } else if (rec->Mesh.Shape == MeshShape::Sphere) {
        boxSize = {1.0f, 1.0f, 1.0f};
        centerOffset = {0.0f, 0.0f, 0.0f};
    } else if (rec->Mesh.Shape == MeshShape::Cylinder) {
        boxSize = {0.8f, 2.0f, 0.8f};
        centerOffset = {0.0f, 0.0f, 0.0f};
    }

    rec->Collider.Type = ColliderType::Box;
    rec->Collider.BoxSize = boxSize;
    rec->Collider.CenterOffset = centerOffset;
    rec->Collider.AlignBottom = false;
    rec->Collider.IsWalkable = isWalkable;
    rec->Collider.IsTrigger = isTrigger;
    rec->Collider.Enabled = true;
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

std::vector<AABB> Scene::GetActiveColliders() const {
    std::vector<AABB> colliders;
    colliders.reserve(m_Entities.size() * 2);
    for (const auto& rec : m_Entities) {
        if (!rec.Tag.Active) continue;
        if (IsPlayerEntity(rec)) continue;

        TransformComponent worldTf = rec.Transform;
        if (rec.ParentID != 0) {
            worldTf.Position = GetWorldPosition(rec.ID);
        }

        // 1. Explicit Collider Component
        if (rec.HasCollider) {
            if (rec.Collider.Enabled && !rec.Collider.IsTrigger) {
                colliders.push_back(rec.Collider.GetWorldAABB(worldTf));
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
            if (lowerTag.find("blade") != std::string::npos ||
                lowerTag.find("sword") != std::string::npos ||
                lowerTag.find("weapon") != std::string::npos ||
                lowerTag.find("light") != std::string::npos ||
                lowerTag.find("flame") != std::string::npos ||
                lowerTag.find("grass") != std::string::npos ||
                lowerTag.find("flower") != std::string::npos ||
                lowerTag.find("fern") != std::string::npos ||
                lowerTag.find("moss") != std::string::npos ||
                lowerTag.find("dandelion") != std::string::npos ||
                lowerTag.find("botany") != std::string::npos) {
                continue;
            }

            // Exclude small painted foliage bushes/plants from blocking player walking
            if (rec.Tag.Tag.rfind("Foliage_", 0) == 0 &&
                lowerTag.find("tree") == std::string::npos &&
                lowerTag.find("boulder") == std::string::npos &&
                lowerTag.find("rock") == std::string::npos) {
                continue;
            }

            Vec3 center = worldTf.Position;
            Vec3 halfExtents = {
                std::abs(worldTf.Scale.x * 0.5f),
                std::abs(worldTf.Scale.y * 0.5f),
                std::abs(worldTf.Scale.z * 0.5f)
            };

            // Custom models: query actual loaded 3D mesh AABB first, fallback to known presets if headless
            if (rec.Mesh.Shape == MeshShape::CustomModel && !rec.Mesh.ModelPath.empty()) {
                std::shared_ptr<Model> mdl;
                const auto& loaded = ModelManager::GetLoadedModels();
                auto it = loaded.find(rec.Mesh.ModelPath);
                if (it != loaded.end()) {
                    mdl = it->second;
                } else if (glad_glGenVertexArrays != nullptr) {
                    mdl = ModelManager::GetOrLoadModel(rec.Mesh.ModelPath);
                }

                if (mdl && mdl->IsLoaded()) {
                    const AABB& b = mdl->GetBounds();
                    Vec3 localHalf = (b.max - b.min) * 0.5f;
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
                        float trunkRadius = std::clamp(localHalf.x * 0.32f, 0.22f, 0.55f);
                        halfExtents = {
                            std::abs(trunkRadius * worldTf.Scale.x),
                            std::abs(localHalf.y * worldTf.Scale.y),
                            std::abs(trunkRadius * worldTf.Scale.z)
                        };
                        center = center + Vec3{
                            localCenter.x * worldTf.Scale.x,
                            localCenter.y * worldTf.Scale.y,
                            localCenter.z * worldTf.Scale.z
                        };
                    } else {
                        halfExtents = {
                            std::abs(localHalf.x * worldTf.Scale.x),
                            std::abs(localHalf.y * worldTf.Scale.y),
                            std::abs(localHalf.z * worldTf.Scale.z)
                        };
                        center = center + Vec3{
                            localCenter.x * worldTf.Scale.x,
                            localCenter.y * worldTf.Scale.y,
                            localCenter.z * worldTf.Scale.z
                        };
                    }
                } else if (rec.Mesh.ModelPath.find("greek_pillar") != std::string::npos) {
                    halfExtents.x = std::abs(worldTf.Scale.x * 0.65f);
                    halfExtents.z = std::abs(worldTf.Scale.z * 0.65f);
                    halfExtents.y = std::abs(worldTf.Scale.y * 2.8f);
                    center.y += halfExtents.y;
                } else if (rec.Mesh.ModelPath.find("ruined_wall") != std::string::npos) {
                    halfExtents.x = std::abs(worldTf.Scale.x * 3.2f);
                    halfExtents.y = std::abs(worldTf.Scale.y * 1.8f);
                    halfExtents.z = std::abs(worldTf.Scale.z * 0.8f);
                    center.y += halfExtents.y;
                } else if (rec.Mesh.ModelPath.find("temple_altar") != std::string::npos) {
                    halfExtents.x = std::abs(worldTf.Scale.x * 1.1f);
                    halfExtents.y = std::abs(worldTf.Scale.y * 0.8f);
                    halfExtents.z = std::abs(worldTf.Scale.z * 1.1f);
                    center.y += halfExtents.y;
                } else if (rec.Mesh.ModelPath.find("statue_pedestal") != std::string::npos) {
                    halfExtents.x = std::abs(worldTf.Scale.x * 0.9f);
                    halfExtents.y = std::abs(worldTf.Scale.y * 0.5f);
                    halfExtents.z = std::abs(worldTf.Scale.z * 0.9f);
                    center.y += halfExtents.y;
                }
            }

            colliders.push_back({ center - halfExtents, center + halfExtents });
        }
    }
    return colliders;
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
    m_PlaySnapshotEntities = m_Entities;
    m_PlaySnapshotNextID = m_NextEntityID;
    m_PlaySnapshotSettings = m_Settings;
    m_HasPlaySnapshot = true;
}

void Scene::RestorePlaySnapshot() {
    if (!m_HasPlaySnapshot) return;
    m_Entities = std::move(m_PlaySnapshotEntities);
    m_PlaySnapshotEntities.clear();
    m_NextEntityID = m_PlaySnapshotNextID;
    m_Settings = m_PlaySnapshotSettings;
    m_AtmosphereDirty = true;
    m_CursorVisibleRequest = false;
    ++m_Generation;
    m_PendingEvents.clear();
    m_ActiveNotification.clear();
    m_Objective.clear();
    m_NotificationTimer = 0.0f;
    m_UICommands.clear();
    m_ClickedUIButtons.clear();
    m_PendingSceneLoadPath.clear();
    m_HasPlaySnapshot = false;
    m_PhysicsDriven = false;
}

void Scene::PushUndoState() {
    UndoSnapshot snap;
    snap.Entities = m_Entities;
    snap.NextEntityID = m_NextEntityID;
    snap.Settings = m_Settings;
    snap.TerrainSnap = m_TerrainSnapshot;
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
    m_UICommands.clear();
    m_ClickedUIButtons.clear();
    m_PendingSceneLoadPath.clear();
    m_TerrainSnapshot = TerrainSnapshot{};
    m_PhysicsDriven = false;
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
    }

    // Update AI Controllers (BehaviorTree & Perception Loop)
    if (m_State == SceneState::Play) {
        Vec3 playerPos = camera.GetPlayerPosition();
        for (auto& entity : m_Entities) {
            if (!entity.Tag.Active || !entity.HasAIController || !entity.AIController.Enabled) continue;
            auto& ai = entity.AIController;
            Vec3 entityPos = entity.Transform.Position;
            float yawRad = ToRadians(entity.Transform.Rotation.y);
            Vec3 forwardDir = { std::sin(yawRad), 0.0f, std::cos(yawRad) };
            if (forwardDir.LengthSquared() < 0.001f) forwardDir = {0.0f, 0.0f, 1.0f};

            // 1. Update Perception
            ai.Perception.Update(deltaTime, entityPos + Vec3(0.0f, 1.6f, 0.0f), forwardDir, playerPos, 0.8f, 1.0f, nullptr);

            // 2. Behavior State Transitions
            if (ai.Perception.IsDetected()) {
                ai.State = AIState::Chase;
            } else if (ai.Perception.IsSuspicious()) {
                ai.State = AIState::Alert;
            }

            // 3. State Execution
            if (ai.State == AIState::Chase) {
                Vec3 toPlayer = playerPos - entityPos;
                toPlayer.y = 0.0f;
                float dist = toPlayer.Length();
                if (dist > ai.AttackRange) {
                    Vec3 moveDir = toPlayer.Normalized();
                    entity.Transform.Position = entity.Transform.Position + moveDir * (ai.ChaseSpeed * deltaTime);
                    entity.Transform.Rotation.y = ToDegrees(std::atan2(moveDir.x, moveDir.z));
                } else {
                    ai.State = AIState::Attack;
                    ai.AttackTimer -= deltaTime;
                    if (ai.AttackTimer <= 0.0f) {
                        ai.AttackTimer = ai.AttackCooldown;
                        ai.BlackboardStore.Set("LastAttackTime", deltaTime);
                    }
                }
            } else if (ai.State == AIState::Patrol && !ai.PatrolWaypoints.empty()) {
                Vec3 targetWP = ai.PatrolWaypoints[ai.CurrentWaypointIndex];
                Vec3 toWP = targetWP - entityPos;
                toWP.y = 0.0f;
                float dist = toWP.Length();
                if (dist > 0.6f) {
                    Vec3 moveDir = toWP.Normalized();
                    entity.Transform.Position = entity.Transform.Position + moveDir * (ai.PatrolSpeed * deltaTime);
                    entity.Transform.Rotation.y = ToDegrees(std::atan2(moveDir.x, moveDir.z));
                } else {
                    ai.CurrentWaypointIndex = (ai.CurrentWaypointIndex + 1) % ai.PatrolWaypoints.size();
                }
            }
        }
    }

    // Update entity dynamic transforms
    for (auto& entity : m_Entities) {
        if (!entity.Tag.Active) continue;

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
    for (auto& entity : m_Entities) {
        if (!entity.Tag.Active) continue;

        if (entity.HasSkeletalMesh && entity.SkeletalMesh.Enabled && !entity.SkeletalMesh.ModelPath.empty()) {
            auto model = ModelManager::GetOrLoadModel(entity.SkeletalMesh.ModelPath);
            if (model && model->HasSkeletalAnimation()) {
                size_t clipCount = model->GetAnimationCount();
                if (clipCount > 0) {
                    if (entity.SkeletalMesh.ActiveClipIndex < 0 || static_cast<size_t>(entity.SkeletalMesh.ActiveClipIndex) >= clipCount) {
                        entity.SkeletalMesh.ActiveClipIndex = 0;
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

                    // Evaluate pose once per frame (cached on component) for socket calculations and rendering
                    AnimPose pose;
                    const bool needsSample = entity.SkeletalMesh.CachedPoseData.empty() ||
                                             entity.SkeletalMesh.CachedClipIndex != entity.SkeletalMesh.ActiveClipIndex ||
                                             std::abs(entity.SkeletalMesh.CachedTime - entity.SkeletalMesh.CurrentTime) > 1e-6f ||
                                             entity.SkeletalMesh.CachedLoop != entity.SkeletalMesh.Loop;
                    if (needsSample) {
                        if (model->SampleAnimationPose(entity.SkeletalMesh.ActiveClipIndex, entity.SkeletalMesh.CurrentTime, entity.SkeletalMesh.Loop, pose)) {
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

                    // Bone Socket Attachment: glue child actor (position, rotation & scale) to target bone
                    if (entity.SkeletalMesh.AttachedChildID != 0 && !entity.SkeletalMesh.SocketBoneName.empty()) {
                        EntityRecord* childRec = FindRecord(entity.SkeletalMesh.AttachedChildID);
                        if (childRec && childRec->ID != entity.ID) {
                            Mat4 boneMat = Mat4::Identity();
                            if (model->GetBoneTransform(entity.SkeletalMesh.SocketBoneName, boneMat)) {
                                Mat4 parentWorld = (entity.ParentID != 0) ? GetWorldTransform(entity.ID) : entity.Transform.GetTransform();
                                Mat4 socketOffset = Mat4::Translation(entity.SkeletalMesh.SocketOffsetPos) *
                                                    Mat4::RotateY(ToRadians(entity.SkeletalMesh.SocketOffsetRot.y)) *
                                                    Mat4::RotateX(ToRadians(entity.SkeletalMesh.SocketOffsetRot.x)) *
                                                    Mat4::RotateZ(ToRadians(entity.SkeletalMesh.SocketOffsetRot.z)) *
                                                    Mat4::Scale(entity.SkeletalMesh.SocketOffsetScale);
                                Mat4 finalSocketMat = parentWorld * boneMat * socketOffset;
                                childRec->Transform.SetFromMatrix(finalSocketMat);
                            }
                        }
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
