#include "EditorLayer.h"
#include "../Audio/AudioEngine.h"
#include "../Scene/Scene.h"
#include "../Scene/SceneSerializer.h"
#include "../Renderer/Model.h"
#include <imgui.h>
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_opengl3.h>
#include <GLFW/glfw3.h>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <filesystem>

namespace Hela {

void EditorLayer::ApplyUnrealEngineTheme() {
    ImGuiStyle& style = ImGui::GetStyle();
    ImVec4* colors = style.Colors;

    // Unreal Engine 5 Iconic Dark Charcoal & Electric Blue Palette
    colors[ImGuiCol_Text]                  = ImVec4(0.92f, 0.92f, 0.94f, 1.00f);
    colors[ImGuiCol_TextDisabled]          = ImVec4(0.48f, 0.48f, 0.52f, 1.00f);
    colors[ImGuiCol_WindowBg]              = ImVec4(0.12f, 0.12f, 0.13f, 0.94f);
    colors[ImGuiCol_ChildBg]               = ImVec4(0.10f, 0.10f, 0.11f, 1.00f);
    colors[ImGuiCol_PopupBg]               = ImVec4(0.14f, 0.14f, 0.16f, 0.98f);
    colors[ImGuiCol_Border]                = ImVec4(0.22f, 0.22f, 0.25f, 0.85f);
    colors[ImGuiCol_BorderShadow]          = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_FrameBg]               = ImVec4(0.16f, 0.16f, 0.18f, 1.00f);
    colors[ImGuiCol_FrameBgHovered]        = ImVec4(0.22f, 0.23f, 0.26f, 1.00f);
    colors[ImGuiCol_FrameBgActive]         = ImVec4(0.26f, 0.27f, 0.31f, 1.00f);
    colors[ImGuiCol_TitleBg]               = ImVec4(0.10f, 0.10f, 0.11f, 1.00f);
    colors[ImGuiCol_TitleBgActive]         = ImVec4(0.14f, 0.14f, 0.16f, 1.00f);
    colors[ImGuiCol_TitleBgCollapsed]      = ImVec4(0.08f, 0.08f, 0.09f, 0.75f);
    colors[ImGuiCol_MenuBarBg]             = ImVec4(0.13f, 0.13f, 0.14f, 1.00f);
    colors[ImGuiCol_ScrollbarBg]           = ImVec4(0.10f, 0.10f, 0.11f, 0.60f);
    colors[ImGuiCol_ScrollbarGrab]         = ImVec4(0.25f, 0.26f, 0.29f, 1.00f);
    colors[ImGuiCol_ScrollbarGrabHovered]  = ImVec4(0.32f, 0.34f, 0.38f, 1.00f);
    colors[ImGuiCol_ScrollbarGrabActive]   = ImVec4(0.40f, 0.42f, 0.48f, 1.00f);
    colors[ImGuiCol_CheckMark]             = ImVec4(0.12f, 0.58f, 0.95f, 1.00f);
    colors[ImGuiCol_SliderGrab]            = ImVec4(0.14f, 0.56f, 0.92f, 1.00f);
    colors[ImGuiCol_SliderGrabActive]      = ImVec4(0.20f, 0.65f, 1.00f, 1.00f);
    colors[ImGuiCol_Button]                = ImVec4(0.18f, 0.19f, 0.22f, 1.00f);
    colors[ImGuiCol_ButtonHovered]         = ImVec4(0.12f, 0.52f, 0.88f, 0.90f);
    colors[ImGuiCol_ButtonActive]          = ImVec4(0.09f, 0.42f, 0.75f, 1.00f);
    colors[ImGuiCol_Header]                = ImVec4(0.18f, 0.20f, 0.24f, 1.00f);
    colors[ImGuiCol_HeaderHovered]         = ImVec4(0.12f, 0.52f, 0.88f, 0.80f);
    colors[ImGuiCol_HeaderActive]          = ImVec4(0.09f, 0.44f, 0.78f, 1.00f);
    colors[ImGuiCol_Separator]             = ImVec4(0.22f, 0.22f, 0.25f, 0.90f);
    colors[ImGuiCol_SeparatorHovered]      = ImVec4(0.16f, 0.55f, 0.92f, 0.78f);
    colors[ImGuiCol_SeparatorActive]       = ImVec4(0.18f, 0.60f, 0.98f, 1.00f);
    colors[ImGuiCol_ResizeGrip]            = ImVec4(0.20f, 0.20f, 0.22f, 0.25f);
    colors[ImGuiCol_ResizeGripHovered]     = ImVec4(0.14f, 0.56f, 0.92f, 0.67f);
    colors[ImGuiCol_ResizeGripActive]      = ImVec4(0.18f, 0.62f, 1.00f, 0.95f);
    colors[ImGuiCol_Tab]                   = ImVec4(0.14f, 0.14f, 0.16f, 1.00f);
    colors[ImGuiCol_TabHovered]            = ImVec4(0.18f, 0.52f, 0.85f, 0.80f);
    colors[ImGuiCol_TabActive]             = ImVec4(0.10f, 0.46f, 0.80f, 1.00f);
    colors[ImGuiCol_TabUnfocused]          = ImVec4(0.11f, 0.11f, 0.12f, 1.00f);
    colors[ImGuiCol_TabUnfocusedActive]    = ImVec4(0.14f, 0.15f, 0.18f, 1.00f);

    // Modern Sleek Geometry & Padded Controls
    style.WindowRounding    = 6.0f;
    style.ChildRounding     = 5.0f;
    style.FrameRounding     = 4.0f;
    style.PopupRounding     = 5.0f;
    style.ScrollbarRounding = 6.0f;
    style.GrabRounding      = 4.0f;
    style.TabRounding       = 4.0f;

    style.WindowBorderSize  = 1.0f;
    style.FrameBorderSize   = 1.0f;
    style.PopupBorderSize   = 1.0f;

    style.WindowPadding     = ImVec2(10.0f, 10.0f);
    style.FramePadding      = ImVec2(8.0f, 5.0f);
    style.ItemSpacing       = ImVec2(8.0f, 6.0f);
    style.ItemInnerSpacing  = ImVec2(6.0f, 4.0f);
}

bool EditorLayer::Initialize(GLFWwindow* window) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    ApplyUnrealEngineTheme();

    if (!ImGui_ImplGlfw_InitForOpenGL(window, true)) {
        std::cerr << "[HELA ERROR] Failed to initialize ImGui GLFW backend!" << std::endl;
        return false;
    }

    if (!ImGui_ImplOpenGL3_Init("#version 330")) {
        std::cerr << "[HELA ERROR] Failed to initialize ImGui OpenGL3 backend!" << std::endl;
        return false;
    }

    std::cout << "[HELA OK] Unreal-Style Dark Theme Engine Editor (HELA Studio v1.0) Initialized!" << std::endl;
    return true;
}

void EditorLayer::BeginFrame() {
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
}

void EditorLayer::DrawMainMenuBar(Renderer3D& renderer, Camera3D& camera, Scene* scene) {
    if (ImGui::BeginMainMenuBar()) {
        // Engine Branding
        ImGui::TextColored(ImVec4(0.15f, 0.75f, 1.0f, 1.0f), " HELA STUDIO ");
        ImGui::TextDisabled("v1.0");
        ImGui::Separator();

        if (ImGui::BeginMenu("File")) {
            if (ImGui::MenuItem("📄 New Empty Scene (Sandbox Grid)", "Ctrl+N")) {
                if (scene) {
                    scene->CreateEmptySandboxScene();
                    m_SelectedEntityID = 3;
                    ShowStatusMessage("Created New Empty Sandbox Scene!");
                }
            }
            if (ImGui::MenuItem("🏛️ Load Benchmark Courtyard")) {
                if (scene) {
                    scene->CreateDefaultCourtyardScene();
                    m_SelectedEntityID = 4;
                    ShowStatusMessage("Loaded Benchmark Courtyard Scene!");
                }
            }
            if (ImGui::MenuItem("🗿 Load Monolith Sanctuary")) {
                if (scene) {
                    scene->CreateMonolithSanctuaryScene();
                    m_SelectedEntityID = 6;
                    ShowStatusMessage("Loaded Monolith Sanctuary Scene!");
                }
            }
            ImGui::Separator();
            if (ImGui::MenuItem("💾 Save Scene", "Ctrl+S")) {
                if (scene) {
                    SceneSerializer::Save(scene->GetCurrentScenePath(), *scene);
                    ShowStatusMessage("Saved Level: " + scene->GetCurrentScenePath());
                }
            }
            if (ImGui::MenuItem("📁 Save Scene As...")) {
                m_ShowSceneDialog = true;
            }
            if (ImGui::MenuItem("📂 Open Scene Browser...", "Ctrl+O")) {
                m_ShowSceneDialog = true;
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Exit Editor", "Alt+F4")) {}
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Camera")) {
            if (ImGui::MenuItem("Third-Person Over-the-Shoulder", "V", camera.IsThirdPerson())) {
                if (!camera.IsThirdPerson()) camera.ToggleViewMode();
            }
            if (ImGui::MenuItem("Spectator Fly Mode", "F", camera.IsFlyMode())) {
                camera.ToggleFlyMode();
            }
            ImGui::EndMenu();
        }

        // =====================================================================
        // Centered Play / Pause / Stop Toolbar (Unreal Engine 5 Style)
        // =====================================================================
        ImGui::Separator();
        if (scene) {
            bool isPlaying = scene->IsPlaying();
            bool isPaused = (scene->GetState() == SceneState::Pause);

            // Green Play Button
            if (isPlaying) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.10f, 0.40f, 0.20f, 1.0f));
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.15f, 0.72f, 0.35f, 1.0f));
            }
            if (ImGui::Button(isPlaying ? " PLAYING " : " ▶ PLAY ")) {
                scene->SetState(SceneState::Play);
                camera.SetFlyMode(false);
                m_Visible = false; // Launch straight into game mode!
            }
            ImGui::PopStyleColor();
            ImGui::SameLine();

            // Amber Pause Button
            if (isPaused) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.65f, 0.52f, 0.10f, 1.0f));
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.35f, 0.32f, 0.15f, 1.0f));
            }
            if (ImGui::Button(" ⏸ PAUSE ")) {
                scene->SetState(isPaused ? SceneState::Play : SceneState::Pause);
            }
            ImGui::PopStyleColor();
            ImGui::SameLine();

            // Red Stop Button
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.72f, 0.20f, 0.20f, 1.0f));
            if (ImGui::Button(" ⏹ STOP ")) {
                scene->SetState(SceneState::Edit);
                camera.SetFlyMode(true);
            }
            ImGui::PopStyleColor();
            ImGui::SameLine();

            if (isPlaying) {
                ImGui::TextColored(ImVec4(0.25f, 0.95f, 0.45f, 1.0f), "[GAMEPLAY ACTIVE]");
            } else if (isPaused) {
                ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.25f, 1.0f), "[PAUSED]");
            } else {
                ImGui::TextColored(ImVec4(0.35f, 0.75f, 1.0f, 1.0f), "[EDIT MODE]");
            }
        }
        ImGui::Separator();

        // Quick Top Toolbar Buttons
        if (ImGui::Button(" 🌅 Dawn ")) renderer.AdjustTime(6.75f - renderer.GetTimeOfDay());
        ImGui::SameLine();
        if (ImGui::Button(" ☀️ Noon ")) renderer.AdjustTime(12.0f - renderer.GetTimeOfDay());
        ImGui::SameLine();
        if (ImGui::Button(" 🌇 Sunset ")) renderer.AdjustTime(17.5f - renderer.GetTimeOfDay());
        ImGui::SameLine();
        if (ImGui::Button(" 🌌 Night ")) renderer.AdjustTime(24.0f - renderer.GetTimeOfDay());

        // Right side info & Close Studio button
        float rightPadding = 380.0f;
        ImGui::SetCursorPosX(ImGui::GetWindowWidth() - rightPadding);
        ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.28f, 1.0f), "%s", renderer.GetTimeString().c_str());

        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.48f, 0.85f, 0.90f));
        if (ImGui::Button(" ✕ Resume Game [Tab] ")) {
            m_Visible = false;
            if (scene) scene->SetState(SceneState::Play);
            camera.SetFlyMode(false);
        }
        ImGui::PopStyleColor();

        ImGui::EndMainMenuBar();
    }
}

void EditorLayer::DrawLeftSidebar(Scene* scene, float deltaTime) {
    ImGuiIO& io = ImGui::GetIO();
    float topBarH = 26.0f;
    float botBarH = 26.0f;
    float width = 310.0f;

    ImGui::SetNextWindowPos(ImVec2(0.0f, topBarH));
    ImGui::SetNextWindowSize(ImVec2(width, io.DisplaySize.y - topBarH - botBarH));

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar |
                            ImGuiWindowFlags_NoBringToFrontOnFocus;

    if (ImGui::Begin("##LeftSidebar", nullptr, flags)) {
        if (ImGui::BeginTabBar("LeftTabs")) {
            if (ImGui::BeginTabItem("📁 Outliner")) {
                // Active Level Display
                std::string curPath = scene ? scene->GetCurrentScenePath() : "assets/scenes/courtyard_benchmark.hela";
                std::filesystem::path p(curPath);
                std::string sceneFileName = p.filename().string();
                ImGui::TextColored(ImVec4(0.2f, 0.85f, 1.0f, 1.0f), "Level: %s", sceneFileName.c_str());
                ImGui::SameLine(225.0f);
                if (ImGui::SmallButton("📂 Switch")) {
                    m_ShowSceneDialog = true;
                }
                ImGui::Separator();

                // Search Input
                ImGui::InputTextWithHint("##entitysearch", "Search Actors...", m_EntitySearchFilter, sizeof(m_EntitySearchFilter));
                ImGui::Separator();

                // Entity Action Buttons
                if (scene) {
                    if (ImGui::Button(" + Actor ", ImVec2(66, 24))) {
                        Entity newActor = scene->CreateEntity("New Actor " + std::to_string(scene->GetEntities().size() + 1));
                        newActor.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::RelicCyberGold, true, 1.0f));
                        newActor.GetTransform().Position = {0.0f, 1.5f, 0.0f};
                        m_SelectedEntityID = newActor.GetID();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button(" + Light ", ImVec2(66, 24))) {
                        Entity newLight = scene->CreateEntity("Point Light " + std::to_string(scene->GetEntities().size() + 1));
                        newLight.AddPointLight(PointLightComponent({1.0f, 0.8f, 0.4f}, 2.5f, 10.0f, false));
                        newLight.GetTransform().Position = {0.0f, 2.0f, 0.0f};
                        m_SelectedEntityID = newLight.GetID();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button(" + 3D OBJ ", ImVec2(76, 24))) {
                        Entity newModel = scene->CreateEntity("3D Model " + std::to_string(scene->GetEntities().size() + 1));
                        newModel.AddMesh(MeshComponent("assets/models/arcane_blade.obj", PBRMaterialType::RelicCyberGold));
                        newModel.GetTransform().Position = {0.0f, 1.0f, 0.0f};
                        m_SelectedEntityID = newModel.GetID();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button(" 🗑 Del ", ImVec2(56, 24))) {
                        if (m_SelectedEntityID != 0) {
                            scene->DestroyEntity(Entity(m_SelectedEntityID, scene));
                            m_SelectedEntityID = 0;
                        }
                    }
                    ImGui::Separator();

                    ImGui::BeginChild("EntityTreeScroll", ImVec2(0, 0), false);
                    std::string filterLower = m_EntitySearchFilter;
                    std::transform(filterLower.begin(), filterLower.end(), filterLower.begin(), ::tolower);

                    for (const auto& entity : scene->GetEntities()) {
                        if (!filterLower.empty()) {
                            std::string tagLower = entity.Tag.Tag;
                            std::transform(tagLower.begin(), tagLower.end(), tagLower.begin(), ::tolower);
                            if (tagLower.find(filterLower) == std::string::npos) continue;
                        }

                        const char* icon = "📦 ";
                        if (entity.HasMesh && entity.Mesh.Shape == MeshShape::CustomModel) icon = "🗿 ";
                        else if (entity.HasPointLight && entity.HasMesh) icon = "🔥 ";
                        else if (entity.HasPointLight) icon = "💡 ";
                        else if (entity.HasMesh && entity.Mesh.Shape == MeshShape::Cylinder) icon = "🏛️ ";
                        else if (entity.HasInteractive) icon = "💎 ";

                        std::string label = std::string(icon) + entity.Tag.Tag + "##" + std::to_string(entity.ID);
                        bool isSelected = (m_SelectedEntityID == entity.ID);

                        if (ImGui::Selectable(label.c_str(), isSelected)) {
                            m_SelectedEntityID = entity.ID;
                        }
                    }
                    ImGui::EndChild();
                }
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("⚡ Diagnostics")) {
                m_AverageFPS = (deltaTime > 0.0f) ? (1.0f / deltaTime) : 60.0f;
                m_FrameTimeHistory[m_FrameTimeIndex] = deltaTime * 1000.0f;
                m_FrameTimeIndex = (m_FrameTimeIndex + 1) % 60;

                ImGui::TextColored(ImVec4(0.2f, 0.95f, 0.35f, 1.0f), "Framerate: %.1f FPS", m_AverageFPS);
                ImGui::Text("Frame Time: %.2f ms", deltaTime * 1000.0f);
                ImGui::PlotLines("##frametime", m_FrameTimeHistory, 60, m_FrameTimeIndex, nullptr, 0.0f, 33.3f, ImVec2(275, 45));

                ImGui::Separator();
                ImGui::TextColored(ImVec4(0.3f, 0.75f, 1.0f, 1.0f), "Linear Memory Arena");
                ImGui::Text("Size: 16.0 MB (SIMD 64B)");
                ImGui::Text("Deallocation: 0.00 ms (O(1))");
                ImGui::ProgressBar(0.18f, ImVec2(275, 14), "18% Utilized");

                ImGui::Separator();
                ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.2f, 1.0f), "Render Pipeline");
                ImGui::Text("Active Entities: %zu", scene ? scene->GetEntities().size() : 0);
                ImGui::Text("Shadow Buffer: 2048x2048 PCF");
                ImGui::Text("Anti-Aliasing: 4x Hardware MSAA");
                ImGui::Text("GPU Particles: 1,000 Active");
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::End();
}

void EditorLayer::DrawRightSidebar(Scene* scene, Renderer3D& renderer, Camera3D& camera, AudioEngine* audio) {
    ImGuiIO& io = ImGui::GetIO();
    float topBarH = 26.0f;
    float botBarH = 26.0f;
    float width = 340.0f;

    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - width, topBarH));
    ImGui::SetNextWindowSize(ImVec2(width, io.DisplaySize.y - topBarH - botBarH));

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar |
                            ImGuiWindowFlags_NoBringToFrontOnFocus;

    if (ImGui::Begin("##RightSidebar", nullptr, flags)) {
        if (ImGui::BeginTabBar("RightTabs")) {
            if (ImGui::BeginTabItem("⚙️ Details")) {
                EntityRecord* selected = nullptr;
                if (scene && m_SelectedEntityID != 0) {
                    for (auto& rec : scene->GetEntities()) {
                        if (rec.ID == m_SelectedEntityID) {
                            selected = &rec;
                            break;
                        }
                    }
                }

                if (selected) {
                    ImGui::TextColored(ImVec4(0.35f, 0.8f, 1.0f, 1.0f), "%s", selected->Tag.Tag.c_str());
                    ImGui::TextDisabled("Entity ID: %u", selected->ID);
                    ImGui::Separator();

                    // Tag Name & Active
                    static char nameBuf[128];
                    strncpy(nameBuf, selected->Tag.Tag.c_str(), sizeof(nameBuf) - 1);
                    nameBuf[sizeof(nameBuf) - 1] = '\0';
                    if (ImGui::InputText("Actor Name", nameBuf, sizeof(nameBuf))) {
                        selected->Tag.Tag = nameBuf;
                    }
                    ImGui::Checkbox("Active / Visible", &selected->Tag.Active);
                    ImGui::Separator();

                    // Transform
                    if (ImGui::CollapsingHeader("Transform Component", ImGuiTreeNodeFlags_DefaultOpen)) {
                        ImGui::TextDisabled("Viewport Gizmo Mode:");
                        if (ImGui::RadioButton("✥ Move (W)", m_Gizmo.GetOperation() == GizmoOperation::Translate))
                            m_Gizmo.SetOperation(GizmoOperation::Translate);
                        ImGui::SameLine();
                        if (ImGui::RadioButton("↻ Rotate (E)", m_Gizmo.GetOperation() == GizmoOperation::Rotate))
                            m_Gizmo.SetOperation(GizmoOperation::Rotate);
                        ImGui::SameLine();
                        if (ImGui::RadioButton("⤢ Scale (R)", m_Gizmo.GetOperation() == GizmoOperation::Scale))
                            m_Gizmo.SetOperation(GizmoOperation::Scale);

                        bool snap = m_Gizmo.IsSnapEnabled();
                        if (ImGui::Checkbox("🧲 Grid Snapping", &snap)) {
                            m_Gizmo.SetSnapEnabled(snap);
                        }
                        ImGui::Separator();

                        ImGui::DragFloat3("Position", &selected->Transform.Position.x, 0.05f);
                        ImGui::DragFloat3("Rotation", &selected->Transform.Rotation.x, 1.0f);
                        ImGui::DragFloat3("Scale", &selected->Transform.Scale.x, 0.05f, 0.01f, 100.0f);
                    }

                    // Mesh Component
                    if (selected->HasMesh) {
                        if (ImGui::CollapsingHeader("Mesh & PBR Material", ImGuiTreeNodeFlags_DefaultOpen)) {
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
                                }

                                ImGui::TextDisabled("Quick 3D Presets:");
                                if (ImGui::Button("🗡️ Blade", ImVec2(75, 22))) selected->Mesh.ModelPath = "assets/models/arcane_blade.obj";
                                ImGui::SameLine();
                                if (ImGui::Button("🏛️ Obelisk", ImVec2(85, 22))) selected->Mesh.ModelPath = "assets/models/crystal_obelisk.obj";
                                ImGui::SameLine();
                                if (ImGui::Button("🏺 Urn", ImVec2(75, 22))) selected->Mesh.ModelPath = "assets/models/ancient_urn.obj";

                                auto model = ModelManager::GetOrLoadModel(selected->Mesh.ModelPath);
                                if (model && model->IsLoaded()) {
                                    ImGui::TextColored(ImVec4(0.2f, 0.95f, 0.4f, 1.0f), "OBJ: %zu Tris, %zu Verts",
                                                       model->GetTriangleCount(), model->GetVertexCount());
                                } else {
                                    ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "Model file not found!");
                                }
                                ImGui::Separator();
                            }

                            const char* mats[] = { "Cobblestone Floor", "Cyber-Gold Relic", "Marble Pillar", "Teak Wood" };
                            int curMat = static_cast<int>(selected->Mesh.MaterialType);
                            if (ImGui::Combo("PBR Material", &curMat, mats, IM_ARRAYSIZE(mats))) {
                                selected->Mesh.MaterialType = static_cast<PBRMaterialType>(curMat);
                            }

                            ImGui::SliderFloat("Emissive Glow", &selected->Mesh.Emissive, 0.0f, 10.0f);
                            ImGui::Checkbox("Triplanar Mapping", &selected->Mesh.UseTriplanar);
                            if (selected->Mesh.UseTriplanar) {
                                ImGui::SliderFloat("Triplanar UV Scale", &selected->Mesh.TriplanarScale, 0.1f, 3.0f);
                            }
                        }
                    } else {
                        if (ImGui::Button("+ Add Mesh Component", ImVec2(-1, 24))) {
                            selected->Mesh = MeshComponent(MeshShape::Cube, PBRMaterialType::RelicCyberGold);
                            selected->HasMesh = true;
                        }
                    }

                    // Point Light Component
                    if (selected->HasPointLight) {
                        if (ImGui::CollapsingHeader("Point Light Component", ImGuiTreeNodeFlags_DefaultOpen)) {
                            ImGui::ColorEdit3("Color", &selected->PointLight.Color.x);
                            ImGui::SliderFloat("Intensity", &selected->PointLight.Intensity, 0.0f, 10.0f);
                            ImGui::SliderFloat("Radius", &selected->PointLight.Radius, 1.0f, 30.0f);
                            ImGui::Checkbox("Harmonic Flicker", &selected->PointLight.Flickers);
                        }
                    } else {
                        if (ImGui::Button("+ Add Point Light Component", ImVec2(-1, 24))) {
                            selected->PointLight = PointLightComponent({1.0f, 0.8f, 0.4f}, 2.0f, 10.0f, false);
                            selected->HasPointLight = true;
                        }
                    }

                    // Interactive Component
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
                            }
                        }
                    }
                } else {
                    ImGui::TextDisabled("Select an Actor in the Outliner to view and edit its components.");
                }
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("☀️ Atmosphere")) {
                ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "Celestial Atmosphere");
                ImGui::Separator();

                float tod = renderer.GetTimeOfDay();
                if (ImGui::SliderFloat("Time of Day", &tod, 0.0f, 24.0f, "%.2f Hours")) {
                    renderer.AdjustTime(tod - renderer.GetTimeOfDay());
                }
                bool paused = renderer.IsTimePaused();
                if (ImGui::Checkbox("Pause Time Progression", &paused)) {
                    renderer.ToggleTimeProgression();
                }

                ImGui::Separator();
                ImGui::SliderFloat("Wind Strength", &m_CustomWindStrength, 0.0f, 3.0f);
                ImGui::SliderFloat("God Ray Density", &m_CustomGodRayDensity, 0.01f, 0.20f);
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("🔊 Audio")) {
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
                ImGui::EndTabItem();
            }

            if (ImGui::BeginTabItem("⚡ Spells & VFX")) {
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
                    if (ImGui::Button(" 🚀 Cast Test Arcane Bolt ", ImVec2(275, 28))) {
                        renderer.CastSpell(camera, audio);
                    }
                    if (ImGui::Button(" 🗑 Clear Active Projectiles ", ImVec2(275, 24))) {
                        spells->ClearAllProjectiles();
                    }
                }
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::End();
}

void EditorLayer::DrawBottomStatusBar(Scene* scene, float deltaTime) {
    ImGuiIO& io = ImGui::GetIO();
    float botBarH = 26.0f;

    ImGui::SetNextWindowPos(ImVec2(0.0f, io.DisplaySize.y - botBarH));
    ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x, botBarH));

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar |
                            ImGuiWindowFlags_NoScrollbar;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 4.0f));
    if (ImGui::Begin("##BottomStatusBar", nullptr, flags)) {
        ImGui::TextColored(ImVec4(0.15f, 0.75f, 1.0f, 1.0f), "HELA STUDIO");
        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        ImGui::Text("Actors: %zu", scene ? scene->GetEntities().size() : 0);
        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.25f, 0.95f, 0.45f, 1.0f), "%.1f FPS", m_AverageFPS);
        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        ImGui::Text("Arena: 16 MB SIMD 64B (Zero GC)");

        float rightPadding = 260.0f;
        ImGui::SetCursorPosX(io.DisplaySize.x - rightPadding);
        ImGui::TextDisabled("HELA Engine // Directed by Risindu");
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

void EditorLayer::DrawHUD(Renderer3D& renderer, const Camera3D& camera, Scene* scene) {
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* drawList = ImGui::GetForegroundDrawList();

    // When In Studio Edit Mode (m_Visible == true):
    if (m_Visible) {
        float pillW = 320.0f;
        float pillH = 28.0f;
        float pillX = (io.DisplaySize.x - pillW) * 0.5f;
        float pillY = 36.0f;

        drawList->AddRectFilled(ImVec2(pillX, pillY), ImVec2(pillX + pillW, pillY + pillH),
                                IM_COL32(14, 18, 24, 210), 6.0f);
        drawList->AddRect(ImVec2(pillX, pillY), ImVec2(pillX + pillW, pillY + pillH),
                          IM_COL32(40, 160, 220, 180), 6.0f, 0, 1.0f);
        drawList->AddText(ImVec2(pillX + 18.0f, pillY + 6.0f),
                          IM_COL32(200, 235, 255, 240), "STUDIO MODE // PRESS [TAB] TO RESUME");
        return;
    }

    // When In Pure Game Mode (m_Visible == false):
    // 1. Subtle, elegant hint at top-left
    drawList->AddText(ImVec2(16.0f, 14.0f), IM_COL32(255, 255, 255, 140),
                      "[Tab] HELA Studio  *  [LMB / Q] Cast Spell  *  [R] Cycle Element  *  [V] Camera");

    // 2. Dynamic Recoil Reticle with Arcane Element Color
    SpellSystem* spells = renderer.GetSpellSystem();
    float recoil = spells ? spells->GetRecoilIntensity() : 0.0f;
    Vec4 elemCol = spells ? spells->GetElementColor(spells->GetElement()) : Vec4(0.2f, 0.9f, 1.0f, 1.0f);
    ImU32 reticleCol = IM_COL32(
        static_cast<int>(elemCol.x * 255),
        static_cast<int>(elemCol.y * 255),
        static_cast<int>(elemCol.z * 255),
        static_cast<int>(180 + recoil * 75)
    );

    ImVec2 center = ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);
    float reticleBaseR = 7.0f + recoil * 15.0f;

    // Center dot & dynamic expansion ring
    drawList->AddCircleFilled(center, 2.5f, reticleCol);
    drawList->AddCircle(center, reticleBaseR, reticleCol, 24, 1.4f);

    // Dynamic crosshair kick tick marks
    float gap = reticleBaseR + 3.0f;
    float tickLen = 5.0f;
    drawList->AddLine(ImVec2(center.x - gap - tickLen, center.y), ImVec2(center.x - gap, center.y), reticleCol, 1.2f);
    drawList->AddLine(ImVec2(center.x + gap, center.y), ImVec2(center.x + gap + tickLen, center.y), reticleCol, 1.2f);
    drawList->AddLine(ImVec2(center.x, center.y - gap - tickLen), ImVec2(center.x, center.y - gap), reticleCol, 1.2f);
    drawList->AddLine(ImVec2(center.x, center.y + gap), ImVec2(center.x, center.y + gap + tickLen), reticleCol, 1.2f);

    // 3. Cyber Relic Companion Status Pill (Top-Left)
    if (renderer.IsRelicCarried()) {
        float pillX = 16.0f;
        float pillY = 36.0f;
        float pillW = 285.0f;
        float pillH = 30.0f;

        drawList->AddRectFilled(ImVec2(pillX, pillY), ImVec2(pillX + pillW, pillY + pillH),
                                IM_COL32(10, 22, 30, 210), 6.0f);
        drawList->AddRect(ImVec2(pillX, pillY), ImVec2(pillX + pillW, pillY + pillH),
                          IM_COL32(20, 210, 240, 200), 6.0f, 0, 1.2f);
        drawList->AddCircleFilled(ImVec2(pillX + 16.0f, pillY + 15.0f), 4.5f, IM_COL32(0, 235, 255, 255));
        drawList->AddText(ImVec2(pillX + 28.0f, pillY + 7.0f),
                          IM_COL32(210, 245, 255, 255), "CYBER RELIC COMPANION (ACTIVE)");
    }

    // 4. Arcane Spell & Mana Energy Indicator (Bottom Right)
    if (spells) {
        float panelW = 270.0f;
        float panelH = 54.0f;
        float panelX = io.DisplaySize.x - panelW - 18.0f;
        float panelY = io.DisplaySize.y - panelH - 18.0f;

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
                          IM_COL32(160, 170, 185, 220), "[LMB/Q] Cast  *  [R/1-4] Element");
    }

    // 5. Interactive Context-Sensitive Prompt Badge (Bottom Center)
    auto info = renderer.CheckPlayerInteraction(camera.GetPlayerPosition(), camera.GetFront());
    if (info.CanInteract) {
        float badgeW = 380.0f;
        float badgeH = 58.0f;
        float badgeX = (io.DisplaySize.x - badgeW) * 0.5f;
        float badgeY = io.DisplaySize.y - 120.0f;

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

        std::string sub = "[" + info.TargetName + "]  *  Press [E]";
        drawList->AddText(ImVec2(keyX + keySize + 14.0f, badgeY + 31.0f),
                          IM_COL32(180, 185, 195, 220), sub.c_str());
    }
}

void EditorLayer::DrawSceneDialog(Scene* scene) {
    if (!m_ShowSceneDialog) return;

    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowSize(ImVec2(500.0f, 410.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x - 500.0f) * 0.5f, (io.DisplaySize.y - 410.0f) * 0.5f), ImGuiCond_FirstUseEver);

    if (ImGui::Begin("📁 HELA Studio // Scene Level Manager", &m_ShowSceneDialog, ImGuiWindowFlags_NoCollapse)) {
        ImGui::TextColored(ImVec4(0.2f, 0.85f, 1.0f, 1.0f), "Level & Scene File System (.hela)");
        ImGui::TextDisabled("Save, Load, and Manage General-Purpose 3D Environments on Disk");
        ImGui::Separator();

        // Save Current Scene Section
        ImGui::Text("💾 Save Active Level to Disk:");
        ImGui::SetNextItemWidth(270.0f);
        ImGui::InputTextWithHint("##scenename", "filename.hela", m_SceneSaveNameBuf, sizeof(m_SceneSaveNameBuf));
        ImGui::SameLine();
        if (ImGui::Button(" 💾 Save Scene ", ImVec2(110.0f, 24.0f))) {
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
        ImGui::Text("📂 Available Levels on Disk (assets/scenes/):");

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
                    ImGui::TextColored(ImVec4(0.25f, 0.95f, 0.45f, 1.0f), "● %s [ACTIVE]", filename.c_str());
                } else {
                    ImGui::Text("○ %s", filename.c_str());
                }
                ImGui::SameLine(330.0f);

                std::string loadBtnId = " 📂 Load ##" + path;
                if (ImGui::Button(loadBtnId.c_str(), ImVec2(75.0f, 20.0f))) {
                    if (scene) {
                        if (SceneSerializer::Load(path, *scene)) {
                            scene->SetCurrentScenePath(path);
                            m_SelectedEntityID = 1;
                            ShowStatusMessage("Loaded Level: " + filename);
                            m_ShowSceneDialog = false;
                        }
                    }
                }
            }
        }
        ImGui::EndChild();

        ImGui::Separator();
        ImGui::TextDisabled("Engine World Presets:");
        if (ImGui::Button("📄 Empty Sandbox", ImVec2(145, 24))) {
            if (scene) {
                scene->CreateEmptySandboxScene();
                m_SelectedEntityID = 3;
                ShowStatusMessage("Created Empty Sandbox Scene!");
                m_ShowSceneDialog = false;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("🏛️ Sanctuary Benchmark", ImVec2(165, 24))) {
            if (scene) {
                scene->CreateDefaultCourtyardScene();
                m_SelectedEntityID = 4;
                ShowStatusMessage("Loaded Benchmark Sanctuary!");
                m_ShowSceneDialog = false;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("🗿 Monoliths", ImVec2(95, 24))) {
            if (scene) {
                scene->CreateMonolithSanctuaryScene();
                m_SelectedEntityID = 6;
                ShowStatusMessage("Loaded Monolith Sanctuary!");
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

void EditorLayer::RenderUI(Renderer3D& renderer, Camera3D& camera, float deltaTime, AudioEngine* audio, Scene* scene) {
    DrawHUD(renderer, camera, scene);

    // Update & draw Status Toast Notification Banner
    if (m_StatusMessageTimer > 0.0f && !m_StatusMessage.empty()) {
        m_StatusMessageTimer -= deltaTime;
        ImGuiIO& io = ImGui::GetIO();
        ImDrawList* drawList = ImGui::GetForegroundDrawList();
        float alpha = std::min(m_StatusMessageTimer, 1.0f);
        std::string toast = "✅ " + m_StatusMessage;
        ImVec2 txtSz = ImGui::CalcTextSize(toast.c_str());
        float padX = 20.0f, padY = 8.0f;
        float toastW = txtSz.x + padX * 2.0f;
        float toastH = txtSz.y + padY * 2.0f;
        float toastX = (io.DisplaySize.x - toastW) * 0.5f;
        float toastY = 36.0f;

        drawList->AddRectFilled(ImVec2(toastX, toastY), ImVec2(toastX + toastW, toastY + toastH),
                                IM_COL32(14, 20, 26, static_cast<int>(240 * alpha)), 6.0f);
        drawList->AddRect(ImVec2(toastX, toastY), ImVec2(toastX + toastW, toastY + toastH),
                          IM_COL32(40, 220, 160, static_cast<int>(255 * alpha)), 6.0f, 0, 1.2f);
        drawList->AddText(ImVec2(toastX + padX, toastY + padY),
                          IM_COL32(230, 255, 245, static_cast<int>(255 * alpha)), toast.c_str());
    }

    if (!m_Visible) return;

    ImGuiIO& io = ImGui::GetIO();
    float topBarH = 26.0f;
    float botBarH = 26.0f;
    float leftSideW = 310.0f;
    float rightSideW = 340.0f;
    float viewportX = leftSideW;
    float viewportY = topBarH;
    float viewportW = io.DisplaySize.x - leftSideW - rightSideW;
    float viewportH = io.DisplaySize.y - topBarH - botBarH;

    // Viewport Hotkeys for Gizmo modes & Scene Management
    if (!io.WantTextInput && !io.WantCaptureKeyboard) {
        if (ImGui::IsKeyPressed(ImGuiKey_W)) m_Gizmo.SetOperation(GizmoOperation::Translate);
        if (ImGui::IsKeyPressed(ImGuiKey_E)) m_Gizmo.SetOperation(GizmoOperation::Rotate);
        if (ImGui::IsKeyPressed(ImGuiKey_R)) m_Gizmo.SetOperation(GizmoOperation::Scale);

        if (io.KeyCtrl) {
            if (ImGui::IsKeyPressed(ImGuiKey_S)) {
                if (scene) {
                    SceneSerializer::Save(scene->GetCurrentScenePath(), *scene);
                    ShowStatusMessage("Saved Level: " + scene->GetCurrentScenePath());
                }
            }
            if (ImGui::IsKeyPressed(ImGuiKey_N)) {
                if (scene) {
                    scene->CreateEmptySandboxScene();
                    m_SelectedEntityID = 3;
                    ShowStatusMessage("Created New Empty Sandbox Scene!");
                }
            }
            if (ImGui::IsKeyPressed(ImGuiKey_O)) {
                m_ShowSceneDialog = true;
            }
        }
    }

    // Interactive Viewport Mouse Raycast Picking
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        ImVec2 mouse = io.MousePos;
        bool inViewport = (mouse.x >= viewportX && mouse.x <= (viewportX + viewportW) &&
                           mouse.y >= viewportY && mouse.y <= (viewportY + viewportH));
        if (inViewport && !m_Gizmo.IsInteracting()) {
            if (!io.WantCaptureMouse) {
                uint32_t pickedID = m_Gizmo.PickEntity(scene, camera, mouse.x, mouse.y, io.DisplaySize.x, io.DisplaySize.y);
                if (pickedID != 0) {
                    m_SelectedEntityID = pickedID;
                }
            }
        }
    }

    // Render & Update 3D Transform Gizmo and Entity Bounding Box
    m_Gizmo.UpdateAndRender(scene, m_SelectedEntityID, camera, io.DisplaySize.x, io.DisplaySize.y);

    DrawMainMenuBar(renderer, camera, scene);
    DrawLeftSidebar(scene, deltaTime);
    DrawRightSidebar(scene, renderer, camera, audio);
    DrawBottomStatusBar(scene, deltaTime);

    // Draw Viewport Gizmo Toolbar (Translate, Rotate, Scale, Snap)
    m_Gizmo.DrawToolbar(viewportX, viewportY, viewportW);

    // Draw Scene Level Management Dialog
    DrawSceneDialog(scene);
}

void EditorLayer::EndFrame() {
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

void EditorLayer::Shutdown() {
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
}

} // namespace Hela
