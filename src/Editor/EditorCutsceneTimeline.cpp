#include "EditorLayer.h"
#include "../Renderer/CinematicSequencer.h"
#include "../Renderer/Camera.h"
#include "../Renderer/Renderer.h"
#include "../Scene/Scene.h"
#include "IconsFontAwesome5.h"
#include <imgui.h>
#include <algorithm>
#include <filesystem>
#include <cstdio>

namespace Hela {

void EditorLayer::DrawCutsceneTimelineEditor(Camera3D& camera, Renderer3D& renderer, Scene* scene, float deltaTime) {
    if (!m_ShowCutsceneTimelineEditor || !m_CinematicSequencer) return;

    CinematicSequencer* seq = m_CinematicSequencer.get();
    auto& shots = const_cast<std::vector<CinematicShot>&>(seq->GetShots());

    ImGui::SetNextWindowSize(ImVec2(1040, 480), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Cutscene Sequencer Timeline (F8)###CutsceneTimeline", &m_ShowCutsceneTimelineEditor, ImGuiWindowFlags_MenuBar)) {
        ImGui::End();
        return;
    }

    // -------------------------------------------------------------------------
    // 1. Menu Bar
    // -------------------------------------------------------------------------
    if (ImGui::BeginMenuBar()) {
        if (ImGui::BeginMenu("File")) {
            if (ImGui::MenuItem("New Sequence")) {
                seq->ClearShots();
                m_SelectedShotIndex = 0;
                ShowStatusMessage("Created blank cutscene sequence.");
            }
            if (ImGui::MenuItem("Open Sequence (.hela_seq)...")) {
                if (seq->LoadSequence(m_CutsceneFilePathBuf)) {
                    m_SelectedShotIndex = 0;
                    ShowStatusMessage(std::string("Loaded sequence: ") + m_CutsceneFilePathBuf);
                } else {
                    ShowStatusMessage(std::string("Failed to load: ") + m_CutsceneFilePathBuf);
                }
            }
            if (ImGui::MenuItem("Save Sequence (.hela_seq)")) {
                if (seq->SaveSequence(m_CutsceneFilePathBuf)) {
                    ShowStatusMessage(std::string("Saved sequence: ") + m_CutsceneFilePathBuf);
                } else {
                    ShowStatusMessage(std::string("Failed to save: ") + m_CutsceneFilePathBuf);
                }
            }
            ImGui::Separator();
            if (ImGui::BeginMenu("Preset Sequences")) {
                if (ImGui::MenuItem("Aetherfall Citadel")) {
                    snprintf(m_CutsceneFilePathBuf, sizeof(m_CutsceneFilePathBuf), "assets/sequences/aetherfall_citadel.hela_seq");
                    seq->LoadSequence(m_CutsceneFilePathBuf);
                    m_SelectedShotIndex = 0;
                    ShowStatusMessage("Loaded Aetherfall Citadel sequence preset.");
                }
                if (ImGui::MenuItem("PolyHaven Showcase")) {
                    snprintf(m_CutsceneFilePathBuf, sizeof(m_CutsceneFilePathBuf), "assets/sequences/polyhaven_showcase.hela_seq");
                    seq->LoadSequence(m_CutsceneFilePathBuf);
                    m_SelectedShotIndex = 0;
                    ShowStatusMessage("Loaded PolyHaven Showcase sequence preset.");
                }
                ImGui::EndMenu();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Close Window", "F8")) {
                m_ShowCutsceneTimelineEditor = false;
            }
            ImGui::EndMenu();
        }
        ImGui::EndMenuBar();
    }

    // -------------------------------------------------------------------------
    // 2. Transport & File Bar
    // -------------------------------------------------------------------------
    ImGui::TextDisabled("SEQUENCE FILE:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(340.0f);
    ImGui::InputText("##SeqFilePath", m_CutsceneFilePathBuf, sizeof(m_CutsceneFilePathBuf));
    ImGui::SameLine();
    if (ImGui::Button(" " ICON_FA_FOLDER_OPEN " Load ")) {
        if (seq->LoadSequence(m_CutsceneFilePathBuf)) {
            m_SelectedShotIndex = 0;
            ShowStatusMessage(std::string("Loaded ") + m_CutsceneFilePathBuf);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button(" " ICON_FA_SAVE " Save ")) {
        if (seq->SaveSequence(m_CutsceneFilePathBuf)) {
            ShowStatusMessage(std::string("Saved ") + m_CutsceneFilePathBuf);
        }
    }

    ImGui::SameLine();
    ImGui::Spacing();
    ImGui::SameLine();

    // Transport buttons
    const bool isActive = seq->IsActive();
    const bool isPaused = seq->IsPaused();
    const float totalDur = std::max(seq->GetTotalDuration(), 0.001f);
    const float curTime = seq->GetSequenceTime();

    if (ImGui::Button(" |< ")) {
        seq->SetSequenceTime(0.0f, camera, renderer, *scene);
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Rewind to Start");
    ImGui::SameLine();

    if (ImGui::Button(" < 1s ")) {
        seq->SetSequenceTime(std::max(0.0f, curTime - 1.0f), camera, renderer, *scene);
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Step Back 1 Second");
    ImGui::SameLine();

    if (isActive && !isPaused) {
        if (ImGui::Button(" " ICON_FA_PAUSE " Pause ")) {
            seq->Pause();
        }
    } else {
        if (ImGui::Button(" " ICON_FA_PLAY " Play ")) {
            if (!isActive) {
                seq->SetActive(true);
            }
            seq->Resume();
        }
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Play / Pause Sequence Playback");
    ImGui::SameLine();

    if (ImGui::Button(" 1s > ")) {
        seq->SetSequenceTime(std::min(totalDur, curTime + 1.0f), camera, renderer, *scene);
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Step Forward 1 Second");
    ImGui::SameLine();

    if (ImGui::Button(" " ICON_FA_STOP " Stop ")) {
        seq->SetActive(false);
        seq->SetSequenceTime(0.0f, camera, renderer, *scene);
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Stop Playback & Reset");
    ImGui::SameLine();

    bool isRec = seq->IsRecording();
    if (isRec) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.20f, 0.20f, 1.0f));
    }
    if (ImGui::Button(isRec ? " " ICON_FA_STOP " Stop Rec " : " " ICON_FA_FILM " Record MP4 ")) {
        if (isRec) {
            seq->StopRecording();
            ShowStatusMessage("Video saved: " + seq->GetRecordOutputPath());
        } else {
            if (!seq->IsActive()) seq->SetActive(true);
            ImGuiIO& io = ImGui::GetIO();
            seq->StartRecording("Hela_Cutscene_Output.mp4", static_cast<int>(io.DisplaySize.x), static_cast<int>(io.DisplaySize.y), 60);
            ShowStatusMessage("Started recording 60 FPS Cutscene MP4!");
        }
    }
    if (isRec) ImGui::PopStyleColor();

    ImGui::SameLine();
    int curMin = static_cast<int>(curTime) / 60;
    float curSec = fmodf(curTime, 60.0f);
    int totMin = static_cast<int>(totalDur) / 60;
    float totSec = fmodf(totalDur, 60.0f);
    ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "%02d:%05.2f / %02d:%05.2f", curMin, curSec, totMin, totSec);
    ImGui::SameLine();
    ImGui::TextDisabled("| Shots: %d", static_cast<int>(shots.size()));

    ImGui::Separator();

    // -------------------------------------------------------------------------
    // 3. Multi-Shot Interactive Timeline Scrub Track
    // -------------------------------------------------------------------------
    ImGui::TextDisabled("TIMELINE SCRUBBER (Click/Drag to Seek):");
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    ImVec2 canvasP0 = ImGui::GetCursorScreenPos();
    float trackWidth = ImGui::GetContentRegionAvail().x;
    float trackHeight = 36.0f;
    ImVec2 canvasP1 = ImVec2(canvasP0.x + trackWidth, canvasP0.y + trackHeight);

    // Draw background track
    drawList->AddRectFilled(canvasP0, canvasP1, IM_COL32(30, 32, 38, 255), 4.0f);
    drawList->AddRect(canvasP0, canvasP1, IM_COL32(55, 60, 72, 255), 4.0f);

    // Render individual shot blocks
    if (!shots.empty() && totalDur > 0.0f) {
        float accDur = 0.0f;
        static const ImU32 shotColors[4] = {
            IM_COL32(50, 75, 120, 220),
            IM_COL32(80, 60, 110, 220),
            IM_COL32(45, 95, 80, 220),
            IM_COL32(110, 80, 45, 220)
        };

        for (size_t i = 0; i < shots.size(); ++i) {
            const auto& s = shots[i];
            float xStart = canvasP0.x + (accDur / totalDur) * trackWidth;
            float xEnd = canvasP0.x + ((accDur + s.Duration) / totalDur) * trackWidth;
            ImVec2 shotMin(xStart, canvasP0.y + 2.0f);
            ImVec2 shotMax(xEnd - 1.0f, canvasP1.y - 2.0f);

            ImU32 col = shotColors[i % 4];
            drawList->AddRectFilled(shotMin, shotMax, col, 3.0f);

            if (static_cast<int>(i) == m_SelectedShotIndex) {
                drawList->AddRect(shotMin, shotMax, IM_COL32(255, 215, 0, 255), 3.0f, 0, 2.0f);
            } else {
                drawList->AddRect(shotMin, shotMax, IM_COL32(255, 255, 255, 50), 3.0f);
            }

            // Label on shot block
            if (xEnd - xStart > 40.0f) {
                char label[64];
                snprintf(label, sizeof(label), "#%d %s (%.1fs)", static_cast<int>(i + 1), s.Title.empty() ? "Shot" : s.Title.c_str(), s.Duration);
                drawList->AddText(ImVec2(shotMin.x + 6.0f, shotMin.y + 8.0f), IM_COL32(230, 235, 245, 255), label);
            }

            accDur += s.Duration;
        }

        // Render current playhead
        float playheadX = canvasP0.x + std::clamp(curTime / totalDur, 0.0f, 1.0f) * trackWidth;
        drawList->AddLine(ImVec2(playheadX, canvasP0.y - 2.0f), ImVec2(playheadX, canvasP1.y + 2.0f), IM_COL32(255, 75, 75, 255), 2.5f);
        // Playhead flag triangle
        drawList->AddTriangleFilled(
            ImVec2(playheadX - 6.0f, canvasP0.y - 2.0f),
            ImVec2(playheadX + 6.0f, canvasP0.y - 2.0f),
            ImVec2(playheadX, canvasP0.y + 6.0f),
            IM_COL32(255, 75, 75, 255)
        );
    }

    // Invisible button to capture scrubbing interaction
    ImGui::InvisibleButton("##TimelineTrackBtn", ImVec2(trackWidth, trackHeight));
    if (ImGui::IsItemActive() && totalDur > 0.0f) {
        ImVec2 mousePos = ImGui::GetIO().MousePos;
        float normX = std::clamp((mousePos.x - canvasP0.x) / trackWidth, 0.0f, 1.0f);
        float scrubTime = normX * totalDur;
        seq->SetSequenceTime(scrubTime, camera, renderer, *scene);

        // Find and select shot under mouse
        float accDur = 0.0f;
        for (size_t i = 0; i < shots.size(); ++i) {
            if (scrubTime >= accDur && scrubTime <= accDur + shots[i].Duration) {
                m_SelectedShotIndex = static_cast<int>(i);
                break;
            }
            accDur += shots[i].Duration;
        }
    }

    ImGui::Spacing();
    ImGui::Separator();

    // -------------------------------------------------------------------------
    // 4. Split View: Left = Shots List, Right = Keyframe Inspector
    // -------------------------------------------------------------------------
    float leftColWidth = 320.0f;
    ImGui::BeginChild("##ShotsListPanel", ImVec2(leftColWidth, 0), true);
    {
        ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.30f, 1.0f), ICON_FA_LIST " SHOTS SEQUENCE (%d)", static_cast<int>(shots.size()));
        ImGui::Separator();

        if (ImGui::Button(" " ICON_FA_PLUS " Add Shot From Viewport ")) {
            CinematicShot newShot;
            newShot.Title = "New Shot " + std::to_string(shots.size() + 1);
            newShot.Duration = 6.0f;
            newShot.StartPos = camera.GetPosition();
            newShot.EndPos = newShot.StartPos + camera.GetFront() * 5.0f;
            newShot.StartYaw = camera.GetYaw();
            newShot.EndYaw = camera.GetYaw();
            newShot.StartPitch = camera.GetPitch();
            newShot.EndPitch = camera.GetPitch();
            newShot.StartTimeOfDay = renderer.GetTimeOfDay();
            newShot.EndTimeOfDay = renderer.GetTimeOfDay();
            newShot.FogDensity = renderer.GetAtmosphericFogDensity();
            seq->AddShot(newShot);
            m_SelectedShotIndex = static_cast<int>(shots.size()) - 1;
            ShowStatusMessage("Added new shot captured from current camera.");
        }

        ImGui::Spacing();
        for (size_t i = 0; i < shots.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            bool isSelected = (static_cast<int>(i) == m_SelectedShotIndex);
            char itemLabel[96];
            snprintf(itemLabel, sizeof(itemLabel), "#%d: %s (%.1fs)", static_cast<int>(i + 1),
                     shots[i].Title.empty() ? "Untitled" : shots[i].Title.c_str(), shots[i].Duration);

            if (ImGui::Selectable(itemLabel, isSelected)) {
                m_SelectedShotIndex = static_cast<int>(i);
                seq->SetCurrentShotIndex(static_cast<int>(i), camera, renderer, *scene);
            }

            ImGui::PopID();
        }
    }
    ImGui::EndChild();

    ImGui::SameLine();

    // Right Column: Keyframe Property Inspector
    ImGui::BeginChild("##ShotInspectorPanel", ImVec2(0, 0), true);
    if (ImGui::BeginTabBar("##SequencerInspectorTabs")) {
        if (ImGui::BeginTabItem("Camera Shot")) {
    {
        if (m_SelectedShotIndex >= 0 && m_SelectedShotIndex < static_cast<int>(shots.size())) {
            CinematicShot& shot = shots[m_SelectedShotIndex];
            ImGui::TextColored(ImVec4(0.2f, 0.85f, 1.0f, 1.0f), ICON_FA_SLIDERS_H " SHOT #%d INSPECTOR", m_SelectedShotIndex + 1);
            ImGui::Separator();

            // General Shot Info
            char titleBuf[64];
            snprintf(titleBuf, sizeof(titleBuf), "%s", shot.Title.c_str());
            if (ImGui::InputText("Title", titleBuf, sizeof(titleBuf))) {
                shot.Title = titleBuf;
            }

            char subBuf[128];
            snprintf(subBuf, sizeof(subBuf), "%s", shot.Subtitle.c_str());
            if (ImGui::InputText("Subtitle", subBuf, sizeof(subBuf))) {
                shot.Subtitle = subBuf;
            }

            char chapBuf[64];
            snprintf(chapBuf, sizeof(chapBuf), "%s", shot.Chapter.c_str());
            if (ImGui::InputText("Chapter", chapBuf, sizeof(chapBuf))) {
                shot.Chapter = chapBuf;
            }

            char badgeBuf[64];
            snprintf(badgeBuf, sizeof(badgeBuf), "%s", shot.TechBadge.c_str());
            if (ImGui::InputText("Tech Badge", badgeBuf, sizeof(badgeBuf))) {
                shot.TechBadge = badgeBuf;
            }

            ImGui::SliderFloat("Duration (sec)", &shot.Duration, 0.5f, 30.0f, "%.1f s");
            ImGui::Separator();

            // Camera Keyframes
            ImGui::TextDisabled("CAMERA TRAJECTORY KEYFRAMES:");

            float startPos[3] = { shot.StartPos.x, shot.StartPos.y, shot.StartPos.z };
            if (ImGui::DragFloat3("Start Pos", startPos, 0.25f)) {
                shot.StartPos = Vec3(startPos[0], startPos[1], startPos[2]);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton(" " ICON_FA_CROSSHAIRS " Capture##StartPos ")) {
                shot.StartPos = camera.GetPosition();
                shot.StartYaw = camera.GetYaw();
                shot.StartPitch = camera.GetPitch();
                ShowStatusMessage("Captured camera transform for Start Pos.");
            }

            float endPos[3] = { shot.EndPos.x, shot.EndPos.y, shot.EndPos.z };
            if (ImGui::DragFloat3("End Pos", endPos, 0.25f)) {
                shot.EndPos = Vec3(endPos[0], endPos[1], endPos[2]);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton(" " ICON_FA_CROSSHAIRS " Capture##EndPos ")) {
                shot.EndPos = camera.GetPosition();
                shot.EndYaw = camera.GetYaw();
                shot.EndPitch = camera.GetPitch();
                ShowStatusMessage("Captured camera transform for End Pos.");
            }

            ImGui::SliderFloat("Start Yaw", &shot.StartYaw, -360.0f, 360.0f, "%.1f deg");
            ImGui::SliderFloat("End Yaw", &shot.EndYaw, -360.0f, 360.0f, "%.1f deg");
            ImGui::SliderFloat("Start Pitch", &shot.StartPitch, -89.0f, 89.0f, "%.1f deg");
            ImGui::SliderFloat("End Pitch", &shot.EndPitch, -89.0f, 89.0f, "%.1f deg");

            ImGui::Separator();
            ImGui::TextDisabled("ATMOSPHERE & LIGHTING TRANSITION:");
            ImGui::SliderFloat("Start TimeOfDay", &shot.StartTimeOfDay, 0.0f, 24.0f, "%.1f h");
            ImGui::SliderFloat("End TimeOfDay", &shot.EndTimeOfDay, 0.0f, 24.0f, "%.1f h");
            ImGui::SliderFloat("Fog Density", &shot.FogDensity, 0.0f, 2.0f, "%.3f");

            ImGui::Separator();
            ImGui::TextDisabled("CAMERA LENS, TRACKING & FADES (v2):");
            ImGui::SliderFloat("Start FOV", &shot.StartFov, 20.0f, 100.0f, "%.1f deg");
            ImGui::SliderFloat("End FOV", &shot.EndFov, 20.0f, 100.0f, "%.1f deg");
            ImGui::SliderFloat("Handheld Shake", &shot.CameraShake, 0.0f, 2.0f, "%.2f");
            ImGui::SliderFloat("Fade In (s)", &shot.FadeInDuration, 0.0f, 5.0f, "%.2f s");
            ImGui::SliderFloat("Fade Out (s)", &shot.FadeOutDuration, 0.0f, 5.0f, "%.2f s");
            ImGui::SliderFloat("Letterbox Ratio", &shot.LetterboxRatio, 0.0f, 0.25f, "%.3f");
            const char* easingNames[] = { "Linear", "SmoothStep", "EaseInOutCubic", "Instant Cut" };
            int easeIdx = static_cast<int>(shot.Easing);
            if (ImGui::Combo("Easing Curve", &easeIdx, easingNames, IM_ARRAYSIZE(easingNames))) {
                shot.Easing = static_cast<CutsceneEasing>(easeIdx);
            }
            char lookBuf[128] = "";
            snprintf(lookBuf, sizeof(lookBuf), "%s", shot.LookAtTarget.c_str());
            if (ImGui::InputText("LookAt Entity Tag", lookBuf, sizeof(lookBuf))) {
                shot.LookAtTarget = lookBuf;
            }

            ImGui::Separator();
            // Preview & Shot Management Actions
            if (ImGui::Button(" " ICON_FA_EYE " Preview Start Frame ")) {
                camera.SetPosition(shot.StartPos);
                camera.SetRotation(shot.StartYaw, shot.StartPitch);
                renderer.SetTimeOfDay(shot.StartTimeOfDay);
                renderer.SetAtmosphericFogDensity(shot.FogDensity);
            }
            ImGui::SameLine();
            if (ImGui::Button(" " ICON_FA_EYE " Preview End Frame ")) {
                camera.SetPosition(shot.EndPos);
                camera.SetRotation(shot.EndYaw, shot.EndPitch);
                renderer.SetTimeOfDay(shot.EndTimeOfDay);
                renderer.SetAtmosphericFogDensity(shot.FogDensity);
            }

            ImGui::Spacing();
            if (m_SelectedShotIndex > 0) {
                if (ImGui::Button(" ^ Move Up ")) {
                    seq->MoveShot(static_cast<size_t>(m_SelectedShotIndex), static_cast<size_t>(m_SelectedShotIndex - 1));
                    m_SelectedShotIndex--;
                }
                ImGui::SameLine();
            }
            if (m_SelectedShotIndex + 1 < static_cast<int>(shots.size())) {
                if (ImGui::Button(" v Move Down ")) {
                    seq->MoveShot(static_cast<size_t>(m_SelectedShotIndex), static_cast<size_t>(m_SelectedShotIndex + 1));
                    m_SelectedShotIndex++;
                }
                ImGui::SameLine();
            }
            if (ImGui::Button(" " ICON_FA_COPY " Duplicate ")) {
                seq->AddShot(shot);
                m_SelectedShotIndex = static_cast<int>(shots.size()) - 1;
            }
            ImGui::SameLine();
            if (ImGui::Button(" " ICON_FA_TRASH " Delete Shot ")) {
                seq->RemoveShot(static_cast<size_t>(m_SelectedShotIndex));
                if (m_SelectedShotIndex >= static_cast<int>(shots.size())) {
                    m_SelectedShotIndex = std::max(0, static_cast<int>(shots.size()) - 1);
                }
            }
        } else {
            ImGui::TextDisabled("No shot selected. Choose a shot on the left or add a new shot.");
        }
    }
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Actor Tracks")) {
            auto& tracks = seq->GetActorTracksMutable();
            if (ImGui::Button("+ Add Actor Track")) {
                CutsceneActorTrack tr;
                tr.EntityName = "Player";
                tr.AnimClip = "walk";
                tr.StartTime = 0.0f;
                tr.EndTime = 5.0f;
                tracks.push_back(tr);
            }
            ImGui::Separator();
            for (size_t i = 0; i < tracks.size(); ++i) {
                ImGui::PushID(static_cast<int>(i));
                auto& tr = tracks[i];
                if (ImGui::TreeNode("##ActorTrack", "Track %d: %s (%.1fs - %.1fs)",
                                    static_cast<int>(i + 1), tr.EntityName.c_str(), tr.StartTime, tr.EndTime)) {
                    char entBuf[128] = "";
                    snprintf(entBuf, sizeof(entBuf), "%s", tr.EntityName.c_str());
                    if (ImGui::InputText("Entity Tag", entBuf, sizeof(entBuf))) tr.EntityName = entBuf;
                    char animBuf[64] = "";
                    snprintf(animBuf, sizeof(animBuf), "%s", tr.AnimClip.c_str());
                    if (ImGui::InputText("Anim Clip (idle/walk/run/crouch)", animBuf, sizeof(animBuf))) tr.AnimClip = animBuf;
                    ImGui::DragFloat("Start Time", &tr.StartTime, 0.1f, 0.0f, 300.0f);
                    ImGui::DragFloat("End Time", &tr.EndTime, 0.1f, 0.1f, 300.0f);
                    ImGui::Checkbox("Animate Pos", &tr.AnimatePosition); ImGui::SameLine();
                    ImGui::Checkbox("Animate Rot", &tr.AnimateRotation);
                    ImGui::DragFloat3("Start Pos", &tr.StartPos.x, 0.1f);
                    ImGui::DragFloat3("End Pos", &tr.EndPos.x, 0.1f);
                    ImGui::DragFloat("Start Yaw", &tr.StartYaw, 1.0f, -360.0f, 360.0f);
                    ImGui::DragFloat("End Yaw", &tr.EndYaw, 1.0f, -360.0f, 360.0f);
                    if (ImGui::Button("Delete Track")) {
                        seq->RemoveActorTrack(i);
                        ImGui::TreePop();
                        ImGui::PopID();
                        break;
                    }
                    ImGui::TreePop();
                }
                ImGui::PopID();
            }
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Audio & Event Cues")) {
            auto& cues = seq->GetCuesMutable();
            if (ImGui::Button("+ Add Cue at Playhead")) {
                CutsceneCue c;
                c.Time = seq->GetSequenceTime();
                c.Type = CutsceneCueType::Subtitle;
                c.Key = "Narrator";
                c.Text = "Stay quiet. Stay in cover.";
                c.Param = 3.5f;
                cues.push_back(c);
            }
            ImGui::Separator();
            const char* cueTypes[] = { "Notification", "Audio SFX", "Music Track", "Dialogue (.hela_dlg)", "Objective Update", "Lua Event", "Subtitle", "Camera Flash" };
            for (size_t i = 0; i < cues.size(); ++i) {
                ImGui::PushID(static_cast<int>(1000 + i));
                auto& c = cues[i];
                const char* cName = cueTypes[std::clamp(static_cast<int>(c.Type), 0, 7)];
                if (ImGui::TreeNode("##Cue", "Cue @ %.2fs [%s]", c.Time, cName)) {
                    ImGui::DragFloat("Time (s)", &c.Time, 0.05f, 0.0f, 300.0f);
                    int tIdx = static_cast<int>(c.Type);
                    if (ImGui::Combo("Cue Type", &tIdx, cueTypes, IM_ARRAYSIZE(cueTypes))) {
                        c.Type = static_cast<CutsceneCueType>(tIdx);
                    }
                    char keyBuf[256] = "";
                    snprintf(keyBuf, sizeof(keyBuf), "%s", c.Key.c_str());
                    if (ImGui::InputText("Path / Speaker / Event Key", keyBuf, sizeof(keyBuf))) c.Key = keyBuf;
                    char txtBuf[256] = "";
                    snprintf(txtBuf, sizeof(txtBuf), "%s", c.Text.c_str());
                    if (ImGui::InputText("Text / Node ID", txtBuf, sizeof(txtBuf))) c.Text = txtBuf;
                    ImGui::DragFloat("Param (Vol / Duration)", &c.Param, 0.05f, 0.0f, 30.0f);
                    if (ImGui::Button("Delete Cue")) {
                        seq->RemoveCue(i);
                        ImGui::TreePop();
                        ImGui::PopID();
                        break;
                    }
                    ImGui::TreePop();
                }
                ImGui::PopID();
            }
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Sequence Settings")) {
            char titleBuf[128] = "";
            snprintf(titleBuf, sizeof(titleBuf), "%s", seq->GetSequenceTitle().c_str());
            if (ImGui::InputText("Title", titleBuf, sizeof(titleBuf))) seq->SetSequenceTitle(titleBuf);
            bool skip = seq->IsSkippable();
            if (ImGui::Checkbox("Skippable (Space / ESC)", &skip)) seq->SetSkippable(skip);
            bool hideP = seq->GetHidePlayerDuringCutscene();
            if (ImGui::Checkbox("Hide Player During Cutscene", &hideP)) seq->SetHidePlayerDuringCutscene(hideP);
            bool showDebug = seq->GetShowDebugOverlay();
            if (ImGui::Checkbox("Show Shot/Timecode Debug Overlay", &showDebug)) seq->SetShowDebugOverlay(showDebug);
            char evtBuf[128] = "";
            snprintf(evtBuf, sizeof(evtBuf), "%s", seq->GetOnCompleteEvent().c_str());
            if (ImGui::InputText("OnComplete Lua Event", evtBuf, sizeof(evtBuf))) seq->SetOnCompleteEvent(evtBuf);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::EndChild();

    ImGui::End();
}

} // namespace Hela
