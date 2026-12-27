#include "CinematicSequencer.h"
#include "Terrain.h"
#include "../Combat/RogueGuardian.h"
#include "../Combat/SurvivalSystem.h"
#include "../Audio/AudioEngine.h"
#include "../Gameplay/DialogueSystem.h"
#include "../Scripting/ScriptEngine.h"
#include "../RHI/RHIManager.h"
#include <glad/glad.h>
#include <imgui.h>
#include <iostream>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <cmath>
#include <algorithm>
#include <cstring>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#endif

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

// =============================================================================
// AETHERFALL CITADEL - 10-shot cinematic story sequence
// =============================================================================
void CinematicSequencer::InitStoryShots() {
    m_Shots.clear();

    // 1. Prologue: aerial descent toward the island
    {
        CinematicShot s;
        s.Chapter = "PROLOGUE";
        s.Title = "THE SHATTERED SHORE";
        s.Subtitle = "A lone exile returns to the coast of Aetherfall";
        s.TechBadge = "POLY HAVEN CC0  //  PHOTOGRAMMETRY COASTLINE  //  CASCADED SHADOWS";
        s.Duration = 7.5f;
        s.StartPos = {0.0f, 18.0f, 68.0f};
        s.EndPos = {0.0f, 9.0f, 46.0f};
        s.StartYaw = -90.0f; s.EndYaw = -90.0f;
        s.StartPitch = -17.0f; s.EndPitch = -8.0f;
        s.StartTimeOfDay = 17.35f; s.EndTimeOfDay = 17.45f;
        s.FogDensity = 0.026f;
        s.StartFov = 52.0f; s.EndFov = 48.0f;
        m_Shots.push_back(s);
    }

    // 2. Landfall: low glide over the timber dock and pinnace
    {
        CinematicShot s;
        s.Chapter = "CHAPTER I";
        s.Title = "LANDFALL";
        s.Subtitle = "Timber docks, salvaged cannon and the last supply run";
        s.TechBadge = "TEXTURE STREAMING  //  PBR WOOD & METAL  //  DYNAMIC LANTERNS";
        s.Duration = 7.0f;
        s.StartPos = {9.0f, 4.5f, 43.0f};
        s.EndPos = {2.0f, 2.6f, 31.0f};
        s.StartYaw = -115.0f; s.EndYaw = -90.0f;
        s.StartPitch = -6.0f; s.EndPitch = -1.0f;
        s.StartTimeOfDay = 17.45f; s.EndTimeOfDay = 17.50f;
        s.FogDensity = 0.028f;
        s.StartFov = 50.0f; s.EndFov = 46.0f;
        m_Shots.push_back(s);
    }

    // 3. Causeway of banners
    {
        CinematicShot s;
        s.Chapter = "CHAPTER II";
        s.Title = "THE CAUSEWAY OF BANNERS";
        s.Subtitle = "The citadel remembers its fallen";
        s.TechBadge = "REAL-TIME POINT LIGHTS  //  SOFT SHADOWS  //  GOLDEN HOUR";
        s.Duration = 6.5f;
        s.StartPos = {0.0f, 2.1f, 27.0f};
        s.EndPos = {0.0f, 2.5f, 16.0f};
        s.StartYaw = -90.0f; s.EndYaw = -90.0f;
        s.StartPitch = 0.0f; s.EndPitch = 2.0f;
        s.StartTimeOfDay = 17.50f; s.EndTimeOfDay = 17.55f;
        s.FogDensity = 0.030f;
        s.StartFov = 48.0f; s.EndFov = 44.0f;
        m_Shots.push_back(s);
    }

    // 4. Courtyard orbit around fountain and Aetherblade altar
    {
        CinematicShot s;
        s.Chapter = "CHAPTER III";
        s.Title = "COURTYARD OF THE FALLEN";
        s.Subtitle = "Where the Aetherblade waits for a worthy hand";
        s.TechBadge = "SCREEN-SPACE REFLECTIONS  //  EMISSIVE RELIC  //  BLOOM";
        s.Duration = 8.0f;
        s.StartPos = {-11.0f, 3.2f, 15.0f};
        s.EndPos = {11.0f, 3.2f, 15.0f};
        s.StartYaw = -40.0f; s.EndYaw = -140.0f;
        s.StartPitch = -8.0f; s.EndPitch = -6.0f;
        s.StartTimeOfDay = 17.55f; s.EndTimeOfDay = 17.60f;
        s.FogDensity = 0.032f;
        s.StartFov = 48.0f; s.EndFov = 48.0f;
        m_Shots.push_back(s);
    }

    // 5. Scholar's pavilion
    {
        CinematicShot s;
        s.Chapter = "CHAPTER IV";
        s.Title = "THE SCHOLAR'S PAVILION";
        s.Subtitle = "Maps, glassware and quiet defiance";
        s.TechBadge = "MICRO-DETAIL PROPS  //  WARM INTERIOR LIGHT  //  PBR GLASS";
        s.Duration = 6.5f;
        s.StartPos = {-10.0f, 4.5f, 13.0f};
        s.EndPos = {-14.0f, 2.8f, 7.0f};
        s.StartYaw = -130.0f; s.EndYaw = -125.0f;
        s.StartPitch = -8.0f; s.EndPitch = -4.0f;
        s.StartTimeOfDay = 17.60f; s.EndTimeOfDay = 17.65f;
        s.FogDensity = 0.032f;
        s.StartFov = 50.0f; s.EndFov = 44.0f;
        m_Shots.push_back(s);
    }

    // 6. Armory vault
    {
        CinematicShot s;
        s.Chapter = "CHAPTER V";
        s.Title = "THE ARMORY VAULT";
        s.Subtitle = "Relics of a war that never truly ended";
        s.TechBadge = "METAL / ROUGHNESS WORKFLOW  //  SPECULAR HIGHLIGHTS  //  AO";
        s.Duration = 6.5f;
        s.StartPos = {10.0f, 4.5f, 13.0f};
        s.EndPos = {14.0f, 2.8f, 7.0f};
        s.StartYaw = -42.0f; s.EndYaw = -38.0f;
        s.StartPitch = -8.0f; s.EndPitch = -4.0f;
        s.StartTimeOfDay = 17.65f; s.EndTimeOfDay = 17.70f;
        s.FogDensity = 0.032f;
        s.StartFov = 50.0f; s.EndFov = 44.0f;
        m_Shots.push_back(s);
    }

    // 7. Guardian reveal
    {
        CinematicShot s;
        s.Chapter = "CHAPTER VI";
        s.Title = "THE ROGUE GUARDIAN";
        s.Subtitle = "Aetherfall's warden still keeps its vigil";
        s.TechBadge = "ANIMATED BOSS AI  //  BEHAVIOR TREE  //  NAVMESH READY";
        s.Duration = 6.5f;
        s.StartPos = {0.0f, 4.8f, 0.0f};
        s.EndPos = {0.0f, 3.8f, -7.0f};
        s.StartYaw = -90.0f; s.EndYaw = -90.0f;
        s.StartPitch = -5.0f; s.EndPitch = 0.0f;
        s.StartTimeOfDay = 17.70f; s.EndTimeOfDay = 17.74f;
        s.FogDensity = 0.034f;
        s.StartFov = 48.0f; s.EndFov = 44.0f;
        m_Shots.push_back(s);
    }

    // 8. Awakening orbit
    {
        CinematicShot s;
        s.Chapter = "CHAPTER VII";
        s.Title = "THE AWAKENING";
        s.Subtitle = "The blade chooses. The guardian answers.";
        s.TechBadge = "DYNAMIC COMBAT  //  PARTICLE FX  //  3RD-PERSON GAMEPLAY";
        s.Duration = 7.0f;
        s.StartPos = {-7.0f, 2.4f, -5.5f};
        s.EndPos = {7.0f, 2.6f, -5.5f};
        s.StartYaw = -25.0f; s.EndYaw = -155.0f;
        s.StartPitch = 2.0f; s.EndPitch = 3.0f;
        s.StartTimeOfDay = 17.74f; s.EndTimeOfDay = 17.78f;
        s.FogDensity = 0.034f;
        s.StartFov = 46.0f; s.EndFov = 48.0f;
        m_Shots.push_back(s);
    }

    // 9. Northern gate
    {
        CinematicShot s;
        s.Chapter = "CHAPTER VIII";
        s.Title = "THE NORTHERN GATE";
        s.Subtitle = "Beyond the wall, the sea takes everything";
        s.TechBadge = "CLIFF GEOMETRY  //  GOD RAYS  //  COASTAL HAZE";
        s.Duration = 6.0f;
        s.StartPos = {0.0f, 4.5f, -13.0f};
        s.EndPos = {-13.0f, 9.0f, -17.0f};
        s.StartYaw = -90.0f; s.EndYaw = -38.0f;
        s.StartPitch = -3.0f; s.EndPitch = -8.0f;
        s.StartTimeOfDay = 17.78f; s.EndTimeOfDay = 17.82f;
        s.FogDensity = 0.030f;
        s.StartFov = 48.0f; s.EndFov = 52.0f;
        m_Shots.push_back(s);
    }

    // 10. Epilogue pullback
    {
        CinematicShot s;
        s.Chapter = "EPILOGUE";
        s.Title = "AETHERFALL";
        s.Subtitle = "The citadel is yours to reclaim";
        s.TechBadge = "HELA ENGINE  //  AETHERFALL CITADEL  //  DIRECTED BY RISINDU";
        s.Duration = 8.0f;
        s.StartPos = {0.0f, 14.0f, 42.0f};
        s.EndPos = {0.0f, 26.0f, 62.0f};
        s.StartYaw = -90.0f; s.EndYaw = -90.0f;
        s.StartPitch = -15.0f; s.EndPitch = -21.0f;
        s.StartTimeOfDay = 17.82f; s.EndTimeOfDay = 17.78f;
        s.FogDensity = 0.028f;
        s.StartFov = 48.0f; s.EndFov = 54.0f;
        m_Shots.push_back(s);
    }
}

// =============================================================================
// ASHES OF RUIN: OVERGROWN QUARANTINE - 10-shot photoreal story sequence
// =============================================================================
void CinematicSequencer::InitTLOUShots() {
    m_Shots.clear();
    m_SequenceTitle = "Ashes of Ruin";

    // 1. Prologue: crane descent over the flooded, overgrown quarantine boulevard
    {
        CinematicShot s;
        s.Chapter = "PROLOGUE";
        s.Title = "THE OVERGROWN MILE";
        s.Subtitle = "Twenty years after the outbreak, the city belongs to something else";
        s.TechBadge = "OVERCAST GOLDEN HOUR  //  SSR PUDDLES  //  POLY HAVEN 1K PBR";
        s.Duration = 5.0f;
        s.StartPos = {0.0f, 11.5f, 22.0f};
        s.EndPos = {0.0f, 4.8f, 7.5f};
        s.StartYaw = -90.0f; s.EndYaw = -90.0f;
        s.StartPitch = -14.0f; s.EndPitch = -6.0f;
        s.StartTimeOfDay = 15.25f; s.EndTimeOfDay = 15.32f;
        s.FogDensity = 0.17f;
        m_Shots.push_back(s);
    }

    // 2. Checkpoint 17: hero 3/4 view across sandbags, campfire and checkpoint gate
    {
        CinematicShot s;
        s.Chapter = "CHAPTER I";
        s.Title = "CHECKPOINT 17";
        s.Subtitle = "The last line between the zone and the wild";
        s.TechBadge = "PBR CONCRETE  //  DYNAMIC FLOODLIGHTS  //  SOFT SHADOWS";
        s.Duration = 4.5f;
        s.StartPos = {-7.6f, 2.6f, 2.2f};
        s.EndPos = {-1.2f, 2.3f, -4.0f};
        s.StartYaw = -68.0f; s.EndYaw = -88.0f;
        s.StartPitch = -5.5f; s.EndPitch = -2.5f;
        s.StartTimeOfDay = 15.32f; s.EndTimeOfDay = 15.38f;
        s.FogDensity = 0.17f;
        m_Shots.push_back(s);
    }

    // 3. Nature reclaims a rusted car and a dead tenement
    {
        CinematicShot s;
        s.Chapter = "CHAPTER II";
        s.Title = "NATURE RECLAIMS";
        s.Subtitle = "Roots push through asphalt; moss takes what winter left";
        s.TechBadge = "PHOTOGRAMMETRY FLORA  //  BRICK NORMALS  //  ACES FILMIC";
        s.Duration = 4.5f;
        s.StartPos = {-6.2f, 3.3f, -10.5f};
        s.EndPos = {-1.4f, 1.85f, -17.5f};
        s.StartYaw = -62.0f; s.EndYaw = -94.0f;
        s.StartPitch = -8.0f; s.EndPitch = -4.0f;
        s.StartTimeOfDay = 15.38f; s.EndTimeOfDay = 15.44f;
        s.FogDensity = 0.18f;
        m_Shots.push_back(s);
    }

    // 4. The street of silence: tracking past abandoned vehicles
    {
        CinematicShot s;
        s.Chapter = "CHAPTER III";
        s.Title = "THE STREET OF SILENCE";
        s.Subtitle = "Every rusted frame was someone's escape";
        s.TechBadge = "WATER REFLECTIONS  //  SSAO  //  60 FPS";
        s.Duration = 4.5f;
        s.StartPos = {6.8f, 2.4f, -21.0f};
        s.EndPos = {4.2f, 1.9f, -33.0f};
        s.StartYaw = -106.0f; s.EndYaw = -82.0f;
        s.StartPitch = -4.0f; s.EndPitch = -2.0f;
        s.StartTimeOfDay = 15.44f; s.EndTimeOfDay = 15.50f;
        s.FogDensity = 0.19f;
        m_Shots.push_back(s);
    }

    // 5. Beneath the collapsed overpass
    {
        CinematicShot s;
        s.Chapter = "CHAPTER IV";
        s.Title = "BENEATH THE OVERPASS";
        s.Subtitle = "The concrete shadow remembers the evacuation";
        s.TechBadge = "LOCAL POINT LIGHTS  //  SHADOW CASCADES  //  WET PAVEMENT";
        s.Duration = 4.5f;
        s.StartPos = {-7.2f, 2.2f, -33.0f};
        s.EndPos = {2.4f, 2.0f, -40.5f};
        s.StartYaw = -72.0f; s.EndYaw = -92.0f;
        s.StartPitch = -1.0f; s.EndPitch = 0.0f;
        s.StartTimeOfDay = 15.50f; s.EndTimeOfDay = 15.56f;
        s.FogDensity = 0.19f;
        m_Shots.push_back(s);
    }

    // 6. Clicker territory: push toward the infected
    {
        CinematicShot s;
        s.Chapter = "CHAPTER V";
        s.Title = "CLICKER TERRITORY";
        s.Subtitle = "Don't breathe. Don't step. Don't be heard";
        s.TechBadge = "MOCAP INFECTED  //  ACOUSTIC AI  //  LISTEN MODE";
        s.Duration = 4.5f;
        s.StartPos = {1.6f, 3.2f, -43.5f};
        s.EndPos = {-1.2f, 1.85f, -50.5f};
        s.StartYaw = -95.0f; s.EndYaw = -85.0f;
        s.StartPitch = -7.0f; s.EndPitch = -3.0f;
        s.StartTimeOfDay = 15.56f; s.EndTimeOfDay = 15.62f;
        s.FogDensity = 0.20f;
        m_Shots.push_back(s);
    }

    // 7. The subway breath
    {
        CinematicShot s;
        s.Chapter = "CHAPTER VI";
        s.Title = "THE SUBWAY BREATH";
        s.Subtitle = "Something down in the stairwell is still clicking";
        s.TechBadge = "ATMOSPHERIC HAZE  //  EMISSIVE SIGNAGE  //  PBR STONE";
        s.Duration = 4.5f;
        s.StartPos = {-5.8f, 2.5f, -49.5f};
        s.EndPos = {-9.4f, 1.9f, -53.2f};
        s.StartYaw = -114.0f; s.EndYaw = -138.0f;
        s.StartPitch = -5.0f; s.EndPitch = -2.0f;
        s.StartTimeOfDay = 15.62f; s.EndTimeOfDay = 15.68f;
        s.FogDensity = 0.20f;
        m_Shots.push_back(s);
    }

    // 8. Scavenger's camp
    {
        CinematicShot s;
        s.Chapter = "CHAPTER VII";
        s.Title = "SCAVENGER'S CAMP";
        s.Subtitle = "A lantern, a chessboard, and one more night survived";
        s.TechBadge = "REAL-TIME CRAFTING  //  WARM PRACTICALS  //  PBR PROPS";
        s.Duration = 4.5f;
        s.StartPos = {-2.2f, 2.5f, -62.5f};
        s.EndPos = {-5.8f, 1.9f, -66.5f};
        s.StartYaw = -118.0f; s.EndYaw = -142.0f;
        s.StartPitch = -6.0f; s.EndPitch = -2.0f;
        s.StartTimeOfDay = 15.68f; s.EndTimeOfDay = 15.74f;
        s.FogDensity = 0.19f;
        m_Shots.push_back(s);
    }

    // 9. The north wall
    {
        CinematicShot s;
        s.Chapter = "CHAPTER VIII";
        s.Title = "THE NORTH WALL";
        s.Subtitle = "Beyond the barricade, the extraction road waits";
        s.TechBadge = "FIREFLY EMBLEM  //  WATCHTOWERS  //  GOLDEN DUSK";
        s.Duration = 4.5f;
        s.StartPos = {0.0f, 4.2f, -69.0f};
        s.EndPos = {0.0f, 6.2f, -77.5f};
        s.StartYaw = -90.0f; s.EndYaw = -90.0f;
        s.StartPitch = -2.0f; s.EndPitch = -6.0f;
        s.StartTimeOfDay = 15.74f; s.EndTimeOfDay = 15.80f;
        s.FogDensity = 0.19f;
        m_Shots.push_back(s);
    }

    // 10. Epilogue pullback
    {
        CinematicShot s;
        s.Chapter = "EPILOGUE";
        s.Title = "ASHES OF RUIN";
        s.Subtitle = "The quarantine zone is yours to cross";
        s.TechBadge = "HELA ENGINE  //  PLAYABLE VERTICAL SLICE  //  SECTOR 4";
        s.Duration = 5.0f;
        s.StartPos = {0.0f, 6.8f, -76.0f};
        s.EndPos = {0.0f, 11.5f, -52.0f};
        s.StartYaw = 90.0f; s.EndYaw = 90.0f;
        s.StartPitch = -5.0f; s.EndPitch = -9.0f;
        s.StartTimeOfDay = 15.80f; s.EndTimeOfDay = 15.65f;
        s.FogDensity = 0.19f;
        m_Shots.push_back(s);
    }
}

float CinematicSequencer::GetTotalDuration() const {
    float total = 0.0f;
    for (const auto& s : m_Shots) total += s.Duration;
    return total;
}

void CinematicSequencer::ResetCueFiredStates() noexcept {
    for (auto& cue : m_Cues) {
        cue.Fired = false;
    }
}

std::vector<std::string> CinematicSequencer::PollTriggeredEvents() {
    auto out = std::move(m_TriggeredEvents);
    m_TriggeredEvents.clear();
    return out;
}

void CinematicSequencer::SaveCameraSnapshot(const Camera3D& camera, Scene* scene) {
    m_SavedCameraPos = camera.GetPosition();
    m_SavedYaw = camera.GetYaw();
    m_SavedPitch = camera.GetPitch();
    m_SavedFlyMode = camera.IsFlyMode();
    m_SavedThirdPerson = camera.IsThirdPerson();
    m_HasSavedCameraState = true;
    m_HiddenPlayerID = 0;

    if (m_HidePlayerDuringCutscene && scene) {
        for (auto& ent : scene->GetEntities()) {
            if (IsPlayerEntity(ent) && ent.Tag.Active) {
                ent.Tag.Active = false;
                m_HiddenPlayerID = ent.ID;
                break;
            }
        }
    }
}

void CinematicSequencer::RestoreCameraSnapshot(Camera3D& camera, Scene* scene) {
    camera.SetCutsceneFovOverride(false);
    if (scene && m_HiddenPlayerID != 0) {
        if (auto* rec = scene->FindRecord(m_HiddenPlayerID)) {
            rec->Tag.Active = true;
        }
        m_HiddenPlayerID = 0;
    }
    if (!m_HasSavedCameraState) return;
    camera.SetFlyMode(m_SavedFlyMode);
    camera.SetThirdPerson(m_SavedThirdPerson);
    camera.SetPosition(m_SavedCameraPos);
    camera.SetRotation(m_SavedYaw, m_SavedPitch);
    m_HasSavedCameraState = false;
}

float CinematicSequencer::GetSequenceProgress() const noexcept {
    float total = GetTotalDuration();
    if (total <= 0.001f) return 1.0f;
    return std::clamp(m_SequenceTime / total, 0.0f, 1.0f);
}

static bool ParseVec3CSV(const std::string& val, Vec3& out) {
    std::string cleaned = val;
    for (char& c : cleaned) {
        if (c == ',') c = ' ';
    }
    std::istringstream ss(cleaned);
    return static_cast<bool>(ss >> out.x >> out.y >> out.z);
}

bool CinematicSequencer::LoadSequence(const std::string& filepath) {
    std::ifstream file(filepath);
    if (!file.is_open()) return false;

    m_Shots.clear();
    m_ActorTracks.clear();
    m_Cues.clear();
    m_StoryKind = StoryKind::Custom;
    m_SequenceTitle = std::filesystem::path(filepath).stem().string();
    m_Skippable = true;
    m_HidePlayerDuringCutscene = false;
    m_ShowDebugOverlay = false;
    m_OnCompleteEvent.clear();

    enum class Section { None, Sequence, Shot, ActorTrack, Cue };
    Section sec = Section::None;
    std::string line;
    CinematicShot currentShot;
    CutsceneActorTrack currentTrack;
    CutsceneCue currentCue;

    auto flushSection = [&]() {
        if (sec == Section::Shot) m_Shots.push_back(currentShot);
        else if (sec == Section::ActorTrack && !currentTrack.EntityName.empty()) m_ActorTracks.push_back(currentTrack);
        else if (sec == Section::Cue) m_Cues.push_back(currentCue);
    };

    while (std::getline(file, line)) {
        size_t first = line.find_first_not_of(" \t\r\n");
        if (first == std::string::npos || line[first] == '#' || line[first] == ';') continue;
        std::string trimmed = line.substr(first);
        trimmed.erase(trimmed.find_last_not_of(" \t\r\n") + 1);

        if (trimmed == "[SEQUENCE]") {
            flushSection();
            sec = Section::Sequence;
            continue;
        }
        if (trimmed == "[SHOT]") {
            flushSection();
            currentShot = CinematicShot();
            sec = Section::Shot;
            continue;
        }
        if (trimmed == "[ACTOR_TRACK]") {
            flushSection();
            currentTrack = CutsceneActorTrack();
            sec = Section::ActorTrack;
            continue;
        }
        if (trimmed == "[CUE]") {
            flushSection();
            currentCue = CutsceneCue();
            sec = Section::Cue;
            continue;
        }
        if (trimmed[0] == '[') {
            flushSection();
            sec = Section::None;
            continue;
        }

        size_t eq = trimmed.find('=');
        if (eq == std::string::npos) continue;
        std::string key = trimmed.substr(0, eq);
        std::string val = trimmed.substr(eq + 1);
        key.erase(key.find_last_not_of(" \t\r\n") + 1);
        val.erase(0, val.find_first_not_of(" \t\r\n"));
        val.erase(val.find_last_not_of(" \t\r\n") + 1);

        try {
            if (sec == Section::Sequence) {
                if (key == "Name") m_SequenceTitle = val;
                else if (key == "Skippable") m_Skippable = (val == "1" || val == "true" || val == "True");
                else if (key == "HidePlayer") m_HidePlayerDuringCutscene = (val == "1" || val == "true" || val == "True");
                else if (key == "ShowDebugHUD") m_ShowDebugOverlay = (val == "1" || val == "true" || val == "True");
                else if (key == "OnCompleteEvent") m_OnCompleteEvent = val;
                else if (key == "PlaybackMode") m_PlaybackMode = static_cast<CutscenePlaybackMode>(std::stoi(val));
            } else if (sec == Section::Shot) {
                if (key == "Chapter") currentShot.Chapter = val;
                else if (key == "Title") currentShot.Title = val;
                else if (key == "Subtitle") currentShot.Subtitle = val;
                else if (key == "TechBadge") currentShot.TechBadge = val;
                else if (key == "Duration") currentShot.Duration = std::max(0.05f, std::stof(val));
                else if (key == "StartPos") ParseVec3CSV(val, currentShot.StartPos);
                else if (key == "EndPos") ParseVec3CSV(val, currentShot.EndPos);
                else if (key == "StartYaw") currentShot.StartYaw = std::stof(val);
                else if (key == "EndYaw") currentShot.EndYaw = std::stof(val);
                else if (key == "StartPitch") currentShot.StartPitch = std::stof(val);
                else if (key == "EndPitch") currentShot.EndPitch = std::stof(val);
                else if (key == "StartTimeOfDay") currentShot.StartTimeOfDay = std::stof(val);
                else if (key == "EndTimeOfDay") currentShot.EndTimeOfDay = std::stof(val);
                else if (key == "FogDensity") currentShot.FogDensity = std::stof(val);
                else if (key == "StartFov") currentShot.StartFov = std::stof(val);
                else if (key == "EndFov") currentShot.EndFov = std::stof(val);
                else if (key == "CameraShake") currentShot.CameraShake = std::stof(val);
                else if (key == "FadeInDuration") currentShot.FadeInDuration = std::stof(val);
                else if (key == "FadeOutDuration") currentShot.FadeOutDuration = std::stof(val);
                else if (key == "LetterboxRatio") currentShot.LetterboxRatio = std::stof(val);
                else if (key == "Easing") currentShot.Easing = static_cast<CutsceneEasing>(std::stoi(val));
                else if (key == "LookAtTarget") currentShot.LookAtTarget = val;
                else if (key == "FadeColor") ParseVec3CSV(val, currentShot.FadeColor);
            } else if (sec == Section::ActorTrack) {
                if (key == "EntityName") currentTrack.EntityName = val;
                else if (key == "AnimClip") currentTrack.AnimClip = val;
                else if (key == "StartTime") currentTrack.StartTime = std::stof(val);
                else if (key == "EndTime") currentTrack.EndTime = std::stof(val);
                else if (key == "StartPos") ParseVec3CSV(val, currentTrack.StartPos);
                else if (key == "EndPos") ParseVec3CSV(val, currentTrack.EndPos);
                else if (key == "StartYaw") currentTrack.StartYaw = std::stof(val);
                else if (key == "EndYaw") currentTrack.EndYaw = std::stof(val);
                else if (key == "AnimatePosition") currentTrack.AnimatePosition = (val == "1" || val == "true");
                else if (key == "AnimateRotation") currentTrack.AnimateRotation = (val == "1" || val == "true");
                else if (key == "LoopAnim") currentTrack.LoopAnim = (val == "1" || val == "true");
            } else if (sec == Section::Cue) {
                if (key == "Time") currentCue.Time = std::max(0.0f, std::stof(val));
                else if (key == "Type") currentCue.Type = static_cast<CutsceneCueType>(std::stoi(val));
                else if (key == "Key") currentCue.Key = val;
                else if (key == "Text") currentCue.Text = val;
                else if (key == "Param") currentCue.Param = std::stof(val);
            }
        } catch (...) {}
    }
    flushSection();
    ResetCueFiredStates();
    return !m_Shots.empty();
}

bool CinematicSequencer::SaveSequence(const std::string& filepath, const std::string& name) const {
    std::filesystem::path p(filepath);
    if (p.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(p.parent_path(), ec);
    }
    std::ofstream out(filepath);
    if (!out.is_open()) return false;

    const std::string seqName = !name.empty() ? name : (!m_SequenceTitle.empty() ? m_SequenceTitle : p.stem().string());
    out << "[SEQUENCE]\n";
    out << "Version=2.0\n";
    out << "Name=" << seqName << "\n";
    out << "ShotCount=" << m_Shots.size() << "\n";
    out << "ActorTrackCount=" << m_ActorTracks.size() << "\n";
    out << "CueCount=" << m_Cues.size() << "\n";
    out << "Skippable=" << (m_Skippable ? 1 : 0) << "\n";
    out << "HidePlayer=" << (m_HidePlayerDuringCutscene ? 1 : 0) << "\n";
    out << "ShowDebugHUD=" << (m_ShowDebugOverlay ? 1 : 0) << "\n";
    out << "PlaybackMode=" << static_cast<int>(m_PlaybackMode) << "\n";
    if (!m_OnCompleteEvent.empty()) out << "OnCompleteEvent=" << m_OnCompleteEvent << "\n";
    out << "\n";

    for (const auto& s : m_Shots) {
        out << "[SHOT]\n";
        out << "Chapter=" << s.Chapter << "\n";
        out << "Title=" << s.Title << "\n";
        out << "Subtitle=" << s.Subtitle << "\n";
        out << "TechBadge=" << s.TechBadge << "\n";
        out << "Duration=" << s.Duration << "\n";
        out << "StartPos=" << s.StartPos.x << ", " << s.StartPos.y << ", " << s.StartPos.z << "\n";
        out << "EndPos=" << s.EndPos.x << ", " << s.EndPos.y << ", " << s.EndPos.z << "\n";
        out << "StartYaw=" << s.StartYaw << "\n";
        out << "EndYaw=" << s.EndYaw << "\n";
        out << "StartPitch=" << s.StartPitch << "\n";
        out << "EndPitch=" << s.EndPitch << "\n";
        out << "StartTimeOfDay=" << s.StartTimeOfDay << "\n";
        out << "EndTimeOfDay=" << s.EndTimeOfDay << "\n";
        out << "FogDensity=" << s.FogDensity << "\n";
        out << "StartFov=" << s.StartFov << "\n";
        out << "EndFov=" << s.EndFov << "\n";
        out << "CameraShake=" << s.CameraShake << "\n";
        out << "FadeInDuration=" << s.FadeInDuration << "\n";
        out << "FadeOutDuration=" << s.FadeOutDuration << "\n";
        out << "LetterboxRatio=" << s.LetterboxRatio << "\n";
        out << "Easing=" << static_cast<int>(s.Easing) << "\n";
        if (!s.LookAtTarget.empty()) out << "LookAtTarget=" << s.LookAtTarget << "\n";
        out << "FadeColor=" << s.FadeColor.x << ", " << s.FadeColor.y << ", " << s.FadeColor.z << "\n\n";
    }

    for (const auto& tr : m_ActorTracks) {
        out << "[ACTOR_TRACK]\n";
        out << "EntityName=" << tr.EntityName << "\n";
        out << "AnimClip=" << tr.AnimClip << "\n";
        out << "StartTime=" << tr.StartTime << "\n";
        out << "EndTime=" << tr.EndTime << "\n";
        out << "StartPos=" << tr.StartPos.x << ", " << tr.StartPos.y << ", " << tr.StartPos.z << "\n";
        out << "EndPos=" << tr.EndPos.x << ", " << tr.EndPos.y << ", " << tr.EndPos.z << "\n";
        out << "StartYaw=" << tr.StartYaw << "\n";
        out << "EndYaw=" << tr.EndYaw << "\n";
        out << "AnimatePosition=" << (tr.AnimatePosition ? 1 : 0) << "\n";
        out << "AnimateRotation=" << (tr.AnimateRotation ? 1 : 0) << "\n";
        out << "LoopAnim=" << (tr.LoopAnim ? 1 : 0) << "\n\n";
    }

    for (const auto& cue : m_Cues) {
        out << "[CUE]\n";
        out << "Time=" << cue.Time << "\n";
        out << "Type=" << static_cast<int>(cue.Type) << "\n";
        out << "Key=" << cue.Key << "\n";
        out << "Text=" << cue.Text << "\n";
        out << "Param=" << cue.Param << "\n\n";
    }
    return true;
}

bool CinematicSequencer::StartSequence(const std::string& filepath, Camera3D& camera, Renderer3D& renderer, Scene& scene) {
    const CutscenePlaybackMode mode = scene.IsPlaying()
        ? CutscenePlaybackMode::MidGameCutscene
        : CutscenePlaybackMode::IntroStory;
    return StartPlayCutscene(filepath, camera, renderer, scene, mode);
}

bool CinematicSequencer::StartPlayCutscene(const std::string& pathOrBuiltin, Camera3D& camera, Renderer3D& renderer, Scene& scene,
                                           CutscenePlaybackMode mode) {
    if (m_IsActive) {
        StopCutscene(camera, &scene, false);
    }

    std::string lower = pathOrBuiltin;
    for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

    if (lower == "aetherfall" || lower == "story") {
        InitStoryShots();
        m_ActorTracks.clear();
        m_Cues.clear();
        m_StoryKind = StoryKind::Aetherfall;
    } else if (lower == "ashes_of_ruin" || lower == "tlou" || lower == "the_last_of_us") {
        InitTLOUShots();
        m_ActorTracks.clear();
        m_Cues.clear();
        m_StoryKind = StoryKind::AshesOfRuin;
    } else if (lower == "serendib" || lower == "serendib_sanctuary") {
        InitSerendibShots();
        m_ActorTracks.clear();
        m_Cues.clear();
        m_StoryKind = StoryKind::Serendib;
    } else if (lower == "highlands" || lower == "forgotten_highlands") {
        InitHighlandsShots(&scene);
        m_ActorTracks.clear();
        m_Cues.clear();
        m_StoryKind = StoryKind::Highlands;
    } else if (lower == "demo" || lower == "tech_demo") {
        InitShots();
        m_ActorTracks.clear();
        m_Cues.clear();
        m_StoryKind = StoryKind::Aetherfall;
    } else {
        if (!LoadSequence(pathOrBuiltin)) return false;
        m_StoryKind = StoryKind::Custom;
    }

    m_PlaybackMode = mode;
    m_IsStoryMode = (mode != CutscenePlaybackMode::EditorPreview);
    m_GameplayHandoffPending = false;
    SaveCameraSnapshot(camera, &scene);

    camera.SetFlyMode(true);
    camera.SetThirdPerson(false);
    camera.SetCutsceneFovOverride(true, 50.0f);

    if (mode != CutscenePlaybackMode::MidGameCutscene) {
        if (scene.HasPlaySnapshot()) {
            scene.RestorePlaySnapshot();
        }
        scene.SavePlaySnapshot();
        scene.SetState(SceneState::Play);
    } else {
        scene.SetCursorVisible(false);
    }

    m_IsActive = true;
    m_IsPaused = false;
    m_SequenceTime = 0.0f;
    m_PrevSequenceTime = 0.0f;
    m_CurrentShotIndex = 0;
    m_CurrentFadeAlpha = 0.0f;
    m_FlashAlpha = 0.0f;
    m_ActiveCueSubtitle.clear();
    m_ActiveCueSubtitleTimer = 0.0f;
    ResetCueFiredStates();
    ApplyCurrentTime(camera, renderer, scene);
    EvaluateCues(-0.001f, 0.0001f, scene);
    return true;
}

void CinematicSequencer::StopCutscene(Camera3D& camera, Scene* scene, bool completed) {
    if (!m_IsActive) return;

    StopRecording();
    m_IsActive = false;
    m_IsPaused = false;
    m_IsStoryMode = false;
    m_GameplayHandoffPending = false;
    m_SequenceTime = 0.0f;
    m_PrevSequenceTime = 0.0f;
    m_CurrentFadeAlpha = 0.0f;
    m_FlashAlpha = 0.0f;
    m_ActiveCueSubtitle.clear();
    m_ActiveCueSubtitleTimer = 0.0f;

    RestoreCameraSnapshot(camera, scene);

    if (completed && !m_OnCompleteEvent.empty()) {
        m_TriggeredEvents.push_back(m_OnCompleteEvent);
        if (m_Scripts) {
            m_Scripts->InvokeCustomEvent(m_OnCompleteEvent);
        }
    }
}

void CinematicSequencer::StartDemo(Camera3D& camera, Renderer3D& renderer, Scene& scene) {
    if (m_IsActive) return;

    InitShots();
    m_ActorTracks.clear();
    m_Cues.clear();
    m_StoryKind = StoryKind::Aetherfall;
    m_PlaybackMode = CutscenePlaybackMode::EditorPreview;
    m_IsStoryMode = false;
    m_GameplayHandoffPending = false;

    // Save current camera transform
    SaveCameraSnapshot(camera, nullptr);

    // Ensure camera is in fly mode for unrestricted cinematic trajectories
    camera.SetFlyMode(true);
    camera.SetThirdPerson(false);
    camera.SetCutsceneFovOverride(true, 50.0f);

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

void CinematicSequencer::StartStory(Camera3D& camera, Renderer3D& renderer, Scene& scene) {
    if (m_IsActive) return;

    // Pick the story that matches the loaded world. Ashes of Ruin gets its
    // own dedicated ten-shot photoreal sequence and survival handoff.
    const std::string& scenePath = scene.GetCurrentScenePath();
    if (scenePath.find("serendib") != std::string::npos) {
        StartSerendibStory(camera, renderer, scene);
        return;
    }
    if (scenePath.find("forgotten_highlands") != std::string::npos ||
        scenePath.find("highlands") != std::string::npos) {
        StartHighlandsStory(camera, renderer, scene);
        return;
    }
    if (scene.GetGameplayMode() == GameplayMode::Survival ||
        scenePath.find("the_last_of_us") != std::string::npos ||
        scenePath.find("tlou") != std::string::npos) {
        StartTLOUStory(camera, renderer, scene);
        return;
    }

    InitStoryShots();
    m_ActorTracks.clear();
    m_Cues.clear();
    m_PlaybackMode = CutscenePlaybackMode::IntroStory;
    m_StoryKind = StoryKind::Aetherfall;
    m_IsStoryMode = true;
    m_GameplayHandoffPending = false;

    // Save the editor vantage point so ESC can abort the story cleanly.
    SaveCameraSnapshot(camera, nullptr);

    camera.SetFlyMode(true);
    camera.SetThirdPerson(false);
    camera.SetCutsceneFovOverride(true, 50.0f);

    // If the editor was mid-playtest, roll back to the pre-play snapshot before
    // replacing the world so a stale snapshot cannot resurrect the old level.
    if (scene.HasPlaySnapshot()) {
        scene.RestorePlaySnapshot();
    }

    if (scene.GetCurrentScenePath() != "assets/scenes/aetherfall_citadel.hela") {
        scene.CreateAetherfallCitadelScene();
    }
    scene.SetState(SceneState::Edit);      // Freeze gameplay systems during the film
    scene.SetCursorVisible(false);
    scene.SetNotification("", 0.0f);

    m_IsActive = true;
    m_IsPaused = false;
    m_SequenceTime = 0.0f;
    m_CurrentShotIndex = 0;

    std::cout << "[HELA STORY] Aetherfall Citadel cinematic started! Total Duration: "
              << GetTotalDuration() << "s (" << m_Shots.size() << " shots)" << std::endl;
}

void CinematicSequencer::StartTLOUStory(Camera3D& camera, Renderer3D& renderer, Scene& scene) {
    if (m_IsActive) return;

    InitTLOUShots();
    m_ActorTracks.clear();
    m_Cues.clear();
    m_PlaybackMode = CutscenePlaybackMode::IntroStory;
    m_StoryKind = StoryKind::TheLastOfUs;
    m_IsStoryMode = true;
    m_GameplayHandoffPending = false;

    // Save the editor vantage point so ESC can abort the film cleanly.
    SaveCameraSnapshot(camera, nullptr);

    camera.SetFlyMode(true);
    camera.SetThirdPerson(false);
    camera.SetCutsceneFovOverride(true, 50.0f);

    // Roll back any stale playtest snapshot before rebuilding the level.
    if (scene.HasPlaySnapshot()) {
        scene.RestorePlaySnapshot();
    }

    if (scene.GetCurrentScenePath() != "assets/scenes/the_last_of_us_qz.hela") {
        scene.CreateTheLastOfUsQZTemplate();
    }
    scene.SetState(SceneState::Edit);      // Freeze gameplay systems during the film
    scene.SetCursorVisible(false);
    scene.SetNotification("", 0.0f);
    scene.SetTimeOfDay(15.35f);
    scene.SetFogDensity(0.18f);
    scene.SetSunIntensity(1.48f);

    renderer.SetTimeOfDay(15.35f);
    renderer.SetAtmosphericFogDensity(0.18f);
    renderer.SetSunIntensityMultiplier(1.48f);
    renderer.SetLumenBounceIntensity(1.18f);
    renderer.SetLumenGroundBounce(0.95f);
    renderer.SetLumenWallBleed(0.75f);
    renderer.SetWetness(0.38f);

    m_IsActive = true;
    m_IsPaused = false;
    m_SequenceTime = 0.0f;
    m_CurrentShotIndex = 0;

    std::cout << "[HELA STORY] Ashes of Ruin: Overgrown Quarantine cinematic started! Total Duration: "
              << GetTotalDuration() << "s (" << m_Shots.size() << " shots)" << std::endl;
}

void CinematicSequencer::InitSerendibShots() {
    m_Shots.clear();
    m_SequenceTitle = "Serendib Sanctuary";
    CinematicShot s1;
    s1.Chapter = "PROLOGUE";
    s1.Title = "SERENDIB SANCTUARY";
    s1.Subtitle = "Deep within the emerald mist lies the forgotten hill shrine";
    s1.TechBadge = "ACES FILMIC  //  SSAO  //  POLY HAVEN 1K PBR";
    s1.Duration = 5.5f;
    s1.StartPos = {-3.8f, 3.6f, 22.8f}; s1.EndPos = {-0.8f, 2.7f, 16.6f};
    s1.StartYaw = -78.0f; s1.EndYaw = -88.0f; s1.StartPitch = -5.0f; s1.EndPitch = -3.0f;
    s1.StartTimeOfDay = 15.20f; s1.EndTimeOfDay = 15.28f; s1.FogDensity = 0.14f;
    s1.StartFov = 50.0f; s1.EndFov = 46.0f; s1.Easing = CutsceneEasing::EaseInOutCubic;
    m_Shots.push_back(s1);

    CinematicShot s2;
    s2.Chapter = "ACT I";
    s2.Title = "THE PILGRIM STEPS";
    s2.Subtitle = "Moss-covered flagstones carved centuries ago still catch the golden sun";
    s2.TechBadge = "CASCADED SHADOWS  //  MULTI-LAYER PBR TERRAIN";
    s2.Duration = 5.5f;
    s2.StartPos = {2.4f, 1.9f, 15.6f}; s2.EndPos = {0.6f, 2.1f, 9.6f};
    s2.StartYaw = -99.0f; s2.EndYaw = -92.0f; s2.StartPitch = -3.0f; s2.EndPitch = -2.0f;
    s2.StartTimeOfDay = 15.28f; s2.EndTimeOfDay = 15.34f; s2.FogDensity = 0.14f;
    s2.StartFov = 46.0f; s2.EndFov = 43.0f; s2.Easing = CutsceneEasing::EaseInOutCubic;
    m_Shots.push_back(s2);

    CinematicShot s3;
    s3.Chapter = "ACT II";
    s3.Title = "SANCTUM GATEWAY";
    s3.Subtitle = "Warm brass oil lanterns guard the ancient stone colonnade";
    s3.TechBadge = "DYNAMIC FLICKER LIGHTING  //  NORMAL MAPS";
    s3.Duration = 5.5f;
    s3.StartPos = {0.0f, 2.05f, 8.4f}; s3.EndPos = {0.0f, 2.15f, 2.4f};
    s3.StartYaw = -90.0f; s3.EndYaw = -90.0f; s3.StartPitch = -2.5f; s3.EndPitch = -4.0f;
    s3.StartTimeOfDay = 15.34f; s3.EndTimeOfDay = 15.38f; s3.FogDensity = 0.14f;
    s3.StartFov = 46.0f; s3.EndFov = 43.0f; s3.Easing = CutsceneEasing::EaseInOutCubic;
    m_Shots.push_back(s3);

    CinematicShot s4;
    s4.Chapter = "ACT III";
    s4.Title = "THE SERENDIB RELIC";
    s4.Subtitle = "Claim the sacred blade from the altar bathed in valley light";
    s4.TechBadge = "HELA STORY ENGINE  //  PLAYABLE 3D WORLD";
    s4.Duration = 5.5f;
    s4.StartPos = {-1.6f, 2.55f, 0.2f}; s4.EndPos = {0.0f, 2.5f, 11.2f};
    s4.StartYaw = -69.0f; s4.EndYaw = -90.0f; s4.StartPitch = -4.5f; s4.EndPitch = -4.5f;
    s4.StartTimeOfDay = 15.38f; s4.EndTimeOfDay = 15.32f; s4.FogDensity = 0.14f;
    s4.StartFov = 42.0f; s4.EndFov = 54.0f; s4.Easing = CutsceneEasing::EaseInOutCubic;
    m_Shots.push_back(s4);
}

void CinematicSequencer::StartSerendibStory(Camera3D& camera, Renderer3D& renderer, Scene& scene) {
    if (m_IsActive) return;

    if (!LoadSequence("assets/sequences/serendib_sanctuary.hela_seq")) {
        InitSerendibShots();
    }
    m_ActorTracks.clear();
    m_Cues.clear();
    m_PlaybackMode = CutscenePlaybackMode::IntroStory;
    m_StoryKind = StoryKind::Serendib;
    m_IsStoryMode = true;
    m_GameplayHandoffPending = false;

    SaveCameraSnapshot(camera, nullptr);
    camera.SetFlyMode(true);
    camera.SetThirdPerson(false);
    camera.SetCutsceneFovOverride(true, 50.0f);

    if (scene.HasPlaySnapshot()) {
        scene.RestorePlaySnapshot();
    }
    if (scene.GetCurrentScenePath() != "assets/scenes/serendib_sanctuary.hela") {
        scene.CreateSerendibSanctuaryScene();
    }
    scene.SetState(SceneState::Edit);
    scene.SetCursorVisible(false);
    scene.SetNotification("", 0.0f);
    scene.SetTimeOfDay(16.15f);
    scene.SetFogDensity(0.16f);
    scene.SetSunIntensity(1.38f);

    renderer.SetTimeOfDay(16.15f);
    renderer.SetAtmosphericFogDensity(0.16f);
    renderer.SetSunIntensityMultiplier(1.38f);

    m_IsActive = true;
    m_IsPaused = false;
    m_SequenceTime = 0.0f;
    m_CurrentShotIndex = 0;

    std::cout << "[HELA STORY] Serendib Sanctuary cinematic started! Total Duration: "
              << GetTotalDuration() << "s (" << m_Shots.size() << " shots)" << std::endl;
}

void CinematicSequencer::InitHighlandsShots(const Scene* scene) {
    m_Shots.clear();

    Vec3 lakeFocus = {0.0f, -0.32f, 1.5f};
    Vec3 campFocus = {-7.5f, 1.4f, 20.5f};
    Vec3 altarFocus = {2.0f, 2.7f, -26.0f};
    Vec3 playerFocus = {-3.5f, 1.2f, 25.5f};
    float goldenHour = 16.45f;
    float valleyMist = 0.22f;

    if (scene) {
        goldenHour = std::clamp(scene->GetTimeOfDay(), 15.8f, 17.3f);
        valleyMist = std::clamp(scene->GetFogDensity(), 0.14f, 0.30f);
        for (const auto& rec : scene->GetEntities()) {
            if (rec.Tag.Tag == "Highlands_LakeFocus") {
                lakeFocus = rec.Transform.Position;
            } else if (rec.Tag.Tag == "Highlands_CampFocus") {
                campFocus = rec.Transform.Position;
            } else if (rec.Tag.Tag == "Highlands_AltarFocus") {
                altarFocus = rec.Transform.Position;
            } else if (rec.IsPlayer || rec.Tag.Tag == "ThirdPersonPlayer") {
                playerFocus = rec.Transform.Position;
            }
        }
    }

    auto sampleTerrainY = [&](float wx, float wz, float fallback) -> float {
        if (!scene) return fallback;
        if (const Terrain* t = scene->GetTerrain()) {
            if (t->IsInitialized()) {
                return t->GetHeightAt(wx, wz);
            }
        }
        const TerrainSnapshot& snap = scene->GetTerrainSnapshot();
        if (snap.HasData && snap.Resolution >= 2 && snap.WorldSize > 1.0f &&
            snap.Heights.size() >= static_cast<size_t>(snap.Resolution * snap.Resolution)) {
            const float half = snap.WorldSize * 0.5f;
            const float u = std::clamp((wx + half) / snap.WorldSize, 0.0f, 1.0f) * static_cast<float>(snap.Resolution - 1);
            const float v = std::clamp((wz + half) / snap.WorldSize, 0.0f, 1.0f) * static_cast<float>(snap.Resolution - 1);
            const int x0 = std::clamp(static_cast<int>(std::floor(u)), 0, snap.Resolution - 2);
            const int z0 = std::clamp(static_cast<int>(std::floor(v)), 0, snap.Resolution - 2);
            const float fx = u - static_cast<float>(x0);
            const float fz = v - static_cast<float>(z0);
            const size_t r = static_cast<size_t>(snap.Resolution);
            const float h00 = snap.Heights[static_cast<size_t>(z0) * r + static_cast<size_t>(x0)];
            const float h10 = snap.Heights[static_cast<size_t>(z0) * r + static_cast<size_t>(x0 + 1)];
            const float h01 = snap.Heights[static_cast<size_t>(z0 + 1) * r + static_cast<size_t>(x0)];
            const float h11 = snap.Heights[static_cast<size_t>(z0 + 1) * r + static_cast<size_t>(x0 + 1)];
            const float hx0 = h00 + fx * (h10 - h00);
            const float hx1 = h01 + fx * (h11 - h01);
            return hx0 + fz * (hx1 - hx0);
        }
        return fallback;
    };

    auto clampCamPos = [&](const Vec3& p, float minClearance = 1.6f) -> Vec3 {
        float g = std::max(sampleTerrainY(p.x, p.z, p.y - minClearance), lakeFocus.y + 0.8f);
        return {p.x, std::max(p.y, g + minClearance), p.z};
    };

    auto computeLook = [](const Vec3& from, const Vec3& target, float& outYaw, float& outPitch) {
        const float dx = target.x - from.x;
        const float dy = target.y - from.y;
        const float dz = target.z - from.z;
        outYaw = std::atan2(dz, dx) * (180.0f / 3.14159265f);
        const float horiz = std::sqrt(dx * dx + dz * dz);
        outPitch = std::atan2(dy, std::max(horiz, 0.001f)) * (180.0f / 3.14159265f);
    };

    auto unwrapEndYaw = [](float startYaw, float& endYaw) {
        while (endYaw - startYaw > 180.0f) endYaw -= 360.0f;
        while (endYaw - startYaw < -180.0f) endYaw += 360.0f;
    };

    const float trailSide = (campFocus.x >= playerFocus.x) ? 1.0f : -1.0f;
    const Vec3 tarnTarget = {lakeFocus.x, lakeFocus.y + 1.0f, lakeFocus.z - 2.0f};

    // Shot 1: Sweeping Aerial Reveal over the Procedural Highland Basin & Tarn (4.5s)
    {
        CinematicShot s;
        s.Chapter = "PROLOGUE";
        s.Title = "THE FORGOTTEN HIGHLANDS";
        s.Subtitle = "Procedural Alpine Tarn, Wind-Swept Ridges & Moss-Carved Valley";
        s.TechBadge = "RANDOMIZED FBM TERRAIN  //  PBR NORMAL MAPS  //  GERSTNER WATER";
        s.Duration = 4.5f;
        s.StartPos = clampCamPos({playerFocus.x - trailSide * 8.5f, lakeFocus.y + 9.2f, playerFocus.z + 9.0f}, 2.2f);
        s.EndPos   = clampCamPos({lakeFocus.x - trailSide * 6.5f,  lakeFocus.y + 5.2f, lakeFocus.z + 14.5f}, 1.8f);
        computeLook(s.StartPos, {lakeFocus.x * 0.6f, altarFocus.y + 1.4f, lakeFocus.z - 8.0f}, s.StartYaw, s.StartPitch);
        computeLook(s.EndPos,   {lakeFocus.x * 0.4f, altarFocus.y + 2.2f, altarFocus.z * 0.55f}, s.EndYaw, s.EndPitch);
        unwrapEndYaw(s.StartYaw, s.EndYaw);
        s.StartTimeOfDay = goldenHour - 0.15f;
        s.EndTimeOfDay = goldenHour;
        s.FogDensity = valleyMist * 0.92f;
        m_Shots.push_back(s);
    }

    // Shot 2: Elevated Glide over the Tarn toward Pier, Boulder Coves & Ranger Camp (4.5s)
    {
        CinematicShot s;
        s.Chapter = "ACT I";
        s.Title = "WATERS OF THE TARN";
        s.Subtitle = "Lantern-lit timber pier, granite coves & Ranger Kaelen's campfire outlook";
        s.TechBadge = "MULTI-OCTAVE GERSTNER WAVES  //  SCREEN-SPACE REFLECTIONS";
        s.Duration = 4.5f;
        s.StartPos = clampCamPos({lakeFocus.x - trailSide * 7.5f, lakeFocus.y + 4.8f, lakeFocus.z - 5.2f}, 2.0f);
        s.EndPos   = clampCamPos({lakeFocus.x - trailSide * 2.2f, lakeFocus.y + 3.6f, lakeFocus.z + 3.8f}, 2.0f);
        computeLook(s.StartPos, {lakeFocus.x + trailSide * 3.8f, lakeFocus.y + 0.4f, lakeFocus.z + 9.2f}, s.StartYaw, s.StartPitch);
        computeLook(s.EndPos,   {campFocus.x - trailSide * 0.6f, campFocus.y + 0.8f, campFocus.z - 1.8f}, s.EndYaw, s.EndPitch);
        unwrapEndYaw(s.StartYaw, s.EndYaw);
        s.StartTimeOfDay = goldenHour;
        s.EndTimeOfDay = goldenHour + 0.10f;
        s.FogDensity = valleyMist;
        m_Shots.push_back(s);
    }

    // Shot 3: Northern Ruin Overlook & Warden's Altar (4.5s)
    {
        CinematicShot s;
        s.Chapter = "ACT II";
        s.Title = "THE WARDEN'S COLONNADE";
        s.Subtitle = "Weathered stone colonnade & the ancient Warden's Blade overlooking the valley";
        s.TechBadge = "POLY HAVEN 1K PBR  //  REAL-TIME SSAO  //  VOLUMETRIC GOD RAYS";
        s.Duration = 4.5f;
        s.StartPos = clampCamPos({altarFocus.x - trailSide * 1.9f, altarFocus.y + 2.3f, altarFocus.z + 7.6f}, 1.6f);
        s.EndPos   = clampCamPos({altarFocus.x + trailSide * 1.8f, altarFocus.y + 2.0f, altarFocus.z + 5.4f}, 1.6f);
        computeLook(s.StartPos, {altarFocus.x, altarFocus.y + 1.0f, altarFocus.z}, s.StartYaw, s.StartPitch);
        computeLook(s.EndPos,   {altarFocus.x, altarFocus.y + 0.9f, altarFocus.z}, s.EndYaw, s.EndPitch);
        unwrapEndYaw(s.StartYaw, s.EndYaw);
        s.StartTimeOfDay = goldenHour + 0.10f;
        s.EndTimeOfDay = goldenHour + 0.18f;
        s.FogDensity = valleyMist * 1.04f;
        m_Shots.push_back(s);
    }

    // Shot 4: Swoop Back Behind Trailhead Explorer Overlook for Seamless Gameplay Handoff (4.5s)
    {
        CinematicShot s;
        s.Chapter = "EXPLORE";
        s.Title = "THE TRAIL AHEAD";
        s.Subtitle = "Step into the highlands - speak with Ranger Kaelen & ascend to the ruins";
        s.TechBadge = "GPU INSTANCED FOLIAGE  //  JOLT HEIGHTFIELD PHYSICS";
        s.Duration = 4.5f;
        const Vec3 handoffCam = clampCamPos({playerFocus.x, playerFocus.y + 2.25f, playerFocus.z + 3.8f}, 1.6f);
        s.StartPos = clampCamPos({playerFocus.x - trailSide * 6.5f, playerFocus.y + 6.2f, playerFocus.z + 9.5f}, 2.0f);
        s.EndPos   = handoffCam;
        computeLook(s.StartPos, {lakeFocus.x, lakeFocus.y + 1.0f, lakeFocus.z}, s.StartYaw, s.StartPitch);
        computeLook(s.EndPos,   {lakeFocus.x, lakeFocus.y + 1.4f, lakeFocus.z - 6.0f}, s.EndYaw, s.EndPitch);
        unwrapEndYaw(s.StartYaw, s.EndYaw);
        s.StartTimeOfDay = goldenHour + 0.18f;
        s.EndTimeOfDay = goldenHour;
        s.FogDensity = valleyMist;
        m_Shots.push_back(s);
    }
}

void CinematicSequencer::StartHighlandsStory(Camera3D& camera, Renderer3D& renderer, Scene& scene) {
    if (m_IsActive) {
        StopCutscene(camera, &scene, false);
    }

    InitHighlandsShots(&scene);
    m_ActorTracks.clear();
    m_Cues.clear();
    m_PlaybackMode = CutscenePlaybackMode::IntroStory;
    m_IsStoryMode = true;
    m_StoryKind = StoryKind::Highlands;
    m_GameplayHandoffPending = false;
    m_HiddenPlayerID = 0;

    for (const auto& rec : scene.GetEntities()) {
        if (rec.IsPlayer || rec.Tag.Tag == "ThirdPersonPlayer") {
            if (auto* mutableRec = scene.FindRecord(rec.ID)) {
                mutableRec->Tag.Active = false;
                m_HiddenPlayerID = rec.ID;
            }
            break;
        }
    }

    SaveCameraSnapshot(camera, nullptr);
    camera.SetThirdPerson(false);
    camera.SetFlyMode(true);
    camera.SetCutsceneFovOverride(true, 46.0f);

    if (RogueGuardian* guardian = renderer.GetRogueGuardian()) {
        guardian->SetEnabled(false);
    }

    const float goldenHour = std::clamp(scene.GetTimeOfDay(), 15.8f, 17.3f);
    const float valleyMist = std::clamp(scene.GetFogDensity(), 0.14f, 0.30f);

    scene.SetState(SceneState::Play);
    scene.SetWeaponsEnabled(false);
    scene.SetHUDCanvasEnabled(false);
    scene.SetCursorVisible(false);
    scene.SetTimeOfDay(goldenHour);
    scene.SetFogDensity(valleyMist);
    scene.SetSunIntensity(1.42f);

    renderer.SetTimeOfDay(goldenHour);
    renderer.SetAtmosphericFogDensity(valleyMist);
    renderer.SetSunIntensityMultiplier(1.42f);
    renderer.SetFogHeightFalloff(0.085f);
    renderer.SetFogBaseHeight(-0.6f);
    renderer.SetVolumetricRayIntensity(0.022f);
    renderer.SetGodRayMieG(0.78f);
    renderer.SetGodRayMaxDistance(52.0f);
    renderer.SetLumenBounceIntensity(0.86f);
    renderer.SetLumenGroundBounce(0.68f);
    renderer.SetWindSpeed(1.20f);

    m_IsActive = true;
    m_IsPaused = false;
    m_SequenceTime = 0.0f;
    m_PrevSequenceTime = 0.0f;
    m_CurrentShotIndex = 0;
    m_CurrentFadeAlpha = 0.0f;
    m_FlashAlpha = 0.0f;
    m_ActiveCueSubtitle.clear();
    m_ActiveCueSubtitleTimer = 0.0f;
    ResetCueFiredStates();
    ApplyCurrentTime(camera, renderer, scene);

    std::cout << "[HELA STORY] Forgotten Highlands cinematic started! Total Duration: "
              << GetTotalDuration() << "s (" << m_Shots.size() << " shots)" << std::endl;
}

void CinematicSequencer::EnterGameplay(Camera3D& camera, Renderer3D& renderer, Scene& scene) {
    m_GameplayHandoffPending = true;

    camera.SetCutsceneFovOverride(false);
    if (m_HiddenPlayerID != 0) {
        if (auto* rec = scene.FindRecord(m_HiddenPlayerID)) rec->Tag.Active = true;
        m_HiddenPlayerID = 0;
    }

    // Custom user-authored .hela_seq intro cutscene: cleanly hand off back to
    // the user's own scene & camera without injecting built-in Aetherfall demo state.
    if (m_StoryKind == StoryKind::Custom) {
        RestoreCameraSnapshot(camera, &scene);
        camera.SetFlyMode(false);
        scene.SetState(SceneState::Play);
        scene.SetCursorVisible(false);
        if (!m_OnCompleteEvent.empty()) {
            m_TriggeredEvents.push_back(m_OnCompleteEvent);
            if (m_Scripts) {
                m_Scripts->InvokeCustomEvent(m_OnCompleteEvent);
            }
        }
        std::cout << "[HELA CUTSCENE] Custom sequence '" << m_SequenceTitle
                  << "' complete. Handing off to gameplay." << std::endl;
        return;
    }

    if (m_StoryKind == StoryKind::Highlands) {
        Vec3 playerPos = {-3.5f, 1.2f, 25.5f};
        Vec3 lakeFocus = {0.0f, -0.32f, 1.5f};
        for (const auto& rec : scene.GetEntities()) {
            if (rec.IsPlayer || rec.Tag.Tag == "ThirdPersonPlayer") {
                playerPos = rec.Transform.Position;
            } else if (rec.Tag.Tag == "Highlands_LakeFocus") {
                lakeFocus = rec.Transform.Position;
            }
        }
        if (const Terrain* t = renderer.GetTerrain()) {
            if (t->IsInitialized()) {
                playerPos.y = t->GetHeightAt(playerPos.x, playerPos.z) + 0.04f;
            }
        }
        const float dx = lakeFocus.x - playerPos.x;
        const float dz = lakeFocus.z - playerPos.z;
        const float yawRad = std::atan2(dz, dx);
        const float yawDeg = yawRad * (180.0f / 3.14159265f);
        const Vec3 camBehind = {
            playerPos.x - std::cos(yawRad) * 3.8f,
            playerPos.y + 2.15f,
            playerPos.z - std::sin(yawRad) * 3.8f
        };

        camera.SetFlyMode(false);
        camera.SetThirdPerson(true);
        camera.SetPlayerFeetPosition(playerPos);
        camera.SetRotation(yawDeg, -9.0f);
        camera.SetPosition(camBehind);

        const float goldenHour = std::clamp(scene.GetTimeOfDay(), 15.8f, 17.3f);
        const float valleyMist = std::clamp(scene.GetFogDensity(), 0.14f, 0.30f);

        scene.SetState(SceneState::Play);
        scene.SetWeaponsEnabled(false);
        scene.SetHUDCanvasEnabled(false);
        scene.SetCursorVisible(false);
        scene.SetExcaliburEmpowered(false);
        scene.SetTimeOfDay(goldenHour);
        scene.SetFogDensity(valleyMist);
        scene.SetSunIntensity(1.42f);
        scene.SetObjective("OBJECTIVE  //  Speak with Ranger Kaelen [E] & ascend to the Northern Ruins for the Warden's Blade");
        scene.SetNotification("THE FORGOTTEN HIGHLANDS // Explore the randomized basin, speak with Kaelen [E], or climb to the colonnade.", 8.0f);

        renderer.SetTimeOfDay(goldenHour);
        renderer.SetAtmosphericFogDensity(valleyMist);
        renderer.SetSunIntensityMultiplier(1.42f);
        renderer.SetVolumetricRayIntensity(0.020f);
        renderer.SetLumenBounceIntensity(0.86f);
        renderer.SetWindSpeed(1.20f);

        if (RogueGuardian* guardian = renderer.GetRogueGuardian()) {
            guardian->SetEnabled(false);
        }
        std::cout << "[HELA STORY] Forgotten Highlands handoff complete. Third-person exploration active." << std::endl;
        return;
    }

    if (m_StoryKind == StoryKind::Serendib) {
        camera.SetFlyMode(false);
        camera.SetThirdPerson(true);
        camera.SetPlayerFeetPosition({0.0f, 0.02f, 18.2f});
        camera.SetRotation(-90.0f, -8.0f);
        camera.SetPosition({0.0f, 2.0f, 21.8f});

        scene.SetState(SceneState::Play);
        scene.SetWeaponsEnabled(false);
        scene.SetHUDCanvasEnabled(false);
        scene.SetCursorVisible(false);
        scene.SetExcaliburEmpowered(false);
        scene.SetTimeOfDay(16.15f);
        scene.SetFogDensity(0.16f);
        scene.SetSunIntensity(1.38f);
        scene.SetObjective("OBJECTIVE  //  Speak with Keeper Dhammika & claim the Serendib Blade");
        scene.SetNotification("SERENDIB SANCTUARY // Explore the stone steps, speak to the Keeper [E], or claim the blade.", 7.0f);

        renderer.SetTimeOfDay(16.15f);
        renderer.SetAtmosphericFogDensity(0.16f);
        renderer.SetSunIntensityMultiplier(1.38f);

        if (RogueGuardian* guardian = renderer.GetRogueGuardian()) {
            guardian->SetEnabled(false);
        }
        std::cout << "[HELA STORY] Serendib Sanctuary handoff complete. Third-person exploration active." << std::endl;
        return;
    }

    // -------------------------------------------------------------------------
    // ASHES OF RUIN: drop the player into the QZ in third person with the
    // survival layer fully reset (infected, pickups, crew, inventory).
    // -------------------------------------------------------------------------
    if (m_StoryKind == StoryKind::TheLastOfUs) {
        camera.SetFlyMode(false);
        camera.SetThirdPerson(true);
        const float spawnY = renderer.GetTerrain() ? (renderer.GetTerrain()->GetHeightAt(0.0f, 11.0f) + 0.04f) : -0.38f;
        camera.SetPlayerFeetPosition({0.0f, spawnY, 11.0f});
        camera.SetRotation(-90.0f, -8.0f);
        camera.SetPosition({0.0f, spawnY + 1.9f, 14.2f});

        scene.SetState(SceneState::Play);
        scene.SetWeaponsEnabled(true);
        scene.SetCursorVisible(false);
        scene.SetExcaliburEmpowered(false);
        scene.SetTimeOfDay(15.65f);
        scene.SetFogDensity(0.19f);
        scene.SetSunIntensity(1.48f);
        scene.SetObjective("OBJECTIVE  //  Open the Checkpoint Gate [E]. Stay low [C], listen [X], cross to North Camp.");
        scene.SetNotification("ASHES OF RUIN // [WASD] Move  [C] Crouch  [X] Listen  [B] Craft  [E] Interact/Takedown  [G] Throw", 8.0f);

        renderer.SetTimeOfDay(15.65f);
        renderer.SetAtmosphericFogDensity(0.19f);
        renderer.SetSunIntensityMultiplier(1.48f);
        renderer.SetLumenBounceIntensity(1.18f);
        renderer.SetLumenGroundBounce(0.95f);
        renderer.SetLumenWallBleed(0.75f);
        renderer.SetWetness(0.38f);
        if (renderer.GetPostProcessing()) {
            PostProcessSettings& ps = renderer.GetPostProcessing()->GetSettings();
            ps.EnableDOF = true;
            ps.DOFFocusDistance = 42.0f;
            ps.DOFFocalRange = 36.0f;
            ps.DOFMaxBlur = 1.0f;
        }

        if (SurvivalSystem* survival = renderer.GetSurvivalSystem()) {
            survival->ResetGame(&camera, renderer.GetCombatSystem());
        }

        std::cout << "[HELA STORY] Cinematic complete. Handoff to third-person survival in the overgrown QZ." << std::endl;
        return;
    }

    // Hand the player the citadel from the shoreline spawn.
    camera.SetFlyMode(false);
    camera.SetThirdPerson(true);
    camera.SetPlayerFeetPosition({0.0f, 0.0f, 30.0f});
    camera.SetRotation(-90.0f, -8.0f);
    camera.SetPosition({0.0f, 1.9f, 33.2f});

    scene.SetState(SceneState::Play);
    scene.SetWeaponsEnabled(true);
    scene.SetCursorVisible(false);
    scene.SetExcaliburEmpowered(false);
    scene.SetTimeOfDay(17.72f);
    scene.SetFogDensity(0.045f);
    scene.SetSunIntensity(1.20f);
    scene.SetObjective("OBJECTIVE 1  //  Claim the Aetherblade at the courtyard altar");
    scene.SetNotification("AETHERFALL CITADEL // Walk north, claim the Aetherblade, and face the Rogue Guardian.", 7.0f);

    renderer.SetTimeOfDay(17.72f);
    renderer.SetAtmosphericFogDensity(0.045f);
    renderer.SetSunIntensityMultiplier(1.20f);
    renderer.SetVolumetricRayIntensity(0.018f);
    renderer.SetLumenBounceIntensity(0.88f);

    if (RogueGuardian* guardian = renderer.GetRogueGuardian()) {
        guardian->SetEnabled(true);
        guardian->Reset();
    }

    std::cout << "[HELA STORY] Cinematic complete. Handoff to third-person gameplay at the shoreline." << std::endl;
}


void CinematicSequencer::StopDemo(Camera3D& camera) {
    StopCutscene(camera, nullptr, false);
}

void CinematicSequencer::EvaluateActorTracks(Scene& scene) {
    for (const auto& track : m_ActorTracks) {
        if (track.EntityName.empty()) continue;
        const float span = track.EndTime - track.StartTime;
        if (span <= 0.0001f) continue;
        if (m_SequenceTime < track.StartTime && !track.AnimatePosition && !track.AnimateRotation) continue;

        const float rawT = (m_SequenceTime - track.StartTime) / span;
        const float t = std::clamp(rawT, 0.0f, 1.0f);
        const float smoothT = t * t * (3.0f - 2.0f * t);

        for (auto& ent : scene.GetEntities()) {
            if (!ent.Tag.Active || ent.Tag.Tag != track.EntityName) continue;
            if (track.AnimatePosition) {
                ent.Transform.Position = Vec3::Lerp(track.StartPos, track.EndPos, smoothT);
            }
            if (track.AnimateRotation) {
                ent.Transform.Rotation.y = track.StartYaw + (track.EndYaw - track.StartYaw) * smoothT;
            }
            if (!track.AnimClip.empty() && ent.HasSkeletalMesh) {
                ent.SkeletalMesh.IsPlaying = (m_SequenceTime >= track.StartTime && m_SequenceTime <= track.EndTime);
                ent.SkeletalMesh.Loop = track.LoopAnim;
                ent.SkeletalMesh.ActiveClipName = track.AnimClip;
                if (track.AnimClip == "run") ent.SkeletalMesh.PlaybackSpeed = 1.35f;
                else if (track.AnimClip == "walk") ent.SkeletalMesh.PlaybackSpeed = 1.0f;
                else if (track.AnimClip == "crouch") ent.SkeletalMesh.PlaybackSpeed = 0.65f;
                else ent.SkeletalMesh.PlaybackSpeed = 1.0f;
            }
        }
    }
}

void CinematicSequencer::TriggerCue(CutsceneCue& cue, Scene& scene) {
    cue.Fired = true;
    switch (cue.Type) {
        case CutsceneCueType::Notification:
            if (!cue.Text.empty()) scene.SetNotification(cue.Text, std::max(cue.Param, 2.0f));
            break;
        case CutsceneCueType::Objective:
            if (!cue.Text.empty()) scene.SetObjective(cue.Text);
            break;
        case CutsceneCueType::AudioSFX:
            if (m_Audio && !cue.Key.empty()) m_Audio->PlaySoundFile(cue.Key, std::clamp(cue.Param, 0.0f, 2.0f));
            break;
        case CutsceneCueType::Music:
            if (m_Audio && !cue.Key.empty()) m_Audio->PlayMusicFile(cue.Key, std::clamp(cue.Param, 0.0f, 2.0f), true);
            break;
        case CutsceneCueType::Dialogue:
            if (m_Dialogue && !cue.Key.empty()) m_Dialogue->StartDialogue(cue.Key, cue.Text);
            break;
        case CutsceneCueType::LuaEvent:
            if (!cue.Key.empty()) {
                m_TriggeredEvents.push_back(cue.Key);
                if (m_Scripts) m_Scripts->InvokeCustomEvent(cue.Key);
            }
            break;
        case CutsceneCueType::Subtitle:
            m_ActiveCueSpeaker = cue.Key;
            m_ActiveCueSubtitle = cue.Text;
            m_ActiveCueSubtitleTimer = std::max(cue.Param, 2.5f);
            break;
        case CutsceneCueType::FadeFlash:
            m_FlashAlpha = std::clamp(cue.Param, 0.1f, 1.0f);
            m_FlashColor = {1.0f, 0.96f, 0.88f};
            break;
    }
}

void CinematicSequencer::EvaluateCues(float prevTime, float curTime, Scene& scene) {
    for (auto& cue : m_Cues) {
        if (!cue.Fired && cue.Time >= prevTime && cue.Time <= curTime) {
            TriggerCue(cue, scene);
        }
    }
}

void CinematicSequencer::ToggleDemo(Camera3D& camera, Renderer3D& renderer, Scene& scene) {
    if (m_IsActive) {
        StopDemo(camera);
    } else {
        StartDemo(camera, renderer, scene);
    }
}

void CinematicSequencer::ToggleStory(Camera3D& camera, Renderer3D& renderer, Scene& scene) {
    if (m_IsActive) {
        StopDemo(camera);
    } else {
        StartStory(camera, renderer, scene);
    }
}

void CinematicSequencer::NextShot() {
    if (!m_IsActive || m_Shots.empty()) return;

    float accTime = 0.0f;
    for (int i = 0; i <= m_CurrentShotIndex; ++i) {
        accTime += m_Shots[i].Duration;
    }
    if (accTime >= GetTotalDuration() && m_PlaybackMode == CutscenePlaybackMode::MidGameCutscene) {
        m_SequenceTime = GetTotalDuration();
        return;
    }
    m_SequenceTime = accTime;
    if (m_SequenceTime >= GetTotalDuration()) {
        m_SequenceTime = 0.0f;
        ResetCueFiredStates();
    }
}

void CinematicSequencer::RestartDemo() {
    m_SequenceTime = 0.0f;
    m_PrevSequenceTime = 0.0f;
    m_CurrentShotIndex = 0;
    ResetCueFiredStates();
}

void CinematicSequencer::RemoveShot(size_t index) {
    if (index < m_Shots.size()) {
        m_Shots.erase(m_Shots.begin() + index);
        if (m_CurrentShotIndex >= static_cast<int>(m_Shots.size())) {
            m_CurrentShotIndex = std::max(0, static_cast<int>(m_Shots.size()) - 1);
        }
    }
}

void CinematicSequencer::MoveShot(size_t fromIndex, size_t toIndex) {
    if (fromIndex < m_Shots.size() && toIndex < m_Shots.size() && fromIndex != toIndex) {
        auto shot = m_Shots[fromIndex];
        m_Shots.erase(m_Shots.begin() + fromIndex);
        m_Shots.insert(m_Shots.begin() + toIndex, shot);
    }
}

void CinematicSequencer::ApplyCurrentTime(Camera3D& camera, Renderer3D& renderer, Scene& scene) {
    if (m_Shots.empty()) return;

    float accTime = 0.0f;
    int shotIndex = 0;
    float timeInShot = m_SequenceTime;

    for (size_t i = 0; i < m_Shots.size(); ++i) {
        if (m_SequenceTime < accTime + m_Shots[i].Duration || i + 1 == m_Shots.size()) {
            shotIndex = static_cast<int>(i);
            timeInShot = m_SequenceTime - accTime;
            break;
        }
        accTime += m_Shots[i].Duration;
    }

    m_CurrentShotIndex = shotIndex;
    const auto& shot = m_Shots[shotIndex];

    float t = shot.Duration > 0.001f ? std::clamp(timeInShot / shot.Duration, 0.0f, 1.0f) : 0.0f;
    float smoothT = t * t * (3.0f - 2.0f * t);
    switch (shot.Easing) {
        case CutsceneEasing::Linear: smoothT = t; break;
        case CutsceneEasing::SmoothStep: smoothT = t * t * (3.0f - 2.0f * t); break;
        case CutsceneEasing::EaseInOutCubic:
            smoothT = (t < 0.5f) ? (4.0f * t * t * t) : (1.0f - std::pow(-2.0f * t + 2.0f, 3.0f) * 0.5f);
            break;
        case CutsceneEasing::Cut: smoothT = 0.0f; break;
    }

    Vec3 curPos = Vec3::Lerp(shot.StartPos, shot.EndPos, smoothT);
    if (shot.CameraShake > 0.001f) {
        const float freq = 10.5f;
        curPos.x += std::sin(m_SequenceTime * freq) * 0.06f * shot.CameraShake;
        curPos.y += std::cos(m_SequenceTime * freq * 1.37f) * 0.045f * shot.CameraShake;
        curPos.z += std::sin(m_SequenceTime * freq * 0.83f + 1.2f) * 0.05f * shot.CameraShake;
    }

    float curYaw = shot.StartYaw + (shot.EndYaw - shot.StartYaw) * smoothT;
    float curPitch = shot.StartPitch + (shot.EndPitch - shot.StartPitch) * smoothT;
    if (!shot.LookAtTarget.empty()) {
        for (const auto& rec : scene.GetEntities()) {
            if (!rec.Tag.Active) continue;
            if (rec.Tag.Tag == shot.LookAtTarget) {
                Vec3 tgt = scene.GetWorldPosition(rec.ID);
                tgt.y += 1.35f;
                Vec3 dir = (tgt - curPos).Normalized();
                curYaw = std::atan2(dir.z, dir.x) * (180.0f / 3.14159265f);
                curPitch = std::clamp(std::asin(std::clamp(dir.y, -0.98f, 0.98f)) * (180.0f / 3.14159265f), -85.0f, 85.0f);

                // UE5 Cine Camera Autofocus: Dynamically tune Circle-of-Confusion Bokeh DoF onto target actor
                if (renderer.GetPostProcessing()) {
                    float distToTarget = (tgt - curPos).Length();
                    PostProcessSettings& ps = renderer.GetPostProcessing()->GetSettings();
                    ps.EnableDOF = true;
                    ps.DOFFocusDistance = distToTarget;
                    ps.DOFFocalRange = std::max(distToTarget * 0.35f, 3.5f);
                    ps.DOFMaxBlur = 1.35f;
                }
                break;
            }
        }
    } else if (renderer.GetPostProcessing()) {
        // Ambient Cine DoF for establishing shots without explicit target
        PostProcessSettings& ps = renderer.GetPostProcessing()->GetSettings();
        ps.EnableDOF = true;
        ps.DOFFocusDistance = 14.0f;
        ps.DOFFocalRange = 28.0f;
        ps.DOFMaxBlur = 1.15f;
    }

    const float curFov = shot.StartFov + (shot.EndFov - shot.StartFov) * smoothT;
    float curTimeOfDay = shot.StartTimeOfDay + (shot.EndTimeOfDay - shot.StartTimeOfDay) * smoothT;

    float fadeA = 0.0f;
    if (shot.FadeInDuration > 0.001f && timeInShot < shot.FadeInDuration) {
        fadeA = std::max(fadeA, 1.0f - (timeInShot / shot.FadeInDuration));
    }
    if (shot.FadeOutDuration > 0.001f && (shot.Duration - timeInShot) < shot.FadeOutDuration) {
        fadeA = std::max(fadeA, 1.0f - ((shot.Duration - timeInShot) / shot.FadeOutDuration));
    }
    m_CurrentFadeAlpha = std::clamp(fadeA, 0.0f, 1.0f);
    m_CurrentFadeColor = shot.FadeColor;
    m_CurrentLetterbox = std::clamp(shot.LetterboxRatio, 0.0f, 0.28f);

    camera.SetFlyMode(true);
    camera.SetCutsceneFovOverride(true, curFov);
    camera.SetPosition(curPos);
    camera.SetRotation(curYaw, curPitch);
    renderer.SetTimeOfDay(curTimeOfDay);
    renderer.SetAtmosphericFogDensity(shot.FogDensity);
    scene.SetTimeOfDay(curTimeOfDay);
    scene.SetFogDensity(shot.FogDensity);

    EvaluateActorTracks(scene);
}

void CinematicSequencer::SetSequenceTime(float time, Camera3D& camera, Renderer3D& renderer, Scene& scene) {
    const float totalDuration = std::max(GetTotalDuration(), 0.001f);
    const float clamped = std::clamp(time, 0.0f, totalDuration);
    if (clamped < m_SequenceTime) {
        ResetCueFiredStates();
    }
    m_SequenceTime = clamped;
    m_PrevSequenceTime = clamped;
    ApplyCurrentTime(camera, renderer, scene);
}

void CinematicSequencer::SetCurrentShotIndex(int index, Camera3D& camera, Renderer3D& renderer, Scene& scene) {
    if (m_Shots.empty()) return;
    index = std::clamp(index, 0, static_cast<int>(m_Shots.size()) - 1);
    float accTime = 0.0f;
    for (int i = 0; i < index; ++i) {
        accTime += m_Shots[i].Duration;
    }
    SetSequenceTime(accTime, camera, renderer, scene);
}

void CinematicSequencer::Update(float deltaTime, Camera3D& camera, Renderer3D& renderer, Scene& scene) {
    if (!m_IsActive || m_Shots.empty()) return;

    float step = m_IsRecording ? (1.0f / static_cast<float>(m_RecordFps)) : std::clamp(deltaTime, 0.001f, 0.25f);

    if (m_FlashAlpha > 0.0f) {
        m_FlashAlpha = std::max(0.0f, m_FlashAlpha - step * 2.2f);
    }
    if (m_ActiveCueSubtitleTimer > 0.0f) {
        m_ActiveCueSubtitleTimer = std::max(0.0f, m_ActiveCueSubtitleTimer - step);
        if (m_ActiveCueSubtitleTimer <= 0.0f) m_ActiveCueSubtitle.clear();
    }

    if (!m_IsPaused) {
        m_PrevSequenceTime = m_SequenceTime;
        m_SequenceTime += step;
        EvaluateCues(m_PrevSequenceTime, m_SequenceTime, scene);

        const float totalDuration = GetTotalDuration();
        if (m_SequenceTime >= totalDuration) {
            if (m_IsRecording) {
                StopRecording();
            }
            if (m_PlaybackMode == CutscenePlaybackMode::MidGameCutscene) {
                StopCutscene(camera, &scene, true);
                return;
            }
            if (m_IsStoryMode) {
                m_SequenceTime = totalDuration;
                m_CurrentShotIndex = static_cast<int>(m_Shots.size()) - 1;
                m_IsActive = false;
                m_IsPaused = false;
                EnterGameplay(camera, renderer, scene);
                return;
            }
            m_SequenceTime = fmodf(m_SequenceTime, totalDuration);
            m_PrevSequenceTime = 0.0f;
            ResetCueFiredStates();
        }
    }

    ApplyCurrentTime(camera, renderer, scene);
}

void CinematicSequencer::RenderCinematicHUD(int screenWidth, int screenHeight) {
    if (!m_IsActive || m_Shots.empty()) return;

    const auto& shot = m_Shots[m_CurrentShotIndex];
    const float W = static_cast<float>(screenWidth);
    const float H = static_cast<float>(screenHeight);
    const float totalDuration = std::max(GetTotalDuration(), 0.001f);

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(W, H));
    ImGui::Begin("##CinematicOverlay", nullptr,
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground);

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    ImFont* font = ImGui::GetFont();
    const float barHeight = H * std::clamp(m_CurrentLetterbox, 0.0f, 0.25f);

    // ---- Story-mode grading: vignette + opening / closing & per-shot fades ----
    if (m_IsStoryMode) {
        const ImU32 dark = IM_COL32(0, 0, 0, 150);
        const ImU32 clear = IM_COL32(0, 0, 0, 0);
        drawList->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(W, H * 0.42f), dark, dark, clear, clear);
        drawList->AddRectFilledMultiColor(ImVec2(0.0f, H * 0.58f), ImVec2(W, H), clear, clear, dark, dark);
        drawList->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(W * 0.32f, H), dark, clear, clear, dark);
        drawList->AddRectFilledMultiColor(ImVec2(W * 0.68f, 0.0f), ImVec2(W, H), clear, dark, dark, clear);

        const float fadeIn = std::clamp(m_SequenceTime / 0.85f, 0.0f, 1.0f);
        const float fadeOut = std::clamp((totalDuration - m_SequenceTime) / 0.95f, 0.0f, 1.0f);
        const float globalFadeA = 1.0f - std::min(fadeIn, fadeOut);
        const float combinedFade = std::max(globalFadeA, m_CurrentFadeAlpha);
        if (combinedFade > 0.005f) {
            const int fadeAlpha = static_cast<int>(std::clamp(combinedFade, 0.0f, 1.0f) * 255.0f);
            const int fr = static_cast<int>(std::clamp(m_CurrentFadeColor.x, 0.0f, 1.0f) * 255.0f);
            const int fg = static_cast<int>(std::clamp(m_CurrentFadeColor.y, 0.0f, 1.0f) * 255.0f);
            const int fb = static_cast<int>(std::clamp(m_CurrentFadeColor.z, 0.0f, 1.0f) * 255.0f);
            drawList->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(W, H), IM_COL32(fr, fg, fb, fadeAlpha));
        }
    } else if (m_CurrentFadeAlpha > 0.005f) {
        const int fadeAlpha = static_cast<int>(std::clamp(m_CurrentFadeAlpha, 0.0f, 1.0f) * 255.0f);
        drawList->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(W, H), IM_COL32(0, 0, 0, fadeAlpha));
    }

    if (m_FlashAlpha > 0.005f) {
        const int fa = static_cast<int>(std::clamp(m_FlashAlpha, 0.0f, 1.0f) * 255.0f);
        drawList->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(W, H), IM_COL32(255, 245, 224, fa));
    }

    // ---- Anamorphic letterbox ---------------------------------------------------
    if (barHeight > 1.0f) {
        drawList->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(W, barHeight), IM_COL32(8, 8, 10, 255));
        drawList->AddRectFilled(ImVec2(0.0f, H - barHeight), ImVec2(W, H), IM_COL32(8, 8, 10, 255));
    }

    // ---- Active Cue Subtitle (timed voiceover / narration line) -----------------
    if (!m_ActiveCueSubtitle.empty() && m_ActiveCueSubtitleTimer > 0.0f) {
        std::string subLine = m_ActiveCueSpeaker.empty()
            ? m_ActiveCueSubtitle
            : (m_ActiveCueSpeaker + ":  \"" + m_ActiveCueSubtitle + "\"");
        ImVec2 sz = font ? font->CalcTextSizeA(20.0f, 900.0f, 0.0f, subLine.c_str()) : ImVec2(260.0f, 24.0f);
        float subX = (W - sz.x) * 0.5f;
        float subY = H - std::max(barHeight, 40.0f) - 54.0f;
        drawList->AddRectFilled(ImVec2(subX - 18.0f, subY - 8.0f), ImVec2(subX + sz.x + 18.0f, subY + sz.y + 8.0f), IM_COL32(8, 10, 14, 195), 6.0f);
        drawList->AddText(font, 20.0f, ImVec2(subX, subY), IM_COL32(246, 246, 240, 255), subLine.c_str());
    }

    // ---- Top header & shot cards ------------------------------------------------
    const bool isCustomGameCutscene =
        (m_StoryKind == StoryKind::Custom || m_PlaybackMode == CutscenePlaybackMode::MidGameCutscene);
    const bool showShowcaseChrome = !isCustomGameCutscene || m_ShowDebugOverlay;

    const bool isTLOUStory = m_IsStoryMode && m_StoryKind == StoryKind::TheLastOfUs;
    const bool isSerendibStory = m_IsStoryMode && m_StoryKind == StoryKind::Serendib;
    const bool isHighlandsStory = m_IsStoryMode && m_StoryKind == StoryKind::Highlands;

    if (showShowcaseChrome) {
        const char* headerLeft = m_IsStoryMode
            ? (isHighlandsStory ? "HELA ENGINE  //  THE FORGOTTEN HIGHLANDS  //  PROCEDURAL ALPINE BASIN"
             : (isSerendibStory  ? "HELA ENGINE  //  SERENDIB SANCTUARY  //  ANCIENT JUNGLE SHRINE"
             : (isTLOUStory      ? "HELA ENGINE  //  ASHES OF RUIN  //  OVERGROWN QUARANTINE"
             : (m_StoryKind == StoryKind::Custom ? m_SequenceTitle.c_str()
                                 : "HELA ENGINE  //  AETHERFALL CITADEL"))))
            : "HELA ENGINE  //  NEXT-GEN GRAPHICS TECH DEMO";
        const char* headerRight = isHighlandsStory
            ? "[PROCEDURAL FBM]  [PBR NORMALS]  [GERSTNER WATER]"
            : (isSerendibStory
                ? "[ACES FILMIC]  [REAL-TIME SSAO]  [POLY HAVEN 1K PBR]"
                : (isTLOUStory ? "[MOCAP ANIMATION]  [4K PBR]  [POLY HAVEN CC0]"
                : (m_StoryKind == StoryKind::Custom ? ""
                               : "[DX12/GL RHI]  [4K PBR]  [POLY HAVEN CC0]")));
        drawList->AddText(font, 16.0f, ImVec2(35.0f, barHeight * 0.34f),
                          isHighlandsStory ? IM_COL32(215, 240, 190, 255)
                                           : (isSerendibStory ? IM_COL32(180, 238, 195, 255)
                                                              : (isTLOUStory ? IM_COL32(235, 238, 232, 255)
                                                                             : IM_COL32(245, 205, 95, 255))), headerLeft);
        if (headerRight[0] != '\0') {
            drawList->AddText(font, 14.0f, ImVec2(W - 380.0f, barHeight * 0.38f), IM_COL32(185, 195, 205, 255), headerRight);
        }
    }

    // ---- Timeline progression ---------------------------------------------------
    const float timeInShot = std::clamp(m_SequenceTime - [&] {
        float acc = 0.0f;
        for (int i = 0; i < m_CurrentShotIndex && i < static_cast<int>(m_Shots.size()); ++i) acc += m_Shots[i].Duration;
        return acc;
    }(), 0.0f, shot.Duration);

    const char* chapterCard = m_IsStoryMode ? shot.Chapter.c_str() : "";
    const float cardFade = std::clamp(std::min(timeInShot / 0.8f, (shot.Duration - timeInShot) / 0.8f), 0.0f, 1.0f);
    const int cardAlpha = static_cast<int>(cardFade * 255.0f);

    const bool hasCustomTitleCard = !shot.Chapter.empty() || !shot.Title.empty() || !shot.Subtitle.empty();
    if (m_IsStoryMode && cardAlpha > 4 && (!isCustomGameCutscene || hasCustomTitleCard)) {
        const float cx = 48.0f;
        float cy = H - barHeight - 186.0f;

        // Gold accent rule
        drawList->AddRectFilled(ImVec2(cx, cy), ImVec2(cx + 44.0f, cy + 2.0f),
                                IM_COL32(245, 205, 95, cardAlpha));
        cy += 12.0f;

        if (!shot.Chapter.empty()) {
            drawList->AddText(font, 15.0f, ImVec2(cx, cy), IM_COL32(245, 205, 95, cardAlpha), chapterCard);
            cy += 22.0f;
        }
        if (!shot.Title.empty()) {
            drawList->AddText(font, 38.0f, ImVec2(cx, cy), IM_COL32(250, 250, 252, cardAlpha), shot.Title.c_str());
            cy += 48.0f;
        }
        if (!shot.Subtitle.empty()) {
            drawList->AddText(font, 19.0f, ImVec2(cx, cy), IM_COL32(205, 212, 224, cardAlpha), shot.Subtitle.c_str());
            cy += 28.0f;
        }
        if (showShowcaseChrome && !shot.TechBadge.empty()) {
            drawList->AddText(font, 13.0f, ImVec2(cx, cy), IM_COL32(150, 162, 178, cardAlpha), shot.TechBadge.c_str());
        }
    } else if (!m_IsStoryMode && showShowcaseChrome) {
        std::string shotStr = "SHOT " + std::to_string(m_CurrentShotIndex + 1) + "/" +
                              std::to_string(m_Shots.size()) + " : " + shot.Title + "  —  " + shot.Subtitle;
        drawList->AddText(font, 16.0f, ImVec2(35.0f, H - barHeight * 0.68f), IM_COL32(245, 245, 250, 255), shotStr.c_str());
        drawList->AddText(font, 14.0f, ImVec2(35.0f, H - barHeight * 0.36f), IM_COL32(145, 155, 170, 255), shot.TechBadge.c_str());
    }

    // ---- Bottom bar: controls, shot counter, timecode ---------------------------
    if (!showShowcaseChrome) {
        // Clean movie-grade presentation for user game cutscenes: subtle skip hint only if skippable.
        if (m_Skippable) {
            const char* skipHint = "[SPACE / ESC] Skip";
            ImVec2 skipSz = font ? font->CalcTextSizeA(13.0f, FLT_MAX, 0.0f, skipHint) : ImVec2(120.0f, 14.0f);
            const float sx = W - skipSz.x - 32.0f;
            const float sy = (barHeight > 18.0f) ? (H - barHeight * 0.56f) : (H - 32.0f);
            drawList->AddText(font, 13.0f, ImVec2(sx, sy), IM_COL32(195, 202, 212, 175), skipHint);
        }
    } else {
        const char* hint = "";
        if (m_PlaybackMode == CutscenePlaybackMode::MidGameCutscene) {
            hint = m_Skippable
                ? "[SPACE / ESC] Skip Cutscene    [N] Next Shot    [P] Pause"
                : "[PLAYING CUTSCENE]    [P] Pause";
        } else if (m_IsStoryMode) {
            hint = m_Skippable
                ? "[ESC / Space] Skip Story    [N] Next Shot    [P] Pause    [R] Restart"
                : "[N] Next Shot    [P] Pause    [R] Restart";
        } else {
            hint = "[ESC / Space] Exit    [N] Skip Shot    [P] Pause    [R] Restart";
        }
        if (barHeight > 10.0f && hint[0] != '\0') {
            drawList->AddText(font, 13.0f, ImVec2(35.0f, H - barHeight * 0.42f), IM_COL32(190, 198, 210, 235), hint);
        } else if (hint[0] != '\0') {
            drawList->AddText(font, 13.0f, ImVec2(35.0f, H - 36.0f), IM_COL32(215, 220, 228, 220), hint);
        }

        int totalSec = static_cast<int>(m_SequenceTime);
        int totalLen = static_cast<int>(totalDuration);
        char tcBuf[64];
        snprintf(tcBuf, sizeof(tcBuf), "%02d:%02d / %02d:%02d", totalSec / 60, totalSec % 60,
                 totalLen / 60, totalLen % 60);
        char shotBuf[64];
        snprintf(shotBuf, sizeof(shotBuf), "SHOT %d / %d",
                 m_CurrentShotIndex + 1, static_cast<int>(m_Shots.size()));
        drawList->AddText(font, 13.0f, ImVec2(W - 185.0f, H - barHeight * 0.42f),
                          IM_COL32(210, 215, 225, 235), tcBuf);
        drawList->AddText(font, 13.0f, ImVec2(W - 300.0f, H - barHeight * 0.42f),
                          IM_COL32(245, 205, 95, 235), shotBuf);

        // Progress bar hugging the top edge of the bottom letterbox bar
        const float px0 = 35.0f;
        const float px1 = W - 35.0f;
        const float py = H - barHeight + 8.0f;
        drawList->AddRectFilled(ImVec2(px0, py), ImVec2(px1, py + 2.0f), IM_COL32(255, 255, 255, 34));
        const float progress = std::clamp(m_SequenceTime / totalDuration, 0.0f, 1.0f);
        drawList->AddRectFilled(ImVec2(px0, py), ImVec2(px0 + (px1 - px0) * progress, py + 2.0f),
                                m_IsStoryMode ? IM_COL32(245, 205, 95, 220) : IM_COL32(120, 200, 255, 220));

        // Shot segment ticks
        {
            float acc = 0.0f;
            for (const auto& s : m_Shots) {
                acc += s.Duration;
                if (acc >= totalDuration - 0.01f) break;
                float x = px0 + (px1 - px0) * (acc / totalDuration);
                drawList->AddRectFilled(ImVec2(x, py), ImVec2(x + 1.0f, py + 2.0f), IM_COL32(12, 12, 14, 200));
            }
        }
    }

    // ---- Recording indicator ----------------------------------------------------
    if (m_IsRecording) {
        int recSec = m_RecordedFrames / std::max(m_RecordFps, 1);
        char recBuf[128];
        snprintf(recBuf, sizeof(recBuf), "● REC [%02d:%02d] -> %s", recSec / 60, recSec % 60,
                 m_RecordOutputPath.c_str());
        drawList->AddText(font, 15.0f, ImVec2(W * 0.5f - 130.0f, barHeight * 0.34f),
                          IM_COL32(255, 55, 55, 255), recBuf);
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

    if (width <= 0 || height <= 0 || fps <= 0 || fps > 240 || width > 8192 || height > 8192) {
        std::cerr << "[HELA ERROR] Invalid recording parameters." << std::endl;
        m_IsRecording = false;
        return false;
    }
    if (outputPath.empty() || outputPath.find('"') != std::string::npos ||
        outputPath.find('\n') != std::string::npos || outputPath.find('\r') != std::string::npos) {
        std::cerr << "[HELA SECURITY] Refusing recording: unsafe output path." << std::endl;
        m_IsRecording = false;
        return false;
    }

#ifdef _WIN32
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    sa.lpSecurityDescriptor = nullptr;

    HANDLE childStdinRead = nullptr;
    HANDLE childStdinWrite = nullptr;
    if (!CreatePipe(&childStdinRead, &childStdinWrite, &sa, 0)) {
        std::cerr << "[HELA ERROR] Failed to create ffmpeg pipe." << std::endl;
        m_IsRecording = false;
        return false;
    }
    if (!SetHandleInformation(childStdinWrite, HANDLE_FLAG_INHERIT, 0)) {
        CloseHandle(childStdinRead);
        CloseHandle(childStdinWrite);
        std::cerr << "[HELA ERROR] Failed to configure ffmpeg pipe." << std::endl;
        m_IsRecording = false;
        return false;
    }

    std::wstring wOut(outputPath.begin(), outputPath.end());
    std::wstring cmd = L"ffmpeg -y -f rawvideo -vcodec rawvideo -s " + std::to_wstring(width) + L"x" + std::to_wstring(height)
                     + L" -pix_fmt rgb24 -r " + std::to_wstring(fps)
                     + L" -i - -c:v libx264 -preset fast -crf 18 -pix_fmt yuv420p \"";
    cmd += wOut;
    cmd += L"\"";

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags |= STARTF_USESTDHANDLES;
    si.hStdInput = childStdinRead;
    si.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);

    PROCESS_INFORMATION pi{};
    std::wstring mutableCmd = cmd;
    if (!CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, TRUE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        CloseHandle(childStdinRead);
        CloseHandle(childStdinWrite);
        std::cerr << "[HELA ERROR] Failed to start ffmpeg (is ffmpeg in PATH?)." << std::endl;
        m_IsRecording = false;
        return false;
    }

    CloseHandle(childStdinRead);
    CloseHandle(pi.hThread);
    m_FfmpegProcess = pi.hProcess;

    int fd = _open_osfhandle(reinterpret_cast<intptr_t>(childStdinWrite), _O_BINARY);
    if (fd == -1) {
        CloseHandle(childStdinWrite);
        TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hProcess);
        m_FfmpegProcess = nullptr;
        std::cerr << "[HELA ERROR] Failed to wrap ffmpeg stdin handle." << std::endl;
        m_IsRecording = false;
        return false;
    }
    m_FfmpegStdin = _fdopen(fd, "wb");
    if (!m_FfmpegStdin) {
        _close(fd);
        TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hProcess);
        m_FfmpegProcess = nullptr;
        std::cerr << "[HELA ERROR] Failed to open ffmpeg stdin stream." << std::endl;
        m_IsRecording = false;
        return false;
    }
#else
    std::string cmd = "ffmpeg -y -f rawvideo -vcodec rawvideo -s " + std::to_string(width) + "x" + std::to_string(height)
                    + " -pix_fmt rgb24 -r " + std::to_string(fps)
                    + " -i - -c:v libx264 -preset fast -crf 18 -pix_fmt yuv420p \"" + outputPath + "\"";
    m_FfmpegStdin = popen(cmd.c_str(), "w");
    if (!m_FfmpegStdin) {
        std::cerr << "[HELA ERROR] Failed to start ffmpeg pipe for video recording." << std::endl;
        m_IsRecording = false;
        return false;
    }
#endif

    m_IsRecording = true;
    std::cout << "[HELA TECH DEMO] Recording video output to: " << outputPath << " (" << width << "x" << height << " @ " << fps << "fps)" << std::endl;
    return true;
}

void CinematicSequencer::CaptureFrame(int width, int height) {
    if (!m_IsRecording || !m_FfmpegStdin || width <= 0 || height <= 0) return;

    size_t bufferSize = static_cast<size_t>(width) * height * 3;
    if (m_PixelBuffer.size() < bufferSize) {
        m_PixelBuffer.resize(bufferSize);
        m_FlippedBuffer.resize(bufferSize);
    }

    if (Hela::RHI::RHIManager::Get().GetActiveAPI() == Hela::RHI::GraphicsAPI::Vulkan) {
        std::vector<uint8_t> rgba;
        if (!Hela::RHI::RHIManager::Get().CaptureViewportRGBA(0, 0, width, height, rgba, false)) {
            return;
        }
        const size_t pixels = static_cast<size_t>(width) * static_cast<size_t>(height);
        if (rgba.size() < pixels * 4u) return;
        for (size_t i = 0; i < pixels; ++i) {
            m_FlippedBuffer[i * 3 + 0] = rgba[i * 4 + 0];
            m_FlippedBuffer[i * 3 + 1] = rgba[i * 4 + 1];
            m_FlippedBuffer[i * 3 + 2] = rgba[i * 4 + 2];
        }
    } else {
        glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, m_PixelBuffer.data());
        int rowStride = width * 3;
        for (int y = 0; y < height; ++y) {
            memcpy(&m_FlippedBuffer[y * rowStride], &m_PixelBuffer[(height - 1 - y) * rowStride], rowStride);
        }
    }

    fwrite(m_FlippedBuffer.data(), 1, bufferSize, m_FfmpegStdin);
    fflush(m_FfmpegStdin);
    m_RecordedFrames++;
}

void CinematicSequencer::StopRecording() {
    if (m_FfmpegStdin) {
        fflush(m_FfmpegStdin);
#ifdef _WIN32
        fclose(m_FfmpegStdin);
#else
        pclose(m_FfmpegStdin);
#endif
        m_FfmpegStdin = nullptr;
    }
#ifdef _WIN32
    if (m_FfmpegProcess) {
        WaitForSingleObject(static_cast<HANDLE>(m_FfmpegProcess), 10000);
        CloseHandle(static_cast<HANDLE>(m_FfmpegProcess));
        m_FfmpegProcess = nullptr;
    }
#endif
    if (m_IsRecording && m_RecordedFrames > 0) {
        std::cout << "[HELA TECH DEMO] Video recording finished! Saved " << m_RecordedFrames
                  << " frames to: " << m_RecordOutputPath << std::endl;
    }
    m_IsRecording = false;
}

} // namespace Hela
