#include "SurvivalSystem.h"
#include "CombatSystem.h"
#include "../Renderer/ParticleSystem.h"
#include "../Audio/AudioEngine.h"
#include "../Renderer/Terrain.h"
#include "../Renderer/Model.h"
#include <iostream>
#include <iomanip>
#include <sstream>
#include "../Vendor/imgui/imgui.h"

namespace Hela {

TheLastOfUsSystem::TheLastOfUsSystem() = default;
TheLastOfUsSystem::~TheLastOfUsSystem() = default;

bool TheLastOfUsSystem::Initialize() {
    if (m_Initialized) return true;

    // 1. Load Humanoid Skeleton Limbs for Ellie & Infected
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

    // 3. Generate Authentic Post-Apocalyptic PBR Textures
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

    m_TexRunnerFlesh   = makeSolidTex(185, 160, 140); // Sickly infected pallor
    m_TexClickerFungus = makeSolidTex(215, 145,  35); // Yellow/orange Cordyceps fungal bloom
    m_TexEllieShirt    = makeSolidTex(165,  45,  52); // Ellie's signature red/burgundy shirt
    m_TexDarkCloth     = makeSolidTex( 42,  48,  58); // Worn denim / military webbing
    m_TexFlatNormal    = makeSolidTex(128, 128, 255); // Standard flat normal map

    m_Initialized = true;
    std::cout << "[THE LAST OF US] Survival & Narrative Cinematic Engine Initialized!" << std::endl;
    return true;
}

void TheLastOfUsSystem::TriggerSubtitle(const std::string& speaker, const std::string& text, float duration) {
    m_SubtitleSpeaker = speaker;
    m_ActiveSubtitle = text;
    m_SubtitleTimer = duration;
}

void TheLastOfUsSystem::EmitAcousticNoise(const Vec3& soundPos, float radius, bool isGunfire) {
    // Acoustic propagation: Clickers & Runners hear sounds through walls
    for (auto& inf : m_Infected) {
        if (!inf.Alive) continue;
        float d = (inf.Position - soundPos).Length();
        float effectiveRadius = (inf.Type == InfectedType::Clicker) ? (radius * 1.45f) : radius;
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

void TheLastOfUsSystem::ResetGame(Camera3D* camera, CombatSystem* combat) {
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
    m_IsGrappledByClicker = false;
    m_GrappleAttackerIdx = -1;
    m_GrappleQTETimer = 0.0f;
    m_TakedownTimer = 0.0f;
    m_TakedownVictimIdx = -1;
    m_ChapterBannerTimer = 7.0f;

    if (combat) {
        combat->HealPlayer(100.0f);
    }

    Vec3 pPos = camera ? camera->GetPlayerPosition() : Vec3(0.0f, 0.0f, 0.0f);

    // Initialize Ellie Companion 2.5m behind Joel
    m_Ellie.Position = pPos - Vec3(0.8f, 0.0f, 2.4f);
    m_Ellie.Yaw = 0.0f;
    m_Ellie.IsCrouching = false;
    m_Ellie.ActiveBark = "";
    m_Ellie.BarkTimer = 0.0f;
    m_Ellie.BrickThrowCooldown = 6.0f;

    // -------------------------------------------------------------------------
    // Spawn Infected Roster (4 Runners, 3 Clickers, 1 Bloater Boss)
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
        inf.Health = (type == InfectedType::Bloater) ? 650.0f : ((type == InfectedType::Clicker) ? 140.0f : 85.0f);
        inf.MaxHealth = inf.Health;
        inf.Alive = true;
        inf.State = (type == InfectedType::Clicker) ? InfectedAIState::PatrolSearching : InfectedAIState::DormantHunched;
        m_Infected.push_back(inf);
    };

    // Runners around street & store fronts
    addInfected("Runner (Patrol West)",  InfectedType::Runner,  {-14.5f, 0.0f, -12.0f},  45.0f);
    addInfected("Runner (Alley Scavenger)", InfectedType::Runner,  { 16.0f, 0.0f, -18.0f}, -90.0f);
    addInfected("Runner (Overpass Sentry)", InfectedType::Runner,  { -6.0f, 0.0f, -28.0f},   0.0f);
    addInfected("Runner (Apartment Floor)", InfectedType::Runner,  {  8.5f, 0.0f, -34.0f}, 120.0f);

    // Clickers patrolling dark collapsed subway tunnel & ruins
    addInfected("Clicker (Subway Entrance)", InfectedType::Clicker, { -2.0f, 0.0f, -42.0f}, -15.0f);
    addInfected("Clicker (Flooded Chamber)", InfectedType::Clicker, {  5.0f, 0.0f, -54.0f}, 180.0f);
    addInfected("Clicker (Ticket Hall)",    InfectedType::Clicker, {-12.0f, 0.0f, -62.0f},  75.0f);

    // Deep Subway Spore Room Bloater
    addInfected("Bloater (Deep Metro Boss)", InfectedType::Bloater, {  0.0f, 0.0f, -74.0f}, 180.0f);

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

    TriggerSubtitle("ELLIE", "Joel... look at this place. Nature really took the whole city back.", 5.0f);
}

void TheLastOfUsSystem::ToggleCrouch(Camera3D& camera) {
    m_IsCrouching = !m_IsCrouching;
    m_InCover = false;
    (void)camera;
}

void TheLastOfUsSystem::ToggleCover(Camera3D& camera) {
    m_InCover = !m_InCover;
    if (m_InCover) {
        m_IsCrouching = true;
        // Snap cover wall normal opposite to camera forward
        m_CoverWallNormal = Vec3(-camera.GetFront().x, 0.0f, -camera.GetFront().z).Normalized();
    }
}

void TheLastOfUsSystem::ToggleFlashlight() {
    m_FlashlightOn = !m_FlashlightOn;
}

void TheLastOfUsSystem::ToggleBackpack() {
    m_BackpackOpen = !m_BackpackOpen;
}

void TheLastOfUsSystem::ToggleListenMode(bool active) {
    m_ListenModeActive = active;
}

void TheLastOfUsSystem::TriggerDodge(Camera3D& camera) {
    if (m_DodgeTimer <= 0.0f) {
        m_DodgeTimer = 0.55f;
        camera.AddTrauma(0.12f);
    }
}

void TheLastOfUsSystem::TriggerMeleeAttack(Camera3D& camera, CombatSystem* combat, ParticleSystem* particles, AudioEngine* audio) {
    if (m_MeleeSwingTimer > 0.0f || m_IsGrappledByClicker) return;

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
            TriggerSubtitle("JOEL", "He's down.", 2.5f);
        }

        // Noise alerts nearby infected
        EmitAcousticNoise(playerPos, 14.0f, false);
    }
}

void TheLastOfUsSystem::TriggerStealthTakedown(Camera3D& camera, CombatSystem* combat, ParticleSystem* particles, AudioEngine* audio) {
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
                if (inf.Type == InfectedType::Clicker) {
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
                        TriggerSubtitle("JOEL", "Shiv's gone. Clicker down.", 2.5f);
                        return;
                    } else {
                        TriggerSubtitle("JOEL", "Need a Shiv for this one!", 2.0f);
                        return;
                    }
                } else if (inf.Type == InfectedType::Runner) {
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
                    TriggerSubtitle("ELLIE", "Nice and quiet...", 2.5f);
                    return;
                }
            }
        }
    }
}

void TheLastOfUsSystem::TriggerCounterShiv(CombatSystem* combat, ParticleSystem* particles, AudioEngine* audio) {
    if (!m_IsGrappledByClicker || m_GrappleAttackerIdx < 0) return;
    if (m_Inventory.Shivs <= 0) return;

    m_Inventory.Shivs--;
    InfectedEntity& clicker = m_Infected[m_GrappleAttackerIdx];
    clicker.Health = 0.0f;
    clicker.Alive = false;
    clicker.State = InfectedAIState::Dead;

    m_IsGrappledByClicker = false;
    m_GrappleAttackerIdx = -1;
    m_GrappleQTETimer = 0.0f;

    if (audio) audio->PlayDummyHit(clicker.Position, true);
    if (particles) {
        particles->SpawnImpactSparks(clicker.Position + Vec3(0.0f, 1.4f, 0.0f), Vec3(0, 1, 0), Vec4(0.9f, 0.1f, 0.1f, 1.0f), 35);
    }
    if (combat) {
        combat->SpawnDamageNumber(clicker.Position + Vec3(0.0f, 1.8f, 0.0f), 500, true, SpellElement::VoidCrimson);
    }
    TriggerSubtitle("JOEL", "Get off me!", 2.5f);
}

void TheLastOfUsSystem::UseHealthKit(CombatSystem* combat, AudioEngine* audio) {
    if (m_Inventory.HealthKits > 0 && combat) {
        m_Inventory.HealthKits--;
        combat->HealPlayer(60.0f);
        if (audio) audio->PlayRelicCommune();
        TriggerSubtitle("JOEL", "Patched up.", 2.0f);
    }
}

void TheLastOfUsSystem::StartAimingThrow() {
    if (m_Inventory.BricksOrBottles > 0 || m_Inventory.Molotovs > 0) {
        m_AimingThrow = true;
    }
}

void TheLastOfUsSystem::CancelAimingThrow() {
    m_AimingThrow = false;
}

void TheLastOfUsSystem::ReleaseThrow(const Camera3D& camera, AudioEngine* audio) {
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

bool TheLastOfUsSystem::Craft(CraftableItem item, AudioEngine* audio) {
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

bool TheLastOfUsSystem::CheckBulletHit(const Vec3& rayOrigin, const Vec3& rayDir, float maxDist, float damage,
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
            TriggerSubtitle("ELLIE", isHeadshot ? "Good shot!" : "One down!", 2.2f);
        }

        // Gunfire noise attracts all nearby Clickers & Runners in 60m!
        EmitAcousticNoise(rayOrigin, 60.0f, true);
        (void)weaponIndex;
        (void)audio;
        (void)camera;
        return true;
    }

    return false;
}

void TheLastOfUsSystem::Update(float deltaTime, Camera3D& camera, CombatSystem* combat,
                              ParticleSystem* particles, AudioEngine* audio, Terrain* terrain) {
    if (!m_Enabled || !m_Initialized) return;

    if (m_ChapterBannerTimer > 0.0f) m_ChapterBannerTimer = std::max(0.0f, m_ChapterBannerTimer - deltaTime);
    if (m_SubtitleTimer > 0.0f)      m_SubtitleTimer      = std::max(0.0f, m_SubtitleTimer - deltaTime);
    if (m_MeleeSwingTimer > 0.0f)    m_MeleeSwingTimer    = std::max(0.0f, m_MeleeSwingTimer - deltaTime);
    if (m_DodgeTimer > 0.0f)         m_DodgeTimer         = std::max(0.0f, m_DodgeTimer - deltaTime);
    if (m_TakedownTimer > 0.0f)      m_TakedownTimer      = std::max(0.0f, m_TakedownTimer - deltaTime);

    Vec3 playerPos = camera.GetPlayerPosition();
    bool playerAlive = (!combat || !combat->IsPlayerDead());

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
    // 2. Clicker Grapple & Lethal Neck-Tear QTE
    // -------------------------------------------------------------------------
    if (m_IsGrappledByClicker) {
        m_GrappleQTETimer -= deltaTime;
        camera.AddTrauma(0.18f);

        if (m_GrappleQTETimer <= 0.0f && playerAlive && combat) {
            // Instant lethal execution if player failed to counter with Shiv
            combat->DamagePlayer(200.0f, Vec3(0, 0, 0), camera);
            m_IsGrappledByClicker = false;
            TriggerSubtitle("JOEL", "Ugh...!", 2.0f);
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
        if (proj.Position.y <= groundY + 0.1f || proj.Life <= 0.0f) {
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
                        float fireDmg = (inf.Type == InfectedType::Bloater) ? 280.0f : 120.0f; // Bloater is weak to fire!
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

            // Lure Clickers & Runners to impact point!
            EmitAcousticNoise(proj.Position, proj.IsMolotov ? 38.0f : 24.0f, false);
        }
    }

    // -------------------------------------------------------------------------
    // 4. Ellie Companion AI Navigation & Dynamic Combat Assist
    // -------------------------------------------------------------------------
    {
        m_Ellie.IsCrouching = m_IsCrouching;
        Vec3 toJoel = playerPos - m_Ellie.Position;
        toJoel.y = 0.0f;
        float distToJoel = toJoel.Length();

        float followDist = m_IsCrouching ? 1.8f : 2.5f;
        float ellieSpeed = m_IsCrouching ? 1.8f : 3.8f;

        if (distToJoel > followDist + 0.4f) {
            Vec3 moveDir = toJoel / distToJoel;
            m_Ellie.Position.x += moveDir.x * ellieSpeed * deltaTime;
            m_Ellie.Position.z += moveDir.z * ellieSpeed * deltaTime;
            m_Ellie.StrideTimer += deltaTime * (m_IsCrouching ? 4.5f : 7.5f);
            m_Ellie.Yaw = ToDegrees(std::atan2(moveDir.x, moveDir.z));
        }

        m_Ellie.Position.y = terrain ? terrain->GetHeightAt(m_Ellie.Position.x, m_Ellie.Position.z) : -0.45f;

        // Ellie Dialogue Warning System
        m_Ellie.BrickThrowCooldown -= deltaTime;
        for (const auto& inf : m_Infected) {
            if (!inf.Alive) continue;
            float d = (inf.Position - playerPos).Length();
            if (d < 12.0f && m_SubtitleTimer <= 0.0f) {
                if (inf.Type == InfectedType::Clicker) {
                    TriggerSubtitle("ELLIE", "Clicker ahead, Joel... keep your head down.", 4.0f);
                } else if (inf.State == InfectedAIState::SprintChasing) {
                    TriggerSubtitle("ELLIE", "Watch out! One's coming fast!", 3.0f);
                }
                break;
            }
        }

        // Ellie Combat Assist: Throws brick to stun charging infected
        if (m_Ellie.BrickThrowCooldown <= 0.0f) {
            for (auto& inf : m_Infected) {
                if (!inf.Alive || inf.State != InfectedAIState::SprintChasing) continue;
                float d = (inf.Position - m_Ellie.Position).Length();
                if (d < 8.5f && d > 2.0f) {
                    m_Ellie.BrickThrowCooldown = 9.0f;
                    inf.State = InfectedAIState::Staggered;
                    inf.StaggerTimer = 1.4f;
                    if (audio) audio->PlayUrnShatter(inf.Position);
                    TriggerSubtitle("ELLIE", "Brick out! Hit 'em now!", 2.5f);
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

        // Clicker Echolocation Audio Pulse
        if (inf.Type == InfectedType::Clicker) {
            inf.ClickChitterTimer -= deltaTime;
            if (inf.ClickChitterTimer <= 0.0f) {
                inf.ClickChitterTimer = 2.4f + static_cast<float>(rand() % 150) * 0.01f;
                if (distToPlayer < 28.0f && audio) {
                    audio->PlayDryFire(); // Rapid clicking cue
                }
            }
        }

        // ---------------------------------------------------------------------
        // Senses: Line of Sight (Runners) & Acoustic Hearing (Clickers)
        // ---------------------------------------------------------------------
        if (playerAlive && !m_IsGrappledByClicker) {
            if (inf.Type == InfectedType::Runner) {
                // Runner Vision Cone (90 degrees)
                float infYawRad = ToRadians(inf.Yaw);
                Vec3 infFwd(std::sin(infYawRad), 0.0f, std::cos(infYawRad));
                float dotView = Vec3::Dot(infFwd, toPlayer.Normalized());

                bool inSightCone = (dotView > 0.35f && distToPlayer < (m_IsCrouching ? 11.0f : 24.0f));
                // Flashlight directly in eyes accelerates detection
                if (m_FlashlightOn && distToPlayer < 20.0f && dotView > 0.4f) {
                    inSightCone = true;
                }

                if (inSightCone) {
                    inf.AwarenessMeter = std::min(1.0f, inf.AwarenessMeter + deltaTime * (m_IsCrouching ? 1.2f : 2.8f));
                    if (inf.AwarenessMeter >= 1.0f && inf.State != InfectedAIState::SprintChasing) {
                        inf.State = InfectedAIState::SprintChasing;
                        inf.MoveTarget = playerPos;
                        TriggerSubtitle("RUNNER", "*FERAL AGONIZED SCREECH*", 2.5f);
                    }
                } else {
                    inf.AwarenessMeter = std::max(0.0f, inf.AwarenessMeter - deltaTime * 0.35f);
                }
            } else if (inf.Type == InfectedType::Clicker) {
                // Clickers are 100% blind, but hear footsteps if player is not crouching!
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
        // AI State Machine Execution
        // ---------------------------------------------------------------------
        if (inf.State == InfectedAIState::SprintChasing) {
            inf.MoveTarget = playerPos;
            Vec3 toTarget = inf.MoveTarget - inf.Position;
            toTarget.y = 0.0f;
            float d = toTarget.Length();

            float sprintSpeed = (inf.Type == InfectedType::Bloater) ? 2.8f : (inf.Type == InfectedType::Clicker ? 4.8f : 5.4f);
            if (d > 0.8f) {
                Vec3 dir = toTarget / d;
                inf.Position.x += dir.x * sprintSpeed * deltaTime;
                inf.Position.z += dir.z * sprintSpeed * deltaTime;
                inf.Yaw = ToDegrees(std::atan2(dir.x, dir.z));
                inf.StrideTimer += deltaTime * 9.5f;
            }

            // Attack Strike or Clicker Neck Bite
            if (d < 1.45f && inf.AttackCooldown <= 0.0f && playerAlive && m_DodgeTimer <= 0.0f) {
                inf.AttackCooldown = 1.8f;
                if (inf.Type == InfectedType::Clicker) {
                    // Lethal Grapple QTE
                    m_IsGrappledByClicker = true;
                    m_GrappleAttackerIdx = static_cast<int>(i);
                    m_GrappleQTETimer = 1.35f;
                    if (audio) audio->PlayDummyHit(inf.Position, true);
                    TriggerSubtitle("CLICKER", "*HORRIFIC CLICKING SCREAM*", 2.0f);
                } else {
                    // Runner / Bloater Melee Swipe
                    float swipeDmg = (inf.Type == InfectedType::Bloater) ? 55.0f : 24.0f;
                    combat->DamagePlayer(swipeDmg, toTarget.Normalized() * 0.4f, camera);
                    if (audio) audio->PlayDummyHit(playerPos, false);
                }
            }
        } else if (inf.State == InfectedAIState::InvestigatingSound) {
            Vec3 toSound = inf.MoveTarget - inf.Position;
            toSound.y = 0.0f;
            float d = toSound.Length();
            if (d > 0.8f) {
                Vec3 dir = toSound / d;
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
            // Slow uneasy wander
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
                Vec3 dir = toWander / d;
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

void TheLastOfUsSystem::Render3D(unsigned int shaderProgram, int locModel, int locMetallic, int locRoughness,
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
    // 1. Render Ellie Companion (Petite scale 0.78x, Red Shirt, Blue Jeans)
    // -------------------------------------------------------------------------
    {
        float phase = m_Ellie.StrideTimer;
        float bob = std::abs(std::sin(phase)) * 0.03f;
        float crouchDrop = m_Ellie.IsCrouching ? -0.35f : 0.0f;

        Mat4 root = Mat4::Translation({m_Ellie.Position.x, m_Ellie.Position.y + bob + crouchDrop, m_Ellie.Position.z}) *
                    Mat4::RotateY(ToRadians(m_Ellie.Yaw)) *
                    Mat4::Scale({0.82f, 0.82f, 0.82f});

        Mat4 pelvisMat = root * Mat4::Translation({0.0f, 0.95f, 0.0f});
        drawPart(m_MeshPelvis, pelvisMat, m_TexDarkCloth.get(), 0.35f, 0.65f, 0.0f);

        Mat4 spineMat = pelvisMat * Mat4::Translation({0.0f, 0.12f, 0.0f});
        drawPart(m_MeshSpine, spineMat, m_TexEllieShirt.get(), 0.20f, 0.75f, 0.0f);

        Mat4 chestMat = spineMat * Mat4::Translation({0.0f, 0.18f, 0.0f});
        drawPart(m_MeshChest, chestMat, m_TexEllieShirt.get(), 0.20f, 0.75f, 0.0f);

        Mat4 headMat = chestMat * Mat4::Translation({0.0f, 0.28f, 0.0f});
        drawPart(m_MeshHead, headMat, m_TexRunnerFlesh.get(), 0.10f, 0.80f, 0.0f);

        // Ellie Arms & Legs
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
    // 2. Render Infected (Runners, Clickers & Bloater)
    // -------------------------------------------------------------------------
    for (const auto& inf : m_Infected) {
        if (!inf.Alive) continue;

        Texture2D* skinTex = (inf.Type == InfectedType::Clicker) ? m_TexClickerFungus.get() : m_TexRunnerFlesh.get();
        float hitGlow = (inf.HitFlashTimer > 0.0f) ? 3.0f : (inf.BurningTimer > 0.0f ? 2.5f : 0.0f);
        float phase = inf.StrideTimer;
        float bob = std::abs(std::sin(phase)) * 0.035f;

        float modelScale = (inf.Type == InfectedType::Bloater) ? 1.45f : 1.0f;
        Mat4 root = Mat4::Translation({inf.Position.x, inf.Position.y + bob, inf.Position.z}) *
                    Mat4::RotateY(ToRadians(inf.Yaw)) *
                    Mat4::Scale({modelScale, modelScale, modelScale});

        // Clicker Hunchback Pose
        float spineTilt = (inf.Type == InfectedType::Clicker) ? 0.35f : 0.08f;
        Mat4 pelvisMat = root * Mat4::Translation({0.0f, 0.97f, 0.0f});
        drawPart(m_MeshPelvis, pelvisMat, skinTex, 0.15f, 0.85f, hitGlow);

        Mat4 spineMat = pelvisMat * Mat4::Translation({0.0f, 0.13f, 0.0f}) * Mat4::RotateX(spineTilt);
        drawPart(m_MeshSpine, spineMat, skinTex, 0.15f, 0.85f, hitGlow);

        Mat4 chestMat = spineMat * Mat4::Translation({0.0f, 0.19f, 0.0f}) * Mat4::RotateX(spineTilt * 0.5f);
        drawPart(m_MeshChest, chestMat, skinTex, 0.15f, 0.85f, hitGlow);

        // Clicker Mushroom Fungal Split Head
        float headScale = (inf.Type == InfectedType::Clicker) ? 1.45f : 1.0f;
        float headTwitch = (inf.Type == InfectedType::Clicker) ? (std::sin(phase * 4.0f) * 0.18f) : 0.0f;
        Mat4 headMat = chestMat * Mat4::Translation({0.0f, 0.30f, 0.0f}) *
                       Mat4::RotateZ(headTwitch) *
                       Mat4::Scale({headScale, headScale * 1.15f, headScale * 1.25f});
        drawPart(m_MeshHead, headMat, m_TexClickerFungus.get(), 0.10f, 0.90f, hitGlow + (inf.Type == InfectedType::Clicker ? 0.35f : 0.0f));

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

    if (locUseORM >= 0) glUniform1f(locUseORM, 0.0f);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    (void)camera;
}

void TheLastOfUsSystem::RenderHUD(const Camera3D& camera, const Mat4& view, const Mat4& projection,
                                 CombatSystem* combat, float screenWidth, float screenHeight) {
    if (!m_Enabled || !m_Initialized) return;

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    Vec3 playerPos = camera.GetPlayerPosition();
    Mat4 viewProj = projection * view;

    // -------------------------------------------------------------------------
    // 0. Cinematic Letterbox Bars (2.39:1 Anamorphic Widescreen Aspect)
    // -------------------------------------------------------------------------
    float barHeight = screenHeight * 0.075f;
    dl->AddRectFilled(ImVec2(0, 0), ImVec2(screenWidth, barHeight), IM_COL32(0, 0, 0, 255));
    dl->AddRectFilled(ImVec2(0, screenHeight - barHeight), ImVec2(screenWidth, screenHeight), IM_COL32(0, 0, 0, 255));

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
        // Subtle grey vignette
        dl->AddRectFilled(ImVec2(0, 0), ImVec2(screenWidth, screenHeight), IM_COL32(15, 20, 25, 65));
        dl->AddText(ImVec2(screenWidth * 0.5f - 80.0f, barHeight + 16.0f), IM_COL32(200, 240, 255, 220), "[ LISTEN MODE ACTIVE ]");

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

            std::string typeTag = (inf.Type == InfectedType::Clicker) ? "CLICKER [BLIND]" : "RUNNER";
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
    // 4. Clicker Grapple Lethal QTE Notification
    // -------------------------------------------------------------------------
    if (m_IsGrappledByClicker) {
        float centerX = screenWidth * 0.5f;
        float centerY = screenHeight * 0.55f;
        dl->AddRectFilled(ImVec2(centerX - 180.0f, centerY - 32.0f), ImVec2(centerX + 180.0f, centerY + 36.0f), IM_COL32(180, 20, 20, 220), 8.0f);
        if (m_Inventory.Shivs > 0) {
            dl->AddText(ImVec2(centerX - 120.0f, centerY - 14.0f), IM_COL32(255, 255, 255, 255), "PRESS [ F ] TO COUNTER WITH SHIV!");
        } else {
            dl->AddText(ImVec2(centerX - 140.0f, centerY - 14.0f), IM_COL32(255, 255, 255, 255), "NO SHIV! CLICKER FATAL BITE IMMINENT!");
        }
    }

    // -------------------------------------------------------------------------
    // 5. Authentic TLOU Bottom-Right Survival Inventory & Ammo HUD
    // -------------------------------------------------------------------------
    float boxW = 280.0f;
    float boxH = 74.0f;
    float boxX = screenWidth - boxW - 24.0f;
    float boxY = screenHeight - barHeight - boxH - 14.0f;

    dl->AddRectFilled(ImVec2(boxX, boxY), ImVec2(boxX + boxW, boxY + boxH), IM_COL32(12, 16, 22, 210), 6.0f);
    dl->AddRect(ImVec2(boxX, boxY), ImVec2(boxX + boxW, boxY + boxH), IM_COL32(65, 80, 100, 180), 6.0f, 0, 1.2f);

    // Ammo & Weapon Status
    std::string wpnStr = "REVOLVER  " + std::to_string(m_Inventory.RevolverAmmo) + " RNDS";
    dl->AddText(ImVec2(boxX + 16.0f, boxY + 12.0f), IM_COL32(255, 235, 185, 255), wpnStr.c_str());

    // Melee Durability Notches
    std::string meleeName = (m_Inventory.HeldMelee == MeleeWeaponType::UpgradedSpikedPlank) ? "SPIKED PLANK [1-HIT]" :
                            (m_Inventory.HeldMelee == MeleeWeaponType::WoodenPlank2x4 ? "2x4 PLANK" : "BARE FISTS");
    dl->AddText(ImVec2(boxX + 16.0f, boxY + 32.0f), IM_COL32(200, 210, 225, 230), meleeName.c_str());

    for (int n = 0; n < m_Inventory.MeleeMaxDurability; ++n) {
        ImU32 notchCol = (n < m_Inventory.MeleeDurability) ? IM_COL32(255, 210, 65, 255) : IM_COL32(60, 65, 75, 200);
        dl->AddRectFilled(ImVec2(boxX + 16.0f + n * 14.0f, boxY + 52.0f), ImVec2(boxX + 26.0f + n * 14.0f, boxY + 58.0f), notchCol, 1.5f);
    }

    // Shiv & Medkit Icons
    std::string shivBadge = "SHIVS: " + std::to_string(m_Inventory.Shivs) + "  |  MEDKITS: " + std::to_string(m_Inventory.HealthKits);
    dl->AddText(ImVec2(boxX + 105.0f, boxY + 50.0f), IM_COL32(165, 215, 255, 240), shivBadge.c_str());

    // -------------------------------------------------------------------------
    // 6. Interactive Context Action Prompts (Bottom-Center)
    // -------------------------------------------------------------------------
    float promptY = screenHeight - barHeight - 75.0f;
    for (size_t i = 0; i < m_Infected.size(); ++i) {
        const auto& inf = m_Infected[i];
        if (!inf.Alive) continue;
        float d = (inf.Position - playerPos).Length();
        if (d <= 2.1f && inf.State != InfectedAIState::SprintChasing) {
            std::string promptText = (inf.Type == InfectedType::Clicker) ?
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
    // 7. Authentic Naughty Dog Lower-Third Dialogue Subtitles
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

        dl->AddText(ImVec2(bpX + 24.0f, bpY + 18.0f), IM_COL32(255, 235, 180, 255), "JOEL'S BACKPACK  //  SURVIVAL CRAFTING (REAL-TIME)");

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

        dl->AddText(ImVec2(bpX + 24.0f, bpY + bpH - 24.0f), IM_COL32(140, 160, 180, 200), "Press [ 1 - 5 ] to Craft Item  |  [ Tab ] to Close Backpack");
    }

    (void)combat;
}

} // namespace Hela
