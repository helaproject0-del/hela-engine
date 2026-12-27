#include "Scene.h"
#include "Entity.h"
#include "SceneSerializer.h"
#include "../Renderer/Renderer.h"
#include <iostream>
#include <filesystem>

namespace Hela {

// =========================================================================
// Core Clean Production Templates
// =========================================================================

void Scene::CreateEmptySandboxScene() {
    Clear();
    SetWeaponsEnabled(false);
    m_CurrentScenePath = "assets/scenes/empty_sandbox.hela";

    if (std::filesystem::exists(m_CurrentScenePath)) {
        if (SceneSerializer::Load(m_CurrentScenePath, *this)) {
            std::cout << "[HELA SCENE] Clean Developer Empty Sandbox loaded from disk!" << std::endl;
            return;
        }
    }

    // Clean Procedural Empty Sandbox Fallback (UE5 AAA Daylight + Architectural Satin Floor)
    SetTimeOfDay(15.4f);
    SetFogDensity(0.035f);
    SetSunIntensity(1.48f);
    SetSunAzimuth(38.0f);
    {
        Entity grid = CreateEntity("Developer Sandbox Grid (Floor)");
        grid.GetTransform().Position = {0.0f, -0.5f, 0.0f};
        grid.GetTransform().Scale = {64.0f, 0.2f, 64.0f};
        MeshComponent floorMesh(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 0.35f);
        floorMesh.Roughness = 0.42f;
        floorMesh.BaseColor = {0.82f, 0.84f, 0.87f};
        grid.AddMesh(floorMesh);
        grid.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
    }
    std::cout << "[HELA SCENE] Clean Developer Empty Sandbox created (UE5 AAA Lighting)!" << std::endl;
}

void Scene::CreateTacticalShooterSandboxScene() {
    Clear();
    m_CurrentScenePath = "assets/scenes/tactical_shooter_sandbox.hela";
    SetFirstPerson(true);
    SetGameplayMode(GameplayMode::FirstPerson);
    SetWeaponsEnabled(true);

    if (std::filesystem::exists(m_CurrentScenePath)) {
        if (SceneSerializer::Load(m_CurrentScenePath, *this)) {
            std::cout << "[HELA SCENE] Tactical Shooter Sandbox loaded from disk!" << std::endl;
            return;
        }
    }

    // Fallback if file missing
    CreateFirstPersonStarterTemplate();
}

void Scene::CreateFirstPersonStarterTemplate() {
    Clear();
    m_CurrentScenePath = "assets/scenes/first_person_starter.hela";
    SetFirstPerson(true);
    SetGameplayMode(GameplayMode::FirstPerson);
    SetWeaponsEnabled(true);
    SetTimeOfDay(14.5f);
    SetFogDensity(0.08f);
    SetSunIntensity(1.25f);

    if (std::filesystem::exists(m_CurrentScenePath)) {
        if (SceneSerializer::Load(m_CurrentScenePath, *this)) {
            std::cout << "[HELA TEMPLATE] First-Person Starter Scene loaded from disk!" << std::endl;
            return;
        }
    }

    // Minimal Procedural Fallback
    {
        Entity floor = CreateEntity("Shooting Range Ground");
        floor.GetTransform().Position = {0.0f, -0.5f, 0.0f};
        floor.GetTransform().Scale = {48.0f, 0.2f, 48.0f};
        floor.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 0.5f));
        floor.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
    }
    {
        Entity sun = CreateEntity("Sun Warm Fill Light");
        sun.GetTransform().Position = {6.0f, 12.0f, 6.0f};
        sun.AddPointLight(PointLightComponent({1.0f, 0.96f, 0.88f}, 3.2f, 45.0f, false));
    }
}

void Scene::CreateThirdPersonStarterTemplate() {
    Clear();
    m_CurrentScenePath = "assets/scenes/third_person_starter.hela";
    m_Settings.Title = "Third Person Starter";
    m_Settings.CharacterProfilePath = "assets/characters/default_mannequin.hela_char";
    SetFirstPerson(false);
    SetGameplayMode(GameplayMode::ThirdPerson);
    SetWeaponsEnabled(false);
    SetUseDefaultShowcaseControls(true);
    // Crisp late-afternoon directional sun + pure UE5 SkyAtmosphere & Volumetric Clouds (no grey overcast HDRI!)
    SetTimeOfDay(15.65f);
    SetFogDensity(0.014f);
    SetSunIntensity(1.38f);
    SetHDRIPath("");
    SetHDRIIntensity(1.0f);

    if (std::filesystem::exists(m_CurrentScenePath)) {
        if (SceneSerializer::Load(m_CurrentScenePath, *this)) {
            std::cout << "[HELA TEMPLATE] Third-Person Starter Scene loaded from disk!" << std::endl;
            return;
        }
    }

    // =========================================================================
    // UE5.5 GASP-Style Rooftop Architectural Motion Matching & Parkour Arena
    // Matches template_third_person.jpg: platinum architectural concrete,
    // reflective dark slate deck, LED-trimmed runway, steel cross-braced
    // two-story overpass pavilion, floating stair treads, and parkour blocks!
    // =========================================================================
    const char* kMatConcrete = "assets/materials/ue5_arch_concrete.hela_mat";
    const char* kMatSlate    = "assets/materials/ue5_slate_deck.hela_mat";
    const char* kMatSteel    = "assets/materials/ue5_brushed_steel.hela_mat";
    const char* kMatLED      = "assets/materials/ue5_led_strip.hela_mat";

    auto spawnArch = [&](const std::string& name, const Vec3& pos, const Vec3& scale,
                         const char* matAsset, const Vec3& tint = {1.0f, 1.0f, 1.0f},
                         bool hasCollider = true, const Vec3& rotDeg = {0.0f, 0.0f, 0.0f},
                         float triScale = 1.0f, float emissive = 0.0f) -> Entity {
        Entity e = CreateEntity(name);
        e.GetTransform().Position = pos;
        e.GetTransform().Rotation = rotDeg;
        e.GetTransform().Scale = scale;
        MeshComponent mc(MeshShape::Cube, PBRMaterialType::PillarMarble, true, triScale);
        if (matAsset && matAsset[0] != '\0') mc.MaterialAssetPath = matAsset;
        mc.BaseColor = tint;
        mc.Emissive = emissive;
        mc.CastsShadow = (emissive < 0.5f);
        e.AddMesh(mc);
        if (hasCollider) {
            e.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
        }
        return e;
    };

    // 1. Primary Third-Person Player (UE5 Manny + Motorica Motion Matching)
    {
        Entity player = CreateEntity("ThirdPersonPlayer");
        player.GetTransform().Position = {0.0f, 0.0f, 8.5f};
        player.GetTransform().Rotation = {0.0f, 0.0f, 0.0f};
        player.GetTransform().Scale = {1.0f, 1.0f, 1.0f};
        MeshComponent pm(MeshShape::CustomModel, PBRMaterialType::PillarMarble, false, 1.0f);
        pm.ModelPath = "assets/models/player/ue5_manny/manny.emm";
        player.AddMesh(pm);
        if (auto* rec = FindRecord(player.GetID())) {
            rec->IsPlayer = true;
        }
    }

    // 2. Dark Reflective Slate Rooftop Deck & Platinum LED-Trimmed Runway (Top surface at y = 0.0)
    spawnArch("Rooftop Slate Main Deck", {0.0f, -0.30f, -2.0f}, {68.0f, 0.60f, 68.0f},
              kMatSlate, {1.0f, 1.0f, 1.0f}, true, {0.0f, 0.0f, 0.0f}, 1.0f);
    spawnArch("Center Platinum Sprint Runway", {0.0f, -0.24f, 0.5f}, {4.8f, 0.50f, 44.0f},
              kMatConcrete, {1.02f, 1.02f, 1.04f}, true, {0.0f, 0.0f, 0.0f}, 1.0f);
    // Luminous Recessed LED Runway Edge Strips (triggers crisp Dual-Kawase HDR bloom!)
    spawnArch("Runway LED Trim Left",  {-2.28f, 0.015f, 0.5f}, {0.09f, 0.03f, 43.6f},
              kMatLED, {1.0f, 1.0f, 1.0f}, false, {0.0f, 0.0f, 0.0f}, 1.0f, 2.85f);
    spawnArch("Runway LED Trim Right", { 2.28f, 0.015f, 0.5f}, {0.09f, 0.03f, 43.6f},
              kMatLED, {1.0f, 1.0f, 1.0f}, false, {0.0f, 0.0f, 0.0f}, 1.0f, 2.85f);

    // Sleek Rooftop Perimeter Parapets + Brushed Steel Safety Railings (reveals distant mountains!)
    spawnArch("Perimeter Parapet North", {0.0f, 0.18f, -35.6f}, {68.0f, 0.36f, 0.80f}, kMatConcrete);
    spawnArch("Perimeter Railing North", {0.0f, 0.92f, -35.6f}, {67.6f, 0.07f, 0.09f}, kMatSteel, {1.0f, 1.0f, 1.0f}, false);
    spawnArch("Perimeter Parapet South", {0.0f, 0.18f,  31.6f}, {68.0f, 0.36f, 0.80f}, kMatConcrete);
    spawnArch("Perimeter Parapet West",  {-33.6f, 0.18f, -2.0f}, {0.80f, 0.36f, 66.4f}, kMatConcrete);
    spawnArch("Perimeter Railing West",  {-33.6f, 0.92f, -2.0f}, {0.09f, 0.07f, 66.0f}, kMatSteel, {1.0f, 1.0f, 1.0f}, false);
    spawnArch("Perimeter Parapet East",  { 33.6f, 0.18f, -2.0f}, {0.80f, 0.36f, 66.4f}, kMatConcrete);
    spawnArch("Perimeter Railing East",  { 33.6f, 0.92f, -2.0f}, {0.09f, 0.07f, 66.0f}, kMatSteel, {1.0f, 1.0f, 1.0f}, false);

    // 3. Kong-Vault Hurdle Lane (West Lane: 0.90m high architectural concrete barriers with brushed steel caps!)
    for (int h = 0; h < 3; ++h) {
        const float hz = 1.5f - static_cast<float>(h) * 6.2f;
        const float hh = (h == 1) ? 0.95f : 0.90f;
        spawnArch("Parkour Vault Hurdle " + std::to_string(h + 1), {-7.8f, hh * 0.5f, hz}, {4.2f, hh, 0.52f},
                  kMatConcrete, {0.96f, 0.97f, 0.99f});
        spawnArch("Vault Hurdle Steel Cap " + std::to_string(h + 1), {-7.8f, hh + 0.02f, hz}, {4.24f, 0.05f, 0.56f},
                  kMatSteel, {0.22f, 0.60f, 0.95f}, false);
    }

    // 4. Stepped Low-Mantle & High-Climb Architectural Platforms (Center-North)
    spawnArch("Low Mantle Platform (0.86m)", {0.0f, 0.43f, -4.8f}, {5.0f, 0.86f, 4.0f},
              kMatConcrete, {0.98f, 0.99f, 1.0f});
    spawnArch("High Climb Deck (1.68m)", {0.0f, 0.84f, -10.4f}, {6.4f, 1.68f, 5.4f},
              kMatConcrete, {0.93f, 0.95f, 0.98f});

    // 5. Two-Story Modernist Concrete & Steel Overpass Pavilion (matches template_third_person.jpg!)
    spawnArch("Upper Overlook Deck (2.56m)", {0.0f, 1.28f, -17.2f}, {9.2f, 2.56f, 6.8f},
              kMatConcrete, {0.97f, 0.98f, 1.0f});
    // Cantilevered Modernist Upper Canopy Roof + Angled Architectural Wing + Steel Cross-Bracing!
    spawnArch("Pavilion Cantilever Canopy Roof", {-3.4f, 5.65f, -17.2f}, {16.8f, 0.42f, 7.2f},
              kMatConcrete, {1.0f, 1.0f, 1.02f});
    spawnArch("Pavilion Canopy LED Underside Strip", {-3.4f, 5.42f, -14.0f}, {15.6f, 0.04f, 0.12f},
              kMatLED, {1.0f, 1.0f, 1.0f}, false, {0.0f, 0.0f, 0.0f}, 1.0f, 2.6f);
    spawnArch("Pavilion Sloped Fin Wall East", {4.4f, 4.10f, -17.2f}, {0.48f, 3.30f, 6.6f},
              kMatConcrete, {0.94f, 0.96f, 0.99f});
    spawnArch("Pavilion Steel Column Front-Left",  {-10.8f, 2.80f, -14.2f}, {0.42f, 5.60f, 0.42f}, kMatSteel);
    spawnArch("Pavilion Steel Column Back-Left",   {-10.8f, 2.80f, -20.2f}, {0.42f, 5.60f, 0.42f}, kMatSteel);
    spawnArch("Pavilion Steel Column Mid-Front",   {-4.2f,  4.10f, -14.2f}, {0.38f, 3.10f, 0.38f}, kMatSteel);
    spawnArch("Pavilion Steel Column Mid-Back",    {-4.2f,  4.10f, -20.2f}, {0.38f, 3.10f, 0.38f}, kMatSteel);
    // Iconic X-Truss Steel Cross-Bracing under Elevated Skybridge
    spawnArch("Steel X-Brace A", {-10.8f, 1.28f, -17.2f}, {0.14f, 3.60f, 0.14f}, kMatSteel, {1.0f, 1.0f, 1.0f}, false, {42.0f, 0.0f, 0.0f});
    spawnArch("Steel X-Brace B", {-10.8f, 1.28f, -17.2f}, {0.14f, 3.60f, 0.14f}, kMatSteel, {1.0f, 1.0f, 1.0f}, false, {-42.0f, 0.0f, 0.0f});

    // 8-Step Floating Architectural Staircase up the East side (tests Foot IK & stair stepping!)
    for (int step = 0; step < 8; ++step) {
        const float h = (static_cast<float>(step + 1) / 8.0f) * 2.56f;
        const float z = -10.6f - static_cast<float>(step) * 0.66f;
        spawnArch("Stair Step " + std::to_string(step + 1), {6.5f, h * 0.5f, z}, {3.6f, h, 0.68f},
                  kMatConcrete, {0.98f, 0.99f, 1.0f});
    }
    spawnArch("Stair Upper Landing", {6.5f, 1.28f, -17.2f}, {3.8f, 2.56f, 6.8f},
              kMatConcrete, {0.97f, 0.98f, 1.0f});

    // Elevated Skybridge & West Observation Deck (2.56m high, walkable underneath!)
    spawnArch("Elevated Skybridge Span", {-7.6f, 2.38f, -17.2f}, {6.4f, 0.36f, 3.4f}, kMatConcrete);
    spawnArch("Skybridge Steel Railing Front", {-7.6f, 3.32f, -15.55f}, {6.4f, 0.06f, 0.06f}, kMatSteel, {1.0f, 1.0f, 1.0f}, false);
    spawnArch("West Observation Deck", {-14.4f, 2.38f, -17.2f}, {7.4f, 0.36f, 7.2f}, kMatConcrete);
    spawnArch("West Deck Steel Column NW", {-17.4f, 1.10f, -20.2f}, {0.52f, 2.20f, 0.52f}, kMatSteel);
    spawnArch("West Deck Steel Column SW", {-17.4f, 1.10f, -14.2f}, {0.52f, 2.20f, 0.52f}, kMatSteel);

    // Direct 2.10m High-Climb Architectural Monolith beside West Deck
    spawnArch("High Ledge Climb Test Block (2.10m)", {-14.4f, 1.05f, -9.2f}, {4.6f, 2.10f, 3.8f},
              kMatConcrete, {0.92f, 0.95f, 0.99f});

    // 6. East Agility Slalom Columns & Wall-Brace Architectural Wall
    for (int i = 0; i < 4; ++i) {
        Entity p = CreateEntity("Agility Slalom Pillar " + std::to_string(i + 1));
        p.GetTransform().Position = {12.5f, 1.65f, 8.0f - static_cast<float>(i) * 5.2f};
        p.GetTransform().Scale = {0.88f, 3.30f, 0.88f};
        MeshComponent mc(MeshShape::Cylinder, PBRMaterialType::PillarMarble, true, 1.0f);
        mc.MaterialAssetPath = kMatConcrete;
        mc.BaseColor = {0.96f, 0.97f, 1.0f};
        p.AddMesh(mc);
        p.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
    }
    spawnArch("Wall-Brace Test Monolith", {18.5f, 1.75f, -2.0f}, {0.90f, 3.50f, 14.5f},
              kMatConcrete, {0.90f, 0.93f, 0.97f});

    // 7. Physically Balanced Skylight & Warm Bounce Accent Lights
    {
        Entity sunFill = CreateEntity("Courtyard Warm Bounce Light");
        sunFill.GetTransform().Position = {6.0f, 12.0f, 6.0f};
        sunFill.AddPointLight(PointLightComponent({1.0f, 0.96f, 0.90f}, 1.65f, 44.0f, false));
    }
    {
        Entity pavilionFill = CreateEntity("Pavilion Sky Rim Light");
        pavilionFill.GetTransform().Position = {-7.5f, 4.6f, -17.2f};
        pavilionFill.AddPointLight(PointLightComponent({0.78f, 0.90f, 1.0f}, 1.45f, 26.0f, false));
    }

    if (std::filesystem::exists("assets/scenes")) {
        SceneSerializer::Save(m_CurrentScenePath, *this);
    }

    std::cout << "[HELA TEMPLATE] Clean UE5.5 Third-Person Rooftop Motion Matching Sandbox generated!" << std::endl;
}

void Scene::CreateBlankPlaygroundTemplate() {
    Clear();
    m_CurrentScenePath = "assets/scenes/blank_playground.hela";

    if (std::filesystem::exists(m_CurrentScenePath)) {
        if (SceneSerializer::Load(m_CurrentScenePath, *this)) {
            std::cout << "[HELA TEMPLATE] Blank Playground loaded from disk!" << std::endl;
            return;
        }
    }

    // Procedural Fallback (UE5 AAA Daylight + Crisp Architectural Slate Floor)
    SetTimeOfDay(15.4f);
    SetFogDensity(0.035f);
    SetSunIntensity(1.48f);
    SetSunAzimuth(38.0f);
    {
        Entity arena = CreateEntity("Clean Slate Arena Floor");
        arena.GetTransform().Position = {0.0f, -0.49f, 0.0f};
        arena.GetTransform().Scale = {42.0f, 0.4f, 42.0f};
        MeshComponent floorMesh(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 0.45f);
        floorMesh.Roughness = 0.40f;
        floorMesh.BaseColor = {0.80f, 0.83f, 0.86f};
        arena.AddMesh(floorMesh);
        arena.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
    }
}

// =========================================================================
// Legacy Template Aliases (Map seamlessly to clean production scenes)
// =========================================================================

void Scene::CreateDefaultCourtyardScene() {
    CreateTacticalShooterSandboxScene();
}

void Scene::CreateStudioShowcaseRoomLevel() {
    CreateBlankPlaygroundTemplate();
}

void Scene::CreateArchVizShowcaseTemplate() {
    CreateBlankPlaygroundTemplate();
}

void Scene::CreateFirstPersonDungeonTemplate() {
    CreateFirstPersonStarterTemplate();
}

void Scene::CreateMonolithSanctuaryScene() {
    CreateTacticalShooterSandboxScene();
}

void Scene::CreateActionRPGTemplate() {
    CreateThirdPersonStarterTemplate();
}

void Scene::CreatePolyHavenTechDemoScene() {
    CreateTacticalShooterSandboxScene();
}

void Scene::CreateVerdantRuinsMocapScene() {
    Clear();
    m_CurrentScenePath = "assets/scenes/verdant_ruins_mocap.hela";
    SetWeaponsEnabled(true);
    SetTimeOfDay(16.5f);
    SetFogDensity(0.12f);
    SetSunIntensity(1.2f);

    // Floor
    {
        Entity floor = CreateEntity("Ruins Ground Floor");
        floor.GetTransform().Position = {0.0f, -0.2f, 0.0f};
        floor.GetTransform().Scale = {64.0f, 0.4f, 64.0f};
        floor.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 4.0f));
        floor.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, true));
    }

    // Sun light
    {
        Entity sun = CreateEntity("Sun Light");
        sun.GetTransform().Position = {10.0f, 25.0f, 10.0f};
        sun.AddPointLight(PointLightComponent({1.0f, 0.95f, 0.85f}, 3.0f, 60.0f, false));
    }

    // 1. Primary Player Mocap Actor (ThirdPersonPlayer)
    {
        Entity player = CreateEntity("ThirdPersonPlayer");
        player.GetTransform().Position = {0.0f, 0.0f, 0.0f};
        player.AddSkeletalMesh(SkeletalMeshComponent());
        if (auto* rec = FindRecord(player.GetID())) {
            rec->IsPlayer = true;
        }
    }

    // 2 & 3. Two Companion/Enemy Mocap Actors (NOT player)
    {
        Entity actor2 = CreateEntity("Mocap NPC Guardian");
        actor2.GetTransform().Position = {3.0f, 0.0f, 4.0f};
        actor2.AddSkeletalMesh(SkeletalMeshComponent());
    }
    {
        Entity actor3 = CreateEntity("Mocap NPC Sentinel");
        actor3.GetTransform().Position = {-3.0f, 0.0f, 4.0f};
        actor3.AddSkeletalMesh(SkeletalMeshComponent());
    }

    // Add environmental ruins columns / props to bring entity count >= 20
    for (int i = 0; i < 18; ++i) {
        float angle = static_cast<float>(i) * (2.0f * 3.14159265f / 18.0f);
        float radius = 12.0f;
        Entity col = CreateEntity("Ruins Pillar " + std::to_string(i + 1));
        col.GetTransform().Position = {std::cos(angle) * radius, 2.5f, std::sin(angle) * radius};
        col.GetTransform().Scale = {0.8f, 5.0f, 0.8f};
        col.AddMesh(MeshComponent(MeshShape::Cylinder, PBRMaterialType::PillarMarble, true, 1.0f));
        col.AddCollider(ColliderComponent(ColliderType::Box, {0.8f, 5.0f, 0.8f}, true));
    }

    std::cout << "[HELA TEMPLATE] Verdant Ruins Mocap Scene generated with "
              << GetEntities().size() << " entities (3 skeletal mocap characters, 1 player)!" << std::endl;
}

void Scene::CreateEmeraldFjordSanctuaryScene() {
    CreateTacticalShooterSandboxScene();
}

void Scene::CreateAlpineValleyTemplate() {
    CreateTacticalShooterSandboxScene();
}

void Scene::CreateBattleRoyaleIslandTemplate() {
    CreateTacticalShooterSandboxScene();
}

void Scene::CreateTheLastOfUsQZTemplate() {
    CreateTacticalShooterSandboxScene();
}

void Scene::CreateAetherfallCitadelScene() {
    CreateTacticalShooterSandboxScene();
}

void Scene::CreateSerendibSanctuaryScene() {
    CreateTacticalShooterSandboxScene();
}

void Scene::CreateForgottenHighlandsScene() {
    CreateTacticalShooterSandboxScene();
}

void Scene::CreateHybridPhotorealismScene() {
    Clear();
    m_CurrentScenePath = "assets/scenes/photoreal_3dgs_sanctuary.hela";
    SetWeaponsEnabled(true);
    SetTimeOfDay(16.5f);
    SetFogDensity(0.04f);
    SetSunIntensity(1.35f);

    if (std::filesystem::exists(m_CurrentScenePath)) {
        if (SceneSerializer::Load(m_CurrentScenePath, *this)) {
            std::cout << "[HELA TEMPLATE] Photoreal 3DGS Sanctuary Scene loaded from disk!" << std::endl;
            return;
        }
    }

    // High fidelity procedural fallback with 3DGS component and realityforge collision
    {
        Entity splat = CreateEntity("Photoreal 3DGS Train Yard");
        GaussianSplatComponent gs;
        gs.Enabled = true;
        gs.SplatPath = "assets/splats/photoreal_train_yard.ply";
        gs.SplatScale = 0.85f;
        gs.AlphaCutoff = 0.010f;
        gs.GenerateFloorCollider = true;
        gs.FloorHeightOffset = 0.0f;
        gs.EnableBoundingCrop = true;
        gs.CropCenter = {-1.0f, 0.85f, 0.0f};
        gs.CropHalfExtents = {9.5f, 2.65f, 9.5f};
        gs.MaxLocalSplatScale = 0.35f;
        gs.MinFloaterOpacity = 0.05f;
        splat.AddGaussianSplat(gs);
    }
    {
        Entity sun = CreateEntity("Sun Atmospheric Light");
        sun.GetTransform().Position = {15.0f, 35.0f, 15.0f};
        sun.AddPointLight(PointLightComponent({1.0f, 0.96f, 0.88f}, 3.8f, 120.0f, false));
    }
    {
        Entity player = CreateEntity("ThirdPersonPlayer");
        player.GetTransform().Position = {-4.0f, -0.2f, -3.5f};
        player.GetTransform().Rotation = {0.0f, 70.0f, 0.0f};
        player.GetTransform().Scale = {0.01f, 0.01f, 0.01f};
        SkeletalMeshComponent skel;
        skel.ModelPath = "assets/models/player/ue5_manny/Manny_Unreal_Engine_5.fbx";
        player.AddSkeletalMesh(skel);
        player.AddCollider(ColliderComponent(ColliderType::Box, {0.6f, 1.8f, 0.6f}, true));
        if (auto* rec = FindRecord(player.GetID())) rec->IsPlayer = true;
    }
    std::cout << "[HELA TEMPLATE] Photoreal 3DGS Train Yard generated with razor-sharp 3DGS!" << std::endl;
}

} // namespace Hela
