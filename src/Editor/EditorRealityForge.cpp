#include <glad/glad.h>
#include "EditorHelpers.h"

#include <cstring>
#include <filesystem>

#ifdef _WIN32
#include <commdlg.h>
#include <objbase.h>
#include <shlobj.h>
#endif

namespace fs = std::filesystem;

namespace Hela {
namespace {

std::string PickVideoFileDialog() {
#ifdef _WIN32
    char fileBuf[512] = {};
    OPENFILENAMEA ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = nullptr;
    ofn.lpstrFilter = "Video Files (*.mp4;*.mov;*.avi;*.wmv;*.mkv)\0*.mp4;*.mov;*.avi;*.wmv;*.mkv\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = sizeof(fileBuf);
    ofn.lpstrTitle = "Select Real-World Video for 3D Reconstruction";
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameA(&ofn)) {
        return std::string(fileBuf);
    }
#endif
    return {};
}

std::string PickSavePlyDialog(const std::string& initialPath) {
#ifdef _WIN32
    char fileBuf[512] = {};
    std::strncpy(fileBuf, initialPath.c_str(), sizeof(fileBuf) - 1);
    OPENFILENAMEA ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = nullptr;
    ofn.lpstrFilter = "3D Gaussian Splatting (*.ply)\0*.ply\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = sizeof(fileBuf);
    ofn.lpstrDefExt = "ply";
    ofn.lpstrTitle = "Save Reconstructed 3D Scene (.ply)";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
    if (GetSaveFileNameA(&ofn)) {
        return std::string(fileBuf);
    }
#endif
    return {};
}

std::string PickFolderDialog() {
#ifdef _WIN32
    char pathBuf[MAX_PATH] = {};
    BROWSEINFOA bi{};
    bi.lpszTitle = "Select Image Sequence Folder (.jpg / .png / .bmp)";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    LPITEMIDLIST pidl = SHBrowseForFolderA(&bi);
    if (pidl != nullptr) {
        std::string result;
        if (SHGetPathFromIDListA(pidl, pathBuf)) {
            result = pathBuf;
        }
        CoTaskMemFree(pidl);
        return result;
    }
#endif
    return {};
}

void UploadRGBPreviewTexture(unsigned int& texId, int curW, int curH,
                             const std::vector<uint8_t>& rgb, int w, int h) {
    if (glad_glGenTextures == nullptr || w <= 0 || h <= 0) return;
    if (rgb.size() != static_cast<size_t>(w) * static_cast<size_t>(h) * 3) return;

    if (texId == 0) {
        glGenTextures(1, &texId);
        glBindTexture(GL_TEXTURE_2D, texId);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    } else {
        glBindTexture(GL_TEXTURE_2D, texId);
    }

    GLint prevUnpack = 4;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &prevUnpack);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    if (curW != w || curH != h) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
    } else {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
    }

    glPixelStorei(GL_UNPACK_ALIGNMENT, prevUnpack);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void DrawSoftwarePreviewMosaic(ImDrawList* dl, const std::vector<uint8_t>& rgb,
                               int w, int h, ImVec2 pMin, ImVec2 pMax) {
    if (!dl || w <= 0 || h <= 0) return;
    if (rgb.size() != static_cast<size_t>(w) * static_cast<size_t>(h) * 3) return;

    constexpr int cols = 40;
    constexpr int rows = 30;
    const float cellW = (pMax.x - pMin.x) / static_cast<float>(cols);
    const float cellH = (pMax.y - pMin.y) / static_cast<float>(rows);

    for (int gy = 0; gy < rows; ++gy) {
        int sy = std::min(h - 1, (gy * h) / rows);
        for (int gx = 0; gx < cols; ++gx) {
            int sx = std::min(w - 1, (gx * w) / cols);
            size_t idx = (static_cast<size_t>(sy) * static_cast<size_t>(w) + static_cast<size_t>(sx)) * 3;
            ImU32 col = IM_COL32(rgb[idx], rgb[idx + 1], rgb[idx + 2], 255);
            ImVec2 c0(pMin.x + gx * cellW, pMin.y + gy * cellH);
            ImVec2 c1(c0.x + cellW + 0.5f, c0.y + cellH + 0.5f);
            dl->AddRectFilled(c0, c1, col);
        }
    }
}

std::string MakeActorNameFromPath(const std::string& plyPath) {
    std::string stem = fs::path(plyPath).stem().string();
    if (stem.empty()) stem = "RealityCapture";
    return "RealityForge_" + stem;
}

} // namespace

void EditorLayer::ReleaseRealityPreviewTextures() {
    if (Hela::RHI::RHIManager::Get().GetActiveAPI() == Hela::RHI::GraphicsAPI::OpenGL && glad_glDeleteTextures != nullptr) {
        if (m_RealityPreviewRGBTex != 0) {
            glDeleteTextures(1, &m_RealityPreviewRGBTex);
            m_RealityPreviewRGBTex = 0;
        }
        if (m_RealityPreviewDepthTex != 0) {
            glDeleteTextures(1, &m_RealityPreviewDepthTex);
            m_RealityPreviewDepthTex = 0;
        }
    } else {
        m_RealityPreviewRGBTex = 0;
        m_RealityPreviewDepthTex = 0;
    }
    m_RealityPreviewW = 0;
    m_RealityPreviewH = 0;
    m_RealityPreviewRevision = 0;
}

void EditorLayer::DrawRealityForgeWindow(Scene* scene, Camera3D& camera, Renderer3D* renderer) {
    if (!m_ShowRealityForgeWindow) return;

    if (!m_RealityPipeline) {
        m_RealityPipeline = std::make_unique<RealityForge::RealityForgePipeline>();
    }
    if (!m_RealityBackendChecked) {
        m_RealityBackendStatus = RealityForge::RealityForgePipeline::QueryBackendStatus();
        m_RealityBackendChecked = true;
    }

    const bool busy = m_RealityPipeline->IsBusy();
    if (m_RealityWasBusy && !busy) {
        m_RealityBackendChecked = false;
    }
    m_RealityWasBusy = busy;

    // Poll finished reconstruction once worker exits
    RealityForge::RealityReconstructionResult finishedRes;
    if (!busy && m_RealityPipeline->ConsumeResult(finishedRes)) {
        m_RealityLastResult = finishedRes;
        m_RealityHasFinishedResult = true;
        m_RealityLastError = finishedRes.Success ? "" : finishedRes.ErrorMessage;
        m_RealityBackendChecked = false;

        if (finishedRes.Success) {
            Scene::InvalidateSplatColliderCache(finishedRes.OutputPLYPath);
            if (renderer) {
                renderer->InvalidateGaussianModelCache(finishedRes.OutputPLYPath);
            }
            AddLog("OK",
                   "[RealityForge] Reconstructed " + std::to_string(finishedRes.TotalSplats) +
                   " splats & " + std::to_string(finishedRes.CollisionBoxes.size()) +
                   " 3D Jolt colliders -> " + finishedRes.OutputPLYPath,
                   ImVec4(0.30f, 0.95f, 0.55f, 1.0f));
            ShowStatusMessage("RealityForge 3D capture complete!");

            if (m_RealityAutoSpawnOnComplete && scene != nullptr) {
                uint32_t targetEntityId = 0;
                for (auto& existing : scene->GetEntities()) {
                    if (existing.Tag.Active && existing.HasGaussianSplat &&
                        existing.GaussianSplat.SplatPath == finishedRes.OutputPLYPath) {
                        targetEntityId = existing.ID;
                        break;
                    }
                }
                if (targetEntityId == 0) {
                    Entity spawned = scene->CreateEntity(MakeActorNameFromPath(finishedRes.OutputPLYPath));
                    targetEntityId = spawned.GetID();
                }
                if (EntityRecord* rec = scene->FindRecord(targetEntityId)) {
                    rec->Transform.Position = {0.0f, 0.0f, 0.0f};
                    rec->Transform.Rotation = {0.0f, 0.0f, 0.0f};
                    rec->Transform.Scale = {1.0f, 1.0f, 1.0f};
                    rec->HasGaussianSplat = true;
                    rec->GaussianSplat.Enabled = true;
                    rec->GaussianSplat.SplatPath = finishedRes.OutputPLYPath;
                    rec->GaussianSplat.SplatScale = 1.0f;
                    rec->GaussianSplat.AlphaCutoff = 0.01f;
                    rec->GaussianSplat.GenerateFloorCollider = m_RealityConfig.AutoSetupPhysicsForSpawnedActor;
                    m_SelectedEntityID = targetEntityId;
                    m_MultiSelectedIDs = {targetEntityId};
                    FocusOnEntity(scene, camera);
                }
            }
        } else {
            AddLog("ERR", "[RealityForge] " + finishedRes.ErrorMessage, ImVec4(0.95f, 0.35f, 0.30f, 1.0f));
            ShowStatusMessage("RealityForge reconstruction failed");
        }
    }

    ImGui::SetNextWindowSize(ImVec2(760.0f, 640.0f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(ICON_FA_CUBE "  Hela RealityForge Studio (Video -> 3D World)", &m_ShowRealityForgeWindow)) {
        ImGui::End();
        return;
    }

    // Header
    ImGui::TextColored(ImVec4(0.32f, 0.86f, 1.0f, 1.0f), "HELAREALITYFORGE // Photorealistic Video-to-3D World Reconstruction");
    ImGui::TextWrapped("Convert real smartphone/drone videos or photo sequences into 3D Gaussian Splatting scenes with automatic Jolt 3D colliders — built natively for AMD RX 580 DirectML & Consumer GPUs.");
    ImGui::Separator();

    // Hardware & AI Acceleration Card
    ImGui::BeginChild("##RFHardwareCard", ImVec2(0.0f, 76.0f), true);
    if (m_RealityBackendStatus.DirectMLEnabled && m_RealityBackendStatus.ModelFileFound) {
        ImGui::TextColored(ImVec4(0.30f, 0.95f, 0.50f, 1.0f), ICON_FA_CHECK " GPU Acceleration: DirectML + Depth-Anything-V2-Small ACTIVE");
    } else if (m_RealityBackendStatus.OnnxDllFound && m_RealityBackendStatus.ModelFileFound) {
        ImGui::TextColored(ImVec4(0.98f, 0.78f, 0.25f, 1.0f), ICON_FA_BOLT " AI Depth: ONNX CPU Runtime Active");
    } else {
        ImGui::TextColored(ImVec4(0.55f, 0.82f, 1.0f, 1.0f), ICON_FA_INFO_CIRCLE " Depth Engine: Built-in C++ Multi-View Plane-Sweep Stereo");
    }
    ImGui::TextDisabled("%s", m_RealityBackendStatus.Description.c_str());

    if (!m_RealityBackendStatus.DirectMLEnabled || !m_RealityBackendStatus.ModelFileFound) {
        ImGui::BeginDisabled(busy);
        if (ImGui::Button(ICON_FA_DOWNLOAD " Install DirectML AI Depth Pack (~115 MB)")) {
            m_RealityLastError.clear();
            m_RealityHasFinishedResult = false;
            m_RealityPipeline->StartAIDepthPackSetupAsync();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Downloads official Microsoft ONNX Runtime DirectML + Depth-Anything-V2-Small into assets/ai/ for crisp monocular photoreal depth on AMD/Intel/Nvidia GPUs.");
        }
    }
    if (ImGui::Button("Re-Scan Hardware")) {
        m_RealityBackendChecked = false;
    }
    ImGui::EndChild();

    ImGui::Spacing();

    // Input & Output Configuration
    ImGui::BeginDisabled(busy);
    ImGui::TextUnformatted("Source Video / Photo Sequence");
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 246.0f);
    ImGui::InputText("##RFInput", m_RealityInputBuf, sizeof(m_RealityInputBuf));
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_FILM " Video", ImVec2(76.0f, 0.0f))) {
        std::string picked = PickVideoFileDialog();
        if (!picked.empty()) {
            std::strncpy(m_RealityInputBuf, picked.c_str(), sizeof(m_RealityInputBuf) - 1);
            m_RealityInputBuf[sizeof(m_RealityInputBuf) - 1] = '\0';
        }
    }
    ImGui::SameLine();
    if (ImGui::Button(ICON_FA_FOLDER_OPEN " Photos", ImVec2(80.0f, 0.0f))) {
        std::string picked = PickFolderDialog();
        if (!picked.empty()) {
            std::strncpy(m_RealityInputBuf, picked.c_str(), sizeof(m_RealityInputBuf) - 1);
            m_RealityInputBuf[sizeof(m_RealityInputBuf) - 1] = '\0';
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Demo Seq", ImVec2(74.0f, 0.0f))) {
        const std::string demoDir = "assets/realityforge_demo_seq";
        if (RealityForge::RealityForgePipeline::GenerateSyntheticRoomSequence(demoDir, 12, 320, 240)) {
            std::strncpy(m_RealityInputBuf, demoDir.c_str(), sizeof(m_RealityInputBuf) - 1);
            m_RealityInputBuf[sizeof(m_RealityInputBuf) - 1] = '\0';
            std::strncpy(m_RealityOutputBuf, "assets/models/gaussian/reality_demo.ply", sizeof(m_RealityOutputBuf) - 1);
            m_RealityOutputBuf[sizeof(m_RealityOutputBuf) - 1] = '\0';
            ShowStatusMessage("Generated 12-view synthetic courtyard sequence.");
        }
    }

    ImGui::TextUnformatted("Output 3DGS Scene (.ply)");
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 94.0f);
    ImGui::InputText("##RFOutput", m_RealityOutputBuf, sizeof(m_RealityOutputBuf));
    ImGui::SameLine();
    if (ImGui::Button("Save As...", ImVec2(86.0f, 0.0f))) {
        std::string picked = PickSavePlyDialog(m_RealityOutputBuf);
        if (!picked.empty()) {
            std::strncpy(m_RealityOutputBuf, picked.c_str(), sizeof(m_RealityOutputBuf) - 1);
            m_RealityOutputBuf[sizeof(m_RealityOutputBuf) - 1] = '\0';
        }
    }

    // Quality Presets
    int presetIdx = static_cast<int>(m_RealityConfig.Quality);
    const char* presetLabels[] = {
        "Fast Preview (3.0 cm voxels, ~30 frames)",
        "Balanced Photoreal (1.5 cm voxels, ~56 frames)",
        "Ultra Photoreal (0.8 cm voxels, ~88 frames)"
    };
    if (ImGui::Combo("Quality Preset", &presetIdx, presetLabels, IM_ARRAYSIZE(presetLabels))) {
        m_RealityConfig.ApplyPreset(static_cast<RealityForge::RealityQualityPreset>(presetIdx));
    }

    if (ImGui::CollapsingHeader("Advanced Reconstruction Parameters")) {
        ImGui::SliderInt("Target Keyframes", &m_RealityConfig.TargetKeyframeCount, 8, 120);
        ImGui::SliderFloat("Camera Horiz. FOV (deg)", &m_RealityConfig.EstimatedHorizontalFovDeg, 35.0f, 110.0f, "%.1f deg");
        ImGui::SliderFloat("Voxel Resolution (m)", &m_RealityConfig.VoxelSizeMeters, 0.005f, 0.060f, "%.3f m");
        ImGui::SliderInt("Min Observations / Surfel", &m_RealityConfig.MinObservationsPerSurfel, 1, 5);
        ImGui::Checkbox("Point-to-Plane ICP Alignment", &m_RealityConfig.EnableICPAlignment);
        ImGui::SameLine();
        ImGui::Checkbox("Multi-View Space Carving", &m_RealityConfig.EnableSpaceCarving);
        ImGui::Checkbox("High-Res Sharp Color Polish", &m_RealityConfig.EnableColorPolish);
        ImGui::SameLine();
        ImGui::Checkbox("Generate 3D Jolt Colliders (.hcol)", &m_RealityConfig.GenerateCollisionMesh);
        ImGui::Checkbox("Use AI Depth (DirectML / ONNX)", &m_RealityConfig.UseAIDepthIfAvailable);
        ImGui::SameLine();
        ImGui::Checkbox("Auto-Spawn into Active Level", &m_RealityAutoSpawnOnComplete);
    }
    ImGui::EndDisabled();

    ImGui::Spacing();

    // Primary Actions
    if (!busy) {
        const bool hasInput = std::strlen(m_RealityInputBuf) > 0 && std::strlen(m_RealityOutputBuf) > 0;
        ImGui::BeginDisabled(!hasInput);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.08f, 0.45f, 0.85f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.14f, 0.55f, 0.95f, 1.0f));
        if (ImGui::Button(ICON_FA_MAGIC "  Reconstruct 3D Scene from Video", ImVec2(270.0f, 34.0f))) {
            m_RealityConfig.InputPath = m_RealityInputBuf;
            m_RealityConfig.OutputPLYPath = m_RealityOutputBuf;
            m_RealityLastError.clear();
            m_RealityHasFinishedResult = false;
            m_RealityPipeline->StartCaptureAsync(m_RealityConfig);
        }
        ImGui::PopStyleColor(2);
        ImGui::EndDisabled();

        ImGui::SameLine();
        if (ImGui::Button(ICON_FA_PLAY "  Run Instant 3D Demo Capture", ImVec2(220.0f, 34.0f))) {
            const std::string demoDir = "assets/realityforge_demo_seq";
            if (RealityForge::RealityForgePipeline::GenerateSyntheticRoomSequence(demoDir, 12, 320, 240)) {
                std::strncpy(m_RealityInputBuf, demoDir.c_str(), sizeof(m_RealityInputBuf) - 1);
                m_RealityInputBuf[sizeof(m_RealityInputBuf) - 1] = '\0';
                std::strncpy(m_RealityOutputBuf, "assets/models/gaussian/reality_demo.ply", sizeof(m_RealityOutputBuf) - 1);
                m_RealityOutputBuf[sizeof(m_RealityOutputBuf) - 1] = '\0';
                m_RealityConfig.InputPath = m_RealityInputBuf;
                m_RealityConfig.OutputPLYPath = m_RealityOutputBuf;
                m_RealityConfig.EstimatedHorizontalFovDeg = 68.0f;
                m_RealityConfig.MinObservationsPerSurfel = 1;
                m_RealityLastError.clear();
                m_RealityHasFinishedResult = false;
                m_RealityPipeline->StartCaptureAsync(m_RealityConfig);
            }
        }
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.18f, 0.18f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.90f, 0.24f, 0.24f, 1.0f));
        if (ImGui::Button(ICON_FA_STOP "  Cancel Reconstruction", ImVec2(220.0f, 34.0f))) {
            m_RealityPipeline->Cancel();
        }
        ImGui::PopStyleColor(2);
    }

    ImGui::Spacing();
    ImGui::Separator();

    // Live Progress & Previews
    const bool isGL = (Hela::RHI::RHIManager::Get().GetActiveAPI() == Hela::RHI::GraphicsAPI::OpenGL);
    const RealityForge::RealityProgressSnapshot snap = m_RealityPipeline->GetProgress();
    if (isGL && snap.PreviewRevision != m_RealityPreviewRevision &&
        snap.PreviewWidth > 0 && snap.PreviewHeight > 0) {
        UploadRGBPreviewTexture(m_RealityPreviewRGBTex, m_RealityPreviewW, m_RealityPreviewH,
                                snap.PreviewRGB, snap.PreviewWidth, snap.PreviewHeight);
        UploadRGBPreviewTexture(m_RealityPreviewDepthTex, m_RealityPreviewW, m_RealityPreviewH,
                                snap.PreviewDepthRGB, snap.PreviewWidth, snap.PreviewHeight);
        m_RealityPreviewW = snap.PreviewWidth;
        m_RealityPreviewH = snap.PreviewHeight;
        m_RealityPreviewRevision = snap.PreviewRevision;
    }

    ImGui::ProgressBar(snap.Progress, ImVec2(-1.0f, 20.0f), snap.StageTitle.c_str());
    ImGui::Text("%s", snap.StatusDetail.c_str());
    ImGui::TextDisabled("Keyframes: %d  |  Sparse Landmarks: %d  |  Fused Surfels: %zu  |  Elapsed: %.1fs",
                        snap.KeyframesExtracted, snap.TrackedLandmarks, snap.FusedSurfels, snap.ElapsedSeconds);

    if (snap.PreviewWidth > 0 && snap.PreviewHeight > 0) {
        ImGui::Spacing();
        const float availW = ImGui::GetContentRegionAvail().x;
        const float panelW = std::max(160.0f, (availW - 14.0f) * 0.5f);
        const float aspect = static_cast<float>(snap.PreviewHeight) / static_cast<float>(snap.PreviewWidth);
        const float panelH = std::clamp(panelW * aspect, 120.0f, 220.0f);

        ImGui::BeginGroup();
        ImGui::TextDisabled("Tracked Keyframe (RGB)");
        if (isGL && m_RealityPreviewRGBTex != 0) {
            ImGui::Image((ImTextureID)(intptr_t)m_RealityPreviewRGBTex, ImVec2(panelW, panelH));
        } else {
            ImVec2 p0 = ImGui::GetCursorScreenPos();
            ImGui::Dummy(ImVec2(panelW, panelH));
            DrawSoftwarePreviewMosaic(ImGui::GetWindowDrawList(), snap.PreviewRGB,
                                      snap.PreviewWidth, snap.PreviewHeight,
                                      p0, ImVec2(p0.x + panelW, p0.y + panelH));
        }
        ImGui::EndGroup();

        ImGui::SameLine();

        ImGui::BeginGroup();
        ImGui::TextDisabled("Estimated Metric Depth");
        if (isGL && m_RealityPreviewDepthTex != 0 && !snap.PreviewDepthRGB.empty()) {
            ImGui::Image((ImTextureID)(intptr_t)m_RealityPreviewDepthTex, ImVec2(panelW, panelH));
        } else if (!snap.PreviewDepthRGB.empty()) {
            ImVec2 p0 = ImGui::GetCursorScreenPos();
            ImGui::Dummy(ImVec2(panelW, panelH));
            DrawSoftwarePreviewMosaic(ImGui::GetWindowDrawList(), snap.PreviewDepthRGB,
                                      snap.PreviewWidth, snap.PreviewHeight,
                                      p0, ImVec2(p0.x + panelW, p0.y + panelH));
        } else {
            ImVec2 p0 = ImGui::GetCursorScreenPos();
            ImGui::Dummy(ImVec2(panelW, panelH));
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(p0, ImVec2(p0.x + panelW, p0.y + panelH), IM_COL32(22, 25, 30, 255), 4.0f);
            dl->AddRect(p0, ImVec2(p0.x + panelW, p0.y + panelH), IM_COL32(55, 65, 80, 255), 4.0f);
            dl->AddText(ImVec2(p0.x + 12.0f, p0.y + panelH * 0.45f), IM_COL32(150, 165, 185, 255),
                        "Generating metric depth...");
        }
        ImGui::EndGroup();
    }

    if (m_RealityHasFinishedResult) {
        ImGui::Spacing();
        ImGui::Separator();
        if (m_RealityLastResult.Success) {
            ImGui::TextColored(ImVec4(0.30f, 0.95f, 0.50f, 1.0f),
                               ICON_FA_CHECK " Ready in Level! Splats: %zu | 3D Colliders: %zu | Time: %.2fs | Backend: %s",
                               m_RealityLastResult.TotalSplats,
                               m_RealityLastResult.CollisionBoxes.size(),
                               m_RealityLastResult.ProcessingTimeSec,
                               m_RealityLastResult.BackendUsed.c_str());
        } else if (!m_RealityLastError.empty()) {
            ImGui::TextColored(ImVec4(0.95f, 0.35f, 0.30f, 1.0f), "Error: %s", m_RealityLastError.c_str());
        }
    }

    ImGui::End();
}

} // namespace Hela
