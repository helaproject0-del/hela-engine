#include "Renderer.h"
#include <iostream>
#include <vector>
#include <iomanip>
#include <sstream>

namespace Hela {

static const char* s_ShadowVertexShaderSource = R"(
#version 330 core
layout (location = 0) in vec3 aPos;

uniform mat4 uLightSpaceMatrix;
uniform mat4 uModel;

void main() {
    gl_Position = uLightSpaceMatrix * uModel * vec4(aPos, 1.0);
}
)";

static const char* s_ShadowFragmentShaderSource = R"(
#version 330 core
void main() {
    // Hardware depth buffer write
}
)";

static const char* s_VertexShaderSource = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec3 aColor;
layout (location = 3) in vec2 aTexCoord;
layout (location = 4) in vec3 aTangent;

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProjection;
uniform mat4 uLightSpaceMatrix;
uniform vec2 uUVScale;

out vec3 FragPos;
out vec3 Normal;
out vec3 Color;
out vec2 TexCoord;
out vec4 FragPosLightSpace;
out mat3 TBN;

void main() {
    FragPos = vec3(uModel * vec4(aPos, 1.0));
    mat3 normalMatrix = mat3(transpose(inverse(uModel)));

    vec3 N = normalize(normalMatrix * aNormal);
    vec3 T = normalize(normalMatrix * aTangent);
    // Gram-Schmidt re-orthogonalization
    T = normalize(T - dot(T, N) * N);
    vec3 B = cross(N, T);
    TBN = mat3(T, B, N);

    Normal = N;
    Color = aColor;
    TexCoord = aTexCoord * uUVScale;
    FragPosLightSpace = uLightSpaceMatrix * vec4(FragPos, 1.0);

    gl_Position = uProjection * uView * vec4(FragPos, 1.0);
}
)";

static const char* s_FragmentShaderSource = R"(
#version 330 core
in vec3 FragPos;
in vec3 Normal;
in vec3 Color;
in vec2 TexCoord;
in vec4 FragPosLightSpace;
in mat3 TBN;

out vec4 FragColor;

uniform vec3 uLightDir;
uniform vec3 uLightColor;
uniform vec3 uAmbientColor;
uniform vec3 uViewPos;

uniform sampler2D uAlbedoMap;
uniform sampler2D uNormalMap;
uniform sampler2D uShadowMap;

uniform float uMetallic;
uniform float uRoughness;
uniform float uAO;

const float PI = 3.14159265359;

// 1. Normal Distribution Function: Trowbridge-Reitz GGX
float DistributionGGX(vec3 N, vec3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float NdotH2 = NdotH * NdotH;

    float nom = a2;
    float denom = (NdotH2 * (a2 - 1.0) + 1.0);
    denom = PI * denom * denom;

    return nom / max(denom, 0.0000001);
}

// 2. Geometric Shadowing Function: Smith's Schlick-GGX
float GeometrySchlickGGX(float NdotV, float roughness) {
    float r = (roughness + 1.0);
    float k = (r * r) / 8.0;

    float nom = NdotV;
    float denom = NdotV * (1.0 - k) + k;

    return nom / max(denom, 0.0000001);
}

float GeometrySmith(vec3 N, vec3 V, vec3 L, float roughness) {
    float NdotV = max(dot(N, V), 0.0);
    float NdotL = max(dot(N, L), 0.0);
    float ggx2 = GeometrySchlickGGX(NdotV, roughness);
    float ggx1 = GeometrySchlickGGX(NdotL, roughness);

    return ggx1 * ggx2;
}

// 3. Fresnel Equation: Schlick's approximation
vec3 FresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

// 4. Directional Real-Time Soft Shadows (3x3 PCF)
float CalculateShadow(vec4 fragPosLightSpace, vec3 normal, vec3 lightDir) {
    vec3 projCoords = fragPosLightSpace.xyz / fragPosLightSpace.w;
    projCoords = projCoords * 0.5 + 0.5;

    if (projCoords.z > 1.0) return 0.0;

    float bias = max(0.0032 * (1.0 - dot(normal, lightDir)), 0.0007);

    float shadow = 0.0;
    vec2 texelSize = 1.0 / textureSize(uShadowMap, 0);
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float pcfDepth = texture(uShadowMap, projCoords.xy + vec2(x, y) * texelSize).r;
            shadow += (projCoords.z - bias > pcfDepth) ? 1.0 : 0.0;
        }
    }
    return shadow / 9.0;
}

// 5. ACES Filmic Tone Mapping Curve (Hollywood & UE5 standard)
vec3 ACESFilm(vec3 x) {
    float a = 2.51;
    float b = 0.03;
    float c = 2.43;
    float d = 0.59;
    float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main() {
    // 1. Albedo Sample
    vec3 albedo = texture(uAlbedoMap, TexCoord).rgb * Color;

    // 2. High-Precision Tangent-Space Normal Mapping
    vec3 tangentNormal = texture(uNormalMap, TexCoord).rgb * 2.0 - 1.0;
    vec3 N = normalize(TBN * tangentNormal);

    vec3 V = normalize(uViewPos - FragPos);
    vec3 L = normalize(uLightDir);
    vec3 H = normalize(V + L);

    // 3. Base Reflectivity F0 (Dielectrics 0.04, Metals tinted by albedo)
    vec3 F0 = vec3(0.04);
    F0 = mix(F0, albedo, uMetallic);

    // 4. Cook-Torrance Microfacet BRDF
    float NDF = DistributionGGX(N, H, uRoughness);
    float G   = GeometrySmith(N, V, L, uRoughness);
    vec3 F    = FresnelSchlick(max(dot(H, V), 0.0), F0);

    vec3 numerator    = NDF * G * F;
    float denominator = 4.0 * max(dot(N, V), 0.0) * max(dot(N, L), 0.0) + 0.0001;
    vec3 specular     = numerator / denominator;

    // 5. Energy Conservation
    vec3 kS = F;
    vec3 kD = vec3(1.0) - kS;
    kD *= (1.0 - uMetallic); // Pure metals reflect zero diffuse

    float NdotL = max(dot(N, L), 0.0);

    // 6. Direct Sunlight Radiance with Soft Dynamic Shadows
    float shadow = CalculateShadow(FragPosLightSpace, N, L);
    vec3 directLight = (kD * albedo / PI + specular) * uLightColor * NdotL * (1.0 - shadow * 0.88);

    // 7. Atmospheric Skylight Ambient with Ambient Occlusion
    vec3 ambient = uAmbientColor * albedo * uAO;

    // 8. Total HDR Radiance
    vec3 color = ambient + directLight;

    // 9. Atmospheric Distance Haze / Cinematic Depth Fog
    float dist = length(uViewPos - FragPos);
    float fogFactor = clamp((dist - 14.0) / 48.0, 0.0, 0.65);
    vec3 fogColor = uAmbientColor * 1.6;
    color = mix(color, fogColor, fogFactor);

    // 10. ACES Filmic Tone Mapping (HDR compression with film shoulder)
    color = ACESFilm(color * 1.18);

    // 11. Linear to sRGB Gamma Correction (2.2)
    color = pow(color, vec3(1.0 / 2.2));

    FragColor = vec4(color, 1.0);
}
)";

std::string Renderer3D::GetTimeString() const {
    int totalMinutes = static_cast<int>(m_TimeOfDay * 60.0f) % (24 * 60);
    int hours = totalMinutes / 60;
    int mins = totalMinutes % 60;

    std::ostringstream ss;
    ss << std::setfill('0') << std::setw(2) << hours << ":"
       << std::setfill('0') << std::setw(2) << mins;

    if (hours >= 6 && hours < 8)        ss << " (Dawn / Sunrise)";
    else if (hours >= 8 && hours < 16)  ss << " (Daylight)";
    else if (hours >= 16 && hours < 19) ss << " (Golden Hour / Sunset)";
    else if (hours >= 19 && hours < 21) ss << " (Dusk / Twilight)";
    else                                 ss << " (Starry Night)";

    return ss.str();
}

bool Renderer3D::Initialize(LinearArena& frameArena) {
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);

    // Allocate 36 vertices in LinearArena (Zero Heap Allocations)
    Vertex3D* cubeVertices = frameArena.AllocateTyped<Vertex3D>(36);
    if (!cubeVertices) {
        std::cerr << "[HELA ERROR] Failed to allocate cube vertices in LinearArena!" << std::endl;
        return false;
    }

    int idx = 0;
    auto addQuad = [&](Vec3 p1, Vec3 p2, Vec3 p3, Vec3 p4, Vec3 n, Vec3 tan, Vec3 col) {
        cubeVertices[idx++] = {p1, n, col, {0.0f, 0.0f}, tan};
        cubeVertices[idx++] = {p2, n, col, {1.0f, 0.0f}, tan};
        cubeVertices[idx++] = {p3, n, col, {1.0f, 1.0f}, tan};
        cubeVertices[idx++] = {p1, n, col, {0.0f, 0.0f}, tan};
        cubeVertices[idx++] = {p3, n, col, {1.0f, 1.0f}, tan};
        cubeVertices[idx++] = {p4, n, col, {0.0f, 1.0f}, tan};
    };

    Vec3 white = {1.0f, 1.0f, 1.0f};

    // Front (Z+) -> Tangent is +X
    addQuad({-0.5f, -0.5f,  0.5f}, { 0.5f, -0.5f,  0.5f}, { 0.5f,  0.5f,  0.5f}, {-0.5f,  0.5f,  0.5f}, {0, 0, 1}, {1, 0, 0}, white);
    // Back (Z-) -> Tangent is -X
    addQuad({ 0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f, -0.5f}, {-0.5f,  0.5f, -0.5f}, { 0.5f,  0.5f, -0.5f}, {0, 0, -1}, {-1, 0, 0}, white);
    // Top (Y+) -> Tangent is +X
    addQuad({-0.5f,  0.5f,  0.5f}, { 0.5f,  0.5f,  0.5f}, { 0.5f,  0.5f, -0.5f}, {-0.5f,  0.5f, -0.5f}, {0, 1, 0}, {1, 0, 0}, white);
    // Bottom (Y-) -> Tangent is +X
    addQuad({-0.5f, -0.5f, -0.5f}, { 0.5f, -0.5f, -0.5f}, { 0.5f, -0.5f,  0.5f}, {-0.5f, -0.5f,  0.5f}, {0, -1, 0}, {1, 0, 0}, white);
    // Right (X+) -> Tangent is -Z
    addQuad({ 0.5f, -0.5f,  0.5f}, { 0.5f, -0.5f, -0.5f}, { 0.5f,  0.5f, -0.5f}, { 0.5f,  0.5f,  0.5f}, {1, 0, 0}, {0, 0, -1}, white);
    // Left (X-) -> Tangent is +Z
    addQuad({-0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f,  0.5f}, {-0.5f,  0.5f,  0.5f}, {-0.5f,  0.5f, -0.5f}, {-1, 0, 0}, {0, 0, 1}, white);

    glGenVertexArrays(1, &m_VAO);
    glGenBuffers(1, &m_VBO);

    glBindVertexArray(m_VAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
    glBufferData(GL_ARRAY_BUFFER, 36 * sizeof(Vertex3D), cubeVertices, GL_STATIC_DRAW);

    // Location 0: Position
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void*)offsetof(Vertex3D, Position));
    glEnableVertexAttribArray(0);

    // Location 1: Normal
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void*)offsetof(Vertex3D, Normal));
    glEnableVertexAttribArray(1);

    // Location 2: Color
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void*)offsetof(Vertex3D, Color));
    glEnableVertexAttribArray(2);

    // Location 3: TexCoord
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void*)offsetof(Vertex3D, TexCoord));
    glEnableVertexAttribArray(3);

    // Location 4: Tangent
    glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void*)offsetof(Vertex3D, Tangent));
    glEnableVertexAttribArray(4);

    // 1. Compile AAA PBR Main Shader
    {
        unsigned int vs = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(vs, 1, &s_VertexShaderSource, nullptr);
        glCompileShader(vs);

        unsigned int fs = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(fs, 1, &s_FragmentShaderSource, nullptr);
        glCompileShader(fs);

        m_ShaderProgram = glCreateProgram();
        glAttachShader(m_ShaderProgram, vs);
        glAttachShader(m_ShaderProgram, fs);
        glLinkProgram(m_ShaderProgram);

        glDeleteShader(vs);
        glDeleteShader(fs);

        m_LocModel = glGetUniformLocation(m_ShaderProgram, "uModel");
        m_LocView = glGetUniformLocation(m_ShaderProgram, "uView");
        m_LocProjection = glGetUniformLocation(m_ShaderProgram, "uProjection");
        m_LocLightSpaceMatrix = glGetUniformLocation(m_ShaderProgram, "uLightSpaceMatrix");
        m_LocLightDir = glGetUniformLocation(m_ShaderProgram, "uLightDir");
        m_LocLightColor = glGetUniformLocation(m_ShaderProgram, "uLightColor");
        m_LocAmbientColor = glGetUniformLocation(m_ShaderProgram, "uAmbientColor");
        m_LocViewPos = glGetUniformLocation(m_ShaderProgram, "uViewPos");
        m_LocUVScale = glGetUniformLocation(m_ShaderProgram, "uUVScale");

        m_LocMetallic = glGetUniformLocation(m_ShaderProgram, "uMetallic");
        m_LocRoughness = glGetUniformLocation(m_ShaderProgram, "uRoughness");
        m_LocAO = glGetUniformLocation(m_ShaderProgram, "uAO");

        m_LocAlbedoMap = glGetUniformLocation(m_ShaderProgram, "uAlbedoMap");
        m_LocNormalMap = glGetUniformLocation(m_ShaderProgram, "uNormalMap");
        m_LocShadowMap = glGetUniformLocation(m_ShaderProgram, "uShadowMap");
    }

    // 2. Compile Shadow Depth Shader
    {
        unsigned int vs = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(vs, 1, &s_ShadowVertexShaderSource, nullptr);
        glCompileShader(vs);

        unsigned int fs = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(fs, 1, &s_ShadowFragmentShaderSource, nullptr);
        glCompileShader(fs);

        m_ShadowShader = glCreateProgram();
        glAttachShader(m_ShadowShader, vs);
        glAttachShader(m_ShadowShader, fs);
        glLinkProgram(m_ShadowShader);

        glDeleteShader(vs);
        glDeleteShader(fs);

        m_LocShadowLightSpaceMatrix = glGetUniformLocation(m_ShadowShader, "uLightSpaceMatrix");
        m_LocShadowModel = glGetUniformLocation(m_ShadowShader, "uModel");
    }

    // 3. Create 2048x2048 High-Resolution Shadow Map Framebuffer & Depth Texture
    {
        glGenFramebuffers(1, &m_ShadowFBO);
        glGenTextures(1, &m_ShadowMap);
        glBindTexture(GL_TEXTURE_2D, m_ShadowMap);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT, SHADOW_WIDTH, SHADOW_HEIGHT, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
        float borderColor[] = { 1.0f, 1.0f, 1.0f, 1.0f };
        glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, borderColor);

        glBindFramebuffer(GL_FRAMEBUFFER, m_ShadowFBO);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, m_ShadowMap, 0);
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    // Initialize AAA PBR Materials (Albedo + Tangent Normal Map + Physical Properties)
    m_FloorMaterial = PBRMaterial::CreateStoneFloor(512);
    m_RelicMaterial = PBRMaterial::CreateGoldRelic(512);
    m_PillarMaterial = PBRMaterial::CreateMarblePillar(512);
    m_WoodMaterial = PBRMaterial::CreateWoodPlank(512);

    // Initialize Atmospheric Skybox
    m_Skybox = std::make_unique<Skybox>();
    if (!m_Skybox->Initialize()) {
        std::cerr << "[HELA ERROR] Failed to initialize Skybox!" << std::endl;
        return false;
    }

    std::cout << "[HELA OK] AAA Cook-Torrance PBR, Normal Mapping, ACES Tone Mapping & Shadows Initialized!" << std::endl;
    return true;
}

void Renderer3D::RenderSceneGeometry(unsigned int shaderProgram, bool isShadowPass) {
    int locModel = isShadowPass ? m_LocShadowModel : m_LocModel;

    auto applyMaterial = [&](const PBRMaterial& mat, float uvX, float uvY) {
        if (isShadowPass) return;

        mat.AlbedoMap->Bind(0);
        mat.NormalMap->Bind(1);

        glUniform2f(m_LocUVScale, uvX, uvY);
        glUniform1f(m_LocMetallic, mat.Metallic);
        glUniform1f(m_LocRoughness, mat.Roughness);
        glUniform1f(m_LocAO, mat.AO);
    };

    // 1. Large Ground Floor Platform (Flagstone Cobblestones with 3D Crevices)
    if (m_FloorMaterial) {
        applyMaterial(*m_FloorMaterial, 16.0f, 16.0f);
    }
    {
        Mat4 model = Mat4::Translation({0.0f, -0.6f, 0.0f}) * Mat4::Scale({28.0f, 0.2f, 28.0f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, model.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // 2. Center Rotating Ancient Relic Cube (96% Metallic Gold with Embossed Runes)
    if (m_RelicMaterial) {
        applyMaterial(*m_RelicMaterial, 1.0f, 1.0f);
    }
    {
        Mat4 model = Mat4::Translation({0.0f, 0.8f, 0.0f}) *
                     Mat4::RotateY(ToRadians(m_GlobalRotation)) *
                     Mat4::RotateX(ToRadians(m_GlobalRotation * 0.5f)) *
                     Mat4::Scale({1.3f, 1.3f, 1.3f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, model.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // 3. Temple Pillars (Polished Dark Marble with 3D Fluting)
    if (m_PillarMaterial) {
        applyMaterial(*m_PillarMaterial, 1.0f, 3.0f);
    }
    {
        Vec3 pillarPositions[] = {
            {-6.0f, 1.5f, -6.0f},
            { 6.0f, 1.5f, -6.0f},
            {-6.0f, 1.5f,  6.0f},
            { 6.0f, 1.5f,  6.0f},
            {-4.0f, 1.0f,  0.0f},
            { 4.0f, 1.0f,  0.0f},
            { 0.0f, 1.0f, -6.0f},
            { 0.0f, 1.0f,  6.0f},
        };

        for (const auto& pos : pillarPositions) {
            Mat4 model = Mat4::Translation(pos) * Mat4::Scale({0.9f, 3.5f, 0.9f});
            glUniformMatrix4fv(locModel, 1, GL_FALSE, model.Data());
            glDrawArrays(GL_TRIANGLES, 0, 36);
        }
    }

    // 4. Wooden Benches & Pedestals (Satin Teak Wood)
    if (m_WoodMaterial) {
        applyMaterial(*m_WoodMaterial, 2.0f, 1.0f);
    }
    {
        Vec3 woodPositions[] = {
            { 0.0f, -0.3f,  3.0f},
            { 0.0f, -0.3f, -3.0f},
            { 3.0f, -0.3f,  0.0f},
            {-3.0f, -0.3f,  0.0f},
        };

        for (const auto& pos : woodPositions) {
            Mat4 model = Mat4::Translation(pos) * Mat4::Scale({1.8f, 0.4f, 1.0f});
            glUniformMatrix4fv(locModel, 1, GL_FALSE, model.Data());
            glDrawArrays(GL_TRIANGLES, 0, 36);
        }
    }

    // 5. Floating Ancient Relics / Orbiting Cubes
    if (m_RelicMaterial) {
        applyMaterial(*m_RelicMaterial, 1.0f, 1.0f);
    }
    {
        Mat4 model1 = Mat4::Translation({-3.0f, 3.2f + std::sin(ToRadians(m_GlobalRotation * 2.0f)) * 0.4f, -3.0f}) *
                      Mat4::RotateY(ToRadians(-m_GlobalRotation * 2.0f)) *
                      Mat4::Scale({0.55f, 0.55f, 0.55f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, model1.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        Mat4 model2 = Mat4::Translation({3.0f, 3.2f + std::cos(ToRadians(m_GlobalRotation * 2.0f)) * 0.4f, 3.0f}) *
                      Mat4::RotateY(ToRadians(m_GlobalRotation * 2.0f)) *
                      Mat4::Scale({0.55f, 0.55f, 0.55f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, model2.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }
}

void Renderer3D::DrawScene(const Camera3D& camera, float deltaTime, int windowWidth, int windowHeight) {
    m_GlobalRotation += deltaTime * 45.0f;

    // Time of Day Update
    if (m_CycleTime) {
        m_TimeOfDay += deltaTime * m_TimeSpeed;
        if (m_TimeOfDay >= 24.0f) m_TimeOfDay -= 24.0f;
        if (m_TimeOfDay < 0.0f)   m_TimeOfDay += 24.0f;
    }

    float sunAngle = ((m_TimeOfDay - 6.0f) / 24.0f) * 2.0f * PI;
    Vec3 sunDir = Vec3(std::cos(sunAngle), std::sin(sunAngle), 0.35f).Normalized();
    float sunHeight = sunDir.y;

    // Dynamic Physical Radiance
    Vec3 lightDir;
    Vec3 lightColor;
    Vec3 ambientColor;

    if (sunHeight > 0.08f) {
        // Daylight
        lightDir = sunDir;
        float dayT = std::clamp((sunHeight - 0.08f) / 0.40f, 0.0f, 1.0f);
        lightColor = Vec3(1.0f, 0.96f, 0.88f) * (1.2f + 0.4f * dayT);
        ambientColor = Vec3(0.18f, 0.22f, 0.32f) * (0.8f + 0.3f * dayT);
    } else if (sunHeight > -0.15f) {
        // Sunset / Golden Hour Warm Radiance
        lightDir = sunDir;
        float sunsetT = (sunHeight + 0.15f) / 0.23f;
        lightColor = Vec3(1.0f, 0.46f, 0.16f) * (0.6f + 0.9f * sunsetT);
        ambientColor = Vec3(0.25f, 0.15f, 0.14f) * (0.5f + 0.5f * sunsetT);
    } else {
        // Starry Night & Lunar Radiance
        lightDir = (sunDir * -1.0f).Normalized();
        lightColor = Vec3(0.24f, 0.35f, 0.58f) * 0.55f;
        ambientColor = Vec3(0.04f, 0.05f, 0.10f);
    }

    // Light Space Matrix for Directional Shadow Mapping
    Vec3 lightPos = lightDir * 32.0f;
    Vec3 lightTarget = {0.0f, 0.0f, 0.0f};
    Vec3 lightUp = (std::abs(lightDir.y) > 0.95f) ? Vec3(0.0f, 0.0f, 1.0f) : Vec3(0.0f, 1.0f, 0.0f);
    Mat4 lightView = Mat4::LookAt(lightPos, lightTarget, lightUp);
    Mat4 lightProjection = Mat4::Ortho(-22.0f, 22.0f, -22.0f, 22.0f, 1.0f, 65.0f);
    Mat4 lightSpaceMatrix = lightProjection * lightView;

    // -------------------------------------------------------------------------
    // PASS 1: Render Shadow Depth Map (2048x2048)
    // -------------------------------------------------------------------------
    glViewport(0, 0, SHADOW_WIDTH, SHADOW_HEIGHT);
    glBindFramebuffer(GL_FRAMEBUFFER, m_ShadowFBO);
    glClear(GL_DEPTH_BUFFER_BIT);

    glCullFace(GL_FRONT);
    glEnable(GL_CULL_FACE);

    glUseProgram(m_ShadowShader);
    glUniformMatrix4fv(m_LocShadowLightSpaceMatrix, 1, GL_FALSE, lightSpaceMatrix.Data());

    glBindVertexArray(m_VAO);
    RenderSceneGeometry(m_ShadowShader, true);

    glCullFace(GL_BACK);
    glDisable(GL_CULL_FACE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // -------------------------------------------------------------------------
    // PASS 2: Render Main Scene with Skybox & AAA Cook-Torrance PBR
    // -------------------------------------------------------------------------
    glViewport(0, 0, windowWidth, windowHeight);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    Mat4 view = camera.GetViewMatrix();
    float aspect = (windowHeight > 0) ? (static_cast<float>(windowWidth) / static_cast<float>(windowHeight)) : 1.777f;
    Mat4 projection = Mat4::Perspective(ToRadians(55.0f), aspect, 0.1f, 150.0f);

    // 1. Draw Infinite Atmospheric Skybox
    if (m_Skybox) {
        m_Skybox->Render(view, projection, sunDir, m_TimeOfDay);
    }

    // 2. Draw 3D World with Cook-Torrance GGX PBR, Normal Maps & Soft Shadows
    glUseProgram(m_ShaderProgram);

    glUniformMatrix4fv(m_LocView, 1, GL_FALSE, view.Data());
    glUniformMatrix4fv(m_LocProjection, 1, GL_FALSE, projection.Data());
    glUniformMatrix4fv(m_LocLightSpaceMatrix, 1, GL_FALSE, lightSpaceMatrix.Data());
    glUniform3f(m_LocLightDir, lightDir.x, lightDir.y, lightDir.z);
    glUniform3f(m_LocLightColor, lightColor.x, lightColor.y, lightColor.z);
    glUniform3f(m_LocAmbientColor, ambientColor.x, ambientColor.y, ambientColor.z);

    Vec3 camPos = camera.GetPosition();
    glUniform3f(m_LocViewPos, camPos.x, camPos.y, camPos.z);

    // Setup Texture Sampler Units
    glUniform1i(m_LocAlbedoMap, 0);
    glUniform1i(m_LocNormalMap, 1);

    // Bind Shadow Map to Unit 2
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, m_ShadowMap);
    glUniform1i(m_LocShadowMap, 2);

    glBindVertexArray(m_VAO);
    RenderSceneGeometry(m_ShaderProgram, false);
}

Renderer3D::~Renderer3D() {
    if (m_VAO) glDeleteVertexArrays(1, &m_VAO);
    if (m_VBO) glDeleteBuffers(1, &m_VBO);
    if (m_ShaderProgram) glDeleteProgram(m_ShaderProgram);
    if (m_ShadowShader) glDeleteProgram(m_ShadowShader);
    if (m_ShadowFBO) glDeleteFramebuffers(1, &m_ShadowFBO);
    if (m_ShadowMap) glDeleteTextures(1, &m_ShadowMap);
}

} // namespace Hela
