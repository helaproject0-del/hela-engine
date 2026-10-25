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

struct PointLight {
    vec3 position;
    vec3 color;
    float intensity;
    float radius;
};

uniform vec3 uLightDir;
uniform vec3 uLightColor;
uniform vec3 uAmbientColor;
uniform vec3 uViewPos;

uniform PointLight uPointLights[5];

uniform sampler2D uAlbedoMap;
uniform sampler2D uNormalMap;
uniform sampler2D uShadowMap;

uniform float uMetallic;
uniform float uRoughness;
uniform float uAO;
uniform float uEmissive;

const float PI = 3.14159265359;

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

vec3 FresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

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

vec3 ACESFilm(vec3 x) {
    float a = 2.51;
    float b = 0.03;
    float c = 2.43;
    float d = 0.59;
    float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

// -----------------------------------------------------------------------------
// AAA Parallax Occlusion Mapping (Raymarched Physical Surface Displacement)
// -----------------------------------------------------------------------------
vec2 ParallaxMapping(vec2 texCoords, vec3 viewDirTS, out float currentHeight) {
    float numLayers = mix(32.0, 10.0, max(abs(viewDirTS.z), 0.0));
    float layerDepth = 1.0 / numLayers;
    float currentLayerDepth = 0.0;

    float heightScale = 0.045; // 4.5 cm physical relief depth
    vec2 P = viewDirTS.xy * heightScale;
    vec2 deltaTexCoords = P / numLayers;

    vec2 currentTexCoords = texCoords;
    float currentDepthMapValue = 1.0 - texture(uNormalMap, currentTexCoords).a;

    while (currentLayerDepth < currentDepthMapValue) {
        currentTexCoords -= deltaTexCoords;
        currentDepthMapValue = 1.0 - texture(uNormalMap, currentTexCoords).a;
        currentLayerDepth += layerDepth;
    }

    vec2 prevTexCoords = currentTexCoords + deltaTexCoords;
    float afterDepth  = currentDepthMapValue - currentLayerDepth;
    float beforeDepth = (1.0 - texture(uNormalMap, prevTexCoords).a) - currentLayerDepth + layerDepth;

    float weight = afterDepth / (afterDepth - beforeDepth + 0.00001);
    vec2 finalTexCoords = prevTexCoords * weight + currentTexCoords * (1.0 - weight);
    currentHeight = 1.0 - (currentLayerDepth - layerDepth + layerDepth * (1.0 - weight));
    return finalTexCoords;
}

// -----------------------------------------------------------------------------
// Light-Reactive Micro Self-Shadowing (Horizon Occlusion in Heightfield)
// -----------------------------------------------------------------------------
float ParallaxSelfShadow(vec2 texCoords, vec3 lightDirTS, float initialHeight) {
    if (lightDirTS.z <= 0.0) return 0.0;

    float shadow = 1.0;
    float heightScale = 0.045;
    
    int numSamples = 16;
    float stepHeight = (1.0 - initialHeight) / float(numSamples);
    vec2 deltaTex = (lightDirTS.xy * heightScale * (1.0 - initialHeight)) / (lightDirTS.z * float(numSamples));

    float rayHeight = initialHeight + stepHeight * 0.5;
    vec2 rayCoords = texCoords + deltaTex * 0.5;

    for (int i = 0; i < numSamples; ++i) {
        float sampledHeight = texture(uNormalMap, rayCoords).a;
        if (sampledHeight > rayHeight) {
            float occlusion = (sampledHeight - rayHeight) * 3.8;
            shadow = min(shadow, 1.0 - clamp(occlusion, 0.0, 1.0));
            if (shadow <= 0.05) break;
        }
        rayHeight += stepHeight;
        rayCoords += deltaTex;
    }
    return clamp(shadow, 0.0, 1.0);
}

void main() {
    vec3 V = normalize(uViewPos - FragPos);
    mat3 worldToTangent = transpose(TBN);
    vec3 viewDirTS = normalize(worldToTangent * V);

    // 1. Raymarched Parallax Occlusion Mapping (POM)
    float surfaceHeight = 1.0;
    vec2 texCoords = ParallaxMapping(TexCoord, viewDirTS, surfaceHeight);

    // 2. Albedo & Emissive Base (Displaced UVs)
    vec3 albedo = texture(uAlbedoMap, texCoords).rgb * Color;

    // 3. High-Precision Tangent-Space Normal Mapping (Displaced UVs)
    vec4 normalSample = texture(uNormalMap, texCoords);
    vec3 tangentNormal = normalSample.rgb * 2.0 - 1.0;
    vec3 N = normalize(TBN * tangentNormal);

    vec3 L = normalize(uLightDir);
    vec3 H = normalize(V + L);

    // 4. Base Reflectivity F0
    vec3 F0 = vec3(0.04);
    F0 = mix(F0, albedo, uMetallic);

    // 5. Directional Sun/Moon Cook-Torrance BRDF
    float NDF = DistributionGGX(N, H, uRoughness);
    float G   = GeometrySmith(N, V, L, uRoughness);
    vec3 F    = FresnelSchlick(max(dot(H, V), 0.0), F0);

    vec3 numerator    = NDF * G * F;
    float denominator = 4.0 * max(dot(N, V), 0.0) * max(dot(N, L), 0.0) + 0.0001;
    vec3 specular     = numerator / denominator;

    vec3 kS = F;
    vec3 kD = (vec3(1.0) - kS) * (1.0 - uMetallic);

    float NdotL = max(dot(N, L), 0.0);

    // Dynamic Micro Self-Shadowing for Sunlight
    vec3 lightDirTS = normalize(worldToTangent * L);
    float microShadow = ParallaxSelfShadow(texCoords, lightDirTS, surfaceHeight);

    float shadow = CalculateShadow(FragPosLightSpace, N, L);
    float totalDirectOcclusion = (1.0 - shadow * 0.88) * (0.15 + 0.85 * microShadow);
    vec3 directSun = (kD * albedo / PI + specular) * uLightColor * NdotL * totalDirectOcclusion;

    // 6. 5 Local Dynamic Cook-Torrance PBR Point Lights with Micro-Shadowing
    vec3 localLights = vec3(0.0);
    for (int i = 0; i < 5; ++i) {
        vec3 pLightDir = uPointLights[i].position - FragPos;
        float dist = length(pLightDir);
        if (dist < uPointLights[i].radius && dist > 0.001) {
            pLightDir = normalize(pLightDir);
            vec3 pH = normalize(V + pLightDir);

            // Light-Reactive Micro Self-Shadowing from point light source!
            vec3 pLightDirTS = normalize(worldToTangent * pLightDir);
            float pMicroShadow = ParallaxSelfShadow(texCoords, pLightDirTS, surfaceHeight);

            float attenuation = 1.0 / (1.0 + 0.12 * dist + 0.05 * dist * dist);
            vec3 radiance = uPointLights[i].color * uPointLights[i].intensity * attenuation;

            float pNDF = DistributionGGX(N, pH, uRoughness);
            float pG   = GeometrySmith(N, V, pLightDir, uRoughness);
            vec3 pF    = FresnelSchlick(max(dot(pH, V), 0.0), F0);

            vec3 pSpec = (pNDF * pG * pF) / (4.0 * max(dot(N, V), 0.0) * max(dot(N, pLightDir), 0.0) + 0.0001);
            vec3 pkS = pF;
            vec3 pkD = (vec3(1.0) - pkS) * (1.0 - uMetallic);

            float pNdotL = max(dot(N, pLightDir), 0.0);
            localLights += (pkD * albedo / PI + pSpec) * radiance * pNdotL * (0.2 + 0.8 * pMicroShadow);
        }
    }

    // 6. Ambient Lighting from Atmospheric Sky with AO
    vec3 ambient = uAmbientColor * albedo * uAO;

    // 7. Emissive Radiant Core (Glowing Runes & Fire)
    vec3 emissive = albedo * uEmissive;

    // 8. Total HDR Radiance
    vec3 color = ambient + directSun + localLights + emissive;

    // 9. Atmospheric Distance Haze / Cinematic Depth Fog
    float dist = length(uViewPos - FragPos);
    float fogFactor = clamp((dist - 14.0) / 48.0, 0.0, 0.60);
    vec3 fogColor = uAmbientColor * 1.5;
    color = mix(color, fogColor, fogFactor);

    // 10. Soft HDR Bloom Radiance around high-energy elements
    float lum = dot(color, vec3(0.2126, 0.7152, 0.0722));
    if (lum > 1.1) {
        color += (lum - 1.1) * 0.38 * vec3(1.0, 0.95, 0.88);
    }

    // 11. Cinematic Camera Lens Vignette
    vec2 uv = gl_FragCoord.xy / vec2(1280.0, 720.0);
    uv *= 1.0 - uv.yx;
    float vig = uv.x * uv.y * 15.0;
    vig = clamp(pow(vig, 0.22), 0.0, 1.0);
    color *= vig;

    // 12. ACES Filmic Tone Mapping Curve
    color = ACESFilm(color * 1.18);

    // 13. Linear to sRGB Gamma Correction (2.2)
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

    // =========================================================================
    // 1. Build Cube Geometry
    // =========================================================================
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

    addQuad({-0.5f, -0.5f,  0.5f}, { 0.5f, -0.5f,  0.5f}, { 0.5f,  0.5f,  0.5f}, {-0.5f,  0.5f,  0.5f}, {0, 0, 1}, {1, 0, 0}, white);
    addQuad({ 0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f, -0.5f}, {-0.5f,  0.5f, -0.5f}, { 0.5f,  0.5f, -0.5f}, {0, 0, -1}, {-1, 0, 0}, white);
    addQuad({-0.5f,  0.5f,  0.5f}, { 0.5f,  0.5f,  0.5f}, { 0.5f,  0.5f, -0.5f}, {-0.5f,  0.5f, -0.5f}, {0, 1, 0}, {1, 0, 0}, white);
    addQuad({-0.5f, -0.5f, -0.5f}, { 0.5f, -0.5f, -0.5f}, { 0.5f, -0.5f,  0.5f}, {-0.5f, -0.5f,  0.5f}, {0, -1, 0}, {1, 0, 0}, white);
    addQuad({ 0.5f, -0.5f,  0.5f}, { 0.5f, -0.5f, -0.5f}, { 0.5f,  0.5f, -0.5f}, { 0.5f,  0.5f,  0.5f}, {1, 0, 0}, {0, 0, -1}, white);
    addQuad({-0.5f, -0.5f, -0.5f}, {-0.5f, -0.5f,  0.5f}, {-0.5f,  0.5f,  0.5f}, {-0.5f,  0.5f, -0.5f}, {-1, 0, 0}, {0, 0, 1}, white);

    glGenVertexArrays(1, &m_CubeVAO);
    glGenBuffers(1, &m_CubeVBO);

    glBindVertexArray(m_CubeVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_CubeVBO);
    glBufferData(GL_ARRAY_BUFFER, 36 * sizeof(Vertex3D), cubeVertices, GL_STATIC_DRAW);

    auto setupVertexAttribs = []() {
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void*)offsetof(Vertex3D, Position));
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void*)offsetof(Vertex3D, Normal));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void*)offsetof(Vertex3D, Color));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void*)offsetof(Vertex3D, TexCoord));
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex3D), (void*)offsetof(Vertex3D, Tangent));
        glEnableVertexAttribArray(4);
    };
    setupVertexAttribs();

    // =========================================================================
    // 2. Build 24-Sided Smooth Fluted Cylinder Geometry (Imperial Columns)
    // =========================================================================
    std::vector<Vertex3D> cylinderVertices;
    const int segments = 24;
    const float radius = 0.5f;
    const float height = 1.0f;
    const float halfH = 0.5f;
    const float angleStep = (2.0f * PI) / segments;

    for (int i = 0; i < segments; ++i) {
        float a1 = i * angleStep;
        float a2 = (i + 1) * angleStep;

        float c1 = std::cos(a1), s1 = std::sin(a1);
        float c2 = std::cos(a2), s2 = std::sin(a2);

        Vec3 p1 = {radius * c1, -halfH, radius * s1};
        Vec3 p2 = {radius * c2, -halfH, radius * s2};
        Vec3 p3 = {radius * c2,  halfH, radius * s2};
        Vec3 p4 = {radius * c1,  halfH, radius * s1};

        Vec3 n1 = {c1, 0.0f, s1};
        Vec3 n2 = {c2, 0.0f, s2};

        Vec3 t1 = {-s1, 0.0f, c1};
        Vec3 t2 = {-s2, 0.0f, c2};

        float u1 = static_cast<float>(i) / segments;
        float u2 = static_cast<float>(i + 1) / segments;

        // Quad Tri 1
        cylinderVertices.push_back({p1, n1, white, {u1, 0.0f}, t1});
        cylinderVertices.push_back({p2, n2, white, {u2, 0.0f}, t2});
        cylinderVertices.push_back({p3, n2, white, {u2, 1.0f}, t2});

        // Quad Tri 2
        cylinderVertices.push_back({p1, n1, white, {u1, 0.0f}, t1});
        cylinderVertices.push_back({p3, n2, white, {u2, 1.0f}, t2});
        cylinderVertices.push_back({p4, n1, white, {u1, 1.0f}, t1});
    }

    m_CylinderVertexCount = static_cast<int>(cylinderVertices.size());

    glGenVertexArrays(1, &m_CylinderVAO);
    glGenBuffers(1, &m_CylinderVBO);

    glBindVertexArray(m_CylinderVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_CylinderVBO);
    glBufferData(GL_ARRAY_BUFFER, cylinderVertices.size() * sizeof(Vertex3D), cylinderVertices.data(), GL_STATIC_DRAW);
    setupVertexAttribs();

    // =========================================================================
    // 3. Compile Shaders
    // =========================================================================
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
        m_LocEmissive = glGetUniformLocation(m_ShaderProgram, "uEmissive");

        m_LocAlbedoMap = glGetUniformLocation(m_ShaderProgram, "uAlbedoMap");
        m_LocNormalMap = glGetUniformLocation(m_ShaderProgram, "uNormalMap");
        m_LocShadowMap = glGetUniformLocation(m_ShaderProgram, "uShadowMap");

        for (int i = 0; i < 5; ++i) {
            std::string base = "uPointLights[" + std::to_string(i) + "].";
            m_LocPointLightPos[i] = glGetUniformLocation(m_ShaderProgram, (base + "position").c_str());
            m_LocPointLightCol[i] = glGetUniformLocation(m_ShaderProgram, (base + "color").c_str());
            m_LocPointLightInt[i] = glGetUniformLocation(m_ShaderProgram, (base + "intensity").c_str());
            m_LocPointLightRad[i] = glGetUniformLocation(m_ShaderProgram, (base + "radius").c_str());
        }
    }

    // Compile Shadow Shader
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

    // Create 2048x2048 Shadow Framebuffer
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

    // Initialize Materials
    m_FloorMaterial = PBRMaterial::CreateStoneFloor(512);
    m_RelicMaterial = PBRMaterial::CreateGoldRelic(512);
    m_PillarMaterial = PBRMaterial::CreateMarblePillar(512);
    m_WoodMaterial = PBRMaterial::CreateWoodPlank(512);

    m_Skybox = std::make_unique<Skybox>();
    if (!m_Skybox->Initialize()) {
        std::cerr << "[HELA ERROR] Failed to initialize Skybox!" << std::endl;
        return false;
    }

    std::cout << "[HELA OK] AAA Architectural Temple, Cook-Torrance PBR & Point Lights Initialized!" << std::endl;
    return true;
}

void Renderer3D::RenderSceneGeometry(unsigned int shaderProgram, bool isShadowPass) {
    int locModel = isShadowPass ? m_LocShadowModel : m_LocModel;

    auto applyMat = [&](const PBRMaterial& mat, float uvX, float uvY, float emissive = 0.0f) {
        if (isShadowPass) return;
        mat.AlbedoMap->Bind(0);
        mat.NormalMap->Bind(1);
        glUniform2f(m_LocUVScale, uvX, uvY);
        glUniform1f(m_LocMetallic, mat.Metallic);
        glUniform1f(m_LocRoughness, mat.Roughness);
        glUniform1f(m_LocAO, mat.AO);
        glUniform1f(m_LocEmissive, emissive);
    };

    // -------------------------------------------------------------------------
    // 1. Large Ground Floor Platform (Flagstone Cobblestones)
    // -------------------------------------------------------------------------
    glBindVertexArray(m_CubeVAO);
    if (m_FloorMaterial) applyMat(*m_FloorMaterial, 18.0f, 18.0f);
    {
        Mat4 model = Mat4::Translation({0.0f, -0.6f, 0.0f}) * Mat4::Scale({28.0f, 0.2f, 28.0f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, model.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // -------------------------------------------------------------------------
    // 2. Perimeter Balustrades / Low Courtyard Retaining Walls
    // -------------------------------------------------------------------------
    if (m_PillarMaterial) applyMat(*m_PillarMaterial, 12.0f, 1.0f);
    {
        // North Wall
        Mat4 nWall = Mat4::Translation({0.0f, -0.1f, -13.8f}) * Mat4::Scale({27.6f, 0.8f, 0.6f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, nWall.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // East Wall
        Mat4 eWall = Mat4::Translation({13.8f, -0.1f, 0.0f}) * Mat4::Scale({0.6f, 0.8f, 27.6f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, eWall.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // West Wall
        Mat4 wWall = Mat4::Translation({-13.8f, -0.1f, 0.0f}) * Mat4::Scale({0.6f, 0.8f, 27.6f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, wWall.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // South Gate Posts (Leaves an open entrance facing the rising sun!)
        Mat4 sWall1 = Mat4::Translation({-8.5f, -0.1f, 13.8f}) * Mat4::Scale({10.5f, 0.8f, 0.6f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, sWall1.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        Mat4 sWall2 = Mat4::Translation({8.5f, -0.1f, 13.8f}) * Mat4::Scale({10.5f, 0.8f, 0.6f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, sWall2.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // -------------------------------------------------------------------------
    // 3. Central Sacred Altar (3-Tier Stepped Sanctuary Dais)
    // -------------------------------------------------------------------------
    // Tier 1 (Base stone step)
    if (m_FloorMaterial) applyMat(*m_FloorMaterial, 6.0f, 6.0f);
    {
        Mat4 model = Mat4::Translation({0.0f, -0.38f, 0.0f}) * Mat4::Scale({9.5f, 0.25f, 9.5f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, model.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }
    // Tier 2 (Middle step)
    if (m_FloorMaterial) applyMat(*m_FloorMaterial, 4.0f, 4.0f);
    {
        Mat4 model = Mat4::Translation({0.0f, -0.15f, 0.0f}) * Mat4::Scale({7.2f, 0.25f, 7.2f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, model.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }
    // Tier 3 (Polished altar slab)
    if (m_PillarMaterial) applyMat(*m_PillarMaterial, 2.5f, 2.5f);
    {
        Mat4 model = Mat4::Translation({0.0f, 0.12f, 0.0f}) * Mat4::Scale({4.8f, 0.30f, 4.8f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, model.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // -------------------------------------------------------------------------
    // 4. Center Hovering Cyber-Gold Relic (Glowing with Emissive Energy)
    // -------------------------------------------------------------------------
    if (m_RelicMaterial) applyMat(*m_RelicMaterial, 1.0f, 1.0f, 2.8f);
    {
        float floatBob = std::sin(ToRadians(m_GlobalRotation * 2.0f)) * 0.12f;
        Mat4 model = Mat4::Translation({0.0f, 1.4f + floatBob, 0.0f}) *
                     Mat4::RotateY(ToRadians(m_GlobalRotation)) *
                     Mat4::RotateX(ToRadians(m_GlobalRotation * 0.5f)) *
                     Mat4::Scale({1.25f, 1.25f, 1.25f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, model.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // -------------------------------------------------------------------------
    // 5. 4 Ancient Stone Fire Braziers (at Altar Corners)
    // -------------------------------------------------------------------------
    Vec3 brazierPositions[] = {
        {-3.6f, 0.45f, -3.6f},
        { 3.6f, 0.45f, -3.6f},
        {-3.6f, 0.45f,  3.6f},
        { 3.6f, 0.45f,  3.6f},
    };

    for (const auto& bPos : brazierPositions) {
        // Brazier Pedestal
        if (m_FloorMaterial) applyMat(*m_FloorMaterial, 1.0f, 1.0f);
        Mat4 bPedestal = Mat4::Translation({bPos.x, bPos.y - 0.2f, bPos.z}) * Mat4::Scale({0.8f, 0.6f, 0.8f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, bPedestal.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // Brazier Bronze Bowl
        if (m_RelicMaterial) applyMat(*m_RelicMaterial, 1.0f, 1.0f);
        Mat4 bBowl = Mat4::Translation({bPos.x, bPos.y + 0.15f, bPos.z}) * Mat4::Scale({0.95f, 0.2f, 0.95f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, bBowl.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // Glowing Fire Flame Core (High Emissive!)
        if (m_RelicMaterial) applyMat(*m_RelicMaterial, 1.0f, 1.0f, 4.5f);
        Mat4 bFlame = Mat4::Translation({bPos.x, bPos.y + 0.35f, bPos.z}) *
                      Mat4::RotateY(ToRadians(m_GlobalRotation * 3.0f)) *
                      Mat4::Scale({0.35f, 0.35f, 0.35f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, bFlame.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // -------------------------------------------------------------------------
    // 6. 8 Imperial Marble Columns (Plinth + 24-Sided Cylinder + Capital + Architraves)
    // -------------------------------------------------------------------------
    Vec3 pillarPositions[] = {
        {-7.0f, 1.6f, -7.0f},
        { 7.0f, 1.6f, -7.0f},
        {-7.0f, 1.6f,  7.0f},
        { 7.0f, 1.6f,  7.0f},
        {-7.0f, 1.6f,  0.0f},
        { 7.0f, 1.6f,  0.0f},
        { 0.0f, 1.6f, -7.0f},
        { 0.0f, 1.6f,  7.0f},
    };

    for (const auto& pos : pillarPositions) {
        glBindVertexArray(m_CubeVAO);
        if (m_PillarMaterial) applyMat(*m_PillarMaterial, 1.0f, 1.0f);

        // 1. Square Plinth Base
        Mat4 plinth = Mat4::Translation({pos.x, -0.35f, pos.z}) * Mat4::Scale({1.3f, 0.35f, 1.3f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, plinth.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // 2. Square Capital Crown (Top)
        Mat4 capital = Mat4::Translation({pos.x, 3.55f, pos.z}) * Mat4::Scale({1.3f, 0.35f, 1.3f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, capital.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // 3. 24-Sided Fluted Cylindrical Column Shaft
        glBindVertexArray(m_CylinderVAO);
        if (m_PillarMaterial) applyMat(*m_PillarMaterial, 1.0f, 4.0f);
        Mat4 shaft = Mat4::Translation({pos.x, 1.6f, pos.z}) * Mat4::Scale({0.95f, 3.6f, 0.95f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, shaft.Data());
        glDrawArrays(GL_TRIANGLES, 0, m_CylinderVertexCount);
    }

    // Architrave Stone Beams connecting the pillars overhead
    glBindVertexArray(m_CubeVAO);
    if (m_PillarMaterial) applyMat(*m_PillarMaterial, 4.0f, 1.0f);
    {
        // North beam
        Mat4 beamN = Mat4::Translation({0.0f, 3.85f, -7.0f}) * Mat4::Scale({15.5f, 0.35f, 0.9f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, beamN.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // South beam
        Mat4 beamS = Mat4::Translation({0.0f, 3.85f,  7.0f}) * Mat4::Scale({15.5f, 0.35f, 0.9f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, beamS.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // West beam
        Mat4 beamW = Mat4::Translation({-7.0f, 3.85f, 0.0f}) * Mat4::Scale({0.9f, 0.35f, 15.5f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, beamW.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // East beam
        Mat4 beamE = Mat4::Translation({ 7.0f, 3.85f, 0.0f}) * Mat4::Scale({0.9f, 0.35f, 15.5f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, beamE.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // -------------------------------------------------------------------------
    // 7. Wooden Benches
    // -------------------------------------------------------------------------
    if (m_WoodMaterial) applyMat(*m_WoodMaterial, 2.0f, 1.0f);
    {
        Vec3 woodPositions[] = {
            { 0.0f, -0.3f,  4.5f},
            { 0.0f, -0.3f, -4.5f},
            { 4.5f, -0.3f,  0.0f},
            {-4.5f, -0.3f,  0.0f},
        };

        for (const auto& pos : woodPositions) {
            Mat4 model = Mat4::Translation(pos) * Mat4::Scale({1.8f, 0.4f, 1.0f});
            glUniformMatrix4fv(locModel, 1, GL_FALSE, model.Data());
            glDrawArrays(GL_TRIANGLES, 0, 36);
        }
    }

    // -------------------------------------------------------------------------
    // 8. Orbiting Relic Satellites
    // -------------------------------------------------------------------------
    if (m_RelicMaterial) applyMat(*m_RelicMaterial, 1.0f, 1.0f, 3.0f);
    {
        Mat4 model1 = Mat4::Translation({-3.5f, 4.0f + std::sin(ToRadians(m_GlobalRotation * 2.0f)) * 0.4f, -3.5f}) *
                      Mat4::RotateY(ToRadians(-m_GlobalRotation * 2.0f)) *
                      Mat4::Scale({0.55f, 0.55f, 0.55f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, model1.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        Mat4 model2 = Mat4::Translation({ 3.5f, 4.0f + std::cos(ToRadians(m_GlobalRotation * 2.0f)) * 0.4f,  3.5f}) *
                      Mat4::RotateY(ToRadians(m_GlobalRotation * 2.0f)) *
                      Mat4::Scale({0.55f, 0.55f, 0.55f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, model2.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }
}

void Renderer3D::DrawScene(const Camera3D& camera, float deltaTime, int windowWidth, int windowHeight) {
    m_GlobalRotation += deltaTime * 40.0f;
    m_FlameFlickerTimer += deltaTime * 8.0f;

    // Time of Day Update
    if (m_CycleTime) {
        m_TimeOfDay += deltaTime * m_TimeSpeed;
        if (m_TimeOfDay >= 24.0f) m_TimeOfDay -= 24.0f;
        if (m_TimeOfDay < 0.0f)   m_TimeOfDay += 24.0f;
    }

    float sunAngle = ((m_TimeOfDay - 6.0f) / 24.0f) * 2.0f * PI;
    Vec3 sunDir = Vec3(std::cos(sunAngle), std::sin(sunAngle), 0.35f).Normalized();
    float sunHeight = sunDir.y;

    // Dynamic Physical Sun Radiance
    Vec3 lightDir;
    Vec3 lightColor;
    Vec3 ambientColor;

    if (sunHeight > 0.08f) {
        // Daylight
        lightDir = sunDir;
        float dayT = std::clamp((sunHeight - 0.08f) / 0.40f, 0.0f, 1.0f);
        lightColor = Vec3(1.0f, 0.96f, 0.88f) * (1.3f + 0.4f * dayT);
        ambientColor = Vec3(0.18f, 0.22f, 0.32f) * (0.8f + 0.3f * dayT);
    } else if (sunHeight > -0.15f) {
        // Sunset / Golden Hour Warm Radiance
        lightDir = sunDir;
        float sunsetT = (sunHeight + 0.15f) / 0.23f;
        lightColor = Vec3(1.0f, 0.46f, 0.16f) * (0.7f + 1.0f * sunsetT);
        ambientColor = Vec3(0.26f, 0.16f, 0.15f) * (0.6f + 0.5f * sunsetT);
    } else {
        // Starry Night & Lunar Radiance
        lightDir = (sunDir * -1.0f).Normalized();
        lightColor = Vec3(0.24f, 0.35f, 0.58f) * 0.55f;
        ambientColor = Vec3(0.04f, 0.05f, 0.10f);
    }

    // Setup 5 Local Dynamic Cook-Torrance Point Lights
    float relicPulse = std::sin(ToRadians(m_GlobalRotation * 2.5f)) * 0.6f + 2.4f;
    float flameFlicker = std::sin(m_FlameFlickerTimer) * 0.15f + std::cos(m_FlameFlickerTimer * 2.3f) * 0.1f + 1.4f;

    PointLight pointLights[5] = {
        // 0. Pulsing Cyan Altar Light under center Relic
        { {0.0f, 1.4f, 0.0f}, {0.05f, 0.92f, 0.96f}, relicPulse, 10.0f },
        // 1-4. 4 Flickering Amber Fire Braziers
        { {-3.6f, 0.85f, -3.6f}, {1.0f, 0.52f, 0.12f}, flameFlicker, 9.0f },
        { { 3.6f, 0.85f, -3.6f}, {1.0f, 0.52f, 0.12f}, flameFlicker * 0.95f, 9.0f },
        { {-3.6f, 0.85f,  3.6f}, {1.0f, 0.52f, 0.12f}, flameFlicker * 1.05f, 9.0f },
        { { 3.6f, 0.85f,  3.6f}, {1.0f, 0.52f, 0.12f}, flameFlicker * 0.98f, 9.0f },
    };

    // Directional Shadow Matrix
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

    RenderSceneGeometry(m_ShadowShader, true);

    glCullFace(GL_BACK);
    glDisable(GL_CULL_FACE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // -------------------------------------------------------------------------
    // PASS 2: Render Main Scene with Skybox, PBR, Point Lights & Soft Shadows
    // -------------------------------------------------------------------------
    glViewport(0, 0, windowWidth, windowHeight);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    Mat4 view = camera.GetViewMatrix();
    float aspect = (windowHeight > 0) ? (static_cast<float>(windowWidth) / static_cast<float>(windowHeight)) : 1.777f;
    Mat4 projection = Mat4::Perspective(ToRadians(55.0f), aspect, 0.1f, 150.0f);

    if (m_Skybox) {
        m_Skybox->Render(view, projection, sunDir, m_TimeOfDay);
    }

    glUseProgram(m_ShaderProgram);

    glUniformMatrix4fv(m_LocView, 1, GL_FALSE, view.Data());
    glUniformMatrix4fv(m_LocProjection, 1, GL_FALSE, projection.Data());
    glUniformMatrix4fv(m_LocLightSpaceMatrix, 1, GL_FALSE, lightSpaceMatrix.Data());
    glUniform3f(m_LocLightDir, lightDir.x, lightDir.y, lightDir.z);
    glUniform3f(m_LocLightColor, lightColor.x, lightColor.y, lightColor.z);
    glUniform3f(m_LocAmbientColor, ambientColor.x, ambientColor.y, ambientColor.z);

    Vec3 camPos = camera.GetPosition();
    glUniform3f(m_LocViewPos, camPos.x, camPos.y, camPos.z);

    // Upload 5 Point Lights
    for (int i = 0; i < 5; ++i) {
        glUniform3f(m_LocPointLightPos[i], pointLights[i].Position.x, pointLights[i].Position.y, pointLights[i].Position.z);
        glUniform3f(m_LocPointLightCol[i], pointLights[i].Color.x, pointLights[i].Color.y, pointLights[i].Color.z);
        glUniform1f(m_LocPointLightInt[i], pointLights[i].Intensity);
        glUniform1f(m_LocPointLightRad[i], pointLights[i].Radius);
    }

    glUniform1i(m_LocAlbedoMap, 0);
    glUniform1i(m_LocNormalMap, 1);

    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, m_ShadowMap);
    glUniform1i(m_LocShadowMap, 2);

    RenderSceneGeometry(m_ShaderProgram, false);
}

Renderer3D::~Renderer3D() {
    if (m_CubeVAO) glDeleteVertexArrays(1, &m_CubeVAO);
    if (m_CubeVBO) glDeleteBuffers(1, &m_CubeVBO);
    if (m_CylinderVAO) glDeleteVertexArrays(1, &m_CylinderVAO);
    if (m_CylinderVBO) glDeleteBuffers(1, &m_CylinderVBO);
    if (m_ShaderProgram) glDeleteProgram(m_ShaderProgram);
    if (m_ShadowShader) glDeleteProgram(m_ShadowShader);
    if (m_ShadowFBO) glDeleteFramebuffers(1, &m_ShadowFBO);
    if (m_ShadowMap) glDeleteTextures(1, &m_ShadowMap);
}

} // namespace Hela
