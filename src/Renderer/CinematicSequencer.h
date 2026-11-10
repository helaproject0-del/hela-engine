#pragma once

#include <string>
#include <vector>
#include <memory>
#include <cstdio>
#include "../Math/HelaMath.h"
#include "Camera.h"
#include "Renderer.h"
#include "../Scene/Scene.h"

namespace Hela {

struct CinematicShot {
    std::string Chapter;   // e.g. "CHAPTER I" (story mode only)
    std::string Title;
    std::string Subtitle;
    std::string TechBadge;
    float Duration = 7.0f; // seconds
    Vec3 StartPos;
    Vec3 EndPos;
    float StartYaw = -90.0f;
    float EndYaw = -90.0f;
    float StartPitch = 0.0f;
    float EndPitch = 0.0f;
    float StartTimeOfDay = 17.5f;
    float EndTimeOfDay = 18.5f;
    float FogDensity = 0.020f;
};

class CinematicSequencer {
public:
    enum class StoryKind {
        Aetherfall,
        AshesOfRuin,
        TheLastOfUs = AshesOfRuin
    };

private:
    bool m_IsActive = false;
    bool m_IsPaused = false;
    bool m_IsStoryMode = false;
    bool m_GameplayHandoffPending = false;
    StoryKind m_StoryKind = StoryKind::Aetherfall;
    float m_SequenceTime = 0.0f;
    int m_CurrentShotIndex = 0;
    std::vector<CinematicShot> m_Shots;

    // Camera state saved before entering demo
    Vec3 m_SavedCameraPos;
    float m_SavedYaw = -90.0f;
    float m_SavedPitch = 0.0f;
    bool m_SavedFlyMode = true;
    bool m_SavedThirdPerson = false;

    // Video Recording to MP4 via FFmpeg pipe (no shell; CreateProcess on Windows)
    bool m_IsRecording = false;
    FILE* m_FfmpegStdin = nullptr;
    void* m_FfmpegProcess = nullptr; // HANDLE on Windows
    int m_RecordWidth = 1280;
    int m_RecordHeight = 720;
    int m_RecordFps = 60;
    int m_RecordedFrames = 0;
    std::string m_RecordOutputPath = "Hela_PolyHaven_TechDemo.mp4";
    std::vector<unsigned char> m_PixelBuffer;
    std::vector<unsigned char> m_FlippedBuffer;

    void InitShots();
    void InitStoryShots();
    void InitTLOUShots();
    void EnterGameplay(Camera3D& camera, Renderer3D& renderer, Scene& scene);

public:
    CinematicSequencer();
    ~CinematicSequencer();

    void StartDemo(Camera3D& camera, Renderer3D& renderer, Scene& scene);
    void StartStory(Camera3D& camera, Renderer3D& renderer, Scene& scene);
    void StartTLOUStory(Camera3D& camera, Renderer3D& renderer, Scene& scene);

    // Data-driven cutscene sequence (.hela_seq) system
    bool LoadSequence(const std::string& filepath);
    bool SaveSequence(const std::string& filepath, const std::string& name = "") const;
    bool StartSequence(const std::string& filepath, Camera3D& camera, Renderer3D& renderer, Scene& scene);

    [[nodiscard]] const std::vector<CinematicShot>& GetShots() const noexcept { return m_Shots; }
    void SetShots(const std::vector<CinematicShot>& shots) { m_Shots = shots; }
    void AddShot(const CinematicShot& shot) { m_Shots.push_back(shot); }
    CinematicShot* GetShotMutable(size_t index) { return (index < m_Shots.size()) ? &m_Shots[index] : nullptr; }
    void RemoveShot(size_t index);
    void MoveShot(size_t fromIndex, size_t toIndex);
    void ClearShots() { m_Shots.clear(); }
    void ApplyCurrentTime(Camera3D& camera, Renderer3D& renderer, Scene& scene);
    void SetSequenceTime(float time, Camera3D& camera, Renderer3D& renderer, Scene& scene);
    void SetCurrentShotIndex(int index, Camera3D& camera, Renderer3D& renderer, Scene& scene);
    void Pause() noexcept { m_IsPaused = true; }
    void Resume() noexcept { m_IsPaused = false; }
    void SetActive(bool active) noexcept { m_IsActive = active; }
    [[nodiscard]] float GetSequenceProgress() const noexcept;
    [[nodiscard]] StoryKind GetStoryKind() const noexcept { return m_StoryKind; }
    void StopDemo(Camera3D& camera);
    void ToggleDemo(Camera3D& camera, Renderer3D& renderer, Scene& scene);
    void ToggleStory(Camera3D& camera, Renderer3D& renderer, Scene& scene);
    void NextShot();
    void RestartDemo();
    void TogglePause() { m_IsPaused = !m_IsPaused; }

    void Update(float deltaTime, Camera3D& camera, Renderer3D& renderer, Scene& scene);
    void RenderCinematicHUD(int screenWidth, int screenHeight);

    // Video Recording
    bool StartRecording(const std::string& outputPath = "Hela_PolyHaven_TechDemo.mp4", int width = 1280, int height = 720, int fps = 60);
    void CaptureFrame(int width, int height);
    void StopRecording();

    [[nodiscard]] bool IsActive() const noexcept { return m_IsActive; }
    [[nodiscard]] bool IsPaused() const noexcept { return m_IsPaused; }
    [[nodiscard]] bool IsStoryMode() const noexcept { return m_IsStoryMode; }
    [[nodiscard]] bool IsRecording() const noexcept { return m_IsRecording; }
    [[nodiscard]] int GetRecordedFrames() const noexcept { return m_RecordedFrames; }
    [[nodiscard]] int GetCurrentShotIndex() const noexcept { return m_CurrentShotIndex; }
    [[nodiscard]] float GetSequenceTime() const noexcept { return m_SequenceTime; }
    [[nodiscard]] float GetTotalDuration() const;
    [[nodiscard]] const std::string& GetRecordOutputPath() const noexcept { return m_RecordOutputPath; }

    // True exactly once after the story cinematic hands off to playable gameplay.
    bool ConsumeGameplayHandoff() noexcept {
        const bool pending = m_GameplayHandoffPending;
        m_GameplayHandoffPending = false;
        return pending;
    }
};

} // namespace Hela
