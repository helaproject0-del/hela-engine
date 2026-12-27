#include "EditorHelpers.h"
#include "../Renderer/LightProbeVolume.h"
#include "../Asset/HpakArchive.h"
#include "EditorMaterialGraph.h"
#include "../Physics/RagdollSystem.h"
#include "../Gameplay/SaveGameManager.h"
#include "../Network/MultiplayerLobby.h"

namespace Hela {

namespace {

/// Tracks interactive widget edits in Details and World Settings and commits
/// a single pre-edit UndoSnapshot once the edit gesture finishes.
struct InspectorUndoTracker {
    Scene* LastScene = nullptr;
    uint32_t BaselineEntityID = 0;
    size_t UndoCountAtStart = 0;
    bool GestureActive = false;
    bool HasBaseline = false;
    EntityRecord BaselineRecord{};
    SceneSettings BaselineSettings{};

    void BeginFrame(Scene* scene, EntityRecord* selected) {
        if (!scene || scene->GetState() != SceneState::Edit) {
            Reset();
            return;
        }
        if (scene != LastScene) {
            Reset();
            LastScene = scene;
        }
        const uint32_t curID = selected ? selected->ID : 0;
        if (GestureActive && curID != BaselineEntityID) {
            GestureActive = false;
            HasBaseline = false;
        }
        if (!GestureActive) {
            UndoCountAtStart = scene->GetUndoCount();
            BaselineSettings = scene->GetSettings();
            if (selected) {
                BaselineRecord = *selected;
                BaselineEntityID = curID;
                HasBaseline = true;
            } else {
                BaselineEntityID = 0;
                HasBaseline = false;
            }
        }
    }

    void EndFrame(Scene* scene, uint32_t tabEntityID) {
        if (!scene || scene->GetState() != SceneState::Edit) {
            Reset();
            return;
        }
        const bool interacting = ImGui::IsAnyItemActive() ||
            (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_RootAndChildWindows) &&
             ImGui::IsAnyItemHovered() && ImGui::IsMouseClicked(0));
        if (interacting) {
            GestureActive = true;
        }
        if (GestureActive && !ImGui::IsAnyItemActive() && !ImGui::IsMouseDown(0)) {
            if (scene->GetUndoCount() == UndoCountAtStart) {
                if (tabEntityID != 0 && HasBaseline && tabEntityID == BaselineEntityID) {
                    if (EntityRecord* rec = scene->FindRecord(tabEntityID)) {
                        EntityRecord modified = *rec;
                        SceneSettings modifiedSettings = scene->GetSettings();
                        *rec = BaselineRecord;
                        scene->GetSettings() = BaselineSettings;
                        scene->PushUndoState();
                        *rec = std::move(modified);
                        scene->GetSettings() = std::move(modifiedSettings);
                    }
                } else {
                    SceneSettings modifiedSettings = scene->GetSettings();
                    scene->GetSettings() = BaselineSettings;
                    scene->PushUndoState();
                    scene->GetSettings() = std::move(modifiedSettings);
                }
            }
            GestureActive = false;
            HasBaseline = false;
        }
    }

    void Reset() {
        LastScene = nullptr;
        BaselineEntityID = 0;
        UndoCountAtStart = 0;
        GestureActive = false;
        HasBaseline = false;
    }
};

InspectorUndoTracker s_UndoTracker;

} // namespace

void EditorLayer::DrawInspectorDetailsTab(Scene* scene, Renderer3D& renderer, Camera3D& camera, AudioEngine* audio) {
    EntityRecord* selected = nullptr;
    if (scene && m_SelectedEntityID != 0) {
        for (auto& rec : scene->GetEntities()) {
            if (rec.ID == m_SelectedEntityID) {
                selected = &rec;
                break;
            }
        }
    }
    const uint32_t tabEntityID = selected ? selected->ID : 0;
    s_UndoTracker.BeginFrame(scene, selected);

                if (selected) {
                    // Modern Actor Title Card
                    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.090f, 0.098f, 0.118f, 0.95f));
                    ImGui::BeginChild("ActorHeaderCard", ImVec2(0, 96), true, ImGuiWindowFlags_NoScrollbar);
                    const char* typeName = "StaticMeshActor";
                    if (selected->HasPointLight) { typeName = "PointLightActor"; }
                    else if (selected->HasInteractive) { typeName = "InteractivePropActor"; }
                    else if (selected->HasMesh) { typeName = "StaticMeshActor"; }

                    ImGui::TextColored(ImVec4(0.55f, 0.72f, 0.94f, 1.0f), "%s", selected->Tag.Tag.c_str());
                    ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 8.0f, ImGui::GetWindowWidth() - 170.0f * ImGui::GetIO().FontGlobalScale));
                    if (!m_DetailsFloating) {
                        if (ImGui::SmallButton(ICON_FA_EXTERNAL_LINK_ALT " Pop")) {
                            m_DetailsFloating = true;
                        }
                        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Pop out Details into a floating multi-monitor window");
                    } else {
                        if (ImGui::SmallButton(ICON_FA_ARROW_CIRCLE_DOWN " Dock")) {
                            m_DetailsFloating = false;
                            m_ShowLeftSidebar = true;
                        }
                        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Dock back into Left Sidebar");
                    }
                    ImGui::SameLine();
                    ImGui::TextDisabled("%s #%u", typeName, selected->ID);

                    // Actor Mobility Selector
                    ImGui::TextDisabled("Mobility:");
                    ImGui::SameLine();
                    auto pushMobilityBtn = [&](int idx, const char* name) {
                        if (m_SelectedMobility == idx) {
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.043f, 0.290f, 0.400f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
                        } else {
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.078f, 0.110f, 0.161f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.72f, 0.76f, 0.82f, 1.0f));
                        }
                        if (ImGui::SmallButton(name)) m_SelectedMobility = idx;
                        ImGui::PopStyleColor(2);
                    };
                    pushMobilityBtn(0, " Static ");
                    ImGui::SameLine();
                    pushMobilityBtn(1, " Stationary ");
                    ImGui::SameLine();
                    pushMobilityBtn(2, " Movable ");

                    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 2.5f));
                    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 0.0f));

                    if (ImGui::SmallButton(" Focus  F ")) {
                        FocusOnEntity(scene, camera);
                    }
                    ImGui::SameLine();
                    if (ImGui::SmallButton(" Duplicate  Ctrl+D ")) {
                        DuplicateEntity(scene);
                    }
                    ImGui::SameLine();
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.086f, 0.125f, 0.180f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.42f, 0.18f, 0.20f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.88f, 0.60f, 0.60f, 1.0f));
                    if (ImGui::SmallButton(" Delete Actor ")) {
                        scene->PushUndoState();
                        scene->DestroyEntity(Entity(selected->ID, scene));
                        m_SelectedEntityID = 0;
                        selected = nullptr;
                    }
                    ImGui::PopStyleColor(3);
                    ImGui::PopStyleVar(3);
                    ImGui::EndChild();
                    ImGui::PopStyleColor();

                    if (!selected) {
                        s_UndoTracker.EndFrame(scene, tabEntityID);
                        return;
                    }

                    // Node Identification & Active Toggle
                    static char nameBuf[128];
                    strncpy(nameBuf, selected->Tag.Tag.c_str(), sizeof(nameBuf) - 1);
                    nameBuf[sizeof(nameBuf) - 1] = '\0';
                    if (ImGui::InputText("Actor Label", nameBuf, sizeof(nameBuf))) {
                        selected->Tag.Tag = nameBuf;
                    }
                    ImGui::Checkbox("Visible in Level", &selected->Tag.Active);
                    {
                        std::string joinedTags;
                        for (size_t ti = 0; ti < selected->Tag.Tags.size(); ++ti) {
                            if (ti > 0) joinedTags += ", ";
                            joinedTags += selected->Tag.Tags[ti];
                        }
                        char tagsBuf[256];
                        strncpy(tagsBuf, joinedTags.c_str(), sizeof(tagsBuf) - 1);
                        tagsBuf[sizeof(tagsBuf) - 1] = '\0';
                        if (ImGui::InputText("Gameplay Tags", tagsBuf, sizeof(tagsBuf))) {
                            selected->Tag.Tags.clear();
                            std::stringstream tagStream(tagsBuf);
                            std::string tok;
                            while (std::getline(tagStream, tok, ',')) {
                                size_t a = tok.find_first_not_of(" \t");
                                size_t b = tok.find_last_not_of(" \t");
                                if (a != std::string::npos && b != std::string::npos) {
                                    selected->Tag.Tags.push_back(tok.substr(a, b - a + 1));
                                }
                            }
                        }
                        if (ImGui::IsItemHovered()) {
                            ImGui::SetTooltip("Comma-separated gameplay tags queried via hela.find_by_tag() / entity:has_tag().");
                        }
                    }
                    ImGui::Separator();

                    // ---------------------------------------------------------
                    // SECTION: PLAYER CHARACTER & RIG SELECTOR (Hero Inspector)
                    // ---------------------------------------------------------
                    const bool isPlayerActor = selected->IsPlayer || IsPlayerEntity(*selected) ||
                                               selected->Tag.Tag.find("Player") != std::string::npos ||
                                               selected->Tag.Tag.find("Hero") != std::string::npos;
                    if (isPlayerActor) {
                        ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.08f, 0.35f, 0.72f, 0.85f));
                        if (ImGui::CollapsingHeader(ICON_FA_USER " Player Character (Hero Model & Rig)", ImGuiTreeNodeFlags_DefaultOpen)) {
                            ImGui::TextColored(ImVec4(0.40f, 0.85f, 0.55f, 1.0f), "Active Hero Model & Rig:");

                            const char* playerModelNames[] = {
                                "HELA Manny (Real Motion Matching, Default)",
                                "Sci-Fi Soldier (Armored Tactical)",
                                "Dewani (Anime VRM, Motion Matching)"
                            };
                            const char* playerModelPaths[] = {
                                "assets/models/player/ue5_manny/manny.emm",
                                "assets/models/player/scifi_soldier/sci-fi-soldier-rigged.fbx",
                                "assets/characters/dewani_ekkena.vrm"
                            };
                            const char* playerProfilePaths[] = {
                                "assets/characters/default_mannequin.hela_char",
                                "assets/characters/scifi_soldier.hela_char",
                                "assets/characters/dewani_ekkena.hela_char"
                            };

                            int currentModelIdx = 0;
                            std::string curPath = (renderer.GetCharacter() && !renderer.GetCharacter()->GetPlayerModelPath().empty())
                                ? renderer.GetCharacter()->GetPlayerModelPath() : selected->Mesh.ModelPath;
                            for (int i = 0; i < IM_ARRAYSIZE(playerModelPaths); ++i) {
                                if (curPath == playerModelPaths[i]) { currentModelIdx = i; break; }
                            }

                            if (ImGui::Combo("Character Model##Details", &currentModelIdx, playerModelNames, IM_ARRAYSIZE(playerModelNames))) {
                                const char* chosenPath = playerModelPaths[currentModelIdx];
                                if (renderer.GetCharacter()) {
                                    renderer.GetCharacter()->LoadProfile(playerProfilePaths[currentModelIdx]);
                                    renderer.GetCharacter()->SetPlayerModel(chosenPath);
                                }
                                selected->Mesh.Shape = MeshShape::CustomModel;
                                selected->Mesh.ModelPath = chosenPath;
                                ShowStatusMessage(std::string("Switched Player Character to: ") + playerModelNames[currentModelIdx]);
                            }

                            ImGui::TextDisabled("Quick Character Presets:");
                            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(5.0f, 2.0f));
                            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3.0f, 2.0f));

                            auto switchBtn = [&](const char* label, int idx) {
                                if (idx < 0 || idx >= IM_ARRAYSIZE(playerModelPaths)) return;
                                if (ImGui::Button(label)) {
                                    const char* chosenPath = playerModelPaths[idx];
                                    if (renderer.GetCharacter()) {
                                        renderer.GetCharacter()->LoadProfile(playerProfilePaths[idx]);
                                        renderer.GetCharacter()->SetPlayerModel(chosenPath);
                                    }
                                    selected->Mesh.Shape = MeshShape::CustomModel;
                                    selected->Mesh.ModelPath = chosenPath;
                                    ShowStatusMessage(std::string("Switched Player Character to: ") + playerModelNames[idx]);
                                }
                            };

                            switchBtn("HELA Manny (Motion Matching)", 0); ImGui::SameLine();
                            switchBtn("Sci-Fi Soldier", 1);

                            ImGui::PopStyleVar(3);
                            ImGui::Separator();
                        }
                        ImGui::PopStyleColor();
                    }

                    // ---------------------------------------------------------
                    // SECTION: TRANSFORM (Property Grid)
                    // ---------------------------------------------------------
                    if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
                        ImGui::TextDisabled("Gizmo Mode:");
                        ImGui::SameLine();
                        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 2.0f));
                        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3.0f, 0.0f));

                        auto pushGizmoBtn = [&](bool active) {
                            if (active) {
                                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.200f, 0.450f, 0.880f, 1.0f));
                                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
                            } else {
                                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.071f, 0.102f, 0.157f, 0.85f));
                                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.70f, 0.74f, 0.82f, 1.0f));
                            }
                        };
                        pushGizmoBtn(m_Gizmo.GetOperation() == GizmoOperation::Translate);
                        if (ImGui::SmallButton(" + W ")) m_Gizmo.SetOperation(GizmoOperation::Translate);
                        ImGui::PopStyleColor(2);
                        ImGui::SameLine();

                        pushGizmoBtn(m_Gizmo.GetOperation() == GizmoOperation::Rotate);
                        if (ImGui::SmallButton(" @ E ")) m_Gizmo.SetOperation(GizmoOperation::Rotate);
                        ImGui::PopStyleColor(2);
                        ImGui::SameLine();

                        pushGizmoBtn(m_Gizmo.GetOperation() == GizmoOperation::Scale);
                        if (ImGui::SmallButton(" <> R ")) m_Gizmo.SetOperation(GizmoOperation::Scale);
                        ImGui::PopStyleColor(2);
                        ImGui::PopStyleVar(3);

                        // Position, Rotation, Scale Controls with Red X, Green Y, Blue Z reset buttons
                        DrawVec3Control("Position", selected->Transform.Position, 0.0f, 68.0f, 0.05f);
                        DrawVec3Control("Rotation", selected->Transform.Rotation, 0.0f, 68.0f, 1.0f);
                        DrawVec3Control("Scale", selected->Transform.Scale, 1.0f, 68.0f, 0.05f);
                    }

                    // ---------------------------------------------------------
                    // SECTION: MESH & MATERIAL (StaticMesh)
                    // ---------------------------------------------------------
                    if (selected->HasMesh) {
                        if (ImGui::CollapsingHeader("Static Mesh & Materials", ImGuiTreeNodeFlags_DefaultOpen)) {
                            const char* shapes[] = { "None", "Cube (Box)", "24-Sided Cylinder", "Sphere", "Custom 3D Model (.obj)" };
                            int curShape = static_cast<int>(selected->Mesh.Shape);
                            if (ImGui::Combo("Shape", &curShape, shapes, IM_ARRAYSIZE(shapes))) {
                                selected->Mesh.Shape = static_cast<MeshShape>(curShape);
                                if (selected->Mesh.Shape == MeshShape::CustomModel && selected->Mesh.ModelPath.empty()) {
                                    selected->Mesh.ModelPath = "assets/models/arcane_blade.obj";
                                }
                            }

                            if (selected->Mesh.Shape == MeshShape::CustomModel) {
                                static char pathBuf[256];
                                strncpy(pathBuf, selected->Mesh.ModelPath.c_str(), sizeof(pathBuf) - 1);
                                pathBuf[sizeof(pathBuf) - 1] = '\0';
                                if (ImGui::InputText("Model Path", pathBuf, sizeof(pathBuf))) {
                                    selected->Mesh.ModelPath = pathBuf;
                                    if (isPlayerActor && renderer.GetCharacter()) {
                                        renderer.GetCharacter()->SetPlayerModel(selected->Mesh.ModelPath);
                                    }
                                }

                                ImGui::TextDisabled("Fast Presets:");
                                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(5.0f, 2.0f));
                                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3.0f, 0.0f));

                                auto setModelPreset = [&](const char* label, const char* pth) {
                                    if (ImGui::SmallButton(label)) {
                                        selected->Mesh.ModelPath = pth;
                                        if (isPlayerActor && renderer.GetCharacter()) {
                                            renderer.GetCharacter()->SetPlayerModel(pth);
                                        }
                                    }
                                };

                                if (isPlayerActor) {
                                    setModelPreset("Sci-Fi Soldier (Default)", "assets/models/player/scifi_soldier/sci-fi-soldier-rigged.fbx"); ImGui::SameLine();
                                    setModelPreset("HELA Manny", "assets/models/player/ue5_manny/manny.emm");
                                } else {
                                    if (ImGui::SmallButton("Mannequin Rig")) selected->Mesh.ModelPath = "assets/models/mannequin.obj";
                                    ImGui::SameLine();
                                    if (ImGui::SmallButton("Arcane Blade")) selected->Mesh.ModelPath = "assets/models/arcane_blade.obj";
                                    ImGui::SameLine();
                                    if (ImGui::SmallButton("Obelisk")) selected->Mesh.ModelPath = "assets/models/crystal_obelisk.obj";
                                    ImGui::SameLine();
                                    if (ImGui::SmallButton("Urn")) selected->Mesh.ModelPath = "assets/models/ancient_urn.obj";
                                    ImGui::SameLine();
                                    if (ImGui::SmallButton("Target Dummy")) selected->Mesh.ModelPath = "assets/models/target_dummy.obj";
                                }
                                ImGui::PopStyleVar(3);

                                auto model = ModelManager::GetOrLoadModel(selected->Mesh.ModelPath);
                                if (model && model->IsLoaded()) {
                                    ImGui::TextDisabled("Geometry: %zu Tris, %zu Verts",
                                                       model->GetTriangleCount(), model->GetVertexCount());
                                } else {
                                    ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "Model file not found!");
                                }
                                ImGui::Separator();
                            }

                            // Universal Material Asset (.hela_mat) Selector & Inspector
                            ImGui::TextColored(ImVec4(0.40f, 0.85f, 0.55f, 1.0f), "PBR Material Asset (.hela_mat)");
                            char matAssetBuf[256];
                            strncpy(matAssetBuf, selected->Mesh.MaterialAssetPath.c_str(), sizeof(matAssetBuf) - 1);
                            matAssetBuf[sizeof(matAssetBuf) - 1] = '\0';
                            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 70.0f);
                            if (ImGui::InputText("##MatAssetPath", matAssetBuf, sizeof(matAssetBuf))) {
                                selected->Mesh.MaterialAssetPath = matAssetBuf;
                            }
                            ImGui::SameLine();
                            if (ImGui::Button("Preset...")) {
                                ImGui::OpenPopup("SelectMaterialModal");
                            }

                            if (ImGui::BeginPopup("SelectMaterialModal")) {
                                ImGui::Text("Installed Material Presets:");
                                ImGui::Separator();
                                const char* presetMats[] = {
                                    "assets/materials/cobblestone.hela_mat",
                                    "assets/materials/cyber_gold.hela_mat",
                                    "assets/materials/marble.hela_mat",
                                    "assets/materials/teak_wood.hela_mat",
                                    "assets/materials/rusted_iron.hela_mat",
                                    "assets/materials/crystal_neon.hela_mat"
                                };
                                for (const char* pm : presetMats) {
                                    if (ImGui::Selectable(pm)) {
                                        selected->Mesh.MaterialAssetPath = pm;
                                        ImGui::CloseCurrentPopup();
                                    }
                                }
                                ImGui::EndPopup();
                            }

                            // Quick Swatches
                            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(5.0f, 2.0f));
                            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3.0f, 0.0f));
                            if (ImGui::SmallButton("Cobble")) selected->Mesh.MaterialAssetPath = "assets/materials/cobblestone.hela_mat";
                            ImGui::SameLine();
                            if (ImGui::SmallButton("Gold")) selected->Mesh.MaterialAssetPath = "assets/materials/cyber_gold.hela_mat";
                            ImGui::SameLine();
                            if (ImGui::SmallButton("Marble")) selected->Mesh.MaterialAssetPath = "assets/materials/marble.hela_mat";
                            ImGui::SameLine();
                            if (ImGui::SmallButton("Wood")) selected->Mesh.MaterialAssetPath = "assets/materials/teak_wood.hela_mat";
                            ImGui::SameLine();
                            if (ImGui::SmallButton("Iron")) selected->Mesh.MaterialAssetPath = "assets/materials/rusted_iron.hela_mat";
                            ImGui::SameLine();
                            if (ImGui::SmallButton("Neon")) selected->Mesh.MaterialAssetPath = "assets/materials/crystal_neon.hela_mat";
                            ImGui::PopStyleVar(3);

                            ImGui::ColorEdit3("Base Color Tint", &selected->Mesh.BaseColor.x);
                            ImGui::SliderFloat("Metallic", &selected->Mesh.Metallic, 0.0f, 1.0f);
                            ImGui::SliderFloat("Roughness", &selected->Mesh.Roughness, 0.0f, 1.0f);
                            ImGui::SliderFloat("Emissive Glow", &selected->Mesh.Emissive, 0.0f, 10.0f);
                            ImGui::Checkbox("Triplanar Mapping", &selected->Mesh.UseTriplanar);
                            if (selected->Mesh.UseTriplanar) {
                                ImGui::SliderFloat("Triplanar UV Scale", &selected->Mesh.TriplanarScale, 0.1f, 3.0f);
                            }
                        }
                    } else {
                        if (ImGui::Button("+ Add MeshInstance3D Component", ImVec2(-1, 24))) {
                            selected->Mesh = MeshComponent(MeshShape::Cube, PBRMaterialType::RelicCyberGold);
                            selected->HasMesh = true;
                        }
                    }

                    // ---------------------------------------------------------
                    // SECTION: LIGHT COMPONENT (OmniLight3D / SpotLight3D)
                    // ---------------------------------------------------------
                    if (selected->HasPointLight) {
                        const char* lightHdr = selected->PointLight.IsSpotLight ?
                            (ICON_FA_BOLT " Spot Light Component (3D Studio Spotlight)") :
                            (ICON_FA_LIGHTBULB " Point Light Component (OmniLight3D)");
                        if (ImGui::CollapsingHeader(lightHdr, ImGuiTreeNodeFlags_DefaultOpen)) {
                            ImGui::Checkbox("Studio SpotLight Mode (Directional Cone)", &selected->PointLight.IsSpotLight);
                            ImGui::ColorEdit3("Color", &selected->PointLight.Color.x);
                            ImGui::SliderFloat("Intensity", &selected->PointLight.Intensity, 0.0f, 10.0f);
                            ImGui::SliderFloat("Attenuation Radius", &selected->PointLight.Radius, 1.0f, 30.0f);
                            if (selected->PointLight.IsSpotLight) {
                                ImGui::SliderFloat("Inner Cone Angle", &selected->PointLight.InnerConeAngle, 1.0f, 75.0f, "%.1f deg");
                                ImGui::SliderFloat("Outer Cone Angle", &selected->PointLight.OuterConeAngle, 5.0f, 80.0f, "%.1f deg");
                                if (selected->PointLight.InnerConeAngle > selected->PointLight.OuterConeAngle) {
                                    selected->PointLight.InnerConeAngle = selected->PointLight.OuterConeAngle;
                                }
                            }
                            ImGui::Checkbox("Harmonic Flicker", &selected->PointLight.Flickers);
                            ImGui::Checkbox("Cast Dynamic Shadows (Studio Shadow Map)", &selected->PointLight.CastShadows);
                            if (selected->PointLight.CastShadows) {
                                ImGui::SliderFloat("Shadow Bias", &selected->PointLight.ShadowBias, 0.0005f, 0.01f, "%.4f");
                            }
                        }
                    } else {
                        if (ImGui::Button("+ Add OmniLight3D / SpotLight3D Component", ImVec2(-1, 24))) {
                            selected->PointLight = PointLightComponent({1.0f, 0.8f, 0.4f}, 2.0f, 10.0f, false);
                            selected->HasPointLight = true;
                        }
                    }

                    // ---------------------------------------------------------
                    // SECTION: TRIGGER VOLUME COMPONENT (3D Box Zone)
                    // ---------------------------------------------------------
                    if (selected->HasTriggerVolume) {
                        if (ImGui::CollapsingHeader(ICON_FA_BOX " Trigger Volume Component (3D Box Zone)", ImGuiTreeNodeFlags_DefaultOpen)) {
                            ImGui::DragFloat3("Half Extents (m)", &selected->TriggerVolume.Extents.x, 0.1f, 0.2f, 50.0f, "%.2f");
                            const char* trigActions[] = {
                                "None",
                                "Show Notification Message",
                                "Load Level Transition",
                                "Execute Lua Script Callback",
                                "Awaken Boss Encounter",
                                "Lock Gate / Doors",
                                "Pickup Sword / Item",
                                "Heal Hero",
                                "Victory Gate",
                                "Save Checkpoint",
                                "Play Cutscene (.hela_seq)",
                                "Start Dialogue (.hela_dlg)"
                            };
                            int actIdx = static_cast<int>(selected->TriggerVolume.Action);
                            if (ImGui::Combo("Trigger Action", &actIdx, trigActions, IM_ARRAYSIZE(trigActions))) {
                                selected->TriggerVolume.Action = static_cast<TriggerAction>(actIdx);
                            }
                            char msgBuf[128] = "";
                            snprintf(msgBuf, sizeof(msgBuf), "%s", selected->TriggerVolume.EventMessage.c_str());
                            if (ImGui::InputText("Event Message", msgBuf, sizeof(msgBuf))) {
                                selected->TriggerVolume.EventMessage = msgBuf;
                            }
                            char lvlBuf[128] = "";
                            snprintf(lvlBuf, sizeof(lvlBuf), "%s", selected->TriggerVolume.TargetLevel.c_str());
                            if (ImGui::InputText("Target Level (.hela)", lvlBuf, sizeof(lvlBuf))) {
                                selected->TriggerVolume.TargetLevel = lvlBuf;
                            }
                            ImGui::Checkbox("Trigger Once (One-Shot)", &selected->TriggerVolume.TriggerOnce);
                        }
                    } else {
                        if (ImGui::Button("+ Add TriggerVolume3D Component", ImVec2(-1, 24))) {
                            selected->HasTriggerVolume = true;
                            selected->TriggerVolume.Extents = {2.0f, 1.5f, 2.0f};
                            selected->TriggerVolume.Action = TriggerAction::ShowNotification;
                            selected->TriggerVolume.EventMessage = "Entered Zone";
                        }
                    }

                    // ---------------------------------------------------------
                    // SECTION: INTERACTIVE GAMEPLAY
                    // ---------------------------------------------------------
                    if (selected->HasInteractive) {
                        if (ImGui::CollapsingHeader("Interactive Gameplay", ImGuiTreeNodeFlags_DefaultOpen)) {
                            if (selected->Interactive.Type == InteractiveType::Brazier) {
                                bool isLit = renderer.IsBrazierLit(selected->Interactive.Index);
                                if (ImGui::Button(isLit ? "Extinguish Brazier Flame (E)" : "Ignite Brazier Flame (E)", ImVec2(-1, 28))) {
                                    renderer.SetBrazierLit(selected->Interactive.Index, !isLit);
                                    if (audio) {
                                        if (!isLit) audio->PlayBrazierIgnite(Renderer3D::BRAZIER_POSITIONS[selected->Interactive.Index]);
                                        else        audio->PlayBrazierExtinguish(Renderer3D::BRAZIER_POSITIONS[selected->Interactive.Index]);
                                        audio->SetBrazierLit(selected->Interactive.Index, !isLit);
                                    }
                                }
                            } else if (selected->Interactive.Type == InteractiveType::CyberRelic) {
                                bool carried = renderer.IsRelicCarried();
                                if (ImGui::Button(carried ? "Return Relic to Altar (E)" : "Levitate Companion Relic (E)", ImVec2(-1, 28))) {
                                    renderer.SetRelicCarried(!carried);
                                    if (audio) audio->PlayRelicCommune();
                                }
                            } else if (selected->Interactive.Type == InteractiveType::DestructibleUrn) {
                                ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.4f, 1.0f), "Destructible Ceramic Amphora");
                                float hpRatio = std::clamp(selected->Interactive.Health / selected->Interactive.MaxHealth, 0.0f, 1.0f);
                                ImGui::ProgressBar(hpRatio, ImVec2(-1, 20),
                                                   (std::to_string(static_cast<int>(selected->Interactive.Health)) + " / " + std::to_string(static_cast<int>(selected->Interactive.MaxHealth)) + " HP").c_str());
                                if (ImGui::Button("Shatter Urn (Debris Impulse Test)", ImVec2(-1, 28))) {
                                    selected->Tag.Active = false;
                                    if (renderer.GetCombatSystem()) {
                                        renderer.GetCombatSystem()->SpawnUrnShatter(selected->Transform.Position, Vec3(0, 0, 1), selected->Mesh.MaterialType,
                                                                                    renderer.GetParticleSystem(), audio, &camera);
                                    }
                                }
                            } else if (selected->Interactive.Type == InteractiveType::TargetDummy) {
                                ImGui::TextColored(ImVec4(0.55f, 0.72f, 0.94f, 1.0f), "Arcane Training Target Dummy");
                                float hpRatio = std::clamp(selected->Interactive.Health / selected->Interactive.MaxHealth, 0.0f, 1.0f);
                                ImGui::ProgressBar(hpRatio, ImVec2(-1, 20),
                                                   (std::to_string(static_cast<int>(selected->Interactive.Health)) + " / " + std::to_string(static_cast<int>(selected->Interactive.MaxHealth)) + " HP").c_str());
                                if (renderer.GetCombatSystem()) {
                                    ImGui::Text("Spring Pitch Tilt: %.1f deg", renderer.GetCombatSystem()->GetDummyPitch());
                                }
                                if (ImGui::Button("Strike Dummy (Solar Crit Test)", ImVec2(-1, 28))) {
                                    if (renderer.GetCombatSystem()) {
                                        renderer.GetCombatSystem()->OnEntityHit(*selected, selected->Transform.Position + Vec3(0.0f, 1.1f, 0.0f),
                                                                                Vec3(0, 0, 1), Vec3(0, 0, 1), SpellElement::SolarGold,
                                                                                renderer.GetParticleSystem(), audio, &camera);
                                    }
                                }
                            }
                        }
                    }

                    // ---------------------------------------------------------
                    // SECTION: SKELETAL MESH & ANIMATION RIG
                    // ---------------------------------------------------------
                    if (selected->HasSkeletalMesh) {
                        if (ImGui::CollapsingHeader(ICON_FA_USER " Skeletal Mesh & Animation Rig", ImGuiTreeNodeFlags_DefaultOpen)) {
                            ImGui::Checkbox("Enabled##Skeletal", &selected->SkeletalMesh.Enabled);
                            static char skPathBuf[256];
                            strncpy(skPathBuf, selected->SkeletalMesh.ModelPath.c_str(), sizeof(skPathBuf) - 1);
                            skPathBuf[sizeof(skPathBuf) - 1] = 0;
                            if (ImGui::InputText("FBX Model Path", skPathBuf, sizeof(skPathBuf))) {
                                selected->SkeletalMesh.ModelPath = skPathBuf;
                            }
                            ImGui::SliderFloat("Playback Speed", &selected->SkeletalMesh.PlaybackSpeed, 0.1f, 3.0f, "%.2fx");
                            ImGui::Checkbox("Loop Clip", &selected->SkeletalMesh.Loop);
                            ImGui::Checkbox("Cast Dynamic Shadow", &selected->SkeletalMesh.CastsShadow);
                            if (ImGui::SmallButton("Remove Skeletal Mesh")) {
                                selected->HasSkeletalMesh = false;
                            }
                        }
                    }

                    // ---------------------------------------------------------
                    // SECTION: RIGIDBODY DYNAMICS
                    // ---------------------------------------------------------
                    if (selected->HasRigidBody) {
                        if (ImGui::CollapsingHeader(ICON_FA_CUBE " RigidBody (Newtonian Physics)", ImGuiTreeNodeFlags_DefaultOpen)) {
                            ImGui::Checkbox("Is Dynamic", &selected->RigidBody.IsDynamic);
                            const char* colliders[] = { "Box", "Sphere", "Capsule", "Plane", "Terrain" };
                            int curCol = static_cast<int>(selected->RigidBody.Collider);
                            if (ImGui::Combo("Physics Collider", &curCol, colliders, IM_ARRAYSIZE(colliders))) {
                                selected->RigidBody.Collider = static_cast<PhysicsColliderType>(curCol);
                            }
                            ImGui::SliderFloat("Mass (kg)", &selected->RigidBody.Mass, 0.1f, 500.0f, "%.1f kg");
                            ImGui::SliderFloat("Restitution (Bounciness)", &selected->RigidBody.Restitution, 0.0f, 1.0f, "%.2f");
                            ImGui::SliderFloat("Friction", &selected->RigidBody.Friction, 0.0f, 1.0f, "%.2f");
                            ImGui::SliderFloat("Gravity Scale", &selected->RigidBody.GravityScale, -4.0f, 4.0f, "%.2fx");
                            ImGui::TextDisabled("Velocity: (%.1f, %.1f, %.1f)", selected->RigidBody.LinearVelocity.x, selected->RigidBody.LinearVelocity.y, selected->RigidBody.LinearVelocity.z);
                            if (ImGui::SmallButton("Remove RigidBody")) {
                                selected->HasRigidBody = false;
                            }
                        }
                    }

                    // ---------------------------------------------------------
                    // SECTION: COLLIDER VOLUME
                    // ---------------------------------------------------------
                    if (selected->HasCollider) {
                        if (ImGui::CollapsingHeader(ICON_FA_CUBES " Physics Collider Volume", ImGuiTreeNodeFlags_DefaultOpen)) {
                            ImGui::Checkbox("Enabled##Col", &selected->Collider.Enabled);
                            const char* cTypes[] = { "Box Collider", "Sphere Collider", "Exact 3D Mesh Collider" };
                            int curCT = static_cast<int>(selected->Collider.Type);
                            if (ImGui::Combo("Collider Shape", &curCT, cTypes, IM_ARRAYSIZE(cTypes))) {
                                selected->Collider.Type = static_cast<ColliderType>(curCT);
                            }
                            if ((selected->Collider.Type == ColliderType::MeshAABB || selected->Collider.AutoFitted) && selected->HasMesh &&
                                selected->Mesh.Shape == MeshShape::CustomModel && !selected->Mesh.ModelPath.empty()) {
                                size_t colTris = 0;
                                size_t colSubs = 0;
                                if (auto mdl = ModelManager::GetOrLoadModel(selected->Mesh.ModelPath)) {
                                    colSubs = mdl->GetSubmeshes().size();
                                    for (const auto& sub : mdl->GetSubmeshes()) {
                                        colTris += sub.CollisionIndices.size() / 3;
                                    }
                                }
                                ImGui::TextColored(ImVec4(0.20f, 0.92f, 0.55f, 1.0f),
                                                   "Jolt Exact MeshShape: %zu Tris (%zu Submesh%s)",
                                                   colTris, colSubs, colSubs == 1 ? "" : "es");
                            }
                            Vec3 prevBoxSize = selected->Collider.BoxSize;
                            DrawVec3Control("Bounds Size", selected->Collider.BoxSize, 1.0f, 68.0f, 0.05f);
                            if ((selected->Collider.BoxSize - prevBoxSize).LengthSquared() > 1e-6f) {
                                selected->Collider.AutoFitted = false;
                            }
                            DrawVec3Control("Center Offset", selected->Collider.CenterOffset, 0.0f, 68.0f, 0.05f);
                            if (selected->Collider.Type == ColliderType::Sphere) {
                                ImGui::SliderFloat("Sphere Radius", &selected->Collider.SphereRadius, 0.1f, 20.0f, "%.2f m");
                            }
                            ImGui::Checkbox("Walkable Step Surface", &selected->Collider.IsWalkable);
                            ImGui::Checkbox("Trigger Volume (Overlap Only)", &selected->Collider.IsTrigger);
                            ImGui::Checkbox("Align Bottom with Transform", &selected->Collider.AlignBottom);
                            if (ImGui::Button("Fit Collider to Exact Asset Mesh", ImVec2(-1, 24))) {
                                Entity(selected->ID, scene).FitColliderToMesh();
                                ShowStatusMessage("Fitted exact 3D collider to asset mesh.");
                            }
                            if (ImGui::SmallButton("Remove Collider")) {
                                selected->HasCollider = false;
                            }
                        }
                    }

                    // ---------------------------------------------------------
                    // SECTION: LUA GAMEPLAY SCRIPT
                    // ---------------------------------------------------------
                    if (selected->HasScript) {
                        if (ImGui::CollapsingHeader(ICON_FA_CODE " Lua Gameplay Script", ImGuiTreeNodeFlags_DefaultOpen)) {
                            ImGui::Checkbox("Enabled##Script", &selected->Script.Enabled);
                            static char scrBuf[256];
                            strncpy(scrBuf, selected->Script.Path.c_str(), sizeof(scrBuf) - 1);
                            scrBuf[sizeof(scrBuf) - 1] = 0;
                            if (ImGui::InputText("Script Path", scrBuf, sizeof(scrBuf))) {
                                selected->Script.Path = scrBuf;
                            }
                            ImGui::TextDisabled("Quick Script Presets:");
                            if (ImGui::SmallButton("Rotate Prop")) { selected->Script.Path = "assets/scripts/spin.lua"; }
                            ImGui::SameLine();
                            if (ImGui::SmallButton("Elevator")) { selected->Script.Path = "assets/scripts/elevator.lua"; }
                            ImGui::SameLine();
                            if (ImGui::SmallButton("Light Flicker")) { selected->Script.Path = "assets/scripts/light_pulse.lua"; }

                            if (!selected->Script.Path.empty()) {
                                if (ImGui::Button("Open in External Editor", ImVec2(-1, 24))) {
#ifdef _WIN32
                                    std::filesystem::path p(selected->Script.Path);
                                    std::error_code ec;
                                    if (std::filesystem::exists(p, ec)) {
                                        ShellExecuteW(nullptr, L"open", p.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                                    } else {
                                        ShowStatusMessage("Script file not found; cannot open in editor.");
                                    }
#else
                                    std::string cmd = "xdg-open "" + selected->Script.Path + """;
                                    (void)std::system(cmd.c_str());
#endif
                                }
                            }
                            if (ImGui::SmallButton("Remove Script")) {
                                selected->HasScript = false;
                            }
                        }
                    }

                    // ---------------------------------------------------------
                    // SECTION: VISUAL LOGIC (BLUEPRINT LITE)
                    // ---------------------------------------------------------
                    if (selected->HasVisualFlow) {
                        if (ImGui::CollapsingHeader(ICON_FA_CUBES " Visual Logic (Blueprint Flow)", ImGuiTreeNodeFlags_DefaultOpen)) {
                            ImGui::Checkbox("Enabled##VisualFlow", &selected->VisualFlow.Enabled);
                            ImGui::SameLine();
                            if (ImGui::Button("Open 2D Node Canvas (F7)")) {
                                m_ShowBlueprintCanvas = true;
                            }
                            ImGui::SameLine();
                            if (ImGui::SmallButton("Remove Blueprint")) {
                                selected->HasVisualFlow = false;
                            }

                            // 1-Click Wizard Presets
                            ImGui::Spacing();
                            ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "Quick 1-Click Blueprint Presets:");
                            if (ImGui::Button("Coin Pickup")) {
                                selected->VisualFlow.SetupCoinPickup();
                                ShowStatusMessage("Applied 'Coin Pickup' Blueprint preset!");
                            }
                            ImGui::SameLine();
                            if (ImGui::Button("Sliding Door")) {
                                selected->VisualFlow.SetupSlidingDoor();
                                ShowStatusMessage("Applied 'Sliding Door' Blueprint preset!");
                            }
                            ImGui::SameLine();
                            if (ImGui::Button("Jump Pad")) {
                                selected->VisualFlow.SetupJumpPad();
                                ShowStatusMessage("Applied 'Jump Pad' Blueprint preset!");
                            }
                            if (ImGui::Button("Damage Trap")) {
                                selected->VisualFlow.SetupDamageTrap();
                                ShowStatusMessage("Applied 'Damage Trap' Blueprint preset!");
                            }
                            ImGui::SameLine();
                            if (ImGui::Button("Level Portal")) {
                                selected->VisualFlow.SetupLevelPortal();
                                ShowStatusMessage("Applied 'Level Portal' Blueprint preset!");
                            }
                            ImGui::SameLine();
                            if (ImGui::Button("Spinner")) {
                                selected->VisualFlow.SetupSpinner();
                                ShowStatusMessage("Applied 'Continuous Spinner' Blueprint preset!");
                            }
                            if (ImGui::Button("Locked Door")) {
                                selected->VisualFlow.SetupLockedDoor();
                                ShowStatusMessage("Applied 'Locked Door' Blueprint preset!");
                            }
                            ImGui::SameLine();
                            if (ImGui::Button("Key Pickup")) {
                                selected->VisualFlow.SetupKeyPickup();
                                ShowStatusMessage("Applied 'Key Pickup' Blueprint preset!");
                            }
                            ImGui::SameLine();
                            if (ImGui::Button("Story Note")) {
                                selected->VisualFlow.SetupStoryNote();
                                ShowStatusMessage("Applied 'Story Note' Blueprint preset!");
                            }
                            if (ImGui::Button("Cutscene")) {
                                selected->VisualFlow.SetupCutsceneTrigger();
                                ShowStatusMessage("Applied 'Cutscene Trigger' Blueprint preset!");
                            }
                            ImGui::SameLine();
                            if (ImGui::Button("Dialogue NPC")) {
                                selected->VisualFlow.SetupDialogueNPC();
                                ShowStatusMessage("Applied 'Dialogue NPC' Blueprint preset!");
                            }
                            ImGui::SameLine();
                            if (ImGui::Button("Checkpoint")) {
                                selected->VisualFlow.SetupCheckpointBeacon();
                                ShowStatusMessage("Applied 'Checkpoint Beacon' Blueprint preset!");
                            }

                            ImGui::Separator();
                            ImGui::Spacing();

                            // Rules list
                            for (size_t rIdx = 0; rIdx < selected->VisualFlow.Rules.size(); ++rIdx) {
                                auto& rule = selected->VisualFlow.Rules[rIdx];
                                ImGui::PushID(static_cast<int>(rIdx));

                                char rNameBuf[64];
                                strncpy(rNameBuf, rule.Name.c_str(), sizeof(rNameBuf) - 1);
                                rNameBuf[sizeof(rNameBuf) - 1] = 0;
                                ImGui::PushItemWidth(130.0f);
                                if (ImGui::InputText("##RuleName", rNameBuf, sizeof(rNameBuf))) {
                                    rule.Name = rNameBuf;
                                }
                                ImGui::PopItemWidth();
                                ImGui::SameLine();
                                ImGui::Checkbox("Active", &rule.Enabled);
                                ImGui::SameLine();
                                ImGui::Checkbox("One-Shot", &rule.TriggerOnce);
                                ImGui::SameLine();
                                if (ImGui::SmallButton("Delete Rule")) {
                                    selected->VisualFlow.Rules.erase(selected->VisualFlow.Rules.begin() + rIdx);
                                    ImGui::PopID();
                                    break;
                                }

                                ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.08f, 0.09f, 0.11f, 1.0f));
                                ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.22f, 0.25f, 0.32f, 1.0f));
                                ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 4.0f);
                                ImGui::BeginChild("RuleCard", ImVec2(0, 0), true, ImGuiWindowFlags_NoScrollbar);
                                {
                                    // 1. EVENT CARD (WHEN)
                                    ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.38f, 1.0f), " WHEN (EVENT):");
                                    const char* evtItems[] = {
                                        "On Start", "On Update", "On Player Proximity Enter",
                                        "On Player Proximity Exit", "On Interact [E]", "On Damage",
                                        "On Key Press", "On Timer"
                                    };
                                    int curEvt = static_cast<int>(rule.EventType);
                                    ImGui::PushItemWidth(170.0f);
                                    if (ImGui::Combo("##EvtCombo", &curEvt, evtItems, IM_ARRAYSIZE(evtItems))) {
                                        rule.EventType = static_cast<FlowEventType>(curEvt);
                                    }
                                    ImGui::PopItemWidth();

                                    if (rule.EventType == FlowEventType::OnPlayerProximityEnter ||
                                        rule.EventType == FlowEventType::OnPlayerProximityExit) {
                                        ImGui::SameLine();
                                        ImGui::PushItemWidth(80.0f);
                                        ImGui::SliderFloat("Dist", &rule.TriggerDistance, 0.5f, 15.0f, "%.1fm");
                                        ImGui::PopItemWidth();
                                    } else if (rule.EventType == FlowEventType::OnTimer) {
                                        ImGui::SameLine();
                                        ImGui::PushItemWidth(80.0f);
                                        ImGui::SliderFloat("Every", &rule.TimerInterval, 0.05f, 10.0f, "%.2fs");
                                        ImGui::PopItemWidth();
                                    } else if (rule.EventType == FlowEventType::OnKeyPress) {
                                        ImGui::SameLine();
                                        char keyBuf[16];
                                        strncpy(keyBuf, rule.KeyCode.c_str(), sizeof(keyBuf) - 1);
                                        keyBuf[sizeof(keyBuf) - 1] = 0;
                                        ImGui::PushItemWidth(45.0f);
                                        if (ImGui::InputText("Key", keyBuf, sizeof(keyBuf))) {
                                            rule.KeyCode = keyBuf;
                                        }
                                        ImGui::PopItemWidth();
                                    }

                                    // Flow Connector
                                    ImGui::TextColored(ImVec4(0.4f, 0.85f, 0.55f, 1.0f), "   |");
                                    ImGui::TextColored(ImVec4(0.4f, 0.85f, 0.55f, 1.0f), "   v");

                                    // 2. CONDITION CARD (IF)
                                    ImGui::TextColored(ImVec4(1.0f, 0.80f, 0.20f, 1.0f), " IF (CONDITION):");
                                    const char* condItems[] = {
                                        "None (Always)", "If Player Closer Than", "If Player Further Than",
                                        "If Health Less Than", "If Variable Equals", "If Variable >=",
                                        "If Not Triggered Yet (One-Shot)"
                                    };
                                    int curCond = static_cast<int>(rule.ConditionType);
                                    ImGui::PushItemWidth(170.0f);
                                    if (ImGui::Combo("##CondCombo", &curCond, condItems, IM_ARRAYSIZE(condItems))) {
                                        rule.ConditionType = static_cast<FlowConditionType>(curCond);
                                    }
                                    ImGui::PopItemWidth();
                                    if (rule.ConditionType == FlowConditionType::IfGlobalVariableEquals ||
                                        rule.ConditionType == FlowConditionType::IfGlobalVariableGreater) {
                                        ImGui::SameLine();
                                        char cvBuf[64];
                                        strncpy(cvBuf, rule.ConditionVar.c_str(), sizeof(cvBuf) - 1);
                                        cvBuf[sizeof(cvBuf) - 1] = 0;
                                        ImGui::PushItemWidth(85.0f);
                                        if (ImGui::InputText("##CondVar", cvBuf, sizeof(cvBuf))) rule.ConditionVar = cvBuf;
                                        ImGui::PopItemWidth();
                                    }
                                    if (rule.ConditionType == FlowConditionType::IfPlayerCloserThan ||
                                        rule.ConditionType == FlowConditionType::IfPlayerFurtherThan ||
                                        rule.ConditionType == FlowConditionType::IfHealthLessThan ||
                                        rule.ConditionType == FlowConditionType::IfGlobalVariableEquals ||
                                        rule.ConditionType == FlowConditionType::IfGlobalVariableGreater) {
                                        ImGui::SameLine();
                                        ImGui::PushItemWidth(65.0f);
                                        ImGui::InputFloat("##CondVal", &rule.ConditionValue);
                                        ImGui::PopItemWidth();
                                    }

                                    // Flow Connector
                                    ImGui::TextColored(ImVec4(0.4f, 0.85f, 0.55f, 1.0f), "   |");
                                    ImGui::TextColored(ImVec4(0.4f, 0.85f, 0.55f, 1.0f), "   v");

                                    // 3. ACTIONS LIST (THEN)
                                    ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.55f, 1.0f), " THEN (ACTIONS):");
                                    for (size_t aIdx = 0; aIdx < rule.Actions.size(); ++aIdx) {
                                        auto& act = rule.Actions[aIdx];
                                        ImGui::PushID(static_cast<int>(aIdx));
                                        ImGui::TextDisabled("  #%zu", aIdx + 1);
                                        ImGui::SameLine();

                                        const char* actItems[] = {
                                            "Play Sound", "Play Music", "Stop Music",
                                            "Show Screen Banner", "Show Notification", "Set Objective",
                                            "Add Score", "Move To / Open", "Translate Offset",
                                            "Rotate Continuous", "Look At Player", "Push Player (Jump Pad)",
                                            "Teleport Player", "Damage Player", "Heal Player",
                                            "Set Actor Active", "Destroy Actor", "Toggle / Set Light",
                                            "Spawn Explosion VFX", "Spawn Sparks VFX", "Load Level / Scene",
                                            "Set Variable", "Camera Shake",
                                            "Play Cutscene (.hela_seq)", "Start Dialogue (.hela_dlg)",
                                            "Start Quest", "Advance Quest Objective",
                                            "Load HUD Canvas (.hela_ui)", "Set HUD Text",
                                            "Set HUD Progress Bar", "Save Checkpoint", "Show Story Note"
                                        };
                                        int curAct = static_cast<int>(act.Type);
                                        ImGui::PushItemWidth(150.0f);
                                        if (ImGui::Combo("##ActCombo", &curAct, actItems, IM_ARRAYSIZE(actItems))) {
                                            act.Type = static_cast<FlowActionType>(curAct);
                                        }
                                        ImGui::PopItemWidth();

                                        if (act.Type == FlowActionType::PlaySound || act.Type == FlowActionType::PlayMusic) {
                                            ImGui::SameLine();
                                            char pBuf[128];
                                            strncpy(pBuf, act.StringParam.c_str(), sizeof(pBuf) - 1);
                                            pBuf[sizeof(pBuf) - 1] = 0;
                                            ImGui::PushItemWidth(140.0f);
                                            if (ImGui::InputText("Audio Path", pBuf, sizeof(pBuf))) act.StringParam = pBuf;
                                            ImGui::PopItemWidth();
                                        } else if (act.Type == FlowActionType::ShowNotification || act.Type == FlowActionType::SetObjective) {
                                            ImGui::SameLine();
                                            char mBuf[128];
                                            strncpy(mBuf, act.StringParam.c_str(), sizeof(mBuf) - 1);
                                            mBuf[sizeof(mBuf) - 1] = 0;
                                            ImGui::PushItemWidth(140.0f);
                                            if (ImGui::InputText("Message", mBuf, sizeof(mBuf))) act.StringParam = mBuf;
                                            ImGui::PopItemWidth();
                                        } else if (act.Type == FlowActionType::ShowBanner) {
                                            ImGui::SameLine();
                                            char tBuf[64];
                                            strncpy(tBuf, act.StringParam.c_str(), sizeof(tBuf) - 1);
                                            tBuf[sizeof(tBuf) - 1] = 0;
                                            ImGui::PushItemWidth(100.0f);
                                            if (ImGui::InputText("Title", tBuf, sizeof(tBuf))) act.StringParam = tBuf;
                                            ImGui::PopItemWidth();
                                        } else if (act.Type == FlowActionType::AddScore) {
                                            ImGui::SameLine();
                                            ImGui::PushItemWidth(60.0f);
                                            ImGui::InputFloat("+Pts", &act.FloatParam);
                                            ImGui::PopItemWidth();
                                        } else if (act.Type == FlowActionType::MoveToPosition || act.Type == FlowActionType::PushPlayer) {
                                            ImGui::SameLine();
                                            float v[3] = {act.VecParam.x, act.VecParam.y, act.VecParam.z};
                                            ImGui::PushItemWidth(120.0f);
                                            if (ImGui::DragFloat3("X/Y/Z", v, 0.1f)) {
                                                act.VecParam = {v[0], v[1], v[2]};
                                            }
                                            ImGui::PopItemWidth();
                                        } else if (act.Type == FlowActionType::RotateContinuous) {
                                            ImGui::SameLine();
                                            float v[3] = {act.VecParam.x, act.VecParam.y, act.VecParam.z};
                                            ImGui::PushItemWidth(120.0f);
                                            if (ImGui::DragFloat3("Speed", v, 1.0f)) {
                                                act.VecParam = {v[0], v[1], v[2]};
                                            }
                                            ImGui::PopItemWidth();
                                        } else if (act.Type == FlowActionType::DamagePlayer || act.Type == FlowActionType::HealPlayer) {
                                            ImGui::SameLine();
                                            ImGui::PushItemWidth(70.0f);
                                            ImGui::SliderFloat("HP", &act.FloatParam, 1.0f, 100.0f, "%.0f");
                                            ImGui::PopItemWidth();
                                        } else if (act.Type == FlowActionType::LoadScene) {
                                            ImGui::SameLine();
                                            char pth[128];
                                            strncpy(pth, act.StringParam.c_str(), sizeof(pth) - 1);
                                            pth[sizeof(pth) - 1] = 0;
                                            ImGui::PushItemWidth(140.0f);
                                            if (ImGui::InputText("Scene", pth, sizeof(pth))) act.StringParam = pth;
                                            ImGui::PopItemWidth();
                                        } else if (act.Type == FlowActionType::SetGlobalVariable) {
                                            ImGui::SameLine();
                                            char vBuf[64];
                                            strncpy(vBuf, act.StringParam.c_str(), sizeof(vBuf) - 1);
                                            vBuf[sizeof(vBuf) - 1] = 0;
                                            ImGui::PushItemWidth(90.0f);
                                            if (ImGui::InputText("Var", vBuf, sizeof(vBuf))) act.StringParam = vBuf;
                                            ImGui::PopItemWidth();
                                            ImGui::SameLine();
                                            ImGui::PushItemWidth(55.0f);
                                            ImGui::InputFloat("=", &act.FloatParam);
                                            ImGui::PopItemWidth();
                                        } else if (act.Type == FlowActionType::PlayCutscene || act.Type == FlowActionType::LoadHUDCanvas ||
                                                   act.Type == FlowActionType::SaveCheckpoint) {
                                            ImGui::SameLine();
                                            char pBuf[160];
                                            strncpy(pBuf, act.StringParam.c_str(), sizeof(pBuf) - 1);
                                            pBuf[sizeof(pBuf) - 1] = 0;
                                            ImGui::PushItemWidth(150.0f);
                                            if (ImGui::InputText("##V2Path", pBuf, sizeof(pBuf))) act.StringParam = pBuf;
                                            ImGui::PopItemWidth();
                                        } else if (act.Type == FlowActionType::StartDialogue || act.Type == FlowActionType::StartQuest ||
                                                   act.Type == FlowActionType::AdvanceQuest || act.Type == FlowActionType::SetHUDText ||
                                                   act.Type == FlowActionType::ShowStoryNote) {
                                            ImGui::SameLine();
                                            char s1[128], s2[192];
                                            strncpy(s1, act.StringParam.c_str(), sizeof(s1) - 1); s1[sizeof(s1) - 1] = 0;
                                            strncpy(s2, act.SubStringParam.c_str(), sizeof(s2) - 1); s2[sizeof(s2) - 1] = 0;
                                            ImGui::PushItemWidth(95.0f);
                                            if (ImGui::InputText("##V2S1", s1, sizeof(s1))) act.StringParam = s1;
                                            ImGui::PopItemWidth();
                                            ImGui::SameLine();
                                            ImGui::PushItemWidth(95.0f);
                                            if (ImGui::InputText("##V2S2", s2, sizeof(s2))) act.SubStringParam = s2;
                                            ImGui::PopItemWidth();
                                        } else if (act.Type == FlowActionType::SetHUDProgress) {
                                            ImGui::SameLine();
                                            char wBuf[96];
                                            strncpy(wBuf, act.StringParam.c_str(), sizeof(wBuf) - 1); wBuf[sizeof(wBuf) - 1] = 0;
                                            ImGui::PushItemWidth(90.0f);
                                            if (ImGui::InputText("##HudBar", wBuf, sizeof(wBuf))) act.StringParam = wBuf;
                                            ImGui::PopItemWidth();
                                            ImGui::SameLine();
                                            ImGui::PushItemWidth(60.0f);
                                            ImGui::SliderFloat("##HudVal", &act.FloatParam, 0.0f, 1.0f, "%.2f");
                                            ImGui::PopItemWidth();
                                        }

                                        ImGui::SameLine();
                                        if (ImGui::SmallButton("X##DelAct")) {
                                            rule.Actions.erase(rule.Actions.begin() + aIdx);
                                            ImGui::PopID();
                                            break;
                                        }
                                        ImGui::PopID();
                                    }

                                    if (ImGui::SmallButton("+ Add Action")) {
                                        FlowAction newAct;
                                        newAct.Type = FlowActionType::ShowNotification;
                                        newAct.StringParam = "Action Triggered";
                                        rule.Actions.push_back(newAct);
                                    }
                                }
                                ImGui::EndChild();
                                ImGui::PopStyleVar();
                                ImGui::PopStyleColor(2);

                                ImGui::Spacing();
                                ImGui::PopID();
                            }

                            if (ImGui::Button("+ Add Flow Rule")) {
                                FlowRule newRule;
                                newRule.Name = "Rule " + std::to_string(selected->VisualFlow.Rules.size() + 1);
                                selected->VisualFlow.Rules.push_back(newRule);
                            }

                            static bool s_ShowGeneratedLua = false;
                            static std::string s_GeneratedLuaText = "";
                            ImGui::SameLine();
                            if (ImGui::Button("View Generated Lua")) {
                                s_GeneratedLuaText = selected->VisualFlow.GenerateLuaScript();
                                s_ShowGeneratedLua = true;
                                ImGui::OpenPopup("Generated Lua Script");
                            }

                            if (ImGui::BeginPopupModal("Generated Lua Script", &s_ShowGeneratedLua, ImGuiWindowFlags_AlwaysAutoResize)) {
                                ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "Equivalent Lua 5.4 Code (Live Compiled):");
                                ImGui::InputTextMultiline("##LuaCodeView", s_GeneratedLuaText.data(), s_GeneratedLuaText.size(), ImVec2(520, 280), ImGuiInputTextFlags_ReadOnly);
                                if (ImGui::Button("Close", ImVec2(100, 26))) {
                                    ImGui::CloseCurrentPopup();
                                    s_ShowGeneratedLua = false;
                                }
                                ImGui::EndPopup();
                            }
                        }
                    }

                    // ---------------------------------------------------------
                    // SECTION: 3D AUDIO SOURCE
                    // ---------------------------------------------------------
                    if (selected->HasAudioSource) {
                        if (ImGui::CollapsingHeader(ICON_FA_VOLUME_UP " Audio Source (Spatial 3D)", ImGuiTreeNodeFlags_DefaultOpen)) {
                            static char sndBuf[256];
                            strncpy(sndBuf, selected->AudioSource.ClipPath.c_str(), sizeof(sndBuf) - 1);
                            sndBuf[sizeof(sndBuf) - 1] = 0;
                            if (ImGui::InputText("Clip Path (.wav)", sndBuf, sizeof(sndBuf))) {
                                selected->AudioSource.ClipPath = sndBuf;
                            }
                            ImGui::SliderFloat("Volume", &selected->AudioSource.Volume, 0.0f, 2.0f, "%.2f");
                            ImGui::SliderFloat("Pitch", &selected->AudioSource.Pitch, 0.5f, 2.0f, "%.2f");
                            ImGui::Checkbox("3D Spatial Audio", &selected->AudioSource.Spatial3D);
                            if (selected->AudioSource.Spatial3D) {
                                ImGui::SliderFloat("Min Attenuation Dist", &selected->AudioSource.MinDistance, 0.5f, 20.0f, "%.1f m");
                                ImGui::SliderFloat("Max Attenuation Dist", &selected->AudioSource.MaxDistance, 5.0f, 100.0f, "%.1f m");
                            }
                            ImGui::Checkbox("Loop Playback", &selected->AudioSource.Loop);
                            ImGui::Checkbox("Play On Level Start", &selected->AudioSource.PlayOnStart);

                            if (audio) {
                                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.48f, 0.28f, 1.0f));
                                if (ImGui::Button(ICON_FA_PLAY " Preview Sound", ImVec2(130, 24))) {
                                    if (!selected->AudioSource.ClipPath.empty()) {
                                        audio->PlaySoundFile3D(selected->AudioSource.ClipPath, selected->Transform.Position, selected->AudioSource.Volume);
                                    } else {
                                        audio->PlayBrazierIgnite(selected->Transform.Position);
                                    }
                                }
                                ImGui::PopStyleColor();
                                ImGui::SameLine();
                                if (ImGui::Button(ICON_FA_STOP " Stop Preview", ImVec2(110, 24))) {
                                    audio->StopMusic();
                                }
                            }
                            if (ImGui::SmallButton("Remove Audio Source")) {
                                selected->HasAudioSource = false;
                            }
                        }
                    }

                    // ---------------------------------------------------------
                    // SECTION: CAMERA COMPONENT
                    // ---------------------------------------------------------
                    if (selected->HasCamera) {
                        if (ImGui::CollapsingHeader(ICON_FA_CAMERA " Camera Lens Component", ImGuiTreeNodeFlags_DefaultOpen)) {
                            ImGui::SliderFloat("Field of View", &selected->Camera.FOV, 20.0f, 120.0f, "%.1f deg");

                            ImGui::TextDisabled("Cine Prime Lens Presets:");
                            if (ImGui::SmallButton("18mm (90°)")) selected->Camera.FOV = 90.0f;
                            ImGui::SameLine();
                            if (ImGui::SmallButton("24mm (74°)")) selected->Camera.FOV = 74.0f;
                            ImGui::SameLine();
                            if (ImGui::SmallButton("35mm (54°)")) selected->Camera.FOV = 54.0f;
                            ImGui::SameLine();
                            if (ImGui::SmallButton("50mm (40°)")) selected->Camera.FOV = 40.0f;
                            ImGui::SameLine();
                            if (ImGui::SmallButton("85mm (24°)")) selected->Camera.FOV = 24.0f;

                            ImGui::SliderFloat("Near Plane", &selected->Camera.NearPlane, 0.01f, 1.0f, "%.3f m");
                            ImGui::SliderFloat("Far Plane", &selected->Camera.FarPlane, 10.0f, 2000.0f, "%.0f m");
                            ImGui::Checkbox("Primary Scene Camera", &selected->Camera.IsPrimary);
                            ImGui::Checkbox("Orthographic Projection", &selected->Camera.IsOrthographic);
                            if (selected->Camera.IsOrthographic) {
                                ImGui::SliderFloat("Ortho Size", &selected->Camera.OrthoSize, 1.0f, 50.0f, "%.1f m");
                            }

                            ImGui::Spacing();
                            const bool isPilotingThis = (m_PilotedCameraEntityID == selected->ID);
                            if (isPilotingThis) {
                                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.28f, 0.18f, 1.0f));
                                if (ImGui::Button(ICON_FA_CAMERA " Stop Piloting Camera Actor", ImVec2(-1, 28))) {
                                    m_PilotedCameraEntityID = 0;
                                    ShowStatusMessage("Stopped Piloting Camera Actor");
                                }
                                ImGui::PopStyleColor();
                            } else {
                                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.08f, 0.44f, 0.78f, 1.0f));
                                if (ImGui::Button(ICON_FA_CAMERA " Pilot Camera Actor in Viewport", ImVec2(-1, 28))) {
                                    m_PilotedCameraEntityID = selected->ID;
                                    camera.SetFlyMode(true);
                                    camera.SetPosition(selected->Transform.Position);
                                    camera.SetRotation(-90.0f - selected->Transform.Rotation.y, selected->Transform.Rotation.x);
                                    ShowStatusMessage("Piloting Camera: " + selected->Tag.Tag + " (Fly with RMB+WASD to aim)");
                                }
                                ImGui::PopStyleColor();
                            }
                            if (ImGui::Button(ICON_FA_CROSSHAIRS " Snap Camera to Current Viewport View", ImVec2(-1, 26))) {
                                selected->Transform.Position = camera.GetPosition();
                                selected->Transform.Rotation = { camera.GetPitch(), -(camera.GetYaw() + 90.0f), 0.0f };
                                ShowStatusMessage("Snapped Camera Actor to current Viewport view!");
                            }
                            if (ImGui::SmallButton("Remove Camera Component")) {
                                if (m_PilotedCameraEntityID == selected->ID) m_PilotedCameraEntityID = 0;
                                selected->HasCamera = false;
                            }
                        }
                    }

                    // ---------------------------------------------------------
                    // SECTION: POST PROCESS VOLUME (VISUAL GRADING)
                    // ---------------------------------------------------------
                    if (selected->HasPostProcessVolume) {
                        if (ImGui::CollapsingHeader(ICON_FA_SLIDERS_H " Post Process Volume (Visual Grading)", ImGuiTreeNodeFlags_DefaultOpen)) {
                            ImGui::Checkbox("Volume Active", &selected->PostProcessVolume.Enabled);
                            ImGui::SameLine();
                            ImGui::Checkbox("Infinite Extent (Unbound)", &selected->PostProcessVolume.IsUnbound);
                            if (ImGui::IsItemHovered()) ImGui::SetTooltip("When unbound, affects entire level globally regardless of camera position.");

                            if (!selected->PostProcessVolume.IsUnbound) {
                                ImGui::DragFloat3("Box Extents (Half)", &selected->PostProcessVolume.Extents.x, 0.1f, 0.5f, 100.0f, "%.1f m");
                            }
                            ImGui::SliderFloat("Priority", &selected->PostProcessVolume.Priority, 0.0f, 10.0f, "%.1f");

                            ImGui::TextDisabled("Quick Cinematic Presets:");
                            if (ImGui::SmallButton("Warm Golden")) {
                                selected->PostProcessVolume.Exposure = 1.05f;
                                selected->PostProcessVolume.Contrast = 1.15f;
                                selected->PostProcessVolume.Saturation = 1.20f;
                                selected->PostProcessVolume.EnableBloom = true;
                                selected->PostProcessVolume.BloomIntensity = 0.95f;
                                selected->PostProcessVolume.EnableVignette = true;
                                selected->PostProcessVolume.Vignette = 0.35f;
                            }
                            ImGui::SameLine();
                            if (ImGui::SmallButton("Cold Sci-Fi")) {
                                selected->PostProcessVolume.Exposure = 0.95f;
                                selected->PostProcessVolume.Contrast = 1.25f;
                                selected->PostProcessVolume.Saturation = 0.75f;
                                selected->PostProcessVolume.EnableBloom = true;
                                selected->PostProcessVolume.BloomIntensity = 1.20f;
                                selected->PostProcessVolume.EnableChromaticAberration = true;
                                selected->PostProcessVolume.ChromaticAberration = 0.006f;
                            }
                            ImGui::SameLine();
                            if (ImGui::SmallButton("Gritty Film")) {
                                selected->PostProcessVolume.Exposure = 1.0f;
                                selected->PostProcessVolume.Contrast = 1.20f;
                                selected->PostProcessVolume.Saturation = 0.85f;
                                selected->PostProcessVolume.EnableFilmGrain = true;
                                selected->PostProcessVolume.FilmGrainIntensity = 0.06f;
                                selected->PostProcessVolume.EnableVignette = true;
                                selected->PostProcessVolume.Vignette = 0.45f;
                            }
                            ImGui::SameLine();
                            if (ImGui::SmallButton("Clean Neutral")) {
                                selected->PostProcessVolume.Exposure = 1.0f;
                                selected->PostProcessVolume.Contrast = 1.0f;
                                selected->PostProcessVolume.Saturation = 1.0f;
                                selected->PostProcessVolume.EnableBloom = false;
                                selected->PostProcessVolume.EnableVignette = false;
                                selected->PostProcessVolume.EnableChromaticAberration = false;
                                selected->PostProcessVolume.EnableFilmGrain = false;
                            }

                            ImGui::SliderFloat("Exposure", &selected->PostProcessVolume.Exposure, 0.1f, 4.0f, "%.2f");
                            ImGui::SliderFloat("Contrast", &selected->PostProcessVolume.Contrast, 0.5f, 2.0f, "%.2f");
                            ImGui::SliderFloat("Saturation", &selected->PostProcessVolume.Saturation, 0.0f, 2.5f, "%.2f");

                            ImGui::Checkbox("Bloom", &selected->PostProcessVolume.EnableBloom);
                            if (selected->PostProcessVolume.EnableBloom) {
                                ImGui::SliderFloat("Bloom Intensity", &selected->PostProcessVolume.BloomIntensity, 0.0f, 3.0f, "%.2f");
                                ImGui::SliderFloat("Bloom Threshold", &selected->PostProcessVolume.BloomThreshold, 0.5f, 3.0f, "%.2f");
                            }

                            ImGui::Checkbox("Vignette", &selected->PostProcessVolume.EnableVignette);
                            if (selected->PostProcessVolume.EnableVignette) {
                                ImGui::SliderFloat("Vignette Strength", &selected->PostProcessVolume.Vignette, 0.0f, 1.0f, "%.2f");
                            }

                            ImGui::Checkbox("Chromatic Aberration", &selected->PostProcessVolume.EnableChromaticAberration);
                            if (selected->PostProcessVolume.EnableChromaticAberration) {
                                ImGui::SliderFloat("Fringe Intensity", &selected->PostProcessVolume.ChromaticAberration, 0.0f, 0.02f, "%.4f");
                            }

                            ImGui::Checkbox("Film Grain", &selected->PostProcessVolume.EnableFilmGrain);
                            if (selected->PostProcessVolume.EnableFilmGrain) {
                                ImGui::SliderFloat("Grain Intensity", &selected->PostProcessVolume.FilmGrainIntensity, 0.0f, 0.15f, "%.3f");
                            }

                            if (ImGui::SmallButton("Remove Post Process Volume")) {
                                selected->HasPostProcessVolume = false;
                            }
                        }
                    }

                    // ---------------------------------------------------------
                    // SECTION: PARTICLE EMITTER (NIAGARA / CASCADE)
                    // ---------------------------------------------------------
                    if (selected->HasParticleEmitter) {
                        if (ImGui::CollapsingHeader(ICON_FA_MAGIC " Particle Emitter (Niagara/Cascade)", ImGuiTreeNodeFlags_DefaultOpen)) {
                            ImGui::Checkbox("Emitter Active", &selected->ParticleEmitter.Enabled);
                            const char* effectTypes[] = { "Campfire Flame", "Torch Embers", "Magic Portal", "Ambient Dust", "Smoke Plume" };
                            int curType = static_cast<int>(selected->ParticleEmitter.Type);
                            if (ImGui::Combo("Effect Type", &curType, effectTypes, IM_ARRAYSIZE(effectTypes))) {
                                selected->ParticleEmitter.Type = static_cast<EmitterEffectType>(curType);
                            }
                            ImGui::SliderFloat("Spawn Rate", &selected->ParticleEmitter.SpawnRate, 1.0f, 120.0f, "%.0f /s");
                            ImGui::ColorEdit3("Tint Color", &selected->ParticleEmitter.TintColor.x);
                            ImGui::SliderFloat("Particle Size", &selected->ParticleEmitter.ParticleSize, 0.05f, 1.0f, "%.2f m");
                            ImGui::SliderFloat("Particle Speed", &selected->ParticleEmitter.Speed, 0.2f, 5.0f, "%.2f m/s");
                            ImGui::SliderFloat("Spawn Radius", &selected->ParticleEmitter.SpawnRadius, 0.05f, 3.0f, "%.2f m");
                            ImGui::SliderFloat("Lifetime", &selected->ParticleEmitter.Lifetime, 0.2f, 4.0f, "%.2f s");

                            if (ImGui::SmallButton("Remove Particle Emitter")) {
                                selected->HasParticleEmitter = false;
                            }
                        }
                    }

                    // ---------------------------------------------------------
                    // SECTION: 3D GAUSSIAN SPLATTING (3DGS PHOTOREALISTIC SCAN)
                    // ---------------------------------------------------------
                    if (selected->HasGaussianSplat) {
                        if (ImGui::CollapsingHeader(ICON_FA_IMAGE " 3D Gaussian Splatting (Photorealistic Scan)", ImGuiTreeNodeFlags_DefaultOpen)) {
                            ImGui::Checkbox("Splat Visible", &selected->GaussianSplat.Enabled);

                            char pathBuf[256];
                            std::strncpy(pathBuf, selected->GaussianSplat.SplatPath.c_str(), sizeof(pathBuf) - 1);
                            pathBuf[sizeof(pathBuf) - 1] = '\0';
                            if (ImGui::InputText("PLY Path / Demo", pathBuf, sizeof(pathBuf))) {
                                selected->GaussianSplat.SplatPath = pathBuf;
                            }
                            ImGui::SameLine();
                            if (ImGui::Button("Load Demo Scene")) {
                                selected->GaussianSplat.SplatPath = "demo";
                            }

                            ImGui::SliderFloat("Splat Scale", &selected->GaussianSplat.SplatScale, 0.1f, 4.0f, "%.2fx");
                            ImGui::SliderFloat("Alpha Cutoff", &selected->GaussianSplat.AlphaCutoff, 0.001f, 0.1f, "%.3f");

                            ImGui::Checkbox("Auto Jolt Floor Collider", &selected->GaussianSplat.GenerateFloorCollider);
                            if (selected->GaussianSplat.GenerateFloorCollider) {
                                ImGui::SliderFloat("Floor Height Offset", &selected->GaussianSplat.FloorHeightOffset, -2.0f, 2.0f, "%.2f m");
                            }

                            ImGui::Spacing();
                            ImGui::Separator();
                            ImGui::TextColored(ImVec4(0.95f, 0.78f, 0.28f, 1.0f), "Floater Cleaner & Bounding Crop");
                            ImGui::Checkbox("Enable Bounding Crop Box", &selected->GaussianSplat.EnableBoundingCrop);
                            if (selected->GaussianSplat.EnableBoundingCrop) {
                                ImGui::DragFloat3("Crop Center (Local)", &selected->GaussianSplat.CropCenter.x, 0.05f, -100.0f, 100.0f, "%.2f");
                                ImGui::DragFloat3("Crop Half Extents", &selected->GaussianSplat.CropHalfExtents.x, 0.05f, 0.1f, 100.0f, "%.2f");
                            }
                            ImGui::SliderFloat("Max Splat Size (0=Off)", &selected->GaussianSplat.MaxLocalSplatScale, 0.0f, 1.5f, "%.3f");
                            ImGui::SliderFloat("Min Floater Opacity", &selected->GaussianSplat.MinFloaterOpacity, 0.0f, 0.85f, "%.2f");
                            if (ImGui::SmallButton("Clean Sky Floaters Preset")) {
                                selected->GaussianSplat.EnableBoundingCrop = true;
                                selected->GaussianSplat.CropCenter = {0.0f, -0.05f, 0.0f};
                                selected->GaussianSplat.CropHalfExtents = {4.8f, 2.2f, 4.2f};
                                selected->GaussianSplat.MaxLocalSplatScale = 0.22f;
                                selected->GaussianSplat.MinFloaterOpacity = 0.18f;
                            }
                            ImGui::SameLine();
                            if (ImGui::SmallButton("Reset Filter")) {
                                selected->GaussianSplat.EnableBoundingCrop = false;
                                selected->GaussianSplat.MaxLocalSplatScale = 0.0f;
                                selected->GaussianSplat.MinFloaterOpacity = 0.0f;
                            }

                            if (renderer.GetGaussianSplatSystem() && !renderer.IsUsingNexusBackend()) {
                                ImGui::TextColored(ImVec4(0.2f, 1.0f, 0.4f, 1.0f), "Rendered: %zu / %zu Splats (Standard)",
                                                   renderer.GetGaussianSplatSystem()->GetVisibleSplatCount(),
                                                   renderer.GetGaussianSplatSystem()->GetTotalSplatCount());
                            }

                            ImGui::Spacing();
                            ImGui::Separator();
                            ImGui::TextColored(ImVec4(0.3f, 0.8f, 1.0f, 1.0f), "HELA NEXUS (Phase 1 Multi-Representation)");
                            bool useNexus = renderer.IsUsingNexusBackend();
                            if (ImGui::Checkbox("Use NEXUS Rasterizer Backend", &useNexus)) {
                                renderer.SetUseNexusBackend(useNexus);
                            }
                            if (useNexus && renderer.GetNexusRasterizer()) {
                                auto* r = renderer.GetNexusRasterizer();
                                int prim = (r->GetPrimitiveMode() == NEXUS::RasterizerPrimitive::InstancedQuad) ? 0 : 1;
                                const char* primOptions[] = { "Instanced Quad (Standard)", "Point Sprite (GL_POINTS)" };
                                if (ImGui::Combo("Primitive Mode", &prim, primOptions, 2)) {
                                    r->SetPrimitiveMode((prim == 0) ? NEXUS::RasterizerPrimitive::InstancedQuad : NEXUS::RasterizerPrimitive::PointSprite);
                                }
                                const auto& s = r->GetStats();
                                ImGui::TextColored(ImVec4(0.2f, 1.0f, 0.4f, 1.0f), "Rendered: %zu / %zu Splats (NEXUS)",
                                                   s.VisibleSplats, s.TotalSplats);
                                if (s.SplatsCulledFloater > 0) {
                                    ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.30f, 1.0f), "Floaters Cleaned: %zu splats", s.SplatsCulledFloater);
                                }
                                ImGui::Text("Sort: %.2f ms | Upload: %.2f ms | Render: %.2f ms", s.SortTimeMs, s.UploadTimeMs, s.RenderTimeMs);
                                ImGui::Text("CPU Frame: %.2f ms (%.0f FPS capability)", s.TotalFrameTimeMs, (s.TotalFrameTimeMs > 0.001) ? (1000.0 / s.TotalFrameTimeMs) : 0.0);
                            }

                            ImGui::Spacing();

                            if (ImGui::SmallButton("Remove Gaussian Splat Component")) {
                                selected->HasGaussianSplat = false;
                            }
                        }
                    }

                    // ---------------------------------------------------------
                    // SECTION: HELA 2D PBR SURFELS (.hsurf)
                    // ---------------------------------------------------------
                    if (selected->HasSurfelModel) {
                        if (ImGui::CollapsingHeader(ICON_FA_CUBE " HELA 2D PBR Micro-Surfels (.hsurf)", ImGuiTreeNodeFlags_DefaultOpen)) {
                            ImGui::Checkbox("Surfels Visible", &selected->SurfelModel.Enabled);

                            char sPathBuf[256];
                            std::strncpy(sPathBuf, selected->SurfelModel.SurfelPath.c_str(), sizeof(sPathBuf) - 1);
                            sPathBuf[sizeof(sPathBuf) - 1] = '\0';
                            if (ImGui::InputText("Surfel Path (.hsurf)", sPathBuf, sizeof(sPathBuf))) {
                                selected->SurfelModel.SurfelPath = sPathBuf;
                            }
                            ImGui::SameLine();
                            if (ImGui::Button("Procedural Rock")) {
                                selected->SurfelModel.SurfelPath = "procedural_rock";
                            }

                            ImGui::SliderFloat("Surfel Scale", &selected->SurfelModel.SurfelScale, 0.1f, 5.0f, "%.2fx");
                            ImGui::SliderFloat("Disc Radius Scale", &selected->SurfelModel.RadiusMultiplier, 0.2f, 3.0f, "%.2fx");

                            ImGui::Checkbox("Auto Jolt Physics Collider", &selected->SurfelModel.GenerateCollider);
                            if (selected->SurfelModel.GenerateCollider) {
                                ImGui::SliderFloat("Collider Height Offset", &selected->SurfelModel.FloorHeightOffset, -2.0f, 2.0f, "%.2f m");
                            }

                            if (ImGui::SmallButton("Remove Surfel Component")) {
                                selected->HasSurfelModel = false;
                            }
                        }
                    }

                    // ---------------------------------------------------------
                    // SECTION: 3D PROJECTED DECAL (CONFORMAL SURFACE DECAL)
                    // ---------------------------------------------------------
                    if (selected->HasDecal) {
                        if (ImGui::CollapsingHeader(ICON_FA_PAINT_BRUSH " Projected Decal (Surface Projector)", ImGuiTreeNodeFlags_DefaultOpen)) {
                            char texBuf[256];
                            std::strncpy(texBuf, selected->Decal.TexturePath.c_str(), sizeof(texBuf) - 1);
                            texBuf[sizeof(texBuf) - 1] = '\0';
                            if (ImGui::InputText("Texture (.png/.jpg)", texBuf, sizeof(texBuf))) {
                                selected->Decal.TexturePath = texBuf;
                                selected->Decal.Texture = nullptr;
                            }
                            ImGui::ColorEdit3("Decal Tint Color", &selected->Decal.Color.x);
                            ImGui::SliderFloat("Opacity", &selected->Decal.Opacity, 0.0f, 1.0f);
                            ImGui::SliderFloat("Emissive Glow", &selected->Decal.Emissive, 0.0f, 5.0f);
                            ImGui::DragFloat3("Projector Box Size", &selected->Decal.Size.x, 0.1f, 0.2f, 30.0f, "%.1f m");
                            ImGui::Checkbox("Project Forward (-Z Wall) instead of Down (-Y Floor)", &selected->Decal.ProjectForward);

                            if (ImGui::SmallButton("Remove Decal Component")) {
                                selected->HasDecal = false;
                            }
                        }
                    }

                    // "+ Add Component" popup
                    if (selected->HasUICanvas) {
                        ImGui::Spacing();
                        if (ImGui::CollapsingHeader(ICON_FA_LAYER_GROUP " UI Canvas Component (UMG)", ImGuiTreeNodeFlags_DefaultOpen)) {
                            ImGui::Checkbox("Enabled##ActorUICanvas", &selected->UICanvasComp.Enabled);
                            ImGui::SameLine();
                            ImGui::TextDisabled("(%zu widgets)", selected->UICanvasComp.Canvas.GetElements().size());
                            if (ImGui::Button(ICON_FA_LAYER_GROUP " Open UI Canvas Designer (F4)", ImVec2(-1, 28))) {
                                m_ShowUICanvasEditor = true;
                            }
                            if (ImGui::SmallButton("Remove UI Canvas Component")) {
                                selected->HasUICanvas = false;
                            }
                        }
                    }
                    ImGui::Spacing();
                    ImGui::Separator();
                    if (ImGui::Button("+ Add Component to Actor", ImVec2(-1, 30))) {
                        ImGui::OpenPopup("AddComponentPopup");
                    }
                    if (ImGui::BeginPopup("AddComponentPopup")) {
                        if (!selected->HasMesh && ImGui::MenuItem("Static Mesh Component")) {
                            selected->Mesh = MeshComponent(MeshShape::Cube, PBRMaterialType::RelicCyberGold);
                            selected->HasMesh = true;
                        }
                        if (!selected->HasSkeletalMesh && ImGui::MenuItem("Skeletal Mesh Component")) {
                            selected->SkeletalMesh = SkeletalMeshComponent();
                            selected->HasSkeletalMesh = true;
                        }
                        if (!selected->HasPointLight && ImGui::MenuItem("Point Light Component")) {
                            selected->PointLight = PointLightComponent({1.0f, 0.8f, 0.4f}, 2.0f, 10.0f, false);
                            selected->HasPointLight = true;
                        }
                        if (!selected->HasCollider && ImGui::MenuItem("Collider Volume Component")) {
                            selected->Collider = ColliderComponent(ColliderType::Box, selected->Transform.Scale, true);
                            selected->HasCollider = true;
                        }
                        if (!selected->HasRigidBody && ImGui::MenuItem("RigidBody Physics Component")) {
                            selected->RigidBody = RigidBodyComponent(true, PhysicsColliderType::Box, 1.0f, 0.3f);
                            selected->HasRigidBody = true;
                        }
                        if (!selected->HasScript && ImGui::MenuItem("Lua Gameplay Script")) {
                            selected->Script = ScriptComponent("assets/scripts/spin.lua");
                            selected->HasScript = true;
                        }
                        if (!selected->HasVisualFlow && ImGui::MenuItem("Visual Logic (Blueprint Flow)")) {
                            selected->VisualFlow = VisualFlowComponent();
                            selected->VisualFlow.SetupCoinPickup();
                            selected->HasVisualFlow = true;
                        }
                        if (!selected->HasAudioSource && ImGui::MenuItem("Audio Source Component")) {
                            selected->AudioSource = AudioSourceComponent("assets/audio/fire.wav", 1.0f, true);
                            selected->HasAudioSource = true;
                        }
                        if (!selected->HasCamera && ImGui::MenuItem("Camera Lens Component")) {
                            selected->Camera = CameraComponent();
                            selected->HasCamera = true;
                        }
                        if (!selected->HasPostProcessVolume && ImGui::MenuItem(ICON_FA_SLIDERS_H " Post Process Volume")) {
                            selected->PostProcessVolume = PostProcessVolumeComponent();
                            selected->HasPostProcessVolume = true;
                        }
                        if (!selected->HasParticleEmitter && ImGui::MenuItem(ICON_FA_MAGIC " Particle Emitter Component")) {
                            selected->ParticleEmitter = ParticleEmitterComponent();
                            selected->HasParticleEmitter = true;
                        }
                        if (!selected->HasGaussianSplat && ImGui::MenuItem(ICON_FA_IMAGE " 3D Gaussian Splatting (3DGS)")) {
                            selected->GaussianSplat = GaussianSplatComponent();
                            selected->HasGaussianSplat = true;
                        }
                        if (!selected->HasSurfelModel && ImGui::MenuItem(ICON_FA_CUBE " HELA 2D PBR Surfel Model (.hsurf)")) {
                            selected->SurfelModel = SurfelComponent();
                            selected->HasSurfelModel = true;
                        }
                        if (!selected->HasDecal && ImGui::MenuItem(ICON_FA_PAINT_BRUSH " Projected Decal Component")) {
                            selected->Decal = DecalComponent();
                            selected->HasDecal = true;
                        }
                        if (!selected->HasUICanvas && ImGui::MenuItem(ICON_FA_LAYER_GROUP " UI Canvas Component (UMG Widget)")) {
                            selected->UICanvasComp = UICanvasComponent();
                            selected->UICanvasComp.Canvas.Name = selected->Tag.Tag + "_Canvas";
                            selected->HasUICanvas = true;
                            m_ShowUICanvasEditor = true;
                        }
                        ImGui::EndPopup();
                    }
                } else {
                    ImGui::TextDisabled("Select a Node in the Scene Tree to inspect its properties.");
                    ImGui::Spacing();
                    ImGui::Separator();

                    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.08f, 0.35f, 0.72f, 0.85f));
                    if (ImGui::CollapsingHeader(ICON_FA_USER " Active Player Character (Hero Skin)", ImGuiTreeNodeFlags_DefaultOpen)) {
                        ImGui::TextColored(ImVec4(0.40f, 0.85f, 0.55f, 1.0f), "Switch Global Player Character:");

                        const char* playerModelNames[] = {
                            "HELA Manny (Real Motion Matching, Default)",
                            "Sci-Fi Soldier (Armored Tactical)",
                            "Dewani (Anime VRM, Motion Matching)"
                        };
                        const char* playerModelPaths[] = {
                            "assets/models/player/ue5_manny/manny.emm",
                            "assets/models/player/scifi_soldier/sci-fi-soldier-rigged.fbx",
                            "assets/characters/dewani_ekkena.vrm"
                        };
                        const char* playerProfilePaths[] = {
                            "assets/characters/default_mannequin.hela_char",
                            "assets/characters/scifi_soldier.hela_char",
                            "assets/characters/dewani_ekkena.hela_char"
                        };

                        int currentModelIdx = 0;
                        std::string curPath = (renderer.GetCharacter() && !renderer.GetCharacter()->GetPlayerModelPath().empty())
                            ? renderer.GetCharacter()->GetPlayerModelPath() : playerModelPaths[0];
                        for (int i = 0; i < IM_ARRAYSIZE(playerModelPaths); ++i) {
                            if (curPath == playerModelPaths[i]) { currentModelIdx = i; break; }
                        }

                        auto applyCharSelection = [&](int idx) {
                            if (idx < 0 || idx >= IM_ARRAYSIZE(playerModelPaths)) return;
                            const char* chosenPath = playerModelPaths[idx];
                            if (renderer.GetCharacter()) {
                                renderer.GetCharacter()->LoadProfile(playerProfilePaths[idx]);
                                renderer.GetCharacter()->SetPlayerModel(chosenPath);
                            }
                            if (scene) {
                                for (auto& ent : scene->GetEntities()) {
                                    if (ent.IsPlayer || IsPlayerEntity(ent)) {
                                        ent.Mesh.Shape = MeshShape::CustomModel;
                                        ent.Mesh.ModelPath = chosenPath;
                                        break;
                                    }
                                }
                            }
                            ShowStatusMessage(std::string("Switched Player Character to: ") + playerModelNames[idx]);
                        };

                        if (ImGui::Combo("Character Model##DetailsGlobal", &currentModelIdx, playerModelNames, IM_ARRAYSIZE(playerModelNames))) {
                            applyCharSelection(currentModelIdx);
                        }

                        ImGui::TextDisabled("Quick Character Presets:");
                        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(5.0f, 2.0f));
                        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3.0f, 2.0f));

                        if (ImGui::Button("HELA Manny (Motion Matching)")) applyCharSelection(0); ImGui::SameLine();
                        if (ImGui::Button("Sci-Fi Soldier")) applyCharSelection(1);

                        ImGui::PopStyleVar(3);
                    }
                    ImGui::PopStyleColor();
                }

    s_UndoTracker.EndFrame(scene, tabEntityID);
}

void EditorLayer::DrawInspectorWorldSettingsTab(Scene* scene, Renderer3D& renderer, Camera3D& camera) {
    s_UndoTracker.BeginFrame(scene, nullptr);
    if (scene) {
        if (ImGui::CollapsingHeader("Gameplay & Demo Controls", ImGuiTreeNodeFlags_DefaultOpen)) {
            SceneSettings& scSettings = scene->GetSettings();
            ImGui::Checkbox("Use Default Showcase Controls", &scSettings.UseDefaultShowcaseControls);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("When enabled, built-in showcase hotkeys (combat, emotes, cover Q, camera V) run automatically.\nTurn OFF for pure custom Lua-controlled games, or use hela.set_default_controls(false).");
            }
            ImGui::Checkbox("Enable Built-in Weapons", &scSettings.WeaponsEnabled);
            ImGui::Checkbox("First Person Mode", &scSettings.FirstPerson);

            ImGui::Separator();
            bool hudEnabled = scene->IsHUDCanvasEnabled();
            if (ImGui::Checkbox("Enable Viewport UI Canvas", &hudEnabled)) {
                scene->SetHUDCanvasEnabled(hudEnabled);
            }
            ImGui::SameLine();
            ImGui::TextDisabled("(%zu widgets)", scene->GetHUDCanvas().GetElements().size());
            if (ImGui::Button(ICON_FA_LAYER_GROUP " Open UI Canvas Designer (UMG) [F4]", ImVec2(-1, 28))) {
                m_ShowUICanvasEditor = true;
            }
        }
        ImGui::Spacing();
    }

                ImGui::TextColored(ImVec4(0.24f, 0.54f, 0.96f, 1.0f), "World Settings");
                ImGui::Separator();

                // 1. Celestial Sun Presets & Controls
                float tod = renderer.GetTimeOfDay();
                int hrs = static_cast<int>(tod);
                int mins = static_cast<int>((tod - hrs) * 60.0f);
                const char* desc = (tod >= 5.5f && tod < 10.0f) ? "Dawn" : (tod >= 10.0f && tod < 16.5f) ? "Midday" : (tod >= 16.5f && tod < 20.0f) ? "Golden Sunset" : "Night";

                char todLabel[48];
                snprintf(todLabel, sizeof(todLabel), "Time: %02d:%02d (%s)", hrs, mins, desc);
                ImGui::TextColored(ImVec4(0.95f, 0.78f, 0.35f, 1.0f), "%s", todLabel);

                if (ImGui::SliderFloat("Time of Day", &tod, 0.0f, 24.0f, "%.2f Hours")) {
                    renderer.SetTimeOfDay(tod);
                    Hela::RHI::RHIManager::Get().SetTimeOfDay(tod);
                }

                // Clean 4-Button Sun Presets
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 2.5f));
                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 0.0f));

                auto setWorldTime = [&](float t) {
                    renderer.SetTimeOfDay(t);
                    Hela::RHI::RHIManager::Get().SetTimeOfDay(t);
                };

                if (ImGui::SmallButton(" Dawn (06:45) ")) setWorldTime(6.75f);
                ImGui::SameLine();
                if (ImGui::SmallButton(" Noon (12:00) ")) setWorldTime(12.0f);
                ImGui::SameLine();
                if (ImGui::SmallButton(" Sunset (17:30) ")) setWorldTime(17.5f);
                ImGui::SameLine();
                if (ImGui::SmallButton(" Night (23:00) ")) setWorldTime(23.0f);
                ImGui::PopStyleVar(3);

                bool paused = renderer.IsTimePaused();
                if (ImGui::Checkbox("Pause Celestial Progression", &paused)) {
                    renderer.ToggleTimeProgression();
                }

                ImGui::Spacing();
                float sunIntensity = renderer.GetSunIntensityMultiplier();
                if (ImGui::SliderFloat("Direct Sun Intensity", &sunIntensity, 0.2f, 3.0f, "%.2fx")) {
                    renderer.SetSunIntensityMultiplier(sunIntensity);
                    Hela::RHI::RHIManager::Get().SetSunIntensityMultiplier(sunIntensity);
                }

                // 2. Cinematic Volumetric Atmosphere & Henyey-Greenstein God Rays
                if (ImGui::CollapsingHeader("Atmospheric Volumetric Fog & God Rays", ImGuiTreeNodeFlags_DefaultOpen)) {
                    ImGui::TextDisabled("CINEMATIC ATMOSPHERE PRESETS:");
                    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(5.0f, 2.5f));
                    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 4.0f));

                    if (ImGui::SmallButton(" Golden Sunset ")) {
                        renderer.SetAtmosphericFogDensity(0.85f);
                        renderer.SetVolumetricRayIntensity(0.12f);
                        renderer.SetGodRayMieG(0.82f);
                        renderer.SetFogHeightFalloff(0.14f);
                        renderer.SetFogBaseHeight(-0.5f);
                        renderer.SetGodRayMaxDistance(45.0f);
                        renderer.SetUseCustomFogTint(true);
                        renderer.SetFogCustomTint(Vec3(0.92f, 0.78f, 0.55f));
                        Hela::RHI::RHIManager::Get().SetFogDensity(0.85f);
                        Hela::RHI::RHIManager::Get().SetFogColor(Vec3(0.92f, 0.78f, 0.55f));
                    }
                    ImGui::SameLine();
                    if (ImGui::SmallButton(" Frontier Dawn ")) {
                        renderer.SetAtmosphericFogDensity(1.35f);
                        renderer.SetVolumetricRayIntensity(0.16f);
                        renderer.SetGodRayMieG(0.78f);
                        renderer.SetFogHeightFalloff(0.22f);
                        renderer.SetFogBaseHeight(-1.0f);
                        renderer.SetGodRayMaxDistance(40.0f);
                        renderer.SetUseCustomFogTint(true);
                        renderer.SetFogCustomTint(Vec3(0.88f, 0.72f, 0.65f));
                        Hela::RHI::RHIManager::Get().SetFogDensity(1.35f);
                        Hela::RHI::RHIManager::Get().SetFogColor(Vec3(0.88f, 0.72f, 0.65f));
                    }
                    ImGui::SameLine();
                    if (ImGui::SmallButton(" Swamp Bog Mist ")) {
                        renderer.SetAtmosphericFogDensity(2.20f);
                        renderer.SetVolumetricRayIntensity(0.07f);
                        renderer.SetGodRayMieG(0.64f);
                        renderer.SetFogHeightFalloff(0.35f);
                        renderer.SetFogBaseHeight(0.2f);
                        renderer.SetGodRayMaxDistance(32.0f);
                        renderer.SetUseCustomFogTint(true);
                        renderer.SetFogCustomTint(Vec3(0.52f, 0.65f, 0.62f));
                        Hela::RHI::RHIManager::Get().SetFogDensity(2.20f);
                        Hela::RHI::RHIManager::Get().SetFogColor(Vec3(0.52f, 0.65f, 0.62f));
                    }
                    if (ImGui::SmallButton(" Crystal Clear ")) {
                        renderer.SetAtmosphericFogDensity(0.05f);
                        renderer.SetVolumetricRayIntensity(0.0f);
                        renderer.SetGodRayMieG(0.76f);
                        renderer.SetFogHeightFalloff(0.18f);
                        renderer.SetFogBaseHeight(-0.5f);
                        renderer.SetUseCustomFogTint(false);
                        Hela::RHI::RHIManager::Get().SetFogDensity(0.05f);
                    }
                    ImGui::SameLine();
                    if (ImGui::SmallButton(" Overcast Storm ")) {
                        renderer.SetAtmosphericFogDensity(2.60f);
                        renderer.SetVolumetricRayIntensity(0.04f);
                        renderer.SetGodRayMieG(0.55f);
                        renderer.SetFogHeightFalloff(0.10f);
                        renderer.SetFogBaseHeight(-2.0f);
                        renderer.SetGodRayMaxDistance(50.0f);
                        renderer.SetUseCustomFogTint(true);
                        renderer.SetFogCustomTint(Vec3(0.42f, 0.48f, 0.58f));
                        Hela::RHI::RHIManager::Get().SetFogDensity(2.60f);
                        Hela::RHI::RHIManager::Get().SetFogColor(Vec3(0.42f, 0.48f, 0.58f));
                    }
                    ImGui::PopStyleVar(3);
                    ImGui::Spacing();

                    float fogDensity = renderer.GetAtmosphericFogDensity();
                    if (ImGui::SliderFloat("Volumetric Fog Density", &fogDensity, 0.0f, 3.5f, "%.2fx")) {
                        renderer.SetAtmosphericFogDensity(fogDensity);
                        Hela::RHI::RHIManager::Get().SetFogDensity(fogDensity);
                    }

                    float godRays = renderer.GetVolumetricRayIntensity();
                    if (ImGui::SliderFloat("God Ray Shaft Intensity", &godRays, 0.0f, 0.40f, "%.3f")) {
                        renderer.SetVolumetricRayIntensity(godRays);
                    }

                    float mieG = renderer.GetGodRayMieG();
                    if (ImGui::SliderFloat("Mie Scattering Anisotropy (g)", &mieG, 0.30f, 0.96f, "%.2f")) {
                        renderer.SetGodRayMieG(mieG);
                    }
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Henyey-Greenstein forward phase factor (higher = sharper, blinding solar shafts)");

                    float heightFalloff = renderer.GetFogHeightFalloff();
                    if (ImGui::SliderFloat("Fog Height Falloff", &heightFalloff, 0.02f, 0.60f, "%.3f")) {
                        renderer.SetFogHeightFalloff(heightFalloff);
                    }
                    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Exponential vertical decay rate (lower = climbs mountains, higher = hugs valley floor)");

                    float baseHeight = renderer.GetFogBaseHeight();
                    if (ImGui::SliderFloat("Fog Ground Altitude (m)", &baseHeight, -10.0f, 15.0f, "%.1f m")) {
                        renderer.SetFogBaseHeight(baseHeight);
                    }

                    float maxRayDist = renderer.GetGodRayMaxDistance();
                    if (ImGui::SliderFloat("Raymarch Max Distance", &maxRayDist, 10.0f, 70.0f, "%.0f m")) {
                        renderer.SetGodRayMaxDistance(maxRayDist);
                    }

                    bool useCustomTint = renderer.GetUseCustomFogTint();
                    if (ImGui::Checkbox("Override Atmosphere Fog Tint", &useCustomTint)) {
                        renderer.SetUseCustomFogTint(useCustomTint);
                    }
                    if (useCustomTint) {
                        Vec3 fogCol = renderer.GetFogCustomTint();
                        if (ImGui::ColorEdit3("Atmospheric Fog Tint", &fogCol.x)) {
                            renderer.SetFogCustomTint(fogCol);
                            Hela::RHI::RHIManager::Get().SetFogColor(fogCol);
                        }
                    }

                    ImGui::SliderFloat("Wind Strength", &m_CustomWindStrength, 0.0f, 3.0f);
                }
                ImGui::Separator();

                // 3. Indirect GI & 3-Cascade PCSS Shadows
                if (ImGui::CollapsingHeader("HELA Dynamic GI & 3-Cascade Shadows", ImGuiTreeNodeFlags_DefaultOpen)) {
                    float lumenBounce = renderer.GetLumenBounceIntensity();
                    if (ImGui::SliderFloat("Indirect GI Bounce", &lumenBounce, 0.0f, 3.0f, "%.2f")) {
                        renderer.SetLumenBounceIntensity(lumenBounce);
                    }
                    float groundBounce = renderer.GetLumenGroundBounce();
                    if (ImGui::SliderFloat("Ground Secondary Bounce", &groundBounce, 0.0f, 3.0f, "%.2f")) {
                        renderer.SetLumenGroundBounce(groundBounce);
                    }
                    float wallBleed = renderer.GetLumenWallBleed();
                    if (ImGui::SliderFloat("Wall Color Bleeding", &wallBleed, 0.0f, 3.0f, "%.2f")) {
                        renderer.SetLumenWallBleed(wallBleed);
                    }
                    float shadowSoftness = renderer.GetShadowSoftness();
                    if (ImGui::SliderFloat("PCSS Shadow Softness", &shadowSoftness, 0.2f, 2.5f, "%.2f")) {
                        renderer.SetShadowSoftness(shadowSoftness);
                    }

                    ImGui::Separator();
                    auto& probeVol = LightProbeVolume::Get();
                    ImGui::TextColored(ImVec4(0.95f, 0.78f, 0.35f, 1.0f), "3D Spherical Harmonics Light Probe Volume (%d Probes):", probeVol.GetProbeCount());
                    bool probesOn = probeVol.IsEnabled();
                    if (ImGui::Checkbox("Enable 3D Light Probe Irradiance Grid", &probesOn)) {
                        probeVol.SetEnabled(probesOn);
                    }
                    float probeInt = probeVol.GetIntensity();
                    if (ImGui::SliderFloat("Light Probe GI Multiplier", &probeInt, 0.0f, 3.0f, "%.2fx")) {
                        probeVol.SetIntensity(probeInt);
                        renderer.SetLumenBounceIntensity(1.1f * probeInt);
                    }
                    bool showProbes = probeVol.ShowDebugProbes();
                    if (ImGui::Checkbox("Visualize 3D Irradiance Probes in Viewport", &showProbes)) {
                        probeVol.SetShowDebugProbes(showProbes);
                    }
                    if (ImGui::Button(" Bake 3D Light Probe Volume Now (Multi-Bounce SH) ", ImVec2(320.0f, 26.0f))) {
                        probeVol.BakeScene(scene, renderer.GetTimeOfDay(), renderer.GetSunIntensityMultiplier());
                        const Vec3 sampleCol = probeVol.SampleIrradiance(camera.GetPosition(), Vec3(0.0f, 1.0f, 0.0f));
                        const float avgLum = std::clamp((sampleCol.x + sampleCol.y + sampleCol.z) * 0.65f, 0.45f, 2.4f);
                        renderer.SetLumenBounceIntensity(avgLum);
                        renderer.SetLumenGroundBounce(std::clamp(avgLum * 0.85f, 0.35f, 2.0f));
                        renderer.SetLumenWallBleed(std::clamp(avgLum * 0.90f, 0.40f, 2.2f));
                        ShowStatusMessage("Baked 720 3D Spherical Harmonics Light Probes across level!");
                    }
                    if (showProbes && ImGui::GetIO().DisplaySize.x > 0.0f) {
                        ImDrawList* bgDL = ImGui::GetBackgroundDrawList();
                        const float aspect = std::max(1.0f, m_ViewportW) / std::max(1.0f, m_ViewportH);
                        const Mat4 vpMat = camera.GetProjectionMatrix(aspect) * camera.GetViewMatrix();
                        for (int py = 0; py < 3; ++py) {
                            for (int pz = 0; pz < 12; pz += 2) {
                                for (int px = 0; px < 12; px += 2) {
                                    const Vec3 wp = probeVol.GetProbeWorldPos(px, py, pz);
                                    const Vec4 clip = vpMat * Vec4(wp.x, wp.y, wp.z, 1.0f);
                                    if (clip.w <= 0.1f) continue;
                                    const float ndcX = clip.x / clip.w, ndcY = clip.y / clip.w;
                                    if (ndcX < -1.0f || ndcX > 1.0f || ndcY < -1.0f || ndcY > 1.0f) continue;
                                    const float sx = m_ViewportX + (ndcX * 0.5f + 0.5f) * m_ViewportW;
                                    const float sy = m_ViewportY + (1.0f - (ndcY * 0.5f + 0.5f)) * m_ViewportH;
                                    const Vec3 irr = probeVol.SampleIrradiance(wp, Vec3(0.0f, 1.0f, 0.0f));
                                    const int cr = std::clamp(static_cast<int>(irr.x * 255.0f), 45, 255);
                                    const int cg = std::clamp(static_cast<int>(irr.y * 255.0f), 45, 255);
                                    const int cb = std::clamp(static_cast<int>(irr.z * 255.0f), 45, 255);
                                    bgDL->AddCircleFilled(ImVec2(sx, sy), 5.5f, IM_COL32(cr, cg, cb, 220), 16);
                                    bgDL->AddCircle(ImVec2(sx, sy), 7.0f, IM_COL32(255, 255, 255, 130), 16, 1.2f);
                                }
                            }
                        }
                    }

                    ImGui::Separator();
                    ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "3-Cascade CSM Active (2048x2048 each):");
                    ImGui::BulletText("Cascade 0 (Near): 5.5m Sub-cm Contact Hardening");
                    ImGui::BulletText("Cascade 1 (Mid):  16.0m Courtyard Architecture");
                    ImGui::BulletText("Cascade 2 (Far):  42.0m Landscape & Horizon");
                    ImGui::BulletText("PCSS: 4-Sample Blocker Search + 16-Tap Poisson Disk");
                }

                // 3b. Surface Impact Decals & Dynamic Wetness / Puddle Shader
                if (ImGui::CollapsingHeader("Surface Decals & Dynamic Wetness / Puddles", ImGuiTreeNodeFlags_DefaultOpen)) {
                    float wetness = renderer.GetWetness();
                    if (ImGui::SliderFloat("Surface Wetness & Puddle Mirror", &wetness, 0.0f, 1.0f, "%.2f")) {
                        renderer.SetWetness(wetness);
                    }
                    ImGui::TextDisabled("1-Click Project Surface Decal at Camera Target:");
                    auto spawnPresetDecal = [&](const char* name, const Vec3& tint, const Vec3& ext) {
                        if (!scene) return;
                        Vec3 pos = camera.GetPosition() + camera.GetFront() * 3.0f;
                        if (renderer.GetTerrain() && renderer.GetTerrain()->IsInitialized()) {
                            pos.y = renderer.GetTerrain()->GetHeightAt(pos.x, pos.z) + 0.03f;
                        } else {
                            pos.y = std::max(-0.48f, pos.y);
                        }
                        Entity e = scene->CreateEntity(std::string("Decal_") + name + "_" + std::to_string(scene->GetEntities().size() + 1));
                        e.GetTransform().Position = pos;
                        e.GetTransform().Scale = ext;
                        DecalComponent dc("assets/textures/rune_circle.png", ext, tint);
                        dc.Opacity = 0.88f;
                        e.AddDecal(dc);
                        m_SelectedEntityID = e.GetID();
                        ShowStatusMessage(std::string("Projected Surface Decal: ") + name);
                    };
                    if (ImGui::SmallButton(" Bullet Scorch ")) spawnPresetDecal("BulletScorch", {0.15f, 0.14f, 0.13f}, {0.65f, 0.25f, 0.65f});
                    ImGui::SameLine();
                    if (ImGui::SmallButton(" Overgrown Moss ")) spawnPresetDecal("OvergrownMoss", {0.22f, 0.48f, 0.20f}, {2.4f, 0.45f, 2.4f});
                    ImGui::SameLine();
                    if (ImGui::SmallButton(" Crimson Splatter ")) spawnPresetDecal("CrimsonSplatter", {0.58f, 0.06f, 0.05f}, {1.35f, 0.30f, 1.35f});
                    ImGui::SameLine();
                    if (ImGui::SmallButton(" Rain Puddle ")) {
                        renderer.SetWetness(std::max(renderer.GetWetness(), 0.78f));
                        spawnPresetDecal("RainPuddle", {0.18f, 0.24f, 0.30f}, {2.8f, 0.20f, 2.8f});
                    }
                }

                // 3c. 3D Acoustic Raycast Occlusion, Reverb Zones & .hpak Encrypted Packaging
                if (ImGui::CollapsingHeader("3D Spatial Acoustics & .hpak Encrypted Game Packager")) {
                    ImGui::TextColored(ImVec4(0.40f, 0.90f, 0.65f, 1.0f), "3D Acoustic Raycast Wall Occlusion & Indoor Reverb:");
                    if (ImGui::SmallButton(" + Spawn 3D Acoustic Reverb / Ambience Zone ")) {
                        if (scene) {
                            Vec3 pos = camera.GetPosition() + camera.GetFront() * 3.0f;
                            Entity e = scene->CreateEntity("AcousticReverbZone_" + std::to_string(scene->GetEntities().size() + 1));
                            e.GetTransform().Position = pos;
                            AudioSourceComponent asc("assets/audio/fire.wav", 0.85f, true);
                            asc.Spatial3D = true;
                            asc.MinDistance = 2.0f;
                            asc.MaxDistance = 28.0f;
                            e.AddAudioSource(asc);
                            m_SelectedEntityID = e.GetID();
                            ShowStatusMessage("Spawned 3D Acoustic Reverb & Spatial Occlusion Zone!");
                        }
                    }
                    ImGui::Separator();
                    ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.30f, 1.0f), "Encrypted Binary Game Asset Packager (.hpak):");
                    if (ImGui::Button(" Build Encrypted GameContent.hpak Archive ", ImVec2(320.0f, 26.0f))) {
                        size_t packedCount = 0;
                        uint64_t packedBytes = 0;
                        const bool ok = HpakArchive::PackToHpak(
                            "Builds/GameContent.hpak",
                            {"assets/scenes", "assets/shaders", "assets/scripts", "assets/characters"},
                            &packedCount, &packedBytes
                        );
                        if (ok) {
                            char msg[160];
                            std::snprintf(msg, sizeof(msg), "Compiled Builds/GameContent.hpak (%zu encrypted assets, %.2f MB)!",
                                          packedCount, static_cast<double>(packedBytes) / (1024.0 * 1024.0));
                            ShowStatusMessage(msg);
                        } else {
                            ShowStatusMessage("Failed to write Builds/GameContent.hpak");
                        }
                    }
                }

                // 3d. Visual Material Node Graph, Active Ragdoll Physics, Save/Load Checkpoints & Co-Op Multiplayer
                if (ImGui::CollapsingHeader("Pro Studio Suite: Material Graph, Ragdoll, Save/Load & Co-Op", ImGuiTreeNodeFlags_DefaultOpen)) {
                    // 1. Visual Material Node Graph Editor
                    ImGui::TextColored(ImVec4(0.95f, 0.65f, 0.25f, 1.0f), "1. Visual Material & Shader Node Graph (.hela_mat):");
                    if (ImGui::Button(" Open Visual Material Node Graph Editor ", ImVec2(320.0f, 26.0f))) {
                        EditorMaterialGraph::Get().SetOpen(true);
                    }

                    // 2. Skeletal Ragdoll & Physical Ballistic Hit-Reactions
                    ImGui::Separator();
                    ImGui::TextColored(ImVec4(0.45f, 0.85f, 1.0f, 1.0f), "2. Skeletal Ragdoll & Ballistic Hit-Reaction Solver:");
                    auto& ragdoll = RagdollSystem::Get();
                    if (ImGui::SmallButton(" Spawn Articulated 15-Bone Ragdoll ")) {
                        Vec3 spawnP = camera.GetPosition() + camera.GetFront() * 3.2f;
                        float gY = -0.45f;
                        if (renderer.GetTerrain() && renderer.GetTerrain()->IsInitialized()) {
                            gY = renderer.GetTerrain()->GetHeightAt(spawnP.x, spawnP.z);
                        }
                        spawnP.y = std::max(spawnP.y, gY + 0.1f);
                        ragdoll.SpawnRagdoll(spawnP, camera.GetFront() * 4.5f + Vec3(0.0f, 2.2f, 0.0f), gY);
                        ShowStatusMessage("Spawned 15-Bone Articulated Humanoid Ragdoll with Ballistic Impulse!");
                    }
                    ImGui::SameLine();
                    if (ImGui::SmallButton(" Ballistic Hit Flinch ")) {
                        ragdoll.TriggerBallisticHitReaction(camera.GetFront(), 1.25f);
                        ShowStatusMessage("Triggered Upper-Body Ballistic Hit-Reaction Impulse!");
                    }

                    // 3. Checksum-Verified Binary Save / Load Checkpoint Slots (.hela_save)
                    ImGui::Separator();
                    ImGui::TextColored(ImVec4(0.40f, 0.95f, 0.60f, 1.0f), "3. Encrypted Checkpoint Save / Load System (.hela_save):");
                    if (ImGui::SmallButton(" Quick Save Checkpoint (Slot 1) ")) {
                        if (SaveGameManager::SaveSlot("slot_01", scene, camera.GetPlayerPosition(),
                                                      camera.GetYaw(), camera.GetPitch(),
                                                      renderer.GetTimeOfDay(), renderer.GetCombatSystem())) {
                            ShowStatusMessage("Saved Checkpoint: saves/slot_01.hela_save (FNV-1a Verified)");
                        }
                    }
                    ImGui::SameLine();
                    if (ImGui::SmallButton(" Quick Load Checkpoint (Slot 1) ")) {
                        Vec3 loadedPos = camera.GetPlayerPosition();
                        float lYaw = camera.GetYaw(), lPitch = camera.GetPitch(), lTod = renderer.GetTimeOfDay();
                        if (SaveGameManager::LoadSlot("slot_01", scene, loadedPos, lYaw, lPitch, lTod, renderer.GetCombatSystem())) {
                            camera.SetPlayerFeetPosition(loadedPos);
                            camera.SetRotation(lYaw, lPitch);
                            renderer.SetTimeOfDay(lTod);
                            ShowStatusMessage("Loaded Checkpoint: saves/slot_01.hela_save!");
                        } else {
                            ShowStatusMessage("No valid saves/slot_01.hela_save checkpoint found.");
                        }
                    }

                    // 4. 1-Click Co-Op Multiplayer Host / Join Session Lobby (UDP :7777)
                    ImGui::Separator();
                    ImGui::TextColored(ImVec4(0.75f, 0.55f, 1.0f, 1.0f), "4. Co-Op Multiplayer Session Lobby (60Hz UDP :7777):");
                    auto& mp = MultiplayerLobby::Get();
                    ImGui::SetNextItemWidth(180.0f);
                    ImGui::InputText("Peer Endpoint", mp.GetAddressBuffer(), 64);
                    if (!mp.IsActive()) {
                        if (ImGui::SmallButton(" Host Co-Op Server (:7777) ")) {
                            mp.StartHostServer(camera.GetPlayerPosition(), 7777);
                            ShowStatusMessage("Hosting Co-Op Multiplayer Session on UDP :7777 (60Hz Snapshot Sync)");
                        }
                        ImGui::SameLine();
                        if (ImGui::SmallButton(" Join Peer Session ")) {
                            mp.ConnectToPeer(mp.GetAddressBuffer(), camera.GetPlayerPosition());
                            ShowStatusMessage(std::string("Connected to Co-Op Peer: ") + mp.GetAddressBuffer());
                        }
                    } else {
                        ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.55f, 1.0f),
                                           "Status: %s  |  Peers: %zu  |  TX/RX: %llu / %llu pkts",
                                           mp.IsHosting() ? "HOSTING (:7777)" : "CONNECTED",
                                           mp.GetPeers().size(),
                                           static_cast<unsigned long long>(mp.GetPacketsSent()),
                                           static_cast<unsigned long long>(mp.GetPacketsReceived()));
                        if (ImGui::SmallButton(" Disconnect Session ")) {
                            mp.Disconnect();
                            ShowStatusMessage("Disconnected Co-Op Multiplayer Session.");
                        }
                    }
                }

                // Live Tick & Viewport Render for Material Graph Window, Ragdoll Solver, and Co-Op Peers
                EditorMaterialGraph::Get().DrawWindow(scene, m_SelectedEntityID);
                {
                    const float dt = std::max(0.001f, ImGui::GetIO().DeltaTime);
                    const float aspect = std::max(1.0f, m_ViewportW) / std::max(1.0f, m_ViewportH);
                    const Mat4 vpMat = camera.GetProjectionMatrix(aspect) * camera.GetViewMatrix();
                    float groundY = -0.45f;
                    if (renderer.GetTerrain() && renderer.GetTerrain()->IsInitialized()) {
                        const Vec3 p = camera.GetPlayerPosition();
                        groundY = renderer.GetTerrain()->GetHeightAt(p.x, p.z);
                    }
                    ImDrawList* bgDL = ImGui::GetBackgroundDrawList();
                    RagdollSystem::Get().StepAndRender(dt, groundY, bgDL, vpMat, m_ViewportX, m_ViewportY, m_ViewportW, m_ViewportH);
                    MultiplayerLobby::Get().TickAndRenderPeers(dt, camera.GetPlayerPosition(), groundY, bgDL, vpMat, m_ViewportX, m_ViewportY, m_ViewportW, m_ViewportH);
                }

                // 3. Post-Processing & Cinematic Pipeline
                auto* pp = renderer.GetPostProcessing();
                if (pp) {
                    auto& settings = pp->GetSettings();

                    if (ImGui::CollapsingHeader("Dual-Filter Bloom Pyramid", ImGuiTreeNodeFlags_DefaultOpen)) {
                        ImGui::Checkbox("Enable Bloom", &settings.EnableBloom);
                        if (settings.EnableBloom) {
                            ImGui::SliderFloat("Bloom Intensity", &settings.BloomIntensity, 0.0f, 0.60f, "%.3f");
                            ImGui::SliderFloat("Luminance Threshold", &settings.BloomThreshold, 0.5f, 2.5f, "%.2f");
                            ImGui::SliderFloat("Soft Knee", &settings.BloomSoftKnee, 0.0f, 1.0f, "%.2f");
                        }
                    }

                    if (ImGui::CollapsingHeader("Anamorphic Lens Flare & Sun Glare", ImGuiTreeNodeFlags_DefaultOpen)) {
                        ImGui::Checkbox("Enable Lens Flare", &settings.EnableLensFlare);
                        if (settings.EnableLensFlare) {
                            ImGui::SliderFloat("Flare Intensity", &settings.LensFlareIntensity, 0.0f, 2.5f, "%.2f");
                            ImGui::SliderFloat("Anamorphic Blue Streak", &settings.AnamorphicStreakStrength, 0.0f, 2.0f, "%.2f");
                            ImGui::SliderFloat("Hexagonal Iris Ghosts", &settings.LensGhostIntensity, 0.0f, 2.0f, "%.2f");
                            ImGui::SliderFloat("Celestial Starburst", &settings.LensStarburstIntensity, 0.0f, 2.0f, "%.2f");
                            ImGui::TextColored(ImVec4(0.2f, 0.85f, 1.0f, 1.0f), "Dynamic 9-Tap Depth Occlusion: Dims behind pillars & arches!");
                        }
                    }

                    if (ImGui::CollapsingHeader("Tonemapping & Color Grading", ImGuiTreeNodeFlags_DefaultOpen)) {
                        const char* tonemappers[] = { "ACES Filmic (Cinematic)", "Reinhard (Standard)", "Filmic Hable", "Linear / Off (Raw)", "AgX Filmic Punchy (Next-Gen)" };
                        int currentTm = static_cast<int>(settings.Tonemapper);
                        if (ImGui::Combo("Tonemapper", &currentTm, tonemappers, IM_ARRAYSIZE(tonemappers))) {
                            settings.Tonemapper = static_cast<TonemapperType>(currentTm);
                        }

                        ImGui::SliderFloat("Exposure", &settings.Exposure, 0.2f, 3.0f, "%.2f EV");
                        ImGui::SliderFloat("Gamma", &settings.Gamma, 1.6f, 2.6f, "%.2f");

                        ImGui::Checkbox("Cinematic Film Grade (Teal & Orange)", &settings.EnableColorGrade);
                        if (settings.EnableColorGrade) {
                            ImGui::SliderFloat("Shadow Teal Tint", &settings.ShadowTealTint, 0.0f, 0.35f, "%.2f");
                            ImGui::SliderFloat("Highlight Warm Tint", &settings.HighlightWarmTint, 0.0f, 0.35f, "%.2f");
                            ImGui::SliderFloat("Contrast S-Curve", &settings.Contrast, 0.8f, 1.4f, "%.2f");
                            ImGui::SliderFloat("Color Saturation", &settings.Saturation, 0.5f, 1.6f, "%.2f");
                        }
                    }

                    if (ImGui::CollapsingHeader("Bilateral SSAO Ambient Occlusion", ImGuiTreeNodeFlags_DefaultOpen)) {
                        ImGui::Checkbox("Enable SSAO", &settings.EnableSSAO);
                        if (settings.EnableSSAO) {
                            ImGui::SliderFloat("SSAO Radius", &settings.SSAORadius, 0.1f, 2.0f, "%.2f m");
                            ImGui::SliderFloat("SSAO Bias", &settings.SSAOBias, 0.005f, 0.10f, "%.3f");
                            ImGui::SliderFloat("SSAO Intensity", &settings.SSAOIntensity, 0.2f, 3.0f, "%.2f");
                            ImGui::SliderFloat("SSAO Power", &settings.SSAOPower, 0.5f, 4.0f, "%.2f");
                            ImGui::TextColored(ImVec4(0.3f, 0.85f, 0.5f, 1.0f), "Bilateral Depth Filter Active: Zero silhouette bleed!");
                        }
                    }

                    if (ImGui::CollapsingHeader("Screen-Space Reflections (SSR)", ImGuiTreeNodeFlags_DefaultOpen)) {
                        ImGui::Checkbox("Enable SSR", &settings.EnableSSR);
                        if (settings.EnableSSR) {
                            ImGui::SliderFloat("SSR Intensity", &settings.SSRIntensity, 0.0f, 2.0f, "%.2f");
                            ImGui::SliderInt("Ray Steps", &settings.SSRMaxSteps, 16, 96);
                            ImGui::SliderInt("Binary Steps", &settings.SSRBinarySteps, 2, 8);
                            ImGui::SliderFloat("Step Size", &settings.SSRRayStep, 0.04f, 0.35f, "%.3f");
                            ImGui::SliderFloat("Surface Thickness", &settings.SSRThickness, 0.05f, 1.20f, "%.2f m");
                            ImGui::TextColored(ImVec4(0.2f, 0.75f, 1.0f, 1.0f), "Real-time wet puddle & specular reflections active!");
                        }
                    }

                    if (ImGui::CollapsingHeader("Lens Vignette & Organic Film Grain", ImGuiTreeNodeFlags_DefaultOpen)) {
                        ImGui::Checkbox("Lens Vignette", &settings.EnableVignette);
                        if (settings.EnableVignette) {
                            ImGui::SliderFloat("Vignette Strength", &settings.VignetteStrength, 0.0f, 1.0f, "%.2f");
                        }

                        ImGui::Checkbox("Chromatic Aberration", &settings.EnableChromaticAberration);
                        if (settings.EnableChromaticAberration) {
                            ImGui::SliderFloat("Aberration Base", &settings.ChromaticAberration, 0.0f, 0.015f, "%.4f");
                        }

                        ImGui::Checkbox("35mm Film Grain", &settings.EnableFilmGrain);
                        if (settings.EnableFilmGrain) {
                            ImGui::SliderFloat("Grain Intensity", &settings.FilmGrainIntensity, 0.0f, 0.10f, "%.3f");
                        }
                    }

                    // 4. Sacred Courtyard Reflecting Pool & Water Feature
                    auto* water = renderer.GetWaterSystem();
                    if (water) {
                        if (ImGui::CollapsingHeader("Sacred Reflecting Pool & Water Feature", ImGuiTreeNodeFlags_DefaultOpen)) {
                            ImGui::TextColored(ImVec4(0.2f, 0.85f, 1.0f, 1.0f), "Imperial Peristyle Water Sanctuary (Front Plaza)");
                            ImGui::BulletText("Surface Dimensions: 6.4m x 4.4m (Z = 4.2m)");
                            ImGui::BulletText("Physical Gerstner Wave Grid: 48x48 Mesh");
                            ImGui::BulletText("Triple-Scrolling Toroidal Wave Normal Harmonics");
                            ImGui::BulletText("Schlick Fresnel (F0 = 0.025) & Sunlight Caustics");

                            ImGui::Spacing();
                            if (ImGui::Button("Frame Sacred Pool in Viewport", ImVec2(-1, 28))) {
                                camera.SetPosition({0.0f, 2.7f, 9.0f});
                                camera.SetRotation(-90.0f, -14.0f);
                                ShowStatusMessage("Viewport Camera Framed on Sacred Reflecting Pool");
                            }
                            if (ImGui::Button("Teleport Player Into Water", ImVec2(-1, 28))) {
                                camera.SetPosition({0.0f, 1.3f, 4.2f});
                                ShowStatusMessage("Player Teleported into Sacred Reflecting Pool");
                            }
                        }
                    }
                }

    s_UndoTracker.EndFrame(scene, 0);
}

void EditorLayer::DrawInspectorAudioTab(AudioEngine* audio) {
                if (audio) {
                    ImGui::TextColored(ImVec4(0.3f, 0.9f, 0.5f, 1.0f), "3D Spatial Audio Mixer");
                    ImGui::Separator();

                    float master = audio->GetMasterVolume();
                    if (ImGui::SliderFloat("Master Volume", &master, 0.0f, 1.0f)) audio->SetMasterVolume(master);
                    float sfx = audio->GetSFXVolume();
                    if (ImGui::SliderFloat("SFX (Fire, Relic, Steps)", &sfx, 0.0f, 1.0f)) audio->SetSFXVolume(sfx);
                    float amb = audio->GetAmbianceVolume();
                    if (ImGui::SliderFloat("Ambient Wind", &amb, 0.0f, 1.0f)) audio->SetAmbianceVolume(amb);
                    bool muted = audio->IsMuted();
                    if (ImGui::Checkbox("Mute Master Audio", &muted)) audio->SetMuted(muted);
                }
}

void EditorLayer::DrawInspectorVFXTab(Renderer3D& renderer, Camera3D& camera, AudioEngine* audio) {
                SpellSystem* spells = renderer.GetSpellSystem();
                if (spells) {
                    ImGui::TextColored(ImVec4(0.2f, 0.9f, 1.0f, 1.0f), "Arcane Plasma Combat & VFX");
                    ImGui::Separator();

                    const char* elements[] = {
                        "Cyber-Arcane Plasma (Cyan)",
                        "Solar Flare (Gold)",
                        "Void Detonator (Crimson)",
                        "Emerald Pulse (Green)"
                    };
                    int curElem = static_cast<int>(spells->GetElement());
                    if (ImGui::Combo("Spell Element", &curElem, elements, IM_ARRAYSIZE(elements))) {
                        spells->SetElement(static_cast<SpellElement>(curElem));
                    }

                    Vec4 col = spells->GetElementColor(spells->GetElement());
                    ImGui::ColorButton("##elempreview", ImVec4(col.x, col.y, col.z, col.w), ImGuiColorEditFlags_NoPicker, ImVec2(275, 20));

                    float speed = spells->GetProjectileSpeed();
                    if (ImGui::SliderFloat("Velocity (m/s)", &speed, 12.0f, 65.0f, "%.1f m/s")) {
                        spells->SetProjectileSpeed(speed);
                    }

                    ImGui::Separator();
                    ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "Arcane Mana Energy");
                    float manaPct = spells->GetManaPercent();
                    ImGui::ProgressBar(manaPct, ImVec2(275, 18), ("Mana: " + std::to_string(static_cast<int>(manaPct * 100.0f)) + "%").c_str());

                    ImGui::Separator();
                    if (ImGui::Button(" Cast Test Arcane Bolt ", ImVec2(275, 28))) {
                        renderer.CastSpell(camera, audio);
                    }
                    if (ImGui::Button(" Clear Active Projectiles ", ImVec2(275, 24))) {
                        spells->ClearAllProjectiles();
                    }
                }
}

void EditorLayer::DrawInspectorHeroTab(Scene* scene, Renderer3D& renderer, Camera3D& camera) {
                CharacterModel* hero = renderer.GetCharacter();
                if (hero) {
                    ImGui::TextColored(ImVec4(0.40f, 0.85f, 0.55f, 1.0f), "Universal Character Profile (.hela_char)");
                    const auto& prof = hero->GetProfile();
                    ImGui::Text("Active: %s", prof.Name.c_str());
                    ImGui::TextDisabled("%s", prof.Description.c_str());
                    ImGui::Text("Weapons: %zu | Walk: %.1f m/s | Sprint: %.1f m/s", prof.Weapons.size(), prof.WalkSpeed, prof.SprintSpeed);

                    static int profilePreset = 0;
                    const char* profileNames[] = {
                        "HELA Manny (Real Motion Matching, Default)",
                        "Sci-Fi Soldier (Armored Tactical)",
                        "Dewani (Anime VRM, Motion Matching)",
                        "Armored Ranger (Royal Cape)",
                        "Unarmed Explorer (Adventure/Horror)"
                    };
                    const char* profilePaths[] = {
                        "assets/characters/default_mannequin.hela_char",
                        "assets/characters/scifi_soldier.hela_char",
                        "assets/characters/dewani_ekkena.hela_char",
                        "assets/characters/yaksha_ranger.hela_char",
                        "assets/characters/unarmed_explorer.hela_char"
                    };
                    if (ImGui::Combo("Character Archetype", &profilePreset, profileNames, IM_ARRAYSIZE(profileNames))) {
                        hero->LoadProfile(profilePaths[profilePreset]);
                        if (scene) {
                            scene->GetSettings().CharacterProfilePath = profilePaths[profilePreset];
                            for (auto& ent : scene->GetEntities()) {
                                if (ent.IsPlayer || IsPlayerEntity(ent)) {
                                    ent.Mesh.Shape = MeshShape::CustomModel;
                                    ent.Mesh.ModelPath = hero->GetProfile().ModelPath;
                                    break;
                                }
                            }
                        }
                    }
                    ImGui::Separator();

                    ImGui::TextColored(ImVec4(0.62f, 0.80f, 0.96f, 1.0f), "Realistic Mannequin & MoCap Engine");
                    ImGui::Separator();

                    // Hero 3D Mesh Mode Toggle
                    ImGui::TextDisabled("Hero 3D Mesh Mode:");
                    int curMeshMode = (hero->GetMeshMode() == CharacterMeshMode::ArticulatedMoCapRig) ? 0 : 1;
                    const char* meshModes[] = {
                        "Articulated MoCap Skeletal Rig",
                        "Real Imported 3D Mannequin (.OBJ)"
                    };
                    if (ImGui::Combo("Mesh Representation", &curMeshMode, meshModes, IM_ARRAYSIZE(meshModes))) {
                        hero->SetMeshMode(curMeshMode == 0 ? CharacterMeshMode::ArticulatedMoCapRig : CharacterMeshMode::PhotorealImportedMannequin);
                    }

                    // High-Poly Stylized Anatomical Meshes Toggle
                    bool useHighPoly = hero->IsHighPolyMeshesEnabled();
                    if (ImGui::Checkbox("Authentic High-Poly Stylized Meshes", &useHighPoly)) {
                        hero->SetHighPolyMeshesEnabled(useHighPoly);
                    }
                    if (useHighPoly) {
                        ImGui::TextDisabled("41,052 Polygons across 16 Anatomical Joints");
                    }
                    ImGui::Separator();

                    // Current MoCap Animation State
                    ImGui::TextDisabled("Active MoCap State:");
                    ImGui::TextColored(ImVec4(0.55f, 0.72f, 0.94f, 1.0f), "%s", hero->GetStateName());

                    // State Blending Weights with Quaternion Slerp
                    ImGui::Separator();
                    ImGui::TextDisabled("Quaternion Slerp Blending Weights:");
                    ImGui::ProgressBar(hero->GetWalkWeight(), ImVec2(-1, 15), "Walk (8-Phase Human Gait)");
                    ImGui::ProgressBar(hero->GetSprintWeight(), ImVec2(-1, 15), "Sprint (Athletic Drive)");
                    ImGui::ProgressBar(hero->GetCastWeight(), ImVec2(-1, 15), "Spell Cast (Conduit Aim)");

                    ImGui::Separator();
                    // Procedural Two-Bone Foot IK on top of MoCap
                    ImGui::TextColored(ImVec4(0.72f, 0.80f, 0.90f, 1.0f), "Procedural Two-Bone Foot IK");
                    bool enableIK = hero->IsFootIKEnabled();
                    if (ImGui::Checkbox("Enable Terrain Ground IK", &enableIK)) {
                        hero->SetFootIKEnabled(enableIK);
                    }
                    if (enableIK) {
                        ImGui::Text("Left Foot Ground Target:   %+.2f m", hero->GetLeftFootIKOffset());
                        ImGui::Text("Right Foot Ground Target:  %+.2f m", hero->GetRightFootIKOffset());
                        ImGui::TextDisabled("Analytical Law of Cosines plants feet flush on steps.");
                    }

                    ImGui::Separator();
                    // Optional Cape Toggle
                    bool showCape = hero->IsCapeEnabled();
                    if (ImGui::Checkbox("Render Royal Cape", &showCape)) {
                        hero->SetCapeEnabled(showCape);
                    }

                    ImGui::Separator();
                    ImGui::TextDisabled("Hela Character Architecture:");
                    ImGui::BulletText("Titanium White Pearlescent Carapace (M:0.20, R:0.28)");
                    ImGui::BulletText("Dark Carbon-Fiber Joint Spheres & Vertebrae Discs (M:0.88, R:0.18)");
                    ImGui::BulletText("Glowing Cyan Chest Power Core (Sternum)");
                    ImGui::BulletText("Recessed Visor Housing with Electric Cyan LED Slit");
                    ImGui::BulletText("Dual Ribcage, Shoulder & Knee Cyan Accent Conduits");
                    ImGui::BulletText("Pure Flat Normal Maps (Silky smooth, zero stone bumps)");
                }
}

void EditorLayer::DrawInspectorPhysicsTab(Scene* scene, Renderer3D& renderer, Camera3D& camera) {
                PhysicsEngine* physics = renderer.GetPhysicsEngine();
                if (physics) {
                    ImGui::TextColored(ImVec4(0.25f, 0.70f, 0.95f, 1.0f), "Physics & Dynamics");
                    ImGui::Separator();

                    Vec3 grav = physics->GetGravity();
                    float gArr[3] = { grav.x, grav.y, grav.z };
                    if (ImGui::SliderFloat3("World Gravity (m/s2)", gArr, -50.0f, 25.0f, "%.1f")) {
                        physics->SetGravity({ gArr[0], gArr[1], gArr[2] });
                    }

                    ImGui::Text("Active Rigid Bodies: %zu", physics->GetBodies().size());
                    ImGui::Separator();

                    ImGui::TextDisabled("Spawn Interactive Physics Actors:");
                    if (ImGui::Button(" + Spawn Physics Crate ", ImVec2(190.0f, 28.0f))) {
                        Vec3 spawnPos = camera.GetPosition() + camera.GetFront() * 3.5f;
                        if (spawnPos.y < 1.0f) spawnPos.y = 1.5f;
                        if (scene) {
                            Entity e = scene->CreateEntity("Dynamic Timber Crate #" + std::to_string(scene->GetEntities().size() + 1));
                            e.GetTransform().Position = spawnPos;
                            e.GetTransform().Scale = {0.9f, 0.9f, 0.9f};
                            e.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::TeakWood, true, 1.0f));
                            RigidBodyComponent rb(true, PhysicsColliderType::Box, 4.0f, 0.30f);
                            rb.BoxExtents = {0.45f, 0.45f, 0.45f};
                            e.AddRigidBody(rb);
                            ShowStatusMessage("Spawned Dynamic Physics Crate!");
                        }
                    }
                    ImGui::SameLine();
                    if (ImGui::Button(" + Spawn Stone Sphere ", ImVec2(190.0f, 28.0f))) {
                        Vec3 spawnPos = camera.GetPosition() + camera.GetFront() * 3.5f;
                        if (spawnPos.y < 1.0f) spawnPos.y = 1.5f;
                        if (scene) {
                            Entity e = scene->CreateEntity("Dynamic Stone Sphere #" + std::to_string(scene->GetEntities().size() + 1));
                            e.GetTransform().Position = spawnPos;
                            e.GetTransform().Scale = {1.1f, 1.1f, 1.1f};
                            e.AddMesh(MeshComponent(MeshShape::Sphere, PBRMaterialType::FloorCobblestone, true, 1.2f));
                            RigidBodyComponent rb(true, PhysicsColliderType::Sphere, 20.0f, 0.50f);
                            rb.SphereRadius = 0.55f;
                            e.AddRigidBody(rb);
                            ShowStatusMessage("Spawned Rolling Physics Stone Sphere!");
                        }
                    }

                    ImGui::Spacing();
                    if (ImGui::Button(" Detonate Radial Shockwave (15m Force) ", ImVec2(390.0f, 32.0f))) {
                        physics->ApplyExplosionImpulse(camera.GetPlayerPosition(), 15.0f, 45.0f);
                        if (renderer.GetParticleSystem()) {
                            renderer.GetParticleSystem()->SpawnShockwaveRing(camera.GetPlayerPosition(), Vec3(0, 1, 0), Vec4(0.2f, 0.8f, 1.0f, 1.0f));
                        }
                        ShowStatusMessage("Detonated Radial Kinetic Shockwave!");
                    }
                }
}

void EditorLayer::DrawInspectorLandscapeTab(Scene* scene, Renderer3D& renderer, Camera3D& camera) {
                Terrain* terrain = renderer.GetTerrain();
                if (terrain) {
                    ImGui::TextColored(ImVec4(0.35f, 0.85f, 0.45f, 1.0f), "Landscape Sculpt & Paint");
                    ImGui::Separator();

                    float hScale = terrain->GetHeightScale();
                    if (ImGui::SliderFloat("Elevation Scale (m)", &hScale, 2.0f, 40.0f, "%.1f m")) {
                        terrain->SetHeightScale(hScale);
                        if (scene) {
                            TerrainSnapshot snap = scene->GetTerrainSnapshot();
                            snap.HasData = true;
                            snap.HeightScale = terrain->GetHeightScale();
                            snap.Resolution = terrain->GetResolution();
                            snap.WorldSize = terrain->GetWorldWidth();
                            snap.Heights = terrain->GetHeightSamples();
                            scene->SetTerrainSnapshot(std::move(snap));
                        }
                    }
                    ImGui::Text("Terrain Dimensions: %.0f x %.0f meters", terrain->GetWorldWidth(), terrain->GetWorldDepth());
                    ImGui::Text("Grid Resolution:    %d x %d vertices", terrain->GetResolution(), terrain->GetResolution());

                    ImGui::Separator();
                    ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.25f, 1.0f), "Landscape Tool Palette");
                    // --- HELA Dev Grid & Layer Display Style ---
                    bool useDevGrid = terrain->GetUseDevGrid();
                    ImGui::TextColored(ImVec4(0.3f, 0.8f, 1.0f, 1.0f), "Landscape Material Mode:");
                    if (ImGui::RadioButton(" HELA Dev Grid (Gray & White Checkers)", useDevGrid)) {
                        terrain->SetUseDevGrid(true);
                    }
                    if (ImGui::RadioButton(" Realistic PBR Textures (Multi-Layer Splats)", !useDevGrid)) {
                        terrain->SetUseDevGrid(false);
                    }

                    ImGui::TextDisabled("Quick Ground Presets:");
                    if (ImGui::Button(" Dev Grid ", ImVec2(95.0f, 24.0f))) {
                        terrain->ApplyDefaultGridPreset();
                        ShowStatusMessage("Applied HELA Dev Grid Preset");
                    }
                    ImGui::SameLine();
                    if (ImGui::Button(" Overgrown ", ImVec2(105.0f, 24.0f))) {
                        terrain->ApplyOvergrownQuarantinePreset();
                        ShowStatusMessage("Applied Overgrown Mossy Ground Preset");
                    }
                    ImGui::SameLine();
                    if (ImGui::Button(" Wilderness ", ImVec2(100.0f, 24.0f))) {
                        terrain->ApplyWildernessPreset();
                        ShowStatusMessage("Applied Wilderness Ground Preset");
                    }

                    ImGui::Separator();
                    if (ImGui::Checkbox("Enable Landscape Editing Mode", &m_TerrainPaintMode)) {
                        SetEditorMode(m_TerrainPaintMode ? 1 : 0);
                    }

                    // Tool selector buttons (Sculpt, Smooth, Flatten, Paint)
                    const char* toolNames[] = { " Sculpt", " Smooth", " Flatten", " Paint Layers" };
                    for (int t = 0; t < 4; ++t) {
                        const bool isSelected = (m_TerrainToolMode == t);
                        if (isSelected) {
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.55f, 0.9f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.25f, 0.65f, 1.0f, 1.0f));
                        }
                        if (ImGui::Button(toolNames[t], ImVec2(90.0f, 26.0f))) {
                            m_TerrainToolMode = t;
                            m_TerrainPaintMode = true;
                            m_EditorMode = 1;
                        }
                        if (isSelected) {
                            ImGui::PopStyleColor(2);
                        }
                        if (t < 3) ImGui::SameLine();
                    }

                    ImGui::Spacing();
                    ImGui::SetNextItemWidth(260.0f);
                    ImGui::SliderFloat("Brush Radius (m)", &m_TerrainBrushRadius, 0.5f, 32.0f, "%.1f m");
                    ImGui::SetNextItemWidth(260.0f);
                    ImGui::SliderFloat("Brush Strength", &m_TerrainBrushStrength, 0.1f, 10.0f, "%.1f / sec");

                    if (m_TerrainToolMode == 0) { // Sculpt
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.85f, 0.35f, 1.0f));
                        ImGui::TextWrapped("Tool: SCULPT (Raise / Lower Height)");
                        ImGui::PopStyleColor();
                        ImGui::TextDisabled("Viewport: Hold LMB to Raise (+).\n          Hold Shift + LMB to Lower (-).");
                    } else if (m_TerrainToolMode == 1) { // Smooth
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.4f, 0.95f, 0.6f, 1.0f));
                        ImGui::TextWrapped("Tool: SMOOTH (Filter / Soften Jagged Ridges)");
                        ImGui::PopStyleColor();
                        ImGui::TextDisabled("Viewport: Hold LMB to blend sharp elevation into soft slopes.");
                    } else if (m_TerrainToolMode == 2) { // Flatten
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.85f, 0.55f, 1.0f, 1.0f));
                        ImGui::TextWrapped("Tool: FLATTEN (Plateau & Level Ground)");
                        ImGui::PopStyleColor();
                        ImGui::SetNextItemWidth(260.0f);
                        ImGui::SliderFloat("Target Elevation (m)", &m_TerrainFlattenTargetHeight, -5.0f, 35.0f, "%.2f m");
                        ImGui::TextDisabled("Viewport: Hold LMB to level terrain to target height.\n          Hold Alt + LMB to sample height at cursor.");
                    } else if (m_TerrainToolMode == 3) { // Paint Material
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.35f, 0.75f, 1.0f, 1.0f));
                        ImGui::TextWrapped("Tool: PAINT LAYERS (PBR Multi-Texture Blending)");
                        ImGui::PopStyleColor();
                        
                        std::string layerNames[4];
                        const char* layerCStr[4];
                        for (int i = 0; i < 4; ++i) {
                            layerNames[i] = "Layer " + std::to_string(i) + ": " + terrain->GetLayer(i).Name;
                            layerCStr[i] = layerNames[i].c_str();
                        }
                        ImGui::SetNextItemWidth(260.0f);
                        ImGui::Combo("Paint Target Layer", &m_TerrainPaintLayer, layerCStr, 4);
                        ImGui::TextDisabled("Viewport: Hold LMB to paint target layer; Hold Shift+LMB to erase.");

                        if (ImGui::Button("Clear All Material Paint", ImVec2(260.0f, 25.0f))) {
                            terrain->ClearMaterialPaint();
                        }

                        // --- 4 Interactive PBR Layer Slots Inspector ---
                        ImGui::Spacing();
                        ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "Layer Slot Configurations:");
                        for (int i = 0; i < 4; ++i) {
                            ImGui::PushID(i + 8880);
                            TerrainLayer& layer = terrain->GetLayer(i);
                            bool isCurrentPaint = (m_TerrainPaintLayer == i);
                            if (isCurrentPaint) {
                                ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.2f, 0.5f, 0.85f, 0.8f));
                            }
                            char headerLabel[128];
                            snprintf(headerLabel, sizeof(headerLabel), "[L%d] %s###LayerHeader%d", i, layer.Name.c_str(), i);
                            if (ImGui::CollapsingHeader(headerLabel, isCurrentPaint ? ImGuiTreeNodeFlags_DefaultOpen : 0)) {
                                char nameBuf[64];
                                strncpy(nameBuf, layer.Name.c_str(), sizeof(nameBuf)-1);
                                nameBuf[sizeof(nameBuf)-1] = 0;
                                if (ImGui::InputText("Name", nameBuf, sizeof(nameBuf))) {
                                    layer.Name = nameBuf;
                                }

                                char albedoBuf[256];
                                strncpy(albedoBuf, layer.AlbedoPath.c_str(), sizeof(albedoBuf)-1);
                                albedoBuf[sizeof(albedoBuf)-1] = 0;
                                if (ImGui::InputText("Albedo Path", albedoBuf, sizeof(albedoBuf))) {
                                    terrain->SetLayerTexture(i, albedoBuf, layer.NormalPath);
                                }

                                char normalBuf[256];
                                strncpy(normalBuf, layer.NormalPath.c_str(), sizeof(normalBuf)-1);
                                normalBuf[sizeof(normalBuf)-1] = 0;
                                if (ImGui::InputText("Normal Path", normalBuf, sizeof(normalBuf))) {
                                    terrain->SetLayerTexture(i, layer.AlbedoPath, normalBuf);
                                }

                                ImGui::SliderFloat("Tiling Scale", &layer.Tiling, 1.0f, 64.0f, "%.1f");
                                ImGui::SliderFloat("Roughness", &layer.Roughness, 0.05f, 1.0f, "%.2f");
                                ImGui::ColorEdit3("Tint Color", &layer.TintColor.x);

                                if (ImGui::Button("Set as Active Paint Target", ImVec2(240.0f, 22.0f))) {
                                    m_TerrainPaintLayer = i;
                                    m_TerrainToolMode = 3;
                                    m_TerrainPaintMode = true;
                                    m_EditorMode = 1;
                                }
                            }
                            if (isCurrentPaint) {
                                ImGui::PopStyleColor();
                            }
                            ImGui::PopID();
                        }
                        if (scene && !scene->GetCurrentScenePath().empty()) {
                            const std::string paintPath = scene->GetCurrentScenePath() + ".terrainpaint";
                            if (ImGui::Button("Save Paint", ImVec2(125.0f, 25.0f))) {
                                ShowStatusMessage(terrain->SaveMaterialPaint(paintPath)
                                    ? "Saved terrain paint: " + paintPath : "Could not save terrain paint.");
                            }
                            ImGui::SameLine();
                            if (ImGui::Button("Load Paint", ImVec2(125.0f, 25.0f))) {
                                ShowStatusMessage(terrain->LoadMaterialPaint(paintPath)
                                    ? "Loaded terrain paint: " + paintPath : "No compatible terrain paint sidecar found.");
                            }
                        }
                    }

                    ImGui::Separator();
                    ImGui::TextDisabled("Procedural Landscape Presets:");
                    auto syncTerrainToScene = [&]() {
                        if (scene) {
                            TerrainSnapshot snap;
                            snap.HasData = true;
                            snap.HeightScale = terrain->GetHeightScale();
                            snap.Resolution = terrain->GetResolution();
                            snap.WorldSize = terrain->GetWorldWidth();
                            snap.Heights = terrain->GetHeightSamples();
                            scene->SetTerrainSnapshot(std::move(snap));
                        }
                    };
                    if (ImGui::Button(" Alpine Highlands (Peaks & Meadows) ", ImVec2(320.0f, 26.0f))) {
                        terrain->GenerateAlpineHighlands(1337);
                        syncTerrainToScene();
                        ShowStatusMessage("Generated Alpine Highlands Landscape!");
                    }
                    if (ImGui::Button(" Rolling Nordic Foothills ", ImVec2(320.0f, 26.0f))) {
                        terrain->GenerateRollingHills(42);
                        syncTerrainToScene();
                        ShowStatusMessage("Generated Rolling Nordic Foothills!");
                    }
                    if (ImGui::Button(" Volcanic Caldera Valley ", ImVec2(320.0f, 26.0f))) {
                        terrain->GenerateVolcanicValley(777);
                        syncTerrainToScene();
                        ShowStatusMessage("Generated Volcanic Caldera Valley!");
                    }
                    if (ImGui::Button(" Flat Plains (Clear Terrain Hills) ", ImVec2(320.0f, 26.0f))) {
                        terrain->Flatten(-0.45f);
                        syncTerrainToScene();
                        ShowStatusMessage("Flattened Landscape to Plains!");
                    }

                    ImGui::Separator();
                    Vec3 camPos = camera.GetPosition();
                    float sampledH = terrain->GetHeightAt(camPos.x, camPos.z);
                    Vec3 sampledN = terrain->GetNormalAt(camPos.x, camPos.z);
                    ImGui::Text("Camera Pos:  (%.1f, %.1f, %.1f)", camPos.x, camPos.y, camPos.z);
                    ImGui::Text("Ground Elevation at (X,Z):  %.2f m", sampledH);
                    ImGui::Text("Surface Normal:             (%.2f, %.2f, %.2f)", sampledN.x, sampledN.y, sampledN.z);
                }
}

void EditorLayer::DrawInspectorFoliageTab(Scene* scene, Renderer3D& renderer) {
                FoliageSystem* foliage = renderer.GetFoliageSystem();
                Terrain* terrain = renderer.GetTerrain();
                if (foliage) {
                    ImGui::TextColored(ImVec4(0.25f, 0.90f, 0.45f, 1.0f), ICON_FA_TREE " Foliage Mode");
                    ImGui::TextDisabled("Paint procedural vegetation or any custom 3D mesh across landscape");
                    ImGui::Separator();

                    if (ImGui::Checkbox("Enable Foliage Paint Mode (Viewport Brush)", &m_FoliagePaintMode)) {
                        m_EditorMode = m_FoliagePaintMode ? 2 : 0;
                    }

                    ImGui::Spacing();
                    // Source Selector
                    if (ImGui::RadioButton(ICON_FA_TREE " Procedural Vegetation", !m_FoliageUseCustomMesh)) {
                        m_FoliageUseCustomMesh = false;
                    }
                    ImGui::SameLine();
                    if (ImGui::RadioButton(ICON_FA_CUBE " Custom 3D Mesh / Asset", m_FoliageUseCustomMesh)) {
                        m_FoliageUseCustomMesh = true;
                    }

                    ImGui::Separator();

                    if (!m_FoliageUseCustomMesh) {
                        // --- Procedural Vegetation Mode ---
                        const char* foliageTypes[] = {
                            "Wild Grass Clumps (Type 0)",
                            "Forest Fern & Ivy (Type 1)",
                            "Colorful Wildflowers (Type 2)",
                            "Velvet Moss Patch (Type 3)",
                            "Pine Sapling / Tree (Type 4)",
                            "Tall Forest Pine Tree (Type 5)",
                            "Broadleaf Shade Oak Tree (Type 6)"
                        };
                        ImGui::SetNextItemWidth(280.0f);
                        ImGui::Combo("Foliage Type", &m_FoliageType, foliageTypes, IM_ARRAYSIZE(foliageTypes));
                    } else {
                        // --- Custom 3D Mesh Mode (Any Asset / Poly Haven) ---
                        ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), ICON_FA_BOX " Foliage Mesh Asset:");

                        // Drag & Drop Target Slot
                        std::string slotLabel = m_FoliageCustomMeshName.empty() ? "Drop Static Mesh Here" : (m_FoliageCustomMeshName + " (Active)");
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.22f, 0.35f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.32f, 0.50f, 1.0f));
                        ImGui::Button((ICON_FA_TREE " " + slotLabel + "##DropSlot").c_str(), ImVec2(280.0f, 32.0f));
                        ImGui::PopStyleColor(2);
                        if (ImGui::BeginDragDropTarget()) {
                            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("FOLIAGE_MESH_PATH")) {
                                const char* droppedPath = static_cast<const char*>(payload->Data);
                                m_FoliageCustomMeshPath = droppedPath;
                                m_FoliageCustomMeshName = std::filesystem::path(droppedPath).stem().string();
                                m_FoliageUseCustomMesh = true;
                                ShowStatusMessage("Assigned Foliage Mesh: " + m_FoliageCustomMeshName);
                            }
                            ImGui::EndDragDropTarget();
                        }
                        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Drag and drop any 3D asset (.obj, .gltf, .glb) from Content Browser or Poly Haven here!");

                        char meshPathBuf[260];
                        strncpy(meshPathBuf, m_FoliageCustomMeshPath.c_str(), sizeof(meshPathBuf) - 1);
                        meshPathBuf[sizeof(meshPathBuf) - 1] = '\0';
                        ImGui::SetNextItemWidth(280.0f);
                        if (ImGui::InputText("##CustomMeshPathInput", meshPathBuf, sizeof(meshPathBuf))) {
                            m_FoliageCustomMeshPath = meshPathBuf;
                            m_FoliageCustomMeshName = std::filesystem::path(meshPathBuf).stem().string();
                        }

                        // 1-Click Quick Nature & Prop Presets
                        ImGui::TextDisabled("1-Click Quick Presets (Poly Haven & Props):");
                        auto presetBtn = [&](const char* label, const char* name, const char* path, float baseScale) {
                            if (ImGui::SmallButton(label)) {
                                m_FoliageCustomMeshPath = path;
                                m_FoliageCustomMeshName = name;
                                m_FoliageCustomBaseScale = baseScale;
                                m_FoliageUseCustomMesh = true;
                                ShowStatusMessage("Selected Foliage Preset: " + std::string(name));
                            }
                            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Set '%s' as active foliage brush mesh", name);
                        };

                        presetBtn(ICON_FA_TREE " Island Tree", "Island Tree", "assets/models/polyhaven/island_tree_01/island_tree_01_1k.gltf", 1.0f);
                        ImGui::SameLine();
                        presetBtn(ICON_FA_TREE " Small Tree", "Small Tree", "assets/models/polyhaven/tree_small_02/tree_small_02_1k.gltf", 0.9f);
                        ImGui::SameLine();
                        presetBtn(ICON_FA_TREE " Fir Sapling", "Fir Sapling", "assets/models/polyhaven/fir_sapling/fir_sapling_1k.gltf", 1.0f);

                        presetBtn(ICON_FA_LEAF " Botany", "Botany Plant", "assets/models/polyhaven/anthurium_botany_01/anthurium_botany_01_1k.gltf", 0.8f);
                        ImGui::SameLine();
                        presetBtn("Dandelion", "Dandelion", "assets/models/polyhaven/dandelion_01/dandelion_01_1k.gltf", 0.6f);
                        ImGui::SameLine();
                        presetBtn("Celandine", "Celandine", "assets/models/polyhaven/celandine_01/celandine_01_1k.gltf", 0.7f);

                        presetBtn(ICON_FA_CUBE " Boulder", "Mossy Boulder", "assets/models/polyhaven/boulder_01/boulder_01_1k.gltf", 1.0f);
                        ImGui::SameLine();
                        presetBtn(ICON_FA_CUBE " Coast Rock", "Coast Rock", "assets/models/polyhaven/coast_land_rocks_03/coast_land_rocks_03_1k.gltf", 1.0f);
                        ImGui::SameLine();
                        presetBtn(ICON_FA_BOX " Barrel", "Wooden Barrel", "assets/models/polyhaven/Barrel_01/Barrel_01_1k.gltf", 1.0f);

                        presetBtn("Trunk", "Dead Trunk", "assets/models/polyhaven/dead_tree_trunk_02/dead_tree_trunk_02_1k.gltf", 1.0f);
                        ImGui::SameLine();
                        presetBtn("Stump", "Tree Stump", "assets/models/polyhaven/tree_stump_02/tree_stump_02_1k.gltf", 1.0f);
                        ImGui::SameLine();
                        presetBtn("Pillar", "Broken Pillar", "assets/models/broken_pillar.obj", 1.0f);

                        ImGui::SetNextItemWidth(280.0f);
                        ImGui::SliderFloat("Base Mesh Scale", &m_FoliageCustomBaseScale, 0.1f, 5.0f, "%.2fx");
                        ImGui::Checkbox("Random Yaw Rotation (0-360 deg)", &m_FoliageRandomYaw);

                        bool isTreeScan = (m_FoliageCustomMeshPath.find("island_tree") != std::string::npos ||
                                           m_FoliageCustomMeshPath.find("tree_small") != std::string::npos ||
                                           m_FoliageCustomMeshPath.find("coast_land_rocks") != std::string::npos);
                        if (isTreeScan) {
                            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.78f, 0.28f, 1.0f));
                            ImGui::TextWrapped(ICON_FA_INFO_CIRCLE " Raw 3D Scan (1.6M - 2M tris/tree). Best for 1-5 hero trees. For dense forests at 150+ FPS, use 'Procedural Plants -> Pine Tree'!");
                            ImGui::PopStyleColor();
                        }
                    }

                    ImGui::Separator();
                    ImGui::TextColored(ImVec4(0.35f, 0.70f, 1.0f, 1.0f), ICON_FA_PAINT_BRUSH " Brush Parameters");
                    ImGui::SetNextItemWidth(280.0f);
                    ImGui::SliderFloat("Brush Radius (m)", &m_FoliageBrushRadius, 0.5f, 30.0f, "%.1f m");
                    ImGui::SetNextItemWidth(280.0f);
                    ImGui::SliderInt("Density (Count/Stroke)", &m_FoliageBrushDensity, 1, 30);
                    ImGui::SetNextItemWidth(280.0f);
                    ImGui::SliderFloat("Min Scale", &m_FoliageMinScale, 0.2f, 3.0f, "%.2fx");
                    ImGui::SetNextItemWidth(280.0f);
                    ImGui::SliderFloat("Max Scale", &m_FoliageMaxScale, 0.5f, 5.0f, "%.2fx");
                    if (m_FoliageMinScale > m_FoliageMaxScale) m_FoliageMaxScale = m_FoliageMinScale;

                    ImGui::Separator();
                    ImGui::TextDisabled("Controls:");
                    ImGui::BulletText("Viewport: Hold LMB to paint foliage on terrain/ground.");
                    ImGui::BulletText("Hold Shift + LMB to erase foliage inside brush ring.");

                    ImGui::Separator();
                    ImGui::TextColored(ImVec4(0.95f, 0.85f, 0.35f, 1.0f), ICON_FA_MAGIC " Quick Actions");

                    if (m_FoliageUseCustomMesh) {
                        if (ImGui::Button((std::string(ICON_FA_MAGIC " Scatter 50 Instances Across Level (") + m_FoliageCustomMeshName + ")").c_str(), ImVec2(320.0f, 26.0f))) {
                            if (scene) {
                                float area = terrain ? terrain->GetWorldWidth() * 0.45f : 60.0f;
                                for (int i = 0; i < 50; ++i) {
                                    float rx = (static_cast<float>(rand()) / static_cast<float>(RAND_MAX) - 0.5f) * area * 2.0f;
                                    float rz = (static_cast<float>(rand()) / static_cast<float>(RAND_MAX) - 0.5f) * area * 2.0f;
                                    float ry = terrain ? terrain->GetHeightAt(rx, rz) : 0.0f;
                                    float scaleT = static_cast<float>(rand()) / static_cast<float>(RAND_MAX);
                                    float scale = m_FoliageCustomBaseScale * (m_FoliageMinScale + scaleT * (m_FoliageMaxScale - m_FoliageMinScale));
                                    float yaw = static_cast<float>(rand()) / static_cast<float>(RAND_MAX) * 360.0f;

                                    Entity e = scene->CreateEntity("Foliage_" + m_FoliageCustomMeshName + "_" + std::to_string(scene->GetEntities().size() + 1));
                                    e.GetTransform().Position = {rx, ry, rz};
                                    e.GetTransform().Rotation = {0.0f, yaw, 0.0f};
                                    e.GetTransform().Scale = {scale, scale, scale};
                                    MeshComponent mc(m_FoliageCustomMeshPath, m_FoliageCustomMaterial);
                                    mc.CastsShadow = false;
                                    e.AddMesh(mc);
                                    e.FitColliderToMesh();
                                }
                                ShowStatusMessage("Scattered 50 " + m_FoliageCustomMeshName + " instances across level!");
                            }
                        }

                        if (ImGui::Button((std::string(ICON_FA_MAGIC " Scatter 200 Instances Across Level (Dense)")).c_str(), ImVec2(320.0f, 26.0f))) {
                            if (scene) {
                                float area = terrain ? terrain->GetWorldWidth() * 0.45f : 75.0f;
                                for (int i = 0; i < 200; ++i) {
                                    float rx = (static_cast<float>(rand()) / static_cast<float>(RAND_MAX) - 0.5f) * area * 2.0f;
                                    float rz = (static_cast<float>(rand()) / static_cast<float>(RAND_MAX) - 0.5f) * area * 2.0f;
                                    float ry = terrain ? terrain->GetHeightAt(rx, rz) : 0.0f;
                                    float scaleT = static_cast<float>(rand()) / static_cast<float>(RAND_MAX);
                                    float scale = m_FoliageCustomBaseScale * (m_FoliageMinScale + scaleT * (m_FoliageMaxScale - m_FoliageMinScale));
                                    float yaw = static_cast<float>(rand()) / static_cast<float>(RAND_MAX) * 360.0f;

                                    Entity e = scene->CreateEntity("Foliage_" + m_FoliageCustomMeshName + "_" + std::to_string(scene->GetEntities().size() + 1));
                                    e.GetTransform().Position = {rx, ry, rz};
                                    e.GetTransform().Rotation = {0.0f, yaw, 0.0f};
                                    e.GetTransform().Scale = {scale, scale, scale};
                                    MeshComponent mc(m_FoliageCustomMeshPath, m_FoliageCustomMaterial);
                                    mc.CastsShadow = false;
                                    e.AddMesh(mc);
                                    e.FitColliderToMesh();
                                }
                                ShowStatusMessage("Scattered 200 " + m_FoliageCustomMeshName + " instances across level!");
                            }
                        }

                        if (ImGui::Button(ICON_FA_TRASH " Clear All Custom Mesh Foliage Instances", ImVec2(320.0f, 26.0f))) {
                            if (scene) {
                                std::vector<uint32_t> toDelete;
                                for (const auto& eRec : scene->GetEntities()) {
                                    if (eRec.Tag.Tag.rfind("Foliage_", 0) == 0) {
                                        toDelete.push_back(eRec.ID);
                                    }
                                }
                                for (uint32_t id : toDelete) {
                                    scene->DestroyEntity(Entity(id, scene));
                                }
                                ShowStatusMessage("Cleared " + std::to_string(toDelete.size()) + " custom foliage entities from scene!");
                            }
                        }
                    } else {
                        if (ImGui::Button(ICON_FA_MAGIC " Quick Scatter Meadow (1,000 Plants) ", ImVec2(320.0f, 26.0f))) {
                            foliage->QuickScatterMeadow(120.0f, 1000, terrain);
                            ShowStatusMessage("Scattered 1,000 Meadow plants across landscape!");
                        }

                        if (ImGui::Button(ICON_FA_TRASH " Clear All Painted Foliage ", ImVec2(320.0f, 26.0f))) {
                            foliage->ClearAllFoliage();
                            ShowStatusMessage("Cleared all foliage from scene!");
                        }

                        if (scene && !scene->GetCurrentScenePath().empty()) {
                            const std::string folPath = scene->GetCurrentScenePath() + ".foliage";
                            if (ImGui::Button(ICON_FA_SAVE " Save Foliage File", ImVec2(155.0f, 25.0f))) {
                                ShowStatusMessage(foliage->SaveFoliage(folPath)
                                    ? "Saved foliage: " + folPath : "Could not save foliage.");
                            }
                            ImGui::SameLine();
                            if (ImGui::Button(ICON_FA_FOLDER_OPEN " Load Foliage File", ImVec2(155.0f, 25.0f))) {
                                ShowStatusMessage(foliage->LoadFoliage(folPath)
                                    ? "Loaded foliage: " + folPath : "No .foliage file found.");
                            }
                        }
                    }

                    ImGui::Separator();
                    int customFoliageCount = 0;
                    if (scene) {
                        for (const auto& e : scene->GetEntities()) {
                            if (e.Tag.Tag.rfind("Foliage_", 0) == 0) customFoliageCount++;
                        }
                    }
                    ImGui::Text(ICON_FA_CUBE " Custom Mesh Instances in Scene: %d", customFoliageCount);
                    ImGui::Text(ICON_FA_TREE " Procedural Foliage Instances:   %d", foliage->GetInstanceCount());
                    ImGui::Text(ICON_FA_BOLT " Procedural Triangles:           %d", foliage->GetVertexCount() / 3);
                }
}

void EditorLayer::DrawInspectorAnimationTab(Renderer3D& renderer) {
                AnimationController* anim = renderer.GetAnimationController();
                if (anim) {
                    ImGui::TextColored(ImVec4(0.85f, 0.45f, 0.95f, 1.0f), "Animation Controller");
                    ImGui::Separator();

                    const auto& clips = anim->GetClips();
                    const std::string& curClip = anim->GetCurrentClipName();

                    if (ImGui::BeginCombo("Active Clip", curClip.c_str())) {
                        for (const auto& c : clips) {
                            bool isSel = (c->Name == curClip);
                            if (ImGui::Selectable(c->Name.c_str(), isSel)) {
                                anim->Play(c->Name, 0.25f);
                            }
                            if (isSel) ImGui::SetItemDefaultFocus();
                        }
                        ImGui::EndCombo();
                    }

                    bool playing = anim->IsPlaying();
                    if (ImGui::Button(playing ? " || Pause " : " > Play ", ImVec2(100.0f, 26.0f))) {
                        anim->SetPlaying(!playing);
                    }
                    ImGui::SameLine();
                    float speed = anim->GetPlaybackSpeed();
                    if (ImGui::SliderFloat("Speed", &speed, 0.1f, 3.0f, "%.2fx")) {
                        anim->SetPlaybackSpeed(speed);
                    }

                    float curTime = anim->GetTime();
                    AnimationClip* activeClipObj = anim->GetClip(curClip);
                    float duration = activeClipObj ? activeClipObj->Duration : 1.0f;
                    if (ImGui::SliderFloat("Timeline", &curTime, 0.0f, duration, "%.2f s")) {
                        anim->SetTime(curTime);
                    }

                    ImGui::Separator();
                    ImGui::TextDisabled("17-Bone Humanoid Skeletal Tree:");
                    const Skeleton& skel = anim->GetSkeleton();
                    for (const auto& bone : skel.Bones) {
                        std::string indent(bone.ParentID < 0 ? 0 : 2, ' ');
                        ImGui::Text("%s- [%d] %s (Parent: %d)", indent.c_str(), bone.ID, bone.Name.c_str(), bone.ParentID);
                    }
                }
}

void EditorLayer::DrawLeftSidebarContent(Scene* scene, Renderer3D& renderer, Camera3D& camera, float deltaTime, AudioEngine* audio) {
    (void)deltaTime;
    if (ImGui::BeginTabBar("HelaLeftTabs", ImGuiTabBarFlags_FittingPolicyScroll | ImGuiTabBarFlags_TabListPopupButton)) {
        ImGuiTabItemFlags detailsTabFlags = (m_RequestLeftSidebarTab == 0) ? ImGuiTabItemFlags_SetSelected : 0;
        if (ImGui::BeginTabItem(ICON_FA_SLIDERS_H " Details", nullptr, detailsTabFlags)) {
            DrawInspectorDetailsTab(scene, renderer, camera, audio);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(ICON_FA_SUN " World Settings")) {
            DrawInspectorWorldSettingsTab(scene, renderer, camera);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(ICON_FA_VOLUME_UP " Audio")) {
            DrawInspectorAudioTab(audio);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(ICON_FA_MAGIC " VFX & Spells")) {
            DrawInspectorVFXTab(renderer, camera, audio);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(ICON_FA_USER " Hero & Combat")) {
            DrawInspectorHeroTab(scene, renderer, camera);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(ICON_FA_CUBES " Physics")) {
            DrawInspectorPhysicsTab(scene, renderer, camera);
            ImGui::EndTabItem();
        }
        ImGuiTabItemFlags landscapeTabFlags = (m_RequestLeftSidebarTab == 1) ? ImGuiTabItemFlags_SetSelected : 0;
        if (ImGui::BeginTabItem(ICON_FA_MOUNTAIN " Landscape", nullptr, landscapeTabFlags)) {
            DrawInspectorLandscapeTab(scene, renderer, camera);
            ImGui::EndTabItem();
        }
        ImGuiTabItemFlags foliageTabFlags = (m_RequestLeftSidebarTab == 2) ? ImGuiTabItemFlags_SetSelected : 0;
        if (ImGui::BeginTabItem(ICON_FA_TREE " Foliage", nullptr, foliageTabFlags)) {
            DrawInspectorFoliageTab(scene, renderer);
            ImGui::EndTabItem();
        }
        ImGuiTabItemFlags animTabFlags = (m_RequestLeftSidebarTab == 4) ? ImGuiTabItemFlags_SetSelected : 0;
        if (ImGui::BeginTabItem(ICON_FA_USER " Animation", nullptr, animTabFlags)) {
            DrawInspectorAnimationTab(renderer);
            ImGui::EndTabItem();
        }
        m_RequestLeftSidebarTab = -1;
        ImGui::EndTabBar();
    }
}

} // namespace Hela