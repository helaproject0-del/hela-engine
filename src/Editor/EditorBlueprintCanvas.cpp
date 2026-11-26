#include "EditorLayer.h"
#include "../Scripting/VisualFlow.h"
#include "../Scene/Scene.h"
#include "../Renderer/Renderer.h"
#include "../Audio/AudioEngine.h"
#include <imgui.h>
#include <imgui_internal.h>
#include <iostream>
#include <cmath>

namespace Hela {

void EditorLayer::DrawBlueprintCanvasWindow(Scene* scene, AudioEngine* /*audio*/, ParticleSystem* /*particles*/) {
    if (!m_ShowBlueprintCanvas) return;

    static ImVec2 s_CanvasScrolling(80.0f, 60.0f);
    static float s_CanvasZoom = 1.0f;
    static int s_DraggingRuleIdx = -1;
    static ImVec2 s_DragNodeStart(0, 0);
    static ImVec2 s_DragMouseStart(0, 0);
    static bool s_ShowLuaModal = false;

    // Interactive Node Editing State
    static int s_EditingRuleIdx = -1;
    static int s_EditingNodeType = -1; // 0 = Event, 1 = Filter, 2 = Action
    static int s_EditingActionIdx = -1;
    static bool s_OpenEditModal = false;

    EntityRecord* selected = (scene && m_SelectedEntityID != 0) ? scene->FindRecord(m_SelectedEntityID) : nullptr;

    ImGui::SetNextWindowSize(ImVec2(1060, 640), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Visual Blueprint Node Canvas###BlueprintCanvas", &m_ShowBlueprintCanvas, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_MenuBar)) {
        ImGui::End();
        return;
    }

    // 1. SLEEK TOOLBAR MENU BAR
    if (ImGui::BeginMenuBar()) {
        if (selected) {
            ImGui::TextColored(ImVec4(0.25f, 0.85f, 1.0f, 1.0f), "  ACTOR: %s (#%u)", selected->Tag.Tag.c_str(), selected->ID);
        } else {
            ImGui::TextDisabled("  No Actor Selected");
        }
        ImGui::Separator();

        ImGui::TextDisabled("Zoom: %.0f%%", s_CanvasZoom * 100.0f);
        if (ImGui::SmallButton("Center (0,0)")) {
            s_CanvasScrolling = ImVec2(80.0f, 60.0f);
            s_CanvasZoom = 1.0f;
        }
        ImGui::Separator();

        if (selected && selected->HasVisualFlow) {
            if (ImGui::BeginMenu("1-Click Wizards")) {
                ImGui::TextDisabled("Gameplay Mechanics");
                if (ImGui::MenuItem("Coin Pickup")) selected->VisualFlow.SetupCoinPickup();
                if (ImGui::MenuItem("Sliding Door")) selected->VisualFlow.SetupSlidingDoor();
                if (ImGui::MenuItem("Locked Door (Checks Key)")) selected->VisualFlow.SetupLockedDoor();
                if (ImGui::MenuItem("Key Pickup (Sets Variable)")) selected->VisualFlow.SetupKeyPickup();
                if (ImGui::MenuItem("Jump Pad")) selected->VisualFlow.SetupJumpPad();
                if (ImGui::MenuItem("Damage Trap")) selected->VisualFlow.SetupDamageTrap();
                if (ImGui::MenuItem("Level Portal")) selected->VisualFlow.SetupLevelPortal();
                if (ImGui::MenuItem("Spinner")) selected->VisualFlow.SetupSpinner();
                if (ImGui::MenuItem("Horror Flicker Light")) selected->VisualFlow.SetupHorrorLight();
                ImGui::Separator();
                ImGui::TextDisabled("Story, Cutscenes & Progression");
                if (ImGui::MenuItem("Readable Story Note [E]")) selected->VisualFlow.SetupStoryNote();
                if (ImGui::MenuItem("Cutscene Trigger Zone")) selected->VisualFlow.SetupCutsceneTrigger();
                if (ImGui::MenuItem("Dialogue NPC [E]")) selected->VisualFlow.SetupDialogueNPC();
                if (ImGui::MenuItem("Auto-Save Checkpoint Beacon")) selected->VisualFlow.SetupCheckpointBeacon();
                ImGui::EndMenu();
            }

            ImGui::Separator();
            if (ImGui::SmallButton("+ Add Rule")) {
                FlowRule newRule;
                newRule.Name = "Rule " + std::to_string(selected->VisualFlow.Rules.size() + 1);
                newRule.CanvasPos = Vec2(80.0f, 80.0f + static_cast<float>(selected->VisualFlow.Rules.size()) * 180.0f);
                FlowAction defaultAct;
                defaultAct.Type = FlowActionType::PlaySound;
                defaultAct.StringParam = "assets/audio/coin.wav";
                newRule.Actions.push_back(defaultAct);
                selected->VisualFlow.Rules.push_back(newRule);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Lua Code")) {
                s_ShowLuaModal = true;
            }
        }
        ImGui::EndMenuBar();
    }

    // 2. CANVAS DRAWING AREA
    ImVec2 canvasOrigin = ImGui::GetCursorScreenPos();
    ImVec2 canvasSize = ImGui::GetContentRegionAvail();
    if (canvasSize.x < 100.0f) canvasSize.x = 100.0f;
    if (canvasSize.y < 100.0f) canvasSize.y = 100.0f;
    ImVec2 canvasMax = ImVec2(canvasOrigin.x + canvasSize.x, canvasOrigin.y + canvasSize.y);

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->PushClipRect(canvasOrigin, canvasMax, true);

    // Deep slate obsidian blueprint background
    drawList->AddRectFilled(canvasOrigin, canvasMax, IM_COL32(14, 16, 22, 255));

    // Pan with Middle Mouse or Right Mouse drag
    ImGuiIO& io = ImGui::GetIO();
    bool canvasHovered = ImGui::IsMouseHoveringRect(canvasOrigin, canvasMax);
    if (canvasHovered) {
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Right, 0.0f) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0f)) {
            s_CanvasScrolling.x += io.MouseDelta.x;
            s_CanvasScrolling.y += io.MouseDelta.y;
        }
        if (io.MouseWheel != 0.0f) {
            float prevZoom = s_CanvasZoom;
            s_CanvasZoom = std::clamp(s_CanvasZoom + io.MouseWheel * 0.1f, 0.45f, 1.8f);
            ImVec2 mouseCanvas = ImVec2(io.MousePos.x - canvasOrigin.x, io.MousePos.y - canvasOrigin.y);
            s_CanvasScrolling.x = mouseCanvas.x - (mouseCanvas.x - s_CanvasScrolling.x) * (s_CanvasZoom / prevZoom);
            s_CanvasScrolling.y = mouseCanvas.y - (mouseCanvas.y - s_CanvasScrolling.y) * (s_CanvasZoom / prevZoom);
        }

        // Right-Click Context Menu on canvas (click without substantial drag)
        if (selected && selected->HasVisualFlow && ImGui::IsMouseReleased(ImGuiMouseButton_Right)) {
            ImVec2 dragDelta = ImGui::GetMouseDragDelta(ImGuiMouseButton_Right);
            if (dragDelta.x * dragDelta.x + dragDelta.y * dragDelta.y < 30.0f) {
                ImGui::OpenPopup("BlueprintCanvasContextMenu");
            }
        }
    }

    // Grid lines (Unreal Engine 5 style Blueprint grid with intersection pluses)
    float minorGridSize = 24.0f * s_CanvasZoom;
    float majorGridSize = 120.0f * s_CanvasZoom;

    float startX = std::fmod(s_CanvasScrolling.x, minorGridSize);
    float startY = std::fmod(s_CanvasScrolling.y, minorGridSize);
    for (float x = canvasOrigin.x + startX; x < canvasMax.x; x += minorGridSize) {
        drawList->AddLine(ImVec2(x, canvasOrigin.y), ImVec2(x, canvasMax.y), IM_COL32(255, 255, 255, 7), 1.0f);
    }
    for (float y = canvasOrigin.y + startY; y < canvasMax.y; y += minorGridSize) {
        drawList->AddLine(ImVec2(canvasOrigin.x, y), ImVec2(canvasMax.x, y), IM_COL32(255, 255, 255, 7), 1.0f);
    }

    float majorStartX = std::fmod(s_CanvasScrolling.x, majorGridSize);
    float majorStartY = std::fmod(s_CanvasScrolling.y, majorGridSize);
    for (float x = canvasOrigin.x + majorStartX; x < canvasMax.x; x += majorGridSize) {
        drawList->AddLine(ImVec2(x, canvasOrigin.y), ImVec2(x, canvasMax.y), IM_COL32(75, 135, 245, 22), 1.0f);
        // Small plus at major grid intersections
        for (float y = canvasOrigin.y + majorStartY; y < canvasMax.y; y += majorGridSize) {
            float s = 2.5f * s_CanvasZoom;
            drawList->AddLine(ImVec2(x - s, y), ImVec2(x + s, y), IM_COL32(110, 175, 255, 45), 1.0f);
            drawList->AddLine(ImVec2(x, y - s), ImVec2(x, y + s), IM_COL32(110, 175, 255, 45), 1.0f);
        }
    }
    for (float y = canvasOrigin.y + majorStartY; y < canvasMax.y; y += majorGridSize) {
        drawList->AddLine(ImVec2(canvasOrigin.x, y), ImVec2(canvasMax.x, y), IM_COL32(75, 135, 245, 22), 1.0f);
    }

    // Dynamic Font & Zoom-Aware Text Helper
    ImFont* font = ImGui::GetFont();
    auto DrawZoomText = [&](ImVec2 pos, ImU32 col, const char* text, float baseFontSize = 13.0f) {
        float scaledSize = std::max(5.0f, baseFontSize * s_CanvasZoom);
        drawList->AddText(font, scaledSize, pos, col, text);
    };

    // World Space Origin (0,0) axes
    ImVec2 gridZero = ImVec2(canvasOrigin.x + s_CanvasScrolling.x, canvasOrigin.y + s_CanvasScrolling.y);
    if (gridZero.x >= canvasOrigin.x && gridZero.x <= canvasMax.x) {
        drawList->AddLine(ImVec2(gridZero.x, canvasOrigin.y), ImVec2(gridZero.x, canvasMax.y), IM_COL32(70, 220, 110, 50), 1.2f);
    }
    if (gridZero.y >= canvasOrigin.y && gridZero.y <= canvasMax.y) {
        drawList->AddLine(ImVec2(canvasOrigin.x, gridZero.y), ImVec2(canvasMax.x, gridZero.y), IM_COL32(230, 75, 75, 50), 1.2f);
    }
    if (gridZero.x >= canvasOrigin.x - 20 && gridZero.x <= canvasMax.x + 20 &&
        gridZero.y >= canvasOrigin.y - 20 && gridZero.y <= canvasMax.y + 20) {
        drawList->AddCircle(gridZero, 5.0f * s_CanvasZoom, IM_COL32(130, 170, 255, 140), 0, 1.5f);
        DrawZoomText(ImVec2(gridZero.x + 8.0f * s_CanvasZoom, gridZero.y + 6.0f * s_CanvasZoom), IM_COL32(140, 165, 205, 160), "Origin (0,0)", 11.0f);
    }

    // If no Actor selected or no VisualFlow
    if (!selected) {
        ImVec2 msgPos = ImVec2(canvasOrigin.x + canvasSize.x * 0.5f - 180.0f, canvasOrigin.y + canvasSize.y * 0.5f - 20.0f);
        drawList->AddText(msgPos, IM_COL32(180, 190, 205, 200), "Select an Actor in the Viewport or Outliner to view its Blueprint Canvas");
        drawList->PopClipRect();
        ImGui::End();
        return;
    }

    if (!selected->HasVisualFlow) {
        ImVec2 msgPos = ImVec2(canvasOrigin.x + canvasSize.x * 0.5f - 160.0f, canvasOrigin.y + canvasSize.y * 0.5f - 30.0f);
        drawList->AddText(msgPos, IM_COL32(220, 225, 235, 230), "This Actor does not have a Visual Flow Blueprint yet.");
        ImGui::SetCursorScreenPos(ImVec2(msgPos.x + 20.0f, msgPos.y + 30.0f));
        if (ImGui::Button("Add Visual Flow Component", ImVec2(240, 32))) {
            selected->VisualFlow = VisualFlowComponent();
            selected->VisualFlow.SetupCoinPickup();
            selected->HasVisualFlow = true;
        }
        drawList->PopClipRect();
        ImGui::End();
        return;
    }

    // Helper: Evaluate point along Cubic Bezier
    auto EvalCubicBezier = [](ImVec2 p0, ImVec2 p1, ImVec2 p2, ImVec2 p3, float t) -> ImVec2 {
        float u = 1.0f - t;
        float tt = t * t;
        float uu = u * u;
        float uuu = uu * u;
        float ttt = tt * t;
        return ImVec2(
            uuu * p0.x + 3.0f * uu * t * p1.x + 3.0f * u * tt * p2.x + ttt * p3.x,
            uuu * p0.y + 3.0f * uu * t * p1.y + 3.0f * u * tt * p2.y + ttt * p3.y
        );
    };

    // Helper: Draw Unreal Engine 5 glowing Bezier Cable with ANIMATED ENERGY PULSES
    auto DrawGlowingWire = [&](ImVec2 pA, ImVec2 pB, ImU32 colorBase, float seedOffset) {
        float dx = std::fabs(pB.x - pA.x) * 0.5f;
        if (dx < 45.0f * s_CanvasZoom) dx = 45.0f * s_CanvasZoom;
        ImVec2 cpA = ImVec2(pA.x + dx, pA.y);
        ImVec2 cpB = ImVec2(pB.x - dx, pB.y);

        ImVec4 colV = ImGui::ColorConvertU32ToFloat4(colorBase);
        ImU32 colGlowOuter = ImGui::ColorConvertFloat4ToU32(ImVec4(colV.x, colV.y, colV.z, 0.16f));
        ImU32 colGlowInner = ImGui::ColorConvertFloat4ToU32(ImVec4(colV.x, colV.y, colV.z, 0.42f));
        ImU32 colCore      = ImGui::ColorConvertFloat4ToU32(ImVec4(colV.x * 1.15f, colV.y * 1.15f, colV.z * 1.15f, 0.95f));

        // 3-pass luminous glow cable
        drawList->AddBezierCubic(pA, cpA, cpB, pB, colGlowOuter, 8.5f * s_CanvasZoom);
        drawList->AddBezierCubic(pA, cpA, cpB, pB, colGlowInner, 4.2f * s_CanvasZoom);
        drawList->AddBezierCubic(pA, cpA, cpB, pB, colCore, 2.0f * s_CanvasZoom);

        // Animated energetic light pulses traveling along the wire
        float curTime = static_cast<float>(ImGui::GetTime());
        for (int p = 0; p < 2; ++p) {
            float phase = std::fmod(curTime * 0.60f + p * 0.5f + seedOffset, 1.0f);
            if (phase < 0.0f) phase += 1.0f;

            ImVec2 pt = EvalCubicBezier(pA, cpA, cpB, pB, phase);

            // Halo & energetic core
            drawList->AddCircleFilled(pt, 6.5f * s_CanvasZoom, colGlowInner);
            drawList->AddCircleFilled(pt, 3.5f * s_CanvasZoom, colCore);
            drawList->AddCircleFilled(pt, 1.8f * s_CanvasZoom, IM_COL32(255, 255, 255, 250));

            // Trailing particle tail
            float tailPhase = phase - 0.04f;
            if (tailPhase >= 0.0f) {
                ImVec2 tailPt = EvalCubicBezier(pA, cpA, cpB, pB, tailPhase);
                drawList->AddCircleFilled(tailPt, 2.4f * s_CanvasZoom, colGlowInner);
            }
        }
    };

    // Helper: Draw UE5 style sharp Chevron Execution Arrow Pin (â–¶)
    auto DrawExecPin = [&](ImVec2 center, float size, ImU32 col) {
        ImVec4 cV = ImGui::ColorConvertU32ToFloat4(col);
        ImU32 halo = ImGui::ColorConvertFloat4ToU32(ImVec4(cV.x, cV.y, cV.z, 0.35f));
        drawList->AddCircleFilled(center, size * 1.4f, halo);

        ImVec2 pA = ImVec2(center.x - size * 0.55f, center.y - size * 0.75f);
        ImVec2 pB = ImVec2(center.x + size * 0.75f, center.y);
        ImVec2 pC = ImVec2(center.x - size * 0.55f, center.y + size * 0.75f);
        ImVec2 pD = ImVec2(center.x - size * 0.15f, center.y);

        drawList->AddTriangleFilled(pA, pB, pD, col);
        drawList->AddTriangleFilled(pD, pB, pC, col);
        drawList->AddTriangle(pA, pB, pC, IM_COL32(255, 255, 255, 220), 1.2f);
    };

    // Helper: Draw Multi-layer Soft Drop Shadow
    auto DrawNodeShadow = [&](ImVec2 nMin, ImVec2 nMax, float rounding, bool isHovered, bool isDragged) {
        int passes = isDragged ? 4 : (isHovered ? 3 : 2);
        float baseSpread = isDragged ? 4.0f : (isHovered ? 3.0f : 2.0f);
        for (int s = 1; s <= passes; ++s) {
            float spread = s * baseSpread * s_CanvasZoom;
            float yOff = s * (isDragged ? 3.5f : 2.2f) * s_CanvasZoom;
            ImU32 shadowCol = IM_COL32(0, 0, 0, (passes + 1 - s) * (isDragged ? 24 : 16));
            drawList->AddRectFilled(
                ImVec2(nMin.x - spread, nMin.y + yOff),
                ImVec2(nMax.x + spread, nMax.y + yOff + spread),
                shadowCol,
                rounding + spread * 0.5f
            );
        }
    };

    // Helper: Draw a complete High-End Visual Node Card with ZOOM-AWARE SCALED FONTS
    auto DrawNodeCard = [&](ImVec2 nMin, ImVec2 nMax, ImU32 headerGradTop, ImU32 accentCol,
                            const char* badgeText, const char* titleText,
                            const char* row1Label, const char* row1Val, ImU32 row1DotCol,
                            const char* row2Label, const char* row2Val, ImU32 row2DotCol,
                            bool isHovered, bool isDragged) {
        float rounding = 7.0f * s_CanvasZoom;
        float headerH = 26.0f * s_CanvasZoom;

        // Shadow
        DrawNodeShadow(nMin, nMax, rounding, isHovered, isDragged);

        // Node Body Fill (Deep dark slate obsidian with frosted glass depth)
        drawList->AddRectFilled(nMin, nMax, IM_COL32(20, 22, 28, 250), rounding);

        // Header Background
        ImVec2 hMin = nMin;
        ImVec2 hMax = ImVec2(nMax.x, nMin.y + headerH);
        drawList->AddRectFilled(hMin, hMax, headerGradTop, rounding, ImDrawFlags_RoundCornersTop);

        // Top glossy highlight line on header (1.5px)
        drawList->AddLine(ImVec2(hMin.x + rounding, hMin.y + 0.5f), ImVec2(hMax.x - rounding, hMin.y + 0.5f), accentCol, 1.5f);

        // Header Badge (Dynamic size based on scaled text)
        float badgeFontSize = std::max(5.0f, 10.0f * s_CanvasZoom);
        ImVec2 badgeTextSize = font->CalcTextSizeA(badgeFontSize, FLT_MAX, 0.0f, badgeText);
        float badgeW = badgeTextSize.x + 8.0f * s_CanvasZoom;
        float badgeH = std::max(10.0f * s_CanvasZoom, badgeTextSize.y + 3.0f * s_CanvasZoom);
        ImVec2 bMin = ImVec2(hMin.x + 6.0f * s_CanvasZoom, hMin.y + (headerH - badgeH) * 0.5f);
        ImVec2 bMax = ImVec2(bMin.x + badgeW, bMin.y + badgeH);
        drawList->AddRectFilled(bMin, bMax, IM_COL32(0, 0, 0, 110), 3.0f * s_CanvasZoom);
        drawList->AddRect(bMin, bMax, accentCol, 3.0f * s_CanvasZoom, 0, 1.0f);
        DrawZoomText(ImVec2(bMin.x + 4.0f * s_CanvasZoom, bMin.y + 1.5f * s_CanvasZoom), accentCol, badgeText, 10.0f);

        // Header Title (Drop shadow + white text, scaled with zoom!)
        float titleFontSize = std::max(6.0f, 12.0f * s_CanvasZoom);
        ImVec2 titlePos = ImVec2(bMax.x + 6.0f * s_CanvasZoom, hMin.y + (headerH - titleFontSize) * 0.5f);
        DrawZoomText(ImVec2(titlePos.x + 1.0f * s_CanvasZoom, titlePos.y + 1.0f * s_CanvasZoom), IM_COL32(0, 0, 0, 220), titleText, 12.0f);
        DrawZoomText(titlePos, IM_COL32(255, 255, 255, 255), titleText, 12.0f);

        // Inner Property Container (Dark recessed well)
        ImVec2 wellMin = ImVec2(nMin.x + 7.0f * s_CanvasZoom, hMax.y + 5.0f * s_CanvasZoom);
        ImVec2 wellMax = ImVec2(nMax.x - 7.0f * s_CanvasZoom, nMax.y - 6.0f * s_CanvasZoom);
        drawList->AddRectFilled(wellMin, wellMax, IM_COL32(13, 14, 18, 225), 4.0f * s_CanvasZoom);
        drawList->AddRect(wellMin, wellMax, IM_COL32(38, 41, 52, 180), 4.0f * s_CanvasZoom, 0, 1.0f);

        // Scaled Property Rows
        float propFontSize = std::max(5.0f, 11.0f * s_CanvasZoom);
        float row1Y = wellMin.y + 5.0f * s_CanvasZoom;
        float bulletR = std::max(1.5f, 2.5f * s_CanvasZoom);

        // Property Row 1
        drawList->AddCircleFilled(ImVec2(wellMin.x + 8.0f * s_CanvasZoom, row1Y + propFontSize * 0.5f), bulletR, row1DotCol);
        DrawZoomText(ImVec2(wellMin.x + 14.0f * s_CanvasZoom, row1Y), IM_COL32(175, 185, 205, 220), row1Label, 11.0f);

        ImVec2 r1LabelSz = font->CalcTextSizeA(propFontSize, FLT_MAX, 0.0f, row1Label);
        float val1X = wellMin.x + 14.0f * s_CanvasZoom + r1LabelSz.x + 6.0f * s_CanvasZoom;
        DrawZoomText(ImVec2(val1X, row1Y), IM_COL32(235, 240, 250, 255), row1Val, 11.0f);

        // Property Row 2
        float row2Y = row1Y + propFontSize + 5.0f * s_CanvasZoom;
        drawList->AddCircleFilled(ImVec2(wellMin.x + 8.0f * s_CanvasZoom, row2Y + propFontSize * 0.5f), bulletR, row2DotCol);
        DrawZoomText(ImVec2(wellMin.x + 14.0f * s_CanvasZoom, row2Y), IM_COL32(175, 185, 205, 220), row2Label, 11.0f);

        ImVec2 r2LabelSz = font->CalcTextSizeA(propFontSize, FLT_MAX, 0.0f, row2Label);
        float val2X = wellMin.x + 14.0f * s_CanvasZoom + r2LabelSz.x + 6.0f * s_CanvasZoom;
        DrawZoomText(ImVec2(val2X, row2Y), IM_COL32(235, 240, 250, 255), row2Val, 11.0f);

        // Outer Border (Electric highlight on hover/drag)
        ImU32 borderCol = IM_COL32(45, 48, 62, 220);
        float borderThickness = 1.2f;
        if (isDragged) {
            borderCol = IM_COL32(80, 225, 255, 255);
            borderThickness = 2.0f;
        } else if (isHovered) {
            borderCol = IM_COL32(120, 180, 255, 230);
            borderThickness = 1.6f;
        }
        drawList->AddRect(nMin, nMax, borderCol, rounding, 0, borderThickness);
    };

    // Draw Visual Nodes and Connecting Wires!
    auto& vf = selected->VisualFlow;
    size_t totalWires = 0;
    int ruleToDelete = -1;
    int ruleToAddAction = -1;
    std::pair<int, int> actionToDelete = { -1, -1 };

    for (size_t rIdx = 0; rIdx < vf.Rules.size(); ++rIdx) {
        auto& rule = vf.Rules[rIdx];
        ImVec2 ruleRootPos = ImVec2(gridZero.x + rule.CanvasPos.x * s_CanvasZoom,
                                    gridZero.y + rule.CanvasPos.y * s_CanvasZoom);

        float nodeW = 215.0f * s_CanvasZoom;
        float nodeH = 115.0f * s_CanvasZoom;
        float headerH = 26.0f * s_CanvasZoom;
        float pinSize = 5.5f * s_CanvasZoom;

        // ---- NODE 1: EVENT (WHEN) ----
        ImVec2 n1Min = ruleRootPos;
        ImVec2 n1Max = ImVec2(n1Min.x + nodeW, n1Min.y + nodeH);
        ImVec2 headerMin = n1Min;
        ImVec2 headerMax = ImVec2(n1Max.x, n1Min.y + headerH);

        bool headerHovered = ImGui::IsMouseHoveringRect(headerMin, headerMax);
        bool isDragging = (s_DraggingRuleIdx == static_cast<int>(rIdx));

        if (headerHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            s_DraggingRuleIdx = static_cast<int>(rIdx);
            s_DragMouseStart = io.MousePos;
            s_DragNodeStart = ImVec2(rule.CanvasPos.x, rule.CanvasPos.y);
        }
        if (isDragging) {
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                float dx = (io.MousePos.x - s_DragMouseStart.x) / s_CanvasZoom;
                float dy = (io.MousePos.y - s_DragMouseStart.y) / s_CanvasZoom;
                rule.CanvasPos.x = s_DragNodeStart.x + dx;
                rule.CanvasPos.y = s_DragNodeStart.y + dy;
            } else {
                s_DraggingRuleIdx = -1;
                isDragging = false;
            }
        }

        char evtDesc[128] = "Instant";
        if (rule.EventType == FlowEventType::OnPlayerProximityEnter || rule.EventType == FlowEventType::OnPlayerProximityExit)
            snprintf(evtDesc, sizeof(evtDesc), "Radius: %.1fm", rule.TriggerDistance);
        else if (rule.EventType == FlowEventType::OnTimer)
            snprintf(evtDesc, sizeof(evtDesc), "Period: %.2fs", rule.TimerInterval);
        else if (rule.EventType == FlowEventType::OnKeyPress)
            snprintf(evtDesc, sizeof(evtDesc), "Key: [%s]", rule.KeyCode.c_str());

        char oneShotDesc[64];
        snprintf(oneShotDesc, sizeof(oneShotDesc), "%s", rule.TriggerOnce ? "One-Shot" : "Repeating");

        DrawNodeCard(n1Min, n1Max,
                     IM_COL32(185, 32, 50, 255), IM_COL32(255, 105, 125, 255),
                     "EVENT", FlowEventToString(rule.EventType),
                     "Trigger:", evtDesc, IM_COL32(255, 100, 110, 255),
                     "Mode:", oneShotDesc, IM_COL32(170, 180, 195, 255),
                     headerHovered, isDragging);

        // Delete rule button in header (scaled with zoom)
        float delSize = std::max(8.0f, 15.0f * s_CanvasZoom);
        ImVec2 delMin = ImVec2(headerMax.x - delSize - 4.0f * s_CanvasZoom, headerMin.y + (headerH - delSize) * 0.5f);
        ImVec2 delMax = ImVec2(delMin.x + delSize, delMin.y + delSize);
        bool delHovered = ImGui::IsMouseHoveringRect(delMin, delMax);
        drawList->AddRectFilled(delMin, delMax, delHovered ? IM_COL32(220, 45, 55, 255) : IM_COL32(0, 0, 0, 80), 3.0f * s_CanvasZoom);
        DrawZoomText(ImVec2(delMin.x + 3.0f * s_CanvasZoom, delMin.y + 1.0f * s_CanvasZoom), IM_COL32(255, 255, 255, 230), "x", 10.0f);
        if (delHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            ruleToDelete = static_cast<int>(rIdx);
        }

        // Click on Event Node body to edit properties!
        bool n1BodyHovered = ImGui::IsMouseHoveringRect(n1Min, n1Max) && !headerHovered && !delHovered;
        if (n1BodyHovered) {
            ImGui::SetTooltip("Click to Edit Event Trigger Parameters");
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                s_EditingRuleIdx = static_cast<int>(rIdx);
                s_EditingNodeType = 0; // Event
                s_EditingActionIdx = -1;
                s_OpenEditModal = true;
            }
        }

        // Event Output Pin (UE5 Chevron Arrow â–¶)
        ImVec2 n1OutPin = ImVec2(n1Max.x, n1Min.y + headerH * 0.5f);
        DrawExecPin(n1OutPin, pinSize, IM_COL32(255, 80, 95, 255));

        // ---- NODE 2: CONDITION (IF) ----
        ImVec2 n2Min = ImVec2(n1Max.x + 55.0f * s_CanvasZoom, n1Min.y);
        ImVec2 n2Max = ImVec2(n2Min.x + nodeW, n2Min.y + nodeH);
        ImVec2 n2InPin = ImVec2(n2Min.x, n2Min.y + headerH * 0.5f);

        // Wire 1: Event -> Condition (Glowing + Animated Pulses!)
        DrawGlowingWire(n1OutPin, n2InPin, IM_COL32(255, 110, 110, 255), static_cast<float>(rIdx) * 0.33f);
        totalWires++;

        DrawExecPin(n2InPin, pinSize, IM_COL32(255, 195, 45, 255));

        char condDesc[64] = "Always Pass";
        if (rule.ConditionType != FlowConditionType::None) {
            snprintf(condDesc, sizeof(condDesc), "Value: %.1f", rule.ConditionValue);
        }

        bool n2Hovered = ImGui::IsMouseHoveringRect(n2Min, n2Max);
        DrawNodeCard(n2Min, n2Max,
                     IM_COL32(195, 130, 15, 255), IM_COL32(255, 200, 60, 255),
                     "FILTER", FlowConditionToString(rule.ConditionType),
                     "Condition:", (rule.ConditionType == FlowConditionType::None ? "No Filter" : "Check Target"), IM_COL32(255, 205, 75, 255),
                     "Threshold:", condDesc, IM_COL32(170, 180, 195, 255),
                     n2Hovered, isDragging);

        if (n2Hovered) {
            ImGui::SetTooltip("Click to Edit Condition & Filter Parameters");
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                s_EditingRuleIdx = static_cast<int>(rIdx);
                s_EditingNodeType = 1; // Filter
                s_EditingActionIdx = -1;
                s_OpenEditModal = true;
            }
        }

        // Condition Output Pin
        ImVec2 n2OutPin = ImVec2(n2Max.x, n2Min.y + headerH * 0.5f);
        DrawExecPin(n2OutPin, pinSize, IM_COL32(255, 195, 45, 255));

        // ---- NODES 3+: ACTIONS (THEN...) ----
        ImVec2 prevOutPin = n2OutPin;

        for (size_t aIdx = 0; aIdx < rule.Actions.size(); ++aIdx) {
            auto& act = rule.Actions[aIdx];
            ImVec2 nAMin = ImVec2(n2Max.x + (55.0f + aIdx * 270.0f) * s_CanvasZoom, n1Min.y);
            ImVec2 nAMax = ImVec2(nAMin.x + nodeW, nAMin.y + nodeH);
            ImVec2 nAInPin = ImVec2(nAMin.x, nAMin.y + headerH * 0.5f);

            // Action Node Themes
            ImU32 actHeader = IM_COL32(22, 140, 75, 255);
            ImU32 actAccent = IM_COL32(65, 230, 135, 255);
            const char* actBadge = "ACTION";

            if (act.Type == FlowActionType::MoveToPosition || act.Type == FlowActionType::TranslateOffset ||
                act.Type == FlowActionType::PushPlayer || act.Type == FlowActionType::RotateContinuous || act.Type == FlowActionType::LookAtPlayer) {
                actHeader = IM_COL32(18, 115, 205, 255);
                actAccent = IM_COL32(75, 190, 255, 255);
                actBadge = "MOTION";
            } else if (act.Type == FlowActionType::SpawnExplosion || act.Type == FlowActionType::SpawnSparks || act.Type == FlowActionType::ToggleLight || act.Type == FlowActionType::CameraShake) {
                actHeader = IM_COL32(140, 42, 175, 255);
                actAccent = IM_COL32(215, 110, 255, 255);
                actBadge = "FX/LIGHT";
            } else if (act.Type == FlowActionType::PlayCutscene || act.Type == FlowActionType::StartDialogue ||
                       act.Type == FlowActionType::StartQuest || act.Type == FlowActionType::AdvanceQuest ||
                       act.Type == FlowActionType::ShowStoryNote || act.Type == FlowActionType::SaveCheckpoint) {
                actHeader = IM_COL32(180, 92, 22, 255);
                actAccent = IM_COL32(255, 172, 68, 255);
                actBadge = "STORY";
            } else if (act.Type == FlowActionType::LoadHUDCanvas || act.Type == FlowActionType::SetHUDText || act.Type == FlowActionType::SetHUDProgress) {
                actHeader = IM_COL32(20, 128, 138, 255);
                actAccent = IM_COL32(72, 225, 235, 255);
                actBadge = "HUD/UI";
            }

            // Wire from previous pin to this action!
            DrawGlowingWire(prevOutPin, nAInPin, actAccent, static_cast<float>(rIdx + aIdx) * 0.28f);
            totalWires++;

            DrawExecPin(nAInPin, pinSize, actAccent);

            // Action parameter description
            char actVal1[128] = "";
            char actVal2[128] = "";
            if (act.Type == FlowActionType::PlaySound || act.Type == FlowActionType::PlayMusic) {
                snprintf(actVal1, sizeof(actVal1), "%s", act.StringParam.empty() ? "(none)" : act.StringParam.c_str());
                snprintf(actVal2, sizeof(actVal2), "Vol: %.1f", act.FloatParam);
            } else if (act.Type == FlowActionType::AddScore) {
                snprintf(actVal1, sizeof(actVal1), "+%.0f pts", act.FloatParam);
                snprintf(actVal2, sizeof(actVal2), "Global Score");
            } else if (act.Type == FlowActionType::ShowBanner) {
                snprintf(actVal1, sizeof(actVal1), "%s", act.StringParam.c_str());
                snprintf(actVal2, sizeof(actVal2), "Dur: %.1fs", act.FloatParam);
            } else if (act.Type == FlowActionType::MoveToPosition || act.Type == FlowActionType::TranslateOffset) {
                snprintf(actVal1, sizeof(actVal1), "Offset Y: +%.1fm", act.VecParam.y);
                snprintf(actVal2, sizeof(actVal2), "Time: %.1fs", act.FloatParam);
            } else if (act.Type == FlowActionType::PushPlayer) {
                snprintf(actVal1, sizeof(actVal1), "Impulse Y: +%.1f", act.VecParam.y);
                snprintf(actVal2, sizeof(actVal2), "Jump Boost");
            } else if (act.Type == FlowActionType::DamagePlayer) {
                snprintf(actVal1, sizeof(actVal1), "-%.0f HP", act.FloatParam);
                snprintf(actVal2, sizeof(actVal2), "Direct Harm");
            } else if (act.Type == FlowActionType::DestroyActor) {
                snprintf(actVal1, sizeof(actVal1), "Delete Actor");
                snprintf(actVal2, sizeof(actVal2), "Clean Memory");
            } else if (act.Type == FlowActionType::SetGlobalVariable) {
                snprintf(actVal1, sizeof(actVal1), "%s", act.StringParam.empty() ? "(var)" : act.StringParam.c_str());
                snprintf(actVal2, sizeof(actVal2), "= %.2f", act.FloatParam);
            } else if (act.Type == FlowActionType::PlayCutscene || act.Type == FlowActionType::LoadHUDCanvas) {
                snprintf(actVal1, sizeof(actVal1), "%s", act.StringParam.empty() ? "(path)" : act.StringParam.c_str());
                snprintf(actVal2, sizeof(actVal2), act.Type == FlowActionType::PlayCutscene ? "Mid-Game Seq" : "Load .hela_ui");
            } else if (act.Type == FlowActionType::StartDialogue || act.Type == FlowActionType::StartQuest ||
                       act.Type == FlowActionType::AdvanceQuest || act.Type == FlowActionType::SetHUDText ||
                       act.Type == FlowActionType::ShowStoryNote) {
                snprintf(actVal1, sizeof(actVal1), "%s", act.StringParam.empty() ? "(target)" : act.StringParam.c_str());
                snprintf(actVal2, sizeof(actVal2), "%s", act.SubStringParam.empty() ? "(default)" : act.SubStringParam.c_str());
            } else if (act.Type == FlowActionType::SetHUDProgress) {
                snprintf(actVal1, sizeof(actVal1), "%s", act.StringParam.empty() ? "(bar)" : act.StringParam.c_str());
                snprintf(actVal2, sizeof(actVal2), "Fill: %.0f%%", act.FloatParam * 100.0f);
            } else if (act.Type == FlowActionType::SaveCheckpoint) {
                snprintf(actVal1, sizeof(actVal1), "%s", act.StringParam.empty() ? "CHECKPOINT" : act.StringParam.c_str());
                snprintf(actVal2, sizeof(actVal2), "Auto-Save Slot 0");
            } else {
                snprintf(actVal1, sizeof(actVal1), "Value: %.1f", act.FloatParam);
                snprintf(actVal2, sizeof(actVal2), "Default");
            }

            bool nAHovered = ImGui::IsMouseHoveringRect(nAMin, nAMax);
            DrawNodeCard(nAMin, nAMax,
                         actHeader, actAccent,
                         actBadge, FlowActionToString(act.Type),
                         "Target:", actVal1, actAccent,
                         "Setting:", actVal2, IM_COL32(170, 180, 195, 255),
                         nAHovered, isDragging);

            // Action delete [x] button in top-right of header
            float actDelSize = std::max(8.0f, 15.0f * s_CanvasZoom);
            ImVec2 actDelMin = ImVec2(nAMax.x - actDelSize - 4.0f * s_CanvasZoom, nAMin.y + (headerH - actDelSize) * 0.5f);
            ImVec2 actDelMax = ImVec2(actDelMin.x + actDelSize, actDelMin.y + actDelSize);
            bool actDelHovered = ImGui::IsMouseHoveringRect(actDelMin, actDelMax);
            drawList->AddRectFilled(actDelMin, actDelMax, actDelHovered ? IM_COL32(220, 45, 55, 255) : IM_COL32(0, 0, 0, 80), 3.0f * s_CanvasZoom);
            DrawZoomText(ImVec2(actDelMin.x + 3.0f * s_CanvasZoom, actDelMin.y + 1.0f * s_CanvasZoom), IM_COL32(255, 255, 255, 230), "x", 10.0f);
            if (actDelHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                actionToDelete = { static_cast<int>(rIdx), static_cast<int>(aIdx) };
            }

            // Click action card to edit
            if (nAHovered && !actDelHovered) {
                ImGui::SetTooltip("Click to Edit Action Properties & Parameters");
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                    s_EditingRuleIdx = static_cast<int>(rIdx);
                    s_EditingNodeType = 2; // Action
                    s_EditingActionIdx = static_cast<int>(aIdx);
                    s_OpenEditModal = true;
                }
            }

            // Action Output Pin
            ImVec2 nAOutPin = ImVec2(nAMax.x, nAMin.y + headerH * 0.5f);
            DrawExecPin(nAOutPin, pinSize, actAccent);

            prevOutPin = nAOutPin;
        }

        // Add Action quick button at end of rule chain (scaled with zoom)
        float addBtnW = 75.0f * s_CanvasZoom;
        float addBtnH = 22.0f * s_CanvasZoom;
        ImVec2 addBtnPos = ImVec2(prevOutPin.x + 20.0f * s_CanvasZoom, prevOutPin.y - addBtnH * 0.5f);
        ImVec2 addBtnMax = ImVec2(addBtnPos.x + addBtnW, addBtnPos.y + addBtnH);
        bool addHovered = ImGui::IsMouseHoveringRect(addBtnPos, addBtnMax);
        drawList->AddRectFilled(addBtnPos, addBtnMax,
                                addHovered ? IM_COL32(35, 170, 95, 240) : IM_COL32(25, 30, 42, 200), 4.5f * s_CanvasZoom);
        drawList->AddRect(addBtnPos, addBtnMax,
                          IM_COL32(50, 190, 110, 200), 4.5f * s_CanvasZoom, 0, 1.0f);
        DrawZoomText(ImVec2(addBtnPos.x + 8.0f * s_CanvasZoom, addBtnPos.y + 3.0f * s_CanvasZoom),
                     IM_COL32(235, 255, 240, 240), "+ Action", 11.0f);
        if (addHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            ruleToAddAction = static_cast<int>(rIdx);
        }
    }

    if (ruleToAddAction >= 0 && ruleToAddAction < static_cast<int>(vf.Rules.size())) {
        FlowAction newAct;
        newAct.Type = FlowActionType::PlaySound;
        newAct.StringParam = "assets/audio/coin.wav";
        vf.Rules[ruleToAddAction].Actions.push_back(newAct);
    }
    if (actionToDelete.first >= 0 && actionToDelete.first < static_cast<int>(vf.Rules.size())) {
        auto& r = vf.Rules[actionToDelete.first];
        if (actionToDelete.second >= 0 && actionToDelete.second < static_cast<int>(r.Actions.size())) {
            r.Actions.erase(r.Actions.begin() + actionToDelete.second);
        }
    }
    if (ruleToDelete >= 0 && ruleToDelete < static_cast<int>(vf.Rules.size())) {
        vf.Rules.erase(vf.Rules.begin() + ruleToDelete);
    }

    // 3. FLOATING GLASSMORPHISM BOTTOM HUD BAR (Stays fixed crisp size as screen overlay)
    float hudW = canvasSize.x - 30.0f;
    float hudH = 28.0f;
    ImVec2 hudMin = ImVec2(canvasOrigin.x + 15.0f, canvasMax.y - hudH - 12.0f);
    ImVec2 hudMax = ImVec2(hudMin.x + hudW, hudMin.y + hudH);

    // Dark translucent glass backing + neon border
    drawList->AddRectFilled(hudMin, hudMax, IM_COL32(16, 18, 25, 220), 8.0f);
    drawList->AddRect(hudMin, hudMax, IM_COL32(50, 60, 85, 180), 8.0f, 0, 1.0f);

    char hudLeft[256];
    snprintf(hudLeft, sizeof(hudLeft), "  FLOW: C++ NATIVE (0.00ms)  |  ACTOR: %s (#%u)  |  NODES: %zu  |  WIRES: %zu  |  ZOOM: %.0f%%",
             selected->Tag.Tag.c_str(), selected->ID,
             vf.Rules.size() * 3, totalWires, s_CanvasZoom * 100.0f);
    drawList->AddText(ImVec2(hudMin.x + 8.0f, hudMin.y + 6.0f), IM_COL32(165, 195, 235, 230), hudLeft);

    const char* hudRight = "MMB/RMB Drag: Pan  |  Wheel: Zoom  |  LMB: Drag/Click Node  |  RMB: Menu  ";
    ImVec2 txtSz = ImGui::CalcTextSize(hudRight);
    drawList->AddText(ImVec2(hudMax.x - txtSz.x - 8.0f, hudMin.y + 6.0f), IM_COL32(130, 145, 170, 200), hudRight);

    // Soft Edge Vignette around Canvas
    drawList->AddRect(canvasOrigin, canvasMax, IM_COL32(0, 0, 0, 90), 0.0f, 0, 4.0f);

    drawList->PopClipRect();

    // 4. RIGHT-CLICK CANVAS CONTEXT MENU
    if (ImGui::BeginPopup("BlueprintCanvasContextMenu")) {
        ImGui::TextColored(ImVec4(0.3f, 0.85f, 1.0f, 1.0f), ICON_FA_BOLT " BLUEPRINT CANVAS ACTIONS");
        ImGui::Separator();

        if (ImGui::MenuItem("âž• Add New Flow Rule")) {
            FlowRule newRule;
            newRule.Name = "Rule " + std::to_string(selected->VisualFlow.Rules.size() + 1);
            ImVec2 mouseCanvas = ImVec2((io.MousePos.x - gridZero.x) / s_CanvasZoom,
                                        (io.MousePos.y - gridZero.y) / s_CanvasZoom);
            newRule.CanvasPos = Vec2(mouseCanvas.x, mouseCanvas.y);
            FlowAction defaultAct;
            defaultAct.Type = FlowActionType::PlaySound;
            defaultAct.StringParam = "assets/audio/coin.wav";
            newRule.Actions.push_back(defaultAct);
            selected->VisualFlow.Rules.push_back(newRule);
        }

        if (ImGui::BeginMenu("ðŸª„ Quick Blueprint Presets")) {
            if (ImGui::MenuItem("ðŸ’° Coin Pickup (Spin + Sound + Score)")) {
                selected->VisualFlow.SetupCoinPickup();
            }
            if (ImGui::MenuItem("ðŸšª Sliding Gate / Door (Proximity Open)")) {
                selected->VisualFlow.SetupSlidingDoor();
            }
            if (ImGui::MenuItem("ðŸš€ Jump Pad (Launch Player Impulse)")) {
                selected->VisualFlow.SetupJumpPad();
            }
            if (ImGui::MenuItem("â˜ ï¸ Damage Spike Trap (Harm On Touch)")) {
                selected->VisualFlow.SetupDamageTrap();
            }
            if (ImGui::MenuItem("ðŸŒ€ Level Portal (Load Scene On Proximity)")) {
                selected->VisualFlow.SetupLevelPortal();
            }
            if (ImGui::MenuItem("ðŸ”„ Continuous Spinner (Continuous Yaw Rotation)")) {
                selected->VisualFlow.SetupSpinner();
            }
            if (ImGui::MenuItem("ðŸ’¡ Flickering Horror Light")) {
                selected->VisualFlow.SetupHorrorLight();
            }
            ImGui::EndMenu();
        }

        ImGui::Separator();
        if (ImGui::MenuItem("ðŸ“œ View Generated Lua Script")) {
            s_ShowLuaModal = true;
        }
        if (ImGui::MenuItem("ðŸŽ¯ Reset View to Origin (0,0)")) {
            s_CanvasScrolling = ImVec2(80.0f, 60.0f);
            s_CanvasZoom = 1.0f;
        }
        if (ImGui::MenuItem("ðŸ§¹ Clear All Rules")) {
            selected->VisualFlow.Rules.clear();
        }

        ImGui::EndPopup();
    }

    // 5. INTERACTIVE NODE PROPERTIES MODAL
    if (s_OpenEditModal) {
        ImGui::OpenPopup("Edit Node Properties###EditNodeModal");
        s_OpenEditModal = false;
    }
    bool modalOpen = true;
    if (ImGui::BeginPopupModal("Edit Node Properties###EditNodeModal", &modalOpen, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (!selected || !selected->HasVisualFlow || s_EditingRuleIdx < 0 || s_EditingRuleIdx >= static_cast<int>(selected->VisualFlow.Rules.size())) {
            ImGui::TextDisabled("No node selected or entity removed.");
            if (ImGui::Button("Close")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        } else {
            auto& rule = selected->VisualFlow.Rules[s_EditingRuleIdx];

            if (s_EditingNodeType == 0) {
                // ---- EVENT NODE EDITOR ----
                ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.55f, 1.0f), ICON_FA_BOLT " Edit Event Node  [Rule: %s]", rule.Name.c_str());
                ImGui::Separator();

                // Rule Name
                char nameBuf[64];
                strncpy(nameBuf, rule.Name.c_str(), sizeof(nameBuf));
                nameBuf[sizeof(nameBuf) - 1] = '\0';
                if (ImGui::InputText("Rule Name", nameBuf, sizeof(nameBuf))) {
                    rule.Name = nameBuf;
                }

                ImGui::Checkbox("Rule Enabled", &rule.Enabled);
                ImGui::Checkbox("One-Shot Execution (Trigger only once per session)", &rule.TriggerOnce);

                ImGui::Spacing();
                ImGui::TextDisabled("EVENT TRIGGER:");

                const char* eventNames[] = {
                    "On Start (Play Mode Begin)",
                    "On Update (Every Frame)",
                    "On Player Proximity Enter",
                    "On Player Proximity Exit",
                    "On Interact [E]",
                    "On Damage",
                    "On Key Press",
                    "On Timer"
                };
                int currentEvt = static_cast<int>(rule.EventType);
                if (ImGui::Combo("Event Type", &currentEvt, eventNames, IM_ARRAYSIZE(eventNames))) {
                    rule.EventType = static_cast<FlowEventType>(currentEvt);
                }

                if (rule.EventType == FlowEventType::OnPlayerProximityEnter || rule.EventType == FlowEventType::OnPlayerProximityExit) {
                    ImGui::DragFloat("Trigger Distance (m)", &rule.TriggerDistance, 0.1f, 0.2f, 50.0f, "%.1f m");
                } else if (rule.EventType == FlowEventType::OnKeyPress) {
                    char keyBuf[32];
                    strncpy(keyBuf, rule.KeyCode.c_str(), sizeof(keyBuf));
                    keyBuf[sizeof(keyBuf) - 1] = '\0';
                    if (ImGui::InputText("Trigger Key", keyBuf, sizeof(keyBuf))) {
                        rule.KeyCode = keyBuf;
                    }
                    ImGui::SameLine();
                    ImGui::TextDisabled("(E, F, Space, Shift, Q, R, 1, 2)");
                } else if (rule.EventType == FlowEventType::OnTimer) {
                    ImGui::DragFloat("Timer Interval (s)", &rule.TimerInterval, 0.05f, 0.05f, 60.0f, "%.2f s");
                }

            } else if (s_EditingNodeType == 1) {
                // ---- FILTER / CONDITION NODE EDITOR ----
                ImGui::TextColored(ImVec4(1.0f, 0.80f, 0.25f, 1.0f), ICON_FA_SLIDERS_H " Edit Condition / Filter Node  [Rule: %s]", rule.Name.c_str());
                ImGui::Separator();

                const char* condNames[] = {
                    "None (Always Pass)",
                    "If Player Closer Than",
                    "If Player Further Than",
                    "If Health Less Than",
                    "If Variable Equals",
                    "If Variable >=",
                    "If Not Triggered Yet (One-Shot)"
                };
                int currentCond = static_cast<int>(rule.ConditionType);
                if (ImGui::Combo("Condition Type", &currentCond, condNames, IM_ARRAYSIZE(condNames))) {
                    rule.ConditionType = static_cast<FlowConditionType>(currentCond);
                }

                if (rule.ConditionType == FlowConditionType::IfPlayerCloserThan || rule.ConditionType == FlowConditionType::IfPlayerFurtherThan) {
                    ImGui::DragFloat("Distance Threshold (m)", &rule.ConditionValue, 0.1f, 0.1f, 100.0f, "%.1f m");
                } else if (rule.ConditionType == FlowConditionType::IfHealthLessThan) {
                    ImGui::DragFloat("Health Threshold (HP)", &rule.ConditionValue, 1.0f, 0.0f, 1000.0f, "%.0f HP");
                } else if (rule.ConditionType == FlowConditionType::IfGlobalVariableEquals || rule.ConditionType == FlowConditionType::IfGlobalVariableGreater) {
                    char varBuf[64];
                    strncpy(varBuf, rule.ConditionVar.c_str(), sizeof(varBuf));
                    varBuf[sizeof(varBuf) - 1] = '\0';
                    if (ImGui::InputText("Variable Name", varBuf, sizeof(varBuf))) {
                        rule.ConditionVar = varBuf;
                    }
                    ImGui::DragFloat("Comparison Value", &rule.ConditionValue, 1.0f, -9999.0f, 9999.0f, "%.1f");
                }

            } else if (s_EditingNodeType == 2) {
                // ---- ACTION NODE EDITOR ----
                if (s_EditingActionIdx >= 0 && s_EditingActionIdx < static_cast<int>(rule.Actions.size())) {
                    auto& act = rule.Actions[s_EditingActionIdx];
                    ImGui::TextColored(ImVec4(0.3f, 0.95f, 0.6f, 1.0f), ICON_FA_MAGIC " Edit Action Node #%d  [Rule: %s]", s_EditingActionIdx + 1, rule.Name.c_str());
                    ImGui::Separator();

                    const char* actionNames[] = {
                        "Play Sound",
                        "Play Music",
                        "Stop Music",
                        "Show Banner",
                        "Show Notification",
                        "Set Objective",
                        "Add Score",
                        "Move To Position",
                        "Translate Offset",
                        "Rotate Continuous",
                        "Look At Player",
                        "Push Player (Jump Pad)",
                        "Teleport Player",
                        "Damage Player",
                        "Heal Player",
                        "Set Actor Active",
                        "Destroy Actor",
                        "Toggle / Set Light",
                        "Spawn Explosion VFX",
                        "Spawn Sparks VFX",
                        "Load Level / Scene",
                        "Set Global Variable",
                        "Camera Shake",
                        "Play Cutscene (.hela_seq)",
                        "Start Dialogue (.hela_dlg)",
                        "Start Quest",
                        "Advance Quest Objective",
                        "Load HUD Canvas (.hela_ui)",
                        "Set HUD Text",
                        "Set HUD Progress Bar",
                        "Save Checkpoint",
                        "Show Story Note"
                    };

                    int currentAct = static_cast<int>(act.Type);
                    if (ImGui::Combo("Action Type", &currentAct, actionNames, IM_ARRAYSIZE(actionNames))) {
                        act.Type = static_cast<FlowActionType>(currentAct);
                    }

                    ImGui::Spacing();
                    ImGui::TextDisabled("PARAMETERS:");

                    if (act.Type == FlowActionType::PlaySound || act.Type == FlowActionType::PlayMusic) {
                        char soundBuf[256];
                        strncpy(soundBuf, act.StringParam.c_str(), sizeof(soundBuf));
                        soundBuf[sizeof(soundBuf) - 1] = '\0';
                        if (ImGui::InputText("Audio Path (.wav/.mp3)", soundBuf, sizeof(soundBuf))) {
                            act.StringParam = soundBuf;
                        }
                        ImGui::SliderFloat("Volume", &act.FloatParam, 0.0f, 1.0f, "%.2f");

                        ImGui::TextDisabled("Quick Audio Presets:");
                        if (ImGui::SmallButton("coin.wav")) act.StringParam = "assets/audio/coin.wav";
                        ImGui::SameLine();
                        if (ImGui::SmallButton("door_open.wav")) act.StringParam = "assets/audio/door_open.wav";
                        ImGui::SameLine();
                        if (ImGui::SmallButton("jump_pad.wav")) act.StringParam = "assets/audio/jump_pad.wav";
                        ImGui::SameLine();
                        if (ImGui::SmallButton("hit.wav")) act.StringParam = "assets/audio/hit.wav";
                        ImGui::SameLine();
                        if (ImGui::SmallButton("explosion.wav")) act.StringParam = "assets/audio/explosion.wav";

                    } else if (act.Type == FlowActionType::ShowBanner || act.Type == FlowActionType::ShowNotification || act.Type == FlowActionType::SetObjective) {
                        char msgBuf[128];
                        strncpy(msgBuf, act.StringParam.c_str(), sizeof(msgBuf));
                        msgBuf[sizeof(msgBuf) - 1] = '\0';
                        if (ImGui::InputText("Title / Message", msgBuf, sizeof(msgBuf))) {
                            act.StringParam = msgBuf;
                        }
                        char subBuf[128];
                        strncpy(subBuf, act.SubStringParam.c_str(), sizeof(subBuf));
                        subBuf[sizeof(subBuf) - 1] = '\0';
                        if (ImGui::InputText("Subtitle", subBuf, sizeof(subBuf))) {
                            act.SubStringParam = subBuf;
                        }
                        ImGui::DragFloat("Display Duration (s)", &act.FloatParam, 0.1f, 0.5f, 15.0f, "%.1f s");

                    } else if (act.Type == FlowActionType::AddScore) {
                        ImGui::DragFloat("Score Points (+/-)", &act.FloatParam, 1.0f, -1000.0f, 10000.0f, "%.0f pts");

                    } else if (act.Type == FlowActionType::MoveToPosition || act.Type == FlowActionType::TranslateOffset) {
                        float v[3] = { act.VecParam.x, act.VecParam.y, act.VecParam.z };
                        if (ImGui::DragFloat3("Movement Offset (X,Y,Z)", v, 0.1f)) {
                            act.VecParam = { v[0], v[1], v[2] };
                        }
                        ImGui::DragFloat("Duration (s)", &act.FloatParam, 0.1f, 0.1f, 10.0f, "%.1f s");

                    } else if (act.Type == FlowActionType::RotateContinuous) {
                        ImGui::DragFloat("Rotation Speed (deg/s)", &act.FloatParam, 1.0f, -720.0f, 720.0f, "%.0f deg/s");

                    } else if (act.Type == FlowActionType::PushPlayer) {
                        float v[3] = { act.VecParam.x, act.VecParam.y, act.VecParam.z };
                        if (ImGui::DragFloat3("Launch Velocity (X,Y,Z)", v, 0.5f, -50.0f, 50.0f)) {
                            act.VecParam = { v[0], v[1], v[2] };
                        }
                        ImGui::TextDisabled("Tip: Set Y to 14.0 for standard vertical jump boost!");

                    } else if (act.Type == FlowActionType::DamagePlayer || act.Type == FlowActionType::HealPlayer) {
                        ImGui::DragFloat("Health Delta (HP)", &act.FloatParam, 1.0f, 1.0f, 500.0f, "%.0f HP");

                    } else if (act.Type == FlowActionType::ToggleLight) {
                        float col[3] = { act.VecParam.x, act.VecParam.y, act.VecParam.z };
                        if (ImGui::ColorEdit3("Light Color", col)) {
                            act.VecParam = { col[0], col[1], col[2] };
                        }
                        ImGui::DragFloat("Intensity", &act.FloatParam, 0.1f, 0.0f, 20.0f, "%.1f");

                    } else if (act.Type == FlowActionType::LoadScene) {
                        char sceneBuf[128];
                        strncpy(sceneBuf, act.StringParam.c_str(), sizeof(sceneBuf));
                        sceneBuf[sizeof(sceneBuf) - 1] = '\0';
                        if (ImGui::InputText("Target Scene Path", sceneBuf, sizeof(sceneBuf))) {
                            act.StringParam = sceneBuf;
                        }

                    } else if (act.Type == FlowActionType::CameraShake) {
                        ImGui::DragFloat("Shake Intensity", &act.FloatParam, 0.05f, 0.05f, 2.0f, "%.2f");
                    } else if (act.Type == FlowActionType::SetGlobalVariable) {
                        char varBuf[128];
                        strncpy(varBuf, act.StringParam.c_str(), sizeof(varBuf));
                        varBuf[sizeof(varBuf) - 1] = '\0';
                        if (ImGui::InputText("Variable Name", varBuf, sizeof(varBuf))) act.StringParam = varBuf;
                        ImGui::DragFloat("Value", &act.FloatParam, 0.5f, -9999.0f, 9999.0f, "%.2f");
                    } else if (act.Type == FlowActionType::PlayCutscene || act.Type == FlowActionType::LoadHUDCanvas) {
                        char pBuf[256];
                        strncpy(pBuf, act.StringParam.c_str(), sizeof(pBuf));
                        pBuf[sizeof(pBuf) - 1] = '\0';
                        const char* lbl = (act.Type == FlowActionType::PlayCutscene) ? "Cutscene (.hela_seq)" : "HUD Canvas (.hela_ui)";
                        if (ImGui::InputText(lbl, pBuf, sizeof(pBuf))) act.StringParam = pBuf;
                    } else if (act.Type == FlowActionType::StartDialogue || act.Type == FlowActionType::StartQuest ||
                               act.Type == FlowActionType::AdvanceQuest || act.Type == FlowActionType::SetHUDText ||
                               act.Type == FlowActionType::ShowStoryNote) {
                        char s1Buf[256];
                        strncpy(s1Buf, act.StringParam.c_str(), sizeof(s1Buf));
                        s1Buf[sizeof(s1Buf) - 1] = '\0';
                        char s2Buf[512];
                        strncpy(s2Buf, act.SubStringParam.c_str(), sizeof(s2Buf));
                        s2Buf[sizeof(s2Buf) - 1] = '\0';
                        const char* l1 = (act.Type == FlowActionType::StartDialogue) ? "Dialogue (.hela_dlg)"
                                       : (act.Type == FlowActionType::StartQuest || act.Type == FlowActionType::AdvanceQuest) ? "Quest ID / Path"
                                       : (act.Type == FlowActionType::SetHUDText) ? "HUD Widget Name" : "Note Title";
                        const char* l2 = (act.Type == FlowActionType::StartDialogue) ? "Start Node"
                                       : (act.Type == FlowActionType::AdvanceQuest) ? "Objective ID"
                                       : (act.Type == FlowActionType::StartQuest) ? "Quest ID (optional)"
                                       : (act.Type == FlowActionType::SetHUDText) ? "New Text" : "Note Body";
                        if (ImGui::InputText(l1, s1Buf, sizeof(s1Buf))) act.StringParam = s1Buf;
                        if (act.Type == FlowActionType::ShowStoryNote) {
                            if (ImGui::InputTextMultiline(l2, s2Buf, sizeof(s2Buf), ImVec2(320, 90))) act.SubStringParam = s2Buf;
                        } else {
                            if (ImGui::InputText(l2, s2Buf, sizeof(s2Buf))) act.SubStringParam = s2Buf;
                        }
                        if (act.Type == FlowActionType::AdvanceQuest) {
                            ImGui::DragFloat("Advance Amount", &act.FloatParam, 1.0f, 1.0f, 100.0f, "%.0f");
                        }
                    } else if (act.Type == FlowActionType::SetHUDProgress) {
                        char wBuf[128];
                        strncpy(wBuf, act.StringParam.c_str(), sizeof(wBuf));
                        wBuf[sizeof(wBuf) - 1] = '\0';
                        if (ImGui::InputText("Progress Bar Name", wBuf, sizeof(wBuf))) act.StringParam = wBuf;
                        ImGui::SliderFloat("Progress Value", &act.FloatParam, 0.0f, 1.0f, "%.2f");
                    } else if (act.Type == FlowActionType::SaveCheckpoint) {
                        char mBuf[128];
                        strncpy(mBuf, act.StringParam.c_str(), sizeof(mBuf));
                        mBuf[sizeof(mBuf) - 1] = '\0';
                        if (ImGui::InputText("Checkpoint Message", mBuf, sizeof(mBuf))) act.StringParam = mBuf;
                    }

                    ImGui::Spacing();
                    ImGui::Separator();
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.15f, 0.15f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.75f, 0.20f, 0.20f, 1.0f));
                    if (ImGui::Button(" ðŸ—‘ï¸ Delete This Action ")) {
                        rule.Actions.erase(rule.Actions.begin() + s_EditingActionIdx);
                        s_EditingActionIdx = -1;
                        ImGui::PopStyleColor(2);
                        ImGui::CloseCurrentPopup();
                        ImGui::EndPopup();
                        return;
                    }
                    ImGui::PopStyleColor(2);
                } else {
                    ImGui::TextDisabled("Action index out of range.");
                }
            }

            ImGui::Spacing();
            ImGui::Separator();
            if (ImGui::Button("Done / Save", ImVec2(120, 30)) || !modalOpen) {
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }

    // 6. LUA CODE PREVIEW MODAL
    if (s_ShowLuaModal) {
        ImGui::OpenPopup("HELA Engine - Live Lua Script Preview");
    }
    if (ImGui::BeginPopupModal("HELA Engine - Live Lua Script Preview", &s_ShowLuaModal, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(ImVec4(0.3f, 0.85f, 1.0f, 1.0f), "Auto-Generated Native Lua 5.4 Script for '%s':", selected->Tag.Tag.c_str());
        ImGui::Separator();

        std::string luaCode = selected->VisualFlow.GenerateLuaScript();
        ImGui::InputTextMultiline("##GeneratedLuaCanvas", const_cast<char*>(luaCode.c_str()), luaCode.size() + 1,
                                 ImVec2(620, 360), ImGuiInputTextFlags_ReadOnly);

        ImGui::Separator();
        if (ImGui::Button("Copy to Clipboard", ImVec2(160, 32))) {
            ImGui::SetClipboardText(luaCode.c_str());
        }
        ImGui::SameLine();
        if (ImGui::Button("Close", ImVec2(100, 32))) {
            s_ShowLuaModal = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    ImGui::End();
}

// =============================================================================
// Unreal Engine 5 Style 3D Viewport Motion Matching Trajectory Overlay

} // namespace Hela
