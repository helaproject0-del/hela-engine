#include "EditorLayer.h"
#include "../Scene/Scene.h"
#include "../Renderer/Renderer.h"
#include "../Renderer/Model.h"
#include "../Animation/MotionMatching.h"
#include "../VR/VRSystem.h"
#include <imgui.h>
#include <imgui_internal.h>
#include <iostream>
#include <cmath>

namespace Hela {

// =============================================================================
void EditorLayer::DrawViewportMotionMatchingTrajectory(float vx, float vy, float vw, float vh, const Camera3D& camera, Renderer3D& renderer) {
    auto* mm = renderer.GetMotionMatching();
    if (!mm || !mm->IsEnabled() || !mm->GetDebugDrawTrajectory()) return;

    ImDrawList* drawList = ImGui::GetBackgroundDrawList();
    drawList->PushClipRect(ImVec2(vx, vy), ImVec2(vx + vw, vy + vh), true);

    const Mat4 projection = Mat4::Perspective(ToRadians(55.0f), vw / vh, 0.1f, 150.0f);
    const Mat4 viewProj = projection * camera.GetViewMatrix();

    // Player Root Position & Yaw in World Space
    Vec3 rootPos = camera.GetPlayerPosition();
    float charYaw = mm->GetMotoricaCharacterYawRad();
    float cosY = std::cos(charYaw);
    float sinY = std::sin(charYaw);

    // 1. Root Anchor Marker (Glowing Circle on Ground)
    ImVec2 rootScreen;
    bool hasRootScreen = Gizmo::WorldToScreen(rootPos, viewProj, vw, vh, rootScreen, vx, vy);
    if (hasRootScreen) {
        drawList->AddCircleFilled(rootScreen, 5.0f, IM_COL32(50, 235, 140, 220));
        drawList->AddCircle(rootScreen, 8.5f, IM_COL32(50, 235, 140, 160), 16, 1.5f);
    }

    // 2. Trajectory Horizons: Future (+0.2s, +0.5s, +1.0s)
    const auto& traj = mm->GetTrajectory();
    ImVec2 prevScreen = rootScreen;
    bool hasPrev = hasRootScreen;

    const char* horizonLabels[3] = { "+0.2s", "+0.5s", "+1.0s" };
    ImU32 horizonColors[3] = {
        IM_COL32(65, 230, 255, 255),  // Near future (cyan)
        IM_COL32(140, 120, 255, 255), // Mid horizon (electric purple)
        IM_COL32(255, 100, 200, 255)  // Far horizon (magenta)
    };

    for (int i = 0; i < 3; ++i) {
        float localX = traj.Future[i].Position.x;
        float localZ = traj.Future[i].Position.y;

        Vec3 ptWorld = rootPos + Vec3(
            localX * cosY - localZ * sinY,
            0.04f,
            localX * sinY + localZ * cosY
        );

        ImVec2 ptScreen;
        if (Gizmo::WorldToScreen(ptWorld, viewProj, vw, vh, ptScreen, vx, vy)) {
            if (hasPrev) {
                drawList->AddLine(prevScreen, ptScreen, IM_COL32(80, 220, 255, 75), 5.5f);
                drawList->AddLine(prevScreen, ptScreen, horizonColors[i], 2.2f);
            }

            drawList->AddCircleFilled(ptScreen, 4.5f, horizonColors[i]);
            drawList->AddCircle(ptScreen, 7.5f, IM_COL32(255, 255, 255, 200), 12, 1.2f);
            drawList->AddText(ImVec2(ptScreen.x + 8.0f, ptScreen.y - 7.0f), horizonColors[i], horizonLabels[i]);

            prevScreen = ptScreen;
            hasPrev = true;
        } else {
            hasPrev = false;
        }
    }

    // 3. Past History Trail (-0.2s, -0.4s)
    ImVec2 histPrev = rootScreen;
    bool hasHistPrev = hasRootScreen;
    for (int i = 0; i < 2; ++i) {
        float localX = traj.History[i].Position.x;
        float localZ = traj.History[i].Position.y;

        Vec3 hWorld = rootPos + Vec3(
            localX * cosY - localZ * sinY,
            0.04f,
            localX * sinY + localZ * cosY
        );

        ImVec2 hScreen;
        if (Gizmo::WorldToScreen(hWorld, viewProj, vw, vh, hScreen, vx, vy)) {
            if (hasHistPrev) {
                drawList->AddLine(histPrev, hScreen, IM_COL32(255, 180, 60, 140), 1.6f);
            }
            drawList->AddCircleFilled(hScreen, 3.0f, IM_COL32(255, 180, 60, 200));
            histPrev = hScreen;
            hasHistPrev = true;
        } else {
            hasHistPrev = false;
        }
    }

    // 4. Ground Foot Lock Contact Discs (Green = Planted / Locked, Orange = Swing / Flight)
    float footSpread = 0.22f;
    Vec3 leftFootPos = rootPos + Vec3(-cosY * footSpread, 0.03f, -sinY * footSpread);
    Vec3 rightFootPos = rootPos + Vec3(cosY * footSpread, 0.03f, sinY * footSpread);

    bool leftPlanted = mm->IsLeftFootPlanted();
    bool rightPlanted = mm->IsRightFootPlanted();

    ImVec2 lfScreen, rfScreen;
    if (Gizmo::WorldToScreen(leftFootPos, viewProj, vw, vh, lfScreen, vx, vy)) {
        ImU32 col = leftPlanted ? IM_COL32(40, 240, 110, 220) : IM_COL32(255, 160, 40, 180);
        drawList->AddCircle(lfScreen, 9.0f, col, 16, 2.0f);
        drawList->AddText(ImVec2(lfScreen.x - 4.0f, lfScreen.y - 6.0f), col, "L");
    }
    if (Gizmo::WorldToScreen(rightFootPos, viewProj, vw, vh, rfScreen, vx, vy)) {
        ImU32 col = rightPlanted ? IM_COL32(40, 240, 110, 220) : IM_COL32(255, 160, 40, 180);
        drawList->AddCircle(rfScreen, 9.0f, col, 16, 2.0f);
        drawList->AddText(ImVec2(rfScreen.x - 4.0f, rfScreen.y - 6.0f), col, "R");
    }

    drawList->PopClipRect();
}

// =============================================================================
// Unreal Engine 5 Style Motion Matching Studio & Locomotion Debugger Panel
// =============================================================================
void EditorLayer::DrawMotionMatchingStudio(Renderer3D& renderer, Camera3D& /*camera*/, Scene* /*scene*/) {
    if (!m_ShowMotionMatchingStudio) return;

    auto* mm = renderer.GetMotionMatching();
    if (!mm) return;

    ImGui::SetNextWindowSize(ImVec2(680, 620), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Motion Matching Studio & Locomotion Debugger###MMStudio", &m_ShowMotionMatchingStudio)) {
        ImGui::End();
        return;
    }

    // 1. Sleek Header Banner
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.08f, 0.10f, 0.14f, 1.0f));
    ImGui::BeginChild("MMHeaderBanner", ImVec2(0, 56), true, ImGuiWindowFlags_NoScrollbar);
    {
        bool hasMotorica = mm->HasMotorica();
        if (hasMotorica) {
            ImGui::TextColored(ImVec4(0.25f, 0.95f, 0.55f, 1.0f), ICON_FA_USER " MOTORICA MOTION MATCHING ACTIVE");
            ImGui::SameLine();
            ImGui::TextDisabled(" |  HELA Manny Retargeter (89 Bones)");
            ImGui::TextColored(ImVec4(0.7f, 0.8f, 0.95f, 1.0f),
                               "Database: %zu Frames across %zu Clips  |  Walk: %.1f m/s  Run: %.1f m/s  Sprint: %.1f m/s",
                               mm->GetMotoricaFrameCount(), mm->GetMotoricaClipCount(),
                               mm->GetMotoricaWalkSpeed(), mm->GetMotoricaRunSpeed(), mm->GetMotoricaSprintSpeed());
        } else {
            ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), ICON_FA_BUG " PROCEDURAL MOCAP FALLBACK");
            ImGui::TextDisabled("Motorica MM Dataset missing. Running procedural locomotion rig.");
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();

    ImGui::Spacing();

    // 2. Live Locomotion Telemetry Card
    if (ImGui::CollapsingHeader("Live Pose Search & Gait Telemetry", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Columns(2, "MMTelemetryCols", false);
        ImGui::SetColumnWidth(0, 320.0f);

        // Active clip name
        ImGui::Text("Active Clip:");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "%s", mm->GetCurrentClipName().c_str());

        // Playback progress
        float curTime = mm->GetSampleTime();
        float dur = mm->GetMotoricaClipDuration();
        float progress = (dur > 0.001f) ? std::clamp(curTime / dur, 0.0f, 1.0f) : 0.0f;
        char progBuf[64];
        snprintf(progBuf, sizeof(progBuf), "%.2fs / %.2fs", curTime, dur);
        ImGui::ProgressBar(progress, ImVec2(290, 18), progBuf);

        ImGui::Text("Transitions Completed:");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.95f, 0.85f, 0.4f, 1.0f), "%d transitions", mm->GetTransitionsDone());

        ImGui::NextColumn();

        // Search Cost meters
        ImGui::Text("Total Match Cost:");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.6f, 1.0f), "%.4f", mm->GetMatchCost());

        ImGui::Text("Trajectory Cost:");
        ImGui::SameLine();
        ImGui::TextDisabled("%.4f", mm->GetTrajCost());

        ImGui::Text("Pose Feature Cost:");
        ImGui::SameLine();
        ImGui::TextDisabled("%.4f", mm->GetPoseCost());

        ImGui::Text("Playback Warp Rate:");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.85f, 0.75f, 1.0f, 1.0f), "%.2f x", mm->GetMotoricaWarpRate());

        // Foot IK & Lock states
        bool lPlant = mm->IsLeftFootPlanted();
        bool rPlant = mm->IsRightFootPlanted();
        ImGui::Text("Left Foot:  ");
        ImGui::SameLine();
        if (lPlant) ImGui::TextColored(ImVec4(0.2f, 0.95f, 0.4f, 1.0f), "[ PLANTED - ZERO SLIDE ]");
        else        ImGui::TextColored(ImVec4(1.0f, 0.65f, 0.2f, 1.0f), "[ SWING - IN FLIGHT ]");

        ImGui::Text("Right Foot: ");
        ImGui::SameLine();
        if (rPlant) ImGui::TextColored(ImVec4(0.2f, 0.95f, 0.4f, 1.0f), "[ PLANTED - ZERO SLIDE ]");
        else        ImGui::TextColored(ImVec4(1.0f, 0.65f, 0.2f, 1.0f), "[ SWING - IN FLIGHT ]");

        ImGui::Columns(1);
    }

    ImGui::Spacing();

    // 3. Viewport 3D Debug Visualizer Options
    if (ImGui::CollapsingHeader("3D Viewport Motion Visualizer", ImGuiTreeNodeFlags_DefaultOpen)) {
        bool drawTraj = mm->GetDebugDrawTrajectory();
        if (ImGui::Checkbox("Show 3D Trajectory & Foot Contacts in Viewport", &drawTraj)) {
            mm->SetDebugDrawTrajectory(drawTraj);
        }
        ImGui::SameLine();
        ImGui::TextDisabled("(Visualizes future +0.2s, +0.5s, +1.0s horizons & IK foot locks)");

        bool footLock = mm->IsFootLockEnabled();
        if (ImGui::Checkbox("Enable Two-Bone Foot IK Ground Snapping", &footLock)) {
            mm->SetFootLockEnabled(footLock);
        }
        ImGui::SameLine();
        ImGui::TextDisabled("(Raycasts terrain elevation to eliminate foot sliding)");
    }

    ImGui::Spacing();

    // 4. Live Search Weights & Inertialization Tuning
    if (ImGui::CollapsingHeader("Live Motion Matching Weights & Responsiveness")) {
        auto& cfg = mm->GetMotoricaConfig();
        ImGui::SliderFloat("Trajectory Position Weight", &cfg.wTrajPos, 0.1f, 5.0f, "%.2f");
        ImGui::SliderFloat("Trajectory Direction Weight", &cfg.wTrajDir, 0.1f, 5.0f, "%.2f");
        ImGui::SliderFloat("Foot Position Weight", &cfg.wFootPos, 0.1f, 3.0f, "%.2f");
        ImGui::SliderFloat("Foot Velocity Weight", &cfg.wFootVel, 0.1f, 3.0f, "%.2f");
        ImGui::SliderFloat("Search Interval", &cfg.searchInterval, 0.03f, 0.25f, "%.3f s");
        ImGui::SliderFloat("Transition Margin", &cfg.transitionMargin, 0.05f, 0.50f, "%.2f");
        ImGui::SliderFloat("Inertialization Halflife", &cfg.inertHalflife, 0.05f, 0.40f, "%.2f s");
        ImGui::SliderFloat("Contact Mismatch Penalty", &cfg.wContactMismatch, 0.0f, 4.0f, "%.2f");
        ImGui::SliderFloat("Speed Warp Range (max)", &cfg.warpMaxRate, 1.0f, 1.5f, "%.2f x");

        if (ImGui::Button("Reset to AAA Defaults", ImVec2(180, 26))) {
            cfg.wTrajPos = 1.50f;
            cfg.wTrajDir = 1.00f;
            cfg.wFootPos = 0.75f;
            cfg.wFootVel = 0.50f;
            cfg.searchInterval = 0.10f;
            cfg.transitionMargin = 0.18f;
            cfg.inertHalflife = 0.18f;
            cfg.wContactMismatch = 1.25f;
            cfg.warpMinRate = 0.85f;
            cfg.warpMaxRate = 1.22f;
            cfg.warpResponse = 6.0f;
        }
    }

    ImGui::Spacing();

    // 5. AAA MoCap Action Animation Sandbox (Manny Action Overlay)
    if (ImGui::CollapsingHeader("Manny MoCap Action Animation Sandbox", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::TextDisabled("Seamless Action Overlay with Inertialization Crossfading:");

        bool isPlaying = mm->IsPlayingMannyAction();
        if (isPlaying) {
            ImGui::TextColored(ImVec4(0.3f, 0.9f, 1.0f, 1.0f), "Action: %s", mm->GetActiveMannyAction().c_str());
            float aTime = mm->GetMannyActionTime();
            float aDur = mm->GetMannyActionDuration();
            float aProg = (aDur > 0.001f) ? std::clamp(aTime / aDur, 0.0f, 1.0f) : 0.0f;
            char buf[64];
            snprintf(buf, sizeof(buf), "%.2fs / %.2fs (Weight: %.0f%%)", aTime, aDur, mm->GetMannyActionWeight() * 100.0f);
            ImGui::ProgressBar(aProg, ImVec2(-1, 20), buf);
        } else {
            ImGui::TextDisabled("No active action playing (Standard Locomotion active)");
        }

        ImGui::Spacing();

        // Action trigger buttons grid
        const auto& actionFiles = mm->GetMannyActionFiles();
        int btnIdx = 0;
        for (const auto& [name, path] : actionFiles) {
            std::string label = " " ICON_FA_PLAY " " + name + " ";
            if (ImGui::Button(label.c_str(), ImVec2(150, 30))) {
                mm->PlayMannyAction(name, false);
            }
            if ((++btnIdx % 4) != 0) ImGui::SameLine();
        }
        if ((btnIdx % 4) != 0) ImGui::NewLine();

        ImGui::Spacing();
        if (isPlaying) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.6f, 0.2f, 0.2f, 1.0f));
            if (ImGui::Button("Stop Action (Fade Out 0.2s)", ImVec2(220, 30))) {
                mm->StopMannyAction(0.2f);
            }
            ImGui::PopStyleColor();
        }
    }

    ImGui::End();
}

void EditorLayer::DrawVRStudio(Renderer3D& renderer, Camera3D& /*camera*/) {
    if (!m_ShowVRStudio) return;

    VRSystem* vr = renderer.GetVRSystem();
    if (!vr) return;

    ImGui::SetNextWindowSize(ImVec2(780, 640), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("VR & XR Stereoscopic Studio###VRStudio", &m_ShowVRStudio)) {
        ImGui::End();
        return;
    }

    VRConfig& cfg = vr->GetConfig();
    const auto& info = vr->GetOpenXRInfo();

    // 1. Top Header Banner
    ImGui::TextColored(ImVec4(0.85f, 0.45f, 1.0f, 1.0f), ICON_FA_GAMEPAD " HELA-VR // Stereoscopic Dual-Eye & OpenXR Runtime Detect");
    ImGui::SameLine();
    const char* modeBadge = "MONOSCOPIC (OFF)";
    ImVec4 badgeCol = ImVec4(0.5f, 0.5f, 0.5f, 1.0f);
    if (cfg.Mode == VRMode::SideBySide) { modeBadge = "SIDE-BY-SIDE (SBS)"; badgeCol = ImVec4(0.2f, 0.85f, 1.0f, 1.0f); }
    else if (cfg.Mode == VRMode::AnaglyphRedCyan) { modeBadge = "3D ANAGLYPH (RED-CYAN)"; badgeCol = ImVec4(1.0f, 0.25f, 0.45f, 1.0f); }
    else if (cfg.Mode == VRMode::OpenXR) { modeBadge = "OPENXR DETECT (DESKTOP STEREO)"; badgeCol = ImVec4(0.25f, 0.95f, 0.45f, 1.0f); }
    else if (cfg.Mode == VRMode::TopBottom) { modeBadge = "TOP-BOTTOM"; badgeCol = ImVec4(0.95f, 0.80f, 0.30f, 1.0f); }

    ImGui::TextColored(badgeCol, "  [%s]", modeBadge);
    ImGui::Separator();

    // 2. Quick Primary Mode Switcher
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 4.0f));

    if (ImGui::Button(" " ICON_FA_EYE " Toggle VR Mode ")) {
        vr->ToggleVRMode();
    }
    ImGui::SameLine();

    int modeInt = static_cast<int>(cfg.Mode);
    const char* modeNames[] = {
        "0: Disabled (Monoscopic 2D)",
        "1: Side-by-Side (Desktop Stereo / HMD Mirror)",
        "2: Anaglyph Red-Cyan (3D Glasses on Any Monitor)",
        "3: Top-Bottom Stereo (3D TV)",
        "4: OpenXR Runtime Detect (Desktop Stereo Preview)"
    };
    ImGui::SetNextItemWidth(340);
    if (ImGui::Combo("Stereo Mode", &modeInt, modeNames, IM_ARRAYSIZE(modeNames))) {
        cfg.Mode = static_cast<VRMode>(modeInt);
    }
    ImGui::PopStyleVar(2);

    ImGui::Spacing();

    // 3. OpenXR Hardware Diagnostics Card
    if (ImGui::CollapsingHeader(ICON_FA_COG " OpenXR Hardware Runtime & Diagnostics", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::BeginChild("OpenXRCard", ImVec2(0, 95), true);
        ImGui::Columns(2, "OpenXRCols", false);

        ImGui::TextDisabled("ACTIVE RUNTIME:");
        ImGui::TextColored(info.Available ? ImVec4(0.35f, 0.95f, 0.50f, 1.0f) : ImVec4(0.95f, 0.70f, 0.20f, 1.0f),
                           "%s", info.RuntimeName.c_str());

        ImGui::TextDisabled("DETECTED HEADSET:");
        ImGui::Text("%s", info.SystemName.c_str());

        ImGui::NextColumn();

        ImGui::TextDisabled("TARGET REFRESH RATE:");
        ImGui::TextColored(ImVec4(0.30f, 0.85f, 1.0f, 1.0f), "%.0f Hz (Low-Persistence)", info.TargetRefreshRate);

        ImGui::TextDisabled("PER-EYE RENDER BUFFER:");
        ImGui::Text("%u x %u pixels", info.TargetWidthPerEye, info.TargetHeightPerEye);

        ImGui::Columns(1);
        ImGui::EndChild();
    }

    ImGui::Spacing();

    // 4. Human Binocular Vision & Stereo Geometry
    if (ImGui::CollapsingHeader(ICON_FA_EYE " Binocular Optics & Interpupillary Distance (IPD)", ImGuiTreeNodeFlags_DefaultOpen)) {
        float ipdMM = cfg.IPD * 1000.0f;
        if (ImGui::SliderFloat("IPD (Interpupillary Distance)", &ipdMM, 50.0f, 75.0f, "%.1f mm")) {
            cfg.IPD = ipdMM * 0.001f;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Distance between human pupils (Global adult mean: 63.5 mm)");

        ImGui::SliderFloat("Focal Convergence Distance", &cfg.ConvergenceDist, 0.8f, 12.0f, "%.2f meters");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Zero-parallax focal plane where binocular lines of sight intersect");

        ImGui::SliderFloat("Per-Eye Field of View (FOV)", &cfg.EyeFov, 70.0f, 115.0f, "%.1f deg");

        ImGui::Checkbox("Barrel Lens Distortion (VR Fresnel/Pancake Curve)", &cfg.EnableDistortion);
        if (cfg.EnableDistortion) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(160);
            ImGui::SliderFloat("k1 Coeff", &cfg.DistortionCoeff, 0.05f, 0.45f, "%.3f");
        }
    }

    ImGui::Spacing();

    // 5. 6-DoF Head Pose Simulation & Desktop Sandbox
    if (ImGui::CollapsingHeader(ICON_FA_COMPASS " 6-DoF Head Tracking & Desktop Sandbox", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox("Enable 6-DoF Desktop Simulation", &cfg.EnableVRSandbox);
        ImGui::SameLine();
        if (ImGui::SmallButton(" Recenter Head Pose ")) {
            vr->RecenterHeadPose();
        }

        if (cfg.EnableVRSandbox) {
            ImGui::DragFloat3("Head Neck Offset (X,Y,Z)", &cfg.HeadOffset.x, 0.02f, -1.0f, 1.0f, "%.2f m");
            ImGui::DragFloat3("Head Tilt Rotation (P,Y,R)", &cfg.HeadRotation.x, 0.5f, -90.0f, 90.0f, "%.1f deg");
        }
    }

    ImGui::Spacing();

    // 6. Motion Controllers & Hand Tracking
    if (ImGui::CollapsingHeader(ICON_FA_HAND_POINTER " Virtual Motion Controllers & Hand Telemetry", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox("Show 3D Virtual Hand Gizmos & Laser Pointers", &cfg.ShowControllers);

        ImGui::Columns(2, "HandCols", true);

        // Left Controller
        ImGui::TextColored(ImVec4(0.2f, 0.85f, 1.0f, 1.0f), "LEFT CONTROLLER");
        VRControllerState& left = vr->GetLeftController();
        ImGui::Checkbox("Left Active", &left.Active);
        ImGui::SliderFloat("L Trigger", &left.Trigger, 0.0f, 1.0f);
        ImGui::SliderFloat("L Grip", &left.Grip, 0.0f, 1.0f);
        ImGui::TextDisabled("Pos: (%.2f, %.2f, %.2f)", left.Position.x, left.Position.y, left.Position.z);

        ImGui::NextColumn();

        // Right Controller
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.15f, 1.0f), "RIGHT CONTROLLER");
        VRControllerState& right = vr->GetRightController();
        ImGui::Checkbox("Right Active", &right.Active);
        ImGui::SliderFloat("R Trigger", &right.Trigger, 0.0f, 1.0f);
        ImGui::SliderFloat("R Grip", &right.Grip, 0.0f, 1.0f);
        ImGui::TextDisabled("Pos: (%.2f, %.2f, %.2f)", right.Position.x, right.Position.y, right.Position.z);

        ImGui::Columns(1);
    }

    ImGui::Spacing();
    ImGui::Separator();

    // 7. Quick One-Click Hardware Presets
    ImGui::TextDisabled("ONE-CLICK HARDWARE PRESETS:");
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);

    if (ImGui::SmallButton(" Meta Quest 3 (SBS + 64mm IPD) ")) {
        cfg.Mode = VRMode::SideBySide;
        cfg.IPD = 0.064f;
        cfg.EyeFov = 96.0f;
        cfg.ConvergenceDist = 3.0f;
        cfg.EnableDistortion = true;
        cfg.DistortionCoeff = 0.18f;
    }
    ImGui::SameLine();
    if (ImGui::SmallButton(" 3D Anaglyph Glasses (Red-Cyan) ")) {
        cfg.Mode = VRMode::AnaglyphRedCyan;
        cfg.IPD = 0.0635f;
        cfg.EyeFov = 85.0f;
        cfg.ConvergenceDist = 3.5f;
        cfg.EnableDistortion = false;
    }
    ImGui::SameLine();
    if (ImGui::SmallButton(" Reset to 2D Monoscopic ")) {
        cfg.Mode = VRMode::Disabled;
        cfg.EnableDistortion = false;
        vr->RecenterHeadPose();
    }
    ImGui::PopStyleVar();

    ImGui::End();
}


} // namespace Hela
