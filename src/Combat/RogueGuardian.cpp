#include "RogueGuardian.h"
#include "CombatSystem.h"
#include "../Renderer/Model.h"
#include "../Renderer/ParticleSystem.h"
#include "../Audio/AudioEngine.h"
#include <glad/glad.h>
#include <cmath>
#include <algorithm>
#include <iostream>

namespace Hela {

RogueGuardian::RogueGuardian() {
    for (auto& p : m_PlasmaSpheres) p.Active = false;
}

void RogueGuardian::Awaken() {
    if (!m_Enabled) return;
    if (m_State == GuardianAIState::Dormant) {
        m_State = GuardianAIState::Alert;
        m_StateTimer = 0.0f;
    }
}

bool RogueGuardian::Initialize() {
    m_BodyMesh = ModelManager::GetOrLoadModel("assets/models/mannequin.obj");
    m_BladeMesh = ModelManager::GetOrLoadModel("assets/models/arcane_blade.obj");

    Reset();

    std::cout << "[HELA COMBAT] Rogue Guardian AI Boss System Initialized!" << std::endl;
    return true;
}

void RogueGuardian::Reset() {
    m_Position = {0.0f, -0.45f, -9.5f};
    m_Velocity = {0.0f, 0.0f, 0.0f};
    m_Yaw = 0.0f; // Facing south
    m_State = GuardianAIState::Dormant;
    m_StateTimer = 0.0f;
    m_StrideTimer = 0.0f;
    m_Health = 2500.0f;
    m_MaxHealth = 2500.0f;
    m_GhostHealth = 2500.0f;
    m_HitFlashTimer = 0.0f;
    m_AttackCooldown = 1.0f;
    m_DyingOverloadTimer = 0.0f;
    m_NextExplosionTimer = 0.0f;
    m_VictoryBannerTimer = 0.0f;
    m_BladePitch = 0.0f;
    m_BladeYOffset = 0.0f;

    for (auto& p : m_PlasmaSpheres) p.Active = false;
}

const char* RogueGuardian::GetStateName() const noexcept {
    switch (m_State) {
        case GuardianAIState::Dormant:      return "DORMANT // PATROL";
        case GuardianAIState::Alert:        return "ALERT // ENGAGING";
        case GuardianAIState::Chase:        return "PURSUIT // CHARGING";
        case GuardianAIState::MeleeWindup:  return "TELEGRAPH // SLAM WINDUP";
        case GuardianAIState::MeleeStrike:  return "EXECUTION // GROUND SLAM";
        case GuardianAIState::RangedCharge: return "CHARGING PLASMA CONDUIT";
        case GuardianAIState::RangedFire:   return "PLASMA SPHERE DISCHARGE";
        case GuardianAIState::Staggered:    return "STAGGERED // HIT REACTION";
        case GuardianAIState::Dying:        return "CRITICAL // CORE OVERLOAD";
        case GuardianAIState::Dead:         return "DEACTIVATED // DEFEATED";
    }
    return "UNKNOWN";
}

void RogueGuardian::TakeDamage(float damage, bool isCrit, SpellElement element,
                              const Vec3& hitPoint, const Vec3& hitDir,
                              CombatSystem* combat, ParticleSystem* particles, AudioEngine* audio, Camera3D* camera) {
    if (!m_Enabled || m_State == GuardianAIState::Dead || m_State == GuardianAIState::Dying) return;

    m_Health = std::max(0.0f, m_Health - damage);
    m_HitFlashTimer = 0.22f;

    // Wake up if dormant
    if (m_State == GuardianAIState::Dormant) {
        m_State = GuardianAIState::Alert;
        m_StateTimer = 0.0f;
        if (audio) audio->PlayDummyHit(m_Position, true);
    }

    // Spawn 3D floating damage number
    if (combat) {
        combat->SpawnDamageNumber(hitPoint + Vec3(0.0f, 0.45f, 0.0f), static_cast<int>(damage), isCrit, element);
    }

    // Heavy hit stagger
    if (isCrit && m_State == GuardianAIState::Chase) {
        m_State = GuardianAIState::Staggered;
        m_StateTimer = 0.0f;
    }

    // Sound and particles
    if (audio) {
        audio->PlayDummyHit(hitPoint, isCrit);
    }
    if (particles) {
        particles->SpawnImpactSparks(hitPoint, -hitDir, Vec4(1.0f, 0.35f, 0.15f, 1.0f), isCrit ? 45 : 25);
        particles->SpawnShockwaveRing(hitPoint, Vec3(0, 1, 0), Vec4(1.0f, 0.25f, 0.10f, 0.8f));
    }
    if (camera) {
        camera->AddScreenShake(isCrit ? 0.35f : 0.18f);
    }

    // Check for death / core overload!
    if (m_Health <= 0.0f) {
        m_State = GuardianAIState::Dying;
        m_StateTimer = 0.0f;
        m_DyingOverloadTimer = 0.0f;
        m_NextExplosionTimer = 0.1f;
        if (camera) camera->AddScreenShake(0.65f);
    }
}

void RogueGuardian::Update(float deltaTime, Camera3D& camera, CombatSystem* combat,
                           ParticleSystem* particles, AudioEngine* audio, const NavGrid* navGrid) {
    if (!m_Enabled || m_State == GuardianAIState::Dead) return;

    m_StateTimer += deltaTime;
    m_HitFlashTimer = std::max(0.0f, m_HitFlashTimer - deltaTime);
    m_AttackCooldown = std::max(0.0f, m_AttackCooldown - deltaTime);
    m_VictoryBannerTimer = std::max(0.0f, m_VictoryBannerTimer - deltaTime);

    // Smooth Souls-like Ghost Health catch-up
    if (m_GhostHealth > m_Health) {
        m_GhostHealth -= (m_GhostHealth - m_Health) * std::min(deltaTime * 4.5f, 1.0f);
    } else {
        m_GhostHealth = m_Health;
    }

    Vec3 playerPos = camera.GetPlayerPosition();
    Vec3 toPlayer = playerPos - m_Position;
    toPlayer.y = 0.0f; // Flat ground distance
    float distToPlayer = toPlayer.Length();
    Vec3 dirToPlayer = distToPlayer > 0.001f ? (toPlayer / distToPlayer) : Vec3(0, 0, 1);

    // -------------------------------------------------------------------------
    // AI Perception Update (Vision Cone + Acoustic Hearing Sensor)
    // -------------------------------------------------------------------------
    float playerNoise = camera.IsSprinting() ? 1.0f : (camera.IsMoving() ? 0.45f : 0.0f);
    float playerVisibility = 1.0f;
    Vec3 eyePos = m_Position + Vec3(0.0f, 1.9f, 0.0f);
    Vec3 forwardDir = Vec3(std::sin(ToRadians(m_Yaw)), 0.0f, std::cos(ToRadians(m_Yaw)));

    auto losOccluded = [navGrid](const Vec3& from, const Vec3& to) -> bool {
        if (!navGrid) return false;
        return !navGrid->LineClear(from, to);
    };

    m_Perception.Update(deltaTime, eyePos, forwardDir, playerPos, playerNoise, playerVisibility, losOccluded);

    // -------------------------------------------------------------------------
    // AI State Machine & Behavior Logic
    // -------------------------------------------------------------------------
    switch (m_State) {
        case GuardianAIState::Dormant: {
            m_BladePitch += (0.0f - m_BladePitch) * std::min(deltaTime * 6.0f, 1.0f);
            m_BladeYOffset += (0.0f - m_BladeYOffset) * std::min(deltaTime * 6.0f, 1.0f);

            // Subtle breathing idle sway
            m_StrideTimer += deltaTime * 1.5f;

            // Detect player via Perception (Vision Cone or Hearing Radius) or Proximity
            bool detected = m_Perception.IsDetected() ||
                            (m_Perception.IsSuspicious() && distToPlayer <= 12.0f) ||
                            (distToPlayer <= 6.0f);

            if (detected) {
                m_State = GuardianAIState::Alert;
                m_StateTimer = 0.0f;
                if (audio) audio->PlayDummyHit(m_Position, true);
                if (particles) particles->SpawnShockwaveRing(m_Position, Vec3(0, 1, 0), Vec4(1.0f, 0.1f, 0.1f, 1.0f));
            }
            break;
        }

        case GuardianAIState::Alert: {
            // Guardian halts, turns to lock onto player, draws blade into combat posture!
            float targetYaw = ToDegrees(std::atan2(dirToPlayer.x, dirToPlayer.z));
            float diff = targetYaw - m_Yaw;
            while (diff > 180.0f)  diff -= 360.0f;
            while (diff < -180.0f) diff += 360.0f;
            m_Yaw += diff * std::min(deltaTime * 8.0f, 1.0f);

            m_BladePitch += (-25.0f - m_BladePitch) * std::min(deltaTime * 6.0f, 1.0f);
            m_BladeYOffset += (0.15f - m_BladeYOffset) * std::min(deltaTime * 6.0f, 1.0f);

            if (m_StateTimer >= 0.75f) {
                m_State = GuardianAIState::Chase;
                m_StateTimer = 0.0f;
                if (navGrid && m_UseNavMesh) {
                    m_PathFollower.SetPath(navGrid->FindPath(m_Position, playerPos));
                }
            }
            break;
        }

        case GuardianAIState::Chase: {
            float speed = 4.4f;

            // Navigation Mesh Pathfinding Steering
            if (navGrid && m_UseNavMesh) {
                m_PathRecalculateTimer += deltaTime;
                if (m_PathRecalculateTimer >= 0.35f || m_PathFollower.IsFinished()) {
                    m_PathRecalculateTimer = 0.0f;
                    m_PathFollower.SetPath(navGrid->FindPath(m_Position, playerPos));
                }

                bool finished = false;
                float desiredYaw = m_Yaw;
                m_Position = m_PathFollower.Steer(m_Position, speed, deltaTime, finished, desiredYaw);

                float diff = desiredYaw - m_Yaw;
                while (diff > 180.0f)  diff -= 360.0f;
                while (diff < -180.0f) diff += 360.0f;
                m_Yaw += diff * std::min(deltaTime * 8.5f, 1.0f);
            } else {
                // Direct Line Steering Fallback
                float targetYaw = ToDegrees(std::atan2(dirToPlayer.x, dirToPlayer.z));
                float diff = targetYaw - m_Yaw;
                while (diff > 180.0f)  diff -= 360.0f;
                while (diff < -180.0f) diff += 360.0f;
                m_Yaw += diff * std::min(deltaTime * 7.5f, 1.0f);

                m_Position = m_Position + dirToPlayer * (speed * deltaTime);
            }

            m_StrideTimer += deltaTime * 11.0f;

            // Rest blade in forward combat hold
            m_BladePitch += (-35.0f - m_BladePitch) * std::min(deltaTime * 6.0f, 1.0f);
            m_BladeYOffset += (0.20f - m_BladeYOffset) * std::min(deltaTime * 6.0f, 1.0f);
            m_BladeYOffset += (0.20f - m_BladeYOffset) * std::min(deltaTime * 6.0f, 1.0f);

            // Footstep dust and ground audio
            static float footstepAccum = 0.0f;
            footstepAccum += deltaTime * 11.0f;
            if (footstepAccum >= 3.14159f) {
                footstepAccum = 0.0f;
                if (particles) particles->SpawnFootstepPuff(m_Position, dirToPlayer, true, SurfaceMaterial::Cobblestone);
                if (audio) audio->PlayFootstep(m_Position, SurfaceMaterial::Cobblestone, true);
            }

            // Decide attack
            if (distToPlayer <= 2.5f && m_AttackCooldown <= 0.0f) {
                m_State = GuardianAIState::MeleeWindup;
                m_StateTimer = 0.0f;
            } else if (distToPlayer >= 6.5f && distToPlayer <= 18.0f && m_AttackCooldown <= 0.0f) {
                // 35% chance to fire plasma cannon at range
                m_State = GuardianAIState::RangedCharge;
                m_StateTimer = 0.0f;
            }
            break;
        }

        case GuardianAIState::MeleeWindup: {
            // Windup: blade raised high overhead, flashing red!
            m_BladePitch += (-75.0f - m_BladePitch) * std::min(deltaTime * 9.0f, 1.0f);
            m_BladeYOffset += (0.85f - m_BladeYOffset) * std::min(deltaTime * 9.0f, 1.0f);

            if (particles) {
                Vec3 bladePos = m_Position + Vec3(0.0f, 2.2f + m_BladeYOffset, 0.0f);
                particles->SpawnSpellTrail(bladePos, Vec3(0, 0.5f, 0), Vec4(1.0f, 0.15f, 0.15f, 0.8f), 0.12f, 0.25f);
            }

            if (m_StateTimer >= 0.60f) {
                m_State = GuardianAIState::MeleeStrike;
                m_StateTimer = 0.0f;
            }
            break;
        }

        case GuardianAIState::MeleeStrike: {
            // Execution slam: blade violently impacts ground!
            m_BladePitch += (40.0f - m_BladePitch) * std::min(deltaTime * 24.0f, 1.0f);
            m_BladeYOffset += (-0.35f - m_BladeYOffset) * std::min(deltaTime * 24.0f, 1.0f);

            if (m_StateTimer >= 0.08f && m_StateTimer - deltaTime < 0.08f) {
                Vec3 slamPoint = m_Position + dirToPlayer * 1.5f;
                slamPoint.y = -0.45f;

                if (particles) {
                    particles->SpawnShockwaveRing(slamPoint, Vec3(0, 1, 0), Vec4(1.0f, 0.2f, 0.1f, 1.0f));
                    particles->SpawnImpactSparks(slamPoint, Vec3(0, 1, 0), Vec4(1.0f, 0.4f, 0.15f, 1.0f), 55);
                }
                if (audio) {
                    audio->PlayLanding(slamPoint, SurfaceMaterial::Cobblestone);
                    audio->PlayUrnShatter(slamPoint);
                }

                // Check damage to player
                if (distToPlayer <= 3.4f && combat) {
                    combat->DamagePlayer(32.0f, dirToPlayer, camera);
                }
            }

            if (m_StateTimer >= 0.55f) {
                m_AttackCooldown = 1.6f;
                m_State = GuardianAIState::Chase;
                m_StateTimer = 0.0f;
            }
            break;
        }

        case GuardianAIState::RangedCharge: {
            // Stand firm, raise left arm conduit
            m_BladePitch += (-15.0f - m_BladePitch) * std::min(deltaTime * 6.0f, 1.0f);
            m_BladeYOffset += (0.10f - m_BladeYOffset) * std::min(deltaTime * 6.0f, 1.0f);

            Vec3 conduitPos = m_Position + Vec3(-0.55f, 1.65f, 0.45f);
            if (particles) {
                particles->SpawnSpellTrail(conduitPos, Vec3(0, 0.4f, 0), Vec4(1.0f, 0.1f, 0.2f, 0.9f), 0.14f, 0.35f);
            }

            if (m_StateTimer >= 0.65f) {
                m_State = GuardianAIState::RangedFire;
                m_StateTimer = 0.0f;
            }
            break;
        }

        case GuardianAIState::RangedFire: {
            // Launch red plasma sphere towards player's torso
            for (auto& p : m_PlasmaSpheres) {
                if (!p.Active) {
                    p.Active = true;
                    p.Life = 0.0f;
                    p.MaxLife = 3.5f;
                    p.Position = m_Position + Vec3(-0.55f, 1.65f, 0.45f);
                    Vec3 aimDir = (playerPos + Vec3(0, 1.0f, 0) - p.Position).Normalized();
                    p.Velocity = aimDir * 25.0f;
                    break;
                }
            }

            if (audio) audio->PlaySpellCast(m_Position, 0.65f);
            if (particles) {
                particles->SpawnShockwaveRing(m_Position + Vec3(-0.55f, 1.65f, 0.45f), dirToPlayer, Vec4(1.0f, 0.1f, 0.1f, 1.0f));
            }

            m_AttackCooldown = 2.4f;
            m_State = GuardianAIState::Chase;
            m_StateTimer = 0.0f;
            break;
        }

        case GuardianAIState::Staggered: {
            // Shaken back
            m_BladePitch += (-45.0f - m_BladePitch) * std::min(deltaTime * 12.0f, 1.0f);
            if (m_StateTimer >= 0.32f) {
                m_State = GuardianAIState::Chase;
                m_StateTimer = 0.0f;
            }
            break;
        }

        case GuardianAIState::Dying: {
            m_DyingOverloadTimer += deltaTime;
            m_NextExplosionTimer -= deltaTime;

            // Chaotic mechanical shudder
            m_Yaw += std::sin(m_DyingOverloadTimer * 38.0f) * 3.5f;
            m_BladePitch += (55.0f - m_BladePitch) * std::min(deltaTime * 6.0f, 1.0f);
            m_BladeYOffset += (-0.4f - m_BladeYOffset) * std::min(deltaTime * 6.0f, 1.0f);

            // Multi-stage explosion shocks
            if (m_NextExplosionTimer <= 0.0f) {
                m_NextExplosionTimer = 0.28f;
                float offX = std::sin(m_DyingOverloadTimer * 12.0f) * 0.6f;
                float offY = 0.8f + std::cos(m_DyingOverloadTimer * 8.0f) * 0.7f;
                Vec3 burstPos = m_Position + Vec3(offX, offY, 0.0f);

                if (particles) {
                    particles->SpawnImpactSparks(burstPos, Vec3(0, 1, 0), Vec4(1.0f, 0.4f, 0.1f, 1.0f), 35);
                    particles->TriggerBrazierEmberBlast(burstPos, 25);
                }
                if (audio) {
                    audio->PlayDummyHit(burstPos, true);
                }
                camera.AddScreenShake(0.35f);
            }

            // Final Cataclysmic Overload Detonation!
            if (m_DyingOverloadTimer >= 1.85f) {
                Vec3 corePos = m_Position + Vec3(0.0f, 1.35f, 0.0f);

                if (combat) {
                    combat->SpawnUrnShatter(corePos, Vec3(0, 1, 0), PBRMaterialType::RelicCyberGold, particles, audio, &camera);
                }
                if (particles) {
                    particles->SpawnShockwaveRing(corePos, Vec3(0, 1, 0), Vec4(1.0f, 0.85f, 0.3f, 1.0f));
                    particles->TriggerBrazierEmberBlast(corePos, 80);
                }
                camera.AddScreenShake(0.85f);

                m_State = GuardianAIState::Dead;
                m_VictoryBannerTimer = 5.5f;
            }
            break;
        }

        case GuardianAIState::Dead: {
            break;
        }
    }

    // -------------------------------------------------------------------------
    // Update Plasma Spheres
    // -------------------------------------------------------------------------
    for (auto& p : m_PlasmaSpheres) {
        if (!p.Active) continue;

        p.Life += deltaTime;
        if (p.Life >= p.MaxLife) {
            p.Active = false;
            continue;
        }

        p.Position = p.Position + p.Velocity * deltaTime;

        // Trail VFX
        if (particles) {
            particles->SpawnSpellTrail(p.Position, Vec3(0, 0, 0), Vec4(1.0f, 0.15f, 0.15f, 1.0f), 0.16f, 0.30f);
        }

        // Check Hit with Player
        float distToPlr = (p.Position - (playerPos + Vec3(0, 1.0f, 0))).Length();
        if (distToPlr <= 1.25f) {
            p.Active = false;
            if (combat) {
                combat->DamagePlayer(22.0f, p.Velocity.Normalized(), camera);
            }
            if (particles) {
                particles->SpawnImpactSparks(p.Position, -p.Velocity.Normalized(), Vec4(1.0f, 0.2f, 0.2f, 1.0f), 40);
                particles->SpawnShockwaveRing(p.Position, Vec3(0, 1, 0), Vec4(1.0f, 0.1f, 0.1f, 1.0f));
            }
            if (audio) audio->PlaySpellImpact(p.Position, false);
            continue;
        }

        // Check Hit with Floor or Walls
        if (p.Position.y <= -0.40f || std::abs(p.Position.x) >= 13.5f || std::abs(p.Position.z) >= 13.5f) {
            p.Active = false;
            if (particles) {
                particles->SpawnImpactSparks(p.Position, Vec3(0, 1, 0), Vec4(1.0f, 0.35f, 0.15f, 1.0f), 30);
            }
            if (audio) audio->PlaySpellImpact(p.Position, false);
        }
    }
}

bool RogueGuardian::CheckHit(const Vec3& segStart, const Vec3& segEnd, Vec3& outHitPoint, Vec3& outHitNormal, float& outDist) const {
    if (!m_Enabled || m_State == GuardianAIState::Dead) return false;

    // Test Cylinder Hitbox around Guardian
    float cylRadius = 0.85f * m_Scale;
    float cylMinY = m_Position.y;
    float cylMaxY = m_Position.y + 2.45f * m_Scale;

    Vec3 seg = segEnd - segStart;
    float segLen = seg.Length();
    if (segLen < 0.0001f) return false;

    float dx = seg.x;
    float dz = seg.z;
    float ox = segStart.x - m_Position.x;
    float oz = segStart.z - m_Position.z;

    float a = dx * dx + dz * dz;
    if (a < 0.00001f) return false;

    float b = 2.0f * (ox * dx + oz * dz);
    float c = ox * ox + oz * oz - cylRadius * cylRadius;

    float disc = b * b - 4.0f * a * c;
    if (disc < 0.0f) return false;

    float sq = std::sqrt(disc);
    float t1 = (-b - sq) / (2.0f * a);
    float t2 = (-b + sq) / (2.0f * a);

    float tHit = -1.0f;
    if (t1 >= 0.0f && t1 <= 1.0f) {
        float y = segStart.y + t1 * seg.y;
        if (y >= cylMinY && y <= cylMaxY) tHit = t1;
    }
    if (tHit < 0.0f && t2 >= 0.0f && t2 <= 1.0f) {
        float y = segStart.y + t2 * seg.y;
        if (y >= cylMinY && y <= cylMaxY) tHit = t2;
    }

    if (tHit >= 0.0f) {
        outHitPoint = segStart + seg * tHit;
        outHitNormal = Vec3(outHitPoint.x - m_Position.x, 0.0f, outHitPoint.z - m_Position.z).Normalized();
        outDist = tHit * segLen;
        return true;
    }

    return false;
}

void RogueGuardian::Render(unsigned int shaderProgram, int locModel, int locMetallic, int locRoughness,
                           int locAO, int locEmissive, int locUseTriplanar, const Camera3D& camera, bool isShadowPass) {
    if (!m_Enabled || m_State == GuardianAIState::Dead) return;

    if (!m_BodyMesh || !m_BodyMesh->IsLoaded()) return;

    // Guardian Root Matrix
    Mat4 root = Mat4::Translation(m_Position) *
                Mat4::RotateY(ToRadians(m_Yaw)) *
                Mat4::Scale({m_Scale, m_Scale, m_Scale});

    if (locUseTriplanar >= 0) glUniform1f(locUseTriplanar, 0.0f);

    // Armor Material Attributes: Dark ancient iron/obsidian
    if (!isShadowPass) {
        if (locMetallic >= 0)  glUniform1f(locMetallic, 0.90f);
        if (locRoughness >= 0) glUniform1f(locRoughness, 0.22f);
        if (locAO >= 0)        glUniform1f(locAO, 1.0f);

        // Flash white on hit, or red on attack/alert
        float emissive = 0.0f;
        if (m_HitFlashTimer > 0.0f) {
            emissive = 5.5f; // White-hot hit reaction!
        } else if (m_State == GuardianAIState::MeleeWindup) {
            emissive = 3.5f; // Blazing red telegraph!
        } else if (m_State == GuardianAIState::Alert || m_State == GuardianAIState::Chase) {
            emissive = 1.2f; // Crimson ocular eye glow
        }
        if (locEmissive >= 0) glUniform1f(locEmissive, emissive);
    }

    // 1. Draw Massive Armored Automaton Body
    glUniformMatrix4fv(locModel, 1, GL_FALSE, root.Data());
    m_BodyMesh->Draw();

    // 2. Draw Wielded Cleaver / Arcane Blade
    if (m_BladeMesh && m_BladeMesh->IsLoaded()) {
        Mat4 bladeMat = root *
                        Mat4::Translation({0.45f, 0.95f + m_BladeYOffset, 0.35f}) *
                        Mat4::RotateX(ToRadians(m_BladePitch)) *
                        Mat4::RotateZ(ToRadians(-15.0f)) *
                        Mat4::Scale({1.35f, 1.45f, 1.35f});

        if (!isShadowPass && locEmissive >= 0) {
            float bladeGlow = (m_State == GuardianAIState::MeleeWindup) ? 4.8f : 2.2f;
            glUniform1f(locEmissive, bladeGlow);
        }

        glUniformMatrix4fv(locModel, 1, GL_FALSE, bladeMat.Data());
        m_BladeMesh->Draw();
    }
}

} // namespace Hela
