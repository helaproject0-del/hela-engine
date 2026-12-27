#include "SpellSystem.h"
#include "Renderer.h"
#include "Model.h"
#include "../Audio/AudioEngine.h"
#include "../Scene/Scene.h"
#include "../Combat/CombatSystem.h"
#include "../Combat/RogueGuardian.h"
#include <glad/glad.h>
#include <iostream>
#include <cmath>
#include <algorithm>

namespace Hela {

static const char* s_SpellVertexShader = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec4 aColor;
layout (location = 2) in vec2 aTexCoord;

uniform mat4 uView;
uniform mat4 uProjection;

out vec4 FragColorMod;
out vec2 TexCoord;

void main() {
    FragColorMod = aColor;
    TexCoord = aTexCoord;
    gl_Position = uProjection * uView * vec4(aPos, 1.0);
}
)";

static const char* s_SpellFragmentShader = R"(
#version 330 core
in vec4 FragColorMod;
in vec2 TexCoord;
out vec4 FragColor;

void main() {
    // Multi-layer glowing plasma orb: White incandescent core + colored plasma corona
    vec2 centered = TexCoord - vec2(0.5);
    float dist = length(centered);
    if (dist > 0.5) discard;

    float outerGlow = smoothstep(0.5, 0.05, dist);
    float innerCore = smoothstep(0.18, 0.0, dist) * 1.5;

    vec3 coreColor = vec3(1.0, 1.0, 1.0) * innerCore;
    vec3 plasmaColor = FragColorMod.rgb * outerGlow * 1.8;

    float alpha = smoothstep(0.5, 0.1, dist) * FragColorMod.a;
    FragColor = vec4(plasmaColor + coreColor, alpha);
}
)";

bool SpellSystem::Initialize() {
    auto checkShader = [](GLuint shader, const char* name) {
        GLint success;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
        if (!success) {
            char log[1024];
            glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
            std::cerr << "[HELA SPELL ERROR] " << name << " compile failed:\n" << log << std::endl;
        }
    };

    GLuint vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &s_SpellVertexShader, nullptr);
    glCompileShader(vs);
    checkShader(vs, "SpellVertexShader");

    GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &s_SpellFragmentShader, nullptr);
    glCompileShader(fs);
    checkShader(fs, "SpellFragmentShader");

    m_ShaderProgram = glCreateProgram();
    glAttachShader(m_ShaderProgram, vs);
    glAttachShader(m_ShaderProgram, fs);
    glLinkProgram(m_ShaderProgram);

    glDeleteShader(vs);
    glDeleteShader(fs);

    m_LocView = glGetUniformLocation(m_ShaderProgram, "uView");
    m_LocProjection = glGetUniformLocation(m_ShaderProgram, "uProjection");

    glGenVertexArrays(1, &m_VAO);
    glGenBuffers(1, &m_VBO);

    glBindVertexArray(m_VAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
    glBufferData(GL_ARRAY_BUFFER, MAX_PROJECTILES * 6 * sizeof(ParticleVertex), nullptr, GL_DYNAMIC_DRAW);

    // Position
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(ParticleVertex), (void*)offsetof(ParticleVertex, Position));
    // Color
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(ParticleVertex), (void*)offsetof(ParticleVertex, Color));
    // TexCoord
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(ParticleVertex), (void*)offsetof(ParticleVertex, TexCoord));

    glBindVertexArray(0);

    for (auto& p : m_Projectiles) p.Active = false;
    for (auto& f : m_Flashes) f.Active = false;

    std::cout << "[HELA OK] Advanced Spell & Arcane Plasma Combat System Initialized!" << std::endl;
    return true;
}

Vec4 SpellSystem::GetElementColor(SpellElement elem) const {
    switch (elem) {
        case SpellElement::CyberArcane: return {0.15f, 0.92f, 1.0f, 1.0f};  // Electric Cyan
        case SpellElement::SolarGold:   return {1.0f, 0.82f, 0.22f, 1.0f};  // Radiant Solar Gold
        case SpellElement::VoidCrimson: return {1.0f, 0.18f, 0.38f, 1.0f};  // Dark Crimson Void
        case SpellElement::EmeraldPulse:return {0.20f, 1.0f, 0.50f, 1.0f};  // Bio Emerald Pulse
    }
    return {0.15f, 0.92f, 1.0f, 1.0f};
}

const char* SpellSystem::GetElementName(SpellElement elem) const {
    switch (elem) {
        case SpellElement::CyberArcane: return "Cyber-Arcane Plasma (Cyan)";
        case SpellElement::SolarGold:   return "Solar Flare (Gold)";
        case SpellElement::VoidCrimson: return "Void Detonator (Crimson)";
        case SpellElement::EmeraldPulse:return "Emerald Pulse (Green)";
    }
    return "Unknown Element";
}

bool SpellSystem::Cast(const Vec3& origin, const Vec3& direction, AudioEngine* audio) {
    if (m_CooldownTimer > 0.0f) return false;
    if (m_CurrentMana < m_ManaCostPerShot) return false;

    // Find inactive projectile slot
    SpellProjectile* targetSlot = nullptr;
    for (auto& p : m_Projectiles) {
        if (!p.Active) {
            targetSlot = &p;
            break;
        }
    }
    if (!targetSlot) return false; // Max active projectiles reached

    m_CurrentMana -= m_ManaCostPerShot;
    m_CooldownTimer = m_CooldownDuration;
    m_RecoilIntensity = 1.0f; // Trigger dynamic reticle recoil kick

    Vec3 dir = direction.LengthSquared() > 0.001f ? direction.Normalized() : Vec3(0, 0, -1);

    targetSlot->Active = true;
    targetSlot->Element = m_CurrentElement;
    targetSlot->Color = GetElementColor(m_CurrentElement);
    targetSlot->Position = origin;
    targetSlot->PrevPosition = origin;
    targetSlot->Velocity = dir * m_ProjectileSpeed;
    targetSlot->Radius = 0.22f;
    targetSlot->Life = 0.0f;
    targetSlot->MaxLife = 3.5f;
    targetSlot->TrailTimer = 0.0f;
    targetSlot->LightIntensity = 3.8f;

    if (audio) {
        float pitch = 1.0f;
        if (m_CurrentElement == SpellElement::SolarGold) pitch = 0.88f;
        else if (m_CurrentElement == SpellElement::VoidCrimson) pitch = 0.78f;
        else if (m_CurrentElement == SpellElement::EmeraldPulse) pitch = 1.15f;
        audio->PlaySpellCast(origin, pitch);
    }

    return true;
}

bool SpellSystem::CheckSegmentCollision(const Vec3& start, const Vec3& end, Vec3& outHitPoint, Vec3& outHitNormal, int& outHitBrazier, bool& outHitRelic, uint32_t& outHitEntityID, const Renderer3D& renderer, const Scene* scene) {
    outHitBrazier = -1;
    outHitRelic = false;
    outHitEntityID = 0;

    float minT = 2.0f; // Must be in [0, 1]
    Vec3 bestNormal = {0.0f, 1.0f, 0.0f};

    Vec3 seg = end - start;
    float segLen = seg.Length();
    if (segLen < 0.0001f) return false;
    Vec3 segDir = seg / segLen;

    // 1. Check Floor Plane (Y = -0.45f)
    if (std::abs(seg.y) > 0.0001f) {
        float t = (-0.45f - start.y) / seg.y;
        if (t >= 0.0f && t <= 1.0f && t < minT) {
            float hx = start.x + t * seg.x;
            float hz = start.z + t * seg.z;
            if (std::abs(hx) <= 14.0f && std::abs(hz) <= 14.0f) {
                minT = t;
                bestNormal = {0.0f, 1.0f, 0.0f};
            }
        }
    }

    // 2. Check Courtyard Perimeter Walls (+-13.5)
    // North Wall: Z = -13.5
    if (std::abs(seg.z) > 0.0001f) {
        float t = (-13.5f - start.z) / seg.z;
        if (t >= 0.0f && t <= 1.0f && t < minT) {
            float hx = start.x + t * seg.x;
            float hy = start.y + t * seg.y;
            if (std::abs(hx) <= 14.0f && hy >= -0.5f && hy <= 5.0f) {
                minT = t;
                bestNormal = {0.0f, 0.0f, 1.0f};
            }
        }
    }
    // South Wall: Z = 13.5 (except entrance opening -3.0 to 3.0)
    if (std::abs(seg.z) > 0.0001f) {
        float t = (13.5f - start.z) / seg.z;
        if (t >= 0.0f && t <= 1.0f && t < minT) {
            float hx = start.x + t * seg.x;
            float hy = start.y + t * seg.y;
            if (std::abs(hx) >= 2.8f && std::abs(hx) <= 14.0f && hy >= -0.5f && hy <= 5.0f) {
                minT = t;
                bestNormal = {0.0f, 0.0f, -1.0f};
            }
        }
    }
    // East Wall: X = 13.5
    if (std::abs(seg.x) > 0.0001f) {
        float t = (13.5f - start.x) / seg.x;
        if (t >= 0.0f && t <= 1.0f && t < minT) {
            float hz = start.z + t * seg.z;
            float hy = start.y + t * seg.y;
            if (std::abs(hz) <= 14.0f && hy >= -0.5f && hy <= 5.0f) {
                minT = t;
                bestNormal = {-1.0f, 0.0f, 0.0f};
            }
        }
    }
    // West Wall: X = -13.5
    if (std::abs(seg.x) > 0.0001f) {
        float t = (-13.5f - start.x) / seg.x;
        if (t >= 0.0f && t <= 1.0f && t < minT) {
            float hz = start.z + t * seg.z;
            float hy = start.y + t * seg.y;
            if (std::abs(hz) <= 14.0f && hy >= -0.5f && hy <= 5.0f) {
                minT = t;
                bestNormal = {1.0f, 0.0f, 0.0f};
            }
        }
    }

    // Helper: Ray vs Vertical Cylinder
    auto testCylinder = [&](const Vec3& center, float rad, float minY, float maxY, Vec3& norm, float& tHit) -> bool {
        float dx = seg.x;
        float dz = seg.z;
        float ox = start.x - center.x;
        float oz = start.z - center.z;

        float a = dx * dx + dz * dz;
        if (a < 0.00001f) return false;

        float b = 2.0f * (ox * dx + oz * dz);
        float c = ox * ox + oz * oz - rad * rad;

        float disc = b * b - 4.0f * a * c;
        if (disc < 0.0f) return false;

        float sqrtD = std::sqrt(disc);
        float t1 = (-b - sqrtD) / (2.0f * a);

        if (t1 >= 0.0f && t1 <= 1.0f) {
            float hy = start.y + t1 * seg.y;
            if (hy >= minY && hy <= maxY) {
                tHit = t1;
                norm = Vec3(ox + t1 * dx, 0.0f, oz + t1 * dz).Normalized();
                return true;
            }
        }
        return false;
    };

    // 3. Check 4 Braziers
    for (int i = 0; i < 4; ++i) {
        Vec3 bPos = Renderer3D::BRAZIER_POSITIONS[i];
        Vec3 norm;
        float tHit = 0.0f;
        if (testCylinder(bPos, 0.85f, -0.4f, 1.4f, norm, tHit)) {
            if (tHit < minT) {
                minT = tHit;
                bestNormal = norm;
                outHitBrazier = i;
            }
        }
    }

    // 4. Check 8 Imperial Columns
    static const Vec3 columns[8] = {
        {-7.5f, 0.0f, -7.5f}, { 7.5f, 0.0f, -7.5f},
        {-7.5f, 0.0f,  7.5f}, { 7.5f, 0.0f,  7.5f},
        {-3.0f, 0.0f, -3.0f}, { 3.0f, 0.0f, -3.0f},
        {-3.0f, 0.0f,  3.0f}, { 3.0f, 0.0f,  3.0f}
    };
    for (int i = 0; i < 8; ++i) {
        float r = (i < 4) ? 0.75f : 0.55f;
        Vec3 norm;
        float tHit = 0.0f;
        if (testCylinder(columns[i], r, -0.5f, 6.0f, norm, tHit)) {
            if (tHit < minT) {
                minT = tHit;
                bestNormal = norm;
                outHitBrazier = -1;
            }
        }
    }

    // 5. Check Altar Tiers (AABB Box Collision)
    auto testAABB = [&](const Vec3& minB, const Vec3& maxB, Vec3& norm, float& tHit) -> bool {
        float tmin = 0.0f;
        float tmax = 1.0f;
        Vec3 nMin{0, 0, 0};

        for (int i = 0; i < 3; ++i) {
            float sPos = (i == 0) ? start.x : (i == 1 ? start.y : start.z);
            float sDir = (i == 0) ? seg.x : (i == 1 ? seg.y : seg.z);
            float bMin = (i == 0) ? minB.x : (i == 1 ? minB.y : minB.z);
            float bMax = (i == 0) ? maxB.x : (i == 1 ? maxB.y : maxB.z);

            if (std::abs(sDir) < 0.00001f) {
                if (sPos < bMin || sPos > bMax) return false;
            } else {
                float invD = 1.0f / sDir;
                float t1 = (bMin - sPos) * invD;
                float t2 = (bMax - sPos) * invD;
                float nSign = -1.0f;
                if (t1 > t2) { std::swap(t1, t2); nSign = 1.0f; }

                if (t1 > tmin) {
                    tmin = t1;
                    nMin = {0, 0, 0};
                    if (i == 0) nMin.x = nSign;
                    else if (i == 1) nMin.y = nSign;
                    else nMin.z = nSign;
                }
                tmax = std::min(tmax, t2);
                if (tmin > tmax) return false;
            }
        }
        if (tmin >= 0.0f && tmin <= 1.0f) {
            tHit = tmin;
            norm = nMin;
            return true;
        }
        return false;
    };

    Vec3 altarNorm;
    float tAltar = 0.0f;
    if (testAABB({-2.4f, -0.45f, -2.4f}, {2.4f, 0.40f, 2.4f}, altarNorm, tAltar)) {
        if (tAltar < minT) {
            minT = tAltar;
            bestNormal = altarNorm;
            outHitBrazier = -1;
        }
    }

    // 6. Check Cyber Relic (when resting on altar)
    if (!renderer.IsRelicCarried()) {
        Vec3 relicPos = renderer.GetRelicPosition();
        Vec3 toRelic = start - relicPos;
        float b = 2.0f * Vec3::Dot(seg, toRelic);
        float a = seg.LengthSquared();
        float c = toRelic.LengthSquared() - 0.70f * 0.70f;
        float disc = b * b - 4.0f * a * c;
        if (disc >= 0.0f) {
            float tRelic = (-b - std::sqrt(disc)) / (2.0f * a);
            if (tRelic >= 0.0f && tRelic <= 1.0f && tRelic < minT) {
                minT = tRelic;
                bestNormal = (start + seg * tRelic - relicPos).Normalized();
                outHitRelic = true;
                outHitBrazier = -1;
            }
        }
    }

    // 7. Check Scene Entities (Custom Models, Destructibles, Target Dummies, Cubes)
    if (scene) {
        for (const auto& entity : scene->GetEntities()) {
            if (!entity.Tag.Active) continue;

            if (entity.HasMesh && entity.Mesh.Shape == MeshShape::CustomModel) {
                auto model = ModelManager::GetOrLoadModel(entity.Mesh.ModelPath);
                if (!model || !model->IsLoaded()) continue;

                const auto& b = model->GetBounds();
                Vec3 pos = entity.Transform.Position;
                Vec3 sc = entity.Transform.Scale;

                Vec3 worldMin = { pos.x + b.min.x * sc.x, pos.y + b.min.y * sc.y, pos.z + b.min.z * sc.z };
                Vec3 worldMax = { pos.x + b.max.x * sc.x, pos.y + b.max.y * sc.y, pos.z + b.max.z * sc.z };

                Vec3 realMin = { std::min(worldMin.x, worldMax.x), std::min(worldMin.y, worldMax.y), std::min(worldMin.z, worldMax.z) };
                Vec3 realMax = { std::max(worldMin.x, worldMax.x), std::max(worldMin.y, worldMax.y), std::max(worldMin.z, worldMax.z) };

                Vec3 mNorm;
                float tM = 0.0f;
                if (testAABB(realMin, realMax, mNorm, tM)) {
                    if (tM < minT) {
                        minT = tM;
                        bestNormal = mNorm;
                        outHitBrazier = -1;
                        outHitRelic = false;
                        outHitEntityID = entity.ID;
                    }
                }
            } else if (entity.HasMesh && (entity.Mesh.Shape == MeshShape::Cube || entity.Mesh.Shape == MeshShape::Cylinder)) {
                if (entity.HasInteractive && (entity.Interactive.Type == InteractiveType::DestructibleUrn || entity.Interactive.Type == InteractiveType::TargetDummy)) {
                    Vec3 pos = entity.Transform.Position;
                    Vec3 sc = entity.Transform.Scale * 0.5f;
                    Vec3 realMin = pos - sc;
                    Vec3 realMax = pos + sc;
                    Vec3 mNorm;
                    float tM = 0.0f;
                    if (testAABB(realMin, realMax, mNorm, tM)) {
                        if (tM < minT) {
                            minT = tM;
                            bestNormal = mNorm;
                            outHitBrazier = -1;
                            outHitRelic = false;
                            outHitEntityID = entity.ID;
                        }
                    }
                }
            }
        }
    }

    if (minT <= 1.0f) {
        outHitPoint = start + seg * minT;
        outHitNormal = bestNormal;
        return true;
    }
    return false;
}

void SpellSystem::Update(float deltaTime, Renderer3D& renderer, ParticleSystem* particles, AudioEngine* audio, Scene* scene, CombatSystem* combat, Camera3D* camera) {
    // 1. Recharge Mana & Cooldown
    m_CurrentMana = std::min(m_CurrentMana + m_ManaRechargeRate * deltaTime, m_MaxMana);
    if (m_CooldownTimer > 0.0f) {
        m_CooldownTimer -= deltaTime;
    }
    m_RecoilIntensity = std::max(m_RecoilIntensity - deltaTime * 5.5f, 0.0f);

    // 2. Update Impact Flashes
    for (auto& f : m_Flashes) {
        if (!f.Active) continue;
        f.Life += deltaTime;
        if (f.Life >= f.MaxLife) {
            f.Active = false;
        } else {
            float t = 1.0f - (f.Life / f.MaxLife);
            f.Intensity = 6.5f * t * t;
        }
    }

    // 3. Update Active Projectiles
    for (auto& p : m_Projectiles) {
        if (!p.Active) continue;

        p.Life += deltaTime;
        if (p.Life >= p.MaxLife) {
            p.Active = false;
            continue;
        }

        p.PrevPosition = p.Position;
        p.Position = p.Position + p.Velocity * deltaTime;

        // Continuous Arcane Trail Particles
        p.TrailTimer += deltaTime;
        if (p.TrailTimer >= 0.012f && particles) {
            p.TrailTimer = 0.0f;
            particles->SpawnSpellTrail(p.Position, p.Velocity, p.Color, 0.085f, 0.32f);
        }

        // Swept Collision Detection with Rogue Guardian AI Boss!
        RogueGuardian* guardian = renderer.GetRogueGuardian();
        Vec3 guardHitPoint, guardHitNormal;
        float guardDist = 0.0f;
        if (guardian && guardian->IsActive() && guardian->CheckHit(p.PrevPosition, p.Position, guardHitPoint, guardHitNormal, guardDist)) {
            p.Active = false; // Projectile detonates on Guardian!

            // Trigger Dynamic Flash Light
            auto& flash = m_Flashes[m_NextFlashIndex];
            m_NextFlashIndex = (m_NextFlashIndex + 1) % MAX_FLASHES;
            flash.Active = true;
            flash.Position = guardHitPoint + guardHitNormal * 0.25f;
            flash.Color = {p.Color.x, p.Color.y, p.Color.z};
            flash.Intensity = 7.5f;
            flash.Life = 0.0f;
            flash.MaxLife = 0.28f;

            // Roll damage based on element
            float baseDmg = (p.Element == SpellElement::SolarGold) ? 380.0f :
                            (p.Element == SpellElement::VoidCrimson) ? 290.0f :
                            (p.Element == SpellElement::EmeraldPulse) ? 160.0f : 210.0f;
            bool isCrit = (p.Element == SpellElement::SolarGold) || ((std::rand() % 100) < 25);
            if (isCrit) baseDmg *= 1.6f;

            guardian->TakeDamage(baseDmg, isCrit, p.Element, guardHitPoint, p.Velocity.Normalized(), combat, particles, audio, camera);

            // Healing bonus: Emerald Pulse restores player health on contact!
            if (p.Element == SpellElement::EmeraldPulse && combat) {
                combat->HealPlayer(25.0f);
            }
            continue;
        }

        // Swept Collision Detection with Environment & Scene
        Vec3 hitPoint, hitNormal;
        int hitBrazier = -1;
        bool hitRelic = false;
        uint32_t hitEntityID = 0;

        if (CheckSegmentCollision(p.PrevPosition, p.Position, hitPoint, hitNormal, hitBrazier, hitRelic, hitEntityID, renderer, scene)) {
            p.Active = false; // Projectile detonates!

            // Trigger Dynamic Flash Light
            auto& flash = m_Flashes[m_NextFlashIndex];
            m_NextFlashIndex = (m_NextFlashIndex + 1) % MAX_FLASHES;
            flash.Active = true;
            flash.Position = hitPoint + hitNormal * 0.25f;
            flash.Color = {p.Color.x, p.Color.y, p.Color.z};
            flash.Intensity = 6.5f;
            flash.Life = 0.0f;
            flash.MaxLife = 0.26f;

            bool handledByCombat = false;
            if (hitEntityID != 0 && scene) {
                for (auto& entity : scene->GetEntities()) {
                    if (entity.ID == hitEntityID) {
                        if (combat) {
                            combat->OnEntityHit(entity, hitPoint, hitNormal, p.Velocity.Normalized(), p.Element, particles, audio, camera);
                            handledByCombat = true;
                        }
                        break;
                    }
                }
            }

            if (!handledByCombat) {
                // Trigger Visual Impact VFX
                if (particles) {
                    particles->SpawnImpactSparks(hitPoint, hitNormal, p.Color, 40);
                    particles->SpawnShockwaveRing(hitPoint, hitNormal, p.Color);
                }

                // Trigger Audio
                if (audio) {
                    audio->PlaySpellImpact(hitPoint, hitBrazier >= 0);
                }

                // Minor screen shake on environmental impact
                if (camera) {
                    camera->AddScreenShake(0.12f);
                }
            }

            // Interactive Gameplay: Ignite Brazier Flame on Hit!
            if (hitBrazier >= 0) {
                bool wasLit = renderer.IsBrazierLit(hitBrazier);
                if (!wasLit) {
                    renderer.SetBrazierLit(hitBrazier, true);
                    if (audio) {
                        audio->PlayBrazierIgnite(Renderer3D::BRAZIER_POSITIONS[hitBrazier]);
                        audio->SetBrazierLit(hitBrazier, true);
                    }
                    if (particles) {
                        particles->TriggerBrazierEmberBlast(Renderer3D::BRAZIER_POSITIONS[hitBrazier], 55);
                    }
                } else {
                    // Already burning: Erupt huge ember fountain!
                    if (particles) {
                        particles->TriggerBrazierEmberBlast(Renderer3D::BRAZIER_POSITIONS[hitBrazier], 35);
                    }
                }
            }

            // Interactive Gameplay: Resonate Cyber Relic on Hit!
            if (hitRelic) {
                if (audio) audio->PlayRelicCommune();
                if (particles) {
                    particles->SpawnShockwaveRing(hitPoint, Vec3(0, 1, 0), Vec4(0.2f, 0.95f, 1.0f, 1.0f));
                }
            }
        }
    }
}

void SpellSystem::Render(const Camera3D& camera, const Mat4& view, const Mat4& projection) {
    const float* v = view.Data();
    Vec3 camRight = {v[0], v[4], v[8]};
    Vec3 camUp    = {v[1], v[5], v[9]};

    std::vector<ParticleVertex> verts;
    verts.reserve(MAX_PROJECTILES * 12);

    for (const auto& p : m_Projectiles) {
        if (!p.Active) continue;

        // Draw Multi-Layer Billboard: Inner Core + Outer Radiant Corona
        // Layer 1: Inner White-Hot Plasma Core (Radius 0.22)
        float hSize = p.Radius;
        Vec3 r = camRight * hSize;
        Vec3 u = camUp * hSize;

        Vec3 p0 = p.Position - r - u;
        Vec3 p1 = p.Position + r - u;
        Vec3 p2 = p.Position + r + u;
        Vec3 p3 = p.Position - r + u;

        verts.push_back({p0, p.Color, {0.0f, 0.0f}});
        verts.push_back({p1, p.Color, {1.0f, 0.0f}});
        verts.push_back({p2, p.Color, {1.0f, 1.0f}});
        verts.push_back({p0, p.Color, {0.0f, 0.0f}});
        verts.push_back({p2, p.Color, {1.0f, 1.0f}});
        verts.push_back({p3, p.Color, {0.0f, 1.0f}});

        // Layer 2: Outer Glowing Aura (Radius 0.45)
        float hSizeOuter = p.Radius * 2.2f;
        Vec3 rO = camRight * hSizeOuter;
        Vec3 uO = camUp * hSizeOuter;

        Vec4 auraCol = {p.Color.x, p.Color.y, p.Color.z, 0.65f};
        Vec3 op0 = p.Position - rO - uO;
        Vec3 op1 = p.Position + rO - uO;
        Vec3 op2 = p.Position + rO + uO;
        Vec3 op3 = p.Position - rO + uO;

        verts.push_back({op0, auraCol, {0.0f, 0.0f}});
        verts.push_back({op1, auraCol, {1.0f, 0.0f}});
        verts.push_back({op2, auraCol, {1.0f, 1.0f}});
        verts.push_back({op0, auraCol, {0.0f, 0.0f}});
        verts.push_back({op2, auraCol, {1.0f, 1.0f}});
        verts.push_back({op3, auraCol, {0.0f, 1.0f}});
    }

    if (verts.empty()) return;

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE); // Additive luminous blending
    glDepthMask(GL_FALSE);
    glEnable(GL_DEPTH_TEST);

    glUseProgram(m_ShaderProgram);
    glUniformMatrix4fv(m_LocView, 1, GL_FALSE, view.Data());
    glUniformMatrix4fv(m_LocProjection, 1, GL_FALSE, projection.Data());

    glBindVertexArray(m_VAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
    glBufferSubData(GL_ARRAY_BUFFER, 0, verts.size() * sizeof(ParticleVertex), verts.data());

    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(verts.size()));

    glBindVertexArray(0);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void SpellSystem::GetActiveDynamicLights(Vec3 outPositions[3], Vec3 outColors[3], float outIntensities[3], float outRadii[3], int& count) const {
    count = 0;

    // 1. Give highest priority to recent impact flash explosions
    for (const auto& f : m_Flashes) {
        if (!f.Active || f.Intensity <= 0.05f) continue;
        if (count >= 3) return;

        outPositions[count] = f.Position;
        outColors[count] = f.Color;
        outIntensities[count] = f.Intensity;
        outRadii[count] = 12.0f;
        count++;
    }

    // 2. Add active flying projectiles
    for (const auto& p : m_Projectiles) {
        if (!p.Active) continue;
        if (count >= 3) return;

        outPositions[count] = p.Position;
        outColors[count] = {p.Color.x, p.Color.y, p.Color.z};
        outIntensities[count] = p.LightIntensity;
        outRadii[count] = 10.0f;
        count++;
    }
}

void SpellSystem::ClearAllProjectiles() {
    for (auto& p : m_Projectiles) p.Active = false;
    for (auto& f : m_Flashes) f.Active = false;
}

SpellSystem::~SpellSystem() {
    if (m_VAO) glDeleteVertexArrays(1, &m_VAO);
    if (m_VBO) glDeleteBuffers(1, &m_VBO);
    if (m_ShaderProgram) glDeleteProgram(m_ShaderProgram);
}

} // namespace Hela
