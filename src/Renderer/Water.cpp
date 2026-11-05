#include "Water.h"
#include <iostream>
#include <cmath>
#include <vector>

namespace Hela {

static const char* s_WaterVS = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoord;
layout (location = 3) in vec3 aTangent;

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProjection;
uniform mat4 uLightSpaceMatrix;
uniform vec3 uPlayerPos;
uniform float uTime;

out vec3 FragPos;
out vec3 Normal;
out vec2 TexCoord;
out vec4 FragPosLightSpace;
out mat3 TBN;
out float PlayerDist;

const float PI = 3.14159265359;

void main() {
    vec3 pos = aPos;

    // 1. Physical Gerstner Wave Harmonics
    // Wave 1: Primary Swell
    float w1 = dot(vec2(0.707, 0.707), pos.xz) * 3.8 + uTime * 2.0;
    pos.y += sin(w1) * 0.016;
    pos.x += cos(w1) * 0.005 * 0.707;
    pos.z += cos(w1) * 0.005 * 0.707;

    // Wave 2: Counter Cross Ripple
    float w2 = dot(vec2(-0.8, 0.6), pos.xz) * 6.2 - uTime * 2.6;
    pos.y += sin(w2) * 0.010;

    // Wave 3: Micro Chop
    float w3 = dot(vec2(0.3, -0.95), pos.xz) * 11.0 + uTime * 3.4;
    pos.y += sin(w3) * 0.006;

    // 2. Interactive Concentric Ripple Wave around Player Feet
    vec3 worldPosApprox = vec3(uModel * vec4(pos, 1.0));
    float pDist = length(worldPosApprox.xz - uPlayerPos.xz);
    float ripple = sin(pDist * 16.0 - uTime * 10.0) * exp(-pDist * 2.2) * 0.026;
    pos.y += ripple;

    FragPos = vec3(uModel * vec4(pos, 1.0));
    FragPosLightSpace = uLightSpaceMatrix * vec4(FragPos, 1.0);
    TexCoord = aTexCoord;
    PlayerDist = pDist;

    mat3 normalMatrix = mat3(transpose(inverse(uModel)));
    vec3 N = normalize(normalMatrix * aNormal);
    vec3 T = normalize(normalMatrix * aTangent);
    vec3 B = cross(N, T);
    TBN = mat3(T, B, N);

    gl_Position = uProjection * uView * vec4(FragPos, 1.0);
}
)";

static const char* s_WaterFS = R"(
#version 330 core
in vec3 FragPos;
in vec3 Normal;
in vec2 TexCoord;
in vec4 FragPosLightSpace;
in mat3 TBN;
in float PlayerDist;

layout (location = 0) out vec4 FragColor;

uniform sampler2D uWaveNormalMap;
uniform sampler2D uShadowMap;

uniform vec3 uLightDir;
uniform vec3 uLightColor;
uniform vec3 uAmbientColor;
uniform vec3 uViewPos;
uniform float uTime;

const float PI = 3.14159265359;

void main() {
    vec3 V = normalize(uViewPos - FragPos);
    vec3 L = normalize(uLightDir);

    // 1. Triple-Scrolling Micro-Wave Tangent Normal Map
    vec2 uv1 = TexCoord * 3.5 + vec2(0.035,  0.020) * uTime;
    vec2 uv2 = TexCoord * 6.8 + vec2(-0.025, 0.032) * uTime;
    vec2 uv3 = TexCoord * 14.0 + vec2(0.015, -0.045) * uTime;

    vec3 n1 = texture(uWaveNormalMap, uv1).rgb * 2.0 - 1.0;
    vec3 n2 = texture(uWaveNormalMap, uv2).rgb * 2.0 - 1.0;
    vec3 n3 = texture(uWaveNormalMap, uv3).rgb * 2.0 - 1.0;

    vec3 tangentNormal = normalize(n1 * 0.50 + n2 * 0.35 + n3 * 0.25);
    vec3 N = normalize(TBN * tangentNormal);

    // 2. Physical Schlick Fresnel (Water n = 1.333, F0 = 0.025)
    float NoV = max(dot(N, V), 0.0);
    float F0 = 0.025;
    float fresnel = F0 + (1.0 - F0) * pow(clamp(1.0 - NoV, 0.0, 1.0), 5.0);

    // 3. Underwater Depth Color & Beer-Lambert Transmission
    vec3 shallowColor = vec3(0.18, 0.68, 0.74); // Turquoise
    vec3 deepColor    = vec3(0.03, 0.16, 0.36); // Mediterranean azure
    vec3 waterBodyColor = mix(shallowColor, deepColor, clamp(1.0 - NoV * 0.5, 0.0, 1.0));

    // 4. Project Animated Sunlight Caustics onto Pool Bed
    float c1 = sin(TexCoord.x * 26.0 + uTime * 1.8 + tangentNormal.x * 6.0);
    float c2 = cos(TexCoord.y * 26.0 - uTime * 2.2 + tangentNormal.y * 6.0);
    float caustic = pow(clamp(abs(c1 + c2) * 0.5, 0.0, 1.0), 3.5) * 1.4;
    vec3 causticsColor = uLightColor * caustic * 0.65;

    // 5. Blinding Sun Specular Glint (Cook-Torrance NDF)
    vec3 H = normalize(V + L);
    float NdotH = max(dot(N, H), 0.0);
    float sunGlint = pow(NdotH, 384.0) * 16.0;

    // Shadow Map Occlusion
    vec3 projCoords = FragPosLightSpace.xyz / FragPosLightSpace.w * 0.5 + 0.5;
    float shadow = 0.0;
    if (projCoords.z <= 1.0 && projCoords.x >= 0.0 && projCoords.x <= 1.0 && projCoords.y >= 0.0 && projCoords.y <= 1.0) {
        float shadowDepth = texture(uShadowMap, projCoords.xy).r;
        shadow = (projCoords.z - 0.002 > shadowDepth) ? 0.85 : 0.0;
    }
    float directSunFactor = (1.0 - shadow);

    vec3 specularSun = uLightColor * (sunGlint * directSunFactor);

    // 6. Sky & Ambient IBL Environment Reflection
    vec3 refDir = reflect(-V, N);
    float refSkyBlend = clamp(refDir.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 skyReflection = mix(uAmbientColor * 0.8, uAmbientColor * 2.2 + vec3(0.10, 0.18, 0.30), refSkyBlend);
    float refSunDot = max(dot(refDir, L), 0.0);
    skyReflection += uLightColor * pow(refSunDot, 64.0) * 2.5 * directSunFactor;

    // 7. Interactive Player Footstep Wake Foam
    float wakeFoam = 0.0;
    if (PlayerDist < 0.65) {
        wakeFoam = pow(clamp(1.0 - PlayerDist / 0.65, 0.0, 1.0), 2.0) * 0.55;
    }

    // 8. Composite Water Radiance
    vec3 transmittedLight = waterBodyColor * (uAmbientColor * 1.5 + causticsColor * directSunFactor);
    vec3 reflectedLight = skyReflection + specularSun;

    vec3 finalWaterColor = mix(transmittedLight, reflectedLight, fresnel);
    finalWaterColor += vec3(0.92, 0.96, 1.0) * wakeFoam;

    float alpha = clamp(0.68 + fresnel * 0.30 + wakeFoam * 0.3, 0.0, 0.98);

    FragColor = vec4(finalWaterColor, alpha);
}
)";

WaterSystem::~WaterSystem() {
    if (m_VAO != 0) glDeleteVertexArrays(1, &m_VAO);
    if (m_VBO != 0) glDeleteBuffers(1, &m_VBO);
    if (m_EBO != 0) glDeleteBuffers(1, &m_EBO);
    if (m_ShaderProgram != 0) glDeleteProgram(m_ShaderProgram);
}

void WaterSystem::BuildWaterGrid(int resolutionX, int resolutionZ) {
    std::vector<WaterVertex> vertices;
    std::vector<unsigned int> indices;

    float halfW = m_Size.x * 0.5f;
    float halfL = m_Size.y * 0.5f;

    for (int z = 0; z <= resolutionZ; ++z) {
        float fz = static_cast<float>(z) / resolutionZ;
        float posZ = -halfL + fz * m_Size.y;

        for (int x = 0; x <= resolutionX; ++x) {
            float fx = static_cast<float>(x) / resolutionX;
            float posX = -halfW + fx * m_Size.x;

            WaterVertex v;
            v.Position = Vec3(posX, 0.0f, posZ);
            v.Normal = Vec3(0.0f, 1.0f, 0.0f);
            v.TexCoord = Vec2(fx * 3.0f, fz * 2.2f); // Texture tiling
            v.Tangent = Vec3(1.0f, 0.0f, 0.0f);
            vertices.push_back(v);
        }
    }

    for (int z = 0; z < resolutionZ; ++z) {
        for (int x = 0; x < resolutionX; ++x) {
            int row1 = z * (resolutionX + 1);
            int row2 = (z + 1) * (resolutionX + 1);

            // Triangle 1
            indices.push_back(row1 + x);
            indices.push_back(row2 + x);
            indices.push_back(row1 + x + 1);

            // Triangle 2
            indices.push_back(row1 + x + 1);
            indices.push_back(row2 + x);
            indices.push_back(row2 + x + 1);
        }
    }

    m_IndexCount = static_cast<int>(indices.size());

    glGenVertexArrays(1, &m_VAO);
    glGenBuffers(1, &m_VBO);
    glGenBuffers(1, &m_EBO);

    glBindVertexArray(m_VAO);

    glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(WaterVertex), vertices.data(), GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_EBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);

    // Location 0: Position
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(WaterVertex), (void*)offsetof(WaterVertex, Position));

    // Location 1: Normal
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(WaterVertex), (void*)offsetof(WaterVertex, Normal));

    // Location 2: TexCoord
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(WaterVertex), (void*)offsetof(WaterVertex, TexCoord));

    // Location 3: Tangent
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(WaterVertex), (void*)offsetof(WaterVertex, Tangent));

    glBindVertexArray(0);
}

void WaterSystem::GenerateWaveNormalTexture(int size) {
    std::vector<float> heightBuffer(size * size);
    std::vector<float> roughnessBuffer(size * size, 0.04f);

    const float PI = 3.14159265359f;

    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            float fx = static_cast<float>(x) / size;
            float fy = static_cast<float>(y) / size;

            // Toroidal harmonic sine/cosine wave interference
            float h = 0.35f * std::sin(fx * 2.0f * PI * 4.0f + fy * 2.0f * PI * 2.0f)
                    + 0.25f * std::cos(fx * 2.0f * PI * 6.0f - fy * 2.0f * PI * 5.0f)
                    + 0.20f * std::sin((fx + fy) * 2.0f * PI * 8.0f)
                    + 0.15f * std::cos((fx - fy) * 2.0f * PI * 10.0f);

            heightBuffer[y * size + x] = h * 0.5f + 0.5f;
        }
    }

    m_WaveNormalMap = Texture2D::CreateNormalAndRoughness(size, size, heightBuffer.data(), roughnessBuffer.data(), 4.5f);
}

bool WaterSystem::Initialize() {
    GenerateWaveNormalTexture(256);
    BuildWaterGrid(48, 48);

    // Compile Shader Program
    auto compileShader = [](GLenum type, const char* source) -> unsigned int {
        unsigned int s = glCreateShader(type);
        glShaderSource(s, 1, &source, nullptr);
        glCompileShader(s);

        int success;
        glGetShaderiv(s, GL_COMPILE_STATUS, &success);
        if (!success) {
            char log[512];
            glGetShaderInfoLog(s, sizeof(log), nullptr, log);
            std::cerr << "[HELA ERROR] Water Shader compilation failed:\n" << log << std::endl;
            return 0;
        }
        return s;
    };

    unsigned int vs = compileShader(GL_VERTEX_SHADER, s_WaterVS);
    unsigned int fs = compileShader(GL_FRAGMENT_SHADER, s_WaterFS);
    if (!vs || !fs) return false;

    m_ShaderProgram = glCreateProgram();
    glAttachShader(m_ShaderProgram, vs);
    glAttachShader(m_ShaderProgram, fs);
    glLinkProgram(m_ShaderProgram);

    int linked;
    glGetProgramiv(m_ShaderProgram, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[512];
        glGetProgramInfoLog(m_ShaderProgram, sizeof(log), nullptr, log);
        std::cerr << "[HELA ERROR] Water Shader linking failed:\n" << log << std::endl;
        return false;
    }

    glDeleteShader(vs);
    glDeleteShader(fs);

    // Retrieve uniform locations
    m_LocModel            = glGetUniformLocation(m_ShaderProgram, "uModel");
    m_LocView             = glGetUniformLocation(m_ShaderProgram, "uView");
    m_LocProjection       = glGetUniformLocation(m_ShaderProgram, "uProjection");
    m_LocLightSpaceMatrix = glGetUniformLocation(m_ShaderProgram, "uLightSpaceMatrix");
    m_LocLightDir         = glGetUniformLocation(m_ShaderProgram, "uLightDir");
    m_LocLightColor       = glGetUniformLocation(m_ShaderProgram, "uLightColor");
    m_LocAmbientColor     = glGetUniformLocation(m_ShaderProgram, "uAmbientColor");
    m_LocViewPos          = glGetUniformLocation(m_ShaderProgram, "uViewPos");
    m_LocPlayerPos        = glGetUniformLocation(m_ShaderProgram, "uPlayerPos");
    m_LocTime             = glGetUniformLocation(m_ShaderProgram, "uTime");
    m_LocWaveNormalMap    = glGetUniformLocation(m_ShaderProgram, "uWaveNormalMap");
    m_LocShadowMap        = glGetUniformLocation(m_ShaderProgram, "uShadowMap");

    std::cout << "[HELA OK] WaterSystem initialized (48x48 Gerstner Grid, Caustics & Physical Waves)!" << std::endl;
    return true;
}

void WaterSystem::Update(float deltaTime) {
    m_Time += deltaTime;
}

void WaterSystem::Render(const Camera3D& camera, const Mat4& view, const Mat4& projection,
                         const Mat4& lightSpaceMatrix, unsigned int shadowMap,
                         const Vec3& lightDir, const Vec3& lightColor, const Vec3& ambientColor) {
    if (!m_Enabled || !m_ShaderProgram || m_VAO == 0 || m_IndexCount == 0) return;

    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE); // Transparent water surface allows sunken pool floor to show

    glUseProgram(m_ShaderProgram);

    Mat4 model = Mat4::Translation(m_CenterPosition);

    glUniformMatrix4fv(m_LocModel, 1, GL_FALSE, model.Data());
    glUniformMatrix4fv(m_LocView, 1, GL_FALSE, view.Data());
    glUniformMatrix4fv(m_LocProjection, 1, GL_FALSE, projection.Data());
    glUniformMatrix4fv(m_LocLightSpaceMatrix, 1, GL_FALSE, lightSpaceMatrix.Data());

    glUniform3f(m_LocLightDir, lightDir.x, lightDir.y, lightDir.z);
    glUniform3f(m_LocLightColor, lightColor.x, lightColor.y, lightColor.z);
    glUniform3f(m_LocAmbientColor, ambientColor.x, ambientColor.y, ambientColor.z);

    Vec3 camPos = camera.GetPosition();
    glUniform3f(m_LocViewPos, camPos.x, camPos.y, camPos.z);

    Vec3 playerPos = camera.GetPlayerPosition();
    glUniform3f(m_LocPlayerPos, playerPos.x, playerPos.y, playerPos.z);

    glUniform1f(m_LocTime, m_Time);

    // Bind wave normal texture to Unit 0
    if (m_WaveNormalMap) {
        m_WaveNormalMap->Bind(0);
        glUniform1i(m_LocWaveNormalMap, 0);
    }

    // Bind shadow map to Unit 1
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, shadowMap);
    glUniform1i(m_LocShadowMap, 1);

    glBindVertexArray(m_VAO);
    glDrawElements(GL_TRIANGLES, m_IndexCount, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);

    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

} // namespace Hela
