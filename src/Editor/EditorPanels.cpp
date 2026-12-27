#include "EditorHelpers.h"
#include "../AI/McpServer.h"
#include "../Combat/SurvivalSystem.h"
#include "../RHI/RHIManager.h"
#include "../RHI/RenderDocCapture.h"
#include "../UI/SurvivalHudIcons.h"
#include "RenderHealth.h"

namespace Hela {

void EditorLayer::DrawOutlinerContent(Scene* scene, Camera3D& camera, float deltaTime, Renderer3D* renderer) {
    // Active Level Header Card
    std::string curPath = scene ? scene->GetCurrentScenePath() : "assets/scenes/empty_sandbox.hela";
    std::filesystem::path p(curPath);
    std::string sceneFileName = p.filename().string();

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.080f, 0.085f, 0.098f, 0.95f));
    ImGui::BeginChild("SceneHeaderStrip", ImVec2(0, 30.0f * ImGui::GetIO().FontGlobalScale), true, ImGuiWindowFlags_NoScrollbar);
    ImGui::TextDisabled("Map:  /Game/%s", sceneFileName.c_str());
    ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 8.0f, ImGui::GetWindowWidth() - 130.0f * ImGui::GetIO().FontGlobalScale));
    if (!m_OutlinerFloating) {
        if (ImGui::SmallButton(ICON_FA_EXTERNAL_LINK_ALT " Pop")) {
            m_OutlinerFloating = true;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Pop out Outliner into a floating multi-monitor window");
    } else {
        if (ImGui::SmallButton(ICON_FA_ARROW_CIRCLE_DOWN " Dock")) {
            m_OutlinerFloating = false;
            m_ShowRightSidebar = true;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Dock back into Right Sidebar");
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Open")) {
        m_ShowSceneDialog = true;
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::Spacing();

                // -------------------------------------------------------------
                // Action Buttons: [ + Add Actor ] [ Folder ] [ Delete ]
                // -------------------------------------------------------------
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7.0f, 3.0f));
                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 0.0f));

                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.043f, 0.290f, 0.400f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.071f, 0.431f, 0.561f, 1.0f));
                if (ImGui::SmallButton(" + Add Actor ")) {
                    ImGui::OpenPopup("AddActorMenu");
                }
                ImGui::PopStyleColor(2);
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Add a new Actor into the World");

                ImGui::SameLine();
                bool hasBoss = scene ? scene->HasBossEnemy() : false;
                if (hasBoss) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.086f, 0.125f, 0.180f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.30f, 0.22f, 0.24f, 1.0f));
                    if (ImGui::SmallButton(" Remove Enemy ")) {
                        if (scene) scene->RemoveBossEnemy();
                        if (renderer && renderer->GetRogueGuardian()) renderer->GetRogueGuardian()->SetEnabled(false);
                        ShowStatusMessage("Boss Enemy Removed: Blank Clean Mode Active!");
                    }
                    ImGui::PopStyleColor(2);
                } else {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.086f, 0.125f, 0.180f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.122f, 0.180f, 0.271f, 1.0f));
                    if (ImGui::SmallButton(" + Spawn Enemy ")) {
                        if (scene) scene->SpawnBossEnemy();
                        if (renderer && renderer->GetRogueGuardian()) renderer->GetRogueGuardian()->SetEnabled(true);
                        ShowStatusMessage("Spartan Boss Enemy Spawned!");
                    }
                    ImGui::PopStyleColor(2);
                }

                Vec3 spawnPos = camera.GetPosition() + camera.GetFront() * 3.5f;
                if (spawnPos.y < 0.2f) spawnPos.y = 0.5f;

                if (ImGui::BeginPopup("AddActorMenu")) {
                    ImGui::TextDisabled("Spawn Actor Class:");
                    ImGui::Separator();
                    if (ImGui::MenuItem("Empty Actor")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("Actor_" + std::to_string(scene->GetEntities().size() + 1));
                            e.GetTransform().Position = spawnPos;
                            m_SelectedEntityID = e.GetID();
                            ShowStatusMessage("Spawned Empty Actor");
                        }
                    }
                    if (ImGui::MenuItem("StaticMesh (Cube Actor)")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("CubeActor_" + std::to_string(scene->GetEntities().size() + 1));
                            e.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::RelicCyberGold, true, 1.0f));
                            e.GetTransform().Position = spawnPos;
                            m_SelectedEntityID = e.GetID();
                            ShowStatusMessage("Spawned Cube Actor");
                        }
                    }
                    if (ImGui::MenuItem("StaticMesh (Cylinder Pillar)")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("PillarActor_" + std::to_string(scene->GetEntities().size() + 1));
                            e.AddMesh(MeshComponent(MeshShape::Cylinder, PBRMaterialType::PillarMarble, true, 1.0f));
                            e.GetTransform().Position = spawnPos;
                            m_SelectedEntityID = e.GetID();
                            ShowStatusMessage("Spawned Pillar Actor");
                        }
                    }
                    if (ImGui::MenuItem("StaticMesh (Sphere Actor)")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("SphereActor_" + std::to_string(scene->GetEntities().size() + 1));
                            e.AddMesh(MeshComponent(MeshShape::Sphere, PBRMaterialType::RelicCyberGold, true, 1.0f));
                            e.GetTransform().Position = spawnPos;
                            m_SelectedEntityID = e.GetID();
                            ShowStatusMessage("Spawned Sphere Actor");
                        }
                    }
                    if (ImGui::MenuItem("StaticMesh (Arcane Blade)")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("ArcaneBladeActor_" + std::to_string(scene->GetEntities().size() + 1));
                            e.AddMesh(MeshComponent("assets/models/arcane_blade.obj", PBRMaterialType::RelicCyberGold));
                            e.GetTransform().Position = spawnPos;
                            m_SelectedEntityID = e.GetID();
                            ShowStatusMessage("Spawned Arcane Blade Actor");
                        }
                    }
                    ImGui::Separator();
                    if (ImGui::MenuItem("PointLight Component")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("PointLightActor_" + std::to_string(scene->GetEntities().size() + 1));
                            e.AddPointLight(PointLightComponent({1.0f, 0.85f, 0.4f}, 3.0f, 10.0f, false));
                            e.GetTransform().Position = spawnPos + Vec3(0, 1, 0);
                            m_SelectedEntityID = e.GetID();
                            ShowStatusMessage("Spawned Point Light Actor");
                        }
                    }
                    if (ImGui::MenuItem(ICON_FA_BOLT " SpotLight Actor (3D Studio Spotlight)")) {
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
                    if (ImGui::MenuItem(ICON_FA_CROSSHAIRS " Player Start Actor (3D Spawn Rig)")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("PlayerStart_" + std::to_string(scene->GetEntities().size() + 1));
                            e.GetTransform().Position = Vec3(spawnPos.x, std::max(spawnPos.y - 0.5f, -0.5f), spawnPos.z);
                            e.GetTransform().Rotation = { 0.0f, -(camera.GetYaw() + 90.0f), 0.0f };
                            m_SelectedEntityID = e.GetID();
                            ShowStatusMessage("Spawned 3D Player Start Actor");
                        }
                    }
                    if (ImGui::MenuItem(ICON_FA_BOX " Trigger Volume (3D Box Zone)")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("TriggerVolume_" + std::to_string(scene->GetEntities().size() + 1));
                            if (auto* rec = scene->FindRecord(e.GetID())) {
                                rec->HasTriggerVolume = true;
                                rec->TriggerVolume.Extents = {2.0f, 1.5f, 2.0f};
                            }
                            e.GetTransform().Position = spawnPos;
                            m_SelectedEntityID = e.GetID();
                            ShowStatusMessage("Spawned 3D Trigger Volume");
                        }
                    }
                    if (ImGui::MenuItem(ICON_FA_CAMERA " Camera Actor (3D Cinema Camera)")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("CameraActor_" + std::to_string(scene->GetEntities().size() + 1));
                            CameraComponent camComp;
                            camComp.FOV = 60.0f;
                            camComp.IsPrimary = true;
                            e.AddCamera(camComp);
                            e.GetTransform().Position = spawnPos;
                            e.GetTransform().Rotation = { camera.GetPitch(), -(camera.GetYaw() + 90.0f), 0.0f };
                            SetSelectedEntityID(e.GetID());
                            ShowStatusMessage("Spawned 3D Cinema Camera Actor");
                        }
                    }
                    if (ImGui::MenuItem(ICON_FA_SLIDERS_H " Post Process Volume (3D Box)")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("PostProcessVolume_" + std::to_string(scene->GetEntities().size() + 1));
                            PostProcessVolumeComponent pp;
                            pp.Extents = {6.0f, 4.0f, 6.0f};
                            e.AddPostProcessVolume(pp);
                            e.GetTransform().Position = spawnPos;
                            SetSelectedEntityID(e.GetID());
                            ShowStatusMessage("Spawned 3D Post Process Volume");
                        }
                    }
                    if (ImGui::MenuItem(ICON_FA_SUN " Global Post Process (Unbound)")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("GlobalPostProcess_" + std::to_string(scene->GetEntities().size() + 1));
                            PostProcessVolumeComponent pp;
                            pp.IsUnbound = true;
                            e.AddPostProcessVolume(pp);
                            e.GetTransform().Position = spawnPos;
                            SetSelectedEntityID(e.GetID());
                            ShowStatusMessage("Spawned Global Unbound Post Process Volume");
                        }
                    }
                    if (ImGui::MenuItem(ICON_FA_VOLUME_UP " Ambient Sound Actor (3D Spatial Audio)")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("AmbientSound_" + std::to_string(scene->GetEntities().size() + 1));
                            AudioSourceComponent asc("assets/audio/fire.wav", 1.0f, true);
                            asc.Spatial3D = true;
                            asc.MinDistance = 1.5f;
                            asc.MaxDistance = 20.0f;
                            e.AddAudioSource(asc);
                            e.GetTransform().Position = spawnPos;
                            SetSelectedEntityID(e.GetID());
                            ShowStatusMessage("Spawned 3D Spatial Audio Actor");
                        }
                    }
                    if (ImGui::MenuItem(ICON_FA_MAGIC " Campfire Particle Emitter")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("CampfireFX_" + std::to_string(scene->GetEntities().size() + 1));
                            ParticleEmitterComponent pe;
                            pe.Type = EmitterEffectType::CampfireFlame;
                            pe.SpawnRate = 45.0f;
                            e.AddParticleEmitter(pe);
                            e.GetTransform().Position = spawnPos;
                            SetSelectedEntityID(e.GetID());
                            ShowStatusMessage("Spawned Campfire Particle Emitter");
                        }
                    }
                    if (ImGui::MenuItem(ICON_FA_MAGIC " Magic Portal Emitter")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("MagicPortalFX_" + std::to_string(scene->GetEntities().size() + 1));
                            ParticleEmitterComponent pe;
                            pe.Type = EmitterEffectType::MagicPortal;
                            pe.SpawnRate = 50.0f;
                            e.AddParticleEmitter(pe);
                            e.GetTransform().Position = spawnPos;
                            SetSelectedEntityID(e.GetID());
                            ShowStatusMessage("Spawned Magic Portal Emitter");
                        }
                    }
                    if (ImGui::MenuItem(ICON_FA_PAINT_BRUSH " Projected Decal Actor")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("DecalActor_" + std::to_string(scene->GetEntities().size() + 1));
                            e.AddDecal(DecalComponent("assets/textures/rune_circle.png", {3.0f, 2.0f, 3.0f}, {0.2f, 0.85f, 1.0f}));
                            e.GetTransform().Position = spawnPos + Vec3(0.0f, 0.5f, 0.0f);
                            SetSelectedEntityID(e.GetID());
                            ShowStatusMessage("Spawned 3D Projected Decal Actor");
                        }
                    }
                    if (ImGui::MenuItem("SK_Mannequin Character Rig")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("SK_Mannequin_" + std::to_string(scene->GetEntities().size() + 1));
                            e.AddMesh(MeshComponent("assets/models/mannequin.obj", PBRMaterialType::RelicCyberGold));
                            e.GetTransform().Position = spawnPos;
                            m_SelectedEntityID = e.GetID();
                            ShowStatusMessage("Spawned Character Rig");
                        }
                    }
                    if (ImGui::MenuItem("Destructible Ceramic Urn")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("DestructibleUrn_" + std::to_string(scene->GetEntities().size() + 1));
                            e.AddMesh(MeshComponent("assets/models/ancient_urn.obj", PBRMaterialType::PillarMarble));
                            e.GetTransform().Position = spawnPos;
                            m_SelectedEntityID = e.GetID();
                            ShowStatusMessage("Spawned Destructible Urn");
                        }
                    }
                    ImGui::Separator();
                    ImGui::TextDisabled("Gameplay & Interactables:");
                    if (ImGui::MenuItem("Door Actor (Interactable)")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("DoorActor_" + std::to_string(scene->GetEntities().size() + 1));
                            e.GetTransform().Position = spawnPos;
                            e.GetTransform().Scale = {1.2f, 2.4f, 0.15f};
                            MeshComponent mc(MeshShape::Cube, PBRMaterialType::TeakWood);
                            e.AddMesh(mc);
                            InteractiveComponent ic(InteractiveType::Door, "[E] Open Door");
                            ic.ClosedYaw = e.GetTransform().Rotation.y;
                            e.AddInteractive(ic);
                            e.FitColliderToMesh();
                            m_SelectedEntityID = e.GetID();
                            ShowStatusMessage("Spawned Interactive Door Actor");
                        }
                    }
                    if (ImGui::MenuItem("Treasure Chest (Interactable)")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("TreasureChest_" + std::to_string(scene->GetEntities().size() + 1));
                            e.GetTransform().Position = spawnPos;
                            e.GetTransform().Scale = {0.9f, 0.6f, 0.7f};
                            MeshComponent mc(MeshShape::Cube, PBRMaterialType::RelicCyberGold);
                            e.AddMesh(mc);
                            InteractiveComponent ic(InteractiveType::Chest, "[E] Search Chest");
                            ic.ItemReward = "Golden Key";
                            ic.ItemCount = 1;
                            e.AddInteractive(ic);
                            e.FitColliderToMesh();
                            m_SelectedEntityID = e.GetID();
                            ShowStatusMessage("Spawned Treasure Chest Actor");
                        }
                    }
                    if (ImGui::MenuItem("Health Potion Pickup (Interactable)")) {
                        if (scene) {
                            Entity e = scene->CreateEntity("HealthPotionPickup_" + std::to_string(scene->GetEntities().size() + 1));
                            e.GetTransform().Position = spawnPos;
                            e.GetTransform().Scale = {0.3f, 0.45f, 0.3f};
                            MeshComponent mc(MeshShape::Cylinder, PBRMaterialType::RelicCyberGold);
                            e.AddMesh(mc);
                            InteractiveComponent ic(InteractiveType::PickupItem, "[E] Take Health Potion");
                            ic.ItemReward = "Health Potion";
                            ic.ItemCount = 1;
                            e.AddInteractive(ic);
                            e.FitColliderToMesh();
                            m_SelectedEntityID = e.GetID();
                            ShowStatusMessage("Spawned Health Potion Pickup");
                        }
                    }
                    ImGui::EndPopup();
                }
                ImGui::SameLine();

                if (ImGui::SmallButton(" Folder ")) {
                    ShowStatusMessage("Created New Outliner Folder");
                }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Organize Actors into Folders");
                ImGui::SameLine();

                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.086f, 0.125f, 0.180f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.42f, 0.18f, 0.20f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.88f, 0.60f, 0.60f, 1.0f));
                if (ImGui::SmallButton(" Del ")) {
                    if (scene && m_SelectedEntityID != 0) {
                        scene->DestroyEntity(Entity(m_SelectedEntityID, scene));
                        m_SelectedEntityID = 0;
                    }
                }
                ImGui::PopStyleColor(3);
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Delete Selected Actor (Del)");

                ImGui::PopStyleVar(3);
                ImGui::Spacing();

                // -------------------------------------------------------------
                // Filter Bar with Clear Button 'X'
                // -------------------------------------------------------------
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 28.0f);
                ImGui::InputTextWithHint("##nodesearch", "Search Objects...", m_EntitySearchFilter, sizeof(m_EntitySearchFilter));
                ImGui::SameLine();
                if (ImGui::SmallButton("X")) {
                    m_EntitySearchFilter[0] = '\0';
                }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("Clear Search Filter");

                // Category Filter Pills
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(5.0f, 2.0f));
                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3.0f, 0.0f));

                auto pushFilterPill = [&](int filterId, const char* name) {
                    if (m_OutlinerFilterType == filterId) {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.055f, 0.420f, 0.780f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
                    } else {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.125f, 0.140f, 0.170f, 0.85f));
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.60f, 0.65f, 0.72f, 1.0f));
                    }
                    if (ImGui::SmallButton(name)) m_OutlinerFilterType = filterId;
                    ImGui::PopStyleColor(2);
                };
                pushFilterPill(0, " All ");
                ImGui::SameLine();
                pushFilterPill(1, " Meshes ");
                ImGui::SameLine();
                pushFilterPill(2, " Lights ");
                ImGui::SameLine();
                pushFilterPill(3, " Props ");
                ImGui::PopStyleVar(3);
                ImGui::Separator();

                // -------------------------------------------------------------
                // Node Tree Hierarchy Scrollable Canvas
                // -------------------------------------------------------------
                if (scene) {
                    ImGui::BeginChild("HelaActorTreeScroll", ImVec2(0, 0), false);
                    std::string filterLower = m_EntitySearchFilter;
                    std::transform(filterLower.begin(), filterLower.end(), filterLower.begin(), ::tolower);

                    // Root World item
                    ImGui::TextColored(ImVec4(0.92f, 0.94f, 0.96f, 1.0f), "World (LevelRoot)");

                    // Foliage Collection Collapsible Header in Outliner
                    int foliageActorCount = 0;
                    for (const auto& e : scene->GetEntities()) {
                        if (e.Tag.Tag.rfind("Foliage_", 0) == 0) foliageActorCount++;
                    }

                    if (foliageActorCount > 0 && filterLower.empty()) {
                        ImGui::TextDisabled("     ");
                        ImGui::SameLine();
                        ImGui::TextColored(ImVec4(0.35f, 0.85f, 0.45f, 1.0f), ICON_FA_TREE " Foliage Instances (%d items)", foliageActorCount);
                        ImGui::SameLine();
                        if (ImGui::SmallButton("Clear##OutlinerClearFoliage")) {
                            std::vector<uint32_t> toDel;
                            for (const auto& e : scene->GetEntities()) {
                                if (e.Tag.Tag.rfind("Foliage_", 0) == 0) toDel.push_back(e.ID);
                            }
                            for (uint32_t id : toDel) scene->DestroyEntity(Entity(id, scene));
                            ShowStatusMessage("Cleared all foliage instances!");
                        }
                    }

                    for (auto& entity : scene->GetEntities()) {
                        // Skip individual foliage instances in Outliner to keep UI at maximum framerate!
                        if (filterLower.empty() && entity.Tag.Tag.rfind("Foliage_", 0) == 0) continue;

                        // Type filter
                        if (m_OutlinerFilterType == 1 && (!entity.HasMesh || entity.Mesh.Shape != MeshShape::CustomModel)) continue;
                        if (m_OutlinerFilterType == 2 && !entity.HasPointLight) continue;
                        if (m_OutlinerFilterType == 3 && !entity.HasInteractive) continue;

                        if (!filterLower.empty()) {
                            std::string tagLower = entity.Tag.Tag;
                            std::transform(tagLower.begin(), tagLower.end(), tagLower.begin(), ::tolower);
                            if (tagLower.find(filterLower) == std::string::npos) continue;
                        }

                        // Determine UE5 semantic Actor classification with colorful icons
                        const char* icon = ICON_FA_BOX " ";
                        const char* typeBadge = "Actor";
                        ImVec4 badgeCol = ImVec4(0.60f, 0.65f, 0.75f, 1.0f);

                        if (entity.HasPointLight && entity.HasMesh) {
                            icon = ICON_FA_FIRE " ";
                            typeBadge = "BrazierLight";
                            badgeCol = ImVec4(1.0f, 0.55f, 0.20f, 1.0f); // Radiant flame orange
                        } else if (entity.HasPointLight) {
                            icon = ICON_FA_LIGHTBULB " ";
                            typeBadge = "PointLight";
                            badgeCol = ImVec4(1.0f, 0.84f, 0.25f, 1.0f); // Warm golden lightbulb
                        } else if (entity.HasMesh && entity.Mesh.Shape == MeshShape::CustomModel) {
                            if (entity.Tag.Tag.find("Tree") != std::string::npos || entity.Tag.Tag.find("Sapling") != std::string::npos) {
                                icon = ICON_FA_TREE " ";
                                typeBadge = "FoliageActor";
                                badgeCol = ImVec4(0.35f, 0.88f, 0.45f, 1.0f); // Foliage green
                            } else if (entity.Tag.Tag.find("Manny") != std::string::npos || entity.Tag.Tag.find("Mannequin") != std::string::npos ||
                                       entity.Tag.Tag.find("Infected") != std::string::npos || entity.Tag.Tag.find("Enemy") != std::string::npos ||
                                       entity.Tag.Tag.find("Player") != std::string::npos) {
                                icon = ICON_FA_USER " ";
                                typeBadge = "Character";
                                badgeCol = ImVec4(0.35f, 0.85f, 0.95f, 1.0f); // Character cyan
                            } else {
                                icon = ICON_FA_CUBES " ";
                                typeBadge = "StaticMeshActor";
                                badgeCol = ImVec4(0.42f, 0.68f, 0.88f, 1.0f); // StaticMesh sky blue
                            }
                        } else if (entity.HasMesh) {
                            icon = ICON_FA_CUBE " ";
                            typeBadge = "BasicShape";
                            badgeCol = ImVec4(0.48f, 0.72f, 0.95f, 1.0f);
                        } else if (entity.HasInteractive) {
                            icon = ICON_FA_HAND_POINTER " ";
                            typeBadge = "InteractiveProp";
                            badgeCol = ImVec4(0.45f, 0.88f, 0.62f, 1.0f);
                        } else if (entity.Tag.Tag.find("Camera") != std::string::npos) {
                            icon = ICON_FA_CAMERA " ";
                            typeBadge = "CameraActor";
                            badgeCol = ImVec4(0.40f, 0.75f, 1.0f, 1.0f);
                        } else if (entity.Tag.Tag.find("Audio") != std::string::npos || entity.Tag.Tag.find("Sound") != std::string::npos) {
                            icon = ICON_FA_VOLUME_UP " ";
                            typeBadge = "AudioActor";
                            badgeCol = ImVec4(0.85f, 0.45f, 0.95f, 1.0f);
                        }

                        ImGui::PushID(static_cast<int>(entity.ID));

                        // Tree hierarchy guide line
                        ImGui::TextDisabled("     ");
                        ImGui::SameLine();

                        // Visibility toggle â€” custom-drawn eye glyph (UE5 outliner style)
                        {
                            ImVec2 eyePos = ImGui::GetCursorScreenPos();
                            const float eyeW = 20.0f, eyeH = 20.0f;
                            bool eyeClicked = ImGui::InvisibleButton("##ActorVis", ImVec2(eyeW, eyeH));
                            bool eyeHovered = ImGui::IsItemHovered();
                            if (eyeClicked) entity.Tag.Active = !entity.Tag.Active;
                            if (eyeHovered) ImGui::SetTooltip(entity.Tag.Active ? "Hide Actor in Viewport" : "Show Actor in Viewport");

                            ImDrawList* edl = ImGui::GetWindowDrawList();
                            ImVec2 ec(eyePos.x + eyeW * 0.5f, eyePos.y + eyeH * 0.5f);
                            const float erx = 6.0f, ery = 3.6f;
                            bool visState = entity.Tag.Active;
                            ImU32 eyeCol = visState
                                ? (eyeHovered ? IM_COL32(232, 240, 250, 255) : IM_COL32(178, 194, 216, 232))
                                : IM_COL32(96, 106, 122, 170);
                            edl->AddBezierQuadratic(ImVec2(ec.x - erx, ec.y), ImVec2(ec.x, ec.y - ery * 1.9f), ImVec2(ec.x + erx, ec.y), eyeCol, 1.35f);
                            edl->AddBezierQuadratic(ImVec2(ec.x - erx, ec.y), ImVec2(ec.x, ec.y + ery * 1.9f), ImVec2(ec.x + erx, ec.y), eyeCol, 1.35f);
                            if (visState) {
                                edl->AddCircleFilled(ec, 2.3f, eyeCol);
                            } else {
                                edl->AddLine(ImVec2(ec.x - erx * 0.95f, ec.y + ery * 1.4f), ImVec2(ec.x + erx * 0.95f, ec.y - ery * 1.4f), eyeCol, 1.4f);
                            }
                        }
                        ImGui::SameLine();

                        std::string label = std::string(icon) + entity.Tag.Tag;
                        bool isSelected = IsEntitySelected(entity.ID);

                        if (isSelected) {
                            ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.055f, 0.400f, 0.790f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.96f, 0.98f, 1.0f));
                        }

                        if (ImGui::Selectable(label.c_str(), isSelected, ImGuiSelectableFlags_None, ImVec2(0, 22.0f))) {
                            SelectEntity(entity.ID, ImGui::GetIO().KeyCtrl);
                        }

                        // Right-click context popup
                        std::string ctxId = "NodeCtx_" + std::to_string(entity.ID);
                        if (ImGui::BeginPopupContextItem(ctxId.c_str())) {
                            if (!IsEntitySelected(entity.ID)) {
                                SelectEntity(entity.ID, false);
                            }
                            if (m_MultiSelectedIDs.size() >= 2) {
                                if (ImGui::MenuItem(ICON_FA_LAYER_GROUP " Group Selected Actors", "Ctrl+G")) {
                                    GroupSelectedActors(scene);
                                }
                                ImGui::Separator();
                            }
                            if (ImGui::MenuItem("Focus Camera", "F")) {
                                FocusOnEntity(scene, camera);
                            }
                            if (ImGui::MenuItem("Duplicate Actor", "Ctrl+D")) {
                                DuplicateEntity(scene);
                            }
                            if (ImGui::MenuItem("Delete Actor", "Del")) {
                                scene->DestroyEntity(Entity(entity.ID, scene));
                                SetSelectedEntityID(0);
                            }
                            ImGui::EndPopup();
                        }

                        // Double click focuses camera
                        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) {
                            m_SelectedEntityID = entity.ID;
                            FocusOnEntity(scene, camera);
                        }

                        if (isSelected) {
                            ImGui::PopStyleColor(2);
                            ImVec2 pMin = ImGui::GetItemRectMin();
                            ImVec2 pMax = ImGui::GetItemRectMax();
                            ImDrawList* dl = ImGui::GetWindowDrawList();
                            // Electric sapphire active selection stripe
                            dl->AddRectFilled(ImVec2(pMin.x, pMin.y + 1.0f), ImVec2(pMin.x + 3.5f, pMax.y - 1.0f),
                                              IM_COL32(14, 107, 217, 255), 2.0f);
                        }

                        // Right-aligned semantic category pill chip
                        float chipW = ImGui::CalcTextSize(typeBadge).x + 10.0f;
                        ImGui::SameLine(ImGui::GetWindowWidth() - chipW - 20.0f);
                        ImGui::TextColored(badgeCol, "%s", typeBadge);

                        ImGui::PopID();
                    }
                    ImGui::EndChild();
                }
}

void EditorLayer::DrawRightSidebar(Scene* scene, Camera3D& camera, float deltaTime, Renderer3D* renderer) {
    ImGuiIO& io = ImGui::GetIO();
    float topBarH = 32.0f;
    float botBarH = 28.0f;
    float width = m_RightDockWidth;

    // Keep viewport/HUD telemetry current even when the Stats tab is closed.
    m_AverageFPS = (deltaTime > 0.0f) ? (1.0f / deltaTime) : 60.0f;
    m_FrameTimeHistory[m_FrameTimeIndex] = deltaTime * 1000.0f;
    m_FrameTimeIndex = (m_FrameTimeIndex + 1) % 60;

    // Floating World Outliner Window (Multi-Monitor support)
    if (m_OutlinerFloating) {
        ImGui::SetNextWindowSize(ImVec2(360.0f, 560.0f), ImGuiCond_FirstUseEver);
        if (ImGui::Begin(ICON_FA_LAYER_GROUP " World Outliner###FloatingOutliner", &m_OutlinerFloating, ImGuiWindowFlags_None)) {
            DrawOutlinerContent(scene, camera, deltaTime, renderer);
        }
        ImGui::End();
    }

    if (!m_ShowRightSidebar || m_OutlinerFloating) return;

    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - width, topBarH));
    ImGui::SetNextWindowSize(ImVec2(width, io.DisplaySize.y - topBarH - botBarH));

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar |
                            ImGuiWindowFlags_NoBringToFrontOnFocus;

    if (ImGui::Begin("##HelaOutlinerDock", nullptr, flags)) {
        if (ImGui::BeginTabBar("HelaRightTabs", ImGuiTabBarFlags_FittingPolicyScroll | ImGuiTabBarFlags_TabListPopupButton)) {
            // TAB 1: World Outliner
            if (ImGui::BeginTabItem(ICON_FA_LAYER_GROUP " Outliner")) {
                DrawOutlinerContent(scene, camera, deltaTime, renderer);
                ImGui::EndTabItem();
            }

            // TAB 2: Live frame and device statistics. Do not invent GPU values.
            if (ImGui::BeginTabItem(ICON_FA_BOLT " Stats")) {
                ImGui::TextColored(ImVec4(0.58f, 0.86f, 0.64f, 1.0f), "Framerate: %.1f FPS", m_AverageFPS);
                ImGui::Text("Frame Time: %.2f ms", deltaTime * 1000.0f);
                ImGui::PlotLines("##frametime", m_FrameTimeHistory, 60, m_FrameTimeIndex, nullptr, 0.0f, 33.3f, ImVec2(275, 45));

                // Genuine hardware timing from the renderer's GL_TIME_ELAPSED
                // query: this is what separates a CPU-bound frame from a
                // GPU-bound one instead of guessing from the wall interval.
                if (renderer) {
                    if (renderer->HasGpuFrameTime()) {
                        const float gpuMs = renderer->GetGpuFrameTimeMs();
                        ImGui::TextColored(ImVec4(0.55f, 0.82f, 0.94f, 1.0f), "GPU: %.2f ms (GL_TIME_ELAPSED)", gpuMs);
                        const float frameMs = deltaTime * 1000.0f;
                        if (frameMs > 0.0f) {
                            float gpuShare = (gpuMs / frameMs) * 100.0f;
                            if (gpuShare < 0.0f) gpuShare = 0.0f;
                            if (gpuShare > 100.0f) gpuShare = 100.0f;
                            ImGui::Text("GPU share of the frame: %.0f%%", gpuShare);
                            ImGui::TextDisabled("%s", gpuShare > 85.0f
                                ? "GPU-bound: lower resolution or heavy effects first."
                                : "Not GPU-bound: CPU draw submission is the limit.");
                        }
                    } else {
                        ImGui::TextDisabled("GPU: waiting for the first GL_TIME_ELAPSED sample");
                    }
                }

                ImGui::Separator();
                ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "Active Renderer");
                auto& rhi = Hela::RHI::RHIManager::Get();
                const auto& caps = rhi.GetCaps();
                ImGui::Text("API: %s", Hela::RHI::GraphicsAPIToString(rhi.GetActiveAPI()));
                ImGui::Text("GPU: %s", caps.DeviceName.c_str());
                if (caps.DedicatedVideoMemory > 0) {
                    ImGui::Text("Dedicated VRAM: %llu MB", static_cast<unsigned long long>(caps.DedicatedVideoMemory / (1024 * 1024)));
                } else {
                    ImGui::TextDisabled("Dedicated VRAM: not reported by driver");
                }
                ImGui::Text("DX12 hardware support: %s", rhi.HasHardwareD3D12() ? "Available" : "Not detected");
                ImGui::EndTabItem();
            }

            // TAB 3: Evidence-based frame health and actionable, conservative advice.
            if (ImGui::BeginTabItem("Visual Doctor")) {
                const float frameTimeMs = deltaTime * 1000.0f;
                const RenderHealthStatus health = ClassifyRenderHealth(m_AverageFPS, frameTimeMs);
                ImVec4 healthColor(0.68f, 0.72f, 0.70f, 1.0f);
                switch (health) {
                    case RenderHealthStatus::Healthy: healthColor = ImVec4(0.38f, 0.84f, 0.52f, 1.0f); break;
                    case RenderHealthStatus::Warning: healthColor = ImVec4(1.0f, 0.72f, 0.24f, 1.0f); break;
                    case RenderHealthStatus::Critical: healthColor = ImVec4(1.0f, 0.35f, 0.30f, 1.0f); break;
                    case RenderHealthStatus::Unavailable: break;
                }
                ImGui::TextColored(healthColor, "%s", RenderHealthLabel(health));
                ImGui::TextWrapped("%s", RenderHealthAdvice(health));
                ImGui::Separator();

                if (health != RenderHealthStatus::Unavailable) {
                    ImGui::Text("Frame interval: %.2f ms", frameTimeMs);
                    ImGui::Text("Frame rate: %.1f FPS", m_AverageFPS);
                } else {
                    ImGui::TextDisabled("Waiting for a valid frame-time sample");
                }
                ImGui::TextDisabled("Target: 30 FPS or better; critical below 20 FPS or at 50 ms/frame.");
                ImGui::Separator();

                if (renderer && renderer->HasGpuFrameTime()) {
                    ImGui::Text("GPU work: %.2f ms per frame (GL_TIME_ELAPSED)", renderer->GetGpuFrameTimeMs());
                } else {
                    ImGui::TextDisabled("GPU work: no hardware timer sample yet");
                }

                ImGui::Text("Scene entities: %zu", scene ? scene->GetEntities().size() : 0);
                auto& rhi = Hela::RHI::RHIManager::Get();
                const auto& caps = rhi.GetCaps();
                ImGui::Text("Backend: %s", Hela::RHI::GraphicsAPIToString(rhi.GetActiveAPI()));
                ImGui::Text("GPU: %s", caps.DeviceName.c_str());
                ImGui::TextDisabled("Pixel/image correctness is not verified here; GPU time is measured above when the backend exposes a timer.");
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::End();
}


void EditorLayer::DrawLeftSidebar(Scene* scene, Renderer3D& renderer, Camera3D& camera, float deltaTime, AudioEngine* audio) {
    ImGuiIO& io = ImGui::GetIO();
    float topBarH = 32.0f;
    float botBarH = 28.0f;
    float width = m_LeftDockWidth;

    // Floating Details / Inspector Window (Multi-Monitor support)
    if (m_DetailsFloating) {
        ImGui::SetNextWindowSize(ImVec2(400.0f, 620.0f), ImGuiCond_FirstUseEver);
        if (ImGui::Begin(ICON_FA_SLIDERS_H " Details Panel###FloatingDetails", &m_DetailsFloating, ImGuiWindowFlags_None)) {
            DrawLeftSidebarContent(scene, renderer, camera, deltaTime, audio);
        }
        ImGui::End();
    }

    if (!m_ShowLeftSidebar || m_DetailsFloating) return;

    ImGui::SetNextWindowPos(ImVec2(0.0f, topBarH));
    ImGui::SetNextWindowSize(ImVec2(width, io.DisplaySize.y - topBarH - botBarH));

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar |
                            ImGuiWindowFlags_NoBringToFrontOnFocus;

    if (ImGui::Begin("##HelaDetailsDock", nullptr, flags)) {
        DrawLeftSidebarContent(scene, renderer, camera, deltaTime, audio);
    }
    ImGui::End();
}

void EditorLayer::DrawBottomStatusBar(Scene* scene, float deltaTime) {
    ImGuiIO& io = ImGui::GetIO();
    float botBarH = 28.0f;

    ImGui::SetNextWindowPos(ImVec2(0.0f, io.DisplaySize.y - botBarH));
    ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x, botBarH));

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar |
                            ImGuiWindowFlags_NoScrollbar;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 3.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.024f, 0.035f, 0.063f, 1.0f)); // #060910 Command bar
    if (ImGui::Begin("##HelaBottomStatusBar", nullptr, flags)) {
        // NEXUS CHROME: plasma hairline hugging the top edge of the status deck
        {
            ImDrawList* sbDrawList = ImGui::GetWindowDrawList();
            const ImVec2 sbPos = ImGui::GetWindowPos();
            const ImVec2 sbSize = ImGui::GetWindowSize();
            sbDrawList->AddRectFilledMultiColor(
                ImVec2(sbPos.x, sbPos.y), ImVec2(sbPos.x + sbSize.x * 0.6f, sbPos.y + 1.5f),
                IM_COL32(56, 189, 248, 120), IM_COL32(167, 139, 250, 80),
                IM_COL32(167, 139, 250, 80), IM_COL32(56, 189, 248, 120));
            sbDrawList->AddRectFilledMultiColor(
                ImVec2(sbPos.x + sbSize.x * 0.6f, sbPos.y), ImVec2(sbPos.x + sbSize.x, sbPos.y + 1.5f),
                IM_COL32(167, 139, 250, 80), IM_COL32(56, 189, 248, 0),
                IM_COL32(56, 189, 248, 0), IM_COL32(167, 139, 250, 80));
        }
        // Content Drawer Toggle Button
        ImGui::PushStyleColor(ImGuiCol_Button, m_ShowContentDrawer ? ImVec4(0.043f, 0.290f, 0.400f, 1.0f) : ImVec4(0.086f, 0.125f, 0.180f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, m_ShowContentDrawer ? ImVec4(0.071f, 0.431f, 0.561f, 1.0f) : ImVec4(0.122f, 0.180f, 0.271f, 1.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 3.0f));

        if (ImGui::SmallButton("Content Drawer  (Ctrl+Space)")) {
            m_ShowContentDrawer = !m_ShowContentDrawer;
        }
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Toggle Content Drawer (Ctrl+Space)");

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();

        // Output Log Drawer Pill
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.086f, 0.125f, 0.180f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.122f, 0.180f, 0.271f, 1.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 3.0f));
        if (ImGui::SmallButton("Output Log")) {
            m_ShowContentDrawer = true;
            m_SelectedDrawerTab = 3;
            m_ActiveWorkspaceTab = 1;
        }
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Open Output Log (Console & Build Messages)");

        ImGui::SameLine();
        if (ImGui::SmallButton("Gemini Studio")) {
            m_ShowContentDrawer = true;
            m_SelectedDrawerTab = 2;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Open Google Gemini AI 3D Level & Blueprint Studio");
        ImGui::SameLine();
        {
            const bool mcpOnline = (m_McpServer && m_McpServer->IsRunning());
            const int mcpPort = m_McpServer ? m_McpServer->GetPort() : 47821;
            char mcpBadge[48];
            std::snprintf(mcpBadge, sizeof(mcpBadge), mcpOnline ? "MCP:%d" : "MCP:Off", mcpPort);
            ImGui::PushStyleColor(ImGuiCol_Text, mcpOnline ? ImVec4(0.30f, 0.90f, 0.45f, 1.0f) : ImVec4(0.75f, 0.55f, 0.40f, 1.0f));
            if (ImGui::SmallButton(mcpBadge)) {
                m_ShowAICoDirectorWindow = !m_ShowAICoDirectorWindow;
            }
            ImGui::PopStyleColor();
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Antigravity Live MCP Server (%s) - Click to open AI Co-Director & Setup",
                                  mcpOnline ? "listening on 127.0.0.1" : "not running");
            }
        }

        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_FA_CUBE " Sketchfab")) {
            m_ShowContentDrawer = true;
            m_SelectedDrawerTab = 4;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Open Sketchfab Free 3D Models Library in Content Drawer");

        ImGui::SameLine();
        if (ImGui::SmallButton(ICON_FA_STORE " Marketplace (F2)")) {
            m_ShowAssetHubWindow = !m_ShowAssetHubWindow;
            ShowStatusMessage(m_ShowAssetHubWindow ? "Opened HELA Asset Hub & Marketplace (F2)" : "Closed Marketplace.");
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Open HELA Unified Asset Marketplace (PolyHaven, Sketchfab, AmbientCG, Freesound) (F2)");

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();

        // Recent status or ready indicator
        if (m_StatusMessageTimer > 0.0f && !m_StatusMessage.empty()) {
            ImGui::TextColored(ImVec4(0.55f, 0.85f, 0.62f, 1.0f), "%s", m_StatusMessage.c_str());
        } else {
            ImGui::TextDisabled("Ready");
        }

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        ImGui::TextDisabled("Actors: %zu", scene ? scene->GetEntities().size() : 0);

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.55f, 0.82f, 0.62f, 1.0f), "%.0f FPS (%.1f ms)", m_AverageFPS, (m_AverageFPS > 0.0f ? 1000.0f / m_AverageFPS : 16.6f));

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        ImGui::TextDisabled("16 MB Arena (O(1))");

        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        auto& rhi = Hela::RHI::RHIManager::Get();
        const char* rhiName = (rhi.GetActiveAPI() == Hela::RHI::GraphicsAPI::Vulkan)
            ? "Vulkan 1.3"
            : ((rhi.GetActiveAPI() == Hela::RHI::GraphicsAPI::DirectX12) ? "DirectX 12" : "OpenGL 4.5");
        if (Hela::RHI::RenderDocCapture::Get().IsAvailable()) {
            ImGui::TextColored(ImVec4(0.45f, 0.92f, 0.65f, 1.0f), "RHI: %s [RD]", rhiName);
        } else {
            ImGui::TextDisabled("RHI: %s", rhiName);
        }

        float rightPadding = 250.0f * io.FontGlobalScale;
        float rightTargetX = io.DisplaySize.x - rightPadding;
        if (rightTargetX >= ImGui::GetCursorPosX() + 12.0f * io.FontGlobalScale) {
            ImGui::SetCursorPosX(rightTargetX);
            ImGui::TextDisabled("Hela Engine // Core Architecture");
        }
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

// -----------------------------------------------------------------------------
// Simple Mode UI - "I just want to make a game". One row of big buttons and a
// short Start-here card instead of the Studio panels. F9 / "Studio UI" goes back.
// -----------------------------------------------------------------------------
void EditorLayer::DrawSimpleTopBar(Scene* scene, Renderer3D& renderer, Camera3D& camera, AudioEngine* audio) {
    (void)renderer;
    (void)audio;
    ImGuiIO& io = ImGui::GetIO();
    const float barH = 46.0f;

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x, barH));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 9.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 6.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.05f, 0.06f, 0.08f, 0.98f));
    const ImGuiWindowFlags barFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoBringToFrontOnFocus;
    if (ImGui::Begin("##HelaSimpleTopBar", nullptr, barFlags)) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.42f, 0.84f, 1.0f, 1.0f));
        ImGui::TextUnformatted("HELA");
        ImGui::PopStyleColor();
        ImGui::SameLine();
        ImGui::TextDisabled("Simple Mode");
        ImGui::SameLine(0.0f, 22.0f);

        const bool playing = scene && scene->GetState() == SceneState::Play;
        if (ImGui::Button("Play", ImVec2(84.0f, 28.0f))) {
            if (scene && scene->GetState() == SceneState::Edit) {
                scene->SavePlaySnapshot();
                scene->SetState(SceneState::Play);
                camera.SetFlyMode(false);
                const bool isFP = scene->IsFirstPerson() || scene->GetGameplayMode() == GameplayMode::FirstPerson;
                camera.SetThirdPerson(!isFP);
                ShowStatusMessage("Playing your game - press Esc to come back.");
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Stop", ImVec2(76.0f, 28.0f))) {
            if (scene) {
                if (scene->GetState() == SceneState::Play) {
                    ScriptEngine::SaveGameState(ScriptEngine::GetSaveSlot(), scene,
                        m_ScriptEngine ? m_ScriptEngine->GetQuestManager() : nullptr,
                        m_ScriptEngine ? m_ScriptEngine->GetDialogueManager() : nullptr);
                }
                scene->SetState(SceneState::Edit);
                scene->RestorePlaySnapshot();
                camera.SetFlyMode(true);
                camera.SetThirdPerson(false);
                SetEditorMode(0);
                ShowStatusMessage("Stopped - back to editing.");
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cutscene", ImVec2(100.0f, 28.0f))) {
            CreateQuickCutscene(camera, renderer, scene);
        }
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.08f, 0.56f, 0.72f, 1.0f));
        if (ImGui::Button("Easy Studio (F8)", ImVec2(130.0f, 28.0f))) {
            m_EasyStudio.active = true;
        }
        ImGui::PopStyleColor();
        ImGui::SameLine();
        if (ImGui::Button("Add", ImVec2(70.0f, 28.0f))) {
            ImGui::OpenPopup("HelaSimpleAddPopup");
        }
        if (ImGui::BeginPopup("HelaSimpleAddPopup")) {
            ImGui::TextDisabled("DROP IT IN FRONT OF YOU");
            ImGui::Separator();
            const Vec3 spawnPos = camera.GetPosition() + camera.GetFront() * 4.0f;
            auto addSmart = [&](const char* label, const char* id) {
                if (ImGui::MenuItem(label) && scene) {
                    Entity e = SpawnSmartPrefab(*scene, id, spawnPos);
                    if (e.IsValid()) {
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage(std::string("Added: ") + label);
                    }
                }
            };
            addSmart("Patrol Enemy", "patrol_enemy");
            addSmart("Checkpoint Beacon", "checkpoint");
            addSmart("Story Note", "story_note");
            addSmart("Cutscene Trigger", "cutscene_trigger");
            ImGui::Separator();
            if (ImGui::MenuItem("Warm Point Light")) {
                if (scene) {
                    Entity e = scene->CreateEntity("SimpleLight_" + std::to_string(scene->GetEntities().size() + 1));
                    e.AddPointLight(PointLightComponent({1.0f, 0.92f, 0.72f}, 4.0f, 16.0f, true));
                    e.GetTransform().Position = spawnPos + Vec3(0.0f, 2.4f, 0.0f);
                    m_SelectedEntityID = e.GetID();
                    ShowStatusMessage("Added a warm point light.");
                }
            }
            ImGui::EndPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Save", ImVec2(70.0f, 28.0f))) {
            if (scene) {
                if (scene->GetCurrentScenePath().empty()) {
                    m_ShowSceneDialog = true;
                    ShowStatusMessage("Name your level once - after that Save is one click.");
                } else {
                    SceneSerializer::Save(scene->GetCurrentScenePath(), *scene);
                    ShowStatusMessage("Saved " + scene->GetCurrentScenePath());
                }
            }
        }

        // Far right: the way back to everything.
        const float studioW = 110.0f;
        const float studioX = std::max(ImGui::GetCursorPosX() + 16.0f, io.DisplaySize.x - studioW - 14.0f);
        ImGui::SameLine(studioX);
        if (ImGui::Button("Studio UI", ImVec2(studioW, 28.0f))) {
            m_SimpleMode = false;
            m_ShowLeftSidebar = true;
            m_ShowRightSidebar = true;
            ShowStatusMessage("Studio UI enabled - every panel and tool is back.");
            SaveEngineSettings("hela_settings.ini");
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Full editor (same as F9)");
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
}

void EditorLayer::DrawSimpleStartPanel(Scene* scene, Renderer3D& renderer, Camera3D& camera) {
    if (!scene) return;
    const bool playing = scene->GetState() == SceneState::Play;

    ImGui::SetNextWindowPos(ImVec2(16.0f, 60.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(294.0f, 0.0f), ImGuiCond_FirstUseEver);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.065f, 0.08f, 0.105f, 0.94f));
    if (ImGui::Begin("Simple Mode###HelaSimpleStart", nullptr,
                     ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::TextColored(ImVec4(0.42f, 0.84f, 1.0f, 1.0f), "MAKE A GAME");
        ImGui::Separator();
        ImGui::TextWrapped(playing
            ? "Esc returns to editing."
            : "1. Play to test your game\n2. Add puts enemies and lights\n3. Save keeps your level\n4. Cutscene films the camera in one click");
        ImGui::Spacing();
        if (!playing) {
            if (ImGui::Button("Play my game", ImVec2(-1.0f, 32.0f))) {
                if (scene->GetState() == SceneState::Edit) {
                    scene->SavePlaySnapshot();
                    scene->SetState(SceneState::Play);
                    camera.SetFlyMode(false);
                    const bool isFP = scene->IsFirstPerson() || scene->GetGameplayMode() == GameplayMode::FirstPerson;
                    camera.SetThirdPerson(!isFP);
                    ShowStatusMessage("Playing your game - press Esc to come back.");
                }
            }
        } else {
            if (ImGui::Button("Stop playing", ImVec2(-1.0f, 32.0f))) {
                ScriptEngine::SaveGameState(ScriptEngine::GetSaveSlot(), scene,
                    m_ScriptEngine ? m_ScriptEngine->GetQuestManager() : nullptr,
                    m_ScriptEngine ? m_ScriptEngine->GetDialogueManager() : nullptr);
                scene->SetState(SceneState::Edit);
                scene->RestorePlaySnapshot();
                camera.SetFlyMode(true);
                camera.SetThirdPerson(false);
                SetEditorMode(0);
                ShowStatusMessage("Stopped - back to editing.");
            }
        }
        if (ImGui::Button("Make a cutscene", ImVec2(-1.0f, 32.0f))) {
            CreateQuickCutscene(camera, renderer, scene);
        }
        if (ImGui::Button("Open Studio UI", ImVec2(-1.0f, 28.0f))) {
            m_SimpleMode = false;
            m_ShowLeftSidebar = true;
            m_ShowRightSidebar = true;
            ShowStatusMessage("Studio UI enabled - every panel and tool is back.");
            SaveEngineSettings("hela_settings.ini");
        }
        ImGui::TextDisabled("F9 switches any time.");
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

// One click on "Cutscene" builds a real, editable 3-shot cutscene from whatever
// the viewport camera is looking at right now, saves it and opens the F8 timeline.
void EditorLayer::CreateQuickCutscene(Camera3D& camera, Renderer3D& renderer, Scene* scene) {
    (void)renderer;
    if (!scene) return;
    if (!m_CinematicSequencer) {
        ShowStatusMessage("Cutscene system is still loading - try again in a second.");
        return;
    }

    ++m_QuickCutsceneCount;
    const std::string title = "Quick Cutscene " + std::to_string(m_QuickCutsceneCount);
    const Vec3 camPos = camera.GetPosition();
    const Vec3 forward = camera.GetFront();
    const float yaw = camera.GetYaw();
    const float pitch = camera.GetPitch();

    m_CinematicSequencer->ClearShots();
    auto addShot = [&](const std::string& name, const Vec3& startPos, const Vec3& endPos,
                       float startYaw, float endYaw, float seconds, float fadeIn, float fadeOut) {
        CinematicShot shot;
        shot.Title = name;
        shot.Duration = seconds;
        shot.StartPos = startPos;
        shot.EndPos = endPos;
        shot.StartYaw = startYaw;
        shot.EndYaw = endYaw;
        shot.StartPitch = pitch;
        shot.EndPitch = pitch;
        shot.FadeInDuration = fadeIn;
        shot.FadeOutDuration = fadeOut;
        m_CinematicSequencer->AddShot(shot);
    };
    addShot("Establishing Wide", camPos - forward * 2.0f, camPos - forward * 2.0f, yaw, yaw, 3.0f, 0.7f, 0.0f);
    addShot("Dolly In", camPos, camPos + forward * 2.5f, yaw, yaw, 3.5f, 0.0f, 0.0f);
    addShot("Look Around", camPos, camPos, yaw, yaw + 20.0f, 3.0f, 0.0f, 0.8f);

    m_CinematicSequencer->SetSequenceTitle(title);
    const std::string path = "assets/sequences/quick_cutscene_" + std::to_string(m_QuickCutsceneCount) + ".hela_seq";
    const bool saved = m_CinematicSequencer->SaveSequence(path, title);
    m_ShowCutsceneTimelineEditor = true;
    ShowStatusMessage(saved
        ? "Cutscene created: " + path + "  (edit it in the F8 timeline)"
        : "Cutscene created - save it from the F8 timeline.");
    AddLog("OK", "Quick Cutscene created from the current camera view.", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
}

void EditorLayer::DrawHUD(Renderer3D& renderer, Camera3D& camera, Scene* scene) {
    if (m_ShowProjectManager) return;
    const bool isPlayingInEditor = (m_Visible && scene && scene->GetState() == SceneState::Play);
    if (m_Visible && !isPlayingInEditor) return; // In Studio Edit Mode, do not draw HUD overlays

    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* drawList = ImGui::GetForegroundDrawList();

    const std::string effectiveTheme = scene ? scene->GetEffectiveHUDTheme() : "canvas";
    const bool isCanvasOnlyHUD = (!scene || effectiveTheme == "canvas" || effectiveTheme == "none");
    const bool customShowcaseHUD = (scene && !isCanvasOnlyHUD && !scene->AreWeaponsEnabled() && !scene->UseDefaultShowcaseControls());
    const bool isHorrorHUD = (scene && effectiveTheme == "horror");
    const bool isMinimalHUD = (scene && !isCanvasOnlyHUD && !customShowcaseHUD && !isHorrorHUD &&
                               (effectiveTheme == "minimal" || effectiveTheme == "survival"));
    const bool showCrosshair = (scene && scene->ShowCrosshair());
    const bool showInteractPrompt = (!scene || scene->ShowInteractPrompt());

    const float hudX = isPlayingInEditor ? m_ViewportX : 0.0f;
    const float hudY = isPlayingInEditor ? ((isHorrorHUD || isCanvasOnlyHUD) ? m_ViewportY : (m_ViewportY + 34.0f)) : 0.0f;
    const float hudW = isPlayingInEditor ? std::max(240.0f, m_ViewportW) : io.DisplaySize.x;
    const float hudH = isPlayingInEditor ? std::max(160.0f, (isHorrorHUD || isCanvasOnlyHUD) ? m_ViewportH : (m_ViewportH - 64.0f)) : io.DisplaySize.y;

    if (isPlayingInEditor) {
        drawList->PushClipRect(ImVec2(hudX, hudY), ImVec2(hudX + hudW, hudY + hudH), true);
    }

    if (!isCanvasOnlyHUD) {
    // 1. Subtle hint only in full showcase/combat play mode
    if (!customShowcaseHUD && !m_Visible && !isMinimalHUD) {
        drawList->AddText(ImVec2(hudX + 16.0f, hudY + 14.0f), IM_COL32(255, 255, 255, 150),
                          "Tab  Editor     ESC  Menu     LMB  Greatsword Slash     V  Camera");
    }

    // Check interaction once so Horror crosshair & prompt can stay subtly synchronized
    auto info = renderer.CheckPlayerInteraction(camera.GetPlayerPosition(), camera.GetFront());

    // 2. Center Reticle (Ultra-minimal RE7/P.T. dot in horror; minimal dot in FP showcase; arcane reticle in combat)
    ImVec2 center = ImVec2(hudX + hudW * 0.5f, hudY + hudH * 0.5f);
    if (showCrosshair) {
        if (isHorrorHUD) {
            if (info.CanInteract && showInteractPrompt) {
                drawList->AddCircleFilled(center, 2.6f, IM_COL32(236, 224, 198, 225));
                drawList->AddCircle(center, 9.5f, IM_COL32(204, 174, 128, 125), 24, 1.15f);
            } else {
                drawList->AddCircleFilled(center, 1.8f, IM_COL32(235, 228, 214, 145));
            }
        } else if (isMinimalHUD) {
            // TLOU: precision center dot + thin breathing accuracy circle that tightens on interactables
            const bool activeTarget = (info.CanInteract && showInteractPrompt);
            drawList->AddCircleFilled(center, 3.6f, IM_COL32(0, 0, 0, 80));
            drawList->AddCircleFilled(center, activeTarget ? 2.2f : 1.8f, IM_COL32(245, 245, 240, activeTarget ? 245 : 175));
            drawList->AddCircle(center, activeTarget ? 8.0f : 10.5f, IM_COL32(240, 240, 232, activeTarget ? 150 : 65), 24, 1.1f);
        } else if (customShowcaseHUD) {
            if (scene && scene->IsFirstPerson()) {
                drawList->AddCircleFilled(center, 2.2f, IM_COL32(245, 240, 225, 215));
                drawList->AddCircle(center, 7.5f, IM_COL32(245, 240, 225, 70), 20, 1.0f);
            }
        } else {
            SpellSystem* spells = renderer.GetSpellSystem();
            float recoil = spells ? spells->GetRecoilIntensity() : 0.0f;
            Vec4 elemCol = spells ? spells->GetElementColor(spells->GetElement()) : Vec4(0.2f, 0.9f, 1.0f, 1.0f);
            ImU32 reticleCol = IM_COL32(
                static_cast<int>(elemCol.x * 255),
                static_cast<int>(elemCol.y * 255),
                static_cast<int>(elemCol.z * 255),
                static_cast<int>(180 + recoil * 75)
            );
            float reticleBaseR = 7.0f + recoil * 15.0f;
            drawList->AddCircleFilled(center, 2.5f, reticleCol);
            drawList->AddCircle(center, reticleBaseR, reticleCol, 24, 1.4f);
            float gap = reticleBaseR + 3.0f;
            float tickLen = 5.0f;
            drawList->AddLine(ImVec2(center.x - gap - tickLen, center.y), ImVec2(center.x - gap, center.y), reticleCol, 1.2f);
            drawList->AddLine(ImVec2(center.x + gap, center.y), ImVec2(center.x + gap + tickLen, center.y), reticleCol, 1.2f);
            drawList->AddLine(ImVec2(center.x, center.y - gap - tickLen), ImVec2(center.x, center.y - gap), reticleCol, 1.2f);
            drawList->AddLine(ImVec2(center.x, center.y + gap), ImVec2(center.x, center.y + gap + tickLen), reticleCol, 1.2f);
        }
    }

    // 3. Cyber Relic Companion Status Pill (Top-Left)
    if (!customShowcaseHUD && !isMinimalHUD && renderer.IsRelicCarried()) {
        float pillX = hudX + 16.0f;
        float pillY = hudY + 36.0f;
        float pillW = 285.0f;
        float pillH = 30.0f;

        drawList->AddRectFilled(ImVec2(pillX, pillY), ImVec2(pillX + pillW, pillY + pillH),
                                IM_COL32(10, 22, 30, 210), 6.0f);
        drawList->AddRect(ImVec2(pillX, pillY), ImVec2(pillX + pillW, pillY + pillH),
                          IM_COL32(20, 210, 240, 200), 6.0f, 0, 1.2f);
        drawList->AddCircleFilled(ImVec2(pillX + 16.0f, pillY + 15.0f), 4.5f, IM_COL32(0, 235, 255, 255));
        drawList->AddText(ImVec2(pillX + 28.0f, pillY + 7.0f),
                          IM_COL32(210, 245, 255, 255), "COMPANION");
    }

    // 4. Arcane Spell & Mana Energy Indicator (Bottom Right)
    SpellSystem* spells = renderer.GetSpellSystem();
    if (!customShowcaseHUD && !isMinimalHUD && spells) {
        Vec4 elemCol = spells->GetElementColor(spells->GetElement());
        float panelW = 270.0f;
        float panelH = 54.0f;
        float panelX = hudX + hudW - panelW - 18.0f;
        float panelY = hudY + hudH - panelH - 18.0f;

        drawList->AddRectFilled(ImVec2(panelX, panelY), ImVec2(panelX + panelW, panelY + panelH),
                                IM_COL32(14, 16, 20, 220), 8.0f);
        drawList->AddRect(ImVec2(panelX, panelY), ImVec2(panelX + panelW, panelY + panelH),
                          IM_COL32(static_cast<int>(elemCol.x * 255), static_cast<int>(elemCol.y * 255), static_cast<int>(elemCol.z * 255), 180), 8.0f, 0, 1.2f);

        // Spell Name
        std::string elemName = spells->GetElementName(spells->GetElement());
        drawList->AddText(ImVec2(panelX + 12.0f, panelY + 6.0f),
                          IM_COL32(245, 248, 255, 255), elemName.c_str());

        // Mana Bar
        float barX = panelX + 12.0f;
        float barY = panelY + 24.0f;
        float barW = panelW - 24.0f;
        float barH = 6.0f;
        float fillW = barW * spells->GetManaPercent();

        drawList->AddRectFilled(ImVec2(barX, barY), ImVec2(barX + barW, barY + barH), IM_COL32(28, 30, 36, 255), 3.0f);
        drawList->AddRectFilled(ImVec2(barX, barY), ImVec2(barX + fillW, barY + barH),
                                IM_COL32(static_cast<int>(elemCol.x * 255), static_cast<int>(elemCol.y * 255), static_cast<int>(elemCol.z * 255), 245), 3.0f);

        // Hint
        drawList->AddText(ImVec2(panelX + 12.0f, panelY + 34.0f),
                          IM_COL32(160, 170, 185, 220), "LMB / Q  Cast     R / 1-4  Element");
    }

    // 5. Interactive Context-Sensitive Prompt Badge (Bottom Center)
    if (info.CanInteract && showInteractPrompt) {
        const ImVec2 promptSz = ImGui::CalcTextSize(info.ActionPrompt.c_str());
        if (isMinimalHUD) {
            // TLOU: concentric double-ring button prompt + vector diamond accent + shadowed typography
            std::string cleanPrompt = info.ActionPrompt;
            if (cleanPrompt.rfind("[E] ", 0) == 0) cleanPrompt = cleanPrompt.substr(4);
            const ImVec2 cleanSz = ImGui::CalcTextSize(cleanPrompt.c_str());
            const float r = 13.5f;
            const float totalW = r * 2.0f + 16.0f + cleanSz.x;
            const float px = hudX + (hudW - totalW) * 0.5f;
            const float py = hudY + hudH * 0.68f;
            const ImVec2 c(px + r, py + r);
            drawList->AddCircleFilled(c, r + 2.5f, IM_COL32(8, 10, 12, 135), 28);
            drawList->AddCircle(c, r + 3.0f, IM_COL32(240, 240, 232, 65), 28, 1.0f);
            drawList->AddCircle(c, r, IM_COL32(242, 242, 236, 235), 28, 1.7f);
            const ImVec2 eSz = ImGui::CalcTextSize("E");
            drawList->AddText(ImVec2(c.x - eSz.x * 0.5f, c.y - eSz.y * 0.5f), IM_COL32(248, 248, 242, 255), "E");
            const ImVec2 tp(px + r * 2.0f + 16.0f, c.y - cleanSz.y * 0.5f);
            SurvivalHUD::DrawShadowText(drawList, tp, IM_COL32(242, 242, 236, 248), cleanPrompt.c_str());
            if (!info.TargetName.empty()) {
                SurvivalHUD::DrawShadowText(drawList, ImVec2(tp.x, tp.y + cleanSz.y + 2.0f),
                                        IM_COL32(190, 192, 185, 195), info.TargetName.c_str());
            }
        } else if (isHorrorHUD) {
            // Sleek RE7 / P.T. Minimalist Diegetic Interact Prompt (Matte Obsidian + Worn Bone/Brass)
            std::string cleanPrompt = info.ActionPrompt;
            if (cleanPrompt.rfind("[E] ", 0) == 0) cleanPrompt = cleanPrompt.substr(4);
            const ImVec2 cleanSz = ImGui::CalcTextSize(cleanPrompt.c_str());
            float badgeW = std::max(260.0f, cleanSz.x + 76.0f);
            float badgeH = 42.0f;
            float badgeX = hudX + (hudW - badgeW) * 0.5f;
            float badgeY = hudY + hudH * 0.62f;

            drawList->AddRectFilled(ImVec2(badgeX, badgeY), ImVec2(badgeX + badgeW, badgeY + badgeH),
                                    IM_COL32(8, 8, 9, 212), 2.0f);
            drawList->AddRect(ImVec2(badgeX, badgeY), ImVec2(badgeX + badgeW, badgeY + badgeH),
                              IM_COL32(158, 136, 102, 145), 2.0f, 0, 1.0f);
            // Subtle aged crimson-rust accent notch on left edge
            drawList->AddRectFilled(ImVec2(badgeX, badgeY), ImVec2(badgeX + 3.0f, badgeY + badgeH),
                                    IM_COL32(156, 42, 34, 225), 0.0f);

            // Tactile [E] Keycap
            float keyX = badgeX + 12.0f;
            float keyY = badgeY + 8.0f;
            float keySize = 26.0f;
            drawList->AddRectFilled(ImVec2(keyX, keyY), ImVec2(keyX + keySize, keyY + keySize),
                                    IM_COL32(28, 25, 22, 245), 2.0f);
            drawList->AddRect(ImVec2(keyX, keyY), ImVec2(keyX + keySize, keyY + keySize),
                              IM_COL32(214, 192, 152, 225), 2.0f, 0, 1.1f);
            ImVec2 eSz = ImGui::CalcTextSize("E");
            drawList->AddText(ImVec2(keyX + (keySize - eSz.x) * 0.5f, keyY + (keySize - eSz.y) * 0.5f),
                              IM_COL32(242, 232, 208, 255), "E");

            drawList->AddText(ImVec2(keyX + keySize + 13.0f, badgeY + (badgeH - cleanSz.y) * 0.5f + 1.0f),
                              IM_COL32(0, 0, 0, 210), cleanPrompt.c_str());
            drawList->AddText(ImVec2(keyX + keySize + 12.0f, badgeY + (badgeH - cleanSz.y) * 0.5f),
                              IM_COL32(236, 226, 206, 248), cleanPrompt.c_str());
        } else {
            float badgeW = std::max(360.0f, promptSz.x + 92.0f);
            float badgeH = 56.0f;
            float badgeX = hudX + (hudW - badgeW) * 0.5f;
            float badgeY = hudY + hudH - 122.0f;

            if (customShowcaseHUD) {
                // Sakura Anime Fantasy Frosted-Indigo & Rose-Gold Interact Pill
                drawList->AddRectFilled(ImVec2(badgeX, badgeY), ImVec2(badgeX + badgeW, badgeY + badgeH),
                                        IM_COL32(20, 14, 32, 232), 14.0f);
                drawList->AddRect(ImVec2(badgeX, badgeY), ImVec2(badgeX + badgeW, badgeY + badgeH),
                                  IM_COL32(255, 182, 210, 225), 14.0f, 0, 1.5f);
                drawList->AddLine(ImVec2(badgeX + 20.0f, badgeY + 1.5f), ImVec2(badgeX + badgeW - 20.0f, badgeY + 1.5f),
                                  IM_COL32(255, 224, 152, 160), 1.0f);

                // Petal-Gold Circular Keycap [ E ]
                float keyX = badgeX + 14.0f;
                float keyY = badgeY + 11.0f;
                float keySize = 34.0f;
                drawList->AddRectFilled(ImVec2(keyX, keyY), ImVec2(keyX + keySize, keyY + keySize),
                                        IM_COL32(255, 184, 210, 245), 10.0f);
                drawList->AddRect(ImVec2(keyX, keyY), ImVec2(keyX + keySize, keyY + keySize),
                                  IM_COL32(255, 232, 178, 255), 10.0f, 0, 1.2f);
                drawList->AddText(ImVec2(keyX + 12.0f, keyY + 9.0f),
                                  IM_COL32(26, 16, 36, 255), "E");

                drawList->AddText(ImVec2(keyX + keySize + 14.0f, badgeY + 10.0f),
                                  IM_COL32(255, 246, 250, 255), info.ActionPrompt.c_str());
                std::string sub = info.TargetName + "  ·  " + (scene ? scene->GetSettings().Title : std::string("Interact"));
                drawList->AddText(ImVec2(keyX + keySize + 14.0f, badgeY + 30.0f),
                                  IM_COL32(248, 206, 142, 220), sub.c_str());
            } else {
                // Dark Translucent Background Pill
                drawList->AddRectFilled(ImVec2(badgeX, badgeY), ImVec2(badgeX + badgeW, badgeY + badgeH),
                                        IM_COL32(14, 15, 18, 235), 10.0f);
                // Glowing Gold Outline
                drawList->AddRect(ImVec2(badgeX, badgeY), ImVec2(badgeX + badgeW, badgeY + badgeH),
                                  IM_COL32(255, 195, 45, 225), 10.0f, 0, 1.6f);

                // Gold Keycap Icon [ E ]
                float keyX = badgeX + 14.0f;
                float keyY = badgeY + 12.0f;
                float keySize = 34.0f;
                drawList->AddRectFilled(ImVec2(keyX, keyY), ImVec2(keyX + keySize, keyY + keySize),
                                        IM_COL32(255, 195, 45, 245), 5.0f);
                drawList->AddRect(ImVec2(keyX, keyY), ImVec2(keyX + keySize, keyY + keySize),
                                  IM_COL32(255, 240, 160, 255), 5.0f, 0, 1.0f);
                drawList->AddText(ImVec2(keyX + 11.0f, keyY + 8.0f),
                                  IM_COL32(18, 18, 20, 255), "E");

                // Action Text & Subtitle
                drawList->AddText(ImVec2(keyX + keySize + 14.0f, badgeY + 11.0f),
                                  IM_COL32(255, 255, 255, 255), info.ActionPrompt.c_str());

                std::string sub = info.TargetName + "     Press  E";
                drawList->AddText(ImVec2(keyX + keySize + 14.0f, badgeY + 31.0f),
                                  IM_COL32(180, 185, 195, 220), sub.c_str());
            }
        }
    }

    // 6. Dynamic Red Damage Screen Vignette Overlay
    CombatSystem* combat = renderer.GetCombatSystem();
    if (combat && combat->GetPlayerDamageVignette() > 0.01f) {
        float alpha = combat->GetPlayerDamageVignette() * 150.0f;
        drawList->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(195, 15, 20, static_cast<int>(alpha)));
    }

    // 7. Hero Player Objective & Health Bar (Bottom-Left) - skipped in custom showcase HUDs
    if (!customShowcaseHUD && isMinimalHUD && scene && !scene->GetObjective().empty()) {
        // TLOU: waypoint diamond vector icon + thin vertical bar + shadowed objective typography
        const std::string& objective = scene->GetObjective();
        const float ox = hudX + 24.0f;
        const float oy = hudY + 22.0f;
        SurvivalHUD::DrawIconObjectiveDiamond(drawList, ImVec2(ox + 6.0f, oy + 8.0f), 12.0f, IM_COL32(238, 206, 118, 235));
        drawList->AddRectFilled(ImVec2(ox + 18.0f, oy + 1.0f), ImVec2(ox + 20.0f, oy + 16.0f), IM_COL32(238, 206, 118, 190));
        SurvivalHUD::DrawShadowText(drawList, ImVec2(ox + 27.0f, oy), IM_COL32(238, 238, 232, 240), objective.c_str());
    }
    if (!customShowcaseHUD && !isMinimalHUD && scene && !scene->GetObjective().empty()) {
        const std::string& objective = scene->GetObjective();
        const ImVec2 textSize = ImGui::CalcTextSize(objective.c_str());
        const float panelW = std::min(std::max(textSize.x + 30.0f, 340.0f), hudW - 36.0f);
        const ImVec2 panelMin(hudX + 18.0f, hudY + 18.0f);
        const ImVec2 panelMax(panelMin.x + panelW, panelMin.y + 42.0f);
        drawList->AddRectFilled(panelMin, panelMax, IM_COL32(12, 17, 25, 224), 7.0f);
        drawList->AddRect(panelMin, panelMax, IM_COL32(64, 145, 235, 220), 7.0f, 0, 1.2f);
        drawList->AddText(ImVec2(panelMin.x + 14.0f, panelMin.y + 13.0f),
                          IM_COL32(235, 244, 255, 255), objective.c_str());
    }

    // 7. Hero Player Health Bar (Bottom-Left)
    if (!customShowcaseHUD && combat) {
        float pHpW = 230.0f;
        float pHpH = 48.0f;
        float pHpX = hudX + 18.0f;
        float pHpY = hudY + hudH - pHpH - 18.0f;

        if (!isMinimalHUD) {
            drawList->AddRectFilled(ImVec2(pHpX, pHpY), ImVec2(pHpX + pHpW, pHpY + pHpH), IM_COL32(14, 16, 20, 225), 8.0f);
            drawList->AddRect(ImVec2(pHpX, pHpY), ImVec2(pHpX + pHpW, pHpY + pHpH), IM_COL32(40, 205, 140, 190), 8.0f, 0, 1.2f);
        }

        float curHp = combat->GetPlayerHealth();
        float maxHp = combat->GetPlayerMaxHealth();
        float fill = std::clamp(curHp / maxHp, 0.0f, 1.0f);

        if (isMinimalHUD) {
            // TLOU: soft red screen-edge vignette when injured + bottom-right segmented radial health ring & vector icons
            if (fill < 0.6f && !combat->IsPlayerDead()) {
                const int a = static_cast<int>((0.6f - fill) / 0.6f * 120.0f);
                const float e = 90.0f;
                const ImU32 c0 = IM_COL32(150, 10, 12, a), c1 = IM_COL32(150, 10, 12, 0);
                drawList->AddRectFilledMultiColor(ImVec2(hudX, hudY), ImVec2(hudX + hudW, hudY + e), c0, c0, c1, c1);
                drawList->AddRectFilledMultiColor(ImVec2(hudX, hudY + hudH - e), ImVec2(hudX + hudW, hudY + hudH), c1, c1, c0, c0);
                drawList->AddRectFilledMultiColor(ImVec2(hudX, hudY), ImVec2(hudX + e, hudY + hudH), c0, c1, c1, c0);
                drawList->AddRectFilledMultiColor(ImVec2(hudX + hudW - e, hudY), ImVec2(hudX + hudW, hudY + hudH), c1, c0, c0, c1);
            }

            // If SurvivalSystem is not already active (which draws its own bottom-right TLOU cluster), draw the general TLOU cluster
            SurvivalSystem* surv = renderer.GetSurvivalSystem();
            if (!surv || !surv->IsEnabled()) {
                int medCount = 0;
                int ammoCount = 0;
                int shivCount = 1;
                if (scene) {
                    for (const auto& ent : scene->GetEntities()) {
                        if (ent.IsPlayer || IsPlayerEntity(ent)) {
                            for (int s = 0; s < 5; ++s) {
                                const auto& sl = ent.Inventory.Slots[s];
                                if (sl.Count <= 0) continue;
                                if (sl.Effect == "Heal") medCount += sl.Count;
                                else if (sl.Effect == "Ammo") ammoCount += sl.Count;
                                else shivCount += sl.Count;
                            }
                            break;
                        }
                    }
                }
                const bool weaponsOn = (!scene || scene->AreWeaponsEnabled());
                const int loaded = weaponsOn ? 6 : 0;
                const int reserve = weaponsOn ? (18 + ammoCount * 6) : 0;
                SurvivalHUD::DrawSurvivalBottomRightCluster(
                    drawList, hudX, hudY, hudW, hudH,
                    fill,
                    weaponsOn ? "SIDEARM" : "SURVIVOR",
                    loaded, reserve, weaponsOn,
                    "MELEE BLADE", 4, 4, false,
                    medCount, shivCount
                );
            }
        } else {
        std::string hpStr = "HERO HEALTH: " + std::to_string(static_cast<int>(curHp)) + " / " + std::to_string(static_cast<int>(maxHp));
        drawList->AddText(ImVec2(pHpX + 12.0f, pHpY + 6.0f), IM_COL32(230, 255, 240, 255), hpStr.c_str());

        float bX = pHpX + 12.0f;
        float bY = pHpY + 26.0f;
        float bW = pHpW - 24.0f;
        float bH = 10.0f;

        drawList->AddRectFilled(ImVec2(bX, bY), ImVec2(bX + bW, bY + bH), IM_COL32(28, 32, 38, 255), 4.0f);
        ImU32 hpCol = (fill > 0.35f) ? IM_COL32(40, 220, 130, 255) : IM_COL32(235, 45, 55, 255);
        drawList->AddRectFilled(ImVec2(bX, bY), ImVec2(bX + bW * fill, bY + bH), hpCol, 4.0f);
        }

        if (combat->IsPlayerDead()) {
            drawList->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(110, 0, 0, 190));
            const char* deathText = "YOU HAVE FALLEN // RECONSTITUTING AT SACRED ALTAR...";
            ImVec2 tSize = ImGui::CalcTextSize(deathText);
            drawList->AddText(ImVec2((io.DisplaySize.x - tSize.x) * 0.5f, io.DisplaySize.y * 0.45f), IM_COL32(255, 220, 220, 255), deathText);
        }
    }

    // 7.5. Dynamic Quick-Access Hotbar Inventory HUD (Bottom-Center)
    if (!customShowcaseHUD && scene && scene->GetState() == SceneState::Play) {
        EntityRecord* playerRec = nullptr;
        for (auto& ent : scene->GetEntities()) {
            if (ent.IsPlayer || IsPlayerEntity(ent)) {
                playerRec = &ent;
                break;
            }
        }

        if (playerRec) {
            playerRec->HasInventory = true;
            float slotW = 56.0f;
            float slotH = 56.0f;
            float slotSpacing = 8.0f;
            float totalHotbarW = 5 * slotW + 4 * slotSpacing;
            float hotbarX = hudX + (hudW - totalHotbarW) * 0.5f;
            float hotbarY = hudY + hudH - slotH - 18.0f;

            // Handle Number Keys 1..5 for item consumption
            int triggeredSlot = -1;
            if (ImGui::IsKeyPressed(ImGuiKey_1)) triggeredSlot = 0;
            else if (ImGui::IsKeyPressed(ImGuiKey_2)) triggeredSlot = 1;
            else if (ImGui::IsKeyPressed(ImGuiKey_3)) triggeredSlot = 2;
            else if (ImGui::IsKeyPressed(ImGuiKey_4)) triggeredSlot = 3;
            else if (ImGui::IsKeyPressed(ImGuiKey_5)) triggeredSlot = 4;

            if (triggeredSlot >= 0 && triggeredSlot < 5) {
                auto& slot = playerRec->Inventory.Slots[triggeredSlot];
                if (slot.Count > 0 && slot.Usable) {
                    if (slot.Effect == "Heal" && combat) {
                        combat->HealPlayer(slot.EffectValue);
                        slot.Count--;
                        ShowStatusMessage("Used " + slot.Name + " (+" + std::to_string((int)slot.EffectValue) + " HP)");
                    } else if (slot.Effect == "Mana") {
                        slot.Count--;
                        ShowStatusMessage("Used " + slot.Name + " (+Mana Restored)");
                    } else if (slot.Effect == "Ammo") {
                        slot.Count--;
                        ShowStatusMessage("Used " + slot.Name + " (+Ammo Supplied)");
                    }
                }
            }

            for (int i = 0; i < 5; ++i) {
                float sx = hotbarX + i * (slotW + slotSpacing);
                float sy = hotbarY;
                const auto& slot = playerRec->Inventory.Slots[i];

                // Outer Slot Box
                if (isMinimalHUD) {
                    // TLOU: minimal icon-driven quick-equip slot with procedural vector icon + key badge
                    if (slot.Count <= 0) continue;
                    drawList->AddRectFilled(ImVec2(sx, sy + 8.0f), ImVec2(sx + slotW, sy + slotH - 2.0f),
                                            IM_COL32(8, 10, 12, 125), 3.0f);
                    drawList->AddLine(ImVec2(sx + 4.0f, sy + slotH - 2.0f), ImVec2(sx + slotW - 4.0f, sy + slotH - 2.0f),
                                      IM_COL32(238, 238, 230, 110), 1.2f);

                    // Key number [1..5] top-left
                    char numBuf[8];
                    std::snprintf(numBuf, sizeof(numBuf), "%d", i + 1);
                    SurvivalHUD::DrawShadowText(drawList, ImVec2(sx + 5.0f, sy + 10.0f), IM_COL32(185, 188, 180, 195), numBuf);

                    // Vector silhouette icon by item type
                    ImVec2 iconCenter(sx + slotW * 0.5f, sy + 26.0f);
                    if (slot.Effect == "Heal") {
                        SurvivalHUD::DrawIconMedkitCross(drawList, iconCenter, 14.0f, IM_COL32(235, 95, 90, 240));
                    } else if (slot.Effect == "Ammo") {
                        SurvivalHUD::DrawIconBulletCartridge(drawList, iconCenter, 15.0f, IM_COL32(238, 206, 125, 240));
                    } else {
                        SurvivalHUD::DrawIconShivBlade(drawList, iconCenter, 15.0f, IM_COL32(230, 234, 238, 240));
                    }

                    // Short label bottom-left + count bottom-right
                    std::string shortName = slot.Name.substr(0, 5);
                    SurvivalHUD::DrawShadowText(drawList, ImVec2(sx + 5.0f, sy + 38.0f), IM_COL32(235, 235, 228, 230), shortName.c_str());
                    std::string cs = "x" + std::to_string(slot.Count);
                    ImVec2 cSz = ImGui::CalcTextSize(cs.c_str());
                    SurvivalHUD::DrawShadowText(drawList, ImVec2(sx + slotW - cSz.x - 4.0f, sy + 10.0f), IM_COL32(238, 206, 118, 240), cs.c_str());
                    continue;
                }
                drawList->AddRectFilled(ImVec2(sx, sy), ImVec2(sx + slotW, sy + slotH),
                                        IM_COL32(16, 18, 22, 225), 6.0f);
                ImU32 borderCol = (slot.Count > 0) ? IM_COL32(85, 140, 210, 200) : IM_COL32(50, 55, 65, 140);
                drawList->AddRect(ImVec2(sx, sy), ImVec2(sx + slotW, sy + slotH),
                                  borderCol, 6.0f, 0, 1.2f);

                // Slot Key Number [ 1 ]
                char numBuf[8];
                snprintf(numBuf, sizeof(numBuf), "%d", i + 1);
                drawList->AddText(ImVec2(sx + 5.0f, sy + 3.0f), IM_COL32(180, 190, 205, 200), numBuf);

                if (slot.Count > 0) {
                    // Item Short Name
                    std::string shortName = slot.Name.substr(0, 7);
                    drawList->AddText(ImVec2(sx + 6.0f, sy + 18.0f), IM_COL32(245, 245, 250, 255), shortName.c_str());

                    // Count Badge
                    std::string countStr = "x" + std::to_string(slot.Count);
                    ImVec2 cSize = ImGui::CalcTextSize(countStr.c_str());
                    drawList->AddText(ImVec2(sx + slotW - cSize.x - 5.0f, sy + slotH - cSize.y - 3.0f),
                                      IM_COL32(255, 215, 65, 255), countStr.c_str());
                }
            }
        }
    }

    // 8. Cinematic Boss Health Bar (Top-Center)
    RogueGuardian* guardian = renderer.GetRogueGuardian();
    if (guardian && guardian->IsEnabled() && guardian->GetState() != GuardianAIState::Dormant && guardian->GetState() != GuardianAIState::Dead) {
        float bBarW = 540.0f;
        float bBarH = 34.0f;
        float bBarX = (io.DisplaySize.x - bBarW) * 0.5f;
        float bBarY = 28.0f;

        // Outer Frame
        drawList->AddRectFilled(ImVec2(bBarX - 6.0f, bBarY - 22.0f), ImVec2(bBarX + bBarW + 6.0f, bBarY + bBarH + 16.0f),
                                IM_COL32(10, 12, 16, 235), 8.0f);
        drawList->AddRect(ImVec2(bBarX - 6.0f, bBarY - 22.0f), ImVec2(bBarX + bBarW + 6.0f, bBarY + bBarH + 16.0f),
                          IM_COL32(235, 60, 45, 225), 8.0f, 0, 1.4f);

        // Boss Name Title
        drawList->AddText(ImVec2(bBarX + 4.0f, bBarY - 18.0f), IM_COL32(255, 220, 215, 255), "ENEMY GUARDIAN");

        // State & Distance info
        Vec3 plrPos = camera.GetPlayerPosition();
        float gDist = (guardian->GetPosition() - plrPos).Length();
        std::string statusText = "[" + std::string(guardian->GetStateName()) + "]  *  DIST: " + std::to_string(static_cast<int>(gDist)) + "m";
        ImVec2 stSize = ImGui::CalcTextSize(statusText.c_str());
        drawList->AddText(ImVec2(bBarX + bBarW - stSize.x - 4.0f, bBarY - 18.0f), IM_COL32(255, 175, 165, 220), statusText.c_str());

        // Ghost Catch-Up Bar + Current Health Bar
        float gHp = guardian->GetHealth();
        float gMaxHp = guardian->GetMaxHealth();
        float gGhostHp = guardian->GetGhostHealth();
        float fillHp = std::clamp(gHp / gMaxHp, 0.0f, 1.0f);
        float fillGhost = std::clamp(gGhostHp / gMaxHp, 0.0f, 1.0f);

        // Background slot
        drawList->AddRectFilled(ImVec2(bBarX, bBarY + 4.0f), ImVec2(bBarX + bBarW, bBarY + bBarH - 4.0f), IM_COL32(25, 28, 35, 255), 4.0f);
        // White Ghost Catch-up Bar
        drawList->AddRectFilled(ImVec2(bBarX, bBarY + 4.0f), ImVec2(bBarX + bBarW * fillGhost, bBarY + bBarH - 4.0f), IM_COL32(240, 240, 250, 210), 4.0f);
        // Crimson Red HP Fill Bar
        drawList->AddRectFilled(ImVec2(bBarX, bBarY + 4.0f), ImVec2(bBarX + bBarW * fillHp, bBarY + bBarH - 4.0f), IM_COL32(225, 35, 45, 255), 4.0f);

        // HP exact text inside bar
        std::string hpStr = std::to_string(static_cast<int>(gHp)) + " / " + std::to_string(static_cast<int>(gMaxHp)) + " HP";
        ImVec2 hpTextSize = ImGui::CalcTextSize(hpStr.c_str());
        drawList->AddText(ImVec2(bBarX + (bBarW - hpTextSize.x) * 0.5f, bBarY + 7.0f), IM_COL32(255, 255, 255, 255), hpStr.c_str());
    }

    // 9. Grand Victory Banner
    if (guardian && guardian->IsEnabled() && guardian->GetVictoryTimer() > 0.0f) {
        float bannerW = 620.0f;
        float bannerH = 75.0f;
        float bannerX = (io.DisplaySize.x - bannerW) * 0.5f;
        float bannerY = io.DisplaySize.y * 0.28f;

        float alpha = std::min(guardian->GetVictoryTimer(), 1.0f);
        ImU32 bgCol = IM_COL32(14, 18, 24, static_cast<int>(alpha * 240.0f));
        ImU32 goldCol = IM_COL32(255, 205, 50, static_cast<int>(alpha * 255.0f));

        drawList->AddRectFilled(ImVec2(bannerX, bannerY), ImVec2(bannerX + bannerW, bannerY + bannerH), bgCol, 10.0f);
        drawList->AddRect(ImVec2(bannerX, bannerY), ImVec2(bannerX + bannerW, bannerY + bannerH), goldCol, 10.0f, 0, 1.8f);

        const char* vicTitle = "ROGUE GUARDIAN DEFEATED";
        ImVec2 vtSize = ImGui::CalcTextSize(vicTitle);
        drawList->AddText(ImVec2(bannerX + (bannerW - vtSize.x) * 0.5f, bannerY + 14.0f), goldCol, vicTitle);

        const char* vicSub = "SANCTUARY COURTYARD LIBERATED // SACRED ALTAR SECURED";
        ImVec2 vsSize = ImGui::CalcTextSize(vicSub);
        drawList->AddText(ImVec2(bannerX + (bannerW - vsSize.x) * 0.5f, bannerY + 42.0f), IM_COL32(220, 240, 255, static_cast<int>(alpha * 240.0f)), vicSub);
    }

    // 10. 3D Floating Combat Damage Numbers & Tactical Shooter AI Operator Nameplates in Viewport
    if (combat && io.DisplaySize.x > 0.0f && io.DisplaySize.y > 0.0f) {
        Mat4 view = camera.GetViewMatrix();
        Mat4 proj = camera.GetProjectionMatrix(io.DisplaySize.x / io.DisplaySize.y);
        combat->RenderDamageNumbers(camera, view, proj, io.DisplaySize.x, io.DisplaySize.y);

        if (scene) {
            Mat4 viewProj = proj * view;
            Vec3 playerPos = camera.GetPlayerPosition();
            for (const auto& ent : scene->GetEntities()) {
                if (!ent.Tag.Active || !ent.HasSkeletalMesh || !ent.HasAIController) continue;
                float dist = (ent.Transform.Position - playerPos).Length();
                if (dist > 55.0f) continue;

                // Project 3D head position to 2D screen space
                Vec3 headWorld = ent.Transform.Position + Vec3(0.0f, 2.05f, 0.0f);
                Vec4 clip = viewProj * Vec4(headWorld.x, headWorld.y, headWorld.z, 1.0f);
                if (clip.w <= 0.15f) continue;
                float ndcX = clip.x / clip.w;
                float ndcY = clip.y / clip.w;
                if (ndcX < -1.1f || ndcX > 1.1f || ndcY < -1.1f || ndcY > 1.1f) continue;

                float sx = (ndcX * 0.5f + 0.5f) * io.DisplaySize.x;
                float sy = (1.0f - (ndcY * 0.5f + 0.5f)) * io.DisplaySize.y;

                const auto& ai = ent.AIController;
                const bool isAlly = (ai.SquadTeam == 0);
                std::string stateTag = "READY";
                ImU32 stateCol = isAlly ? IM_COL32(75, 225, 255, 255) : IM_COL32(255, 195, 75, 255);
                if (ent.Health <= 0.0f) {
                    stateTag = "DOWN // RESPAWNING";
                    stateCol = IM_COL32(180, 70, 70, 230);
                } else if (ai.ReloadTimer > 0.0f) {
                    stateTag = "RELOADING MAG...";
                    stateCol = IM_COL32(255, 210, 60, 255);
                } else if (ai.RecoilTimer > 0.45f) {
                    stateTag = "FIRING [" + std::to_string(ai.MagazineAmmo) + "/" + std::to_string(ai.MaxMagazineAmmo) + "]";
                    stateCol = IM_COL32(255, 95, 55, 255);
                } else if (ai.State == AIState::Attack) {
                    if (ai.StrafeDir < -0.1f) stateTag = "STRAFE LEFT [" + std::to_string(ai.MagazineAmmo) + "]";
                    else if (ai.StrafeDir > 0.1f) stateTag = "STRAFE RIGHT [" + std::to_string(ai.MagazineAmmo) + "]";
                    else stateTag = "AIMING [" + std::to_string(ai.MagazineAmmo) + "/" + std::to_string(ai.MaxMagazineAmmo) + "]";
                } else if (ai.State == AIState::Chase) {
                    stateTag = "ADVANCING";
                } else if (ai.State == AIState::Patrol) {
                    stateTag = "PATROLLING";
                }

                std::string title = ent.Tag.Tag + " (" + std::to_string(static_cast<int>(dist)) + "m)";
                ImVec2 tSz = ImGui::CalcTextSize(title.c_str());
                ImVec2 sSz = ImGui::CalcTextSize(stateTag.c_str());

                float barW = 84.0f;
                float barH = 5.0f;
                float bx = sx - barW * 0.5f;
                float by = sy;

                SurvivalHUD::DrawShadowText(drawList, ImVec2(sx - tSz.x * 0.5f, by - 31.0f),
                                            isAlly ? IM_COL32(130, 235, 255, 255) : IM_COL32(248, 244, 232, 255),
                                            title.c_str());
                SurvivalHUD::DrawShadowText(drawList, ImVec2(sx - sSz.x * 0.5f, by - 16.0f),
                                            stateCol, stateTag.c_str());

                // Health Bar
                drawList->AddRectFilled(ImVec2(bx - 1.0f, by - 1.0f), ImVec2(bx + barW + 1.0f, by + barH + 1.0f),
                                        IM_COL32(8, 10, 14, 215), 2.0f);
                float hpRatio = std::clamp(ent.Health / std::max(1.0f, ent.MaxHealth), 0.0f, 1.0f);
                ImU32 hpCol = isAlly ? IM_COL32(45, 205, 255, 255) : IM_COL32(240, 75, 50, 255);
                if (hpRatio > 0.0f) {
                    drawList->AddRectFilled(ImVec2(bx, by), ImVec2(bx + barW * hpRatio, by + barH), hpCol, 2.0f);
                }

                // 3D Muzzle Flash Glint at gun barrel tip when firing
                if (ent.Health > 0.0f && ai.RecoilTimer > 0.68f && ent.SkeletalMesh.AttachedChildID != 0) {
                    if (const auto* wpnRec = scene->FindRecord(ent.SkeletalMesh.AttachedChildID)) {
                        Vec3 muzzleWorld = wpnRec->Transform.Position + Vec3(0.0f, 0.06f, 0.0f);
                        Vec4 mClip = viewProj * Vec4(muzzleWorld.x, muzzleWorld.y, muzzleWorld.z, 1.0f);
                        if (mClip.w > 0.15f) {
                            float mx = ((mClip.x / mClip.w) * 0.5f + 0.5f) * io.DisplaySize.x;
                            float my = (1.0f - ((mClip.y / mClip.w) * 0.5f + 0.5f)) * io.DisplaySize.y;
                            float flashAlpha = (ai.RecoilTimer - 0.68f) / 0.32f;
                            drawList->AddCircleFilled(ImVec2(mx, my), 14.0f * flashAlpha,
                                                      IM_COL32(255, 195, 70, static_cast<int>(160 * flashAlpha)), 16);
                            drawList->AddCircleFilled(ImVec2(mx, my), 6.0f * flashAlpha,
                                                      IM_COL32(255, 250, 220, static_cast<int>(245 * flashAlpha)), 12);
                        }
                    }
                }
            }
        }
    }
    } // end if (!isCanvasOnlyHUD)

    // 11. Dynamic Gameplay Trigger Notification Banner (Slide down from top)
    if (scene && scene->GetNotificationTimer() > 0.0f) {
        float notifTimer = scene->GetNotificationTimer();
        float alpha = std::min(notifTimer * 2.0f, 1.0f);
        if (notifTimer < 0.5f) alpha = notifTimer / 0.5f;

        const std::string& notifMsg = scene->GetActiveNotification();
        ImVec2 msgSz = ImGui::CalcTextSize(notifMsg.c_str());
        float nW = std::min(hudW - 40.0f, std::max(460.0f, msgSz.x + 122.0f));
        float nH = 44.0f;
        float nX = hudX + (hudW - nW) * 0.5f;
        float nY = hudY + (customShowcaseHUD ? 76.0f : 70.0f) + (1.0f - alpha) * -24.0f; // Smooth slide down

        if (isMinimalHUD) {
            // TLOU: small diamond icon + shadowed notification text, top-left under the objective
            const float ty = hudY + 52.0f;
            const int a = static_cast<int>(alpha * 240.0f);
            SurvivalHUD::DrawIconObjectiveDiamond(drawList, ImVec2(hudX + 30.0f, ty + 8.0f), 10.0f, IM_COL32(240, 212, 130, a));
            SurvivalHUD::DrawShadowText(drawList, ImVec2(hudX + 44.0f, ty), IM_COL32(242, 236, 215, a), notifMsg.c_str(),
                                    IM_COL32(0, 0, 0, static_cast<int>(alpha * 200.0f)));
        } else if (isHorrorHUD) {
            float hW = std::min(hudW - 60.0f, std::max(320.0f, msgSz.x + 52.0f));
            float hH = 38.0f;
            float hX = hudX + (hudW - hW) * 0.5f;
            float hY = hudY + hudH * 0.72f + (1.0f - alpha) * 14.0f;
            drawList->AddRectFilled(ImVec2(hX, hY), ImVec2(hX + hW, hY + hH),
                                    IM_COL32(7, 6, 7, static_cast<int>(alpha * 226.0f)), 2.0f);
            drawList->AddRect(ImVec2(hX, hY), ImVec2(hX + hW, hY + hH),
                              IM_COL32(138, 114, 84, static_cast<int>(alpha * 145.0f)), 2.0f, 0, 1.0f);
            drawList->AddRectFilled(ImVec2(hX, hY), ImVec2(hX + 3.0f, hY + hH),
                                    IM_COL32(168, 36, 28, static_cast<int>(alpha * 235.0f)), 0.0f);
            drawList->AddText(ImVec2(hX + (hW - msgSz.x) * 0.5f + 1.0f, hY + (hH - msgSz.y) * 0.5f + 1.0f),
                              IM_COL32(0, 0, 0, static_cast<int>(alpha * 200.0f)), notifMsg.c_str());
            drawList->AddText(ImVec2(hX + (hW - msgSz.x) * 0.5f, hY + (hH - msgSz.y) * 0.5f),
                              IM_COL32(236, 224, 202, static_cast<int>(alpha * 250.0f)), notifMsg.c_str());
        } else if (customShowcaseHUD) {
            drawList->AddRectFilled(ImVec2(nX, nY), ImVec2(nX + nW, nY + nH),
                                    IM_COL32(20, 14, 30, static_cast<int>(alpha * 236.0f)), 12.0f);
            drawList->AddRect(ImVec2(nX, nY), ImVec2(nX + nW, nY + nH),
                              IM_COL32(255, 178, 208, static_cast<int>(alpha * 225.0f)), 12.0f, 0, 1.4f);
            drawList->AddLine(ImVec2(nX + 18.0f, nY + 1.5f), ImVec2(nX + nW - 18.0f, nY + 1.5f),
                              IM_COL32(255, 222, 148, static_cast<int>(alpha * 155.0f)), 1.0f);

            // Notice Badge
            drawList->AddRectFilled(ImVec2(nX + 12.0f, nY + 9.0f), ImVec2(nX + 82.0f, nY + nH - 9.0f),
                                    IM_COL32(37, 99, 235, static_cast<int>(alpha * 245.0f)), 8.0f);
            drawList->AddText(ImVec2(nX + 20.0f, nY + 14.0f),
                              IM_COL32(255, 248, 252, static_cast<int>(alpha * 255.0f)), "EVENT");

            drawList->AddText(ImVec2(nX + 94.0f, nY + 14.0f),
                              IM_COL32(255, 246, 240, static_cast<int>(alpha * 255.0f)), notifMsg.c_str());
        } else {
            drawList->AddRectFilled(ImVec2(nX, nY), ImVec2(nX + nW, nY + nH),
                                    IM_COL32(10, 14, 20, static_cast<int>(alpha * 235.0f)), 8.0f);
            drawList->AddRect(ImVec2(nX, nY), ImVec2(nX + nW, nY + nH),
                              IM_COL32(61, 138, 245, static_cast<int>(alpha * 240.0f)), 8.0f, 0, 1.5f);

            // Badge [EVENT]
            drawList->AddRectFilled(ImVec2(nX + 12.0f, nY + 10.0f), ImVec2(nX + 74.0f, nY + nH - 10.0f),
                                    IM_COL32(37, 99, 235, static_cast<int>(alpha * 255.0f)), 4.0f);
            drawList->AddText(ImVec2(nX + 18.0f, nY + 14.0f), IM_COL32(255, 255, 255, static_cast<int>(alpha * 255.0f)), "EVENT");

            // Message text
            drawList->AddText(ImVec2(nX + 86.0f, nY + 14.0f), IM_COL32(225, 240, 255, static_cast<int>(alpha * 255.0f)), notifMsg.c_str());
        }
    }

    // 11.5. Dynamic In-Game Runtime UI (UMG-Style Data-Driven Canvas + Lua Script UI Commands)
    if (scene && scene->GetState() == SceneState::Play) {
        CombatSystem* hudCombat = renderer.GetCombatSystem();
        auto applyCanvasBindings = [&](UICanvas& cvs) {
            for (auto& el : cvs.GetElements()) {
                if (el.BindingSource.empty()) continue;
                if (el.BindingSource == "PlayerHealth" && hudCombat) {
                    const float curH = hudCombat->GetPlayerHealth();
                    const float maxH = std::max(1.0f, hudCombat->GetPlayerMaxHealth());
                    el.Value = std::clamp(curH / maxH, 0.0f, 1.0f);
                    if (el.Type == UIElementType::Text) {
                        el.Text = std::to_string(static_cast<int>(curH)) + " / " + std::to_string(static_cast<int>(maxH)) + " HP";
                    }
                } else if (el.BindingSource == "PlayerStamina") {
                    SpellSystem* sp = renderer.GetSpellSystem();
                    el.Value = sp ? std::clamp(sp->GetManaPercent(), 0.0f, 1.0f) : 1.0f;
                    if (el.Type == UIElementType::Text) {
                        el.Text = std::to_string(static_cast<int>(el.Value * 100.0f)) + "%";
                    }
                } else if (el.BindingSource == "FPS") {
                    const int fps = static_cast<int>(std::round(io.Framerate));
                    if (el.Type == UIElementType::Text) {
                        el.Text = std::to_string(fps) + " FPS";
                    }
                    el.Value = std::clamp(io.Framerate / 120.0f, 0.0f, 1.0f);
                }
            }
        };

        auto handleCanvasClick = [&](const UIElement& elem) {
            if (!elem.OnClickEvent.empty()) {
                scene->TriggerUIButtonClick(elem.OnClickEvent);
            }
            scene->TriggerUIButtonClick(elem.Name);
            if (m_ScriptEngine && m_ScriptEngine->IsRunning()) {
                m_ScriptEngine->InvokeUIButtonClick(elem.Name, elem.OnClickEvent);
            }
        };

        // Render Scene Viewport UI Canvas
        if (scene->IsHUDCanvasEnabled() && !isHorrorHUD) {
            applyCanvasBindings(scene->GetHUDCanvas());
            scene->GetHUDCanvas().Render(hudX, hudY, hudW, hudH, drawList, handleCanvasClick, 1.0f, true);
        }

        // Render Entity UICanvas components
        for (const auto& ent : scene->GetEntities()) {
            if (ent.Tag.Active && ent.HasUICanvas && ent.UICanvasComp.Enabled) {
                UICanvas& entCvs = const_cast<UICanvas&>(ent.UICanvasComp.Canvas);
                applyCanvasBindings(entCvs);
                entCvs.Render(hudX, hudY, hudW, hudH, drawList, handleCanvasClick, 1.0f, true);
            }
        }

        // Render Script-Driven GameUICommands (from hela.ui_text, hela.ui_bar, hela.ui_panel, hela.ui_button, hela.ui_image, hela.ui_rect, hela.ui_vignette, hela.ui_line, hela.ui_circle, hela.ui_arc, hela.ui_grad_rect, hela.ui_slider, hela.ui_button_ex)
        const auto& uiCmds = scene->GetUICommands();
        const ImVec2 mousePos = io.MousePos;
        const bool mouseClicked = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        const bool mouseDown = ImGui::IsMouseDown(ImGuiMouseButton_Left);
        if (!mouseDown) {
            scene->SetActiveSliderDragID("");
        }
        scene->ClearUIHoverState();
        if (hudW > 1.0f && hudH > 1.0f) {
            scene->SetViewportMouseNorm({
                std::clamp((mousePos.x - hudX) / hudW, 0.0f, 1.0f),
                std::clamp((mousePos.y - hudY) / hudH, 0.0f, 1.0f)
            });
        }
        ImFont* uiFont = ImGui::GetFont();
        const float baseFontSize = ImGui::GetFontSize();

        for (const auto& cmd : uiCmds) {
            float px = hudX + ((cmd.X <= 1.0f && cmd.X >= 0.0f) ? (cmd.X * hudW) : cmd.X);
            float py = hudY + ((cmd.Y <= 1.0f && cmd.Y >= 0.0f) ? (cmd.Y * hudH) : cmd.Y);
            float pw = (cmd.W <= 1.0f && cmd.W > 0.0f)  ? (cmd.W * hudW) : (cmd.W > 0.0f ? cmd.W : 160.0f);
            float ph = (cmd.H <= 1.0f && cmd.H > 0.0f)  ? (cmd.H * hudH) : (cmd.H > 0.0f ? cmd.H : 32.0f);

            ImU32 col = ImGui::ColorConvertFloat4ToU32(ImVec4(cmd.Color.x, cmd.Color.y, cmd.Color.z, cmd.Color.w));

            switch (cmd.Type) {
                case GameUICommandType::Text: {
                    const float fontSz = std::max(8.0f, baseFontSize * std::clamp(cmd.Scale, 0.4f, 5.0f));
                    ImVec2 tsz = uiFont ? uiFont->CalcTextSizeA(fontSz, FLT_MAX, 0.0f, cmd.Text.c_str())
                                        : ImGui::CalcTextSize(cmd.Text.c_str());
                    float tx = cmd.Centered ? (px - tsz.x * 0.5f) : px;
                    float ty = cmd.Centered ? (py - tsz.y * 0.5f) : py;
                    ImU32 shadowCol = IM_COL32(0, 0, 0, static_cast<int>(std::clamp(cmd.Color.w, 0.0f, 1.0f) * 215.0f));
                    if (uiFont) {
                        drawList->AddText(uiFont, fontSz, ImVec2(tx + 1.5f, ty + 1.5f), shadowCol, cmd.Text.c_str());
                        drawList->AddText(uiFont, fontSz, ImVec2(tx, ty), col, cmd.Text.c_str());
                    } else {
                        drawList->AddText(ImVec2(tx + 1.0f, ty + 1.0f), shadowCol, cmd.Text.c_str());
                        drawList->AddText(ImVec2(tx, ty), col, cmd.Text.c_str());
                    }
                    break;
                }
                case GameUICommandType::Bar: {
                    float rounding = isHorrorHUD ? 1.5f : (customShowcaseHUD ? 6.0f : 4.0f);
                    drawList->AddRectFilled(ImVec2(px, py), ImVec2(px + pw, py + ph),
                                            isHorrorHUD ? IM_COL32(14, 13, 12, 225) : (customShowcaseHUD ? IM_COL32(22, 16, 34, 225) : IM_COL32(16, 20, 28, 220)), rounding);
                    float fillW = std::clamp(cmd.Value, 0.0f, 1.0f) * pw;
                    if (fillW > 1.0f) {
                        drawList->AddRectFilled(ImVec2(px, py), ImVec2(px + fillW, py + ph), col, rounding);
                        if (!isHorrorHUD && customShowcaseHUD && ph >= 8.0f) {
                            drawList->AddRectFilled(ImVec2(px + 2.0f, py + 1.5f), ImVec2(px + std::max(2.0f, fillW - 2.0f), py + ph * 0.42f),
                                                    IM_COL32(255, 255, 255, 48), rounding * 0.5f);
                        }
                    }
                    drawList->AddRect(ImVec2(px, py), ImVec2(px + pw, py + ph),
                                      isHorrorHUD ? IM_COL32(130, 114, 92, 145) : (customShowcaseHUD ? IM_COL32(255, 206, 152, 175) : IM_COL32(80, 95, 120, 180)), rounding, 0, 1.0f);
                    if (!cmd.Text.empty()) {
                        ImVec2 tsz = ImGui::CalcTextSize(cmd.Text.c_str());
                        drawList->AddText(ImVec2(px + (pw - tsz.x) * 0.5f + 1.0f, py + (ph - tsz.y) * 0.5f + 1.0f), IM_COL32(0, 0, 0, 210), cmd.Text.c_str());
                        drawList->AddText(ImVec2(px + (pw - tsz.x) * 0.5f, py + (ph - tsz.y) * 0.5f), IM_COL32(236, 228, 212, 245), cmd.Text.c_str());
                    }
                    break;
                }
                case GameUICommandType::Panel: {
                    float rounding = isHorrorHUD ? 2.0f : (customShowcaseHUD ? 10.0f : 6.0f);
                    drawList->AddRectFilled(ImVec2(px, py), ImVec2(px + pw, py + ph), col, rounding);
                    if (isHorrorHUD) {
                        drawList->AddRect(ImVec2(px, py), ImVec2(px + pw, py + ph), IM_COL32(138, 118, 90, 155), rounding, 0, 1.0f);
                        drawList->AddLine(ImVec2(px, py + 1.0f), ImVec2(px + pw, py + 1.0f), IM_COL32(168, 42, 32, 130), 1.5f);
                    } else if (customShowcaseHUD) {
                        drawList->AddRect(ImVec2(px, py), ImVec2(px + pw, py + ph), IM_COL32(246, 186, 208, 195), rounding, 0, 1.3f);
                        drawList->AddLine(ImVec2(px + 14.0f, py + 1.5f), ImVec2(px + pw - 14.0f, py + 1.5f),
                                          IM_COL32(255, 224, 152, 145), 1.0f);
                    } else {
                        drawList->AddRect(ImVec2(px, py), ImVec2(px + pw, py + ph), IM_COL32(100, 140, 220, 200), rounding, 0, 1.2f);
                    }
                    if (!cmd.Text.empty()) {
                        if (isHorrorHUD) {
                            drawList->AddText(ImVec2(px + 14.0f, py + 9.0f), IM_COL32(218, 196, 156, 250), cmd.Text.c_str());
                            drawList->AddLine(ImVec2(px + 14.0f, py + 28.0f), ImVec2(px + pw - 14.0f, py + 28.0f),
                                              IM_COL32(148, 124, 92, 95), 1.0f);
                        } else if (customShowcaseHUD) {
                            drawList->AddText(ImVec2(px + 12.0f, py + 8.0f), IM_COL32(255, 224, 158, 255), cmd.Text.c_str());
                            drawList->AddLine(ImVec2(px + 12.0f, py + 25.0f), ImVec2(px + pw - 12.0f, py + 25.0f),
                                              IM_COL32(255, 192, 214, 95), 1.0f);
                        } else {
                            drawList->AddText(ImVec2(px + 10.0f, py + 8.0f), IM_COL32(255, 255, 255, 255), cmd.Text.c_str());
                        }
                    }
                    break;
                }
                case GameUICommandType::Banner: {
                    float banW = std::max(pw, 560.0f);
                    float banH = std::max(ph, cmd.SubText.empty() ? 60.0f : 86.0f);
                    float banX = hudX + (hudW - banW) * 0.5f;
                    float banY = hudY + hudH * (isHorrorHUD ? 0.22f : 0.19f);
                    if (isHorrorHUD) {
                        float titleSz = baseFontSize * 1.65f;
                        ImVec2 tsz = uiFont ? uiFont->CalcTextSizeA(titleSz, FLT_MAX, 0.0f, cmd.Text.c_str())
                                            : ImGui::CalcTextSize(cmd.Text.c_str());
                        banW = std::max(banW, tsz.x + 88.0f);
                        banX = hudX + (hudW - banW) * 0.5f;
                        drawList->AddRectFilled(ImVec2(banX, banY), ImVec2(banX + banW, banY + banH), IM_COL32(5, 5, 6, 208), 1.0f);
                        drawList->AddLine(ImVec2(banX + 24.0f, banY + 4.0f), ImVec2(banX + banW - 24.0f, banY + 4.0f), IM_COL32(168, 42, 32, 190), 1.2f);
                        drawList->AddLine(ImVec2(banX + 24.0f, banY + banH - 4.0f), ImVec2(banX + banW - 24.0f, banY + banH - 4.0f), IM_COL32(142, 122, 92, 140), 1.0f);
                        if (uiFont) {
                            float ty = cmd.SubText.empty() ? (banY + (banH - tsz.y) * 0.5f) : (banY + 15.0f);
                            drawList->AddText(uiFont, titleSz, ImVec2(banX + (banW - tsz.x) * 0.5f + 2.0f, ty + 2.0f), IM_COL32(0, 0, 0, 225), cmd.Text.c_str());
                            drawList->AddText(uiFont, titleSz, ImVec2(banX + (banW - tsz.x) * 0.5f, ty), col, cmd.Text.c_str());
                            if (!cmd.SubText.empty()) {
                                ImVec2 ssz = ImGui::CalcTextSize(cmd.SubText.c_str());
                                drawList->AddText(ImVec2(banX + (banW - ssz.x) * 0.5f + 1.0f, ty + tsz.y + 10.0f), IM_COL32(0, 0, 0, 210), cmd.SubText.c_str());
                                drawList->AddText(ImVec2(banX + (banW - ssz.x) * 0.5f, ty + tsz.y + 9.0f), IM_COL32(216, 208, 194, 232), cmd.SubText.c_str());
                            }
                        }
                        break;
                    } else if (customShowcaseHUD) {
                        drawList->AddRectFilled(ImVec2(banX, banY), ImVec2(banX + banW, banY + banH), IM_COL32(18, 12, 28, 212), 14.0f);
                        float midX = banX + banW * 0.5f;
                        drawList->AddLine(ImVec2(banX + 26.0f, banY + 6.0f), ImVec2(banX + banW - 26.0f, banY + 6.0f), IM_COL32(255, 214, 138, 195), 1.4f);
                        drawList->AddLine(ImVec2(banX + 26.0f, banY + banH - 6.0f), ImVec2(banX + banW - 26.0f, banY + banH - 6.0f), IM_COL32(255, 178, 206, 185), 1.4f);
                        drawList->AddQuadFilled(ImVec2(midX, banY + 1.5f), ImVec2(midX + 5.5f, banY + 6.0f),
                                                ImVec2(midX, banY + 10.5f), ImVec2(midX - 5.5f, banY + 6.0f), IM_COL32(255, 224, 152, 240));
                        drawList->AddQuadFilled(ImVec2(midX, banY + banH - 10.5f), ImVec2(midX + 5.5f, banY + banH - 6.0f),
                                                ImVec2(midX, banY + banH - 1.5f), ImVec2(midX - 5.5f, banY + banH - 6.0f), IM_COL32(255, 184, 212, 240));
                    } else {
                        drawList->AddRectFilled(ImVec2(banX, banY), ImVec2(banX + banW, banY + banH), IM_COL32(10, 12, 18, 232), 8.0f);
                        drawList->AddRect(ImVec2(banX, banY), ImVec2(banX + banW, banY + banH), col, 8.0f, 0, 1.5f);
                    }
                    ImVec2 tsz = ImGui::CalcTextSize(cmd.Text.c_str());
                    if (cmd.SubText.empty()) {
                        drawList->AddText(ImVec2(banX + (banW - tsz.x) * 0.5f, banY + (banH - tsz.y) * 0.5f), col, cmd.Text.c_str());
                    } else {
                        ImVec2 ssz = ImGui::CalcTextSize(cmd.SubText.c_str());
                        drawList->AddText(ImVec2(banX + (banW - tsz.x) * 0.5f + 1.0f, banY + 17.0f), IM_COL32(0, 0, 0, 180), cmd.Text.c_str());
                        drawList->AddText(ImVec2(banX + (banW - tsz.x) * 0.5f, banY + 16.0f), col, cmd.Text.c_str());
                        drawList->AddText(ImVec2(banX + (banW - ssz.x) * 0.5f, banY + 22.0f + tsz.y + 6.0f), IM_COL32(246, 238, 242, 235), cmd.SubText.c_str());
                    }
                    break;
                }
                case GameUICommandType::Button: {
                    bool hovered = (mousePos.x >= px && mousePos.x <= px + pw && mousePos.y >= py && mousePos.y <= py + ph);
                    const float fontSz = std::max(10.0f, baseFontSize * std::clamp(cmd.Scale, 0.5f, 3.0f));
                    ImVec2 tsz = uiFont ? uiFont->CalcTextSizeA(fontSz, FLT_MAX, 0.0f, cmd.Text.c_str())
                                        : ImGui::CalcTextSize(cmd.Text.c_str());
                    if (isHorrorHUD) {
                        ImU32 btnBg = hovered ? IM_COL32(62, 16, 14, 215) : IM_COL32(10, 9, 10, 188);
                        ImU32 btnBorder = hovered ? IM_COL32(212, 68, 52, 235) : IM_COL32(138, 120, 96, 140);
                        drawList->AddRectFilled(ImVec2(px, py), ImVec2(px + pw, py + ph), btnBg, 1.5f);
                        drawList->AddRect(ImVec2(px, py), ImVec2(px + pw, py + ph), btnBorder, 1.5f, 0, hovered ? 1.5f : 1.0f);
                        if (hovered) {
                            drawList->AddRectFilled(ImVec2(px, py), ImVec2(px + 3.5f, py + ph), IM_COL32(214, 52, 40, 245), 0.0f);
                        }
                        ImU32 txtCol = hovered ? IM_COL32(252, 244, 230, 255) : IM_COL32(214, 204, 188, 235);
                        if (uiFont) {
                            drawList->AddText(uiFont, fontSz, ImVec2(px + (pw - tsz.x) * 0.5f + 1.0f, py + (ph - tsz.y) * 0.5f + 1.0f), IM_COL32(0, 0, 0, 210), cmd.Text.c_str());
                            drawList->AddText(uiFont, fontSz, ImVec2(px + (pw - tsz.x) * 0.5f, py + (ph - tsz.y) * 0.5f), txtCol, cmd.Text.c_str());
                        } else {
                            drawList->AddText(ImVec2(px + (pw - tsz.x) * 0.5f, py + (ph - tsz.y) * 0.5f), txtCol, cmd.Text.c_str());
                        }
                    } else {
                        ImU32 btnBg = hovered ? IM_COL32(45, 95, 180, 240) : IM_COL32(24, 32, 48, 220);
                        drawList->AddRectFilled(ImVec2(px, py), ImVec2(px + pw, py + ph), btnBg, 4.0f);
                        drawList->AddRect(ImVec2(px, py), ImVec2(px + pw, py + ph), col, 4.0f, 0, hovered ? 1.5f : 1.0f);
                        drawList->AddText(ImVec2(px + (pw - tsz.x) * 0.5f, py + (ph - tsz.y) * 0.5f), IM_COL32(255, 255, 255, 255), cmd.Text.c_str());
                    }
                    if (hovered && mouseClicked) {
                        scene->TriggerUIButtonClick(cmd.Text);
                    }
                    break;
                }
                case GameUICommandType::Image: {
                    const std::string& imgPath = !cmd.TexturePath.empty() ? cmd.TexturePath : cmd.SubText;
                    auto tex = imgPath.empty() ? nullptr : Texture2D::GetOrLoad(imgPath, true);
                    if (uintptr_t texHandle = tex ? tex->GetOrCreateImGuiTextureHandle() : 0) {
                        drawList->AddImage(reinterpret_cast<ImTextureID>(texHandle),
                                           ImVec2(px, py), ImVec2(px + pw, py + ph),
                                           ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), col);
                    } else {
                        drawList->AddRectFilled(ImVec2(px, py), ImVec2(px + pw, py + ph), col, 4.0f);
                    }
                    break;
                }
                case GameUICommandType::Rect: {
                    if (cmd.Color.w > 0.001f) {
                        drawList->AddRectFilled(ImVec2(px, py), ImVec2(px + pw, py + ph), col, cmd.Rounding);
                    }
                    if (cmd.BorderColor.w > 0.001f) {
                        ImU32 bCol = ImGui::ColorConvertFloat4ToU32(ImVec4(cmd.BorderColor.x, cmd.BorderColor.y, cmd.BorderColor.z, cmd.BorderColor.w));
                        drawList->AddRect(ImVec2(px, py), ImVec2(px + pw, py + ph), bCol, cmd.Rounding, 0, std::max(1.0f, cmd.Thickness));
                    }
                    break;
                }
                case GameUICommandType::Vignette: {
                    const float intensity = std::clamp(cmd.Value, 0.0f, 1.0f);
                    if (intensity > 0.005f) {
                        const int r8 = static_cast<int>(std::clamp(cmd.Color.x, 0.0f, 1.0f) * 255.0f);
                        const int g8 = static_cast<int>(std::clamp(cmd.Color.y, 0.0f, 1.0f) * 255.0f);
                        const int b8 = static_cast<int>(std::clamp(cmd.Color.z, 0.0f, 1.0f) * 255.0f);
                        const float maxA = std::clamp(cmd.Color.w * intensity, 0.0f, 0.92f) * 255.0f;
                        const ImU32 cOut = IM_COL32(r8, g8, b8, static_cast<int>(maxA));
                        const ImU32 cMid = IM_COL32(r8, g8, b8, static_cast<int>(maxA * 0.42f));
                        const ImU32 cClr = IM_COL32(r8, g8, b8, 0);
                        const float edgeW = hudW * (0.14f + 0.14f * intensity);
                        const float edgeH = hudH * (0.15f + 0.14f * intensity);
                        drawList->AddRectFilledMultiColor(ImVec2(hudX, hudY), ImVec2(hudX + hudW, hudY + edgeH), cOut, cOut, cClr, cClr);
                        drawList->AddRectFilledMultiColor(ImVec2(hudX, hudY + hudH - edgeH), ImVec2(hudX + hudW, hudY + hudH), cClr, cClr, cOut, cOut);
                        drawList->AddRectFilledMultiColor(ImVec2(hudX, hudY), ImVec2(hudX + edgeW, hudY + hudH), cOut, cClr, cClr, cOut);
                        drawList->AddRectFilledMultiColor(ImVec2(hudX + hudW - edgeW, hudY), ImVec2(hudX + hudW, hudY + hudH), cClr, cOut, cOut, cClr);
                        if (intensity > 0.35f) {
                            drawList->AddRectFilledMultiColor(ImVec2(hudX, hudY), ImVec2(hudX + edgeW * 1.5f, hudY + edgeH * 1.5f), cMid, cClr, cClr, cClr);
                            drawList->AddRectFilledMultiColor(ImVec2(hudX + hudW - edgeW * 1.5f, hudY), ImVec2(hudX + hudW, hudY + edgeH * 1.5f), cClr, cMid, cClr, cClr);
                            drawList->AddRectFilledMultiColor(ImVec2(hudX, hudY + hudH - edgeH * 1.5f), ImVec2(hudX + edgeW * 1.5f, hudY + hudH), cClr, cClr, cClr, cMid);
                            drawList->AddRectFilledMultiColor(ImVec2(hudX + hudW - edgeW * 1.5f, hudY + hudH - edgeH * 1.5f), ImVec2(hudX + hudW, hudY + hudH), cClr, cClr, cMid, cClr);
                        }
                    }
                    break;
                }
                case GameUICommandType::Line: {
                    float px2 = hudX + ((cmd.W <= 1.0f && cmd.W >= 0.0f) ? (cmd.W * hudW) : cmd.W);
                    float py2 = hudY + ((cmd.H <= 1.0f && cmd.H >= 0.0f) ? (cmd.H * hudH) : cmd.H);
                    drawList->AddLine(ImVec2(px, py), ImVec2(px2, py2), col, std::max(0.75f, cmd.Thickness));
                    break;
                }
                case GameUICommandType::Circle: {
                    float radPx = (cmd.W <= 1.0f && cmd.W > 0.0f) ? (cmd.W * hudH) : std::max(1.0f, cmd.W);
                    int segs = std::clamp(static_cast<int>(cmd.Value), 8, 96);
                    if (cmd.Rounding > 0.5f) {
                        drawList->AddCircleFilled(ImVec2(px, py), radPx, col, segs);
                    } else {
                        drawList->AddCircle(ImVec2(px, py), radPx, col, segs, std::max(0.75f, cmd.Thickness));
                    }
                    break;
                }
                case GameUICommandType::Arc: {
                    float radPx = (cmd.W <= 1.0f && cmd.W > 0.0f) ? (cmd.W * hudH) : std::max(1.0f, cmd.W);
                    int segs = std::clamp(static_cast<int>(cmd.Rounding), 6, 64);
                    drawList->PathClear();
                    drawList->PathArcTo(ImVec2(px, py), radPx, cmd.H, cmd.Value, segs);
                    drawList->PathStroke(col, 0, std::max(1.0f, cmd.Thickness));
                    break;
                }
                case GameUICommandType::GradientRect: {
                    ImU32 c1 = col;
                    ImU32 c2 = ImGui::ColorConvertFloat4ToU32(ImVec4(cmd.BorderColor.x, cmd.BorderColor.y, cmd.BorderColor.z, cmd.BorderColor.w));
                    if (cmd.Centered) { // vertical gradient
                        drawList->AddRectFilledMultiColor(ImVec2(px, py), ImVec2(px + pw, py + ph), c1, c1, c2, c2);
                    } else { // horizontal gradient
                        drawList->AddRectFilledMultiColor(ImVec2(px, py), ImVec2(px + pw, py + ph), c1, c2, c2, c1);
                    }
                    break;
                }
                case GameUICommandType::Slider: {
                    const std::string& sid = !cmd.SubText.empty() ? cmd.SubText : cmd.Text;
                    const bool hovered = (mousePos.x >= px - 6.0f && mousePos.x <= px + pw + 6.0f &&
                                          mousePos.y >= py - 6.0f && mousePos.y <= py + ph + 6.0f);
                    if (hovered) scene->MarkUIHovered(sid);
                    if (hovered && mouseClicked) {
                        scene->SetActiveSliderDragID(sid);
                    }
                    float val = std::clamp(cmd.Value, 0.0f, 1.0f);
                    const bool dragging = mouseDown && (scene->GetActiveSliderDragID() == sid);
                    if (dragging && pw > 1.0f) {
                        val = std::clamp((mousePos.x - px) / pw, 0.0f, 1.0f);
                        scene->SetUISliderResult(sid, val);
                    }
                    const float trackY = py + ph * 0.5f;
                    const float trackH = std::max(4.0f, ph * 0.34f);
                    drawList->AddRectFilled(ImVec2(px, trackY - trackH * 0.5f), ImVec2(px + pw, trackY + trackH * 0.5f),
                                            IM_COL32(14, 22, 24, 230), 3.0f);
                    drawList->AddRect(ImVec2(px, trackY - trackH * 0.5f), ImVec2(px + pw, trackY + trackH * 0.5f),
                                      hovered || dragging ? IM_COL32(100, 220, 170, 220) : IM_COL32(55, 95, 86, 175), 3.0f, 0, 1.0f);
                    const float fillX = px + val * pw;
                    if (fillX > px + 1.0f) {
                        drawList->AddRectFilled(ImVec2(px, trackY - trackH * 0.5f), ImVec2(fillX, trackY + trackH * 0.5f), col, 3.0f);
                    }
                    const float thumbR = std::max(5.5f, ph * 0.36f);
                    drawList->AddCircleFilled(ImVec2(fillX, trackY), thumbR + (dragging ? 1.5f : 0.0f),
                                              dragging ? IM_COL32(255, 255, 255, 255) : IM_COL32(215, 248, 232, 250), 20);
                    drawList->AddCircle(ImVec2(fillX, trackY), thumbR + (dragging ? 1.5f : 0.0f), col, 20, 1.8f);
                    break;
                }
                case GameUICommandType::ButtonEx: {
                    const std::string& bid = !cmd.SubText.empty() ? cmd.SubText : cmd.Text;
                    const bool hovered = (mousePos.x >= px && mousePos.x <= px + pw && mousePos.y >= py && mousePos.y <= py + ph);
                    const bool selected = cmd.Centered;
                    if (hovered) scene->MarkUIHovered(bid);

                    const float fontSz = std::max(10.0f, baseFontSize * std::clamp(cmd.Scale, 0.5f, 3.0f));
                    ImVec2 tsz = uiFont ? uiFont->CalcTextSizeA(fontSz, FLT_MAX, 0.0f, cmd.Text.c_str())
                                        : ImGui::CalcTextSize(cmd.Text.c_str());

                    const int ar = static_cast<int>(std::clamp(cmd.Color.x, 0.0f, 1.0f) * 255.0f);
                    const int ag = static_cast<int>(std::clamp(cmd.Color.y, 0.0f, 1.0f) * 255.0f);
                    const int ab = static_cast<int>(std::clamp(cmd.Color.z, 0.0f, 1.0f) * 255.0f);
                    const float alpha = std::clamp(cmd.Color.w, 0.1f, 1.0f);

                    ImU32 bgL = (selected || hovered)
                        ? IM_COL32(std::min(255, ar / 2 + 12), std::min(255, ag / 2 + 16), std::min(255, ab / 2 + 14), static_cast<int>(220 * alpha))
                        : IM_COL32(10, 16, 18, static_cast<int>(195 * alpha));
                    ImU32 bgR = (selected || hovered)
                        ? IM_COL32(std::min(255, ar / 4 + 8), std::min(255, ag / 4 + 12), std::min(255, ab / 4 + 12), static_cast<int>(200 * alpha))
                        : IM_COL32(6, 10, 12, static_cast<int>(175 * alpha));
                    drawList->AddRectFilledMultiColor(ImVec2(px, py), ImVec2(px + pw, py + ph), bgL, bgR, bgR, bgL);

                    ImU32 borderCol = (selected || hovered)
                        ? IM_COL32(ar, ag, ab, 245)
                        : IM_COL32(std::max(40, ar / 2), std::max(55, ag / 2), std::max(50, ab / 2), 145);
                    drawList->AddRect(ImVec2(px, py), ImVec2(px + pw, py + ph), borderCol, 2.0f, 0, (selected || hovered) ? 1.6f : 1.0f);

                    // Left tactical accent bar
                    const float accentW = (selected || hovered) ? 4.5f : 2.5f;
                    drawList->AddRectFilled(ImVec2(px, py), ImVec2(px + accentW, py + ph),
                                            (selected || hovered) ? IM_COL32(ar, ag, ab, 255) : IM_COL32(ar, ag, ab, 150), 0.0f);

                    ImU32 txtCol = (selected || hovered) ? IM_COL32(246, 255, 250, 255) : IM_COL32(198, 218, 210, 238);
                    const float tx = px + (pw - tsz.x) * 0.5f;
                    const float ty = py + (ph - tsz.y) * 0.5f;
                    if (uiFont) {
                        drawList->AddText(uiFont, fontSz, ImVec2(tx + 1.0f, ty + 1.0f), IM_COL32(0, 0, 0, 215), cmd.Text.c_str());
                        drawList->AddText(uiFont, fontSz, ImVec2(tx, ty), txtCol, cmd.Text.c_str());
                    } else {
                        drawList->AddText(ImVec2(tx, ty), txtCol, cmd.Text.c_str());
                    }
                    if (hovered && mouseClicked) {
                        scene->TriggerUIButtonClick(bid);
                    }
                    break;
                }
            }
        }
    }

    if (isPlayingInEditor) {
        drawList->PopClipRect();
    }

    // 12. In-Game Standalone Pause Menu Modal [ESC]
    if (m_ShowInGamePauseMenu) {
        float menuW = 380.0f;
        float menuH = 340.0f;
        float menuX = (io.DisplaySize.x - menuW) * 0.5f;
        float menuY = (io.DisplaySize.y - menuH) * 0.5f;

        // Dark dim background
        drawList->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(0, 0, 0, 180));

        // Center card window
        ImGui::SetNextWindowSize(ImVec2(menuW, menuH));
        ImGui::SetNextWindowPos(ImVec2(menuX, menuY));
        ImGuiWindowFlags pauseFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
        if (ImGui::Begin("##InGamePauseMenu", nullptr, pauseFlags)) {
            ImGui::Spacing();
            std::string displayTitle = "HELA ENGINE";
            if (scene && !scene->GetSettings().Title.empty()) {
                displayTitle = scene->GetSettings().Title;
            } else if (scene && !scene->GetCurrentScenePath().empty()) {
                displayTitle = std::filesystem::path(scene->GetCurrentScenePath()).stem().string();
            }

            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.24f, 0.54f, 0.96f, 1.0f));
            ImGui::SetCursorPosX((menuW - ImGui::CalcTextSize(displayTitle.c_str()).x) * 0.5f);
            ImGui::Text("%s", displayTitle.c_str());
            ImGui::PopStyleColor();

            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.6f, 0.65f, 0.75f, 1.0f));
            const char* pauseSub = "Game Paused";
            ImGui::SetCursorPosX((menuW - ImGui::CalcTextSize(pauseSub).x) * 0.5f);
            ImGui::Text("%s", pauseSub);
            ImGui::PopStyleColor();

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();
            ImGui::Spacing();

            float btnW = menuW - 40.0f;
            float btnH = 36.0f;
            ImGui::SetCursorPosX(20.0f);
            if (ImGui::Button("RESUME GAME (ESC)", ImVec2(btnW, btnH))) {
                m_ShowInGamePauseMenu = false;
            }

            ImGui::Spacing();
            ImGui::SetCursorPosX(20.0f);
            if (ImGui::Button("SAVE GAME (F6)", ImVec2(btnW, btnH))) {
                if (scene) {
                    ScriptEngine::SaveGameState(ScriptEngine::GetSaveSlot(), scene,
                        m_ScriptEngine ? m_ScriptEngine->GetQuestManager() : nullptr,
                        m_ScriptEngine ? m_ScriptEngine->GetDialogueManager() : nullptr);
                    ShowStatusMessage("Game Saved Successfully (Slot " + std::to_string(ScriptEngine::GetSaveSlot()) + ")");
                }
            }

            ImGui::Spacing();
            ImGui::SetCursorPosX(20.0f);
            if (ImGui::Button("OPTIONS / SETTINGS", ImVec2(btnW, btnH))) {
                m_ShowOptionsMenu = !m_ShowOptionsMenu;
            }

            ImGui::Spacing();
            ImGui::SetCursorPosX(20.0f);
            if (ImGui::Button("RESTART / RESPAWN", ImVec2(btnW, btnH))) {
                if (scene) {
                    scene->RestorePlaySnapshot();
                    scene->SavePlaySnapshot();
                }
                if (renderer.GetRogueGuardian()) renderer.GetRogueGuardian()->Reset();
                if (renderer.GetCombatSystem()) renderer.GetCombatSystem()->HealPlayer(100.0f);
                m_ShowInGamePauseMenu = false;
            }

            if (!m_StandaloneGameMode) {
                ImGui::Spacing();
                ImGui::SetCursorPosX(20.0f);
                if (ImGui::Button("RESUME EDITOR (F10)", ImVec2(btnW, btnH))) {
                    if (scene && (scene->GetState() == SceneState::Play || scene->GetState() == SceneState::Pause)) {
                        ScriptEngine::SaveGameState(ScriptEngine::GetSaveSlot(), scene,
                            m_ScriptEngine ? m_ScriptEngine->GetQuestManager() : nullptr,
                            m_ScriptEngine ? m_ScriptEngine->GetDialogueManager() : nullptr);
                    }
                    m_Visible = true;
                    m_ShowInGamePauseMenu = false;
                    if (scene) {
                        scene->SetState(SceneState::Edit);
                        scene->RestorePlaySnapshot();
                    }
                    camera.SetFlyMode(true);
                    ShowStatusMessage("Returned to Editor (Scene Restored)");
                }
            } else {
                ImGui::Spacing();
                ImGui::SetCursorPosX(20.0f);
                if (ImGui::Button("MAIN MENU", ImVec2(btnW, btnH))) {
                    if (scene) {
                        ScriptEngine::SaveGameState(ScriptEngine::GetSaveSlot(), scene,
                            m_ScriptEngine ? m_ScriptEngine->GetQuestManager() : nullptr,
                            m_ScriptEngine ? m_ScriptEngine->GetDialogueManager() : nullptr);
                    }
                    m_ShowInGamePauseMenu = false;
                    m_ShowMainMenu = true;
                    if (scene) scene->SetState(SceneState::Pause);
                }
            }

            ImGui::Spacing();
            ImGui::SetCursorPosX(20.0f);
            if (ImGui::Button("EXIT TO DESKTOP", ImVec2(btnW, btnH))) {
                if (scene && (scene->GetState() == SceneState::Play || scene->GetState() == SceneState::Pause)) {
                    ScriptEngine::SaveGameState(ScriptEngine::GetSaveSlot(), scene,
                        m_ScriptEngine ? m_ScriptEngine->GetQuestManager() : nullptr,
                        m_ScriptEngine ? m_ScriptEngine->GetDialogueManager() : nullptr);
                }
                if (m_Window) {
                    glfwSetWindowShouldClose(m_Window, true);
                }
                Engine::Get().Stop();
            }
        }
        ImGui::End();
    }

    // 13. Standalone Generic Main Menu [Title Screen]
    if (m_ShowMainMenu) {
        float menuW = 440.0f;
        float menuH = 460.0f;
        float menuX = (io.DisplaySize.x - menuW) * 0.5f;
        float menuY = (io.DisplaySize.y - menuH) * 0.5f;

        drawList->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(10, 12, 18, 245));

        ImGui::SetNextWindowSize(ImVec2(menuW, menuH));
        ImGui::SetNextWindowPos(ImVec2(menuX, menuY));
        ImGuiWindowFlags mainFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;
        if (ImGui::Begin("##StandaloneMainMenu", nullptr, mainFlags)) {
            ImGui::Spacing();
            std::string displayTitle = !m_StandaloneGameTitle.empty() ? m_StandaloneGameTitle : "HELA GAME CANVAS";
            if (scene && !scene->GetSettings().Title.empty() && m_StandaloneGameTitle.empty()) {
                displayTitle = scene->GetSettings().Title;
            }

            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.35f, 0.70f, 1.0f, 1.0f));
            float titleWidth = ImGui::CalcTextSize(displayTitle.c_str()).x;
            ImGui::SetCursorPosX((menuW - titleWidth) * 0.5f);
            ImGui::Text("%s", displayTitle.c_str());
            ImGui::PopStyleColor();

            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.50f, 0.55f, 0.65f, 1.0f));
            const char* subTitle = "Powered by HELA Native Engine 0.4.0";
            ImGui::SetCursorPosX((menuW - ImGui::CalcTextSize(subTitle).x) * 0.5f);
            ImGui::Text("%s", subTitle);
            ImGui::PopStyleColor();

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();
            ImGui::Spacing();

            float btnW = menuW - 60.0f;
            float btnH = 42.0f;

            static bool showSlotSelector = false;

            if (!showSlotSelector) {
                ImGui::SetCursorPosX(30.0f);
                if (ImGui::Button(Hela::Tr("MENU_NEW_GAME", "NEW GAME").c_str(), ImVec2(btnW, btnH))) {
                    ScriptEngine::SetSaveSlot(1);
                    m_ShowMainMenu = false;
                    if (scene) {
                        scene->RestorePlaySnapshot();
                        scene->SavePlaySnapshot();
                        scene->SetState(SceneState::Play);
                    }
                    camera.SetFlyMode(false);
                }

                ImGui::Spacing();
                ImGui::SetCursorPosX(30.0f);
                if (ImGui::Button(Hela::Tr("MENU_CONTINUE", "CONTINUE").c_str(), ImVec2(btnW, btnH))) {
                    std::string sceneStem = (scene && !scene->GetCurrentScenePath().empty()) ?
                        std::filesystem::path(scene->GetCurrentScenePath()).stem().string() : "sandbox";
                    if (sceneStem.empty()) sceneStem = "sandbox";

                    int bestSlot = 1;
                    std::string bestTime = "";
                    bool foundAny = false;
                    for (int slot = 1; slot <= 3; ++slot) {
                        std::string tStr, dStr;
                        if (ScriptEngine::GetSlotMetadata(slot, sceneStem, tStr, dStr)) {
                            if (!foundAny || tStr >= bestTime) {
                                bestTime = tStr;
                                bestSlot = slot;
                                foundAny = true;
                            }
                        }
                    }

                    ScriptEngine::SetSaveSlot(bestSlot);
                    m_ShowMainMenu = false;
                    if (scene) {
                        scene->RestorePlaySnapshot();
                        scene->SavePlaySnapshot();
                        scene->SetState(SceneState::Play);
                        if (foundAny) {
                            ScriptEngine::LoadGameState(bestSlot, scene,
                                m_ScriptEngine ? m_ScriptEngine->GetQuestManager() : nullptr,
                                m_ScriptEngine ? m_ScriptEngine->GetDialogueManager() : nullptr);
                        }
                    }
                    camera.SetFlyMode(false);
                }

                ImGui::Spacing();
                ImGui::SetCursorPosX(30.0f);
                if (ImGui::Button(Hela::Tr("MENU_LOAD_GAME", "LOAD GAME (SLOTS)").c_str(), ImVec2(btnW, btnH))) {
                    showSlotSelector = true;
                }

                ImGui::Spacing();
                ImGui::SetCursorPosX(30.0f);
                if (ImGui::Button(Hela::Tr("MENU_OPTIONS", "OPTIONS / SETTINGS").c_str(), ImVec2(btnW, btnH))) {
                    m_ShowOptionsMenu = !m_ShowOptionsMenu;
                }

                ImGui::Spacing();
                ImGui::SetCursorPosX(30.0f);
                if (ImGui::Button(Hela::Tr("MENU_EXIT", "EXIT TO DESKTOP").c_str(), ImVec2(btnW, btnH))) {
                    if (scene && (scene->GetState() == SceneState::Play || scene->GetState() == SceneState::Pause)) {
                        ScriptEngine::SaveGameState(ScriptEngine::GetSaveSlot(), scene,
                            m_ScriptEngine ? m_ScriptEngine->GetQuestManager() : nullptr,
                            m_ScriptEngine ? m_ScriptEngine->GetDialogueManager() : nullptr);
                    }
                    if (m_Window) glfwSetWindowShouldClose(m_Window, true);
                    Engine::Get().Stop();
                }
            } else {
                ImGui::TextColored(ImVec4(0.4f, 0.8f, 0.9f, 1.0f), "%s", Hela::Tr("MENU_SLOT_TITLE", "Select Save Profile Slot:").c_str());
                ImGui::Separator();
                ImGui::Spacing();

                std::string sceneStem = (scene && !scene->GetCurrentScenePath().empty()) ?
                    std::filesystem::path(scene->GetCurrentScenePath()).stem().string() : "sandbox";
                if (sceneStem.empty()) sceneStem = "sandbox";

                for (int slot = 1; slot <= 3; ++slot) {
                    std::string timeStr, details;
                    bool exists = ScriptEngine::GetSlotMetadata(slot, sceneStem, timeStr, details);
                    std::string label;
                    if (exists) {
                        label = "Slot " + std::to_string(slot) + ": " + (timeStr.empty() ? "Saved Game" : timeStr);
                        if (!details.empty()) label += " (" + details + ")";
                    } else {
                        label = "Slot " + std::to_string(slot) + " [Empty Slot / New Game]";
                    }

                    ImGui::SetCursorPosX(30.0f);
                    if (ImGui::Button(label.c_str(), ImVec2(btnW, 36.0f))) {
                        ScriptEngine::SetSaveSlot(slot);
                        m_ShowMainMenu = false;
                        if (scene) {
                            if (!exists) {
                                scene->RestorePlaySnapshot();
                                scene->SavePlaySnapshot();
                                scene->SetState(SceneState::Play);
                            } else {
                                scene->RestorePlaySnapshot();
                                scene->SavePlaySnapshot();
                                scene->SetState(SceneState::Play);
                                ScriptEngine::LoadGameState(slot, scene,
                                    m_ScriptEngine ? m_ScriptEngine->GetQuestManager() : nullptr,
                                    m_ScriptEngine ? m_ScriptEngine->GetDialogueManager() : nullptr);
                            }
                        }
                        camera.SetFlyMode(false);
                        showSlotSelector = false;
                    }
                }

                ImGui::Spacing();
                ImGui::SetCursorPosX(30.0f);
                if (ImGui::Button("<< BACK TO MENU", ImVec2(btnW, 32.0f))) {
                    showSlotSelector = false;
                }
            }
            ImGui::End();
        }
    }
}

} // namespace Hela
