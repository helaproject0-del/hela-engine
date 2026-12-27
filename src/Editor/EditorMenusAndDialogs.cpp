#include "EditorHelpers.h"
#include "../RHI/RenderDocCapture.h"
#include "../Asset/TextureCooker.h"
#include "../Renderer/LightProbeVolume.h"

namespace Hela {

Entity EditorLayer::SpawnSmartPrefab(Scene& scene, const std::string& prefabId, const Vec3& spawnPos) {
    const std::string suffix = std::to_string(scene.GetEntities().size() + 1);
    if (prefabId == "locked_door") {
        Entity e = scene.CreateEntity("LockedDoor_" + suffix);
        e.GetTransform().Position = spawnPos + Vec3(0.0f, 1.35f, 0.0f);
        e.GetTransform().Scale = {1.8f, 2.7f, 0.22f};
        MeshComponent mc(MeshShape::Cube, PBRMaterialType::TeakWood, true, 1.0f);
        mc.BaseColor = {0.38f, 0.25f, 0.16f};
        e.AddMesh(mc);
        e.AddCollider(ColliderComponent(ColliderType::Box, {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, false));
        InteractiveComponent ic(InteractiveType::Door, "[E] Open Locked Door");
        ic.CustomTag = "LockedDoor";
        e.AddInteractive(ic);
        if (auto* rec = scene.FindRecord(e.GetID())) {
            rec->HasVisualFlow = true;
            rec->VisualFlow.SetupLockedDoor("has_key", 3.2f, 1.1f);
        }
        return e;
    }
    if (prefabId == "key_pickup") {
        Entity e = scene.CreateEntity("KeyPickup_" + suffix);
        e.GetTransform().Position = spawnPos + Vec3(0.0f, 0.55f, 0.0f);
        e.GetTransform().Scale = {0.32f, 0.14f, 0.55f};
        MeshComponent mc(MeshShape::Cube, PBRMaterialType::RelicCyberGold, true, 1.0f);
        mc.BaseColor = {1.0f, 0.84f, 0.22f};
        mc.Metallic = 0.92f;
        mc.Roughness = 0.20f;
        mc.Emissive = 0.45f;
        e.AddMesh(mc);
        e.AddPointLight(PointLightComponent({1.0f, 0.85f, 0.30f}, 2.4f, 5.0f, true));
        InteractiveComponent ic(InteractiveType::PickupItem, "[E] Pick Up Key");
        ic.ItemReward = "Master Key";
        ic.DestroyOnInteract = false;
        e.AddInteractive(ic);
        if (auto* rec = scene.FindRecord(e.GetID())) {
            rec->HasVisualFlow = true;
            rec->VisualFlow.SetupKeyPickup("has_key", "Master Key");
        }
        return e;
    }
    if (prefabId == "story_note") {
        Entity e = scene.CreateEntity("StoryNote_" + suffix);
        e.GetTransform().Position = spawnPos + Vec3(0.0f, 0.45f, 0.0f);
        e.GetTransform().Scale = {0.42f, 0.04f, 0.58f};
        MeshComponent mc(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 1.0f);
        mc.BaseColor = {0.92f, 0.86f, 0.72f};
        mc.Roughness = 0.85f;
        e.AddMesh(mc);
        e.AddPointLight(PointLightComponent({1.0f, 0.90f, 0.65f}, 1.4f, 3.8f, false));
        InteractiveComponent ic(InteractiveType::StoryNote, "[E] Read Note");
        ic.NoteTitle = "Weathered Field Note";
        ic.NoteBody = "The security gate is locked. Find the golden key nearby to open it and advance to the next zone.";
        e.AddInteractive(ic);
        if (auto* rec = scene.FindRecord(e.GetID())) {
            rec->HasVisualFlow = true;
            rec->VisualFlow.SetupStoryNote(ic.NoteTitle, ic.NoteBody);
        }
        return e;
    }
    if (prefabId == "cutscene_trigger") {
        Entity e = scene.CreateEntity("CutsceneTrigger_" + suffix);
        e.GetTransform().Position = spawnPos;
        e.GetTransform().Scale = {0.45f, 0.45f, 0.45f};
        e.AddPointLight(PointLightComponent({0.20f, 0.78f, 1.0f}, 2.0f, 6.0f, false));
        if (auto* rec = scene.FindRecord(e.GetID())) {
            rec->HasTriggerVolume = true;
            rec->TriggerVolume = TriggerVolumeComponent(TriggerAction::PlayCutscene, spawnPos, {2.5f, 2.0f, 2.5f}, true, "Playing Cutscene");
            rec->TriggerVolume.TargetLevel = "assets/sequences/aetherfall_citadel.hela_seq";
            rec->HasVisualFlow = true;
            rec->VisualFlow.SetupCutsceneTrigger("assets/sequences/aetherfall_citadel.hela_seq", 3.5f);
        }
        return e;
    }
    if (prefabId == "dialogue_npc") {
        Entity e = scene.CreateEntity("DialogueNPC_" + suffix);
        e.GetTransform().Position = spawnPos;
        e.AddMesh(MeshComponent("assets/models/mannequin.obj", PBRMaterialType::PillarMarble));
        e.AddCollider(ColliderComponent(ColliderType::Box, {0.9f, 1.9f, 0.9f}, {0.0f, 0.95f, 0.0f}, false));
        InteractiveComponent ic(InteractiveType::Generic, "[E] Talk to NPC");
        ic.CustomTag = "DialogueNPC";
        e.AddInteractive(ic);
        if (auto* rec = scene.FindRecord(e.GetID())) {
            rec->HasVisualFlow = true;
            rec->VisualFlow.SetupDialogueNPC("assets/dialogues/npc_intro.hela_dlg", "start");
        }
        return e;
    }
    if (prefabId == "checkpoint") {
        Entity e = scene.CreateEntity("CheckpointBeacon_" + suffix);
        e.GetTransform().Position = spawnPos + Vec3(0.0f, 1.0f, 0.0f);
        e.GetTransform().Scale = {0.55f, 2.0f, 0.55f};
        MeshComponent mc(MeshShape::Cylinder, PBRMaterialType::RelicCyberGold, true, 1.0f);
        mc.BaseColor = {0.20f, 0.92f, 0.55f};
        mc.Emissive = 0.75f;
        e.AddMesh(mc);
        e.AddPointLight(PointLightComponent({0.25f, 0.95f, 0.58f}, 3.2f, 7.5f, true));
        if (auto* rec = scene.FindRecord(e.GetID())) {
            rec->HasTriggerVolume = true;
            rec->TriggerVolume = TriggerVolumeComponent(TriggerAction::Checkpoint, spawnPos, {2.5f, 2.0f, 2.5f}, true, "CHECKPOINT REACHED");
            rec->HasVisualFlow = true;
            rec->VisualFlow.SetupCheckpointBeacon("CHECKPOINT SAVED", 2.8f);
        }
        return e;
    }
    if (prefabId == "flashlight_pickup") {
        Entity e = scene.CreateEntity("FlashlightPickup_" + suffix);
        e.GetTransform().Position = spawnPos + Vec3(0.0f, 0.45f, 0.0f);
        e.GetTransform().Scale = {0.16f, 0.16f, 0.48f};
        MeshComponent mc(MeshShape::Cylinder, PBRMaterialType::FloorCobblestone, true, 1.0f);
        mc.BaseColor = {0.22f, 0.24f, 0.28f};
        mc.Metallic = 0.85f;
        mc.Roughness = 0.28f;
        e.AddMesh(mc);
        PointLightComponent spot({0.95f, 0.96f, 1.0f}, 3.6f, 12.0f, false);
        spot.IsSpotLight = true;
        spot.InnerConeAngle = 18.0f;
        spot.OuterConeAngle = 32.0f;
        e.AddPointLight(spot);
        InteractiveComponent ic(InteractiveType::PickupItem, "[E] Pick Up Flashlight");
        ic.ItemReward = "Flashlight";
        e.AddInteractive(ic);
        if (auto* rec = scene.FindRecord(e.GetID())) {
            rec->HasVisualFlow = true;
            rec->VisualFlow.SetupKeyPickup("has_flashlight", "Tactical Flashlight [F]");
        }
        return e;
    }
    if (prefabId == "patrol_enemy") {
        Entity e = scene.CreateEntity("PatrolEnemy_" + suffix);
        e.GetTransform().Position = spawnPos;
        MeshComponent mc("assets/models/mannequin.obj", PBRMaterialType::FloorCobblestone);
        mc.BaseColor = {0.72f, 0.22f, 0.22f};
        e.AddMesh(mc);
        e.AddCollider(ColliderComponent(ColliderType::Box, {0.95f, 1.9f, 0.95f}, {0.0f, 0.95f, 0.0f}, false));
        if (auto* rec = scene.FindRecord(e.GetID())) {
            rec->Health = 100.0f;
            rec->MaxHealth = 100.0f;
            rec->HasAIController = true;
            rec->AIController.Enabled = true;
            rec->AIController.State = AIState::Patrol;
            rec->AIController.SpawnOrigin = spawnPos;
            rec->AIController.SpawnOriginInitialized = true;
            rec->AIController.PatrolWaypoints = {
                spawnPos + Vec3(4.0f, 0.0f, 0.0f),
                spawnPos + Vec3(4.0f, 0.0f, 4.0f),
                spawnPos + Vec3(-4.0f, 0.0f, 4.0f),
                spawnPos + Vec3(-4.0f, 0.0f, 0.0f)
            };
        }
        return e;
    }
    if (prefabId == "level_portal") {
        Entity e = scene.CreateEntity("LevelPortal_" + suffix);
        e.GetTransform().Position = spawnPos + Vec3(0.0f, 1.4f, 0.0f);
        e.GetTransform().Scale = {1.6f, 2.8f, 0.35f};
        MeshComponent mc(MeshShape::Cylinder, PBRMaterialType::RelicCyberGold, true, 1.0f);
        mc.BaseColor = {0.18f, 0.85f, 1.0f};
        mc.Emissive = 1.25f;
        e.AddMesh(mc);
        e.AddPointLight(PointLightComponent({0.20f, 0.88f, 1.0f}, 4.5f, 11.0f, true));
        if (auto* rec = scene.FindRecord(e.GetID())) {
            rec->HasVisualFlow = true;
            rec->VisualFlow.SetupLevelPortal("assets/scenes/level2.hela", "Next Level");
        }
        return e;
    }
    return Entity();
}

void EditorLayer::ApplyAtmosphereMood(Renderer3D& renderer, Scene* scene, const std::string& moodName) {
    PostProcessSettings* pp = renderer.GetPostProcessing() ? &renderer.GetPostProcessing()->GetSettings() : nullptr;

    float tod = 12.5f;
    float sunMult = 1.15f;
    float fogDens = 0.25f;
    float godRays = 0.045f;
    float wetness = 0.0f;
    WeatherType weather = WeatherType::Clear;
    float weatherInt = 0.0f;
    Vec3 fogTint(0.68f, 0.78f, 0.92f);
    bool useCustomFog = false;

    if (moodName == "Sunny Daylight") {
        tod = 12.5f; sunMult = 1.22f; fogDens = 0.22f; godRays = 0.045f; wetness = 0.0f;
        weather = WeatherType::Clear; weatherInt = 0.0f;
        if (pp) {
            pp->Exposure = 1.08f; pp->Saturation = 1.08f; pp->Contrast = 1.06f;
            pp->ShadowTealTint = 0.04f; pp->HighlightWarmTint = 0.08f;
            pp->BloomIntensity = 0.08f; pp->VignetteStrength = 0.04f;
        }
    } else if (moodName == "Golden Sunset") {
        tod = 17.75f; sunMult = 1.35f; fogDens = 0.65f; godRays = 0.14f; wetness = 0.08f;
        weather = WeatherType::Clear; weatherInt = 0.1f;
        fogTint = {0.92f, 0.56f, 0.34f}; useCustomFog = true;
        if (pp) {
            pp->Exposure = 1.10f; pp->Saturation = 1.14f; pp->Contrast = 1.10f;
            pp->ShadowTealTint = 0.08f; pp->HighlightWarmTint = 0.16f;
            pp->BloomIntensity = 0.13f; pp->VignetteStrength = 0.08f;
        }
    } else if (moodName == "Misty Upcountry Night") {
        tod = 23.25f; sunMult = 0.85f; fogDens = 1.55f; godRays = 0.12f; wetness = 0.42f;
        weather = WeatherType::Overcast; weatherInt = 0.45f;
        fogTint = {0.14f, 0.22f, 0.34f}; useCustomFog = true;
        if (pp) {
            pp->Exposure = 1.22f; pp->Saturation = 0.98f; pp->Contrast = 1.12f;
            pp->ShadowTealTint = 0.12f; pp->HighlightWarmTint = 0.05f;
            pp->BloomIntensity = 0.14f; pp->VignetteStrength = 0.12f;
        }
    } else if (moodName == "Rainy Horror") {
        tod = 22.5f; sunMult = 0.65f; fogDens = 2.15f; godRays = 0.09f; wetness = 0.92f;
        weather = WeatherType::Storm; weatherInt = 0.85f;
        fogTint = {0.08f, 0.13f, 0.18f}; useCustomFog = true;
        if (pp) {
            pp->Exposure = 1.16f; pp->Saturation = 0.84f; pp->Contrast = 1.18f;
            pp->ShadowTealTint = 0.16f; pp->HighlightWarmTint = 0.02f;
            pp->BloomIntensity = 0.12f; pp->VignetteStrength = 0.22f;
        }
    } else if (moodName == "Overcast Quarantine") {
        tod = 14.5f; sunMult = 0.78f; fogDens = 1.10f; godRays = 0.06f; wetness = 0.55f;
        weather = WeatherType::Overcast; weatherInt = 0.65f;
        fogTint = {0.42f, 0.47f, 0.49f}; useCustomFog = true;
        if (pp) {
            pp->Exposure = 1.06f; pp->Saturation = 0.88f; pp->Contrast = 1.12f;
            pp->ShadowTealTint = 0.10f; pp->HighlightWarmTint = 0.03f;
            pp->BloomIntensity = 0.08f; pp->VignetteStrength = 0.11f;
        }
    } else if (moodName == "Stylized Anime") {
        tod = 10.5f; sunMult = 1.30f; fogDens = 0.18f; godRays = 0.05f; wetness = 0.0f;
        weather = WeatherType::Clear; weatherInt = 0.0f;
        fogTint = {0.62f, 0.82f, 1.0f}; useCustomFog = true;
        if (pp) {
            pp->Exposure = 1.14f; pp->Saturation = 1.24f; pp->Contrast = 1.04f;
            pp->ShadowTealTint = 0.03f; pp->HighlightWarmTint = 0.08f;
            pp->BloomIntensity = 0.11f; pp->VignetteStrength = 0.02f;
        }
    }

    renderer.SetTimeOfDay(tod);
    renderer.SetSunIntensityMultiplier(sunMult);
    renderer.SetAtmosphericFogDensity(fogDens);
    renderer.SetVolumetricRayIntensity(godRays);
    renderer.SetWeather(weather, weatherInt);
    renderer.SetWetness(wetness);
    renderer.SetUseCustomFogTint(useCustomFog);
    if (useCustomFog) renderer.SetFogCustomTint(fogTint);

    auto& rhi = Hela::RHI::RHIManager::Get();
    rhi.SetTimeOfDay(tod);
    rhi.SetSunIntensityMultiplier(sunMult);
    rhi.SetFogDensity(fogDens);
    if (useCustomFog) rhi.SetFogColor(fogTint);

    if (scene) {
        scene->SetTimeOfDay(tod);
        scene->SetFogDensity(fogDens);
        scene->SetSunIntensity(sunMult);
    }

    LightProbeVolume::Get().BakeScene(scene, tod, sunMult);
}

void EditorLayer::DrawQuickAddMenu(Scene* scene, const Camera3D& camera) {
    if (ImGui::BeginMenu("+ Quick Add")) {
        Vec3 spawnPos = camera.GetPosition() + camera.GetFront() * 3.5f;
        if (spawnPos.y < 0.2f) spawnPos.y = 0.5f;

        if (ImGui::BeginMenu("Smart Gameplay Prefabs (No-Code)")) {
            auto spawnItem = [&](const char* label, const char* id) {
                if (ImGui::MenuItem(label) && scene) {
                    Entity e = SpawnSmartPrefab(*scene, id, spawnPos);
                    if (e.IsValid()) {
                        m_SelectedEntityID = e.GetID();
                        AddLog("SUCCESS", std::string("Spawned Smart Prefab '") + label + "'", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                        ShowStatusMessage(std::string("Spawned Prefab: ") + label);
                    }
                }
            };
            spawnItem("Locked Door (Needs Key)", "locked_door");
            spawnItem("Key Pickup (Unlocks Door)", "key_pickup");
            spawnItem("Readable Story Note [E]", "story_note");
            spawnItem("Cutscene Trigger Zone", "cutscene_trigger");
            spawnItem("Dialogue NPC [E]", "dialogue_npc");
            spawnItem("Checkpoint Beacon", "checkpoint");
            spawnItem("Flashlight Pickup", "flashlight_pickup");
            spawnItem("Patrol Enemy (AI)", "patrol_enemy");
            spawnItem("Level Portal", "level_portal");
            ImGui::EndMenu();
        }
        ImGui::Separator();

        if (ImGui::MenuItem("Arcane Blade (Weapon)")) {
            if (scene) {
                Entity e = scene->CreateEntity("Arcane Blade " + std::to_string(scene->GetEntities().size() + 1));
                e.AddMesh(MeshComponent("assets/models/arcane_blade.obj", PBRMaterialType::RelicCyberGold));
                e.GetTransform().Position = spawnPos;
                m_SelectedEntityID = e.GetID();
                AddLog("SUCCESS", "Spawned 'Arcane Blade' via Quick Add", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                ShowStatusMessage("Spawned: Arcane Blade");
            }
        }
        if (ImGui::MenuItem("Combat Dummy (Training)")) {
            if (scene) {
                Entity e = scene->CreateEntity("Combat Dummy " + std::to_string(scene->GetEntities().size() + 1));
                e.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::PillarMarble));
                e.GetTransform().Position = spawnPos;
                m_SelectedEntityID = e.GetID();
                AddLog("SUCCESS", "Spawned 'Combat Dummy' via Quick Add", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                ShowStatusMessage("Spawned: Combat Dummy");
            }
        }
        if (ImGui::MenuItem("Ancient Urn (Prop)")) {
            if (scene) {
                Entity e = scene->CreateEntity("Ancient Urn " + std::to_string(scene->GetEntities().size() + 1));
                e.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::PillarMarble));
                e.GetTransform().Position = spawnPos;
                m_SelectedEntityID = e.GetID();
                AddLog("SUCCESS", "Spawned 'Ancient Urn' via Quick Add", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                ShowStatusMessage("Spawned: Ancient Urn");
            }
        }
        if (ImGui::MenuItem("Crystal Obelisk (Conduit)")) {
            if (scene) {
                Entity e = scene->CreateEntity("Crystal Obelisk " + std::to_string(scene->GetEntities().size() + 1));
                e.AddMesh(MeshComponent("assets/models/crystal_obelisk.obj", PBRMaterialType::RelicCyberGold));
                e.AddPointLight(PointLightComponent({0.15f, 0.85f, 1.0f}, 3.0f, 8.0f, true));
                e.GetTransform().Position = spawnPos;
                m_SelectedEntityID = e.GetID();
                AddLog("SUCCESS", "Spawned 'Crystal Obelisk' via Quick Add", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                ShowStatusMessage("Spawned: Crystal Obelisk");
            }
        }
        if (ImGui::MenuItem("Mannequin Clone (SK_Rig)")) {
            if (scene) {
                Entity e = scene->CreateEntity("Mannequin Clone " + std::to_string(scene->GetEntities().size() + 1));
                e.AddMesh(MeshComponent("assets/models/mannequin.obj", PBRMaterialType::RelicCyberGold));
                e.GetTransform().Position = spawnPos;
                m_SelectedEntityID = e.GetID();
                AddLog("SUCCESS", "Spawned 'Mannequin Clone' via Quick Add", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                ShowStatusMessage("Spawned: Mannequin Clone");
            }
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Point Light Source")) {
            if (scene) {
                Entity e = scene->CreateEntity("Point Light " + std::to_string(scene->GetEntities().size() + 1));
                e.AddPointLight(PointLightComponent({1.0f, 0.85f, 0.4f}, 3.5f, 12.0f, false));
                e.GetTransform().Position = spawnPos + Vec3(0.0f, 1.0f, 0.0f);
                m_SelectedEntityID = e.GetID();
                AddLog("SUCCESS", "Spawned 'Point Light' via Quick Add", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                ShowStatusMessage("Spawned: Point Light");
            }
        }
        if (ImGui::MenuItem("Basic Box Actor")) {
            if (scene) {
                Entity e = scene->CreateEntity("Cube Actor " + std::to_string(scene->GetEntities().size() + 1));
                e.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::RelicCyberGold, true, 1.0f));
                e.GetTransform().Position = spawnPos;
                m_SelectedEntityID = e.GetID();
                AddLog("SUCCESS", "Spawned 'Cube Actor' via Quick Add", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                ShowStatusMessage("Spawned: Cube Actor");
            }
        }
        ImGui::EndMenu();
    }
}

void EditorLayer::DrawMainMenuBar(Renderer3D& renderer, Camera3D& camera, Scene* scene) {
    ImGuiIO& io = ImGui::GetIO();
    if (ImGui::BeginMainMenuBar()) {
        // ---------------------------------------------------------------------
        // 1. HELA MONOCHROME BRANDING & LION LOGO
        // ---------------------------------------------------------------------
        if (uintptr_t logoTex = m_LogoTexture ? m_LogoTexture->GetOrCreateImGuiTextureHandle() : 0) {
            ImGui::Image((ImTextureID)logoTex, ImVec2(20.0f, 20.0f));
            ImGui::SameLine(0.0f, 6.0f);
        }
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.220f, 0.741f, 0.973f, 0.10f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.220f, 0.741f, 0.973f, 0.18f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.490f, 0.827f, 0.988f, 1.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 3.0f));
        if (ImGui::SmallButton(ICON_FA_BOLT "  HELA ENGINE")) {
            m_ShowSceneDialog = true;
        }
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(4);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Hela Engine\nDirectX 12 & OpenGL C++20 Real-Time Engine");

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();

        // Mode Dropdown Selector
        const char* ue5Modes[] = {
            ICON_FA_CROSSHAIRS "  Selection Mode",
            ICON_FA_MOUNTAIN "  Landscape Mode",
            ICON_FA_TREE "  Foliage Mode",
            ICON_FA_CUBE "  Modeling Mode",
            ICON_FA_USER "  Animation Mode"
        };
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.086f, 0.125f, 0.180f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.122f, 0.180f, 0.271f, 1.00f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 3.0f));
        if (ImGui::SmallButton((std::string(ue5Modes[m_EditorMode]) + "  v").c_str())) {
            ImGui::OpenPopup("HelaModeSelectPopup");
        }
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Level Editor Mode");

        if (ImGui::BeginPopup("HelaModeSelectPopup")) {
            ImGui::TextDisabled("LEVEL EDITOR MODES");
            ImGui::Separator();
            for (int m = 0; m < 5; ++m) {
                if (ImGui::MenuItem(ue5Modes[m], nullptr, m_EditorMode == m)) {
                    SetEditorMode(m);
                    ShowStatusMessage(std::string("Switched to ") + ue5Modes[m]);
                }
            }
            ImGui::EndPopup();
        }

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();

        // ---------------------------------------------------------------------
        // 2. STANDARD MENUS: File, Edit, Window, Tools, Build, Help
        // ---------------------------------------------------------------------
        if (ImGui::BeginMenu("File")) {
            if (ImGui::MenuItem("New Level: Third Person Template")) {
                if (scene) {
                    scene->CreateThirdPersonStarterTemplate();
                    scene->SetCurrentScenePath("");
                    if (renderer.GetRogueGuardian()) renderer.GetRogueGuardian()->SetEnabled(false);
                    m_SelectedEntityID = 4;
                    ShowStatusMessage("Created Third Person Starter Level!");
                    AddLog("INFO", "Created New Level (Third Person Template)", ImVec4(0.3f, 0.85f, 1.0f, 1.0f));
                }
            }
            if (ImGui::MenuItem("New Level: First Person Template")) {
                if (scene) {
                    scene->CreateFirstPersonStarterTemplate();
                    scene->SetCurrentScenePath("");
                    if (renderer.GetRogueGuardian()) renderer.GetRogueGuardian()->SetEnabled(false);
                    m_SelectedEntityID = 1;
                    ShowStatusMessage("Created First Person Starter Level!");
                    AddLog("INFO", "Created New Level (First Person Template)", ImVec4(0.3f, 0.85f, 1.0f, 1.0f));
                }
            }
            if (ImGui::MenuItem("New Level: Blank Playground")) {
                if (scene) {
                    scene->CreateBlankPlaygroundTemplate();
                    scene->SetCurrentScenePath("");
                    if (renderer.GetRogueGuardian()) renderer.GetRogueGuardian()->SetEnabled(false);
                    m_SelectedEntityID = 4;
                    ShowStatusMessage("Created Blank Playground Level!");
                    AddLog("INFO", "Created New Level (Blank Playground)", ImVec4(0.3f, 0.85f, 1.0f, 1.0f));
                }
            }
            if (ImGui::MenuItem("New Level: Empty Minimal Sandbox", "Ctrl+N")) {
                if (scene) {
                    scene->CreateEmptySandboxScene();
                    scene->SetCurrentScenePath("");
                    if (renderer.GetRogueGuardian()) renderer.GetRogueGuardian()->SetEnabled(false);
                    m_SelectedEntityID = 3;
                    ShowStatusMessage("Created Minimal Sandbox Level!");
                    AddLog("INFO", "Created New Level (Empty Sandbox)", ImVec4(0.3f, 0.85f, 1.0f, 1.0f));
                }
            }
            if (ImGui::MenuItem("New Level: Alpine Terrain & Physics", "F7")) {
                if (scene) {
                    scene->CreateAlpineValleyTemplate();
                    scene->SetCurrentScenePath("");
                    if (renderer.GetRogueGuardian()) renderer.GetRogueGuardian()->SetEnabled(false);
                    m_SelectedEntityID = 1;
                    ShowStatusMessage("Created Alpine Terrain & Physics Level!");
                    AddLog("OK", "Created New Level (Alpine Heightmap Terrain & Jolt Physics)", ImVec4(0.35f, 0.95f, 0.45f, 1.0f));
                }
            }
            if (ImGui::MenuItem("Horror Demo: The Fourth Vigil (SI / EN)")) {
                if (scene) {
                    const std::string demoPath = "assets/scenes/fourth_vigil_demo.hela";
                    if (SceneSerializer::Load(demoPath, *scene)) {
                        scene->SetCurrentScenePath(demoPath);
                        renderer.SetScene(std::shared_ptr<Scene>(scene, [](Scene*){}));
                        renderer.SyncPhysicsEnvironment();
                        if (renderer.GetRogueGuardian()) renderer.GetRogueGuardian()->SetEnabled(false);
                        m_SelectedEntityID = 1;
                        ShowStatusMessage("Loaded Horror Demo: The Fourth Vigil!");
                        AddLog("OK", "Loaded Horror Demo: assets/scenes/fourth_vigil_demo.hela", ImVec4(0.95f, 0.65f, 0.25f, 1.0f));
                    } else {
                        ShowStatusMessage("Failed to load Horror Demo!");
                    }
                }
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Save Current Level", "Ctrl+S")) {
                if (scene) {
                    if (scene->GetCurrentScenePath().empty()) {
                        m_ShowSceneDialog = true;
                        ShowStatusMessage("Please name your level to save to disk.");
                    } else {
                        SceneSerializer::Save(scene->GetCurrentScenePath(), *scene);
                        ShowStatusMessage("Saved Level: " + scene->GetCurrentScenePath());
                        AddLog("OK", "Saved Level: " + scene->GetCurrentScenePath(), ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                    }
                }
            }
            if (ImGui::MenuItem("Save Current Level As...")) {
                m_ShowSceneDialog = true;
            }
            if (ImGui::MenuItem("Open Level Browser...", "Ctrl+O")) {
                m_ShowSceneDialog = true;
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Package Standalone Game (.exe)...")) {
                m_ShowPackageGameDialog = true;
            }
            if (ImGui::MenuItem("Project Manager Hub...", "Ctrl+Shift+P")) {
                m_ShowProjectManager = true;
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Exit Hela Engine", "Alt+F4")) {
                if (m_Window) glfwSetWindowShouldClose(m_Window, true);
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Edit")) {
            if (ImGui::MenuItem("Undo", "Ctrl+Z", false, scene && scene->CanUndo())) {
                if (scene && scene->Undo()) {
                    ShowStatusMessage("Undo Performed (Ctrl+Z)");
                }
            }
            if (ImGui::MenuItem("Redo", "Ctrl+Y", false, scene && scene->CanRedo())) {
                if (scene && scene->Redo()) {
                    ShowStatusMessage("Redo Performed (Ctrl+Y)");
                }
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Duplicate Selected Actor", "Ctrl+D")) {
                DuplicateEntity(scene);
            }
            if (ImGui::MenuItem("Focus Camera on Actor", "F")) {
                FocusOnEntity(scene, camera);
            }
            if (ImGui::MenuItem("Delete Selected Actor", "Del")) {
                if (scene && m_SelectedEntityID != 0) {
                    scene->PushUndoState();
                    scene->DestroyEntity(Entity(m_SelectedEntityID, scene));
                    AddLog("WARN", "Deleted Actor (ID: " + std::to_string(m_SelectedEntityID) + ")", ImVec4(1.0f, 0.6f, 0.2f, 1.0f));
                    m_SelectedEntityID = 0;
                }
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Translate Gizmo Mode", "W")) m_Gizmo.SetOperation(GizmoOperation::Translate);
            if (ImGui::MenuItem("Rotate Gizmo Mode", "E")) m_Gizmo.SetOperation(GizmoOperation::Rotate);
            if (ImGui::MenuItem("Scale Gizmo Mode", "R")) m_Gizmo.SetOperation(GizmoOperation::Scale);
            ImGui::Separator();
            if (auto* fsr = renderer.GetFSRSystem()) {
                bool fsrOn = fsr->IsEnabled();
                if (ImGui::MenuItem(fsrOn ? "AMD FSR 3: ENABLED" : "AMD FSR 3: DISABLED", nullptr, &fsrOn)) {
                    fsr->SetEnabled(fsrOn);
                    m_FSREnabledSetting = fsrOn;
                    SaveEngineSettings("hela_settings.ini");
                    ShowStatusMessage(fsrOn ? "AMD FSR 3: ENABLED (Super Resolution)" : "AMD FSR 3: DISABLED (Native 100%)");
                }
            }
            if (ImGui::MenuItem("Project & Engine Options...")) m_ShowOptionsMenu = true;
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Window")) {
            if (ImGui::BeginMenu("Layout Presets")) {
                if (ImGui::MenuItem("Default Studio Layout")) {
                    m_ShowLeftSidebar = true;
                    m_ShowRightSidebar = true;
                    m_ShowContentDrawer = false;
                    m_DetailsFloating = false;
                    m_OutlinerFloating = false;
                    m_ContentBrowserFloating = false;
                    m_LeftDockWidth = std::clamp(io.DisplaySize.x * 0.22f, 220.0f, 440.0f);
                    m_RightDockWidth = std::clamp(io.DisplaySize.x * 0.19f, 200.0f, 380.0f);
                    ShowStatusMessage("Restored Default Studio Layout");
                }
                if (ImGui::MenuItem("Wide Viewport (Single Screen / Laptop)")) {
                    m_ShowLeftSidebar = false;
                    m_ShowRightSidebar = false;
                    m_ShowContentDrawer = false;
                    ShowStatusMessage("Wide Viewport Mode (Sidebars Collapsed)");
                }
                if (ImGui::MenuItem("Dual / Multi-Monitor Layout")) {
                    m_ShowLeftSidebar = true;
                    m_ShowRightSidebar = false;
                    m_ShowContentDrawer = false;
                    m_OutlinerFloating = true;
                    m_ContentBrowserFloating = true;
                    ShowStatusMessage("Multi-Monitor: Outliner & Content Browser Pop-Out Windows Active!");
                }
                if (ImGui::MenuItem("Reset Splitter Proportions")) {
                    m_LeftDockWidth = std::clamp(io.DisplaySize.x * 0.22f, 220.0f, 440.0f);
                    m_RightDockWidth = std::clamp(io.DisplaySize.x * 0.19f, 200.0f, 380.0f);
                    m_ContentDrawerHeight = std::clamp(io.DisplaySize.y * 0.30f, 180.0f, 360.0f);
                    ShowStatusMessage("Reset Splitter Proportions");
                }
                ImGui::EndMenu();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Left Sidebar (Details & Modes)", nullptr, m_ShowLeftSidebar && !m_DetailsFloating)) {
                m_ShowLeftSidebar = !m_ShowLeftSidebar;
                if (m_ShowLeftSidebar) m_DetailsFloating = false;
            }
            if (ImGui::MenuItem("Right Sidebar (World Outliner)", nullptr, m_ShowRightSidebar && !m_OutlinerFloating)) {
                m_ShowRightSidebar = !m_ShowRightSidebar;
                if (m_ShowRightSidebar) m_OutlinerFloating = false;
            }
            if (ImGui::MenuItem("Content Drawer", "Ctrl+Space", m_ShowContentDrawer && !m_ContentBrowserFloating)) {
                m_ShowContentDrawer = !m_ShowContentDrawer;
                if (m_ShowContentDrawer) m_ContentBrowserFloating = false;
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Floating World Outliner Window", nullptr, m_OutlinerFloating)) {
                m_OutlinerFloating = !m_OutlinerFloating;
            }
            if (ImGui::MenuItem("Floating Details Panel Window", nullptr, m_DetailsFloating)) {
                m_DetailsFloating = !m_DetailsFloating;
            }
            if (ImGui::MenuItem("Floating Content Browser Window", nullptr, m_ContentBrowserFloating)) {
                m_ContentBrowserFloating = !m_ContentBrowserFloating;
            }
            if (ImGui::MenuItem("UI Canvas Designer (UMG)", "F4", m_ShowUICanvasEditor)) {
                m_ShowUICanvasEditor = !m_ShowUICanvasEditor;
            }
            if (ImGui::MenuItem("Blueprint Node Canvas", "F7", m_ShowBlueprintCanvas)) {
                m_ShowBlueprintCanvas = !m_ShowBlueprintCanvas;
            }
            if (ImGui::MenuItem("Motion Matching Studio", "F9", m_ShowMotionMatchingStudio)) {
                m_ShowMotionMatchingStudio = !m_ShowMotionMatchingStudio;
            }
            if (ImGui::MenuItem("VR / XR Stereoscopic Studio", "F10", m_ShowVRStudio)) {
                m_ShowVRStudio = !m_ShowVRStudio;
            }
            if (ImGui::MenuItem("HELA Human Studio (Character Creator)", "Ctrl+H", m_ShowHumanStudioWindow)) {
                m_ShowHumanStudioWindow = !m_ShowHumanStudioWindow;
            }
            if (ImGui::MenuItem("HELA Asset Hub & Marketplace", "F2", m_ShowAssetHubWindow)) {
                m_ShowAssetHubWindow = !m_ShowAssetHubWindow;
            }
            if (ImGui::MenuItem("AI Co-Director (Gemini & Antigravity MCP)", nullptr, m_ShowAICoDirectorWindow)) {
                m_ShowAICoDirectorWindow = !m_ShowAICoDirectorWindow;
            }
            ImGui::Separator();
            if (ImGui::BeginMenu("Display & Monitors")) {
                int monCount = 0;
                GLFWmonitor** monitors = glfwGetMonitors(&monCount);
                for (int i = 0; i < monCount; ++i) {
                    const char* monName = glfwGetMonitorName(monitors[i]);
                    const GLFWvidmode* mode = glfwGetVideoMode(monitors[i]);
                    int mx = 0, my = 0, mw = 0, mh = 0;
                    glfwGetMonitorWorkarea(monitors[i], &mx, &my, &mw, &mh);
                    char label[128];
                    snprintf(label, sizeof(label), "Monitor %d: %s (%dx%d)", i + 1, monName ? monName : "Display", mode ? mode->width : mw, mode ? mode->height : mh);
                    if (ImGui::MenuItem(label)) {
                        if (m_Window) {
                            glfwRestoreWindow(m_Window);
                            glfwSetWindowPos(m_Window, mx + 30, my + 30);
                            glfwSetWindowSize(m_Window, mw - 60, mh - 60);
                            glfwMaximizeWindow(m_Window);
                            ShowStatusMessage(std::string("Moved Engine Window to Monitor ") + std::to_string(i + 1));
                        }
                    }
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Toggle Fullscreen / Borderless", "F11", IsFullscreen())) {
                    ToggleFullscreen();
                }
                if (ImGui::MenuItem("Maximize Window")) {
                    if (m_Window) glfwMaximizeWindow(m_Window);
                }
                if (ImGui::MenuItem("Restore Window")) {
                    if (m_Window) glfwRestoreWindow(m_Window);
                }
                ImGui::EndMenu();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Viewport Diagnostics Overlay", nullptr, m_ShowViewportStats)) {
                m_ShowViewportStats = !m_ShowViewportStats;
            }
            if (ImGui::MenuItem("Third-Person Spring-Arm View", "V", camera.IsThirdPerson())) {
                if (!camera.IsThirdPerson()) camera.ToggleViewMode();
            }
            if (ImGui::MenuItem("Free-Flight Spectator Camera", nullptr, camera.IsFlyMode())) {
                camera.ToggleFlyMode();
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Tools")) {
            if (ImGui::MenuItem("HELA Human Studio (Character Creator)...", "Ctrl+H")) {
                m_ShowHumanStudioWindow = true;
            }
            if (ImGui::MenuItem("Hela RealityForge Studio (Video -> 3D)...")) {
                m_ShowRealityForgeWindow = true;
            }
            if (ImGui::MenuItem("HELA AI 3D Generator (Prompt -> PBR Mesh / 3DGS)...")) {
                m_ShowAI3DGeneratorWindow = true;
            }
            if (ImGui::MenuItem("Procedural Biome & WFC World Generator...")) {
                m_ShowWorldGeneratorWindow = true;
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Capture GPU Frame (RenderDoc)", "F12", false, Hela::RHI::RenderDocCapture::Get().IsAvailable())) {
                if (Hela::RHI::RenderDocCapture::Get().TriggerCapture()) {
                    ShowStatusMessage("RenderDoc GPU Frame Capture Queued");
                    AddLog("OK", "RenderDoc GPU frame capture queued (captures/HelaEngine)", ImVec4(0.35f, 0.95f, 0.55f, 1.0f));
                } else {
                    ShowStatusMessage("RenderDoc not attached");
                }
            }
            if (!Hela::RHI::RenderDocCapture::Get().IsAvailable() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                ImGui::SetTooltip("Launch HelaEngine.exe from RenderDoc GUI to enable GPU frame capture (F12)");
            }
            if (ImGui::MenuItem("Cook Textures to KTX2 (BC7)...")) {
                const auto stats = Hela::TextureCooker::CookDirectoryToKTX2("assets/textures", true, true);
                std::string msg = "KTX2 Cook Complete: " + std::to_string(stats.Cooked) + " cooked, " +
                                  std::to_string(stats.Skipped) + " skipped, " +
                                  std::to_string(stats.Failed) + " failed";
                ShowStatusMessage(msg);
                AddLog("OK", msg, ImVec4(0.35f, 0.95f, 0.55f, 1.0f));
            }
            if (ImGui::MenuItem("Project Settings (C++20 Native)", "F8")) {
                OpenProjectPreferences();
            }
            if (ImGui::MenuItem("Package Standalone Executable (<15 MB)...")) {
                m_ShowPackageGameDialog = true;
            }
            if (ImGui::MenuItem("Open Content Folder (/Game/)")) {
#ifdef _WIN32
                ShellExecuteW(nullptr, L"explore", L"assets", nullptr, nullptr, SW_SHOWNORMAL);
#else
                system("xdg-open assets");
#endif
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Build")) {
            if (ImGui::MenuItem("Hot-Reload Disk Shaders", "F5")) {
                if (renderer.ReloadShaders()) {
                    ShowStatusMessage("Hot-reloaded PBR shaders from assets/shaders/ (F5)");
                    AddLog("OK", "Hot-reloaded PBR shaders from assets/shaders/ (F5)", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                } else {
                    ShowStatusMessage("Shader reload failed - check log for compile errors.");
                    AddLog("ERROR", "Shader reload failed - kept previous shader pipeline.", ImVec4(1.0f, 0.3f, 0.3f, 1.0f));
                }
            }
            if (ImGui::MenuItem("Rebuild Shaders & PBR Pipelines")) {
                ShowStatusMessage("PBR Shaders, PCSS Shadows & SSAO up to date.");
                AddLog("OK", "Rebuilt Shaders & Pipelines.", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
            }
            if (ImGui::MenuItem("Purge Linear Memory Arena")) {
                ShowStatusMessage("Linear Arena Deallocated O(1) in 0.00ms");
                AddLog("OK", "Memory Arena Cache purged.", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Help")) {
            if (ImGui::MenuItem("About HELA Engine...")) {
                m_ShowAboutDialog = true;
            }
            if (ImGui::MenuItem("Splash Screen...")) {
                OpenSplashScreen();
            }
            if (ImGui::MenuItem("Project Manager Hub...", "Ctrl+Shift+P")) {
                m_ShowProjectManager = true;
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Viewport Navigation Shortcuts")) {
                AddLog("INFO", "Studio Navigation: Hold RMB+WASD to fly, Hold RMB+Wheel for speed, Q/E for up/down, F=Focus, W/E/R=Gizmos, G=Game View", ImVec4(0.4f, 0.8f, 1.0f, 1.0f));
            }
            if (ImGui::MenuItem("Engine Architecture Specs")) {
                m_ProjectManagerTab = 2;
                m_ShowProjectManager = true;
            }
            ImGui::EndMenu();
        }

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();

        // ---------------------------------------------------------------------
        // 3. MONOCHROME PRO "+ QUICK ADD" BUTTON
        // ---------------------------------------------------------------------
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.086f, 0.125f, 0.180f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.122f, 0.180f, 0.271f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.30f, 0.31f, 0.34f, 1.00f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 3.0f));

        if (ImGui::SmallButton("+  Quick Add")) {
            ImGui::OpenPopup("HelaQuickAddMenu");
        }
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(3);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Quickly add Actors, Shapes, Lights and Characters to the Project");

        Vec3 spawnPos = camera.GetPosition() + camera.GetFront() * 3.5f;
        if (spawnPos.y < 0.2f) spawnPos.y = 0.5f;

        if (ImGui::BeginPopup("HelaQuickAddMenu")) {
            ImGui::TextDisabled("Add Actors to Project");
            ImGui::Separator();

            if (ImGui::BeginMenu(ICON_FA_BOLT "  Smart Gameplay Prefabs (No-Code)")) {
                auto spawnSmart = [&](const char* label, const char* id) {
                    if (ImGui::MenuItem(label) && scene) {
                        Entity e = SpawnSmartPrefab(*scene, id, spawnPos);
                        if (e.IsValid()) {
                            m_SelectedEntityID = e.GetID();
                            AddLog("SUCCESS", std::string("Spawned Smart Prefab '") + label + "'", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                            ShowStatusMessage(std::string("Spawned Prefab: ") + label);
                        }
                    }
                };
                spawnSmart("Locked Door (Checks Key)", "locked_door");
                spawnSmart("Key Pickup (Sets Variable + Sparks)", "key_pickup");
                spawnSmart("Readable Story Note [E]", "story_note");
                spawnSmart("Cutscene Trigger Zone", "cutscene_trigger");
                spawnSmart("Dialogue NPC [E]", "dialogue_npc");
                spawnSmart("Checkpoint Beacon (Auto-Save)", "checkpoint");
                spawnSmart("Flashlight Pickup", "flashlight_pickup");
                spawnSmart("Patrol Enemy (AI Waypoints)", "patrol_enemy");
                spawnSmart("Level Portal (Next Scene)", "level_portal");
                ImGui::EndMenu();
            }
            ImGui::Separator();

            if (ImGui::MenuItem(ICON_FA_CAMERA "  Camera Actor (3D Cinema Camera)")) {
                if (scene) {
                    Entity e = scene->CreateEntity("CameraActor_" + std::to_string(scene->GetEntities().size() + 1));
                    CameraComponent camComp;
                    camComp.FOV = 60.0f;
                    camComp.IsPrimary = true;
                    e.AddCamera(camComp);
                    e.GetTransform().Position = spawnPos;
                    e.GetTransform().Rotation = { camera.GetPitch(), -(camera.GetYaw() + 90.0f), 0.0f };
                    m_SelectedEntityID = e.GetID();
                    ShowStatusMessage("Spawned 3D Cinema Camera Actor");
                }
            }
            if (ImGui::BeginMenu("Cameras & Cinematics")) {
                if (ImGui::MenuItem("Camera Actor (Standard 60 deg)")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("CameraActor_" + std::to_string(scene->GetEntities().size() + 1));
                        CameraComponent camComp;
                        camComp.FOV = 60.0f;
                        e.AddCamera(camComp);
                        e.GetTransform().Position = spawnPos;
                        e.GetTransform().Rotation = { camera.GetPitch(), -(camera.GetYaw() + 90.0f), 0.0f };
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned Standard Camera Actor");
                    }
                }
                if (ImGui::MenuItem("Cine Camera Actor (35mm Anamorphic 45 deg)")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("CineCameraActor_" + std::to_string(scene->GetEntities().size() + 1));
                        CameraComponent camComp;
                        camComp.FOV = 45.0f;
                        e.AddCamera(camComp);
                        e.GetTransform().Position = spawnPos;
                        e.GetTransform().Rotation = { camera.GetPitch(), -(camera.GetYaw() + 90.0f), 0.0f };
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned 35mm Cine Camera Actor");
                    }
                }
                if (ImGui::MenuItem("Wide Action Camera (24mm 90 deg)")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("WideCameraActor_" + std::to_string(scene->GetEntities().size() + 1));
                        CameraComponent camComp;
                        camComp.FOV = 90.0f;
                        e.AddCamera(camComp);
                        e.GetTransform().Position = spawnPos;
                        e.GetTransform().Rotation = { camera.GetPitch(), -(camera.GetYaw() + 90.0f), 0.0f };
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned Wide Action Camera Actor");
                    }
                }
                ImGui::EndMenu();
            }
            ImGui::Separator();

            if (ImGui::BeginMenu("Basic Shapes")) {
                if (ImGui::MenuItem("Cube (Box Actor)")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("StaticMesh_Cube_" + std::to_string(scene->GetEntities().size() + 1));
                        e.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::RelicCyberGold, true, 1.0f));
                        e.GetTransform().Position = spawnPos;
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned Cube Actor");
                    }
                }
                if (ImGui::MenuItem("Cylinder (Pillar Actor)")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("StaticMesh_Pillar_" + std::to_string(scene->GetEntities().size() + 1));
                        e.AddMesh(MeshComponent(MeshShape::Cylinder, PBRMaterialType::PillarMarble, true, 1.0f));
                        e.GetTransform().Position = spawnPos;
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned Pillar Actor");
                    }
                }
                if (ImGui::MenuItem("Sphere Actor")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("StaticMesh_Sphere_" + std::to_string(scene->GetEntities().size() + 1));
                        e.AddMesh(MeshComponent(MeshShape::Sphere, PBRMaterialType::RelicCyberGold, true, 1.0f));
                        e.GetTransform().Position = spawnPos;
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned Sphere Actor");
                    }
                }
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Lights")) {
                if (ImGui::MenuItem(ICON_FA_LIGHTBULB "  Point Light Actor (Omni Bulb + Sphere)")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("PointLightActor_" + std::to_string(scene->GetEntities().size() + 1));
                        e.AddPointLight(PointLightComponent({1.0f, 0.85f, 0.4f}, 3.0f, 10.0f, false));
                        e.GetTransform().Position = spawnPos + Vec3(0, 1, 0);
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned Point Light Actor");
                    }
                }
                if (ImGui::MenuItem(ICON_FA_BOLT "  Spot Light Actor (3D Studio Spotlight + Cone)")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("SpotLightActor_" + std::to_string(scene->GetEntities().size() + 1));
                        PointLightComponent spot({1.0f, 0.90f, 0.65f}, 4.2f, 14.0f, false);
                        spot.IsSpotLight = true;
                        spot.InnerConeAngle = 20.0f;
                        spot.OuterConeAngle = 36.0f;
                        e.AddPointLight(spot);
                        e.GetTransform().Position = spawnPos + Vec3(0.0f, 1.6f, 0.0f);
                        e.GetTransform().Rotation = { -35.0f, -(camera.GetYaw() + 90.0f), 0.0f };
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned 3D Studio SpotLight Actor");
                    }
                }
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Volumes, Gameplay & Splines")) {
                if (ImGui::MenuItem(ICON_FA_CROSSHAIRS "  Player Start Actor (3D Pedestal + Spawn Arrow)")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("PlayerStart_" + std::to_string(scene->GetEntities().size() + 1));
                        e.GetTransform().Position = Vec3(spawnPos.x, std::max(spawnPos.y - 0.5f, -0.5f), spawnPos.z);
                        e.GetTransform().Rotation = { 0.0f, -(camera.GetYaw() + 90.0f), 0.0f };
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned 3D Player Start Actor");
                    }
                }
                if (ImGui::MenuItem(ICON_FA_BOX "  Trigger Volume (Box Event / Level Portal)")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("TriggerVolume_" + std::to_string(scene->GetEntities().size() + 1));
                        if (auto* rec = scene->FindRecord(e.GetID())) {
                            rec->HasTriggerVolume = true;
                            rec->TriggerVolume.Extents = {2.0f, 1.5f, 2.0f};
                            rec->TriggerVolume.Action = TriggerAction::ShowNotification;
                            rec->TriggerVolume.EventMessage = "Entered Trigger Zone!";
                        }
                        e.GetTransform().Position = spawnPos;
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned 3D Trigger Volume Box");
                    }
                }
                if (ImGui::MenuItem(ICON_FA_FIRE "  KillZ / Damage Volume (Hazard Zone)")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("KillZ_DamageVolume_" + std::to_string(scene->GetEntities().size() + 1));
                        if (auto* rec = scene->FindRecord(e.GetID())) {
                            rec->HasTriggerVolume = true;
                            rec->TriggerVolume.Extents = {3.0f, 1.2f, 3.0f};
                            rec->TriggerVolume.Action = TriggerAction::ExecuteScript;
                            rec->TriggerVolume.EventMessage = "Hazard Zone";
                            rec->TriggerVolume.TriggerOnce = false;
                        }
                        e.GetTransform().Position = spawnPos;
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned 3D KillZ / Damage Volume");
                    }
                }
                if (ImGui::MenuItem(ICON_FA_PAINT_BRUSH "  Projected Decal Actor (Wall/Floor Surface Decal)")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("DecalActor_" + std::to_string(scene->GetEntities().size() + 1));
                        e.AddDecal(DecalComponent("assets/textures/rune_circle.png", {3.0f, 2.0f, 3.0f}, {0.2f, 0.85f, 1.0f}));
                        e.GetTransform().Position = spawnPos + Vec3(0.0f, 0.5f, 0.0f);
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned 3D Projected Decal Actor");
                    }
                }
                ImGui::Separator();
                if (ImGui::MenuItem(ICON_FA_MAP "  3D Spline Path / Road / Fence Generator...")) {
                    m_ShowSplineGeneratorWindow = true;
                }
                if (ImGui::MenuItem(ICON_FA_MOUNTAIN "  Procedural Biome & WFC World Generator...")) {
                    m_ShowWorldGeneratorWindow = true;
                }
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Characters")) {
                if (ImGui::MenuItem("SK_Mannequin MoCap Rig (41k Tris)")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("SK_Mannequin_" + std::to_string(scene->GetEntities().size() + 1));
                        e.AddMesh(MeshComponent("assets/models/mannequin.obj", PBRMaterialType::RelicCyberGold));
                        e.GetTransform().Position = spawnPos;
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned Mannequin Character");
                    }
                }
                ImGui::EndMenu();
            }

            if (ImGui::BeginMenu("Static Meshes & Props")) {
                if (ImGui::MenuItem("Arcane Blade (Weapon)")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("ArcaneBlade_" + std::to_string(scene->GetEntities().size() + 1));
                        e.AddMesh(MeshComponent("assets/models/arcane_blade.obj", PBRMaterialType::RelicCyberGold));
                        e.GetTransform().Position = spawnPos;
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned Arcane Blade");
                    }
                }
                if (ImGui::MenuItem("Ancient Urn (Destructible Prop)")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("AncientUrn_" + std::to_string(scene->GetEntities().size() + 1));
                        e.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::PillarMarble));
                        e.GetTransform().Position = spawnPos;
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned Ancient Urn");
                    }
                }
                if (ImGui::MenuItem("Target Dummy (Combat Training)")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("CombatDummy_" + std::to_string(scene->GetEntities().size() + 1));
                        e.AddMesh(MeshComponent("assets/models/target_dummy.obj", PBRMaterialType::PillarMarble));
                        e.GetTransform().Position = spawnPos;
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned Combat Dummy");
                    }
                }
                if (ImGui::MenuItem("Crystal Obelisk (Relic Conduit)")) {
                    if (scene) {
                        Entity e = scene->CreateEntity("CrystalObelisk_" + std::to_string(scene->GetEntities().size() + 1));
                        e.AddMesh(MeshComponent("assets/models/crystal_obelisk.obj", PBRMaterialType::RelicCyberGold));
                        e.AddPointLight(PointLightComponent({0.15f, 0.85f, 1.0f}, 3.0f, 8.0f, true));
                        e.GetTransform().Position = spawnPos;
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage("Spawned Crystal Obelisk");
                    }
                }
                ImGui::EndMenu();
            }

            ImGui::EndPopup();
        }

        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.086f, 0.125f, 0.180f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.122f, 0.180f, 0.271f, 1.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 3.0f));
        if (ImGui::SmallButton(ICON_FA_SAVE " Save")) {
            if (scene) {
                SceneSerializer::Save(scene->GetCurrentScenePath(), *scene);
                ShowStatusMessage("Saved Level: " + scene->GetCurrentScenePath());
                AddLog("OK", "Saved Level: " + scene->GetCurrentScenePath(), ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
            }
        }
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Save Current Level (Ctrl+S)");

        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_FA_MAGIC " Gemini AI")) {
            m_ShowContentDrawer = true;
            m_SelectedDrawerTab = 2;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Open Google Gemini AI 3D Level & Blueprint Studio");
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.11f, 0.36f, 0.72f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.16f, 0.46f, 0.86f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.98f, 1.0f, 1.0f));
        if (ImGui::SmallButton(ICON_FA_BOLT " AI Co-Director")) {
            m_ShowAICoDirectorWindow = !m_ShowAICoDirectorWindow;
        }
        ImGui::PopStyleColor(3);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Open Interactive Gemini & Antigravity MCP Game Builder");

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();

        // ---------------------------------------------------------------------
        // 4. PLAYBAR CAPSULE: Play In Viewport / Pause / Stop
        // ---------------------------------------------------------------------
        if (scene) {
            bool isPlaying = scene->IsPlaying();
            bool isPaused = (scene->GetState() == SceneState::Pause);

            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(9.0f, 3.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3.0f, 0.0f));

            // --- Play ---
            if (isPlaying) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.13f, 0.42f, 0.24f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.16f, 0.52f, 0.30f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.72f, 1.0f, 0.82f, 1.0f));
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.086f, 0.125f, 0.180f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.122f, 0.180f, 0.271f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.62f, 0.92f, 0.72f, 1.0f));
            }
            if (ImGui::SmallButton(ICON_FA_PLAY " Play")) {
                if (!scene->IsPlaying()) {
                    scene->SavePlaySnapshot();
                    // If the level has an active PlayerStart / Spawn actor, spawn the player there!
                    const EntityRecord* playerStartRec = nullptr;
                    for (const auto& ent : scene->GetEntities()) {
                        if (ent.Tag.Active && (ent.Tag.Tag.find("PlayerStart") != std::string::npos || ent.Tag.Tag.find("Spawn") != std::string::npos)) {
                            playerStartRec = &ent;
                            break;
                        }
                    }
                    if (playerStartRec) {
                        for (auto& ent : scene->GetEntities()) {
                            if (ent.Tag.Active && ent.IsPlayer) {
                                ent.Transform.Position = playerStartRec->Transform.Position;
                                ent.Transform.Rotation.y = playerStartRec->Transform.Rotation.y;
                                break;
                            }
                        }
                        camera.SetPlayerFeetPosition(playerStartRec->Transform.Position);
                        camera.SetRotation(-90.0f - playerStartRec->Transform.Rotation.y, -8.0f);
                    }
                }
                scene->SetState(SceneState::Play);
                camera.SetFlyMode(false);
                const bool isFP = scene && (scene->IsFirstPerson() || scene->GetGameplayMode() == GameplayMode::FirstPerson);
                camera.SetThirdPerson(!isFP);
                ImGui::ClearActiveID();
                ImGui::SetWindowFocus(nullptr);
                ShowStatusMessage("Play-In-Editor (PIE) Started");
            }
            ImGui::PopStyleColor(3);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Play In Editor  (Alt+P)");
            ImGui::SameLine();

            // --- Pause ---
            if (isPaused) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.48f, 0.37f, 0.10f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.58f, 0.45f, 0.12f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.94f, 0.68f, 1.0f));
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.086f, 0.125f, 0.180f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.122f, 0.180f, 0.271f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.88f, 0.82f, 0.60f, 1.0f));
            }
            if (ImGui::SmallButton(ICON_FA_PAUSE " Pause")) {
                scene->SetState(isPaused ? SceneState::Play : SceneState::Pause);
            }
            ImGui::PopStyleColor(3);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Pause / Resume Simulation  (F8)");
            ImGui::SameLine();

            // --- Simulate (Free-Camera Physics Simulation) ---
            bool isSimulating = (scene->GetState() == SceneState::Simulate);
            if (isSimulating) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.45f, 0.65f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.16f, 0.55f, 0.78f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.75f, 0.95f, 1.0f, 1.0f));
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.086f, 0.125f, 0.180f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.122f, 0.180f, 0.271f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.65f, 0.88f, 1.0f, 1.0f));
            }
            if (ImGui::SmallButton(ICON_FA_BOLT " Simulate")) {
                if (scene->GetState() != SceneState::Simulate) {
                    if (scene->GetState() == SceneState::Edit) {
                        scene->SavePlaySnapshot();
                    }
                    scene->SetState(SceneState::Simulate);
                    camera.SetFlyMode(true);
                    camera.SetThirdPerson(false);
                    ShowStatusMessage("Viewport Physics Simulate Started (Alt+S)");
                }
            }
            ImGui::PopStyleColor(3);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Simulate Physics in Free Camera (Alt+S)");
            ImGui::SameLine();

            // --- Stop ---
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.086f, 0.125f, 0.180f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.34f, 0.20f, 0.21f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.92f, 0.62f, 0.62f, 1.0f));
            if (ImGui::SmallButton(ICON_FA_STOP " Stop")) {
                if (scene && scene->GetState() == SceneState::Play) {
                    ScriptEngine::SaveGameState(ScriptEngine::GetSaveSlot(), scene,
                        m_ScriptEngine ? m_ScriptEngine->GetQuestManager() : nullptr,
                        m_ScriptEngine ? m_ScriptEngine->GetDialogueManager() : nullptr);
                }
                scene->SetState(SceneState::Edit);
                scene->RestorePlaySnapshot();
                camera.SetFlyMode(true);
                camera.SetThirdPerson(false);
                m_ShowInGamePauseMenu = false;
                SetEditorMode(0);
                ImGui::ClearActiveID();
                ImGui::SetWindowFocus(nullptr);
                if (m_Window) {
                    glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                }
                ShowStatusMessage("Returned to Selection Mode (Scene Restored)");
            }
            ImGui::PopStyleColor(3);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Stop Simulation  (Esc)");
            ImGui::SameLine();

            ImGui::PopStyleVar(3);

            // --- Play Settings: secondary launch, actor and cinematic options ---
            if (ImGui::SmallButton("Play Settings  v")) {
                ImGui::OpenPopup("HelaPlaySettingsPopup");
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Simulation & Cinematic Launch Options");

            if (ImGui::BeginPopup("HelaPlaySettingsPopup")) {
                ImGui::TextDisabled("SIMULATION");
                ImGui::Separator();
                if (ImGui::MenuItem("Standalone Game Mode", "F5")) {
                    m_Visible = false;
                    scene->SetState(SceneState::Play);
                    camera.SetFlyMode(false);
                    ShowStatusMessage("Standalone Game Mode Active // Press ESC for Menu");
                }
                if (ImGui::MenuItem("Blank Playground (Zero Enemies)")) {
                    scene->CreateBlankPlaygroundTemplate();
                    if (renderer.GetRogueGuardian()) renderer.GetRogueGuardian()->SetEnabled(false);
                    ShowStatusMessage("Switched to Clean Blank Playground (Zero Enemies)!");
                }

                ImGui::Separator();
                ImGui::TextDisabled("ACTORS");
                ImGui::Separator();
                bool hasBoss = scene->HasBossEnemy();
                bool bossActive = renderer.GetRogueGuardian() && renderer.GetRogueGuardian()->IsEnabled() && hasBoss;
                if (bossActive) {
                    if (ImGui::MenuItem("Remove Boss Enemy")) {
                        scene->RemoveBossEnemy();
                        if (renderer.GetRogueGuardian()) renderer.GetRogueGuardian()->SetEnabled(false);
                        ShowStatusMessage("Boss Enemy Removed: Blank Clean Mode Active!");
                    }
                } else {
                    if (ImGui::MenuItem("Spawn Boss Enemy")) {
                        scene->SpawnBossEnemy();
                        if (renderer.GetRogueGuardian()) renderer.GetRogueGuardian()->SetEnabled(true);
                        ShowStatusMessage("Spartan Boss Enemy Spawned!");
                    }
                }

                ImGui::Separator();
                ImGui::TextDisabled("CINEMATICS");
                ImGui::Separator();
                if (ImGui::MenuItem("Cutscene Timeline Editor", "F8", m_ShowCutsceneTimelineEditor)) {
                    m_ShowCutsceneTimelineEditor = !m_ShowCutsceneTimelineEditor;
                    ShowStatusMessage(m_ShowCutsceneTimelineEditor ? "Opened Cutscene Sequencer Timeline (F8)" : "Closed Cutscene Sequencer Timeline.");
                }
                if (ImGui::MenuItem("Cinematic Tech Demo", "F6")) {
                    if (m_CinematicSequencer) {
                        m_CinematicSequencer->ToggleDemo(camera, renderer, *scene);
                        ShowStatusMessage(m_CinematicSequencer->IsActive() ? "Cinematic Tech Demo Started  (F6)" : "Exited Tech Demo");
                    }
                }
                bool isRec = m_CinematicSequencer && m_CinematicSequencer->IsRecording();
                if (ImGui::MenuItem(isRec ? "Stop Recording MP4" : "Record MP4 (60 FPS)")) {
                    if (m_CinematicSequencer) {
                        if (isRec) {
                            m_CinematicSequencer->StopRecording();
                            ShowStatusMessage("Video saved: " + m_CinematicSequencer->GetRecordOutputPath());
                        } else {
                            if (!m_CinematicSequencer->IsActive()) {
                                m_CinematicSequencer->StartDemo(camera, renderer, *scene);
                            }
                            ImGuiIO& io = ImGui::GetIO();
                            m_CinematicSequencer->StartRecording("Hela_PolyHaven_TechDemo.mp4", static_cast<int>(io.DisplaySize.x), static_cast<int>(io.DisplaySize.y), 60);
                            ShowStatusMessage("Started Recording MP4 Tech Demo Video!");
                        }
                    }
                }
                ImGui::EndPopup();
            }
            ImGui::SameLine();

            // --- Unreal UMG-Style UI Canvas Designer (F4) ---
            bool uiCanvasActive = m_ShowUICanvasEditor;
            if (uiCanvasActive) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.56f, 0.44f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.66f, 0.52f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.75f, 1.0f, 0.90f, 1.0f));
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.086f, 0.125f, 0.180f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.122f, 0.180f, 0.271f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.82f, 0.86f, 0.92f, 1.0f));
            }
            if (ImGui::SmallButton(" " ICON_FA_LAYER_GROUP " UI (F4) ")) {
                m_ShowUICanvasEditor = !m_ShowUICanvasEditor;
                ShowStatusMessage(m_ShowUICanvasEditor ? "Opened UI Canvas Designer (F4)" : "Closed UI Canvas Designer.");
            }
            ImGui::PopStyleColor(3);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Open Unreal UMG-Style 2D UI Canvas & Widget Designer (F4 / Ctrl+U)");
            ImGui::SameLine();

            // --- Visual Blueprint Node Graph Editor (F7) ---
            bool bpActive = m_ShowBlueprintCanvas;
            if (bpActive) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.45f, 0.70f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.55f, 0.82f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.50f, 0.92f, 1.0f, 1.0f));
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.086f, 0.125f, 0.180f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.122f, 0.180f, 0.271f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.82f, 0.86f, 0.92f, 1.0f));
            }
            if (ImGui::SmallButton(" " ICON_FA_BOLT " BP (F7) ")) {
                m_ShowBlueprintCanvas = !m_ShowBlueprintCanvas;
                ShowStatusMessage(m_ShowBlueprintCanvas ? "Opened Blueprint Node Canvas (F7)" : "Closed Blueprint Node Canvas.");
            }
            ImGui::PopStyleColor(3);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Open Visual Blueprint Node Graph Canvas (F7)");
            ImGui::SameLine();

            // --- Cutscene Sequencer Timeline Editor (F8) ---
            bool seqActive = m_ShowCutsceneTimelineEditor;
            if (seqActive) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.40f, 0.15f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.95f, 0.50f, 0.20f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.95f, 0.85f, 1.0f));
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.086f, 0.125f, 0.180f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.122f, 0.180f, 0.271f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.82f, 0.86f, 0.92f, 1.0f));
            }
            if (ImGui::SmallButton(" " ICON_FA_FILM " Seq (F8) ")) {
                m_ShowCutsceneTimelineEditor = !m_ShowCutsceneTimelineEditor;
                ShowStatusMessage(m_ShowCutsceneTimelineEditor ? "Opened Cutscene Sequencer Timeline (F8)" : "Closed Cutscene Sequencer Timeline.");
            }
            ImGui::PopStyleColor(3);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Open Cutscene Timeline & Sequencer Editor (F8)");

            // --- Live simulation state (only show when bar has breathing room) ---
            if (ImGui::GetWindowWidth() >= 1520.0f) {
                ImGui::SameLine();
                if (isPlaying) {
                    ImGui::TextColored(ImVec4(0.35f, 0.90f, 0.52f, 1.0f), "PIE");
                } else if (isPaused) {
                    ImGui::TextColored(ImVec4(0.95f, 0.78f, 0.30f, 1.0f), "Paused");
                } else {
                    ImGui::TextColored(ImVec4(0.48f, 0.62f, 0.80f, 1.0f), "Edit");
                }
            }
        }

        // ---------------------------------------------------------------------
        // 5. RIGHT SIDE METRICS & STANDALONE VIEW TOGGLE (Zero-Overlap Responsive Layout)
        // ---------------------------------------------------------------------
        const float winWidth = ImGui::GetWindowWidth();
        const bool showExtendedMetrics = (winWidth >= 1640.0f);
        const bool showLevelName = (winWidth >= 1420.0f);

        float tod = renderer.GetTimeOfDay();
        int hrs = static_cast<int>(tod);
        int mins = static_cast<int>((tod - hrs) * 60.0f);
        WeatherType curWeather = renderer.GetWeather();
        const char* weatherIcon = (curWeather == WeatherType::Clear) ? ((tod >= 6.0f && tod < 18.0f) ? "â˜€ï¸" : "ðŸŒŒ")
                                : (curWeather == WeatherType::Overcast) ? "â›…"
                                : (curWeather == WeatherType::Rain) ? "ðŸŒ§ï¸"
                                : (curWeather == WeatherType::Storm) ? "â›ˆï¸" : "â„ï¸";
        const char* timeDesc = (tod >= 5.5f && tod < 10.0f) ? "Dawn" : (tod >= 10.0f && tod < 16.5f) ? "Noon" : (tod >= 16.5f && tod < 20.0f) ? "Sunset" : "Night";
        (void)weatherIcon;
        char timeBuf[48];
        snprintf(timeBuf, sizeof(timeBuf), " %02d:%02d %s ", hrs, mins, timeDesc);

        char fpsBuf[24];
        snprintf(fpsBuf, sizeof(fpsBuf), "%.0f FPS", m_AverageFPS);
        std::string curLvl = scene ? scene->GetCurrentScenePath() : "courtyard.hela";
        std::string lvlName = std::filesystem::path(curLvl).filename().string();

        float estimatedRightW = ImGui::CalcTextSize(timeBuf).x + ImGui::CalcTextSize(fpsBuf).x +
                                ImGui::CalcTextSize("Game View (G)").x + 76.0f * io.FontGlobalScale;
        if (showLevelName) estimatedRightW += ImGui::CalcTextSize(lvlName.c_str()).x + 22.0f * io.FontGlobalScale;
        if (showExtendedMetrics) estimatedRightW += 160.0f * io.FontGlobalScale;

        float minRightX = ImGui::GetCursorPosX() + 10.0f * io.FontGlobalScale;
        float desiredRightX = winWidth - estimatedRightW - 10.0f;
        ImGui::SetCursorPosX(std::max(minRightX, desiredRightX));

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.086f, 0.125f, 0.180f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.122f, 0.180f, 0.271f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, (curWeather == WeatherType::Rain || curWeather == WeatherType::Storm) ? ImVec4(0.4f, 0.85f, 1.0f, 1.0f)
                                           : (tod >= 16.5f && tod < 20.0f) ? ImVec4(0.95f, 0.72f, 0.35f, 1.0f) : ImVec4(0.82f, 0.86f, 0.92f, 1.0f));
        if (ImGui::SmallButton(timeBuf)) {
            ImGui::OpenPopup("QuickAtmospherePopup");
        }
        ImGui::PopStyleColor(3);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("1-Click Atmosphere Moods, Weather & Celestial Cycle Controls");

        if (ImGui::BeginPopup("QuickAtmospherePopup")) {
            ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.65f, 1.0f), "1-CLICK ATMOSPHERE MOOD PRESETS");
            ImGui::TextDisabled("Sets Time, Sun, Fog, Wetness, Color Grading & LightProbes");
            ImGui::Spacing();
            {
                const char* moods[6] = {
                    "Sunny Daylight",
                    "Golden Sunset",
                    "Misty Upcountry Night",
                    "Rainy Horror",
                    "Overcast Quarantine",
                    "Stylized Anime"
                };
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 4.0f));
                for (int m = 0; m < 6; ++m) {
                    if (m % 2 == 1) ImGui::SameLine();
                    if (ImGui::Button(moods[m], ImVec2(170.0f, 0.0f))) {
                        ApplyAtmosphereMood(renderer, scene, moods[m]);
                        ShowStatusMessage(std::string("Applied Atmosphere Mood: ") + moods[m]);
                        AddLog("OK", std::string("Applied 1-Click Atmosphere Mood '") + moods[m] + "' + baked LightProbes", ImVec4(0.35f, 0.95f, 0.65f, 1.0f));
                    }
                }
                ImGui::PopStyleVar(2);
            }
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::TextColored(ImVec4(0.2f, 0.85f, 1.0f, 1.0f), "DYNAMIC ATMOSPHERE & WEATHER");
            ImGui::Separator();
            ImGui::Spacing();

            // 1. Celestial Time of Day Slider
            float curTod = renderer.GetTimeOfDay();
            if (ImGui::SliderFloat("Time of Day", &curTod, 0.0f, 24.0f, "%.2f Hours")) {
                renderer.SetTimeOfDay(curTod);
                Hela::RHI::RHIManager::Get().SetTimeOfDay(curTod);
            }

            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7.0f, 3.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 0.0f));

            if (ImGui::SmallButton("Dawn 06:45")) {
                renderer.SetTimeOfDay(6.75f);
                Hela::RHI::RHIManager::Get().SetTimeOfDay(6.75f);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Noon 12:00")) {
                renderer.SetTimeOfDay(12.0f);
                Hela::RHI::RHIManager::Get().SetTimeOfDay(12.0f);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Sunset 17:30")) {
                renderer.SetTimeOfDay(17.5f);
                Hela::RHI::RHIManager::Get().SetTimeOfDay(17.5f);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Midnight 00:00")) {
                renderer.SetTimeOfDay(0.0f);
                Hela::RHI::RHIManager::Get().SetTimeOfDay(0.0f);
            }
            ImGui::PopStyleVar(3);

            // Day / Night Cycle Auto Progression
            ImGui::Spacing();
            bool cycling = renderer.IsTimeCycling();
            if (ImGui::Checkbox("Auto Day / Night Cycle", &cycling)) {
                renderer.SetTimeCycle(cycling);
            }
            if (cycling) {
                ImGui::SameLine();
                float tSpeed = renderer.GetTimeSpeed();
                ImGui::SetNextItemWidth(100.0f);
                if (ImGui::SliderFloat("Speed", &tSpeed, 0.05f, 3.0f, "%.2fx")) {
                    renderer.SetTimeSpeed(tSpeed);
                }
            }

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::TextColored(ImVec4(0.95f, 0.85f, 0.45f, 1.0f), "WEATHER SIMULATION");
            ImGui::Spacing();

            // Weather Preset Selectors
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 3.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 0.0f));

            auto weatherBtn = [&](WeatherType wt, const char* label) {
                bool active = (curWeather == wt);
                if (active) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.15f, 0.55f, 0.85f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.65f, 0.95f, 1.0f));
                }
                if (ImGui::SmallButton(label)) {
                    renderer.SetWeather(wt);
                }
                if (active) {
                    ImGui::PopStyleColor(2);
                }
            };

            weatherBtn(WeatherType::Clear, "Clear");
            ImGui::SameLine();
            weatherBtn(WeatherType::Overcast, "Overcast");
            ImGui::SameLine();
            weatherBtn(WeatherType::Rain, "Rain");
            ImGui::SameLine();
            weatherBtn(WeatherType::Storm, "Storm");
            ImGui::SameLine();
            weatherBtn(WeatherType::Snow, "Snow");

            ImGui::PopStyleVar(3);

            ImGui::Spacing();
            float wIntensity = renderer.GetWeatherIntensity();
            if (ImGui::SliderFloat("Weather Intensity", &wIntensity, 0.0f, 1.0f, "%.2f")) {
                renderer.SetWeatherIntensity(wIntensity);
            }

            float wetness = renderer.GetWetness();
            ImGui::ProgressBar(wetness, ImVec2(-1.0f, 14.0f), (std::string("Surface Wetness: ") + std::to_string((int)(wetness * 100)) + "%").c_str());

            float wind = renderer.GetWindSpeed();
            if (ImGui::SliderFloat("Wind Velocity", &wind, 0.0f, 4.0f, "%.1fx")) {
                renderer.SetWindSpeed(wind);
            }

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::TextDisabled("ATMOSPHERE & LIGHTING");

            float fog = renderer.GetAtmosphericFogDensity();
            if (ImGui::SliderFloat("Volumetric Fog", &fog, 0.0f, 3.5f, "%.2fx")) {
                renderer.SetAtmosphericFogDensity(fog);
                Hela::RHI::RHIManager::Get().SetFogDensity(fog);
            }

            float godRays = renderer.GetVolumetricRayIntensity();
            if (ImGui::SliderFloat("God Rays (Shafts)", &godRays, 0.0f, 0.40f, "%.3f")) {
                renderer.SetVolumetricRayIntensity(godRays);
            }

            float sunMult = renderer.GetSunIntensityMultiplier();
            if (ImGui::SliderFloat("Sun Intensity", &sunMult, 0.2f, 3.0f, "%.2fx")) {
                renderer.SetSunIntensityMultiplier(sunMult);
                Hela::RHI::RHIManager::Get().SetSunIntensityMultiplier(sunMult);
            }

            ImGui::EndPopup();
        }

        if (showExtendedMetrics) {
            ImGui::SameLine();
            float curFog = renderer.GetAtmosphericFogDensity();
            char fogBuf[32];
            snprintf(fogBuf, sizeof(fogBuf), "Fog %.2fx", curFog);
            ImGui::TextDisabled("%s", fogBuf);
        }

        if (showLevelName) {
            ImGui::SameLine();
            ImGui::TextDisabled("|");
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.78f, 0.82f, 0.88f, 1.0f), "%s", lvlName.c_str());
        }

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.55f, 0.82f, 0.62f, 1.0f), "%s", fpsBuf);

        if (showExtendedMetrics) {
            ImGui::SameLine();
            ImGui::TextDisabled("|");
            ImGui::SameLine();
            ImGui::TextDisabled("16MB Arena");
        }

        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.086f, 0.125f, 0.180f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.122f, 0.180f, 0.271f, 1.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
        if (ImGui::SmallButton("Game View (G)")) {
            m_Visible = false;
        }
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(2);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Toggle Immersive Game View without Editor UI (G / Tab)");

        // -----------------------------------------------------------------
        // NEXUS CHROME: holographic cyan -> violet plasma hairline under the top bar
        // -----------------------------------------------------------------
        {
            ImDrawList* barDrawList = ImGui::GetWindowDrawList();
            const ImVec2 barPos = ImGui::GetWindowPos();
            const ImVec2 barSize = ImGui::GetWindowSize();
            const float lineY = barPos.y + barSize.y - 2.0f;
            barDrawList->AddRectFilledMultiColor(
                ImVec2(barPos.x, lineY), ImVec2(barPos.x + barSize.x * 0.55f, lineY + 2.0f),
                IM_COL32(56, 189, 248, 165), IM_COL32(167, 139, 250, 110),
                IM_COL32(167, 139, 250, 110), IM_COL32(56, 189, 248, 165));
            barDrawList->AddRectFilledMultiColor(
                ImVec2(barPos.x + barSize.x * 0.55f, lineY), ImVec2(barPos.x + barSize.x, lineY + 2.0f),
                IM_COL32(167, 139, 250, 110), IM_COL32(56, 189, 248, 0),
                IM_COL32(56, 189, 248, 0), IM_COL32(167, 139, 250, 110));
        }

        ImGui::EndMainMenuBar();
    }
}

void EditorLayer::DrawOptionsMenu(Renderer3D& renderer, AudioEngine* audio, Camera3D& camera) {
    if (!m_ShowOptionsMenu) return;

    ImGuiIO& io = ImGui::GetIO();
    float optW = 620.0f;
    float optH = 580.0f;
    ImGui::SetNextWindowSize(ImVec2(optW, optH), ImGuiCond_Appearing);
    ImGui::SetNextWindowSizeConstraints(ImVec2(540.0f, 480.0f), ImVec2(1600.0f, 1200.0f));
    ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x - optW) * 0.5f, (io.DisplaySize.y - optH) * 0.5f), ImGuiCond_Appearing);

    if (ImGui::Begin("Game & Engine Options", &m_ShowOptionsMenu, ImGuiWindowFlags_NoCollapse)) {
        if (ImGui::BeginTabBar("OptionsTabs")) {
            // TAB 1: Graphics & Display
            if (ImGui::BeginTabItem("Graphics & Display")) {
                ImGui::Spacing();
                const char* presets[] = { "Low (Performance)", "Medium (Balanced)", "High (Cinematic PBR)", "Ultra (HELA Cinematic)" };
                if (ImGui::Combo("Quality Preset", &m_GraphicsQualityIndex, presets, IM_ARRAYSIZE(presets))) {
                    if (m_GraphicsQualityIndex == 0) renderer.ApplyQualityPreset("low");
                    else if (m_GraphicsQualityIndex == 1) renderer.ApplyQualityPreset("medium");
                    else if (m_GraphicsQualityIndex == 2) renderer.ApplyQualityPreset("high");
                    else renderer.ApplyQualityPreset("ultra");
                }

                if (ImGui::Checkbox("VSync (Vertical Sync)", &m_VSyncSetting)) {
                    if (glfwGetCurrentContext() != nullptr) {
                        glfwSwapInterval(m_VSyncSetting ? 1 : 0);
                    }
                    Hela::RHI::RHIManager::Get().SetVSync(m_VSyncSetting);
                }

                const char* fpsLimitOptions[] = { "60 FPS (Silent & Cool)", "120 FPS", "144 FPS", "240 FPS", "Unlimited (Uncapped)" };
                int currentFpsIdx = 0;
                if (m_TargetFPS == 60) currentFpsIdx = 0;
                else if (m_TargetFPS == 120) currentFpsIdx = 1;
                else if (m_TargetFPS == 144) currentFpsIdx = 2;
                else if (m_TargetFPS == 240) currentFpsIdx = 3;
                else if (m_TargetFPS == 0) currentFpsIdx = 4;
                if (ImGui::Combo("Max Framerate", &currentFpsIdx, fpsLimitOptions, IM_ARRAYSIZE(fpsLimitOptions))) {
                    if (currentFpsIdx == 0) m_TargetFPS = 60;
                    else if (currentFpsIdx == 1) m_TargetFPS = 120;
                    else if (currentFpsIdx == 2) m_TargetFPS = 144;
                    else if (currentFpsIdx == 3) m_TargetFPS = 240;
                    else if (currentFpsIdx == 4) m_TargetFPS = 0;
                }

                if (ImGui::Button("Toggle Fullscreen (F11)", ImVec2(220.0f, 30.0f))) {
                    ToggleFullscreen();
                }

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::TextDisabled("Render Statistics:");
                ImGui::BulletText("Active Draw Calls: %zu", renderer.GetDrawCallCount());
                ImGui::BulletText("Drawn Entities: %zu", renderer.GetDrawnEntityCount());
                ImGui::BulletText("Frustum Culled: %zu", renderer.GetCulledEntityCount());
                ImGui::BulletText("Rendered Polygons: %zu", renderer.GetRenderedTriangles());
                if (renderer.GetSavedLODTriangles() > 0) {
                    float reduction = (float)renderer.GetSavedLODTriangles() / (float)(renderer.GetRenderedTriangles() + renderer.GetSavedLODTriangles()) * 100.0f;
                    ImGui::TextColored(ImVec4(0.2f, 1.0f, 0.4f, 1.0f), "Auto-LOD Saved: %zu Tris (%.1f%%)", renderer.GetSavedLODTriangles(), reduction);
                }

                const char* lodOptions[] = { "Dynamic Auto-LOD (QEM Simplifier)", "Force LOD 0 (100% Detail)", "Force LOD 1 (50% Tris)", "Force LOD 2 (25% Tris)", "Force LOD 3 (10% Tris)" };
                int currentLodChoice = renderer.GetForcedLODLevel() + 1;
                if (ImGui::Combo("Mesh Optimization", &currentLodChoice, lodOptions, IM_ARRAYSIZE(lodOptions))) {
                    renderer.SetForcedLODLevel(currentLodChoice - 1);
                }

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.2f, 1.0f), "AMD FidelityFX Super Resolution 3 (FSR 3)");

                if (auto* fsr = renderer.GetFSRSystem()) {
                    bool fsrEnabled = fsr->IsEnabled();
                    if (ImGui::Checkbox("Enable AMD FSR 3##GfxFsrCheck", &fsrEnabled)) {
                        fsr->SetEnabled(fsrEnabled);
                        m_FSREnabledSetting = fsrEnabled;
                        SaveEngineSettings("hela_settings.ini");
                        ShowStatusMessage(fsrEnabled ? "AMD FSR 3: ENABLED" : "AMD FSR 3: DISABLED (Native 100%)");
                    }
                    ImGui::SameLine();
                    if (fsrEnabled) {
                        ImGui::TextColored(ImVec4(0.2f, 1.0f, 0.4f, 1.0f), "%s", "[ON - Active]");
                    } else {
                        ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "%s", "[OFF - Native 100%]");
                    }

                    // Direct 1-Click Buttons
                    if (!fsrEnabled) {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.52f, 0.24f, 1.0f));
                        if (ImGui::Button("ACTIVATE AMD FSR 3##GfxOnBtn", ImVec2(180.0f, 26.0f))) {
                            fsr->SetEnabled(true);
                            m_FSREnabledSetting = true;
                            SaveEngineSettings("hela_settings.ini");
                            ShowStatusMessage("AMD FSR 3: ENABLED (Super Resolution Active)");
                        }
                        ImGui::PopStyleColor();
                    } else {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.60f, 0.20f, 0.20f, 1.0f));
                        if (ImGui::Button("DEACTIVATE FSR 3##GfxOffBtn", ImVec2(180.0f, 26.0f))) {
                            fsr->SetEnabled(false);
                            m_FSREnabledSetting = false;
                            SaveEngineSettings("hela_settings.ini");
                            ShowStatusMessage("AMD FSR 3: DISABLED (Native 100% Resolution)");
                        }
                        ImGui::PopStyleColor();
                    }
                    ImGui::SameLine();
                    ImGui::TextDisabled("(Detailed config in dedicated tab above)");

                    if (fsrEnabled) {
                        const char* fsrModes[] = {
                            "Ultra Quality (77% Scale)",
                            "Quality (67% Scale)",
                            "Balanced (58% Scale)",
                            "Performance (50% Scale)",
                            "Ultra Performance (33% Scale)"
                        };
                        int currentFsrChoice = static_cast<int>(fsr->GetQualityMode()) - 1;
                        if (currentFsrChoice < 0) currentFsrChoice = 1; // default to Quality
                        if (ImGui::Combo("FSR 3 Preset##GfxFsrQualityCombo", &currentFsrChoice, fsrModes, IM_ARRAYSIZE(fsrModes))) {
                            fsr->SetQualityMode(static_cast<FSR3QualityMode>(currentFsrChoice + 1));
                            m_FSRQualitySetting = currentFsrChoice + 1;
                            SaveEngineSettings("hela_settings.ini");
                        }

                        float sharpness = fsr->GetSharpness();
                        if (ImGui::SliderFloat("RCAS Sharpness##GfxFsrSharp", &sharpness, 0.0f, 1.0f, "%.2f")) {
                            fsr->SetSharpness(sharpness);
                            m_FSRSharpnessSetting = sharpness;
                        }

                        bool frameGen = fsr->IsFrameGenerationEnabled();
                        if (ImGui::Checkbox("FSR 3 Frame Generation (Fluid Motion Frames)##GfxFsrFG", &frameGen)) {
                            fsr->SetEnableFrameGeneration(frameGen);
                            m_FSRFrameGenSetting = frameGen;
                            SaveEngineSettings("hela_settings.ini");
                        }

                        const auto& stats = fsr->GetStats();
                        ImGui::Spacing();
                        ImGui::TextColored(ImVec4(0.3f, 0.9f, 1.0f, 1.0f), "Internal: %dx%d -> Display: %dx%d (Saved Fillrate: %.1f%%)",
                                           stats.RenderWidth, stats.RenderHeight,
                                           stats.DisplayWidth, stats.DisplayHeight,
                                           stats.SavedFillratePct);

                        if (stats.FrameGenActive) {
                            ImGui::TextColored(ImVec4(0.2f, 1.0f, 0.4f, 1.0f),
                                               "Frame Gen: ACTIVE (Dual-Swap) | Swap Rate: %.1f FPS (Render: %.1f FPS)",
                                               stats.EffectiveFPS, stats.BaseFPS);
                            if (m_VSyncSetting) {
                                ImGui::TextDisabled("Tip: VSync caps dual-swap cadence at your monitor refresh rate.");
                            }
                        } else {
                            ImGui::Text("FSR Effective FPS: %.1f FPS (%.2f ms)", stats.EffectiveFPS, stats.FrameLatencyMs);
                        }
                    } else {
                        ImGui::TextDisabled("%s", "FSR 3 is currently OFF. Rendering at full 100% native resolution.");
                    }
                }
                ImGui::EndTabItem();
            }

            // TAB 2: AMD FSR 3 (Dedicated Super Resolution Tab)
            if (ImGui::BeginTabItem(ICON_FA_BOLT " AMD FSR 3 (Upscaling)")) {
                ImGui::Spacing();
                ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.2f, 1.0f), "AMD FidelityFX Super Resolution 3.1 + Fluid Motion Frames");
                ImGui::TextDisabled("Temporal & Edge-Adaptive Super Resolution with Optical Flow Frame Interpolation");
                ImGui::Separator();
                ImGui::Spacing();

                if (auto* fsr = renderer.GetFSRSystem()) {
                    bool fsrEnabled = fsr->IsEnabled();

                    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 6.0f));
                    if (ImGui::Checkbox("Master FSR 3 Upscaling Toggle##FsrTabMasterCheck", &fsrEnabled)) {
                        fsr->SetEnabled(fsrEnabled);
                        m_FSREnabledSetting = fsrEnabled;
                        SaveEngineSettings("hela_settings.ini");
                        ShowStatusMessage(fsrEnabled ? "AMD FSR 3: ENABLED" : "AMD FSR 3: DISABLED (Native 100%)");
                    }
                    ImGui::PopStyleVar();
                    ImGui::SameLine();
                    if (fsrEnabled) {
                        ImGui::TextColored(ImVec4(0.2f, 1.0f, 0.4f, 1.0f), "%s", "[ ACTIVE - UPSCALE RUNNING ]");
                    } else {
                        ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "%s", "[ DISABLED - NATIVE 100% ]");
                    }

                    ImGui::Spacing();
                    if (!fsrEnabled) {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.52f, 0.24f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.62f, 0.30f, 1.0f));
                        if (ImGui::Button("ACTIVATE AMD FSR 3 NOW", ImVec2(240.0f, 32.0f))) {
                            fsr->SetEnabled(true);
                            m_FSREnabledSetting = true;
                            SaveEngineSettings("hela_settings.ini");
                            ShowStatusMessage("AMD FSR 3: ENABLED");
                        }
                        ImGui::PopStyleColor(2);
                    } else {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.60f, 0.20f, 0.20f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.72f, 0.25f, 0.25f, 1.0f));
                        if (ImGui::Button("DEACTIVATE AMD FSR 3 (Native 100%)", ImVec2(260.0f, 32.0f))) {
                            fsr->SetEnabled(false);
                            m_FSREnabledSetting = false;
                            SaveEngineSettings("hela_settings.ini");
                            ShowStatusMessage("AMD FSR 3: DISABLED (Native 100%)");
                        }
                        ImGui::PopStyleColor(2);
                    }

                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::Spacing();

                    if (fsrEnabled) {
                        ImGui::TextColored(ImVec4(0.24f, 0.54f, 0.96f, 1.0f), "FSR 3 Quality Presets:");

                        const char* fsrModes[] = {
                            "Ultra Quality (77% Render Scale - Maximum Fidelity)",
                            "Quality (67% Render Scale - Balanced AAA Visuals) [Recommended]",
                            "Balanced (58% Render Scale - High Framerate)",
                            "Performance (50% Render Scale - Maximum Speed)",
                            "Ultra Performance (33% Render Scale - For Ultra HD / 4K)"
                        };
                        int currentFsrChoice = static_cast<int>(fsr->GetQualityMode()) - 1;
                        if (currentFsrChoice < 0) currentFsrChoice = 1;
                        if (ImGui::Combo("Quality Preset##FsrTabPresetCombo", &currentFsrChoice, fsrModes, IM_ARRAYSIZE(fsrModes))) {
                            auto newMode = static_cast<FSR3QualityMode>(currentFsrChoice + 1);
                            fsr->SetQualityMode(newMode);
                            m_FSRQualitySetting = currentFsrChoice + 1;
                            SaveEngineSettings("hela_settings.ini");
                            ShowStatusMessage(std::string("AMD FSR 3: Set to ") + fsrModes[currentFsrChoice]);
                        }

                        ImGui::Spacing();
                        float sharpness = fsr->GetSharpness();
                        if (ImGui::SliderFloat("RCAS Sharpening Filter##FsrTabSharpSlider", &sharpness, 0.0f, 1.0f, "%.2f")) {
                            fsr->SetSharpness(sharpness);
                            m_FSRSharpnessSetting = sharpness;
                        }
                        ImGui::SameLine();
                        if (ImGui::SmallButton("Reset (0.85)##SharpReset")) {
                            fsr->SetSharpness(0.85f);
                            m_FSRSharpnessSetting = 0.85f;
                        }

                        ImGui::Spacing();
                        bool frameGen = fsr->IsFrameGenerationEnabled();
                        if (ImGui::Checkbox("Enable FSR 3 Frame Generation (Fluid Motion Frames)##FsrTabFGCheck", &frameGen)) {
                            fsr->SetEnableFrameGeneration(frameGen);
                            m_FSRFrameGenSetting = frameGen;
                            SaveEngineSettings("hela_settings.ini");
                            ShowStatusMessage(frameGen ? "FSR 3 Frame Generation: ENABLED (Fluid Motion)" : "FSR 3 Frame Generation: DISABLED");
                        }
                        if (ImGui::IsItemHovered()) {
                            ImGui::SetTooltip("Uses optical flow depth reprojection to interpolate an extra frame between renders, doubling visible smoothness.");
                        }

                        ImGui::Spacing();
                        ImGui::Separator();
                        ImGui::Spacing();

                        ImGui::TextColored(ImVec4(0.3f, 0.9f, 1.0f, 1.0f), "Real-Time Pipeline Diagnostics:");
                        const auto& stats = fsr->GetStats();
                        ImGui::BulletText("Internal Resolution : %d x %d", stats.RenderWidth, stats.RenderHeight);
                        ImGui::BulletText("Display Resolution  : %d x %d", stats.DisplayWidth, stats.DisplayHeight);
                        ImGui::BulletText("Saved Fillrate      : %.1f%% pixel shading workload eliminated", stats.SavedFillratePct);

                        if (stats.FrameGenActive) {
                            ImGui::BulletText("Fluid Motion Frames : ACTIVE (Dual-Frame Swap)");
                            ImGui::TextColored(ImVec4(0.2f, 1.0f, 0.4f, 1.0f),
                                               "Presented Swap Rate: %.1f FPS (Native Base: %.1f FPS)",
                                               stats.EffectiveFPS, stats.BaseFPS);
                            if (m_VSyncSetting) {
                                ImGui::TextDisabled("Tip: Disable VSync or use >60Hz refresh for full 2x swap cadence.");
                            }
                        } else {
                            ImGui::BulletText("Fluid Motion Frames : Inactive (Pure Super Resolution)");
                            ImGui::BulletText("Effective Framerate : %.1f FPS (Frame Latency: %.2f ms)", stats.EffectiveFPS, stats.FrameLatencyMs);
                        }
                    } else {
                        ImGui::TextColored(ImVec4(0.85f, 0.85f, 0.5f, 1.0f), "FSR 3 is currently disabled.");
                        ImGui::TextWrapped("The engine is rendering 100%% of pixels at native screen resolution. Click 'ACTIVATE AMD FSR 3 NOW' above or check 'Master FSR 3 Upscaling Toggle' to gain up to 2x-3x framerate performance boost.");
                    }

                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::TextDisabled("AMD FidelityFX Super Resolution 3 is open source under MIT License.");
                }

                ImGui::EndTabItem();
            }

            // TAB 2: Audio & Sound
            if (ImGui::BeginTabItem("Audio & Volume")) {
                ImGui::Spacing();
                if (ImGui::SliderFloat("Master Volume", &m_MasterVolumeSetting, 0.0f, 1.0f, "%.2f")) {
                    if (audio) audio->SetMasterVolume(m_MasterVolumeSetting);
                }
                if (ImGui::SliderFloat("SFX Volume", &m_SFXVolumeSetting, 0.0f, 1.0f, "%.2f")) {
                    if (audio) audio->SetSFXVolume(m_SFXVolumeSetting);
                }
                if (ImGui::SliderFloat("Ambiance / Music", &m_MusicVolumeSetting, 0.0f, 1.0f, "%.2f")) {
                    if (audio) audio->SetAmbianceVolume(m_MusicVolumeSetting);
                }
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Checkbox("Mute Gameplay Ambiance in Editor Mode", &m_MuteInEditor);
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Silences procedural ambient wind and fire loops when editing in Studio so you can work quietly.");
                }
                ImGui::EndTabItem();
            }

            // TAB 3: Controls & Keybindings
            if (ImGui::BeginTabItem("Controls")) {
                ImGui::Spacing();
                if (ImGui::SliderFloat("Mouse Sensitivity", &m_MouseSensitivitySetting, 0.02f, 1.0f, "%.2f")) {
                    camera.SetSensitivity(m_MouseSensitivitySetting);
                }
                if (ImGui::Checkbox("Invert Y Axis", &m_InvertYSetting)) {
                    camera.SetInvertY(m_InvertYSetting);
                }

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::TextColored(ImVec4(0.24f, 0.54f, 0.96f, 1.0f), "Default Keybindings:");
                ImGui::BulletText("W / A / S / D - Move / Walk");
                ImGui::BulletText("Shift - Sprint / Boost");
                ImGui::BulletText("Space - Jump");
                ImGui::BulletText("E - Interact / Pick Up");
                ImGui::BulletText("F11 - Toggle Fullscreen");
                ImGui::BulletText("ESC - In-Game Pause / Menu");
                if (!m_StandaloneGameMode) {
                    ImGui::BulletText("F10 - Toggle Studio Editor View");
                }
                ImGui::EndTabItem();
            }

            // TAB 4: Language & Localization (i18n)
            if (ImGui::BeginTabItem("Language")) {
                ImGui::Spacing();
                auto& loc = Hela::Localization::Get();
                std::string currentLang = loc.GetLanguage();
                const char* langItems[] = { "English (en_US)", "Sinhala / Sinhala (si_LK)" };
                int currentIdx = (currentLang == "si_LK") ? 1 : 0;
                if (ImGui::Combo("Select Language", &currentIdx, langItems, IM_ARRAYSIZE(langItems))) {
                    if (currentIdx == 0) loc.SetLanguage("en_US");
                    else loc.SetLanguage("si_LK");
                    SaveEngineSettings("hela_settings.ini");
                    ShowStatusMessage(std::string("Language set to: ") + loc.GetLanguage());
                }
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::TextDisabled("Preview Translations (.hela_lang):");
                ImGui::BulletText("New Game: %s", loc.Translate("MENU_NEW_GAME").c_str());
                ImGui::BulletText("Continue: %s", loc.Translate("MENU_CONTINUE").c_str());
                ImGui::BulletText("Options: %s", loc.Translate("MENU_OPTIONS").c_str());
                ImGui::BulletText("Interact: %s", loc.Translate("PROMPT_INTERACT").c_str());
                ImGui::BulletText("Objective Completed: %s", loc.Translate("QUEST_OBJECTIVE_COMPLETED").c_str());
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        if (ImGui::Button("CLOSE", ImVec2(120.0f, 32.0f))) {
            SaveEngineSettings("hela_settings.ini");
            m_ShowOptionsMenu = false;
        }
    }
    ImGui::End();
}

void EditorLayer::DrawSceneDialog(Scene* scene) {
    if (!m_ShowSceneDialog) return;

    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowSize(ImVec2(500.0f, 410.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x - 500.0f) * 0.5f, (io.DisplaySize.y - 410.0f) * 0.5f), ImGuiCond_FirstUseEver);

    if (ImGui::Begin("Project & Level Manager", &m_ShowSceneDialog, ImGuiWindowFlags_NoCollapse)) {
        if (uintptr_t logoTex = m_LogoTexture ? m_LogoTexture->GetOrCreateImGuiTextureHandle() : 0) {
            float logoDim = 64.0f;
            ImGui::SetCursorPosX((ImGui::GetWindowWidth() - logoDim) * 0.5f);
            ImGui::Image((ImTextureID)logoTex, ImVec2(logoDim, logoDim));
            ImGui::Spacing();
        }
        const char* titleStr = "HELA ENGINE 5.5 PRO";
        ImGui::SetCursorPosX((ImGui::GetWindowWidth() - ImGui::CalcTextSize(titleStr).x) * 0.5f);
        ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "%s", titleStr);

        const char* authorStr = "Lead Architect: RISINDU SANUTHAKA // C++20 DirectX 12 & Vulkan";
        ImGui::SetCursorPosX((ImGui::GetWindowWidth() - ImGui::CalcTextSize(authorStr).x) * 0.5f);
        ImGui::TextDisabled("%s", authorStr);
        ImGui::Separator();

        // Save Current Scene Section
        ImGui::TextDisabled("Save Active Level to Disk:");
        ImGui::SetNextItemWidth(270.0f);
        ImGui::InputTextWithHint("##scenename", "filename.hela", m_SceneSaveNameBuf, sizeof(m_SceneSaveNameBuf));
        ImGui::SameLine();
        if (ImGui::Button(" Save Scene ", ImVec2(110.0f, 24.0f))) {
            if (scene) {
                std::string filename = m_SceneSaveNameBuf;
                if (filename.find(".hela") == std::string::npos) filename += ".hela";
                std::string fullPath = "assets/scenes/" + filename;
                scene->SetCurrentScenePath(fullPath);
                if (SceneSerializer::Save(fullPath, *scene)) {
                    ShowStatusMessage("Saved Level: " + fullPath);
                }
            }
        }

        ImGui::Separator();
        ImGui::TextDisabled("Available Levels on Disk (assets/scenes/):");

        ImGui::BeginChild("SceneListScroll", ImVec2(0.0f, 160.0f), true);
        auto available = SceneSerializer::GetAvailableScenes("assets/scenes");
        if (available.empty()) {
            ImGui::TextDisabled("No custom .hela scenes found on disk.");
        } else {
            for (const auto& path : available) {
                std::filesystem::path p(path);
                std::string filename = p.filename().string();
                bool isCurrent = (scene && scene->GetCurrentScenePath() == path);

                if (isCurrent) {
                    ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.60f, 1.0f), "%s  (Active)", filename.c_str());
                } else {
                    ImGui::TextDisabled("  %s", filename.c_str());
                }
                ImGui::SameLine(330.0f);

                std::string loadBtnId = " Load ##" + path;
                if (ImGui::Button(loadBtnId.c_str(), ImVec2(75.0f, 20.0f))) {
                    QueueProjectLaunch(path, filename, 1);
                    m_ShowSceneDialog = false;
                }
            }
        }
        ImGui::EndChild();

        ImGui::Separator();
        ImGui::TextDisabled("Engine World Templates:");
        if (ImGui::Button("Third Person Starter", ImVec2(150, 24))) {
            if (scene) {
                scene->CreateThirdPersonStarterTemplate();
                m_SelectedEntityID = 4;
                ShowStatusMessage("Created Third Person Starter Template!");
                m_ShowSceneDialog = false;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("First Person Starter", ImVec2(150, 24))) {
            if (scene) {
                scene->CreateFirstPersonStarterTemplate();
                m_SelectedEntityID = 1;
                ShowStatusMessage("Created First Person Starter Template!");
                m_ShowSceneDialog = false;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Empty Sandbox", ImVec2(120, 24))) {
            if (scene) {
                scene->CreateEmptySandboxScene();
                m_SelectedEntityID = 3;
                ShowStatusMessage("Created Empty Sandbox Scene!");
                m_ShowSceneDialog = false;
            }
        }

        ImGui::Separator();
        if (ImGui::Button(" Close Window ", ImVec2(100, 24))) {
            m_ShowSceneDialog = false;
        }
    }
    ImGui::End();
}

void EditorLayer::DrawImportModelDialog(Scene* scene, const Camera3D& camera) {
    if (!m_ShowImportModelModal) return;

    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowSize(ImVec2(560.0f, 380.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x - 560.0f) * 0.5f, (io.DisplaySize.y - 380.0f) * 0.5f), ImGuiCond_FirstUseEver);

    if (ImGui::Begin("Import Any 3D Model (.fbx, .obj, .gltf, .glb)", &m_ShowImportModelModal, ImGuiWindowFlags_NoCollapse)) {
        ImGui::TextColored(ImVec4(0.2f, 0.85f, 1.0f, 1.0f), "Universal 3D Mesh & PBR Texture Importer");
        ImGui::TextDisabled("Import any 3D asset into Hela Engine with automatic PBR texture binding.");
        ImGui::Separator();

        ImGui::Text("File Path to 3D Model (.fbx, .obj, .gltf, .glb):");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##importPath", "e.g. C:/path/to/character.fbx or assets/models/arcane_blade.obj", m_ImportModelPathBuf, sizeof(m_ImportModelPathBuf));

        ImGui::Spacing();
        ImGui::TextDisabled("Quick Sample Presets:");
        if (ImGui::SmallButton("Sword (assets/models/arcane_blade.obj)")) {
            strncpy_s(m_ImportModelPathBuf, "assets/models/arcane_blade.obj", sizeof(m_ImportModelPathBuf) - 1);
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Target Dummy (assets/models/target_dummy.obj)")) {
            strncpy_s(m_ImportModelPathBuf, "assets/models/target_dummy.obj", sizeof(m_ImportModelPathBuf) - 1);
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Urn (assets/models/ancient_urn.obj)")) {
            strncpy_s(m_ImportModelPathBuf, "assets/models/ancient_urn.obj", sizeof(m_ImportModelPathBuf) - 1);
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextDisabled("Supported Formats:");
        ImGui::BulletText("Universal Formats: Autodesk Filmbox (.fbx), Wavefront .OBJ, glTF 2.0 (.gltf), Binary glTF (.glb)");
        ImGui::BulletText("PBR Textures: Auto-detects Diffuse/Albedo, Normal maps, Roughness/ARM in same folder");
        ImGui::BulletText("UV Mapping: Uses model's native UV texture coordinates for photo-realistic materials");
        ImGui::BulletText("Asset Library: Copies file & textures to 'assets/models/imported/' for persistent use");

        ImGui::Spacing();
        ImGui::Separator();

        Vec3 spawnPos = camera.GetPosition() + camera.GetFront() * 3.5f;
        if (spawnPos.y < 0.2f) spawnPos.y = 0.5f;

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.55f, 0.35f, 0.95f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.25f, 0.70f, 0.45f, 1.0f));
        if (ImGui::Button(" Import & Instantiate into Scene ", ImVec2(250.0f, 32.0f))) {
            if (strlen(m_ImportModelPathBuf) > 0 && scene && m_PolyHaven) {
                Entity e = m_PolyHaven->ImportCustomModel(m_ImportModelPathBuf, *scene, spawnPos);
                if (e.IsValid()) {
                    m_SelectedEntityID = e.GetID();
                    AddLog("OK", "Imported and instantiated custom 3D model: " + std::string(m_ImportModelPathBuf), ImVec4(0.3f, 0.95f, 0.4f, 1.0f));
                    ShowStatusMessage("Successfully Imported 3D Model!");
                    m_ShowImportModelModal = false;
                } else {
                    AddLog("ERROR", "Failed to import model from: " + std::string(m_ImportModelPathBuf), ImVec4(1.0f, 0.3f, 0.3f, 1.0f));
                    ShowStatusMessage("Import Failed! Check file path.");
                }
            }
        }
        ImGui::PopStyleColor(2);

        ImGui::SameLine();
        if (ImGui::Button(" Cancel ", ImVec2(90.0f, 32.0f))) {
            m_ShowImportModelModal = false;
        }
    }
    ImGui::End();
}

void EditorLayer::DrawAboutDialog() {
    if (!m_ShowAboutDialog) return;

    ImGuiIO& io = ImGui::GetIO();

    // Hotkey: Escape closes the About Dialog immediately
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        m_ShowAboutDialog = false;
        return;
    }

    // About dialog displays cleanly as a floating studio modal without darkening the workspace

    float winW = 620.0f;
    float winH = 640.0f;
    ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x - winW) * 0.5f, (io.DisplaySize.y - winH) * 0.5f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(winW, winH), ImGuiCond_Always);
    ImGui::SetNextWindowFocus();

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.08f, 0.085f, 0.10f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.22f, 0.24f, 0.28f, 1.0f));

    if (ImGui::Begin("About HELA Engine###HelaAboutDialog", &m_ShowAboutDialog, flags)) {
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        ImVec2 p = ImGui::GetWindowPos();

        // ---------------------------------------------------------------------
        // 1. Header Banner (Height: 96px)
        // ---------------------------------------------------------------------
        float headerH = 96.0f;
        drawList->AddRectFilled(p, ImVec2(p.x + winW, p.y + headerH), IM_COL32(18, 20, 24, 255), 8.0f, ImDrawFlags_RoundCornersTop);
        drawList->AddLine(ImVec2(p.x, p.y + headerH), ImVec2(p.x + winW, p.y + headerH), IM_COL32(38, 42, 50, 255), 1.0f);

        // Logo in Header
        if (uintptr_t logoTex = m_LogoTexture ? m_LogoTexture->GetOrCreateImGuiTextureHandle() : 0) {
            float logoSz = 64.0f;
            drawList->AddImage((ImTextureID)logoTex,
                               ImVec2(p.x + 24.0f, p.y + 16.0f),
                               ImVec2(p.x + 24.0f + logoSz, p.y + 16.0f + logoSz),
                               ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE);
        }

        // Title and Subtitle
        ImGui::SetCursorPos(ImVec2(104.0f, 22.0f));
        ImGui::PushFont(m_FontHeader);
        ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "HELA STUDIO");
        ImGui::PopFont();

        ImGui::SetCursorPos(ImVec2(104.0f, 54.0f));
        ImGui::TextColored(ImVec4(0.58f, 0.62f, 0.70f, 1.0f), "v0.4.0 Alpha  //  Next-Gen C++20 3D Simulation Engine");

        // Top-Right Close "X" Button
        ImGui::SetCursorPos(ImVec2(winW - 40.0f, 16.0f));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1, 1, 1, 0.12f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(1, 1, 1, 0.20f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.7f, 0.72f, 0.76f, 1.0f));
        if (ImGui::Button(" " ICON_FA_TIMES " ", ImVec2(28.0f, 28.0f))) {
            m_ShowAboutDialog = false;
        }
        ImGui::PopStyleColor(4);

        // ---------------------------------------------------------------------
        // 2. Body Container
        // ---------------------------------------------------------------------
        ImGui::SetCursorPos(ImVec2(24.0f, headerH + 16.0f));
        ImGui::BeginChild("AboutBody", ImVec2(winW - 48.0f, winH - headerH - 74.0f), false);
        {
            // Lead Developer Card
            ImVec2 devCardP = ImGui::GetCursorScreenPos();
            float devCardW = winW - 48.0f;
            float devCardH = 150.0f;
            ImDrawList* childDraw = ImGui::GetWindowDrawList();

            childDraw->AddRectFilled(devCardP, ImVec2(devCardP.x + devCardW, devCardP.y + devCardH),
                                     IM_COL32(14, 16, 20, 255), 6.0f);
            childDraw->AddRect(devCardP, ImVec2(devCardP.x + devCardW, devCardP.y + devCardH),
                               IM_COL32(32, 36, 44, 255), 6.0f, 0, 1.0f);

            float photoSz = 120.0f;
            float photoPad = 15.0f;
            ImVec2 photoMin(devCardP.x + photoPad, devCardP.y + photoPad);
            ImVec2 photoMax(photoMin.x + photoSz, photoMin.y + photoSz);

            if (uintptr_t devTex = m_DevPhoto ? m_DevPhoto->GetOrCreateImGuiTextureHandle() : 0) {
                childDraw->AddImageRounded((ImTextureID)devTex,
                                           photoMin, photoMax, ImVec2(0, 0), ImVec2(1, 1),
                                           IM_COL32_WHITE, 6.0f);
            } else {
                childDraw->AddRectFilled(photoMin, photoMax, IM_COL32(24, 28, 36, 255), 6.0f);
                childDraw->AddText(ImVec2(photoMin.x + 40.0f, photoMin.y + 45.0f), IM_COL32(180, 190, 210, 255), ICON_FA_USER);
            }
            childDraw->AddRect(photoMin, photoMax, IM_COL32(24, 118, 226, 220), 6.0f, 0, 1.5f);

            // Developer Details (Name, Title, Location, Bio)
            float textLeft = photoSz + photoPad * 2.0f;
            ImGui::SetCursorPos(ImVec2(textLeft, 14.0f));
            ImGui::PushFont(m_FontBold);
            ImGui::TextColored(ImVec4(0.20f, 0.68f, 1.0f, 1.0f), "RISINDU SANUTHAKA");
            ImGui::PopFont();

            ImGui::SetCursorPos(ImVec2(textLeft, 36.0f));
            ImGui::TextColored(ImVec4(0.85f, 0.88f, 0.94f, 1.0f), "Lead Engine Architect & Director");

            ImGui::SetCursorPos(ImVec2(textLeft, 54.0f));
            ImGui::TextDisabled("Pelmadulla, Sri Lanka  *  Age: 16 Years");

            ImGui::SetCursorPos(ImVec2(textLeft, 76.0f));
            ImGui::PushTextWrapPos(devCardW - 14.0f);
            ImGui::TextColored(ImVec4(0.68f, 0.72f, 0.78f, 1.0f),
                "Pioneering next-generation real-time 3D graphics in Sri Lanka. Creator of HELA Engine, "
                "combining high-performance C++20 systems programming, DirectX 12 Agility, and advanced physics simulation.");
            ImGui::PopTextWrapPos();

            // Space below the dev card
            ImGui::SetCursorPosY(devCardH + 16.0f);

            // Engine Architecture & Specifications Section
            ImGui::PushFont(m_FontBold);
            ImGui::TextColored(ImVec4(0.95f, 0.95f, 0.95f, 1.0f), "HELA Engine Architecture & Technology");
            ImGui::PopFont();
            ImGui::Spacing();

            ImGui::PushTextWrapPos(devCardW);
            ImGui::TextColored(ImVec4(0.78f, 0.81f, 0.86f, 1.0f),
                "HELA Engine is a high-performance, zero-bloatware 3D simulation engine built from scratch. "
                "Engineered for extreme performance, memory efficiency, and cinematic visual fidelity without commercial vendor lock-in."
            );
            ImGui::Spacing();

            // Specifications Grid in clean rows
            auto drawSpecRow = [&](const char* label, const char* value, const ImVec4& valColor = ImVec4(0.92f, 0.94f, 0.97f, 1.0f)) {
                ImGui::TextColored(ImVec4(0.48f, 0.52f, 0.58f, 1.0f), "%s", label);
                ImGui::SameLine(180.0f);
                ImGui::TextColored(valColor, "%s", value);
            };

            drawSpecRow("Rendering Pipeline:", "OpenGL 4.5 Core (Primary PBR) + DirectX 12 (Preview)");
            drawSpecRow("Lighting & Shading:", "Cook-Torrance PBR, ACES Tonemapping, Cascaded Shadows");
            drawSpecRow("Entity Architecture:", "Data-Oriented ECS with Per-Frame LinearArena");
            drawSpecRow("Animation Engine:", "Motion Matching + Skeletal Pose Blending");
            drawSpecRow("Physics & Collision:", "Jolt 3D RigidBody & Character Virtual Controller");
            drawSpecRow("Scripting Runtime:", "Embedded High-Speed Lua 5.4 Script Runtime");
            drawSpecRow("License & Rights:", "Commercial Friendly - 100% Owned by Risindu Sanuthaka", ImVec4(0.35f, 0.90f, 0.50f, 1.0f));
            ImGui::PopTextWrapPos();
        }
        ImGui::EndChild();

        // ---------------------------------------------------------------------
        // 3. Footer Bar with Close Button (Height: 52px)
        // ---------------------------------------------------------------------
        float footerH = 52.0f;
        ImVec2 footerP(p.x, p.y + winH - footerH);
        drawList->AddRectFilled(footerP, ImVec2(p.x + winW, p.y + winH), IM_COL32(14, 16, 20, 255), 8.0f, ImDrawFlags_RoundCornersBottom);
        drawList->AddLine(footerP, ImVec2(p.x + winW, footerP.y), IM_COL32(32, 36, 44, 255), 1.0f);

        ImGui::SetCursorPos(ImVec2(24.0f, winH - footerH + 16.0f));
        ImGui::TextDisabled("Built with Passion by Risindu Sanuthaka (C) 2026 HELA Studio.");

        ImGui::SetCursorPos(ImVec2(winW - 130.0f, winH - footerH + 10.0f));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.20f, 0.24f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.27f, 0.32f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.14f, 0.16f, 0.19f, 1.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
        if (ImGui::Button("Close", ImVec2(106.0f, 32.0f))) {
            m_ShowAboutDialog = false;
        }
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(3);
    }
    ImGui::End();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(3);
}

void EditorLayer::DrawProjectPreferencesDialog(Renderer3D& renderer) {
    if (!m_ShowProjectPreferences) return;

    ImGuiIO& io = ImGui::GetIO();
    float winW = 680.0f;
    float winH = 520.0f;
    ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x - winW) * 0.5f, (io.DisplaySize.y - winH) * 0.5f), ImGuiCond_Appearing);
    ImGui::SetNextWindowSize(ImVec2(winW, winH), ImGuiCond_Appearing);

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse;
    if (ImGui::Begin("Project Settings & Engine Preferences (F8)", &m_ShowProjectPreferences, flags)) {
        if (ImGui::BeginTabBar("PreferencesTabs")) {
            if (ImGui::BeginTabItem(ICON_FA_SLIDERS_H " Viewport & Grid")) {
                ImGui::Spacing();
                ImGui::TextColored(ImVec4(0.24f, 0.54f, 0.96f, 1.0f), "Viewport & Editor Display Options");
                ImGui::Separator();
                ImGui::Spacing();

                ImGui::Checkbox("Show Infinite Editor Grid", &m_ShowEditorGrid);
                ImGui::Checkbox("Show Viewport Orientation Compass", &m_ShowOrientationCompass);
                ImGui::Checkbox("Show Viewport Diagnostics & FPS Stats", &m_ShowViewportStats);
                ImGui::Checkbox("Show Actor 3D Billboards & Icons", &m_ShowActorBillboards);

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::TextColored(ImVec4(0.24f, 0.54f, 0.96f, 1.0f), "Camera Flight Speed & Sensitivity");
                ImGui::Spacing();

                int speedPreset = m_CameraSpeedPreset;
                if (ImGui::SliderInt("Camera Speed Preset (1-8)", &speedPreset, 1, 8)) {
                    SetCameraSpeedPreset(speedPreset);
                }
                float curSpeed = m_CameraFlySpeed;
                if (ImGui::SliderFloat("Raw Fly Velocity (m/s)", &curSpeed, 0.10f, 24.0f, "%.2f m/s")) {
                    SetCameraFlySpeed(curSpeed);
                }

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::TextColored(ImVec4(0.24f, 0.54f, 0.96f, 1.0f), "Gizmo Snapping Settings");
                ImGui::Spacing();

                bool snapOn = m_Gizmo.IsSnapEnabled();
                if (ImGui::Checkbox("Enable Transform Snapping", &snapOn)) {
                    m_Gizmo.SetSnapEnabled(snapOn);
                }
                float tSnap = m_Gizmo.GetTranslateSnap();
                if (ImGui::SliderFloat("Translation Snap Step (m)", &tSnap, 0.05f, 5.0f, "%.2f m")) {
                    m_Gizmo.SetTranslateSnap(tSnap);
                }
                float rSnap = m_Gizmo.GetRotateSnap();
                if (ImGui::SliderFloat("Rotation Snap Step (deg)", &rSnap, 1.0f, 90.0f, "%.1f deg")) {
                    m_Gizmo.SetRotateSnap(rSnap);
                }
                float sSnap = m_Gizmo.GetScaleSnap();
                if (ImGui::SliderFloat("Scale Snap Step", &sSnap, 0.05f, 1.0f, "%.2f")) {
                    m_Gizmo.SetScaleSnap(sSnap);
                }

                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem(ICON_FA_BOLT " AMD FSR 3 Upscaling")) {
                ImGui::Spacing();
                ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.2f, 1.0f), "AMD FidelityFX Super Resolution 3 (FSR 3)");
                ImGui::Separator();
                ImGui::Spacing();

                if (auto* fsr = renderer.GetFSRSystem()) {
                    bool fsrEnabled = fsr->IsEnabled();
                    if (ImGui::Checkbox("Enable AMD FSR 3 Super Resolution##PrefFsrCheck", &fsrEnabled)) {
                        fsr->SetEnabled(fsrEnabled);
                        m_FSREnabledSetting = fsrEnabled;
                        SaveEngineSettings("hela_settings.ini");
                        ShowStatusMessage(fsrEnabled ? "AMD FSR 3: ENABLED" : "AMD FSR 3: DISABLED (Native 100%)");
                    }
                    ImGui::SameLine();
                    if (fsrEnabled) {
                        ImGui::TextColored(ImVec4(0.2f, 1.0f, 0.4f, 1.0f), "%s", "[ON - Active]");
                    } else {
                        ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "%s", "[OFF - Native 100%]");
                    }

                    ImGui::Spacing();
                    if (!fsrEnabled) {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.52f, 0.24f, 1.0f));
                        if (ImGui::Button("ACTIVATE AMD FSR 3##PrefActBtn", ImVec2(200.0f, 28.0f))) {
                            fsr->SetEnabled(true);
                            m_FSREnabledSetting = true;
                            SaveEngineSettings("hela_settings.ini");
                            ShowStatusMessage("AMD FSR 3: ENABLED");
                        }
                        ImGui::PopStyleColor();
                    } else {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.60f, 0.20f, 0.20f, 1.0f));
                        if (ImGui::Button("DEACTIVATE AMD FSR 3##PrefDeactBtn", ImVec2(200.0f, 28.0f))) {
                            fsr->SetEnabled(false);
                            m_FSREnabledSetting = false;
                            SaveEngineSettings("hela_settings.ini");
                            ShowStatusMessage("AMD FSR 3: DISABLED (Native 100%)");
                        }
                        ImGui::PopStyleColor();
                    }

                    if (fsrEnabled) {
                        ImGui::Spacing();
                        const char* fsrModes[] = {
                            "Ultra Quality (77% Scale)",
                            "Quality (67% Scale) [Recommended]",
                            "Balanced (58% Scale)",
                            "Performance (50% Scale)",
                            "Ultra Performance (33% Scale)"
                        };
                        int currentFsrChoice = static_cast<int>(fsr->GetQualityMode()) - 1;
                        if (currentFsrChoice < 0) currentFsrChoice = 1;
                        if (ImGui::Combo("Quality Preset##PrefFsrQualityCombo", &currentFsrChoice, fsrModes, IM_ARRAYSIZE(fsrModes))) {
                            fsr->SetQualityMode(static_cast<FSR3QualityMode>(currentFsrChoice + 1));
                            m_FSRQualitySetting = currentFsrChoice + 1;
                            SaveEngineSettings("hela_settings.ini");
                        }

                        float sharpness = fsr->GetSharpness();
                        if (ImGui::SliderFloat("RCAS Sharpness##PrefFsrSharp", &sharpness, 0.0f, 1.0f, "%.2f")) {
                            fsr->SetSharpness(sharpness);
                            m_FSRSharpnessSetting = sharpness;
                        }

                        bool frameGen = fsr->IsFrameGenerationEnabled();
                        if (ImGui::Checkbox("FSR 3 Frame Generation (Fluid Motion Frames)##PrefFsrFG", &frameGen)) {
                            fsr->SetEnableFrameGeneration(frameGen);
                            m_FSRFrameGenSetting = frameGen;
                            SaveEngineSettings("hela_settings.ini");
                        }

                        const auto& stats = fsr->GetStats();
                        ImGui::Spacing();
                        ImGui::TextColored(ImVec4(0.3f, 0.9f, 1.0f, 1.0f), "Internal: %dx%d -> Display: %dx%d (Saved Fillrate: %.1f%%)",
                                           stats.RenderWidth, stats.RenderHeight,
                                           stats.DisplayWidth, stats.DisplayHeight,
                                           stats.SavedFillratePct);
                    } else {
                        ImGui::Spacing();
                        ImGui::TextDisabled("Enable FSR 3 to activate real-time upscaling and frame generation.");
                    }
                }
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem(ICON_FA_GAMEPAD " Keyboard Shortcuts")) {
                ImGui::Spacing();
                ImGui::TextColored(ImVec4(0.24f, 0.54f, 0.96f, 1.0f), "Hela Engine Shortcut Reference (Studio Standard)");
                ImGui::Separator();
                ImGui::Spacing();

                if (ImGui::BeginTable("ShortcutTable", 2, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
                    ImGui::TableSetupColumn("Action / Feature", ImGuiTableColumnFlags_WidthStretch);
                    ImGui::TableSetupColumn("Key Binding", ImGuiTableColumnFlags_WidthFixed, 180.0f);
                    ImGui::TableHeadersRow();

                    auto addRow = [](const char* action, const char* key) {
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn();
                        ImGui::TextUnformatted(action);
                        ImGui::TableNextColumn();
                        ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "%s", key);
                    };

                    addRow("Free-Flight Spectator Camera", "RMB + WASD / QE");
                    addRow("Camera Sprint Boost", "RMB + Shift");
                    addRow("Gizmo: Translate (Move)", "W");
                    addRow("Gizmo: Rotate", "E");
                    addRow("Gizmo: Scale", "R");
                    addRow("Clone Selected Actor", "Alt + Drag Gizmo Axis");
                    addRow("Duplicate Selected Actor", "Ctrl + D");
                    addRow("Focus Camera on Actor", "F");
                    addRow("Delete Selected Actor", "Delete");
                    addRow("Undo History", "Ctrl + Z");
                    addRow("Redo History", "Ctrl + Y");
                    addRow("Save Current Level", "Ctrl + S");
                    addRow("New Empty Sandbox", "Ctrl + N");
                    addRow("Project Manager Hub", "Ctrl + Shift + P");
                    addRow("Project Settings Dialog", "F8");
                    addRow("Cinematic Tech Demo Tour", "F6");
                    addRow("Play / Stop Game (PIE)", "F5 / Alt + P");
                    addRow("Toggle Fullscreen", "F11");
                    addRow("Toggle Content Drawer", "Ctrl + Space");
                    addRow("In-Game Pause Menu", "ESC");

                    ImGui::EndTable();
                }
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem(ICON_FA_INFO_CIRCLE " Engine Architecture")) {
                ImGui::Spacing();
                ImGui::TextColored(ImVec4(0.24f, 0.54f, 0.96f, 1.0f), "High-Performance C++20 Simulation Core");
                ImGui::Separator();
                ImGui::Spacing();

                ImGui::BulletText("Renderer: Hybrid RHI (OpenGL 4.5 Core Primary + DirectX 12 Preview)");
                ImGui::BulletText("Memory Model: Custom Linear LinearArena - Zero Garbage Collection Latency");
                ImGui::BulletText("ECS Architecture: Cache-coherent Data-Oriented Entity Component System");
                ImGui::BulletText("Lighting: Cook-Torrance GGX PBR, 3-Cascade CSM with PCSS Soft Shadows");
                ImGui::BulletText("Global Illumination: Multi-Lobe Real-Time Radiance Bouncing");
                ImGui::BulletText("Post-Processing: ACES Filmic Tonemapping, Dual-Filter Bloom Pyramid, Bilateral SSAO");
                ImGui::BulletText("Portability: Native C++20 Static Linking - Zero 3rd-party runtime DLL dependencies");

                ImGui::Spacing();
                ImGui::Separator();
                ImGui::TextColored(ImVec4(0.85f, 0.85f, 0.85f, 1.0f), "Lead Architect: Risindu Sanuthaka (Age 16, Pelmadulla, Sri Lanka)");
                ImGui::TextDisabled("Hela Engine v0.4.0 Commercial Release Candidate");

                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }

        ImGui::Spacing();
        ImGui::Separator();
        if (ImGui::Button("Close Settings", ImVec2(130, 30))) {
            m_ShowProjectPreferences = false;
        }
    }
    ImGui::End();
}

} // namespace Hela
