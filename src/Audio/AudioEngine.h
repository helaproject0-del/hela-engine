#pragma once

#include <memory>
#include <string>
#include <vector>
#include "../Math/HelaMath.h"
#include "../Renderer/Camera.h"

namespace Hela {

class PhysicsEngine;

struct AudioOcclusionResult {
    bool Occluded = false;
    float OcclusionFactor = 0.0f;    // 0.0 = unobstructed, 1.0 = heavily blocked
    float LowPassCutoffHz = 22000.0f;
    float GainMultiplier = 1.0f;
};

enum class AudioBus {
    Master = 0,
    SFX,
    Music,
    Dialogue
};

class AudioEngine {
private:
    struct Impl;
    std::unique_ptr<Impl> m_Impl;

    float m_MasterVolume = 0.85f;
    float m_SFXVolume = 0.90f;
    float m_AmbianceVolume = 0.70f;
    float m_DialogueVolume = 1.0f;
    bool m_Muted = false;
    bool m_AmbianceEnabled = true;

    // Footstep cadence timing
    float m_StepTimer = 0.0f;
    float m_LastStepTime = 0.0f;

    // Real-Time Audio Ducking
    bool m_DuckingActive = false;
    float m_DuckAmount = 0.35f;
    float m_DuckTimer = 0.0f;
    float m_CurrentDuckMultiplier = 1.0f;

    // Spatial Acoustic Raycast Occlusion & Room Reverb (Phase 4B)
    PhysicsEngine* m_PhysicsEngine = nullptr;
    bool m_OcclusionEnabled = true;
    float m_LastOcclusionFactor = 0.0f;
    float m_CurrentLpfCutoffHz = 22000.0f;
    float m_RoomReverbMix = 0.0f;
    Vec3 m_LastListenerPos = {0.0f, 0.0f, 0.0f};

public:
    AudioEngine();
    ~AudioEngine();

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    bool Initialize();
    void Update(const Camera3D& camera, float deltaTime, float timeOfDay);
    void Shutdown();

    // Interactive Gameplay & Combat Spell Sound Triggers
    void PlayFootstep(const Vec3& pos, SurfaceMaterial material, bool isSprinting, bool isLeftFoot = false);
    void PlayLanding(const Vec3& pos, SurfaceMaterial material, float impactIntensity = 1.0f);
    void PlayBrazierIgnite(const Vec3& pos);
    void PlayBrazierExtinguish(const Vec3& pos);
    void PlayRelicCommune();
    void PlaySpellCast(const Vec3& pos, float pitch = 1.0f);
    void PlaySpellImpact(const Vec3& pos, bool hitBrazier = false);
    void PlayUrnShatter(const Vec3& pos);
    void PlayDummyHit(const Vec3& pos, bool isCrit = false);
    void SetBrazierLit(int index, bool lit);
    void SetRelicPosition(const Vec3& pos);

    // Realistic Weapon & Ballistic Audio Triggers
    void PlayGunshot(int weaponType, const Vec3& pos, float pitchVariation = 0.05f);
    void PlayWeaponRicochet(const Vec3& pos);
    void PlayHitmarker();
    void PlayDryFire();
    void PlayWeaponSwitch();
    void PlayImpactMetal(const Vec3& pos);

    // Custom Audio File, Music & Dialogue Playback (.wav, .mp3, .ogg)
    bool PlaySoundFile(const std::string& filepath, float volume = 1.0f);
    bool PlaySoundFile3D(const std::string& filepath, const Vec3& pos, float volume = 1.0f);
    bool PlayMusicFile(const std::string& filepath, float volume = 0.70f, bool loop = true);
    void StopMusic();
    bool PlayDialogue(const std::string& filepath, float volume = 1.0f, bool duckMusic = true);

    // Audio Buses & Volume Controls
    void SetBusVolume(AudioBus bus, float volume);
    [[nodiscard]] float GetBusVolume(AudioBus bus) const noexcept;

    void SetMasterVolume(float volume);
    [[nodiscard]] float GetMasterVolume() const noexcept { return m_MasterVolume; }

    void SetSFXVolume(float volume);
    [[nodiscard]] float GetSFXVolume() const noexcept { return m_SFXVolume; }

    void SetAmbianceVolume(float volume);
    [[nodiscard]] float GetAmbianceVolume() const noexcept { return m_AmbianceVolume; }

    void SetAmbianceEnabled(bool enabled);
    [[nodiscard]] bool IsAmbianceEnabled() const noexcept { return m_AmbianceEnabled; }

    void SetDialogueVolume(float volume);
    [[nodiscard]] float GetDialogueVolume() const noexcept { return m_DialogueVolume; }

    void SetMuted(bool muted);
    [[nodiscard]] bool IsMuted() const noexcept { return m_Muted; }

    // Real-Time Audio Ducking
    void TriggerDucking(float duckAmount = 0.35f, float duration = 2.5f);
    [[nodiscard]] bool IsDucking() const noexcept { return m_DuckingActive; }
    [[nodiscard]] float GetDuckMultiplier() const noexcept { return m_CurrentDuckMultiplier; }

    // 3D Raycast Audio Occlusion & Acoustic Room Reverb (Phase 4B)
    void SetPhysicsEngine(PhysicsEngine* physics) noexcept { m_PhysicsEngine = physics; }
    void SetOcclusionEnabled(bool enabled) noexcept { m_OcclusionEnabled = enabled; }
    [[nodiscard]] bool IsOcclusionEnabled() const noexcept { return m_OcclusionEnabled; }
    [[nodiscard]] AudioOcclusionResult ComputeAudioOcclusion(const Vec3& listenerPos, const Vec3& sourcePos) const;
    [[nodiscard]] float EstimateRoomEnclosure(const Vec3& listenerPos) const;
    [[nodiscard]] float GetLastOcclusionFactor() const noexcept { return m_LastOcclusionFactor; }
    [[nodiscard]] float GetLastLowPassCutoffHz() const noexcept { return m_CurrentLpfCutoffHz; }
    [[nodiscard]] float GetRoomReverbMix() const noexcept { return m_RoomReverbMix; }
};

} // namespace Hela
