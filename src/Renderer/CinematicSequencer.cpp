#include "CinematicSequencer.h"
#include <glad/glad.h>
#include <imgui.h>
#include <iostream>
#include <cmath>
#include <algorithm>
#include <cstring>

namespace Hela {

CinematicSequencer::CinematicSequencer() {
    InitShots();
}

CinematicSequencer::~CinematicSequencer() {
    StopRecording();
}

void CinematicSequencer::InitShots() {
    m_Shots.clear();

    // Shot 1: The Cliffs of Sanctuary (Wide sweeping aerial descent)
    {
        CinematicShot s;
        s.Title = "COASTAL CLIFFS OF SANCTUARY";
        s.Subtitle = "High-Fidelity Photogrammetry Coastal Rock Formations";
        s.TechBadge = "POLY HAVEN CC0 | CASCADED SOFT SHADOWS (PCSS)";
        s.Duration = 7.0f;
        s.StartPos = {-14.0f, 13.5f, 24.0f};
        s.EndPos = {-7.0f, 5.2f, 15.0f};
        s.StartYaw = -55.0f;
        s.EndYaw = -42.0f;
        s.StartPitch = -26.0f;
        s.EndPitch = -16.0f;
        s.StartTimeOfDay = 17.2f; // Golden hour sunlight
        s.EndTimeOfDay = 17.8f;
        s.FogDensity = 0.018f;
        m_Shots.push_back(s);
    }

    // Shot 2: Tactical Expedition Outpost (Low dolly glide past flora, vehicle and boulders)
    {
        CinematicShot s;
        s.Title = "THE EXPEDITION OUTPOST";
        s.Subtitle = "Tactical Transport, Concrete Barriers & Forest Flora";
        s.TechBadge = "PBR METAL/ROUGHNESS PIPELINE | TEXTURE STREAMING";
        s.Duration = 7.0f;
        s.StartPos = {-10.5f, 2.2f, 11.5f};
        s.EndPos = {-3.0f, 1.6f, 4.2f};
        s.StartYaw = 20.0f;
        s.EndYaw = 28.0f;
        s.StartPitch = -6.0f;
        s.EndPitch = 1.5f;
        s.StartTimeOfDay = 17.8f; // Setting sun casting long shadows
        s.EndTimeOfDay = 18.4f;
        s.FogDensity = 0.022f;
        m_Shots.push_back(s);
    }

    // Shot 3: The Explorer's Artifacts (Close orbit around antique cabinet, camera & glowing lanterns)
    {
        CinematicShot s;
        s.Title = "THE EXPLORER'S CABINET";
        s.Subtitle = "Micro-Detail Antique Wood, Chemistry Glassware & Lanterns";
        s.TechBadge = "REAL-TIME DYNAMIC POINT LIGHTS | MULTI-BOUNCE SPECULAR";
        s.Duration = 7.5f;
        s.StartPos = {-2.6f, 1.85f, -0.4f};
        s.EndPos = {2.0f, 1.95f, -0.6f};
        s.StartYaw = 38.0f;
        s.EndYaw = -32.0f;
        s.StartPitch = -8.0f;
        s.EndPitch = -5.0f;
        s.StartTimeOfDay = 18.5f; // Twilight with rich warm lantern radiance
        s.EndTimeOfDay = 19.2f;
        s.FogDensity = 0.024f;
        m_Shots.push_back(s);
    }

    // Shot 4: Twilight Sanctuary (Grand ascending vista into starry evening)
    {
        CinematicShot s;
        s.Title = "TWILIGHT SANCTUARY";
        s.Subtitle = "DirectX 12 / OpenGL Real-Time 3D Rendering Pipeline";
        s.TechBadge = "HELA NEXT-GEN ENGINE | DIRECTED BY RISINDU";
        s.Duration = 7.5f;
        s.StartPos = {0.0f, 2.4f, -0.8f};
        s.EndPos = {0.0f, 14.5f, 22.0f};
        s.StartYaw = 180.0f;
        s.EndYaw = 180.0f;
        s.StartPitch = 4.0f;
        s.EndPitch = -24.0f;
        s.StartTimeOfDay = 19.2f; // Rich twilight transitioning into star-filled dusk
        s.EndTimeOfDay = 20.2f;
        s.FogDensity = 0.020f;
        m_Shots.push_back(s);
    }
}

float CinematicSequencer::GetTotalDuration() const {
    float total = 0.0f;
    for (const auto& s : m_Shots) total += s.Duration;
    return total;
}

void CinematicSequencer::StartDemo(Camera3D& camera, Renderer3D& renderer, Scene& scene) {
    if (m_IsActive) return;

    // Save current camera transform
    m_SavedCameraPos = camera.GetPosition();
    m_SavedYaw = camera.GetYaw();
    m_SavedPitch = camera.GetPitch();
    m_SavedFlyMode = camera.IsFlyMode();
    m_SavedThirdPerson = camera.IsThirdPerson();

    // Ensure camera is in fly mode for unrestricted cinematic trajectories
    camera.SetFlyMode(true);
    camera.SetThirdPerson(false);

    // If current scene is not the tech demo scene, load it
    if (scene.GetCurrentScenePath() != "assets/scenes/polyhaven_tech_demo.hela") {
        scene.CreatePolyHavenTechDemoScene();
    }

    m_IsActive = true;
    m_IsPaused = false;
    m_SequenceTime = 0.0f;
    m_CurrentShotIndex = 0;

    std::cout << "[HELA TECH DEMO] Cinematic Sequencer started! Total Duration: " << GetTotalDuration() << "s" << std::endl;
}

void CinematicSequencer::StopDemo(Camera3D& camera) {
    if (!m_IsActive) return;

    StopRecording();
    m_IsActive = false;
    m_IsPaused = false;
    m_SequenceTime = 0.0f;

    // Restore camera state
    camera.SetPosition(m_SavedCameraPos);
    camera.SetRotation(m_SavedYaw, m_SavedPitch);
    camera.SetFlyMode(m_SavedFlyMode);
    camera.SetThirdPerson(m_SavedThirdPerson);

    std::cout << "[HELA TECH DEMO] Cinematic Sequencer stopped. Camera returned to editor vantage point." << std::endl;
}

void CinematicSequencer::ToggleDemo(Camera3D& camera, Renderer3D& renderer, Scene& scene) {
    if (m_IsActive) {
        StopDemo(camera);
    } else {
        StartDemo(camera, renderer, scene);
    }
}

void CinematicSequencer::NextShot() {
    if (!m_IsActive || m_Shots.empty()) return;

    float accTime = 0.0f;
    for (int i = 0; i <= m_CurrentShotIndex; ++i) {
        accTime += m_Shots[i].Duration;
    }
    m_SequenceTime = accTime;
    if (m_SequenceTime >= GetTotalDuration()) {
        m_SequenceTime = 0.0f;
    }
}

void CinematicSequencer::RestartDemo() {
    m_SequenceTime = 0.0f;
    m_CurrentShotIndex = 0;
}

void CinematicSequencer::Update(float deltaTime, Camera3D& camera, Renderer3D& renderer, Scene& scene) {
    if (!m_IsActive || m_Shots.empty()) return;

    // Use deterministic fixed timestep during recording for flawless 60 FPS video
    float step = m_IsRecording ? (1.0f / static_cast<float>(m_RecordFps)) : std::clamp(deltaTime, 0.001f, 0.05f);

    if (!m_IsPaused) {
        m_SequenceTime += step;
        float totalDuration = GetTotalDuration();
        if (m_SequenceTime >= totalDuration) {
            // Loop sequence smoothly or stop recording if running
            if (m_IsRecording) {
                StopRecording();
            }
            m_SequenceTime = fmodf(m_SequenceTime, totalDuration);
        }
    }

    // Determine active shot
    float accTime = 0.0f;
    int shotIndex = 0;
    float timeInShot = m_SequenceTime;

    for (size_t i = 0; i < m_Shots.size(); ++i) {
        if (m_SequenceTime < accTime + m_Shots[i].Duration) {
            shotIndex = static_cast<int>(i);
            timeInShot = m_SequenceTime - accTime;
            break;
        }
        accTime += m_Shots[i].Duration;
    }

    m_CurrentShotIndex = shotIndex;
    const auto& shot = m_Shots[shotIndex];

    // Smooth cubic Hermite interpolation (SmoothStep)
    float t = std::clamp(timeInShot / shot.Duration, 0.0f, 1.0f);
    float smoothT = t * t * (3.0f - 2.0f * t);

    Vec3 curPos = Vec3::Lerp(shot.StartPos, shot.EndPos, smoothT);
    float curYaw = shot.StartYaw + (shot.EndYaw - shot.StartYaw) * smoothT;
    float curPitch = shot.StartPitch + (shot.EndPitch - shot.StartPitch) * smoothT;
    float curTimeOfDay = shot.StartTimeOfDay + (shot.EndTimeOfDay - shot.StartTimeOfDay) * smoothT;

    camera.SetPosition(curPos);
    camera.SetRotation(curYaw, curPitch);
    renderer.SetTimeOfDay(curTimeOfDay);
    renderer.SetAtmosphericFogDensity(shot.FogDensity);
}

void CinematicSequencer::RenderCinematicHUD(int screenWidth, int screenHeight) {
    if (!m_IsActive || m_Shots.empty()) return;

    const auto& shot = m_Shots[m_CurrentShotIndex];

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(static_cast<float>(screenWidth), static_cast<float>(screenHeight)));
    ImGui::Begin("##CinematicOverlay", nullptr,
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground);

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    float barHeight = static_cast<float>(screenHeight) * 0.125f; // Anamorphic 2.39:1 Cinematic Letterbox

    // Top Letterbox Bar
    drawList->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(static_cast<float>(screenWidth), barHeight), IM_COL32(8, 8, 10, 255));
    // Bottom Letterbox Bar
    drawList->AddRectFilled(ImVec2(0.0f, static_cast<float>(screenHeight) - barHeight), ImVec2(static_cast<float>(screenWidth), static_cast<float>(screenHeight)), IM_COL32(8, 8, 10, 255));

    // Top Header: Title & Badges
    drawList->AddText(ImVec2(35.0f, barHeight * 0.35f), IM_COL32(245, 205, 95, 255), "HELA ENGINE  //  NEXT-GEN GRAPHICS TECH DEMO");
    drawList->AddText(ImVec2(static_cast<float>(screenWidth) - 440.0f, barHeight * 0.35f), IM_COL32(185, 195, 205, 255), "[DX12/GL RHI]  [4K PBR]  [POLY HAVEN CC0]");

    // Bottom Header: Active Shot Info & Tech Spec
    std::string shotStr = "SHOT " + std::to_string(m_CurrentShotIndex + 1) + "/4 : " + shot.Title + "  —  " + shot.Subtitle;
    drawList->AddText(ImVec2(35.0f, static_cast<float>(screenHeight) - barHeight * 0.68f), IM_COL32(245, 245, 250, 255), shotStr.c_str());
    drawList->AddText(ImVec2(35.0f, static_cast<float>(screenHeight) - barHeight * 0.36f), IM_COL32(145, 155, 170, 255), shot.TechBadge.c_str());

    // Navigation and controls
    std::string hint = "[ESC / Space] Exit  |  [N] Skip Shot  |  [P] Pause  |  [R] Restart";
    drawList->AddText(ImVec2(static_cast<float>(screenWidth) - 450.0f, static_cast<float>(screenHeight) - barHeight * 0.52f), IM_COL32(210, 215, 225, 230), hint.c_str());

    // If recording, display pulsing red recording indicator
    if (m_IsRecording) {
        int totalSec = m_RecordedFrames / m_RecordFps;
        int mins = totalSec / 60;
        int secs = totalSec % 60;
        char recBuf[96];
        snprintf(recBuf, sizeof(recBuf), "● REC [%02d:%02d] -> %s", mins, secs, m_RecordOutputPath.c_str());
        drawList->AddText(ImVec2(static_cast<float>(screenWidth) * 0.5f - 110.0f, barHeight * 0.35f), IM_COL32(255, 55, 55, 255), recBuf);
    }

    ImGui::End();
}

bool CinematicSequencer::StartRecording(const std::string& outputPath, int width, int height, int fps) {
    StopRecording();
    m_RecordOutputPath = outputPath;
    m_RecordWidth = width;
    m_RecordHeight = height;
    m_RecordFps = fps;
    m_RecordedFrames = 0;

    std::string cmd = "ffmpeg -y -f rawvideo -vcodec rawvideo -s " + std::to_string(width) + "x" + std::to_string(height)
                    + " -pix_fmt rgb24 -r " + std::to_string(fps)
                    + " -i - -c:v libx264 -preset fast -crf 18 -pix_fmt yuv420p \"" + outputPath + "\"";

    m_FfmpegPipe = _popen(cmd.c_str(), "wb");
    if (!m_FfmpegPipe) {
        std::cerr << "[HELA ERROR] Failed to start ffmpeg pipe for video recording: " << cmd << std::endl;
        m_IsRecording = false;
        return false;
    }

    m_IsRecording = true;
    std::cout << "[HELA TECH DEMO] Recording video output to: " << outputPath << " (" << width << "x" << height << " @ " << fps << "fps)" << std::endl;
    return true;
}

void CinematicSequencer::CaptureFrame(int width, int height) {
    if (!m_IsRecording || !m_FfmpegPipe) return;

    size_t bufferSize = static_cast<size_t>(width) * height * 3;
    if (m_PixelBuffer.size() < bufferSize) {
        m_PixelBuffer.resize(bufferSize);
        m_FlippedBuffer.resize(bufferSize);
    }

    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, m_PixelBuffer.data());

    int rowStride = width * 3;
    for (int y = 0; y < height; ++y) {
        memcpy(&m_FlippedBuffer[y * rowStride], &m_PixelBuffer[(height - 1 - y) * rowStride], rowStride);
    }

    fwrite(m_FlippedBuffer.data(), 1, bufferSize, m_FfmpegPipe);
    m_RecordedFrames++;
}

void CinematicSequencer::StopRecording() {
    if (m_FfmpegPipe) {
        _pclose(m_FfmpegPipe);
        m_FfmpegPipe = nullptr;
        std::cout << "[HELA TECH DEMO] Video recording finished! Saved " << m_RecordedFrames
                  << " frames to: " << m_RecordOutputPath << std::endl;
    }
    m_IsRecording = false;
}

} // namespace Hela
