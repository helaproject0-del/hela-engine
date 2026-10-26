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
    }
}

// =============================================================================
// Scene Method Implementations
// =============================================================================
EntityRecord* Scene::FindRecord(uint32_t id) {
    for (auto& rec : m_Entities) {
        if (rec.ID == id) return &rec;
    }
    return nullptr;
}

const EntityRecord* Scene::FindRecord(uint32_t id) const {
    for (const auto& rec : m_Entities) {
        if (rec.ID == id) return &rec;
    }
    return nullptr;
}

Entity Scene::CreateEntity(const std::string& name) {
    EntityRecord rec;
    rec.ID = m_NextEntityID++;
    rec.Tag.Tag = name;
    rec.Tag.Active = true;
    m_Entities.push_back(rec);
    return Entity(rec.ID, this);
}

void Scene::DestroyEntity(Entity entity) {
    if (!entity.IsValid()) return;
    uint32_t id = entity.GetID();
    m_Entities.erase(
        std::remove_if(m_Entities.begin(), m_Entities.end(), [id](const EntityRecord& r) {
            return r.ID == id;
        }),
        m_Entities.end()
    );
}

Entity Scene::GetEntity(uint32_t id) {
    EntityRecord* rec = FindRecord(id);
    if (rec) return Entity(rec->ID, this);
    return Entity();
}

void Scene::CreateDefaultCourtyardScene() {
    m_Entities.clear();
    m_NextEntityID = 1;

    // 1. Ground Courtyard Platform
    {
        Entity e = CreateEntity("Ground Platform (Cobblestone)");
        e.GetTransform().Position = {0.0f, -0.6f, 0.0f};
        e.GetTransform().Scale = {28.0f, 0.2f, 28.0f};
        e.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 0.55f));
    }

    // 2. Retaining Walls (North, East, West, South)
    {
        Entity n = CreateEntity("North Retaining Wall");
        n.GetTransform().Position = {0.0f, -0.1f, -13.8f};
        n.GetTransform().Scale = {27.6f, 0.8f, 0.6f};
        n.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));

        Entity e = CreateEntity("East Retaining Wall");
        e.GetTransform().Position = {13.8f, -0.1f, 0.0f};
        e.GetTransform().Scale = {0.6f, 0.8f, 27.6f};
        e.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));

        Entity w = CreateEntity("West Retaining Wall");
        w.GetTransform().Position = {-13.8f, -0.1f, 0.0f};
        w.GetTransform().Scale = {0.6f, 0.8f, 27.6f};
        w.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));

        Entity s1 = CreateEntity("South Wall (Left Wing)");
        s1.GetTransform().Position = {-8.5f, -0.1f, 13.8f};
        s1.GetTransform().Scale = {10.5f, 0.8f, 0.6f};
        s1.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));

        Entity s2 = CreateEntity("South Wall (Right Wing)");
        s2.GetTransform().Position = {8.5f, -0.1f, 13.8f};
        s2.GetTransform().Scale = {10.5f, 0.8f, 0.6f};
        s2.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));
    }

    // 3. Central Sacred Altar (3-Tier Stepped Sanctuary)
    {
        Entity t1 = CreateEntity("Altar Tier 1 (Base)");
        t1.GetTransform().Position = {0.0f, -0.38f, 0.0f};
        t1.GetTransform().Scale = {9.5f, 0.25f, 9.5f};
        t1.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 0.75f));

        Entity t2 = CreateEntity("Altar Tier 2 (Middle)");
        t2.GetTransform().Position = {0.0f, -0.15f, 0.0f};
        t2.GetTransform().Scale = {7.2f, 0.25f, 7.2f};
        t2.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 0.75f));

        Entity t3 = CreateEntity("Altar Tier 3 (Carved Dais)");
        t3.GetTransform().Position = {0.0f, 0.12f, 0.0f};
        t3.GetTransform().Scale = {4.8f, 0.30f, 4.8f};
        t3.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));
    }

    // 4. Center Hovering Cyber-Gold Relic
    {
        Entity relic = CreateEntity("Cyber-Gold Sacred Relic");
        relic.GetTransform().Position = {0.0f, 1.4f, 0.0f};
        relic.GetTransform().Scale = {1.25f, 1.25f, 1.25f};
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

    // 6. 8 Imperial Marble Columns (24-Sided Fluted Cylinders with Plinths & Crowns)
    static const Vec3 pillarPositions[] = {
        {-7.0f, 1.6f, -7.0f},
        { 7.0f, 1.6f, -7.0f},
        {-7.0f, 1.6f,  7.0f},
        { 7.0f, 1.6f,  7.0f},
        {-7.0f, 1.6f,  0.0f},
        { 7.0f, 1.6f,  0.0f},
        { 0.0f, 1.6f, -7.0f},
        { 0.0f, 1.6f,  7.0f}
    };

    for (size_t i = 0; i < 8; ++i) {
        Vec3 pos = pillarPositions[i];

        Entity plinth = CreateEntity("Pillar Base Plinth " + std::to_string(i + 1));
        plinth.GetTransform().Position = {pos.x, -0.35f, pos.z};
        plinth.GetTransform().Scale = {1.3f, 0.35f, 1.3f};
        plinth.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));

        Entity shaft = CreateEntity("Fluted Marble Column " + std::to_string(i + 1));
        shaft.GetTransform().Position = {pos.x, pos.y, pos.z};
        shaft.GetTransform().Scale = {1.0f, 3.6f, 1.0f};
        shaft.AddMesh(MeshComponent(MeshShape::Cylinder, PBRMaterialType::PillarMarble, false, 1.0f));

        Entity crown = CreateEntity("Pillar Capital Crown " + std::to_string(i + 1));
        crown.GetTransform().Position = {pos.x, 3.55f, pos.z};
        crown.GetTransform().Scale = {1.3f, 0.35f, 1.3f};
        crown.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));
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

    // 8b. Ancient Temple Urns beside the Inner Sanctuary
    Entity urn1 = CreateEntity("Ancient Temple Amphora (NW)");
    urn1.GetTransform().Position = {-2.2f, -0.05f, -2.2f};
    urn1.GetTransform().Scale = {0.85f, 0.85f, 0.85f};
    urn1.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::RelicCyberGold));

    Entity urn2 = CreateEntity("Ancient Temple Amphora (NE)");
    urn2.GetTransform().Position = {2.2f, -0.05f, -2.2f};
    urn2.GetTransform().Scale = {0.85f, 0.85f, 0.85f};
    urn2.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::RelicCyberGold));

    // 8c. Floating Arcane Cyber Blade
    Entity blade = CreateEntity("Arcane Cyber Blade of Eternity");
    blade.GetTransform().Position = {0.0f, 1.15f, 3.2f};
    blade.GetTransform().Scale = {1.15f, 1.15f, 1.15f};
    blade.GetTransform().Rotation = {15.0f, 45.0f, 0.0f};
    auto bladeMesh = MeshComponent("assets/models/arcane_blade.obj", PBRMaterialType::RelicCyberGold);
    bladeMesh.Emissive = 2.2f;
    blade.AddMesh(bladeMesh);

    std::cout << "[HELA SCENE] Default Courtyard Scene populated with "
              << m_Entities.size() << " Data-Oriented Entities (including Custom 3D OBJ Assets)!" << std::endl;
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

    // Update entity dynamic transforms
    for (auto& entity : m_Entities) {
        if (!entity.Tag.Active) continue;

        if (entity.HasInteractive) {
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
}

} // namespace Hela
