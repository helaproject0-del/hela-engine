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

    // Exclude purely handheld weapons, small particles, VFX, lights from blocking collision
    if (tagLower.find("blade") != std::string::npos ||
        tagLower.find("sword") != std::string::npos ||
        tagLower.find("weapon") != std::string::npos ||
        tagLower.find("light") != std::string::npos ||
        tagLower.find("flame") != std::string::npos) {
        rec->HasCollider = false;
        return;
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
            r.Transform.Position = GetWorldPosition(r.ID);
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
    m_PlaySnapshotWeaponsEnabled = m_WeaponsEnabled;
    m_PlaySnapshotIsFirstPerson = m_IsFirstPerson;
    m_PlaySnapshotTimeOfDay = m_TimeOfDay;
    m_PlaySnapshotFogDensity = m_FogDensity;
    m_PlaySnapshotSunIntensity = m_SunIntensity;
    m_HasPlaySnapshot = true;
}

void Scene::RestorePlaySnapshot() {
    if (!m_HasPlaySnapshot) return;
    m_Entities = std::move(m_PlaySnapshotEntities);
    m_PlaySnapshotEntities.clear();
    m_NextEntityID = m_PlaySnapshotNextID;
    m_WeaponsEnabled = m_PlaySnapshotWeaponsEnabled;
    m_IsFirstPerson = m_PlaySnapshotIsFirstPerson;
    m_TimeOfDay = m_PlaySnapshotTimeOfDay;
    m_FogDensity = m_PlaySnapshotFogDensity;
    m_SunIntensity = m_PlaySnapshotSunIntensity;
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
}

void Scene::PushUndoState() {
    UndoSnapshot snap;
    snap.Entities = m_Entities;
    snap.NextEntityID = m_NextEntityID;
    snap.TimeOfDay = m_TimeOfDay;
    snap.FogDensity = m_FogDensity;
    snap.SunIntensity = m_SunIntensity;
    snap.WeaponsEnabled = m_WeaponsEnabled;
    snap.IsFirstPerson = m_IsFirstPerson;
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
    cur.TimeOfDay = m_TimeOfDay;
    cur.FogDensity = m_FogDensity;
    cur.SunIntensity = m_SunIntensity;
    cur.WeaponsEnabled = m_WeaponsEnabled;
    cur.IsFirstPerson = m_IsFirstPerson;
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
    m_TimeOfDay = prev.TimeOfDay;
    m_FogDensity = prev.FogDensity;
    m_SunIntensity = prev.SunIntensity;
    m_WeaponsEnabled = prev.WeaponsEnabled;
    m_IsFirstPerson = prev.IsFirstPerson;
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
    cur.TimeOfDay = m_TimeOfDay;
    cur.FogDensity = m_FogDensity;
    cur.SunIntensity = m_SunIntensity;
    cur.WeaponsEnabled = m_WeaponsEnabled;
    cur.IsFirstPerson = m_IsFirstPerson;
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
    m_TimeOfDay = next.TimeOfDay;
    m_FogDensity = next.FogDensity;
    m_SunIntensity = next.SunIntensity;
    m_WeaponsEnabled = next.WeaponsEnabled;
    m_IsFirstPerson = next.IsFirstPerson;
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
    m_RelicCarried = false;
    m_ArenaGateLocked = false;
    m_ExcaliburEmpowered = false;
    m_WeaponsEnabled = true;
    m_IsFirstPerson = false;
    m_CursorVisibleRequest = false;
    m_UICommands.clear();
    m_ClickedUIButtons.clear();
    m_PendingSceneLoadPath.clear();
    m_TerrainSnapshot = TerrainSnapshot{};
}

void Scene::CreateDefaultCourtyardScene() {
    Clear();
    m_CurrentScenePath = "assets/scenes/courtyard_benchmark.hela";

    // 1. Ground Courtyard Platform
    {
        Entity e = CreateEntity("Ground Platform (Cobblestone)");
        e.GetTransform().Position = {0.0f, -0.6f, 0.0f};
        e.GetTransform().Scale = {28.0f, 0.2f, 28.0f};
        e.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 0.40f));
    }

    // 2. Weathered Ancient Perimeter Walls (Sculpted Ruined Masonry with Fallen Rubble)
    {
        Entity eWall = CreateEntity("East Perimeter Ruined Wall");
        eWall.GetTransform().Position = {13.8f, -0.5f, 0.0f};
        eWall.GetTransform().Rotation = {0.0f, 90.0f, 0.0f};
        eWall.GetTransform().Scale = {1.8f, 1.0f, 1.0f};
        eWall.AddMesh(MeshComponent("assets/models/ruined_wall.obj", PBRMaterialType::PillarMarble));

        Entity wWall = CreateEntity("West Perimeter Ruined Wall");
        wWall.GetTransform().Position = {-13.8f, -0.5f, 0.0f};
        wWall.GetTransform().Rotation = {0.0f, -90.0f, 0.0f};
        wWall.GetTransform().Scale = {1.8f, 1.0f, 1.0f};
        wWall.AddMesh(MeshComponent("assets/models/ruined_wall.obj", PBRMaterialType::PillarMarble));

        Entity nWall = CreateEntity("North Perimeter Ruined Wall");
        nWall.GetTransform().Position = {0.0f, -0.5f, -13.8f};
        nWall.GetTransform().Rotation = {0.0f, 0.0f, 0.0f};
        nWall.GetTransform().Scale = {1.8f, 1.0f, 1.0f};
        nWall.AddMesh(MeshComponent("assets/models/ruined_wall.obj", PBRMaterialType::PillarMarble));

        Entity sWallW = CreateEntity("South Wing Ruined Wall (West)");
        sWallW.GetTransform().Position = {-8.5f, -0.5f, 13.8f};
        sWallW.GetTransform().Rotation = {0.0f, 180.0f, 0.0f};
        sWallW.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        sWallW.AddMesh(MeshComponent("assets/models/ruined_wall.obj", PBRMaterialType::PillarMarble));

        Entity sWallE = CreateEntity("South Wing Ruined Wall (East)");
        sWallE.GetTransform().Position = {8.5f, -0.5f, 13.8f};
        sWallE.GetTransform().Rotation = {0.0f, 180.0f, 0.0f};
        sWallE.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        sWallE.AddMesh(MeshComponent("assets/models/ruined_wall.obj", PBRMaterialType::PillarMarble));
    }

    // 3. Central Sacred Altar (3-Tier Stepped Octagonal Sanctuary Dais with Acroteria Horns)
    {
        Entity altar = CreateEntity("Ceremonial Sanctuary Temple Altar");
        altar.GetTransform().Position = {0.0f, -0.5f, 0.0f};
        altar.GetTransform().Scale = {1.15f, 1.0f, 1.15f};
        altar.AddMesh(MeshComponent("assets/models/temple_altar.obj", PBRMaterialType::PillarMarble));
    }

    // 3b. Sacred Imperial Roman Peristyle Reflecting Pool & Impluvium Water Sanctuary (Front & Center Plaza at Z = 4.2f)
    {
        // 1. Raised Pentelic Marble Outer Plinth Step
        Entity poolPlinth = CreateEntity("Imperial Reflecting Pool Plinth (Terrace Base)");
        poolPlinth.GetTransform().Position = {0.0f, -0.46f, 4.2f};
        poolPlinth.GetTransform().Scale = {7.8f, 0.10f, 5.8f};
        poolPlinth.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.80f));

        // 2. Sunken Decorative Pool Bed (Elevated at -0.40m, above ground cobblestones)
        Entity poolBed = CreateEntity("Imperial Reflecting Pool Mosaic Bed");
        poolBed.GetTransform().Position = {0.0f, -0.40f, 4.2f};
        poolBed.GetTransform().Scale = {6.4f, 0.05f, 4.4f};
        poolBed.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 0.25f));

        // 3. Pentelic Warm Ivory Marble Coping / Balustrade Rim (Elevated to Y = +0.09m)
        Entity poolRimN = CreateEntity("Imperial Reflecting Pool Coping (North)");
        poolRimN.GetTransform().Position = {0.0f, -0.15f, 1.85f};
        poolRimN.GetTransform().Scale = {7.6f, 0.48f, 0.55f};
        poolRimN.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));

        Entity poolRimS = CreateEntity("Imperial Reflecting Pool Coping (South)");
        poolRimS.GetTransform().Position = {0.0f, -0.15f, 6.55f};
        poolRimS.GetTransform().Scale = {7.6f, 0.48f, 0.55f};
        poolRimS.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));

        Entity poolRimW = CreateEntity("Imperial Reflecting Pool Coping (West)");
        poolRimW.GetTransform().Position = {-3.45f, -0.15f, 4.2f};
        poolRimW.GetTransform().Scale = {0.55f, 0.48f, 4.8f};
        poolRimW.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));

        Entity poolRimE = CreateEntity("Imperial Reflecting Pool Coping (East)");
        poolRimE.GetTransform().Position = {3.45f, -0.15f, 4.2f};
        poolRimE.GetTransform().Scale = {0.55f, 0.48f, 4.8f};
        poolRimE.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));

        // 4. 4 Sculpted Pentelic Marble Corner Plinths & Golden Antique Urns
        struct CornerPlinthDef {
            Vec3 pos;
            const char* name;
            const char* urnName;
        } corners[] = {
            {{-3.45f, 0.12f, 1.85f}, "Reflecting Pool Corner Plinth (NW)", "Reflecting Pool Golden Urn (NW)"},
            {{ 3.45f, 0.12f, 1.85f}, "Reflecting Pool Corner Plinth (NE)", "Reflecting Pool Golden Urn (NE)"},
            {{-3.45f, 0.12f, 6.55f}, "Reflecting Pool Corner Plinth (SW)", "Reflecting Pool Golden Urn (SW)"},
            {{ 3.45f, 0.12f, 6.55f}, "Reflecting Pool Corner Plinth (SE)", "Reflecting Pool Golden Urn (SE)"}
        };

        for (const auto& c : corners) {
            Entity plinth = CreateEntity(c.name);
            plinth.GetTransform().Position = c.pos;
            plinth.GetTransform().Scale = {0.65f, 0.32f, 0.65f};
            plinth.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));

            Entity cUrn = CreateEntity(c.urnName);
            cUrn.GetTransform().Position = {c.pos.x, c.pos.y + 0.32f, c.pos.z};
            cUrn.GetTransform().Scale = {0.55f, 0.55f, 0.55f};
            cUrn.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::RelicCyberGold));
        }

        // 5. Central Grand Spouting Fountain (North Rim facing courtyard)
        Entity fPed = CreateEntity("Fountain Sanctum Marble Pedestal");
        fPed.GetTransform().Position = {0.0f, -0.05f, 1.85f};
        fPed.GetTransform().Scale = {0.85f, 0.65f, 0.85f};
        fPed.AddMesh(MeshComponent("assets/models/statue_pedestal.obj", PBRMaterialType::PillarMarble));

        Entity fUrn = CreateEntity("Fountain Spouting Golden Amphora");
        fUrn.GetTransform().Position = {0.0f, 0.58f, 1.85f};
        fUrn.GetTransform().Rotation = {32.0f, 0.0f, 0.0f};
        fUrn.GetTransform().Scale = {0.85f, 0.85f, 0.85f};
        fUrn.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::RelicCyberGold));

        // 6. Dual Luminous Underwater Aquamarine Illumination
        Entity fGlowN = CreateEntity("Reflecting Pool Aquamarine Light (North)");
        fGlowN.GetTransform().Position = {0.0f, 0.12f, 3.2f};
        fGlowN.AddPointLight(PointLightComponent({0.12f, 0.85f, 0.98f}, 2.5f, 8.5f, true));

        Entity fGlowS = CreateEntity("Reflecting Pool Aquamarine Light (South)");
        fGlowS.GetTransform().Position = {0.0f, 0.12f, 5.2f};
        fGlowS.AddPointLight(PointLightComponent({0.12f, 0.85f, 0.98f}, 2.5f, 8.5f, true));
    }

    // 4. Center Hovering Cyber-Gold Relic
    {
        Entity relic = CreateEntity("Cyber-Gold Sacred Relic");
        relic.GetTransform().Position = {0.0f, 1.25f, 0.0f};
        relic.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
        MeshComponent mesh(MeshShape::Cube, PBRMaterialType::RelicCyberGold, false, 1.0f);
        mesh.Emissive = 2.8f;
        mesh.Metallic = 0.95f;
        mesh.Roughness = 0.18f;
        relic.AddMesh(mesh);

        relic.AddPointLight(PointLightComponent({0.05f, 0.92f, 0.96f}, 3.0f, 12.0f, false));
        relic.AddInteractive(InteractiveComponent(InteractiveType::CyberRelic, 0, true));
    }

    // 5. 4 Sacred Stone Fire Braziers
    static const Vec3 bPositions[] = {
        {-3.6f, 0.45f, -3.6f},
        { 3.6f, 0.45f, -3.6f},
        {-3.6f, 0.45f,  3.6f},
        { 3.6f, 0.45f,  3.6f}
    };
    static const char* bNames[] = {
        "Sacred Brazier (North-West)",
        "Sacred Brazier (North-East)",
        "Sacred Brazier (South-West)",
        "Sacred Brazier (South-East)"
    };

    for (int i = 0; i < 4; ++i) {
        Vec3 bPos = bPositions[i];

        Entity ped = CreateEntity(std::string(bNames[i]) + " [Pedestal]");
        ped.GetTransform().Position = {bPos.x, bPos.y - 0.2f, bPos.z};
        ped.GetTransform().Scale = {0.8f, 0.6f, 0.8f};
        ped.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 1.2f));

        Entity bowl = CreateEntity(std::string(bNames[i]) + " [Bowl]");
        bowl.GetTransform().Position = {bPos.x, bPos.y + 0.15f, bPos.z};
        bowl.GetTransform().Scale = {0.95f, 0.2f, 0.95f};
        bowl.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::RelicCyberGold, true, 1.2f));

        Entity flame = CreateEntity(std::string(bNames[i]) + " [Flame]");
        flame.GetTransform().Position = {bPos.x, bPos.y + 0.35f, bPos.z};
        flame.GetTransform().Scale = {0.35f, 0.35f, 0.35f};
        MeshComponent fMesh(MeshShape::Cube, PBRMaterialType::RelicCyberGold, false, 1.0f);
        fMesh.Emissive = 4.5f;
        flame.AddMesh(fMesh);
        flame.AddPointLight(PointLightComponent({1.0f, 0.52f, 0.12f}, 1.4f, 9.0f, true));
        flame.AddInteractive(InteractiveComponent(InteractiveType::Brazier, i, true));
    }

    // 6. Classical Sculpted Colonnade (Greek Fluted Doric/Ionic Pillars & Ruined Columns)
    static const struct ColumnSpawnDef {
        Vec3 pos;
        float rotY;
        bool isRuined;
        const char* name;
    } columnDefs[] = {
        {{-7.0f, -0.5f, -7.0f},   0.0f, false, "Classical Fluted Column (NW)"},
        {{ 7.0f, -0.5f, -7.0f},   0.0f, false, "Classical Fluted Column (NE)"},
        {{-7.0f, -0.5f,  7.0f},   0.0f, false, "Classical Fluted Column (SW)"},
        {{ 7.0f, -0.5f,  7.0f},   0.0f, false, "Classical Fluted Column (SE)"},
        {{-7.0f, -0.5f,  0.0f},   0.0f, false, "Classical Fluted Column (West Flank)"},
        {{ 7.0f, -0.5f,  0.0f},  35.0f,  true, "Ruined Fractured Column with Fallen Drums (East Flank)"},
        {{-3.5f, -0.5f, -7.0f},   0.0f, false, "Classical Fluted Column (North Flank W)"},
        {{ 3.5f, -0.5f, -7.0f},   0.0f, false, "Classical Fluted Column (North Flank E)"},
        {{-3.5f, -0.5f,  7.0f},   0.0f, false, "Classical Fluted Column (South Flank W)"},
        {{ 3.5f, -0.5f,  7.0f}, -25.0f,  true, "Ruined Fractured Column with Fallen Drums (South Flank E)"},
    };

    for (size_t i = 0; i < 10; ++i) {
        const auto& c = columnDefs[i];
        Entity col = CreateEntity(c.name);
        col.GetTransform().Position = c.pos;
        col.GetTransform().Rotation = {0.0f, c.rotY, 0.0f};
        col.GetTransform().Scale = {0.72f, 0.72f, 0.72f};
        col.AddMesh(MeshComponent(c.isRuined ? "assets/models/broken_pillar.obj" : "assets/models/greek_pillar.obj", PBRMaterialType::PillarMarble));
    }

    // 6b. Walkable Upper Balcony Galleries (360-Degree Elevated Mezzanine at Y = 3.8m)
    {
        // North Balcony Walkway
        Entity nGal = CreateEntity("Mezzanine Balcony Walkway (North)");
        nGal.GetTransform().Position = {0.0f, 3.8f, -7.0f};
        nGal.GetTransform().Scale = {16.4f, 0.35f, 3.4f};
        nGal.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));

        // South Balcony Walkway
        Entity sGal = CreateEntity("Mezzanine Balcony Walkway (South)");
        sGal.GetTransform().Position = {0.0f, 3.8f, 7.0f};
        sGal.GetTransform().Scale = {16.4f, 0.35f, 3.4f};
        sGal.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));

        // East Balcony Walkway
        Entity eGal = CreateEntity("Mezzanine Balcony Walkway (East)");
        eGal.GetTransform().Position = {7.0f, 3.8f, 0.0f};
        eGal.GetTransform().Scale = {3.4f, 0.35f, 17.4f};
        eGal.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));

        // West Balcony Walkway
        Entity wGal = CreateEntity("Mezzanine Balcony Walkway (West)");
        wGal.GetTransform().Position = {-7.0f, 3.8f, 0.0f};
        wGal.GetTransform().Scale = {3.4f, 0.35f, 17.4f};
        wGal.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));

        // Inner Overlook Balustrades (facing inward to courtyard)
        Entity inN = CreateEntity("Inner Balustrade (North Overlook)");
        inN.GetTransform().Position = {0.0f, 4.35f, -5.4f};
        inN.GetTransform().Scale = {10.8f, 0.75f, 0.25f};
        inN.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));

        Entity inS = CreateEntity("Inner Balustrade (South Overlook)");
        inS.GetTransform().Position = {0.0f, 4.35f, 5.4f};
        inS.GetTransform().Scale = {10.8f, 0.75f, 0.25f};
        inS.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));

        Entity inE = CreateEntity("Inner Balustrade (East Overlook)");
        inE.GetTransform().Position = {5.4f, 4.35f, 0.0f};
        inE.GetTransform().Scale = {0.25f, 0.75f, 10.8f};
        inE.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));

        Entity inW = CreateEntity("Inner Balustrade (West Overlook)");
        inW.GetTransform().Position = {-5.4f, 4.35f, 0.0f};
        inW.GetTransform().Scale = {0.25f, 0.75f, 10.8f};
        inW.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));

        // Outer Safety Balustrades
        Entity outN = CreateEntity("Outer Balustrade (North)");
        outN.GetTransform().Position = {0.0f, 4.35f, -8.6f};
        outN.GetTransform().Scale = {14.8f, 0.75f, 0.25f};
        outN.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));

        Entity outS = CreateEntity("Outer Balustrade (South)");
        outS.GetTransform().Position = {0.0f, 4.35f, 8.6f};
        outS.GetTransform().Scale = {14.8f, 0.75f, 0.25f};
        outS.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));
    }

    // 6c. Twin Grand Ascending Marble Staircases (East & West Wings, 14 Steps Each)
    {
        for (int i = 0; i < 14; ++i) {
            float z = 4.0f - static_cast<float>(i) * 0.615f;
            float y = -0.32f + (static_cast<float>(i) / 13.0f) * (3.975f - (-0.32f));

            // East Wing Stair Step
            Entity eStep = CreateEntity("Grand Stair Step E" + std::to_string(i + 1));
            eStep.GetTransform().Position = {9.8f, y, z};
            eStep.GetTransform().Scale = {2.4f, 0.28f, 0.65f};
            eStep.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));

            // West Wing Stair Step
            Entity wStep = CreateEntity("Grand Stair Step W" + std::to_string(i + 1));
            wStep.GetTransform().Position = {-9.8f, y, z};
            wStep.GetTransform().Scale = {2.4f, 0.28f, 0.65f};
            wStep.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));
        }

        // Stepped Foundation Under-Structures
        Entity eBase = CreateEntity("East Stair Foundation Riser");
        eBase.GetTransform().Position = {9.8f, 1.4f, 0.0f};
        eBase.GetTransform().Scale = {2.35f, 3.4f, 8.4f};
        eBase.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));

        Entity wBase = CreateEntity("West Stair Foundation Riser");
        wBase.GetTransform().Position = {-9.8f, 1.4f, 0.0f};
        wBase.GetTransform().Scale = {2.35f, 3.4f, 8.4f};
        wBase.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));
    }

    // 6d. Monumental Classical Roman Triumphal Archways (Barrel Vaults, Keystone & Voussoirs)
    {
        // South Grand Entrance Archway (Z = 11.5m)
        Entity sArch = CreateEntity("Monumental Roman Triumphal Archway (South Entrance)");
        sArch.GetTransform().Position = {0.0f, -0.5f, 11.5f};
        sArch.GetTransform().Rotation = {0.0f, 180.0f, 0.0f};
        sArch.GetTransform().Scale = {0.85f, 0.85f, 0.85f};
        sArch.AddMesh(MeshComponent("assets/models/roman_archway.obj", PBRMaterialType::PillarMarble));

        Entity sKeyLight = CreateEntity("South Arch Keystone Glow");
        sKeyLight.GetTransform().Position = {0.0f, 5.2f, 11.5f};
        sKeyLight.AddPointLight(PointLightComponent({1.0f, 0.85f, 0.5f}, 2.5f, 10.0f, false));

        // North Sanctuary Triumphal Archway (Z = -7.0m)
        Entity nArch = CreateEntity("Monumental Roman Triumphal Archway (North Sanctuary)");
        nArch.GetTransform().Position = {0.0f, -0.5f, -7.0f};
        nArch.GetTransform().Rotation = {0.0f, 0.0f, 0.0f};
        nArch.GetTransform().Scale = {0.72f, 0.72f, 0.72f};
        nArch.AddMesh(MeshComponent("assets/models/roman_archway.obj", PBRMaterialType::PillarMarble));

        Entity nKeyLight = CreateEntity("North Arch Keystone Glow");
        nKeyLight.GetTransform().Position = {0.0f, 4.4f, -7.0f};
        nKeyLight.AddPointLight(PointLightComponent({0.2f, 0.8f, 1.0f}, 2.0f, 8.0f, false));
    }

    // 7. Courtyard Teak Wood Resting Benches
    static const Vec3 woodPositions[] = {
        {-4.5f, 0.1f, -9.5f},
        { 4.5f, 0.1f, -9.5f},
        {-4.5f, 0.1f,  9.5f},
        { 4.5f, 0.1f,  9.5f}
    };

    for (size_t i = 0; i < 4; ++i) {
        Entity bench = CreateEntity("Teak Wood Sanctuary Bench " + std::to_string(i + 1));
        bench.GetTransform().Position = woodPositions[i];
        bench.GetTransform().Scale = {1.8f, 0.4f, 1.0f};
        bench.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::TeakWood, true, 0.8f));
    }

    // 8. Custom 3D Assets (.OBJ Pipeline)
    // 8a. Twin Crystal Obelisks flanking the Courtyard Sanctuary
    Entity obeliskW = CreateEntity("Sanctuary Crystal Obelisk (West)");
    obeliskW.GetTransform().Position = {-9.2f, -0.5f, 0.0f};
    obeliskW.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
    obeliskW.AddMesh(MeshComponent("assets/models/crystal_obelisk.obj", PBRMaterialType::PillarMarble));

    Entity obeliskE = CreateEntity("Sanctuary Crystal Obelisk (East)");
    obeliskE.GetTransform().Position = {9.2f, -0.5f, 0.0f};
    obeliskE.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
    obeliskE.AddMesh(MeshComponent("assets/models/crystal_obelisk.obj", PBRMaterialType::PillarMarble));

    // 8b. Ancient Temple Amphoras beside the Inner Sanctuary (Destructible Props)
    Entity urn1 = CreateEntity("Ancient Temple Amphora (NW)");
    urn1.GetTransform().Position = {-2.2f, -0.05f, -2.2f};
    urn1.GetTransform().Scale = {0.85f, 0.85f, 0.85f};
    urn1.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::RelicCyberGold));
    urn1.AddInteractive(InteractiveComponent(InteractiveType::DestructibleUrn, 0, true, 40.0f));

    Entity urn2 = CreateEntity("Ancient Temple Amphora (NE)");
    urn2.GetTransform().Position = {2.2f, -0.05f, -2.2f};
    urn2.GetTransform().Scale = {0.85f, 0.85f, 0.85f};
    urn2.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::RelicCyberGold));
    urn2.AddInteractive(InteractiveComponent(InteractiveType::DestructibleUrn, 1, true, 40.0f));

    Entity urn3 = CreateEntity("Ancient Temple Amphora (SW)");
    urn3.GetTransform().Position = {-4.4f, -0.05f, 2.2f};
    urn3.GetTransform().Scale = {0.85f, 0.85f, 0.85f};
    urn3.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::RelicCyberGold));
    urn3.AddInteractive(InteractiveComponent(InteractiveType::DestructibleUrn, 2, true, 40.0f));

    Entity urn4 = CreateEntity("Ancient Temple Amphora (SE)");
    urn4.GetTransform().Position = {4.4f, -0.05f, 2.2f};
    urn4.GetTransform().Scale = {0.85f, 0.85f, 0.85f};
    urn4.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::RelicCyberGold));
    urn4.AddInteractive(InteractiveComponent(InteractiveType::DestructibleUrn, 3, true, 40.0f));

    // 8c. Classical Statue Pedestals & Sanctum Sculptures
    {
        // West Pedestal with Guardian Mannequin
        Entity pedW = CreateEntity("Classical Statue Pedestal (West)");
        pedW.GetTransform().Position = {-4.8f, -0.5f, 3.5f};
        pedW.GetTransform().Scale = {0.85f, 0.85f, 0.85f};
        pedW.AddMesh(MeshComponent("assets/models/statue_pedestal.obj", PBRMaterialType::PillarMarble));

        Entity mannequin = CreateEntity("Sanctuary Guardian Mannequin");
        mannequin.GetTransform().Position = {-4.8f, 1.34f, 3.5f};
        mannequin.GetTransform().Rotation = {0.0f, 25.0f, 0.0f};
        mannequin.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        mannequin.AddMesh(MeshComponent("assets/models/mannequin.obj", PBRMaterialType::PillarMarble));

        // East Pedestal with Arcane Blade of Eternity
        Entity pedE = CreateEntity("Classical Statue Pedestal (East)");
        pedE.GetTransform().Position = {4.8f, -0.5f, 3.5f};
        pedE.GetTransform().Scale = {0.85f, 0.85f, 0.85f};
        pedE.AddMesh(MeshComponent("assets/models/statue_pedestal.obj", PBRMaterialType::PillarMarble));

        Entity blade = CreateEntity("Arcane Cyber Blade of Eternity");
        blade.GetTransform().Position = {4.8f, 1.55f, 3.5f};
        blade.GetTransform().Rotation = {15.0f, 45.0f, 0.0f};
        blade.GetTransform().Scale = {1.15f, 1.15f, 1.15f};
        auto bladeMesh = MeshComponent("assets/models/arcane_blade.obj", PBRMaterialType::RelicCyberGold);
        bladeMesh.Emissive = 2.5f;
        blade.AddMesh(bladeMesh);
    }

    // 8d. Arcane Training Target Dummy (Reactive Spring-Damped Target in East Alcove)
    Entity dummy = CreateEntity("Arcane Training Target Dummy");
    dummy.GetTransform().Position = {3.2f, -0.45f, 1.0f};
    dummy.GetTransform().Rotation = {0.0f, -45.0f, 0.0f};
    dummy.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
    dummy.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::TeakWood));
    dummy.AddInteractive(InteractiveComponent(InteractiveType::TargetDummy, 0, true, 1000.0f));

    std::cout << "[HELA SCENE] Default Courtyard Scene populated with "
              << m_Entities.size() << " Data-Oriented Entities (including Custom 3D OBJ Assets)!" << std::endl;
}

void Scene::CreateEmptySandboxScene() {
    Clear();
    m_WeaponsEnabled = false;
    m_CurrentScenePath = "assets/scenes/empty_sandbox.hela";

    // 1. Endless Developer Sandbox Grid Floor Platform
    {
        Entity grid = CreateEntity("Developer Sandbox Grid (Floor)");
        grid.GetTransform().Position = {0.0f, -0.5f, 0.0f};
        grid.GetTransform().Scale = {64.0f, 0.2f, 64.0f};
        grid.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 0.35f));
        grid.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
    }

    // 2. Directional Sun Warm Ambient Fill Light
    {
        Entity sunLight = CreateEntity("Sun Warm Fill Light");
        sunLight.GetTransform().Position = {6.0f, 12.0f, 6.0f};
        sunLight.AddPointLight(PointLightComponent({1.0f, 0.96f, 0.88f}, 3.2f, 45.0f, false));
    }

    std::cout << "[HELA SCENE] Clean Developer Empty Sandbox created with pristine canvas!" << std::endl;
}

void Scene::CreateFirstPersonStarterTemplate() {
    Clear();
    m_CurrentScenePath = "assets/scenes/first_person_starter.hela";
    m_IsFirstPerson = true;
    m_WeaponsEnabled = true; // Tactical FPS Arsenal Enabled: AR-7, SG-12, Pistol, Sniper
    m_TimeOfDay = 14.5f;      // Crisp, vibrant daylight
    m_FogDensity = 0.08f;     // Clear atmospheric visibility
    m_SunIntensity = 1.25f;   // Direct sunlight casting sharp cascaded shadows

    // 0. First-Person Player Character with Manny Mannequin
    {
        Entity player = CreateEntity("FirstPersonPlayer");
        if (auto* playerRec = FindRecord(player.GetID())) playerRec->IsPlayer = true;
        player.GetTransform().Position = {0.0f, 0.0f, 12.0f};
        player.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        player.AddMesh(MeshComponent("assets/models/player/ue5_manny/manny.emm", PBRMaterialType::PillarMarble));
    }

    // 1. Broad Tactical Shooting Range Floor (48m x 52m, solid walkable surface)
    {
        Entity floor = CreateEntity("Shooting Range Arena Floor");
        floor.GetTransform().Position = {0.0f, -0.2f, 0.0f};
        floor.GetTransform().Scale = {48.0f, 0.4f, 52.0f};
        floor.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 2.5f));
        floor.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
    }

    // 2. Tactical Bunkers & Sandbag/Wood Cover Obstacles
    {
        // Low cover barricade (West)
        Entity cLeft = CreateEntity("Tactical Barricade (West)");
        cLeft.GetTransform().Position = {-5.0f, 0.5f, 6.0f};
        cLeft.GetTransform().Scale = {3.6f, 1.0f, 0.8f};
        cLeft.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::TeakWood, true, 1.2f));
        cLeft.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));

        // Low cover barricade (East)
        Entity cRight = CreateEntity("Tactical Barricade (East)");
        cRight.GetTransform().Position = {5.0f, 0.5f, 6.0f};
        cRight.GetTransform().Scale = {3.6f, 1.0f, 0.8f};
        cRight.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::TeakWood, true, 1.2f));
        cRight.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));

        // Central Fortified Bunker Wall
        Entity bunker = CreateEntity("Central Fortified Bunker");
        bunker.GetTransform().Position = {0.0f, 0.6f, 0.0f};
        bunker.GetTransform().Scale = {4.8f, 1.2f, 1.2f};
        bunker.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 1.0f));
        bunker.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
    }

    // 3. Stepped Elevated Sniper Nest & Observation Lookout (West Wing)
    {
        // Tier 1 Stair Access Platform (Height 0.7m)
        Entity s1 = CreateEntity("Sniper Platform Stair (Tier 1)");
        s1.GetTransform().Position = {-14.0f, 0.35f, 4.0f};
        s1.GetTransform().Scale = {5.0f, 0.7f, 5.0f};
        s1.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 1.0f));
        s1.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));

        // Tier 2 Mid-Deck (Height 1.5m)
        Entity s2 = CreateEntity("Sniper Mid-Deck (Tier 2)");
        s2.GetTransform().Position = {-14.0f, 0.75f, -2.0f};
        s2.GetTransform().Scale = {5.0f, 1.5f, 5.0f};
        s2.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 1.0f));
        s2.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));

        // Tier 3 Elevated Sniper Tower (Height 2.4m)
        Entity tower = CreateEntity("Elevated Sniper Tower (Tier 3)");
        tower.GetTransform().Position = {-14.0f, 1.2f, -8.0f};
        tower.GetTransform().Scale = {6.0f, 2.4f, 6.0f};
        tower.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 1.5f));
        tower.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
    }

    // 4. East Wing Parkour Obstacles & Jumping Hurdles
    {
        Entity h1 = CreateEntity("Tactical Vault Hurdle (Low)");
        h1.GetTransform().Position = {12.0f, 0.35f, 4.0f};
        h1.GetTransform().Scale = {4.0f, 0.7f, 1.0f};
        h1.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::TeakWood, true, 1.0f));
        h1.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));

        Entity h2 = CreateEntity("Tactical Vault Hurdle (Mid)");
        h2.GetTransform().Position = {12.0f, 0.6f, -1.0f};
        h2.GetTransform().Scale = {4.0f, 1.2f, 1.0f};
        h2.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::TeakWood, true, 1.0f));
        h2.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));

        Entity h3 = CreateEntity("Tactical Vault Platform (High)");
        h3.GetTransform().Position = {12.0f, 0.95f, -6.0f};
        h3.GetTransform().Scale = {5.0f, 1.9f, 4.0f};
        h3.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 1.0f));
        h3.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
    }

    // 5. Interactive Practice Target Dummies (Short, Mid & Long Range)
    {
        // Close range target dummies (6m)
        Entity t1 = CreateEntity("Close Range Target Dummy (West)");
        t1.GetTransform().Position = {-3.5f, 0.0f, 2.0f};
        t1.GetTransform().Scale = {0.8f, 1.8f, 0.8f};
        t1.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::TeakWood));
        t1.AddCollider(ColliderComponent(ColliderType::Box, {0.8f, 1.8f, 0.8f}, false, true));
        t1.AddInteractive(InteractiveComponent(InteractiveType::TargetDummy, 0, "PRACTICE TARGET (CLOSE 6M)"));

        Entity t2 = CreateEntity("Close Range Target Dummy (East)");
        t2.GetTransform().Position = {3.5f, 0.0f, 2.0f};
        t2.GetTransform().Scale = {0.8f, 1.8f, 0.8f};
        t2.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::TeakWood));
        t2.AddCollider(ColliderComponent(ColliderType::Box, {0.8f, 1.8f, 0.8f}, false, true));
        t2.AddInteractive(InteractiveComponent(InteractiveType::TargetDummy, 1, "PRACTICE TARGET (CLOSE 6M)"));

        // Mid range target dummies (14m)
        Entity t3 = CreateEntity("Mid Range Target Dummy (Center)");
        t3.GetTransform().Position = {0.0f, 0.0f, -8.0f};
        t3.GetTransform().Scale = {0.8f, 1.8f, 0.8f};
        t3.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::RelicCyberGold));
        t3.AddCollider(ColliderComponent(ColliderType::Box, {0.8f, 1.8f, 0.8f}, false, true));
        t3.AddInteractive(InteractiveComponent(InteractiveType::TargetDummy, 2, "PRACTICE TARGET (MID 14M)"));

        Entity t4 = CreateEntity("Mid Range Target Dummy (West)");
        t4.GetTransform().Position = {-6.0f, 0.0f, -10.0f};
        t4.GetTransform().Scale = {0.8f, 1.8f, 0.8f};
        t4.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::TeakWood));
        t4.AddCollider(ColliderComponent(ColliderType::Box, {0.8f, 1.8f, 0.8f}, false, true));
        t4.AddInteractive(InteractiveComponent(InteractiveType::TargetDummy, 3, "PRACTICE TARGET (MID 16M)"));

        // Long range sniper target dummy (22m back wall)
        Entity t5 = CreateEntity("Long Range Sniper Target Dummy");
        t5.GetTransform().Position = {0.0f, 0.5f, -20.0f};
        t5.GetTransform().Scale = {0.9f, 1.9f, 0.9f};
        t5.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::RelicCyberGold));
        t5.AddCollider(ColliderComponent(ColliderType::Box, {0.9f, 1.9f, 0.9f}, false, true));
        t5.AddInteractive(InteractiveComponent(InteractiveType::TargetDummy, 4, "SNIPER TARGET (LONG 22M)"));

        // Sniper dummy placed atop the tower
        Entity t6 = CreateEntity("Sniper Tower Target Dummy");
        t6.GetTransform().Position = {-14.0f, 2.4f, -8.0f};
        t6.GetTransform().Scale = {0.85f, 1.85f, 0.85f};
        t6.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::TeakWood));
        t6.AddCollider(ColliderComponent(ColliderType::Box, {0.85f, 1.85f, 0.85f}, false, true));
        t6.AddInteractive(InteractiveComponent(InteractiveType::TargetDummy, 5, "ELEVATED TOWER TARGET"));
    }

    // 6. Ancient Relic Urns on Stone Pedestals (Destructible Props)
    {
        Entity ped1 = CreateEntity("Urn Pedestal (West)");
        ped1.GetTransform().Position = {-8.0f, 0.0f, 0.0f};
        ped1.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        ped1.AddMesh(MeshComponent("assets/models/statue_pedestal.obj", PBRMaterialType::PillarMarble));
        ped1.AddCollider(ColliderComponent(ColliderType::Box, {0.9f, 1.0f, 0.9f}, false, true));

        Entity urn1 = CreateEntity("Ancient Destructible Urn (West)");
        urn1.GetTransform().Position = {-8.0f, 1.0f, 0.0f};
        urn1.GetTransform().Scale = {0.9f, 0.9f, 0.9f};
        urn1.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::RelicCyberGold));
        urn1.AddCollider(ColliderComponent(ColliderType::Box, {0.7f, 1.0f, 0.7f}, false, true));

        Entity ped2 = CreateEntity("Urn Pedestal (East)");
        ped2.GetTransform().Position = {8.0f, 0.0f, 0.0f};
        ped2.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        ped2.AddMesh(MeshComponent("assets/models/statue_pedestal.obj", PBRMaterialType::PillarMarble));
        ped2.AddCollider(ColliderComponent(ColliderType::Box, {0.9f, 1.0f, 0.9f}, false, true));

        Entity urn2 = CreateEntity("Ancient Destructible Urn (East)");
        urn2.GetTransform().Position = {8.0f, 1.0f, 0.0f};
        urn2.GetTransform().Scale = {0.9f, 0.9f, 0.9f};
        urn2.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::RelicCyberGold));
        urn2.AddCollider(ColliderComponent(ColliderType::Box, {0.7f, 1.0f, 0.7f}, false, true));
    }

    // 7. Architectural Roman Archway & Classical Greek Pillars
    {
        Entity arch = CreateEntity("Spawn Grand Archway");
        arch.GetTransform().Position = {0.0f, 0.0f, 18.0f};
        arch.GetTransform().Scale = {1.2f, 1.2f, 1.2f};
        arch.AddMesh(MeshComponent("assets/models/roman_archway.obj", PBRMaterialType::PillarMarble));
        arch.AddCollider(ColliderComponent(ColliderType::Box, {4.0f, 5.0f, 1.5f}, false, true));

        const Vec3 pillarPositions[] = {
            {-20.0f, 0.0f, -22.0f},
            { 20.0f, 0.0f, -22.0f},
            {-20.0f, 0.0f,  20.0f},
            { 20.0f, 0.0f,  20.0f}
        };
        const char* pillarNames[] = {
            "Corner Pillar (NW)", "Corner Pillar (NE)",
            "Corner Pillar (SW)", "Corner Pillar (SE)"
        };
        for (int i = 0; i < 4; ++i) {
            Entity p = CreateEntity(pillarNames[i]);
            p.GetTransform().Position = pillarPositions[i];
            p.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
            p.AddMesh(MeshComponent("assets/models/greek_pillar.obj", PBRMaterialType::PillarMarble));
            p.AddCollider(ColliderComponent(ColliderType::Box, {1.4f, 5.5f, 1.4f}, false, true));
        }
    }

    // 8. Perimeter Boundary Walls
    {
        Entity wallN = CreateEntity("Boundary Wall (North)");
        wallN.GetTransform().Position = {0.0f, 2.0f, -24.5f};
        wallN.GetTransform().Scale = {46.0f, 4.4f, 1.0f};
        wallN.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 2.0f));
        wallN.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));

        Entity wallS = CreateEntity("Boundary Wall (South)");
        wallS.GetTransform().Position = {0.0f, 2.0f, 24.5f};
        wallS.GetTransform().Scale = {46.0f, 4.4f, 1.0f};
        wallS.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 2.0f));
        wallS.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));

        Entity wallW = CreateEntity("Boundary Wall (West)");
        wallW.GetTransform().Position = {-23.5f, 2.0f, 0.0f};
        wallW.GetTransform().Scale = {1.0f, 4.4f, 49.0f};
        wallW.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 2.0f));
        wallW.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));

        Entity wallE = CreateEntity("Boundary Wall (East)");
        wallE.GetTransform().Position = {23.5f, 2.0f, 0.0f};
        wallE.GetTransform().Scale = {1.0f, 4.4f, 49.0f};
        wallE.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 2.0f));
        wallE.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
    }

    // 9. Lighting
    {
        Entity light1 = CreateEntity("Shooting Range Warm Key Light");
        light1.GetTransform().Position = {6.0f, 10.0f, 8.0f};
        light1.AddPointLight(PointLightComponent({1.0f, 0.95f, 0.82f}, 4.5f, 45.0f, false));

        Entity light2 = CreateEntity("Target Range Accent Light");
        light2.GetTransform().Position = {0.0f, 6.0f, -12.0f};
        light2.AddPointLight(PointLightComponent({0.70f, 0.85f, 1.0f}, 3.0f, 35.0f, false));
    }

    std::cout << "[HELA TEMPLATE] First Person Shooter Training Arena generated with Manny ("
              << GetEntities().size() << " actors, PBR physics shooting range)." << std::endl;
}

void Scene::CreateStudioShowcaseRoomLevel() {
    Clear();
    m_CurrentScenePath = "assets/scenes/studio_showcase.hela";

    // =========================================================================
    // 1. ARCHITECTURAL ROOM ENVELOPE (14m x 16m x 4.6m)
    // =========================================================================
    // Polished Teak Hardwood Parquet Floor (Solid walkable surface at Y=0.0)
    {
        Entity floor = CreateEntity("Showcase Polished Parquet Floor");
        floor.GetTransform().Position = {0.0f, -0.2f, 0.0f};
        floor.GetTransform().Scale = {14.0f, 0.4f, 16.0f};
        floor.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::TeakWood, true, 3.5f));
        floor.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
    }

    // Architectural Coffered Ceiling
    {
        Entity ceiling = CreateEntity("Showcase Coffered Ceiling");
        ceiling.GetTransform().Position = {0.0f, 4.6f, 0.0f};
        ceiling.GetTransform().Scale = {14.0f, 0.4f, 16.0f};
        ceiling.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 2.0f));
        ceiling.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
    }

    // North Feature Wall (Accent Marble Display Panel)
    {
        Entity nWall = CreateEntity("North Architecture Feature Wall");
        nWall.GetTransform().Position = {0.0f, 2.2f, -8.0f};
        nWall.GetTransform().Scale = {14.0f, 4.4f, 0.4f};
        nWall.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 1.5f));
        nWall.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
    }

    // South Entrance Wall (Solid Architectural Perimeter)
    {
        Entity sWall = CreateEntity("South Architecture Gallery Wall");
        sWall.GetTransform().Position = {0.0f, 2.2f, 8.0f};
        sWall.GetTransform().Scale = {14.0f, 4.4f, 0.4f};
        sWall.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 1.5f));
        sWall.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));

        // Classical Entrance Flanking Columns
        Entity colL = CreateEntity("Entrance Column (West)");
        colL.GetTransform().Position = {-2.2f, 0.0f, 7.6f};
        colL.GetTransform().Scale = {0.95f, 0.95f, 0.95f};
        colL.AddMesh(MeshComponent("assets/models/greek_pillar.obj", PBRMaterialType::PillarMarble));
        colL.AddCollider(ColliderComponent(ColliderType::Box, {0.9f, 4.4f, 0.9f}, false, true));

        Entity colR = CreateEntity("Entrance Column (East)");
        colR.GetTransform().Position = {2.2f, 0.0f, 7.6f};
        colR.GetTransform().Scale = {0.95f, 0.95f, 0.95f};
        colR.AddMesh(MeshComponent("assets/models/greek_pillar.obj", PBRMaterialType::PillarMarble));
        colR.AddCollider(ColliderComponent(ColliderType::Box, {0.9f, 4.4f, 0.9f}, false, true));
    }

    // West Gallery Wall (Library & Study Space)
    {
        Entity wWall = CreateEntity("West Gallery Stone Wall");
        wWall.GetTransform().Position = {-7.0f, 2.2f, 0.0f};
        wWall.GetTransform().Scale = {0.4f, 4.4f, 16.0f};
        wWall.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 2.0f));
        wWall.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
    }

    // East Gallery Wall (Architectural Marble Perimeter)
    {
        Entity eWall = CreateEntity("East Architecture Gallery Wall");
        eWall.GetTransform().Position = {7.0f, 2.2f, 0.0f};
        eWall.GetTransform().Scale = {0.4f, 4.4f, 16.0f};
        eWall.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 2.0f));
        eWall.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));

        // Decorative Architectural Flanking Columns
        Entity eColN = CreateEntity("East Gallery Column (North)");
        eColN.GetTransform().Position = {6.6f, 0.0f, -3.2f};
        eColN.GetTransform().Scale = {0.85f, 0.85f, 0.85f};
        eColN.AddMesh(MeshComponent("assets/models/greek_pillar.obj", PBRMaterialType::PillarMarble));
        eColN.AddCollider(ColliderComponent(ColliderType::Box, {0.9f, 4.4f, 0.9f}, false, true));

        Entity eColS = CreateEntity("East Gallery Column (South)");
        eColS.GetTransform().Position = {6.6f, 0.0f, 3.2f};
        eColS.GetTransform().Scale = {0.85f, 0.85f, 0.85f};
        eColS.AddMesh(MeshComponent("assets/models/greek_pillar.obj", PBRMaterialType::PillarMarble));
        eColS.AddCollider(ColliderComponent(ColliderType::Box, {0.9f, 4.4f, 0.9f}, false, true));
    }

    // =========================================================================
    // 2. CENTRAL SHOWCASE DAIS & MASTERPIECE ARTIFACTS
    // =========================================================================
    {
        // Central Altar Pedestal
        Entity dais = CreateEntity("Central Showcase Marble Pedestal");
        dais.GetTransform().Position = {0.0f, 0.0f, -4.8f};
        dais.GetTransform().Scale = {1.35f, 1.0f, 1.35f};
        dais.AddMesh(MeshComponent("assets/models/statue_pedestal.obj", PBRMaterialType::PillarMarble));
        dais.AddCollider(ColliderComponent(ColliderType::Box, {1.1f, 1.0f, 1.1f}, false, true));

        // Showcase Centerpiece: Ancient Urn in Radiant Cyber Gold
        Entity artifact = CreateEntity("Masterpiece Ancient Amphora");
        artifact.GetTransform().Position = {0.0f, 0.92f, -4.8f};
        artifact.GetTransform().Scale = {1.15f, 1.15f, 1.15f};
        artifact.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::RelicCyberGold));
        artifact.AddInteractive(InteractiveComponent(InteractiveType::DestructibleUrn, 0, true, 80.0f));

        // Twin Classical Greek Flanking Pillars
        Entity colNW = CreateEntity("Showcase Alcove Column (West)");
        colNW.GetTransform().Position = {-3.2f, 0.0f, -5.2f};
        colNW.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        colNW.AddMesh(MeshComponent("assets/models/greek_pillar.obj", PBRMaterialType::PillarMarble));
        colNW.AddCollider(ColliderComponent(ColliderType::Box, {0.9f, 4.4f, 0.9f}, false, true));

        Entity colNE = CreateEntity("Showcase Alcove Column (East)");
        colNE.GetTransform().Position = {3.2f, 0.0f, -5.2f};
        colNE.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        colNE.AddMesh(MeshComponent("assets/models/greek_pillar.obj", PBRMaterialType::PillarMarble));
        colNE.AddCollider(ColliderComponent(ColliderType::Box, {0.9f, 4.4f, 0.9f}, false, true));
    }

    // =========================================================================
    // 3. LIVING LOUNGE & ARCHITECTURAL FURNITURE
    // =========================================================================
    {
        // Low Wooden Coffee Table
        Entity coffeeTable = CreateEntity("Showcase Teak Wood Coffee Table");
        coffeeTable.GetTransform().Position = {0.0f, 0.0f, -0.6f};
        coffeeTable.GetTransform().Scale = {1.25f, 1.25f, 1.25f};
        coffeeTable.AddMesh(MeshComponent("assets/models/polyhaven/WoodenTable_01/WoodenTable_01_1k.gltf", PBRMaterialType::TeakWood));
        coffeeTable.AddCollider(ColliderComponent(ColliderType::Box, {1.2f, 0.55f, 0.75f}, false, true));

        // Tabletop Props: Handcrafted Chess Set
        Entity chess = CreateEntity("Handcrafted Wooden Chess Set");
        chess.GetTransform().Position = {-0.32f, 0.62f, -0.6f};
        chess.GetTransform().Rotation = {0.0f, 15.0f, 0.0f};
        chess.GetTransform().Scale = {0.95f, 0.95f, 0.95f};
        chess.AddMesh(MeshComponent("assets/models/polyhaven/chess_set/chess_set_1k.gltf", PBRMaterialType::TeakWood));

        // Tabletop Props: Brass Goblets
        Entity goblets = CreateEntity("Gilded Brass Goblets");
        goblets.GetTransform().Position = {0.38f, 0.62f, -0.52f};
        goblets.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        goblets.AddMesh(MeshComponent("assets/models/polyhaven/brass_goblets/brass_goblets_1k.gltf", PBRMaterialType::RelicCyberGold));

        // Tabletop Props: Antique Ceramic Vase with Floral Accents
        Entity vase = CreateEntity("Antique Ceramic Floral Vase");
        vase.GetTransform().Position = {0.0f, 0.62f, -0.7f};
        vase.GetTransform().Scale = {0.9f, 0.9f, 0.9f};
        vase.AddMesh(MeshComponent("assets/models/polyhaven/antique_ceramic_vase_01/antique_ceramic_vase_01_1k.gltf", PBRMaterialType::PillarMarble));

        // Luxurious Velvet Armchair
        Entity armchair = CreateEntity("Luxurious Lounge Armchair");
        armchair.GetTransform().Position = {-2.0f, 0.0f, -0.6f};
        armchair.GetTransform().Rotation = {0.0f, 65.0f, 0.0f};
        armchair.GetTransform().Scale = {1.15f, 1.15f, 1.15f};
        armchair.AddMesh(MeshComponent("assets/models/polyhaven/ArmChair_01/ArmChair_01_1k.gltf", PBRMaterialType::TeakWood));
        armchair.AddCollider(ColliderComponent(ColliderType::Box, {0.9f, 0.85f, 0.9f}, false, true));

        // Round Solid Wood Dining / Study Table
        Entity roundTable = CreateEntity("Solid Oak Round Table");
        roundTable.GetTransform().Position = {2.2f, 0.0f, -0.6f};
        roundTable.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
        roundTable.AddMesh(MeshComponent("assets/models/polyhaven/WoodenTable_03/WoodenTable_03_1k.gltf", PBRMaterialType::TeakWood));
        roundTable.AddCollider(ColliderComponent(ColliderType::Box, {1.2f, 0.85f, 1.2f}, false, true));
    }

    // =========================================================================
    // 4. WEST WALL: COLLECTOR'S GALLERY & STUDY CONSOLE
    // =========================================================================
    {
        // Antique Rosewood Chinese Cabinet
        Entity cabinet = CreateEntity("Antique Rosewood Chinese Cabinet");
        cabinet.GetTransform().Position = {-6.2f, 0.0f, 1.2f};
        cabinet.GetTransform().Rotation = {0.0f, 90.0f, 0.0f};
        cabinet.GetTransform().Scale = {1.15f, 1.15f, 1.15f};
        cabinet.AddMesh(MeshComponent("assets/models/polyhaven/chinese_cabinet/chinese_cabinet_1k.gltf", PBRMaterialType::TeakWood));
        cabinet.AddCollider(ColliderComponent(ColliderType::Box, {0.85f, 1.8f, 1.4f}, false, true));

        // Wooden Bookshelf Display
        Entity shelf = CreateEntity("Antique Wooden Bookshelf");
        shelf.GetTransform().Position = {-6.2f, 0.0f, -2.8f};
        shelf.GetTransform().Rotation = {0.0f, 90.0f, 0.0f};
        shelf.GetTransform().Scale = {1.15f, 1.15f, 1.15f};
        shelf.AddMesh(MeshComponent("assets/models/polyhaven/Shelf_01/Shelf_01_1k.gltf", PBRMaterialType::TeakWood));
        shelf.AddCollider(ColliderComponent(ColliderType::Box, {0.85f, 2.0f, 1.4f}, false, true));

        // Classic Console Table
        Entity console = CreateEntity("Classical Carved Console Table");
        console.GetTransform().Position = {-6.2f, 0.0f, 4.4f};
        console.GetTransform().Rotation = {0.0f, 90.0f, 0.0f};
        console.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
        console.AddMesh(MeshComponent("assets/models/polyhaven/ClassicConsole_01/ClassicConsole_01_1k.gltf", PBRMaterialType::TeakWood));
        console.AddCollider(ColliderComponent(ColliderType::Box, {0.75f, 0.9f, 1.3f}, false, true));

        // Vintage Camera & Instrument on Console
        Entity cameraProp = CreateEntity("Vintage 35mm Collector Camera");
        cameraProp.GetTransform().Position = {-6.0f, 0.92f, 4.1f};
        cameraProp.GetTransform().Rotation = {0.0f, 120.0f, 0.0f};
        cameraProp.GetTransform().Scale = {1.2f, 1.2f, 1.2f};
        cameraProp.AddMesh(MeshComponent("assets/models/polyhaven/Camera_01/Camera_01_1k.gltf", PBRMaterialType::FloorCobblestone));

        Entity ukulele = CreateEntity("Acoustic Wooden Ukulele");
        ukulele.GetTransform().Position = {-6.0f, 0.95f, 4.7f};
        ukulele.GetTransform().Rotation = {12.0f, 85.0f, -25.0f};
        ukulele.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
        ukulele.AddMesh(MeshComponent("assets/models/polyhaven/Ukulele_01/Ukulele_01_1k.gltf", PBRMaterialType::TeakWood));
    }

    // =========================================================================
    // 5. EAST WALL: SCENIC BOTANICAL WINDOW CORNER & PROPS
    // =========================================================================
    {
        // Potted Calathea Tropical Plant
        Entity plant1 = CreateEntity("Potted Calathea Orbifolia");
        plant1.GetTransform().Position = {5.8f, 0.0f, -2.4f};
        plant1.GetTransform().Scale = {1.25f, 1.25f, 1.25f};
        plant1.AddMesh(MeshComponent("assets/models/polyhaven/calathea_orbifolia_01/calathea_orbifolia_01_1k.gltf", PBRMaterialType::TeakWood));

        // Potted Anthurium Flower Plant
        Entity plant2 = CreateEntity("Potted Anthurium Botany");
        plant2.GetTransform().Position = {5.8f, 0.0f, 2.4f};
        plant2.GetTransform().Scale = {1.25f, 1.25f, 1.25f};
        plant2.AddMesh(MeshComponent("assets/models/polyhaven/anthurium_botany_01/anthurium_botany_01_1k.gltf", PBRMaterialType::TeakWood));

        // Rustic Supply Barrels in the South-West Corner
        Entity barrel1 = CreateEntity("Weathered Oak Wine Barrel 1");
        barrel1.GetTransform().Position = {-5.0f, 0.0f, 6.2f};
        barrel1.GetTransform().Scale = {1.05f, 1.05f, 1.05f};
        barrel1.AddMesh(MeshComponent("assets/models/polyhaven/Barrel_01/Barrel_01_1k.gltf", PBRMaterialType::TeakWood));
        barrel1.AddCollider(ColliderComponent(ColliderType::Box, {0.85f, 1.05f, 0.85f}, false, true));

        Entity barrel2 = CreateEntity("Weathered Oak Wine Barrel 2");
        barrel2.GetTransform().Position = {-4.0f, 0.0f, 6.4f};
        barrel2.GetTransform().Scale = {0.95f, 0.95f, 0.95f};
        barrel2.AddMesh(MeshComponent("assets/models/polyhaven/Barrel_01/Barrel_01_1k.gltf", PBRMaterialType::TeakWood));
        barrel2.AddCollider(ColliderComponent(ColliderType::Box, {0.8f, 0.95f, 0.8f}, false, true));

        // Practice Combat Target Dummy for movement & punch locomotion testing
        Entity dummy = CreateEntity("Showcase Practice Target Dummy");
        dummy.GetTransform().Position = {-3.0f, 0.0f, 3.8f};
        dummy.GetTransform().Rotation = {0.0f, 35.0f, 0.0f};
        dummy.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
        dummy.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::TeakWood));
        dummy.AddInteractive(InteractiveComponent(InteractiveType::TargetDummy, 0, true, 1000.0f));
        dummy.AddCollider(ColliderComponent(ColliderType::Box, {0.65f, 1.85f, 0.65f}, false, true));
    }

    // =========================================================================
    // 6. REAL-TIME ILLUMINATION & DYNAMIC LIGHTING
    // =========================================================================
    {
        // 1. Center Suspended Ornate Chandelier (Radiant warm ambient illumination)
        Entity chandelier = CreateEntity("Suspended Wrought Iron Chandelier");
        chandelier.GetTransform().Position = {0.0f, 4.0f, -0.6f};
        chandelier.GetTransform().Scale = {1.2f, 1.2f, 1.2f};
        chandelier.AddMesh(MeshComponent("assets/models/polyhaven/Chandelier_03/Chandelier_03_1k.gltf", PBRMaterialType::RelicCyberGold));
        chandelier.AddPointLight(PointLightComponent({1.0f, 0.88f, 0.65f}, 3.6f, 16.0f, false));

        // 2. North Masterpiece Alcove Spotlight
        Entity alcoveLight = CreateEntity("Masterpiece Alcove Focus Light");
        alcoveLight.GetTransform().Position = {0.0f, 2.8f, -4.6f};
        alcoveLight.AddPointLight(PointLightComponent({0.90f, 0.95f, 1.0f}, 2.8f, 8.5f, false));

        // 3. East Gallery Wall Sconce
        Entity eastWallLamp = CreateEntity("East Gallery Wall Lamp");
        eastWallLamp.GetTransform().Position = {6.7f, 2.5f, 0.0f};
        eastWallLamp.GetTransform().Scale = {1.6f, 1.6f, 1.6f};
        eastWallLamp.AddMesh(MeshComponent("assets/models/polyhaven/industrial_wall_lamp/industrial_wall_lamp_1k.gltf", PBRMaterialType::FloorCobblestone));
        eastWallLamp.AddPointLight(PointLightComponent({1.0f, 0.75f, 0.40f}, 2.4f, 8.5f, false));

        // 4. West Wall Industrial Cast Iron Lamp
        Entity wallLamp = CreateEntity("West Gallery Wall Lamp");
        wallLamp.GetTransform().Position = {-6.7f, 2.5f, 0.0f};
        wallLamp.GetTransform().Scale = {1.6f, 1.6f, 1.6f};
        wallLamp.AddMesh(MeshComponent("assets/models/polyhaven/industrial_wall_lamp/industrial_wall_lamp_1k.gltf", PBRMaterialType::FloorCobblestone));
        wallLamp.AddPointLight(PointLightComponent({1.0f, 0.65f, 0.25f}, 2.4f, 8.5f, false));

        // 5. Hurricane Lantern with Cozy Flickering Warm Flame
        Entity lantern = CreateEntity("Hurricane Flame Lantern");
        lantern.GetTransform().Position = {2.2f, 0.88f, -0.6f};
        lantern.GetTransform().Scale = {1.8f, 1.8f, 1.8f};
        lantern.AddMesh(MeshComponent("assets/models/polyhaven/Lantern_01/Lantern_01_1k.gltf", PBRMaterialType::RelicCyberGold));
        lantern.AddPointLight(PointLightComponent({1.0f, 0.58f, 0.16f}, 2.5f, 8.0f, true, 8.5f));
    }

    m_State = SceneState::Edit;
    std::cout << "[HELA TEMPLATE] Unreal Engine Style Studio Showcase Room Level Generated with High-Fidelity PBR & Colliders!" << std::endl;
}

void Scene::CreateThirdPersonStarterTemplate() {
    Clear();
    m_CurrentScenePath = "assets/scenes/third_person_starter.hela";
    m_WeaponsEnabled = false;
    m_TimeOfDay = 16.8f;      // Warm late afternoon / golden hour
    m_FogDensity = 0.15f;     // Crisp arena atmospheric haze
    m_SunIntensity = 1.15f;   // Direct vibrant sunlight

    // 0. Third-Person Player Character Entity (Pure ECS Entity representation)
    {
        Entity player = CreateEntity("ThirdPersonPlayer");
        if (auto* playerRec = FindRecord(player.GetID())) playerRec->IsPlayer = true;
        player.GetTransform().Position = {0.0f, 0.0f, 0.0f};
        player.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        player.AddMesh(MeshComponent("assets/models/player/ue5_manny/manny.emm", PBRMaterialType::PillarMarble));
    }

    // 1. Broad Arena Platform Floor (48m x 48m, solid walkable surface)
    {
        Entity floor = CreateEntity("Arena Stone Courtyard Floor");
        floor.GetTransform().Position = {0.0f, -0.2f, 0.0f};
        floor.GetTransform().Scale = {48.0f, 0.4f, 48.0f};
        floor.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 2.5f));
        floor.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
    }

    // 2. Stepped Parkour Platforms (Test Jumping, Gravity & Locomotion)
    // Tier 1 Platform (0.6m height)
    {
        Entity t1 = CreateEntity("Stepped Platform (Tier 1)");
        t1.GetTransform().Position = {8.0f, 0.3f, -8.0f};
        t1.GetTransform().Scale = {8.0f, 0.6f, 8.0f};
        t1.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 1.5f));
        t1.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
    }

    // Tier 2 Platform (1.4m height)
    {
        Entity t2 = CreateEntity("Stepped Platform (Tier 2)");
        t2.GetTransform().Position = {16.0f, 0.7f, -8.0f};
        t2.GetTransform().Scale = {8.0f, 1.4f, 8.0f};
        t2.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 1.5f));
        t2.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
    }

    // Tier 3 Observation Lookout (2.2m height)
    {
        Entity t3 = CreateEntity("Observation Lookout (Tier 3)");
        t3.GetTransform().Position = {16.0f, 1.1f, 0.0f};
        t3.GetTransform().Scale = {8.0f, 2.2f, 8.0f};
        t3.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 1.5f));
        t3.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
    }

    // 3. Smooth Incline Walkway Ramp (Test Slope Walking & Locomotion)
    {
        Entity ramp = CreateEntity("Incline Walkway Ramp");
        ramp.GetTransform().Position = {0.0f, 0.25f, -8.0f};
        ramp.GetTransform().Scale = {8.0f, 0.5f, 6.0f};
        ramp.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::TeakWood, true, 2.0f));
        ramp.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
    }

    // 4. Hurdle Obstacle Blocks (Parkour Jumping Series)
    {
        Entity h1 = CreateEntity("Parkour Hurdle (Low)");
        h1.GetTransform().Position = {-8.0f, 0.25f, -4.0f};
        h1.GetTransform().Scale = {4.0f, 0.5f, 1.0f};
        h1.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::TeakWood, true, 1.0f));
        h1.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));

        Entity h2 = CreateEntity("Parkour Hurdle (Medium)");
        h2.GetTransform().Position = {-8.0f, 0.45f, 0.0f};
        h2.GetTransform().Scale = {4.0f, 0.9f, 1.0f};
        h2.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::TeakWood, true, 1.0f));
        h2.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));

        Entity h3 = CreateEntity("Parkour Hurdle (High)");
        h3.GetTransform().Position = {-8.0f, 0.65f, 4.0f};
        h3.GetTransform().Scale = {4.0f, 1.3f, 1.0f};
        h3.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::TeakWood, true, 1.0f));
        h3.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
    }

    // 5. Classical Architectural Columns for Spatial Reference & Scale
    {
        Entity colNW = CreateEntity("Architectural Pillar (NW)");
        colNW.GetTransform().Position = {-16.0f, 0.0f, -16.0f};
        colNW.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        colNW.AddMesh(MeshComponent("assets/models/greek_pillar.obj", PBRMaterialType::PillarMarble));
        colNW.AddCollider(ColliderComponent(ColliderType::Box, {1.2f, 5.0f, 1.2f}, false, true));

        Entity colNE = CreateEntity("Architectural Pillar (NE)");
        colNE.GetTransform().Position = {16.0f, 0.0f, -16.0f};
        colNE.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        colNE.AddMesh(MeshComponent("assets/models/greek_pillar.obj", PBRMaterialType::PillarMarble));
        colNE.AddCollider(ColliderComponent(ColliderType::Box, {1.2f, 5.0f, 1.2f}, false, true));

        Entity colSW = CreateEntity("Architectural Pillar (SW)");
        colSW.GetTransform().Position = {-16.0f, 0.0f, 16.0f};
        colSW.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        colSW.AddMesh(MeshComponent("assets/models/greek_pillar.obj", PBRMaterialType::PillarMarble));
        colSW.AddCollider(ColliderComponent(ColliderType::Box, {1.2f, 5.0f, 1.2f}, false, true));

        Entity colSE = CreateEntity("Architectural Pillar (SE)");
        colSE.GetTransform().Position = {16.0f, 0.0f, 16.0f};
        colSE.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        colSE.AddMesh(MeshComponent("assets/models/greek_pillar.obj", PBRMaterialType::PillarMarble));
        colSE.AddCollider(ColliderComponent(ColliderType::Box, {1.2f, 5.0f, 1.2f}, false, true));
    }

    // 6. Interactive Combat Practice Target Dummies
    {
        Entity dummyA = CreateEntity("Training Target Dummy A");
        dummyA.GetTransform().Position = {-3.5f, 0.0f, -4.5f};
        dummyA.GetTransform().Scale = {0.8f, 1.8f, 0.8f};
        dummyA.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::RelicCyberGold, false));
        dummyA.AddCollider(ColliderComponent(ColliderType::Box, {0.8f, 1.8f, 0.8f}, false, true));
        dummyA.AddInteractive(InteractiveComponent(InteractiveType::TargetDummy, 0, "ATTACK TO PRACTICE COMBAT"));

        Entity dummyB = CreateEntity("Training Target Dummy B");
        dummyB.GetTransform().Position = {3.5f, 0.0f, -4.5f};
        dummyB.GetTransform().Scale = {0.8f, 1.8f, 0.8f};
        dummyB.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::RelicCyberGold, false));
        dummyB.AddCollider(ColliderComponent(ColliderType::Box, {0.8f, 1.8f, 0.8f}, false, true));
        dummyB.AddInteractive(InteractiveComponent(InteractiveType::TargetDummy, 1, "ATTACK TO PRACTICE COMBAT"));
    }

    // 7. Dynamic Atmosphere & Lighting Point Lights
    {
        Entity light1 = CreateEntity("Courtyard Torch Light (West)");
        light1.GetTransform().Position = {-6.0f, 1.8f, -6.0f};
        light1.AddPointLight(PointLightComponent({1.0f, 0.65f, 0.25f}, 2.5f, 14.0f, true, 8.0f));

        Entity light2 = CreateEntity("Courtyard Torch Light (East)");
        light2.GetTransform().Position = {6.0f, 1.8f, -6.0f};
        light2.AddPointLight(PointLightComponent({1.0f, 0.65f, 0.25f}, 2.5f, 14.0f, true, 7.5f));

        Entity light3 = CreateEntity("Platform Accent Light");
        light3.GetTransform().Position = {16.0f, 3.2f, 0.0f};
        light3.AddPointLight(PointLightComponent({0.35f, 0.75f, 1.0f}, 3.0f, 16.0f, false));
    }

    m_State = SceneState::Play;
    std::cout << "[HELA] Professional Third-Person Starter Arena Level Generated successfully!" << std::endl;
}

void Scene::CreateMonolithSanctuaryScene() {
    Clear();
    m_CurrentScenePath = "assets/scenes/monolith_sanctuary.hela";

    // 1. Broad Sanctuary Floor
    {
        Entity floor = CreateEntity("Sanctuary Obsidian Platform");
        floor.GetTransform().Position = {0.0f, -0.6f, 0.0f};
        floor.GetTransform().Scale = {32.0f, 0.2f, 32.0f};
        floor.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 0.5f));
    }

    // 2. Stepped Altar
    {
        Entity altar = CreateEntity("Sanctuary Altar");
        altar.GetTransform().Position = {0.0f, -0.2f, 0.0f};
        altar.GetTransform().Scale = {8.0f, 0.4f, 8.0f};
        altar.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));
    }

    // 3. 4 Monolith Crystal Obelisks surrounding the Altar
    Vec3 obeliskPositions[] = {
        {-5.0f, -0.2f, -5.0f},
        { 5.0f, -0.2f, -5.0f},
        {-5.0f, -0.2f,  5.0f},
        { 5.0f, -0.2f,  5.0f}
    };
    for (int i = 0; i < 4; ++i) {
        Entity ob = CreateEntity("Crystal Monolith Obelisk " + std::to_string(i + 1));
        ob.GetTransform().Position = obeliskPositions[i];
        ob.GetTransform().Scale = {1.2f, 1.2f, 1.2f};
        ob.AddMesh(MeshComponent("assets/models/crystal_obelisk.obj", PBRMaterialType::PillarMarble));
    }

    // 4. Legendary Arcane Blade floating in Center
    {
        Entity blade = CreateEntity("Excalibur Arcane Greatsword");
        blade.GetTransform().Position = {0.0f, 1.3f, 0.0f};
        blade.GetTransform().Scale = {1.4f, 1.4f, 1.4f};
        blade.GetTransform().Rotation = {20.0f, 45.0f, 0.0f};
        auto m = MeshComponent("assets/models/arcane_blade.obj", PBRMaterialType::RelicCyberGold);
        m.Emissive = 3.0f;
        blade.AddMesh(m);
        blade.AddPointLight(PointLightComponent({0.2f, 0.85f, 1.0f}, 3.5f, 14.0f, false));
    }

    // 5. Ancient Greek Amphoras (Destructible Props)
    {
        Entity urn1 = CreateEntity("Ceremonial Amphora West");
        urn1.GetTransform().Position = {-2.5f, -0.0f, 0.0f};
        urn1.GetTransform().Scale = {0.9f, 0.9f, 0.9f};
        urn1.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::TeakWood));
        urn1.AddInteractive(InteractiveComponent(InteractiveType::DestructibleUrn, 0, true, 40.0f));

        Entity urn2 = CreateEntity("Ceremonial Amphora East");
        urn2.GetTransform().Position = {2.5f, -0.0f, 0.0f};
        urn2.GetTransform().Scale = {0.9f, 0.9f, 0.9f};
        urn2.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::TeakWood));
        urn2.AddInteractive(InteractiveComponent(InteractiveType::DestructibleUrn, 1, true, 40.0f));

        Entity dummy = CreateEntity("Monolith Training Target Dummy");
        dummy.GetTransform().Position = {0.0f, -0.2f, 4.5f};
        dummy.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        dummy.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::PillarMarble));
        dummy.AddInteractive(InteractiveComponent(InteractiveType::TargetDummy, 0, true, 1000.0f));
    }

    std::cout << "[HELA SCENE] Monolith Sanctuary Scene created!" << std::endl;
}

void Scene::OnUpdate(float deltaTime, const Camera3D& camera) {
    m_GlobalRotation += deltaTime * 40.0f;
    m_FlameFlickerTimer += deltaTime * 8.0f;

    // Handle Relic Levitation / Companion Orbit
    if (m_RelicCarried) {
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

    // Update in-game runtime UI canvases
    if (m_HUDCanvasEnabled) {
        m_HUDCanvas.Update(deltaTime);
    }
    for (auto& entity : m_Entities) {
        if (entity.Tag.Active && entity.HasUICanvas && entity.UICanvasComp.Enabled) {
            entity.UICanvasComp.Canvas.Update(deltaTime);
        }
    }

    // Update entity dynamic transforms
    for (auto& entity : m_Entities) {
        if (!entity.Tag.Active) continue;

        if (entity.HasRigidBody && entity.RigidBody.LinearVelocity.LengthSquared() > 1e-6f) {
            entity.Transform.Position = entity.Transform.Position + entity.RigidBody.LinearVelocity * deltaTime;
        }

        // An attached Lua script takes over from the built-in C++ behaviour below.
        if (entity.HasInteractive && !entity.HasScript) {
            if (entity.Interactive.Type == InteractiveType::CyberRelic) {
                entity.Transform.Position = m_RelicOrbitPos;
                entity.Transform.Rotation.y = m_GlobalRotation * (m_RelicCarried ? 1.8f : 1.0f);
                entity.Transform.Rotation.x = m_GlobalRotation * 0.5f;
                float scale = m_RelicCarried ? 0.75f : 1.25f;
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

                    // Evaluate pose for socket calculations
                    AnimPose pose;
                    if (model->SampleAnimationPose(entity.SkeletalMesh.ActiveClipIndex, entity.SkeletalMesh.CurrentTime, entity.SkeletalMesh.Loop, pose)) {
                        model->ApplyAnimationPose(pose);
                    }

                    // Bone Socket Attachment: glue child actor to target bone
                    if (entity.SkeletalMesh.AttachedChildID != 0 && !entity.SkeletalMesh.SocketBoneName.empty()) {
                        EntityRecord* childRec = FindRecord(entity.SkeletalMesh.AttachedChildID);
                        if (childRec && childRec->ID != entity.ID) {
                            Mat4 boneMat = Mat4::Identity();
                            if (model->GetBoneTransform(entity.SkeletalMesh.SocketBoneName, boneMat)) {
                                Mat4 parentWorld = entity.Transform.GetTransform();
                                Mat4 socketOffset = Mat4::Translation(entity.SkeletalMesh.SocketOffsetPos) *
                                                    Mat4::RotateY(ToRadians(entity.SkeletalMesh.SocketOffsetRot.y)) *
                                                    Mat4::RotateX(ToRadians(entity.SkeletalMesh.SocketOffsetRot.x)) *
                                                    Mat4::RotateZ(ToRadians(entity.SkeletalMesh.SocketOffsetRot.z)) *
                                                    Mat4::Scale(entity.SkeletalMesh.SocketOffsetScale);
                                Mat4 finalSocketMat = parentWorld * boneMat * socketOffset;
                                childRec->Transform.Position = { finalSocketMat.m[12], finalSocketMat.m[13], finalSocketMat.m[14] };
                            }
                        }
                    }
                }
            }
        }
    }
}

void Scene::CreateActionRPGTemplate() {
    Clear();
    m_CurrentScenePath = "assets/scenes/action_rpg_template.hela";
    m_Objective = "OBJECTIVE 1  //  Claim Excalibur at the central altar";
    SetNotification("Find the glowing sword at the central altar.", 7.0f);

    // 1. Grand Colosseum Stone Arena Ground
    {
        Entity arena = CreateEntity("Colosseum Stone Arena Platform");
        arena.GetTransform().Position = {0.0f, -0.49f, 0.0f};
        arena.GetTransform().Scale = {36.0f, 0.4f, 36.0f};
        arena.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, false, 4.0f));
        arena.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
    }

    // 2. Central Ceremonial Altar Plinth & Dais
    {
        Entity dais = CreateEntity("Ceremonial Dais Plinth");
        dais.GetTransform().Position = {0.0f, -0.28f, 0.0f};
        dais.GetTransform().Scale = {2.4f, 0.45f, 2.4f};
        dais.AddMesh(MeshComponent("assets/models/statue_pedestal.obj", PBRMaterialType::PillarMarble));
        dais.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));

        Entity altar = CreateEntity("Grand Ceremonial Temple Altar");
        altar.GetTransform().Position = {0.0f, 0.16f, 0.0f};
        altar.GetTransform().Scale = {1.6f, 1.4f, 1.6f};
        altar.AddMesh(MeshComponent("assets/models/temple_altar.obj", PBRMaterialType::PillarMarble));
        altar.AddCollider(ColliderComponent(ColliderType::Box, {1.1f, 1.1f, 1.1f}, false));

        Entity blade = CreateEntity("Excalibur Arcane Battleblade");
        blade.GetTransform().Position = {0.0f, 1.25f, 0.0f};
        blade.GetTransform().Rotation = {15.0f, 45.0f, 0.0f};
        blade.GetTransform().Scale = {1.35f, 1.35f, 1.35f};
        auto bMesh = MeshComponent("assets/models/arcane_blade.obj", PBRMaterialType::RelicCyberGold);
        bMesh.Emissive = 3.5f;
        blade.AddMesh(bMesh);
        blade.AddPointLight(PointLightComponent({0.2f, 0.85f, 1.0f}, 4.2f, 15.0f, false));
    }

    // 3. 4 Colosseum Perimeter Defensive Walls
    {
        Entity northWall = CreateEntity("North Colosseum Fortress Wall");
        northWall.GetTransform().Position = {0.0f, -0.5f, -16.5f};
        northWall.GetTransform().Rotation = {0.0f, 0.0f, 0.0f};
        northWall.GetTransform().Scale = {2.2f, 1.2f, 1.2f};
        northWall.AddMesh(MeshComponent("assets/models/ruined_wall.obj", PBRMaterialType::PillarMarble));
        northWall.AddCollider(ColliderComponent(ColliderType::Box, {3.2f, 1.8f, 0.8f}, false));

        Entity southWall = CreateEntity("South Colosseum Fortress Wall");
        southWall.GetTransform().Position = {0.0f, -0.5f, 16.5f};
        southWall.GetTransform().Rotation = {0.0f, 180.0f, 0.0f};
        southWall.GetTransform().Scale = {2.2f, 1.2f, 1.2f};
        southWall.AddMesh(MeshComponent("assets/models/ruined_wall.obj", PBRMaterialType::PillarMarble));
        southWall.AddCollider(ColliderComponent(ColliderType::Box, {3.2f, 1.8f, 0.8f}, false));

        Entity eastWall = CreateEntity("East Colosseum Fortress Wall");
        eastWall.GetTransform().Position = {16.5f, -0.5f, 0.0f};
        eastWall.GetTransform().Rotation = {0.0f, 90.0f, 0.0f};
        eastWall.GetTransform().Scale = {2.2f, 1.2f, 1.2f};
        eastWall.AddMesh(MeshComponent("assets/models/ruined_wall.obj", PBRMaterialType::PillarMarble));
        eastWall.AddCollider(ColliderComponent(ColliderType::Box, {3.2f, 1.8f, 0.8f}, false));

        Entity westWall = CreateEntity("West Colosseum Fortress Wall");
        westWall.GetTransform().Position = {-16.5f, -0.5f, 0.0f};
        westWall.GetTransform().Rotation = {0.0f, -90.0f, 0.0f};
        westWall.GetTransform().Scale = {2.2f, 1.2f, 1.2f};
        westWall.AddMesh(MeshComponent("assets/models/ruined_wall.obj", PBRMaterialType::PillarMarble));
        westWall.AddCollider(ColliderComponent(ColliderType::Box, {3.2f, 1.8f, 0.8f}, false));
    }

    // 4. 8 Classical Greek Columns ring around the Colosseum
    static const float PI = 3.14159265359f;
    for (int i = 0; i < 8; ++i) {
        float angle = i * (2.0f * PI / 8.0f);
        float radius = 12.0f;
        Entity col = CreateEntity("Colosseum Greek Column " + std::to_string(i + 1));
        col.GetTransform().Position = {std::cos(angle) * radius, -0.5f, std::sin(angle) * radius};
        col.GetTransform().Rotation = {0.0f, ToDegrees(angle), 0.0f};
        col.GetTransform().Scale = {1.2f, 1.2f, 1.2f};
        col.AddMesh(MeshComponent("assets/models/greek_pillar.obj", PBRMaterialType::PillarMarble));
        col.AddCollider(ColliderComponent(ColliderType::Box, {0.8f, 3.5f, 0.8f}, false));
    }

    // 5. 2 Broken fallen pillars for combat cover
    {
        Entity broken1 = CreateEntity("Battlefield Fallen Column West");
        broken1.GetTransform().Position = {-6.5f, -0.38f, 7.5f};
        broken1.GetTransform().Rotation = {80.0f, 25.0f, 0.0f};
        broken1.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        broken1.AddMesh(MeshComponent("assets/models/broken_pillar.obj", PBRMaterialType::PillarMarble));
        broken1.AddCollider(ColliderComponent(ColliderType::Box, {0.9f, 0.9f, 2.2f}, false));

        Entity broken2 = CreateEntity("Battlefield Fallen Column East");
        broken2.GetTransform().Position = {7.5f, -0.38f, -6.5f};
        broken2.GetTransform().Rotation = {85.0f, -40.0f, 0.0f};
        broken2.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        broken2.AddMesh(MeshComponent("assets/models/broken_pillar.obj", PBRMaterialType::PillarMarble));
        broken2.AddCollider(ColliderComponent(ColliderType::Box, {0.9f, 0.9f, 2.2f}, false));
    }

    // 6. Practice Combat Target Dummies
    {
        Entity dummy1 = CreateEntity("Training Dummy West");
        dummy1.GetTransform().Position = {-4.5f, -0.3f, 3.5f};
        dummy1.GetTransform().Rotation = {0.0f, 30.0f, 0.0f};
        dummy1.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
        dummy1.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::TeakWood));
        dummy1.AddCollider(ColliderComponent(ColliderType::Box, {0.8f, 1.8f, 0.8f}, false));

        Entity dummy2 = CreateEntity("Training Dummy East");
        dummy2.GetTransform().Position = {4.5f, -0.3f, 3.5f};
        dummy2.GetTransform().Rotation = {0.0f, -30.0f, 0.0f};
        dummy2.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
        dummy2.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::TeakWood));
        dummy2.AddCollider(ColliderComponent(ColliderType::Box, {0.8f, 1.8f, 0.8f}, false));
    }

    // 7. Destructible Ceremonial Amphoras / Urns
    Vec3 urnPositions[] = {
        {-2.8f, 0.0f, -2.8f},
        { 2.8f, 0.0f, -2.8f},
        {-2.8f, 0.0f,  2.8f},
        { 2.8f, 0.0f,  2.8f}
    };
    for (int i = 0; i < 4; ++i) {
        Entity urn = CreateEntity("Ceremonial Amphora " + std::to_string(i + 1));
        urn.GetTransform().Position = urnPositions[i];
        urn.GetTransform().Scale = {0.9f, 0.9f, 0.9f};
        urn.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::TeakWood));
        urn.AddInteractive(InteractiveComponent(InteractiveType::DestructibleUrn, 0, true, 40.0f));
    }

    // 9. Interactive 3D Gameplay Trigger Volumes (Greatsword Pickup, Sacred Healing Fountain)
    {
        // 9a. Central Altar Excalibur Empowerment Trigger
        Entity swordTrigger = CreateEntity("Trigger: Excalibur Sanctum Altar");
        swordTrigger.GetTransform().Position = {0.0f, 0.5f, 0.0f};
        swordTrigger.AddTriggerVolume(TriggerVolumeComponent(
            TriggerAction::PickupSword,
            Vec3(0.0f, 0.5f, 0.0f),
            Vec3(2.8f, 2.0f, 2.8f),
            true,
            "EXCALIBUR CLAIMED // THE ROGUE GUARDIAN AWAKENS!"
        ));

        // 9c. Sacred Healing Fountain Trigger (Continuous Restoration Zone)
        Entity healTrigger = CreateEntity("Trigger: Sacred Healing Waters");
        healTrigger.GetTransform().Position = {0.0f, 0.2f, 4.2f};
        healTrigger.AddTriggerVolume(TriggerVolumeComponent(
            TriggerAction::HealHero,
            Vec3(0.0f, 0.2f, 4.2f),
            Vec3(3.5f, 1.5f, 2.5f),
            false, // Continuous zone
            "SACRED WATERS // VITALITY & MANA RESTORED"
        ));
    }

    std::cout << "[HELA TEMPLATE] Third-Person Action RPG Template generated successfully with Colosseum Arena & Boss Spawner!" << std::endl;
}

void Scene::CreateBlankPlaygroundTemplate() {
    Clear();
    m_CurrentScenePath = "assets/scenes/blank_playground.hela";

    // 1. Clean Open Modern Arena Floor Platform
    {
        Entity arena = CreateEntity("Clean Slate Arena Floor");
        arena.GetTransform().Position = {0.0f, -0.49f, 0.0f};
        arena.GetTransform().Scale = {42.0f, 0.4f, 42.0f};
        arena.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, false, 4.0f));
        arena.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
    }

    // 2. Central Sanctuary Pedestal Dais
    {
        Entity dais = CreateEntity("Center Platform Pedestal");
        dais.GetTransform().Position = {0.0f, -0.28f, 0.0f};
        dais.GetTransform().Scale = {3.2f, 0.45f, 3.2f};
        dais.AddMesh(MeshComponent("assets/models/statue_pedestal.obj", PBRMaterialType::PillarMarble));
        dais.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
    }

    // 3. 4 Classical Greek Pillar Markers as Spatial References
    Vec3 pillarPos[] = {
        {-9.0f, -0.5f, -9.0f},
        { 9.0f, -0.5f, -9.0f},
        {-9.0f, -0.5f,  9.0f},
        { 9.0f, -0.5f,  9.0f}
    };
    for (int i = 0; i < 4; ++i) {
        Entity col = CreateEntity("Pillar Marker " + std::to_string(i + 1));
        col.GetTransform().Position = pillarPos[i];
        col.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
        col.AddMesh(MeshComponent("assets/models/greek_pillar.obj", PBRMaterialType::PillarMarble));
        col.AddCollider(ColliderComponent(ColliderType::Box, {0.9f, 3.0f, 0.9f}, false));
    }

    // 4. Non-Hostile Practice Target Dummies for Sword Combat Testing
    {
        Entity dummy1 = CreateEntity("Practice Training Dummy 1");
        dummy1.GetTransform().Position = {-3.5f, -0.3f, 3.0f};
        dummy1.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
        dummy1.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::TeakWood));
        dummy1.AddInteractive(InteractiveComponent(InteractiveType::TargetDummy, 0, true, 1000.0f));
        dummy1.AddCollider(ColliderComponent(ColliderType::Box, {0.7f, 1.6f, 0.7f}, false));

        Entity dummy2 = CreateEntity("Practice Training Dummy 2");
        dummy2.GetTransform().Position = {3.5f, -0.3f, 3.0f};
        dummy2.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
        dummy2.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::TeakWood));
        dummy2.AddInteractive(InteractiveComponent(InteractiveType::TargetDummy, 1, true, 1000.0f));
        dummy2.AddCollider(ColliderComponent(ColliderType::Box, {0.7f, 1.6f, 0.7f}, false));
    }

    // 5. Sun Warm Fill Light
    {
        Entity sun = CreateEntity("Sun Warm Fill Light");
        sun.GetTransform().Position = {6.0f, 9.0f, 6.0f};
        sun.AddPointLight(PointLightComponent({1.0f, 0.95f, 0.85f}, 2.5f, 40.0f, false));
    }

    std::cout << "[HELA TEMPLATE] Clean Blank Third-Person Playground Template generated (Zero Enemies)!" << std::endl;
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

void Scene::CreateArchVizShowcaseTemplate() {
    CreateStudioShowcaseRoomLevel();
    m_CurrentScenePath = "assets/scenes/archviz_showcase.hela";
    std::cout << "[HELA TEMPLATE] Unreal Engine Style Studio Showcase Room Template generated!" << std::endl;
}

void Scene::CreateFirstPersonDungeonTemplate() {
    Clear();
    m_CurrentScenePath = "assets/scenes/dungeon_horror_template.hela";

    // 1. Dark Flagstone Dungeon Ground
    {
        Entity floor = CreateEntity("Dungeon Flagstone Floor");
        floor.GetTransform().Position = {0.0f, -0.5f, 0.0f};
        floor.GetTransform().Scale = {32.0f, 0.3f, 32.0f};
        floor.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, false, 5.0f));
    }

    // 2. Labyrinthine Stone Perimeter & Partition Walls
    {
        Entity nWall = CreateEntity("North Dungeon Fortress Wall");
        nWall.GetTransform().Position = {0.0f, -0.5f, -14.5f};
        nWall.GetTransform().Scale = {2.0f, 1.3f, 1.0f};
        nWall.AddMesh(MeshComponent("assets/models/ruined_wall.obj", PBRMaterialType::PillarMarble));

        Entity sWall = CreateEntity("South Dungeon Fortress Wall");
        sWall.GetTransform().Position = {0.0f, -0.5f, 14.5f};
        sWall.GetTransform().Rotation = {0.0f, 180.0f, 0.0f};
        sWall.GetTransform().Scale = {2.0f, 1.3f, 1.0f};
        sWall.AddMesh(MeshComponent("assets/models/ruined_wall.obj", PBRMaterialType::PillarMarble));

        Entity eWall = CreateEntity("East Dungeon Fortress Wall");
        eWall.GetTransform().Position = {14.5f, -0.5f, 0.0f};
        eWall.GetTransform().Rotation = {0.0f, 90.0f, 0.0f};
        eWall.GetTransform().Scale = {2.0f, 1.3f, 1.0f};
        eWall.AddMesh(MeshComponent("assets/models/ruined_wall.obj", PBRMaterialType::PillarMarble));

        Entity wWall = CreateEntity("West Dungeon Fortress Wall");
        wWall.GetTransform().Position = {-14.5f, -0.5f, 0.0f};
        wWall.GetTransform().Rotation = {0.0f, -90.0f, 0.0f};
        wWall.GetTransform().Scale = {2.0f, 1.3f, 1.0f};
        wWall.AddMesh(MeshComponent("assets/models/ruined_wall.obj", PBRMaterialType::PillarMarble));

        // Interior maze partition walls
        Entity pWall1 = CreateEntity("Crypt Partition Wall West");
        pWall1.GetTransform().Position = {-5.5f, -0.5f, -3.5f};
        pWall1.GetTransform().Rotation = {0.0f, 90.0f, 0.0f};
        pWall1.GetTransform().Scale = {1.4f, 1.3f, 1.0f};
        pWall1.AddMesh(MeshComponent("assets/models/ruined_wall.obj", PBRMaterialType::PillarMarble));

        Entity pWall2 = CreateEntity("Crypt Partition Wall East");
        pWall2.GetTransform().Position = {5.5f, -0.5f, 3.5f};
        pWall2.GetTransform().Rotation = {0.0f, 90.0f, 0.0f};
        pWall2.GetTransform().Scale = {1.4f, 1.3f, 1.0f};
        pWall2.AddMesh(MeshComponent("assets/models/ruined_wall.obj", PBRMaterialType::PillarMarble));
    }

    // 3. Ancient Roman Stone Archway Portals
    {
        Entity arch1 = CreateEntity("Dungeon Vaulted Archway North");
        arch1.GetTransform().Position = {-5.5f, -0.5f, 4.0f};
        arch1.GetTransform().Rotation = {0.0f, 90.0f, 0.0f};
        arch1.GetTransform().Scale = {1.15f, 1.15f, 1.15f};
        arch1.AddMesh(MeshComponent("assets/models/roman_archway.obj", PBRMaterialType::PillarMarble));

        Entity arch2 = CreateEntity("Dungeon Vaulted Archway South");
        arch2.GetTransform().Position = {5.5f, -0.5f, -4.0f};
        arch2.GetTransform().Rotation = {0.0f, 90.0f, 0.0f};
        arch2.GetTransform().Scale = {1.15f, 1.15f, 1.15f};
        arch2.AddMesh(MeshComponent("assets/models/roman_archway.obj", PBRMaterialType::PillarMarble));
    }

    // 4. Broken Fallen Columns & Debris
    {
        Entity bCol1 = CreateEntity("Cracked Fallen Pillar 1");
        bCol1.GetTransform().Position = {-2.0f, -0.38f, -6.5f};
        bCol1.GetTransform().Rotation = {85.0f, 20.0f, 0.0f};
        bCol1.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        bCol1.AddMesh(MeshComponent("assets/models/broken_pillar.obj", PBRMaterialType::PillarMarble));

        Entity bCol2 = CreateEntity("Cracked Fallen Pillar 2");
        bCol2.GetTransform().Position = {6.0f, -0.38f, 6.0f};
        bCol2.GetTransform().Rotation = {80.0f, -35.0f, 0.0f};
        bCol2.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        bCol2.AddMesh(MeshComponent("assets/models/broken_pillar.obj", PBRMaterialType::PillarMarble));

        Entity bCol3 = CreateEntity("Cracked Fallen Pillar 3");
        bCol3.GetTransform().Position = {-7.5f, -0.38f, 7.5f};
        bCol3.GetTransform().Rotation = {75.0f, 45.0f, 0.0f};
        bCol3.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        bCol3.AddMesh(MeshComponent("assets/models/broken_pillar.obj", PBRMaterialType::PillarMarble));
    }

    // 5. Dynamic Flickering Torches (Localized Real-Time Point Light Shadows)
    {
        Entity torchN = CreateEntity("Flickering Wall Torch (North Corridor)");
        torchN.GetTransform().Position = {0.0f, 2.2f, -7.5f};
        torchN.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::RelicCyberGold, false, 0.2f));
        torchN.AddPointLight(PointLightComponent({1.0f, 0.52f, 0.12f}, 4.2f, 14.0f, true, 9.2f));

        Entity torchW = CreateEntity("Flickering Wall Torch (West Alcove)");
        torchW.GetTransform().Position = {-7.5f, 2.2f, 0.0f};
        torchW.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::RelicCyberGold, false, 0.2f));
        torchW.AddPointLight(PointLightComponent({1.0f, 0.58f, 0.15f}, 3.8f, 12.0f, true, 10.5f));

        Entity torchE = CreateEntity("Flickering Wall Torch (East Crypt)");
        torchE.GetTransform().Position = {7.5f, 2.2f, 0.0f};
        torchE.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::RelicCyberGold, false, 0.2f));
        torchE.AddPointLight(PointLightComponent({1.0f, 0.58f, 0.15f}, 3.8f, 12.0f, true, 8.0f));

        Entity ghostAltar = CreateEntity("Ghostly Crypt Altar (Cyan Flame)");
        ghostAltar.GetTransform().Position = {0.0f, -0.3f, 7.0f};
        ghostAltar.GetTransform().Scale = {1.2f, 1.0f, 1.2f};
        ghostAltar.AddMesh(MeshComponent("assets/models/temple_altar.obj", PBRMaterialType::PillarMarble));
        ghostAltar.AddPointLight(PointLightComponent({0.15f, 0.85f, 1.0f}, 4.5f, 16.0f, true, 6.0f));
    }

    // 6. Ancient Urns
    {
        Entity urn1 = CreateEntity("Ancient Crypt Urn West");
        urn1.GetTransform().Position = {-1.8f, -0.0f, 7.0f};
        urn1.GetTransform().Scale = {0.85f, 0.85f, 0.85f};
        urn1.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::TeakWood));

        Entity urn2 = CreateEntity("Ancient Crypt Urn East");
        urn2.GetTransform().Position = {1.8f, -0.0f, 7.0f};
        urn2.GetTransform().Scale = {0.85f, 0.85f, 0.85f};
        urn2.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::TeakWood));
    }

    std::cout << "[HELA TEMPLATE] First-Person Dungeon & Horror Template generated with dynamic flickering torches & labyrinth ruins!" << std::endl;
}

void Scene::CreatePolyHavenTechDemoScene() {
    Clear();
    m_CurrentScenePath = "assets/scenes/polyhaven_tech_demo.hela";

    // =========================================================================
    // 1. Natural Ground Base & Horizon Terrain
    // =========================================================================
    {
        Entity ground = CreateEntity("Sanctuary Cobblestone Ground Platform");
        ground.GetTransform().Position = {0.0f, -0.4f, 0.0f};
        ground.GetTransform().Scale = {64.0f, 0.4f, 64.0f};
        ground.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 4.0f));
    }

    // =========================================================================
    // 2. Towering Coastal Cliffs (Photogrammetry Enclosed Canyon)
    // =========================================================================
    {
        Entity cliffW = CreateEntity("Coastal Cliff Ridge (West Wall)");
        cliffW.GetTransform().Position = {-18.0f, -0.2f, 0.0f};
        cliffW.GetTransform().Rotation = {0.0f, 35.0f, 0.0f};
        cliffW.GetTransform().Scale = {1.2f, 1.4f, 1.2f};
        cliffW.AddMesh(MeshComponent("assets/models/polyhaven/coastal_cliff_02/coastal_cliff_02_1k.gltf", PBRMaterialType::PillarMarble));

        Entity cliffE = CreateEntity("Coastal Cliff Ridge (East Wall)");
        cliffE.GetTransform().Position = {18.0f, -0.2f, -2.0f};
        cliffE.GetTransform().Rotation = {0.0f, -40.0f, 0.0f};
        cliffE.GetTransform().Scale = {1.3f, 1.5f, 1.3f};
        cliffE.AddMesh(MeshComponent("assets/models/polyhaven/coastal_cliff_02/coastal_cliff_02_1k.gltf", PBRMaterialType::PillarMarble));

        Entity cliffN = CreateEntity("Coastal Cliff Monolith (North Canyon)");
        cliffN.GetTransform().Position = {0.0f, -0.2f, -24.0f};
        cliffN.GetTransform().Rotation = {0.0f, 10.0f, 0.0f};
        cliffN.GetTransform().Scale = {1.5f, 1.6f, 1.4f};
        cliffN.AddMesh(MeshComponent("assets/models/polyhaven/coastal_cliff_02/coastal_cliff_02_1k.gltf", PBRMaterialType::PillarMarble));

        Entity cliffS = CreateEntity("Coastal Cliff Entrance (South Ridge)");
        cliffS.GetTransform().Position = {14.0f, -0.2f, 18.0f};
        cliffS.GetTransform().Rotation = {0.0f, -120.0f, 0.0f};
        cliffS.GetTransform().Scale = {1.1f, 1.2f, 1.1f};
        cliffS.AddMesh(MeshComponent("assets/models/polyhaven/coastal_cliff_02/coastal_cliff_02_1k.gltf", PBRMaterialType::PillarMarble));
    }

    // =========================================================================
    // 3. Natural Weathered Boulders
    // =========================================================================
    {
        Entity b1 = CreateEntity("Weathered Granite Boulder 1 (West Outpost)");
        b1.GetTransform().Position = {-7.0f, -0.1f, 5.0f};
        b1.GetTransform().Rotation = {10.0f, 45.0f, 0.0f};
        b1.GetTransform().Scale = {2.2f, 2.0f, 2.2f};
        b1.AddMesh(MeshComponent("assets/models/polyhaven/boulder_01/boulder_01_1k.gltf", PBRMaterialType::PillarMarble));

        Entity b2 = CreateEntity("Weathered Granite Boulder 2 (East Vista)");
        b2.GetTransform().Position = {8.5f, -0.1f, 4.0f};
        b2.GetTransform().Rotation = {-5.0f, 120.0f, 10.0f};
        b2.GetTransform().Scale = {2.5f, 2.2f, 2.5f};
        b2.AddMesh(MeshComponent("assets/models/polyhaven/boulder_01/boulder_01_1k.gltf", PBRMaterialType::PillarMarble));

        Entity b3 = CreateEntity("Weathered Granite Boulder 3 (North Path)");
        b3.GetTransform().Position = {-4.0f, -0.1f, -10.0f};
        b3.GetTransform().Rotation = {0.0f, 75.0f, 0.0f};
        b3.GetTransform().Scale = {1.8f, 1.5f, 1.8f};
        b3.AddMesh(MeshComponent("assets/models/polyhaven/boulder_01/boulder_01_1k.gltf", PBRMaterialType::PillarMarble));

        Entity b4 = CreateEntity("Weathered Granite Boulder 4 (Deep Canyon)");
        b4.GetTransform().Position = {6.0f, -0.1f, -13.0f};
        b4.GetTransform().Rotation = {12.0f, 200.0f, -8.0f};
        b4.GetTransform().Scale = {2.8f, 2.4f, 2.6f};
        b4.AddMesh(MeshComponent("assets/models/polyhaven/boulder_01/boulder_01_1k.gltf", PBRMaterialType::PillarMarble));
    }

    // =========================================================================
    // 4. Lush Flora, Trees & Organic Ground Debris
    // =========================================================================
    {
        Entity tree1 = CreateEntity("Small Green Foliage Tree 1 (West Outpost)");
        tree1.GetTransform().Position = {-10.5f, 0.0f, -3.0f};
        tree1.GetTransform().Rotation = {0.0f, 60.0f, 0.0f};
        tree1.GetTransform().Scale = {1.3f, 1.3f, 1.3f};
        tree1.AddMesh(MeshComponent("assets/models/polyhaven/tree_small_02/tree_small_02_1k.gltf", PBRMaterialType::TeakWood));

        Entity tree2 = CreateEntity("Small Green Foliage Tree 2 (East Grove)");
        tree2.GetTransform().Position = {11.0f, 0.0f, -5.0f};
        tree2.GetTransform().Rotation = {0.0f, 175.0f, 0.0f};
        tree2.GetTransform().Scale = {1.4f, 1.4f, 1.4f};
        tree2.AddMesh(MeshComponent("assets/models/polyhaven/tree_small_02/tree_small_02_1k.gltf", PBRMaterialType::TeakWood));

        Entity tree3 = CreateEntity("Small Green Foliage Tree 3 (South Entrance)");
        tree3.GetTransform().Position = {-5.5f, 0.0f, 12.0f};
        tree3.GetTransform().Rotation = {0.0f, 290.0f, 0.0f};
        tree3.GetTransform().Scale = {1.2f, 1.2f, 1.2f};
        tree3.AddMesh(MeshComponent("assets/models/polyhaven/tree_small_02/tree_small_02_1k.gltf", PBRMaterialType::TeakWood));

        Entity stump1 = CreateEntity("Mossy Forest Tree Stump 1");
        stump1.GetTransform().Position = {-5.0f, 0.0f, 2.2f};
        stump1.GetTransform().Rotation = {0.0f, 40.0f, 0.0f};
        stump1.GetTransform().Scale = {1.2f, 1.2f, 1.2f};
        stump1.AddMesh(MeshComponent("assets/models/polyhaven/tree_stump_02/tree_stump_02_1k.gltf", PBRMaterialType::TeakWood));

        Entity stump2 = CreateEntity("Mossy Forest Tree Stump 2");
        stump2.GetTransform().Position = {6.2f, 0.0f, 7.0f};
        stump2.GetTransform().Rotation = {0.0f, 135.0f, 0.0f};
        stump2.GetTransform().Scale = {1.3f, 1.3f, 1.3f};
        stump2.AddMesh(MeshComponent("assets/models/polyhaven/tree_stump_02/tree_stump_02_1k.gltf", PBRMaterialType::TeakWood));

        Entity plant1 = CreateEntity("Calathea Orbifolia Botanical Plant 1");
        plant1.GetTransform().Position = {-5.8f, 0.0f, 2.8f};
        plant1.GetTransform().Scale = {1.2f, 1.2f, 1.2f};
        plant1.AddMesh(MeshComponent("assets/models/polyhaven/calathea_orbifolia_01/calathea_orbifolia_01_1k.gltf", PBRMaterialType::TeakWood));

        Entity plant2 = CreateEntity("Calathea Orbifolia Botanical Plant 2");
        plant2.GetTransform().Position = {6.8f, 0.0f, 6.2f};
        plant2.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
        plant2.AddMesh(MeshComponent("assets/models/polyhaven/calathea_orbifolia_01/calathea_orbifolia_01_1k.gltf", PBRMaterialType::TeakWood));

        Entity anth1 = CreateEntity("Anthurium Flowering Botanical Plant 1");
        anth1.GetTransform().Position = {-2.8f, 0.0f, 4.0f};
        anth1.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        anth1.AddMesh(MeshComponent("assets/models/polyhaven/anthurium_botany_01/anthurium_botany_01_1k.gltf", PBRMaterialType::TeakWood));

        Entity anth2 = CreateEntity("Anthurium Flowering Botanical Plant 2");
        anth2.GetTransform().Position = {3.8f, 0.0f, 3.2f};
        anth2.GetTransform().Scale = {0.95f, 0.95f, 0.95f};
        anth2.AddMesh(MeshComponent("assets/models/polyhaven/anthurium_botany_01/anthurium_botany_01_1k.gltf", PBRMaterialType::TeakWood));

        Entity succ = CreateEntity("Cheiridopsis Succulent Garden Cluster");
        succ.GetTransform().Position = {-4.6f, 0.0f, 3.2f};
        succ.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
        succ.AddMesh(MeshComponent("assets/models/polyhaven/cheiridopsis_succulent/cheiridopsis_succulent_1k.gltf", PBRMaterialType::TeakWood));

        Entity debris = CreateEntity("Forest Bark Debris Ground Scatter");
        debris.GetTransform().Position = {-4.0f, 0.0f, 1.0f};
        debris.GetTransform().Scale = {1.4f, 1.0f, 1.4f};
        debris.AddMesh(MeshComponent("assets/models/polyhaven/bark_debris_01/bark_debris_01_1k.gltf", PBRMaterialType::TeakWood));
    }

    // =========================================================================
    // 5. Expedition Vehicle & Outpost Equipment
    // =========================================================================
    {
        Entity car = CreateEntity("Tarp Covered Expedition Transport");
        car.GetTransform().Position = {-9.0f, 0.0f, 8.5f};
        car.GetTransform().Rotation = {0.0f, 38.0f, 0.0f};
        car.GetTransform().Scale = {1.15f, 1.15f, 1.15f};
        car.AddMesh(MeshComponent("assets/models/polyhaven/covered_car/covered_car_1k.gltf", PBRMaterialType::FloorCobblestone));

        Entity barrier1 = CreateEntity("Heavy Concrete Road Barrier 1");
        barrier1.GetTransform().Position = {-12.0f, 0.0f, 6.5f};
        barrier1.GetTransform().Rotation = {0.0f, 18.0f, 0.0f};
        barrier1.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
        barrier1.AddMesh(MeshComponent("assets/models/polyhaven/concrete_road_barrier/concrete_road_barrier_1k.gltf", PBRMaterialType::FloorCobblestone));

        Entity barrier2 = CreateEntity("Heavy Concrete Road Barrier 2");
        barrier2.GetTransform().Position = {-6.5f, 0.0f, 12.5f};
        barrier2.GetTransform().Rotation = {0.0f, 52.0f, 0.0f};
        barrier2.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
        barrier2.AddMesh(MeshComponent("assets/models/polyhaven/concrete_road_barrier/concrete_road_barrier_1k.gltf", PBRMaterialType::FloorCobblestone));

        Entity ladder = CreateEntity("Rustic Wooden Ladder (Leaning)");
        ladder.GetTransform().Position = {-6.8f, 0.0f, 4.5f};
        ladder.GetTransform().Rotation = {16.0f, 55.0f, 0.0f};
        ladder.GetTransform().Scale = {1.2f, 1.2f, 1.2f};
        ladder.AddMesh(MeshComponent("assets/models/polyhaven/wooden_ladder/wooden_ladder_1k.gltf", PBRMaterialType::TeakWood));

        Entity trash = CreateEntity("Weathered Metal Trash Can");
        trash.GetTransform().Position = {-5.2f, 0.0f, 7.5f};
        trash.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        trash.AddMesh(MeshComponent("assets/models/polyhaven/metal_trash_can/metal_trash_can_1k.gltf", PBRMaterialType::FloorCobblestone));

        Entity spray = CreateEntity("Aerosol Spray Paint Bottles");
        spray.GetTransform().Position = {-4.6f, 0.0f, 7.2f};
        spray.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
        spray.AddMesh(MeshComponent("assets/models/polyhaven/spray_paint_bottles_02/spray_paint_bottles_02_1k.gltf", PBRMaterialType::FloorCobblestone));

        Entity drill = CreateEntity("Heavy Duty Cordless Drill");
        drill.GetTransform().Position = {-2.6f, 0.0f, 1.2f};
        drill.GetTransform().Rotation = {0.0f, 85.0f, 0.0f};
        drill.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
        drill.AddMesh(MeshComponent("assets/models/polyhaven/Drill_01/Drill_01_1k.gltf", PBRMaterialType::FloorCobblestone));
    }

    // =========================================================================
    // 6. Barrels, Crates & Supply Cache
    // =========================================================================
    {
        Entity b1 = CreateEntity("Weathered Wood & Iron Barrel 1");
        b1.GetTransform().Position = {-2.2f, 0.0f, 2.0f};
        b1.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        b1.AddMesh(MeshComponent("assets/models/polyhaven/Barrel_01/Barrel_01_1k.gltf", PBRMaterialType::TeakWood));

        Entity b2 = CreateEntity("Weathered Wood & Iron Barrel 2");
        b2.GetTransform().Position = {-2.9f, 0.0f, 2.4f};
        b2.GetTransform().Rotation = {0.0f, 50.0f, 0.0f};
        b2.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        b2.AddMesh(MeshComponent("assets/models/polyhaven/Barrel_01/Barrel_01_1k.gltf", PBRMaterialType::TeakWood));

        Entity b3 = CreateEntity("Weathered Wood & Iron Barrel 3 (Stacked)");
        b3.GetTransform().Position = {-2.5f, 0.92f, 2.2f};
        b3.GetTransform().Rotation = {90.0f, 25.0f, 0.0f};
        b3.GetTransform().Scale = {0.95f, 0.95f, 0.95f};
        b3.AddMesh(MeshComponent("assets/models/polyhaven/Barrel_01/Barrel_01_1k.gltf", PBRMaterialType::TeakWood));

        Entity b4 = CreateEntity("Weathered Wood & Iron Barrel 4 (East Path)");
        b4.GetTransform().Position = {3.2f, 0.0f, 1.8f};
        b4.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        b4.AddMesh(MeshComponent("assets/models/polyhaven/Barrel_01/Barrel_01_1k.gltf", PBRMaterialType::TeakWood));

        Entity ammo1 = CreateEntity("Military Metal Ammo Crate 1");
        ammo1.GetTransform().Position = {-1.8f, 0.0f, 0.8f};
        ammo1.GetTransform().Rotation = {0.0f, 12.0f, 0.0f};
        ammo1.GetTransform().Scale = {2.2f, 2.2f, 2.2f};
        ammo1.AddMesh(MeshComponent("assets/models/polyhaven/ammo_box/ammo_box_1k.gltf", PBRMaterialType::FloorCobblestone));

        Entity ammo2 = CreateEntity("Military Metal Ammo Crate 2 (Stacked)");
        ammo2.GetTransform().Position = {-1.6f, 0.45f, 0.7f};
        ammo2.GetTransform().Rotation = {0.0f, -28.0f, 0.0f};
        ammo2.GetTransform().Scale = {2.0f, 2.0f, 2.0f};
        ammo2.AddMesh(MeshComponent("assets/models/polyhaven/ammo_box/ammo_box_1k.gltf", PBRMaterialType::FloorCobblestone));

        Entity megaphone = CreateEntity("Handheld Emergency Megaphone");
        megaphone.GetTransform().Position = {-1.5f, 0.90f, 0.8f};
        megaphone.GetTransform().Rotation = {-10.0f, 45.0f, 0.0f};
        megaphone.GetTransform().Scale = {1.2f, 1.2f, 1.2f};
        megaphone.AddMesh(MeshComponent("assets/models/polyhaven/Megaphone_01/Megaphone_01_1k.gltf", PBRMaterialType::FloorCobblestone));
    }

    // =========================================================================
    // 7. Explorer's Artifact Showcase & Micro-Detail Props
    // =========================================================================
    {
        Entity cabinet = CreateEntity("Antique Chinese Rosewood Cabinet");
        cabinet.GetTransform().Position = {0.0f, 0.0f, -2.5f};
        cabinet.GetTransform().Scale = {1.15f, 1.15f, 1.15f};
        cabinet.AddMesh(MeshComponent("assets/models/polyhaven/chinese_cabinet/chinese_cabinet_1k.gltf", PBRMaterialType::TeakWood));

        Entity bed = CreateEntity("Ornate Gothic Carved Bedstead");
        bed.GetTransform().Position = {7.2f, 0.0f, -3.5f};
        bed.GetTransform().Rotation = {0.0f, -75.0f, 0.0f};
        bed.GetTransform().Scale = {1.05f, 1.05f, 1.05f};
        bed.AddMesh(MeshComponent("assets/models/polyhaven/GothicBed_01/GothicBed_01_1k.gltf", PBRMaterialType::TeakWood));

        Entity shutter = CreateEntity("Rollershutter Window 03 (Ruins Wall)");
        shutter.GetTransform().Position = {0.0f, 3.2f, -5.0f};
        shutter.GetTransform().Scale = {1.4f, 1.4f, 1.4f};
        shutter.AddMesh(MeshComponent("assets/models/polyhaven/rollershutter_window_03/rollershutter_window_03_1k.gltf", PBRMaterialType::FloorCobblestone));

        Entity chem = CreateEntity("Alchemical Glass Chemistry Set");
        chem.GetTransform().Position = {0.55f, 1.15f, -2.4f};
        chem.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
        chem.AddMesh(MeshComponent("assets/models/polyhaven/chemistry_set/chemistry_set_1k.gltf", PBRMaterialType::PillarMarble));

        Entity camera = CreateEntity("Vintage 35mm Film Camera");
        camera.GetTransform().Position = {-0.65f, 1.15f, -2.3f};
        camera.GetTransform().Rotation = {0.0f, 30.0f, 0.0f};
        camera.GetTransform().Scale = {1.2f, 1.2f, 1.2f};
        camera.AddMesh(MeshComponent("assets/models/polyhaven/Camera_01/Camera_01_1k.gltf", PBRMaterialType::FloorCobblestone));

        Entity register_ = CreateEntity("Antique Ornate Brass Cash Register");
        register_.GetTransform().Position = {-2.0f, 0.0f, -2.2f};
        register_.GetTransform().Rotation = {0.0f, 20.0f, 0.0f};
        register_.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        register_.AddMesh(MeshComponent("assets/models/polyhaven/CashRegister_01/CashRegister_01_1k.gltf", PBRMaterialType::RelicCyberGold));

        Entity cheese = CreateEntity("Vintage Wooden Cheese Box");
        cheese.GetTransform().Position = {1.4f, 0.0f, -1.8f};
        cheese.GetTransform().Rotation = {0.0f, -15.0f, 0.0f};
        cheese.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
        cheese.AddMesh(MeshComponent("assets/models/polyhaven/CheeseBox_01/CheeseBox_01_1k.gltf", PBRMaterialType::TeakWood));

        Entity circuit = CreateEntity("Silicon Integrated Circuit Board");
        circuit.GetTransform().Position = {-0.2f, 1.15f, -2.1f};
        circuit.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        circuit.AddMesh(MeshComponent("assets/models/polyhaven/circuit_board/circuit_board_1k.gltf", PBRMaterialType::FloorCobblestone));

        Entity ukulele = CreateEntity("Acoustic Wooden Ukulele Instrument");
        ukulele.GetTransform().Position = {0.0f, 1.15f, -2.4f};
        ukulele.GetTransform().Rotation = {15.0f, 12.0f, -32.0f};
        ukulele.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
        ukulele.AddMesh(MeshComponent("assets/models/polyhaven/Ukulele_01/Ukulele_01_1k.gltf", PBRMaterialType::TeakWood));

        Entity chess = CreateEntity("Handcrafted Wooden Chess Set");
        chess.GetTransform().Position = {3.8f, 0.0f, -2.2f};
        chess.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
        chess.AddMesh(MeshComponent("assets/models/polyhaven/chess_set/chess_set_1k.gltf", PBRMaterialType::TeakWood));
    }

    // =========================================================================
    // 8. Dynamic Real-Time Point Lights & Illuminated Lanterns
    // =========================================================================
    {
        // Lantern 1 (atop barrel cache) with flickering warm flame
        Entity lantern1 = CreateEntity("Iron Hurricane Lantern 1 (Supply Cache)");
        lantern1.GetTransform().Position = {-2.2f, 0.95f, 2.0f};
        lantern1.GetTransform().Scale = {2.2f, 2.2f, 2.2f};
        lantern1.AddMesh(MeshComponent("assets/models/polyhaven/Lantern_01/Lantern_01_1k.gltf", PBRMaterialType::RelicCyberGold));
        lantern1.AddPointLight(PointLightComponent({1.0f, 0.65f, 0.20f}, 3.5f, 12.0f, true, 8.5f));

        // Lantern 2 (on explorer's cabinet)
        Entity lantern2 = CreateEntity("Iron Hurricane Lantern 2 (Rosewood Cabinet)");
        lantern2.GetTransform().Position = {0.95f, 1.15f, -2.3f};
        lantern2.GetTransform().Scale = {2.2f, 2.2f, 2.2f};
        lantern2.AddMesh(MeshComponent("assets/models/polyhaven/Lantern_01/Lantern_01_1k.gltf", PBRMaterialType::RelicCyberGold));
        lantern2.AddPointLight(PointLightComponent({1.0f, 0.70f, 0.25f}, 3.0f, 11.0f, true, 9.2f));

        // Lantern 3 (near east path)
        Entity lantern3 = CreateEntity("Iron Hurricane Lantern 3 (Stone Path)");
        lantern3.GetTransform().Position = {5.2f, 0.8f, 2.5f};
        lantern3.GetTransform().Scale = {2.2f, 2.2f, 2.2f};
        lantern3.AddMesh(MeshComponent("assets/models/polyhaven/Lantern_01/Lantern_01_1k.gltf", PBRMaterialType::RelicCyberGold));
        lantern3.AddPointLight(PointLightComponent({1.0f, 0.58f, 0.16f}, 3.2f, 12.0f, true, 7.8f));

        // Suspended Ornate Chandelier
        Entity chande = CreateEntity("Suspended Wrought Iron Chandelier 03");
        chande.GetTransform().Position = {0.0f, 4.8f, -2.5f};
        chande.GetTransform().Scale = {1.2f, 1.2f, 1.2f};
        chande.AddMesh(MeshComponent("assets/models/polyhaven/Chandelier_03/Chandelier_03_1k.gltf", PBRMaterialType::RelicCyberGold));
        chande.AddPointLight(PointLightComponent({1.0f, 0.85f, 0.55f}, 2.8f, 16.0f, false));

        // Industrial Wall Lamp on barrier
        Entity indLamp = CreateEntity("Industrial Cast Iron Wall Lamp");
        indLamp.GetTransform().Position = {-8.5f, 2.6f, 7.8f};
        indLamp.GetTransform().Scale = {1.8f, 1.8f, 1.8f};
        indLamp.AddMesh(MeshComponent("assets/models/polyhaven/industrial_wall_lamp/industrial_wall_lamp_1k.gltf", PBRMaterialType::FloorCobblestone));
        indLamp.AddPointLight(PointLightComponent({1.0f, 0.52f, 0.12f}, 2.5f, 9.0f, false));

        // Cyan Twilight Accent Light in Deep Canyon Vista
        Entity mysticAccent = CreateEntity("Sanctuary Mystic Cyan Twilight Light");
        mysticAccent.GetTransform().Position = {0.0f, 0.6f, -14.0f};
        mysticAccent.AddPointLight(PointLightComponent({0.20f, 0.75f, 1.0f}, 3.5f, 16.0f, false));
    }

    std::cout << "[HELA TECH DEMO] Poly Haven Photogrammetry Tech Demo Level generated with 30 high-detail CC0 models and dynamic lighting!" << std::endl;
}

void Scene::CreateVerdantRuinsMocapScene() {
    Clear();
    m_CurrentScenePath = "assets/scenes/verdant_ruins_mocap.hela";

    SetTimeOfDay(16.4f);
    SetFogDensity(0.22f);
    SetSunIntensity(1.15f);
    SetWeaponsEnabled(true);

    // 1. Mossy courtyard floor
    {
        Entity ground = CreateEntity("Verdant Ruins Courtyard Floor");
        ground.GetTransform().Position = {0.0f, -0.4f, 0.0f};
        ground.GetTransform().Scale = {70.0f, 0.4f, 70.0f};
        ground.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 4.5f));
    }

    // 2. Photogrammetry cliff walls enclosing the arena
    const float wallX[] = {-26.0f, 26.0f, 0.0f, 0.0f};
    const float wallZ[] = {0.0f, 0.0f, -26.0f, 26.0f};
    const float wallYaw[] = {90.0f, -90.0f, 0.0f, 180.0f};
    for (int i = 0; i < 4; ++i) {
        Entity wall = CreateEntity("Moss Covered Cliff Wall " + std::to_string(i + 1));
        wall.GetTransform().Position = {wallX[i], -0.2f, wallZ[i]};
        wall.GetTransform().Rotation = {0.0f, wallYaw[i], 0.0f};
        wall.GetTransform().Scale = {1.6f, 1.8f, 1.6f};
        wall.AddMesh(MeshComponent("assets/models/polyhaven/coastal_cliff_02/coastal_cliff_02_1k.gltf", PBRMaterialType::PillarMarble));
        wall.AddCollider(ColliderComponent(ColliderType::Box, {0.9f, 1.1f, 0.9f}, false));
    }

    // 3. Weathered boulders & tree line
    const Vec3 boulderPos[] = {{-11.0f, -0.1f, 6.0f}, {12.0f, -0.1f, 5.0f}, {-13.0f, -0.1f, -9.0f}, {10.5f, -0.1f, -12.0f}};
    const float boulderScale[] = {2.4f, 2.1f, 1.9f, 2.6f};
    for (int i = 0; i < 4; ++i) {
        Entity rock = CreateEntity("Weathered Boulder " + std::to_string(i + 1));
        rock.GetTransform().Position = boulderPos[i];
        rock.GetTransform().Rotation = {0.0f, 35.0f * static_cast<float>(i + 1), 6.0f};
        rock.GetTransform().Scale = {boulderScale[i], boulderScale[i], boulderScale[i]};
        rock.AddMesh(MeshComponent("assets/models/polyhaven/boulder_01/boulder_01_1k.gltf", PBRMaterialType::PillarMarble));
        rock.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 0.9f, 1.0f}, false));
    }

    const Vec3 treePos[] = {{-17.0f, 0.0f, -3.0f}, {17.5f, 0.0f, -2.0f}, {-16.0f, 0.0f, 12.0f}};
    for (int i = 0; i < 3; ++i) {
        Entity tree = CreateEntity("Small Green Foliage Tree " + std::to_string(i + 1));
        tree.GetTransform().Position = treePos[i];
        tree.GetTransform().Rotation = {0.0f, 60.0f * static_cast<float>(i), 0.0f};
        tree.GetTransform().Scale = {1.4f, 1.4f, 1.4f};
        tree.AddMesh(MeshComponent("assets/models/polyhaven/tree_small_02/tree_small_02_1k.gltf", PBRMaterialType::TeakWood));
    }

    // 4. Set dressing from the Poly Haven prop catalogue
    const Vec3 barrelPos[] = {{-6.5f, 0.0f, 3.2f}, {-4.9f, 0.0f, 3.6f}, {7.4f, 0.0f, -3.0f}};
    for (int i = 0; i < 3; ++i) {
        Entity barrel = CreateEntity("Weathered Barrel " + std::to_string(i + 1));
        barrel.GetTransform().Position = barrelPos[i];
        barrel.GetTransform().Rotation = {0.0f, 22.0f * static_cast<float>(i + 1), 0.0f};
        barrel.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        barrel.AddMesh(MeshComponent("assets/models/polyhaven/Barrel_01/Barrel_01_1k.gltf", PBRMaterialType::TeakWood));
        barrel.AddCollider(ColliderComponent(ColliderType::Box, {0.75f, 0.95f, 0.75f}, false));
    }

    {
        Entity table = CreateEntity("Ruined Oak Table");
        table.GetTransform().Position = {6.8f, 0.0f, 4.2f};
        table.GetTransform().Rotation = {0.0f, 25.0f, 0.0f};
        table.AddMesh(MeshComponent("assets/models/polyhaven/WoodenTable_01/WoodenTable_01_1k.gltf", PBRMaterialType::TeakWood));
        table.AddCollider(ColliderComponent(ColliderType::Box, {1.6f, 0.9f, 1.0f}, false));

        Entity katana = CreateEntity("Antique Katana On Table");
        katana.GetTransform().Position = {6.8f, 0.92f, 4.2f};
        katana.GetTransform().Rotation = {0.0f, 110.0f, 0.0f};
        katana.GetTransform().Scale = {0.8f, 0.8f, 0.8f};
        katana.AddMesh(MeshComponent("assets/models/polyhaven/antique_katana_01/antique_katana_01_1k.gltf", PBRMaterialType::RelicCyberGold));

        Entity goblets = CreateEntity("Brass Goblets On Table");
        goblets.GetTransform().Position = {6.2f, 0.92f, 3.8f};
        goblets.GetTransform().Scale = {0.7f, 0.7f, 0.7f};
        goblets.AddMesh(MeshComponent("assets/models/polyhaven/brass_goblets/brass_goblets_1k.gltf", PBRMaterialType::RelicCyberGold));

        Entity chair = CreateEntity("Guild Armchair");
        chair.GetTransform().Position = {9.2f, 0.0f, 5.6f};
        chair.GetTransform().Rotation = {0.0f, -55.0f, 0.0f};
        chair.AddMesh(MeshComponent("assets/models/polyhaven/ArmChair_01/ArmChair_01_1k.gltf", PBRMaterialType::TeakWood));

        Entity cabinet = CreateEntity("Gothic Guild Cabinet");
        cabinet.GetTransform().Position = {-9.5f, 0.0f, 5.0f};
        cabinet.GetTransform().Rotation = {0.0f, 70.0f, 0.0f};
        cabinet.AddMesh(MeshComponent("assets/models/polyhaven/GothicCabinet_01/GothicCabinet_01_1k.gltf", PBRMaterialType::TeakWood));
        cabinet.AddCollider(ColliderComponent(ColliderType::Box, {1.2f, 1.0f, 0.8f}, false));
    }

    // 5. Lanterns with warm point lights
    {
        Entity lantern = CreateEntity("Courtyard Lantern (West)");
        lantern.GetTransform().Position = {-5.5f, 1.9f, -2.0f};
        lantern.GetTransform().Scale = {1.3f, 1.3f, 1.3f};
        lantern.AddMesh(MeshComponent("assets/models/polyhaven/Lantern_01/Lantern_01_1k.gltf", PBRMaterialType::RelicCyberGold));

        Entity lanternLight = CreateEntity("Lantern Flame Light (West)");
        lanternLight.GetTransform().Position = {-5.5f, 2.1f, -2.0f};
        lanternLight.AddPointLight(PointLightComponent({1.0f, 0.62f, 0.24f}, 3.2f, 16.0f, true));

        Entity lantern2 = CreateEntity("Courtyard Lantern (East)");
        lantern2.GetTransform().Position = {5.5f, 1.9f, -2.0f};
        lantern2.GetTransform().Scale = {1.3f, 1.3f, 1.3f};
        lantern2.AddMesh(MeshComponent("assets/models/polyhaven/Lantern_01/Lantern_01_1k.gltf", PBRMaterialType::RelicCyberGold));

        Entity lanternLight2 = CreateEntity("Lantern Flame Light (East)");
        lanternLight2.GetTransform().Position = {5.5f, 2.1f, -2.0f};
        lanternLight2.AddPointLight(PointLightComponent({1.0f, 0.62f, 0.24f}, 3.2f, 16.0f, true));

        Entity chandelier = CreateEntity("Sanctuary Chandelier");
        chandelier.GetTransform().Position = {0.0f, 5.4f, -8.0f};
        chandelier.GetTransform().Scale = {2.2f, 2.2f, 2.2f};
        chandelier.AddMesh(MeshComponent("assets/models/polyhaven/Chandelier_03/Chandelier_03_1k.gltf", PBRMaterialType::RelicCyberGold));

        Entity chandelierLight = CreateEntity("Chandelier Warm Light");
        chandelierLight.GetTransform().Position = {0.0f, 4.6f, -8.0f};
        chandelierLight.AddPointLight(PointLightComponent({1.0f, 0.72f, 0.38f}, 4.0f, 24.0f, false));

        Entity accent = CreateEntity("Sanctuary Azure Accent Light");
        accent.GetTransform().Position = {0.0f, 2.4f, -13.0f};
        accent.AddPointLight(PointLightComponent({0.32f, 0.72f, 1.0f}, 3.0f, 20.0f, false));
    }

    // 6. Motion-captured sparring characters (skeletal animation from mocap_ue5)
    struct MocapNpc {
        const char* name;
        const char* clip;
        Vec3 position;
        float yaw;
        float speed;
    } npcs[] = {
        {"Sparring Monk (Boxing Mocap)", "assets/animations/mocap_ue5/Boxing.fbx", {-4.0f, 0.0f, -6.5f}, 180.0f, 1.0f},
        {"Vanguard Duelist (Strike Mocap)", "assets/animations/mocap_ue5/Zombie Punching.fbx", {4.0f, 0.0f, -6.5f}, 180.0f, 1.0f},
        {"Ruins Sentinel (Idle Mocap)", "assets/animations/mocap_ue5/idle.fbx", {0.0f, 0.0f, -11.0f}, 180.0f, 0.85f}
    };
    for (int i = 0; i < 3; ++i) {
        Entity npc = CreateEntity(npcs[i].name);
        npc.GetTransform().Position = npcs[i].position;
        npc.GetTransform().Rotation = {0.0f, npcs[i].yaw, 0.0f};
        npc.AddSkeletalMesh(SkeletalMeshComponent(npcs[i].clip));
        npc.GetSkeletalMesh().ActiveClipIndex = 0;
        npc.GetSkeletalMesh().PlaybackSpeed = npcs[i].speed;
        npc.GetSkeletalMesh().Loop = true;
        npc.GetSkeletalMesh().IsPlaying = true;
        npc.AddCollider(ColliderComponent(ColliderType::Box, {0.7f, 1.8f, 0.7f}, false));
    }

    // 7. Player spawn anchor (identity is data-driven via IsPlayer)
    {
        Entity player = CreateEntity("ThirdPersonPlayer");
        player.GetTransform().Position = {0.0f, 0.0f, 6.0f};
        if (auto* playerRec = FindRecord(player.GetID())) playerRec->IsPlayer = true;
    }

    std::cout << "[HELA TEMPLATE] Verdant Ruins Mocap Showcase generated ("
              << GetEntities().size() << " actors, 3 mocap characters)." << std::endl;
}

void Scene::CreateEmeraldFjordSanctuaryScene() {
    Clear();
    m_CurrentScenePath = "assets/scenes/emerald_fjord_sanctuary.hela";

    SetTimeOfDay(17.4f);          // late golden hour
    SetFogDensity(0.14f);         // thin coastal haze
    SetSunIntensity(1.32f);
    SetWeaponsEnabled(true);

    // Gentle rolling meadow so the ground reads as real terrain instead of a flat quad.
    auto meadowHeight = [](float x, float z) {
        return 0.85f * std::sin(x * 0.085f) * std::cos(z * 0.075f)
             + 0.45f * std::sin((x + z) * 0.055f)
             + 0.30f * std::cos(x * 0.14f - z * 0.11f);
    };
    auto groundY = [&](float x, float z) { return meadowHeight(x, z); };

    // 1. Rolling meadow terrain (terrain component -> real grass/rock splat shading)
    {
        const int resolution = 128;
        const float worldSize = 240.0f;
        Entity meadow = CreateEntity("Fjord Meadow Ground");
        if (auto* record = FindRecord(meadow.GetID())) {
            record->HasTerrainComponent = true;
            record->TerrainData.Enabled = true;
            record->TerrainData.Resolution = resolution;
            record->TerrainData.WorldSize = worldSize;
            record->TerrainData.HeightScale = 10.0f;
            record->TerrainData.Heights.resize(static_cast<size_t>(resolution) * resolution);
            const float step = worldSize / static_cast<float>(resolution - 1);
            for (int z = 0; z < resolution; ++z) {
                for (int x = 0; x < resolution; ++x) {
                    const float worldX = (static_cast<float>(x) - (resolution - 1) * 0.5f) * step;
                    const float worldZ = (static_cast<float>(z) - (resolution - 1) * 0.5f) * step;
                    record->TerrainData.Heights[static_cast<size_t>(z) * resolution + x] =
                        meadowHeight(worldX, worldZ);
                }
            }
            record->TerrainData.PendingRestore = true;
        }
    }

    // 2. Coastal cliff ring framing the cove
    for (int i = 0; i < 5; ++i) {
        const float angle = static_cast<float>(i) * 72.0f;
        const float rad = ToRadians(angle);
        const float radius = 40.0f + static_cast<float>(i % 2) * 3.0f;
        const float x = std::cos(rad) * radius;
        const float z = std::sin(rad) * radius;
        Entity cliff = CreateEntity("Fjord Cliff Wall " + std::to_string(i + 1));
        cliff.GetTransform().Position = {x, groundY(x, z) - 2.2f, z};
        cliff.GetTransform().Rotation = {0.0f, angle + 90.0f, 0.0f};
        cliff.GetTransform().Scale = {2.6f + 0.35f * static_cast<float>(i % 4), 2.9f, 2.6f};
        cliff.AddMesh(MeshComponent("assets/models/polyhaven/coastal_cliff_02/coastal_cliff_02_1k.gltf",
                                    PBRMaterialType::PillarMarble));
        cliff.AddCollider(ColliderComponent(ColliderType::Box, {1.6f, 2.0f, 1.6f}, false));
    }

    // 3. Tree line: island trees, small trees and saplings around the meadow
    // Fir saplings are the lightest tree mesh in the Poly Haven catalogue (~433k tris),
    // so the forest ring uses them and one large island tree anchors the composition.
    for (int i = 0; i < 7; ++i) {
        const float angle = static_cast<float>(i) * 51.0f + 7.0f;
        const float rad = ToRadians(angle);
        const float radius = 15.0f + static_cast<float>((i * 5) % 12);
        const float x = std::cos(rad) * radius;
        const float z = std::sin(rad) * radius;
        const float scale = 2.4f + 0.28f * static_cast<float>(i % 4);
        Entity tree = CreateEntity("Fjord Fir " + std::to_string(i + 1));
        tree.GetTransform().Position = {x, groundY(x, z), z};
        tree.GetTransform().Rotation = {0.0f, angle * 2.0f + 15.0f, 0.0f};
        tree.GetTransform().Scale = {scale, scale, scale};
        tree.AddMesh(MeshComponent("assets/models/polyhaven/fir_sapling/fir_sapling_1k.gltf",
                                   PBRMaterialType::TeakWood));
        tree.AddCollider(ColliderComponent(ColliderType::Box, {0.9f, 3.0f, 0.9f}, false));
    }

    {
        Entity tree = CreateEntity("Ancient Island Tree");
        tree.GetTransform().Position = {-19.0f, groundY(-19.0f, -16.0f), -16.0f};
        tree.GetTransform().Rotation = {0.0f, 38.0f, 0.0f};
        tree.GetTransform().Scale = {2.6f, 2.6f, 2.6f};
        tree.AddMesh(MeshComponent("assets/models/polyhaven/island_tree_01/island_tree_01_1k.gltf",
                                   PBRMaterialType::TeakWood));
        tree.AddCollider(ColliderComponent(ColliderType::Box, {1.2f, 4.0f, 1.2f}, false));
    }

    // Fallen trunks and stumps for a lived-in forest floor
    {
        const Vec3 trunkPos[] = {{-9.0f, 0.0f, 12.5f}, {11.5f, 0.0f, -9.5f}, {-14.5f, 0.0f, -4.0f}};
        const float trunkYaw[] = {20.0f, 130.0f, -60.0f};
        for (int i = 0; i < 3; ++i) {
            Entity trunk = CreateEntity("Fallen Tree Trunk " + std::to_string(i + 1));
            trunk.GetTransform().Position = {trunkPos[i].x, groundY(trunkPos[i].x, trunkPos[i].z), trunkPos[i].z};
            trunk.GetTransform().Rotation = {0.0f, trunkYaw[i], 4.0f};
            trunk.GetTransform().Scale = {1.5f, 1.5f, 1.5f};
            trunk.AddMesh(MeshComponent("assets/models/polyhaven/dead_tree_trunk_02/dead_tree_trunk_02_1k.gltf",
                                        PBRMaterialType::TeakWood));
            trunk.AddCollider(ColliderComponent(ColliderType::Box, {1.6f, 0.5f, 0.6f}, false));
        }

        Entity stump = CreateEntity("Old Tree Stump");
        stump.GetTransform().Position = {4.5f, groundY(4.5f, -13.0f), -13.0f};
        stump.GetTransform().Rotation = {0.0f, 40.0f, 0.0f};
        stump.GetTransform().Scale = {1.2f, 1.2f, 1.2f};
        stump.AddMesh(MeshComponent("assets/models/polyhaven/tree_stump_02/tree_stump_02_1k.gltf",
                                    PBRMaterialType::TeakWood));
    }

    // 4. Weathered rocks scattered through the grass
    {
        const char* rockModels[] = {
            "assets/models/polyhaven/boulder_01/boulder_01_1k.gltf",
            "assets/models/polyhaven/coast_land_rocks_03/coast_land_rocks_03_1k.gltf",
            "assets/models/polyhaven/coast_rocks_05/coast_rocks_05_1k.gltf",
            "assets/models/polyhaven/coast_land_rocks_04/coast_land_rocks_04_1k.gltf"
        };
        const Vec3 rockPos[] = {
            {-8.5f, 0.0f, -3.0f}, {9.0f, 0.0f, 6.5f}, {-4.0f, 0.0f, -11.0f}, {14.0f, 0.0f, -2.0f},
            {-12.0f, 0.0f, 7.5f}, {2.5f, 0.0f, 15.0f}, {-2.0f, 0.0f, 8.0f}
        };
        for (int i = 0; i < 7; ++i) {
            const float scale = 0.9f + 0.25f * static_cast<float>(i % 4);
            Entity rock = CreateEntity("Fjord Boulder " + std::to_string(i + 1));
            rock.GetTransform().Position = {rockPos[i].x, groundY(rockPos[i].x, rockPos[i].z) - 0.15f, rockPos[i].z};
            rock.GetTransform().Rotation = {0.0f, 37.0f * static_cast<float>(i + 1), 5.0f};
            rock.GetTransform().Scale = {scale, scale * 0.9f, scale};
            rock.AddMesh(MeshComponent("assets/models/polyhaven/boulder_01/boulder_01_1k.gltf",
                                       PBRMaterialType::PillarMarble));
            rock.AddCollider(ColliderComponent(ColliderType::Box, {0.9f, 0.7f, 0.9f}, false));
        }
    }

    // 5. Cliff-side lookout camp: table, lanterns, stools, barrels and goblets
    {
        const float campX = 6.0f;
        const float campZ = 3.5f;
        const float campY = groundY(campX, campZ);

        Entity table = CreateEntity("Lookout Oak Table");
        table.GetTransform().Position = {campX, campY, campZ};
        table.GetTransform().Rotation = {0.0f, -28.0f, 0.0f};
        table.AddMesh(MeshComponent("assets/models/polyhaven/WoodenTable_01/WoodenTable_01_1k.gltf",
                                    PBRMaterialType::TeakWood));
        table.AddCollider(ColliderComponent(ColliderType::Box, {1.5f, 0.9f, 1.0f}, false));

        Entity lantern = CreateEntity("Lookout Lantern");
        lantern.GetTransform().Position = {campX - 0.55f, campY + 0.95f, campZ + 0.1f};
        lantern.GetTransform().Scale = {0.9f, 0.9f, 0.9f};
        lantern.AddMesh(MeshComponent("assets/models/polyhaven/Lantern_01/Lantern_01_1k.gltf",
                                      PBRMaterialType::RelicCyberGold));

        Entity lanternLight = CreateEntity("Lantern Warm Light");
        lanternLight.GetTransform().Position = {campX - 0.55f, campY + 1.25f, campZ + 0.1f};
        lanternLight.AddPointLight(PointLightComponent({1.0f, 0.66f, 0.30f}, 3.4f, 18.0f, true));

        Entity goblets = CreateEntity("Brass Goblets On Table");
        goblets.GetTransform().Position = {campX + 0.35f, campY + 0.92f, campZ - 0.25f};
        goblets.GetTransform().Scale = {0.7f, 0.7f, 0.7f};
        goblets.AddMesh(MeshComponent("assets/models/polyhaven/brass_goblets/brass_goblets_1k.gltf",
                                      PBRMaterialType::RelicCyberGold));

        Entity chess = CreateEntity("Abandoned Chess Set");
        chess.GetTransform().Position = {campX + 0.9f, campY + 0.92f, campZ + 0.4f};
        chess.GetTransform().Scale = {0.6f, 0.6f, 0.6f};
        chess.AddMesh(MeshComponent("assets/models/polyhaven/chess_set/chess_set_1k.gltf",
                                    PBRMaterialType::TeakWood));

        Entity stoolA = CreateEntity("Folding Wooden Stool (Left)");
        stoolA.GetTransform().Position = {campX - 1.7f, campY, campZ + 1.1f};
        stoolA.GetTransform().Rotation = {0.0f, 60.0f, 0.0f};
        stoolA.AddMesh(MeshComponent("assets/models/polyhaven/folding_wooden_stool/folding_wooden_stool_1k.gltf",
                                     PBRMaterialType::TeakWood));

        Entity stoolB = CreateEntity("Folding Wooden Stool (Right)");
        stoolB.GetTransform().Position = {campX + 1.9f, campY, campZ - 0.8f};
        stoolB.GetTransform().Rotation = {0.0f, -110.0f, 0.0f};
        stoolB.AddMesh(MeshComponent("assets/models/polyhaven/folding_wooden_stool/folding_wooden_stool_1k.gltf",
                                     PBRMaterialType::TeakWood));

        const Vec3 barrelPos[] = {{campX - 2.6f, 0.0f, campZ - 1.2f}, {campX - 2.1f, 0.0f, campZ - 2.0f}};
        for (int i = 0; i < 2; ++i) {
            Entity barrel = CreateEntity("Camp Barrel " + std::to_string(i + 1));
            barrel.GetTransform().Position = {barrelPos[i].x,
                                              groundY(barrelPos[i].x, barrelPos[i].z),
                                              barrelPos[i].z};
            barrel.GetTransform().Rotation = {0.0f, 26.0f * static_cast<float>(i + 1), 0.0f};
            barrel.AddMesh(MeshComponent(i == 0
                                             ? "assets/models/polyhaven/Barrel_01/Barrel_01_1k.gltf"
                                             : "assets/models/polyhaven/Barrel_02/Barrel_02_1k.gltf",
                                         PBRMaterialType::TeakWood));
            barrel.AddCollider(ColliderComponent(ColliderType::Box, {0.75f, 0.95f, 0.75f}, false));
        }
    }

    // 6. Central fire pit with warm light + cool rim accent for cinematic contrast
    {
        const float fireX = -6.5f;
        const float fireZ = -7.0f;
        const float fireY = groundY(fireX, fireZ);

        Entity firePit = CreateEntity("Fjord Fire Pit");
        firePit.GetTransform().Position = {fireX, fireY - 0.25f, fireZ};
        firePit.GetTransform().Scale = {1.2f, 1.2f, 1.2f};
        firePit.AddMesh(MeshComponent("assets/models/polyhaven/boulder_01/boulder_01_1k.gltf",
                                      PBRMaterialType::PillarMarble));

        Entity fireLight = CreateEntity("Fire Pit Flame Light");
        fireLight.GetTransform().Position = {fireX, fireY + 1.1f, fireZ};
        fireLight.AddPointLight(PointLightComponent({1.0f, 0.55f, 0.22f}, 5.0f, 26.0f, true));

        Entity fireLight2 = CreateEntity("Fire Pit Core Light");
        fireLight2.GetTransform().Position = {fireX, fireY + 0.45f, fireZ};
        fireLight2.AddPointLight(PointLightComponent({1.0f, 0.42f, 0.12f}, 2.6f, 12.0f, false));

        Entity accent = CreateEntity("Fjord Azure Accent Light");
        accent.GetTransform().Position = {0.0f, fireY + 3.0f, -22.0f};
        accent.AddPointLight(PointLightComponent({0.30f, 0.66f, 1.0f}, 3.2f, 30.0f, false));
    }

    // 7. Small meadow flowers for close-up detail
    {
        const char* flowerModels[] = {
            "assets/models/polyhaven/celandine_01/celandine_01_1k.gltf",
            "assets/models/polyhaven/dandelion_01/dandelion_01_1k.gltf"
        };
        const Vec3 flowerPos[] = {
            {-2.5f, 0.0f, 4.5f}, {1.5f, 0.0f, 6.0f}, {3.2f, 0.0f, -1.5f}, {-4.5f, 0.0f, 1.0f},
            {7.5f, 0.0f, 9.0f}, {-8.0f, 0.0f, 9.5f}, {0.5f, 0.0f, -4.5f}, {-1.0f, 0.0f, 11.0f}
        };
        for (int i = 0; i < 8; ++i) {
            Entity flower = CreateEntity("Meadow Flower " + std::to_string(i + 1));
            flower.GetTransform().Position = {flowerPos[i].x, groundY(flowerPos[i].x, flowerPos[i].z),
                                              flowerPos[i].z};
            flower.GetTransform().Rotation = {0.0f, 45.0f * static_cast<float>(i), 0.0f};
            flower.GetTransform().Scale = {1.4f, 1.4f, 1.4f};
            flower.AddMesh(MeshComponent(flowerModels[i % 2], PBRMaterialType::TeakWood));
        }
    }

    // 8. Motion-captured lookout sentinel
    {
        Entity sentinel = CreateEntity("Fjord Warden (Idle Mocap)");
        sentinel.GetTransform().Position = {2.0f, groundY(2.0f, -6.5f), -6.5f};
        sentinel.GetTransform().Rotation = {0.0f, 200.0f, 0.0f};
        sentinel.AddSkeletalMesh(SkeletalMeshComponent("assets/animations/mocap_ue5/idle.fbx"));
        sentinel.GetSkeletalMesh().ActiveClipIndex = 0;
        sentinel.GetSkeletalMesh().PlaybackSpeed = 0.9f;
        sentinel.GetSkeletalMesh().Loop = true;
        sentinel.GetSkeletalMesh().IsPlaying = true;
        sentinel.AddCollider(ColliderComponent(ColliderType::Box, {0.7f, 1.8f, 0.7f}, false));
    }

    // 9. Player spawn at the shoreline looking into the sanctuary
    {
        Entity player = CreateEntity("ThirdPersonPlayer");
        player.GetTransform().Position = {0.0f, groundY(0.0f, 16.0f), 16.0f};
        player.GetTransform().Rotation = {0.0f, 180.0f, 0.0f};
        if (auto* playerRec = FindRecord(player.GetID())) playerRec->IsPlayer = true;
    }

    std::cout << "[HELA TEMPLATE] Emerald Fjord Sanctuary generated ("
              << GetEntities().size() << " actors, Poly Haven CC0 photogrammetry)." << std::endl;
}

void Scene::CreateAlpineValleyTemplate() {
    Clear();
    m_CurrentScenePath = "assets/scenes/alpine_highlands_physics.hela";

    // 1. Stacked Physics Wooden Crates (Box Colliders with Mass = 4.0kg, Friction = 0.6)
    for (int i = 0; i < 4; ++i) {
        Entity crate = CreateEntity("Dynamic Physics Timber Crate #" + std::to_string(i + 1));
        crate.GetTransform().Position = {0.0f, 0.4f + i * 0.95f, -4.5f};
        crate.GetTransform().Scale = {0.9f, 0.9f, 0.9f};
        crate.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::TeakWood, true, 1.0f));
        RigidBodyComponent rb(true, PhysicsColliderType::Box, 4.0f, 0.25f);
        rb.BoxExtents = {0.45f, 0.45f, 0.45f};
        crate.AddRigidBody(rb);
    }

    // 2. Rolling Granite Boulder Spheres on Mountain Slope (Mass = 25.0kg, Restitution = 0.45)
    for (int i = 0; i < 3; ++i) {
        Entity boulder = CreateEntity("Rolling Granite Boulder #" + std::to_string(i + 1));
        boulder.GetTransform().Position = {-8.0f + i * 3.5f, 5.5f + i * 1.5f, -12.0f};
        boulder.GetTransform().Scale = {1.2f, 1.2f, 1.2f};
        boulder.AddMesh(MeshComponent(MeshShape::Sphere, PBRMaterialType::FloorCobblestone, true, 1.5f));
        RigidBodyComponent rb(true, PhysicsColliderType::Sphere, 25.0f, 0.45f);
        rb.SphereRadius = 0.6f;
        boulder.AddRigidBody(rb);
    }

    // 3. Destructible Explosive Alchemy Urns (Mass = 2.5kg)
    for (int i = 0; i < 4; ++i) {
        Entity urn = CreateEntity("Volatile Alchemy Urn #" + std::to_string(i + 1));
        urn.GetTransform().Position = {4.5f + (i % 2) * 1.4f, 0.5f, -2.0f + (i / 2) * 1.4f};
        urn.GetTransform().Scale = {0.85f, 0.85f, 0.85f};
        urn.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::RelicCyberGold));
        RigidBodyComponent rb(true, PhysicsColliderType::Box, 2.5f, 0.35f);
        rb.BoxExtents = {0.42f, 0.55f, 0.42f};
        urn.AddRigidBody(rb);
        urn.AddInteractive(InteractiveComponent(InteractiveType::DestructibleUrn, 0, true, 30.0f));
    }

    // 4. Central Sanctuary Altar Pedestal (Static Kinematic Body)
    Entity dais = CreateEntity("Alpine Sanctuary Megalith Altar");
    dais.GetTransform().Position = {0.0f, -0.15f, 0.0f};
    dais.GetTransform().Scale = {3.2f, 0.6f, 3.2f};
    dais.AddMesh(MeshComponent("assets/models/temple_altar.obj", PBRMaterialType::PillarMarble));
    RigidBodyComponent staticRb(false, PhysicsColliderType::Box, 0.0f, 0.1f);
    staticRb.BoxExtents = {1.6f, 0.3f, 1.6f};
    dais.AddRigidBody(staticRb);

    // 5. Nordic Runestone Pillars framing the valley
    for (int i = 0; i < 4; ++i) {
        float angle = i * (3.14159f * 0.5f) + 0.35f;
        float dist = 10.5f;
        Entity pillar = CreateEntity("Ancient Nordic Runestone Pillar #" + std::to_string(i + 1));
        pillar.GetTransform().Position = {std::cos(angle) * dist, 0.8f, std::sin(angle) * dist};
        pillar.GetTransform().Scale = {1.4f, 2.2f, 1.4f};
        pillar.AddMesh(MeshComponent("assets/models/greek_pillar.obj", PBRMaterialType::PillarMarble));
        RigidBodyComponent pillarRb(false, PhysicsColliderType::Box, 0.0f, 0.1f);
        pillarRb.BoxExtents = {0.7f, 2.2f, 0.7f};
        pillar.AddRigidBody(pillarRb);
    }

    // 6. Campfire & Lantern Warm Illumination
    Entity fire = CreateEntity("Alpine Explorer Campfire");
    fire.GetTransform().Position = {0.0f, 0.45f, 2.8f};
    fire.AddPointLight(PointLightComponent({1.0f, 0.55f, 0.15f}, 4.5f, 16.0f, true, 8.5f));

    std::cout << "[HELA TEMPLATE] Alpine Highlands Valley (Heightmap Terrain + Dynamic Physics Bodies) Generated!" << std::endl;
}

void Scene::CreateBattleRoyaleIslandTemplate() {
    Clear();
    m_CurrentScenePath = "assets/scenes/battle_royale_island.hela";
    m_Objective = "HELA ROYALE // Eliminate all 11 Operators & Stay inside the Shrinking Safe Zone!";
    SetNotification("HELA BATTLE ROYALE // ISLAND WARZONE (12 PLAYERS + LAN UDP)", 6.0f);

    auto hAt = [](float x, float z) -> float {
        return Terrain::SampleAlpineElevationAt(x, z, 18.0f);
    };

    // =========================================================================
    // 1. POI 1: Central Citadel Ruins & Sniper Command Altar (0, 0)
    // =========================================================================
    {
        Entity dais = CreateEntity("Citadel Central Command Altar");
        dais.GetTransform().Position = {0.0f, hAt(0.0f, 0.0f) + 0.25f, 0.0f};
        dais.GetTransform().Scale = {2.6f, 0.55f, 2.6f};
        dais.AddMesh(MeshComponent("assets/models/temple_altar.obj", PBRMaterialType::PillarMarble));

        // 4 Ancient Marble Columns framing the central citadel
        const Vec2 pillarSpots[4] = {{-6.5f, -6.5f}, {6.5f, -6.5f}, {-6.5f, 6.5f}, {6.5f, 6.5f}};
        for (int i = 0; i < 4; ++i) {
            float px = pillarSpots[i].x, pz = pillarSpots[i].y;
            Entity col = CreateEntity("Citadel Marble Column #" + std::to_string(i + 1));
            col.GetTransform().Position = {px, hAt(px, pz), pz};
            col.GetTransform().Scale = {1.15f, 1.35f, 1.15f};
            col.AddMesh(MeshComponent("assets/models/greek_pillar.obj", PBRMaterialType::PillarMarble));
        }

        // Ruined Tactical Stone Walls around the Citadel perimeter for gunfight peek cover
        Entity wallN = CreateEntity("Citadel North Ruined Cover Wall");
        wallN.GetTransform().Position = {0.0f, hAt(0.0f, -8.5f), -8.5f};
        wallN.GetTransform().Scale = {1.05f, 0.95f, 1.0f};
        wallN.AddMesh(MeshComponent("assets/models/ruined_wall.obj", PBRMaterialType::FloorCobblestone));

        Entity wallE = CreateEntity("Citadel East Ruined Cover Wall");
        wallE.GetTransform().Position = {9.0f, hAt(9.0f, 0.0f), 0.0f};
        wallE.GetTransform().Rotation = {0.0f, 90.0f, 0.0f};
        wallE.GetTransform().Scale = {1.05f, 0.95f, 1.0f};
        wallE.AddMesh(MeshComponent("assets/models/ruined_wall.obj", PBRMaterialType::FloorCobblestone));

        Entity wallW = CreateEntity("Citadel West Ruined Cover Wall");
        wallW.GetTransform().Position = {-9.0f, hAt(-9.0f, 0.0f), 0.0f};
        wallW.GetTransform().Rotation = {0.0f, -90.0f, 0.0f};
        wallW.GetTransform().Scale = {1.05f, 0.95f, 1.0f};
        wallW.AddMesh(MeshComponent("assets/models/ruined_wall.obj", PBRMaterialType::FloorCobblestone));

        // Leaning Sniper Ladder
        Entity ladder = CreateEntity("Citadel Sniper Ladder");
        ladder.GetTransform().Position = {-5.8f, hAt(-5.8f, -5.8f), -5.8f};
        ladder.GetTransform().Rotation = {14.0f, 45.0f, 0.0f};
        ladder.GetTransform().Scale = {1.25f, 1.25f, 1.25f};
        ladder.AddMesh(MeshComponent("assets/models/polyhaven/wooden_ladder/wooden_ladder_1k.gltf", PBRMaterialType::TeakWood));
    }

    // =========================================================================
    // 2. POI 2: North Military Checkpoint & Convoy Ambush (0, -21)
    // =========================================================================
    {
        Entity car1 = CreateEntity("Convoy Covered Vehicle North");
        car1.GetTransform().Position = {-4.2f, hAt(-4.2f, -20.5f), -20.5f};
        car1.GetTransform().Rotation = {0.0f, 22.0f, 0.0f};
        car1.GetTransform().Scale = {1.05f, 1.05f, 1.05f};
        car1.AddMesh(MeshComponent("assets/models/polyhaven/covered_car/covered_car_1k.gltf", PBRMaterialType::FloorCobblestone));

        Entity car2 = CreateEntity("Convoy Escort Vehicle South");
        car2.GetTransform().Position = {5.5f, hAt(5.5f, 19.5f), 19.5f};
        car2.GetTransform().Rotation = {0.0f, -35.0f, 0.0f};
        car2.GetTransform().Scale = {1.05f, 1.05f, 1.05f};
        car2.AddMesh(MeshComponent("assets/models/polyhaven/covered_car/covered_car_1k.gltf", PBRMaterialType::FloorCobblestone));

        // Concrete Jersey Barriers arranged as tactical gunfire bunkers
        const Vec3 barrierCoords[6] = {
            { 1.5f, -18.5f,  15.0f},
            {-1.8f, -18.0f, -18.0f},
            { 13.5f, -7.5f,  75.0f},
            {-13.5f,  7.0f, -65.0f},
            {-2.5f,  17.5f,  12.0f},
            { 2.5f,  17.8f, -14.0f}
        };
        for (int i = 0; i < 6; ++i) {
            float bx = barrierCoords[i].x;
            float bz = barrierCoords[i].y;
            Entity bar = CreateEntity("Tactical Concrete Road Barrier #" + std::to_string(i + 1));
            bar.GetTransform().Position = {bx, hAt(bx, bz), bz};
            bar.GetTransform().Rotation = {0.0f, barrierCoords[i].z, 0.0f};
            bar.GetTransform().Scale = {1.25f, 1.25f, 1.25f};
            bar.AddMesh(MeshComponent("assets/models/polyhaven/concrete_road_barrier/concrete_road_barrier_1k.gltf", PBRMaterialType::FloorCobblestone));
        }

        // Sandbag / Cement Fortifications & Barrels
        for (int i = 0; i < 6; ++i) {
            float angle = i * 1.047f + 0.3f;
            float rx = std::cos(angle) * 11.5f;
            float rz = std::sin(angle) * 11.5f;
            Entity barrel = CreateEntity("Fortification Iron Barrel #" + std::to_string(i + 1));
            barrel.GetTransform().Position = {rx, hAt(rx, rz), rz};
            barrel.GetTransform().Scale = {1.15f, 1.15f, 1.15f};
            barrel.AddMesh(MeshComponent("assets/models/polyhaven/Barrel_01/Barrel_01_1k.gltf", PBRMaterialType::TeakWood));
        }
    }

    // =========================================================================
    // 3. POI 3: West Shipwreck Cove & Naval Cannon Battery (-25, 6)
    // =========================================================================
    {
        Entity ship = CreateEntity("Grounded Dutch Warship Wreck");
        ship.GetTransform().Position = {-27.0f, hAt(-27.0f, 7.0f) - 0.3f, 7.0f};
        ship.GetTransform().Rotation = {5.0f, 38.0f, -7.0f};
        ship.GetTransform().Scale = {0.82f, 0.82f, 0.82f};
        ship.AddMesh(MeshComponent("assets/models/polyhaven/dutch_ship_medium/dutch_ship_medium_1k.gltf", PBRMaterialType::TeakWood));

        Entity cannon1 = CreateEntity("Coastal Artillery Cannon West");
        cannon1.GetTransform().Position = {-18.5f, hAt(-18.5f, 3.5f), 3.5f};
        cannon1.GetTransform().Rotation = {0.0f, 75.0f, 0.0f};
        cannon1.GetTransform().Scale = {1.25f, 1.25f, 1.25f};
        cannon1.AddMesh(MeshComponent("assets/models/polyhaven/cannon_01/cannon_01_1k.gltf", PBRMaterialType::FloorCobblestone));

        Entity cannon2 = CreateEntity("Coastal Artillery Cannon East");
        cannon2.GetTransform().Position = {19.0f, hAt(19.0f, -4.0f), -4.0f};
        cannon2.GetTransform().Rotation = {0.0f, -105.0f, 0.0f};
        cannon2.GetTransform().Scale = {1.25f, 1.25f, 1.25f};
        cannon2.AddMesh(MeshComponent("assets/models/polyhaven/cannon_01/cannon_01_1k.gltf", PBRMaterialType::FloorCobblestone));
    }

    // =========================================================================
    // 4. Rocky Cliff Outcrops & Natural Sniper Boulders
    // =========================================================================
    {
        const Vec3 rockSpots[10] = {
            {-16.0f, -14.0f,  25.0f},
            { 16.5f, -13.0f, -40.0f},
            {-19.0f,  15.0f, 110.0f},
            { 18.0f,  15.5f, -85.0f},
            { -9.5f, -24.0f,  15.0f},
            { 11.0f,  24.5f,  60.0f},
            {-26.0f,  -8.0f, 145.0f},
            { 26.5f,   7.5f, -25.0f},
            {  0.0f, -31.0f,   0.0f},
            {  0.0f,  31.0f, 180.0f}
        };
        for (int i = 0; i < 10; ++i) {
            float rx = rockSpots[i].x;
            float rz = rockSpots[i].y;
            Entity rock = CreateEntity("Island Granite Boulder Outcrop #" + std::to_string(i + 1));
            rock.GetTransform().Position = {rx, hAt(rx, rz) - 0.15f, rz};
            rock.GetTransform().Rotation = {0.0f, rockSpots[i].z, 0.0f};
            rock.GetTransform().Scale = {1.45f, 1.45f, 1.45f};
            const char* rModel = (i % 3 == 0)
                ? "assets/models/polyhaven/coast_rocks_05/coast_rocks_05_1k.gltf"
                : ((i % 3 == 1) ? "assets/models/polyhaven/coast_land_rocks_03/coast_land_rocks_03_1k.gltf"
                                : "assets/models/polyhaven/boulder_01/boulder_01_1k.gltf");
            rock.AddMesh(MeshComponent(rModel, PBRMaterialType::FloorCobblestone));
            rock.AddCollider(ColliderComponent(ColliderType::Box, {1.5f, 1.4f, 1.5f}, {0.0f, 0.9f, 0.0f}, true));
        }
    }

    // =========================================================================
    // 5. Lush Island Pine & Woodland Forest (32 Trees Anchored to Terrain)
    // =========================================================================
    {
        for (int i = 0; i < 32; ++i) {
            float ring = (i < 14) ? 20.0f : 35.0f;
            float countInRing = (i < 14) ? 14.0f : 18.0f;
            float idxInRing = (i < 14) ? static_cast<float>(i) : static_cast<float>(i - 14);
            float angle = (idxInRing / countInRing) * 2.0f * 3.14159265f + (i * 0.17f);
            float dist = ring + std::sin(static_cast<float>(i) * 2.3f) * 3.8f;

            float tx = std::cos(angle) * dist;
            float tz = std::sin(angle) * dist;
            float ty = hAt(tx, tz) - 0.10f;

            bool isFir = (i % 2 == 0);
            Entity tree = CreateEntity((isFir ? "Island Alpine Fir Tree #" : "Island Woodland Tree #") + std::to_string(i + 1));
            tree.GetTransform().Position = {tx, ty, tz};
            tree.GetTransform().Rotation = {0.0f, static_cast<float>((i * 47) % 360), 0.0f};
            float s = isFir ? (1.15f + (i % 3) * 0.18f) : (1.25f + (i % 3) * 0.15f);
            tree.GetTransform().Scale = {s, s, s};
            tree.AddMesh(MeshComponent(
                isFir ? "assets/models/polyhaven/fir_tree_01/fir_tree_01_1k.gltf"
                      : "assets/models/polyhaven/tree_small_02/tree_small_02_1k.gltf",
                PBRMaterialType::TeakWood));
            // Tight trunk collider so players can walk freely beneath the branches
            tree.AddCollider(ColliderComponent(ColliderType::Box, {0.42f, 2.2f, 0.42f}, {0.0f, 1.2f, 0.0f}, false));
        }
    }

    // =========================================================================
    // 6. Atmospheric Point Lights & Supply Beacons
    // =========================================================================
    {
        const Vec3 beaconPositions[4] = {
            {  0.0f, hAt(0.0f, 0.0f) + 1.4f,   0.0f},
            {  0.0f, hAt(0.0f, -19.0f) + 1.2f, -19.0f},
            {-18.0f, hAt(-18.0f, 4.0f) + 1.2f,   4.0f},
            { 18.0f, hAt(18.0f, -4.0f) + 1.2f,  -4.0f}
        };
        for (int i = 0; i < 4; ++i) {
            Entity lantern = CreateEntity("Warzone Supply Beacon Lantern #" + std::to_string(i + 1));
            lantern.GetTransform().Position = beaconPositions[i];
            lantern.GetTransform().Scale = {2.0f, 2.0f, 2.0f};
            lantern.AddMesh(MeshComponent("assets/models/polyhaven/Lantern_01/Lantern_01_1k.gltf", PBRMaterialType::RelicCyberGold));
            lantern.AddPointLight(PointLightComponent({1.0f, 0.68f, 0.22f}, 4.2f, 16.0f, true, 7.5f));
            ColliderComponent c(ColliderType::Box, {0.1f, 0.1f, 0.1f}, false, false);
            c.IsTrigger = true;
            lantern.AddCollider(c);
        }
    }

    std::cout << "[HELA BATTLE ROYALE] Generated 160m x 160m Island Warzone Map with Heightmap Terrain, 5 POIs & Forest Cover!" << std::endl;
}

// =============================================================================
// The Last of Us: Boston Quarantine Zone (Overgrown Metro Ruins)
// =============================================================================
void Scene::CreateTheLastOfUsQZTemplate() {
    Clear();
    m_CurrentScenePath = "assets/scenes/the_last_of_us_qz.hela";

    // Overcast, rain-washed late afternoon. Low sun, dense ground haze and a
    // desaturated teal/warm grade give the level its grounded, filmic mood.
    SetTimeOfDay(16.8f);
    SetFogDensity(0.95f);
    SetSunIntensity(0.62f);
    SetWeaponsEnabled(true);
    SetObjective("OBJECTIVE  //  Reach the north checkpoint. Scavenge. Survive the infected.");
    SetNotification("THE LAST OF US  //  OVERGROWN QZ  -  Crouch to evade Clickers. Listen for them. Scavenge to survive.", 10.0f);

    // -------------------------------------------------------------------------
    // Local construction helpers
    // -------------------------------------------------------------------------
    auto tintedMesh = [](MeshShape shape, const Vec3& color, float roughness,
                         float metallic, float triScale, float emissive) {
        MeshComponent m(shape, PBRMaterialType::FloorCobblestone, true, triScale);
        m.BaseColor = color;
        m.Roughness = roughness;
        m.Metallic = metallic;
        m.Emissive = emissive;
        return m;
    };

    auto solid = [&](const std::string& tag, const Vec3& pos, const Vec3& scale,
                     const Vec3& color, float roughness, float metallic, float triScale) {
        Entity e = CreateEntity(tag);
        e.GetTransform().Position = pos;
        e.GetTransform().Scale = scale;
        e.AddMesh(tintedMesh(MeshShape::Cube, color, roughness, metallic, triScale, 0.0f));
        e.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
        return e;
    };

    auto decor = [&](const std::string& tag, const Vec3& pos, const Vec3& scale,
                     const Vec3& color, float roughness, float metallic, float triScale) {
        Entity e = CreateEntity(tag);
        e.GetTransform().Position = pos;
        e.GetTransform().Scale = scale;
        e.AddMesh(tintedMesh(MeshShape::Cube, color, roughness, metallic, triScale, 0.0f));
        ColliderComponent c;
        c.Enabled = false;
        e.AddCollider(c);
        return e;
    };

    auto addProp = [&](const std::string& tag, const std::string& path, const Vec3& pos,
                       const Vec3& rot, const Vec3& scale, PBRMaterialType mat,
                       const Vec3& worldSize) {
        Entity e = CreateEntity(tag);
        e.GetTransform().Position = pos;
        e.GetTransform().Rotation = rot;
        e.GetTransform().Scale = scale;
        e.AddMesh(MeshComponent(path, mat));
        if (worldSize.x > 0.001f && worldSize.y > 0.001f && worldSize.z > 0.001f) {
            const Vec3 box = {
                worldSize.x / std::max(scale.x, 0.001f),
                worldSize.y / std::max(scale.y, 0.001f),
                worldSize.z / std::max(scale.z, 0.001f)
            };
            e.AddCollider(ColliderComponent(ColliderType::Box, box, false));
        } else {
            ColliderComponent c;
            c.Enabled = false;
            e.AddCollider(c);
        }
        return e;
    };

    auto addDecorProp = [&](const std::string& tag, const std::string& path, const Vec3& pos,
                            const Vec3& rot, const Vec3& scale, PBRMaterialType mat) {
        return addProp(tag, path, pos, rot, scale, mat, {0.0f, 0.0f, 0.0f});
    };

    auto addLight = [&](const std::string& tag, const Vec3& pos, const Vec3& color,
                        float intensity, float radius, bool flicker, float speed) {
        Entity e = CreateEntity(tag);
        e.GetTransform().Position = pos;
        e.AddPointLight(PointLightComponent(color, intensity, radius, flicker, speed));
    };

    auto addBrazier = [&](const std::string& tag, const Vec3& pos, const Vec3& lightColor) {
        Entity base = CreateEntity(tag + " Base");
        base.GetTransform().Position = {pos.x, pos.y + 0.38f, pos.z};
        base.GetTransform().Scale = {0.55f, 0.75f, 0.55f};
        base.AddMesh(MeshComponent(MeshShape::Cylinder, PBRMaterialType::FloorCobblestone, true, 1.0f));
        base.AddCollider(ColliderComponent(ColliderType::Box, {0.55f, 0.75f, 0.55f}, false));

        Entity flame = CreateEntity(tag + " Flame");
        flame.GetTransform().Position = {pos.x, pos.y + 1.04f, pos.z};
        flame.GetTransform().Scale = {0.34f, 0.48f, 0.34f};
        MeshComponent fm(MeshShape::Sphere, PBRMaterialType::RelicCyberGold, false, 1.0f);
        fm.Emissive = 4.0f;
        flame.AddMesh(fm);
        ColliderComponent c;
        c.Enabled = false;
        flame.AddCollider(c);

        addLight(tag + " Light", {pos.x, pos.y + 1.3f, pos.z}, lightColor, 3.2f, 13.0f, true, 7.0f);
    };

    auto addMocap = [&](const std::string& tag, const std::string& clip, const Vec3& pos,
                        float yaw, float speed, bool loop) {
        Entity npc = CreateEntity(tag);
        npc.GetTransform().Position = pos;
        npc.GetTransform().Rotation = {0.0f, yaw, 0.0f};
        npc.AddSkeletalMesh(SkeletalMeshComponent(clip));
        npc.GetSkeletalMesh().ActiveClipIndex = 0;
        npc.GetSkeletalMesh().PlaybackSpeed = speed;
        npc.GetSkeletalMesh().Loop = loop;
        npc.GetSkeletalMesh().IsPlaying = true;
        ColliderComponent c;
        c.Enabled = false;
        npc.AddCollider(c);
        return npc;
    };

    auto addWindow = [&](float x, float y, float z) {
        decor("Shattered Window Pane", {x, y, z}, {0.18f, 1.05f, 0.95f},
              {0.045f, 0.055f, 0.065f}, 0.22f, 0.05f, 1.0f);
        decor("Weathered Window Sill", {x, y - 0.62f, z}, {0.34f, 0.10f, 1.18f},
              {0.34f, 0.32f, 0.29f}, 0.86f, 0.0f, 1.5f);
    };

    // =========================================================================
    // 1. Ground: flooded avenue, raised sidewalks, puddles and rubble
    // =========================================================================
    solid("QZ Flooded Main Avenue", {0.0f, -0.62f, -36.0f}, {28.0f, 0.40f, 100.0f},
          {0.16f, 0.17f, 0.18f}, 0.30f, 0.18f, 5.0f);

    solid("QZ West Sidewalk", {-14.2f, -0.54f, -36.0f}, {3.6f, 0.42f, 100.0f},
          {0.30f, 0.29f, 0.27f}, 0.80f, 0.0f, 4.0f);
    solid("QZ East Sidewalk", {14.2f, -0.54f, -36.0f}, {3.6f, 0.42f, 100.0f},
          {0.30f, 0.29f, 0.27f}, 0.80f, 0.0f, 4.0f);

    // Standing rainwater catches the sky and neon — low roughness for SSR.
    const Vec3 puddleSpots[] = {
        {-2.4f, -38.0f, 4.6f}, {5.1f, -12.0f, 3.2f}, {-7.8f, -22.5f, 3.8f},
        {3.4f, -56.0f, 4.2f}, {-4.8f, -68.0f, 3.0f}, {8.6f, -74.0f, 4.4f},
        {0.6f, -46.0f, 5.2f}, {-10.8f, -30.0f, 2.6f}
    };
    for (int i = 0; i < 8; ++i) {
        decor("Standing Rainwater Puddle #" + std::to_string(i + 1),
              {puddleSpots[i].x, -0.405f, puddleSpots[i].z},
              {puddleSpots[i].y, 0.015f, puddleSpots[i].y * 0.72f},
              {0.11f, 0.14f, 0.17f}, 0.06f, 0.55f, 3.0f);
    }

    // Cracked slabs, mud banks and curb rubble break up the perfect plane.
    for (int i = 0; i < 12; ++i) {
        const float px = ((i % 2 == 0) ? -1.0f : 1.0f) * (5.0f + static_cast<float>((i * 7) % 9));
        const float pz = -6.0f - static_cast<float>(i) * 6.4f;
        decor("Cracked Asphalt Slab #" + std::to_string(i + 1),
              {px, -0.39f, pz}, {2.2f + static_cast<float>(i % 3), 0.06f, 1.4f},
              {0.21f, 0.20f, 0.19f}, 0.94f, 0.0f, 4.0f);
    }

    // =========================================================================
    // 2. Quarantine checkpoint gate across the south end of the avenue
    // =========================================================================
    solid("Checkpoint Concrete Wall West", {-9.0f, 1.8f, -7.0f}, {11.5f, 4.2f, 0.55f},
          {0.42f, 0.41f, 0.37f}, 0.92f, 0.0f, 3.0f);
    solid("Checkpoint Concrete Wall East", {9.0f, 1.8f, -7.0f}, {11.5f, 4.2f, 0.55f},
          {0.42f, 0.41f, 0.37f}, 0.92f, 0.0f, 3.0f);
    solid("Checkpoint Gate Header", {0.0f, 4.15f, -7.0f}, {6.6f, 0.42f, 0.62f},
          {0.26f, 0.27f, 0.28f}, 0.64f, 0.55f, 2.0f);
    solid("Checkpoint Gate Post West", {-3.1f, 2.1f, -7.0f}, {0.32f, 4.2f, 0.32f},
          {0.26f, 0.27f, 0.28f}, 0.58f, 0.60f, 2.0f);
    solid("Checkpoint Gate Post East", {3.1f, 2.1f, -7.0f}, {0.32f, 4.2f, 0.32f},
          {0.26f, 0.27f, 0.28f}, 0.58f, 0.60f, 2.0f);
    for (int i = 0; i < 13; ++i) {
        decor("Checkpoint Gate Rebar", {-3.0f + static_cast<float>(i) * 0.5f, 2.05f, -7.0f},
              {0.055f, 3.8f, 0.055f}, {0.18f, 0.18f, 0.17f}, 0.62f, 0.62f, 1.0f);
    }

    // Sign and warning lamps
    decor("Checkpoint Warning Sign", {0.0f, 5.1f, -7.05f}, {6.0f, 1.15f, 0.18f},
          {0.30f, 0.22f, 0.06f}, 0.78f, 0.10f, 1.0f);
    decor("Checkpoint Sign Stripe", {0.0f, 5.1f, -6.93f}, {6.05f, 0.10f, 0.05f},
          {0.82f, 0.58f, 0.08f}, 0.66f, 0.0f, 1.0f);
    addLight("Checkpoint Floodlight West", {-4.2f, 4.6f, -6.2f}, {1.0f, 0.72f, 0.38f}, 3.0f, 16.0f, true, 5.0f);
    addLight("Checkpoint Floodlight East", {4.2f, 4.6f, -6.2f}, {0.45f, 0.68f, 1.0f}, 2.4f, 15.0f, false, 1.0f);

    // Sandbags and Jersey barriers form a layered defensive line
    for (int row = 0; row < 2; ++row) {
        for (int i = 0; i < 7; ++i) {
            const float side = (i < 4) ? -1.0f : 1.0f;
            const float x = side * (4.2f + static_cast<float>(i % 4) * 0.85f);
            addDecorProp("Checkpoint Sandbag " + std::to_string(row) + "-" + std::to_string(i),
                "assets/models/polyhaven/cement_bag/cement_bag_1k.gltf",
                {x, -0.34f + row * 0.30f, -6.4f + row * 0.32f},
                {0.0f, static_cast<float>((i * 23) % 180), 4.0f},
                {0.82f, 0.42f, 0.62f}, PBRMaterialType::FloorCobblestone);
        }
    }

    // Guard tower west of the gate
    solid("Checkpoint Tower Platform", {-11.6f, 4.25f, -3.0f}, {4.0f, 0.28f, 4.0f},
          {0.30f, 0.29f, 0.27f}, 0.84f, 0.0f, 2.0f);
    solid("Checkpoint Tower Roof", {-11.6f, 6.0f, -3.0f}, {4.4f, 0.22f, 4.4f},
          {0.22f, 0.22f, 0.21f}, 0.76f, 0.20f, 2.0f);
    const Vec3 towerLegs[4] = {{-13.2f, 2.1f, -4.6f}, {-10.0f, 2.1f, -4.6f},
                               {-13.2f, 2.1f, -1.4f}, {-10.0f, 2.1f, -1.4f}};
    for (int i = 0; i < 4; ++i) {
        solid("Checkpoint Tower Leg #" + std::to_string(i + 1), towerLegs[i],
              {0.24f, 4.2f, 0.24f}, {0.24f, 0.24f, 0.23f}, 0.70f, 0.40f, 1.0f);
    }
    addDecorProp("Checkpoint Tower Ladder", "assets/models/polyhaven/wooden_ladder/wooden_ladder_1k.gltf",
                 {-9.85f, 2.1f, -3.0f}, {0.0f, -90.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, PBRMaterialType::TeakWood);

    // =========================================================================
    // 3. Ruined tenements, storefronts, fire escapes and distant skyline
    // =========================================================================
    struct Block { const char* tag; Vec3 pos; Vec3 scale; Vec3 color; };
    const Block blocks[] = {
        {"Ruined Tenement West A", {-20.0f, 5.0f,   2.0f}, {12.0f, 11.0f, 18.0f}, {0.33f, 0.25f, 0.21f}},
        {"Ruined Tenement West B", {-21.0f, 7.5f, -24.0f}, {14.0f, 16.0f, 22.0f}, {0.29f, 0.27f, 0.24f}},
        {"Ruined Tenement West C", {-22.0f, 9.0f, -56.0f}, {16.0f, 19.0f, 20.0f}, {0.32f, 0.28f, 0.23f}},
        {"Ruined Tenement East A", { 20.0f, 4.5f,  -6.0f}, {12.0f, 10.0f, 20.0f}, {0.31f, 0.26f, 0.22f}},
        {"Ruined Tenement East B", { 21.0f, 6.5f, -30.0f}, {14.0f, 14.0f, 24.0f}, {0.28f, 0.29f, 0.27f}},
        {"Ruined Tenement East C", { 22.0f, 7.5f, -58.0f}, {16.0f, 16.0f, 22.0f}, {0.34f, 0.27f, 0.22f}}
    };
    for (const auto& b : blocks) {
        solid(b.tag, b.pos, b.scale, b.color, 0.92f, 0.0f, 4.0f);
        // Parapet lip
        decor(std::string(b.tag) + " Parapet", {b.pos.x, b.pos.y + b.scale.y * 0.5f + 0.18f, b.pos.z},
              {b.scale.x + 0.4f, 0.35f, b.scale.z + 0.4f}, {0.24f, 0.23f, 0.21f}, 0.90f, 0.0f, 3.0f);
    }

    // Window grids on the avenue-facing facades
    const float westWindowZ[] = {3.0f, -0.5f, -4.0f, -16.0f, -20.0f, -27.0f, -32.0f,
                                 -48.0f, -53.0f, -59.0f, -64.0f};
    for (float z : westWindowZ) {
        addWindow(-13.92f, 3.1f, z);
        addWindow(-13.92f, 5.7f, z);
        if (z < -8.0f) addWindow(-13.92f, 8.3f, z);
    }
    const float eastWindowZ[] = {1.0f, -3.5f, -11.0f, -18.0f, -23.0f, -30.0f,
                                 -37.0f, -49.0f, -55.0f, -61.0f, -67.0f};
    for (float z : eastWindowZ) {
        addWindow(13.92f, 3.0f, z);
        addWindow(13.92f, 5.6f, z);
        if (z < -8.0f) addWindow(13.92f, 8.2f, z);
    }

    // Ground-floor storefronts with awnings
    const float storeZ[4] = {3.5f, -18.0f, -33.0f, -60.0f};
    const Vec3 awningColor[4] = {{0.30f, 0.08f, 0.06f}, {0.10f, 0.22f, 0.20f},
                                  {0.28f, 0.20f, 0.06f}, {0.12f, 0.14f, 0.24f}};
    for (int i = 0; i < 4; ++i) {
        const float side = (i % 2 == 0) ? -1.0f : 1.0f;
        decor("Storefront Glass " + std::to_string(i + 1),
              {side * 13.9f, 1.75f, storeZ[i]}, {0.16f, 2.6f, 5.6f},
              {0.04f, 0.05f, 0.06f}, 0.10f, 0.20f, 1.0f);
        decor("Storefront Awning " + std::to_string(i + 1),
              {side * 13.4f, 3.25f, storeZ[i]}, {1.4f, 0.12f, 6.0f},
              awningColor[i], 0.88f, 0.0f, 1.5f);
        decor("Storefront Sign " + std::to_string(i + 1),
              {side * 13.42f, 3.85f, storeZ[i]}, {0.12f, 0.85f, 4.2f},
              {0.22f, 0.20f, 0.16f}, 0.82f, 0.10f, 1.0f);
    }

    // Fire escapes: catwalks, railings and ladders climbing the facades
    for (int i = 0; i < 4; ++i) {
        const float side = (i % 2 == 0) ? -1.0f : 1.0f;
        const float z = (i < 2) ? -10.0f - static_cast<float>(i) * 22.0f : -26.0f - static_cast<float>(i) * 16.0f;
        for (int level = 0; level < 2; ++level) {
            const float y = 4.3f + static_cast<float>(level) * 3.2f;
            decor("Fire Escape Catwalk", {side * 13.35f, y, z}, {1.7f, 0.10f, 4.2f},
                  {0.18f, 0.19f, 0.20f}, 0.60f, 0.62f, 1.5f);
            decor("Fire Escape Railing", {side * 12.65f, y + 0.55f, z}, {0.08f, 1.1f, 4.2f},
                  {0.14f, 0.15f, 0.16f}, 0.55f, 0.70f, 1.0f);
        }
    }
    addDecorProp("Fire Escape Ladder West", "assets/models/polyhaven/wooden_ladder/wooden_ladder_1k.gltf",
                 {-13.2f, 2.0f, -19.5f}, {0.0f, 0.0f, 0.0f}, {1.05f, 1.05f, 1.05f}, PBRMaterialType::TeakWood);
    addDecorProp("Fire Escape Ladder East", "assets/models/polyhaven/wooden_ladder/wooden_ladder_1k.gltf",
                 {13.2f, 2.0f, -31.5f}, {0.0f, 0.0f, 0.0f}, {1.05f, 1.05f, 1.05f}, PBRMaterialType::TeakWood);

    // Distant city blocks fade into the haze
    const Block skyline[] = {
        {"Distant Skyline Block A", {-38.0f, 13.0f,   4.0f}, {16.0f, 27.0f, 26.0f}, {0.24f, 0.26f, 0.28f}},
        {"Distant Skyline Block B", { 38.0f, 16.0f, -18.0f}, {18.0f, 33.0f, 30.0f}, {0.22f, 0.24f, 0.27f}},
        {"Distant Skyline Block C", {-40.0f, 11.0f, -48.0f}, {18.0f, 23.0f, 30.0f}, {0.23f, 0.25f, 0.26f}},
        {"Distant Skyline Block D", { 41.0f, 18.0f, -66.0f}, {18.0f, 37.0f, 32.0f}, {0.21f, 0.23f, 0.26f}},
        {"Distant Skyline Block E", {  0.0f, 10.0f, -112.0f}, {46.0f, 21.0f, 22.0f}, {0.22f, 0.24f, 0.26f}}
    };
    for (const auto& b : skyline) {
        decor(b.tag, b.pos, b.scale, b.color, 0.95f, 0.0f, 6.0f);
    }

    // =========================================================================
    // 4. Collapsed elevated overpass and support piers
    // =========================================================================
    solid("Overpass Deck West", {-13.0f, 6.2f, -39.0f}, {22.0f, 0.85f, 10.0f},
          {0.28f, 0.28f, 0.27f}, 0.90f, 0.0f, 4.0f);
    solid("Overpass Deck East", { 13.0f, 6.2f, -39.0f}, {22.0f, 0.85f, 10.0f},
          {0.28f, 0.28f, 0.27f}, 0.90f, 0.0f, 4.0f);
    decor("Overpass Collapsed Rebar West", {-1.5f, 5.9f, -39.0f}, {1.6f, 0.14f, 8.4f},
          {0.42f, 0.22f, 0.12f}, 0.62f, 0.65f, 1.0f);
    decor("Overpass Collapsed Rebar East", { 1.4f, 5.6f, -39.0f}, {1.4f, 0.12f, 6.0f},
          {0.42f, 0.22f, 0.12f}, 0.62f, 0.65f, 1.0f);
    for (int side = 0; side < 2; ++side) {
        const float sx = (side == 0) ? -1.0f : 1.0f;
        for (int i = 0; i < 3; ++i) {
            const float px = sx * (8.0f + static_cast<float>(i) * 8.0f);
            solid("Overpass Pier " + std::to_string(side) + "-" + std::to_string(i),
                  {px, 2.8f, -39.0f}, {1.5f, 6.2f, 1.5f}, {0.34f, 0.33f, 0.31f}, 0.93f, 0.0f, 2.5f);
        }
        decor("Overpass Guard Rail", {sx * 13.0f, 6.95f, -39.0f}, {2.2f, 0.16f, 9.6f},
              {0.22f, 0.23f, 0.24f}, 0.64f, 0.60f, 1.5f);
    }
    addProp("Overpass Rubble Boulder", "assets/models/polyhaven/boulder_01/boulder_01_1k.gltf",
            {0.5f, -0.1f, -39.2f}, {0.0f, 32.0f, 8.0f}, {2.6f, 2.0f, 2.4f},
            PBRMaterialType::PillarMarble, {3.0f, 2.2f, 2.8f});
    addBrazier("Overpass Fire Barrel", {5.4f, -0.42f, -36.4f}, {1.0f, 0.46f, 0.16f});

    // =========================================================================
    // 5. Subway entrance, flooded stairwell and dead escalator
    // =========================================================================
    solid("Subway Portal Header", {-12.4f, 3.5f, -54.0f}, {4.8f, 0.62f, 1.4f},
          {0.30f, 0.29f, 0.27f}, 0.90f, 0.0f, 2.0f);
    solid("Subway Portal West", {-14.6f, 1.7f, -54.0f}, {0.55f, 3.8f, 1.4f},
          {0.30f, 0.29f, 0.27f}, 0.90f, 0.0f, 2.0f);
    solid("Subway Portal East", {-10.2f, 1.7f, -54.0f}, {0.55f, 3.8f, 1.4f},
          {0.30f, 0.29f, 0.27f}, 0.90f, 0.0f, 2.0f);
    decor("Subway Void", {-12.4f, 1.6f, -54.5f}, {3.8f, 3.4f, 0.35f},
          {0.015f, 0.018f, 0.022f}, 0.30f, 0.0f, 1.0f);
    for (int i = 0; i < 4; ++i) {
        decor("Subway Step " + std::to_string(i + 1),
              {-12.4f, -0.36f + static_cast<float>(i) * 0.03f, -53.4f - static_cast<float>(i) * 0.55f},
              {3.4f, 0.10f + static_cast<float>(i) * 0.03f, 0.55f},
              {0.24f, 0.24f, 0.23f}, 0.92f, 0.0f, 2.0f);
    }
    decor("Subway Emergency Sign", {-12.4f, 3.55f, -53.25f}, {2.2f, 0.42f, 0.12f},
          {0.10f, 0.32f, 0.24f}, 0.58f, 0.10f, 1.0f);
    addLight("Subway Sickly Fluorescent", {-12.4f, 2.6f, -54.2f}, {0.32f, 0.78f, 0.58f}, 2.2f, 12.0f, true, 11.0f);

    // =========================================================================
    // 6. North quarantine wall, watchtowers and Firefly graffiti
    // =========================================================================
    solid("North QZ Wall West", {-10.5f, 3.0f, -82.0f}, {20.5f, 6.0f, 1.2f},
          {0.39f, 0.38f, 0.35f}, 0.95f, 0.0f, 4.0f);
    solid("North QZ Wall East", { 10.5f, 3.0f, -82.0f}, {20.5f, 6.0f, 1.2f},
          {0.39f, 0.38f, 0.35f}, 0.95f, 0.0f, 4.0f);
    solid("North QZ Wall Header", {0.0f, 5.9f, -82.0f}, {6.0f, 0.8f, 1.3f},
          {0.33f, 0.32f, 0.30f}, 0.92f, 0.0f, 3.0f);
    decor("Firefly Graffiti Emblem", {-4.6f, 3.2f, -81.36f}, {2.2f, 1.8f, 0.10f},
          {0.92f, 0.55f, 0.10f}, 0.72f, 0.0f, 1.0f);
    decor("Firefly Graffiti Tag", {4.2f, 2.5f, -81.36f}, {3.4f, 0.9f, 0.10f},
          {0.80f, 0.28f, 0.08f}, 0.78f, 0.0f, 1.0f);

    for (int side = 0; side < 2; ++side) {
        const float sx = (side == 0) ? -1.0f : 1.0f;
        const float tx = sx * 9.0f;
        solid("North Watchtower Platform " + std::to_string(side), {tx, 5.4f, -78.5f},
              {3.4f, 0.30f, 3.4f}, {0.26f, 0.25f, 0.23f}, 0.86f, 0.0f, 2.0f);
        solid("North Watchtower Roof " + std::to_string(side), {tx, 7.2f, -78.5f},
              {3.8f, 0.24f, 3.8f}, {0.18f, 0.18f, 0.17f}, 0.80f, 0.25f, 2.0f);
        const Vec3 legOffsets[4] = {{-1.4f, 0.0f, -1.4f}, {1.4f, 0.0f, -1.4f},
                                    {-1.4f, 0.0f, 1.4f}, {1.4f, 0.0f, 1.4f}};
        for (int i = 0; i < 4; ++i) {
            solid("North Watchtower Leg " + std::to_string(side) + "-" + std::to_string(i),
                  {tx + legOffsets[i].x, 2.7f, -78.5f + legOffsets[i].z}, {0.22f, 5.4f, 0.22f},
                  {0.22f, 0.22f, 0.21f}, 0.72f, 0.40f, 1.0f);
        }
        addLight("North Watchtower Lamp " + std::to_string(side), {tx, 6.2f, -77.8f},
                 (side == 0) ? Vec3{1.0f, 0.74f, 0.40f} : Vec3{0.55f, 0.75f, 1.0f},
                 2.4f, 18.0f, false, 1.0f);
    }
    addBrazier("North Gate Fire", {-2.8f, -0.42f, -79.0f}, {1.0f, 0.52f, 0.18f});

    // =========================================================================
    // 7. Abandoned vehicles, cover and scavenger camps
    // =========================================================================
    const Vec3 carData[8] = {
        {-3.2f, -0.40f, -14.0f}, { 4.5f, -0.40f, -26.0f}, {-2.8f, -0.40f, -44.0f},
        { 3.5f, -0.40f, -60.0f}, { 7.2f, -0.40f, -71.0f}, {-6.4f, -0.40f, -69.0f},
        {-8.4f, -0.40f, -33.0f}, { 8.8f, -0.40f, -16.0f}
    };
    const float carYaws[8] = { 25.0f, -38.0f, 15.0f, -110.0f, 72.0f, -24.0f, 108.0f, -160.0f };
    for (int i = 0; i < 8; ++i) {
        addProp("Abandoned Rusted Vehicle #" + std::to_string(i + 1),
                "assets/models/polyhaven/covered_car/covered_car_1k.gltf",
                carData[i], {0.0f, carYaws[i], (i % 3 == 0) ? 4.0f : 0.0f},
                {1.02f, 1.02f, 1.02f}, PBRMaterialType::FloorCobblestone,
                {2.2f, 1.4f, 4.2f});
    }

    const Vec3 barrierSpots[10] = {
        {-1.5f, -0.42f,  -8.0f}, { 2.0f, -0.42f,  -8.2f}, {-4.0f, -0.42f, -20.0f},
        { 5.2f, -0.42f, -32.0f}, {-1.8f, -0.42f, -38.0f}, { 2.2f, -0.42f, -50.0f},
        {-4.5f, -0.42f, -64.0f}, { 0.0f, -0.42f, -70.0f}, {-7.5f, -0.42f, -52.0f},
        { 8.0f, -0.42f, -46.0f}
    };
    for (int i = 0; i < 10; ++i) {
        addProp("Concrete Cover Barrier #" + std::to_string(i + 1),
                (i % 3 == 2) ? "assets/models/polyhaven/concrete_road_barrier_02/concrete_road_barrier_02_1k.gltf"
                             : "assets/models/polyhaven/concrete_road_barrier/concrete_road_barrier_1k.gltf",
                barrierSpots[i], {0.0f, (i % 2 == 0) ? 12.0f : -15.0f, 0.0f},
                {1.22f, 1.22f, 1.22f}, PBRMaterialType::FloorCobblestone,
                {1.9f, 1.1f, 0.7f});
    }

    // South camp: checkpoint supplies, folding furniture and a dead radio
    addProp("Checkpoint Folding Table", "assets/models/polyhaven/WoodenTable_01/WoodenTable_01_1k.gltf",
            {-9.0f, -0.30f, -10.5f}, {0.0f, 18.0f, 0.0f}, {1.0f, 1.0f, 1.0f},
            PBRMaterialType::TeakWood, {1.7f, 0.9f, 1.1f});
    addDecorProp("Checkpoint Ammo Box", "assets/models/polyhaven/ammo_box/ammo_box_1k.gltf",
                 {-8.4f, 0.30f, -10.5f}, {0.0f, 35.0f, 0.0f}, {0.62f, 0.62f, 0.62f},
                 PBRMaterialType::RelicCyberGold);
    addDecorProp("Checkpoint Rifle", "assets/models/polyhaven/bolt_action_rifle_7_62/bolt_action_rifle_7_62_1k.gltf",
                 {-9.5f, 0.34f, -10.3f}, {0.0f, 96.0f, 0.0f}, {0.58f, 0.58f, 0.58f},
                 PBRMaterialType::RelicCyberGold);
    addDecorProp("Checkpoint Megaphone", "assets/models/polyhaven/Megaphone_01/Megaphone_01_1k.gltf",
                 {-9.9f, 0.30f, -10.9f}, {0.0f, -25.0f, 0.0f}, {0.55f, 0.55f, 0.55f},
                 PBRMaterialType::RelicCyberGold);
    addDecorProp("Checkpoint Stool", "assets/models/polyhaven/folding_wooden_stool/folding_wooden_stool_1k.gltf",
                 {-7.4f, -0.40f, -9.7f}, {0.0f, 70.0f, 0.0f}, {0.82f, 0.82f, 0.82f},
                 PBRMaterialType::TeakWood);

    // Mid-street storefront camp
    addProp("Scavenger Armchair", "assets/models/polyhaven/ArmChair_01/ArmChair_01_1k.gltf",
            {-9.5f, -0.40f, -16.0f}, {0.0f, 45.0f, 0.0f}, {1.15f, 1.15f, 1.15f},
            PBRMaterialType::TeakWood, {1.4f, 1.2f, 1.2f});
    addDecorProp("Scavenger Television", "assets/models/polyhaven/Television_01/Television_01_1k.gltf",
                 {10.2f, 0.20f, -20.0f}, {0.0f, -60.0f, 0.0f}, {0.90f, 0.90f, 0.90f},
                 PBRMaterialType::RelicCyberGold);
    addProp("Scavenger Shelf", "assets/models/polyhaven/Shelf_01/Shelf_01_1k.gltf",
            {11.5f, -0.40f, -23.0f}, {0.0f, -90.0f, 0.0f}, {1.0f, 1.0f, 1.0f},
            PBRMaterialType::TeakWood, {1.2f, 1.8f, 0.5f});
    addDecorProp("Scavenger Cash Register", "assets/models/polyhaven/CashRegister_01/CashRegister_01_1k.gltf",
                 {10.4f, 0.62f, -23.0f}, {0.0f, -90.0f, 0.0f}, {0.72f, 0.72f, 0.72f},
                 PBRMaterialType::RelicCyberGold);
    addDecorProp("Scavenger Barber Chair", "assets/models/polyhaven/BarberShopChair_01/BarberShopChair_01_1k.gltf",
                 {-11.0f, -0.40f, -27.0f}, {0.0f, 120.0f, 0.0f}, {0.92f, 0.92f, 0.92f},
                 PBRMaterialType::TeakWood);

    // North camp beneath the wall
    addProp("North Camp Table", "assets/models/polyhaven/WoodenTable_03/WoodenTable_03_1k.gltf",
            {-7.0f, -0.34f, -68.0f}, {0.0f, -12.0f, 0.0f}, {1.0f, 1.0f, 1.0f},
            PBRMaterialType::TeakWood, {1.8f, 0.9f, 1.2f});
    addDecorProp("North Camp Lantern", "assets/models/polyhaven/Lantern_01/Lantern_01_1k.gltf",
                 {-6.4f, 0.72f, -68.0f}, {0.0f, 20.0f, 0.0f}, {1.1f, 1.1f, 1.1f},
                 PBRMaterialType::RelicCyberGold);
    addDecorProp("North Camp Chess Set", "assets/models/polyhaven/chess_set/chess_set_1k.gltf",
                 {-7.4f, 0.42f, -68.2f}, {0.0f, -10.0f, 0.0f}, {0.58f, 0.58f, 0.58f},
                 PBRMaterialType::RelicCyberGold);
    addDecorProp("North Camp Ukulele", "assets/models/polyhaven/Ukulele_01/Ukulele_01_1k.gltf",
                 {-5.9f, 0.18f, -67.3f}, {78.0f, 25.0f, 12.0f}, {0.85f, 0.85f, 0.85f},
                 PBRMaterialType::TeakWood);

    // =========================================================================
    // 8. Street debris, urban props and small stories
    // =========================================================================
    const Vec3 barrelSpots[] = {{-6.8f, -0.35f, -9.5f}, {-5.9f, -0.35f, -9.1f},
                                {9.0f, -0.35f, -35.0f}, {-9.4f, -0.35f, -56.0f},
                                {6.0f, -0.35f, -66.0f}, {11.0f, -0.35f, -72.0f}};
    for (int i = 0; i < 6; ++i) {
        addProp("Rusted Barrel #" + std::to_string(i + 1),
                (i % 2 == 0) ? "assets/models/polyhaven/Barrel_01/Barrel_01_1k.gltf"
                             : "assets/models/polyhaven/Barrel_02/Barrel_02_1k.gltf",
                barrelSpots[i], {0.0f, 22.0f * static_cast<float>(i + 1), 0.0f},
                {0.95f, 0.95f, 0.95f}, PBRMaterialType::TeakWood, {0.75f, 0.95f, 0.75f});
    }

    addProp("Overflowing Trash Can", "assets/models/polyhaven/metal_trash_can/metal_trash_can_1k.gltf",
            {5.8f, -0.38f, -8.8f}, {0.0f, 25.0f, 0.0f}, {1.0f, 1.0f, 1.0f},
            PBRMaterialType::RelicCyberGold, {0.6f, 1.0f, 0.6f});
    addProp("Fallen Trash Can", "assets/models/polyhaven/metal_trash_can/metal_trash_can_1k.gltf",
            {-8.8f, -0.20f, -38.5f}, {0.0f, 70.0f, 78.0f}, {0.95f, 0.95f, 0.95f},
            PBRMaterialType::RelicCyberGold, {0.7f, 0.7f, 1.0f});
    addProp("Abandoned Wheelchair", "assets/models/polyhaven/wheelchair_01/wheelchair_01_1k.gltf",
            {8.2f, -0.36f, -42.0f}, {0.0f, -142.0f, 0.0f}, {0.95f, 0.95f, 0.95f},
            PBRMaterialType::RelicCyberGold, {0.7f, 1.1f, 0.9f});
    addProp("Cracked Fire Hydrant", "assets/models/polyhaven/fire_hydrant/fire_hydrant_1k.gltf",
            {-12.9f, -0.34f, -18.0f}, {0.0f, 40.0f, 0.0f}, {1.0f, 1.0f, 1.0f},
            PBRMaterialType::RelicCyberGold, {0.45f, 0.8f, 0.45f});
    addProp("Old Tyre", "assets/models/polyhaven/old_tyre/old_tyre_1k.gltf",
            {4.2f, -0.30f, -38.8f}, {82.0f, 15.0f, 0.0f}, {1.0f, 1.0f, 1.0f},
            PBRMaterialType::FloorCobblestone, {0.8f, 0.25f, 0.8f});
    addDecorProp("Rusted Wheel Rim", "assets/models/polyhaven/rusted_wheel_rim_02/rusted_wheel_rim_02_1k.gltf",
                 {2.6f, -0.10f, -40.2f}, {72.0f, 20.0f, 0.0f}, {1.0f, 1.0f, 1.0f},
                 PBRMaterialType::RelicCyberGold);
    addProp("Water Manhole Cover", "assets/models/polyhaven/water_manhole_cover/water_manhole_cover_1k.gltf",
            {-0.5f, -0.405f, -18.0f}, {0.0f, 10.0f, 0.0f}, {1.0f, 1.0f, 1.0f},
            PBRMaterialType::FloorCobblestone, {0.9f, 0.05f, 0.9f});
    addDecorProp("Wet Floor Sign", "assets/models/polyhaven/WetFloorSign_01/WetFloorSign_01_1k.gltf",
                 {-6.0f, -0.36f, -30.5f}, {0.0f, 30.0f, 0.0f}, {1.0f, 1.0f, 1.0f},
                 PBRMaterialType::RelicCyberGold);
    addDecorProp("Spray Paint Bottles", "assets/models/polyhaven/spray_paint_bottles_02/spray_paint_bottles_02_1k.gltf",
                 {7.6f, -0.36f, -65.0f}, {0.0f, -20.0f, 0.0f}, {0.85f, 0.85f, 0.85f},
                 PBRMaterialType::RelicCyberGold);

    // Cardboard, cement bags and debris piles
    const Vec3 boxSpots[] = {{-7.6f, -0.30f, -12.5f}, {-6.6f, -0.30f, -12.0f},
                             {7.2f, -0.30f, -27.5f}, {8.1f, -0.30f, -28.2f},
                             {-10.2f, -0.30f, -62.0f}, {-9.2f, -0.30f, -62.6f}};
    for (int i = 0; i < 6; ++i) {
        addProp("Cardboard Box #" + std::to_string(i + 1),
                "assets/models/polyhaven/cardboard_box_01/cardboard_box_01_1k.gltf",
                boxSpots[i], {0.0f, 18.0f * static_cast<float>(i), 0.0f},
                {0.8f + 0.1f * static_cast<float>(i % 3), 0.8f, 0.8f},
                PBRMaterialType::TeakWood, {0.7f, 0.7f, 0.7f});
    }
    const Vec3 bagSpots[] = {{-11.4f, -0.30f, -11.0f}, {11.8f, -0.30f, -22.0f},
                             {-11.8f, -0.30f, -59.0f}, {9.6f, -0.30f, -76.0f}};
    for (int i = 0; i < 4; ++i) {
        addDecorProp("Split Cement Bag #" + std::to_string(i + 1),
                     "assets/models/polyhaven/cement_bag/cement_bag_1k.gltf",
                     bagSpots[i], {0.0f, 30.0f * static_cast<float>(i), 8.0f},
                     {0.9f, 0.5f, 0.75f}, PBRMaterialType::FloorCobblestone);
    }

    // =========================================================================
    // 9. Nature reclaims the street: trees, saplings, ground cover and bark
    // =========================================================================
    struct Tree { Vec3 pos; float yaw; float scale; bool fir; };
    const Tree trees[] = {
        {{-7.5f, -0.42f,  -4.0f},  20.0f, 1.45f, true},
        {{ 8.0f, -0.42f, -11.0f}, 130.0f, 1.30f, false},
        {{-8.5f, -0.42f, -24.0f}, 210.0f, 1.55f, true},
        {{ 9.0f, -0.42f, -36.0f},  75.0f, 1.20f, false},
        {{-6.0f, -0.42f, -48.0f}, 310.0f, 1.65f, true},
        {{ 7.5f, -0.42f, -52.0f}, 155.0f, 1.35f, false},
        {{-8.0f, -0.42f, -66.0f},  40.0f, 1.55f, true},
        {{ 8.5f, -0.42f, -72.0f}, 250.0f, 1.25f, false},
        {{-5.0f, -0.42f, -80.0f}, 110.0f, 1.10f, true},
        {{ 5.0f, -0.42f, -84.0f}, 330.0f, 1.20f, false},
        {{-12.6f, -0.42f, -13.0f}, 60.0f, 0.85f, true},
        {{ 12.6f, -0.42f, -24.0f}, 190.0f, 0.90f, false},
        {{-12.8f, -0.42f, -44.0f}, 280.0f, 0.95f, true},
        {{ 12.8f, -0.42f, -56.0f}, 15.0f, 0.90f, false}
    };
    for (int i = 0; i < 14; ++i) {
        addProp("Overgrown Foliage Tree #" + std::to_string(i + 1),
                trees[i].fir ? "assets/models/polyhaven/fir_tree_01/fir_tree_01_1k.gltf"
                             : "assets/models/polyhaven/tree_small_02/tree_small_02_1k.gltf",
                trees[i].pos, {0.0f, trees[i].yaw, 0.0f},
                {trees[i].scale, trees[i].scale, trees[i].scale},
                PBRMaterialType::TeakWood, {0.45f, 2.8f, 0.45f});
    }
    for (int i = 0; i < 6; ++i) {
        const float sx = (i % 2 == 0) ? -1.0f : 1.0f;
        addDecorProp("Fir Sapling " + std::to_string(i + 1),
                     "assets/models/polyhaven/fir_sapling/fir_sapling_1k.gltf",
                     {sx * (10.2f + static_cast<float>(i % 3) * 1.4f), -0.40f,
                      -9.0f - static_cast<float>(i) * 11.5f},
                     {0.0f, 40.0f * static_cast<float>(i), 0.0f},
                     {0.65f, 0.65f, 0.65f}, PBRMaterialType::TeakWood);
    }

    const char* groundCover[5] = {
        "assets/models/polyhaven/calathea_orbifolia_01/calathea_orbifolia_01_1k.gltf",
        "assets/models/polyhaven/anthurium_botany_01/anthurium_botany_01_1k.gltf",
        "assets/models/polyhaven/celandine_01/celandine_01_1k.gltf",
        "assets/models/polyhaven/dandelion_01/dandelion_01_1k.gltf",
        "assets/models/polyhaven/cheiridopsis_succulent/cheiridopsis_succulent_1k.gltf"
    };
    for (int i = 0; i < 22; ++i) {
        const float sx = (i % 2 == 0) ? -1.0f : 1.0f;
        const float x = sx * (4.5f + static_cast<float>((i * 5) % 9)) + (i % 3 == 0 ? 0.7f : 0.0f);
        const float z = -3.0f - static_cast<float>(i) * 3.7f;
        addDecorProp("Overgrowth Plant " + std::to_string(i + 1), groundCover[i % 5],
                     {x, -0.42f, z}, {0.0f, static_cast<float>((i * 47) % 360), 0.0f},
                     {0.75f + static_cast<float>(i % 4) * 0.10f,
                      0.75f + static_cast<float>(i % 4) * 0.10f,
                      0.75f + static_cast<float>(i % 4) * 0.10f},
                     PBRMaterialType::TeakWood);
    }
    const Vec3 barkSpots[] = {{-8.8f, -0.41f, -20.0f}, {6.8f, -0.41f, -34.0f},
                              {-4.0f, -0.41f, -57.0f}, {9.0f, -0.41f, -70.0f},
                              {2.0f, -0.41f, -12.0f}};
    for (int i = 0; i < 5; ++i) {
        addDecorProp("Bark Debris " + std::to_string(i + 1),
                     "assets/models/polyhaven/bark_debris_01/bark_debris_01_1k.gltf",
                     barkSpots[i], {0.0f, 35.0f * static_cast<float>(i), 0.0f},
                     {1.3f, 0.6f, 1.3f}, PBRMaterialType::TeakWood);
    }
    addProp("Fallen Dead Tree", "assets/models/polyhaven/dead_tree_trunk_02/dead_tree_trunk_02_1k.gltf",
            {9.8f, -0.25f, -48.0f}, {0.0f, -30.0f, 86.0f}, {1.35f, 1.35f, 1.35f},
            PBRMaterialType::TeakWood, {3.0f, 0.7f, 0.9f});
    addProp("Mossy Boulder", "assets/models/polyhaven/boulder_01/boulder_01_1k.gltf",
            {-10.5f, -0.20f, -72.0f}, {0.0f, 70.0f, 0.0f}, {1.8f, 1.5f, 1.7f},
            PBRMaterialType::PillarMarble, {3.4f, 2.2f, 3.2f});

    // =========================================================================
    // 10. Mocap actors: QZ survivors, feral runners and a stalking clicker
    // =========================================================================
    addMocap("Firefly Lookout (Mocap Idle)", "assets/animations/mocap_ue5/idle.fbx",
             {10.8f, -0.42f, -5.0f}, 205.0f, 0.85f, true);
    addMocap("QZ Smuggler (Mocap Reload)", "assets/animations/mocap_ue5/Reloading.fbx",
             {-9.2f, -0.42f, -9.6f}, 90.0f, 0.80f, true);
    addMocap("Runner (Crouched Sneak Mocap)", "assets/animations/mocap_ue5/crouched sneaking left.fbx",
             {-8.2f, -0.42f, -24.5f}, 25.0f, 0.70f, true);
    addMocap("Runner (Feral Punch Mocap)", "assets/animations/mocap_ue5/Zombie Punching.fbx",
             {6.6f, -0.42f, -20.8f}, 210.0f, 0.95f, true);
    addMocap("Stalker (Cover Sneak Mocap)", "assets/animations/mocap_ue5/left cover sneak.fbx",
             {10.4f, -0.42f, -47.0f}, 275.0f, 0.80f, true);
    addMocap("Scavenger (Mocap Loot)", "assets/animations/mocap_ue5/Grabbing Ammo.fbx",
             {-6.6f, -0.42f, -65.5f}, 150.0f, 0.85f, false);
    addMocap("QZ Guard (Mocap Idle)", "assets/animations/mocap_ue5/idle (2).fbx",
             {-9.8f, -0.42f, -70.0f}, 120.0f, 0.75f, true);
    addMocap("Fallen Runner (Mocap Fall)", "assets/animations/mocap_ue5/falling idle.fbx",
             {3.0f, -0.42f, -40.5f}, 305.0f, 0.80f, true);

    // =========================================================================
    // 11. Warm/cool practical lights against the overcast daylight
    // =========================================================================
    addBrazier("Checkpoint Camp Fire", {7.0f, -0.42f, -10.4f}, {1.0f, 0.50f, 0.16f});
    addBrazier("Midtown Barrel Fire", {-9.6f, -0.42f, -34.6f}, {1.0f, 0.44f, 0.14f});
    addLight("Storefront Neon", {-13.6f, 2.9f, -18.0f}, {0.30f, 0.78f, 0.92f}, 1.7f, 9.0f, true, 3.0f);
    addLight("Subway Emergency Red", {-12.6f, 2.2f, -59.5f}, {0.92f, 0.18f, 0.14f}, 1.8f, 11.0f, true, 9.0f);
    addLight("North Camp Lantern Glow", {-7.0f, 1.2f, -68.0f}, {1.0f, 0.66f, 0.30f}, 2.2f, 10.0f, true, 6.0f);

    // =========================================================================
    // 12. Third-person player spawn anchor
    // =========================================================================
    {
        Entity player = CreateEntity("ThirdPersonPlayer");
        player.GetTransform().Position = {0.0f, 0.0f, 11.0f};
        player.GetTransform().Rotation = {0.0f, 180.0f, 0.0f};
        if (auto* rec = FindRecord(player.GetID())) rec->IsPlayer = true;
    }

    std::cout << "[THE LAST OF US] Overgrown Quarantine Zone generated ("
              << GetEntities().size()
              << " actors): flooded avenue, checkpoint, overpass, subway, north wall, 8 mocap characters."
              << std::endl;
}

// =============================================================================
// AETHERFALL CITADEL - Cinematic Story Level
// -----------------------------------------------------------------------------
// A single, fully walkable coastal citadel built from Poly Haven CC0 assets.
// Layout (south -> north):
//   Shoreline landing  ->  Banner causeway  ->  Courtyard (fountain + altar)
//   Scholar pavilion (west) / Armory vault (east)  ->  Guardian arena  ->  North gate
// Kept collider-driven (no terrain component) so the player can climb the
// terraces and stairs predictably with the shared step-up logic.
// =============================================================================
void Scene::CreateAetherfallCitadelScene() {
    Clear();
    m_CurrentScenePath = "assets/scenes/aetherfall_citadel.hela";

    SetTimeOfDay(18.05f);       // Late golden hour
    SetFogDensity(0.55f);       // Thin coastal haze
    SetSunIntensity(1.40f);
    SetWeaponsEnabled(true);
    SetObjective("OBJECTIVE 1  //  Claim the Aetherblade at the courtyard altar");
    SetNotification("AETHERFALL CITADEL // Explore the courtyard, claim the blade, and face the Rogue Guardian.", 9.0f);

    // -------------------------------------------------------------------------
    // Local construction helpers
    // -------------------------------------------------------------------------
    auto disableCollision = [](Entity& entity) {
        // An explicitly disabled collider suppresses the automatic mesh AABB,
        // which keeps small decorative props from blocking the player.
        ColliderComponent c;
        c.Enabled = false;
        entity.AddCollider(c);
    };

    auto addBox = [&](const std::string& tag, const Vec3& pos, const Vec3& scale,
                      PBRMaterialType mat, float triScale = 2.0f, bool walkable = true) {
        Entity e = CreateEntity(tag);
        e.GetTransform().Position = pos;
        e.GetTransform().Scale = scale;
        e.AddMesh(MeshComponent(MeshShape::Cube, mat, true, triScale));
        e.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, walkable));
        return e;
    };

    // Solid prop: worldSize is the approximate collider footprint in world units.
    auto addProp = [&](const std::string& tag, const std::string& path,
                       const Vec3& pos, const Vec3& rot, const Vec3& scale,
                       PBRMaterialType mat, const Vec3& worldSize) {
        Entity e = CreateEntity(tag);
        e.GetTransform().Position = pos;
        e.GetTransform().Rotation = rot;
        e.GetTransform().Scale = scale;
        e.AddMesh(MeshComponent(path, mat));
        if (worldSize.x > 0.001f && worldSize.y > 0.001f && worldSize.z > 0.001f) {
            Vec3 box = {
                worldSize.x / std::max(scale.x, 0.001f),
                worldSize.y / std::max(scale.y, 0.001f),
                worldSize.z / std::max(scale.z, 0.001f)
            };
            e.AddCollider(ColliderComponent(ColliderType::Box, box, false));
        } else {
            disableCollision(e);
        }
        return e;
    };

    auto addDecor = [&](const std::string& tag, const std::string& path,
                        const Vec3& pos, const Vec3& rot, const Vec3& scale,
                        PBRMaterialType mat) {
        return addProp(tag, path, pos, rot, scale, mat, {0.0f, 0.0f, 0.0f});
    };

    auto addLight = [&](const std::string& tag, const Vec3& pos, const Vec3& color,
                        float intensity, float radius, bool flicker, float speed = 8.0f) {
        Entity e = CreateEntity(tag);
        e.GetTransform().Position = pos;
        e.AddPointLight(PointLightComponent(color, intensity, radius, flicker, speed));
    };

    auto addBrazier = [&](const std::string& tag, const Vec3& pos) {
        Entity base = CreateEntity(tag + " Base");
        base.GetTransform().Position = {pos.x, pos.y + 0.42f, pos.z};
        base.GetTransform().Scale = {0.85f, 0.85f, 0.85f};
        base.AddMesh(MeshComponent(MeshShape::Cylinder, PBRMaterialType::PillarMarble, true, 1.0f));
        base.AddCollider(ColliderComponent(ColliderType::Box, {0.85f, 0.85f, 0.85f}, false));

        Entity flame = CreateEntity(tag + " Flame");
        flame.GetTransform().Position = {pos.x, pos.y + 1.02f, pos.z};
        flame.GetTransform().Scale = {0.46f, 0.62f, 0.46f};
        MeshComponent flameMesh(MeshShape::Sphere, PBRMaterialType::RelicCyberGold, false, 1.0f);
        flameMesh.Emissive = 4.5f;
        flame.AddMesh(flameMesh);
        disableCollision(flame);

        addLight(tag + " Light", {pos.x, pos.y + 1.25f, pos.z}, {1.0f, 0.56f, 0.18f}, 3.6f, 14.0f, true, 7.5f);
    };

    auto addLanternPost = [&](const std::string& tag, const Vec3& pos) {
        Entity pole = CreateEntity(tag + " Post");
        pole.GetTransform().Position = {pos.x, pos.y + 1.45f, pos.z};
        pole.GetTransform().Scale = {0.14f, 2.9f, 0.14f};
        pole.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::TeakWood, false, 1.0f));
        disableCollision(pole);

        Entity lantern = addDecor(tag + " Lantern",
            "assets/models/polyhaven/Lantern_01/Lantern_01_1k.gltf",
            {pos.x, pos.y + 3.05f, pos.z}, {0.0f, 20.0f, 0.0f}, {0.9f, 0.9f, 0.9f},
            PBRMaterialType::RelicCyberGold);
        lantern.AddPointLight(PointLightComponent({1.0f, 0.72f, 0.35f}, 2.6f, 11.0f, true, 9.0f));
    };

    // -------------------------------------------------------------------------
    // 1. Citadel island, ocean and photogrammetry cliff ring
    // -------------------------------------------------------------------------
    {
        Entity foundation = CreateEntity("Aetherfall Citadel Foundation");
        foundation.GetTransform().Position = {0.0f, -0.5f, -2.0f};
        foundation.GetTransform().Scale = {70.0f, 1.0f, 88.0f};
        foundation.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 3.5f));
        foundation.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));

        Entity ocean = addBox("Aetherfall Ocean", {0.0f, -3.1f, -2.0f}, {190.0f, 0.15f, 190.0f},
                              PBRMaterialType::FloorCobblestone, 12.0f, false);
        ColliderComponent oceanCol;
        oceanCol.Enabled = false;
        ocean.AddCollider(oceanCol);

        const Vec3 cliffPositions[] = {
            {-37.0f, -2.2f, -30.0f}, {-39.0f, -2.2f, -6.0f}, {-37.0f, -2.2f, 19.0f},
            {-30.0f, -2.2f, 39.0f},  {30.0f, -2.2f, 39.0f},  {37.0f, -2.2f, 19.0f},
            {39.0f, -2.2f, -6.0f},   {37.0f, -2.2f, -30.0f}, {0.0f, -2.2f, -45.0f},
            {-17.0f, -2.2f, 43.0f},  {17.0f, -2.2f, 43.0f}
        };
        for (size_t i = 0; i < std::size(cliffPositions); ++i) {
            const Vec3& p = cliffPositions[i];
            Entity cliff = addDecor("Aetherfall Coastal Cliff " + std::to_string(i + 1),
                "assets/models/polyhaven/coastal_cliff_02/coastal_cliff_02_1k.gltf",
                p, {0.0f, static_cast<float>(i) * 37.0f, 0.0f},
                {2.15f + (i % 3) * 0.18f, 2.35f + (i % 2) * 0.22f, 2.15f},
                PBRMaterialType::PillarMarble);
            (void)cliff;
        }

        addDecor("Aetherfall Shore Rock West", "assets/models/polyhaven/coast_land_rocks_03/coast_land_rocks_03_1k.gltf",
                 {-24.0f, -0.7f, 38.0f}, {0.0f, 25.0f, 0.0f}, {1.5f, 1.3f, 1.5f}, PBRMaterialType::FloorCobblestone);
        addDecor("Aetherfall Shore Rock East", "assets/models/polyhaven/coast_land_rocks_04/coast_land_rocks_04_1k.gltf",
                 {23.0f, -0.7f, 39.0f}, {0.0f, -35.0f, 0.0f}, {1.6f, 1.4f, 1.6f}, PBRMaterialType::FloorCobblestone);
        addDecor("Aetherfall Shore Rock South", "assets/models/polyhaven/coast_rocks_05/coast_rocks_05_1k.gltf",
                 {4.0f, -0.8f, 44.0f}, {0.0f, 60.0f, 0.0f}, {1.8f, 1.5f, 1.8f}, PBRMaterialType::FloorCobblestone);
    }

    // -------------------------------------------------------------------------
    // 2. Shoreline landing: timber dock, pinnace, cannons & cargo
    // -------------------------------------------------------------------------
    {
        for (int i = 0; i < 4; ++i) {
            float z = 32.0f + static_cast<float>(i) * 3.0f;
            addBox("Timber Dock Plank " + std::to_string(i + 1), {0.0f, 0.06f, z}, {11.0f, 0.12f, 3.0f},
                   PBRMaterialType::TeakWood, 1.5f);
        }

        addProp("Aetherfall Pinnace", "assets/models/polyhaven/ship_pinnace/ship_pinnace_1k.gltf",
                {-11.5f, 0.2f, 35.5f}, {0.0f, 28.0f, 0.0f}, {1.55f, 1.55f, 1.55f},
                PBRMaterialType::TeakWood, {6.5f, 3.2f, 11.0f});
        addProp("Shore Battery Cannon Port", "assets/models/polyhaven/cannon_01/cannon_01_1k.gltf",
                {-6.2f, 0.28f, 32.8f}, {0.0f, 74.0f, 0.0f}, {1.1f, 1.1f, 1.1f},
                PBRMaterialType::RelicCyberGold, {2.4f, 1.3f, 1.1f});
        addProp("Shore Battery Cannon Starboard", "assets/models/polyhaven/cannon_01/cannon_01_1k.gltf",
                {6.4f, 0.28f, 34.4f}, {0.0f, -68.0f, 0.0f}, {1.1f, 1.1f, 1.1f},
                PBRMaterialType::RelicCyberGold, {2.4f, 1.3f, 1.1f});

        addDecor("Dock Cargo Barrel 1", "assets/models/polyhaven/Barrel_01/Barrel_01_1k.gltf",
                 {5.0f, 0.12f, 31.0f}, {0.0f, 18.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, PBRMaterialType::TeakWood);
        addDecor("Dock Cargo Barrel 2", "assets/models/polyhaven/Barrel_02/Barrel_02_1k.gltf",
                 {5.6f, 0.12f, 31.7f}, {0.0f, -40.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, PBRMaterialType::TeakWood);
        addDecor("Dock Ammo Crate", "assets/models/polyhaven/ammo_box/ammo_box_1k.gltf",
                 {-4.8f, 0.12f, 36.0f}, {0.0f, 12.0f, 0.0f}, {1.2f, 1.2f, 1.2f}, PBRMaterialType::RelicCyberGold);
        addDecor("Dock Leaning Ladder", "assets/models/polyhaven/wooden_ladder/wooden_ladder_1k.gltf",
                 {-3.6f, 0.12f, 33.0f}, {12.0f, 20.0f, 0.0f}, {1.1f, 1.1f, 1.1f}, PBRMaterialType::TeakWood);
        addDecor("Dock Barrier", "assets/models/polyhaven/concrete_road_barrier/concrete_road_barrier_1k.gltf",
                 {-8.0f, 0.12f, 30.0f}, {0.0f, 24.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, PBRMaterialType::FloorCobblestone);

        addLanternPost("Landfall Lantern West", {-6.4f, 0.0f, 30.0f});
        addLanternPost("Landfall Lantern East", {6.4f, 0.0f, 30.0f});
    }

    // -------------------------------------------------------------------------
    // 3. Banner causeway leading into the citadel
    // -------------------------------------------------------------------------
    {
        for (int i = 0; i < 4; ++i) {
            float z = 28.0f - static_cast<float>(i) * 4.0f;
            addBox("Causeway Stone Slab " + std::to_string(i + 1), {0.0f, -0.02f, z},
                   {12.0f, 0.16f, 3.4f}, PBRMaterialType::PillarMarble, 1.6f);
        }

        for (int side = -1; side <= 1; side += 2) {
            for (int i = 0; i < 2; ++i) {
                float z = 27.0f - static_cast<float>(i) * 6.0f;
                float x = static_cast<float>(side) * 7.5f;
                addBox("Causeway Banner Pole " + std::to_string(side + 2) + "_" + std::to_string(i + 1),
                       {x, 2.2f, z}, {0.16f, 4.4f, 0.16f}, PBRMaterialType::TeakWood, 1.0f, false);
                Entity banner = addBox("Causeway Banner " + std::to_string(side + 2) + "_" + std::to_string(i + 1),
                       {x - static_cast<float>(side) * 0.35f, 3.25f, z}, {0.08f, 2.0f, 1.15f},
                       PBRMaterialType::RelicCyberGold, 1.0f, false);
                ColliderComponent noCol;
                noCol.Enabled = false;
                banner.AddCollider(noCol);
            }
            addLanternPost("Causeway Lantern " + std::to_string(side + 2),
                           {static_cast<float>(side) * 7.5f, 0.0f, 22.0f});
        }

        addDecor("Causeway Fir Sapling West", "assets/models/polyhaven/fir_sapling/fir_sapling_1k.gltf",
                 {-13.0f, 0.0f, 27.0f}, {0.0f, 30.0f, 0.0f}, {1.5f, 1.5f, 1.5f}, PBRMaterialType::TeakWood);
        addDecor("Causeway Fir Sapling East", "assets/models/polyhaven/fir_sapling/fir_sapling_1k.gltf",
                 {13.5f, 0.0f, 25.5f}, {0.0f, -55.0f, 0.0f}, {1.4f, 1.4f, 1.4f}, PBRMaterialType::TeakWood);
        addDecor("Causeway Boulder West", "assets/models/polyhaven/boulder_01/boulder_01_1k.gltf",
                 {-12.5f, 0.0f, 20.0f}, {0.0f, 20.0f, 0.0f}, {1.8f, 1.6f, 1.8f}, PBRMaterialType::FloorCobblestone);
        addDecor("Causeway Boulder East", "assets/models/polyhaven/boulder_01/boulder_01_1k.gltf",
                 {12.0f, 0.0f, 19.0f}, {0.0f, 120.0f, 0.0f}, {2.0f, 1.7f, 2.0f}, PBRMaterialType::FloorCobblestone);

        Entity courtyardNotice = CreateEntity("Trigger: Citadel Courtyard Approach");
        courtyardNotice.GetTransform().Position = {0.0f, 0.5f, 18.5f};
        courtyardNotice.AddTriggerVolume(TriggerVolumeComponent(
            TriggerAction::ShowNotification,
            Vec3(0.0f, 0.5f, 18.5f),
            Vec3(9.0f, 2.0f, 1.5f),
            true,
            "THE COURTYARD OF AETHERFALL // Seek the Aetherblade at the central altar."));
    }

    // -------------------------------------------------------------------------
    // 4. Courtyard: plaza, fountain, altar, training dummies & market props
    // -------------------------------------------------------------------------
    {
        Entity plaza = CreateEntity("Courtyard Marble Plaza");
        plaza.GetTransform().Position = {0.0f, 0.01f, 8.0f};
        plaza.GetTransform().Scale = {22.0f, 0.08f, 22.0f};
        plaza.AddMesh(MeshComponent(MeshShape::Cylinder, PBRMaterialType::PillarMarble, true, 1.8f));
        ColliderComponent plazaCol;
        plazaCol.Enabled = false;
        plaza.AddCollider(plazaCol);

        // Sacred fountain (continuous healing zone)
        addBox("Fountain Basin", {0.0f, 0.35f, 13.0f}, {5.0f, 0.70f, 5.0f}, PBRMaterialType::PillarMarble, 1.8f);
        Entity water = CreateEntity("Fountain Aether Water");
        water.GetTransform().Position = {0.0f, 0.70f, 13.0f};
        water.GetTransform().Scale = {4.25f, 0.12f, 4.25f};
        MeshComponent waterMesh(MeshShape::Cylinder, PBRMaterialType::RelicCyberGold, false, 1.0f);
        waterMesh.Emissive = 1.35f;
        water.AddMesh(waterMesh);
        disableCollision(water);
        addProp("Fountain Pedestal", "assets/models/statue_pedestal.obj",
                {0.0f, 1.15f, 13.0f}, {0.0f, 0.0f, 0.0f}, {0.9f, 0.9f, 0.9f},
                PBRMaterialType::PillarMarble, {1.6f, 1.2f, 1.6f});
        Entity fountainCrystal = addProp("Fountain Aether Crystal", "assets/models/crystal_obelisk.obj",
                {0.0f, 2.15f, 13.0f}, {0.0f, 18.0f, 0.0f}, {0.85f, 0.85f, 0.85f},
                PBRMaterialType::RelicCyberGold, {0.9f, 2.0f, 0.9f});
        fountainCrystal.GetMesh().Emissive = 2.2f;
        addLight("Fountain Aether Glow", {0.0f, 2.35f, 13.0f}, {0.20f, 0.85f, 1.0f}, 3.6f, 13.0f, false);

        Entity healTrigger = CreateEntity("Trigger: Fountain Healing Waters");
        healTrigger.GetTransform().Position = {0.0f, 0.3f, 13.0f};
        healTrigger.AddTriggerVolume(TriggerVolumeComponent(
            TriggerAction::HealHero,
            Vec3(0.0f, 0.3f, 13.0f),
            Vec3(3.4f, 1.6f, 3.4f),
            false,
            "AETHER WATERS // Vitality restored"));

        // Aetherblade altar (sword pickup / boss awakening)
        addProp("Aetherblade Altar Pedestal", "assets/models/statue_pedestal.obj",
                {0.0f, 0.18f, 4.5f}, {0.0f, 0.0f, 0.0f}, {1.15f, 1.15f, 1.15f},
                PBRMaterialType::PillarMarble, {2.4f, 0.7f, 2.4f});
        addProp("Aetherblade Altar", "assets/models/temple_altar.obj",
                {0.0f, 0.85f, 4.5f}, {0.0f, 45.0f, 0.0f}, {1.15f, 1.0f, 1.15f},
                PBRMaterialType::PillarMarble, {2.0f, 1.2f, 2.0f});
        Entity blade = addProp("Aetherblade Relic", "assets/models/arcane_blade.obj",
                {0.0f, 1.95f, 4.5f}, {12.0f, 45.0f, 0.0f}, {1.65f, 1.65f, 1.65f},
                PBRMaterialType::RelicCyberGold, {0.8f, 1.6f, 0.8f});
        blade.GetMesh().Emissive = 3.4f;
        addLight("Aetherblade Radiance", {0.0f, 2.25f, 4.5f}, {0.22f, 0.88f, 1.0f}, 4.4f, 15.0f, false);

        Entity swordTrigger = CreateEntity("Trigger: Aetherblade Claim");
        swordTrigger.GetTransform().Position = {0.0f, 0.9f, 4.5f};
        swordTrigger.AddTriggerVolume(TriggerVolumeComponent(
            TriggerAction::PickupSword,
            Vec3(0.0f, 0.9f, 4.5f),
            Vec3(2.7f, 2.0f, 2.7f),
            true,
            "AETHERBLADE CLAIMED // THE ROGUE GUARDIAN AWAKENS!"));

        // Training dummies
        const Vec3 dummyPositions[] = {{-9.0f, 0.0f, 9.0f}, {9.0f, 0.0f, 9.0f},
                                       {-9.0f, 0.0f, -1.0f}, {9.0f, 0.0f, -1.0f}};
        for (int i = 0; i < 4; ++i) {
            Entity dummy = CreateEntity("Aetherfall Training Dummy " + std::to_string(i + 1));
            dummy.GetTransform().Position = dummyPositions[i];
            dummy.GetTransform().Rotation = {0.0f, i * 35.0f, 0.0f};
            dummy.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
            dummy.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::TeakWood));
            dummy.AddCollider(ColliderComponent(ColliderType::Box, {0.8f, 1.8f, 0.8f}, false));
            dummy.AddInteractive(InteractiveComponent(InteractiveType::TargetDummy, i, true, 1000.0f));
        }

        // Destructible ceremonial urns
        const Vec3 urnPositions[] = {
            {-15.0f, 0.0f, 6.0f}, {15.0f, 0.0f, 6.0f},
            {-13.0f, 0.0f, 16.0f}, {13.0f, 0.0f, 16.0f},
            {-4.0f, 0.0f, -1.5f}, {4.0f, 0.0f, -1.5f}
        };
        for (int i = 0; i < 6; ++i) {
            Entity urn = CreateEntity("Aetherfall Ceremonial Urn " + std::to_string(i + 1));
            urn.GetTransform().Position = urnPositions[i];
            urn.GetTransform().Scale = {0.9f, 0.9f, 0.9f};
            urn.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::TeakWood));
            urn.AddInteractive(InteractiveComponent(InteractiveType::DestructibleUrn, i, true, 40.0f));
            disableCollision(urn);
        }

        // Open-air market / camp set dressing
        addProp("Courtyard Market Table", "assets/models/polyhaven/WoodenTable_01/WoodenTable_01_1k.gltf",
                {-15.0f, 0.0f, 12.5f}, {0.0f, 12.0f, 0.0f}, {1.25f, 1.25f, 1.25f},
                PBRMaterialType::TeakWood, {3.2f, 1.2f, 2.0f});
        addDecor("Market Brass Goblets", "assets/models/polyhaven/brass_goblets/brass_goblets_1k.gltf",
                 {-15.4f, 1.22f, 12.3f}, {0.0f, 20.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, PBRMaterialType::RelicCyberGold);
        addDecor("Market Chess Set", "assets/models/polyhaven/chess_set/chess_set_1k.gltf",
                 {-14.4f, 1.22f, 12.5f}, {0.0f, -18.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, PBRMaterialType::TeakWood);
        addDecor("Market Lantern", "assets/models/polyhaven/Lantern_01/Lantern_01_1k.gltf",
                 {-15.0f, 1.35f, 11.7f}, {0.0f, 0.0f, 0.0f}, {0.7f, 0.7f, 0.7f}, PBRMaterialType::RelicCyberGold);
        addDecor("Market Stool West", "assets/models/polyhaven/folding_wooden_stool/folding_wooden_stool_1k.gltf",
                 {-17.0f, 0.0f, 12.8f}, {0.0f, 40.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, PBRMaterialType::TeakWood);
        addDecor("Market Stool East", "assets/models/polyhaven/folding_wooden_stool/folding_wooden_stool_1k.gltf",
                 {-13.2f, 0.0f, 12.8f}, {0.0f, -25.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, PBRMaterialType::TeakWood);
        addProp("Courtyard Cabinet", "assets/models/polyhaven/chinese_cabinet/chinese_cabinet_1k.gltf",
                {-18.5f, 0.0f, 9.0f}, {0.0f, 65.0f, 0.0f}, {1.2f, 1.2f, 1.2f},
                PBRMaterialType::TeakWood, {2.0f, 2.0f, 1.3f});
        addDecor("Courtyard Armchair", "assets/models/polyhaven/ArmChair_01/ArmChair_01_1k.gltf",
                 {-6.0f, 0.0f, 17.5f}, {0.0f, 205.0f, 0.0f}, {1.1f, 1.1f, 1.1f}, PBRMaterialType::TeakWood);
        addDecor("Courtyard Ottoman", "assets/models/polyhaven/Ottoman_01/Ottoman_01_1k.gltf",
                 {-4.2f, 0.0f, 17.8f}, {0.0f, 190.0f, 0.0f}, {1.1f, 1.1f, 1.1f}, PBRMaterialType::TeakWood);

        // Supply cache with a lootable chest interaction
        addProp("Courtyard Supply Barrels", "assets/models/polyhaven/Barrel_01/Barrel_01_1k.gltf",
                {12.5f, 0.0f, 14.0f}, {0.0f, 15.0f, 0.0f}, {1.0f, 1.0f, 1.0f},
                PBRMaterialType::TeakWood, {1.2f, 1.4f, 1.2f});
        Entity cache = addProp("Aether Cache", "assets/models/polyhaven/GothicCabinet_01/GothicCabinet_01_1k.gltf",
                {15.0f, 0.0f, 10.0f}, {0.0f, -35.0f, 0.0f}, {1.25f, 1.25f, 1.25f},
                PBRMaterialType::TeakWood, {2.2f, 2.2f, 1.4f});
        cache.AddInteractive(InteractiveComponent(InteractiveType::Chest, "[E] Open the Aether Cache", 100.0f));

        addBrazier("Courtyard Brazier NW", {-10.0f, 0.0f, 16.0f});
        addBrazier("Courtyard Brazier NE", {10.0f, 0.0f, 16.0f});
        addBrazier("Courtyard Brazier SW", {-10.0f, 0.0f, 2.0f});
        addBrazier("Courtyard Brazier SE", {10.0f, 0.0f, 2.0f});
        addLight("Courtyard Aether Fill", {0.0f, 6.0f, 8.0f}, {0.30f, 0.55f, 0.95f}, 1.1f, 32.0f, false);
    }

    // -------------------------------------------------------------------------
    // 5. Scholar's pavilion (west terrace)
    // -------------------------------------------------------------------------
    {
        addBox("Scholar Pavilion Terrace", {-22.0f, 0.15f, 2.0f}, {16.0f, 0.30f, 18.0f},
               PBRMaterialType::PillarMarble, 2.0f);

        const Vec2 pavilionColumns[] = {{-28.5f, -6.0f}, {-15.5f, -6.0f}, {-28.5f, 10.0f}, {-15.5f, 10.0f}};
        for (int i = 0; i < 4; ++i) {
            addProp("Scholar Pavilion Column " + std::to_string(i + 1), "assets/models/greek_pillar.obj",
                    {pavilionColumns[i].x, 0.3f, pavilionColumns[i].y}, {0.0f, i * 45.0f, 0.0f},
                    {0.95f, 0.95f, 0.95f}, PBRMaterialType::PillarMarble, {1.4f, 6.0f, 1.4f});
        }

        addBox("Scholar Pavilion Roof", {-22.0f, 4.65f, 2.0f}, {17.0f, 0.35f, 19.0f},
               PBRMaterialType::TeakWood, 2.5f);
        addBox("Scholar Pavilion Roof Ridge", {-22.0f, 5.05f, 2.0f}, {18.0f, 0.30f, 3.0f},
               PBRMaterialType::RelicCyberGold, 1.0f, false);

        // Bookshelves along the west wall
        for (int i = 0; i < 3; ++i) {
            addProp("Scholar Bookshelf " + std::to_string(i + 1),
                    "assets/models/polyhaven/Shelf_01/Shelf_01_1k.gltf",
                    {-28.0f, 0.3f, -2.0f + static_cast<float>(i) * 4.0f},
                    {0.0f, 90.0f, 0.0f}, {1.15f, 1.15f, 1.15f},
                    PBRMaterialType::TeakWood, {1.2f, 2.8f, 2.6f});
        }

        addProp("Scholar Reading Table", "assets/models/polyhaven/WoodenTable_03/WoodenTable_03_1k.gltf",
                {-22.0f, 0.3f, 2.0f}, {0.0f, 0.0f, 0.0f}, {1.25f, 1.25f, 1.25f},
                PBRMaterialType::TeakWood, {3.0f, 1.2f, 2.2f});
        addDecor("Scholar Encyclopedia", "assets/models/polyhaven/book_encyclopedia_set_01/book_encyclopedia_set_01_1k.gltf",
                 {-22.4f, 1.55f, 2.0f}, {0.0f, 10.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, PBRMaterialType::TeakWood);
        addDecor("Scholar Chemistry Set", "assets/models/polyhaven/chemistry_set/chemistry_set_1k.gltf",
                 {-21.0f, 1.55f, 1.8f}, {0.0f, -20.0f, 0.0f}, {0.9f, 0.9f, 0.9f}, PBRMaterialType::RelicCyberGold);
        addDecor("Scholar Chess Board", "assets/models/polyhaven/chess_set/chess_set_1k.gltf",
                 {-22.8f, 1.55f, 2.6f}, {0.0f, 25.0f, 0.0f}, {0.9f, 0.9f, 0.9f}, PBRMaterialType::TeakWood);

        addDecor("Scholar Armchair", "assets/models/polyhaven/ArmChair_01/ArmChair_01_1k.gltf",
                 {-25.0f, 0.3f, 4.5f}, {0.0f, 120.0f, 0.0f}, {1.1f, 1.1f, 1.1f}, PBRMaterialType::TeakWood);
        addDecor("Scholar Dining Chair", "assets/models/polyhaven/dining_chair_02/dining_chair_02_1k.gltf",
                 {-19.5f, 0.3f, 2.4f}, {0.0f, -90.0f, 0.0f}, {1.1f, 1.1f, 1.1f}, PBRMaterialType::TeakWood);
        addDecor("Scholar Stool", "assets/models/polyhaven/folding_wooden_stool/folding_wooden_stool_1k.gltf",
                 {-23.5f, 0.3f, 0.2f}, {0.0f, 30.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, PBRMaterialType::TeakWood);
        addDecor("Scholar Sofa", "assets/models/polyhaven/Sofa_01/Sofa_01_1k.gltf",
                 {-19.0f, 0.3f, 7.5f}, {0.0f, 195.0f, 0.0f}, {1.2f, 1.2f, 1.2f}, PBRMaterialType::TeakWood);
        addDecor("Scholar Ukulele", "assets/models/polyhaven/Ukulele_01/Ukulele_01_1k.gltf",
                 {-19.0f, 1.1f, 7.5f}, {0.0f, 60.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, PBRMaterialType::TeakWood);
        addDecor("Scholar Vase", "assets/models/polyhaven/antique_ceramic_vase_01/antique_ceramic_vase_01_1k.gltf",
                 {-16.2f, 0.3f, 9.0f}, {0.0f, 0.0f, 0.0f}, {1.2f, 1.2f, 1.2f}, PBRMaterialType::PillarMarble);

        Entity chandelier = addDecor("Scholar Chandelier", "assets/models/polyhaven/Chandelier_03/Chandelier_03_1k.gltf",
                 {-22.0f, 3.45f, 2.0f}, {0.0f, 15.0f, 0.0f}, {1.15f, 1.15f, 1.15f}, PBRMaterialType::RelicCyberGold);
        chandelier.AddPointLight(PointLightComponent({1.0f, 0.70f, 0.32f}, 3.2f, 13.0f, true, 6.0f));

        addLanternPost("Pavilion Lantern", {-15.5f, 0.3f, 7.5f});
        addBrazier("Pavilion Brazier", {-27.0f, 0.3f, 7.0f});
        addLight("Pavilion Cyan Accent", {-18.0f, 2.6f, -3.0f}, {0.20f, 0.80f, 1.0f}, 1.8f, 12.0f, false);
    }

    // -------------------------------------------------------------------------
    // 6. Armory vault (east terrace)
    // -------------------------------------------------------------------------
    {
        addBox("Armory Vault Terrace", {22.0f, 0.15f, 2.0f}, {16.0f, 0.30f, 18.0f},
               PBRMaterialType::FloorCobblestone, 2.2f);

        const Vec2 armoryColumns[] = {{15.5f, -6.0f}, {28.5f, -6.0f}, {15.5f, 10.0f}, {28.5f, 10.0f}};
        for (int i = 0; i < 4; ++i) {
            addProp("Armory Vault Column " + std::to_string(i + 1), "assets/models/greek_pillar.obj",
                    {armoryColumns[i].x, 0.3f, armoryColumns[i].y}, {0.0f, -i * 45.0f, 0.0f},
                    {1.0f, 1.0f, 1.0f}, PBRMaterialType::PillarMarble, {1.5f, 6.0f, 1.5f});
        }

        addBox("Armory Vault Roof", {22.0f, 4.65f, 2.0f}, {17.0f, 0.35f, 19.0f},
               PBRMaterialType::PillarMarble, 2.5f);

        addProp("Armory Weapon Table", "assets/models/polyhaven/WoodenTable_01/WoodenTable_01_1k.gltf",
                {22.0f, 0.3f, 2.0f}, {0.0f, 90.0f, 0.0f}, {1.3f, 1.3f, 1.3f},
                PBRMaterialType::TeakWood, {3.4f, 1.2f, 2.2f});
        addDecor("Armory Bolt Rifle", "assets/models/polyhaven/bolt_action_rifle_7_62/bolt_action_rifle_7_62_1k.gltf",
                 {22.0f, 1.55f, 2.2f}, {0.0f, 75.0f, 0.0f}, {1.15f, 1.15f, 1.15f}, PBRMaterialType::RelicCyberGold);
        addDecor("Armory Katana", "assets/models/polyhaven/antique_katana_01/antique_katana_01_1k.gltf",
                 {22.5f, 1.52f, 1.3f}, {0.0f, 20.0f, 0.0f}, {1.1f, 1.1f, 1.1f}, PBRMaterialType::RelicCyberGold);
        addDecor("Armory Service Pistol", "assets/models/polyhaven/service_pistol/service_pistol_1k.gltf",
                 {21.0f, 1.52f, 1.4f}, {0.0f, -15.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, PBRMaterialType::RelicCyberGold);

        for (int i = 0; i < 3; ++i) {
            addProp("Armory Rack " + std::to_string(i + 1),
                    "assets/models/polyhaven/Shelf_01/Shelf_01_1k.gltf",
                    {27.8f, 0.3f, -1.0f + static_cast<float>(i) * 4.0f},
                    {0.0f, -90.0f, 0.0f}, {1.15f, 1.15f, 1.15f},
                    PBRMaterialType::TeakWood, {1.2f, 2.8f, 2.6f});
        }

        addDecor("Armory Ammo Box 1", "assets/models/polyhaven/ammo_box/ammo_box_1k.gltf",
                 {24.0f, 0.3f, 6.0f}, {0.0f, 20.0f, 0.0f}, {1.1f, 1.1f, 1.1f}, PBRMaterialType::RelicCyberGold);
        addDecor("Armory Ammo Box 2", "assets/models/polyhaven/ammo_box/ammo_box_1k.gltf",
                 {24.7f, 0.3f, 6.5f}, {0.0f, -35.0f, 0.0f}, {1.1f, 1.1f, 1.1f}, PBRMaterialType::RelicCyberGold);
        addDecor("Armory Barrel 1", "assets/models/polyhaven/Barrel_01/Barrel_01_1k.gltf",
                 {26.0f, 0.3f, 7.5f}, {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, PBRMaterialType::TeakWood);
        addDecor("Armory Barrel 2", "assets/models/polyhaven/Barrel_02/Barrel_02_1k.gltf",
                 {26.8f, 0.3f, 7.0f}, {0.0f, 45.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, PBRMaterialType::TeakWood);
        addProp("Armory Cabinet", "assets/models/polyhaven/GothicCabinet_01/GothicCabinet_01_1k.gltf",
                {28.0f, 0.3f, 8.5f}, {0.0f, -90.0f, 0.0f}, {1.3f, 1.3f, 1.3f},
                PBRMaterialType::TeakWood, {1.5f, 2.3f, 2.2f});
        addDecor("Armory Cash Register", "assets/models/polyhaven/CashRegister_01/CashRegister_01_1k.gltf",
                 {20.0f, 1.55f, 2.8f}, {0.0f, 180.0f, 0.0f}, {0.9f, 0.9f, 0.9f}, PBRMaterialType::RelicCyberGold);
        addDecor("Armory Camera", "assets/models/polyhaven/Camera_01/Camera_01_1k.gltf",
                 {19.4f, 1.55f, 1.2f}, {0.0f, 15.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, PBRMaterialType::RelicCyberGold);

        addLanternPost("Armory Lantern", {15.5f, 0.3f, 7.5f});
        addBrazier("Armory Brazier", {27.0f, 0.3f, -6.0f});
        addLight("Armory Cyan Accent", {26.0f, 2.6f, 2.0f}, {0.20f, 0.80f, 1.0f}, 1.8f, 12.0f, false);
    }

    // -------------------------------------------------------------------------
    // 7. Rogue Guardian arena (north)
    // -------------------------------------------------------------------------
    {
        Entity arena = CreateEntity("Guardian Arena Ring");
        arena.GetTransform().Position = {0.0f, 0.02f, -10.0f};
        arena.GetTransform().Scale = {30.0f, 0.08f, 30.0f};
        arena.AddMesh(MeshComponent(MeshShape::Cylinder, PBRMaterialType::PillarMarble, true, 2.0f));
        ColliderComponent arenaCol;
        arenaCol.Enabled = false;
        arena.AddCollider(arenaCol);

        const float PI = 3.14159265359f;
        for (int i = 0; i < 10; ++i) {
            float angle = static_cast<float>(i) * (2.0f * PI / 10.0f);
            float x = std::cos(angle) * 15.0f;
            float z = -10.0f + std::sin(angle) * 15.0f;
            if (std::abs(x) < 2.0f && z < -18.0f) continue; // leave the north gate approach open
            addProp("Guardian Arena Column " + std::to_string(i + 1), "assets/models/greek_pillar.obj",
                    {x, 0.0f, z}, {0.0f, ToDegrees(angle), 0.0f}, {1.15f, 1.15f, 1.15f},
                    PBRMaterialType::PillarMarble, {1.6f, 7.0f, 1.6f});
        }

        addProp("Guardian Arena Ruined Wall West", "assets/models/ruined_wall.obj",
                {-19.0f, 0.0f, -10.0f}, {0.0f, 90.0f, 0.0f}, {2.0f, 1.3f, 1.2f},
                PBRMaterialType::FloorCobblestone, {5.0f, 2.8f, 1.3f});
        addProp("Guardian Arena Ruined Wall East", "assets/models/ruined_wall.obj",
                {19.0f, 0.0f, -10.0f}, {0.0f, -90.0f, 0.0f}, {2.0f, 1.3f, 1.2f},
                PBRMaterialType::FloorCobblestone, {5.0f, 2.8f, 1.3f});
        addProp("Guardian Arena Ruined Wall South", "assets/models/ruined_wall.obj",
                {0.0f, 0.0f, 3.0f}, {0.0f, 0.0f, 0.0f}, {2.2f, 1.2f, 1.2f},
                PBRMaterialType::FloorCobblestone, {5.5f, 2.6f, 1.3f});

        addBrazier("Guardian Brazier NW", {-8.0f, 0.0f, -16.0f});
        addBrazier("Guardian Brazier NE", {8.0f, 0.0f, -16.0f});
        addBrazier("Guardian Brazier SW", {-8.0f, 0.0f, -4.0f});
        addBrazier("Guardian Brazier SE", {8.0f, 0.0f, -4.0f});

        Entity ward = addProp("Guardian Ward Crystal", "assets/models/crystal_obelisk.obj",
                {0.0f, 0.1f, -18.0f}, {0.0f, 30.0f, 0.0f}, {1.25f, 1.25f, 1.25f},
                PBRMaterialType::RelicCyberGold, {1.4f, 3.2f, 1.4f});
        ward.GetMesh().Emissive = 2.6f;
        addLight("Guardian Ward Glow", {0.0f, 2.0f, -18.0f}, {0.85f, 0.18f, 0.20f}, 3.2f, 16.0f, true, 4.0f);

        addDecor("Guardian Arena Dummy West", "assets/models/target_dummy.obj",
                 {-13.0f, 0.0f, -10.0f}, {0.0f, 90.0f, 0.0f}, {1.15f, 1.15f, 1.15f}, PBRMaterialType::TeakWood);
        addDecor("Guardian Arena Dummy East", "assets/models/target_dummy.obj",
                 {13.0f, 0.0f, -10.0f}, {0.0f, -90.0f, 0.0f}, {1.15f, 1.15f, 1.15f}, PBRMaterialType::TeakWood);

        Entity bossTrigger = CreateEntity("Trigger: Guardian Arena Awakening");
        bossTrigger.GetTransform().Position = {0.0f, 0.5f, -2.5f};
        bossTrigger.AddTriggerVolume(TriggerVolumeComponent(
            TriggerAction::AwakenBoss,
            Vec3(0.0f, 0.5f, -2.5f),
            Vec3(7.0f, 2.0f, 2.0f),
            true,
            "THE GUARDIAN STIRS // AETHERFALL'S WARDEN AWAKENS"));
    }

    // -------------------------------------------------------------------------
    // 8. Northern gate, watch towers and the sea cliff backdrop
    // -------------------------------------------------------------------------
    {
        addProp("Northern Citadel Archway", "assets/models/roman_archway.obj",
                {0.0f, 0.0f, -27.0f}, {0.0f, 0.0f, 0.0f}, {1.9f, 1.9f, 1.9f},
                PBRMaterialType::PillarMarble, {10.0f, 9.0f, 4.0f});

        addBox("Northern Gate Tower West", {-9.5f, 4.0f, -27.0f}, {6.0f, 8.0f, 6.0f},
               PBRMaterialType::FloorCobblestone, 2.4f);
        addBox("Northern Gate Tower East", {9.5f, 4.0f, -27.0f}, {6.0f, 8.0f, 6.0f},
               PBRMaterialType::FloorCobblestone, 2.4f);
        addBox("Northern Gate Wall West", {-15.0f, 3.0f, -27.0f}, {7.0f, 6.0f, 4.0f},
               PBRMaterialType::FloorCobblestone, 2.2f);
        addBox("Northern Gate Wall East", {15.0f, 3.0f, -27.0f}, {7.0f, 6.0f, 4.0f},
               PBRMaterialType::FloorCobblestone, 2.2f);
        addBox("Northern Gate Parapet", {0.0f, 8.3f, -27.0f}, {26.0f, 0.6f, 4.5f},
               PBRMaterialType::PillarMarble, 1.0f, false);

        addBox("Northern Gate Path", {0.0f, -0.02f, -34.0f}, {10.0f, 0.16f, 14.0f},
               PBRMaterialType::PillarMarble, 1.8f);

        addBrazier("Gate Brazier West", {-6.5f, 0.0f, -23.0f});
        addBrazier("Gate Brazier East", {6.5f, 0.0f, -23.0f});

        Entity gateCrystalW = addProp("Gate Crystal West", "assets/models/crystal_obelisk.obj",
                {-5.0f, 0.1f, -31.0f}, {0.0f, 15.0f, 0.0f}, {1.0f, 1.0f, 1.0f},
                PBRMaterialType::RelicCyberGold, {1.2f, 2.6f, 1.2f});
        gateCrystalW.GetMesh().Emissive = 2.4f;
        addLight("Gate Crystal Glow West", {-5.0f, 1.9f, -31.0f}, {0.20f, 0.82f, 1.0f}, 2.6f, 13.0f, false);
        Entity gateCrystalE = addProp("Gate Crystal East", "assets/models/crystal_obelisk.obj",
                {5.0f, 0.1f, -31.0f}, {0.0f, -15.0f, 0.0f}, {1.0f, 1.0f, 1.0f},
                PBRMaterialType::RelicCyberGold, {1.2f, 2.6f, 1.2f});
        gateCrystalE.GetMesh().Emissive = 2.4f;
        addLight("Gate Crystal Glow East", {5.0f, 1.9f, -31.0f}, {0.20f, 0.82f, 1.0f}, 2.6f, 13.0f, false);

        Entity gateNotice = CreateEntity("Trigger: Northern Gate");
        gateNotice.GetTransform().Position = {0.0f, 0.5f, -21.5f};
        gateNotice.AddTriggerVolume(TriggerVolumeComponent(
            TriggerAction::ShowNotification,
            Vec3(0.0f, 0.5f, -21.5f),
            Vec3(8.0f, 2.0f, 2.0f),
            true,
            "THE NORTHERN GATE // Beyond lies the Aetherfall sea."));

        addDecor("Gate Watch Banner West", "assets/models/polyhaven/antique_ceramic_vase_01/antique_ceramic_vase_01_1k.gltf",
                 {-8.0f, 8.1f, -25.0f}, {0.0f, 0.0f, 0.0f}, {1.6f, 1.6f, 1.6f}, PBRMaterialType::RelicCyberGold);
        addDecor("Gate Watch Banner East", "assets/models/polyhaven/antique_ceramic_vase_01/antique_ceramic_vase_01_1k.gltf",
                 {8.0f, 8.1f, -25.0f}, {0.0f, 0.0f, 0.0f}, {1.6f, 1.6f, 1.6f}, PBRMaterialType::RelicCyberGold);
    }

    // -------------------------------------------------------------------------
    // 9. Coastal flora, arena cover boulders and ground scatter
    // -------------------------------------------------------------------------
    {
        const Vec3 treePositions[] = {
            {-16.0f, 0.0f, 23.0f}, {17.0f, 0.0f, 23.0f}, {-27.0f, 0.0f, 17.0f},
            {27.0f, 0.0f, 17.0f}, {-31.0f, 0.0f, -18.0f}, {31.0f, 0.0f, -18.0f}
        };
        for (int i = 0; i < 6; ++i) {
            addDecor("Aetherfall Island Tree " + std::to_string(i + 1),
                     "assets/models/polyhaven/island_tree_01/island_tree_01_1k.gltf",
                     treePositions[i], {0.0f, static_cast<float>(i) * 61.0f, 0.0f},
                     {1.25f + (i % 2) * 0.15f, 1.25f + (i % 2) * 0.15f, 1.25f + (i % 2) * 0.15f},
                     PBRMaterialType::TeakWood);
        }

        for (int i = 0; i < 5; ++i) {
            float x = -14.0f + static_cast<float>(i) * 7.0f;
            addDecor("Aetherfall Fir Sapling " + std::to_string(i + 1),
                     "assets/models/polyhaven/fir_sapling/fir_sapling_1k.gltf",
                     {x, 0.0f, -21.0f + (i % 2) * 1.5f}, {0.0f, static_cast<float>(i) * 47.0f, 0.0f},
                     {1.3f, 1.3f, 1.3f}, PBRMaterialType::TeakWood);
        }

        addDecor("Aetherfall Dead Trunk West", "assets/models/polyhaven/dead_tree_trunk_02/dead_tree_trunk_02_1k.gltf",
                 {-30.0f, 0.0f, -6.0f}, {0.0f, 20.0f, 0.0f}, {1.5f, 1.5f, 1.5f}, PBRMaterialType::TeakWood);
        addDecor("Aetherfall Dead Trunk East", "assets/models/polyhaven/dead_tree_trunk_02/dead_tree_trunk_02_1k.gltf",
                 {30.0f, 0.0f, -2.0f}, {0.0f, -35.0f, 0.0f}, {1.4f, 1.4f, 1.4f}, PBRMaterialType::TeakWood);
        addDecor("Aetherfall Tree Stump", "assets/models/polyhaven/tree_stump_02/tree_stump_02_1k.gltf",
                 {-12.0f, 0.0f, 15.0f}, {0.0f, 65.0f, 0.0f}, {1.2f, 1.2f, 1.2f}, PBRMaterialType::TeakWood);

        const Vec3 boulderPositions[] = {
            {-12.0f, 0.0f, 2.0f}, {12.0f, 0.0f, -2.0f},
            {-24.0f, 0.0f, -24.0f}, {24.0f, 0.0f, -24.0f}
        };
        for (int i = 0; i < 4; ++i) {
            addProp("Aetherfall Arena Boulder " + std::to_string(i + 1),
                    "assets/models/polyhaven/boulder_01/boulder_01_1k.gltf",
                    boulderPositions[i], {0.0f, static_cast<float>(i) * 73.0f, 0.0f},
                    {1.7f, 1.5f, 1.7f}, PBRMaterialType::FloorCobblestone,
                    {3.4f, 2.8f, 3.4f});
        }

        const Vec3 flowerPositions[] = {
            {-18.0f, 0.0f, 18.0f}, {18.0f, 0.0f, 18.0f}, {-6.0f, 0.0f, 20.0f},
            {6.0f, 0.0f, 20.0f}, {-16.0f, 0.0f, -1.0f}, {16.0f, 0.0f, -1.0f}
        };
        for (int i = 0; i < 6; ++i) {
            addDecor("Aetherfall Celandine " + std::to_string(i + 1),
                     "assets/models/polyhaven/celandine_01/celandine_01_1k.gltf",
                     flowerPositions[i], {0.0f, static_cast<float>(i) * 31.0f, 0.0f},
                     {1.1f, 1.1f, 1.1f}, PBRMaterialType::TeakWood);
            addDecor("Aetherfall Dandelion " + std::to_string(i + 1),
                     "assets/models/polyhaven/dandelion_01/dandelion_01_1k.gltf",
                     {flowerPositions[i].x + 1.4f, 0.0f, flowerPositions[i].z + 0.6f},
                     {0.0f, static_cast<float>(i) * 57.0f, 0.0f}, {1.0f, 1.0f, 1.0f},
                     PBRMaterialType::TeakWood);
        }

        addLight("Citadel Golden Rim Light", {-24.0f, 9.0f, 30.0f}, {1.0f, 0.72f, 0.40f}, 1.6f, 46.0f, false);
        addLight("Citadel Cool Fill", {22.0f, 8.0f, -26.0f}, {0.35f, 0.55f, 0.95f}, 1.3f, 42.0f, false);
    }

    // -------------------------------------------------------------------------
    // 10. Player spawn at the shoreline, facing the citadel
    // -------------------------------------------------------------------------
    {
        Entity player = CreateEntity("ThirdPersonPlayer");
        player.GetTransform().Position = {0.0f, 0.0f, 30.0f};
        player.GetTransform().Rotation = {0.0f, 180.0f, 0.0f};
        if (auto* playerRec = FindRecord(player.GetID())) playerRec->IsPlayer = true;
    }

    std::cout << "[HELA TEMPLATE] Aetherfall Citadel generated ("
              << GetEntities().size() << " actors, Poly Haven CC0 photogrammetry)." << std::endl;
}

} // namespace Hela
