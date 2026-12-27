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

class AudioEngine;
class DialogueManager;
class ScriptEngine;

enum class CutsceneEasing {
    Linear = 0,
    SmoothStep = 1,
    EaseInOutCubic = 2,
    Cut = 3
};

enum class CutscenePlaybackMode {
    EditorPreview = 0,
    IntroStory = 1,
    MidGameCutscene = 2
};

enum class CutsceneCueType {
    Notification = 0,
    AudioSFX = 1,
    Music = 2,
    Dialogue = 3,
    Objective = 4,
    LuaEvent = 5,
    Subtitle = 6,
    FadeFlash = 7
};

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

    // Sequencer v2 track parameters (defaults keep .hela_seq v1 100% compatible)
    float StartFov = 50.0f;
    float EndFov = 50.0f;
    float CameraShake = 0.0f;
    float FadeInDuration = 0.0f;
    float FadeOutDuration = 0.0f;
    float LetterboxRatio = 0.115f;
    CutsceneEasing Easing = CutsceneEasing::SmoothStep;
    std::string LookAtTarget;
    Vec3 FadeColor{0.0f, 0.0f, 0.0f};
};

struct CutsceneActorTrack {
    std::string EntityName;
    std::string AnimClip;       // Optional anim clip/speed preset ("idle", "walk", "run", "crouch")
    float StartTime = 0.0f;
    float EndTime = 5.0f;
    Vec3 StartPos{0.0f, 0.0f, 0.0f};
    Vec3 EndPos{0.0f, 0.0f, 0.0f};
    float StartYaw = 0.0f;
    float EndYaw = 0.0f;
    bool AnimatePosition = true;
    bool AnimateRotation = true;
    bool LoopAnim = true;
};

struct CutsceneCue {
    float Time = 0.0f;
    CutsceneCueType Type = CutsceneCueType::Notification;
    std::string Key;    // Audio filepath / dialogue filepath / Lua event name / subtitle speaker
    std::string Text;   // Notification text / dialogue start node / objective / subtitle line
    float Param = 1.0f; // Volume or subtitle duration
    bool Fired = false;
};

class CinematicSequencer {
public:
    enum class StoryKind {
        Aetherfall,
        AshesOfRuin,
        Serendib,
        Highlands,
        Custom,
        TheLastOfUs = AshesOfRuin
    };

private:
    bool m_IsActive = false;
    bool m_IsPaused = false;
    bool m_IsStoryMode = false;
    bool m_GameplayHandoffPending = false;
    StoryKind m_StoryKind = StoryKind::Aetherfall;
    float m_SequenceTime = 0.0f;
    float m_PrevSequenceTime = 0.0f;
    int m_CurrentShotIndex = 0;
    std::vector<CinematicShot> m_Shots;
    std::vector<CutsceneActorTrack> m_ActorTracks;
    std::vector<CutsceneCue> m_Cues;

    std::string m_SequenceTitle = "Untitled Sequence";
    bool m_Skippable = true;
    bool m_HidePlayerDuringCutscene = false;
    bool m_ShowDebugOverlay = false;
    CutscenePlaybackMode m_PlaybackMode = CutscenePlaybackMode::IntroStory;
    std::string m_OnCompleteEvent;

    // Camera & player state saved before entering cutscene
    Vec3 m_SavedCameraPos;
    float m_SavedYaw = -90.0f;
    float m_SavedPitch = 0.0f;
    bool m_SavedFlyMode = true;
    bool m_SavedThirdPerson = false;
    bool m_HasSavedCameraState = false;
    uint32_t m_HiddenPlayerID = 0;

    // Live v2 overlay state (fades, letterbox, flashes, cue subtitles)
    float m_CurrentFadeAlpha = 0.0f;
    Vec3 m_CurrentFadeColor{0.0f, 0.0f, 0.0f};
    float m_CurrentLetterbox = 0.115f;
    float m_FlashAlpha = 0.0f;
    Vec3 m_FlashColor{1.0f, 1.0f, 1.0f};
    std::string m_ActiveCueSpeaker;
    std::string m_ActiveCueSubtitle;
    float m_ActiveCueSubtitleTimer = 0.0f;

    AudioEngine* m_Audio = nullptr;
    DialogueManager* m_Dialogue = nullptr;
    ScriptEngine* m_Scripts = nullptr;
    std::vector<std::string> m_TriggeredEvents;

    void SaveCameraSnapshot(const Camera3D& camera, Scene* scene = nullptr);
    void RestoreCameraSnapshot(Camera3D& camera, Scene* scene = nullptr);
    void TriggerCue(CutsceneCue& cue, Scene& scene);
    void EvaluateActorTracks(Scene& scene);
    void EvaluateCues(float prevTime, float curTime, Scene& scene);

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
    void InitSerendibShots();
    void InitHighlandsShots(const Scene* scene = nullptr);
    void EnterGameplay(Camera3D& camera, Renderer3D& renderer, Scene& scene);

public:
    CinematicSequencer();
    ~CinematicSequencer();

    void StartDemo(Camera3D& camera, Renderer3D& renderer, Scene& scene);
    void StartStory(Camera3D& camera, Renderer3D& renderer, Scene& scene);
    void StartTLOUStory(Camera3D& camera, Renderer3D& renderer, Scene& scene);
    void StartSerendibStory(Camera3D& camera, Renderer3D& renderer, Scene& scene);
    void StartHighlandsStory(Camera3D& camera, Renderer3D& renderer, Scene& scene);

    // Data-driven cutscene sequence (.hela_seq) system
    bool LoadSequence(const std::string& filepath);
    bool SaveSequence(const std::string& filepath, const std::string& name = "") const;
    bool StartSequence(const std::string& filepath, Camera3D& camera, Renderer3D& renderer, Scene& scene);
    bool StartPlayCutscene(const std::string& pathOrBuiltin, Camera3D& camera, Renderer3D& renderer, Scene& scene,
                           CutscenePlaybackMode mode = CutscenePlaybackMode::MidGameCutscene);
    void StopCutscene(Camera3D& camera, Scene* scene = nullptr, bool completed = false);
    void SetRuntimeSystems(AudioEngine* audio, DialogueManager* dialogue, ScriptEngine* scripts) noexcept {
        m_Audio = audio;
        m_Dialogue = dialogue;
        m_Scripts = scripts;
    }

    [[nodiscard]] const std::vector<CinematicShot>& GetShots() const noexcept { return m_Shots; }
    [[nodiscard]] std::vector<CinematicShot>& GetShotsMutable() noexcept { return m_Shots; }
    void SetShots(const std::vector<CinematicShot>& shots) { m_Shots = shots; }
    void AddShot(const CinematicShot& shot) { m_Shots.push_back(shot); }
    CinematicShot* GetShotMutable(size_t index) { return (index < m_Shots.size()) ? &m_Shots[index] : nullptr; }
    void RemoveShot(size_t index);
    void MoveShot(size_t fromIndex, size_t toIndex);
    void ClearShots() { m_Shots.clear(); }

    [[nodiscard]] const std::vector<CutsceneActorTrack>& GetActorTracks() const noexcept { return m_ActorTracks; }
    [[nodiscard]] std::vector<CutsceneActorTrack>& GetActorTracksMutable() noexcept { return m_ActorTracks; }
    void AddActorTrack(const CutsceneActorTrack& track) { m_ActorTracks.push_back(track); }
    void RemoveActorTrack(size_t index) { if (index < m_ActorTracks.size()) m_ActorTracks.erase(m_ActorTracks.begin() + index); }
    void ClearActorTracks() { m_ActorTracks.clear(); }

    [[nodiscard]] const std::vector<CutsceneCue>& GetCues() const noexcept { return m_Cues; }
    [[nodiscard]] std::vector<CutsceneCue>& GetCuesMutable() noexcept { return m_Cues; }
    void AddCue(const CutsceneCue& cue) { m_Cues.push_back(cue); }
    void RemoveCue(size_t index) { if (index < m_Cues.size()) m_Cues.erase(m_Cues.begin() + index); }
    void ClearCues() { m_Cues.clear(); }
    void ResetCueFiredStates() noexcept;
    [[nodiscard]] std::vector<std::string> PollTriggeredEvents();

    void SetPlaybackMode(CutscenePlaybackMode mode) noexcept { m_PlaybackMode = mode; }
    [[nodiscard]] CutscenePlaybackMode GetPlaybackMode() const noexcept { return m_PlaybackMode; }
    void SetSkippable(bool s) noexcept { m_Skippable = s; }
    [[nodiscard]] bool IsSkippable() const noexcept { return m_Skippable; }
    void SetHidePlayerDuringCutscene(bool hide) noexcept { m_HidePlayerDuringCutscene = hide; }
    [[nodiscard]] bool GetHidePlayerDuringCutscene() const noexcept { return m_HidePlayerDuringCutscene; }
    void SetShowDebugOverlay(bool show) noexcept { m_ShowDebugOverlay = show; }
    [[nodiscard]] bool GetShowDebugOverlay() const noexcept { return m_ShowDebugOverlay; }
    void SetSequenceTitle(const std::string& title) { m_SequenceTitle = title; }
    [[nodiscard]] const std::string& GetSequenceTitle() const noexcept { return m_SequenceTitle; }
    void SetOnCompleteEvent(const std::string& evt) { m_OnCompleteEvent = evt; }
    [[nodiscard]] const std::string& GetOnCompleteEvent() const noexcept { return m_OnCompleteEvent; }
    [[nodiscard]] float GetActiveFadeAlpha() const noexcept { return m_CurrentFadeAlpha; }
    [[nodiscard]] float GetActiveLetterbox() const noexcept { return m_CurrentLetterbox; }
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
