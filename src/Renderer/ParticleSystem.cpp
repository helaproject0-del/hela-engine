#include "ParticleSystem.h"
#include <iostream>
#include <cmath>
#include <random>

namespace Hela {

static const char* s_ParticleVertexShader = R"(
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

static const char* s_ParticleFragmentShader = R"(
#version 330 core
in vec4 FragColorMod;
in vec2 TexCoord;
out vec4 FragColor;

void main() {
    // Soft circular radial falloff with glowing incandescent core
    float dist = length(TexCoord - vec2(0.5));
    if (dist > 0.5) discard;

    float alpha = smoothstep(0.5, 0.0, dist) * FragColorMod.a;
    float core = smoothstep(0.20, 0.0, dist) * 0.75;
    vec3 finalColor = FragColorMod.rgb + vec3(core);

    FragColor = vec4(finalColor, alpha);
}
)";

static float RandomFloat(float min, float max) {
    static std::mt19937 gen(1337);
    std::uniform_real_distribution<float> dis(min, max);
    return dis(gen);
}

void ParticleSystem::SpawnEmber(Particle& p, const bool braziersLit[4]) {
    p.Type = ParticleType::FireEmber;

    // 4 Brazier centers
    static const Vec3 braziers[] = {
        {-3.6f, 0.85f, -3.6f},
        { 3.6f, 0.85f, -3.6f},
        {-3.6f, 0.85f,  3.6f},
        { 3.6f, 0.85f,  3.6f}
    };

    // Filter which braziers are currently active/lit
    int litIndices[4];
    int litCount = 0;
    for (int i = 0; i < 4; ++i) {
        if (!braziersLit || braziersLit[i]) {
            litIndices[litCount++] = i;
        }
    }

    if (litCount == 0) {
        // If all braziers are extinguished, don't spawn active embers
        p.Life = 0.0f;
        p.MaxLife = 1.0f;
        p.Position = {0.0f, -50.0f, 0.0f};
        return;
    }

    int pick = litIndices[static_cast<int>(RandomFloat(0.0f, static_cast<float>(litCount) - 0.001f))];
    Vec3 bPos = braziers[pick];

    float jitterAngle = RandomFloat(0.0f, 6.28318f);
    float jitterRadius = RandomFloat(0.0f, 0.35f);

    p.Position = {
        bPos.x + std::cos(jitterAngle) * jitterRadius,
        bPos.y + RandomFloat(0.05f, 0.25f),
        bPos.z + std::sin(jitterAngle) * jitterRadius
    };

    p.Velocity = {
        RandomFloat(-0.25f, 0.25f),
        RandomFloat(1.4f, 2.6f), // Upward convective heat draft
        RandomFloat(-0.25f, 0.25f)
    };

    p.MaxLife = RandomFloat(1.4f, 2.6f);
    p.Life = p.MaxLife;
    p.Size = RandomFloat(0.055f, 0.095f);
    p.Seed = RandomFloat(0.0f, 100.0f);
    p.Color = {1.0f, 0.95f, 0.7f, 1.0f}; // Incandescent white-hot spark
}

void ParticleSystem::SpawnDust(Particle& p, bool initialSpawn) {
    p.Type = ParticleType::DustMote;

    // Distribute throughout the temple courtyard sanctuary
    p.Position = {
        RandomFloat(-11.5f, 11.5f),
        initialSpawn ? RandomFloat(0.3f, 4.8f) : RandomFloat(0.2f, 1.0f),
        RandomFloat(-11.5f, 11.5f)
    };

    p.Velocity = {
        RandomFloat(-0.06f, 0.06f),
        RandomFloat(-0.03f, 0.05f),
        RandomFloat(-0.06f, 0.06f)
    };

    p.MaxLife = RandomFloat(8.0f, 16.0f);
    p.Life = initialSpawn ? RandomFloat(1.0f, p.MaxLife) : p.MaxLife;
    p.Size = RandomFloat(0.035f, 0.065f);
    p.Seed = RandomFloat(0.0f, 100.0f);
    p.Color = {1.0f, 0.88f, 0.58f, 0.5f}; // Golden atmospheric dust mote
}

bool ParticleSystem::Initialize() {
    auto checkShader = [](GLuint shader, const char* name) {
        GLint success;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
        if (!success) {
            char log[1024];
            glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
            std::cerr << "[HELA PARTICLE ERROR] " << name << " compile failed:\n" << log << std::endl;
        }
    };

    GLuint vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &s_ParticleVertexShader, nullptr);
    glCompileShader(vs);
    checkShader(vs, "ParticleVertexShader");

    GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &s_ParticleFragmentShader, nullptr);
    glCompileShader(fs);
    checkShader(fs, "ParticleFragmentShader");

    m_ShaderProgram = glCreateProgram();
    glAttachShader(m_ShaderProgram, vs);
    glAttachShader(m_ShaderProgram, fs);
    glLinkProgram(m_ShaderProgram);

    glDeleteShader(vs);
    glDeleteShader(fs);

    m_LocView = glGetUniformLocation(m_ShaderProgram, "uView");
    m_LocProjection = glGetUniformLocation(m_ShaderProgram, "uProjection");

    // Initialize particles
    m_Particles.resize(MAX_PARTICLES);
    for (size_t i = 0; i < NUM_FIRE_EMBERS; ++i) {
        SpawnEmber(m_Particles[i]);
        // Stagger ember start times so they don't all burst in wave 1
        m_Particles[i].Life = RandomFloat(0.05f, m_Particles[i].MaxLife);
    }
    for (size_t i = NUM_FIRE_EMBERS; i < NUM_FIRE_EMBERS + NUM_DUST_MOTES; ++i) {
        SpawnDust(m_Particles[i], true);
    }
    for (size_t i = NUM_FIRE_EMBERS + NUM_DUST_MOTES; i < MAX_PARTICLES; ++i) {
        m_Particles[i].Life = 0.0f;
        m_Particles[i].Color = {0.0f, 0.0f, 0.0f, 0.0f};
        m_Particles[i].Type = ParticleType::SpellTrail;
    }

    // Allocate vertex buffer (6 vertices per quad)
    m_VertexBuffer.resize(MAX_PARTICLES * 6);

    // Setup OpenGL Buffers
    glGenVertexArrays(1, &m_VAO);
    glGenBuffers(1, &m_VBO);

    glBindVertexArray(m_VAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
    glBufferData(GL_ARRAY_BUFFER, m_VertexBuffer.size() * sizeof(ParticleVertex), nullptr, GL_DYNAMIC_DRAW);

    // Vertex Attributes
    // Position (location = 0)
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(ParticleVertex), (void*)offsetof(ParticleVertex, Position));

    // Color (location = 1)
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(ParticleVertex), (void*)offsetof(ParticleVertex, Color));

    // TexCoord (location = 2)
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(ParticleVertex), (void*)offsetof(ParticleVertex, TexCoord));

    glBindVertexArray(0);

    std::cout << "[HELA OK] GPU Particle System Initialized (2500 Particles: Fire Embers, Dust Motes, Combat Spell Trails & Sparks)!" << std::endl;
    return true;
}

void ParticleSystem::Update(float deltaTime, const bool braziersLit[4]) {
    m_GlobalTimer += deltaTime;

    // 1. Update ambient Fire Embers
    for (size_t i = 0; i < NUM_FIRE_EMBERS; ++i) {
        auto& p = m_Particles[i];
        p.Life -= deltaTime;
        if (p.Life <= 0.0f) {
            SpawnEmber(p, braziersLit);
            continue;
        }

        float lifeFrac = p.Life / p.MaxLife;
        float swirlX = std::sin(m_GlobalTimer * 4.2f + p.Seed) * 0.45f;
        float swirlZ = std::cos(m_GlobalTimer * 3.8f + p.Seed * 1.3f) * 0.45f;

        p.Position.x += (p.Velocity.x + swirlX) * deltaTime;
        p.Position.y += p.Velocity.y * deltaTime;
        p.Position.z += (p.Velocity.z + swirlZ) * deltaTime;

        p.Velocity.y = std::max(p.Velocity.y - 0.35f * deltaTime, 0.4f);

        if (lifeFrac > 0.70f) {
            p.Color = {1.0f, 0.96f, 0.75f, 1.0f};
        } else if (lifeFrac > 0.35f) {
            float t = (lifeFrac - 0.35f) / 0.35f;
            p.Color = {1.0f, 0.45f + 0.51f * t, 0.08f + 0.67f * t, 0.95f};
        } else {
            float t = lifeFrac / 0.35f;
            p.Color = {0.85f * t, 0.15f * t, 0.03f * t, t * t};
        }
    }

    // 2. Update ambient Dust Motes
    for (size_t i = NUM_FIRE_EMBERS; i < NUM_FIRE_EMBERS + NUM_DUST_MOTES; ++i) {
        auto& p = m_Particles[i];
        p.Life -= deltaTime;
        if (p.Life <= 0.0f) {
            SpawnDust(p, false);
            continue;
        }

        float lifeFrac = p.Life / p.MaxLife;
        float driftX = std::sin(m_GlobalTimer * 0.8f + p.Seed) * 0.08f;
        float driftY = std::cos(m_GlobalTimer * 0.5f + p.Seed * 0.8f) * 0.04f;
        float driftZ = std::cos(m_GlobalTimer * 0.7f + p.Seed * 1.2f) * 0.08f;

        p.Position.x += (p.Velocity.x + driftX) * deltaTime;
        p.Position.y += (p.Velocity.y + driftY) * deltaTime;
        p.Position.z += (p.Velocity.z + driftZ) * deltaTime;

        if (p.Position.y > 5.0f || p.Position.y < 0.2f ||
            std::abs(p.Position.x) > 13.0f || std::abs(p.Position.z) > 13.0f) {
            SpawnDust(p, false);
        }

        float shimmer = (std::sin(m_GlobalTimer * 3.0f + p.Seed * 5.0f) * 0.25f + 0.75f);
        float edgeFade = std::sin(lifeFrac * 3.14159f);
        p.Color = {1.0f, 0.90f, 0.65f, 0.40f * shimmer * edgeFade};
    }

    // 3. Update Dynamic Combat & Spell Particles (Trails, Sparks, Shockwaves, Eruptions)
    for (size_t i = NUM_FIRE_EMBERS + NUM_DUST_MOTES; i < MAX_PARTICLES; ++i) {
        auto& p = m_Particles[i];
        if (p.Life <= 0.0f) continue;

        p.Life -= deltaTime;
        if (p.Life <= 0.0f) {
            p.Color.w = 0.0f;
            continue;
        }

        float lifeFrac = p.Life / p.MaxLife;

        if (p.Type == ParticleType::SpellTrail) {
            p.Position += p.Velocity * deltaTime;
            p.Size = std::max(p.Size - deltaTime * 0.06f, 0.015f);
            p.Color = {p.BaseColor.x, p.BaseColor.y, p.BaseColor.z, p.BaseColor.w * lifeFrac * 0.9f};
        } else if (p.Type == ParticleType::SpellSpark) {
            // Gravity & air drag
            p.Velocity.y -= 13.5f * deltaTime;
            p.Velocity = p.Velocity * (1.0f - 1.2f * deltaTime);
            p.Position += p.Velocity * deltaTime;

            // Floor bounce
            if (p.Position.y < -0.45f) {
                p.Position.y = -0.45f;
                p.Velocity.y = -p.Velocity.y * 0.40f;
                p.Velocity.x *= 0.65f;
                p.Velocity.z *= 0.65f;
            }

            // Incandescent cooling: white hot -> base color -> fade out
            if (lifeFrac > 0.65f) {
                float t = (lifeFrac - 0.65f) / 0.35f;
                p.Color = {
                    p.BaseColor.x * (1.0f - t) + 1.0f * t,
                    p.BaseColor.y * (1.0f - t) + 1.0f * t,
                    p.BaseColor.z * (1.0f - t) + 0.95f * t,
                    1.0f
                };
            } else {
                float t = lifeFrac / 0.65f;
                p.Color = {
                    p.BaseColor.x * (0.4f + 0.6f * t),
                    p.BaseColor.y * (0.4f + 0.6f * t),
                    p.BaseColor.z * (0.4f + 0.6f * t),
                    t * t
                };
            }
        } else if (p.Type == ParticleType::Shockwave) {
            p.Size += 7.0f * deltaTime;
            float alpha = lifeFrac * lifeFrac * 0.85f;
            p.Color = {p.BaseColor.x, p.BaseColor.y, p.BaseColor.z, alpha};
        } else if (p.Type == ParticleType::FootstepDust) {
            // Rising and expanding dust puff
            p.Velocity.y -= 0.65f * deltaTime;
            p.Velocity.x *= (1.0f - 2.8f * deltaTime);
            p.Velocity.z *= (1.0f - 2.8f * deltaTime);
            p.Position += p.Velocity * deltaTime;
            p.Size += 0.09f * deltaTime;
            float fade = std::sin(lifeFrac * 3.14159f);
            p.Color = {p.BaseColor.x, p.BaseColor.y, p.BaseColor.z, p.BaseColor.w * fade};
        } else if (p.Type == ParticleType::FireEmber) {
            // Ejected Brazier Embers
            p.Velocity.y -= 3.5f * deltaTime;
            p.Position += p.Velocity * deltaTime;
            float t = lifeFrac;
            p.Color = {1.0f, 0.4f + 0.5f * t, 0.05f + 0.6f * t, t * t};
        } else if (p.Type == ParticleType::RainDrop) {
            p.Position += p.Velocity * deltaTime;
            if (p.Position.y <= -0.45f) {
                p.Life = 0.0f;
            }
        } else if (p.Type == ParticleType::SnowFlake) {
            float sway = std::sin(m_GlobalTimer * 2.0f + p.Seed) * 0.45f;
            p.Position.x += (p.Velocity.x + sway) * deltaTime;
            p.Position.y += p.Velocity.y * deltaTime;
            p.Position.z += p.Velocity.z * deltaTime;
            if (p.Position.y <= -0.45f) {
                p.Life = 0.0f;
            }
        }
    }
}

void ParticleSystem::SpawnSpellTrail(const Vec3& pos, const Vec3& vel, const Vec4& color, float size, float life) {
    Particle& p = m_Particles[m_NextDynamicIndex];
    m_NextDynamicIndex = NUM_FIRE_EMBERS + NUM_DUST_MOTES + ((m_NextDynamicIndex - (NUM_FIRE_EMBERS + NUM_DUST_MOTES) + 1) % NUM_DYNAMIC_PARTICLES);

    p.Type = ParticleType::SpellTrail;
    p.Position = {
        pos.x + RandomFloat(-0.04f, 0.04f),
        pos.y + RandomFloat(-0.04f, 0.04f),
        pos.z + RandomFloat(-0.04f, 0.04f)
    };
    p.Velocity = vel * 0.05f + Vec3{RandomFloat(-0.35f, 0.35f), RandomFloat(-0.35f, 0.35f), RandomFloat(-0.35f, 0.35f)};
    p.Color = color;
    p.BaseColor = color;
    p.Size = size;
    p.MaxLife = life;
    p.Life = life;
    p.Seed = RandomFloat(0.0f, 100.0f);
}

void ParticleSystem::SpawnImpactSparks(const Vec3& pos, const Vec3& normal, const Vec4& color, int count) {
    Vec3 norm = normal.LengthSquared() > 0.001f ? normal.Normalized() : Vec3(0.0f, 1.0f, 0.0f);

    for (int i = 0; i < count; ++i) {
        Particle& p = m_Particles[m_NextDynamicIndex];
        m_NextDynamicIndex = NUM_FIRE_EMBERS + NUM_DUST_MOTES + ((m_NextDynamicIndex - (NUM_FIRE_EMBERS + NUM_DUST_MOTES) + 1) % NUM_DYNAMIC_PARTICLES);

        p.Type = ParticleType::SpellSpark;
        p.Position = pos + norm * 0.05f;

        Vec3 randomDir = {RandomFloat(-1.0f, 1.0f), RandomFloat(-1.0f, 1.0f), RandomFloat(-1.0f, 1.0f)};
        if (randomDir.LengthSquared() > 0.001f) randomDir = randomDir.Normalized();

        Vec3 burstDir = (norm * 1.5f + randomDir).Normalized();
        float speed = RandomFloat(3.5f, 12.0f);
        p.Velocity = burstDir * speed;

        p.Color = {1.0f, 1.0f, 0.95f, 1.0f};
        p.BaseColor = color;
        p.Size = RandomFloat(0.045f, 0.085f);
        p.MaxLife = RandomFloat(0.35f, 0.75f);
        p.Life = p.MaxLife;
        p.Seed = RandomFloat(0.0f, 100.0f);
    }
}

void ParticleSystem::SpawnShockwaveRing(const Vec3& pos, const Vec3& normal, const Vec4& color) {
    Particle& p = m_Particles[m_NextDynamicIndex];
    m_NextDynamicIndex = NUM_FIRE_EMBERS + NUM_DUST_MOTES + ((m_NextDynamicIndex - (NUM_FIRE_EMBERS + NUM_DUST_MOTES) + 1) % NUM_DYNAMIC_PARTICLES);

    p.Type = ParticleType::Shockwave;
    p.Position = pos + (normal.LengthSquared() > 0.001f ? normal.Normalized() * 0.08f : Vec3(0, 0.08f, 0));
    p.Velocity = {0.0f, 0.0f, 0.0f};
    p.Color = color;
    p.BaseColor = color;
    p.Size = 0.20f;
    p.MaxLife = 0.28f;
    p.Life = p.MaxLife;
    p.Seed = RandomFloat(0.0f, 100.0f);
}

void ParticleSystem::TriggerBrazierEmberBlast(const Vec3& pos, int count) {
    for (int i = 0; i < count; ++i) {
        Particle& p = m_Particles[m_NextDynamicIndex];
        m_NextDynamicIndex = NUM_FIRE_EMBERS + NUM_DUST_MOTES + ((m_NextDynamicIndex - (NUM_FIRE_EMBERS + NUM_DUST_MOTES) + 1) % NUM_DYNAMIC_PARTICLES);

        p.Type = ParticleType::FireEmber;
        p.Position = {pos.x + RandomFloat(-0.3f, 0.3f), pos.y + 0.4f, pos.z + RandomFloat(-0.3f, 0.3f)};
        p.Velocity = {RandomFloat(-2.5f, 2.5f), RandomFloat(4.0f, 8.5f), RandomFloat(-2.5f, 2.5f)};
        p.Color = {1.0f, 0.95f, 0.8f, 1.0f};
        p.BaseColor = {1.0f, 0.5f, 0.1f, 1.0f};
        p.Size = RandomFloat(0.06f, 0.11f);
        p.MaxLife = RandomFloat(1.2f, 2.2f);
        p.Life = p.MaxLife;
        p.Seed = RandomFloat(0.0f, 100.0f);
    }
}

void ParticleSystem::SpawnFootstepPuff(const Vec3& pos, const Vec3& moveDir, bool isSprinting, SurfaceMaterial material) {
    int count = isSprinting ? 9 : 5;
    Vec4 baseCol;
    float baseSize = isSprinting ? 0.08f : 0.05f;
    float maxLife = isSprinting ? 0.42f : 0.32f;

    switch (material) {
        case SurfaceMaterial::Cobblestone:
            baseCol = {0.72f, 0.68f, 0.62f, 0.55f}; // Pale stone grit motes
            break;
        case SurfaceMaterial::Marble:
            baseCol = {0.92f, 0.94f, 0.98f, 0.45f}; // Fine white/silver mineral powder
            break;
        case SurfaceMaterial::Wood:
            baseCol = {0.62f, 0.48f, 0.32f, 0.50f}; // Warm brown wood fiber motes
            break;
        case SurfaceMaterial::Grass:
            baseCol = {0.45f, 0.55f, 0.28f, 0.60f}; // Organic green-brown earth debris
            break;
        case SurfaceMaterial::Metal:
            baseCol = {1.0f, 0.85f, 0.4f, 0.85f};   // Tiny metallic sparks
            break;
        case SurfaceMaterial::Water:
            baseCol = {0.85f, 0.96f, 1.0f, 0.85f};  // Glistening crystalline water spray droplets
            baseSize = isSprinting ? 0.12f : 0.07f;
            maxLife = isSprinting ? 0.45f : 0.35f;
            break;
    }

    // Direction opposite to movement + slight outward radial scatter
    Vec3 backDir = (moveDir.LengthSquared() > 0.001f) ? (moveDir.Normalized() * -1.0f) : Vec3(0, 0, 0);

    for (int i = 0; i < count; ++i) {
        Particle& p = m_Particles[m_NextDynamicIndex];
        m_NextDynamicIndex = NUM_FIRE_EMBERS + NUM_DUST_MOTES + ((m_NextDynamicIndex - (NUM_FIRE_EMBERS + NUM_DUST_MOTES) + 1) % NUM_DYNAMIC_PARTICLES);

        p.Type = ParticleType::FootstepDust;
        p.Position = {
            pos.x + RandomFloat(-0.06f, 0.06f),
            pos.y + 0.02f,
            pos.z + RandomFloat(-0.06f, 0.06f)
        };

        float speed = isSprinting ? RandomFloat(0.8f, 1.8f) : RandomFloat(0.3f, 0.9f);
        Vec3 kickDir = backDir * speed + Vec3(RandomFloat(-0.35f, 0.35f), RandomFloat(0.2f, 0.7f), RandomFloat(-0.35f, 0.35f));
        if (material == SurfaceMaterial::Metal) {
            kickDir.y += 0.8f; // sparks bounce higher
        } else if (material == SurfaceMaterial::Water) {
            kickDir.y += 1.4f; // water droplets spray upward
        }

        p.Velocity = kickDir;
        p.Color = baseCol;
        p.BaseColor = baseCol;
        p.Size = RandomFloat(baseSize * 0.8f, baseSize * 1.3f);
        p.MaxLife = RandomFloat(maxLife * 0.8f, maxLife * 1.2f);
        p.Life = p.MaxLife;
        p.Seed = RandomFloat(0.0f, 100.0f);
    }
}

void ParticleSystem::Render(const Camera3D& camera, const Mat4& view, const Mat4& projection) {
    Vec3 camPos = camera.GetPosition();

    // Camera Right & Up vectors for true spherical billboarding
    // In camera space: View matrix rows/columns give camera axes
    // View = LookAt. Camera right is (view[0][0], view[1][0], view[2][0])
    // Camera up is (view[0][1], view[1][1], view[2][1])
    const float* v = view.Data();
    Vec3 camRight = {v[0], v[4], v[8]};
    Vec3 camUp    = {v[1], v[5], v[9]};

    size_t vertIndex = 0;

    for (const auto& p : m_Particles) {
        if (p.Life <= 0.0f || p.Color.w <= 0.01f) continue;

        Vec3 r, u;
        if (p.Type == ParticleType::RainDrop) {
            float hSize = p.Size * 0.4f;
            r = camRight * hSize;
            u = Vec3(0.0f, 1.0f, 0.0f) * (p.Size * 3.8f);
        } else {
            float hSize = p.Size * 0.5f;
            r = camRight * hSize;
            u = camUp * hSize;
        }

        // Quad 4 corners
        Vec3 p0 = p.Position - r - u; // Bottom-Left
        Vec3 p1 = p.Position + r - u; // Bottom-Right
        Vec3 p2 = p.Position + r + u; // Top-Right
        Vec3 p3 = p.Position - r + u; // Top-Left

        // Triangle 1: p0, p1, p2
        m_VertexBuffer[vertIndex++] = {p0, p.Color, {0.0f, 0.0f}};
        m_VertexBuffer[vertIndex++] = {p1, p.Color, {1.0f, 0.0f}};
        m_VertexBuffer[vertIndex++] = {p2, p.Color, {1.0f, 1.0f}};

        // Triangle 2: p0, p2, p3
        m_VertexBuffer[vertIndex++] = {p0, p.Color, {0.0f, 0.0f}};
        m_VertexBuffer[vertIndex++] = {p2, p.Color, {1.0f, 1.0f}};
        m_VertexBuffer[vertIndex++] = {p3, p.Color, {0.0f, 1.0f}};
    }

    if (vertIndex == 0) return;

    // Render with Additive Blending
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE); // Additive luminous blending
    glDepthMask(GL_FALSE);             // Don't write depth (avoids sorting/clipping)
    glEnable(GL_DEPTH_TEST);           // Test depth (properly hide behind columns and altar)

    glUseProgram(m_ShaderProgram);
    glUniformMatrix4fv(m_LocView, 1, GL_FALSE, view.Data());
    glUniformMatrix4fv(m_LocProjection, 1, GL_FALSE, projection.Data());

    glBindVertexArray(m_VAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
    glBufferSubData(GL_ARRAY_BUFFER, 0, vertIndex * sizeof(ParticleVertex), m_VertexBuffer.data());

    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertIndex));

    glBindVertexArray(0);

    // Restore render state
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void ParticleSystem::SpawnMuzzleFlash(const Vec3& pos, const Vec3& dir, float scale) {
    Vec3 forward = dir.LengthSquared() > 0.001f ? dir.Normalized() : Vec3(0, 0, -1);
    
    // 1. Incandescent Core Flash
    {
        Particle& p = m_Particles[m_NextDynamicIndex];
        m_NextDynamicIndex = NUM_FIRE_EMBERS + NUM_DUST_MOTES + ((m_NextDynamicIndex - (NUM_FIRE_EMBERS + NUM_DUST_MOTES) + 1) % NUM_DYNAMIC_PARTICLES);
        p.Type = ParticleType::Shockwave;
        p.Position = pos + forward * 0.06f;
        p.Velocity = forward * 0.5f;
        p.Color = {1.0f, 0.95f, 0.75f, 1.0f};
        p.BaseColor = {1.0f, 0.65f, 0.15f, 1.0f};
        p.Size = 0.22f * scale;
        p.MaxLife = 0.045f;
        p.Life = p.MaxLife;
        p.Seed = RandomFloat(0.0f, 100.0f);
    }

    // 2. High-speed Gunpowder Spark Spray
    int sparkCount = static_cast<int>(8 * scale);
    for (int i = 0; i < sparkCount; ++i) {
        Particle& p = m_Particles[m_NextDynamicIndex];
        m_NextDynamicIndex = NUM_FIRE_EMBERS + NUM_DUST_MOTES + ((m_NextDynamicIndex - (NUM_FIRE_EMBERS + NUM_DUST_MOTES) + 1) % NUM_DYNAMIC_PARTICLES);
        p.Type = ParticleType::SpellSpark;
        p.Position = pos;
        Vec3 coneSpread = forward + Vec3(RandomFloat(-0.25f, 0.25f), RandomFloat(-0.25f, 0.25f), RandomFloat(-0.25f, 0.25f));
        p.Velocity = coneSpread.Normalized() * RandomFloat(8.0f, 22.0f);
        p.Color = {1.0f, 0.9f, 0.5f, 1.0f};
        p.BaseColor = {1.0f, 0.45f, 0.1f, 1.0f};
        p.Size = RandomFloat(0.03f, 0.06f) * scale;
        p.MaxLife = RandomFloat(0.08f, 0.16f);
        p.Life = p.MaxLife;
        p.Seed = RandomFloat(0.0f, 100.0f);
    }
}

void ParticleSystem::SpawnBulletTracer(const Vec3& start, const Vec3& end, const Vec4& color) {
    Vec3 diff = end - start;
    float dist = diff.Length();
    if (dist < 0.1f) return;
    Vec3 dir = diff / dist;

    int segments = std::min(static_cast<int>(dist * 4.0f), 24);
    if (segments < 3) segments = 3;
    float step = dist / static_cast<float>(segments);

    for (int i = 0; i < segments; ++i) {
        Particle& p = m_Particles[m_NextDynamicIndex];
        m_NextDynamicIndex = NUM_FIRE_EMBERS + NUM_DUST_MOTES + ((m_NextDynamicIndex - (NUM_FIRE_EMBERS + NUM_DUST_MOTES) + 1) % NUM_DYNAMIC_PARTICLES);
        p.Type = ParticleType::SpellSpark;
        p.Position = start + dir * (step * static_cast<float>(i));
        p.Velocity = dir * 18.0f;
        p.Color = color;
        p.BaseColor = color;
        p.Size = 0.055f;
        p.MaxLife = 0.065f;
        p.Life = p.MaxLife;
        p.Seed = RandomFloat(0.0f, 100.0f);
    }
}

void ParticleSystem::SpawnBulletImpact(const Vec3& hitPoint, const Vec3& hitNormal, bool isMetal) {
    Vec3 norm = hitNormal.LengthSquared() > 0.001f ? hitNormal.Normalized() : Vec3(0, 1, 0);
    Vec4 sparkColor = isMetal ? Vec4(1.0f, 0.95f, 0.6f, 1.0f) : Vec4(1.0f, 0.75f, 0.3f, 1.0f);
    int sparkCount = isMetal ? 22 : 12;

    SpawnImpactSparks(hitPoint, norm, sparkColor, sparkCount);

    int puffCount = 5;
    for (int i = 0; i < puffCount; ++i) {
        Particle& p = m_Particles[m_NextDynamicIndex];
        m_NextDynamicIndex = NUM_FIRE_EMBERS + NUM_DUST_MOTES + ((m_NextDynamicIndex - (NUM_FIRE_EMBERS + NUM_DUST_MOTES) + 1) % NUM_DYNAMIC_PARTICLES);
        p.Type = ParticleType::DustMote;
        p.Position = hitPoint + norm * 0.08f;
        Vec3 randomSpread = {RandomFloat(-0.4f, 0.4f), RandomFloat(0.1f, 0.6f), RandomFloat(-0.4f, 0.4f)};
        p.Velocity = norm * 0.8f + randomSpread;
        p.Color = {0.7f, 0.68f, 0.65f, 0.45f};
        p.BaseColor = {0.7f, 0.68f, 0.65f, 0.45f};
        p.Size = RandomFloat(0.08f, 0.16f);
        p.MaxLife = RandomFloat(0.35f, 0.55f);
        p.Life = p.MaxLife;
        p.Seed = RandomFloat(0.0f, 100.0f);
    }
}

void ParticleSystem::SpawnRain(const Vec3& centerPos, int count, float windX, float windZ) {
    for (int i = 0; i < count; ++i) {
        Particle& p = m_Particles[m_NextDynamicIndex];
        m_NextDynamicIndex = NUM_FIRE_EMBERS + NUM_DUST_MOTES + ((m_NextDynamicIndex - (NUM_FIRE_EMBERS + NUM_DUST_MOTES) + 1) % NUM_DYNAMIC_PARTICLES);

        p.Type = ParticleType::RainDrop;
        p.Position = {
            centerPos.x + RandomFloat(-18.0f, 18.0f),
            centerPos.y + RandomFloat(6.0f, 16.0f),
            centerPos.z + RandomFloat(-18.0f, 18.0f)
        };
        p.Velocity = {windX * 5.0f, -24.0f, windZ * 5.0f};
        p.Color = {0.70f, 0.82f, 0.95f, 0.34f};
        p.BaseColor = p.Color;
        p.Size = RandomFloat(0.035f, 0.075f);
        p.MaxLife = 1.0f;
        p.Life = p.MaxLife;
        p.Seed = RandomFloat(0.0f, 100.0f);
    }
}

void ParticleSystem::SpawnSnow(const Vec3& centerPos, int count, float windX, float windZ) {
    for (int i = 0; i < count; ++i) {
        Particle& p = m_Particles[m_NextDynamicIndex];
        m_NextDynamicIndex = NUM_FIRE_EMBERS + NUM_DUST_MOTES + ((m_NextDynamicIndex - (NUM_FIRE_EMBERS + NUM_DUST_MOTES) + 1) % NUM_DYNAMIC_PARTICLES);

        p.Type = ParticleType::SnowFlake;
        p.Position = {
            centerPos.x + RandomFloat(-16.0f, 16.0f),
            centerPos.y + RandomFloat(4.0f, 14.0f),
            centerPos.z + RandomFloat(-16.0f, 16.0f)
        };
        p.Velocity = {windX * 0.8f, RandomFloat(-1.2f, -1.8f), windZ * 0.8f};
        p.Color = {0.95f, 0.98f, 1.0f, 0.85f};
        p.BaseColor = p.Color;
        p.Size = RandomFloat(0.04f, 0.07f);
        p.MaxLife = 8.0f;
        p.Life = p.MaxLife;
        p.Seed = RandomFloat(0.0f, 100.0f);
    }
}

ParticleSystem::~ParticleSystem() {
    if (m_VAO) glDeleteVertexArrays(1, &m_VAO);
    if (m_VBO) glDeleteBuffers(1, &m_VBO);
    if (m_ShaderProgram) glDeleteProgram(m_ShaderProgram);
}

} // namespace Hela
