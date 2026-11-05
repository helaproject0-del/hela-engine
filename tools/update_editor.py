import sys

with open("src/Editor/EditorLayer.cpp", "r", encoding="utf-8") as f:
    content = f.read()

# 1. Update Mode selector in menu bar
old_mode_menu = """            for (int m = 0; m < 5; ++m) {
                if (ImGui::MenuItem(ue5Modes[m], nullptr, m_EditorMode == m)) {
                    m_EditorMode = m;
                    m_TerrainPaintMode = (m == 1);
                    m_FoliagePaintMode = (m == 2);
                    ShowStatusMessage(std::string("Switched to ") + ue5Modes[m]);
                }
            }"""

new_mode_menu = """            for (int m = 0; m < 5; ++m) {
                if (ImGui::MenuItem(ue5Modes[m], nullptr, m_EditorMode == m)) {
                    SetEditorMode(m);
                    ShowStatusMessage(std::string("Switched to ") + ue5Modes[m]);
                }
            }"""

if old_mode_menu in content:
    content = content.replace(old_mode_menu, new_mode_menu)
    print("Mode menu updated.")
else:
    print("WARN: old_mode_menu not found.")

# 2. Add SetEditorMode implementation before DrawLeftSidebar
set_editor_mode_impl = """void EditorLayer::SetEditorMode(int mode) {
    m_EditorMode = std::clamp(mode, 0, 4);
    m_TerrainPaintMode = (m_EditorMode == 1);
    m_FoliagePaintMode = (m_EditorMode == 2);

    // Request auto sidebar tab switch (0: Details, 1: Landscape, 2: Foliage, 4: Animation)
    if (m_EditorMode == 1) {
        m_RequestLeftSidebarTab = 1;
    } else if (m_EditorMode == 2) {
        m_RequestLeftSidebarTab = 2;
    } else if (m_EditorMode == 4) {
        m_RequestLeftSidebarTab = 4;
    } else {
        m_RequestLeftSidebarTab = 0; // Details for Select and Modeling
    }
}

"""

old_draw_left = "void EditorLayer::DrawLeftSidebar(Scene* scene, Renderer3D& renderer, Camera3D& camera, float deltaTime, AudioEngine* audio) {"
if old_draw_left in content:
    content = content.replace(old_draw_left, set_editor_mode_impl + old_draw_left)
    print("SetEditorMode added before DrawLeftSidebar.")
else:
    print("WARN: DrawLeftSidebar not found.")

# 3. Update Tab selection flags in Left Sidebar
old_details_tab = """            // =================================================================
            // TAB 1: UNREAL ENGINE 5 DETAILS PANEL
            // =================================================================
            if (ImGui::BeginTabItem(ICON_FA_SLIDERS_H " Details")) {"""

new_details_tab = """            // =================================================================
            // TAB 1: UNREAL ENGINE 5 DETAILS PANEL
            // =================================================================
            ImGuiTabItemFlags detailsTabFlags = (m_RequestLeftSidebarTab == 0) ? ImGuiTabItemFlags_SetSelected : 0;
            if (ImGui::BeginTabItem(ICON_FA_SLIDERS_H " Details", nullptr, detailsTabFlags)) {"""

if old_details_tab in content:
    content = content.replace(old_details_tab, new_details_tab)
    print("Details tab updated.")
else:
    print("WARN: old_details_tab not found.")

old_landscape_tab = """            // =================================================================
            // TAB: 3D HEIGHTMAP TERRAIN (UE5 Landscape Sculpt & Paint)
            // =================================================================
            ImGuiTabItemFlags landscapeTabFlags = (m_EditorMode == 1 || m_TerrainPaintMode) ? ImGuiTabItemFlags_SetSelected : 0;
            if (ImGui::BeginTabItem(ICON_FA_MOUNTAIN " Landscape", nullptr, landscapeTabFlags)) {"""

new_landscape_tab = """            // =================================================================
            // TAB: 3D HEIGHTMAP TERRAIN (UE5 Landscape Sculpt & Paint)
            // =================================================================
            ImGuiTabItemFlags landscapeTabFlags = (m_RequestLeftSidebarTab == 1) ? ImGuiTabItemFlags_SetSelected : 0;
            if (ImGui::BeginTabItem(ICON_FA_MOUNTAIN " Landscape", nullptr, landscapeTabFlags)) {"""

if old_landscape_tab in content:
    content = content.replace(old_landscape_tab, new_landscape_tab)
    print("Landscape tab flag updated.")
else:
    print("WARN: old_landscape_tab not found.")

old_foliage_tab = """            // =================================================================
            // TAB: INTERACTIVE FOLIAGE PAINTER (PROCEDURAL & CUSTOM 3D MESH)
            // =================================================================
            ImGuiTabItemFlags foliageTabFlags = (m_EditorMode == 2 || m_FoliagePaintMode) ? ImGuiTabItemFlags_SetSelected : 0;
            if (ImGui::BeginTabItem(ICON_FA_TREE " Foliage", nullptr, foliageTabFlags)) {"""

new_foliage_tab = """            // =================================================================
            // TAB: INTERACTIVE FOLIAGE PAINTER (PROCEDURAL & CUSTOM 3D MESH)
            // =================================================================
            ImGuiTabItemFlags foliageTabFlags = (m_RequestLeftSidebarTab == 2) ? ImGuiTabItemFlags_SetSelected : 0;
            if (ImGui::BeginTabItem(ICON_FA_TREE " Foliage", nullptr, foliageTabFlags)) {"""

if old_foliage_tab in content:
    content = content.replace(old_foliage_tab, new_foliage_tab)
    print("Foliage tab flag updated.")
else:
    print("WARN: old_foliage_tab not found.")

old_anim_tab = """            // =================================================================
            // TAB: SKELETAL ANIMATION CONTROLLER
            // =================================================================
            if (ImGui::BeginTabItem(ICON_FA_USER " Animation")) {"""

new_anim_tab = """            // =================================================================
            // TAB: SKELETAL ANIMATION CONTROLLER
            // =================================================================
            ImGuiTabItemFlags animTabFlags = (m_RequestLeftSidebarTab == 4) ? ImGuiTabItemFlags_SetSelected : 0;
            if (ImGui::BeginTabItem(ICON_FA_USER " Animation", nullptr, animTabFlags)) {"""

if old_anim_tab in content:
    content = content.replace(old_anim_tab, new_anim_tab)
    print("Animation tab flag updated.")
else:
    print("WARN: old_anim_tab not found.")

# Reset m_RequestLeftSidebarTab after left sidebar tabs
old_end_left_tabs = """                    for (const auto& bone : skel.Bones) {
                        std::string indent(bone.ParentID < 0 ? 0 : 2, ' ');
                        ImGui::Text("%s- [%d] %s (Parent: %d)", indent.c_str(), bone.ID, bone.Name.c_str(), bone.ParentID);
                    }
                }
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();"""

new_end_left_tabs = """                    for (const auto& bone : skel.Bones) {
                        std::string indent(bone.ParentID < 0 ? 0 : 2, ' ');
                        ImGui::Text("%s- [%d] %s (Parent: %d)", indent.c_str(), bone.ID, bone.Name.c_str(), bone.ParentID);
                    }
                }
                ImGui::EndTabItem();
            }
            m_RequestLeftSidebarTab = -1; // Reset one-shot mode tab switch request
            ImGui::EndTabBar();"""

if old_end_left_tabs in content:
    content = content.replace(old_end_left_tabs, new_end_left_tabs)
    print("Reset m_RequestLeftSidebarTab inserted.")
else:
    print("WARN: old_end_left_tabs not found.")

# 4. Enhance Landscape Tab with Unreal Dev Grid Toggle, Presets, and 4 PBR Layers UI
old_landscape_body_target = """                    if (ImGui::Checkbox("Enable Landscape Editing Mode", &m_TerrainPaintMode))
                        m_EditorMode = m_TerrainPaintMode ? 1 : 0;"""

new_landscape_body = """                    // --- Unreal Engine 5 Dev Grid & Layer Display Style ---
                    bool useDevGrid = terrain->GetUseDevGrid();
                    ImGui::TextColored(ImVec4(0.3f, 0.8f, 1.0f, 1.0f), "Landscape Material Mode:");
                    if (ImGui::RadioButton(" Unreal Dev Grid (Gray & White Checkers)", useDevGrid)) {
                        terrain->SetUseDevGrid(true);
                    }
                    if (ImGui::RadioButton(" Realistic PBR Textures (Multi-Layer Splats)", !useDevGrid)) {
                        terrain->SetUseDevGrid(false);
                    }

                    ImGui::TextDisabled("Quick Ground Presets:");
                    if (ImGui::Button(" Dev Grid ", ImVec2(95.0f, 24.0f))) {
                        terrain->ApplyDefaultGridPreset();
                        ShowStatusMessage("Applied Unreal Engine 5 Dev Grid Preset");
                    }
                    ImGui::SameLine();
                    if (ImGui::Button(" TLOU Ground ", ImVec2(105.0f, 24.0f))) {
                        terrain->ApplyOvergrownQuarantinePreset();
                        ShowStatusMessage("Applied The Last of Us Ground Preset");
                    }
                    ImGui::SameLine();
                    if (ImGui::Button(" Wilderness ", ImVec2(100.0f, 24.0f))) {
                        terrain->ApplyWildernessPreset();
                        ShowStatusMessage("Applied Wilderness Ground Preset");
                    }

                    ImGui::Separator();
                    if (ImGui::Checkbox("Enable Landscape Editing Mode", &m_TerrainPaintMode)) {
                        SetEditorMode(m_TerrainPaintMode ? 1 : 0);
                    }"""

if old_landscape_body_target in content:
    content = content.replace(old_landscape_body_target, new_landscape_body)
    print("Landscape body updated with dev grid & presets.")
else:
    print("WARN: old_landscape_body_target not found.")

# Update the Paint Material section in Landscape Tab to show custom layers
old_paint_section = """                    } else if (m_TerrainToolMode == 3) { // Paint Material
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.35f, 0.75f, 1.0f, 1.0f));
                        ImGui::TextWrapped("Tool: PAINT LAYERS (PBR Texture Splats)");
                        ImGui::PopStyleColor();
                        const char* paintLayers[] = {"Grass", "Dirt", "Rock", "Snow"};
                        ImGui::SetNextItemWidth(260.0f);
                        ImGui::Combo("Material Layer", &m_TerrainPaintLayer, paintLayers, IM_ARRAYSIZE(paintLayers));
                        ImGui::TextDisabled("Viewport: Hold LMB to paint; Hold Shift + LMB to erase.");
                        if (ImGui::Button("Clear Material Paint", ImVec2(260.0f, 25.0f))) {
                            terrain->ClearMaterialPaint();
                        }"""

new_paint_section = """                    } else if (m_TerrainToolMode == 3) { // Paint Material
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
                        }"""

if old_paint_section in content:
    content = content.replace(old_paint_section, new_paint_section)
    print("Paint section updated with 4 layer inspectors.")
else:
    print("WARN: old_paint_section not found.")

# 5. Add UE5 Shift+1..5 Shortcuts and Play-Mode Protection in Viewport handling
old_viewport_input = """    // Viewport Hotkeys for Gizmo modes & Scene Management
    if (!io.WantTextInput) {
        bool rmbDown = ImGui::IsMouseDown(ImGuiMouseButton_Right);
        if (!rmbDown) {
            if (ImGui::IsKeyPressed(ImGuiKey_W)) m_Gizmo.SetOperation(GizmoOperation::Translate);
            if (ImGui::IsKeyPressed(ImGuiKey_E)) m_Gizmo.SetOperation(GizmoOperation::Rotate);
            if (ImGui::IsKeyPressed(ImGuiKey_R)) m_Gizmo.SetOperation(GizmoOperation::Scale);
        }
        if (ImGui::IsKeyPressed(ImGuiKey_F)) FocusOnEntity(scene, camera);

        if (io.KeyCtrl) {"""

new_viewport_input = """    const bool isPlayMode = (scene && scene->GetState() == SceneState::Play);
    const bool editingAllowed = !isPlayMode && m_Visible && !m_ShowInGamePauseMenu && !m_StandaloneGameMode;

    // Unreal Engine Mode Hotkeys: Shift+1 (Select), Shift+2 (Landscape), Shift+3 (Foliage), Shift+4 (Modeling), Shift+5 (Animation)
    if (!io.WantTextInput && io.KeyShift && !io.KeyCtrl && !io.KeyAlt) {
        if (ImGui::IsKeyPressed(ImGuiKey_1)) { SetEditorMode(0); ShowStatusMessage("Mode: Select (Shift+1)"); }
        else if (ImGui::IsKeyPressed(ImGuiKey_2)) { SetEditorMode(1); ShowStatusMessage("Mode: Landscape (Shift+2)"); }
        else if (ImGui::IsKeyPressed(ImGuiKey_3)) { SetEditorMode(2); ShowStatusMessage("Mode: Foliage (Shift+3)"); }
        else if (ImGui::IsKeyPressed(ImGuiKey_4)) { SetEditorMode(3); ShowStatusMessage("Mode: Modeling (Shift+4)"); }
        else if (ImGui::IsKeyPressed(ImGuiKey_5)) { SetEditorMode(4); ShowStatusMessage("Mode: Animation (Shift+5)"); }
    }

    // Viewport Hotkeys for Gizmo modes & Scene Management (strictly disabled in Play Mode)
    if (!io.WantTextInput && editingAllowed) {
        bool rmbDown = ImGui::IsMouseDown(ImGuiMouseButton_Right);
        if (!rmbDown) {
            if (ImGui::IsKeyPressed(ImGuiKey_W)) m_Gizmo.SetOperation(GizmoOperation::Translate);
            if (ImGui::IsKeyPressed(ImGuiKey_E)) m_Gizmo.SetOperation(GizmoOperation::Rotate);
            if (ImGui::IsKeyPressed(ImGuiKey_R)) m_Gizmo.SetOperation(GizmoOperation::Scale);
        }
        if (ImGui::IsKeyPressed(ImGuiKey_F)) FocusOnEntity(scene, camera);

        if (io.KeyCtrl) {"""

if old_viewport_input in content:
    content = content.replace(old_viewport_input, new_viewport_input)
    print("Viewport input and hotkeys updated.")
else:
    print("WARN: old_viewport_input not found.")

# Update picking, grid, and gizmo
old_picking_block = """    // Interactive Viewport Mouse Raycast Picking
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        if (m_ViewportHovered && !m_Gizmo.IsInteracting() && !m_TerrainPaintMode && !m_FoliagePaintMode) {
            if (!io.WantCaptureMouse) {
                uint32_t pickedID = m_Gizmo.PickEntity(scene, camera, mouse.x, mouse.y, viewportX, viewportY, viewportW, viewportH);
                if (pickedID != 0) {
                    m_SelectedEntityID = pickedID;
                }
            }
        }
    }

    // Hotkey [G] for toggling 3D Editor Floor Grid
    if (!io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_G)) {
        ToggleEditorGrid();
        ShowStatusMessage(m_ShowEditorGrid ? "Editor Grid Enabled" : "Editor Grid Hidden");
    }

    // 1. Draw 3D Infinite Editor Floor Grid (drawn behind Gizmo & UI)
    DrawEditorGrid(viewportX, viewportY, viewportW, viewportH, camera);

    // 2. Render & Update 3D Transform Gizmo and Entity Bounding Box
    if (!m_TerrainPaintMode && !m_FoliagePaintMode)
        m_Gizmo.UpdateAndRender(scene, m_SelectedEntityID, camera, viewportX, viewportY, viewportW, viewportH);"""

new_picking_block = """    // Interactive Viewport Mouse Raycast Picking (strictly disabled in Play Mode)
    if (editingAllowed && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        if (m_ViewportHovered && !m_Gizmo.IsInteracting() && !m_TerrainPaintMode && !m_FoliagePaintMode) {
            if (!io.WantCaptureMouse) {
                uint32_t pickedID = m_Gizmo.PickEntity(scene, camera, mouse.x, mouse.y, viewportX, viewportY, viewportW, viewportH);
                if (pickedID != 0) {
                    m_SelectedEntityID = pickedID;
                }
            }
        }
    }

    // Hotkey [G] for toggling 3D Editor Floor Grid
    if (editingAllowed && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_G)) {
        ToggleEditorGrid();
        ShowStatusMessage(m_ShowEditorGrid ? "Editor Grid Enabled" : "Editor Grid Hidden");
    }

    // 1. Draw 3D Infinite Editor Floor Grid (drawn behind Gizmo & UI, only when editing)
    if (editingAllowed) {
        DrawEditorGrid(viewportX, viewportY, viewportW, viewportH, camera);
    }

    // 2. Render & Update 3D Transform Gizmo and Entity Bounding Box (only when editing)
    if (editingAllowed && !m_TerrainPaintMode && !m_FoliagePaintMode)
        m_Gizmo.UpdateAndRender(scene, m_SelectedEntityID, camera, viewportX, viewportY, viewportW, viewportH);"""

if old_picking_block in content:
    content = content.replace(old_picking_block, new_picking_block)
    print("Picking, grid, and gizmo updated with editingAllowed check.")
else:
    print("WARN: old_picking_block not found.")

# Update landscape brush active check and add floating badge
old_landscape_active = """    // Unreal-Style Interactive Landscape Sculpt & Paint Brush
    Terrain* paintTerrain = renderer.GetTerrain();
    const bool landscapeActive = (m_EditorMode == 1 || m_TerrainPaintMode) && paintTerrain && m_ViewportHovered;"""

new_landscape_active = """    // Unreal-Style Interactive Landscape Sculpt & Paint Brush (strictly disabled in Play Mode)
    Terrain* paintTerrain = renderer.GetTerrain();
    const bool landscapeActive = editingAllowed && (m_EditorMode == 1 || m_TerrainPaintMode) && paintTerrain && m_ViewportHovered;"""

if old_landscape_active in content:
    content = content.replace(old_landscape_active, new_landscape_active)
    print("Landscape active check updated.")
else:
    print("WARN: old_landscape_active not found.")

# Update foliage painter active check
old_foliage_active = """    // Interactive Foliage Painter strokes & emerald neon brush ring
    FoliageSystem* foliageSys = renderer.GetFoliageSystem();
    const bool foliageActive = (m_EditorMode == 2 || m_FoliagePaintMode) && foliageSys && m_ViewportHovered;"""

new_foliage_active = """    // Interactive Foliage Painter strokes & emerald neon brush ring (strictly disabled in Play Mode)
    FoliageSystem* foliageSys = renderer.GetFoliageSystem();
    const bool foliageActive = editingAllowed && (m_EditorMode == 2 || m_FoliagePaintMode) && foliageSys && m_ViewportHovered;"""

if old_foliage_active in content:
    content = content.replace(old_foliage_active, new_foliage_active)
    print("Foliage active check updated.")
else:
    print("WARN: old_foliage_active not found.")

# Add tool badge above landscape brush ring
old_brush_draw = """                    brushDraw->AddCircle(center, screenRadius, brushColor, 48, 2.0f);
                    brushDraw->AddCircle(center, screenRadius * 0.65f, (brushColor & 0x00FFFFFF) | 0x4B000000, 48, 1.0f);
                    brushDraw->AddCircleFilled(center, 3.5f, brushColor);"""

new_brush_draw = """                    brushDraw->AddCircle(center, screenRadius, brushColor, 48, 2.0f);
                    brushDraw->AddCircle(center, screenRadius * 0.65f, (brushColor & 0x00FFFFFF) | 0x4B000000, 48, 1.0f);
                    brushDraw->AddCircleFilled(center, 3.5f, brushColor);

                    // Floating Tool Mode Indicator Badge above brush ring
                    const char* toolBadge = "Sculpt: Raise [LMB]";
                    if (m_TerrainToolMode == 0 && invert) toolBadge = "Sculpt: Lower [Shift+LMB]";
                    else if (m_TerrainToolMode == 1) toolBadge = "Smooth: Soften [LMB]";
                    else if (m_TerrainToolMode == 2) toolBadge = "Flatten: Plateau [LMB] (Alt=Sample)";
                    else if (m_TerrainToolMode == 3) {
                        static char paintBuf[128];
                        snprintf(paintBuf, sizeof(paintBuf), "Paint: %s", paintTerrain->GetLayer(m_TerrainPaintLayer).Name.c_str());
                        toolBadge = paintBuf;
                    }
                    ImVec2 textSize = ImGui::CalcTextSize(toolBadge);
                    ImVec2 badgePos = ImVec2(center.x - textSize.x * 0.5f, center.y - screenRadius - 20.0f);
                    brushDraw->AddRectFilled(ImVec2(badgePos.x - 6.0f, badgePos.y - 3.0f),
                                            ImVec2(badgePos.x + textSize.x + 6.0f, badgePos.y + textSize.y + 3.0f),
                                            IM_COL32(14, 18, 24, 220), 4.0f);
                    brushDraw->AddText(badgePos, brushColor, toolBadge);"""

if old_brush_draw in content:
    content = content.replace(old_brush_draw, new_brush_draw)
    print("Brush draw updated with floating tool mode badge.")
else:
    print("WARN: old_brush_draw not found.")

with open("src/Editor/EditorLayer.cpp", "w", encoding="utf-8") as f:
    f.write(content)

print("Finished updating src/Editor/EditorLayer.cpp")
