#include "SurvivalSystem.h"
#include "CombatSystem.h"
#include "../Renderer/ParticleSystem.h"
#include "../Audio/AudioEngine.h"
#include "../Renderer/Terrain.h"
#include "../Renderer/Model.h"
#include <glad/glad.h>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <filesystem>
#include "../Vendor/imgui/imgui.h"
#include "../UI/SurvivalHudIcons.h"

namespace Hela {

static inline float LengthSq3(const Vec3& v) noexcept {
    return v.x * v.x + v.y * v.y + v.z * v.z;
}

SurvivalSystem::SurvivalSystem() = default;
SurvivalSystem::~SurvivalSystem() = default;

bool SurvivalSystem::Initialize() {
    if (m_Initialized) return true;

    // Headless unit tests / no GL context: skip GPU mesh & texture uploads safely
    if (!glGenTextures) {
        m_Initialized = true;
        return true;
    }

    // 1. Load Humanoid Skeleton Limbs for Echo & Infected
    m_MeshHead      = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/head.obj");
    m_MeshChest     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/chest.obj");
    m_MeshSpine     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/spine.obj");
    m_MeshPelvis    = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/pelvis.obj");
    m_MeshUpperArmL = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/upperarm_l.obj");
    m_MeshLowerArmL = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/lowerarm_l.obj");
    m_MeshHandL     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/hand_l.obj");
    m_MeshUpperArmR = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/upperarm_r.obj");
    m_MeshLowerArmR = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/lowerarm_r.obj");
    m_MeshHandR     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/hand_r.obj");
    m_MeshThighL    = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/thigh_l.obj");
    m_MeshCalfL     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/calf_l.obj");
    m_MeshFootL     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/foot_l.obj");
    m_MeshThighR    = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/thigh_r.obj");
    m_MeshCalfR     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/calf_r.obj");
    m_MeshFootR     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/foot_r.obj");

    // 2. Load Ballistic & Melee Weapon Models
    m_WeaponPistol  = ModelManager::GetOrLoadModel("assets/models/polyhaven/service_pistol/service_pistol_1k.gltf");
    m_WeaponShotgun = ModelManager::GetOrLoadModel("assets/models/weapons/sg12/SM_SG12_Breacher.obj");
    m_WeaponRifle   = ModelManager::GetOrLoadModel("assets/models/polyhaven/bolt_action_rifle_7_62/bolt_action_rifle_7_62_1k.gltf");
    m_PropPlank     = ModelManager::GetOrLoadModel("assets/models/arcane_blade.obj");
    m_PropBrick     = ModelManager::GetOrLoadModel("assets/models/polyhaven/boulder_01/boulder_01_1k.gltf");
    m_PropBottle    = ModelManager::GetOrLoadModel("assets/models/polyhaven/antique_ceramic_vase_01/antique_ceramic_vase_01_1k.gltf");

    // 3. Load Real Poly Haven Photogrammetry PBR Textures (with headless-safe solid fallback)
    auto makeSolidTex = [](uint8_t r, uint8_t g, uint8_t b) {
        std::array<uint8_t, 16> px{};
        for (int i = 0; i < 4; ++i) {
            px[i * 4 + 0] = r;
            px[i * 4 + 1] = g;
            px[i * 4 + 2] = b;
            px[i * 4 + 3] = 255;
        }
        auto tex = std::make_unique<Texture2D>();
        tex->LoadFromMemory(2, 2, px.data());
        return tex;
    };
    auto loadPbrOrSolid = [&](const std::string& path, bool sRGB, uint8_t r, uint8_t g, uint8_t b) {
        if (std::filesystem::exists(path)) {
            auto tex = std::make_unique<Texture2D>();
            if (tex->LoadFromFile(path, sRGB)) {
                return tex;
            }
        }
        return makeSolidTex(r, g, b);
    };

    m_TexRunnerFlesh  = loadPbrOrSolid("assets/textures/polyhaven/worn_mossy_plasterwall/worn_mossy_plasterwall_diff.jpg", true, 168, 152, 136);
    m_TexStalkerSpore = loadPbrOrSolid("assets/textures/polyhaven/brick_moss_001/brick_moss_001_diff.jpg", true, 195, 138, 42);
    m_TexEchoShirt    = loadPbrOrSolid("assets/textures/polyhaven/brown_leather/brown_leather_diff.jpg", true, 155, 72, 48);
    m_TexDarkCloth    = loadPbrOrSolid("assets/textures/polyhaven/denim_fabric/denim_fabric_diff.jpg", true, 42, 48, 58);
    m_TexFlatNormal   = makeSolidTex(128, 128, 255); // Standard flat normal map

    m_Initialized = true;
    std::cout << "[HELA SURVIVAL] Post-Apocalyptic Narrative Cinematic Engine Initialized!" << std::endl;
    return true;
}

void SurvivalSystem::TriggerSubtitle(const std::string& speaker, const std::string& text, float duration) {
    m_SubtitleSpeaker = speaker;
    m_ActiveSubtitle = text;
    m_SubtitleTimer = duration;
}

void SurvivalSystem::EmitAcousticNoise(const Vec3& soundPos, float radius, bool isGunfire) {
    // Acoustic propagation: Stalkers & Runners hear sounds through walls
    for (auto& inf : m_Infected) {
        if (!inf.Alive) continue;
        float d = (inf.Position - soundPos).Length();
        float effectiveRadius = (inf.Type == InfectedType::Stalker) ? (radius * 1.45f) : radius;
        if (d <= effectiveRadius) {
            inf.LastSoundPos = soundPos;
            inf.SoundInvestigateTimer = 8.5f;
            if (isGunfire || d < 8.0f) {
                inf.State = InfectedAIState::SprintChasing;
                inf.MoveTarget = soundPos;
                inf.AwarenessMeter = 1.0f;
            } else if (inf.State != InfectedAIState::SprintChasing) {
                inf.State = InfectedAIState::InvestigatingSound;
                inf.MoveTarget = soundPos;
                inf.AwarenessMeter = std::max(inf.AwarenessMeter, 0.70f);
            }
        }
    }
}

void SurvivalSystem::SpawnSporeParticles(ParticleSystem* particles, const Vec3& center, float radius) {
    if (!particles) return;
    particles->TriggerBrazierEmberBlast(center, 45);
    particles->SpawnShockwaveRing(center, {0.0f, 1.0f, 0.0f}, {0.32f, 0.85f, 0.28f, 0.85f});
    for (int i = 0; i < 6; ++i) {
        float ang = static_cast<float>(i) * 1.0472f;
        Vec3 off = { std::cos(ang) * (radius * 0.45f), 0.35f, std::sin(ang) * (radius * 0.45f) };
        particles->SpawnImpactSparks(center + off, {0.0f, 1.0f, 0.0f}, {0.42f, 0.92f, 0.34f, 0.9f}, 12);
    }
}

void SurvivalSystem::ResetGame(Camera3D* camera, CombatSystem* combat) {
    if (!m_Initialized) Initialize();

    // Reset Player Survival Inventory
    m_Inventory.Alcohol = 2;
    m_Inventory.Rags = 3;
    m_Inventory.Blades = 1;
    m_Inventory.Bindings = 2;
    m_Inventory.Sugar = 1;
    m_Inventory.Explosives = 1;

    m_Inventory.HealthKits = 1;
    m_Inventory.Shivs = 1;
    m_Inventory.Molotovs = 1;
    m_Inventory.NailBombs = 0;
    m_Inventory.BricksOrBottles = 1;

    m_Inventory.RevolverAmmo = 12;
    m_Inventory.ShotgunAmmo = 6;
    m_Inventory.HuntingRifleAmmo = 4;
    m_Inventory.HeldMelee = MeleeWeaponType::WoodenPlank2x4;
    m_Inventory.MeleeDurability = 4;
    m_Inventory.MeleeMaxDurability = 4;

    m_IsCrouching = false;
    m_InCover = false;
    m_FlashlightOn = true;
    m_FlashlightFlickerTimer = 0.0f;
    m_ListenModeActive = false;
    m_BackpackOpen = false;
    m_AimingThrow = false;
    m_IsGrappledByStalker = false;
    m_GrappleAttackerIdx = -1;
    m_GrappleQTETimer = 0.0f;
    m_TakedownTimer = 0.0f;
    m_TakedownVictimIdx = -1;
    m_ChapterBannerTimer = 7.0f;

    if (combat) {
        combat->HealPlayer(100.0f);
    }

    Vec3 pPos = camera ? camera->GetPlayerPosition() : Vec3(0.0f, 0.0f, 0.0f);

    // Initialize Echo Companion 2.5m behind Player
    m_Echo.Position = pPos - Vec3(0.8f, 0.0f, 2.4f);
    m_Echo.Yaw = 0.0f;
    m_Echo.IsCrouching = false;
    m_Echo.ActiveBark = "";
    m_Echo.BarkTimer = 0.0f;
    m_Echo.BrickThrowCooldown = 6.0f;

    // -------------------------------------------------------------------------
    // Spawn Infected Roster (4 Ferals, 3 Stalkers, 1 Behemoth Boss)
    // -------------------------------------------------------------------------
    m_Infected.clear();

    auto addInfected = [&](const std::string& name, InfectedType type, const Vec3& pos, float yaw) {
        InfectedEntity inf;
        inf.Name = name;
        inf.Type = type;
        inf.Position = pos;
        inf.MoveTarget = pos;
        inf.LastSoundPos = pos;
        inf.Yaw = yaw;
        inf.Health = (type == InfectedType::Behemoth) ? 650.0f : ((type == InfectedType::Stalker) ? 140.0f : 85.0f);
        inf.MaxHealth = inf.Health;
        inf.Alive = true;
        inf.State = (type == InfectedType::Stalker) ? InfectedAIState::PatrolSearching : InfectedAIState::DormantHunched;
        m_Infected.push_back(inf);
    };

    // Ferals around street & store fronts
    addInfected("Feral (Patrol West)",     InfectedType::Feral,    {-14.5f, 0.0f, -12.0f},  45.0f);
    addInfected("Feral (Alley Scavenger)", InfectedType::Feral,    { 16.0f, 0.0f, -18.0f}, -90.0f);
    addInfected("Feral (Overpass Sentry)", InfectedType::Feral,    { -6.0f, 0.0f, -28.0f},   0.0f);
    addInfected("Feral (Apartment Floor)", InfectedType::Feral,    {  8.5f, 0.0f, -34.0f}, 120.0f);

    // Stalkers patrolling dark collapsed subway tunnel & ruins
    addInfected("Stalker (Subway Entrance)", InfectedType::Stalker, { -2.0f, 0.0f, -42.0f}, -15.0f);
    addInfected("Stalker (Flooded Chamber)", InfectedType::Stalker, {  5.0f, 0.0f, -54.0f}, 180.0f);
    addInfected("Stalker (Ticket Hall)",     InfectedType::Stalker, {-12.0f, 0.0f, -62.0f},  75.0f);

    // Deep Subway Spore Room Behemoth
    addInfected("Behemoth (Deep Metro Boss)", InfectedType::Behemoth, {  0.0f, 0.0f, -74.0f}, 180.0f);

    // -------------------------------------------------------------------------
    // Spawn Scavengeable Supplies (Rags, Alcohol, Blades, Bindings, Ammo)
    // -------------------------------------------------------------------------
    m_Pickups.clear();
    auto addPickup = [&](const Vec3& pos, ScavengeType type, int amt, const std::string& label) {
        ScavengePickup sp;
        sp.Position = pos;
        sp.Type = type;
        sp.Amount = amt;
        sp.Active = true;
        sp.Label = label;
        m_Pickups.push_back(sp);
    };

    addPickup({ -4.5f, 0.4f,  -6.0f}, ScavengeType::Rag, 1, "STERILE RAGS [1x]");
    addPickup({  5.0f, 0.4f,  -9.0f}, ScavengeType::Alcohol, 1, "RUBBING ALCOHOL [1x]");
    addPickup({ -8.0f, 0.4f, -18.0f}, ScavengeType::Blade, 1, "SCISSOR BLADES [1x]");
    addPickup({  9.5f, 0.4f, -22.0f}, ScavengeType::Binding, 1, "DUCT TAPE BINDINGS [1x]");
    addPickup({ -3.0f, 0.4f, -32.0f}, ScavengeType::RevolverAmmo, 6, "REVOLVER ROUNDS [6x]");
    addPickup({  6.0f, 0.4f, -38.0f}, ScavengeType::Sugar, 1, "FERTILIZER SUGAR [1x]");
    addPickup({ -7.5f, 0.4f, -46.0f}, ScavengeType::ExplosivePowder, 1, "GUNPOWDER POWDER [1x]");
    addPickup({  2.5f, 0.4f, -48.0f}, ScavengeType::Shiv, 1, "CRAFTED SHIV [1x]");
    addPickup({ -2.5f, 0.3f, -14.0f}, ScavengeType::Brick, 1, "HEAVY BRICK [DISTRACTION]");

    m_Projectiles.clear();

    TriggerSubtitle("ECHO", "Look at this place... Nature really took the whole city back.", 5.0f);
}

void SurvivalSystem::ToggleCrouch(Camera3D& camera) {
    m_IsCrouching = !m_IsCrouching;
    m_InCover = false;
    (void)camera;
}

void SurvivalSystem::ToggleCover(Camera3D& camera) {
    if (m_InCover) {
        m_InCover = false;
        return;
    }
    Vec3 playerPos = camera.GetPlayerPosition();
    Vec3 detectedNormal{0.0f, 0.0f, 1.0f};
    if (DetectCoverNearby(playerPos, detectedNormal)) {
        m_CoverWallNormal = detectedNormal;
        m_CoverSpotPos = playerPos;
        m_InCover = true;
        m_IsCrouching = true;
    } else if (m_SceneColliders.empty()) {
        Vec3 front = camera.GetFront();
        front.y = 0.0f;
        m_CoverWallNormal = (LengthSq3(front) > 0.001f) ? (-front).Normalized() : Vec3{0.0f, 0.0f, 1.0f};
        m_CoverSpotPos = playerPos;
        m_InCover = true;
        m_IsCrouching = true;
    } else {
        m_InCover = false;
        TriggerSubtitle("", "Move closer to a barrier, car, or wall to take hard cover.", 2.0f);
    }
}

void SurvivalSystem::SetSceneColliders(const std::vector<AABB>& colliders) {
    size_t sig = colliders.size() * 1315423911u;
    if (!colliders.empty()) {
        const auto& a = colliders.front();
        const auto& b = colliders.back();
        sig ^= static_cast<size_t>(std::llround((a.min.x + a.max.z + b.min.x + b.max.z) * 100.0f));
    }
    if (sig == m_LastColliderSignature && !m_NavGridDirty && !m_SceneColliders.empty()) {
        return;
    }
    m_LastColliderSignature = sig;
    m_SceneColliders = colliders;
    m_SurvivalNavGrid.Clear();
    for (const auto& box : m_SceneColliders) {
        const float sx = box.max.x - box.min.x;
        const float sy = box.max.y - box.min.y;
        const float sz = box.max.z - box.min.z;
        // Skip thin ground slabs / large flat streets / high bridges above street head height
        if (sy < 0.35f && box.max.y <= 0.45f) continue;
        if (sx > 22.0f && sz > 22.0f && sy < 1.5f) continue;
        if (box.min.y > 2.3f) continue;
        Vec3 padMin = { box.min.x - 0.35f, box.min.y, box.min.z - 0.35f };
        Vec3 padMax = { box.max.x + 0.35f, box.max.y, box.max.z + 0.35f };
        m_SurvivalNavGrid.BlockAABB(padMin, padMax);
    }
    m_NavGridDirty = false;
}

bool SurvivalSystem::HasLineOfSight(const Vec3& from, const Vec3& to) const noexcept {
    if (m_SceneColliders.empty()) return true;
    Vec3 delta = to - from;
    if (LengthSq3(delta) < 1e-6f) return true;

    for (const auto& box : m_SceneColliders) {
        const float sx = box.max.x - box.min.x;
        const float sy = box.max.y - box.min.y;
        const float sz = box.max.z - box.min.z;
        if (sy < 0.30f && box.max.y <= 0.45f) continue;
        if (sx > 22.0f && sz > 22.0f && sy < 1.5f) continue;

        float tmin = 0.02f;
        float tmax = 0.98f;
        const float o[3] = { from.x, from.y, from.z };
        const float d[3] = { delta.x, delta.y, delta.z };
        const float bmin[3] = { box.min.x, box.min.y, box.min.z };
        const float bmax[3] = { box.max.x, box.max.y, box.max.z };
        bool hit = true;
        for (int axis = 0; axis < 3; ++axis) {
            if (std::abs(d[axis]) < 1e-6f) {
                if (o[axis] < bmin[axis] || o[axis] > bmax[axis]) {
                    hit = false;
                    break;
                }
            } else {
                float invD = 1.0f / d[axis];
                float t0 = (bmin[axis] - o[axis]) * invD;
                float t1 = (bmax[axis] - o[axis]) * invD;
                if (t0 > t1) std::swap(t0, t1);
                tmin = std::max(tmin, t0);
                tmax = std::min(tmax, t1);
                if (tmin > tmax) {
                    hit = false;
                    break;
                }
            }
        }
        if (hit) return false;
    }
    return true;
}

bool SurvivalSystem::DetectCoverNearby(const Vec3& playerPos, Vec3& outNormal) const noexcept {
    float bestDistSq = 1.85f * 1.85f;
    bool found = false;
    for (const auto& box : m_SceneColliders) {
        const float sx = box.max.x - box.min.x;
        const float sy = box.max.y - box.min.y;
        const float sz = box.max.z - box.min.z;
        if (sy < 0.55f || sy > 8.0f) continue;
        if (sx > 22.0f && sz > 22.0f) continue;
        if (box.max.y < playerPos.y + 0.50f || box.min.y > playerPos.y + 1.45f) continue;

        float cx = std::clamp(playerPos.x, box.min.x, box.max.x);
        float cz = std::clamp(playerPos.z, box.min.z, box.max.z);
        float dx = playerPos.x - cx;
        float dz = playerPos.z - cz;
        float dSq = dx * dx + dz * dz;
        if (dSq < bestDistSq) {
            bestDistSq = dSq;
            Vec3 n = { dx, 0.0f, dz };
            if (LengthSq3(n) > 1e-5f) {
                outNormal = n.Normalized();
            } else {
                Vec3 center = { (box.min.x + box.max.x) * 0.5f, 0.0f, (box.min.z + box.max.z) * 0.5f };
                Vec3 fromCenter = { playerPos.x - center.x, 0.0f, playerPos.z - center.z };
                outNormal = (LengthSq3(fromCenter) > 1e-5f) ? fromCenter.Normalized() : Vec3{0.0f, 0.0f, 1.0f};
            }
            found = true;
        }
    }
    return found;
}

Vec3 SurvivalSystem::ComputeNavSteer(const Vec3& from, const Vec3& to) const {
    Vec3 direct = { to.x - from.x, 0.0f, to.z - from.z };
    if (LengthSq3(direct) < 1e-4f) return {0.0f, 0.0f, 0.0f};

    if (m_SceneColliders.empty() || m_SurvivalNavGrid.LineClear(from, to)) {
        return direct.Normalized();
    }
    auto rawPath = m_SurvivalNavGrid.FindPath(from, to);
    if (rawPath.size() >= 2) {
        auto smooth = m_SurvivalNavGrid.SmoothPath(rawPath);
        const auto& wpList = (!smooth.empty()) ? smooth : rawPath;
        for (size_t idx = 1; idx < wpList.size(); ++idx) {
            Vec3 seg = { wpList[idx].x - from.x, 0.0f, wpList[idx].z - from.z };
            if (LengthSq3(seg) > 0.09f) {
                return seg.Normalized();
            }
        }
    }
    return direct.Normalized();
}

void SurvivalSystem::ThrowNailBomb(const Vec3& origin, const Vec3& dir, AudioEngine* audio) {
    if (m_Inventory.NailBombs <= 0) {
        TriggerSubtitle("", "Out of Nail Bombs!", 1.8f);
        return;
    }
    m_Inventory.NailBombs--;
    Vec3 d = dir.Normalized();
    ThrownProjectile proj;
    proj.Position = origin + d * 0.65f + Vec3{0.0f, 1.15f, 0.0f};
    proj.Velocity = d * 13.5f + Vec3{0.0f, 4.0f, 0.0f};
    proj.Type = ScavengeType::ExplosivePowder;
    proj.IsNailBomb = true;
    proj.FuseTimer = 2.0f;
    proj.Life = 4.5f;
    proj.Active = true;
    m_Projectiles.push_back(proj);
    if (audio) audio->PlaySpellCast(proj.Position, 1.15f);
    TriggerSubtitle("", "Nail Bomb armed!", 1.8f);
}

void SurvivalSystem::RegisterPlayerMovementNoise(const Vec3& pos, float level) {
    if (m_MovementNoiseCooldown > 0.0f || level <= 0.05f) return;
    const float radius = m_IsCrouching ? (4.0f * level) : (14.0f * level);
    EmitAcousticNoise(pos, radius, false);
    m_MovementNoiseCooldown = 0.25f;
}

void SurvivalSystem::OpenStoryNote(const std::string& title, const std::string& body) {
    m_ActiveStoryNoteTitle = title;
    m_ActiveStoryNoteBody = body;
    m_StoryNoteOpen = true;
}

void SurvivalSystem::ExportSaveState(std::map<std::string, std::string>& out, const CombatSystem* combat) const {
    out["__surv_init"] = m_Initialized ? "1" : "0";
    out["__surv_crouch"] = m_IsCrouching ? "1" : "0";
    out["__surv_cover"] = m_InCover ? "1" : "0";
    out["__surv_flash"] = m_FlashlightOn ? "1" : "0";
    out["__surv_listen"] = m_ListenModeActive ? "1" : "0";
    if (combat) out["__surv_player_hp"] = std::to_string(combat->GetPlayerHealth());

    out["__surv_inv_medkits"] = std::to_string(m_Inventory.HealthKits);
    out["__surv_inv_shivs"] = std::to_string(m_Inventory.Shivs);
    out["__surv_inv_molotovs"] = std::to_string(m_Inventory.Molotovs);
    out["__surv_inv_nailbombs"] = std::to_string(m_Inventory.NailBombs);
    out["__surv_inv_throwables"] = std::to_string(m_Inventory.BricksOrBottles);
    out["__surv_inv_alcohol"] = std::to_string(m_Inventory.Alcohol);
    out["__surv_inv_rags"] = std::to_string(m_Inventory.Rags);
    out["__surv_inv_blades"] = std::to_string(m_Inventory.Blades);
    out["__surv_inv_bindings"] = std::to_string(m_Inventory.Bindings);
    out["__surv_inv_explosives"] = std::to_string(m_Inventory.Explosives);
    out["__surv_inv_sugar"] = std::to_string(m_Inventory.Sugar);
    out["__surv_inv_revolver"] = std::to_string(m_Inventory.RevolverAmmo);
    out["__surv_inv_shotgun"] = std::to_string(m_Inventory.ShotgunAmmo);
    out["__surv_inv_rifle"] = std::to_string(m_Inventory.HuntingRifleAmmo);
    out["__surv_inv_melee"] = std::to_string(static_cast<int>(m_Inventory.HeldMelee));
    out["__surv_inv_melee_dur"] = std::to_string(m_Inventory.MeleeDurability);
    out["__surv_inv_melee_maxdur"] = std::to_string(m_Inventory.MeleeMaxDurability);

    out["__surv_echo_pos"] = std::to_string(m_Echo.Position.x) + " " + std::to_string(m_Echo.Position.y) + " " + std::to_string(m_Echo.Position.z);
    out["__surv_echo_yaw"] = std::to_string(m_Echo.Yaw);

    out["__surv_inf_count"] = std::to_string(m_Infected.size());
    for (size_t i = 0; i < m_Infected.size(); ++i) {
        const auto& inf = m_Infected[i];
        std::string p = "__surv_inf_" + std::to_string(i) + "_";
        out[p + "alive"] = inf.Alive ? "1" : "0";
        out[p + "hp"] = std::to_string(inf.Health);
        out[p + "state"] = std::to_string(static_cast<int>(inf.State));
        out[p + "alert"] = std::to_string(inf.AwarenessMeter);
        out[p + "pos"] = std::to_string(inf.Position.x) + " " + std::to_string(inf.Position.y) + " " + std::to_string(inf.Position.z);
        out[p + "yaw"] = std::to_string(inf.Yaw);
    }

    std::string pkMask;
    pkMask.reserve(m_Pickups.size());
    for (const auto& pk : m_Pickups) pkMask.push_back(pk.Active ? '1' : '0');
    out["__surv_pk_mask"] = pkMask;
}

void SurvivalSystem::ImportSaveState(const std::map<std::string, std::string>& in, Camera3D* camera, CombatSystem* combat) {
    auto getStr = [&](const std::string& k, const std::string& def = "") -> std::string {
        auto it = in.find(k);
        return it != in.end() ? it->second : def;
    };
    auto getInt = [&](const std::string& k, int def = 0) -> int {
        auto it = in.find(k);
        if (it == in.end()) return def;
        try { return std::stoi(it->second); } catch (...) { return def; }
    };
    auto getFloat = [&](const std::string& k, float def = 0.0f) -> float {
        auto it = in.find(k);
        if (it == in.end()) return def;
        try { return std::stof(it->second); } catch (...) { return def; }
    };

    if (getStr("__surv_init") != "1") return;
    if (!m_Initialized) {
        ResetGame(camera, combat);
    }

    m_IsCrouching = (getInt("__surv_crouch", 0) != 0);
    m_InCover = (getInt("__surv_cover", 0) != 0);
    m_FlashlightOn = (getInt("__surv_flash", 1) != 0);
    m_ListenModeActive = (getInt("__surv_listen", 0) != 0);
    m_IsGrappledByStalker = false;

    if (combat) {
        float targetHp = getFloat("__surv_player_hp", 100.0f);
        combat->HealPlayer(200.0f);
        if (targetHp < 100.0f && targetHp > 0.0f && camera) {
            combat->DamagePlayer(100.0f - targetHp, Vec3{0, 0, 0}, *camera);
        }
    }

    m_Inventory.HealthKits = getInt("__surv_inv_medkits", m_Inventory.HealthKits);
    m_Inventory.Shivs = getInt("__surv_inv_shivs", m_Inventory.Shivs);
    m_Inventory.Molotovs = getInt("__surv_inv_molotovs", m_Inventory.Molotovs);
    m_Inventory.NailBombs = getInt("__surv_inv_nailbombs", m_Inventory.NailBombs);
    m_Inventory.BricksOrBottles = getInt("__surv_inv_throwables", m_Inventory.BricksOrBottles);
    m_Inventory.Alcohol = getInt("__surv_inv_alcohol", m_Inventory.Alcohol);
    m_Inventory.Rags = getInt("__surv_inv_rags", m_Inventory.Rags);
    m_Inventory.Blades = getInt("__surv_inv_blades", m_Inventory.Blades);
    m_Inventory.Bindings = getInt("__surv_inv_bindings", m_Inventory.Bindings);
    m_Inventory.Explosives = getInt("__surv_inv_explosives", m_Inventory.Explosives);
    m_Inventory.Sugar = getInt("__surv_inv_sugar", m_Inventory.Sugar);
    m_Inventory.RevolverAmmo = getInt("__surv_inv_revolver", m_Inventory.RevolverAmmo);
    m_Inventory.ShotgunAmmo = getInt("__surv_inv_shotgun", m_Inventory.ShotgunAmmo);
    m_Inventory.HuntingRifleAmmo = getInt("__surv_inv_rifle", m_Inventory.HuntingRifleAmmo);
    m_Inventory.HeldMelee = static_cast<MeleeWeaponType>(getInt("__surv_inv_melee", static_cast<int>(m_Inventory.HeldMelee)));
    m_Inventory.MeleeDurability = getInt("__surv_inv_melee_dur", m_Inventory.MeleeDurability);
    m_Inventory.MeleeMaxDurability = getInt("__surv_inv_melee_maxdur", m_Inventory.MeleeMaxDurability);

    {
        std::istringstream ss(getStr("__surv_echo_pos"));
        Vec3 ePos;
        if (ss >> ePos.x >> ePos.y >> ePos.z) m_Echo.Position = ePos;
        m_Echo.Yaw = getFloat("__surv_echo_yaw", m_Echo.Yaw);
    }

    size_t savedInf = static_cast<size_t>(std::max(0, getInt("__surv_inf_count", 0)));
    for (size_t i = 0; i < std::min(savedInf, m_Infected.size()); ++i) {
        std::string p = "__surv_inf_" + std::to_string(i) + "_";
        m_Infected[i].Alive = (getInt(p + "alive", 1) != 0);
        m_Infected[i].Health = getFloat(p + "hp", m_Infected[i].MaxHealth);
        m_Infected[i].State = static_cast<InfectedAIState>(getInt(p + "state", 0));
        m_Infected[i].AwarenessMeter = getFloat(p + "alert", 0.0f);
        std::istringstream ss(getStr(p + "pos"));
        Vec3 ip;
        if (ss >> ip.x >> ip.y >> ip.z) m_Infected[i].Position = ip;
        m_Infected[i].Yaw = getFloat(p + "yaw", m_Infected[i].Yaw);
    }

    const std::string mask = getStr("__surv_pk_mask");
    for (size_t i = 0; i < std::min(mask.size(), m_Pickups.size()); ++i) {
        m_Pickups[i].Active = (mask[i] == '1');
    }
}

void SurvivalSystem::ToggleFlashlight() {
    m_FlashlightOn = !m_FlashlightOn;
}

void SurvivalSystem::ToggleBackpack() {
    m_BackpackOpen = !m_BackpackOpen;
}

void SurvivalSystem::ToggleListenMode(bool active) {
    m_ListenModeActive = active;
}

void SurvivalSystem::TriggerDodge(Camera3D& camera) {
    if (m_DodgeTimer <= 0.0f) {
        m_DodgeTimer = 0.55f;
        camera.AddTrauma(0.12f);
    }
}

void SurvivalSystem::TriggerMeleeAttack(Camera3D& camera, CombatSystem* combat, ParticleSystem* particles, AudioEngine* audio) {
    if (m_MeleeSwingTimer > 0.0f || m_IsGrappledByStalker) return;

    m_MeleeSwingTimer = 0.42f;
    m_MeleeComboStep = (m_MeleeComboStep + 1) % 3;
    camera.AddTrauma(0.22f);

    Vec3 playerPos = camera.GetPlayerPosition();
    Vec3 fwd = camera.GetFront();

    // Check hit against nearby Infected within 2.3m
    float closestDist = 2.4f;
    int hitIdx = -1;
    for (size_t i = 0; i < m_Infected.size(); ++i) {
        if (!m_Infected[i].Alive) continue;
        Vec3 toInf = m_Infected[i].Position - playerPos;
        float d = toInf.Length();
        if (d < closestDist && Vec3::Dot(fwd, toInf.Normalized()) > 0.35f) {
            closestDist = d;
            hitIdx = static_cast<int>(i);
        }
    }

    if (hitIdx >= 0) {
        InfectedEntity& target = m_Infected[hitIdx];
        float dmg = 38.0f;
        bool isOneHitKill = (m_Inventory.HeldMelee == MeleeWeaponType::UpgradedSpikedPlank);
        if (isOneHitKill) dmg = 250.0f;

        target.Health -= dmg;
        target.HitFlashTimer = 0.25f;
        target.StaggerTimer = 0.65f;
        target.State = InfectedAIState::Staggered;

        if (m_Inventory.HeldMelee != MeleeWeaponType::BareFists) {
            m_Inventory.MeleeDurability--;
            if (m_Inventory.MeleeDurability <= 0) {
                m_Inventory.HeldMelee = MeleeWeaponType::BareFists;
                m_Inventory.MeleeDurability = 0;
            }
        }

        if (audio) audio->PlayDummyHit(target.Position, isOneHitKill);
        if (particles) {
            particles->SpawnImpactSparks(target.Position + Vec3(0.0f, 1.2f, 0.0f), -fwd, Vec4(0.85f, 0.12f, 0.12f, 1.0f), 24);
        }
        if (combat) {
            combat->SpawnDamageNumber(target.Position + Vec3(0.0f, 1.6f, 0.0f), static_cast<int>(dmg), isOneHitKill, SpellElement::VoidCrimson);
        }

        if (target.Health <= 0.0f) {
            target.Alive = false;
            target.State = InfectedAIState::Dead;
            TriggerSubtitle("PLAYER", "Target down.", 2.5f);
        }

        // Noise alerts nearby infected
        EmitAcousticNoise(playerPos, 14.0f, false);
    }
}

void SurvivalSystem::TriggerStealthTakedown(Camera3D& camera, CombatSystem* combat, ParticleSystem* particles, AudioEngine* audio) {
    if (m_TakedownTimer > 0.0f) return;

    Vec3 playerPos = camera.GetPlayerPosition();
    Vec3 fwd = camera.GetFront();

    for (size_t i = 0; i < m_Infected.size(); ++i) {
        InfectedEntity& inf = m_Infected[i];
        if (!inf.Alive) continue;

        Vec3 toInf = inf.Position - playerPos;
        float d = toInf.Length();
        if (d <= 2.1f) {
            // Check if player is behind infected (angle within 70 degrees of infected forward)
            float infYawRad = ToRadians(inf.Yaw);
            Vec3 infFwd(std::sin(infYawRad), 0.0f, std::cos(infYawRad));
            float dotBehind = Vec3::Dot(infFwd, toInf.Normalized());

            if (dotBehind > 0.25f && inf.State != InfectedAIState::SprintChasing) {
                if (inf.Type == InfectedType::Stalker) {
                    if (m_Inventory.Shivs > 0) {
                        m_Inventory.Shivs--;
                        inf.Alive = false;
                        inf.State = InfectedAIState::Dead;
                        m_TakedownTimer = 1.6f;
                        m_TakedownVictimIdx = static_cast<int>(i);
                        m_TakedownIsShiv = true;
                        if (audio) audio->PlayDummyHit(inf.Position, true);
                        if (particles) {
                            particles->SpawnImpactSparks(inf.Position + Vec3(0.0f, 1.4f, 0.0f), Vec3(0, 1, 0), Vec4(0.9f, 0.1f, 0.1f, 1.0f), 30);
                        }
                        if (combat) {
                            combat->SpawnDamageNumber(inf.Position + Vec3(0.0f, 1.8f, 0.0f), 999, true, SpellElement::VoidCrimson);
                        }
                        TriggerSubtitle("PLAYER", "Blade broke. Stalker eliminated.", 2.5f);
                        return;
                    } else {
                        TriggerSubtitle("PLAYER", "Need a blade for this one!", 2.0f);
                        return;
                    }
                } else if (inf.Type == InfectedType::Feral) {
                    // Silent strangle
                    inf.Alive = false;
                    inf.State = InfectedAIState::Dead;
                    m_TakedownTimer = 2.0f;
                    m_TakedownVictimIdx = static_cast<int>(i);
                    m_TakedownIsShiv = false;
                    if (audio) audio->PlaySpellImpact(inf.Position);
                    if (combat) {
                        combat->SpawnDamageNumber(inf.Position + Vec3(0.0f, 1.7f, 0.0f), 999, false, SpellElement::SolarGold);
                    }
                    TriggerSubtitle("ECHO", "Nice and quiet...", 2.5f);
                    return;
                }
            }
        }
    }
}

void SurvivalSystem::TriggerCounterShiv(CombatSystem* combat, ParticleSystem* particles, AudioEngine* audio) {
    if (!m_IsGrappledByStalker || m_GrappleAttackerIdx < 0) return;
    if (m_Inventory.Shivs <= 0) return;

    m_Inventory.Shivs--;
    InfectedEntity& stalker = m_Infected[m_GrappleAttackerIdx];
    stalker.Health = 0.0f;
    stalker.Alive = false;
    stalker.State = InfectedAIState::Dead;

    m_IsGrappledByStalker = false;
    m_GrappleAttackerIdx = -1;
    m_GrappleQTETimer = 0.0f;

    if (audio) audio->PlayDummyHit(stalker.Position, true);
    if (particles) {
        particles->SpawnImpactSparks(stalker.Position + Vec3(0.0f, 1.4f, 0.0f), Vec3(0, 1, 0), Vec4(0.9f, 0.1f, 0.1f, 1.0f), 35);
    }
    if (combat) {
        combat->SpawnDamageNumber(stalker.Position + Vec3(0.0f, 1.8f, 0.0f), 500, true, SpellElement::VoidCrimson);
    }
    TriggerSubtitle("PLAYER", "Get off me!", 2.5f);
}

void SurvivalSystem::UseHealthKit(CombatSystem* combat, AudioEngine* audio) {
    if (m_Inventory.HealthKits > 0 && combat) {
        m_Inventory.HealthKits--;
        combat->HealPlayer(60.0f);
        if (audio) audio->PlayRelicCommune();
        TriggerSubtitle("PLAYER", "Patched up.", 2.0f);
    }
}

void SurvivalSystem::StartAimingThrow() {
    if (m_Inventory.BricksOrBottles > 0 || m_Inventory.Molotovs > 0) {
        m_AimingThrow = true;
    }
}

void SurvivalSystem::CancelAimingThrow() {
    m_AimingThrow = false;
}

void SurvivalSystem::ReleaseThrow(const Camera3D& camera, AudioEngine* audio) {
    if (!m_AimingThrow) return;
    m_AimingThrow = false;

    bool isMolotov = (m_Inventory.Molotovs > 0 && m_Inventory.BricksOrBottles == 0);
    if (!isMolotov && m_Inventory.BricksOrBottles <= 0) return;

    if (isMolotov) m_Inventory.Molotovs--;
    else m_Inventory.BricksOrBottles--;

    ThrownProjectile proj;
    proj.Position = camera.GetPosition() + camera.GetFront() * 0.6f;
    proj.Velocity = (camera.GetFront() + Vec3(0.0f, 0.22f, 0.0f)).Normalized() * 16.0f;
    proj.Type = isMolotov ? ScavengeType::Bottle : ScavengeType::Brick;
    proj.Active = true;
    proj.Life = 4.0f;
    proj.IsMolotov = isMolotov;

    m_Projectiles.push_back(proj);
    if (audio) audio->PlaySpellCast(proj.Position, 1.2f);
}

bool SurvivalSystem::Craft(CraftableItem item, AudioEngine* audio) {
    if (item == CraftableItem::HealthKit) {
        if (m_Inventory.Rags >= 1 && m_Inventory.Alcohol >= 1 && m_Inventory.HealthKits < 3) {
            m_Inventory.Rags--;
            m_Inventory.Alcohol--;
            m_Inventory.HealthKits++;
            if (audio) audio->PlaySpellImpact(Vec3(0, 0, 0));
            return true;
        }
    } else if (item == CraftableItem::Shiv) {
        if (m_Inventory.Blades >= 1 && m_Inventory.Bindings >= 1 && m_Inventory.Shivs < 3) {
            m_Inventory.Blades--;
            m_Inventory.Bindings--;
            m_Inventory.Shivs++;
            if (audio) audio->PlayImpactMetal(Vec3(0, 0, 0));
            return true;
        }
    } else if (item == CraftableItem::Molotov) {
        if (m_Inventory.Rags >= 1 && m_Inventory.Alcohol >= 1 && m_Inventory.Molotovs < 3) {
            m_Inventory.Rags--;
            m_Inventory.Alcohol--;
            m_Inventory.Molotovs++;
            if (audio) audio->PlaySpellImpact(Vec3(0, 0, 0));
            return true;
        }
    } else if (item == CraftableItem::NailBomb) {
        if (m_Inventory.Blades >= 1 && m_Inventory.Explosives >= 1 && m_Inventory.NailBombs < 3) {
            m_Inventory.Blades--;
            m_Inventory.Explosives--;
            m_Inventory.NailBombs++;
            if (audio) audio->PlayImpactMetal(Vec3(0, 0, 0));
            return true;
        }
    } else if (item == CraftableItem::UpgradedMelee) {
        if (m_Inventory.Blades >= 1 && m_Inventory.Bindings >= 1 &&
            m_Inventory.HeldMelee != MeleeWeaponType::UpgradedSpikedPlank) {
            m_Inventory.Blades--;
            m_Inventory.Bindings--;
            m_Inventory.HeldMelee = MeleeWeaponType::UpgradedSpikedPlank;
            m_Inventory.MeleeDurability = 3;
            m_Inventory.MeleeMaxDurability = 3;
            if (audio) audio->PlayImpactMetal(Vec3(0, 0, 0));
            return true;
        }
    }
    return false;
}

bool SurvivalSystem::CheckBulletHit(const Vec3& rayOrigin, const Vec3& rayDir, float maxDist, float damage,
                                      int weaponIndex, Vec3& outHitPoint, Vec3& outHitNormal,
                                      CombatSystem* combat, ParticleSystem* particles, AudioEngine* audio, Camera3D* camera) {
    if (!m_Enabled) return false;

    float bestDist = maxDist;
    int hitIdx = -1;
    bool isHeadshot = false;

    for (size_t i = 0; i < m_Infected.size(); ++i) {
        const InfectedEntity& inf = m_Infected[i];
        if (!inf.Alive) continue;

        Vec3 headCenter = inf.Position + Vec3(0.0f, 1.80f, 0.0f);
        Vec3 bodyCenter = inf.Position + Vec3(0.0f, 1.05f, 0.0f);

        // Ray to sphere distance test
        auto testSphere = [&](const Vec3& center, float rad) -> float {
            Vec3 oc = rayOrigin - center;
            float b = Vec3::Dot(oc, rayDir);
            float c = Vec3::Dot(oc, oc) - rad * rad;
            float disc = b * b - c;
            if (disc < 0.0f) return -1.0f;
            float t = -b - std::sqrt(disc);
            return (t > 0.0f) ? t : -1.0f;
        };

        float tHead = testSphere(headCenter, 0.32f);
        if (tHead > 0.0f && tHead < bestDist) {
            bestDist = tHead;
            hitIdx = static_cast<int>(i);
            isHeadshot = true;
            outHitPoint = rayOrigin + rayDir * tHead;
            outHitNormal = (outHitPoint - headCenter).Normalized();
        }

        float tBody = testSphere(bodyCenter, 0.55f);
        if (tBody > 0.0f && tBody < bestDist && !isHeadshot) {
            bestDist = tBody;
            hitIdx = static_cast<int>(i);
            isHeadshot = false;
            outHitPoint = rayOrigin + rayDir * tBody;
            outHitNormal = (outHitPoint - bodyCenter).Normalized();
        }
    }

    if (hitIdx >= 0) {
        InfectedEntity& inf = m_Infected[hitIdx];
        float finalDmg = damage * (isHeadshot ? 2.5f : 1.0f);
        inf.Health -= finalDmg;
        inf.HitFlashTimer = 0.22f;
        inf.State = InfectedAIState::SprintChasing;
        inf.MoveTarget = rayOrigin;

        if (particles) {
            particles->SpawnImpactSparks(outHitPoint, outHitNormal,
                                         isHeadshot ? Vec4(1.0f, 0.15f, 0.15f, 1.0f) : Vec4(0.85f, 0.35f, 0.2f, 1.0f),
                                         isHeadshot ? 28 : 16);
        }
        if (combat) {
            combat->SpawnDamageNumber(outHitPoint + Vec3(0, 0.25f, 0), static_cast<int>(finalDmg), isHeadshot,
                                      isHeadshot ? SpellElement::VoidCrimson : SpellElement::SolarGold);
        }

        if (inf.Health <= 0.0f) {
            inf.Alive = false;
            inf.State = InfectedAIState::Dead;
            TriggerSubtitle("ECHO", isHeadshot ? "Good shot!" : "One down!", 2.2f);
        }

        // Gunfire noise attracts all nearby Stalkers & Runners in 60m!
        EmitAcousticNoise(rayOrigin, 60.0f, true);
        (void)weaponIndex;
        (void)audio;
        (void)camera;
        return true;
    }

    return false;
}

void SurvivalSystem::Update(float deltaTime, Camera3D& camera, CombatSystem* combat,
                              ParticleSystem* particles, AudioEngine* audio, Terrain* terrain,
                              const std::vector<AABB>* sceneColliders) {
    if (!m_Enabled || !m_Initialized) return;

    if (sceneColliders) {
        SetSceneColliders(*sceneColliders);
    }

    m_TotalTime += deltaTime;
    if (m_ChapterBannerTimer > 0.0f) m_ChapterBannerTimer = std::max(0.0f, m_ChapterBannerTimer - deltaTime);
    if (m_SubtitleTimer > 0.0f)      m_SubtitleTimer      = std::max(0.0f, m_SubtitleTimer - deltaTime);
    if (m_MeleeSwingTimer > 0.0f)    m_MeleeSwingTimer    = std::max(0.0f, m_MeleeSwingTimer - deltaTime);
    if (m_DodgeTimer > 0.0f)         m_DodgeTimer         = std::max(0.0f, m_DodgeTimer - deltaTime);
    if (m_TakedownTimer > 0.0f)      m_TakedownTimer      = std::max(0.0f, m_TakedownTimer - deltaTime);
    if (m_MovementNoiseCooldown > 0.0f) m_MovementNoiseCooldown = std::max(0.0f, m_MovementNoiseCooldown - deltaTime);
    if (m_BehemothSporeTimer > 0.0f) m_BehemothSporeTimer = std::max(0.0f, m_BehemothSporeTimer - deltaTime);

    Vec3 playerPos = camera.GetPlayerPosition();
    bool playerAlive = (!combat || !combat->IsPlayerDead());

    if (m_InCover && !m_SceneColliders.empty()) {
        Vec3 diff = { playerPos.x - m_CoverSpotPos.x, 0.0f, playerPos.z - m_CoverSpotPos.z };
        if (LengthSq3(diff) > 4.4f) {
            m_InCover = false;
        }
    }

    // -------------------------------------------------------------------------
    // 1. Flashlight Battery & Realistic Flicker
    // -------------------------------------------------------------------------
    if (m_FlashlightOn) {
        m_FlashlightFlickerTimer += deltaTime;
        if (m_FlashlightFlickerTimer > 28.0f) {
            m_FlashlightFlickerTimer = 0.0f;
            if (audio) audio->PlayDryFire();
        }
    }

    // -------------------------------------------------------------------------
    // 2. Stalker Grapple & Lethal QTE
    // -------------------------------------------------------------------------
    if (m_IsGrappledByStalker) {
        m_GrappleQTETimer -= deltaTime;
        camera.AddTrauma(0.18f);

        if (m_GrappleQTETimer <= 0.0f && playerAlive && combat) {
            // Instant lethal execution if player failed to counter with Blade
            combat->DamagePlayer(200.0f, Vec3(0, 0, 0), camera);
            m_IsGrappledByStalker = false;
            TriggerSubtitle("PLAYER", "Ugh...!", 2.0f);
        }
    }

    // -------------------------------------------------------------------------
    // 3. Thrown Projectile Trajectory Simulation
    // -------------------------------------------------------------------------
    for (auto& proj : m_Projectiles) {
        if (!proj.Active) continue;
        proj.Life -= deltaTime;
        proj.Velocity.y -= 18.0f * deltaTime; // Gravity
        proj.Position = proj.Position + proj.Velocity * deltaTime;

        float groundY = terrain ? terrain->GetHeightAt(proj.Position.x, proj.Position.z) : -0.45f;
        bool landed = (proj.Position.y <= groundY + 0.1f);
        if (proj.IsNailBomb) {
            bool directHit = false;
            if (!landed) {
                for (const auto& inf : m_Infected) {
                    if (inf.Alive && (Vec3{inf.Position.x, inf.Position.y + 0.9f, inf.Position.z} - proj.Position).Length() <= 1.05f) {
                        directHit = true;
                        break;
                    }
                }
            }
            if (landed) {
                proj.Position.y = groundY + 0.08f;
                proj.Velocity = {0.0f, 0.0f, 0.0f};
                proj.FuseTimer -= deltaTime;
            }
            bool proxTrigger = directHit;
            if (landed && !proxTrigger) {
                for (const auto& inf : m_Infected) {
                    if (inf.Alive && (inf.Position - proj.Position).Length() <= 2.3f) {
                        proxTrigger = true;
                        break;
                    }
                }
            }
            if (proxTrigger || (landed && proj.FuseTimer <= 0.0f) || proj.Life <= 0.0f) {
                proj.Active = false;
                if (audio) audio->PlayBrazierIgnite(proj.Position);
                if (particles) particles->TriggerBrazierEmberBlast(proj.Position, 80);
                camera.AddTrauma(0.45f);
                for (auto& inf : m_Infected) {
                    if (!inf.Alive) continue;
                    float dist = (inf.Position - proj.Position).Length();
                    if (dist <= 5.5f) {
                        float shrapnelDmg = (1.0f - (dist / 6.0f)) * 185.0f;
                        inf.Health -= shrapnelDmg;
                        inf.StaggerTimer = 2.0f;
                        inf.State = InfectedAIState::Staggered;
                        if (inf.Health <= 0.0f) {
                            inf.Alive = false;
                            inf.State = InfectedAIState::Dead;
                        }
                    }
                }
                EmitAcousticNoise(proj.Position, 45.0f, true);
            }
            continue;
        }

        if (proj.IsSporeBomb && (landed || (proj.Position - playerPos).Length() <= 1.25f || proj.Life <= 0.0f)) {
            proj.Active = false;
            if (particles) SpawnSporeParticles(particles, proj.Position, 3.0f);
            if (audio) audio->PlayUrnShatter(proj.Position);
            if (playerAlive && combat && (proj.Position - playerPos).Length() <= 2.6f && m_DodgeTimer <= 0.0f) {
                combat->DamagePlayer(28.0f, (playerPos - proj.Position).Normalized() * 0.3f, camera);
                TriggerSubtitle("ECHO", "Watch the bloater spores!", 2.5f);
            }
            continue;
        }

        if (landed || proj.Life <= 0.0f) {
            proj.Active = false;
            proj.Position.y = groundY;

            if (proj.IsMolotov) {
                // Fiery Incendiary Blast
                if (audio) audio->PlayBrazierIgnite(proj.Position);
                if (particles) {
                    particles->TriggerBrazierEmberBlast(proj.Position, 60);
                }
                // Burn nearby infected in 4.5m radius
                for (auto& inf : m_Infected) {
                    if (!inf.Alive) continue;
                    if ((inf.Position - proj.Position).Length() <= 4.5f) {
                        float fireDmg = (inf.Type == InfectedType::Behemoth) ? 280.0f : 120.0f;
                        inf.Health -= fireDmg;
                        inf.BurningTimer = 4.0f;
                        inf.State = InfectedAIState::Staggered;
                        if (inf.Health <= 0.0f) {
                            inf.Alive = false;
                            inf.State = InfectedAIState::Dead;
                        }
                    }
                }
            } else {
                // Glass / Brick Acoustic Shatter Distraction
                if (audio) audio->PlayUrnShatter(proj.Position);
                if (particles) {
                    particles->SpawnImpactSparks(proj.Position, Vec3(0, 1, 0), Vec4(0.8f, 0.75f, 0.7f, 1.0f), 20);
                }
            }

            // Lure Stalkers & Runners to impact point!
            EmitAcousticNoise(proj.Position, proj.IsMolotov ? 38.0f : 24.0f, false);
        }
    }

    // -------------------------------------------------------------------------
    // 4. Echo Companion AI Navigation & Dynamic Combat Assist
    // -------------------------------------------------------------------------
    {
        m_Echo.IsCrouching = m_IsCrouching;
        Vec3 toPlayer = playerPos - m_Echo.Position;
        toPlayer.y = 0.0f;
        float distToPlayer = toPlayer.Length();

        float followDist = m_IsCrouching ? 1.8f : 2.5f;
        float echoSpeed = m_IsCrouching ? 1.8f : 3.8f;

        if (distToPlayer > followDist + 0.4f) {
            Vec3 moveDir = ComputeNavSteer(m_Echo.Position, playerPos);
            m_Echo.Position.x += moveDir.x * echoSpeed * deltaTime;
            m_Echo.Position.z += moveDir.z * echoSpeed * deltaTime;
            m_Echo.StrideTimer += deltaTime * (m_IsCrouching ? 4.5f : 7.5f);
            m_Echo.Yaw = ToDegrees(std::atan2(moveDir.x, moveDir.z));
        }

        m_Echo.Position.y = terrain ? terrain->GetHeightAt(m_Echo.Position.x, m_Echo.Position.z) : -0.45f;

        // Echo Dialogue Warning System
        m_Echo.BrickThrowCooldown -= deltaTime;
        for (const auto& inf : m_Infected) {
            if (!inf.Alive) continue;
            float d = (inf.Position - playerPos).Length();
            if (d < 12.0f && m_SubtitleTimer <= 0.0f) {
                if (inf.Type == InfectedType::Stalker) {
                    TriggerSubtitle("ECHO", "Stalker ahead... keep your head down.", 4.0f);
                } else if (inf.State == InfectedAIState::SprintChasing) {
                    TriggerSubtitle("ECHO", "Watch out! One's coming fast!", 3.0f);
                }
                break;
            }
        }

        // Echo Combat Assist: Throws brick to stun charging infected
        if (m_Echo.BrickThrowCooldown <= 0.0f) {
            for (auto& inf : m_Infected) {
                if (!inf.Alive || inf.State != InfectedAIState::SprintChasing) continue;
                float d = (inf.Position - m_Echo.Position).Length();
                if (d < 8.5f && d > 2.0f) {
                    m_Echo.BrickThrowCooldown = 9.0f;
                    inf.State = InfectedAIState::Staggered;
                    inf.StaggerTimer = 1.4f;
                    if (audio) audio->PlayUrnShatter(inf.Position);
                    TriggerSubtitle("ECHO", "Brick out! Hit 'em now!", 2.5f);
                    break;
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // 5. Infected Senses, Stealth Awareness & Combat AI
    // -------------------------------------------------------------------------
    for (size_t i = 0; i < m_Infected.size(); ++i) {
        InfectedEntity& inf = m_Infected[i];
        if (!inf.Alive) continue;

        if (inf.HitFlashTimer > 0.0f) inf.HitFlashTimer = std::max(0.0f, inf.HitFlashTimer - deltaTime);
        if (inf.StaggerTimer > 0.0f)  inf.StaggerTimer  = std::max(0.0f, inf.StaggerTimer - deltaTime);
        if (inf.AttackCooldown > 0.0f)inf.AttackCooldown= std::max(0.0f, inf.AttackCooldown - deltaTime);

        Vec3 toPlayer = playerPos - inf.Position;
        float distToPlayer = toPlayer.Length();

        // Stagger State
        if (inf.StaggerTimer > 0.0f) {
            continue;
        }

        // Stalker Echolocation Audio Pulse
        if (inf.Type == InfectedType::Stalker) {
            inf.ClickChitterTimer -= deltaTime;
            if (inf.ClickChitterTimer <= 0.0f) {
                inf.ClickChitterTimer = 2.4f + static_cast<float>(rand() % 150) * 0.01f;
                if (distToPlayer < 28.0f && audio) {
                    audio->PlayDryFire(); // Rapid clicking cue
                }
            }
        }

        // ---------------------------------------------------------------------
        // Senses: Occlusion-Aware Line of Sight & Acoustic Hearing
        // ---------------------------------------------------------------------
        const Vec3 eyePos = inf.Position + Vec3{0.0f, 1.55f, 0.0f};
        const Vec3 targetChestPos = playerPos + Vec3{0.0f, m_IsCrouching ? 0.72f : 1.38f, 0.0f};
        const bool hasLOS = HasLineOfSight(eyePos, targetChestPos);
        const float coverMult = (m_InCover && Vec3::Dot(toPlayer.Normalized(), m_CoverWallNormal) < -0.2f) ? 0.15f : 1.0f;

        if (playerAlive && !m_IsGrappledByStalker) {
            if (inf.Type == InfectedType::Feral || inf.Type == InfectedType::Behemoth) {
                float infYawRad = ToRadians(inf.Yaw);
                Vec3 infFwd(std::sin(infYawRad), 0.0f, std::cos(infYawRad));
                float dotView = Vec3::Dot(infFwd, toPlayer.Normalized());

                const float sightDist = m_InCover ? 8.5f : (m_IsCrouching ? 12.0f : 24.0f);
                bool inSightCone = hasLOS && (dotView > 0.35f && distToPlayer < sightDist);
                if (hasLOS && m_FlashlightOn && distToPlayer < 20.0f && dotView > 0.4f) {
                    inSightCone = true;
                }

                if (inSightCone) {
                    const float rate = (m_IsCrouching ? 1.2f : 2.8f) * coverMult;
                    inf.AwarenessMeter = std::min(1.0f, inf.AwarenessMeter + deltaTime * rate);
                    if (inf.AwarenessMeter >= 1.0f && inf.State != InfectedAIState::SprintChasing) {
                        inf.State = InfectedAIState::SprintChasing;
                        inf.MoveTarget = playerPos;
                        TriggerSubtitle(inf.Type == InfectedType::Behemoth ? "BLOATER" : "RUNNER",
                                        inf.Type == InfectedType::Behemoth ? "*HEAVY SPORE ROAR*" : "*FERAL AGONIZED SCREECH*", 2.5f);
                    }
                } else {
                    inf.AwarenessMeter = std::max(0.0f, inf.AwarenessMeter - deltaTime * (hasLOS ? 0.35f : 0.65f));
                }
            } else if (inf.Type == InfectedType::Stalker) {
                bool playerMakingFootstepNoise = camera.IsMoving() && !m_IsCrouching;
                if (playerMakingFootstepNoise && distToPlayer < (camera.IsSprinting() ? 22.0f : 12.0f)) {
                    inf.LastSoundPos = playerPos;
                    inf.MoveTarget = playerPos;
                    inf.State = InfectedAIState::SprintChasing;
                    inf.AwarenessMeter = 1.0f;
                }
            }
        }

        // ---------------------------------------------------------------------
        // AI State Machine Execution (with NavGrid Obstacle Steering)
        // ---------------------------------------------------------------------
        if (inf.State == InfectedAIState::SprintChasing) {
            inf.MoveTarget = playerPos;
            Vec3 toTarget = inf.MoveTarget - inf.Position;
            toTarget.y = 0.0f;
            float d = toTarget.Length();

            float sprintSpeed = (inf.Type == InfectedType::Behemoth) ? 2.8f : (inf.Type == InfectedType::Stalker ? 4.8f : 5.4f);
            if (d > 0.8f) {
                Vec3 dir = ComputeNavSteer(inf.Position, inf.MoveTarget);
                inf.Position.x += dir.x * sprintSpeed * deltaTime;
                inf.Position.z += dir.z * sprintSpeed * deltaTime;
                inf.Yaw = ToDegrees(std::atan2(dir.x, dir.z));
                inf.StrideTimer += deltaTime * 9.5f;
            }

            // Behemoth ranged toxic spore throw
            if (inf.Type == InfectedType::Behemoth && d >= 4.2f && d <= 14.5f && hasLOS && m_BehemothSporeTimer <= 0.0f && playerAlive) {
                m_BehemothSporeTimer = 4.2f;
                ThrownProjectile spore;
                Vec3 throwDir = (targetChestPos - eyePos).Normalized();
                spore.Position = eyePos + throwDir * 0.7f;
                spore.Velocity = throwDir * 12.5f + Vec3{0.0f, 3.6f, 0.0f};
                spore.Type = ScavengeType::Alcohol;
                spore.IsSporeBomb = true;
                spore.Life = 2.6f;
                spore.Active = true;
                m_Projectiles.push_back(spore);
                if (audio) audio->PlaySpellCast(eyePos, 0.9f);
            }

            // Attack Strike or Stalker Neck Bite
            if (d < 1.45f && inf.AttackCooldown <= 0.0f && playerAlive && m_DodgeTimer <= 0.0f && combat) {
                inf.AttackCooldown = 1.8f;
                if (inf.Type == InfectedType::Stalker) {
                    m_IsGrappledByStalker = true;
                    m_GrappleAttackerIdx = static_cast<int>(i);
                    m_GrappleQTETimer = 1.35f;
                    if (audio) audio->PlayDummyHit(inf.Position, true);
                    TriggerSubtitle("STALKER", "*ECHOLOCATING CHATTER SCREAM*", 2.0f);
                } else {
                    float swipeDmg = (inf.Type == InfectedType::Behemoth) ? 55.0f : 24.0f;
                    combat->DamagePlayer(swipeDmg, toTarget.Normalized() * 0.4f, camera);
                    if (audio) audio->PlayDummyHit(playerPos, false);
                }
            }
        } else if (inf.State == InfectedAIState::InvestigatingSound) {
            Vec3 toSound = inf.MoveTarget - inf.Position;
            toSound.y = 0.0f;
            float d = toSound.Length();
            if (d > 0.8f) {
                Vec3 dir = ComputeNavSteer(inf.Position, inf.MoveTarget);
                inf.Position.x += dir.x * 2.2f * deltaTime;
                inf.Position.z += dir.z * 2.2f * deltaTime;
                inf.Yaw = ToDegrees(std::atan2(dir.x, dir.z));
                inf.StrideTimer += deltaTime * 3.5f;
            } else {
                inf.SoundInvestigateTimer -= deltaTime;
                if (inf.SoundInvestigateTimer <= 0.0f) {
                    inf.State = InfectedAIState::PatrolSearching;
                }
            }
        } else if (inf.State == InfectedAIState::PatrolSearching) {
            inf.WanderTimer -= deltaTime;
            if (inf.WanderTimer <= 0.0f) {
                inf.WanderTimer = 4.0f + static_cast<float>(rand() % 300) * 0.01f;
                inf.WanderAngle = static_cast<float>(rand() % 360);
                float rad = ToRadians(inf.WanderAngle);
                inf.MoveTarget = inf.Position + Vec3(std::sin(rad) * 4.5f, 0.0f, std::cos(rad) * 4.5f);
            }
            Vec3 toWander = inf.MoveTarget - inf.Position;
            toWander.y = 0.0f;
            float d = toWander.Length();
            if (d > 0.4f) {
                Vec3 dir = ComputeNavSteer(inf.Position, inf.MoveTarget);
                inf.Position.x += dir.x * 1.2f * deltaTime;
                inf.Position.z += dir.z * 1.2f * deltaTime;
                inf.Yaw = ToDegrees(std::atan2(dir.x, dir.z));
                inf.StrideTimer += deltaTime * 2.2f;
            }
        }

        inf.Position.y = terrain ? terrain->GetHeightAt(inf.Position.x, inf.Position.z) : -0.45f;
    }

    // -------------------------------------------------------------------------
    // 6. Scavenge Item Pickup Collection (within 1.8m)
    // -------------------------------------------------------------------------
    for (auto& item : m_Pickups) {
        if (!item.Active) continue;
        item.BobPhase += deltaTime * 2.5f;
        float d = (playerPos - item.Position).Length();
        if (d < 1.8f) {
            bool collected = false;
            if (item.Type == ScavengeType::Rag && m_Inventory.Rags < 6) { m_Inventory.Rags++; collected = true; }
            else if (item.Type == ScavengeType::Alcohol && m_Inventory.Alcohol < 6) { m_Inventory.Alcohol++; collected = true; }
            else if (item.Type == ScavengeType::Blade && m_Inventory.Blades < 6) { m_Inventory.Blades++; collected = true; }
            else if (item.Type == ScavengeType::Binding && m_Inventory.Bindings < 6) { m_Inventory.Bindings++; collected = true; }
            else if (item.Type == ScavengeType::Sugar && m_Inventory.Sugar < 6) { m_Inventory.Sugar++; collected = true; }
            else if (item.Type == ScavengeType::ExplosivePowder && m_Inventory.Explosives < 6) { m_Inventory.Explosives++; collected = true; }
            else if (item.Type == ScavengeType::RevolverAmmo) { m_Inventory.RevolverAmmo += item.Amount; collected = true; }
            else if (item.Type == ScavengeType::Shiv && m_Inventory.Shivs < 3) { m_Inventory.Shivs++; collected = true; }
            else if (item.Type == ScavengeType::Brick && m_Inventory.BricksOrBottles < 1) { m_Inventory.BricksOrBottles++; collected = true; }

            if (collected) {
                item.Active = false;
                if (audio) audio->PlayRelicCommune();
                TriggerSubtitle("SCAVENGED", item.Label, 2.5f);
            }
        }
    }
}

void SurvivalSystem::Render3D(unsigned int shaderProgram, int locModel, int locMetallic, int locRoughness,
                                int locAO, int locEmissive, int locUseTriplanar,
                                const Camera3D& camera, bool isShadowPass) {
    if (!m_Enabled || !m_Initialized) return;

    int locUseORM = isShadowPass ? -1 : glGetUniformLocation(shaderProgram, "uUseMetallicRoughnessMap");
    if (locUseTriplanar >= 0) glUniform1f(locUseTriplanar, 0.0f);
    if (locUseORM >= 0)       glUniform1f(locUseORM, 0.0f);
    if (m_TexFlatNormal) m_TexFlatNormal->Bind(1);

    auto drawPart = [&](const std::shared_ptr<Model>& mesh, const Mat4& mat,
                        Texture2D* tex, float metallic, float roughness, float emissive) {
        if (!mesh || !mesh->IsLoaded()) return;
        if (!isShadowPass) {
            if (locUseORM >= 0) glUniform1f(locUseORM, 0.0f);
            if (m_TexFlatNormal) m_TexFlatNormal->Bind(1);
            if (tex) tex->Bind(0);
            if (locMetallic >= 0)  glUniform1f(locMetallic, metallic);
            if (locRoughness >= 0) glUniform1f(locRoughness, roughness);
            if (locAO >= 0)        glUniform1f(locAO, 1.0f);
            if (locEmissive >= 0)  glUniform1f(locEmissive, emissive);
        }
        glUniformMatrix4fv(locModel, 1, GL_FALSE, mat.Data());
        mesh->Draw();
    };

    // -------------------------------------------------------------------------
    // 1. Render Echo Companion (Petite scale 0.82x, Jacket, Dark Pants)
    // -------------------------------------------------------------------------
    {
        float phase = m_Echo.StrideTimer;
        float bob = std::abs(std::sin(phase)) * 0.03f;
        float crouchDrop = m_Echo.IsCrouching ? -0.35f : 0.0f;

        Mat4 root = Mat4::Translation({m_Echo.Position.x, m_Echo.Position.y + bob + crouchDrop, m_Echo.Position.z}) *
                    Mat4::RotateY(ToRadians(m_Echo.Yaw)) *
                    Mat4::Scale({0.82f, 0.82f, 0.82f});

        Mat4 pelvisMat = root * Mat4::Translation({0.0f, 0.95f, 0.0f});
        drawPart(m_MeshPelvis, pelvisMat, m_TexDarkCloth.get(), 0.35f, 0.65f, 0.0f);

        Mat4 spineMat = pelvisMat * Mat4::Translation({0.0f, 0.12f, 0.0f});
        drawPart(m_MeshSpine, spineMat, m_TexEchoShirt.get(), 0.20f, 0.75f, 0.0f);

        Mat4 chestMat = spineMat * Mat4::Translation({0.0f, 0.18f, 0.0f});
        drawPart(m_MeshChest, chestMat, m_TexEchoShirt.get(), 0.20f, 0.75f, 0.0f);

        Mat4 headMat = chestMat * Mat4::Translation({0.0f, 0.28f, 0.0f});
        drawPart(m_MeshHead, headMat, m_TexRunnerFlesh.get(), 0.10f, 0.80f, 0.0f);

        // Echo Arms & Legs
        float legSwing = std::sin(phase) * 0.50f;
        Mat4 hipL = pelvisMat * Mat4::Translation({-0.10f, -0.04f, 0.0f}) * Mat4::RotateX(legSwing);
        drawPart(m_MeshThighL, hipL, m_TexDarkCloth.get(), 0.35f, 0.65f, 0.0f);
        Mat4 calfL = hipL * Mat4::Translation({-0.03f, -0.32f, 0.02f});
        drawPart(m_MeshCalfL, calfL, m_TexDarkCloth.get(), 0.35f, 0.65f, 0.0f);

        Mat4 hipR = pelvisMat * Mat4::Translation({ 0.10f, -0.04f, 0.0f}) * Mat4::RotateX(-legSwing);
        drawPart(m_MeshThighR, hipR, m_TexDarkCloth.get(), 0.35f, 0.65f, 0.0f);
        Mat4 calfR = hipR * Mat4::Translation({ 0.03f, -0.32f, 0.02f});
        drawPart(m_MeshCalfR, calfR, m_TexDarkCloth.get(), 0.35f, 0.65f, 0.0f);
    }

    // -------------------------------------------------------------------------
    // 2. Render Infected (Runners, Stalkers & Bloater)
    // -------------------------------------------------------------------------
    for (const auto& inf : m_Infected) {
        if (!inf.Alive) continue;

        Texture2D* skinTex = (inf.Type == InfectedType::Stalker) ? m_TexStalkerSpore.get() : m_TexRunnerFlesh.get();
        float hitGlow = (inf.HitFlashTimer > 0.0f) ? 3.0f : (inf.BurningTimer > 0.0f ? 2.5f : 0.0f);
        float phase = inf.StrideTimer;
        float bob = std::abs(std::sin(phase)) * 0.035f;

        float modelScale = (inf.Type == InfectedType::Behemoth) ? 1.45f : 1.0f;
        Mat4 root = Mat4::Translation({inf.Position.x, inf.Position.y + bob, inf.Position.z}) *
                    Mat4::RotateY(ToRadians(inf.Yaw)) *
                    Mat4::Scale({modelScale, modelScale, modelScale});

        // Stalker Hunchback Pose
        float spineTilt = (inf.Type == InfectedType::Stalker) ? 0.35f : 0.08f;
        Mat4 pelvisMat = root * Mat4::Translation({0.0f, 0.97f, 0.0f});
        drawPart(m_MeshPelvis, pelvisMat, skinTex, 0.15f, 0.85f, hitGlow);

        Mat4 spineMat = pelvisMat * Mat4::Translation({0.0f, 0.13f, 0.0f}) * Mat4::RotateX(spineTilt);
        drawPart(m_MeshSpine, spineMat, skinTex, 0.15f, 0.85f, hitGlow);

        Mat4 chestMat = spineMat * Mat4::Translation({0.0f, 0.19f, 0.0f}) * Mat4::RotateX(spineTilt * 0.5f);
        drawPart(m_MeshChest, chestMat, skinTex, 0.15f, 0.85f, hitGlow);

        // Stalker Mushroom Fungal Split Head
        float headScale = (inf.Type == InfectedType::Stalker) ? 1.45f : 1.0f;
        float headTwitch = (inf.Type == InfectedType::Stalker) ? (std::sin(phase * 4.0f) * 0.18f) : 0.0f;
        Mat4 headMat = chestMat * Mat4::Translation({0.0f, 0.30f, 0.0f}) *
                       Mat4::RotateZ(headTwitch) *
                       Mat4::Scale({headScale, headScale * 1.15f, headScale * 1.25f});
        drawPart(m_MeshHead, headMat, m_TexStalkerSpore.get(), 0.10f, 0.90f, hitGlow + (inf.Type == InfectedType::Stalker ? 0.35f : 0.0f));

        // Claw Arms
        float armFwd = (inf.State == InfectedAIState::SprintChasing) ? -0.85f : -0.25f;
        Mat4 armL = chestMat * Mat4::Translation({-0.26f, 0.20f, 0.08f}) * Mat4::RotateX(armFwd);
        drawPart(m_MeshUpperArmL, armL, skinTex, 0.15f, 0.85f, hitGlow);
        Mat4 armR = chestMat * Mat4::Translation({ 0.26f, 0.20f, 0.08f}) * Mat4::RotateX(armFwd);
        drawPart(m_MeshUpperArmR, armR, skinTex, 0.15f, 0.85f, hitGlow);

        // Legs
        float legSwing = std::sin(phase) * 0.60f;
        Mat4 hipL = pelvisMat * Mat4::Translation({-0.11f, -0.04f, 0.0f}) * Mat4::RotateX(legSwing);
        drawPart(m_MeshThighL, hipL, skinTex, 0.15f, 0.85f, hitGlow);
        Mat4 hipR = pelvisMat * Mat4::Translation({ 0.11f, -0.04f, 0.0f}) * Mat4::RotateX(-legSwing);
        drawPart(m_MeshThighR, hipR, skinTex, 0.15f, 0.85f, hitGlow);
    }

    // -------------------------------------------------------------------------
    // 3. Render 3D Scavenge Pickups (Scissors, Cloth, Bottles with gentle bob)
    // -------------------------------------------------------------------------
    if (m_PropBrick && m_PropBrick->IsLoaded()) {
        for (const auto& item : m_Pickups) {
            if (!item.Active) continue;
            float hover = std::sin(item.BobPhase) * 0.04f;
            Mat4 itemMat = Mat4::Translation({item.Position.x, item.Position.y + hover, item.Position.z}) *
                           Mat4::RotateY(item.BobPhase * 0.8f) *
                           Mat4::Scale({0.45f, 0.45f, 0.45f});
            glUniformMatrix4fv(locModel, 1, GL_FALSE, itemMat.Data());
            if (!isShadowPass) {
                m_PropBrick->BindCustomTextures();
                if (locMetallic >= 0)  glUniform1f(locMetallic, 0.2f);
                if (locRoughness >= 0) glUniform1f(locRoughness, 0.7f);
                if (locEmissive >= 0)  glUniform1f(locEmissive, 0.25f);
            }
            m_PropBrick->Draw(shaderProgram);
        }
    }

    // -------------------------------------------------------------------------
    // 4. Render Active Thrown Projectiles (Bricks, Molotovs, Nail Bombs, Spore Bombs)
    // -------------------------------------------------------------------------
    for (const auto& proj : m_Projectiles) {
        if (!proj.Active) continue;
        float pulse = proj.IsNailBomb ? (1.2f + 1.4f * std::abs(std::sin(m_TotalTime * 9.0f)))
                    : (proj.IsMolotov ? 2.5f : (proj.IsSporeBomb ? 1.8f : 0.15f));
        float rad = proj.IsSporeBomb ? 0.55f : (proj.IsNailBomb ? 0.42f : 0.36f);
        Mat4 projMat = Mat4::Translation(proj.Position) *
                       Mat4::RotateY(m_TotalTime * ((proj.IsNailBomb && proj.FuseTimer <= 0.0f) ? 0.0f : 4.5f)) *
                       Mat4::Scale({rad, rad, rad});
        Texture2D* tex = proj.IsSporeBomb ? m_TexStalkerSpore.get()
                       : (proj.IsNailBomb ? m_TexRunnerFlesh.get() : m_TexDarkCloth.get());
        drawPart(m_MeshHead, projMat, tex, proj.IsNailBomb ? 0.7f : 0.15f, 0.45f, pulse);
    }

    if (locUseORM >= 0) glUniform1f(locUseORM, 0.0f);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    (void)camera;
}

void SurvivalSystem::RenderHUD(const Camera3D& camera, const Mat4& view, const Mat4& projection,
                                 CombatSystem* combat, float screenWidth, float screenHeight) {
    if (!m_Enabled || !m_Initialized) return;
    if (!ImGui::GetCurrentContext()) return;

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    Vec3 playerPos = camera.GetPlayerPosition();
    Mat4 viewProj = projection * view;

    // -------------------------------------------------------------------------
    // 0. No permanent letterbox bars in gameplay (TLOU shows them only in cutscenes)
    float barHeight = 0.0f;

    // -------------------------------------------------------------------------
    // 1. Chapter Title & Objective Ribbon (Top-Left)
    // -------------------------------------------------------------------------
    if (m_ChapterBannerTimer > 0.0f) {
        float alpha = std::clamp(m_ChapterBannerTimer / 2.0f, 0.0f, 1.0f);
        dl->AddText(ImVec2(32.0f, barHeight + 14.0f), ImColor(1.0f, 0.85f, 0.35f, alpha), m_ChapterTitle.c_str());
        dl->AddText(ImVec2(32.0f, barHeight + 36.0f), ImColor(0.85f, 0.88f, 0.92f, alpha * 0.9f), m_CurrentObjective.c_str());
    }

    // -------------------------------------------------------------------------
    // 2. Listen Mode / Sonar Vision Highlighting (`[X]` Key)
    // -------------------------------------------------------------------------
    if (m_ListenModeActive) {
        // Subtle grey vignette + sonar icon
        dl->AddRectFilled(ImVec2(0, 0), ImVec2(screenWidth, screenHeight), IM_COL32(15, 20, 25, 65));
        SurvivalHUD::DrawIconListenSonar(dl, ImVec2(screenWidth * 0.5f - 82.0f, barHeight + 23.0f), 18.0f,
                                         IM_COL32(215, 240, 255, 215), static_cast<float>(ImGui::GetTime()));
        SurvivalHUD::DrawShadowText(dl, ImVec2(screenWidth * 0.5f - 62.0f, barHeight + 16.0f),
                                    IM_COL32(220, 242, 255, 230), "LISTEN MODE");

        for (const auto& inf : m_Infected) {
            if (!inf.Alive) continue;
            float d = (inf.Position - playerPos).Length();
            if (d > 35.0f) continue;

            Vec3 worldHead = inf.Position + Vec3(0, 1.4f, 0);
            Vec4 clip = viewProj * Vec4(worldHead.x, worldHead.y, worldHead.z, 1.0f);
            if (clip.w <= 0.1f) continue;

            float nx = clip.x / clip.w, ny = clip.y / clip.w;
            if (nx < -1.1f || nx > 1.1f || ny < -1.1f || ny > 1.1f) continue;

            float sx = (nx * 0.5f + 0.5f) * screenWidth;
            float sy = (1.0f - (ny * 0.5f + 0.5f)) * screenHeight;

            // Acoustic pulse circle through walls
            float pulse = (std::sin(ImGui::GetTime() * 6.0f) * 0.5f + 0.5f) * 6.0f + 16.0f;
            dl->AddCircle(ImVec2(sx, sy), pulse, IM_COL32(220, 245, 255, 180), 24, 2.0f);
            dl->AddCircleFilled(ImVec2(sx, sy), 5.0f, IM_COL32(255, 255, 255, 220));

            std::string typeTag = (inf.Type == InfectedType::Stalker) ? "STALKER [BLIND]" : "RUNNER";
            dl->AddText(ImVec2(sx - 30.0f, sy - 24.0f), IM_COL32(220, 245, 255, 220), typeTag.c_str());
        }
    }

    // -------------------------------------------------------------------------
    // 3. Stealth Awareness Meter (Curved Suspicion Arc)
    // -------------------------------------------------------------------------
    float maxAwareness = 0.0f;
    for (const auto& inf : m_Infected) {
        if (!inf.Alive) continue;
        maxAwareness = std::max(maxAwareness, inf.AwarenessMeter);
    }
    if (maxAwareness > 0.05f) {
        float centerX = screenWidth * 0.5f;
        float centerY = screenHeight * 0.5f;
        float radius = 54.0f;
        ImU32 arcCol = (maxAwareness >= 0.95f) ? IM_COL32(255, 35, 35, 240) :
                       ((maxAwareness >= 0.50f) ? IM_COL32(255, 205, 45, 220) : IM_COL32(240, 240, 240, 180));
        dl->AddCircle(ImVec2(centerX, centerY), radius, arcCol, 36, 3.5f * maxAwareness);
    }

    // -------------------------------------------------------------------------
    // 4. Stalker Grapple Lethal QTE Notification
    // -------------------------------------------------------------------------
    if (m_IsGrappledByStalker) {
        float centerX = screenWidth * 0.5f;
        float centerY = screenHeight * 0.55f;
        dl->AddRectFilled(ImVec2(centerX - 180.0f, centerY - 32.0f), ImVec2(centerX + 180.0f, centerY + 36.0f), IM_COL32(180, 20, 20, 220), 8.0f);
        if (m_Inventory.Shivs > 0) {
            dl->AddText(ImVec2(centerX - 120.0f, centerY - 14.0f), IM_COL32(255, 255, 255, 255), "PRESS [ F ] TO COUNTER WITH SHIV!");
        } else {
            dl->AddText(ImVec2(centerX - 140.0f, centerY - 14.0f), IM_COL32(255, 255, 255, 255), "NO SHIV! STALKER FATAL BITE IMMINENT!");
        }
    }

    // -------------------------------------------------------------------------
    // 5. Minimal Bottom-Right Survival Inventory & Ammo HUD (Vector Icons + Segmented Health Ring)
    // -------------------------------------------------------------------------
    const float hpFrac = (combat && combat->GetPlayerMaxHealth() > 0.0f)
        ? std::clamp(combat->GetPlayerHealth() / combat->GetPlayerMaxHealth(), 0.0f, 1.0f)
        : 1.0f;
    const char* meleeName = (m_Inventory.HeldMelee == MeleeWeaponType::UpgradedSpikedPlank) ? "SPIKED PLANK" :
                            (m_Inventory.HeldMelee == MeleeWeaponType::WoodenPlank2x4 ? "2x4 PLANK" : "BARE FISTS");
    const bool isSpiked = (m_Inventory.HeldMelee == MeleeWeaponType::UpgradedSpikedPlank);
    const int loadedRounds = std::min(6, m_Inventory.RevolverAmmo);
    const int reserveRounds = std::max(0, m_Inventory.RevolverAmmo - loadedRounds);

    SurvivalHUD::DrawSurvivalBottomRightCluster(
        dl, 0.0f, 0.0f, screenWidth, screenHeight,
        hpFrac,
        "REVOLVER",
        loadedRounds,
        reserveRounds,
        true,
        meleeName,
        m_Inventory.MeleeDurability,
        m_Inventory.MeleeMaxDurability,
        isSpiked,
        m_Inventory.HealthKits,
        m_Inventory.Shivs
    );

    // -------------------------------------------------------------------------
    // 6. Interactive Context Action Prompts (Bottom-Center)
    // -------------------------------------------------------------------------
    float promptY = screenHeight - barHeight - 75.0f;
    for (size_t i = 0; i < m_Infected.size(); ++i) {
        const auto& inf = m_Infected[i];
        if (!inf.Alive) continue;
        float d = (inf.Position - playerPos).Length();
        if (d <= 2.1f && inf.State != InfectedAIState::SprintChasing) {
            std::string promptText = (inf.Type == InfectedType::Stalker) ?
                "[ E ]  STEALTH SHIV TAKEDOWN  (REQUIRES 1 SHIV)" :
                "[ E ]  SILENT STEALTH STRANGLE";
            ImVec2 pSize = ImGui::CalcTextSize(promptText.c_str());
            float px = (screenWidth - pSize.x) * 0.5f;

            dl->AddRectFilled(ImVec2(px - 14.0f, promptY - 4.0f), ImVec2(px + pSize.x + 14.0f, promptY + pSize.y + 6.0f), IM_COL32(10, 14, 20, 220), 4.0f);
            dl->AddText(ImVec2(px, promptY), IM_COL32(255, 235, 180, 255), promptText.c_str());
            break;
        }
    }

    // -------------------------------------------------------------------------
    // 7. Cinematic Lower-Third Dialogue Subtitles
    // -------------------------------------------------------------------------
    if (m_SubtitleTimer > 0.0f && !m_ActiveSubtitle.empty()) {
        std::string fullSub = m_SubtitleSpeaker.empty() ? m_ActiveSubtitle : (m_SubtitleSpeaker + ":  " + m_ActiveSubtitle);
        ImVec2 sSize = ImGui::CalcTextSize(fullSub.c_str());
        float sx = (screenWidth - sSize.x) * 0.5f;
        float sy = screenHeight - barHeight - 38.0f;

        // Multi-pass drop shadow for 100% legibility in dark or bright scenes
        dl->AddText(ImVec2(sx + 1.5f, sy + 1.5f), IM_COL32(0, 0, 0, 255), fullSub.c_str());
        dl->AddText(ImVec2(sx, sy), IM_COL32(255, 255, 255, 255), fullSub.c_str());
    }

    // -------------------------------------------------------------------------
    // 8. Real-Time Backpack & Crafting Screen (`[Tab]` Key)
    // -------------------------------------------------------------------------
    if (m_BackpackOpen) {
        float bpW = 540.0f;
        float bpH = 340.0f;
        float bpX = (screenWidth - bpW) * 0.5f;
        float bpY = (screenHeight - bpH) * 0.5f;

        dl->AddRectFilled(ImVec2(bpX, bpY), ImVec2(bpX + bpW, bpY + bpH), IM_COL32(14, 18, 24, 240), 8.0f);
        dl->AddRect(ImVec2(bpX, bpY), ImVec2(bpX + bpW, bpY + bpH), IM_COL32(85, 110, 140, 210), 8.0f, 0, 1.5f);

        dl->AddText(ImVec2(bpX + 24.0f, bpY + 18.0f), IM_COL32(255, 235, 180, 255), "SURVIVAL BACKPACK  //  CRAFTING & INVENTORY (REAL-TIME)");

        // Raw Ingredients Display
        char matsBuf[256];
        std::snprintf(matsBuf, sizeof(matsBuf), "RAGS: %d/6   ALCOHOL: %d/6   BLADES: %d/6   BINDINGS: %d/6   SUGAR: %d/6   EXPLOSIVES: %d/6",
                      m_Inventory.Rags, m_Inventory.Alcohol, m_Inventory.Blades, m_Inventory.Bindings, m_Inventory.Sugar, m_Inventory.Explosives);
        dl->AddText(ImVec2(bpX + 24.0f, bpY + 44.0f), IM_COL32(165, 185, 205, 230), matsBuf);

        // Craftable Item Buttons
        struct CraftEntry {
            CraftableItem Item;
            const char* Name;
            const char* Cost;
            const char* Key;
            bool CanCraft;
        };
        CraftEntry entries[5] = {
            { CraftableItem::HealthKit,    "HEALTH KIT",      "[1 RAG + 1 ALCOHOL]",      "[ 1 ]", (m_Inventory.Rags >= 1 && m_Inventory.Alcohol >= 1) },
            { CraftableItem::Shiv,         "SHIV",            "[1 BLADE + 1 BINDING]",    "[ 2 ]", (m_Inventory.Blades >= 1 && m_Inventory.Bindings >= 1) },
            { CraftableItem::Molotov,      "MOLOTOV BOMB",    "[1 RAG + 1 ALCOHOL]",      "[ 3 ]", (m_Inventory.Rags >= 1 && m_Inventory.Alcohol >= 1) },
            { CraftableItem::NailBomb,     "NAIL BOMB",       "[1 BLADE + 1 EXPLOSIVE]",  "[ 4 ]", (m_Inventory.Blades >= 1 && m_Inventory.Explosives >= 1) },
            { CraftableItem::UpgradedMelee,"UPGRADE 2x4 PLANK","[1 BLADE + 1 BINDING]",   "[ 5 ]", (m_Inventory.Blades >= 1 && m_Inventory.Bindings >= 1 && m_Inventory.HeldMelee != MeleeWeaponType::UpgradedSpikedPlank) }
        };

        for (int i = 0; i < 5; ++i) {
            float rowY = bpY + 80.0f + i * 48.0f;
            ImU32 bgCol = entries[i].CanCraft ? IM_COL32(28, 42, 58, 220) : IM_COL32(20, 24, 30, 180);
            dl->AddRectFilled(ImVec2(bpX + 24.0f, rowY), ImVec2(bpX + bpW - 24.0f, rowY + 40.0f), bgCol, 4.0f);

            dl->AddText(ImVec2(bpX + 36.0f, rowY + 12.0f), entries[i].CanCraft ? IM_COL32(255, 235, 190, 255) : IM_COL32(120, 130, 140, 200), entries[i].Name);
            dl->AddText(ImVec2(bpX + 210.0f, rowY + 12.0f), IM_COL32(150, 175, 200, 220), entries[i].Cost);

            std::string keyPrompt = std::string(entries[i].Key) + " CRAFT";
            dl->AddText(ImVec2(bpX + bpW - 110.0f, rowY + 12.0f), entries[i].CanCraft ? IM_COL32(75, 225, 125, 255) : IM_COL32(90, 95, 100, 180), keyPrompt.c_str());
        }

        dl->AddText(ImVec2(bpX + 24.0f, bpY + bpH - 24.0f), IM_COL32(140, 160, 180, 200), "Press [ 1 - 5 ] to Craft Item  |  [ B ] to Close Backpack  |  [ C ] Crouch  [ Q ] Cover  [ X ] Listen");
    }

    // Readable Story Note Modal Overlay
    if (m_StoryNoteOpen) {
        const float noteW = 560.0f;
        const float noteH = 340.0f;
        const float nx = (screenWidth - noteW) * 0.5f;
        const float ny = (screenHeight - noteH) * 0.5f;
        dl->AddRectFilled(ImVec2(0, 0), ImVec2(screenWidth, screenHeight), IM_COL32(5, 7, 10, 165));
        dl->AddRectFilled(ImVec2(nx, ny), ImVec2(nx + noteW, ny + noteH), IM_COL32(28, 26, 22, 245), 8.0f);
        dl->AddRect(ImVec2(nx, ny), ImVec2(nx + noteW, ny + noteH), IM_COL32(190, 172, 130, 220), 8.0f, 0, 2.0f);
        dl->AddText(ImVec2(nx + 28.0f, ny + 24.0f), IM_COL32(245, 215, 135, 255), m_ActiveStoryNoteTitle.c_str());
        dl->AddLine(ImVec2(nx + 28.0f, ny + 52.0f), ImVec2(nx + noteW - 28.0f, ny + 52.0f), IM_COL32(180, 165, 130, 140), 1.0f);
        dl->AddText(nullptr, 16.0f, ImVec2(nx + 28.0f, ny + 72.0f), IM_COL32(235, 232, 222, 255),
                    m_ActiveStoryNoteBody.c_str(), nullptr, noteW - 56.0f);
        dl->AddText(ImVec2(nx + 28.0f, ny + noteH - 34.0f), IM_COL32(165, 175, 185, 225), "[E / ESC] Close Note");
    }

    // Player Death Checkpoint Prompt (Survival Mode)
    if (combat && combat->IsPlayerDead() && !m_StoryNoteOpen) {
        const float boxW = 460.0f;
        const float boxH = 92.0f;
        const float bx = (screenWidth - boxW) * 0.5f;
        const float by = screenHeight * 0.55f;
        dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + boxW, by + boxH), IM_COL32(24, 10, 10, 228), 6.0f);
        dl->AddRect(ImVec2(bx, by), ImVec2(bx + boxW, by + boxH), IM_COL32(215, 65, 65, 235), 6.0f, 0, 1.5f);
        dl->AddText(ImVec2(bx + 125.0f, by + 18.0f), IM_COL32(255, 120, 110, 255), "YOU WERE OVERRUN");
        dl->AddText(ImVec2(bx + 68.0f, by + 50.0f), IM_COL32(235, 230, 220, 255), "Press [ R ] to Reload Last Checkpoint");
    }
}

} // namespace Hela
