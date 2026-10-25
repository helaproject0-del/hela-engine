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
    for (size_t i = 0; i < NUM_DUST_MOTES; ++i) {
        SpawnDust(m_Particles[i], true);
    }
    for (size_t i = NUM_DUST_MOTES; i < MAX_PARTICLES; ++i) {
        SpawnEmber(m_Particles[i]);
        // Stagger ember start times so they don't all burst in wave 1
        m_Particles[i].Life = RandomFloat(0.05f, m_Particles[i].MaxLife);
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

    std::cout << "[HELA OK] GPU Particle System Initialized (1000 Particles: Fire Embers & Dust Motes)!" << std::endl;
    return true;
}

void ParticleSystem::Update(float deltaTime, const bool braziersLit[4]) {
    m_GlobalTimer += deltaTime;

    for (auto& p : m_Particles) {
        p.Life -= deltaTime;
        if (p.Life <= 0.0f) {
            if (p.Type == ParticleType::FireEmber) {
                SpawnEmber(p, braziersLit);
            } else {
                SpawnDust(p, false);
            }
            continue;
        }

        float lifeFrac = p.Life / p.MaxLife; // 1.0 (newborn) -> 0.0 (death)

        if (p.Type == ParticleType::FireEmber) {
            // Convective updraft with chaotic vortex swirl
            float swirlX = std::sin(m_GlobalTimer * 4.2f + p.Seed) * 0.45f;
            float swirlZ = std::cos(m_GlobalTimer * 3.8f + p.Seed * 1.3f) * 0.45f;

            p.Position.x += (p.Velocity.x + swirlX) * deltaTime;
            p.Position.y += p.Velocity.y * deltaTime;
            p.Position.z += (p.Velocity.z + swirlZ) * deltaTime;

            // Embers decelerate slightly as they rise
            p.Velocity.y = std::max(p.Velocity.y - 0.35f * deltaTime, 0.4f);

            // Thermal Incandescence Color Gradient
            if (lifeFrac > 0.70f) {
                // Intense bright yellow-white core
                p.Color = {1.0f, 0.96f, 0.75f, 1.0f};
            } else if (lifeFrac > 0.35f) {
                // Fiery orange
                float t = (lifeFrac - 0.35f) / 0.35f;
                p.Color = {1.0f, 0.45f + 0.51f * t, 0.08f + 0.67f * t, 0.95f};
            } else {
                // Deep cooling ruby ember to black ash
                float t = lifeFrac / 0.35f;
                float fadeAlpha = t * t;
                p.Color = {0.85f * t, 0.15f * t, 0.03f * t, fadeAlpha};
            }
        } else {
            // Dust Mote gentle Brownian drifting
            float driftX = std::sin(m_GlobalTimer * 0.8f + p.Seed) * 0.08f;
            float driftY = std::cos(m_GlobalTimer * 0.5f + p.Seed * 0.8f) * 0.04f;
            float driftZ = std::cos(m_GlobalTimer * 0.7f + p.Seed * 1.2f) * 0.08f;

            p.Position.x += (p.Velocity.x + driftX) * deltaTime;
            p.Position.y += (p.Velocity.y + driftY) * deltaTime;
            p.Position.z += (p.Velocity.z + driftZ) * deltaTime;

            // Keep within temple bounds
            if (p.Position.y > 5.0f || p.Position.y < 0.2f ||
                std::abs(p.Position.x) > 13.0f || std::abs(p.Position.z) > 13.0f) {
                SpawnDust(p, false);
            }

            // Atmospheric twinkle / shimmer
            float shimmer = (std::sin(m_GlobalTimer * 3.0f + p.Seed * 5.0f) * 0.25f + 0.75f);
            float edgeFade = std::sin(lifeFrac * 3.14159f); // Fade in at birth, fade out at death
            p.Color = {1.0f, 0.90f, 0.65f, 0.40f * shimmer * edgeFade};
        }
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

        float hSize = p.Size * 0.5f;
        Vec3 r = camRight * hSize;
        Vec3 u = camUp * hSize;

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

ParticleSystem::~ParticleSystem() {
    if (m_VAO) glDeleteVertexArrays(1, &m_VAO);
    if (m_VBO) glDeleteBuffers(1, &m_VBO);
    if (m_ShaderProgram) glDeleteProgram(m_ShaderProgram);
}

} // namespace Hela
