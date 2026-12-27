#include "CombatSystem.h"
#include "../Scene/Scene.h"
#include "../Renderer/ParticleSystem.h"
#include "../Audio/AudioEngine.h"
#include <glad/glad.h>
#include <imgui.h>
#include <cmath>
#include <algorithm>
#include <iostream>

namespace Hela {

CombatSystem::CombatSystem() {
    for (auto& d : m_Debris) d.Active = false;
    for (auto& n : m_DamageNumbers) n.Active = false;
}

void CombatSystem::Reset() {
    for (auto& d : m_Debris) d.Active = false;
    for (auto& n : m_DamageNumbers) n.Active = false;
    m_DummyPitch = 0.0f;
    m_DummyPitchVel = 0.0f;
    m_DummyYaw = 0.0f;
    m_DummyYawVel = 0.0f;
    m_DummyFlashTimer = 0.0f;
    m_PlayerHealth = 100.0f;
    m_PlayerMaxHealth = 100.0f;
    m_PlayerDamageVignette = 0.0f;
    m_PlayerIsDead = false;
    m_RespawnTimer = 0.0f;
}

void CombatSystem::DamagePlayer(float amount, const Vec3& knockbackDir, Camera3D& camera) {
    if (m_PlayerIsDead) return;

    m_PlayerHealth = std::max(0.0f, m_PlayerHealth - amount);
    m_PlayerDamageVignette = 1.0f;

    // Apply trauma screen shake
    camera.AddScreenShake(0.55f);

    // Apply knockback impulse to player camera position
    Vec3 knockback = knockbackDir.Normalized() * 0.45f;
    knockback.y = 0.15f; // Slight lift
    camera.SetPosition(camera.GetPlayerPosition() + knockback + Vec3(0.0f, 1.6f, 0.0f));

    if (m_PlayerHealth <= 0.0f) {
        m_PlayerIsDead = true;
        m_RespawnTimer = 2.8f;
    }
}

void CombatSystem::HealPlayer(float amount) {
    if (m_PlayerIsDead) return;
    m_PlayerHealth = std::min(m_PlayerMaxHealth, m_PlayerHealth + amount);
}

size_t CombatSystem::GetActiveDebrisCount() const {
    size_t count = 0;
    for (const auto& d : m_Debris) {
        if (d.Active) count++;
    }
    return count;
}

size_t CombatSystem::GetActiveDamageNumberCount() const {
    size_t count = 0;
    for (const auto& n : m_DamageNumbers) {
        if (n.Active) count++;
    }
    return count;
}

void CombatSystem::SpawnUrnShatter(const Vec3& origin, const Vec3& hitDir, PBRMaterialType material,
                                   ParticleSystem* particles, AudioEngine* audio, Camera3D* camera) {
    std::uniform_real_distribution<float> disAngle(0.0f, 6.2831853f);
    std::uniform_real_distribution<float> disSpeed(3.2f, 7.5f);
    std::uniform_real_distribution<float> disUp(3.0f, 6.8f);
    std::uniform_real_distribution<float> disSpin(-650.0f, 650.0f);
    std::uniform_real_distribution<float> disScale(0.08f, 0.17f);
    std::uniform_real_distribution<float> disLife(3.5f, 5.2f);
    std::uniform_real_distribution<float> disOffset(-0.15f, 0.15f);

    Vec3 normHit = hitDir.LengthSquared() > 0.001f ? hitDir.Normalized() : Vec3(0, 0, -1);

    // Spawn 16 physical debris shards with radial impulse and high-speed spin
    for (int i = 0; i < 16; ++i) {
        auto& shard = m_Debris[m_NextDebrisIdx];
        m_NextDebrisIdx = (m_NextDebrisIdx + 1) % MAX_DEBRIS;

        shard.Active = true;
        shard.Life = 0.0f;
        shard.MaxLife = disLife(m_Rng);
        shard.Material = material;
        shard.Bounces = 0;
        shard.FloorY = -0.45f;

        shard.Position = origin + Vec3(disOffset(m_Rng), disOffset(m_Rng) + 0.1f, disOffset(m_Rng));

        // Radial outward burst + impact momentum transfer
        float angle = (static_cast<float>(i) / 16.0f) * 6.2831853f + disOffset(m_Rng);
        Vec3 radialDir = {std::cos(angle), 0.0f, std::sin(angle)};
        float speed = disSpeed(m_Rng);
        float upSpeed = disUp(m_Rng);

        shard.Velocity = normHit * (speed * 0.45f) + radialDir * speed + Vec3(0.0f, upSpeed, 0.0f);

        shard.Rotation = {disAngle(m_Rng) * 57.29f, disAngle(m_Rng) * 57.29f, disAngle(m_Rng) * 57.29f};
        shard.AngularVelocity = {disSpin(m_Rng), disSpin(m_Rng), disSpin(m_Rng)};

        float s = disScale(m_Rng);
        shard.Scale = {s, s * 0.75f, s * 1.25f}; // Irregular triangular shards
    }

    // Ceramic shatter audio
    if (audio) {
        audio->PlayUrnShatter(origin);
    }

    // Impact sparks and ceramic dust burst
    if (particles) {
        particles->SpawnImpactSparks(origin, Vec3(0.0f, 1.0f, 0.0f), Vec4(0.88f, 0.74f, 0.40f, 1.0f), 45);
        particles->SpawnShockwaveRing(origin, Vec3(0.0f, 1.0f, 0.0f), Vec4(0.92f, 0.82f, 0.45f, 1.0f));
    }

    // Heavy screen shake trauma from shattering urn
    if (camera) {
        camera->AddScreenShake(0.45f);
    }
}

void CombatSystem::SpawnDamageNumber(const Vec3& worldPos, int damage, bool isCrit, SpellElement element) {
    auto& num = m_DamageNumbers[m_NextDamageIdx];
    m_NextDamageIdx = (m_NextDamageIdx + 1) % MAX_DAMAGE_NUMBERS;

    num.Active = true;
    num.Damage = damage;
    num.IsCrit = isCrit;
    num.Element = element;
    num.Life = 0.0f;
    num.MaxLife = isCrit ? 1.45f : 1.20f;

    std::uniform_real_distribution<float> disOff(-0.18f, 0.18f);
    num.WorldPos = worldPos + Vec3(disOff(m_Rng), 0.25f, disOff(m_Rng));

    // Upward float with slight lateral drift
    num.Velocity = {disOff(m_Rng) * 0.8f, isCrit ? 1.60f : 1.30f, disOff(m_Rng) * 0.8f};

    // Color by element
    switch (element) {
        case SpellElement::CyberArcane:
            num.Color = {0.15f, 0.90f, 1.0f, 1.0f}; // Electric Cyan
            break;
        case SpellElement::SolarGold:
            num.Color = {1.0f, 0.82f, 0.20f, 1.0f}; // Solar Amber Gold
            break;
        case SpellElement::VoidCrimson:
            num.Color = {1.0f, 0.25f, 0.38f, 1.0f}; // Void Crimson Red
            break;
        case SpellElement::EmeraldPulse:
            num.Color = {0.20f, 0.95f, 0.50f, 1.0f}; // Emerald Green
            break;
    }
}

void CombatSystem::OnEntityHit(EntityRecord& entity, const Vec3& hitPoint, const Vec3& hitNormal, const Vec3& projDir,
                               SpellElement element, ParticleSystem* particles, AudioEngine* audio, Camera3D* camera) {
    std::uniform_real_distribution<float> disDmg(0.0f, 1.0f);
    std::uniform_real_distribution<float> disCrit(0.0f, 1.0f);

    // Calculate base damage and crit roll by element
    float baseDmg = 0.0f;
    float critChance = 0.20f; // 20% standard crit rate

    switch (element) {
        case SpellElement::CyberArcane:
            baseDmg = 180.0f + disDmg(m_Rng) * 60.0f; // 180..240
            critChance = 0.25f;
            break;
        case SpellElement::SolarGold:
            baseDmg = 320.0f + disDmg(m_Rng) * 130.0f; // 320..450 (High Damage)
            critChance = 0.50f; // Solar Flare Crits!
            break;
        case SpellElement::VoidCrimson:
            baseDmg = 260.0f + disDmg(m_Rng) * 80.0f; // 260..340
            critChance = 0.25f;
            break;
        case SpellElement::EmeraldPulse:
            baseDmg = 140.0f + disDmg(m_Rng) * 60.0f; // 140..200
            critChance = 0.15f;
            break;
    }

    bool isCrit = disCrit(m_Rng) < critChance;
    if (isCrit) {
        baseDmg *= 1.55f; // +55% Critical Strike multiplier
    }
    int finalDamage = static_cast<int>(std::round(baseDmg));

    if (entity.HasInteractive) {
        // Case 1: Destructible Urn
        if (entity.Interactive.Type == InteractiveType::DestructibleUrn) {
            entity.Interactive.Health -= baseDmg;
            SpawnDamageNumber(hitPoint + Vec3(0.0f, 0.35f, 0.0f), finalDamage, isCrit, element);

            if (entity.Interactive.Health <= 0.0f) {
                // Shatter the urn into 16 physical tumbling shards!
                entity.Tag.Active = false; // Hide the intact model
                SpawnUrnShatter(entity.Transform.Position + Vec3(0.0f, 0.40f, 0.0f), projDir,
                                entity.Mesh.MaterialType, particles, audio, camera);
            } else {
                if (audio) audio->PlaySpellImpact(hitPoint, false);
                if (particles) particles->SpawnImpactSparks(hitPoint, hitNormal, Vec4(0.85f, 0.72f, 0.40f, 1.0f), 20);
                if (camera) camera->AddScreenShake(0.18f);
            }
        }
        // Case 2: Arcane Training Target Dummy
        else if (entity.Interactive.Type == InteractiveType::TargetDummy) {
            entity.Interactive.Health -= baseDmg;
            if (entity.Interactive.Health <= 10.0f) {
                entity.Interactive.Health = entity.Interactive.MaxHealth; // Endless training resilience
            }

            SpawnDamageNumber(hitPoint + Vec3(0.0f, 0.45f, 0.0f), finalDamage, isCrit, element);

            // Reactive Spring Wobble: Kick backwards along impact line
            float kickIntensity = isCrit ? 260.0f : 190.0f;
            m_DummyPitchVel += kickIntensity;
            m_DummyFlashTimer = 0.24f; // White-hot hit flash

            if (audio) {
                audio->PlayDummyHit(hitPoint, isCrit);
            }
            if (particles) {
                Vec4 col = (element == SpellElement::SolarGold) ? Vec4(1.0f, 0.85f, 0.25f, 1.0f) :
                           (element == SpellElement::VoidCrimson) ? Vec4(1.0f, 0.25f, 0.38f, 1.0f) :
                           (element == SpellElement::EmeraldPulse) ? Vec4(0.2f, 0.95f, 0.5f, 1.0f) :
                                                                    Vec4(0.15f, 0.92f, 1.0f, 1.0f);
                particles->SpawnImpactSparks(hitPoint, hitNormal, col, isCrit ? 48 : 24);
            }
            if (camera) {
                camera->AddScreenShake(isCrit ? 0.35f : 0.22f);
            }
        }
    } else {
        // Generic entity hit
        SpawnDamageNumber(hitPoint + Vec3(0.0f, 0.30f, 0.0f), finalDamage, isCrit, element);
        if (audio) audio->PlaySpellImpact(hitPoint, false);
        if (camera) camera->AddScreenShake(0.15f);
    }
}

void CombatSystem::Update(float deltaTime, Scene* scene, Camera3D* camera) {
    // 1. Update Physical Debris Shards
    for (auto& shard : m_Debris) {
        if (!shard.Active) continue;

        shard.Life += deltaTime;
        if (shard.Life >= shard.MaxLife) {
            shard.Active = false;
            continue;
        }

        // Gravity
        shard.Velocity.y += -19.5f * deltaTime;

        // Position & Rotation Integration
        shard.Position = shard.Position + shard.Velocity * deltaTime;
        shard.Rotation = shard.Rotation + shard.AngularVelocity * deltaTime;

        // Floor Collision & Bouncing Resolution at ground platform (y = -0.45f)
        if (shard.Position.y <= shard.FloorY) {
            shard.Position.y = shard.FloorY;
            shard.Velocity.y = -shard.Velocity.y * 0.44f; // Restitution bounce damping
            shard.Velocity.x *= 0.65f;                    // Kinetic friction
            shard.Velocity.z *= 0.65f;
            shard.AngularVelocity = shard.AngularVelocity * 0.65f;
            shard.Bounces++;

            if (std::abs(shard.Velocity.y) < 0.25f) {
                shard.Velocity.y = 0.0f;
            }
        }
    }

    // 2. Update 3D Floating Combat Damage Numbers
    for (auto& num : m_DamageNumbers) {
        if (!num.Active) continue;

        num.Life += deltaTime;
        if (num.Life >= num.MaxLife) {
            num.Active = false;
            continue;
        }

        num.WorldPos = num.WorldPos + num.Velocity * deltaTime;
        // Smooth upward deceleration
        num.Velocity.y = std::max(0.20f, num.Velocity.y - deltaTime * 0.95f);
    }

    // 3. Update Arcane Training Target Dummy Damped Spring Oscillation
    const float springK = 85.0f;    // Spring stiffness (rad^2/s^2)
    const float damping = 8.2f;     // Damping ratio
    float pitchAccel = -springK * m_DummyPitch - damping * m_DummyPitchVel;
    m_DummyPitchVel += pitchAccel * deltaTime;
    m_DummyPitch += m_DummyPitchVel * deltaTime;

    if (m_DummyFlashTimer > 0.0f) {
        m_DummyFlashTimer = std::max(0.0f, m_DummyFlashTimer - deltaTime);
    }

    // Apply reactive wobble rotation directly to any TargetDummy entity in the scene
    if (scene) {
        for (auto& entity : scene->GetEntities()) {
            if (!entity.Tag.Active) continue;
            if (entity.HasInteractive && entity.Interactive.Type == InteractiveType::TargetDummy) {
                entity.Transform.Rotation.x = m_DummyPitch;
            }
        }
    }

    // 4. Update Player Combat State (Damage Vignette & Respawn)
    m_PlayerDamageVignette = std::max(0.0f, m_PlayerDamageVignette - deltaTime * 2.2f);
    if (m_PlayerIsDead) {
        m_RespawnTimer -= deltaTime;
        if (m_RespawnTimer <= 0.0f) {
            m_PlayerHealth = m_PlayerMaxHealth;
            m_PlayerIsDead = false;
            if (camera) {
                camera->SetPosition({0.0f, 1.85f, 0.0f});
            }
        }
    }
}

void CombatSystem::RenderDebris(int locModel, unsigned int cubeVAO) {
    if (cubeVAO == 0 || m_Debris.empty()) return;
    glBindVertexArray(cubeVAO);
    for (const auto& d : m_Debris) {
        if (!d.Active) continue;

        // Shrink scale slightly near end of life
        float scaleFactor = 1.0f;
        if (d.Life > d.MaxLife - 0.7f) {
            scaleFactor = std::max(0.0f, (d.MaxLife - d.Life) / 0.7f);
        }

        Vec3 s = d.Scale * scaleFactor;
        Mat4 model = Mat4::Translation(d.Position) *
                     Mat4::RotateY(ToRadians(d.Rotation.y)) *
                     Mat4::RotateX(ToRadians(d.Rotation.x)) *
                     Mat4::RotateZ(ToRadians(d.Rotation.z)) *
                     Mat4::Scale(s);

        glUniformMatrix4fv(locModel, 1, GL_FALSE, model.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }
}

void CombatSystem::RenderDamageNumbers(const Camera3D& camera, const Mat4& view, const Mat4& projection,
                                       float screenWidth, float screenHeight) {
    if (!ImGui::GetCurrentContext()) return;
    ImDrawList* drawList = ImGui::GetForegroundDrawList();
    if (!drawList) return;

    for (const auto& num : m_DamageNumbers) {
        if (!num.Active) continue;

        // Transform 3D World Space -> 4D Homogeneous Clip Space
        Vec4 viewSpace = view * Vec4(num.WorldPos, 1.0f);
        Vec4 clipSpace = projection * viewSpace;

        // Behind camera culling
        if (clipSpace.w <= 0.1f) continue;

        float invW = 1.0f / clipSpace.w;
        float ndcX = clipSpace.x * invW;
        float ndcY = clipSpace.y * invW;
        float ndcZ = clipSpace.z * invW;

        // Screen bounds culling with margin
        if (ndcZ < -1.0f || ndcZ > 1.0f || ndcX < -1.15f || ndcX > 1.15f || ndcY < -1.15f || ndcY > 1.15f) {
            continue;
        }

        // NDC [-1, 1] -> Window Pixel Coordinates
        float screenX = (ndcX * 0.5f + 0.5f) * screenWidth;
        float screenY = (1.0f - (ndcY * 0.5f + 0.5f)) * screenHeight;

        // Alpha fade out over last 0.4 seconds
        float alpha = 1.0f;
        if (num.Life >= num.MaxLife - 0.4f) {
            alpha = std::clamp((num.MaxLife - num.Life) / 0.4f, 0.0f, 1.0f);
        }

        // Pop scale at birth
        float popScale = 1.0f;
        if (num.Life < 0.12f) {
            popScale = 1.0f + (1.0f - (num.Life / 0.12f)) * 0.35f;
        }

        std::string text = num.IsCrit ? ("CRIT! " + std::to_string(num.Damage)) : ("-" + std::to_string(num.Damage));
        ImVec2 textSize = ImGui::CalcTextSize(text.c_str());
        textSize.x *= popScale;
        textSize.y *= popScale;

        ImVec2 textPos = ImVec2(screenX - textSize.x * 0.5f, screenY - textSize.y * 0.5f);

        uint32_t shadowCol = ImColor(0.0f, 0.0f, 0.0f, alpha * 0.90f);
        uint32_t textCol = ImColor(num.Color.x, num.Color.y, num.Color.z, alpha);

        // Highlight Pill Badge for Critical Strikes
        if (num.IsCrit) {
            ImVec2 pMin = ImVec2(textPos.x - 7.0f, textPos.y - 3.0f);
            ImVec2 pMax = ImVec2(textPos.x + textSize.x + 7.0f, textPos.y + textSize.y + 3.0f);
            drawList->AddRectFilled(pMin, pMax, ImColor(0.06f, 0.07f, 0.09f, alpha * 0.92f), 4.0f);
            drawList->AddRect(pMin, pMax, ImColor(1.0f, 0.82f, 0.20f, alpha * 0.95f), 4.0f, 0, 1.5f);
        }

        // Multi-pass drop shadow for maximum legibility in any HDR lighting
        drawList->AddText(ImVec2(textPos.x + 1.5f, textPos.y + 1.5f), shadowCol, text.c_str());
        drawList->AddText(ImVec2(textPos.x - 1.0f, textPos.y), shadowCol, text.c_str());
        drawList->AddText(ImVec2(textPos.x + 1.0f, textPos.y), shadowCol, text.c_str());
        drawList->AddText(ImVec2(textPos.x, textPos.y - 1.0f), shadowCol, text.c_str());
        drawList->AddText(ImVec2(textPos.x, textPos.y + 1.0f), shadowCol, text.c_str());

        // Main colored damage text
        drawList->AddText(textPos, textCol, text.c_str());
    }
}

} // namespace Hela

#include "BattleRoyaleSystem.cpp"
#include "SurvivalSystem.cpp"
