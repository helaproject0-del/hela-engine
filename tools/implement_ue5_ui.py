import sys
import re

with open("src/Editor/EditorLayer.cpp", "r", encoding="utf-8") as f:
    content = f.read()

# 1. Update Outliner Icons
old_outliner_icons = """                        // Determine UE5 semantic Actor classification
                        const char* icon = "";
                        const char* typeBadge = "Actor";
                        ImVec4 badgeCol = ImVec4(0.60f, 0.65f, 0.75f, 1.0f);

                        if (entity.HasMesh && entity.Mesh.Shape == MeshShape::CustomModel) {
                            icon = "";
                            typeBadge = "StaticMeshActor";
                            badgeCol = ImVec4(0.42f, 0.68f, 0.88f, 1.0f);
                        } else if (entity.HasPointLight && entity.HasMesh) {
                            icon = "";
                            typeBadge = "BrazierLight";
                            badgeCol = ImVec4(0.88f, 0.62f, 0.38f, 1.0f);
                        } else if (entity.HasPointLight) {
                            icon = "";
                            typeBadge = "PointLight";
                            badgeCol = ImVec4(0.90f, 0.79f, 0.42f, 1.0f);
                        } else if (entity.HasMesh && entity.Mesh.Shape == MeshShape::Cylinder) {
                            icon = "";
                            typeBadge = "StaticMeshActor";
                            badgeCol = ImVec4(0.42f, 0.68f, 0.88f, 1.0f);
                        } else if (entity.HasMesh) {
                            icon = "";
                            typeBadge = "StaticMeshActor";
                            badgeCol = ImVec4(0.42f, 0.68f, 0.88f, 1.0f);
                        } else if (entity.HasInteractive) {
                            icon = "";
                            typeBadge = "InteractiveProp";
                            badgeCol = ImVec4(0.45f, 0.82f, 0.62f, 1.0f);
                        }"""

new_outliner_icons = """                        // Determine UE5 semantic Actor classification with colorful icons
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
                        }"""

if old_outliner_icons in content:
    content = content.replace(old_outliner_icons, new_outliner_icons)
    print("Outliner icons updated.")
else:
    print("WARN: old_outliner_icons not found.")

# 2. Add Call to DrawViewportActorBillboards in OnImGuiRender
old_grid_call = """    // 1. Draw 3D Infinite Editor Floor Grid (drawn behind Gizmo & UI, only when editing)
    if (editingAllowed) {
        DrawEditorGrid(viewportX, viewportY, viewportW, viewportH, camera);
    }

    // 2. Render & Update 3D Transform Gizmo and Entity Bounding Box (only when editing)
    if (editingAllowed && !m_TerrainPaintMode && !m_FoliagePaintMode)
        m_Gizmo.UpdateAndRender(scene, m_SelectedEntityID, camera, viewportX, viewportY, viewportW, viewportH);"""

new_grid_call = """    // 1. Draw 3D Infinite Editor Floor Grid (drawn behind Gizmo & UI, only when editing)
    if (editingAllowed) {
        DrawEditorGrid(viewportX, viewportY, viewportW, viewportH, camera);
    }

    // 2. Draw 3D Viewport Actor Billboards (Lights, Cameras, Audio, Spawns - UE5 style)
    if (editingAllowed && m_ShowActorBillboards) {
        DrawViewportActorBillboards(viewportX, viewportY, viewportW, viewportH, camera, scene);
    }

    // 3. Render & Update 3D Transform Gizmo and Entity Bounding Box (only when editing)
    if (editingAllowed && !m_TerrainPaintMode && !m_FoliagePaintMode)
        m_Gizmo.UpdateAndRender(scene, m_SelectedEntityID, camera, viewportX, viewportY, viewportW, viewportH);"""

if old_grid_call in content:
    content = content.replace(old_grid_call, new_grid_call)
    print("DrawViewportActorBillboards call added.")
else:
    print("WARN: old_grid_call not found.")

# 3. Update Point Light Collapsing Header in Details panel
old_omni_header = """                    if (selected->HasPointLight) {
                        if (ImGui::CollapsingHeader("OmniLight3D Component", ImGuiTreeNodeFlags_DefaultOpen)) {"""

new_omni_header = """                    if (selected->HasPointLight) {
                        if (ImGui::CollapsingHeader(ICON_FA_LIGHTBULB " Point Light Component (OmniLight3D)", ImGuiTreeNodeFlags_DefaultOpen)) {"""

if old_omni_header in content:
    content = content.replace(old_omni_header, new_omni_header)
    print("Point light header updated.")
else:
    print("WARN: old_omni_header not found.")

# 4. Implement NavigateContentTo and DrawViewportActorBillboards and DrawContentBrowser
helper_implementations = """// =============================================================================
// Navigate Content Path Helper
// =============================================================================
void EditorLayer::NavigateContentTo(const std::string& path) {
    if (path.empty()) return;
    m_ContentBrowserPath = path;
    if (m_ContentHistoryIndex < static_cast<int>(m_ContentHistory.size()) - 1) {
        m_ContentHistory.erase(m_ContentHistory.begin() + m_ContentHistoryIndex + 1, m_ContentHistory.end());
    }
    m_ContentHistory.push_back(path);
    m_ContentHistoryIndex = static_cast<int>(m_ContentHistory.size()) - 1;
}

// =============================================================================
// Unreal Engine 5 3D Viewport Actor Billboards (Lights, Cameras, Audio, Spawns)
// =============================================================================
void EditorLayer::DrawViewportActorBillboards(float vx, float vy, float vw, float vh, const Camera3D& camera, Scene* scene) {
    if (!scene || vw <= 10.0f || vh <= 10.0f) return;

    ImDrawList* drawList = ImGui::GetForegroundDrawList();
    const Mat4 projection = Mat4::Perspective(ToRadians(55.0f), vw / vh, 0.1f, 150.0f);
    const Mat4 viewProj = projection * camera.GetViewMatrix();
    const Vec3 camPos = camera.GetPosition();
    const ImVec2 mousePos = ImGui::GetIO().MousePos;
    const bool canClick = m_ViewportHovered && !m_Gizmo.IsInteracting() && !m_TerrainPaintMode && !m_FoliagePaintMode && !ImGui::GetIO().WantCaptureMouse;

    uint32_t hoveredActorID = 0;

    for (const auto& entity : scene->GetEntities()) {
        if (!entity.Tag.Active) continue;

        bool isPointLight = entity.HasPointLight;
        bool isCamera = (entity.Tag.Tag.find("Camera") != std::string::npos);
        bool isAudio = (entity.Tag.Tag.find("Audio") != std::string::npos || entity.Tag.Tag.find("Sound") != std::string::npos);
        bool isSpawn = (entity.Tag.Tag.find("Spawn") != std::string::npos || entity.Tag.Tag.find("PlayerStart") != std::string::npos);

        // Only draw 3D billboard if it has a light/audio/camera/spawn OR has no 3D mesh
        if (!isPointLight && !isCamera && !isAudio && !isSpawn && entity.HasMesh) continue;

        Vec3 worldPos = scene->GetWorldPosition(entity.ID);
        float dist = (worldPos - camPos).Length();
        if (dist < 0.2f || dist > 120.0f) continue;

        ImVec2 screenPos;
        if (!Gizmo::WorldToScreen(worldPos, viewProj, vw, vh, screenPos, vx, vy)) continue;

        const bool isSelected = (m_SelectedEntityID == entity.ID);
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

        // 2. Dark circular background chip (Unreal Engine 5 billboard style)
        drawList->AddCircleFilled(screenPos, radius, IM_COL32(20, 24, 30, 235));

        // 3. Border ring
        drawList->AddCircle(screenPos, radius, borderCol, 36, isSelected ? 2.2f : (isHovered ? 1.8f : 1.2f));

        // 4. Centered FontAwesome Icon Glyph
        ImVec2 icoSize = ImGui::CalcTextSize(iconStr);
        ImVec2 icoPos(screenPos.x - icoSize.x * 0.5f, screenPos.y - icoSize.y * 0.5f);
        drawList->AddText(icoPos, iconCol, iconStr);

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
}

// =============================================================================
// Unreal Engine 5 Next-Gen Content Browser
// =============================================================================
void EditorLayer::DrawContentBrowser(Scene* scene, const Camera3D& camera) {
    ImGuiIO& io = ImGui::GetIO();
    Vec3 spawnPos = camera.GetPosition() + camera.GetFront() * 3.5f;
    if (spawnPos.y < 0.2f) spawnPos.y = 0.5f;

    // --- Top Navigation & Toolbar Bar ---
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7.0f, 3.0f));

    // Toggle Left Folder Tree Button
    if (ImGui::Button(m_ShowFolderTree ? (ICON_FA_LIST " Hide Tree") : (ICON_FA_FOLDER_OPEN " Show Tree"))) {
        m_ShowFolderTree = !m_ShowFolderTree;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Toggle Unreal Folder Hierarchy Tree");
    ImGui::SameLine();

    // Breadcrumb path buttons
    ImGui::TextDisabled("Location:");
    ImGui::SameLine();
    if (ImGui::SmallButton(ICON_FA_DATABASE " Content")) {
        NavigateContentTo("assets");
    }
    ImGui::SameLine();

    if (m_ContentBrowserPath != "assets" && m_ContentBrowserPath != "primitives") {
        std::string rel = m_ContentBrowserPath;
        if (rel.rfind("assets/", 0) == 0) rel = rel.substr(7);
        size_t start = 0;
        std::string accumulated = "assets";
        while (start < rel.size()) {
            size_t slash = rel.find('/', start);
            std::string part = (slash == std::string::npos) ? rel.substr(start) : rel.substr(start, slash - start);
            accumulated += "/" + part;
            ImGui::TextDisabled(">");
            ImGui::SameLine();
            if (ImGui::SmallButton(part.c_str())) {
                NavigateContentTo(accumulated);
            }
            ImGui::SameLine();
            if (slash == std::string::npos) break;
            start = slash + 1;
        }
    } else if (m_ContentBrowserPath == "primitives") {
        ImGui::TextDisabled(">");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.4f, 0.85f, 1.0f, 1.0f), "BasicShapes");
        ImGui::SameLine();
    }

    // Search bar with hint
    ImGui::SameLine(ImGui::GetWindowWidth() - 440.0f);
    ImGui::SetNextItemWidth(170.0f);
    ImGui::InputTextWithHint("##CBSearch", ICON_FA_SEARCH " Filter Assets...", m_ContentSearchFilter, sizeof(m_ContentSearchFilter));
    ImGui::SameLine();

    // Tile Size zoom slider
    ImGui::SetNextItemWidth(85.0f);
    ImGui::SliderFloat("##TileZoom", &m_ContentThumbnailSize, 80.0f, 190.0f, "%.0fpx");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Thumbnail Grid Size");
    ImGui::SameLine();

    // Import 3D Asset Button
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.08f, 0.42f, 0.78f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.12f, 0.50f, 0.88f, 1.0f));
    if (ImGui::Button(ICON_FA_DOWNLOAD " Import...")) {
        m_ShowImportModelModal = true;
    }
    ImGui::PopStyleColor(2);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Import .fbx, .gltf, .obj, .glb Model into Project");

    ImGui::SameLine();
    if (ImGui::Button(" Hide ")) {
        m_ShowContentDrawer = false;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Minimize Content Drawer (Ctrl+Space)");

    ImGui::PopStyleVar(2);
    ImGui::Separator();

    // --- Content Browser Body (Folder Tree on Left, Grid on Right) ---
    float availW = ImGui::GetContentRegionAvail().x;
    float availH = ImGui::GetContentRegionAvail().y - 24.0f; // leave room for bottom status bar

    float treeW = m_ShowFolderTree ? std::clamp(m_FolderTreeWidth, 140.0f, 300.0f) : 0.0f;
    float gridW = m_ShowFolderTree ? (availW - treeW - 8.0f) : availW;

    // LEFT PANEL: Unreal Engine 5 Folder Hierarchy Tree
    if (m_ShowFolderTree) {
        ImGui::BeginChild("##CBFolderTreePane", ImVec2(treeW, availH), true);
        ImGui::TextColored(ImVec4(0.7f, 0.75f, 0.85f, 1.0f), ICON_FA_FOLDER_OPEN " CONTENT FOLDERS");
        ImGui::Separator();

        auto drawFolderNode = [&](const char* label, const char* path, const char* icon = ICON_FA_FOLDER) {
            bool isSelected = (m_ContentBrowserPath == path);
            if (isSelected) {
                ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.08f, 0.38f, 0.75f, 0.9f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
            }
            std::string fullLabel = std::string(icon) + " " + label;
            if (ImGui::Selectable(fullLabel.c_str(), isSelected)) {
                NavigateContentTo(path);
            }
            if (isSelected) ImGui::PopStyleColor(2);
        };

        drawFolderNode("Content (All)", "assets", ICON_FA_DATABASE);
        drawFolderNode("Meshes & Models", "assets/models", ICON_FA_CUBES);
        ImGui::Indent(14.0f);
        drawFolderNode("PolyHaven Assets", "assets/models/polyhaven", ICON_FA_FOLDER);
        drawFolderNode("Manny Character", "assets/models/player", ICON_FA_USER);
        ImGui::Unindent(14.0f);
        drawFolderNode("Maps & Levels", "assets/scenes", ICON_FA_MAP);
        drawFolderNode("PBR Textures", "assets/textures", ICON_FA_IMAGE);
        ImGui::Indent(14.0f);
        drawFolderNode("Ground Materials", "assets/textures/polyhaven", ICON_FA_FOLDER);
        drawFolderNode("Manny Textures", "assets/textures/manny", ICON_FA_FOLDER);
        ImGui::Unindent(14.0f);
        drawFolderNode("Lua Scripts", "assets/scripts", ICON_FA_CODE);
        drawFolderNode("Audio & Music", "assets/audio", ICON_FA_VOLUME_UP);
        drawFolderNode("Basic 3D Shapes", "primitives", ICON_FA_CUBE);

        ImGui::EndChild();
        ImGui::SameLine();
    }

    // RIGHT PANEL: Dynamic Asset Grid & Cards
    ImGui::BeginChild("##CBAssetGridPane", ImVec2(gridW, availH), true);

    int totalItemCount = 0;
    int visibleItemCount = 0;
    std::string searchLower = m_ContentSearchFilter;
    std::transform(searchLower.begin(), searchLower.end(), searchLower.begin(), ::tolower);

    // Lambda to draw an Unreal Engine 5 Styled Asset Tile Card
    auto drawUE5Card = [&](const std::string& name, const std::string& typeChip, const std::string& subtext,
                           const char* icon, ImU32 accentCol, const std::string& fullPath,
                           auto onDoubleClick, auto onRightClick) {
        ++totalItemCount;
        if (!searchLower.empty()) {
            std::string nameLower = name;
            std::transform(nameLower.begin(), nameLower.end(), nameLower.begin(), ::tolower);
            if (nameLower.find(searchLower) == std::string::npos) return;
        }
        ++visibleItemCount;

        const float cardW = m_ContentThumbnailSize;
        const float cardH = cardW * 1.18f;
        const bool isSelected = (m_ContentBrowserSelectedFile == fullPath);

        ImGui::PushID(fullPath.c_str());
        ImVec2 curPos = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();

        // Invisible button to capture clicks, double-clicks, and drag-drop
        ImGui::InvisibleButton("##CardBtn", ImVec2(cardW, cardH));
        const bool isHovered = ImGui::IsItemHovered();
        if (isHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            m_ContentBrowserSelectedFile = fullPath;
        }
        if (isHovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            m_ContentBrowserSelectedFile = fullPath;
            onDoubleClick();
        }

        // Right-click context popup
        if (ImGui::BeginPopupContextItem("##CardCtx")) {
            m_ContentBrowserSelectedFile = fullPath;
            onRightClick();
            ImGui::EndPopup();
        }

        // Drag & drop source
        if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID)) {
            ImGui::SetDragDropPayload("FOLIAGE_MESH_PATH", fullPath.c_str(), fullPath.size() + 1);
            ImGui::Text("%s %s", icon, name.c_str());
            ImGui::EndDragDropSource();
        }

        // Draw Card Background
        ImU32 bgCol = isSelected ? IM_COL32(24, 34, 52, 255) : (isHovered ? IM_COL32(28, 32, 42, 255) : IM_COL32(18, 20, 26, 255));
        ImU32 borderCol = isSelected ? IM_COL32(14, 107, 217, 255) : (isHovered ? IM_COL32(60, 75, 105, 200) : IM_COL32(35, 40, 52, 180));
        float borderThick = isSelected ? 2.0f : 1.0f;

        dl->AddRectFilled(curPos, ImVec2(curPos.x + cardW, curPos.y + cardH), bgCol, 5.0f);
        dl->AddRect(curPos, ImVec2(curPos.x + cardW, curPos.y + cardH), borderCol, 5.0f, 0, borderThick);

        // Thumbnail Upper Box (62% of card)
        float thumbH = cardH * 0.62f;
        dl->AddRectFilled(ImVec2(curPos.x + 2.0f, curPos.y + 2.0f), ImVec2(curPos.x + cardW - 2.0f, curPos.y + thumbH), IM_COL32(12, 14, 18, 255), 4.0f, ImDrawFlags_RoundCornersTop);

        // Top-left type tag chip
        dl->AddRectFilled(ImVec2(curPos.x + 6.0f, curPos.y + 6.0f), ImVec2(curPos.x + 32.0f, curPos.y + 19.0f), (accentCol & 0x00FFFFFF) | 0x33000000, 3.0f);
        dl->AddText(ImVec2(curPos.x + 9.0f, curPos.y + 6.0f), accentCol, typeChip.c_str());

        // Center Large Icon
        ImVec2 icoSz = ImGui::CalcTextSize(icon);
        ImVec2 icoCenter(curPos.x + cardW * 0.5f - icoSz.x * 0.5f, curPos.y + thumbH * 0.5f - icoSz.y * 0.5f);
        dl->AddText(icoCenter, accentCol, icon);

        // Accent colored stripe separating thumbnail and text
        dl->AddLine(ImVec2(curPos.x + 4.0f, curPos.y + thumbH), ImVec2(curPos.x + cardW - 4.0f, curPos.y + thumbH), (accentCol & 0x00FFFFFF) | 0x88000000, 1.2f);

        // Bottom text: Name & Subtext
        ImVec2 txtPos(curPos.x + 6.0f, curPos.y + thumbH + 4.0f);
        std::string dispName = name;
        if (dispName.size() > 16) dispName = dispName.substr(0, 14) + "..";
        dl->AddText(txtPos, IM_COL32(230, 235, 245, 255), dispName.c_str());
        dl->AddText(ImVec2(txtPos.x, txtPos.y + 15.0f), IM_COL32(140, 150, 165, 200), subtext.c_str());

        ImGui::PopID();
        ImGui::SameLine();
    };

    // Mode A: Basic Shapes (Primitives)
    if (m_ContentBrowserPath == "primitives") {
        drawUE5Card("Point Light", "LIGHT", "Dynamic Omni", ICON_FA_LIGHTBULB, IM_COL32(255, 210, 60, 255), "prim_light", [&]() {
            if (scene) {
                Entity e = scene->CreateEntity("Point Light " + std::to_string(scene->GetEntities().size() + 1));
                e.AddPointLight(PointLightComponent({1.0f, 0.85f, 0.4f}, 3.5f, 12.0f, false));
                e.GetTransform().Position = spawnPos + Vec3(0, 1, 0);
                m_SelectedEntityID = e.GetID();
                ShowStatusMessage("Spawned: Point Light Source");
            }
        }, [&]() { ImGui::TextDisabled("Omni Dynamic Point Light"); });

        drawUE5Card("Cube Mesh", "CUBE", "Primitive", ICON_FA_CUBE, IM_COL32(80, 175, 255, 255), "prim_cube", [&]() {
            if (scene) {
                Entity e = scene->CreateEntity("Cube Actor " + std::to_string(scene->GetEntities().size() + 1));
                e.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::RelicCyberGold, true, 1.0f));
                e.GetTransform().Position = spawnPos;
                m_SelectedEntityID = e.GetID();
                ShowStatusMessage("Spawned: Cube Actor");
            }
        }, [&]() { ImGui::TextDisabled("Basic Cube Shape"); });

        drawUE5Card("Sphere Mesh", "SPHERE", "Primitive", ICON_FA_CUBES, IM_COL32(80, 175, 255, 255), "prim_sphere", [&]() {
            if (scene) {
                Entity e = scene->CreateEntity("Sphere Actor " + std::to_string(scene->GetEntities().size() + 1));
                e.AddMesh(MeshComponent(MeshShape::Sphere, PBRMaterialType::RelicCyberGold, true, 1.0f));
                e.GetTransform().Position = spawnPos;
                m_SelectedEntityID = e.GetID();
                ShowStatusMessage("Spawned: Sphere Actor");
            }
        }, [&]() { ImGui::TextDisabled("Basic Sphere Shape"); });

        drawUE5Card("Cylinder Mesh", "CYL", "Primitive", ICON_FA_CUBE, IM_COL32(80, 175, 255, 255), "prim_cyl", [&]() {
            if (scene) {
                Entity e = scene->CreateEntity("Cylinder Actor " + std::to_string(scene->GetEntities().size() + 1));
                e.AddMesh(MeshComponent(MeshShape::Cylinder, PBRMaterialType::PillarMarble, true, 1.0f));
                e.GetTransform().Position = spawnPos;
                m_SelectedEntityID = e.GetID();
                ShowStatusMessage("Spawned: Cylinder Actor");
            }
        }, [&]() { ImGui::TextDisabled("Basic Cylinder Shape"); });

        drawUE5Card("Plane Mesh", "PLANE", "Primitive", ICON_FA_TH, IM_COL32(80, 175, 255, 255), "prim_plane", [&]() {
            if (scene) {
                Entity e = scene->CreateEntity("Plane Actor " + std::to_string(scene->GetEntities().size() + 1));
                e.AddMesh(MeshComponent(MeshShape::Plane, PBRMaterialType::FloorCobblestone, true, 1.0f));
                e.GetTransform().Position = spawnPos;
                m_SelectedEntityID = e.GetID();
                ShowStatusMessage("Spawned: Plane Actor");
            }
        }, [&]() { ImGui::TextDisabled("Basic Plane Shape"); });

        drawUE5Card("Camera Actor", "CAM", "Viewport", ICON_FA_CAMERA, IM_COL32(95, 220, 255, 255), "prim_camera", [&]() {
            if (scene) {
                Entity e = scene->CreateEntity("Camera Actor " + std::to_string(scene->GetEntities().size() + 1));
                e.GetTransform().Position = spawnPos;
                m_SelectedEntityID = e.GetID();
                ShowStatusMessage("Spawned: Camera Actor");
            }
        }, [&]() { ImGui::TextDisabled("Camera Actor"); });
    } else {
        // Mode B: Real Project Filesystem
        std::error_code ec;
        if (std::filesystem::exists(m_ContentBrowserPath, ec) && std::filesystem::is_directory(m_ContentBrowserPath, ec)) {
            // First render sub-directories
            for (const auto& entry : std::filesystem::directory_iterator(m_ContentBrowserPath, ec)) {
                if (entry.is_directory(ec)) {
                    std::string dirName = entry.path().filename().string();
                    std::string fullPath = entry.path().string();
                    std::replace(fullPath.begin(), fullPath.end(), '\\\\', '/');

                    drawUE5Card(dirName, "DIR", "Folder", ICON_FA_FOLDER, IM_COL32(255, 195, 65, 255), fullPath,
                        [&, fullPath]() { NavigateContentTo(fullPath); },
                        [&, fullPath]() {
                            if (ImGui::MenuItem(ICON_FA_FOLDER_OPEN " Open Folder")) NavigateContentTo(fullPath);
                        });
                }
            }

            // Then render files
            for (const auto& entry : std::filesystem::directory_iterator(m_ContentBrowserPath, ec)) {
                if (entry.is_regular_file(ec)) {
                    std::string fileName = entry.path().filename().string();
                    std::string ext = entry.path().extension().string();
                    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
                    std::string fullPath = entry.path().string();
                    std::replace(fullPath.begin(), fullPath.end(), '\\\\', '/');

                    uintmax_t fsize = entry.file_size(ec);
                    std::string sizeStr = (fsize > 1024 * 1024)
                        ? (std::to_string(fsize / (1024 * 1024)) + " MB")
                        : (std::to_string(fsize / 1024) + " KB");

                    if (ext == ".gltf" || ext == ".glb" || ext == ".obj" || ext == ".fbx") {
                        drawUE5Card(fileName, "SM", sizeStr, ICON_FA_CUBES, IM_COL32(65, 175, 255, 255), fullPath,
                            [&, fullPath, fileName]() {
                                if (scene) {
                                    Entity e = scene->CreateEntity(fileName + "_" + std::to_string(scene->GetEntities().size() + 1));
                                    e.AddMesh(MeshComponent(fullPath, PBRMaterialType::FloorCobblestone));
                                    e.GetTransform().Position = spawnPos;
                                    e.FitColliderToMesh();
                                    m_SelectedEntityID = e.GetID();
                                    ShowStatusMessage("Spawned: " + fileName);
                                }
                            },
                            [&, fullPath, fileName]() {
                                if (ImGui::MenuItem(ICON_FA_PLUS " Spawn into Scene")) {
                                    if (scene) {
                                        Entity e = scene->CreateEntity(fileName + "_" + std::to_string(scene->GetEntities().size() + 1));
                                        e.AddMesh(MeshComponent(fullPath, PBRMaterialType::FloorCobblestone));
                                        e.GetTransform().Position = spawnPos;
                                        e.FitColliderToMesh();
                                        m_SelectedEntityID = e.GetID();
                                        ShowStatusMessage("Spawned: " + fileName);
                                    }
                                }
                                if (ImGui::MenuItem(ICON_FA_TREE " Set as Active Foliage Mesh")) {
                                    m_FoliageCustomMeshPath = fullPath;
                                    m_FoliageCustomMeshName = fileName;
                                    m_FoliageUseCustomMesh = true;
                                    SetEditorMode(2); // Foliage mode
                                    ShowStatusMessage("Set '" + fileName + "' as Foliage Mesh!");
                                }
                            });
                    } else if (ext == ".hela") {
                        drawUE5Card(fileName, "MAP", sizeStr, ICON_FA_MOUNTAIN, IM_COL32(50, 225, 120, 255), fullPath,
                            [&, fullPath, fileName]() {
                                if (scene) {
                                    SceneSerializer::Load(fullPath, *scene);
                                    ShowStatusMessage("Loaded Level: " + fileName);
                                }
                            },
                            [&, fullPath, fileName]() {
                                if (ImGui::MenuItem(ICON_FA_MOUNTAIN " Load Level")) {
                                    if (scene) {
                                        SceneSerializer::Load(fullPath, *scene);
                                        ShowStatusMessage("Loaded Level: " + fileName);
                                    }
                                }
                            });
                    } else if (ext == ".png" || ext == ".jpg" || ext == ".jpeg") {
                        drawUE5Card(fileName, "TEX", sizeStr, ICON_FA_IMAGE, IM_COL32(195, 110, 255, 255), fullPath,
                            [&, fullPath]() {
                                ShowStatusMessage("Selected Texture: " + fullPath);
                            },
                            [&, fullPath]() {
                                ImGui::TextDisabled("PBR 2D Texture Map");
                            });
                    } else if (ext == ".lua") {
                        drawUE5Card(fileName, "LUA", sizeStr, ICON_FA_CODE, IM_COL32(255, 185, 45, 255), fullPath,
                            [&, fullPath]() {
                                ShowStatusMessage("Lua Script: " + fullPath);
                            },
                            [&, fullPath]() {
                                ImGui::TextDisabled("Gameplay Logic Script");
                            });
                    } else if (ext == ".wav" || ext == ".mp3" || ext == ".ogg") {
                        drawUE5Card(fileName, "SFX", sizeStr, ICON_FA_VOLUME_UP, IM_COL32(255, 95, 165, 255), fullPath,
                            [&, fullPath]() {
                                ShowStatusMessage("Audio Wave: " + fullPath);
                            },
                            [&, fullPath]() {
                                ImGui::TextDisabled("Audio Sound Wave");
                            });
                    }
                }
            }
        }
    }

    ImGui::EndChild();

    // Bottom Status Bar
    ImGui::Separator();
    ImGui::TextDisabled("  %d items (%d shown)  |  Selected: %s  |  Path: %s",
                        totalItemCount, visibleItemCount,
                        m_ContentBrowserSelectedFile.empty() ? "(None)" : m_ContentBrowserSelectedFile.c_str(),
                        m_ContentBrowserPath.c_str());
}

"""

# Insert helper implementations before DrawContentDrawer
old_drawer_def = "void EditorLayer::DrawContentDrawer(Scene* scene, Camera3D& camera, float deltaTime) {"
if old_drawer_def in content:
    content = content.replace(old_drawer_def, helper_implementations + old_drawer_def)
    print("Helper implementations added before DrawContentDrawer.")
else:
    print("WARN: old_drawer_def not found.")

# 5. Delegate Content Browser tab in DrawContentDrawer to DrawContentBrowser
old_cb_tab_body = """            ImGuiTabItemFlags tab0Flags = (selectedTab == 0) ? ImGuiTabItemFlags_SetSelected : 0;
            if (ImGui::BeginTabItem(ICON_FA_FOLDER " Content Browser", nullptr, tab0Flags)) {"""

# Find the end of tab 0 (before TAB 2: Poly Haven)
tab2_marker = "            // =================================================================" + "\\n" + "            // TAB 2: POLY HAVEN ASSET STORE INTEGRATION"
# Let's inspect where TAB 2 starts
idx_tab0 = content.find('if (ImGui::BeginTabItem(ICON_FA_FOLDER " Content Browser", nullptr, tab0Flags)) {')
idx_tab1 = content.find('if (ImGui::BeginTabItem(ICON_FA_STORE " Fab Asset Hub (Poly Haven)"')

if idx_tab0 != -1 and idx_tab1 != -1:
    # Find the ImGui::EndTabItem() right before idx_tab1
    end_tab0 = content.rfind("ImGui::EndTabItem();", idx_tab0, idx_tab1)
    if end_tab0 != -1:
        end_tab0 += len("ImGui::EndTabItem();")
        replacement_tab = """            ImGuiTabItemFlags tab0Flags = (selectedTab == 0) ? ImGuiTabItemFlags_SetSelected : 0;
            if (ImGui::BeginTabItem(ICON_FA_FOLDER " Content Browser", nullptr, tab0Flags)) {
                DrawContentBrowser(scene, camera);
                ImGui::EndTabItem();
            }"""
        # Find where Tab 0 starts
        tab0_full = content[idx_tab0:end_tab0]
        content = content[:idx_tab0] + replacement_tab + content[end_tab0:]
        print("Tab 0 body replaced with clean DrawContentBrowser call.")
    else:
        print("WARN: EndTabItem before Tab 1 not found.")
else:
    print("WARN: idx_tab0 or idx_tab1 not found.")

with open("src/Editor/EditorLayer.cpp", "w", encoding="utf-8") as f:
    f.write(content)

print("Finished updating src/Editor/EditorLayer.cpp with UE5 UI & Content Browser.")
