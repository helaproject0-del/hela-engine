#include "CinematicSequencer.h"
#include "../Combat/RogueGuardian.h"
#include "../Combat/SurvivalSystem.h"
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
        s.StartPos = {0.0f, 20.0f, 62.0f};
        s.EndPos = {0.0f, 7.0f, 42.0f};
        s.StartYaw = -90.0f; s.EndYaw = -90.0f;
        s.StartPitch = -24.0f; s.EndPitch = -10.0f;
        s.StartTimeOfDay = 17.6f; s.EndTimeOfDay = 17.9f;
        s.FogDensity = 0.014f;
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
        s.StartPos = {-14.0f, 2.8f, 36.0f};
        s.EndPos = {2.0f, 2.0f, 30.0f};
        s.StartYaw = -40.0f; s.EndYaw = -80.0f;
        s.StartPitch = -4.0f; s.EndPitch = -1.0f;
        s.StartTimeOfDay = 17.9f; s.EndTimeOfDay = 18.0f;
        s.FogDensity = 0.016f;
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
        s.StartTimeOfDay = 18.0f; s.EndTimeOfDay = 18.1f;
        s.FogDensity = 0.017f;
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
        s.StartTimeOfDay = 18.1f; s.EndTimeOfDay = 18.2f;
        s.FogDensity = 0.018f;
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
        s.StartPos = {-29.0f, 3.0f, 10.0f};
        s.EndPos = {-19.0f, 2.1f, 5.5f};
        s.StartYaw = -50.0f; s.EndYaw = -125.0f;
        s.StartPitch = -6.0f; s.EndPitch = -3.0f;
        s.StartTimeOfDay = 18.2f; s.EndTimeOfDay = 18.3f;
        s.FogDensity = 0.019f;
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
        s.StartPos = {29.0f, 3.0f, 10.0f};
        s.EndPos = {19.0f, 2.1f, 5.5f};
        s.StartYaw = -131.0f; s.EndYaw = -49.0f;
        s.StartPitch = -6.0f; s.EndPitch = -3.0f;
        s.StartTimeOfDay = 18.3f; s.EndTimeOfDay = 18.35f;
        s.FogDensity = 0.019f;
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
        s.StartPos = {0.0f, 5.0f, 4.0f};
        s.EndPos = {0.0f, 3.6f, -4.0f};
        s.StartYaw = -90.0f; s.EndYaw = -90.0f;
        s.StartPitch = -6.0f; s.EndPitch = 2.0f;
        s.StartTimeOfDay = 18.35f; s.EndTimeOfDay = 18.4f;
        s.FogDensity = 0.020f;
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
        s.StartTimeOfDay = 18.4f; s.EndTimeOfDay = 18.45f;
        s.FogDensity = 0.020f;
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
        s.StartPos = {0.0f, 3.5f, -17.0f};
        s.EndPos = {0.0f, 7.5f, -31.0f};
        s.StartYaw = -90.0f; s.EndYaw = -90.0f;
        s.StartPitch = 6.0f; s.EndPitch = -6.0f;
        s.StartTimeOfDay = 18.45f; s.EndTimeOfDay = 18.5f;
        s.FogDensity = 0.018f;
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
        s.StartPos = {0.0f, 6.0f, -20.0f};
        s.EndPos = {0.0f, 26.0f, 24.0f};
        s.StartYaw = 90.0f; s.EndYaw = 92.0f;
        s.StartPitch = 4.0f; s.EndPitch = -27.0f;
        s.StartTimeOfDay = 18.5f; s.EndTimeOfDay = 18.7f;
        s.FogDensity = 0.016f;
        m_Shots.push_back(s);
    }
}

// =============================================================================
// ASHES OF RUIN: OVERGROWN QUARANTINE - 10-shot photoreal story sequence
// =============================================================================
void CinematicSequencer::InitTLOUShots() {
    m_Shots.clear();

    // 1. Prologue: descent over the flooded avenue
    {
        CinematicShot s;
        s.Chapter = "PROLOGUE";
        s.Title = "THE OVERGROWN MILE";
        s.Subtitle = "Twenty years after the outbreak, the city belongs to something else";
        s.TechBadge = "OVERCAST LIGHT  //  SSR WET STREETS  //  VOLUMETRIC HAZE";
        s.Duration = 7.5f;
        s.StartPos = {0.0f, 20.0f, 38.0f};
        s.EndPos = {0.0f, 8.0f, 18.0f};
        s.StartYaw = -90.0f; s.EndYaw = -90.0f;
        s.StartPitch = -12.0f; s.EndPitch = -2.0f;
        s.StartTimeOfDay = 16.5f; s.EndTimeOfDay = 16.7f;
        s.FogDensity = 1.05f;
        m_Shots.push_back(s);
    }

    // 2. Checkpoint 17: low glide through the quarantine gate
    {
        CinematicShot s;
        s.Chapter = "CHAPTER I";
        s.Title = "CHECKPOINT 17";
        s.Subtitle = "The last line between the zone and the wild";
        s.TechBadge = "PBR CONCRETE  //  DYNAMIC FLOODLIGHTS  //  SOFT SHADOWS";
        s.Duration = 6.5f;
        s.StartPos = {0.0f, 3.6f, 6.0f};
        s.EndPos = {0.0f, 2.2f, -4.0f};
        s.StartYaw = -90.0f; s.EndYaw = -90.0f;
        s.StartPitch = 0.0f; s.EndPitch = -2.0f;
        s.StartTimeOfDay = 16.7f; s.EndTimeOfDay = 16.75f;
        s.FogDensity = 0.95f;
        m_Shots.push_back(s);
    }

    // 3. Nature reclaims a rusted car and a dead tenement
    {
        CinematicShot s;
        s.Chapter = "CHAPTER II";
        s.Title = "NATURE RECLAIMS";
        s.Subtitle = "Roots push through asphalt; rust eats what winter left";
        s.TechBadge = "MOCAP SURVIVORS  //  TRI-PLANAR FOLIAGE  //  FILM GRAIN";
        s.Duration = 6.5f;
        s.StartPos = {-9.0f, 4.5f, -11.0f};
        s.EndPos = {-2.0f, 2.0f, -16.0f};
        s.StartYaw = -50.0f; s.EndYaw = -95.0f;
        s.StartPitch = -8.0f; s.EndPitch = -4.0f;
        s.StartTimeOfDay = 16.75f; s.EndTimeOfDay = 16.8f;
        s.FogDensity = 0.90f;
        m_Shots.push_back(s);
    }

    // 4. The street of silence: tracking past abandoned vehicles
    {
        CinematicShot s;
        s.Chapter = "CHAPTER III";
        s.Title = "THE STREET OF SILENCE";
        s.Subtitle = "Every car was someone's escape";
        s.TechBadge = "SCREEN-SPACE REFLECTIONS  //  SSAO  //  60 FPS";
        s.Duration = 7.0f;
        s.StartPos = {9.0f, 2.6f, -20.0f};
        s.EndPos = {6.0f, 1.9f, -34.0f};
        s.StartYaw = -100.0f; s.EndYaw = -80.0f;
        s.StartPitch = -3.0f; s.EndPitch = -1.0f;
        s.StartTimeOfDay = 16.8f; s.EndTimeOfDay = 16.85f;
        s.FogDensity = 0.92f;
        m_Shots.push_back(s);
    }

    // 5. Beneath the collapsed overpass
    {
        CinematicShot s;
        s.Chapter = "CHAPTER IV";
        s.Title = "BENEATH THE OVERPASS";
        s.Subtitle = "The dark under the concrete remembers the evacuation";
        s.TechBadge = "LOCAL POINT LIGHTS  //  SHADOW CASCADES  //  WET PAVEMENT";
        s.Duration = 6.5f;
        s.StartPos = {-13.0f, 2.2f, -35.5f};
        s.EndPos = {3.0f, 2.2f, -40.5f};
        s.StartYaw = -90.0f; s.EndYaw = -90.0f;
        s.StartPitch = 0.0f; s.EndPitch = 0.0f;
        s.StartTimeOfDay = 16.85f; s.EndTimeOfDay = 16.9f;
        s.FogDensity = 0.88f;
        m_Shots.push_back(s);
    }

    // 6. Clicker territory: push toward the infected
    {
        CinematicShot s;
        s.Chapter = "CHAPTER V";
        s.Title = "CLICKER TERRITORY";
        s.Subtitle = "Don't breathe. Don't step. Don't be heard";
        s.TechBadge = "MOCAP INFECTED  //  ACOUSTIC AI  //  LISTEN MODE";
        s.Duration = 7.5f;
        s.StartPos = {0.0f, 3.8f, -44.0f};
        s.EndPos = {-1.5f, 2.0f, -51.0f};
        s.StartYaw = -90.0f; s.EndYaw = -95.0f;
        s.StartPitch = -6.0f; s.EndPitch = -2.0f;
        s.StartTimeOfDay = 16.9f; s.EndTimeOfDay = 16.95f;
        s.FogDensity = 0.90f;
        m_Shots.push_back(s);
    }

    // 7. The subway breath
    {
        CinematicShot s;
        s.Chapter = "CHAPTER VI";
        s.Title = "THE SUBWAY BREATH";
        s.Subtitle = "Something down there is still clicking";
        s.TechBadge = "VOLUMETRIC FOG  //  EMISSIVE SIGNAGE  //  BLUEPRINT HUD";
        s.Duration = 6.0f;
        s.StartPos = {-7.5f, 2.8f, -50.0f};
        s.EndPos = {-12.0f, 2.0f, -54.2f};
        s.StartYaw = -120.0f; s.EndYaw = -145.0f;
        s.StartPitch = -4.0f; s.EndPitch = -1.0f;
        s.StartTimeOfDay = 16.95f; s.EndTimeOfDay = 17.0f;
        s.FogDensity = 0.94f;
        m_Shots.push_back(s);
    }

    // 8. Scavenger's camp
    {
        CinematicShot s;
        s.Chapter = "CHAPTER VII";
        s.Title = "SCAVENGER'S CAMP";
        s.Subtitle = "A lantern, a chessboard, and one more night survived";
        s.TechBadge = "REAL-TIME CRAFTING  //  WARM PRACTICALS  //  PBR PROPS";
        s.Duration = 6.5f;
        s.StartPos = {-3.5f, 3.0f, -63.0f};
        s.EndPos = {-8.5f, 2.2f, -68.0f};
        s.StartYaw = -125.0f; s.EndYaw = -165.0f;
        s.StartPitch = -5.0f; s.EndPitch = -2.0f;
        s.StartTimeOfDay = 17.0f; s.EndTimeOfDay = 17.05f;
        s.FogDensity = 0.92f;
        m_Shots.push_back(s);
    }

    // 9. The north wall
    {
        CinematicShot s;
        s.Chapter = "CHAPTER VIII";
        s.Title = "THE NORTH WALL";
        s.Subtitle = "Beyond the wall, the road keeps going";
        s.TechBadge = "FIREFLY GRAFFITI  //  WATCHTOWERS  //  OVERCAST SKY";
        s.Duration = 7.0f;
        s.StartPos = {0.0f, 5.5f, -70.0f};
        s.EndPos = {0.0f, 9.5f, -81.0f};
        s.StartYaw = -90.0f; s.EndYaw = -90.0f;
        s.StartPitch = -3.0f; s.EndPitch = -8.0f;
        s.StartTimeOfDay = 17.05f; s.EndTimeOfDay = 17.1f;
        s.FogDensity = 0.96f;
        m_Shots.push_back(s);
    }

    // 10. Epilogue pullback
    {
        CinematicShot s;
        s.Chapter = "EPILOGUE";
        s.Title = "ASHES OF RUIN";
        s.Subtitle = "The zone is yours to cross - on foot, in the dark";
        s.TechBadge = "HELA ENGINE  //  OVERGROWN QZ  //  DIRECTED BY RISINDU";
        s.Duration = 8.0f;
        s.StartPos = {0.0f, 8.0f, -86.0f};
        s.EndPos = {0.0f, 26.0f, 16.0f};
        s.StartYaw = 90.0f; s.EndYaw = 92.0f;
        s.StartPitch = -4.0f; s.EndPitch = -10.0f;
        s.StartTimeOfDay = 17.1f; s.EndTimeOfDay = 17.3f;
        s.FogDensity = 0.90f;
        m_Shots.push_back(s);
    }
}

float CinematicSequencer::GetTotalDuration() const {
    float total = 0.0f;
    for (const auto& s : m_Shots) total += s.Duration;
    return total;
}

float CinematicSequencer::GetSequenceProgress() const noexcept {
    float total = GetTotalDuration();
    if (total <= 0.001f) return 1.0f;
    float elapsed = 0.0f;
    for (int i = 0; i < m_CurrentShotIndex && i < static_cast<int>(m_Shots.size()); ++i) {
        elapsed += m_Shots[i].Duration;
    }
    elapsed += m_SequenceTime;
    return std::clamp(elapsed / total, 0.0f, 1.0f);
}

bool CinematicSequencer::LoadSequence(const std::string& filepath) {
    std::ifstream file(filepath);
    if (!file.is_open()) return false;

    m_Shots.clear();
    std::string line;
    CinematicShot currentShot;
    bool inShot = false;

    while (std::getline(file, line)) {
        size_t first = line.find_first_not_of(" \t\r\n");
        if (first == std::string::npos || line[first] == '#' || line[first] == ';') continue;
        std::string trimmed = line.substr(first);
        trimmed.erase(trimmed.find_last_not_of(" \t\r\n") + 1);

        if (trimmed == "[SHOT]") {
            if (inShot) {
                m_Shots.push_back(currentShot);
            }
            currentShot = CinematicShot();
            inShot = true;
            continue;
        }
        if (trimmed[0] == '[') {
            if (inShot) {
                m_Shots.push_back(currentShot);
                inShot = false;
            }
            continue;
        }

        size_t eq = trimmed.find('=');
        if (eq == std::string::npos) continue;
        std::string key = trimmed.substr(0, eq);
        std::string val = trimmed.substr(eq + 1);
        key.erase(key.find_last_not_of(" \t\r\n") + 1);
        val.erase(0, val.find_first_not_of(" \t\r\n"));
        val.erase(val.find_last_not_of(" \t\r\n") + 1);

        if (inShot) {
            try {
                if (key == "Chapter") currentShot.Chapter = val;
                else if (key == "Title") currentShot.Title = val;
                else if (key == "Subtitle") currentShot.Subtitle = val;
                else if (key == "TechBadge") currentShot.TechBadge = val;
                else if (key == "Duration") currentShot.Duration = std::stof(val);
                else if (key == "StartPos") {
                    std::stringstream ss(val);
                    char comma;
                    ss >> currentShot.StartPos.x >> comma >> currentShot.StartPos.y >> comma >> currentShot.StartPos.z;
                } else if (key == "EndPos") {
                    std::stringstream ss(val);
                    char comma;
                    ss >> currentShot.EndPos.x >> comma >> currentShot.EndPos.y >> comma >> currentShot.EndPos.z;
                } else if (key == "StartYaw") currentShot.StartYaw = std::stof(val);
                else if (key == "EndYaw") currentShot.EndYaw = std::stof(val);
                else if (key == "StartPitch") currentShot.StartPitch = std::stof(val);
                else if (key == "EndPitch") currentShot.EndPitch = std::stof(val);
                else if (key == "StartTimeOfDay") currentShot.StartTimeOfDay = std::stof(val);
                else if (key == "EndTimeOfDay") currentShot.EndTimeOfDay = std::stof(val);
                else if (key == "FogDensity") currentShot.FogDensity = std::stof(val);
            } catch (...) {}
        }
    }
    if (inShot) {
        m_Shots.push_back(currentShot);
    }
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

    out << "[SEQUENCE]\n";
    out << "Name=" << (!name.empty() ? name : p.stem().string()) << "\n";
    out << "ShotCount=" << m_Shots.size() << "\n\n";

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
        out << "FogDensity=" << s.FogDensity << "\n\n";
    }
    return true;
}

bool CinematicSequencer::StartSequence(const std::string& filepath, Camera3D& camera, Renderer3D& renderer, Scene& scene) {
    if (m_IsActive) StopDemo(camera);
    if (!LoadSequence(filepath)) return false;

    m_IsStoryMode = true;
    m_GameplayHandoffPending = false;
    m_SavedCameraPos = camera.GetPosition();
    m_SavedYaw = camera.GetYaw();
    m_SavedPitch = camera.GetPitch();
    m_SavedFlyMode = camera.IsFlyMode();
    m_SavedThirdPerson = camera.IsThirdPerson();

    camera.SetFlyMode(true);
    camera.SetThirdPerson(false);

    if (scene.HasPlaySnapshot()) {
        scene.RestorePlaySnapshot();
    }
    scene.SavePlaySnapshot();
    scene.SetState(SceneState::Play);

    m_IsActive = true;
    m_IsPaused = false;
    m_SequenceTime = 0.0f;
    m_CurrentShotIndex = 0;
    return true;
}

void CinematicSequencer::StartDemo(Camera3D& camera, Renderer3D& renderer, Scene& scene) {
    if (m_IsActive) return;

    InitShots();
    m_IsStoryMode = false;
    m_GameplayHandoffPending = false;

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

void CinematicSequencer::StartStory(Camera3D& camera, Renderer3D& renderer, Scene& scene) {
    if (m_IsActive) return;

    // Pick the story that matches the loaded world. Ashes of Ruin gets its
    // own dedicated ten-shot photoreal sequence and survival handoff.
    const std::string& scenePath = scene.GetCurrentScenePath();
    if (scene.GetGameplayMode() == GameplayMode::Survival ||
        scenePath.find("the_last_of_us") != std::string::npos ||
        scenePath.find("tlou") != std::string::npos) {
        StartTLOUStory(camera, renderer, scene);
        return;
    }

    InitStoryShots();
    m_StoryKind = StoryKind::Aetherfall;
    m_IsStoryMode = true;
    m_GameplayHandoffPending = false;

    // Save the editor vantage point so ESC can abort the story cleanly.
    m_SavedCameraPos = camera.GetPosition();
    m_SavedYaw = camera.GetYaw();
    m_SavedPitch = camera.GetPitch();
    m_SavedFlyMode = camera.IsFlyMode();
    m_SavedThirdPerson = camera.IsThirdPerson();

    camera.SetFlyMode(true);
    camera.SetThirdPerson(false);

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
    m_StoryKind = StoryKind::TheLastOfUs;
    m_IsStoryMode = true;
    m_GameplayHandoffPending = false;

    // Save the editor vantage point so ESC can abort the film cleanly.
    m_SavedCameraPos = camera.GetPosition();
    m_SavedYaw = camera.GetYaw();
    m_SavedPitch = camera.GetPitch();
    m_SavedFlyMode = camera.IsFlyMode();
    m_SavedThirdPerson = camera.IsThirdPerson();

    camera.SetFlyMode(true);
    camera.SetThirdPerson(false);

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
    scene.SetTimeOfDay(16.5f);
    scene.SetFogDensity(1.05f);
    scene.SetSunIntensity(0.62f);

    renderer.SetTimeOfDay(16.5f);
    renderer.SetAtmosphericFogDensity(1.05f);
    renderer.SetSunIntensityMultiplier(0.62f);

    m_IsActive = true;
    m_IsPaused = false;
    m_SequenceTime = 0.0f;
    m_CurrentShotIndex = 0;

    std::cout << "[HELA STORY] Ashes of Ruin: Overgrown Quarantine cinematic started! Total Duration: "
              << GetTotalDuration() << "s (" << m_Shots.size() << " shots)" << std::endl;
}

void CinematicSequencer::EnterGameplay(Camera3D& camera, Renderer3D& renderer, Scene& scene) {
    m_GameplayHandoffPending = true;

    // -------------------------------------------------------------------------
    // ASHES OF RUIN: drop the player into the QZ in third person with the
    // survival layer fully reset (infected, pickups, crew, inventory).
    // -------------------------------------------------------------------------
    if (m_StoryKind == StoryKind::TheLastOfUs) {
        camera.SetFlyMode(false);
        camera.SetThirdPerson(true);
        camera.SetPlayerFeetPosition({0.0f, 0.0f, 11.0f});
        camera.SetRotation(-90.0f, -8.0f);
        camera.SetPosition({0.0f, 1.9f, 14.2f});

        scene.SetState(SceneState::Play);
        scene.SetWeaponsEnabled(true);
        scene.SetCursorVisible(false);
        scene.SetExcaliburEmpowered(false);
        scene.SetTimeOfDay(17.3f);
        scene.SetFogDensity(0.92f);
        scene.SetSunIntensity(0.55f);
        scene.SetObjective("OBJECTIVE  //  Reach the north checkpoint. Scavenge. Survive the infected.");
        scene.SetNotification("ASHES OF RUIN // Crouch, listen, scavenge. The zone is yours to cross.", 7.0f);

        renderer.SetTimeOfDay(17.3f);
        renderer.SetAtmosphericFogDensity(0.92f);
        renderer.SetSunIntensityMultiplier(0.55f);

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
    scene.SetTimeOfDay(18.05f);
    scene.SetFogDensity(0.55f);
    scene.SetSunIntensity(1.40f);
    scene.SetObjective("OBJECTIVE 1  //  Claim the Aetherblade at the courtyard altar");
    scene.SetNotification("AETHERFALL CITADEL // Walk north, claim the Aetherblade, and face the Rogue Guardian.", 7.0f);

    renderer.SetTimeOfDay(18.05f);
    renderer.SetAtmosphericFogDensity(0.55f);
    renderer.SetSunIntensityMultiplier(1.40f);

    if (RogueGuardian* guardian = renderer.GetRogueGuardian()) {
        guardian->SetEnabled(true);
        guardian->Reset();
    }

    std::cout << "[HELA STORY] Cinematic complete. Handoff to third-person gameplay at the shoreline." << std::endl;
}


void CinematicSequencer::StopDemo(Camera3D& camera) {
    if (!m_IsActive) return;

    StopRecording();
    m_IsActive = false;
    m_IsPaused = false;
    m_IsStoryMode = false;
    m_GameplayHandoffPending = false;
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
    m_SequenceTime = accTime;
    if (m_SequenceTime >= GetTotalDuration()) {
        m_SequenceTime = 0.0f;
    }
}

void CinematicSequencer::RestartDemo() {
    m_SequenceTime = 0.0f;
    m_CurrentShotIndex = 0;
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

void CinematicSequencer::ApplyCurrentTime(Camera3D& camera, Renderer3D& renderer, Scene& /*scene*/) {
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

    Vec3 curPos = Vec3::Lerp(shot.StartPos, shot.EndPos, smoothT);
    float curYaw = shot.StartYaw + (shot.EndYaw - shot.StartYaw) * smoothT;
    float curPitch = shot.StartPitch + (shot.EndPitch - shot.StartPitch) * smoothT;
    float curTimeOfDay = shot.StartTimeOfDay + (shot.EndTimeOfDay - shot.StartTimeOfDay) * smoothT;

    camera.SetPosition(curPos);
    camera.SetRotation(curYaw, curPitch);
    renderer.SetTimeOfDay(curTimeOfDay);
    renderer.SetAtmosphericFogDensity(shot.FogDensity);
}

void CinematicSequencer::SetSequenceTime(float time, Camera3D& camera, Renderer3D& renderer, Scene& scene) {
    const float totalDuration = std::max(GetTotalDuration(), 0.001f);
    m_SequenceTime = std::clamp(time, 0.0f, totalDuration);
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

    // Use deterministic fixed timestep during recording for flawless 60 FPS video
    float step = m_IsRecording ? (1.0f / static_cast<float>(m_RecordFps)) : std::clamp(deltaTime, 0.001f, 0.05f);

    if (!m_IsPaused) {
        m_SequenceTime += step;
        const float totalDuration = GetTotalDuration();
        if (m_SequenceTime >= totalDuration) {
            if (m_IsRecording) {
                StopRecording();
            }
            if (m_IsStoryMode) {
                // The story is a one-way trip: roll credits, then hand the player
                // control of the citadel instead of looping the film.
                m_SequenceTime = totalDuration;
                m_CurrentShotIndex = static_cast<int>(m_Shots.size()) - 1;
                m_IsActive = false;
                m_IsPaused = false;
                EnterGameplay(camera, renderer, scene);
                return;
            }
            m_SequenceTime = fmodf(m_SequenceTime, totalDuration);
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
    const float barHeight = H * (m_IsStoryMode ? 0.115f : 0.125f);

    // ---- Story-mode grading: vignette + opening / closing fades -----------------
    if (m_IsStoryMode) {
        const ImU32 dark = IM_COL32(0, 0, 0, 150);
        const ImU32 clear = IM_COL32(0, 0, 0, 0);
        drawList->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(W, H * 0.42f), dark, dark, clear, clear);
        drawList->AddRectFilledMultiColor(ImVec2(0.0f, H * 0.58f), ImVec2(W, H), clear, clear, dark, dark);
        drawList->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(W * 0.32f, H), dark, clear, clear, dark);
        drawList->AddRectFilledMultiColor(ImVec2(W * 0.68f, 0.0f), ImVec2(W, H), clear, dark, dark, clear);

        const float fadeIn = std::clamp(m_SequenceTime / 1.1f, 0.0f, 1.0f);
        const float fadeOut = std::clamp((totalDuration - m_SequenceTime) / 1.2f, 0.0f, 1.0f);
        const int fadeAlpha = static_cast<int>((1.0f - std::min(fadeIn, fadeOut)) * 255.0f);
        if (fadeAlpha > 0) {
            drawList->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(W, H), IM_COL32(0, 0, 0, fadeAlpha));
        }
    }

    // ---- Anamorphic letterbox ---------------------------------------------------
    drawList->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(W, barHeight), IM_COL32(8, 8, 10, 255));
    drawList->AddRectFilled(ImVec2(0.0f, H - barHeight), ImVec2(W, H), IM_COL32(8, 8, 10, 255));

    // ---- Top header -------------------------------------------------------------
    const bool isTLOUStory = m_IsStoryMode && m_StoryKind == StoryKind::TheLastOfUs;
    const char* headerLeft = m_IsStoryMode
        ? (isTLOUStory ? "HELA ENGINE  //  ASHES OF RUIN  //  OVERGROWN QUARANTINE"
                       : "HELA ENGINE  //  AETHERFALL CITADEL")
        : "HELA ENGINE  //  NEXT-GEN GRAPHICS TECH DEMO";
    const char* headerRight = isTLOUStory
        ? "[MOCAP ANIMATION]  [4K PBR]  [POLY HAVEN CC0]"
        : "[DX12/GL RHI]  [4K PBR]  [POLY HAVEN CC0]";
    drawList->AddText(font, 16.0f, ImVec2(35.0f, barHeight * 0.34f),
                      isTLOUStory ? IM_COL32(235, 238, 232, 255) : IM_COL32(245, 205, 95, 255), headerLeft);
    drawList->AddText(font, 14.0f, ImVec2(W - 380.0f, barHeight * 0.38f), IM_COL32(185, 195, 205, 255), headerRight);

    // ---- Timeline progression ---------------------------------------------------
    const float timeInShot = std::clamp(m_SequenceTime - [&] {
        float acc = 0.0f;
        for (int i = 0; i < m_CurrentShotIndex && i < static_cast<int>(m_Shots.size()); ++i) acc += m_Shots[i].Duration;
        return acc;
    }(), 0.0f, shot.Duration);

    const char* chapterCard = m_IsStoryMode ? shot.Chapter.c_str() : "";
    const float cardFade = std::clamp(std::min(timeInShot / 0.8f, (shot.Duration - timeInShot) / 0.8f), 0.0f, 1.0f);
    const int cardAlpha = static_cast<int>(cardFade * 255.0f);

    if (m_IsStoryMode && cardAlpha > 4) {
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
        drawList->AddText(font, 38.0f, ImVec2(cx, cy), IM_COL32(250, 250, 252, cardAlpha), shot.Title.c_str());
        cy += 48.0f;
        drawList->AddText(font, 19.0f, ImVec2(cx, cy), IM_COL32(205, 212, 224, cardAlpha), shot.Subtitle.c_str());
        cy += 28.0f;
        drawList->AddText(font, 13.0f, ImVec2(cx, cy), IM_COL32(150, 162, 178, cardAlpha), shot.TechBadge.c_str());
    } else if (!m_IsStoryMode) {
        std::string shotStr = "SHOT " + std::to_string(m_CurrentShotIndex + 1) + "/" +
                              std::to_string(m_Shots.size()) + " : " + shot.Title + "  —  " + shot.Subtitle;
        drawList->AddText(font, 16.0f, ImVec2(35.0f, H - barHeight * 0.68f), IM_COL32(245, 245, 250, 255), shotStr.c_str());
        drawList->AddText(font, 14.0f, ImVec2(35.0f, H - barHeight * 0.36f), IM_COL32(145, 155, 170, 255), shot.TechBadge.c_str());
    }

    // ---- Bottom bar: controls, shot counter, timecode ---------------------------
    const char* hint = m_IsStoryMode
        ? "[ESC / Space] Exit Story    [N] Skip Shot    [P] Pause    [R] Restart"
        : "[ESC / Space] Exit    [N] Skip Shot    [P] Pause    [R] Restart";
    drawList->AddText(font, 13.0f, ImVec2(35.0f, H - barHeight * 0.42f), IM_COL32(190, 198, 210, 235), hint);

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
    if (!m_IsRecording || !m_FfmpegStdin) return;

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
