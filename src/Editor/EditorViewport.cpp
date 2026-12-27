#include "EditorHelpers.h"

namespace Hela {

void EditorLayer::DrawSplineGeneratorWindow(Scene* scene, Camera3D& camera, Renderer3D* renderer) {
    if (!m_ShowSplineGeneratorWindow) return;

    ImGui::SetNextWindowSize(ImVec2(430.0f, 370.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin(ICON_FA_MAP "  HELA 3D Spline Path & Procedural Builder", &m_ShowSplineGeneratorWindow)) {
        ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "Procedural 3D Spline Actor Generator");
        ImGui::TextWrapped("Place control points in the level (or right-click anywhere in the 3D Viewport -> 'Add Spline Control Point Here') and generate smooth Catmull-Rom paths of roads, fences, torches, or colonnades.");
        ImGui::Separator();

        const char* presets[] = {
            "Cobblestone Road / Walkway Slabs",
            "Medieval Stone Retaining Wall / Fence",
            "Flickering Brazier Torch Line (With PointLights)",
            "Marble Colonnade Pillars"
        };
        ImGui::Combo("Spline Preset", &m_SplinePresetType, presets, IM_ARRAYSIZE(presets));
        ImGui::SliderFloat("Segment Spacing (m)", &m_SplineSpacing, 0.8f, 6.0f, "%.2f m");

        ImGui::Spacing();
        if (ImGui::Button(ICON_FA_PLUS " Add Point at Camera Target", ImVec2(205.0f, 28.0f))) {
            Vec3 pt = camera.GetPosition() + camera.GetFront() * 4.0f;
            pt.y = -0.5f;
            if (renderer && renderer->GetTerrain() && renderer->GetTerrain()->IsInitialized()) {
                for (const auto& e : scene->GetEntities()) {
                    if (e.Tag.Active && e.HasTerrainComponent) { pt.y = renderer->GetTerrain()->GetHeightAt(pt.x, pt.z); break; }
                }
            }
            m_SplinePoints.push_back(pt);
            ShowStatusMessage("Added Spline Control Point #" + std::to_string(m_SplinePoints.size()));
        }
        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_TRASH " Clear Points", ImVec2(-1.0f, 28.0f))) {
            m_SplinePoints.clear();
            ShowStatusMessage("Cleared Spline Control Points");
        }

        ImGui::Separator();
        ImGui::TextDisabled("Active Control Points (%zu):", m_SplinePoints.size());
        ImGui::BeginChild("##SplinePointsList", ImVec2(0, 115.0f), true);
        for (size_t i = 0; i < m_SplinePoints.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            char lbl[32];
            snprintf(lbl, sizeof(lbl), "Point #%zu", i + 1);
            ImGui::DragFloat3(lbl, &m_SplinePoints[i].x, 0.1f, -200.0f, 200.0f, "%.1f");
            ImGui::PopID();
        }
        if (m_SplinePoints.empty()) {
            ImGui::TextDisabled("No points yet. Click '+ Add Point' or Right-Click in the 3D Viewport.");
        }
        ImGui::EndChild();

        ImGui::Spacing();
        const bool canGenerate = scene && m_SplinePoints.size() >= 2;
        if (!canGenerate) ImGui::BeginDisabled();
        if (ImGui::Button(ICON_FA_MAGIC "  Generate 3D Spline Meshes Along Curve", ImVec2(-1.0f, 34.0f))) {
            scene->PushUndoState();
            int spawnedCount = 0;
            const float step = std::max(0.6f, m_SplineSpacing);
            for (size_t i = 0; i + 1 < m_SplinePoints.size(); ++i) {
                Vec3 p0 = (i > 0) ? m_SplinePoints[i - 1] : m_SplinePoints[i];
                Vec3 p1 = m_SplinePoints[i];
                Vec3 p2 = m_SplinePoints[i + 1];
                Vec3 p3 = (i + 2 < m_SplinePoints.size()) ? m_SplinePoints[i + 2] : m_SplinePoints[i + 1];

                float segLen = (p2 - p1).Length();
                int steps = std::max(1, static_cast<int>( std::ceil(segLen / step) ));
                for (int s = 0; s < steps; ++s) {
                    float t = static_cast<float>(s) / static_cast<float>(steps);
                    float t2 = t * t;
                    float t3 = t2 * t;
                    // Catmull-Rom spline position
                    Vec3 pos = (p1 * 2.0f + (p2 - p0) * t +
                               (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2 +
                               (-p0 + p1 * 3.0f - p2 * 3.0f + p3) * t3) * 0.5f;
                    // Tangent direction
                    Vec3 tang = ((p2 - p0) + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * (2.0f * t) +
                                (-p0 + p1 * 3.0f - p2 * 3.0f + p3) * (3.0f * t2)) * 0.5f;
                    tang.y = 0.0f;
                    if (tang.LengthSquared() < 0.0001f) tang = {0.0f, 0.0f, -1.0f};
                    tang = tang.Normalized();
                    float yawDeg = ToDegrees(std::atan2(-tang.x, -tang.z));

                    if (m_SplinePresetType == 0) {
                        Entity e = scene->CreateEntity("SplineRoad_" + std::to_string(++spawnedCount));
                        e.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 1.0f));
                        e.GetTransform().Position = pos + Vec3(0.0f, 0.04f, 0.0f);
                        e.GetTransform().Rotation = {0.0f, yawDeg, 0.0f};
                        e.GetTransform().Scale = {2.4f, 0.12f, step * 1.08f};
                        m_SelectedEntityID = e.GetID();
                    } else if (m_SplinePresetType == 1) {
                        Entity e = scene->CreateEntity("SplineWall_" + std::to_string(++spawnedCount));
                        e.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 1.0f));
                        e.GetTransform().Position = pos + Vec3(0.0f, 0.65f, 0.0f);
                        e.GetTransform().Rotation = {0.0f, yawDeg, 0.0f};
                        e.GetTransform().Scale = {0.38f, 1.30f, step * 1.02f};
                        m_SelectedEntityID = e.GetID();
                    } else if (m_SplinePresetType == 2) {
                        Entity e = scene->CreateEntity("SplineTorch_" + std::to_string(++spawnedCount));
                        e.AddMesh(MeshComponent(MeshShape::Cylinder, PBRMaterialType::RelicCyberGold, true, 1.0f));
                        e.AddPointLight(PointLightComponent({1.0f, 0.58f, 0.16f}, 2.8f, 9.5f, true));
                        e.GetTransform().Position = pos + Vec3(0.0f, 0.75f, 0.0f);
                        e.GetTransform().Scale = {0.22f, 0.75f, 0.22f};
                        m_SelectedEntityID = e.GetID();
                    } else {
                        Entity e = scene->CreateEntity("SplinePillar_" + std::to_string(++spawnedCount));
                        e.AddMesh(MeshComponent(MeshShape::Cylinder, PBRMaterialType::PillarMarble, true, 1.0f));
                        e.GetTransform().Position = pos + Vec3(0.0f, 1.40f, 0.0f);
                        e.GetTransform().Scale = {0.55f, 1.40f, 0.55f};
                        m_SelectedEntityID = e.GetID();
                    }
                }
            }
            AddLog("OK", "Generated " + std::to_string(spawnedCount) + " actors along 3D Catmull-Rom Spline!", ImVec4(0.35f, 0.95f, 0.55f, 1.0f));
            ShowStatusMessage("Generated " + std::to_string(spawnedCount) + " Spline Actors!");
        }
        if (!canGenerate) ImGui::EndDisabled();
    }
    ImGui::End();
}

void EditorLayer::DrawViewportToolbar(float vx, float vy, float vw, float vh, Camera3D& camera, Scene* scene) {
    if (m_ShowProjectManager) return;

    // -------------------------------------------------------------------------
    // HELA UNIFIED VIEWPORT HEADER RIBBON
    // Docked flush across the entire top edge of the 3D viewport canvas
    // Renders as a standard ImGui window so dropdown popups render cleanly above it
    // -------------------------------------------------------------------------
    float ribbonH = 32.0f;

    ImGui::SetNextWindowPos(ImVec2(vx, vy));
    ImGui::SetNextWindowSize(ImVec2(vw, ribbonH));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration |
                            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollWithMouse |
                            ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.024f, 0.035f, 0.063f, 0.99f)); // #060910 Command bar
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.110f, 0.153f, 0.224f, 1.0f));   // #1C2739 Hairline
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f, 4.0f));

    if (ImGui::Begin("##HelaViewportHeaderRibbon", nullptr, flags)) {
        ImDrawList* wndDrawList = ImGui::GetWindowDrawList();
        // NEXUS CHROME: plasma edge under the viewport ribbon
        wndDrawList->AddRectFilledMultiColor(
            ImVec2(vx, vy + ribbonH - 1.0f), ImVec2(vx + vw * 0.6f, vy + ribbonH),
            IM_COL32(56, 189, 248, 175), IM_COL32(167, 139, 250, 120),
            IM_COL32(167, 139, 250, 120), IM_COL32(56, 189, 248, 175));
        wndDrawList->AddRectFilledMultiColor(
            ImVec2(vx + vw * 0.6f, vy + ribbonH - 1.0f), ImVec2(vx + vw, vy + ribbonH),
            IM_COL32(167, 139, 250, 120), IM_COL32(28, 39, 57, 90),
            IM_COL32(28, 39, 57, 90), IM_COL32(167, 139, 250, 120));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(9.0f, 3.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3.0f, 0.0f));

        auto pushActiveTool = [](bool active) {
            if (active) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.043f, 0.290f, 0.400f, 1.0f)); // Slate selection blue
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.071f, 0.431f, 0.561f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.96f, 0.97f, 0.99f, 1.0f));
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.086f, 0.125f, 0.180f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.122f, 0.180f, 0.271f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.80f, 0.83f, 0.88f, 1.0f));
            }
        };

        // 1. Transform Gizmo Modes (Translate [W], Rotate [E], Scale [R])
        pushActiveTool(m_Gizmo.GetOperation() == GizmoOperation::Translate);
        if (ImGui::SmallButton(ICON_FA_CROSSHAIRS " Move (W)")) m_Gizmo.SetOperation(GizmoOperation::Translate);
        ImGui::PopStyleColor(3);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Translate Mode (W)");
        ImGui::SameLine();

        pushActiveTool(m_Gizmo.GetOperation() == GizmoOperation::Rotate);
        if (ImGui::SmallButton(ICON_FA_SYNC " Rotate (E)")) m_Gizmo.SetOperation(GizmoOperation::Rotate);
        ImGui::PopStyleColor(3);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Rotate Mode (E)");
        ImGui::SameLine();

        pushActiveTool(m_Gizmo.GetOperation() == GizmoOperation::Scale);
        if (ImGui::SmallButton(ICON_FA_EXPAND " Scale (R)")) m_Gizmo.SetOperation(GizmoOperation::Scale);
        ImGui::PopStyleColor(3);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Scale Mode (R)");
        ImGui::SameLine();

        // Coordinate Space (World / Local)
        bool isWorld = (m_Gizmo.GetSpace() == GizmoSpace::World);
        if (ImGui::SmallButton(isWorld ? (ICON_FA_COMPASS " World") : (ICON_FA_CUBE " Local"))) {
            m_Gizmo.SetSpace(isWorld ? GizmoSpace::Local : GizmoSpace::World);
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Transform Space: World / Local");
        ImGui::SameLine();

        // Snapping Toggle
        pushActiveTool(m_Gizmo.IsSnapEnabled());
        if (ImGui::SmallButton(ICON_FA_BOLT " Snap")) {
            m_Gizmo.SetSnapEnabled(!m_Gizmo.IsSnapEnabled());
        }
        ImGui::PopStyleColor(3);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Toggle Grid/Angle Snapping (0.5 m / 15 deg)");
        ImGui::SameLine();

        ImGui::TextDisabled("|");
        ImGui::SameLine();

        // 2. Camera Projection, Standard Ortho Views & Camera Bookmarks (Ctrl+1..9)
        if (ImGui::SmallButton("Perspective   ")) {
            ImGui::OpenPopup("PerspMenu");
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Camera Projection, Standard Views & Camera Bookmarks (Ctrl+1..9)");
        if (ImGui::BeginPopup("PerspMenu")) {
            ImGui::TextDisabled("CAMERA VIEWS & PROJECTION");
            ImGui::Separator();
            if (ImGui::MenuItem("Perspective (3D Default)", nullptr, true)) {
                camera.SetFlyMode(true);
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Top View (X-Z Plane)")) {
                Vec3 p = camera.GetPosition();
                camera.SetFlyMode(true);
                camera.SetPosition(Vec3(p.x, 22.0f, p.z));
                camera.SetRotation(-90.0f, -89.0f);
                ShowStatusMessage("Switched to Top View (X-Z)");
            }
            if (ImGui::MenuItem("Bottom View (X-Z Below)")) {
                Vec3 p = camera.GetPosition();
                camera.SetFlyMode(true);
                camera.SetPosition(Vec3(p.x, -12.0f, p.z));
                camera.SetRotation(-90.0f, 89.0f);
                ShowStatusMessage("Switched to Bottom View");
            }
            if (ImGui::MenuItem("Front View (X-Y Plane)")) {
                camera.SetFlyMode(true);
                camera.SetPosition(Vec3(0.0f, 2.5f, 14.0f));
                camera.SetRotation(-90.0f, 0.0f);
                ShowStatusMessage("Switched to Front View (X-Y)");
            }
            if (ImGui::MenuItem("Back View (-X-Y Plane)")) {
                camera.SetFlyMode(true);
                camera.SetPosition(Vec3(0.0f, 2.5f, -14.0f));
                camera.SetRotation(90.0f, 0.0f);
                ShowStatusMessage("Switched to Back View");
            }
            if (ImGui::MenuItem("Left Side View (Z-Y Plane)")) {
                camera.SetFlyMode(true);
                camera.SetPosition(Vec3(-14.0f, 2.5f, 0.0f));
                camera.SetRotation(0.0f, 0.0f);
                ShowStatusMessage("Switched to Left Side View");
            }
            if (ImGui::MenuItem("Right Side View (-Z-Y Plane)")) {
                camera.SetFlyMode(true);
                camera.SetPosition(Vec3(14.0f, 2.5f, 0.0f));
                camera.SetRotation(180.0f, 0.0f);
                ShowStatusMessage("Switched to Right Side View");
            }
            ImGui::Separator();
            if (ImGui::BeginMenu("Camera Bookmarks (Ctrl+1..9 Save, 1..9 Jump)")) {
                for (int b = 1; b <= 9; ++b) {
                    char bmLbl[96];
                    if (m_CameraBookmarks[b].Valid) {
                        snprintf(bmLbl, sizeof(bmLbl), "Bookmark %d  (%.1f, %.1f, %.1f)",
                                 b, m_CameraBookmarks[b].Position.x, m_CameraBookmarks[b].Position.y, m_CameraBookmarks[b].Position.z);
                    } else {
                        snprintf(bmLbl, sizeof(bmLbl), "Bookmark %d  [Empty - Press Ctrl+%d]", b, b);
                    }
                    char shortcutLbl[16];
                    snprintf(shortcutLbl, sizeof(shortcutLbl), "Key %d", b);
                    if (ImGui::MenuItem(bmLbl, shortcutLbl, m_CameraBookmarks[b].Valid)) {
                        if (m_CameraBookmarks[b].Valid) {
                            camera.SetFlyMode(true);
                            camera.SetPosition(m_CameraBookmarks[b].Position);
                            camera.SetRotation(m_CameraBookmarks[b].Yaw, m_CameraBookmarks[b].Pitch);
                            ShowStatusMessage("Jumped to Camera Bookmark " + std::to_string(b));
                        } else {
                            m_CameraBookmarks[b] = { true, camera.GetPosition(), camera.GetYaw(), camera.GetPitch() };
                            ShowStatusMessage("Saved Camera Bookmark " + std::to_string(b) + " (Ctrl+" + std::to_string(b) + ")");
                        }
                    }
                }
                ImGui::EndMenu();
            }
            ImGui::EndPopup();
        }
        ImGui::SameLine();

        // 3. Unreal Engine 5 Viewport Shading & View Mode (Lit / Unlit / Wireframe / Detail Lighting / Player Collision)
        ViewportViewMode curViewMode = m_ActiveRenderer ? m_ActiveRenderer->GetViewMode() : ViewportViewMode::Lit;
        const char* viewModeLabels[] = {
            "Lit   ",
            "Unlit   ",
            "Wireframe   ",
            "Detail Lighting   ",
            "Player Collision   "
        };
        const int vmIdx = std::clamp(static_cast<int>(curViewMode), 0, 4);
        if (ImGui::SmallButton(viewModeLabels[vmIdx])) {
            ImGui::OpenPopup("LitMenu");
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("HELA Viewport Shading & Collision View Mode");
        if (ImGui::BeginPopup("LitMenu")) {
            ImGui::TextDisabled("VIEWPORT SHADING MODES");
            ImGui::Separator();
            if (ImGui::MenuItem("Lit (Full PBR + PCSS Soft Shadows)", "Alt+4", curViewMode == ViewportViewMode::Lit)) {
                if (m_ActiveRenderer) m_ActiveRenderer->SetViewMode(ViewportViewMode::Lit);
                ShowStatusMessage("View Mode: Lit (Full PBR + Soft Shadows)");
            }
            if (ImGui::MenuItem("Unlit (Base Albedo Color)", "Alt+3", curViewMode == ViewportViewMode::Unlit)) {
                if (m_ActiveRenderer) m_ActiveRenderer->SetViewMode(ViewportViewMode::Unlit);
                ShowStatusMessage("View Mode: Unlit (Base Color)");
            }
            if (ImGui::MenuItem("Wireframe (3D Triangle Topology)", "Alt+2", curViewMode == ViewportViewMode::Wireframe)) {
                if (m_ActiveRenderer) m_ActiveRenderer->SetViewMode(ViewportViewMode::Wireframe);
                ShowStatusMessage("View Mode: Wireframe (3D Mesh Topology)");
            }
            if (ImGui::MenuItem("Detail Lighting (Neutral Studio IBL)", "Alt+5", curViewMode == ViewportViewMode::DetailLighting)) {
                if (m_ActiveRenderer) m_ActiveRenderer->SetViewMode(ViewportViewMode::DetailLighting);
                ShowStatusMessage("View Mode: Detail Lighting");
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Player Collision (Show All 3D Colliders)", "Alt+C", curViewMode == ViewportViewMode::PlayerCollision)) {
                if (m_ActiveRenderer) m_ActiveRenderer->SetViewMode(ViewportViewMode::PlayerCollision);
                ShowStatusMessage("View Mode: Player Collision (All 3D Colliders Visible)");
            }
            ImGui::EndPopup();
        }
        ImGui::SameLine();

        // 4. Viewport Overlays
        if (ImGui::SmallButton("Show   ")) {
            ImGui::OpenPopup("ShowMenu");
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Toggle Viewport Overlays");
        if (ImGui::BeginPopup("ShowMenu")) {
            ImGui::MenuItem("3D Floor Grid  (G)", nullptr, &m_ShowEditorGrid);
            ImGui::MenuItem("Orientation Compass", nullptr, &m_ShowOrientationCompass);
            ImGui::MenuItem("Live Diagnostics HUD", nullptr, &m_ShowViewportStats);
            ImGui::EndPopup();
        }
        ImGui::SameLine();

        // 4b. Next-Gen RHI Pipeline (DirectX 12 & Vulkan Architecture)
        auto& rhi = Hela::RHI::RHIManager::Get();
        const auto& caps = rhi.GetCaps();
        const char* rhiPill = (rhi.GetActiveAPI() == Hela::RHI::GraphicsAPI::DirectX12) ? "Direct3D 12   " :
                              ((rhi.GetActiveAPI() == Hela::RHI::GraphicsAPI::Vulkan) ? "Vulkan 1.3   " : "High Fidelity   ");
        if (ImGui::SmallButton(rhiPill)) {
            ImGui::OpenPopup("RHIMenu");
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Render Hardware Interface (Current GPU Backend)");
        if (ImGui::BeginPopup("RHIMenu")) {
            ImGui::TextDisabled("GRAPHICS RHI PIPELINE");
            ImGui::Separator();

            ImGui::TextDisabled("Detected Hardware GPU:");
            ImGui::BulletText("Device: %s", caps.DeviceName.c_str());
            ImGui::BulletText("Dedicated VRAM: %llu MB", caps.DedicatedVideoMemory / (1024 * 1024));
            ImGui::BulletText("DirectX 12: %s", rhi.HasHardwareD3D12() ? "SUPPORTED (Native Direct3D 12)" : "NOT AVAILABLE");
            ImGui::BulletText("Vulkan 1.3: %s", rhi.HasVulkanRuntime() ? "DRIVER READY (vulkan-1.dll Present)" : "NOT FOUND");

            ImGui::Separator();
            ImGui::TextDisabled("Select Graphics API Backend:");
            bool isD3D12 = (rhi.GetActiveAPI() == Hela::RHI::GraphicsAPI::DirectX12);
            bool isVulkan = (rhi.GetActiveAPI() == Hela::RHI::GraphicsAPI::Vulkan);
            bool isGL = (rhi.GetActiveAPI() == Hela::RHI::GraphicsAPI::OpenGL);

            if (ImGui::MenuItem("High-Fidelity AAA Visuals (Full PBR + Shadows + Sky)", nullptr, isGL)) {
                SetPreferredGraphicsAPI("OpenGL");
                SaveEngineSettings("hela_settings.ini");
                if (!isGL) {
                    rhi.RequestAPISwitch(Hela::RHI::GraphicsAPI::OpenGL);
                    ShowStatusMessage("Switching graphics pipeline to OpenGL 4.5...");
                }
            }
            if (ImGui::MenuItem("DirectX 12 Low-Overhead RHI (Hardware Pipeline)", nullptr, isD3D12)) {
                SetPreferredGraphicsAPI("DirectX12");
                SaveEngineSettings("hela_settings.ini");
                if (!isD3D12) {
                    rhi.RequestAPISwitch(Hela::RHI::GraphicsAPI::DirectX12);
                    ShowStatusMessage("Switching graphics pipeline to DirectX 12 RHI...");
                }
            }
            if (ImGui::MenuItem("Vulkan 1.3 High-Performance RHI (The Forge Volk)", nullptr, isVulkan)) {
                SetPreferredGraphicsAPI("Vulkan");
                SaveEngineSettings("hela_settings.ini");
                if (!isVulkan) {
                    rhi.RequestAPISwitch(Hela::RHI::GraphicsAPI::Vulkan);
                    ShowStatusMessage("Switching graphics pipeline to Vulkan 1.3 RHI...");
                }
            }

            ImGui::Separator();
            ImGui::TextDisabled("Architecture Note:");
            ImGui::TextWrapped("Hela RHI decouples high-level PBR, terrain, animation, and ECS from low-level GPU APIs with active OpenGL 4.5 and DirectX 12 pipelines.");
            ImGui::EndPopup();
        }
        ImGui::SameLine();

        // 4c. AMD FidelityFX Super Resolution 3 (FSR 3) Quick Pill
        if (auto* fsr = (m_ActiveRenderer ? m_ActiveRenderer->GetFSRSystem() : nullptr)) {
            bool fsrOn = fsr->IsEnabled();
            const char* fsrPill = fsrOn ? "FSR 3: ON v" : "FSR 3: OFF v";
            if (fsrOn) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.45f, 0.22f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.55f, 0.28f, 1.0f));
            }
            if (ImGui::SmallButton(fsrPill)) {
                ImGui::OpenPopup("FSRQuickMenu");
            }
            if (fsrOn) {
                ImGui::PopStyleColor(2);
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("AMD FidelityFX Super Resolution 3 (FSR 3) Quick Toggle & Settings");
            }

            if (ImGui::BeginPopup("FSRQuickMenu")) {
                ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.2f, 1.0f), "AMD FidelityFX Super Resolution 3");
                ImGui::Separator();

                bool enabled = fsr->IsEnabled();
                if (ImGui::Checkbox("Enable FSR 3 Upscaling##ToolbarCheck", &enabled)) {
                    fsr->SetEnabled(enabled);
                    m_FSREnabledSetting = enabled;
                    SaveEngineSettings("hela_settings.ini");
                    ShowStatusMessage(enabled ? "AMD FSR 3: ENABLED" : "AMD FSR 3: DISABLED (Native 100%)");
                }

                if (enabled) {
                    const char* modes[] = {
                        "Ultra Quality (77%)",
                        "Quality (67%)",
                        "Balanced (58%)",
                        "Performance (50%)",
                        "Ultra Performance (33%)"
                    };
                    int choice = static_cast<int>(fsr->GetQualityMode()) - 1;
                    if (choice < 0) choice = 1;
                    if (ImGui::Combo("Quality Mode##ToolbarCombo", &choice, modes, IM_ARRAYSIZE(modes))) {
                        fsr->SetQualityMode(static_cast<FSR3QualityMode>(choice + 1));
                        m_FSRQualitySetting = choice + 1;
                        SaveEngineSettings("hela_settings.ini");
                    }

                    float sharp = fsr->GetSharpness();
                    if (ImGui::SliderFloat("RCAS Sharpness##ToolbarSharp", &sharp, 0.0f, 1.0f, "%.2f")) {
                        fsr->SetSharpness(sharp);
                        m_FSRSharpnessSetting = sharp;
                    }

                    bool fg = fsr->IsFrameGenerationEnabled();
                    if (ImGui::Checkbox("Frame Generation (Fluid Motion)##ToolbarFG", &fg)) {
                        fsr->SetEnableFrameGeneration(fg);
                        m_FSRFrameGenSetting = fg;
                        SaveEngineSettings("hela_settings.ini");
                        ShowStatusMessage(fg ? "FSR 3 Frame Generation: ENABLED" : "FSR 3 Frame Generation: DISABLED");
                    }

                    const auto& s = fsr->GetStats();
                    ImGui::Separator();
                    ImGui::TextDisabled("Render: %dx%d -> %dx%d", s.RenderWidth, s.RenderHeight, s.DisplayWidth, s.DisplayHeight);
                    ImGui::TextDisabled("FPS: %.1f (Latency: %.2f ms)", s.EffectiveFPS, s.FrameLatencyMs);
                } else {
                    ImGui::TextDisabled("FSR 3 is OFF. Native 100%% resolution.");
                }

                ImGui::Separator();
                if (ImGui::MenuItem("Open Game & Engine Options...")) {
                    m_ShowOptionsMenu = true;
                }
                ImGui::EndPopup();
            }
            ImGui::SameLine();
        }

        ImGui::TextDisabled("|");
        ImGui::SameLine();

        // 5. Quick Helpers: Grid, Focus, Duplicate
        pushActiveTool(m_ShowEditorGrid);
        if (ImGui::SmallButton(ICON_FA_CUBES " Grid (G)")) {
            m_ShowEditorGrid = !m_ShowEditorGrid;
        }
        ImGui::PopStyleColor(3);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Toggle 3D Floor Reference Grid (G)");
        ImGui::SameLine();

        if (ImGui::SmallButton(ICON_FA_CROSSHAIRS " Focus (F)")) {
            FocusOnEntity(scene, camera);
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Focus Camera on Selected Node (F)");
        ImGui::SameLine();

        if (ImGui::SmallButton(ICON_FA_PLUS " Duplicate")) {
            DuplicateEntity(scene);
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Duplicate Selected Node (Ctrl+D)");
        ImGui::SameLine();

        if (ImGui::SmallButton(ICON_FA_ARROW_CIRCLE_DOWN " Snap Floor (End)")) {
            SnapSelectedToFloor(scene, m_ActiveRenderer);
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Snap Selected Actor Bottom to Terrain / Floor Below (End Key)");
        ImGui::SameLine();

        if (ImGui::SmallButton(ICON_FA_MAP " Spline")) {
            m_ShowSplineGeneratorWindow = !m_ShowSplineGeneratorWindow;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Open HELA 3D Spline Path / Road / Fence Generator");
        ImGui::SameLine();

        // 6. Right Aligned: Camera Fly Speed & Maximize (Navigation Standard)
        float rightMargin = 225.0f * ImGui::GetIO().FontGlobalScale;
        float minRightX = ImGui::GetCursorPosX() + 8.0f * ImGui::GetIO().FontGlobalScale;
        ImGui::SetCursorPosX(std::max(minRightX, vw - rightMargin));

        char speedStr[48];
        snprintf(speedStr, sizeof(speedStr), ICON_FA_CAMERA " Speed %d (%.1fx)  v", m_CameraSpeedPreset, m_CameraFlySpeed);
        if (ImGui::SmallButton(speedStr)) {
            ImGui::OpenPopup("SpeedMenu");
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Camera Fly Speed: Hold RMB + Scroll Mouse Wheel (or 1-8) to adjust");
        if (ImGui::BeginPopup("SpeedMenu")) {
            ImGui::TextDisabled("CAMERA SPEED");
            ImGui::Separator();

            ImGui::TextDisabled("Speed Presets (1 - 8):");
            ImGui::Spacing();

            // 8 Speed Preset Buttons
            for (int i = 1; i <= 8; ++i) {
                char btnId[16];
                snprintf(btnId, sizeof(btnId), " %d ", i);
                bool isActive = (m_CameraSpeedPreset == i);
                if (isActive) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.043f, 0.290f, 0.400f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.96f, 0.97f, 0.99f, 1.0f));
                } else {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.086f, 0.125f, 0.180f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.80f, 0.83f, 0.88f, 1.0f));
                }
                if (ImGui::Button(btnId, ImVec2(26.0f, 24.0f))) {
                    SetCameraSpeedPreset(i);
                }
                ImGui::PopStyleColor(2);
                if (i < 8) ImGui::SameLine();
            }

            const char* presetNames[8] = {
                "Level 1: Ultra Precision (0.15x)",
                "Level 2: Fine Detail (0.35x)",
                "Level 3: Inspection (0.70x)",
                "Level 4: Standard Normal (1.00x)",
                "Level 5: Swift Navigation (2.00x)",
                "Level 6: Fast Traversal (4.00x)",
                "Level 7: Super Landscape (8.00x)",
                "Level 8: Hyperspeed World (16.00x)"
            };
            ImGui::Spacing();
            ImGui::TextDisabled("%s", presetNames[std::clamp(m_CameraSpeedPreset - 1, 0, 7)]);
            ImGui::Spacing();
            ImGui::Separator();

            ImGui::TextDisabled("Fine-Tune Speed Scalar:");
            float speedVal = m_CameraFlySpeed;
            if (ImGui::SliderFloat("##SpeedScalar", &speedVal, 0.10f, 24.0f, "%.2fx", ImGuiSliderFlags_Logarithmic)) {
                SetCameraFlySpeed(speedVal);
                TriggerCameraSpeedToast();
            }

            ImGui::Spacing();
            if (ImGui::Button("Reset to Standard (1.0x)", ImVec2(-1, 24))) {
                SetCameraSpeedPreset(4);
            }

            ImGui::Separator();
            ImGui::TextDisabled("Controls Cheatsheet:");
            ImGui::BulletText("Hold RMB + Scroll Wheel : Adjust Speed on the fly");
            ImGui::BulletText("Hold RMB + Keys (1 - 8) : Instant Preset Jump");
            ImGui::BulletText("Hold Shift while flying : Sprint Boost (2.5x)");
            ImGui::BulletText("Hold Ctrl while flying  : Precision Creep (0.25x)");

            ImGui::EndPopup();
        }
        ImGui::SameLine();

        if (ImGui::SmallButton("   Fullscreen ")) {
            m_Visible = false;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Maximize Viewport / Game View (Tab)");

        ImGui::PopStyleVar(3);
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);

    // -------------------------------------------------------------------------
    // Viewport Overlays (Stats HUD Pill, Navigation Controls Hint, Watermark)
    // Rendered on the Background Draw List so any overlapping editor windows,
    // dialogs, inspectors or popups naturally render on top without obstruction.
    // -------------------------------------------------------------------------
    if (ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) return;

    ImDrawList* drawList = ImGui::GetBackgroundDrawList();
    drawList->PushClipRect(ImVec2(vx, vy), ImVec2(vx + vw, vy + vh), true);

    if (m_ShowViewportStats) {
        float statW = 340.0f;
        float statH = 30.0f;
        float statX = vx + vw - statW - 95.0f; // Leave space for compass on far right
        float statY = vy + ribbonH + 6.0f;

        drawList->AddRectFilled(ImVec2(statX, statY), ImVec2(statX + statW, statY + statH),
                                IM_COL32(16, 18, 22, 215), 6.0f);
        drawList->AddRect(ImVec2(statX, statY), ImVec2(statX + statW, statY + statH),
                          IM_COL32(38, 44, 56, 180), 6.0f, 0, 1.0f);

        // Green glowing live status dot
        drawList->AddCircleFilled(ImVec2(statX + 12.0f, statY + 15.0f), 3.5f, IM_COL32(40, 230, 120, 255));

        char statsBuf[128];
        float frameMs = (m_AverageFPS > 0.0f) ? (1000.0f / m_AverageFPS) : 16.6f;
        size_t actorCount = scene ? scene->GetEntities().size() : 0;
        snprintf(statsBuf, sizeof(statsBuf), "VIEWPORT | %.1f FPS (%.1f ms) | 4x MSAA | %zu Actors",
                 m_AverageFPS, frameMs, actorCount);
        drawList->AddText(ImVec2(statX + 22.0f, statY + 7.0f), IM_COL32(200, 215, 235, 240), statsBuf);
    }

    // 3. Bottom-Left Viewport Navigation Controls Hint
    float navW = 560.0f;
    float navH = 24.0f;
    float navX = vx + 10.0f;
    float navY = vy + vh - navH - 8.0f;

    drawList->AddRectFilled(ImVec2(navX, navY), ImVec2(navX + navW, navY + navH),
                            IM_COL32(14, 16, 20, 200), 5.0f);
    drawList->AddRect(ImVec2(navX, navY), ImVec2(navX + navW, navY + navH),
                      IM_COL32(35, 42, 54, 180), 5.0f, 0, 1.0f);
    drawList->AddText(ImVec2(navX + 8.0f, navY + 4.0f),
                      IM_COL32(180, 205, 235, 230), "RMB + WASD / Arrows  Fly Camera  |  Tab / F5  Play/Stop  |  Space  Jump  |  Shift  Sprint");

    // 4. Bottom-Right Viewport Watermark & Branding
    if (uintptr_t logoTex = m_LogoTexture ? m_LogoTexture->GetOrCreateImGuiTextureHandle() : 0) {
        float wmIconSz = 18.0f;
        const char* wmLbl = "HELA ENGINE // RISINDU SANUTHAKA";
        ImVec2 txtSz = ImGui::CalcTextSize(wmLbl);
        float wmPadX = 10.0f;
        float wmPadY = 4.0f;
        float wmW = wmIconSz + 6.0f + txtSz.x + wmPadX * 2.0f;
        float wmH = std::max(wmIconSz, txtSz.y) + wmPadY * 2.0f;
        float wmX = vx + vw - wmW - 12.0f;
        float wmY = vy + vh - wmH - 8.0f;

        drawList->AddRectFilled(ImVec2(wmX, wmY), ImVec2(wmX + wmW, wmY + wmH),
                                IM_COL32(14, 16, 20, 190), 5.0f);
        drawList->AddRect(ImVec2(wmX, wmY), ImVec2(wmX + wmW, wmY + wmH),
                          IM_COL32(35, 42, 54, 160), 5.0f, 0, 1.0f);
        drawList->AddImage((ImTextureID)logoTex,
                           ImVec2(wmX + wmPadX, wmY + (wmH - wmIconSz) * 0.5f),
                           ImVec2(wmX + wmPadX + wmIconSz, wmY + (wmH - wmIconSz) * 0.5f + wmIconSz),
                           ImVec2(0, 0), ImVec2(1, 1),
                           IM_COL32(255, 255, 255, 230));
        drawList->AddText(ImVec2(wmX + wmPadX + wmIconSz + 6.0f, wmY + (wmH - txtSz.y) * 0.5f),
                          IM_COL32(220, 225, 235, 220), wmLbl);
    }

    drawList->PopClipRect();
}

void EditorLayer::DrawViewportOrientationCompass(float vx, float vy, float vw, float vh, const Camera3D& camera) {
    if (!m_ShowOrientationCompass || vw <= 60.0f || vh <= 60.0f) return;

    ImDrawList* drawList = ImGui::GetBackgroundDrawList();
    drawList->PushClipRect(ImVec2(vx, vy), ImVec2(vx + vw, vy + vh), true);

    float radius = 34.0f;
    float cx = vx + vw - radius - 16.0f;
    float cy = vy + 32.0f + radius + 10.0f;

    // Translucent dark circular backdrop
    drawList->AddCircleFilled(ImVec2(cx, cy), radius + 6.0f, IM_COL32(14, 16, 20, 220));
    drawList->AddCircle(ImVec2(cx, cy), radius + 6.0f, IM_COL32(40, 48, 62, 230), 32, 1.2f);

    Vec3 camFront = camera.GetFront();
    Vec3 camRight = camera.GetRight();
    Vec3 camUp = camera.GetUp();

    struct AxisInfo {
        Vec3 dir;
        const char* label;
        ImU32 color;
        bool isPositive;
        float depth;
        ImVec2 screenOffset;
    };

    AxisInfo axes[6] = {
        { Vec3(1, 0, 0),  "X",  IM_COL32(235, 60, 65, 255),  true,  0.0f, {0, 0} },
        { Vec3(-1, 0, 0), "-X", IM_COL32(150, 45, 50, 160), false, 0.0f, {0, 0} },
        { Vec3(0, 1, 0),  "Y",  IM_COL32(55, 215, 90, 255),  true,  0.0f, {0, 0} },
        { Vec3(0, -1, 0), "-Y", IM_COL32(35, 130, 55, 160), false, 0.0f, {0, 0} },
        { Vec3(0, 0, 1),  "Z",  IM_COL32(55, 135, 245, 255), true,  0.0f, {0, 0} },
        { Vec3(0, 0, -1), "-Z", IM_COL32(35, 80, 160, 160), false, 0.0f, {0, 0} }
    };

    for (int i = 0; i < 6; ++i) {
        float sx = (axes[i].dir.x * camRight.x + axes[i].dir.y * camRight.y + axes[i].dir.z * camRight.z) * radius;
        float sy = -(axes[i].dir.x * camUp.x + axes[i].dir.y * camUp.y + axes[i].dir.z * camUp.z) * radius;
        float depth = (axes[i].dir.x * camFront.x + axes[i].dir.y * camFront.y + axes[i].dir.z * camFront.z);
        axes[i].screenOffset = ImVec2(sx, sy);
        axes[i].depth = depth;
    }

    // Sort back-to-front by depth
    std::sort(std::begin(axes), std::end(axes), [](const AxisInfo& a, const AxisInfo& b) {
        return a.depth > b.depth;
    });

    ImVec2 center(cx, cy);

    // Draw axes
    for (int i = 0; i < 6; ++i) {
        const auto& axis = axes[i];
        ImVec2 tip(cx + axis.screenOffset.x, cy + axis.screenOffset.y);

        if (axis.isPositive) {
            drawList->AddLine(center, tip, axis.color, 2.0f);

            float capR = 7.5f;
            drawList->AddCircleFilled(tip, capR, axis.color);
            drawList->AddCircle(tip, capR, IM_COL32(255, 255, 255, 200), 16, 1.0f);

            ImVec2 txtSz = ImGui::CalcTextSize(axis.label);
            drawList->AddText(ImVec2(tip.x - txtSz.x * 0.5f, tip.y - txtSz.y * 0.5f),
                              IM_COL32(255, 255, 255, 255), axis.label);
        } else {
            drawList->AddCircleFilled(tip, 3.0f, axis.color);
        }
    }

    // Center pivot point
    drawList->AddCircleFilled(center, 3.0f, IM_COL32(200, 210, 230, 240));
    drawList->PopClipRect();
}

void EditorLayer::DrawEditorGrid(float vx, float vy, float vw, float vh, const Camera3D& camera) {
    ImDrawList* drawList = ImGui::GetBackgroundDrawList();
    if (vw <= 10.0f || vh <= 10.0f) return;

    // Clip strictly within the viewport bounds
    drawList->PushClipRect(ImVec2(vx, vy), ImVec2(vx + vw, vy + vh), true);

    Mat4 view = camera.GetViewMatrix();
    float aspect = (vh > 0.0f) ? (vw / vh) : 1.777f;
    Mat4 proj = Mat4::Perspective(ToRadians(55.0f), aspect, 0.1f, 250.0f);
    Mat4 viewProj = proj * view;
    const Vec3 camPos = camera.GetPosition();

    // -------------------------------------------------------------------------
    // 1. Dynamic Atmospheric Sky & Ground Gradient (Horizon calculation)
    // -------------------------------------------------------------------------
    // Vulkan, DX12, and OpenGL all render the 3D atmospheric sky dome in RenderScene().
    // Keep only subtle 3D editor floor grid lines on top.
    (void)camPos;

    // -------------------------------------------------------------------------
    // 2. 3D Infinite Perspective Floor Grid
    // -------------------------------------------------------------------------
    if (m_ShowEditorGrid) {
        const float gridY = -0.49f; // Just above ground plane to prevent z-fighting
        const float extent = 35.0f;
        const float step = 1.0f;

        // Draw lines parallel to Z axis (varying X)
        for (float x = -extent; x <= extent + 0.01f; x += step) {
            bool isCenter = (std::abs(x) < 0.05f);
            bool isMajor = (std::abs(std::fmod(x + 100.0f, 5.0f)) < 0.05f);

            const float segLen = 2.0f;
            for (float z = -extent; z < extent; z += segLen) {
                Vec3 p0(x, gridY, z);
                Vec3 p1(x, gridY, z + segLen);

                Vec3 mid = (p0 + p1) * 0.5f;
                float dist = (mid - camPos).Length();
                if (dist > 45.0f) continue;

                float alphaFade = std::clamp(1.0f - (dist - 12.0f) / 30.0f, 0.0f, 1.0f);
                if (alphaFade <= 0.02f) continue;

                ImVec2 s0, s1;
                if (Gizmo::WorldToScreen(p0, viewProj, vw, vh, s0, vx, vy) &&
                    Gizmo::WorldToScreen(p1, viewProj, vw, vh, s1, vx, vy)) {

                    ImU32 col;
                    float thick = 1.0f;
                    if (isCenter) {
                        col = IM_COL32(65, 155, 255, static_cast<int>(220 * alphaFade)); // Radiant Blue Z axis
                        thick = 2.2f;
                    } else if (isMajor) {
                        col = IM_COL32(130, 150, 185, static_cast<int>(130 * alphaFade));
                        thick = 1.3f;
                    } else {
                        col = IM_COL32(75, 88, 108, static_cast<int>(75 * alphaFade));
                        thick = 0.8f;
                    }

                    drawList->AddLine(s0, s1, col, thick);
                }
            }
        }

        // Draw lines parallel to X axis (varying Z)
        for (float z = -extent; z <= extent + 0.01f; z += step) {
            bool isCenter = (std::abs(z) < 0.05f);
            bool isMajor = (std::abs(std::fmod(z + 100.0f, 5.0f)) < 0.05f);

            const float segLen = 2.0f;
            for (float x = -extent; x < extent; x += segLen) {
                Vec3 p0(x, gridY, z);
                Vec3 p1(x + segLen, gridY, z);

                Vec3 mid = (p0 + p1) * 0.5f;
                float dist = (mid - camPos).Length();
                if (dist > 45.0f) continue;

                float alphaFade = std::clamp(1.0f - (dist - 12.0f) / 30.0f, 0.0f, 1.0f);
                if (alphaFade <= 0.02f) continue;

                ImVec2 s0, s1;
                if (Gizmo::WorldToScreen(p0, viewProj, vw, vh, s0, vx, vy) &&
                    Gizmo::WorldToScreen(p1, viewProj, vw, vh, s1, vx, vy)) {

                    ImU32 col;
                    float thick = 1.0f;
                    if (isCenter) {
                        col = IM_COL32(255, 65, 75, static_cast<int>(220 * alphaFade)); // Radiant Red X axis
                        thick = 2.2f;
                    } else if (isMajor) {
                        col = IM_COL32(130, 150, 185, static_cast<int>(130 * alphaFade));
                        thick = 1.3f;
                    } else {
                        col = IM_COL32(75, 88, 108, static_cast<int>(75 * alphaFade));
                        thick = 0.8f;
                    }

                    drawList->AddLine(s0, s1, col, thick);
                }
            }
        }

        // Center Origin Pivot Disc & Ring
        ImVec2 originScr;
        if (Gizmo::WorldToScreen(Vec3(0.0f, gridY, 0.0f), viewProj, vw, vh, originScr, vx, vy)) {
            drawList->AddCircle(originScr, 7.0f, IM_COL32(255, 255, 255, 190), 18, 1.5f);
            drawList->AddCircleFilled(originScr, 3.0f, IM_COL32(255, 225, 75, 240));
        }
    }

    drawList->PopClipRect();
}

// =============================================================================
// 3D Viewport Actor Billboards (Lights, Cameras, Audio, Spawns)
// =============================================================================
void EditorLayer::DrawViewportActorBillboards(float vx, float vy, float vw, float vh, const Camera3D& camera, Scene* scene) {
    if (!scene || vw <= 10.0f || vh <= 10.0f) return;

    ImDrawList* drawList = ImGui::GetBackgroundDrawList();
    drawList->PushClipRect(ImVec2(vx, vy), ImVec2(vx + vw, vy + vh), true);
    const Mat4 projection = Mat4::Perspective(ToRadians(55.0f), vw / vh, 0.1f, 150.0f);
    const Mat4 viewProj = projection * camera.GetViewMatrix();
    const Vec3 camPos = camera.GetPosition();
    const ImVec2 mousePos = ImGui::GetIO().MousePos;
    const bool canClick = m_ViewportHovered && !m_Gizmo.IsInteracting() && !m_TerrainPaintMode && !m_FoliagePaintMode && !ImGui::GetIO().WantCaptureMouse;

    uint32_t hoveredActorID = 0;

    for (const auto& entity : scene->GetEntities()) {
        if (!entity.Tag.Active) continue;

        bool isPointLight = entity.HasPointLight;
        bool isCamera = entity.HasCamera || (entity.Tag.Tag.find("Camera") != std::string::npos);
        bool isAudio = entity.HasAudioSource || (entity.Tag.Tag.find("Audio") != std::string::npos || entity.Tag.Tag.find("Sound") != std::string::npos);
        bool isSpawn = (entity.Tag.Tag.find("Spawn") != std::string::npos || entity.Tag.Tag.find("PlayerStart") != std::string::npos);
        bool isTrigger = entity.HasTriggerVolume;

        // For actors with 3D meshes (and no light/audio/camera/spawn/trigger), draw subtle selection wireframe ONLY when selected
        if (entity.HasMesh && !isPointLight && !isCamera && !isAudio && !isSpawn && !isTrigger) {
            const bool isSel = (m_SelectedEntityID == entity.ID);
            if (isSel) {
                Mat4 meshXform = scene->GetWorldTransform(entity.ID);
                auto drawMeshLine = [&](const Vec3& a, const Vec3& b, ImU32 col, float thick = 1.2f) {
                    ImVec2 sA, sB;
                    if (Gizmo::WorldToScreen(meshXform.TransformPoint(a), viewProj, vw, vh, sA, vx, vy) &&
                        Gizmo::WorldToScreen(meshXform.TransformPoint(b), viewProj, vw, vh, sB, vx, vy)) {
                        drawList->AddLine(sA, sB, col, thick);
                    }
                };

                ImU32 col = IM_COL32(255, 195, 45, 200);
                float thick = 1.6f;

                if (entity.Mesh.Shape == MeshShape::Cube) {
                    Vec3 h(0.5f, 0.5f, 0.5f);
                    Vec3 p[8] = {
                        {-h.x, -h.y, -h.z}, { h.x, -h.y, -h.z}, { h.x, -h.y,  h.z}, {-h.x, -h.y,  h.z},
                        {-h.x,  h.y, -h.z}, { h.x,  h.y, -h.z}, { h.x,  h.y,  h.z}, {-h.x,  h.y,  h.z}
                    };
                    for (int i = 0; i < 4; ++i) {
                        drawMeshLine(p[i], p[(i + 1) % 4], col, thick);
                        drawMeshLine(p[i + 4], p[((i + 1) % 4) + 4], col, thick);
                        drawMeshLine(p[i], p[i + 4], col, thick);
                    }
                } else if (entity.Mesh.Shape == MeshShape::Sphere) {
                    const int segs = 16;
                    const float r = 0.5f;
                    for (int s = 0; s < segs; ++s) {
                        float a0 = (static_cast<float>(s) / segs) * 2.0f * PI;
                        float a1 = (static_cast<float>(s + 1) / segs) * 2.0f * PI;
                        drawMeshLine(Vec3(std::cos(a0)*r, 0.0f, std::sin(a0)*r), Vec3(std::cos(a1)*r, 0.0f, std::sin(a1)*r), col, thick);
                        drawMeshLine(Vec3(std::cos(a0)*r, std::sin(a0)*r, 0.0f), Vec3(std::cos(a1)*r, std::sin(a1)*r, 0.0f), col, thick);
                        drawMeshLine(Vec3(0.0f, std::cos(a0)*r, std::sin(a0)*r), Vec3(0.0f, std::cos(a1)*r, std::sin(a1)*r), col, thick);
                    }
                } else if (entity.Mesh.Shape == MeshShape::Cylinder) {
                    const int segs = 16;
                    const float r = 0.5f;
                    const float h = 0.5f;
                    for (int s = 0; s < segs; ++s) {
                        float a0 = (static_cast<float>(s) / segs) * 2.0f * PI;
                        float a1 = (static_cast<float>(s + 1) / segs) * 2.0f * PI;
                        drawMeshLine(Vec3(std::cos(a0)*r, -h, std::sin(a0)*r), Vec3(std::cos(a1)*r, -h, std::sin(a1)*r), col, thick);
                        drawMeshLine(Vec3(std::cos(a0)*r,  h, std::sin(a0)*r), Vec3(std::cos(a1)*r,  h, std::sin(a1)*r), col, thick);
                        if (s % 4 == 0) drawMeshLine(Vec3(std::cos(a0)*r, -h, std::sin(a0)*r), Vec3(std::cos(a0)*r, h, std::sin(a0)*r), col, thick);
                    }
                } else {
                    Vec3 h(0.6f, 0.6f, 0.6f);
                    Vec3 p[8] = {
                        {-h.x, -h.y, -h.z}, { h.x, -h.y, -h.z}, { h.x, -h.y,  h.z}, {-h.x, -h.y,  h.z},
                        {-h.x,  h.y, -h.z}, { h.x,  h.y, -h.z}, { h.x,  h.y,  h.z}, {-h.x,  h.y,  h.z}
                    };
                    for (int i = 0; i < 4; ++i) {
                        drawMeshLine(p[i], p[(i + 1) % 4], col, thick);
                        drawMeshLine(p[i + 4], p[((i + 1) % 4) + 4], col, thick);
                        drawMeshLine(p[i], p[i + 4], col, thick);
                    }
                }
            }

            ImVec2 scrPos;
            Vec3 wPos = scene->GetWorldPosition(entity.ID);
            if (Gizmo::WorldToScreen(wPos, viewProj, vw, vh, scrPos, vx, vy)) {
                float dX = mousePos.x - scrPos.x;
                float dY = mousePos.y - scrPos.y;
                if ((dX * dX + dY * dY) <= (28.0f * 28.0f) && hoveredActorID == 0) {
                    hoveredActorID = entity.ID;
                    if (canClick && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                        m_SelectedEntityID = entity.ID;
                    }
                }

                if (isSel) {
                    const char* tagStr = entity.Tag.Tag.c_str();
                    ImVec2 tSz = ImGui::CalcTextSize(tagStr);
                    drawList->AddRectFilled(ImVec2(scrPos.x - tSz.x * 0.5f - 6.0f, scrPos.y - 32.0f - tSz.y * 0.5f - 2.0f),
                                            ImVec2(scrPos.x + tSz.x * 0.5f + 6.0f, scrPos.y - 32.0f + tSz.y * 0.5f + 2.0f),
                                            IM_COL32(16, 20, 28, 220), 4.0f);
                    drawList->AddRect(ImVec2(scrPos.x - tSz.x * 0.5f - 6.0f, scrPos.y - 32.0f - tSz.y * 0.5f - 2.0f),
                                      ImVec2(scrPos.x + tSz.x * 0.5f + 6.0f, scrPos.y - 32.0f + tSz.y * 0.5f + 2.0f),
                                      IM_COL32(255, 195, 45, 220), 4.0f, 0, 1.0f);
                    drawList->AddText(ImVec2(scrPos.x - tSz.x * 0.5f, scrPos.y - 32.0f - tSz.y * 0.5f),
                                      IM_COL32(255, 235, 130, 255), tagStr);
                }
            }
            continue;
        }
        // Hide billboard for currently piloted camera so it doesn't block the lens
        if (isCamera && m_PilotedCameraEntityID == entity.ID) continue;

        Vec3 worldPos = scene->GetWorldPosition(entity.ID);
        float dist = (worldPos - camPos).Length();
        if (dist < 0.2f || dist > 120.0f) continue;

        const bool isSelected = (m_SelectedEntityID == entity.ID);

        // For unselected Camera Actors, draw a subtle 3D view frustum cone in front of the 3D Cinema Camera lens
        if (isCamera && !isSelected) {
            Mat4 camXform = scene->GetWorldTransform(entity.ID);
            auto drawCamLine = [&](const Vec3& a, const Vec3& b, ImU32 col) {
                ImVec2 sA, sB;
                if (Gizmo::WorldToScreen(camXform.TransformPoint(a), viewProj, vw, vh, sA, vx, vy) &&
                    Gizmo::WorldToScreen(camXform.TransformPoint(b), viewProj, vw, vh, sB, vx, vy)) {
                    drawList->AddLine(sA, sB, col, 1.2f);
                }
            };
            float fovDeg = entity.HasCamera ? std::clamp(entity.Camera.FOV, 15.0f, 140.0f) : 60.0f;
            float nearD = 0.38f, farD = 2.4f;
            float tanH = std::tan(ToRadians(fovDeg * 0.5f));
            float nH = nearD * tanH, nW = nH * (16.0f / 9.0f);
            float fH = farD * tanH,  fW = fH * (16.0f / 9.0f);
            ImU32 fCol = IM_COL32(75, 195, 255, 115);
            Vec3 n0{-nW, nH, -nearD}, n1{nW, nH, -nearD}, n2{nW, -nH, -nearD}, n3{-nW, -nH, -nearD};
            Vec3 f0{-fW, fH, -farD},  f1{fW, fH, -farD},  f2{fW, -fH, -farD},  f3{-fW, -fH, -farD};
            drawCamLine(n0, f0, fCol); drawCamLine(n1, f1, fCol); drawCamLine(n2, f2, fCol); drawCamLine(n3, f3, fCol);
            drawCamLine(f0, f1, fCol); drawCamLine(f1, f2, fCol); drawCamLine(f2, f3, fCol); drawCamLine(f3, f0, fCol);
        }

        // For unselected SpotLight Actors, draw a subtle 3D Spotlight beam cone
        if (isPointLight && entity.PointLight.IsSpotLight && !isSelected) {
            Mat4 spotXform = scene->GetWorldTransform(entity.ID);
            auto drawSpotLine = [&](const Vec3& a, const Vec3& b, ImU32 col) {
                ImVec2 sA, sB;
                if (Gizmo::WorldToScreen(spotXform.TransformPoint(a), viewProj, vw, vh, sA, vx, vy) &&
                    Gizmo::WorldToScreen(spotXform.TransformPoint(b), viewProj, vw, vh, sB, vx, vy)) {
                    drawList->AddLine(sA, sB, col, 1.25f);
                }
            };
            float coneLen = std::clamp(entity.PointLight.Radius * 0.45f, 1.5f, 8.0f);
            float rOut = coneLen * std::tan(ToRadians(std::clamp(entity.PointLight.OuterConeAngle, 5.0f, 75.0f)));
            ImU32 sCol = IM_COL32(255, 210, 85, 130);
            const int segs = 16;
            for (int s = 0; s < segs; ++s) {
                float a0 = (static_cast<float>(s) / segs) * 2.0f * PI;
                float a1 = (static_cast<float>(s + 1) / segs) * 2.0f * PI;
                Vec3 p0{std::cos(a0) * rOut, std::sin(a0) * rOut, -coneLen};
                Vec3 p1{std::cos(a1) * rOut, std::sin(a1) * rOut, -coneLen};
                drawSpotLine(p0, p1, sCol);
                if (s % 4 == 0) drawSpotLine({0.0f, 0.0f, -0.22f}, p0, sCol);
            }
        }

        // Always draw 3D Trigger Volume Wireframe Boxes in Edit Mode so level designers see every trigger/KillZ zone
        if (isTrigger) {
            Mat4 trigXform = scene->GetWorldTransform(entity.ID);
            auto drawTrigLine = [&](const Vec3& a, const Vec3& b, ImU32 col, float thick = 1.6f) {
                ImVec2 sA, sB;
                if (Gizmo::WorldToScreen(trigXform.TransformPoint(a), viewProj, vw, vh, sA, vx, vy) &&
                    Gizmo::WorldToScreen(trigXform.TransformPoint(b), viewProj, vw, vh, sB, vx, vy)) {
                    drawList->AddLine(sA, sB, col, thick);
                }
            };
            Vec3 e = entity.TriggerVolume.Extents;
            const bool isHazard = (entity.TriggerVolume.Action == TriggerAction::ExecuteScript ||
                                   entity.Tag.Tag.find("KillZ") != std::string::npos ||
                                   entity.Tag.Tag.find("Damage") != std::string::npos);
            ImU32 tCol = isHazard ? IM_COL32(255, 75, 75, isSelected ? 245 : 185)
                                  : IM_COL32(45, 235, 145, isSelected ? 245 : 185);
            Vec3 c[8] = {
                {-e.x, -e.y, -e.z}, { e.x, -e.y, -e.z}, { e.x, -e.y,  e.z}, {-e.x, -e.y,  e.z},
                {-e.x,  e.y, -e.z}, { e.x,  e.y, -e.z}, { e.x,  e.y,  e.z}, {-e.x,  e.y,  e.z}
            };
            for (int i = 0; i < 4; ++i) {
                drawTrigLine(c[i], c[(i + 1) % 4], tCol);
                drawTrigLine(c[i + 4], c[((i + 1) % 4) + 4], tCol);
                drawTrigLine(c[i], c[i + 4], tCol);
            }
        }

        // Float the Camera/PlayerStart/SpotLight badge slightly above its 3D rig so the 3D model is unobstructed
        Vec3 badgeWorldPos = isCamera ? (worldPos + Vec3(0.0f, 0.48f, 0.0f)) :
                             (isSpawn ? (worldPos + Vec3(0.0f, 1.85f, 0.0f)) :
                             ((isPointLight && entity.PointLight.IsSpotLight) ? (worldPos + Vec3(0.0f, 0.36f, 0.0f)) : worldPos));
        ImVec2 screenPos;
        if (!Gizmo::WorldToScreen(badgeWorldPos, viewProj, vw, vh, screenPos, vx, vy)) continue;
        const float radius = isSelected ? 17.0f : 14.0f;

        // Check if mouse hovers over this billboard
        float dX = mousePos.x - screenPos.x;
        float dY = mousePos.y - screenPos.y;
        bool isHovered = (dX * dX + dY * dY) <= (radius * radius * 1.5f);
        if (isHovered && hoveredActorID == 0) {
            hoveredActorID = entity.ID;
            if (canClick && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                m_SelectedEntityID = entity.ID;
            }
        }

        // Determine icon glyph, colors, and radiant halo
        const char* iconStr = ICON_FA_LIGHTBULB;
        ImU32 haloCol = IM_COL32(255, 200, 60, 50);
        ImU32 borderCol = isSelected ? IM_COL32(40, 200, 255, 255) : IM_COL32(255, 210, 70, 240);
        ImU32 iconCol = IM_COL32(255, 235, 120, 255);

        if (isPointLight) {
            int r = static_cast<int>(std::clamp(entity.PointLight.Color.x * 255.0f, 0.0f, 255.0f));
            int g = static_cast<int>(std::clamp(entity.PointLight.Color.y * 255.0f, 0.0f, 255.0f));
            int b = static_cast<int>(std::clamp(entity.PointLight.Color.z * 255.0f, 0.0f, 255.0f));
            haloCol = IM_COL32(r, g, b, 55);
            borderCol = isSelected ? IM_COL32(40, 200, 255, 255) : IM_COL32(r, g, b, 230);
            iconCol = IM_COL32(std::min(r + 40, 255), std::min(g + 40, 255), std::min(b + 40, 255), 255);
            iconStr = ICON_FA_LIGHTBULB;
        } else if (isCamera) {
            haloCol = IM_COL32(60, 160, 255, 50);
            borderCol = isSelected ? IM_COL32(40, 200, 255, 255) : IM_COL32(80, 180, 255, 230);
            iconCol = IM_COL32(180, 225, 255, 255);
            iconStr = ICON_FA_CAMERA;
        } else if (isAudio) {
            haloCol = IM_COL32(180, 80, 255, 50);
            borderCol = isSelected ? IM_COL32(40, 200, 255, 255) : IM_COL32(190, 100, 255, 230);
            iconCol = IM_COL32(230, 170, 255, 255);
            iconStr = ICON_FA_VOLUME_UP;
        } else if (isSpawn) {
            haloCol = IM_COL32(60, 230, 140, 50);
            borderCol = isSelected ? IM_COL32(40, 200, 255, 255) : IM_COL32(70, 235, 150, 230);
            iconCol = IM_COL32(160, 255, 200, 255);
            iconStr = ICON_FA_CROSSHAIRS;
        } else {
            haloCol = IM_COL32(140, 150, 170, 40);
            borderCol = isSelected ? IM_COL32(40, 200, 255, 255) : IM_COL32(150, 165, 185, 200);
            iconCol = IM_COL32(210, 220, 235, 255);
            iconStr = ICON_FA_BOX;
        }

        // 1. Soft radiant glow halo
        drawList->AddCircleFilled(screenPos, radius * 1.55f, haloCol);
        if (isSelected || isHovered) {
            drawList->AddCircleFilled(screenPos, radius * 2.1f, (haloCol & 0x00FFFFFF) | 0x22000000);
        }

        // 2. Dark circular background chip (billboard style)
        drawList->AddCircleFilled(screenPos, radius, IM_COL32(20, 24, 30, 235));

        // 3. Border ring
        drawList->AddCircle(screenPos, radius, borderCol, 36, isSelected ? 2.2f : (isHovered ? 1.8f : 1.2f));

        // 4. Centered Crisp Vector Glyph & Font Icon
        if (isPointLight) {
            // Crisp vector lightbulb: bulb sphere + filament core + base + rays
            drawList->AddCircleFilled(ImVec2(screenPos.x, screenPos.y - 1.8f), 4.6f, iconCol);
            drawList->AddCircleFilled(ImVec2(screenPos.x, screenPos.y - 1.8f), 2.2f, IM_COL32(255, 255, 255, 255));
            drawList->AddRectFilled(ImVec2(screenPos.x - 2.2f, screenPos.y + 2.8f), ImVec2(screenPos.x + 2.2f, screenPos.y + 5.5f), iconCol, 1.0f);
            drawList->AddRectFilled(ImVec2(screenPos.x - 1.2f, screenPos.y + 5.5f), ImVec2(screenPos.x + 1.2f, screenPos.y + 7.0f), IM_COL32(180, 190, 205, 255), 0.5f);
            for (int a = 0; a < 6; ++a) {
                float angle = a * (3.14159265f / 3.0f);
                float cosA = std::cos(angle);
                float sinA = std::sin(angle);
                ImVec2 r0(screenPos.x + cosA * 7.5f, screenPos.y - 1.8f + sinA * 7.5f);
                ImVec2 r1(screenPos.x + cosA * 10.5f, screenPos.y - 1.8f + sinA * 10.5f);
                drawList->AddLine(r0, r1, iconCol, 1.5f);
            }
        } else if (isCamera) {
            // Cinema Camera vector icon
            drawList->AddRectFilled(ImVec2(screenPos.x - 6.0f, screenPos.y - 3.5f), ImVec2(screenPos.x + 2.0f, screenPos.y + 4.0f), iconCol, 1.5f);
            drawList->AddTriangleFilled(ImVec2(screenPos.x + 2.0f, screenPos.y - 1.0f), ImVec2(screenPos.x + 6.5f, screenPos.y - 4.5f), ImVec2(screenPos.x + 6.5f, screenPos.y + 3.5f), iconCol);
            drawList->AddCircleFilled(ImVec2(screenPos.x - 4.0f, screenPos.y - 5.5f), 2.2f, iconCol);
            drawList->AddCircleFilled(ImVec2(screenPos.x + 0.0f, screenPos.y - 5.5f), 2.2f, iconCol);
        } else if (isAudio) {
            // Speaker vector icon
            drawList->AddRectFilled(ImVec2(screenPos.x - 5.5f, screenPos.y - 3.0f), ImVec2(screenPos.x - 2.0f, screenPos.y + 3.0f), iconCol, 1.0f);
            drawList->AddTriangleFilled(ImVec2(screenPos.x - 2.0f, screenPos.y - 3.0f), ImVec2(screenPos.x + 2.5f, screenPos.y - 6.0f), ImVec2(screenPos.x + 2.5f, screenPos.y + 6.0f), iconCol);
            drawList->AddCircle(ImVec2(screenPos.x - 1.5f, screenPos.y), 5.5f, iconCol, 12, 1.3f);
        } else if (isSpawn) {
            // Crosshair vector icon
            drawList->AddCircle(screenPos, 4.5f, iconCol, 20, 1.4f);
            drawList->AddLine(ImVec2(screenPos.x - 7.5f, screenPos.y), ImVec2(screenPos.x + 7.5f, screenPos.y), iconCol, 1.4f);
            drawList->AddLine(ImVec2(screenPos.x, screenPos.y - 7.5f), ImVec2(screenPos.x, screenPos.y + 7.5f), iconCol, 1.4f);
        } else {
            // 3D Cube vector icon
            drawList->AddRect(ImVec2(screenPos.x - 4.5f, screenPos.y - 4.5f), ImVec2(screenPos.x + 4.5f, screenPos.y + 4.5f), iconCol, 1.0f, 0, 1.3f);
            drawList->AddLine(ImVec2(screenPos.x - 4.5f, screenPos.y - 4.5f), ImVec2(screenPos.x + 4.5f, screenPos.y + 4.5f), iconCol, 1.0f);
        }

        // 5. Selected or Hovered Floating Info Badge
        if (isSelected || isHovered) {
            std::string nameLabel = entity.Tag.Tag;
            if (isPointLight) {
                char buf[64];
                snprintf(buf, sizeof(buf), " (%.1f cd, %.1fm)", entity.PointLight.Intensity, entity.PointLight.Radius);
                nameLabel += buf;
            }
            ImVec2 lblSize = ImGui::CalcTextSize(nameLabel.c_str());
            ImVec2 badgePos(screenPos.x - lblSize.x * 0.5f, screenPos.y + radius + 5.0f);
            drawList->AddRectFilled(ImVec2(badgePos.x - 5.0f, badgePos.y - 2.0f),
                                    ImVec2(badgePos.x + lblSize.x + 5.0f, badgePos.y + lblSize.y + 2.0f),
                                    IM_COL32(14, 18, 24, 220), 4.0f);
            drawList->AddRect(ImVec2(badgePos.x - 5.0f, badgePos.y - 2.0f),
                              ImVec2(badgePos.x + lblSize.x + 5.0f, badgePos.y + lblSize.y + 2.0f),
                              borderCol, 4.0f, 0, 1.0f);
            drawList->AddText(badgePos, iconCol, nameLabel.c_str());
        }
    }

    // Draw 3D Catmull-Rom Spline Curve & Control Points in Viewport when Spline Points exist
    if (!m_SplinePoints.empty()) {
        for (size_t i = 0; i < m_SplinePoints.size(); ++i) {
            ImVec2 sp;
            if (Gizmo::WorldToScreen(m_SplinePoints[i], viewProj, vw, vh, sp, vx, vy)) {
                drawList->AddCircleFilled(sp, 6.5f, IM_COL32(45, 225, 255, 240));
                drawList->AddCircle(sp, 9.0f, IM_COL32(255, 255, 255, 200), 16, 1.5f);
                char ptLbl[24];
                snprintf(ptLbl, sizeof(ptLbl), "Spline #%zu", i + 1);
                drawList->AddText(ImVec2(sp.x + 10.0f, sp.y - 7.0f), IM_COL32(140, 240, 255, 240), ptLbl);
            }
            if (i + 1 < m_SplinePoints.size()) {
                Vec3 p0 = (i > 0) ? m_SplinePoints[i - 1] : m_SplinePoints[i];
                Vec3 p1 = m_SplinePoints[i];
                Vec3 p2 = m_SplinePoints[i + 1];
                Vec3 p3 = (i + 2 < m_SplinePoints.size()) ? m_SplinePoints[i + 2] : m_SplinePoints[i + 1];
                Vec3 prevPos = p1;
                const int subSteps = 16;
                for (int s = 1; s <= subSteps; ++s) {
                    float t = static_cast<float>(s) / static_cast<float>(subSteps);
                    float t2 = t * t, t3 = t2 * t;
                    Vec3 curPos = (p1 * 2.0f + (p2 - p0) * t +
                                  (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2 +
                                  (-p0 + p1 * 3.0f - p2 * 3.0f + p3) * t3) * 0.5f;
                    ImVec2 sA, sB;
                    if (Gizmo::WorldToScreen(prevPos, viewProj, vw, vh, sA, vx, vy) &&
                        Gizmo::WorldToScreen(curPos, viewProj, vw, vh, sB, vx, vy)) {
                        drawList->AddLine(sA, sB, IM_COL32(55, 235, 180, 225), 2.4f);
                    }
                    prevPos = curPos;
                }
            }
        }
    }

    drawList->PopClipRect();
}

void EditorLayer::DrawViewportDropTarget(float vx, float vy, float vw, float vh, const Camera3D& camera, Scene* scene) {
    if (!scene || !m_Visible || m_ShowProjectManager || m_ShowSplashScreen) return;
    if (vw <= 10.0f || vh <= 10.0f) return;

    // Only activate when a drag & drop payload is in transit inside ImGui
    if (ImGui::GetDragDropPayload() == nullptr) return;

    ImGui::SetNextWindowPos(ImVec2(vx, vy));
    ImGui::SetNextWindowSize(ImVec2(vw, vh));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                             ImGuiWindowFlags_NoBringToFrontOnFocus;

    if (ImGui::Begin("##ViewportDropTargetWindow", nullptr, flags)) {
        ImGui::InvisibleButton("##ViewportDropTargetCanvas", ImVec2(vw, vh));

        if (ImGui::BeginDragDropTarget()) {
            ImDrawList* fg = ImGui::GetForegroundDrawList();
            fg->AddRect(ImVec2(vx + 3.0f, vy + 3.0f), ImVec2(vx + vw - 3.0f, vy + vh - 3.0f),
                        IM_COL32(14, 165, 233, 240), 4.0f, 0, 3.0f);
            fg->AddRectFilled(ImVec2(vx + 3.0f, vy + 3.0f), ImVec2(vx + vw - 3.0f, vy + vh - 3.0f),
                              IM_COL32(14, 165, 233, 28), 4.0f);

            // Centered drop prompt
            ImVec2 center(vx + vw * 0.5f, vy + vh * 0.5f);
            const char* dropText = "+ DROP ASSET TO SPAWN IN 3D WORLD";
            ImVec2 txtSz = ImGui::CalcTextSize(dropText);
            float padX = 22.0f, padY = 10.0f;
            fg->AddRectFilled(ImVec2(center.x - txtSz.x * 0.5f - padX, center.y - txtSz.y * 0.5f - padY),
                              ImVec2(center.x + txtSz.x * 0.5f + padX, center.y + txtSz.y * 0.5f + padY),
                              IM_COL32(14, 17, 24, 245), 6.0f);
            fg->AddRect(ImVec2(center.x - txtSz.x * 0.5f - padX, center.y - txtSz.y * 0.5f - padY),
                        ImVec2(center.x + txtSz.x * 0.5f + padX, center.y + txtSz.y * 0.5f + padY),
                        IM_COL32(14, 165, 233, 255), 6.0f, 0, 1.5f);
            fg->AddText(ImVec2(center.x - txtSz.x * 0.5f, center.y - txtSz.y * 0.5f),
                        IM_COL32(255, 255, 255, 255), dropText);

            auto handleModelDrop = [&](const char* droppedPath) {
                if (droppedPath && m_PolyHaven && scene) {
                    Vec3 rayOrigin = camera.GetPosition();
                    Vec3 rayDir = camera.GetFront();
                    Vec3 spawnPos = rayOrigin + rayDir * 4.0f;
                    if (rayDir.y < -0.05f) {
                        float tGround = (-rayOrigin.y) / rayDir.y;
                        if (tGround > 0.0f && tGround < 50.0f) spawnPos = rayOrigin + rayDir * tGround;
                    }
                    if (spawnPos.y < 0.2f) spawnPos.y = 0.5f;

                    Entity e = m_PolyHaven->ImportCustomModel(droppedPath, *scene, spawnPos);
                    if (e.IsValid()) {
                        SetSelectedEntityID(e.GetID());
                        std::string fname = std::filesystem::path(droppedPath).filename().string();
                        ShowStatusMessage("Spawned 3D Model: " + fname);
                        AddLog("OK", "Spawned 3D Model in Viewport: " + std::string(droppedPath), ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                    }
                }
            };

            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("TEXTURE_ASSET_PATH")) {
                const char* droppedPath = static_cast<const char*>(payload->Data);
                if (droppedPath && scene) {
                    ImVec2 mPos = ImGui::GetMousePos();
                    uint32_t hitID = m_Gizmo.PickEntity(scene, camera, mPos.x, mPos.y, vx, vy, vw, vh);
                    if (hitID == 0) hitID = m_SelectedEntityID;
                    if (hitID != 0) {
                        if (EntityRecord* rec = scene->FindRecord(hitID)) {
                            std::string filename = std::filesystem::path(droppedPath).filename().string();
                            if (rec->HasSkeletalMesh) {
                                rec->SkeletalMesh.AlbedoTexturePath = droppedPath;
                            } else if (rec->HasMesh) {
                                rec->Mesh.ModelPath = droppedPath;
                            }
                            SetSelectedEntityID(hitID);
                            ShowStatusMessage("Applied Texture '" + filename + "' to " + rec->Tag.Tag);
                            AddLog("OK", "Applied Texture to Actor: " + rec->Tag.Tag, ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                        }
                    } else {
                        ShowStatusMessage("Hover over a 3D Actor to drop and apply texture!");
                    }
                }
            }

            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("MATERIAL_ASSET_PATH")) {
                const char* droppedPath = static_cast<const char*>(payload->Data);
                if (droppedPath && scene) {
                    ImVec2 mPos = ImGui::GetMousePos();
                    uint32_t hitID = m_Gizmo.PickEntity(scene, camera, mPos.x, mPos.y, vx, vy, vw, vh);
                    if (hitID == 0) hitID = m_SelectedEntityID;
                    if (hitID != 0) {
                        if (EntityRecord* rec = scene->FindRecord(hitID)) {
                            SetSelectedEntityID(hitID);
                            ShowStatusMessage("Applied Material to " + rec->Tag.Tag);
                        }
                    }
                }
            }

            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("MODEL_ASSET_PATH")) {
                handleModelDrop(static_cast<const char*>(payload->Data));
            }
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("FOLIAGE_MESH_PATH")) {
                handleModelDrop(static_cast<const char*>(payload->Data));
            }
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("CONTENT_BROWSER_ASSET_PATH")) {
                const char* droppedId = static_cast<const char*>(payload->Data);
                if (droppedId && scene) {
                    std::string idStr(droppedId);
                    if (idStr.rfind("prim_", 0) == 0) {
                        Vec3 rayOrigin = camera.GetPosition();
                        Vec3 rayDir = camera.GetFront();
                        Vec3 spawnPos = rayOrigin + rayDir * 4.5f;
                        if (rayDir.y < -0.05f) {
                            float tGround = (-rayOrigin.y) / rayDir.y;
                            if (tGround > 0.0f && tGround < 45.0f) spawnPos = rayOrigin + rayDir * tGround;
                        }
                        if (spawnPos.y < 0.2f) spawnPos.y = 0.5f;

                        if (idStr == "prim_camera") {
                            Entity e = scene->CreateEntity("CameraActor_" + std::to_string(scene->GetEntities().size() + 1));
                            CameraComponent camComp;
                            camComp.FOV = 60.0f;
                            camComp.IsPrimary = true;
                            e.AddCamera(camComp);
                            e.GetTransform().Position = spawnPos + Vec3(0.0f, 0.8f, 0.0f);
                            e.GetTransform().Rotation = { camera.GetPitch(), -(camera.GetYaw() + 90.0f), 0.0f };
                            SetSelectedEntityID(e.GetID());
                            ShowStatusMessage("Spawned: 3D Cinema Camera Actor");
                        } else if (idStr == "prim_light") {
                            Entity e = scene->CreateEntity("Point Light " + std::to_string(scene->GetEntities().size() + 1));
                            e.AddPointLight(PointLightComponent({1.0f, 0.85f, 0.4f}, 3.5f, 12.0f, false));
                            e.GetTransform().Position = spawnPos + Vec3(0.0f, 1.0f, 0.0f);
                            SetSelectedEntityID(e.GetID());
                            ShowStatusMessage("Spawned: Point Light Source");
                        } else if (idStr == "prim_cube") {
                            Entity e = scene->CreateEntity("Cube Actor " + std::to_string(scene->GetEntities().size() + 1));
                            e.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::RelicCyberGold, true, 1.0f));
                            e.GetTransform().Position = spawnPos;
                            SetSelectedEntityID(e.GetID());
                            ShowStatusMessage("Spawned: Cube Actor");
                        } else if (idStr == "prim_sphere") {
                            Entity e = scene->CreateEntity("Sphere Actor " + std::to_string(scene->GetEntities().size() + 1));
                            e.AddMesh(MeshComponent(MeshShape::Sphere, PBRMaterialType::RelicCyberGold, true, 1.0f));
                            e.GetTransform().Position = spawnPos;
                            SetSelectedEntityID(e.GetID());
                            ShowStatusMessage("Spawned: Sphere Actor");
                        } else if (idStr == "prim_cyl") {
                            Entity e = scene->CreateEntity("Cylinder Actor " + std::to_string(scene->GetEntities().size() + 1));
                            e.AddMesh(MeshComponent(MeshShape::Cylinder, PBRMaterialType::PillarMarble, true, 1.0f));
                            e.GetTransform().Position = spawnPos;
                            SetSelectedEntityID(e.GetID());
                            ShowStatusMessage("Spawned: Cylinder Actor");
                        } else if (idStr == "prim_plane") {
                            Entity e = scene->CreateEntity("Plane Actor " + std::to_string(scene->GetEntities().size() + 1));
                            e.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 1.0f));
                            e.GetTransform().Scale = Vec3(4.0f, 0.1f, 4.0f);
                            e.GetTransform().Position = spawnPos;
                            SetSelectedEntityID(e.GetID());
                            ShowStatusMessage("Spawned: Plane Actor");
                        }
                    }
                }
            }
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("POLYHAVEN_ASSET_ID")) {
                const char* assetId = static_cast<const char*>(payload->Data);
                if (assetId && m_PolyHaven && scene) {
                    Vec3 rayOrigin = camera.GetPosition();
                    Vec3 rayDir = camera.GetFront();
                    Vec3 spawnPos = rayOrigin + rayDir * 4.0f;
                    if (rayDir.y < -0.05f) {
                        float tGround = (-rayOrigin.y) / rayDir.y;
                        if (tGround > 0.0f && tGround < 50.0f) spawnPos = rayOrigin + rayDir * tGround;
                    }
                    if (spawnPos.y < 0.0f) spawnPos.y = 0.0f;

                    if (PolyHavenAsset* asset = m_PolyHaven->FindAssetMutable(assetId)) {
                        if (asset->IsDownloaded) {
                            Entity spawned = m_PolyHaven->InstantiateInScene(*asset, *scene, spawnPos);
                            if (spawned.IsValid()) {
                                SetSelectedEntityID(spawned.GetID());
                                AddLog("OK", "Dropped & Spawned Poly Haven PBR model: " + asset->Name, ImVec4(0.3f, 0.95f, 0.4f, 1.0f));
                                ShowStatusMessage("Added from Poly Haven: " + asset->Name);
                            }
                        } else if (!asset->IsDownloading) {
                            std::string assetName = asset->Name;
                            m_PolyHaven->DownloadAndInstantiateAsset(*asset, *scene, spawnPos, [this, assetName](bool success, Entity spawned) {
                                if (spawned.IsValid()) SetSelectedEntityID(spawned.GetID());
                                AddLog(success ? "OK" : "INFO", (success ? "Downloaded & Dropped Poly Haven PBR model: " : "Spawned Poly Haven Actor: ") + assetName,
                                       success ? ImVec4(0.3f, 0.95f, 0.4f, 1.0f) : ImVec4(0.95f, 0.85f, 0.35f, 1.0f));
                                ShowStatusMessage("Added from Poly Haven: " + assetName);
                            });
                        }
                    }
                }
            }
            ImGui::EndDragDropTarget();
        }
    }
    ImGui::End();
}


} // namespace Hela
