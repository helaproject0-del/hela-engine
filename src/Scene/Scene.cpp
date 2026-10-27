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

void Scene::Clear() {
    m_Entities.clear();
    m_NextEntityID = 1;
    m_State = SceneState::Edit;
    m_PendingEvents.clear();
    m_ActiveNotification.clear();
    m_Objective.clear();
    m_NotificationTimer = 0.0f;
    m_RelicCarried = false;
    m_ArenaGateLocked = false;
    m_ExcaliburEmpowered = false;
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
    m_CurrentScenePath = "assets/scenes/empty_sandbox.hela";

    // 1. Endless Developer Sandbox Grid Floor Platform
    {
        Entity grid = CreateEntity("Developer Sandbox Grid (Floor)");
        grid.GetTransform().Position = {0.0f, -0.5f, 0.0f};
        grid.GetTransform().Scale = {64.0f, 0.2f, 64.0f};
        grid.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 0.35f));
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

    Entity floor = CreateEntity("Starter Courtyard Ground");
    floor.GetTransform().Position = {0.0f, -0.35f, 0.0f};
    floor.GetTransform().Scale = {30.0f, 0.3f, 30.0f};
    floor.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 0.65f));

    const Vec3 wallPositions[] = {{0, 1.4f, -14.2f}, {0, 1.4f, 14.2f}, {-14.2f, 1.4f, 0}, {14.2f, 1.4f, 0}};
    for (int i = 0; i < 4; ++i) {
        Entity wall = CreateEntity("Starter Courtyard Boundary " + std::to_string(i + 1));
        wall.GetTransform().Position = wallPositions[i];
        wall.GetTransform().Scale = i < 2 ? Vec3(15.0f, 2.0f, 0.6f) : Vec3(0.6f, 2.0f, 15.0f);
        wall.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.75f));
    }

    const Vec3 coverPositions[] = {{-4.0f, 0.4f, -3.0f}, {4.0f, 0.4f, -6.0f}, {-5.0f, 0.4f, -9.0f}};
    for (int i = 0; i < 3; ++i) {
        Entity cover = CreateEntity("Practice Cover Block " + std::to_string(i + 1));
        cover.GetTransform().Position = coverPositions[i];
        cover.GetTransform().Scale = {1.7f, 0.8f, 1.2f};
        cover.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::TeakWood, true, 0.8f));
    }

    for (int i = 0; i < 3; ++i) {
        Entity target = CreateEntity("First Person Practice Target " + std::to_string(i + 1));
        target.GetTransform().Position = {-5.0f + i * 5.0f, 0.0f, -10.0f};
        target.GetTransform().Scale = {0.85f, 0.85f, 0.85f};
        target.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::TeakWood));
        target.AddInteractive(InteractiveComponent(InteractiveType::TargetDummy, i, true, 1000.0f));
    }

    Entity sunlight = CreateEntity("Starter Warm Fill Light");
    sunlight.GetTransform().Position = {4.0f, 9.0f, 5.0f};
    sunlight.AddPointLight(PointLightComponent({1.0f, 0.91f, 0.76f}, 3.0f, 38.0f, false));
}

void Scene::CreateThirdPersonStarterTemplate() {
    CreateBlankPlaygroundTemplate();
    m_CurrentScenePath = "assets/scenes/third_person_starter.hela";

    // A compact playable training ground around the built-in articulated hero mannequin.
    const Vec3 obstaclePositions[] = {{-6.0f, 0.5f, -4.5f}, {6.0f, 0.5f, -4.5f}, {0.0f, 0.5f, -8.0f}};
    for (int i = 0; i < 3; ++i) {
        Entity obstacle = CreateEntity("Traversal Block " + std::to_string(i + 1));
        obstacle.GetTransform().Position = obstaclePositions[i];
        obstacle.GetTransform().Scale = {2.0f, 1.0f, 1.4f};
        obstacle.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 0.8f));
    }
    m_State = SceneState::Edit;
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
                    evt.Position = trig.Center;
                    m_PendingEvents.push_back(evt);

                    if (!trig.EventMessage.empty()) {
                        m_ActiveNotification = trig.EventMessage;
                        m_NotificationTimer = 4.5f;
                    }

                    std::cout << "[HELA TRIGGER] Fired: " << trig.EventMessage << std::endl;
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
    }

    // 2. Central Ceremonial Altar Plinth & Dais
    {
        Entity dais = CreateEntity("Ceremonial Dais Plinth");
        dais.GetTransform().Position = {0.0f, -0.28f, 0.0f};
        dais.GetTransform().Scale = {2.4f, 0.45f, 2.4f};
        dais.AddMesh(MeshComponent("assets/models/statue_pedestal.obj", PBRMaterialType::PillarMarble));

        Entity altar = CreateEntity("Grand Ceremonial Temple Altar");
        altar.GetTransform().Position = {0.0f, 0.16f, 0.0f};
        altar.GetTransform().Scale = {1.6f, 1.4f, 1.6f};
        altar.AddMesh(MeshComponent("assets/models/temple_altar.obj", PBRMaterialType::PillarMarble));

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

        Entity southWall = CreateEntity("South Colosseum Fortress Wall");
        southWall.GetTransform().Position = {0.0f, -0.5f, 16.5f};
        southWall.GetTransform().Rotation = {0.0f, 180.0f, 0.0f};
        southWall.GetTransform().Scale = {2.2f, 1.2f, 1.2f};
        southWall.AddMesh(MeshComponent("assets/models/ruined_wall.obj", PBRMaterialType::PillarMarble));

        Entity eastWall = CreateEntity("East Colosseum Fortress Wall");
        eastWall.GetTransform().Position = {16.5f, -0.5f, 0.0f};
        eastWall.GetTransform().Rotation = {0.0f, 90.0f, 0.0f};
        eastWall.GetTransform().Scale = {2.2f, 1.2f, 1.2f};
        eastWall.AddMesh(MeshComponent("assets/models/ruined_wall.obj", PBRMaterialType::PillarMarble));

        Entity westWall = CreateEntity("West Colosseum Fortress Wall");
        westWall.GetTransform().Position = {-16.5f, -0.5f, 0.0f};
        westWall.GetTransform().Rotation = {0.0f, -90.0f, 0.0f};
        westWall.GetTransform().Scale = {2.2f, 1.2f, 1.2f};
        westWall.AddMesh(MeshComponent("assets/models/ruined_wall.obj", PBRMaterialType::PillarMarble));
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
    }

    // 5. 2 Broken fallen pillars for combat cover
    {
        Entity broken1 = CreateEntity("Battlefield Fallen Column West");
        broken1.GetTransform().Position = {-6.5f, -0.38f, 7.5f};
        broken1.GetTransform().Rotation = {80.0f, 25.0f, 0.0f};
        broken1.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        broken1.AddMesh(MeshComponent("assets/models/broken_pillar.obj", PBRMaterialType::PillarMarble));

        Entity broken2 = CreateEntity("Battlefield Fallen Column East");
        broken2.GetTransform().Position = {7.5f, -0.38f, -6.5f};
        broken2.GetTransform().Rotation = {85.0f, -40.0f, 0.0f};
        broken2.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        broken2.AddMesh(MeshComponent("assets/models/broken_pillar.obj", PBRMaterialType::PillarMarble));
    }

    // 6. Practice Combat Target Dummies
    {
        Entity dummy1 = CreateEntity("Training Dummy West");
        dummy1.GetTransform().Position = {-4.5f, -0.3f, 3.5f};
        dummy1.GetTransform().Rotation = {0.0f, 30.0f, 0.0f};
        dummy1.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
        dummy1.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::TeakWood));

        Entity dummy2 = CreateEntity("Training Dummy East");
        dummy2.GetTransform().Position = {4.5f, -0.3f, 3.5f};
        dummy2.GetTransform().Rotation = {0.0f, -30.0f, 0.0f};
        dummy2.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
        dummy2.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::TeakWood));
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
    }

    // 2. Central Sanctuary Pedestal Dais
    {
        Entity dais = CreateEntity("Center Platform Pedestal");
        dais.GetTransform().Position = {0.0f, -0.28f, 0.0f};
        dais.GetTransform().Scale = {3.2f, 0.45f, 3.2f};
        dais.AddMesh(MeshComponent("assets/models/statue_pedestal.obj", PBRMaterialType::PillarMarble));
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
    }

    // 4. Non-Hostile Practice Target Dummies for Sword Combat Testing
    {
        Entity dummy1 = CreateEntity("Practice Training Dummy 1");
        dummy1.GetTransform().Position = {-3.5f, -0.3f, 3.0f};
        dummy1.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
        dummy1.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::TeakWood));
        dummy1.AddInteractive(InteractiveComponent(InteractiveType::TargetDummy, 0, true, 1000.0f));

        Entity dummy2 = CreateEntity("Practice Training Dummy 2");
        dummy2.GetTransform().Position = {3.5f, -0.3f, 3.0f};
        dummy2.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
        dummy2.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::TeakWood));
        dummy2.AddInteractive(InteractiveComponent(InteractiveType::TargetDummy, 1, true, 1000.0f));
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
    CreateDefaultCourtyardScene();
    m_CurrentScenePath = "assets/scenes/archviz_showcase.hela";
    std::cout << "[HELA TEMPLATE] Cinematic ArchViz Showcase Template generated with Classical Greek Courtyard Sanctuary!" << std::endl;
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

} // namespace Hela
