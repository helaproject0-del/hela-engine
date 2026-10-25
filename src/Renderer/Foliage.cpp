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

    // Prevailing sinusoidal wind wave
    vec3 windDir = normalize(vec3(0.85, 0.08, 0.52));
    float wave1 = sin(uTime * 2.4 + aPos.x * 0.45 + aPos.z * 0.40);
    float wave2 = sin(uTime * 4.2 + aPos.x * 1.50 + aPos.z * 1.70) * 0.35;
    float gust = (wave1 + wave2) * uWindStrength * 0.22 * stiffness;
    vec3 windOffset = windDir * gust;

    // Interactive Player Bending (Grass bends away from player's feet)
    vec2 toPlayer = aPos.xz - uPlayerPos.xz;
    float distToPlayer = length(toPlayer);
    float pushRadius = 1.30;
    if (distToPlayer < pushRadius && distToPlayer > 0.001) {
        float pushFactor = (1.0 - distToPlayer / pushRadius) * stiffness * 0.60;
        windOffset.xz += normalize(toPlayer) * pushFactor;
        windOffset.y -= pushFactor * 0.35; // trampled grass compresses downward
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

out vec4 FragColor;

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
    float bladeHalfWidth = 0.48 * (1.0 - TexCoord.y * 0.85);
    float distFromCenter = abs(TexCoord.x - 0.5);
    if (distFromCenter > bladeHalfWidth) discard;

    vec3 N = normalize(Normal);
    vec3 L = normalize(uLightDir);
    vec3 V = normalize(uViewPos - FragPos);

    // Two-sided thin foliage lighting
    float NdotL = max(dot(N, L), dot(-N, L)) * 0.85 + 0.15;

    // Subsurface Scattering (Backlight Translucency through leaf)
    float backLight = pow(max(dot(-L, V), 0.0), 3.0) * 0.65;
    vec3 subsurfaceColor = vec3(0.55, 0.92, 0.25) * uLightColor * backLight;

    // Root-to-Tip Natural Color Gradient
    vec3 rootColor = Color * vec3(0.45, 0.65, 0.35); // Darker damp emerald root
    vec3 tipColor  = Color * vec3(1.15, 1.25, 0.85); // Sun-bleached golden-green tip
    vec3 baseColor = mix(rootColor, tipColor, TexCoord.y);

    float shadow = CalculateFoliageShadow(FragPosLightSpace);
    vec3 direct = baseColor * uLightColor * NdotL * (1.0 - shadow * 0.82);
    vec3 ambient = uAmbientColor * baseColor * 1.2;

    vec3 finalColor = ambient + direct + subsurfaceColor * (1.0 - shadow);

    // ACES Tone Map
    float a = 2.51; float b = 0.03; float c = 2.43; float d = 0.59; float e = 0.14;
    finalColor = clamp((finalColor * (a * finalColor + b)) / (finalColor * (c * finalColor + d) + e), 0.0, 1.0);

    // Gamma correction
    finalColor = pow(finalColor, vec3(1.0 / 2.2));

    FragColor = vec4(finalColor, 1.0);
}
)";

void FoliageSystem::BuildCourtyardFoliage() {
    std::vector<FoliageVertex> vertices;
    std::mt19937 rng(42);
    std::uniform_real_distribution<float> randCoord(-13.0f, 13.0f);
    std::uniform_real_distribution<float> randScale(0.40f, 0.75f);
    std::uniform_real_distribution<float> randAngle(0.0f, 3.14159f);
    std::uniform_real_distribution<float> randGreen(0.75f, 1.15f);

    auto isInsideAltar = [](float x, float z) {
        return (std::abs(x) < 4.8f && std::abs(z) < 4.8f);
    };

    auto isInsideColumnPlinth = [](float x, float z) {
        static const Vec3 pillars[] = {
            {-7.0f, 0, -7.0f}, { 7.0f, 0, -7.0f}, {-7.0f, 0,  7.0f}, { 7.0f, 0,  7.0f},
            {-7.0f, 0,  0.0f}, { 7.0f, 0,  0.0f}, { 0.0f, 0, -7.0f}, { 0.0f, 0,  7.0f}
        };
        for (const auto& p : pillars) {
            if (std::abs(x - p.x) < 0.65f && std::abs(z - p.z) < 0.65f) return true;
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

    // 1. Generate 700 Wind-Animated Grass Tufts in Courtyard Flagstones
    int tuftCount = 0;
    while (tuftCount < 700) {
        float x = randCoord(rng);
        float z = randCoord(rng);

        if (isInsideAltar(x, z) || isInsideColumnPlinth(x, z)) continue;

        float groundY = -0.49f; // Resting on flagstones
        float h = randScale(rng);
        float w = h * 0.85f;
        float baseAngle = randAngle(rng);

        float gVar = randGreen(rng);
        Vec3 grassColor = {0.28f * gVar, 0.68f * gVar, 0.18f * gVar};

        // Cross-quad tuft: 2 intersecting vertical planes at 90 degrees
        for (int q = 0; q < 2; ++q) {
            float angle = baseAngle + q * (3.14159f * 0.5f);
            float dx = std::cos(angle) * (w * 0.5f);
            float dz = std::sin(angle) * (w * 0.5f);
            Vec3 normal = {-std::sin(angle), 0.0f, std::cos(angle)};

            Vec3 p1 = {x - dx, groundY,     z - dz}; // Bottom-Left (Anchor)
            Vec3 p2 = {x + dx, groundY,     z + dz}; // Bottom-Right (Anchor)
            Vec3 p3 = {x + dx, groundY + h, z + dz}; // Top-Right (Swaying Tip)
            Vec3 p4 = {x - dx, groundY + h, z - dz}; // Top-Left (Swaying Tip)

            addQuad(p1, p2, p3, p4, normal, grassColor);
        }
        tuftCount++;
    }

    // 2. Generate Creeping Ivy Foliage on Courtyard Retaining Walls & Marble Pillars
    // Ivy on Perimeter Walls
    for (float wx = -12.5f; wx <= 12.5f; wx += 0.85f) {
        if (std::abs(wx) < 3.0f) continue; // Entrance gap

        // North wall ivy
        float ivyHeight = randScale(rng) * 0.9f;
        Vec3 ivyCol = {0.18f, 0.52f, 0.14f};
        Vec3 n1 = {wx - 0.35f, -0.48f, -13.48f};
        Vec3 n2 = {wx + 0.35f, -0.48f, -13.48f};
        Vec3 n3 = {wx + 0.35f, -0.48f + ivyHeight, -13.48f};
        Vec3 n4 = {wx - 0.35f, -0.48f + ivyHeight, -13.48f};
        addQuad(n1, n2, n3, n4, {0.0f, 0.0f, 1.0f}, ivyCol);

        // East wall ivy
        Vec3 e1 = {13.48f, -0.48f, wx - 0.35f};
        Vec3 e2 = {13.48f, -0.48f, wx + 0.35f};
        Vec3 e3 = {13.48f, -0.48f + ivyHeight, wx + 0.35f};
        Vec3 e4 = {13.48f, -0.48f + ivyHeight, wx - 0.35f};
        addQuad(e1, e2, e3, e4, {-1.0f, 0.0f, 0.0f}, ivyCol);

        // West wall ivy
        Vec3 w1 = {-13.48f, -0.48f, wx + 0.35f};
        Vec3 w2 = {-13.48f, -0.48f, wx - 0.35f};
        Vec3 w3 = {-13.48f, -0.48f + ivyHeight, wx - 0.35f};
        Vec3 w4 = {-13.48f, -0.48f + ivyHeight, wx + 0.35f};
        addQuad(w1, w2, w3, w4, {1.0f, 0.0f, 0.0f}, ivyCol);
    }

    // Ivy climbing the bases of Imperial Marble Columns
    static const Vec3 pillars[] = {
        {-7.0f, 0, -7.0f}, { 7.0f, 0, -7.0f}, {-7.0f, 0,  7.0f}, { 7.0f, 0,  7.0f},
        {-7.0f, 0,  0.0f}, { 7.0f, 0,  0.0f}, { 0.0f, 0, -7.0f}, { 0.0f, 0,  7.0f}
    };
    for (const auto& pil : pillars) {
        for (int a = 0; a < 4; ++a) {
            float ang = a * (3.14159f * 0.5f) + 0.35f;
            float px = pil.x + std::cos(ang) * 0.52f;
            float pz = pil.z + std::sin(ang) * 0.52f;
            float ivyH = 0.55f + (a % 2) * 0.40f;
            Vec3 colNormal = {std::cos(ang), 0.0f, std::sin(ang)};
            Vec3 ivyCol = {0.20f, 0.58f, 0.16f};

            float w = 0.40f;
            float dx = -std::sin(ang) * (w * 0.5f);
            float dz =  std::cos(ang) * (w * 0.5f);

            Vec3 c1 = {px - dx, -0.45f,        pz - dz};
            Vec3 c2 = {px + dx, -0.45f,        pz + dz};
            Vec3 c3 = {px + dx, -0.45f + ivyH, pz + dz};
            Vec3 c4 = {px - dx, -0.45f + ivyH, pz - dz};
            addQuad(c1, c2, c3, c4, colNormal, ivyCol);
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

    std::cout << "[HELA OK] Procedural Foliage System Initialized (" << m_VertexCount / 3 << " triangles: Wind-Animated Grass & Climbing Ivy)!" << std::endl;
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
