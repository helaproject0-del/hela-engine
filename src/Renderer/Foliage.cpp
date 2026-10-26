#include "Foliage.h"
#include <iostream>
#include <cmath>
#include <random>

namespace Hela {

static const char* s_FoliageVertexShader = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec3 aColor;
layout (location = 3) in vec2 aTexCoord;

uniform mat4 uView;
uniform mat4 uProjection;
uniform mat4 uLightSpaceMatrix;

uniform vec3 uPlayerPos;
uniform float uTime;
uniform float uWindStrength;

out vec3 FragPos;
out vec3 Normal;
out vec3 Color;
out vec2 TexCoord;
out vec4 FragPosLightSpace;

void main() {
    float stiffness = pow(aTexCoord.y, 1.7); // 0.0 at root/anchor, 1.0 at blade tip

    // Multi-harmonic layered wind waves
    vec3 windDir = normalize(vec3(0.85, 0.05, 0.52));
    float wave1 = sin(uTime * 2.2 + aPos.x * 0.42 + aPos.z * 0.38);
    float wave2 = sin(uTime * 4.6 + aPos.x * 1.65 + aPos.z * 1.85) * 0.35;
    float wave3 = sin(uTime * 7.8 + aPos.x * 3.80 + aPos.z * 4.10) * 0.15; // High-frequency flutter
    float gust = (wave1 + wave2 + wave3) * uWindStrength * 0.28 * stiffness;
    vec3 windOffset = windDir * gust;

    // Natural blade arching curvature
    windOffset += aNormal * (stiffness * 0.14);

    // Interactive Player Bending (Grass bends smoothly away from player's feet)
    vec2 toPlayer = aPos.xz - uPlayerPos.xz;
    float distToPlayer = length(toPlayer);
    float pushRadius = 1.40;
    if (distToPlayer < pushRadius && distToPlayer > 0.001) {
        float pushFactor = (1.0 - distToPlayer / pushRadius) * stiffness * 0.70;
        windOffset.xz += normalize(toPlayer) * pushFactor;
        windOffset.y -= pushFactor * 0.40; // trampled grass compresses downward
    }

    vec3 animatedPos = aPos + windOffset;
    FragPos = animatedPos;
    Normal = aNormal;
    Color = aColor;
    TexCoord = aTexCoord;
    FragPosLightSpace = uLightSpaceMatrix * vec4(animatedPos, 1.0);

    gl_Position = uProjection * uView * vec4(animatedPos, 1.0);
}
)";

static const char* s_FoliageFragmentShader = R"(
#version 330 core
in vec3 FragPos;
in vec3 Normal;
in vec3 Color;
in vec2 TexCoord;
in vec4 FragPosLightSpace;

layout (location = 0) out vec4 FragColor;
layout (location = 1) out vec4 FragNormal;

uniform vec3 uLightDir;
uniform vec3 uLightColor;
uniform vec3 uAmbientColor;
uniform vec3 uViewPos;
uniform sampler2D uShadowMap;

float CalculateFoliageShadow(vec4 fragPosLightSpace) {
    vec3 projCoords = fragPosLightSpace.xyz / fragPosLightSpace.w * 0.5 + 0.5;
    if (projCoords.z > 1.0) return 0.0;

    float shadow = 0.0;
    vec2 texelSize = 1.0 / textureSize(uShadowMap, 0);
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float pcfDepth = texture(uShadowMap, projCoords.xy + vec2(x, y) * texelSize).r;
            shadow += (projCoords.z - 0.0035 > pcfDepth) ? 1.0 : 0.0;
        }
    }
    return shadow / 9.0;
}

void main() {
    // Procedural blade taper silhouette (narrows towards blade tip)
    float bladeHalfWidth = 0.48 * (1.0 - TexCoord.y * 0.88);
    float distFromCenter = abs(TexCoord.x - 0.5);
    if (distFromCenter > bladeHalfWidth) discard;

    vec3 N = normalize(Normal);
    vec3 L = normalize(uLightDir);
    vec3 V = normalize(uViewPos - FragPos);

    // Deep Contact Cavity AO near stone ground
    float contactAO = clamp(TexCoord.y * 1.5 + 0.18, 0.18, 1.0);

    // Two-sided thin foliage lighting
    float NdotL = max(dot(N, L), dot(-N, L)) * 0.88 + 0.12;

    // Subsurface Scattering (Backlight Translucency through leaf)
    float backLight = pow(max(dot(-L, V), 0.0), 3.0) * 0.72;
    vec3 subsurfaceColor = vec3(0.65, 0.95, 0.28) * uLightColor * backLight;

    // Multi-Tone Color Gradient
    vec3 rootColor = Color * vec3(0.32, 0.50, 0.22); // Deep rich forest base
    vec3 tipColor  = Color * vec3(1.25, 1.35, 0.90); // Vibrant sunlit tip
    vec3 baseColor = mix(rootColor, tipColor, TexCoord.y) * contactAO;

    // If flower blossom (high red or blue channel relative to green), boost vibrant petal radiance
    if (Color.r > Color.g * 0.85 || Color.b > Color.g * 0.85) {
        baseColor = Color * mix(vec3(0.6), vec3(1.2), TexCoord.y);
    }

    float shadow = CalculateFoliageShadow(FragPosLightSpace);
    vec3 direct = baseColor * uLightColor * NdotL * (1.0 - shadow * 0.85);
    vec3 ambient = uAmbientColor * baseColor * 1.40;

    vec3 finalColor = ambient + direct + subsurfaceColor * (1.0 - shadow);

    // ACES Tone Map
    float a = 2.51; float b = 0.03; float c = 2.43; float d = 0.59; float e = 0.14;
    finalColor = clamp((finalColor * (a * finalColor + b)) / (finalColor * (c * finalColor + d) + e), 0.0, 1.0);

    // Gamma correction
    finalColor = pow(finalColor, vec3(1.0 / 2.2));

    FragColor = vec4(finalColor, 1.0);
    FragNormal = vec4(N * 0.5 + 0.5, 1.0);
}
)";

void FoliageSystem::BuildCourtyardFoliage() {
    std::vector<FoliageVertex> vertices;
    std::mt19937 rng(1337);
    std::uniform_real_distribution<float> randCoord(-13.2f, 13.2f);
    std::uniform_real_distribution<float> randScale(0.42f, 0.85f);
    std::uniform_real_distribution<float> randAngle(0.0f, 3.14159f);
    std::uniform_real_distribution<float> randGreen(0.80f, 1.25f);
    std::uniform_real_distribution<float> rand01(0.0f, 1.0f);

    auto isInsideAltarSteps = [](float x, float z) {
        // Leave the very upper altar shrine clear, but allow dense growth on the perimeter courtyard
        return (std::abs(x) < 3.8f && std::abs(z) < 3.8f);
    };

    auto isInsideColumnShaft = [](float x, float z) {
        static const Vec3 pillars[] = {
            {-7.0f, 0, -7.0f}, { 7.0f, 0, -7.0f}, {-7.0f, 0,  7.0f}, { 7.0f, 0,  7.0f},
            {-7.0f, 0,  0.0f}, { 7.0f, 0,  0.0f}, { 0.0f, 0, -7.0f}, { 0.0f, 0,  7.0f}
        };
        for (const auto& p : pillars) {
            if (std::abs(x - p.x) < 0.50f && std::abs(z - p.z) < 0.50f) return true;
        }
        return false;
    };

    auto isInsideBrazier = [](float x, float z) {
        static const Vec3 braziers[] = {
            {-3.6f, 0, -3.6f}, { 3.6f, 0, -3.6f}, {-3.6f, 0,  3.6f}, { 3.6f, 0,  3.6f}
        };
        for (const auto& b : braziers) {
            if (std::abs(x - b.x) < 0.45f && std::abs(z - b.z) < 0.45f) return true;
        }
        return false;
    };

    // Helper to add a vertical grass blade quad
    auto addQuad = [&](Vec3 p1, Vec3 p2, Vec3 p3, Vec3 p4, Vec3 normal, Vec3 color) {
        vertices.push_back({p1, normal, color, {0.0f, 0.0f}});
        vertices.push_back({p2, normal, color, {1.0f, 0.0f}});
        vertices.push_back({p3, normal, color, {1.0f, 1.0f}});

        vertices.push_back({p1, normal, color, {0.0f, 0.0f}});
        vertices.push_back({p3, normal, color, {1.0f, 1.0f}});
        vertices.push_back({p4, normal, color, {0.0f, 1.0f}});
    };

    // -------------------------------------------------------------------------
    // 1. DENSE COURTYARD MEADOW TURF (2,800 3-Blade Star Tufts)
    // -------------------------------------------------------------------------
    int tuftCount = 0;
    while (tuftCount < 2800) {
        float x = randCoord(rng);
        float z = randCoord(rng);

        if (isInsideAltarSteps(x, z) || isInsideColumnShaft(x, z) || isInsideBrazier(x, z)) continue;

        // Natural Organic Clustering Noise (Grass grows in thick meadows & carpets)
        float clusterVal = std::sin(x * 0.38f) * std::cos(z * 0.38f) +
                           std::sin(x * 0.85f + z * 0.65f) * 0.40f;
        // Bias towards courtyard edges, plinths, and altar base
        float distFromCenter = std::sqrt(x * x + z * z);
        float edgeBias = (distFromCenter > 4.5f) ? 0.35f : -0.15f;

        if ((clusterVal + edgeBias) < -0.35f && rand01(rng) > 0.20f) {
            continue; // Leave occasional natural footpaths
        }

        float groundY = -0.49f; // Flagstone surface
        float h = randScale(rng);
        float w = h * 0.80f;
        float baseAngle = randAngle(rng);

        float gVar = randGreen(rng);
        Vec3 grassColor = {0.24f * gVar, 0.72f * gVar, 0.16f * gVar};

        // 3-Blade Star: 3 intersecting vertical planes at 0, 60, and 120 degrees for true 360-degree lush volume!
        for (int q = 0; q < 3; ++q) {
            float angle = baseAngle + q * (3.14159f / 3.0f);
            float dx = std::cos(angle) * (w * 0.5f);
            float dz = std::sin(angle) * (w * 0.5f);
            Vec3 normal = {-std::sin(angle), 0.0f, std::cos(angle)};

            // Outward blade arching
            float curveDx = dx * 1.35f;
            float curveDz = dz * 1.35f;

            Vec3 p1 = {x - dx, groundY,     z - dz};       // Bottom-Left (Anchor)
            Vec3 p2 = {x + dx, groundY,     z + dz};       // Bottom-Right (Anchor)
            Vec3 p3 = {x + curveDx, groundY + h, z + curveDz}; // Top-Right (Swaying Arch)
            Vec3 p4 = {x - curveDx, groundY + h, z - curveDz}; // Top-Left (Swaying Arch)

            addQuad(p1, p2, p3, p4, normal, grassColor);
        }
        tuftCount++;
    }

    // -------------------------------------------------------------------------
    // 2. TALL OVERGROWN WILD REEDS / HIGH STALKS (600 Tufts)
    // -------------------------------------------------------------------------
    // Hugging retaining walls, column plinths, and outer corners
    int reedCount = 0;
    while (reedCount < 600) {
        float x = randCoord(rng);
        float z = randCoord(rng);

        if (isInsideAltarSteps(x, z) || isInsideColumnShaft(x, z)) continue;

        float distFromCenter = std::sqrt(x * x + z * z);
        bool nearWall = (std::abs(x) > 9.5f || std::abs(z) > 9.5f);
        bool nearAltarEdge = (distFromCenter >= 4.6f && distFromCenter <= 6.5f);

        if (!nearWall && !nearAltarEdge && rand01(rng) > 0.12f) continue;

        float groundY = -0.49f;
        float h = randScale(rng) * 1.45f + 0.35f; // 0.95m - 1.45m tall reeds!
        float w = h * 0.45f;
        float baseAngle = randAngle(rng);

        float gVar = randGreen(rng);
        Vec3 reedColor = {0.30f * gVar, 0.62f * gVar, 0.14f * gVar};

        for (int q = 0; q < 2; ++q) {
            float angle = baseAngle + q * (3.14159f * 0.5f);
            float dx = std::cos(angle) * (w * 0.5f);
            float dz = std::sin(angle) * (w * 0.5f);
            Vec3 normal = {-std::sin(angle), 0.0f, std::cos(angle)};

            Vec3 p1 = {x - dx, groundY,     z - dz};
            Vec3 p2 = {x + dx, groundY,     z + dz};
            Vec3 p3 = {x + dx * 1.25f, groundY + h, z + dz * 1.25f};
            Vec3 p4 = {x - dx * 1.25f, groundY + h, z - dz * 1.25f};

            addQuad(p1, p2, p3, p4, normal, reedColor);
        }
        reedCount++;
    }

    // -------------------------------------------------------------------------
    // 3. ANCIENT WILDFLOWERS (450 Blossom Clusters)
    // -------------------------------------------------------------------------
    static const Vec3 flowerPalette[] = {
        {1.0f,  0.82f, 0.12f}, // Golden Temple Marigold
        {0.95f, 0.22f, 0.18f}, // Scarlet Mountain Poppy
        {0.98f, 0.98f, 0.95f}, // White Star Lily
        {0.68f, 0.38f, 0.98f}, // Imperial Violet Bellflower
        {0.25f, 0.75f, 0.98f}  // Azure Forget-Me-Not
    };

    int flowerCount = 0;
    while (flowerCount < 450) {
        float x = randCoord(rng);
        float z = randCoord(rng);

        if (isInsideAltarSteps(x, z) || isInsideColumnShaft(x, z) || isInsideBrazier(x, z)) continue;

        float groundY = -0.49f;
        float h = randScale(rng) * 0.70f + 0.20f;
        float w = 0.35f;
        float baseAngle = randAngle(rng);

        int paletteIdx = static_cast<int>(rand01(rng) * 4.99f);
        Vec3 petalColor = flowerPalette[paletteIdx];

        // 2-quad cross with vibrant blossom color
        for (int q = 0; q < 2; ++q) {
            float angle = baseAngle + q * (3.14159f * 0.5f);
            float dx = std::cos(angle) * (w * 0.5f);
            float dz = std::sin(angle) * (w * 0.5f);
            Vec3 normal = {-std::sin(angle), 0.0f, std::cos(angle)};

            Vec3 p1 = {x - dx, groundY,     z - dz};
            Vec3 p2 = {x + dx, groundY,     z + dz};
            Vec3 p3 = {x + dx, groundY + h, z + dz};
            Vec3 p4 = {x - dx, groundY + h, z - dz};

            addQuad(p1, p2, p3, p4, normal, petalColor);
        }
        flowerCount++;
    }

    // -------------------------------------------------------------------------
    // 4. DENSE CREEPING IVY ON WALLS & MARBLE COLUMNS (750 Ivy Leaf Sheets)
    // -------------------------------------------------------------------------
    // Ivy on Perimeter Walls (Cascading from top of walls to ground)
    for (float wx = -13.0f; wx <= 13.0f; wx += 0.55f) {
        if (std::abs(wx) < 2.5f) continue; // Entrance opening

        float ivyHeight = randScale(rng) * 0.85f + 0.35f;
        Vec3 ivyCol = {0.16f, 0.52f, 0.12f};

        // North wall
        Vec3 n1 = {wx - 0.30f, -0.48f, -13.48f};
        Vec3 n2 = {wx + 0.30f, -0.48f, -13.48f};
        Vec3 n3 = {wx + 0.30f, -0.48f + ivyHeight, -13.48f};
        Vec3 n4 = {wx - 0.30f, -0.48f + ivyHeight, -13.48f};
        addQuad(n1, n2, n3, n4, {0.0f, 0.0f, 1.0f}, ivyCol);

        // East wall
        Vec3 e1 = {13.48f, -0.48f, wx - 0.30f};
        Vec3 e2 = {13.48f, -0.48f, wx + 0.30f};
        Vec3 e3 = {13.48f, -0.48f + ivyHeight, wx + 0.30f};
        Vec3 e4 = {13.48f, -0.48f + ivyHeight, wx - 0.30f};
        addQuad(e1, e2, e3, e4, {-1.0f, 0.0f, 0.0f}, ivyCol);

        // West wall
        Vec3 w1 = {-13.48f, -0.48f, wx + 0.30f};
        Vec3 w2 = {-13.48f, -0.48f, wx - 0.30f};
        Vec3 w3 = {-13.48f, -0.48f + ivyHeight, wx - 0.30f};
        Vec3 w4 = {-13.48f, -0.48f + ivyHeight, wx + 0.30f};
        addQuad(w1, w2, w3, w4, {1.0f, 0.0f, 0.0f}, ivyCol);
    }

    // Dense Ivy Climbing HIGH up the 8 Imperial Marble Columns (Up to 3.2 meters!)
    static const Vec3 pillars[] = {
        {-7.0f, 0, -7.0f}, { 7.0f, 0, -7.0f}, {-7.0f, 0,  7.0f}, { 7.0f, 0,  7.0f},
        {-7.0f, 0,  0.0f}, { 7.0f, 0,  0.0f}, { 0.0f, 0, -7.0f}, { 0.0f, 0,  7.0f}
    };

    for (const auto& pil : pillars) {
        // Multi-tier climbing ivy
        for (int tier = 0; tier < 3; ++tier) {
            float baseY = -0.45f + tier * 0.95f;
            for (int a = 0; a < 6; ++a) {
                float ang = a * (3.14159f / 3.0f) + tier * 0.45f;
                float px = pil.x + std::cos(ang) * 0.52f;
                float pz = pil.z + std::sin(ang) * 0.52f;
                float ivyH = 0.85f;
                Vec3 colNormal = {std::cos(ang), 0.0f, std::sin(ang)};
                Vec3 ivyCol = {0.18f + tier * 0.04f, 0.56f + tier * 0.03f, 0.14f};

                float w = 0.45f;
                float dx = -std::sin(ang) * (w * 0.5f);
                float dz =  std::cos(ang) * (w * 0.5f);

                Vec3 c1 = {px - dx, baseY,        pz - dz};
                Vec3 c2 = {px + dx, baseY,        pz + dz};
                Vec3 c3 = {px + dx, baseY + ivyH, pz + dz};
                Vec3 c4 = {px - dx, baseY + ivyH, pz - dz};
                addQuad(c1, c2, c3, c4, colNormal, ivyCol);
            }
        }
    }

    m_VertexCount = static_cast<int>(vertices.size());

    glGenVertexArrays(1, &m_VAO);
    glGenBuffers(1, &m_VBO);

    glBindVertexArray(m_VAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(FoliageVertex), vertices.data(), GL_STATIC_DRAW);

    // Position (location = 0)
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(FoliageVertex), (void*)offsetof(FoliageVertex, Position));

    // Normal (location = 1)
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(FoliageVertex), (void*)offsetof(FoliageVertex, Normal));

    // Color (location = 2)
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(FoliageVertex), (void*)offsetof(FoliageVertex, Color));

    // TexCoord (location = 3)
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(FoliageVertex), (void*)offsetof(FoliageVertex, TexCoord));

    glBindVertexArray(0);
}

bool FoliageSystem::Initialize() {
    auto checkShader = [](GLuint shader, const char* name) {
        GLint success;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
        if (!success) {
            char log[1024];
            glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
            std::cerr << "[HELA FOLIAGE ERROR] " << name << " compile failed:\n" << log << std::endl;
        }
    };

    GLuint vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &s_FoliageVertexShader, nullptr);
    glCompileShader(vs);
    checkShader(vs, "FoliageVertexShader");

    GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &s_FoliageFragmentShader, nullptr);
    glCompileShader(fs);
    checkShader(fs, "FoliageFragmentShader");

    m_ShaderProgram = glCreateProgram();
    glAttachShader(m_ShaderProgram, vs);
    glAttachShader(m_ShaderProgram, fs);
    glLinkProgram(m_ShaderProgram);

    glDeleteShader(vs);
    glDeleteShader(fs);

    m_LocView = glGetUniformLocation(m_ShaderProgram, "uView");
    m_LocProjection = glGetUniformLocation(m_ShaderProgram, "uProjection");
    m_LocLightSpaceMatrix = glGetUniformLocation(m_ShaderProgram, "uLightSpaceMatrix");
    m_LocLightDir = glGetUniformLocation(m_ShaderProgram, "uLightDir");
    m_LocLightColor = glGetUniformLocation(m_ShaderProgram, "uLightColor");
    m_LocAmbientColor = glGetUniformLocation(m_ShaderProgram, "uAmbientColor");
    m_LocViewPos = glGetUniformLocation(m_ShaderProgram, "uViewPos");
    m_LocPlayerPos = glGetUniformLocation(m_ShaderProgram, "uPlayerPos");
    m_LocTime = glGetUniformLocation(m_ShaderProgram, "uTime");
    m_LocWindStrength = glGetUniformLocation(m_ShaderProgram, "uWindStrength");
    m_LocShadowMap = glGetUniformLocation(m_ShaderProgram, "uShadowMap");

    BuildCourtyardFoliage();

    std::cout << "[HELA OK] Ultra-Dense Foliage System Initialized (" << m_VertexCount / 3 << " triangles: Lush Turf, Tall Reeds, Wildflowers & Ivy)!" << std::endl;
    return true;
}

void FoliageSystem::Update(float deltaTime) {
    m_WindTimer += deltaTime;
}

void FoliageSystem::Render(const Camera3D& camera, const Mat4& view, const Mat4& projection,
                           const Mat4& lightSpaceMatrix, unsigned int shadowMap,
                           const Vec3& lightDir, const Vec3& lightColor, const Vec3& ambientColor) {
    if (m_VertexCount == 0) return;

    // Foliage is double-sided
    glDisable(GL_CULL_FACE);

    glUseProgram(m_ShaderProgram);
    glUniformMatrix4fv(m_LocView, 1, GL_FALSE, view.Data());
    glUniformMatrix4fv(m_LocProjection, 1, GL_FALSE, projection.Data());
    glUniformMatrix4fv(m_LocLightSpaceMatrix, 1, GL_FALSE, lightSpaceMatrix.Data());
    glUniform3f(m_LocLightDir, lightDir.x, lightDir.y, lightDir.z);
    glUniform3f(m_LocLightColor, lightColor.x, lightColor.y, lightColor.z);
    glUniform3f(m_LocAmbientColor, ambientColor.x, ambientColor.y, ambientColor.z);

    Vec3 camPos = camera.GetPosition();
    glUniform3f(m_LocViewPos, camPos.x, camPos.y, camPos.z);
    glUniform3f(m_LocPlayerPos, camPos.x, camPos.y, camPos.z);
    glUniform1f(m_LocTime, m_WindTimer);
    glUniform1f(m_LocWindStrength, 1.25f);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, shadowMap);
    glUniform1i(m_LocShadowMap, 0);

    glBindVertexArray(m_VAO);
    glDrawArrays(GL_TRIANGLES, 0, m_VertexCount);
    glBindVertexArray(0);

    glEnable(GL_CULL_FACE);
}

FoliageSystem::~FoliageSystem() {
    if (m_VAO) glDeleteVertexArrays(1, &m_VAO);
    if (m_VBO) glDeleteBuffers(1, &m_VBO);
    if (m_ShaderProgram) glDeleteProgram(m_ShaderProgram);
}

} // namespace Hela
