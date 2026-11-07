#include "Skybox.h"
#include <iostream>

namespace Hela {

static const float s_SkyboxCubeVertices[] = {
    -1.0f,  1.0f, -1.0f,
    -1.0f, -1.0f, -1.0f,
     1.0f, -1.0f, -1.0f,
     1.0f, -1.0f, -1.0f,
     1.0f,  1.0f, -1.0f,
    -1.0f,  1.0f, -1.0f,

    -1.0f, -1.0f,  1.0f,
    -1.0f, -1.0f, -1.0f,
    -1.0f,  1.0f, -1.0f,
    -1.0f,  1.0f, -1.0f,
    -1.0f,  1.0f,  1.0f,
    -1.0f, -1.0f,  1.0f,

     1.0f, -1.0f, -1.0f,
     1.0f, -1.0f,  1.0f,
     1.0f,  1.0f,  1.0f,
     1.0f,  1.0f,  1.0f,
     1.0f,  1.0f, -1.0f,
     1.0f, -1.0f, -1.0f,

    -1.0f, -1.0f,  1.0f,
    -1.0f,  1.0f,  1.0f,
     1.0f,  1.0f,  1.0f,
     1.0f,  1.0f,  1.0f,
     1.0f, -1.0f,  1.0f,
    -1.0f, -1.0f,  1.0f,

    -1.0f,  1.0f, -1.0f,
     1.0f,  1.0f, -1.0f,
     1.0f,  1.0f,  1.0f,
     1.0f,  1.0f,  1.0f,
    -1.0f,  1.0f,  1.0f,
    -1.0f,  1.0f, -1.0f,

    -1.0f, -1.0f, -1.0f,
    -1.0f, -1.0f,  1.0f,
     1.0f, -1.0f, -1.0f,
     1.0f, -1.0f, -1.0f,
    -1.0f, -1.0f,  1.0f,
     1.0f, -1.0f,  1.0f
};

static const char* s_SkyVertexShaderSource = R"(
#version 330 core
layout (location = 0) in vec3 aPos;

uniform mat4 uSkyView;
uniform mat4 uProjection;

out vec3 WorldDir;

void main() {
    WorldDir = aPos;
    vec4 pos = uProjection * uSkyView * vec4(aPos, 1.0);
    // Push depth to far plane (z/w = 1.0)
    gl_Position = pos.xyww;
}
)";

static const char* s_SkyFragmentShaderSource = R"(
#version 330 core
in vec3 WorldDir;
out vec4 FragColor;

uniform vec3 uSunDir;
uniform float uTimeOfDay;

uniform mat4 uLightSpaceMatrix;
uniform sampler2D uShadowMap;
uniform vec3 uLightColor;
uniform vec3 uViewPos;

uniform float uVolumetricRayIntensity;
uniform float uAtmosphericFogDensity;
uniform float uMieG;
uniform float uFogBaseHeight;
uniform float uFogHeightFalloff;
uniform vec3 uFogCustomTint;
uniform float uUseCustomFogTint;

const float PI = 3.14159265359;

// High quality pseudo-random hash for stars
float StarHash(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

void main() {
    vec3 dir = normalize(WorldDir);
    float elevation = dir.y;

    vec3 sunDir = normalize(uSunDir);
    float sunDot = max(dot(dir, sunDir), 0.0);
    float sunHeight = sunDir.y;

    // Atmospheric Color Palettes
    vec3 dayZenith = vec3(0.14, 0.42, 0.92);      // Vivid Deep Cyan/Blue
    vec3 dayHorizon = vec3(0.65, 0.82, 0.98);     // Atmospheric Rayleigh Haze

    vec3 sunsetZenith = vec3(0.18, 0.12, 0.35);   // Twilight Deep Violet
    vec3 sunsetHorizon = vec3(1.0, 0.44, 0.14);   // Fiery Amber/Orange

    vec3 nightZenith = vec3(0.012, 0.016, 0.038); // Deep Starry Space
    vec3 nightHorizon = vec3(0.045, 0.065, 0.12); // Midnight Indigo

    // Interpolation Factors
    float dayFactor = clamp((sunHeight + 0.10) / 0.45, 0.0, 1.0);
    float sunsetFactor = clamp(1.0 - abs(sunHeight) * 3.5, 0.0, 1.0);

    // Blend Zenith & Horizon based on Sun Position
    vec3 baseZenith = mix(nightZenith, dayZenith, dayFactor);
    baseZenith = mix(baseZenith, sunsetZenith, sunsetFactor * (1.0 - dayFactor * 0.7));

    vec3 baseHorizon = mix(nightHorizon, dayHorizon, dayFactor);
    baseHorizon = mix(baseHorizon, sunsetHorizon, sunsetFactor);

    // Altitude gradient across the dome
    float h = clamp(elevation * 1.4, 0.0, 1.0);
    vec3 skyColor = mix(baseHorizon, baseZenith, pow(h, 0.65));

    // Ground horizon blend
    if (elevation < 0.0) {
        skyColor = mix(baseHorizon, vec3(0.06, 0.08, 0.12), clamp(-elevation * 4.0, 0.0, 1.0));
    }

    // 1. Sun Disk & Solar Corona (Physically Calibrated HDR Luminance for Cinematic Bloom)
    if (sunHeight > -0.22) {
        float sunCorona = pow(sunDot, 128.0) * 1.5;
        float sunGlow = pow(sunDot, 36.0) * 0.40 * (sunsetFactor * 0.6 + 0.4);
        float sunDisk = smoothstep(0.9992, 0.9996, sunDot) * 12.0;

        vec3 sunColor = mix(vec3(1.0, 0.42, 0.08), vec3(1.0, 0.96, 0.88), clamp(sunHeight * 2.5, 0.0, 1.0));
        skyColor += (sunDisk + sunCorona + sunGlow) * sunColor;
    }

    // 2. Moon Disk & Lunar Halo
    vec3 moonDir = -sunDir;
    float moonDot = max(dot(dir, moonDir), 0.0);
    if (sunHeight < 0.12) {
        float moonDisk = smoothstep(0.9993, 0.9997, moonDot) * 2.2;
        float moonHalo = pow(moonDot, 180.0) * 0.45;
        vec3 moonColor = vec3(0.85, 0.92, 1.0);
        skyColor += (moonDisk + moonHalo) * moonColor * (1.0 - dayFactor);
    }

    // 3. Twinkling Procedural Starfield (Night & Twilight)
    if (dayFactor < 0.6 && elevation > 0.04) {
        vec2 starCoord = dir.xz / (elevation + 0.18) * 160.0;
        float starSeed = StarHash(floor(starCoord));
        if (starSeed > 0.982) {
            float twinkle = sin(uTimeOfDay * 5.0 + starSeed * 80.0) * 0.35 + 0.65;
            float starBrightness = pow((starSeed - 0.982) / 0.018, 2.5) * twinkle;
            float nightVisibility = (1.0 - dayFactor * 1.6);
            skyColor += vec3(starBrightness * clamp(nightVisibility, 0.0, 1.0));
        }
    }

    // 4. Volumetric Sky God Rays (Light In-Scattering through shadow map)
    if (uVolumetricRayIntensity > 0.0001) {
        vec3 activeLightDir = (sunHeight > -0.15) ? sunDir : moonDir;
        float cosTheta = dot(dir, activeLightDir);
        float g1 = clamp(uMieG, 0.30, 0.96);
        float g1_2 = g1 * g1;
        float phaseForward = (1.0 - g1_2) / (4.0 * PI * pow(max(1.0 + g1_2 - 2.0 * g1 * cosTheta, 0.0001), 1.5));
        float g2 = -0.22;
        float g2_2 = g2 * g2;
        float phaseBack = (1.0 - g2_2) / (4.0 * PI * pow(max(1.0 + g2_2 - 2.0 * g2 * cosTheta, 0.0001), 1.5));
        float phase = mix(phaseBack, phaseForward, 0.82);

        vec3 volumetricSkyRays = vec3(0.0);
        float marchDist = 36.0;
        float stepSize = marchDist / 20.0;
        // Jimenez Interleaved Gradient Noise
        float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
        float currentDist = stepSize * (ign * 0.90 + 0.05);
        float skyTransmittance = 1.0;

        for (int s = 0; s < 20; ++s) {
            vec3 samplePos = uViewPos + dir * currentDist;
            vec4 sampleLightSpace = uLightSpaceMatrix * vec4(samplePos, 1.0);
            vec3 projCoords = sampleLightSpace.xyz / sampleLightSpace.w * 0.5 + 0.5;

            if (projCoords.x >= 0.01 && projCoords.x <= 0.99 &&
                projCoords.y >= 0.01 && projCoords.y <= 0.99 &&
                projCoords.z <= 1.0 && projCoords.z >= 0.0) {
                
                float shadowDepth = texture(uShadowMap, projCoords.xy).r;
                if (projCoords.z - 0.0030 < shadowDepth) {
                    float heightDensity = exp(-max(samplePos.y - uFogBaseHeight, 0.0) * uFogHeightFalloff);
                    float stepExt = heightDensity * max(uAtmosphericFogDensity, 0.2) * 0.035;
                    float stepT = exp(-stepExt * stepSize);
                    volumetricSkyRays += uLightColor * (phase * stepExt * stepSize) * skyTransmittance;
                    skyTransmittance *= stepT;
                }
            }
            currentDist += stepSize;
        }

        skyColor += clamp(volumetricSkyRays, vec3(0.0), vec3(2.5)) * (uVolumetricRayIntensity * 14.0);
    }

    // Horizon atmospheric fog wash
    if (elevation < 0.25) {
        float horizonFogFactor = clamp((0.25 - elevation) / 0.25, 0.0, 1.0) * clamp(uAtmosphericFogDensity * 0.45, 0.0, 0.85);
        vec3 horizonFogColor = mix(baseHorizon, uFogCustomTint, clamp(uUseCustomFogTint, 0.0, 1.0));
        skyColor = mix(skyColor, horizonFogColor, horizonFogFactor);
    }

    FragColor = vec4(skyColor, 1.0);
}
)";

bool Skybox::Initialize() {
    auto checkShader = [](GLuint shader, const char* name) {
        GLint success;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
        if (!success) {
            char log[1024];
            glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
            std::cerr << "[HELA SKY ERROR] " << name << " compile failed:\n" << log << std::endl;
        }
    };

    glGenVertexArrays(1, &m_VAO);
    glGenBuffers(1, &m_VBO);

    glBindVertexArray(m_VAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(s_SkyboxCubeVertices), s_SkyboxCubeVertices, GL_STATIC_DRAW);

    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    unsigned int vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &s_SkyVertexShaderSource, nullptr);
    glCompileShader(vs);
    checkShader(vs, "SkyVertexShader");

    unsigned int fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &s_SkyFragmentShaderSource, nullptr);
    glCompileShader(fs);
    checkShader(fs, "SkyFragmentShader");

    m_ShaderProgram = glCreateProgram();
    glAttachShader(m_ShaderProgram, vs);
    glAttachShader(m_ShaderProgram, fs);
    glLinkProgram(m_ShaderProgram);

    glDeleteShader(vs);
    glDeleteShader(fs);

    m_LocSkyView = glGetUniformLocation(m_ShaderProgram, "uSkyView");
    m_LocProjection = glGetUniformLocation(m_ShaderProgram, "uProjection");
    m_LocSunDir = glGetUniformLocation(m_ShaderProgram, "uSunDir");
    m_LocTimeOfDay = glGetUniformLocation(m_ShaderProgram, "uTimeOfDay");
    m_LocLightSpaceMatrix = glGetUniformLocation(m_ShaderProgram, "uLightSpaceMatrix");
    m_LocShadowMap = glGetUniformLocation(m_ShaderProgram, "uShadowMap");
    m_LocLightColor = glGetUniformLocation(m_ShaderProgram, "uLightColor");
    m_LocViewPos = glGetUniformLocation(m_ShaderProgram, "uViewPos");
    m_LocVolumetricRayIntensity = glGetUniformLocation(m_ShaderProgram, "uVolumetricRayIntensity");
    m_LocAtmosphericFogDensity = glGetUniformLocation(m_ShaderProgram, "uAtmosphericFogDensity");
    m_LocMieG = glGetUniformLocation(m_ShaderProgram, "uMieG");
    m_LocFogBaseHeight = glGetUniformLocation(m_ShaderProgram, "uFogBaseHeight");
    m_LocFogHeightFalloff = glGetUniformLocation(m_ShaderProgram, "uFogHeightFalloff");
    m_LocFogCustomTint = glGetUniformLocation(m_ShaderProgram, "uFogCustomTint");
    m_LocUseCustomFogTint = glGetUniformLocation(m_ShaderProgram, "uUseCustomFogTint");

    std::cout << "[HELA OK] Atmospheric Sky Dome, Horizon God Rays & Celestial Day-Night Shader Initialized!" << std::endl;
    return true;
}

void Skybox::Render(const Mat4& view, const Mat4& projection, const Vec3& sunDir, float timeOfDay,
                    const Mat4& lightSpaceMatrix, unsigned int shadowMap, const Vec3& lightColor, const Vec3& viewPos,
                    float volumetricIntensity, float fogDensity, float mieG,
                    float fogBaseHeight, float fogHeightFalloff,
                    const Vec3& customFogTint, bool useCustomFogTint) {
    // Strip camera translation so the sky dome stays at infinite distance
    Mat4 skyView = view.StripTranslation();

    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE); // Don't write to depth buffer

    glUseProgram(m_ShaderProgram);
    glUniformMatrix4fv(m_LocSkyView, 1, GL_FALSE, skyView.Data());
    glUniformMatrix4fv(m_LocProjection, 1, GL_FALSE, projection.Data());
    glUniform3f(m_LocSunDir, sunDir.x, sunDir.y, sunDir.z);
    glUniform1f(m_LocTimeOfDay, timeOfDay);

    glUniformMatrix4fv(m_LocLightSpaceMatrix, 1, GL_FALSE, lightSpaceMatrix.Data());
    glUniform3f(m_LocLightColor, lightColor.x, lightColor.y, lightColor.z);
    glUniform3f(m_LocViewPos, viewPos.x, viewPos.y, viewPos.z);

    glUniform1f(m_LocVolumetricRayIntensity, volumetricIntensity);
    glUniform1f(m_LocAtmosphericFogDensity, fogDensity);
    glUniform1f(m_LocMieG, mieG);
    glUniform1f(m_LocFogBaseHeight, fogBaseHeight);
    glUniform1f(m_LocFogHeightFalloff, fogHeightFalloff);
    glUniform3f(m_LocFogCustomTint, customFogTint.x, customFogTint.y, customFogTint.z);
    glUniform1f(m_LocUseCustomFogTint, useCustomFogTint ? 1.0f : 0.0f);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, shadowMap);
    glUniform1i(m_LocShadowMap, 0);

    glBindVertexArray(m_VAO);
    glDrawArrays(GL_TRIANGLES, 0, 36);

    glDepthMask(GL_TRUE); // Re-enable depth writes for 3D world
    glDepthFunc(GL_LESS);
}

Skybox::~Skybox() {
    if (m_VAO) glDeleteVertexArrays(1, &m_VAO);
    if (m_VBO) glDeleteBuffers(1, &m_VBO);
    if (m_ShaderProgram) glDeleteProgram(m_ShaderProgram);
}

} // namespace Hela
