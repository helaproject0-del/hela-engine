// HELA automated tests. Usage: HelaTests <arena|entity|serializer|math>
#include "Core/MemoryArena.h"
#include "Core/Input.h"
#include "Math/HelaMath.h"
#include "Physics/PhysicsEngine.h"
#include "Scene/Scene.h"
#include "Scene/SceneSerializer.h"
#include "Scripting/ScriptEngine.h"
#include "Renderer/Camera.h"
#include "Renderer/Renderer.h"
#include "Core/Localization.h"
#include "Animation/MotionMatching.h"
#include "Scripting/VisualFlow.h"
#include "Core/UUID.h"
#include "Asset/AssetRegistry.h"
#include "Asset/MaterialAsset.h"
#include "Gameplay/CharacterProfile.h"
#include "Gameplay/GameplayManager.h"
#include "Animation/AnimationSystem.h"
#include "Audio/AudioEngine.h"
#include "Renderer/CinematicSequencer.h"
#include "Gameplay/DialogueSystem.h"
#include "Gameplay/QuestSystem.h"
#include "Asset/SketchfabBridge.h"
#include "Renderer/MeshOptimizer.h"
#include "Renderer/FSRSystem.h"
#include <imgui.h>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>

static int g_failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++g_failures; } } while (0)

static void TestArena() {
    using Hela::LinearArena;
    LinearArena a(1024);
    CHECK(a.Allocate(16, 0) == nullptr);                 // zero alignment rejected (no div-by-zero)
    CHECK(a.Allocate(16, 3) == nullptr);                 // non power-of-two rejected
    void* p = a.Allocate(100, 64);
    CHECK(p != nullptr);
    CHECK(reinterpret_cast<uintptr_t>(p) % 64 == 0);
    CHECK(a.Allocate(static_cast<size_t>(-1), 16) == nullptr);   // overflow-safe
    CHECK(a.Allocate(static_cast<size_t>(-1) - 8, 64) == nullptr);
    CHECK(a.Allocate(4096, 16) == nullptr);              // over capacity
    CHECK(a.Allocate(0, 16) == nullptr);
    a.Reset();
    CHECK(a.GetUsedMemory() == 0);
}

static void TestMath() {
    Hela::Vec3 v(3.0f, 4.0f, 0.0f);
    CHECK(std::abs(v.Length() - 5.0f) < 1e-5f);
}

static void TestEntity() {
    Hela::Scene s;
    Hela::Entity a = s.CreateEntity("A");
    Hela::Entity b = s.CreateEntity("B");
    CHECK(a.IsValid() && b.IsValid());
    CHECK(s.FindRecord(b.GetID()) != nullptr);
    s.DestroyEntity(a);
    CHECK(!a.IsValid());                                  // destroyed handle is invalid
    CHECK(b.IsValid());
    s.Clear();
    Hela::Entity c = s.CreateEntity("C");                 // reuses ID 1 after Clear()
    CHECK(c.IsValid());
    CHECK(!b.IsValid());                                  // stale handle must NOT alias the new entity
    CHECK(!a.IsValid());

    // Parent destruction unparents child while preserving child's world position
    Hela::Entity parent = s.CreateEntity("Parent");
    parent.GetTransform().Position = {10.0f, 5.0f, -2.0f};
    Hela::Entity child = s.CreateEntity("Child");
    child.GetTransform().Position = {2.0f, 1.0f, 3.0f};
    s.FindRecord(child.GetID())->ParentID = parent.GetID();
    CHECK(std::abs(s.GetWorldPosition(child.GetID()).x - 12.0f) < 1e-3f);

    // Push Undo state before destroying parent
    s.PushUndoState();
    CHECK(s.CanUndo() && !s.CanRedo());
    s.DestroyEntity(parent);

    const auto* childRec = s.FindRecord(child.GetID());
    CHECK(childRec != nullptr);
    if (childRec) {
        CHECK(childRec->ParentID == 0);
        CHECK(std::abs(childRec->Transform.Position.x - 12.0f) < 1e-3f);
        CHECK(std::abs(childRec->Transform.Position.y - 6.0f) < 1e-3f);
        CHECK(std::abs(childRec->Transform.Position.z - 1.0f) < 1e-3f);
    }

    // Undo brings back Parent and restores Child's ParentID & local offset
    CHECK(s.Undo());
    CHECK(s.CanRedo());
    CHECK(s.FindRecord(parent.GetID()) != nullptr);
    CHECK(s.FindRecord(child.GetID())->ParentID == parent.GetID());
    CHECK(std::abs(s.FindRecord(child.GetID())->Transform.Position.x - 2.0f) < 1e-3f);

    // Redo re-applies parent destruction
    CHECK(s.Redo());
    CHECK(s.FindRecord(parent.GetID()) == nullptr);
    CHECK(s.FindRecord(child.GetID())->ParentID == 0);

    // TransformComponent::SetFromMatrix preserves Position, Rotation (Euler degrees), and Scale
    Hela::TransformComponent origTf({3.5f, -2.0f, 8.25f}, {25.0f, -60.0f, 15.0f}, {1.5f, 2.0f, 0.75f});
    Hela::TransformComponent decomposedTf;
    decomposedTf.SetFromMatrix(origTf.GetTransform());
    CHECK(std::abs(decomposedTf.Position.x - origTf.Position.x) < 1e-3f);
    CHECK(std::abs(decomposedTf.Position.y - origTf.Position.y) < 1e-3f);
    CHECK(std::abs(decomposedTf.Position.z - origTf.Position.z) < 1e-3f);
    CHECK(std::abs(decomposedTf.Rotation.x - origTf.Rotation.x) < 1e-2f);
    CHECK(std::abs(decomposedTf.Rotation.y - origTf.Rotation.y) < 1e-2f);
    CHECK(std::abs(decomposedTf.Rotation.z - origTf.Rotation.z) < 1e-2f);
    CHECK(std::abs(decomposedTf.Scale.x - origTf.Scale.x) < 1e-3f);
    CHECK(std::abs(decomposedTf.Scale.y - origTf.Scale.y) < 1e-3f);
    CHECK(std::abs(decomposedTf.Scale.z - origTf.Scale.z) < 1e-3f);
}

static void TestSerializer() {
    namespace fs = std::filesystem;
    const std::string path = "hela_test_scene.hela";
    Hela::Scene s;
    Hela::Entity e = s.CreateEntity("Rock With Spaces");
    e.GetTransform().Position = {1.5f, 2.0f, -3.0f};
    Hela::MeshComponent m; m.ModelPath = "assets/my models/rock one.obj";
    e.AddMesh(m);
    e.AddRigidBody(Hela::RigidBodyComponent(true, Hela::PhysicsColliderType::Sphere, 7.5f, 0.2f));
    e.AddTriggerVolume(Hela::TriggerVolumeComponent(Hela::TriggerAction::None, {1, 2, 3}, {4, 5, 6}, false, "hello world"));
    CHECK(Hela::SceneSerializer::Save(path, s));

    Hela::Scene t;
    CHECK(Hela::SceneSerializer::Load(path, t));
    CHECK(t.GetEntities().size() == 1);
    if (t.GetEntities().size() == 1) {
        const auto& r = t.GetEntities()[0];
        CHECK(r.Tag.Tag == "Rock With Spaces");
        CHECK(r.HasMesh && r.Mesh.ModelPath == "assets/my models/rock one.obj");   // spaces preserved
        CHECK(r.HasRigidBody && std::abs(r.RigidBody.Mass - 7.5f) < 1e-3f);
        CHECK(r.HasRigidBody && r.RigidBody.Collider == Hela::PhysicsColliderType::Sphere);
        CHECK(r.HasTriggerVolume && r.TriggerVolume.EventMessage == "hello world");
        CHECK(r.HasTriggerVolume && !r.TriggerVolume.TriggerOnce);
    }

    // A malformed file must fail AND leave the existing scene untouched.
    { std::ofstream bad("hela_bad_scene.hela"); bad << "SCENE_VERSION 2\nNUM_ENTITIES 3\nENTITY_START\n  TAG X\n"; }
    Hela::Scene keep;
    keep.CreateEntity("Keep Me");
    CHECK(!Hela::SceneSerializer::Load("hela_bad_scene.hela", keep));
    CHECK(keep.GetEntities().size() == 1 && keep.GetEntities()[0].Tag.Tag == "Keep Me");
    CHECK(!Hela::SceneSerializer::Load("does_not_exist.hela", keep));
    CHECK(keep.GetEntities().size() == 1);

    std::error_code ec; fs::remove(path, ec); fs::remove("hela_bad_scene.hela", ec);
}

static void TestScripting() {
    { std::ofstream f("hela_t_move.lua");
      f << "local n = 0\nfunction OnStart(self) self:set_name(\"Started\") end\n"
           "function OnUpdate(self, dt) n = n + 1; self:translate(1, 0, 0); if n == 3 then hela.log(\"three\") end end\n"; }
    { std::ofstream f("hela_t_bad.lua"); f << "function OnUpdate(self, dt) error(\"boom\") end\n"; }
    { std::ofstream f("hela_t_syntax.lua"); f << "function OnUpdate(self, dt) this is not lua\n"; }
    { std::ofstream f("hela_t_sandbox.lua"); f << "function OnStart(self) if io == nil and os == nil and load == nil then self:set_name(\"Sandboxed\") end end\n"; }

    Hela::Scene s;
    Hela::Entity a = s.CreateEntity("A");  s.FindRecord(a.GetID())->HasScript = true; s.FindRecord(a.GetID())->Script = Hela::ScriptComponent("hela_t_move.lua");
    Hela::Entity b = s.CreateEntity("B");  s.FindRecord(b.GetID())->HasScript = true; s.FindRecord(b.GetID())->Script = Hela::ScriptComponent("hela_t_bad.lua");
    Hela::Entity c = s.CreateEntity("C");  s.FindRecord(c.GetID())->HasScript = true; s.FindRecord(c.GetID())->Script = Hela::ScriptComponent("hela_t_syntax.lua");
    Hela::Entity d = s.CreateEntity("D");  s.FindRecord(d.GetID())->HasScript = true; s.FindRecord(d.GetID())->Script = Hela::ScriptComponent("hela_t_sandbox.lua");
    Hela::Entity e = s.CreateEntity("E");  s.FindRecord(e.GetID())->HasScript = true; s.FindRecord(e.GetID())->Script = Hela::ScriptComponent("does_not_exist.lua");

    Hela::ScriptEngine eng;
    eng.SetLogCallback([](const std::string&) {});
    CHECK(eng.Start(&s) == 5);
    CHECK(eng.GetFailedCount() == 2);                       // syntax error + missing file
    CHECK(s.FindRecord(a.GetID())->Tag.Tag == "Started");   // OnStart ran
    CHECK(s.FindRecord(d.GetID())->Tag.Tag == "Sandboxed"); // io/os/load unavailable

    Hela::Camera3D cam({0.0f, 0.0f, 0.0f}, -90.0f, 0.0f);
    for (int i = 0; i < 5; ++i) eng.Update(0.016f, cam);
    CHECK(std::abs(s.FindRecord(a.GetID())->Transform.Position.x - 5.0f) < 1e-4f);   // OnUpdate ran 5x
    CHECK(eng.GetFailedCount() == 3);                       // runtime error disabled script B, others keep running
    eng.Stop();
    CHECK(!eng.IsRunning());

    // Script component survives a save/load round trip.
    CHECK(Hela::SceneSerializer::Save("hela_t_script_scene.hela", s));
    Hela::Scene t;
    CHECK(Hela::SceneSerializer::Load("hela_t_script_scene.hela", t));
    const Hela::EntityRecord* r0 = t.GetEntities().empty() ? nullptr : &t.GetEntities()[0];
    CHECK(r0 && r0->HasScript && r0->Script.Path == "hela_t_move.lua");

    // Clearing the scene underneath a running engine stops it safely.
    eng.Start(&s);
    s.Clear();
    eng.Update(0.016f, cam);
    CHECK(!eng.IsRunning());

    // Verify In-Game UI commands, Player Controller, OnInteract, OnDamage, Raycast & Weapons toggle.
    { std::ofstream f("hela_t_ui.lua");
      f << "function OnStart(self)\n"
           "  self:set_max_health(200)\n"
           "  self:set_health(200)\n"
           "  self:set_prompt(\"USE CONSOLE\")\n"
           "  self:set_texture(\"assets/textures/custom_wall.png\")\n"
           "  hela.set_weapons_enabled(false)\n"
           "  local child = hela.spawn(\"ChildOrb\", \"sphere\", 2.0, 3.0, 4.0)\n"
           "  child:set_parent(self)\n"
           "  hela.clear_save_data()\n"
           "  hela.save_data(\"highscore\", 950)\n"
           "  hela.save_data(\"rank\", \"S_PLUS\")\n"
           "end\n"
           "function OnInteract(self)\n"
           "  local loadedScore = hela.load_data(\"highscore\", 0)\n"
           "  local loadedRank = hela.load_data(\"rank\", \"NONE\")\n"
           "  self:set_prompt(loadedRank .. \"_\" .. tostring(math.floor(loadedScore)))\n"
           "  local hitEnt, hx, hy, hz, dist = hela.raycast(0, 0, 0, 0, 0, -1, 50)\n"
           "  if hitEnt then hitEnt:damage(45) end\n"
           "end\n"
           "function OnDamage(self, amt, hp)\n"
           "  self:set_name(\"HP_\" .. tostring(math.floor(hp)))\n"
           "end\n"
           "function OnUpdate(self, dt)\n"
           "  hela.ui_panel(0.1, 0.1, 0.3, 0.2, \"Status\")\n"
           "  hela.ui_bar(0.12, 0.15, 0.2, 0.03, 0.75, \"HP\")\n"
           "  hela.ui_text(0.12, 0.20, \"Score: 100\")\n"
           "  hela.ui_banner(\"VICTORY\", \"Wave Cleared\")\n"
           "  hela.set_player_position(10.0, 5.0, -4.0)\n"
           "  hela.push_player(0.0, 12.0, 0.0)\n"
           "end\n"; }
    Hela::Scene uiScene;
    Hela::Entity u = uiScene.CreateEntity("UIHost");
    u.GetTransform().Position = {0.0f, 0.0f, -10.0f};
    u.GetTransform().Scale = {2.0f, 2.0f, 2.0f};
    u.AddMesh(Hela::MeshComponent(Hela::MeshShape::Cube, Hela::PBRMaterialType::TeakWood));
    uiScene.FindRecord(u.GetID())->HasScript = true;
    uiScene.FindRecord(u.GetID())->Script = Hela::ScriptComponent("hela_t_ui.lua");
    CHECK(eng.Start(&uiScene) == 1);
    CHECK(!uiScene.AreWeaponsEnabled());
    CHECK(uiScene.FindRecord(u.GetID())->Script.HasOnInteract);
    CHECK(uiScene.FindRecord(u.GetID())->Interactive.PromptText == "USE CONSOLE");
    CHECK(uiScene.FindRecord(u.GetID())->Mesh.AlbedoTexturePath == "assets/textures/custom_wall.png");

    // Verify Parent-Child hierarchy & GetWorldPosition (parent at (0, 0, -10) scale (2, 2, 2), child local (2, 3, 4) -> world (4, 6, -2))
    CHECK(uiScene.GetEntities().size() == 2);
    const Hela::EntityRecord& childRec = uiScene.GetEntities()[1];
    CHECK(childRec.ParentID == u.GetID());
    Hela::Vec3 childWorld = uiScene.GetWorldPosition(childRec.ID);
    CHECK(std::abs(childWorld.x - 4.0f) < 1e-3f && std::abs(childWorld.y - 6.0f) < 1e-3f && std::abs(childWorld.z - (-2.0f)) < 1e-3f);

    // Verify ParentID & AlbedoTexturePath survive SceneSerializer Save/Load round-trip
    CHECK(Hela::SceneSerializer::Save("hela_t_hier.hela", uiScene));
    Hela::Scene loadedHier;
    CHECK(Hela::SceneSerializer::Load("hela_t_hier.hela", loadedHier));
    CHECK(loadedHier.GetEntities().size() == 2);
    CHECK(loadedHier.GetEntities()[0].Mesh.AlbedoTexturePath == "assets/textures/custom_wall.png");
    CHECK(loadedHier.GetEntities()[1].ParentID == loadedHier.GetEntities()[0].ID);

    // Verify dynamic surface material lookup (TeakWood at y = 1.0 top surface)
    Hela::PBRMaterialType groundMat = Hela::PBRMaterialType::FloorCobblestone;
    CHECK(uiScene.GetGroundMaterialAt(0.0f, 1.0f, -10.0f, groundMat));
    CHECK(groundMat == Hela::PBRMaterialType::TeakWood);

    // Trigger [E] interaction -> loads savegame.dat ("S_PLUS_950"), raycasts along -Z, hits UIHost at z=-10, deals 45 damage -> OnDamage sets name to HP_155
    CHECK(eng.InvokeInteract(u.GetID(), &cam));
    CHECK(uiScene.FindRecord(u.GetID())->Interactive.PromptText == "S_PLUS_950");
    CHECK(std::abs(uiScene.FindRecord(u.GetID())->Health - 155.0f) < 1e-3f);
    CHECK(uiScene.FindRecord(u.GetID())->Tag.Tag == "HP_155");

    eng.Update(0.016f, cam);
    CHECK(uiScene.GetUICommands().size() == 4);
    CHECK(cam.ConsumeTeleportPending());
    CHECK(std::abs(cam.GetPosition().x - 10.0f) < 1e-4f);
    Hela::Vec3 imp = cam.ConsumePendingImpulse();
    CHECK(std::abs(imp.y - 12.0f) < 1e-4f);
    eng.Stop();
    CHECK(uiScene.GetUICommands().empty());

    // Verify Play-In-Editor Snapshot/Restore, OnTriggerEnter/OnTriggerExit, Camera Forward, Custom Model Spawn & hela.load_scene
    {
        Hela::Scene nextLevel;
        Hela::Entity boss = nextLevel.CreateEntity("Level2Boss");
        boss.GetTransform().Position = {0.0f, 2.0f, -5.0f};
        CHECK(Hela::SceneSerializer::Save("hela_t_level2.hela", nextLevel));
    }
    { std::ofstream f("hela_t_trig.lua");
      f << "function OnStart(self)\n"
           "  self:set_collider(4.0, 4.0, 4.0, true)\n"
           "  local prop = hela.spawn(\"CustomUrn\", \"assets/models/ancient_urn.obj\", 1, 2, 3)\n"
           "  local fx, fy, fz = hela.camera_forward()\n"
           "  if math.abs(fx) + math.abs(fy) + math.abs(fz) > 0.5 then\n"
           "    self:set_prompt(\"CAM_OK\")\n"
           "  end\n"
           "end\n"
           "function OnTriggerEnter(self)\n"
           "  self:set_name(\"ENTERED_ZONE\")\n"
           "end\n"
           "function OnTriggerExit(self)\n"
           "  hela.load_scene(\"hela_t_level2.hela\")\n"
           "end\n"; }

    Hela::Scene trigScene;
    Hela::Entity zone = trigScene.CreateEntity("PortalZone");
    zone.GetTransform().Position = {0.0f, 0.0f, 0.0f};
    trigScene.FindRecord(zone.GetID())->HasScript = true;
    trigScene.FindRecord(zone.GetID())->Script = Hela::ScriptComponent("hela_t_trig.lua");

    // Save Play-In-Editor snapshot before starting Play
    trigScene.SavePlaySnapshot();
    CHECK(trigScene.HasPlaySnapshot());
    CHECK(eng.Start(&trigScene) == 1);
    CHECK(trigScene.GetEntities().size() == 2); // PortalZone + spawned CustomUrn
    CHECK(trigScene.GetEntities()[1].Mesh.Shape == Hela::MeshShape::CustomModel);
    CHECK(trigScene.GetEntities()[1].Mesh.ModelPath == "assets/models/ancient_urn.obj");
    CHECK(trigScene.FindRecord(zone.GetID())->Interactive.PromptText == "CAM_OK");

    // Move player inside trigger box at (0, 0, 0) -> triggers OnTriggerEnter
    cam.SetPlayerFeetPosition({0.0f, 0.0f, 0.0f});
    eng.Update(0.016f, cam);
    CHECK(trigScene.FindRecord(zone.GetID())->Tag.Tag == "ENTERED_ZONE");

    // Move player outside trigger box to (20, 0, 20) -> triggers OnTriggerExit -> calls hela.load_scene("hela_t_level2.hela")
    cam.SetPlayerFeetPosition({20.0f, 0.0f, 20.0f});
    eng.Update(0.016f, cam);
    CHECK(trigScene.GetEntities().size() == 1);
    CHECK(trigScene.GetEntities()[0].Tag.Tag == "Level2Boss");

    // Stopping Play & restoring Play-In-Editor snapshot brings back original PortalZone!
    eng.Stop();
    trigScene.RestorePlaySnapshot();
    CHECK(!trigScene.HasPlaySnapshot());
    CHECK(trigScene.GetEntities().size() == 1);
    CHECK(trigScene.GetEntities()[0].Tag.Tag == "PortalZone");

    // 7. Prefab cloning, runtime script attachment, UI buttons, Atmosphere/Sky serialization & AI helpers
    { std::ofstream f("hela_t_clone_child.lua"); f << "function OnStart(self) self:set_prompt('CLONE_ALIVE') end\n"; }
    { std::ofstream f("hela_t_adv.lua"); f <<
        "function OnStart(self)\n"
        "  hela.set_time_of_day(18.5)\n"
        "  hela.set_fog(0.025)\n"
        "  hela.set_sun_intensity(4.2)\n"
        "  hela.set_cursor_visible(true)\n"
        "  self:set_material('gold')\n"
        "  self:set_velocity(10.0, 0.0, 0.0)\n"
        "  self:look_at(0.0, 0.0, 10.0)\n"
        "  local tmpl = hela.find('TemplateProp')\n"
        "  local copy = hela.clone(tmpl, 5.0, 2.0, 3.0)\n"
        "  copy:set_script('hela_t_clone_child.lua')\n"
        "end\n"
        "function OnUpdate(self, dt)\n"
        "  if hela.ui_button(0.4, 0.5, 0.2, 0.08, 'Start Game') then\n"
        "    self:set_name('BTN_CLICKED')\n"
        "  end\n"
        "end\n"; }

    Hela::Scene advScene;
    auto tmplEnt = advScene.CreateEntity("TemplateProp");
    advScene.FindRecord(tmplEnt.GetID())->Mesh.MaterialType = Hela::PBRMaterialType::RelicCyberGold;
    auto spawner = advScene.CreateEntity("Spawner");
    auto* spRec = advScene.FindRecord(spawner.GetID());
    spRec->HasScript = true;
    spRec->Script.Path = "hela_t_adv.lua";
    spRec->HasRigidBody = true;
    spRec->RigidBody.IsDynamic = false;

    CHECK(eng.Start(&advScene) >= 1);

    CHECK(std::abs(advScene.GetTimeOfDay() - 18.5f) < 1e-3f);
    CHECK(std::abs(advScene.GetFogDensity() - 0.025f) < 1e-4f);
    CHECK(std::abs(advScene.GetSunIntensity() - 4.2f) < 1e-3f);
    CHECK(advScene.IsCursorVisible());
    CHECK(advScene.GetEntities().size() == 3); // TemplateProp + Spawner + cloned entity

    // Verify cloned entity ran its dynamically attached script OnStart and inherited gold material
    const Hela::EntityRecord* clonedRec = nullptr;
    for (const auto& r : advScene.GetEntities()) {
        if (r.ID != spawner.GetID() && r.ID != tmplEnt.GetID()) clonedRec = &r;
    }
    CHECK(clonedRec != nullptr);
    if (clonedRec) {
        CHECK(std::abs(clonedRec->Transform.Position.x - 5.0f) < 1e-3f);
        CHECK(clonedRec->Interactive.PromptText == "CLONE_ALIVE");
        CHECK(clonedRec->Mesh.MaterialType == Hela::PBRMaterialType::RelicCyberGold); // gold
    }

    // Verify kinematic velocity moves entity during Scene::OnUpdate
    advScene.OnUpdate(0.5f, cam);
    CHECK(std::abs(advScene.FindRecord(spawner.GetID())->Transform.Position.x - 5.0f) < 1e-2f);

    // Simulate clicking UI button 'Start Game'
    advScene.TriggerUIButtonClick("Start Game");
    eng.Update(0.016f, cam);
    CHECK(advScene.FindRecord(spawner.GetID())->Tag.Tag == "BTN_CLICKED");
    CHECK(advScene.GetUICommands().size() == 1);
    CHECK(advScene.GetUICommands()[0].Type == Hela::GameUICommandType::Button);

    // Verify Atmosphere settings round-trip through SceneSerializer
    {
        CHECK(Hela::SceneSerializer::Save("hela_t_atmo.hela", advScene));
        Hela::Scene loadedAtmo;
        CHECK(Hela::SceneSerializer::Load("hela_t_atmo.hela", loadedAtmo));
        CHECK(std::abs(loadedAtmo.GetTimeOfDay() - 18.5f) < 1e-3f);
        CHECK(std::abs(loadedAtmo.GetFogDensity() - 0.025f) < 1e-4f);
        CHECK(std::abs(loadedAtmo.GetSunIntensity() - 4.2f) < 1e-3f);
    }
    eng.Stop();

    std::error_code ec;
    for (const char* f : {"hela_t_move.lua", "hela_t_bad.lua", "hela_t_syntax.lua", "hela_t_sandbox.lua", "hela_t_script_scene.hela", "hela_t_ui.lua", "hela_t_hier.hela", "hela_t_trig.lua", "hela_t_level2.hela", "hela_t_clone_child.lua", "hela_t_adv.lua", "hela_t_atmo.hela", "savegame.dat"})
        std::filesystem::remove(f, ec);
}

static void TestPhysics() {
    Hela::PhysicsEngine phys;
    phys.Initialize();

    // Sync a static floor collider box at y in [-1.0, 0.0]
    std::vector<Hela::AABB> colliders = {
        Hela::AABB({-10.0f, -1.0f, -10.0f}, {10.0f, 0.0f, 10.0f})
    };
    phys.SyncSceneColliders(colliders);

    phys.InitCharacterVirtual({0.0f, 2.0f, 0.0f});
    CHECK(phys.HasCharacterVirtual());

    phys.SetCharacterVirtualFeetPosition({3.0f, 0.05f, -2.0f});
    Hela::Vec3 feet = phys.GetCharacterVirtualFeetPosition();
    CHECK(std::abs(feet.x - 3.0f) < 1e-2f && std::abs(feet.z - (-2.0f)) < 1e-2f);

    phys.ApplyCharacterVirtualImpulse({0.0f, 8.0f, 0.0f});
    phys.UpdateCharacterVirtual({0.0f, 0.0f, 0.0f}, false, 1.0f / 60.0f);
    Hela::Vec3 newFeet = phys.GetCharacterVirtualFeetPosition();
    CHECK(newFeet.y > 0.05f); // upward impulse moved character up

    // Verify SetPhysicsDriven prevents double velocity integration on dynamic bodies in Scene::OnUpdate
    Hela::Scene physScene;
    physScene.SetPhysicsDriven(true);
    Hela::Entity dynEnt = physScene.CreateEntity("DynamicCrate");
    dynEnt.AddRigidBody(Hela::RigidBodyComponent(true, Hela::PhysicsColliderType::Box, 5.0f, 0.2f));
    physScene.FindRecord(dynEnt.GetID())->RigidBody.LinearVelocity = {10.0f, 0.0f, 0.0f};
    Hela::Entity kinEnt = physScene.CreateEntity("KinematicPlatform");
    kinEnt.AddRigidBody(Hela::RigidBodyComponent(false, Hela::PhysicsColliderType::Box, 1.0f, 0.0f));
    physScene.FindRecord(kinEnt.GetID())->RigidBody.LinearVelocity = {10.0f, 0.0f, 0.0f};
    Hela::Camera3D dummyCam({0.0f, 0.0f, 0.0f}, -90.0f, 0.0f);
    physScene.OnUpdate(0.5f, dummyCam);
    CHECK(std::abs(physScene.FindRecord(dynEnt.GetID())->Transform.Position.x - 0.0f) < 1e-4f);
    CHECK(std::abs(physScene.FindRecord(kinEnt.GetID())->Transform.Position.x - 5.0f) < 1e-3f);

    phys.Reset();
}

static void TestSkeletalAnimation() {
    Hela::Scene scene;
    Hela::Entity hero = scene.CreateEntity("HeroActor");
    Hela::SkeletalMeshComponent skel("assets/models/player/ue4_mannequin/UE4_Mannequin.fbx");
    skel.ActiveClipIndex = 1;
    skel.PlaybackSpeed = 1.5f;
    skel.Loop = true;
    skel.IsPlaying = true;
    skel.SocketBoneName = "RightHand";
    hero.AddSkeletalMesh(skel);

    CHECK(hero.HasSkeletalMesh());
    CHECK(hero.GetSkeletalMesh().ModelPath == "assets/models/player/ue4_mannequin/UE4_Mannequin.fbx");
    CHECK(hero.GetSkeletalMesh().ActiveClipIndex == 1);
    CHECK(hero.GetSkeletalMesh().SocketBoneName == "RightHand");

    // Add child sword entity
    Hela::Entity sword = scene.CreateEntity("SwordActor");
    hero.GetSkeletalMesh().AttachedChildID = sword.GetID();
    CHECK(hero.GetSkeletalMesh().AttachedChildID == sword.GetID());

    // Test SceneSerializer Save & Load round-trip with SkeletalMeshComponent
    CHECK(Hela::SceneSerializer::Save("hela_t_skel.hela", scene));
    Hela::Scene loadedScene;
    CHECK(Hela::SceneSerializer::Load("hela_t_skel.hela", loadedScene));
    CHECK(loadedScene.GetEntities().size() == 2);
    const Hela::EntityRecord* rHero = loadedScene.FindRecord(hero.GetID());
    CHECK(rHero && rHero->HasSkeletalMesh);
    CHECK(rHero->SkeletalMesh.ModelPath == "assets/models/player/ue4_mannequin/UE4_Mannequin.fbx");
    CHECK(rHero->SkeletalMesh.ActiveClipIndex == 1);
    CHECK(rHero->SkeletalMesh.SocketBoneName == "RightHand");
    CHECK(rHero->SkeletalMesh.AttachedChildID == sword.GetID());
    std::filesystem::remove("hela_t_skel.hela");
}

static void TestMaterials() {
    Hela::Scene scene;
    Hela::Entity e = scene.CreateEntity("PbrActor");
    Hela::MeshComponent mesh(Hela::MeshShape::Cube, Hela::PBRMaterialType::PillarMarble);
    mesh.Metallic = 0.85f;
    mesh.Roughness = 0.25f;
    mesh.AO = 0.9f;
    mesh.BaseColor = {0.8f, 0.4f, 0.2f};
    mesh.UVScale = {4.0f, 4.0f};
    mesh.NormalTexturePath = "assets/textures/custom_norm.png";
    mesh.RoughnessTexturePath = "assets/textures/custom_orm.png";
    e.AddMesh(mesh);

    CHECK(e.HasMesh());
    CHECK(std::abs(e.GetMesh().Metallic - 0.85f) < 1e-4f);
    CHECK(std::abs(e.GetMesh().Roughness - 0.25f) < 1e-4f);
    CHECK(e.GetMesh().NormalTexturePath == "assets/textures/custom_norm.png");
    CHECK(e.GetMesh().RoughnessTexturePath == "assets/textures/custom_orm.png");

    CHECK(Hela::SceneSerializer::Save("hela_t_pbr.hela", scene));
    Hela::Scene loaded;
    CHECK(Hela::SceneSerializer::Load("hela_t_pbr.hela", loaded));
    CHECK(loaded.GetEntities().size() == 1);
    const auto& r = loaded.GetEntities()[0];
    CHECK(r.HasMesh);
    CHECK(std::abs(r.Mesh.Metallic - 0.85f) < 1e-4f);
    CHECK(std::abs(r.Mesh.Roughness - 0.25f) < 1e-4f);
    CHECK(std::abs(r.Mesh.UVScale.x - 4.0f) < 1e-4f);
    CHECK(r.Mesh.NormalTexturePath == "assets/textures/custom_norm.png");
    CHECK(r.Mesh.RoughnessTexturePath == "assets/textures/custom_orm.png");
    CHECK(!r.Mesh.GetEffectiveMaterialPath().empty());
    std::filesystem::remove("hela_t_pbr.hela");

    // MaterialAsset roundtrip test
    Hela::MaterialAsset customMat("NeonGlow");
    customMat.BaseColor = {0.1f, 0.9f, 0.4f};
    customMat.Metallic = 0.8f;
    customMat.Roughness = 0.15f;
    customMat.Emissive = 2.5f;
    CHECK(customMat.Save("assets/materials/test_neon.hela_mat"));

    Hela::MaterialAsset loadedMat;
    CHECK(loadedMat.Load("assets/materials/test_neon.hela_mat"));
    CHECK(loadedMat.Name == "NeonGlow");
    CHECK(std::abs(loadedMat.Emissive - 2.5f) < 1e-4f);
    CHECK(std::abs(loadedMat.Metallic - 0.8f) < 1e-4f);
    std::error_code ec;
    std::filesystem::remove("assets/materials/test_neon.hela_mat", ec);

    // CustomModel native texture preservation roundtrip test
    {
        Hela::Scene modelScene;
        auto customEntity = modelScene.CreateEntity("CustomPolyHavenEntity");
        Hela::MeshComponent mesh;
        mesh.Shape = Hela::MeshShape::CustomModel;
        mesh.ModelPath = "assets/models/polyhaven/Barrel_01/Barrel_01_1k.gltf";
        mesh.MaterialType = Hela::PBRMaterialType::PillarMarble;
        mesh.MaterialAssetPath = "";
        customEntity.AddMesh(mesh);

        CHECK(Hela::SceneSerializer::Save("hela_t_custom_model.hela", modelScene));
        Hela::Scene loadedModelScene;
        CHECK(Hela::SceneSerializer::Load("hela_t_custom_model.hela", loadedModelScene));
        CHECK(loadedModelScene.GetEntities().size() == 1);
        const auto& loadedMesh = loadedModelScene.GetEntities()[0].Mesh;
        CHECK(loadedMesh.Shape == Hela::MeshShape::CustomModel);
        CHECK(loadedMesh.ModelPath == "assets/models/polyhaven/Barrel_01/Barrel_01_1k.gltf");
        CHECK(loadedMesh.MaterialAssetPath.empty());
        std::filesystem::remove("hela_t_custom_model.hela");
    }
}

static void TestAudioAndCamera() {
    Hela::Scene scene;
    Hela::Entity e = scene.CreateEntity("MediaActor");
    Hela::AudioSourceComponent audioComp("assets/audio/ambient_wind.wav", 0.75f, true);
    audioComp.Spatial3D = true;
    audioComp.MinDistance = 2.0f;
    audioComp.MaxDistance = 50.0f;
    audioComp.Pitch = 1.2f;
    audioComp.PlayOnStart = true;
    e.AddAudioSource(audioComp);

    Hela::CameraComponent camComp;
    camComp.FOV = 75.0f;
    camComp.NearPlane = 0.05f;
    camComp.FarPlane = 1000.0f;
    camComp.IsPrimary = true;
    camComp.IsOrthographic = false;
    e.AddCamera(camComp);

    CHECK(e.HasAudioSource());
    CHECK(e.GetAudioSource().ClipPath == "assets/audio/ambient_wind.wav");
    CHECK(std::abs(e.GetAudioSource().Volume - 0.75f) < 1e-4f);
    CHECK(std::abs(e.GetAudioSource().Pitch - 1.2f) < 1e-4f);
    CHECK(e.GetAudioSource().Loop == true);
    CHECK(e.GetAudioSource().PlayOnStart == true);

    CHECK(e.HasCamera());
    CHECK(std::abs(e.GetCamera().FOV - 75.0f) < 1e-4f);
    CHECK(std::abs(e.GetCamera().NearPlane - 0.05f) < 1e-4f);
    CHECK(std::abs(e.GetCamera().FarPlane - 1000.0f) < 1e-4f);
    CHECK(e.GetCamera().IsPrimary == true);

    // Test Serialization roundtrip
    CHECK(Hela::SceneSerializer::Save("hela_t_media.hela", scene));
    Hela::Scene loaded;
    CHECK(Hela::SceneSerializer::Load("hela_t_media.hela", loaded));
    CHECK(loaded.GetEntities().size() == 1);
    const auto& r = loaded.GetEntities()[0];
    CHECK(r.HasAudioSource);
    CHECK(r.AudioSource.ClipPath == "assets/audio/ambient_wind.wav");
    CHECK(std::abs(r.AudioSource.Volume - 0.75f) < 1e-4f);
    CHECK(std::abs(r.AudioSource.Pitch - 1.2f) < 1e-4f);
    CHECK(r.AudioSource.Loop == true);
    CHECK(r.AudioSource.PlayOnStart == true);

    CHECK(r.HasCamera);
    CHECK(std::abs(r.Camera.FOV - 75.0f) < 1e-4f);
    CHECK(std::abs(r.Camera.NearPlane - 0.05f) < 1e-4f);
    CHECK(std::abs(r.Camera.FarPlane - 1000.0f) < 1e-4f);
    CHECK(r.Camera.IsPrimary == true);
    std::filesystem::remove("hela_t_media.hela");
}

static void TestSceneTemplate() {
    Hela::Scene scene;
    scene.CreateVerdantRuinsMocapScene();
    CHECK(scene.GetEntities().size() >= 20);

    int skeletal = 0;
    int players = 0;
    for (const auto& e : scene.GetEntities()) {
        if (e.HasSkeletalMesh) ++skeletal;
        if (Hela::IsPlayerEntity(e)) ++players;
    }
    CHECK(skeletal == 3);            // three mocap characters
    CHECK(players == 1);             // exactly one player actor, identified by data not by tag
    CHECK(scene.AreWeaponsEnabled());

    // Heightmap data must survive the scene file too (this is what used to be lost).
    Hela::TerrainSnapshot terrain;
    terrain.HasData = true;
    terrain.Resolution = 32;
    terrain.WorldSize = 80.0f;
    terrain.HeightScale = 12.0f;
    terrain.Heights.assign(32 * 32, 1.5f);
    terrain.Heights[0] = -0.5f;
    terrain.Heights[32 * 32 - 1] = 7.25f;
    scene.SetTerrainSnapshot(terrain);

    // The generated level must survive a save/load round trip including IS_PLAYER.
    const std::string path = "hela_t_template.hela";
    CHECK(Hela::SceneSerializer::Save(path, scene));
    Hela::Scene loaded;
    CHECK(Hela::SceneSerializer::Load(path, loaded));
    CHECK(loaded.GetEntities().size() == scene.GetEntities().size());
    int loadedPlayers = 0;
    int loadedSkeletal = 0;
    for (const auto& e : loaded.GetEntities()) {
        if (Hela::IsPlayerEntity(e)) ++loadedPlayers;
        if (e.HasSkeletalMesh) ++loadedSkeletal;
    }
    CHECK(loadedPlayers == 1);
    CHECK(loadedSkeletal == 3);

    const auto& loadedTerrain = loaded.GetTerrainSnapshot();
    CHECK(loadedTerrain.HasData);
    CHECK(loadedTerrain.Resolution == 32);
    CHECK(std::abs(loadedTerrain.WorldSize - 80.0f) < 1e-3f);
    CHECK(std::abs(loadedTerrain.HeightScale - 12.0f) < 1e-3f);
    CHECK(loadedTerrain.Heights.size() == 32u * 32u);
    CHECK(!loadedTerrain.Heights.empty() && std::abs(loadedTerrain.Heights[0] + 0.5f) < 1e-2f);
    CHECK(loadedTerrain.Heights.size() > 1 && std::abs(loadedTerrain.Heights.back() - 7.25f) < 1e-2f);
    std::filesystem::remove(path);

    // Test First Person Starter Template with Manny
    Hela::Scene fpsScene;
    fpsScene.CreateFirstPersonStarterTemplate();
    CHECK(fpsScene.GetEntities().size() >= 15);
    int fpsPlayers = 0;
    for (const auto& e : fpsScene.GetEntities()) {
        if (Hela::IsPlayerEntity(e)) ++fpsPlayers;
    }
    CHECK(fpsPlayers == 1);
    CHECK(fpsScene.AreWeaponsEnabled());
    CHECK(fpsScene.IsFirstPerson());
    const std::string fpsPath = "assets/scenes/first_person_starter.hela";
    Hela::SceneSerializer::Save(fpsPath, fpsScene);

    Hela::Scene loadedFps;
    Hela::SceneSerializer::Load(fpsPath, loadedFps);
    CHECK(loadedFps.IsFirstPerson());
}

static void TestMultiTerrain() {
    Hela::Scene scene;
    Hela::Entity mainEntity = scene.CreateEntity("Main Terrain");
    Hela::Entity farEntity = scene.CreateEntity("Far Terrain");

    auto* mainRecord = scene.FindRecord(mainEntity.GetID());
    auto* farRecord = scene.FindRecord(farEntity.GetID());
    CHECK(mainRecord != nullptr);
    CHECK(farRecord != nullptr);
    if (!mainRecord || !farRecord) return;

    mainRecord->HasTerrainComponent = true;
    mainRecord->TerrainData.Resolution = 16;
    mainRecord->TerrainData.WorldSize = 120.0f;
    mainRecord->TerrainData.HeightScale = 20.0f;
    mainRecord->TerrainData.Heights.assign(16u * 16u, 2.0f);
    mainRecord->TerrainData.Heights[0] = -1.25f;

    farRecord->HasTerrainComponent = true;
    farRecord->TerrainData.Resolution = 8;
    farRecord->TerrainData.WorldSize = 60.0f;
    farRecord->TerrainData.HeightScale = 9.5f;
    farRecord->TerrainData.Heights.assign(8u * 8u, -0.75f);
    farRecord->TerrainData.Heights[63] = 4.5f;
    farRecord->Transform.Position = {150.0f, 0.0f, -40.0f};

    CHECK(scene.HasAnyTerrain());

    const std::string path = "hela_t_multiterrain.hela";
    CHECK(Hela::SceneSerializer::Save(path, scene));
    Hela::Scene loaded;
    CHECK(Hela::SceneSerializer::Load(path, loaded));
    CHECK(loaded.HasAnyTerrain());

    const auto& records = loaded.GetEntities();
    size_t mainIndex = records.size();
    size_t farIndex = records.size();
    size_t terrainCount = 0;
    for (size_t i = 0; i < records.size(); ++i) {
        if (!records[i].HasTerrainComponent) continue;
        ++terrainCount;
        if (records[i].TerrainData.Resolution == 16) mainIndex = i;
        if (records[i].TerrainData.Resolution == 8) farIndex = i;
    }
    CHECK(terrainCount == 2);
    CHECK(mainIndex < records.size());
    CHECK(farIndex < records.size());
    if (mainIndex < records.size()) {
        const auto& rec = records[mainIndex];
        CHECK(rec.HasTerrainComponent);
        CHECK(rec.TerrainData.Resolution == 16);
        CHECK(std::abs(rec.TerrainData.WorldSize - 120.0f) < 1e-3f);
        CHECK(std::abs(rec.TerrainData.HeightScale - 20.0f) < 1e-3f);
        CHECK(rec.TerrainData.Heights.size() == 256u);
        CHECK(!rec.TerrainData.Heights.empty() && std::abs(rec.TerrainData.Heights[0] + 1.25f) < 1e-2f);
        CHECK(rec.TerrainData.PendingRestore);
    }
    if (farIndex < records.size()) {
        const auto& rec = records[farIndex];
        CHECK(rec.HasTerrainComponent);
        CHECK(rec.TerrainData.Resolution == 8);
        CHECK(rec.TerrainData.Heights.size() == 64u);
        CHECK(std::abs(rec.TerrainData.Heights[63] - 4.5f) < 1e-2f);
        CHECK(std::abs(rec.Transform.Position.x - 150.0f) < 1e-2f);
    }

    std::error_code ec;
    std::filesystem::remove(path, ec);
}

static void TestSaveData() {
    { std::ofstream f("hela_t_save.lua");
      f << "function OnStart(self)\n"
           "  hela.clear_save_data()\n"
           "  hela.save_data(\"weird\", \"a=b\\nc\\\\d\")\n"
           "  local v = hela.load_data(\"weird\")\n"
           "  hela.save_data(\"num\", 42)\n"
           "  local n = hela.load_data(\"num\", 0)\n"
           "  if v == \"a=b\\nc\\\\d\" and n == 42 then self:set_name(\"SaveRoundTripOK\")\n"
           "  else self:set_name(\"SaveRoundTripFAIL\") end\n"
           "end\n"; }

    Hela::Scene s;
    s.SetCurrentScenePath("hela_t_savetest.hela");   // deterministic save file: saves/hela_t_savetest.dat
    Hela::Entity e = s.CreateEntity("Saver");
    s.FindRecord(e.GetID())->HasScript = true;
    s.FindRecord(e.GetID())->Script = Hela::ScriptComponent("hela_t_save.lua");

    Hela::ScriptEngine eng;
    eng.SetLogCallback([](const std::string&) {});
    CHECK(eng.Start(&s) == 1);
    // '=' and newline in a value must survive the escaped save format.
    CHECK(s.FindRecord(e.GetID())->Tag.Tag == "SaveRoundTripOK");
    eng.Stop();

    std::error_code ec;
    std::filesystem::remove("hela_t_save.lua", ec);
    std::filesystem::remove("saves/hela_t_savetest.dat", ec);
    std::filesystem::remove("saves/hela_t_savetest.dat.bak", ec);
    std::filesystem::remove("saves/hela_t_savetest_slot1.dat", ec);
    std::filesystem::remove("saves/hela_t_savetest_slot1.dat.bak", ec);

    // A corrupt save file must not crash the engine and must load defaults instead.
    { std::ofstream bad("saves/hela_t_savetest.dat", std::ios::binary | std::ios::trunc);
      bad << "(*corrupt*!\n=nothing valid here\n" + std::string(4096, 'x') + "\n"; }
    { std::ofstream f("hela_t_save2.lua");
      f << "function OnStart(self)\n"
           "  local v = hela.load_data(\"weird\", \"fallback\")\n"
           "  if v == \"fallback\" then self:set_name(\"CorruptFallbackOK\")\n"
           "  else self:set_name(\"CorruptFallbackFAIL\") end\n"
           "end\n"; }
    {
        Hela::Scene s2;
        s2.SetCurrentScenePath("hela_t_savetest.hela");   // same deterministic save file
        Hela::Entity e2 = s2.CreateEntity("Saver2");
        s2.FindRecord(e2.GetID())->HasScript = true;
        s2.FindRecord(e2.GetID())->Script = Hela::ScriptComponent("hela_t_save2.lua");
        Hela::ScriptEngine eng2;
        eng2.SetLogCallback([](const std::string&) {});
        CHECK(eng2.Start(&s2) == 1);
        CHECK(s2.FindRecord(e2.GetID())->Tag.Tag == "CorruptFallbackOK");
        eng2.Stop();
    }

    // Test Multi-Slot Save System
    Hela::ScriptEngine::SetSaveSlot(2);
    CHECK(Hela::ScriptEngine::GetSaveSlot() == 2);
    { std::ofstream f3("hela_t_slot.lua");
      f3 << "function OnStart(self)\n"
            "  hela.set_save_slot(3)\n"
            "  if hela.get_save_slot() == 3 then\n"
            "    hela.save_data(\"slot_val\", \"from_slot_3\")\n"
            "    if hela.load_data(\"slot_val\") == \"from_slot_3\" then\n"
            "      self:set_name(\"SlotSaveOK\")\n"
            "    end\n"
            "  end\n"
            "end\n"; }
    {
        Hela::Scene s3;
        s3.SetCurrentScenePath("hela_t_slot.hela");
        Hela::Entity e3 = s3.CreateEntity("SlotActor");
        s3.FindRecord(e3.GetID())->HasScript = true;
        s3.FindRecord(e3.GetID())->Script = Hela::ScriptComponent("hela_t_slot.lua");
        Hela::ScriptEngine eng3;
        eng3.SetLogCallback([](const std::string&) {});
        CHECK(eng3.Start(&s3) == 1);
        CHECK(s3.FindRecord(e3.GetID())->Tag.Tag == "SlotSaveOK");
        eng3.Stop();
    }
    Hela::ScriptEngine::SetSaveSlot(1);
    CHECK(Hela::ScriptEngine::GetSaveSlot() == 1);
    std::filesystem::remove("hela_t_slot.lua", ec);
    std::filesystem::remove("saves/hela_t_slot_slot3.dat", ec);
    std::filesystem::remove("saves/hela_t_slot_slot3.dat.bak", ec);

    // Test Full Game State Persistence (Player Pos/Rot, Health, Quests, Metadata)
    {
        Hela::Scene gameScene;
        gameScene.SetCurrentScenePath("hela_t_fullgame.hela");
        Hela::Entity player = gameScene.CreateEntity("PlayerHero");
        auto* rec = gameScene.FindRecord(player.GetID());
        rec->IsPlayer = true;
        rec->Health = 75.0f;
        rec->MaxHealth = 100.0f;
        rec->Transform.Position = {12.0f, 3.5f, -44.0f};
        rec->Transform.Rotation = {0.0f, 90.0f, 0.0f};

        Hela::QuestManager qm;
        qm.LoadQuest("assets/quests/main_relic_hunt.hela_quest");
        qm.StartQuest("main_relic_hunt");
        qm.AdvanceObjective("main_relic_hunt", "talk_elder", 1);

        Hela::DialogueManager dm;
        dm.StartDialogue("assets/dialogues/elder_arjan.hela_dlg", "start");
        CHECK(dm.IsActive());

        CHECK(Hela::ScriptEngine::SaveGameState(2, &gameScene, &qm, &dm));

        std::string timeStr, details;
        CHECK(Hela::ScriptEngine::GetSlotMetadata(2, "hela_t_fullgame.hela", timeStr, details));
        CHECK(!timeStr.empty());
        CHECK(details.find("Health: 75") != std::string::npos);

        // Reset player in scene to zero, fail quest, stop dialogue and reload
        rec->Transform.Position = {0.0f, 0.0f, 0.0f};
        rec->Health = 1.0f;
        qm.FailQuest("main_relic_hunt");
        dm.StopDialogue();
        CHECK(!dm.IsActive());

        CHECK(Hela::ScriptEngine::LoadGameState(2, &gameScene, &qm, &dm));
        CHECK(rec->Transform.Position.x == 12.0f);
        CHECK(rec->Transform.Position.y == 3.5f);
        CHECK(rec->Transform.Position.z == -44.0f);
        CHECK(rec->Health == 75.0f);
        CHECK(qm.GetQuestState("main_relic_hunt") == Hela::QuestState::Active);
        CHECK(dm.IsActive());
        CHECK(dm.GetCurrentNodeId() == "start");

        // Test Inventory Save & Stale Slot Eradication
        rec->HasInventory = true;
        rec->Inventory.Slots[0].ID = "HealingPotion";
        rec->Inventory.Slots[0].Count = 3;
        rec->Inventory.Slots[1].ID = "MagicKey";
        rec->Inventory.Slots[1].Count = 1;

        CHECK(Hela::ScriptEngine::SaveGameState(2, &gameScene, &qm, &dm));

        // Consume slot 0 completely (Count = 0)
        rec->Inventory.Slots[0].Count = 0;
        rec->Inventory.Slots[0].ID = "";

        // Re-save: slot 0 MUST be cleared, not stale
        CHECK(Hela::ScriptEngine::SaveGameState(2, &gameScene, &qm, &dm));

        // Wipe local inventory memory completely
        rec->Inventory.Slots[0] = Hela::InventoryItem{};
        rec->Inventory.Slots[1] = Hela::InventoryItem{};

        // Reload: slot 0 must remain 0/empty, slot 1 must have 1 MagicKey
        CHECK(Hela::ScriptEngine::LoadGameState(2, &gameScene, &qm, &dm));
        CHECK(rec->Inventory.Slots[0].Count == 0);
        CHECK(rec->Inventory.Slots[0].ID.empty());
        CHECK(rec->Inventory.Slots[1].Count == 1);
        CHECK(rec->Inventory.Slots[1].ID == "MagicKey");

        std::filesystem::remove("saves/hela_t_fullgame_slot2.dat", ec);
        std::filesystem::remove("saves/hela_t_fullgame_slot2.dat.bak", ec);
    }

    std::filesystem::remove("hela_t_save2.lua", ec);
    std::filesystem::remove("saves/hela_t_savetest.dat", ec);
    std::filesystem::remove("saves/hela_t_savetest.dat.bak", ec);
    std::filesystem::remove("saves/third_person_starter.dat", ec);
    std::filesystem::remove("saves/third_person_starter.dat.bak", ec);
    std::filesystem::remove("saves/sandbox.dat", ec);
    std::filesystem::remove("saves/sandbox.dat.bak", ec);
}

static void TestScriptBudget() {
    { std::ofstream f("hela_t_hang.lua");
      f << "function OnUpdate(self, dt) while true do end end\n"; }

    Hela::Scene s;
    Hela::Entity e = s.CreateEntity("Hang");
    s.FindRecord(e.GetID())->HasScript = true;
    s.FindRecord(e.GetID())->Script = Hela::ScriptComponent("hela_t_hang.lua");

    Hela::ScriptEngine eng;
    eng.SetLogCallback([](const std::string&) {});
    CHECK(eng.Start(&s) == 1);

    Hela::Camera3D cam({0.0f, 0.0f, 0.0f}, -90.0f, 0.0f);
    // Must return instead of spinning forever, and disable the runaway script.
    eng.Update(0.016f, cam);
    CHECK(eng.GetFailedCount() == 1);
    eng.Stop();

    std::error_code ec;
    std::filesystem::remove("hela_t_hang.lua", ec);
}

static void TestInputManager() {
    Hela::Input::Initialize(nullptr);
    Hela::Input::BindAction("Jump", Hela::KeyCode::Space);
    Hela::Input::BindAxis("MoveForward", Hela::KeyCode::W, Hela::KeyCode::S);
    CHECK(!Hela::Input::IsActionPressed("Jump"));
    CHECK(std::abs(Hela::Input::GetAxis("MoveForward")) < 1e-4f);
}

static void TestThirdPersonStarterScene() {
    // The bundled Third Person Starter template must load cleanly and initialize its player & entities.
    Hela::Scene s;
    const char* path = "assets/scenes/third_person_starter.hela";
    if (!std::filesystem::exists(path)) path = "../assets/scenes/third_person_starter.hela";
    CHECK(Hela::SceneSerializer::Load(path, s));
    CHECK(!s.GetEntities().empty());
    bool hasPlayer = false;
    int scripted = 0;
    for (const auto& r : s.GetEntities()) {
        if (r.IsPlayer) hasPlayer = true;
        if (r.HasScript) ++scripted;
    }
    CHECK(hasPlayer);

    Hela::ScriptEngine eng;
    eng.SetLogCallback([](const std::string&) {});
    const int started = eng.Start(&s);
    CHECK(started == scripted);
    Hela::Camera3D cam({0.0f, 1.7f, 8.0f}, -90.0f, 0.0f);
    for (int i = 0; i < 15; ++i) eng.Update(0.016f, cam);
    CHECK(eng.GetFailedCount() == 0);
    eng.Stop();
}

static void TestVisualFlow() {
    using namespace Hela;
    Scene s;
    Entity coin = s.CreateEntity("GoldCoin");
    coin.GetTransform().Position = {0.0f, 1.0f, 5.0f};

    VisualFlowComponent vf;
    vf.SetupCoinPickup(15, "assets/audio/coin.wav");
    CHECK(vf.Rules.size() == 2);
    CHECK(vf.Rules[0].EventType == FlowEventType::OnPlayerProximityEnter);
    CHECK(vf.Rules[0].TriggerDistance > 1.0f);
    CHECK(vf.Rules[0].Actions.size() >= 4);
    CHECK(vf.Rules[1].EventType == FlowEventType::OnUpdate);

    coin.AddVisualFlow(vf);
    CHECK(coin.HasVisualFlow());

    // Test Lua code generation
    std::string luaCode = vf.GenerateLuaScript();
    CHECK(!luaCode.empty());
    CHECK(luaCode.find("hela.play_sound") != std::string::npos);
    CHECK(luaCode.find("OnStart") != std::string::npos);
    CHECK(luaCode.find("OnUpdate") != std::string::npos);

    // Test Serialization
    const std::string testFile = "hela_t_visualflow.hela";
    CHECK(SceneSerializer::Save(testFile, s));

    Scene loaded;
    CHECK(SceneSerializer::Load(testFile, loaded));
    auto findCoin = [](Scene& sc) -> Entity {
        for (const auto& e : sc.GetEntities()) {
            if (e.Tag.Tag == "GoldCoin") return Entity(e.ID, &sc);
        }
        return Entity();
    };
    Entity loadedCoin = findCoin(loaded);
    CHECK(loadedCoin.IsValid());
    CHECK(loadedCoin.HasVisualFlow());
    CHECK(loadedCoin.GetVisualFlow().Rules.size() == 2);
    CHECK(loadedCoin.GetVisualFlow().Rules[0].EventType == FlowEventType::OnPlayerProximityEnter);
    std::filesystem::remove(testFile);

    // Test Runtime Execution
    loaded.SetState(SceneState::Play);
    VisualFlowSystem::OnStart(loaded);

    Camera3D cam({0.0f, 1.0f, 10.0f}, 0.0f, 0.0f); // 5m away
    VisualFlowSystem::OnUpdate(loaded, 0.016f, cam, nullptr, nullptr);
    CHECK(findCoin(loaded).IsValid());

    // Move camera directly to coin position {0.0f, 1.0f, 5.0f}
    cam.SetPlayerFeetPosition({0.0f, 1.0f, 5.0f});
    VisualFlowSystem::OnUpdate(loaded, 0.016f, cam, nullptr, nullptr);
    // DestroyActor executed in proximity, entity deleted
    CHECK(!findCoin(loaded).IsValid());
}

static void TestEmptySandboxScene() {
    // The bundled Empty Sandbox template must load cleanly for fast prototyping.
    Hela::Scene s;
    const char* path = "assets/scenes/empty_sandbox.hela";
    if (!std::filesystem::exists(path)) path = "../assets/scenes/empty_sandbox.hela";
    CHECK(Hela::SceneSerializer::Load(path, s));
    CHECK(!s.GetEntities().empty());
}

static void TestAssetRegistry() {
    using namespace Hela;
    UUID id1;
    UUID id2;
    CHECK(id1.IsValid());
    CHECK(id2.IsValid());
    CHECK(id1 != id2);

    std::string str1 = id1.ToString();
    UUID parsed1 = UUID::FromString(str1);
    CHECK(parsed1 == id1);

    auto& reg = AssetRegistry::Get();
    UUID texUUID = reg.RegisterAsset("assets/textures/test_albedo.png", AssetType::Texture);
    CHECK(texUUID.IsValid());
    CHECK(reg.HasAsset(texUUID));
    CHECK(reg.HasAsset("assets/textures/test_albedo.png"));
    CHECK(reg.GetPath(texUUID) == "assets/textures/test_albedo.png");
    CHECK(reg.GetUUID("assets/textures/test_albedo.png") == texUUID);
    const auto* meta = reg.GetMetadata(texUUID);
    CHECK(meta != nullptr);
    if (meta) {
        CHECK(meta->Type == AssetType::Texture);
    }
    std::error_code ec;
    std::filesystem::remove("assets/textures/test_albedo.png.meta", ec);
}

static void TestCharacterProfile() {
    using namespace Hela;
    auto def = CharacterProfile::CreateDefaultMannequin();
    CHECK(def.Name == "Default Mannequin");
    CHECK(def.WeaponsEnabled == true);
    CHECK(def.Weapons.size() == 4);
    CHECK(def.Weapons[0].Name == "AR-7 Vanguard");
    CHECK(def.WalkSpeed > 3.0f);

    auto unarm = CharacterProfile::CreateUnarmedExplorer();
    CHECK(unarm.Name == "Unarmed Explorer");
    CHECK(unarm.WeaponsEnabled == false);
    CHECK(unarm.Weapons.empty());

    const std::string tmpCharFile = "assets/characters/test_roundtrip.hela_char";
    CHECK(def.SaveToFile(tmpCharFile));

    CharacterProfile loaded;
    CHECK(loaded.LoadFromFile(tmpCharFile));
    CHECK(loaded.Name == def.Name);
    CHECK(loaded.WeaponsEnabled == true);
    CHECK(loaded.Weapons.size() == 4);
    CHECK(loaded.Weapons[0].Name == def.Weapons[0].Name);
    CHECK(loaded.WalkSpeed == def.WalkSpeed);

    std::error_code ec;
    std::filesystem::remove(tmpCharFile, ec);

    // Scene roundtrip with CharacterProfile
    Scene scene;
    scene.GetSettings().Title = "Custom Adventure Level";
    scene.GetSettings().CharacterProfilePath = "assets/characters/yaksha_ranger.hela_char";
    const std::string tmpSceneFile = "assets/scenes/test_profile_roundtrip.hela";
    CHECK(SceneSerializer::Save(tmpSceneFile, scene));

    Scene loadedScene;
    CHECK(SceneSerializer::Load(tmpSceneFile, loadedScene));
    CHECK(loadedScene.GetSettings().Title == "Custom Adventure Level");
    CHECK(loadedScene.GetSettings().CharacterProfilePath == "assets/characters/yaksha_ranger.hela_char");
    std::filesystem::remove(tmpSceneFile, ec);

    // Universal Animation Library [Standard] integration & Manny retargeting check
    CHECK(std::filesystem::exists("assets/animations/quaternius/UAL1_Standard.fbx"));
    CHECK(std::filesystem::exists("assets/animations/quaternius/UAL1_Standard_RM.fbx"));
    CHECK(std::filesystem::exists("assets/animations/quaternius/UAL1_Standard.glb"));
    CHECK(std::filesystem::exists("assets/animations/quaternius/UAL1_Standard_RM.glb"));
    CHECK(std::filesystem::exists("assets/animations/quaternius/UAL2_Standard.fbx"));

    auto ual1Stacks = Motorica::MannyActionAnimation::listAnimationStacks("assets/animations/quaternius/UAL1_Standard.fbx");
    auto ual2Stacks = Motorica::MannyActionAnimation::listAnimationStacks("assets/animations/quaternius/UAL2_Standard.fbx");
    CHECK(ual1Stacks.size() == 43);
    CHECK(ual2Stacks.size() == 43);

    Motorica::SkinnedModel manny;
    if (manny.load("assets/models/player/ue5_manny/manny.emm")) {
        Motorica::MannyActionAnimation swordAnim;
        CHECK(swordAnim.load("assets/animations/quaternius/UAL2_Standard.fbx|Sword_Regular_A", manny));
        CHECK(!swordAnim.frames.empty());
        std::vector<Motorica::Vec3> sPos;
        std::vector<Motorica::Quat> sRot;
        swordAnim.sample(0.2f, manny, sPos, sRot);
        int pelvisIdx = manny.bone("pelvis");
        int headIdx = manny.bone("head");
        CHECK(pelvisIdx >= 0 && headIdx >= 0);
        if (pelvisIdx >= 0 && headIdx >= 0) {
            CHECK(sPos[pelvisIdx].y > 0.4f);
            CHECK(sPos[headIdx].y > sPos[pelvisIdx].y);
        }
    }

    // Verify Mixamo character.fbx world-space bind-delta retargeting from UAL1_Standard.fbx
    if (std::filesystem::exists("assets/models/player/character/character.fbx")) {
        Model charModel;
        CHECK(charModel.LoadFromFBX("assets/models/player/character/character.fbx"));
        CHECK(charModel.FacesPositiveZ());
        CHECK(charModel.AddFBXAnimationSource("assets/animations/quaternius/UAL1_Standard.fbx"));
        const size_t animCountAfterFirst = charModel.GetAnimationCount();
        CHECK(animCountAfterFirst >= 43);
        // Duplicate add should be a no-op
        CHECK(charModel.AddFBXAnimationSource("assets/animations/quaternius/UAL1_Standard.fbx"));
        CHECK(charModel.GetAnimationCount() == animCountAfterFirst);

        size_t idleIdx = std::numeric_limits<size_t>::max();
        size_t walkIdx = std::numeric_limits<size_t>::max();
        for (size_t i = 0; i < animCountAfterFirst; ++i) {
            std::string nm = charModel.GetAnimationName(i);
            if (idleIdx == std::numeric_limits<size_t>::max() && nm.find("Idle_Loop") != std::string::npos && nm.find("Crouch") == std::string::npos && nm.find("Talking") == std::string::npos) idleIdx = i;
            if (walkIdx == std::numeric_limits<size_t>::max() && nm.find("Walk_Loop") != std::string::npos && nm.find("Formal") == std::string::npos) walkIdx = i;
        }
        CHECK(idleIdx < animCountAfterFirst);
        CHECK(walkIdx < animCountAfterFirst);

        const int hipsIdx = charModel.FindNodeIndex("mixamorig:Hips");
        const int headIdx = charModel.FindNodeIndex("mixamorig:Head");
        const int lHandIdx = charModel.FindNodeIndex("mixamorig:LeftHand");
        const int lFootIdx = charModel.FindNodeIndex("mixamorig:LeftFoot");
        CHECK(hipsIdx >= 0 && headIdx >= 0 && lHandIdx >= 0 && lFootIdx >= 0);

        AnimPose idlePose;
        CHECK(charModel.SampleAnimationPose(idleIdx, 0.2, true, idlePose));
        std::vector<Mat4> globals;
        CHECK(charModel.ComputeGlobalNodeTransforms(idlePose, globals));
        if (hipsIdx >= 0 && headIdx >= 0 && lHandIdx >= 0) {
            const float hipsY = globals[hipsIdx].m[13];
            const float headY = globals[headIdx].m[13];
            const float lHandX = std::abs(globals[lHandIdx].m[12]);
            const float lHandY = globals[lHandIdx].m[13];
            std::printf("[char-test] clip='%s' hipsIdx=%d headIdx=%d lHandIdx=%d hipsY=%.3f headY=%.3f lHandX=%.3f lHandY=%.3f\n",
                        charModel.GetAnimationName(idleIdx).c_str(), hipsIdx, headIdx, lHandIdx, hipsY, headY, lHandX, lHandY);
            CHECK(hipsY > 0.80f && hipsY < 1.15f);
            CHECK(headY > 1.45f && headY < 1.75f);
            // In Idle_Loop, arms drop down from T-pose (x=0.713m, y=1.438m) to natural side stance (x<0.45m, y<1.05m)
            CHECK(lHandX < 0.45f);
            CHECK(lHandY > 0.70f && lHandY < 1.05f);
        }

        AnimPose walkPose0, walkPose1;
        CHECK(charModel.SampleAnimationPose(walkIdx, 0.0, true, walkPose0));
        CHECK(charModel.SampleAnimationPose(walkIdx, 0.5, true, walkPose1));
        std::vector<Mat4> walkG0, walkG1;
        CHECK(charModel.ComputeGlobalNodeTransforms(walkPose0, walkG0));
        CHECK(charModel.ComputeGlobalNodeTransforms(walkPose1, walkG1));
        if (lFootIdx >= 0) {
            const float footZ0 = walkG0[lFootIdx].m[14];
            const float footZ1 = walkG1[lFootIdx].m[14];
            CHECK(std::abs(footZ1 - footZ0) > 0.20f);
        }
    }

    // Verify Sci-Fi Soldier Player Character FBX model
    struct NewCharDef {
        const char* Path;
        const char* ProfilePath;
        const char* HipsName;
        const char* HeadName;
        const char* HandName;
    };
    const NewCharDef newChars[] = {
        { "assets/models/player/scifi_soldier/sci-fi-soldier-rigged.fbx", "assets/characters/scifi_soldier.hela_char", "Hips", "Head", "LeftHand" }
    };

    for (const auto& ch : newChars) {
        if (!std::filesystem::exists(ch.Path)) continue;

        // Profile loading test
        CharacterProfile prof;
        CHECK(prof.LoadFromFile(ch.ProfilePath));
        CHECK(!prof.Name.empty());
        CHECK(prof.ModelPath == ch.Path);

        // Model loading & auto-rigging / PBR texture verification
        Model model;
        CHECK(model.LoadFromFBX(ch.Path));
        CHECK(model.HasCustomTextures());
        CHECK(model.GetAlbedoMap() != nullptr);
        CHECK(model.GetNormalMap() != nullptr);
        CHECK(model.GetRoughnessMap() != nullptr);
        CHECK(model.GetSubmeshes().size() > 0);
        CHECK(model.GetSubmeshes()[0].SkinClusterCount > 0);

        // Retargeting verification with Universal Animation Library
        CHECK(model.AddFBXAnimationSource("assets/animations/quaternius/UAL1_Standard.fbx"));
        const size_t animCount = model.GetAnimationCount();
        CHECK(animCount >= 43);

        size_t idleIdx = std::numeric_limits<size_t>::max();
        for (size_t i = 0; i < animCount; ++i) {
            std::string nm = model.GetAnimationName(i);
            if (nm.find("Idle_Loop") != std::string::npos && nm.find("Crouch") == std::string::npos && nm.find("Talking") == std::string::npos) {
                idleIdx = i;
                break;
            }
        }
        CHECK(idleIdx < animCount);

        const int hipsIdx = model.FindNodeIndex(ch.HipsName);
        const int headIdx = model.FindNodeIndex(ch.HeadName);
        const int handIdx = model.FindNodeIndex(ch.HandName);
        CHECK(hipsIdx >= 0 && headIdx >= 0 && handIdx >= 0);

        AnimPose pose;
        CHECK(model.SampleAnimationPose(idleIdx, 0.2, true, pose));
        std::vector<Mat4> globals;
        CHECK(model.ComputeGlobalNodeTransforms(pose, globals));
        if (hipsIdx >= 0 && headIdx >= 0 && handIdx >= 0) {
            const float hipsY = globals[hipsIdx].m[13];
            const float headY = globals[headIdx].m[13];
            const float handX = std::abs(globals[handIdx].m[12]);
            const float handY = globals[handIdx].m[13];
            std::printf("[new-char-test] model='%s' hipsY=%.3f headY=%.3f handX=%.3f handY=%.3f\n",
                        ch.Path, hipsY, headY, handX, handY);
            CHECK(hipsY > 0.70f && hipsY < 1.30f);
            CHECK(headY > 1.20f && headY < 1.95f);
            CHECK(handX < 0.60f);
            CHECK(handY > 0.60f && handY < 1.30f);
        }
    }
}

static void TestPrefabSystem() {
    using namespace Hela;
    Scene scene;
    Entity ent = scene.CreateEntity("Ancient Beacon");
    ent.GetTransform().Position = {1.0f, 2.0f, 3.0f};
    ent.GetTransform().Scale = {2.0f, 2.0f, 2.0f};
    
    ent.AddMesh(MeshComponent());
    ent.GetMesh().Shape = MeshShape::Cube;
    ent.GetMesh().MaterialType = PBRMaterialType::RelicCyberGold;
    ent.GetMesh().Emissive = 0.8f;

    ent.AddPointLight(PointLightComponent());
    ent.GetPointLight().Color = {0.2f, 0.9f, 1.0f};
    ent.GetPointLight().Intensity = 3.5f;

    const std::string tmpPrefab = "assets/prefabs/test_beacon.hela_prefab";
    CHECK(SceneSerializer::SavePrefab(tmpPrefab, ent, scene));
    CHECK(std::filesystem::exists(tmpPrefab));

    // Instantiate prefab at a new position
    Entity spawned = SceneSerializer::InstantiatePrefab(tmpPrefab, scene, {15.0f, 0.0f, -8.0f}, {0.0f, 90.0f, 0.0f});
    CHECK(spawned.IsValid());
    CHECK(spawned.GetID() != ent.GetID());
    CHECK(spawned.GetTag().Tag == "Ancient Beacon");
    CHECK(spawned.GetTransform().Position.x == 15.0f);
    CHECK(spawned.GetTransform().Position.y == 0.0f);
    CHECK(spawned.GetTransform().Position.z == -8.0f);
    CHECK(spawned.GetTransform().Rotation.y == 90.0f);
    CHECK(spawned.HasMesh());
    CHECK(spawned.GetMesh().Shape == MeshShape::Cube);
    CHECK(spawned.GetMesh().Emissive == 0.8f);
    CHECK(spawned.HasPointLight());
    CHECK(spawned.GetPointLight().Intensity == 3.5f);

    std::error_code ec;
    std::filesystem::remove(tmpPrefab, ec);
    std::filesystem::remove(tmpPrefab + ".meta", ec);
}

static void TestAnimationMontageAndNotifies() {
    using namespace Hela;
    AnimationController controller;
    controller.InitializeDefaultHumanoidRig();

    auto testClip = std::make_shared<AnimationClip>("AttackMontage", 1.0f, 30.0f);
    testClip->AddNotify("HitFrame", 0.5f);
    CHECK(testClip->Notifies.size() == 1);
    CHECK(testClip->Notifies[0].Name == "HitFrame");

    controller.AddClip(testClip);

    bool notifyTriggered = false;
    controller.SetNotifyCallback([&](const std::string& clip, const std::string& notify) {
        if (clip == "AttackMontage" && notify == "HitFrame") {
            notifyTriggered = true;
        }
    });

    bool montageCompleted = false;
    controller.SetMontageCompleteCallback([&](const std::string& name) {
        if (name == "AttackMontage") {
            montageCompleted = true;
        }
    });

    controller.PlayMontage("AttackMontage", 0.05f, 0.05f, 1.0f);
    CHECK(controller.IsPlayingMontage());
    CHECK(controller.GetActiveMontageName() == "AttackMontage");

    // Advance controller past notify (0.5s)
    controller.Update(0.6f);
    CHECK(notifyTriggered);

    // Advance controller past duration (1.0s)
    controller.Update(0.5f);
    CHECK(montageCompleted);
    CHECK(!controller.IsPlayingMontage());
}

static void TestAudioBusesAndDucking() {
    using namespace Hela;
    AudioEngine audio;
    audio.SetBusVolume(AudioBus::SFX, 0.80f);
    audio.SetBusVolume(AudioBus::Music, 0.65f);
    audio.SetBusVolume(AudioBus::Dialogue, 0.90f);
    audio.SetBusVolume(AudioBus::Master, 0.95f);

    CHECK(audio.GetBusVolume(AudioBus::SFX) == 0.80f);
    CHECK(audio.GetBusVolume(AudioBus::Music) == 0.65f);
    CHECK(audio.GetBusVolume(AudioBus::Dialogue) == 0.90f);
    CHECK(audio.GetBusVolume(AudioBus::Master) == 0.95f);

    // Test ducking trigger
    CHECK(!audio.IsDucking());
    audio.TriggerDucking(0.30f, 1.5f);
    CHECK(audio.IsDucking());
}

static void TestGameplayManagerDecoupling() {
    using namespace Hela;
    GameplayManager manager;
    CHECK(manager.Initialize());

    CHECK(manager.GetCombatSystem() != nullptr);
    CHECK(manager.GetRogueGuardian() != nullptr);
    CHECK(manager.GetBattleRoyale() != nullptr);
    CHECK(manager.GetSurvivalSystem() != nullptr);
    CHECK(manager.GetDialogueManager() != nullptr);
    CHECK(manager.GetQuestManager() != nullptr);
}

static void TestDialogueSystem() {
    using namespace Hela;
    DialogueAsset asset;
    CHECK(asset.Load("assets/dialogues/elder_arjan.hela_dlg"));
    CHECK(asset.Name == "ElderArjan");
    CHECK(asset.StartNodeId == "start");
    CHECK(asset.Nodes.size() >= 4);

    const auto* startNode = asset.GetNode("start");
    CHECK(startNode != nullptr);
    CHECK(startNode->Speaker == "Elder Arjan");
    CHECK(startNode->Choices.size() >= 3);

    // Test roundtrip save & load
    const std::string tmpDlg = "assets/dialogues/test_roundtrip.hela_dlg";
    CHECK(asset.Save(tmpDlg));
    DialogueAsset loaded;
    CHECK(loaded.Load(tmpDlg));
    CHECK(loaded.Nodes.size() == asset.Nodes.size());
    std::error_code ec;
    std::filesystem::remove(tmpDlg, ec);

    // Test DialogueManager
    DialogueManager mgr;
    QuestManager qmgr;
    CHECK(mgr.StartDialogue(asset, "start"));
    CHECK(mgr.IsActive());
    CHECK(mgr.GetCurrentSpeaker() == "Elder Arjan");
    CHECK(mgr.GetCurrentNodeId() == "start");

    // Check available choices when quest is NotStarted (state 0)
    auto choices = mgr.GetAvailableChoices(&qmgr);
    CHECK(choices.size() >= 2);

    // Select choice: "ask_sanctuary" (Choice 0)
    CHECK(mgr.SelectChoice(0, &qmgr));
    CHECK(mgr.GetCurrentNodeId() == "ask_sanctuary");

    // Advance back to start
    CHECK(mgr.Advance(&qmgr));
    CHECK(mgr.GetCurrentNodeId() == "start");

    // Select exit
    CHECK(mgr.SelectChoice(choices.size() - 1, &qmgr));
    CHECK(mgr.GetCurrentNodeId() == "exit");
    CHECK(mgr.Advance(&qmgr));
    CHECK(!mgr.IsActive()); // Dialogue finished
}

static void TestQuestSystem() {
    using namespace Hela;
    QuestManager qmgr;
    CHECK(qmgr.LoadQuest("assets/quests/main_relic_hunt.hela_quest"));

    const auto* q = qmgr.GetQuest("main_relic_hunt");
    CHECK(q != nullptr);
    CHECK(q->Title == "The Lost Cyber Relic");
    CHECK(q->Objectives.size() == 3);
    CHECK(qmgr.GetQuestState("main_relic_hunt") == QuestState::NotStarted);

    // Start quest
    CHECK(qmgr.StartQuest("main_relic_hunt"));
    CHECK(qmgr.IsQuestActive("main_relic_hunt"));
    CHECK(qmgr.GetActiveQuests().size() == 1);

    // Advance objectives
    CHECK(qmgr.AdvanceObjective("main_relic_hunt", "talk_elder", 1));
    CHECK(q->GetObjective("talk_elder")->IsCompleted);
    CHECK(!q->AreAllObjectivesComplete());

    CHECK(qmgr.AdvanceObjective("main_relic_hunt", "find_ruins", 1));
    CHECK(q->GetObjective("find_ruins")->IsCompleted);

    // Defeating guardian should complete the quest
    CHECK(qmgr.AdvanceObjective("main_relic_hunt", "defeat_guardian", 1));
    CHECK(qmgr.IsQuestCompleted("main_relic_hunt"));
    CHECK(q->State == QuestState::Completed);

    // Test roundtrip save & load
    const std::string tmpQuest = "assets/quests/test_roundtrip.hela_quest";
    CHECK(qmgr.SaveQuest(tmpQuest, "main_relic_hunt"));
    QuestManager qmgr2;
    CHECK(qmgr2.LoadQuest(tmpQuest));
    CHECK(qmgr2.GetQuest("main_relic_hunt") != nullptr);
    std::error_code ec;
    std::filesystem::remove(tmpQuest, ec);
}

static void TestCutsceneTimelineEnhancements() {
    using namespace Hela;
    CinematicSequencer seq;
    CHECK(seq.LoadSequence("assets/sequences/aetherfall_citadel.hela_seq"));
    CHECK(!seq.GetShots().empty());

    size_t initialCount = seq.GetShots().size();
    CinematicShot newShot;
    newShot.Title = "Test Bridge Shot";
    newShot.Duration = 5.0f;
    newShot.StartPos = {10.0f, 5.0f, 10.0f};
    newShot.EndPos = {20.0f, 5.0f, 20.0f};
    seq.AddShot(newShot);
    CHECK(seq.GetShots().size() == initialCount + 1);

    // Test MoveShot
    seq.MoveShot(initialCount, 0);
    CHECK(seq.GetShots()[0].Title == "Test Bridge Shot");

    // Test RemoveShot
    seq.RemoveShot(0);
    CHECK(seq.GetShots().size() == initialCount);

    // Test Time Scrubbing
    Camera3D cam({0.0f, 0.0f, 0.0f}, -90.0f, 0.0f);
    Renderer3D ren;
    Scene scene;
    seq.SetSequenceTime(3.5f, cam, ren, scene);
    CHECK(seq.GetSequenceTime() == 3.5f);
}

static void TestLocalization() {
    using namespace Hela;
    auto& loc = Localization::Get();
    loc.Clear();
    loc.ScanLocales("assets/locales");

    auto langs = loc.GetAvailableLanguages();
    CHECK(!langs.empty());

    loc.SetLanguage("en_US");
    CHECK(loc.GetLanguage() == "en_US");
    CHECK(loc.Translate("MENU_NEW_GAME") == "New Game");
    CHECK(loc.Translate("MENU_CONTINUE") == "Continue");
    CHECK(loc.Translate("NON_EXISTENT_KEY", "Fallback") == "Fallback");

    loc.SetLanguage("si_LK");
    CHECK(loc.GetLanguage() == "si_LK");
    CHECK(loc.Translate("MENU_NEW_GAME") == "නව ක්‍රීඩාව");
    CHECK(loc.Translate("QUEST_OBJECTIVE_COMPLETED") == "ඉලක්කය සම්පූර්ණයි!");

    // Custom runtime file load
    const std::string customPath = "assets/locales/test_custom.hela_lang";
    {
        std::ofstream out(customPath);
        out << "HELA_LANG 1.0\nLANG es_ES\nNAME Spanish\nTEST_KEY = Hola Mundo\n";
    }
    CHECK(loc.LoadLanguageFile("es_ES", customPath));
    loc.SetLanguage("es_ES");
    CHECK(loc.Translate("TEST_KEY") == "Hola Mundo");
    std::error_code ec;
    std::filesystem::remove(customPath, ec);
}

static void TestShaderPipeline() {
    // Check that disk shaders exist and are readable
    CHECK(std::filesystem::exists("assets/shaders/pbr_vertex.glsl"));
    CHECK(std::filesystem::exists("assets/shaders/pbr_fragment.glsl"));
    CHECK(std::filesystem::file_size("assets/shaders/pbr_vertex.glsl") > 100);
    CHECK(std::filesystem::file_size("assets/shaders/pbr_fragment.glsl") > 1000);

    // Renderer3D without active GL context handles reload gracefully
    Hela::Renderer3D ren;
    bool reloaded = ren.ReloadShaders();
    (void)reloaded;
}

static void TestSinhalaFontAtlas() {
    ImFontAtlas atlas;
    static const ImWchar sinhala_ranges[] = {
        0x0D80, 0x0DFF,
        0x200C, 0x200D,
        0x25CC, 0x25CC,
        0
    };
    ImFontConfig cfg;
    const char* path = "assets/fonts/NotoSansSinhala-Regular.ttf";
    if (!std::filesystem::exists(path)) path = "C:\\Windows\\Fonts\\Nirmala.ttc";
    if (std::filesystem::exists(path)) {
        ImFont* font = atlas.AddFontFromFileTTF(path, 16.0f, &cfg, sinhala_ranges);
        CHECK(font != nullptr);
        unsigned char* pixels = nullptr;
        int w = 0, h = 0;
        atlas.GetTexDataAsRGBA32(&pixels, &w, &h);
        CHECK(pixels != nullptr);
        CHECK(w > 0 && h > 0);
        const ImFontGlyph* glyph = font->FindGlyph(0x0DB1); // 'න' (Sinhala Na)
        CHECK(glyph != nullptr);
    }
    CHECK(std::filesystem::exists("assets/fonts/OFL.txt"));
}

static void TestSketchfabBridge() {
    Hela::SketchfabBridge bridge;
    bridge.Initialize();

    // 1. Verify curated catalog size and categories
    const auto& catalog = bridge.GetCatalog();
    CHECK(catalog.size() >= 25);

    bool hasCharacter = false;
    bool hasWeapon = false;
    bool hasMonster = false;
    bool hasVehicle = false;
    bool hasSciFi = false;

    for (const auto& m : catalog) {
        CHECK(!m.UID.empty());
        CHECK(!m.Name.empty());
        CHECK(!m.Author.empty());
        CHECK(m.FaceCount > 0);
        if (m.Category == Hela::SketchfabCategory::Characters) hasCharacter = true;
        if (m.Category == Hela::SketchfabCategory::Weapons) hasWeapon = true;
        if (m.Category == Hela::SketchfabCategory::Monsters) hasMonster = true;
        if (m.Category == Hela::SketchfabCategory::Vehicles) hasVehicle = true;
        if (m.Category == Hela::SketchfabCategory::SciFi) hasSciFi = true;
    }

    CHECK(hasCharacter);
    CHECK(hasWeapon);
    CHECK(hasMonster);
    CHECK(hasVehicle);
    CHECK(hasSciFi);

    // 2. Test search filter
    char* filter = bridge.GetSearchFilter();
    strcpy_s(filter, 64, "Knight");
    CHECK(std::string(bridge.GetSearchFilter()) == "Knight");

    // 3. Test token management
    CHECK(!bridge.HasApiToken());
    bridge.SetApiToken("sk_test_token_hela_engine_cc");
    CHECK(bridge.HasApiToken());
    CHECK(bridge.GetApiToken() == "sk_test_token_hela_engine_cc");

    // 4. Test scene instantiation
    Hela::Scene scene;
    Hela::Vec3 spawnPos{2.0f, 0.5f, -3.0f};
    Hela::Entity ent = bridge.InstantiateInScene(catalog[0], scene, spawnPos);
    CHECK(ent.IsValid());
    CHECK(ent.HasMesh());
    CHECK(ent.HasCollider());
    CHECK(std::abs(ent.GetTransform().Position.x - 2.0f) < 1e-4f);
    CHECK(std::abs(ent.GetTransform().Position.y - 0.5f) < 1e-4f);
    CHECK(std::abs(ent.GetTransform().Position.z - (-3.0f)) < 1e-4f);
    CHECK(ent.GetCollider().Type == Hela::ColliderType::Box);
}

static void TestBlendSpace1D() {
    using namespace Hela;
    Skeleton skel;
    int pelvis = skel.AddBone("Pelvis", -1);
    int chest = skel.AddBone("Chest", pelvis);
    (void)chest;

    auto clipIdle = std::make_shared<AnimationClip>("Idle", 1.0f);
    BoneTrack trIdle;
    trIdle.BoneName = "Pelvis";
    trIdle.PositionKeys = {{0.0f, {0.0f, 1.0f, 0.0f}}, {1.0f, {0.0f, 1.0f, 0.0f}}};
    trIdle.RotationKeys = {{0.0f, Quat::Identity()}, {1.0f, Quat::Identity()}};
    clipIdle->Tracks.push_back(trIdle);

    auto clipWalk = std::make_shared<AnimationClip>("Walk", 1.0f);
    BoneTrack trWalk;
    trWalk.BoneName = "Pelvis";
    trWalk.PositionKeys = {{0.0f, {0.0f, 1.2f, 0.0f}}, {1.0f, {0.0f, 1.2f, 0.0f}}};
    trWalk.RotationKeys = {{0.0f, Quat::FromEuler(0.2f, 0.0f, 0.0f)}, {1.0f, Quat::FromEuler(0.2f, 0.0f, 0.0f)}};
    clipWalk->Tracks.push_back(trWalk);

    auto clipRun = std::make_shared<AnimationClip>("Run", 0.6f);
    BoneTrack trRun;
    trRun.BoneName = "Pelvis";
    trRun.PositionKeys = {{0.0f, {0.0f, 1.4f, 0.0f}}, {0.6f, {0.0f, 1.4f, 0.0f}}};
    trRun.RotationKeys = {{0.0f, Quat::FromEuler(0.4f, 0.0f, 0.0f)}, {0.6f, Quat::FromEuler(0.4f, 0.0f, 0.0f)}};
    clipRun->Tracks.push_back(trRun);

    BlendSpace1D bs("Locomotion", "Speed", 0.0f, 6.0f);
    bs.AddSample(0.0f, clipIdle);
    bs.AddSample(2.5f, clipWalk);
    bs.AddSample(6.0f, clipRun);
    CHECK(bs.GetSampleCount() == 3);

    // Evaluate halfway between Idle (0.0) and Walk (2.5): Speed = 1.25 -> 50% blend
    bs.Evaluate(1.25f, 0.0f, skel);
    CHECK(skel.Bones.size() == 2);
    CHECK(std::abs(skel.Bones[pelvis].LocalTranslation.y - 1.1f) < 0.05f); // (1.0 + 1.2) / 2 = 1.1

    // Evaluate at max speed (6.0f)
    bs.Evaluate(6.0f, 0.0f, skel);
    CHECK(std::abs(skel.Bones[pelvis].LocalTranslation.y - 1.4f) < 0.05f);

    // Controller integration
    AnimationController ctrl;
    ctrl.InitializeDefaultHumanoidRig();
    ctrl.SetBlendSpace(std::make_shared<BlendSpace1D>(bs));
    ctrl.SetBlendSpaceParameter(2.5f);
    ctrl.Update(0.016f);
    CHECK(ctrl.GetBlendSpace() != nullptr);
    CHECK(std::abs(ctrl.GetBlendSpaceParameter() - 2.5f) < 1e-4f);
    auto mats = ctrl.GetSkinningMatrices();
    CHECK(!mats.empty());
}

static void TestRuntimeUIFramework() {
    using namespace Hela;
    UICanvas canvas("PlayerHUD");
    auto& hpBar = canvas.AddElement("HealthBar", UIElementType::ProgressBar, UIAnchor::BottomLeft);
    hpBar.Value = 0.75f;
    hpBar.DisplayValue = 0.75f;
    hpBar.Size = {200.0f, 20.0f};

    auto& crosshair = canvas.AddElement("Crosshair", UIElementType::Crosshair, UIAnchor::Center);
    crosshair.CrossStyle = CrosshairStyle::ClassicCross;

    CHECK(canvas.GetElements().size() == 2);
    CHECK(canvas.FindElement("HealthBar") != nullptr);
    CHECK(canvas.FindElement("Missing") == nullptr);

    canvas.Update(0.016f);

    // Test Scene UI commands queue & button consumption
    Scene scene;
    GameUICommand cmd;
    cmd.Type = GameUICommandType::Button;
    cmd.Text = "StartGameBtn";
    scene.AddUICommand(cmd);
    CHECK(scene.GetUICommands().size() == 1);

    scene.TriggerUIButtonClick("StartGameBtn");
    CHECK(scene.ConsumeUIButtonClicked("StartGameBtn"));
    CHECK(!scene.ConsumeUIButtonClicked("StartGameBtn")); // consumed once
}

static void TestAIBehaviorController() {
    using namespace Hela;
    Scene scene;
    Entity enemy = scene.CreateEntity("GuardNPC");
    CHECK(!enemy.HasAIController());

    AIControllerComponent ai;
    ai.PatrolWaypoints.push_back({0.0f, 0.0f, 0.0f});
    ai.PatrolWaypoints.push_back({10.0f, 0.0f, 0.0f});
    ai.PatrolSpeed = 3.0f;
    ai.ChaseSpeed = 6.0f;
    ai.AttackRange = 2.0f;
    enemy.AddAIController(ai);

    CHECK(enemy.HasAIController());
    CHECK(enemy.GetAIController().State == AIState::Patrol);
    CHECK(enemy.GetAIController().PatrolWaypoints.size() == 2);

    // Test Scene serialization of AI Controller
    const std::string tmpScene = "hela_t_ai_scene.hela";
    CHECK(SceneSerializer::Save(tmpScene, scene));

    Scene loadedScene;
    CHECK(SceneSerializer::Load(tmpScene, loadedScene));
    std::filesystem::remove(tmpScene);

    Entity loadedEnemy = Entity(enemy.GetID(), &loadedScene);
    CHECK(loadedEnemy.IsValid());
    CHECK(loadedEnemy.HasAIController());
    CHECK(loadedEnemy.GetAIController().ChaseSpeed == 6.0f);
    CHECK(loadedEnemy.GetAIController().AttackRange == 2.0f);

    // Test Perception detection
    AIPerception perception;
    perception.ViewDistance = 20.0f;
    perception.ViewAngleDeg = 90.0f;
    Vec3 eyePos = {0.0f, 1.6f, 0.0f};
    Vec3 forward = {0.0f, 0.0f, 1.0f};
    Vec3 targetInFront = {0.0f, 1.6f, 5.0f};

    // Update perception when target is clearly in sight
    for (int i = 0; i < 20; ++i) {
        perception.Update(0.1f, eyePos, forward, targetInFront, 1.0f, 1.0f);
    }
    CHECK(perception.IsDetected());
    CHECK(perception.HasTarget);
}

static void TestJoltPhysicsIntegration() {
    using namespace Hela;
    PhysicsEngine pe;
    pe.Initialize();
    CHECK(!pe.HasCharacterVirtual());

    pe.InitCharacterVirtual({0.0f, 2.0f, 0.0f});
    CHECK(pe.HasCharacterVirtual());

    Vec3 feet = pe.GetCharacterVirtualFeetPosition();
    CHECK(std::abs(feet.y - 2.0f) < 0.1f);

    // Update character simulation tick
    pe.UpdateCharacterVirtual({1.0f, 0.0f, 0.0f}, false, 0.016f);

    // Test Raycast structure
    Ray ray;
    ray.Origin = {0.0f, 10.0f, 0.0f};
    ray.Direction = {0.0f, -1.0f, 0.0f};
    PhysicsRaycastHit hit;
    pe.Raycast(ray, 50.0f, hit);
}

static void TestMeshOptimizerAndLOD() {
    using namespace Hela;

    // Generate a subdivided parametric sphere with 1,800 triangles
    std::vector<ModelVertex> verts;
    std::vector<uint32_t> indices;

    const int rings = 30;
    const int sectors = 30;
    const float R = 1.0f;

    for (int r = 0; r <= rings; ++r) {
        float phi = PI * (float)r / (float)rings;
        for (int s = 0; s <= sectors; ++s) {
            float theta = 2.0f * PI * (float)s / (float)sectors;
            ModelVertex v;
            v.Position = { R * std::sin(phi) * std::cos(theta), R * std::cos(phi), R * std::sin(phi) * std::sin(theta) };
            v.Normal = v.Position.Normalized();
            v.TexCoord = { (float)s / (float)sectors, (float)r / (float)rings };
            verts.push_back(v);
        }
    }

    for (int r = 0; r < rings; ++r) {
        for (int s = 0; s < sectors; ++s) {
            uint32_t cur = r * (sectors + 1) + s;
            uint32_t next = cur + sectors + 1;
            indices.push_back(cur);
            indices.push_back(next);
            indices.push_back(cur + 1);

            indices.push_back(cur + 1);
            indices.push_back(next);
            indices.push_back(next + 1);
        }
    }

    const size_t origTris = indices.size() / 3;
    CHECK(origTris >= 900);

    // Test 50% decimation
    std::vector<uint32_t> lod1 = MeshOptimizer::SimplifyMesh(verts, indices, 0.50f, 0.05f);
    CHECK(!lod1.empty());
    CHECK(lod1.size() < indices.size());
    CHECK(lod1.size() / 3 <= (origTris * 70 / 100)); // Well reduced from original

    // Test full 4-level LOD chain generation
    std::vector<std::vector<uint32_t>> lodChain;
    MeshOptimizer::GenerateLODLevels(verts, indices, lodChain);
    CHECK(lodChain.size() == 3);
    CHECK(lodChain[0].size() < indices.size());
    CHECK(lodChain[1].size() <= lodChain[0].size());
    CHECK(lodChain[2].size() <= lodChain[1].size());

    // Test distance metric
    CHECK(MeshOptimizer::CalculateOptimalLOD(5.0f, 1.0f, false) == 0);   // Close: LOD 0
    CHECK(MeshOptimizer::CalculateOptimalLOD(25.0f, 1.0f, false) == 1);  // Mid: LOD 1
    CHECK(MeshOptimizer::CalculateOptimalLOD(55.0f, 1.0f, false) == 2);  // Far: LOD 2
    CHECK(MeshOptimizer::CalculateOptimalLOD(120.0f, 1.0f, false) == 3); // Distant: LOD 3

    // Shadow pass should bias to lower detail
    CHECK(MeshOptimizer::CalculateOptimalLOD(25.0f, 1.0f, true) >= 1);
}

static void TestFSR3Integration() {
    using namespace Hela;

    // 1. Resolution Scaling Factor Checks
    CHECK(std::abs(FSRSystem::CalculateRenderScale(FSR3QualityMode::Off) - 1.0f) < 1e-4f);
    CHECK(std::abs(FSRSystem::CalculateRenderScale(FSR3QualityMode::UltraQuality) - 0.77f) < 1e-4f);
    CHECK(std::abs(FSRSystem::CalculateRenderScale(FSR3QualityMode::Quality) - 0.67f) < 1e-4f);
    CHECK(std::abs(FSRSystem::CalculateRenderScale(FSR3QualityMode::Balanced) - 0.58f) < 1e-4f);
    CHECK(std::abs(FSRSystem::CalculateRenderScale(FSR3QualityMode::Performance) - 0.50f) < 1e-4f);
    CHECK(std::abs(FSRSystem::CalculateRenderScale(FSR3QualityMode::UltraPerformance) - 0.333f) < 1e-4f);

    // 2. RCAS Negative Lobe Weight Verification
    // High contrast edge: weight should be negative and limited to avoid haloing
    float wHighContrast = FSRSystem::ComputeRCASWeight(0.1f, 0.9f, 0.85f);
    CHECK(wHighContrast < 0.0f);
    CHECK(wHighContrast >= -0.25f);

    // Flat region: difference is near 0, weight should remain bounded
    float wFlat = FSRSystem::ComputeRCASWeight(0.5f, 0.501f, 0.85f);
    CHECK(wFlat <= 0.0f);

    // Zero sharpness should produce zero sharpening weight
    float wZero = FSRSystem::ComputeRCASWeight(0.2f, 0.8f, 0.0f);
    CHECK(std::abs(wZero) < 1e-5f);

    // 3. Motion Vector Computation for Frame Generation
    Mat4 id = Mat4::Identity();
    Vec2 stationary = FSRSystem::ComputeMotionVector(Vec2(0.5f, 0.5f), 0.5f, id, id);
    CHECK(std::abs(stationary.x) < 1e-4f && std::abs(stationary.y) < 1e-4f);

    // Translated camera in X
    Mat4 prevView = Mat4::Translation(Vec3(1.0f, 0.0f, 0.0f));
    Vec2 moving = FSRSystem::ComputeMotionVector(Vec2(0.5f, 0.5f), 0.5f, id, prevView);
    // Non-zero displacement
    CHECK(std::abs(moving.x) > 1e-4f);

    // 4. Lifecycle & Stats Check
    FSRSystem fsr;
    CHECK(!fsr.IsEnabled());
    CHECK(fsr.GetQualityMode() == FSR3QualityMode::Off);

    // Toggle on
    fsr.SetEnabled(true);
    CHECK(fsr.IsEnabled());
    CHECK(fsr.GetQualityMode() == FSR3QualityMode::Quality);
    CHECK(std::abs(fsr.GetRenderScale() - 0.67f) < 1e-4f);

    // Toggle off
    fsr.ToggleEnabled();
    CHECK(!fsr.IsEnabled());
    CHECK(fsr.GetQualityMode() == FSR3QualityMode::Off);

    // Toggle back on
    fsr.ToggleEnabled();
    CHECK(fsr.IsEnabled());
    CHECK(fsr.GetQualityMode() == FSR3QualityMode::Quality);

    fsr.SetQualityMode(FSR3QualityMode::Performance);
    CHECK(fsr.IsEnabled());
    CHECK(fsr.GetQualityMode() == FSR3QualityMode::Performance);
    CHECK(std::abs(fsr.GetRenderScale() - 0.50f) < 1e-4f);

    fsr.SetSharpness(0.90f);
    CHECK(std::abs(fsr.GetSharpness() - 0.90f) < 1e-4f);
    fsr.SetEnableFrameGeneration(true);
    CHECK(fsr.IsFrameGenerationEnabled());
}

int main(int argc, char** argv) {
    const char* which = argc > 1 ? argv[1] : "all";
    auto run = [&](const char* name, void (*fn)()) {
        if (!std::strcmp(which, "all") || !std::strcmp(which, name)) { fn(); std::printf("[test] %s done\n", name); }
    };
    run("arena", TestArena);
    run("math", TestMath);
    run("entity", TestEntity);
    run("serializer", TestSerializer);
    run("scripting", TestScripting);
    run("skeletal", TestSkeletalAnimation);
    run("materials", TestMaterials);
    run("physics", TestPhysics);
    run("media", TestAudioAndCamera);
    run("input", TestInputManager);
    run("template", TestSceneTemplate);
    run("savedata", TestSaveData);
    run("multiterrain", TestMultiTerrain);
    run("budget", TestScriptBudget);
    run("third_person", TestThirdPersonStarterScene);
    run("sandbox", TestEmptySandboxScene);
    run("visualflow", TestVisualFlow);
    run("registry", TestAssetRegistry);
    run("character", TestCharacterProfile);
    run("prefab", TestPrefabSystem);
    run("montage", TestAnimationMontageAndNotifies);
    run("audiobus", TestAudioBusesAndDucking);
    run("gameplaymgr", TestGameplayManagerDecoupling);
    run("dialogue", TestDialogueSystem);
    run("quest", TestQuestSystem);
    run("cutscene_timeline", TestCutsceneTimelineEnhancements);
    run("localization", TestLocalization);
    run("shaders", TestShaderPipeline);
    run("sinhala_font", TestSinhalaFontAtlas);
    run("sketchfab", TestSketchfabBridge);
    run("blendspace", TestBlendSpace1D);
    run("runtime_ui", TestRuntimeUIFramework);
    run("ai_controller", TestAIBehaviorController);
    run("jolt_physics", TestJoltPhysicsIntegration);
    run("mesh_optimizer", TestMeshOptimizerAndLOD);
    run("fsr3", TestFSR3Integration);
    if (g_failures) { std::fprintf(stderr, "%d check(s) failed\n", g_failures); return 1; }
    std::printf("ALL TESTS PASSED\n");
    return 0;
}
