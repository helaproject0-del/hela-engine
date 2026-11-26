#include "EditorHelpers.h"
#include <sstream>

namespace Hela {

namespace {

enum class CanvasDragMode : int {
    None = 0,
    Move = 1,
    ResizeNW = 2,
    ResizeN  = 3,
    ResizeNE = 4,
    ResizeE  = 5,
    ResizeSE = 6,
    ResizeS  = 7,
    ResizeSW = 8,
    ResizeW  = 9
};

struct UICanvasDesignerState {
    bool EditSelectedEntityCanvas = false;
    bool PreviewInViewport = false;
    bool ShowSafeZones = true;
    bool ShowCenterGuides = true;
    int ResolutionPreset = 0; // 0: 1920x1080, 1: 1280x720, 2: 2560x1440, 3: 1080x1920
    int GridSnapIndex = 1;    // 0: Off, 1: 4px, 2: 8px, 3: 16px
    float Zoom = 0.0f;        // 0 = auto-fit on first open
    ImVec2 PanOffset = ImVec2(0.0f, 0.0f);
    CanvasDragMode DragMode = CanvasDragMode::None;
    int DragElementIdx = -1;
    ImVec2 DragMouseStart = ImVec2(0.0f, 0.0f);
    Vec2 DragStartPos = {0.0f, 0.0f};
    Vec2 DragStartSize = {120.0f, 32.0f};
    char AssetPathBuf[256] = "assets/ui/GameHUD.hela_ui";
};

static UICanvasDesignerState s_UIDesigner;

static const char* GetElementTypeName(UIElementType t) {
    switch (t) {
        case UIElementType::Panel:       return "Panel";
        case UIElementType::Text:        return "Text";
        case UIElementType::ProgressBar: return "ProgressBar";
        case UIElementType::Crosshair:   return "Crosshair";
        case UIElementType::Button:      return "Button";
        case UIElementType::Toggle:      return "Toggle";
        case UIElementType::Slider:      return "Slider";
        case UIElementType::ComboBox:    return "ComboBox";
        case UIElementType::InputField:  return "InputField";
        case UIElementType::Separator:   return "Separator";
        case UIElementType::Image:       return "Image";
        default:                         return "Widget";
    }
}

static const char* GetElementTypeIcon(UIElementType t) {
    switch (t) {
        case UIElementType::Panel:       return ICON_FA_BOX;
        case UIElementType::Text:        return ICON_FA_CODE;
        case UIElementType::ProgressBar: return ICON_FA_SLIDERS_H;
        case UIElementType::Crosshair:   return ICON_FA_CROSSHAIRS;
        case UIElementType::Button:      return ICON_FA_HAND_POINTER;
        case UIElementType::Toggle:      return ICON_FA_CHECK;
        case UIElementType::Slider:      return ICON_FA_SLIDERS_H;
        case UIElementType::ComboBox:    return ICON_FA_LIST;
        case UIElementType::InputField:  return ICON_FA_CODE;
        case UIElementType::Separator:   return ICON_FA_LIST;
        case UIElementType::Image:       return ICON_FA_IMAGE;
        default:                         return ICON_FA_CUBE;
    }
}

static float SnapVal(float v, float step) {
    if (step <= 0.5f) return std::round(v);
    return std::round(v / step) * step;
}

static void GetResolutionDims(int preset, float& outW, float& outH) {
    switch (preset) {
        case 1:  outW = 1280.0f; outH = 720.0f;  break;
        case 2:  outW = 2560.0f; outH = 1440.0f; break;
        case 3:  outW = 1080.0f; outH = 1920.0f; break;
        default: outW = 1920.0f; outH = 1080.0f; break;
    }
}

// Re-anchors a widget to `newAnchor` while keeping its exact top-left visual position on a (refW x refH) canvas.
static void ChangeElementAnchorPreservingVisualRect(UIElement& elem, UIAnchor newAnchor, float refW, float refH) {
    if (elem.Anchor == newAnchor) return;
    const Vec2 oldAnchorPt = UICanvas::CalculateAnchorPoint(elem.Anchor, 0.0f, 0.0f, refW, refH);
    const Vec2 topLeft = {
        oldAnchorPt.x + elem.Position.x - elem.Size.x * elem.Pivot.x,
        oldAnchorPt.y + elem.Position.y - elem.Size.y * elem.Pivot.y
    };
    const Vec2 newAnchorPt = UICanvas::CalculateAnchorPoint(newAnchor, 0.0f, 0.0f, refW, refH);
    elem.Anchor = newAnchor;
    elem.Position.x = std::round(topLeft.x + elem.Size.x * elem.Pivot.x - newAnchorPt.x);
    elem.Position.y = std::round(topLeft.y + elem.Size.y * elem.Pivot.y - newAnchorPt.y);
}

static UIElement& SpawnUMGWidget(UICanvas& canvas, UIElementType type) {
    const std::string base = GetElementTypeName(type);
    int suffix = static_cast<int>(canvas.GetElements().size()) + 1;
    std::string uniqueName = base + "_" + std::to_string(suffix);
    while (canvas.FindElement(uniqueName) != nullptr) {
        ++suffix;
        uniqueName = base + "_" + std::to_string(suffix);
    }

    UIAnchor defaultAnchor = UIAnchor::Center;
    if (type == UIElementType::ProgressBar) defaultAnchor = UIAnchor::BottomLeft;
    else if (type == UIElementType::Text)   defaultAnchor = UIAnchor::TopLeft;

    UIElement& el = canvas.AddElement(uniqueName, type, defaultAnchor);
    switch (type) {
        case UIElementType::Panel:
            el.Pivot = {0.5f, 0.5f};
            el.Position = {0.0f, 0.0f};
            el.Size = {320.0f, 180.0f};
            el.SecondaryColor = {0.07f, 0.09f, 0.13f, 0.86f};
            el.Color = {0.24f, 0.68f, 0.96f, 0.80f};
            el.Rounding = 8.0f;
            el.BorderWidth = 1.5f;
            break;
        case UIElementType::Text:
            el.Pivot = {0.0f, 0.0f};
            el.Position = {36.0f, 32.0f};
            el.Size = {240.0f, 32.0f};
            el.Text = "Text Block";
            el.FontSize = 22.0f;
            el.Color = {0.96f, 0.97f, 0.99f, 1.0f};
            el.TextShadow = true;
            break;
        case UIElementType::ProgressBar:
            el.Pivot = {0.0f, 1.0f};
            el.Position = {36.0f, -36.0f};
            el.Size = {260.0f, 22.0f};
            el.Value = 0.85f;
            el.DisplayValue = 0.85f;
            el.Color = {0.18f, 0.84f, 0.46f, 0.96f};
            el.SecondaryColor = {0.08f, 0.10f, 0.14f, 0.88f};
            el.Rounding = 5.0f;
            el.BorderWidth = 1.0f;
            el.ShowPercentage = true;
            el.BindingSource = "PlayerHealth";
            break;
        case UIElementType::Button:
            el.Pivot = {0.5f, 0.5f};
            el.Position = {0.0f, 0.0f};
            el.Size = {190.0f, 46.0f};
            el.Text = "Button";
            el.FontSize = 16.0f;
            el.Color = {0.20f, 0.62f, 0.96f, 1.0f};
            el.SecondaryColor = {0.12f, 0.15f, 0.22f, 0.94f};
            el.Rounding = 6.0f;
            el.BorderWidth = 1.5f;
            el.OnClickEvent = uniqueName + "_Clicked";
            break;
        case UIElementType::Image:
            el.Pivot = {0.5f, 0.5f};
            el.Position = {0.0f, 0.0f};
            el.Size = {128.0f, 128.0f};
            el.Color = {1.0f, 1.0f, 1.0f, 1.0f};
            el.SecondaryColor = {0.14f, 0.17f, 0.23f, 0.80f};
            el.Rounding = 4.0f;
            el.BorderWidth = 1.0f;
            break;
        case UIElementType::Crosshair:
            el.Pivot = {0.5f, 0.5f};
            el.Position = {0.0f, 0.0f};
            el.Size = {32.0f, 32.0f};
            el.Color = {0.95f, 0.97f, 1.0f, 0.90f};
            el.CrossStyle = CrosshairStyle::Dot;
            el.CrosshairGap = 4.0f;
            el.CrosshairLength = 7.0f;
            el.CrosshairThickness = 1.6f;
            break;
        case UIElementType::Slider:
            el.Pivot = {0.5f, 0.5f};
            el.Position = {0.0f, 0.0f};
            el.Size = {220.0f, 26.0f};
            el.Value = 0.5f;
            el.DisplayValue = 0.5f;
            el.Color = {0.24f, 0.72f, 0.98f, 1.0f};
            el.SecondaryColor = {0.14f, 0.17f, 0.23f, 0.92f};
            break;
        case UIElementType::Toggle:
            el.Pivot = {0.5f, 0.5f};
            el.Position = {0.0f, 0.0f};
            el.Size = {170.0f, 28.0f};
            el.Text = "Toggle Option";
            el.FontSize = 15.0f;
            el.ToggleState = true;
            el.Color = {0.22f, 0.78f, 0.52f, 1.0f};
            el.SecondaryColor = {0.12f, 0.15f, 0.20f, 0.92f};
            break;
        case UIElementType::Separator:
            el.Pivot = {0.5f, 0.5f};
            el.Position = {0.0f, 0.0f};
            el.Size = {280.0f, 8.0f};
            el.Color = {0.38f, 0.46f, 0.58f, 0.85f};
            el.BorderWidth = 1.5f;
            break;
        case UIElementType::InputField:
            el.Pivot = {0.5f, 0.5f};
            el.Position = {0.0f, 0.0f};
            el.Size = {240.0f, 38.0f};
            el.Text = "Type here...";
            el.TextInput = "";
            el.FontSize = 15.0f;
            el.Color = {0.26f, 0.68f, 0.96f, 0.90f};
            el.SecondaryColor = {0.08f, 0.10f, 0.15f, 0.94f};
            el.Rounding = 6.0f;
            el.BorderWidth = 1.4f;
            el.OnClickEvent = uniqueName + "_Submitted";
            break;
        case UIElementType::ComboBox:
            el.Pivot = {0.5f, 0.5f};
            el.Position = {0.0f, 0.0f};
            el.Size = {220.0f, 36.0f};
            el.FontSize = 15.0f;
            el.Color = {0.26f, 0.68f, 0.96f, 0.90f};
            el.SecondaryColor = {0.10f, 0.13f, 0.19f, 0.94f};
            el.Rounding = 6.0f;
            el.BorderWidth = 1.4f;
            el.Items = { "Option 1", "Option 2", "Option 3" };
            el.SelectedIndex = 0;
            el.OnClickEvent = uniqueName + "_Changed";
            break;
        default:
            break;
    }
    return el;
}

} // namespace

void EditorLayer::DrawViewportUICanvases(float vx, float vy, float vw, float vh, Scene* scene, float /*deltaTime*/) {
    if (!scene || scene->GetState() == SceneState::Play) return;
    if (!s_UIDesigner.PreviewInViewport) return;

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    dl->PushClipRect(ImVec2(vx, vy), ImVec2(vx + vw, vy + vh), true);
    if (scene->IsHUDCanvasEnabled()) {
        scene->GetHUDCanvas().Render(vx, vy, vw, vh, dl, {}, 1.0f, false);
    }
    for (const auto& ent : scene->GetEntities()) {
        if (ent.Tag.Active && ent.HasUICanvas && ent.UICanvasComp.Enabled) {
            const_cast<UICanvas&>(ent.UICanvasComp.Canvas).Render(vx, vy, vw, vh, dl, {}, 1.0f, false);
        }
    }
    dl->PopClipRect();
}

void EditorLayer::DrawUICanvasEditorTab(Scene* scene) {
    if (!m_ShowUICanvasEditor) return;

    ImGui::SetNextWindowSize(ImVec2(1240.0f, 740.0f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(ICON_FA_LAYER_GROUP " UI Canvas Designer (UMG)###UICanvasDesigner",
                      &m_ShowUICanvasEditor,
                      ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImGui::End();
        return;
    }

    if (!scene) {
        ImGui::TextDisabled("No active scene loaded.");
        ImGui::End();
        return;
    }

    EntityRecord* selectedEnt = (m_SelectedEntityID != 0) ? scene->FindRecord(m_SelectedEntityID) : nullptr;
    const bool canEditEntityCanvas = (selectedEnt && selectedEnt->HasUICanvas);
    if (!canEditEntityCanvas) {
        s_UIDesigner.EditSelectedEntityCanvas = false;
    }

    UICanvas* activeCanvas = s_UIDesigner.EditSelectedEntityCanvas
        ? &selectedEnt->UICanvasComp.Canvas
        : &scene->GetHUDCanvas();

    float refW = 1920.0f, refH = 1080.0f;
    GetResolutionDims(s_UIDesigner.ResolutionPreset, refW, refH);

    static const float kSnapSteps[] = { 0.0f, 4.0f, 8.0f, 16.0f };
    const float snapStep = kSnapSteps[std::clamp(s_UIDesigner.GridSnapIndex, 0, 3)];

    // Clamp selected element index
    auto& elements = activeCanvas->GetElements();
    if (m_SelectedUIElementIndex >= static_cast<int>(elements.size())) {
        m_SelectedUIElementIndex = elements.empty() ? -1 : static_cast<int>(elements.size()) - 1;
    }

    // =========================================================================
    // 1. TOP UMG STUDIO MENU BAR
    // =========================================================================
    if (ImGui::BeginMenuBar()) {
        if (ImGui::BeginMenu(ICON_FA_SAVE " File")) {
            ImGui::SetNextItemWidth(240.0f);
            ImGui::InputText(".hela_ui Path", s_UIDesigner.AssetPathBuf, sizeof(s_UIDesigner.AssetPathBuf));
            if (ImGui::MenuItem(ICON_FA_SAVE " Save Widget Blueprint (.hela_ui)")) {
                std::filesystem::path p(s_UIDesigner.AssetPathBuf);
                if (p.has_parent_path()) {
                    std::error_code ec;
                    std::filesystem::create_directories(p.parent_path(), ec);
                }
                if (activeCanvas->Save(s_UIDesigner.AssetPathBuf)) {
                    if (s_UIDesigner.EditSelectedEntityCanvas && selectedEnt) {
                        selectedEnt->UICanvasComp.CanvasAssetPath = s_UIDesigner.AssetPathBuf;
                    }
                    ShowStatusMessage(std::string("Saved UI Canvas: ") + s_UIDesigner.AssetPathBuf);
                }
            }
            if (ImGui::MenuItem(ICON_FA_FOLDER_OPEN " Load Widget Blueprint (.hela_ui)")) {
                if (std::filesystem::exists(s_UIDesigner.AssetPathBuf)) {
                    scene->PushUndoState();
                    if (activeCanvas->Load(s_UIDesigner.AssetPathBuf)) {
                        m_SelectedUIElementIndex = activeCanvas->GetElements().empty() ? -1 : 0;
                        ShowStatusMessage(std::string("Loaded UI Canvas: ") + s_UIDesigner.AssetPathBuf);
                    }
                } else {
                    ShowStatusMessage(std::string("File not found: ") + s_UIDesigner.AssetPathBuf);
                }
            }
            ImGui::Separator();
            if (ImGui::MenuItem(ICON_FA_TRASH " Clear Canvas (Blank Viewport)")) {
                scene->PushUndoState();
                activeCanvas->Clear();
                m_SelectedUIElementIndex = -1;
                ShowStatusMessage("Cleared UI Canvas (100% Clean Viewport)");
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu(ICON_FA_MAGIC " Templates")) {
            if (ImGui::MenuItem("Blank Canvas (Default Clean Viewport)")) {
                scene->PushUndoState();
                activeCanvas->Clear();
                m_SelectedUIElementIndex = -1;
            }
            if (ImGui::MenuItem("Minimal Center Dot Reticle")) {
                scene->PushUndoState();
                *activeCanvas = UICanvas::CreateMinimalTacticalHUD();
                m_SelectedUIElementIndex = 0;
            }
            if (ImGui::MenuItem("Sample Action HUD (Health + Stamina + Reticle)")) {
                scene->PushUndoState();
                *activeCanvas = UICanvas::CreateStandardActionRPGHUD();
                if (auto* hp = activeCanvas->FindElement("PlayerHealth")) hp->BindingSource = "PlayerHealth";
                if (auto* st = activeCanvas->FindElement("PlayerStamina")) st->BindingSource = "PlayerStamina";
                if (auto* bn = activeCanvas->FindElement("NotificationBanner")) activeCanvas->RemoveElement(bn->Name);
                m_SelectedUIElementIndex = 0;
            }
            ImGui::EndMenu();
        }

        ImGui::Separator();

        // Target Selector (Scene Viewport Canvas vs Selected Actor Canvas)
        ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "Target:");
        if (canEditEntityCanvas) {
            const char* targets[] = { "Viewport Root Canvas (Scene)", "Selected Actor UICanvas" };
            int tIdx = s_UIDesigner.EditSelectedEntityCanvas ? 1 : 0;
            ImGui::SetNextItemWidth(210.0f);
            if (ImGui::Combo("##UMGTarget", &tIdx, targets, 2)) {
                s_UIDesigner.EditSelectedEntityCanvas = (tIdx == 1);
                m_SelectedUIElementIndex = -1;
            }
        } else {
            ImGui::Text("Viewport Root Canvas");
        }

        ImGui::Separator();

        // Resolution Preset
        const char* resLabels[] = { "1920x1080 (16:9 FHD)", "1280x720 (16:9 HD)", "2560x1440 (16:9 QHD)", "1080x1920 (9:16 Mobile)" };
        ImGui::SetNextItemWidth(165.0f);
        if (ImGui::Combo("##UMGRes", &s_UIDesigner.ResolutionPreset, resLabels, IM_ARRAYSIZE(resLabels))) {
            s_UIDesigner.Zoom = 0.0f; // re-fit
        }

        // Grid Snap
        const char* snapLabels[] = { "Snap: Off", "Snap: 4 px", "Snap: 8 px", "Snap: 16 px" };
        ImGui::SetNextItemWidth(105.0f);
        ImGui::Combo("##UMGSnap", &s_UIDesigner.GridSnapIndex, snapLabels, IM_ARRAYSIZE(snapLabels));

        if (ImGui::SmallButton("Fit")) {
            s_UIDesigner.Zoom = 0.0f;
            s_UIDesigner.PanOffset = ImVec2(0.0f, 0.0f);
        }
        if (ImGui::SmallButton("100%")) {
            s_UIDesigner.Zoom = 1.0f;
            s_UIDesigner.PanOffset = ImVec2(0.0f, 0.0f);
        }

        ImGui::Separator();
        ImGui::Checkbox("Safe Zones", &s_UIDesigner.ShowSafeZones);
        ImGui::Checkbox("Preview in 3D Viewport", &s_UIDesigner.PreviewInViewport);

        ImGui::EndMenuBar();
    }

    // =========================================================================
    // 2. THREE-COLUMN UMG WORKSPACE LAYOUT
    // =========================================================================
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float leftW  = 250.0f;
    const float rightW = 310.0f;
    const float centerW = std::max(280.0f, avail.x - leftW - rightW - 16.0f);

    // -------------------------------------------------------------------------
    // LEFT COLUMN: PALETTE & HIERARCHY
    // -------------------------------------------------------------------------
    ImGui::BeginChild("##UMGLeftPane", ImVec2(leftW, avail.y), true);
    {
        bool canvasEnabled = s_UIDesigner.EditSelectedEntityCanvas
            ? selectedEnt->UICanvasComp.Enabled
            : scene->IsHUDCanvasEnabled();
        if (ImGui::Checkbox("Canvas Enabled in Play", &canvasEnabled)) {
            if (s_UIDesigner.EditSelectedEntityCanvas) {
                selectedEnt->UICanvasComp.Enabled = canvasEnabled;
                selectedEnt->UICanvasComp.Canvas.Enabled = canvasEnabled;
            } else {
                scene->SetHUDCanvasEnabled(canvasEnabled);
                scene->GetHUDCanvas().Enabled = canvasEnabled;
            }
        }

        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.32f, 0.82f, 1.0f, 1.0f), ICON_FA_PLUS "  PALETTE (Click to Add)");
        ImGui::Separator();

        struct PaletteEntry { UIElementType type; const char* label; };
        static const PaletteEntry kPalette[] = {
            { UIElementType::Panel,       ICON_FA_BOX          "  Panel / Border" },
            { UIElementType::Text,        ICON_FA_CODE         "  Text Block" },
            { UIElementType::ProgressBar, ICON_FA_SLIDERS_H    "  Progress Bar" },
            { UIElementType::Button,      ICON_FA_HAND_POINTER "  Button" },
            { UIElementType::Image,       ICON_FA_IMAGE        "  Image / Icon" },
            { UIElementType::Crosshair,   ICON_FA_CROSSHAIRS   "  Crosshair" },
            { UIElementType::Slider,      ICON_FA_SLIDERS_H    "  Slider" },
            { UIElementType::Toggle,      ICON_FA_CHECK        "  Check Box" },
            { UIElementType::InputField,  ICON_FA_CODE         "  Input Box" },
            { UIElementType::ComboBox,    ICON_FA_LIST         "  Dropdown" },
            { UIElementType::Separator,   ICON_FA_LIST         "  Divider Line" }
        };

        const float btnW = (ImGui::GetContentRegionAvail().x - 6.0f) * 0.5f;
        for (int i = 0; i < IM_ARRAYSIZE(kPalette); ++i) {
            if (i % 2 == 1) ImGui::SameLine(0.0f, 6.0f);
            if (ImGui::Button(kPalette[i].label, ImVec2(i == IM_ARRAYSIZE(kPalette) - 1 ? -1.0f : btnW, 28.0f))) {
                scene->PushUndoState();
                SpawnUMGWidget(*activeCanvas, kPalette[i].type);
                m_SelectedUIElementIndex = static_cast<int>(activeCanvas->GetElements().size()) - 1;
            }
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.32f, 1.0f), ICON_FA_LAYER_GROUP "  HIERARCHY (%zu)", elements.size());
        ImGui::Separator();

        ImGui::BeginChild("##UMGHierarchyList", ImVec2(0.0f, ImGui::GetContentRegionAvail().y - 36.0f), false);
        if (elements.empty()) {
            ImGui::TextDisabled("Canvas is empty (Clean Viewport).\nClick any widget in Palette above\nto place it on the screen!");
        } else {
            int moveFrom = -1, moveTo = -1;
            int deleteIdx = -1;
            for (int i = 0; i < static_cast<int>(elements.size()); ++i) {
                ImGui::PushID(i);
                auto& el = elements[i];
                const bool isSel = (m_SelectedUIElementIndex == i);

                // Visibility eye toggle
                if (ImGui::SmallButton(el.Visible ? ICON_FA_EYE : ICON_FA_EYE_SLASH)) {
                    el.Visible = !el.Visible;
                }
                ImGui::SameLine(0.0f, 6.0f);

                std::string rowLabel = std::string(GetElementTypeIcon(el.Type)) + "  " + el.Name;
                if (ImGui::Selectable(rowLabel.c_str(), isSel, ImGuiSelectableFlags_AllowOverlap, ImVec2(ImGui::GetContentRegionAvail().x - 42.0f, 0.0f))) {
                    m_SelectedUIElementIndex = i;
                }

                ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - 38.0f);
                if (ImGui::SmallButton("^") && i > 0) {
                    moveFrom = i; moveTo = i - 1;
                }
                ImGui::SameLine(0.0f, 2.0f);
                if (ImGui::SmallButton("v") && i + 1 < static_cast<int>(elements.size())) {
                    moveFrom = i; moveTo = i + 1;
                }

                if (ImGui::BeginPopupContextItem("ElemCtx")) {
                    if (ImGui::MenuItem("Duplicate Widget")) {
                        scene->PushUndoState();
                        UIElement copy = el;
                        copy.Name += "_Copy";
                        copy.Position.x += 16.0f;
                        copy.Position.y += 16.0f;
                        elements.push_back(copy);
                        m_SelectedUIElementIndex = static_cast<int>(elements.size()) - 1;
                    }
                    if (ImGui::MenuItem("Delete Widget")) {
                        deleteIdx = i;
                    }
                    ImGui::EndPopup();
                }
                ImGui::PopID();
            }

            if (moveFrom >= 0 && moveTo >= 0) {
                scene->PushUndoState();
                std::swap(elements[moveFrom], elements[moveTo]);
                m_SelectedUIElementIndex = moveTo;
            }
            if (deleteIdx >= 0 && deleteIdx < static_cast<int>(elements.size())) {
                scene->PushUndoState();
                elements.erase(elements.begin() + deleteIdx);
                if (m_SelectedUIElementIndex >= static_cast<int>(elements.size())) {
                    m_SelectedUIElementIndex = static_cast<int>(elements.size()) - 1;
                }
            }
        }
        ImGui::EndChild();

        // Bottom Hierarchy Action Row
        const bool hasSel = (m_SelectedUIElementIndex >= 0 && m_SelectedUIElementIndex < static_cast<int>(elements.size()));
        ImGui::BeginDisabled(!hasSel);
        if (ImGui::Button(ICON_FA_COPY " Duplicate", ImVec2((ImGui::GetContentRegionAvail().x - 6.0f) * 0.5f, 28.0f))) {
            scene->PushUndoState();
            UIElement copy = elements[m_SelectedUIElementIndex];
            copy.Name += "_Copy";
            copy.Position.x += 16.0f;
            copy.Position.y += 16.0f;
            elements.push_back(copy);
            m_SelectedUIElementIndex = static_cast<int>(elements.size()) - 1;
        }
        ImGui::SameLine(0.0f, 6.0f);
        if (ImGui::Button(ICON_FA_TRASH " Delete", ImVec2(-1.0f, 28.0f))) {
            scene->PushUndoState();
            elements.erase(elements.begin() + m_SelectedUIElementIndex);
            if (m_SelectedUIElementIndex >= static_cast<int>(elements.size())) {
                m_SelectedUIElementIndex = static_cast<int>(elements.size()) - 1;
            }
        }
        ImGui::EndDisabled();
    }
    ImGui::EndChild();

    ImGui::SameLine(0.0f, 8.0f);

    // -------------------------------------------------------------------------
    // CENTER COLUMN: INTERACTIVE 2D UMG DESIGNER CANVAS
    // -------------------------------------------------------------------------
    ImGui::BeginChild("##UMGCenterCanvas", ImVec2(centerW, avail.y), true,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    {
        const ImVec2 canvasMin = ImGui::GetCursorScreenPos();
        const ImVec2 canvasSz  = ImGui::GetContentRegionAvail();
        const ImVec2 canvasMax(canvasMin.x + canvasSz.x, canvasMin.y + canvasSz.y);

        // Auto-fit virtual resolution inside center workspace on first open / Fit click
        if (s_UIDesigner.Zoom <= 0.01f && canvasSz.x > 64.0f && canvasSz.y > 64.0f) {
            const float zx = (canvasSz.x - 56.0f) / refW;
            const float zy = (canvasSz.y - 56.0f) / refH;
            s_UIDesigner.Zoom = std::clamp(std::min(zx, zy), 0.15f, 1.5f);
            s_UIDesigner.PanOffset = ImVec2(0.0f, 0.0f);
        }

        ImGui::InvisibleButton("##UMGCanvasSurface", canvasSz,
                               ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
        const bool surfaceHovered = ImGui::IsItemHovered();
        ImGuiIO& io = ImGui::GetIO();

        // Zoom with Mouse Wheel & Pan with MMB / RMB
        if (surfaceHovered && std::abs(io.MouseWheel) > 0.001f) {
            const float prevZoom = s_UIDesigner.Zoom;
            s_UIDesigner.Zoom = std::clamp(s_UIDesigner.Zoom * (1.0f + io.MouseWheel * 0.10f), 0.15f, 2.50f);
            const float ratio = s_UIDesigner.Zoom / prevZoom;
            const ImVec2 wsCenter(canvasMin.x + canvasSz.x * 0.5f, canvasMin.y + canvasSz.y * 0.5f);
            s_UIDesigner.PanOffset.x = (s_UIDesigner.PanOffset.x - (io.MousePos.x - wsCenter.x)) * ratio + (io.MousePos.x - wsCenter.x);
            s_UIDesigner.PanOffset.y = (s_UIDesigner.PanOffset.y - (io.MousePos.y - wsCenter.y)) * ratio + (io.MousePos.y - wsCenter.y);
        }
        if (surfaceHovered && (ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0f) || ImGui::IsMouseDragging(ImGuiMouseButton_Right, 0.0f))) {
            s_UIDesigner.PanOffset.x += io.MouseDelta.x;
            s_UIDesigner.PanOffset.y += io.MouseDelta.y;
        }

        const float zoom = s_UIDesigner.Zoom;
        const float screenW = refW * zoom;
        const float screenH = refH * zoom;
        const ImVec2 screenMin(
            std::round(canvasMin.x + (canvasSz.x - screenW) * 0.5f + s_UIDesigner.PanOffset.x),
            std::round(canvasMin.y + (canvasSz.y - screenH) * 0.5f + s_UIDesigner.PanOffset.y)
        );
        const ImVec2 screenMax(screenMin.x + screenW, screenMin.y + screenH);

        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->PushClipRect(canvasMin, canvasMax, true);

        // 1. Dark Graph Workspace Backdrop + Subtle Grid
        dl->AddRectFilled(canvasMin, canvasMax, IM_COL32(15, 17, 21, 255));
        const float bgStep = std::max(16.0f, 48.0f * zoom);
        for (float gx = std::fmod(screenMin.x - canvasMin.x, bgStep); gx < canvasSz.x; gx += bgStep) {
            dl->AddLine(ImVec2(canvasMin.x + gx, canvasMin.y), ImVec2(canvasMin.x + gx, canvasMax.y), IM_COL32(255, 255, 255, 10));
        }
        for (float gy = std::fmod(screenMin.y - canvasMin.y, bgStep); gy < canvasSz.y; gy += bgStep) {
            dl->AddLine(ImVec2(canvasMin.x, canvasMin.y + gy), ImVec2(canvasMax.x, canvasMin.y + gy), IM_COL32(255, 255, 255, 10));
        }

        // 2. Virtual 16:9 Game Screen Frame
        dl->AddRectFilledMultiColor(
            screenMin, screenMax,
            IM_COL32(28, 34, 44, 255), IM_COL32(28, 34, 44, 255),
            IM_COL32(18, 22, 29, 255), IM_COL32(18, 22, 29, 255)
        );
        if (s_UIDesigner.ShowCenterGuides) {
            const float midX = screenMin.x + screenW * 0.5f;
            const float midY = screenMin.y + screenH * 0.5f;
            dl->AddLine(ImVec2(midX, screenMin.y), ImVec2(midX, screenMax.y), IM_COL32(80, 170, 255, 26), 1.0f);
            dl->AddLine(ImVec2(screenMin.x, midY), ImVec2(screenMax.x, midY), IM_COL32(80, 170, 255, 26), 1.0f);
        }
        if (s_UIDesigner.ShowSafeZones) {
            const ImVec2 safeMin(screenMin.x + screenW * 0.05f, screenMin.y + screenH * 0.05f);
            const ImVec2 safeMax(screenMax.x - screenW * 0.05f, screenMax.y - screenH * 0.05f);
            dl->AddRect(safeMin, safeMax, IM_COL32(255, 200, 75, 38), 0.0f, 0, 1.0f);
        }

        // Resolution Badge above top-left corner of virtual screen
        char resHdr[96];
        snprintf(resHdr, sizeof(resHdr), "%.0f x %.0f  |  Zoom %.0f%%  |  %s",
                 refW, refH, zoom * 100.0f, activeCanvas->Name.c_str());
        dl->AddText(ImVec2(screenMin.x + 2.0f, screenMin.y - 18.0f), IM_COL32(165, 180, 200, 215), resHdr);

        // 3. Render Live Canvas Widgets inside the Virtual Screen
        dl->PushClipRect(screenMin, screenMax, true);
        const bool wasEnabled = activeCanvas->Enabled;
        activeCanvas->Enabled = true;
        activeCanvas->Render(screenMin.x, screenMin.y, screenW, screenH, dl, {}, zoom, false);
        activeCanvas->Enabled = wasEnabled;
        dl->PopClipRect();

        // Outer Frame Border
        dl->AddRect(screenMin, screenMax, IM_COL32(72, 168, 245, 185), 0.0f, 0, 1.5f);

        // 4. Interactive Selection, Move & 8-Handle Resize Gizmo
        auto getElemScreenRect = [&](const UIElement& el, ImVec2& outMin, ImVec2& outMax) {
            const Vec2 p = activeCanvas->CalculateScreenPosition(el, screenMin.x, screenMin.y, screenW, screenH, zoom);
            outMin = ImVec2(p.x, p.y);
            outMax = ImVec2(p.x + el.Size.x * zoom, p.y + el.Size.y * zoom);
        };

        // Draw subtle hover outline on non-selected hovered widget
        if (surfaceHovered && s_UIDesigner.DragMode == CanvasDragMode::None) {
            for (int i = static_cast<int>(elements.size()) - 1; i >= 0; --i) {
                if (!elements[i].Visible || i == m_SelectedUIElementIndex) continue;
                ImVec2 eMin, eMax;
                getElemScreenRect(elements[i], eMin, eMax);
                if (io.MousePos.x >= eMin.x && io.MousePos.x <= eMax.x &&
                    io.MousePos.y >= eMin.y && io.MousePos.y <= eMax.y) {
                    dl->AddRect(eMin, eMax, IM_COL32(130, 210, 255, 130), 2.0f, 0, 1.0f);
                    break;
                }
            }
        }

        // Draw Selected Widget Anchor Flower + 8 Resize Handles
        ImVec2 selHandles[8] = {};
        if (m_SelectedUIElementIndex >= 0 && m_SelectedUIElementIndex < static_cast<int>(elements.size())) {
            const UIElement& sel = elements[m_SelectedUIElementIndex];
            ImVec2 eMin, eMax;
            getElemScreenRect(sel, eMin, eMax);

            // Anchor Flower Indicator
            const Vec2 anchorScr = UICanvas::CalculateAnchorPoint(sel.Anchor, screenMin.x, screenMin.y, screenW, screenH);
            const ImVec2 aPt(anchorScr.x, anchorScr.y);
            const ImVec2 pivotPt(eMin.x + (eMax.x - eMin.x) * sel.Pivot.x, eMin.y + (eMax.y - eMin.y) * sel.Pivot.y);

            // Dashed guide line from Anchor to Widget Pivot
            dl->AddLine(aPt, pivotPt, IM_COL32(255, 205, 65, 140), 1.2f);
            // Anchor flower petals (4 small diamonds/triangles around anchor point)
            dl->AddCircleFilled(aPt, 5.5f, IM_COL32(255, 200, 50, 240), 4);
            dl->AddCircle(aPt, 8.5f, IM_COL32(255, 235, 140, 200), 4, 1.3f);

            // Selection Box & Pivot Cross
            dl->AddRect(eMin, eMax, IM_COL32(45, 210, 255, 255), 0.0f, 0, 1.6f);
            dl->AddCircle(pivotPt, 3.5f, IM_COL32(45, 210, 255, 230), 12, 1.2f);

            const float midX = (eMin.x + eMax.x) * 0.5f;
            const float midY = (eMin.y + eMax.y) * 0.5f;
            selHandles[0] = eMin;                   // NW
            selHandles[1] = ImVec2(midX, eMin.y);   // N
            selHandles[2] = ImVec2(eMax.x, eMin.y); // NE
            selHandles[3] = ImVec2(eMax.x, midY);   // E
            selHandles[4] = eMax;                   // SE
            selHandles[5] = ImVec2(midX, eMax.y);   // S
            selHandles[6] = ImVec2(eMin.x, eMax.y); // SW
            selHandles[7] = ImVec2(eMin.x, midY);   // W

            for (int h = 0; h < 8; ++h) {
                const float hs = 4.2f;
                dl->AddRectFilled(ImVec2(selHandles[h].x - hs, selHandles[h].y - hs),
                                  ImVec2(selHandles[h].x + hs, selHandles[h].y + hs),
                                  IM_COL32(255, 255, 255, 250));
                dl->AddRect(ImVec2(selHandles[h].x - hs, selHandles[h].y - hs),
                            ImVec2(selHandles[h].x + hs, selHandles[h].y + hs),
                            IM_COL32(18, 130, 215, 255), 0.0f, 0, 1.3f);
            }
        }

        // Mouse Down: Check 8 Resize Handles first, then Top-Most Widget Hit-Test
        if (surfaceHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            s_UIDesigner.DragMode = CanvasDragMode::None;
            s_UIDesigner.DragElementIdx = -1;

            // 1) Check selected widget's 8 resize handles
            if (m_SelectedUIElementIndex >= 0 && m_SelectedUIElementIndex < static_cast<int>(elements.size())) {
                for (int h = 0; h < 8; ++h) {
                    const float dx = io.MousePos.x - selHandles[h].x;
                    const float dy = io.MousePos.y - selHandles[h].y;
                    if (dx * dx + dy * dy <= 64.0f) {
                        scene->PushUndoState();
                        s_UIDesigner.DragMode = static_cast<CanvasDragMode>(static_cast<int>(CanvasDragMode::ResizeNW) + h);
                        s_UIDesigner.DragElementIdx = m_SelectedUIElementIndex;
                        s_UIDesigner.DragMouseStart = io.MousePos;
                        s_UIDesigner.DragStartPos = elements[m_SelectedUIElementIndex].Position;
                        s_UIDesigner.DragStartSize = elements[m_SelectedUIElementIndex].Size;
                        break;
                    }
                }
            }

            // 2) Otherwise hit-test widgets from top-most to bottom-most
            if (s_UIDesigner.DragMode == CanvasDragMode::None) {
                int hitIdx = -1;
                for (int i = static_cast<int>(elements.size()) - 1; i >= 0; --i) {
                    if (!elements[i].Visible) continue;
                    ImVec2 eMin, eMax;
                    getElemScreenRect(elements[i], eMin, eMax);
                    if (io.MousePos.x >= eMin.x - 3.0f && io.MousePos.x <= eMax.x + 3.0f &&
                        io.MousePos.y >= eMin.y - 3.0f && io.MousePos.y <= eMax.y + 3.0f) {
                        hitIdx = i;
                        break;
                    }
                }
                m_SelectedUIElementIndex = hitIdx;
                if (hitIdx >= 0) {
                    scene->PushUndoState();
                    s_UIDesigner.DragMode = CanvasDragMode::Move;
                    s_UIDesigner.DragElementIdx = hitIdx;
                    s_UIDesigner.DragMouseStart = io.MousePos;
                    s_UIDesigner.DragStartPos = elements[hitIdx].Position;
                    s_UIDesigner.DragStartSize = elements[hitIdx].Size;
                }
            }
        }

        // Active Mouse Dragging (Move or 8-Way Resize in Reference Canvas Space)
        if (s_UIDesigner.DragMode != CanvasDragMode::None) {
            if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) ||
                s_UIDesigner.DragElementIdx < 0 ||
                s_UIDesigner.DragElementIdx >= static_cast<int>(elements.size())) {
                s_UIDesigner.DragMode = CanvasDragMode::None;
                s_UIDesigner.DragElementIdx = -1;
            } else {
                UIElement& el = elements[s_UIDesigner.DragElementIdx];
                const float dx = (io.MousePos.x - s_UIDesigner.DragMouseStart.x) / std::max(0.05f, zoom);
                const float dy = (io.MousePos.y - s_UIDesigner.DragMouseStart.y) / std::max(0.05f, zoom);

                if (s_UIDesigner.DragMode == CanvasDragMode::Move) {
                    el.Position.x = SnapVal(s_UIDesigner.DragStartPos.x + dx, snapStep);
                    el.Position.y = SnapVal(s_UIDesigner.DragStartPos.y + dy, snapStep);
                } else {
                    float left   = s_UIDesigner.DragStartPos.x - s_UIDesigner.DragStartSize.x * el.Pivot.x;
                    float top    = s_UIDesigner.DragStartPos.y - s_UIDesigner.DragStartSize.y * el.Pivot.y;
                    float right  = left + s_UIDesigner.DragStartSize.x;
                    float bottom = top  + s_UIDesigner.DragStartSize.y;

                    const CanvasDragMode m = s_UIDesigner.DragMode;
                    if (m == CanvasDragMode::ResizeNW || m == CanvasDragMode::ResizeW || m == CanvasDragMode::ResizeSW) {
                        left = std::min(right - 8.0f, SnapVal(left + dx, snapStep));
                    }
                    if (m == CanvasDragMode::ResizeNE || m == CanvasDragMode::ResizeE || m == CanvasDragMode::ResizeSE) {
                        right = std::max(left + 8.0f, SnapVal(right + dx, snapStep));
                    }
                    if (m == CanvasDragMode::ResizeNW || m == CanvasDragMode::ResizeN || m == CanvasDragMode::ResizeNE) {
                        top = std::min(bottom - 8.0f, SnapVal(top + dy, snapStep));
                    }
                    if (m == CanvasDragMode::ResizeSW || m == CanvasDragMode::ResizeS || m == CanvasDragMode::ResizeSE) {
                        bottom = std::max(top + 8.0f, SnapVal(bottom + dy, snapStep));
                    }

                    el.Size.x = std::max(8.0f, right - left);
                    el.Size.y = std::max(8.0f, bottom - top);
                    el.Position.x = left + el.Size.x * el.Pivot.x;
                    el.Position.y = top  + el.Size.y * el.Pivot.y;
                }
            }
        }

        // Keyboard shortcuts inside Designer (Delete / Ctrl+D)
        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !io.WantTextInput &&
            m_SelectedUIElementIndex >= 0 && m_SelectedUIElementIndex < static_cast<int>(elements.size())) {
            if (ImGui::IsKeyPressed(ImGuiKey_Delete, false)) {
                scene->PushUndoState();
                elements.erase(elements.begin() + m_SelectedUIElementIndex);
                if (m_SelectedUIElementIndex >= static_cast<int>(elements.size())) {
                    m_SelectedUIElementIndex = static_cast<int>(elements.size()) - 1;
                }
            } else if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_D, false)) {
                scene->PushUndoState();
                UIElement copy = elements[m_SelectedUIElementIndex];
                copy.Name += "_Copy";
                copy.Position.x += 16.0f;
                copy.Position.y += 16.0f;
                elements.push_back(copy);
                m_SelectedUIElementIndex = static_cast<int>(elements.size()) - 1;
            }
        }

        // Subtle helper hint at bottom of workspace
        dl->AddText(ImVec2(canvasMin.x + 10.0f, canvasMax.y - 22.0f),
                    IM_COL32(140, 155, 175, 180),
                    "LMB: Select / Drag / Resize   |   Scroll: Zoom   |   MMB / RMB: Pan   |   Del: Remove");

        dl->PopClipRect();
    }
    ImGui::EndChild();

    ImGui::SameLine(0.0f, 8.0f);

    // -------------------------------------------------------------------------
    // RIGHT COLUMN: UMG DETAILS / WIDGET INSPECTOR
    // -------------------------------------------------------------------------
    ImGui::BeginChild("##UMGRightDetails", ImVec2(rightW, avail.y), true);
    {
        ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), ICON_FA_SLIDERS_H "  DETAILS");
        ImGui::Separator();

        if (m_SelectedUIElementIndex < 0 || m_SelectedUIElementIndex >= static_cast<int>(elements.size())) {
            ImGui::Spacing();
            ImGui::TextDisabled("Select a widget on the Canvas or\nin the Hierarchy to edit its\nAnchors, Slot Transform, Style,\nand Data Bindings.");
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::TextColored(ImVec4(0.45f, 0.92f, 0.62f, 1.0f), "Canvas Info");
            char cNameBuf[64];
            std::snprintf(cNameBuf, sizeof(cNameBuf), "%s", activeCanvas->Name.c_str());
            if (ImGui::InputText("Canvas Name", cNameBuf, sizeof(cNameBuf))) {
                activeCanvas->Name = cNameBuf;
            }
            ImGui::TextDisabled("Widgets: %zu", elements.size());
            ImGui::TextDisabled("Default Engine HUD: Disabled (Clean)");
        } else {
            UIElement& el = elements[m_SelectedUIElementIndex];

            char nameBuf[96];
            std::snprintf(nameBuf, sizeof(nameBuf), "%s", el.Name.c_str());
            if (ImGui::InputText("Name", nameBuf, sizeof(nameBuf))) {
                if (nameBuf[0] != '\0') el.Name = nameBuf;
            }
            ImGui::Checkbox("Is Visible", &el.Visible);

            // 1. UMG 3x3 VISUAL ANCHOR GRID PICKER
            if (ImGui::CollapsingHeader("Slot (Canvas Panel) & Anchors", ImGuiTreeNodeFlags_DefaultOpen)) {
                ImGui::TextDisabled("Anchors (3x3 Screen Pin):");
                static const UIAnchor kAnchorGrid[3][3] = {
                    { UIAnchor::TopLeft,    UIAnchor::TopCenter,    UIAnchor::TopRight },
                    { UIAnchor::CenterLeft, UIAnchor::Center,       UIAnchor::CenterRight },
                    { UIAnchor::BottomLeft, UIAnchor::BottomCenter, UIAnchor::BottomRight }
                };
                static const char* kAnchorShort[3][3] = {
                    { "TL", "TC", "TR" },
                    { "CL", "C",  "CR" },
                    { "BL", "BC", "BR" }
                };

                for (int r = 0; r < 3; ++r) {
                    for (int c = 0; c < 3; ++c) {
                        if (c > 0) ImGui::SameLine(0.0f, 4.0f);
                        const UIAnchor a = kAnchorGrid[r][c];
                        const bool active = (el.Anchor == a);
                        if (active) {
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.58f, 0.95f, 1.0f));
                        }
                        if (ImGui::Button(kAnchorShort[r][c], ImVec2(36.0f, 24.0f))) {
                            scene->PushUndoState();
                            ChangeElementAnchorPreservingVisualRect(el, a, refW, refH);
                        }
                        if (active) {
                            ImGui::PopStyleColor();
                        }
                    }
                    if (r == 0) {
                        ImGui::SameLine(0.0f, 12.0f);
                        if (ImGui::SmallButton("Zero Offset")) {
                            scene->PushUndoState();
                            el.Position = {0.0f, 0.0f};
                        }
                    } else if (r == 1) {
                        ImGui::SameLine(0.0f, 12.0f);
                        if (ImGui::SmallButton("Center Pivot")) {
                            el.Pivot = {0.5f, 0.5f};
                        }
                    }
                }

                ImGui::Spacing();
                ImGui::DragFloat2("Position (X, Y)", &el.Position.x, 1.0f, -4096.0f, 4096.0f, "%.0f px");
                if (ImGui::DragFloat2("Size (W, H)", &el.Size.x, 1.0f, 4.0f, 4096.0f, "%.0f px")) {
                    el.Size.x = std::max(4.0f, el.Size.x);
                    el.Size.y = std::max(4.0f, el.Size.y);
                }
                ImGui::SliderFloat2("Alignment (Pivot)", &el.Pivot.x, 0.0f, 1.0f, "%.2f");
            }

            // 2. APPEARANCE & STYLE
            if (ImGui::CollapsingHeader("Appearance & Style", ImGuiTreeNodeFlags_DefaultOpen)) {
                ImGui::ColorEdit4("Tint / Fill Color", &el.Color.x, ImGuiColorEditFlags_AlphaBar);
                if (el.Type == UIElementType::Panel || el.Type == UIElementType::ProgressBar ||
                    el.Type == UIElementType::Button || el.Type == UIElementType::Slider ||
                    el.Type == UIElementType::Toggle || el.Type == UIElementType::Image ||
                    el.Type == UIElementType::InputField || el.Type == UIElementType::ComboBox) {
                    ImGui::ColorEdit4("Background Color", &el.SecondaryColor.x, ImGuiColorEditFlags_AlphaBar);
                }
                ImGui::SliderFloat("Corner Rounding", &el.Rounding, 0.0f, 32.0f, "%.1f px");
                ImGui::SliderFloat("Border Width", &el.BorderWidth, 0.0f, 8.0f, "%.1f px");
            }

            // 3. CONTENT & DATA BINDING
            if (ImGui::CollapsingHeader("Content & Events", ImGuiTreeNodeFlags_DefaultOpen)) {
                if (el.Type == UIElementType::Text || el.Type == UIElementType::Button ||
                    el.Type == UIElementType::ProgressBar || el.Type == UIElementType::Toggle ||
                    el.Type == UIElementType::InputField) {
                    char txtBuf[256];
                    std::snprintf(txtBuf, sizeof(txtBuf), "%s", el.Text.c_str());
                    const char* lbl = (el.Type == UIElementType::InputField) ? "Placeholder" : "Text";
                    if (ImGui::InputText(lbl, txtBuf, sizeof(txtBuf))) {
                        el.Text = txtBuf;
                    }
                    ImGui::SliderFloat("Font Size", &el.FontSize, 8.0f, 64.0f, "%.0f pt");
                    if (el.Type == UIElementType::Text) {
                        ImGui::Checkbox("Drop Shadow", &el.TextShadow);
                    }
                }

                if (el.Type == UIElementType::InputField) {
                    char valBuf[256];
                    std::snprintf(valBuf, sizeof(valBuf), "%s", el.TextInput.c_str());
                    if (ImGui::InputText("Default Value", valBuf, sizeof(valBuf))) {
                        el.TextInput = valBuf;
                    }
                    ImGui::Checkbox("Password Mode (***)", &el.PasswordMode);
                    ImGui::Checkbox("Read Only", &el.ReadOnly);
                }

                if (el.Type == UIElementType::ComboBox) {
                    std::string joined;
                    for (size_t k = 0; k < el.Items.size(); ++k) {
                        if (k > 0) joined += ",";
                        joined += el.Items[k];
                    }
                    char itemsBuf[512];
                    std::snprintf(itemsBuf, sizeof(itemsBuf), "%s", joined.c_str());
                    if (ImGui::InputText("Items (CSV)", itemsBuf, sizeof(itemsBuf))) {
                        el.Items.clear();
                        std::stringstream iss(itemsBuf);
                        std::string item;
                        while (std::getline(iss, item, ',')) {
                            while (!item.empty() && item.front() == ' ') item.erase(0, 1);
                            while (!item.empty() && item.back() == ' ') item.pop_back();
                            if (!item.empty()) el.Items.push_back(item);
                        }
                        if (!el.Items.empty()) {
                            el.SelectedIndex = std::clamp(el.SelectedIndex, 0, static_cast<int>(el.Items.size()) - 1);
                        } else {
                            el.SelectedIndex = 0;
                        }
                    }
                    ImGui::SliderFloat("Font Size", &el.FontSize, 8.0f, 64.0f, "%.0f pt");
                }

                if (el.Type == UIElementType::ProgressBar || el.Type == UIElementType::Slider) {
                    if (ImGui::SliderFloat("Percent (0..1)", &el.Value, 0.0f, 1.0f, "%.2f")) {
                        el.DisplayValue = el.Value;
                    }
                    if (el.Type == UIElementType::ProgressBar) {
                        ImGui::Checkbox("Show Percentage Label", &el.ShowPercentage);
                    }
                }

                if (el.Type == UIElementType::ProgressBar || el.Type == UIElementType::Text) {
                    const char* bindLabels[] = {
                        "None (Static / Lua Script)",
                        "PlayerHealth",
                        "PlayerStamina",
                        "FPS"
                    };
                    int bindIdx = 0;
                    if (el.BindingSource == "PlayerHealth") bindIdx = 1;
                    else if (el.BindingSource == "PlayerStamina") bindIdx = 2;
                    else if (el.BindingSource == "FPS") bindIdx = 3;
                    if (ImGui::Combo("Property Binding", &bindIdx, bindLabels, IM_ARRAYSIZE(bindLabels))) {
                        el.BindingSource = (bindIdx == 0) ? "" : bindLabels[bindIdx];
                    }
                }

                if (el.Type == UIElementType::Toggle) {
                    ImGui::Checkbox("Checked State", &el.ToggleState);
                }

                if (el.Type == UIElementType::Button || el.Type == UIElementType::Toggle ||
                    el.Type == UIElementType::InputField || el.Type == UIElementType::ComboBox) {
                    char evtBuf[128];
                    std::snprintf(evtBuf, sizeof(evtBuf), "%s", el.OnClickEvent.c_str());
                    const char* evtLbl = (el.Type == UIElementType::InputField) ? "OnSubmit Event" : "OnClick Event";
                    if (ImGui::InputText(evtLbl, evtBuf, sizeof(evtBuf))) {
                        el.OnClickEvent = evtBuf;
                    }
                    const char* evName = el.OnClickEvent.empty() ? el.Name.c_str() : el.OnClickEvent.c_str();
                    ImGui::TextDisabled("Poll: hela.ui_button_clicked(\"%s\")", evName);
                    ImGui::TextDisabled("Or: function OnUIButtonClick(self, name, evt)");
                }

                if (el.Type == UIElementType::Image) {
                    char imgBuf[256];
                    std::snprintf(imgBuf, sizeof(imgBuf), "%s", el.TexturePath.c_str());
                    if (ImGui::InputText("Texture Path", imgBuf, sizeof(imgBuf))) {
                        el.TexturePath = imgBuf;
                    }
                }

                if (el.Type == UIElementType::Crosshair) {
                    const char* styles[] = { "Dot", "Classic Cross", "Tactical Circle" };
                    int st = static_cast<int>(el.CrossStyle);
                    if (ImGui::Combo("Crosshair Style", &st, styles, IM_ARRAYSIZE(styles))) {
                        el.CrossStyle = static_cast<CrosshairStyle>(st);
                    }
                    ImGui::SliderFloat("Center Gap", &el.CrosshairGap, 0.0f, 24.0f, "%.1f px");
                    ImGui::SliderFloat("Arm Length / Radius", &el.CrosshairLength, 1.0f, 32.0f, "%.1f px");
                    ImGui::SliderFloat("Thickness", &el.CrosshairThickness, 0.5f, 6.0f, "%.1f px");
                }
            }
        }
    }
    ImGui::EndChild();

    ImGui::End();
}

} // namespace Hela
