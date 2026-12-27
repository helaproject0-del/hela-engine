#include "Skybox.h"
#include <GLFW/glfw3.h>
#include <iostream>
#include <cmath>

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
    // Keep z strictly inside far clip plane (< w) so far-plane clipping cannot drop sky triangles,
    // while keeping buffer depth = 0.99998 (>= 0.9999) for sky SSAO/SSR/flare masks.
    gl_Position = vec4(pos.x, pos.y, pos.w * 0.99996, pos.w);
}
)";

static const char* s_SkyFragmentShaderSource = R"(
#version 330 core
in vec3 WorldDir;
layout (location = 0) out vec4 FragColor;
layout (location = 1) out vec4 FragNormal;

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
uniform sampler2D uHDRIMap;
uniform int uHasHDRI;
uniform float uHDRIIntensity;
uniform float uHDRIRotation;

const float PI = 3.14159265359;

vec2 DirToEquirectUV(vec3 d, float rotRad) {
    float c = cos(rotRad);
    float s = sin(rotRad);
    vec3 rd = vec3(d.x * c - d.z * s, d.y, d.x * s + d.z * c);
    vec2 uv = vec2(atan(rd.z, rd.x) * 0.15915494 + 0.5,
                   asin(clamp(rd.y, -1.0, 1.0)) * 0.31830989 + 0.5);
    uv.y = 1.0 - uv.y;
    return uv;
}

// High quality pseudo-random hash for stars
float StarHash(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

// Smooth 2D Value Noise & FBM for UE5 Volumetric Cumulus & Cirrus Sky Clouds
float CloudNoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    float a = StarHash(i);
    float b = StarHash(i + vec2(1.0, 0.0));
    float c = StarHash(i + vec2(0.0, 1.0));
    float d = StarHash(i + vec2(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

float CloudFBM(vec2 p) {
    float v = 0.0;
    float a = 0.52;
    mat2 rot = mat2(0.80, -0.60, 0.60, 0.80);
    for (int i = 0; i < 4; ++i) {
        v += a * CloudNoise(p);
        p = rot * p * 2.04 + vec2(17.3, 9.2);
        a *= 0.48;
    }
    return v;
}

void main() {
    vec3 dir = normalize(WorldDir);
    float elevation = dir.y;

    vec3 sunDir = normalize(uSunDir);
    float sunDot = max(dot(dir, sunDir), 0.0);
    float sunHeight = sunDir.y;

    // Physically-Inspired Atmospheric Rayleigh & Mie Scattering Palettes
    vec3 dayZenith      = vec3(0.085, 0.28, 0.78);   // Crisp deep Rayleigh cerulean
    vec3 dayHorizon     = vec3(0.56, 0.76, 0.96);    // Bright sky-blue horizon haze

    vec3 goldenZenith   = vec3(0.075, 0.19, 0.48);   // Deep twilight sapphire (no muddy lavender!)
    vec3 goldenHorizon  = vec3(1.15, 0.56, 0.22);    // Luminous golden-amber sunset belt
    vec3 antiSunHorizon = vec3(0.28, 0.36, 0.54);    // Cool Belt of Venus opposite the sun

    vec3 nightZenith    = vec3(0.008, 0.012, 0.032); // Deep astronomical night
    vec3 nightHorizon   = vec3(0.025, 0.042, 0.085); // Midnight horizon

    // Smooth continuous solar elevation transitions
    float dayFactor    = smoothstep(-0.04, 0.34, sunHeight);
    float goldenFactor = clamp(1.0 - abs(sunHeight - 0.10) * 4.2, 0.0, 1.0) * smoothstep(-0.10, 0.02, sunHeight);
    float nightFactor  = smoothstep(0.02, -0.14, sunHeight);

    // Azimuth-dependent horizon: warm golden glow toward sun, cool steel-blue opposite sun
    vec2 dirHoriz = normalize(dir.xz + vec2(1e-5));
    vec2 sunHoriz = normalize(sunDir.xz + vec2(1e-5));
    float azimAlign = clamp(dot(dirHoriz, sunHoriz) * 0.5 + 0.5, 0.0, 1.0);
    vec3 activeGoldenHorizon = mix(antiSunHorizon, goldenHorizon, pow(azimAlign, 1.45));

    vec3 baseZenith = mix(nightZenith, dayZenith, dayFactor);
    baseZenith = mix(baseZenith, goldenZenith, goldenFactor * 0.80);

    vec3 baseHorizon = mix(nightHorizon, dayHorizon, dayFactor);
    baseHorizon = mix(baseHorizon, activeGoldenHorizon, goldenFactor * 0.92);

    // Physically curved Rayleigh altitude falloff (crisp horizon band -> deep dome zenith)
    float h = clamp(elevation, 0.0, 1.0);
    float hGrad = (h > 0.0001) ? pow(h, 0.48) : 0.0;
    vec3 skyColor = mix(baseHorizon, baseZenith, hGrad);

    // Physical Mie Forward-Scattering Solar Glow & Horizon Aerosol Belt
    float horizonBelt = exp(-abs(elevation) * 8.5);
    float mieWide = pow(max(sunDot, 0.0), 4.0);
    float mieTight = pow(max(sunDot, 0.0), 24.0);
    vec3 mieWarmTint = mix(vec3(1.0, 0.88, 0.72), vec3(1.15, 0.56, 0.20), goldenFactor);
    skyColor += mieWarmTint * (mieWide * 0.28 + mieTight * 0.55) * (1.0 - nightFactor) * (0.35 + horizonBelt * 0.85);
    skyColor += baseHorizon * horizonBelt * 0.22 * (1.0 - nightFactor);

    // Ground horizon reflection bounce
    if (elevation < 0.0) {
        vec3 seaMist = mix(baseHorizon * 0.72, vec3(0.08, 0.14, 0.24) * dayFactor + vec3(0.02, 0.03, 0.05), clamp(-elevation * 6.5, 0.0, 1.0));
        skyColor = seaMist;
    }

    // 1. Sun Disk & Solar Corona (Physically Calibrated HDR Luminance for Cinematic Bloom)
    if (sunHeight > -0.15) {
        float sunCorona = (sunDot > 0.0001) ? pow(sunDot, 160.0) * 1.8 : 0.0;
        float sunGlow = (sunDot > 0.0001) ? pow(sunDot, 32.0) * 0.45 * (goldenFactor * 0.75 + 0.25) : 0.0;
        float sunDisk = smoothstep(0.9993, 0.9997, sunDot) * 16.0;

        vec3 sunColor = mix(vec3(1.0, 0.44, 0.10), vec3(1.0, 0.95, 0.86), smoothstep(0.02, 0.36, sunHeight));
        skyColor += (sunDisk + sunCorona + sunGlow) * sunColor * smoothstep(-0.12, 0.02, sunHeight);
    }

    // 2. Moon Disk & Lunar Halo (Strictly Night / Deep Dusk)
    vec3 moonDir = -sunDir;
    float moonDot = max(dot(dir, moonDir), 0.0);
    if (sunHeight < 0.02) {
        float moonVis = smoothstep(0.02, -0.12, sunHeight);
        float moonDisk = smoothstep(0.9993, 0.9997, moonDot) * 2.4;
        float moonHalo = (moonDot > 0.0001) ? pow(moonDot, 180.0) * 0.40 : 0.0;
        vec3 moonColor = vec3(0.82, 0.90, 1.0);
        skyColor += (moonDisk + moonHalo) * moonColor * moonVis;
    }

    // 3. Astronomical Starfield (STRICTLY Night / Deep Twilight only — ZERO daytime/golden-hour stars!)
    if (sunHeight < -0.02 && elevation > 0.06) {
        vec2 starCoord = dir.xz / (elevation + 0.18) * 160.0;
        float starSeed = StarHash(floor(starCoord));
        if (starSeed > 0.985) {
            float twinkle = sin(uTimeOfDay * 5.0 + starSeed * 80.0) * 0.30 + 0.70;
            float starBrightness = pow(max((starSeed - 0.985) / 0.015, 0.0001), 2.8) * twinkle;
            float nightVisibility = smoothstep(-0.02, -0.16, sunHeight);
            skyColor += vec3(0.88, 0.93, 1.0) * (starBrightness * nightVisibility * 0.85);
        }
    }

    // 3b. Volumetric Cumulus & Cirrus Cloud Layer + Distant UE5 Aerial-Perspective Mountain Horizon
    if (uHasHDRI != 0) {
        vec2 hdriUV = DirToEquirectUV(dir, uHDRIRotation);
        vec3 hdriCol = texture(uHDRIMap, hdriUV).rgb * max(uHDRIIntensity, 0.0);
        // Clamp extreme solar HDR pixels gracefully so ACES & bloom stay cinematic without whiteout
        skyColor = min(max(hdriCol, vec3(0.0)), vec3(32.0));
        // Update baseHorizon from HDRI horizon band so horizon fog wash matches the HDRI seamlessly
        vec3 horizDir = normalize(vec3(dir.x, 0.03, dir.z) + vec3(1e-5, 0.0, 0.0));
        baseHorizon = min(textureLod(uHDRIMap, DirToEquirectUV(horizDir, uHDRIRotation), 5.0).rgb * max(uHDRIIntensity, 0.0), vec3(4.0));
    } else {
        if (elevation > 0.015) {
            vec2 cloudUV = dir.xz / (elevation + 0.20) * 1.38;
            vec2 windOffset = vec2(uTimeOfDay * 0.045, uTimeOfDay * 0.020);
            float macroShape = CloudFBM(cloudUV + windOffset);
            float billowDetail = CloudFBM(cloudUV * 2.75 - windOffset * 1.35);
            float wispyEdge = CloudFBM(cloudUV * 5.6 + windOffset * 2.1);
            float rawCloud = macroShape * 0.62 + billowDetail * 0.27 + wispyEdge * 0.11;
            float cloudDensity = smoothstep(0.41, 0.70, rawCloud);
            float horizonFade = smoothstep(0.022, 0.15, elevation);
            cloudDensity *= horizonFade;

            if (cloudDensity > 0.001) {
                vec3 activeCelestial = (sunHeight > -0.06) ? sunDir : moonDir;
                vec2 lightStep = activeCelestial.xz * 0.10;
                float s1 = CloudFBM(cloudUV + windOffset + lightStep);
                float s2 = CloudFBM(cloudUV + windOffset + lightStep * 2.4);
                float opticalDepth = clamp((s1 * 0.6 + s2 * 0.4 - 0.42) * 3.2, 0.0, 2.5);
                float beer = exp(-opticalDepth * 1.35);
                float powder = 1.0 - exp(-cloudDensity * 2.8);
                float litFactor = clamp(mix(beer, beer * (0.45 + 0.55 * powder), 0.68), 0.0, 1.0);

                float cosCelestial = max(dot(dir, activeCelestial), 0.0);
                float silverLining = pow(cosCelestial, 12.0) * exp(-opticalDepth * 0.8) * (1.0 - cloudDensity * 0.45) * 1.75;

                vec3 dayCloudTop      = vec3(1.10, 1.07, 1.03);
                vec3 dayCloudBottom   = vec3(0.36, 0.46, 0.64);
                vec3 goldenCloudTop   = vec3(1.35, 0.68, 0.30);
                vec3 goldenCloudBot   = vec3(0.16, 0.18, 0.28);
                vec3 nightCloudTop    = vec3(0.06, 0.09, 0.15);
                vec3 nightCloudBot    = vec3(0.015, 0.022, 0.042);

                vec3 cloudTop = mix(nightCloudTop, dayCloudTop, dayFactor);
                cloudTop = mix(cloudTop, goldenCloudTop, goldenFactor * 0.92);
                vec3 cloudBottom = mix(nightCloudBot, dayCloudBottom, dayFactor);
                cloudBottom = mix(cloudBottom, goldenCloudBot, goldenFactor * 0.85);

                vec3 cloudCol = mix(cloudBottom, cloudTop, litFactor);
                vec3 rimTint = mix(vec3(0.45, 0.62, 0.90) * 0.35, mix(vec3(1.25, 0.60, 0.22), vec3(1.05, 0.96, 0.86), dayFactor * (1.0 - goldenFactor)), 1.0 - nightFactor);
                cloudCol += rimTint * silverLining;

                cloudCol = mix(baseHorizon, cloudCol, smoothstep(0.022, 0.24, elevation));
                skyColor = mix(skyColor, cloudCol, cloudDensity * 0.85);
            }
        }

        // Distant Multi-Ridge Atmospheric Mountain Horizon (UE5 SkyAtmosphere Aerial Perspective)
        if (elevation > -0.06 && elevation < 0.085) {
            float az = atan(dir.z, dir.x);
            vec2 mUVFar = vec2(cos(az), sin(az)) * 2.6 + vec2(4.2, 8.7);
            vec2 mUVMid = vec2(cos(az), sin(az)) * 4.1 + vec2(13.5, 2.9);

            float farRaw = CloudFBM(mUVFar);
            float farRidge = (1.0 - abs(farRaw * 2.0 - 1.0));
            float farHeight = (pow(farRidge, 1.65) * 0.052 + farRaw * 0.018) - 0.006;

            float midRaw = CloudFBM(mUVMid);
            float midRidge = (1.0 - abs(midRaw * 2.0 - 1.0));
            float midHeight = (pow(midRidge, 1.85) * 0.036 + midRaw * 0.012) - 0.010;

            vec3 rockAlbedo = mix(vec3(0.02, 0.03, 0.06), vec3(0.14, 0.21, 0.34), dayFactor);
            vec3 sunRim = mieWarmTint * pow(max(sunDot, 0.0), 6.0) * 0.24 * (1.0 - nightFactor);

            // Far distant mountain range (88% Rayleigh/Mie atmospheric haze)
            float farMask = smoothstep(farHeight + 0.0022, farHeight - 0.0018, elevation) * smoothstep(-0.055, -0.012, elevation);
            vec3 farCol = mix(rockAlbedo, baseHorizon * 0.92 + sunRim, 0.86);
            skyColor = mix(skyColor, farCol, farMask * 0.92);

            // Closer coastal/valley foothill ridge (74% atmospheric haze for depth separation)
            float midMask = smoothstep(midHeight + 0.0018, midHeight - 0.0016, elevation) * smoothstep(-0.055, -0.012, elevation);
            vec3 midCol = mix(rockAlbedo * 0.78, baseHorizon * 0.80 + sunRim * 0.7, 0.72);
            skyColor = mix(skyColor, midCol, midMask * 0.95);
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

    FragColor = vec4(max(skyColor, vec3(0.0)), 1.0);
    FragNormal = vec4(0.5, 0.5, 1.0, 1.0);
}
)";

bool Skybox::Initialize() {
    if (glfwGetCurrentContext() == nullptr || glGenVertexArrays == nullptr || glCreateShader == nullptr) {
        return false;
    }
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

    GLint linkOk = 0;
    glGetProgramiv(m_ShaderProgram, GL_LINK_STATUS, &linkOk);
    if (!linkOk) {
        char log[1024];
        glGetProgramInfoLog(m_ShaderProgram, sizeof(log), nullptr, log);
        std::cerr << "[HELA SKY ERROR] SkyShaderProgram link failed:\n" << log << std::endl;
    }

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
    m_LocHDRIMap = glGetUniformLocation(m_ShaderProgram, "uHDRIMap");
    m_LocHasHDRI = glGetUniformLocation(m_ShaderProgram, "uHasHDRI");
    m_LocHDRIIntensity = glGetUniformLocation(m_ShaderProgram, "uHDRIIntensity");
    m_LocHDRIRotation = glGetUniformLocation(m_ShaderProgram, "uHDRIRotation");

    std::cout << "[HELA OK] Atmospheric Sky Dome, HDRI Equirectangular & Horizon God Rays Shader Initialized!" << std::endl;
    return true;
}

void Skybox::Render(const Mat4& view, const Mat4& projection, const Vec3& sunDir, float timeOfDay,
                    const Mat4& lightSpaceMatrix, unsigned int shadowMap, const Vec3& lightColor, const Vec3& viewPos,
                    float volumetricIntensity, float fogDensity, float mieG,
                    float fogBaseHeight, float fogHeightFalloff,
                    const Vec3& customFogTint, bool useCustomFogTint,
                    unsigned int hdriTexture, float hdriIntensity, float hdriRotationDeg) {
    if (m_ShaderProgram == 0 || m_VAO == 0 || glfwGetCurrentContext() == nullptr || glUseProgram == nullptr) {
        return;
    }
    // Strip camera translation so the sky dome stays at infinite distance
    Mat4 skyView = view.StripTranslation();

    const GLboolean wasCull = glIsEnabled(GL_CULL_FACE);
    const GLboolean wasBlend = glIsEnabled(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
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

    if (m_LocHasHDRI >= 0) glUniform1i(m_LocHasHDRI, hdriTexture != 0 ? 1 : 0);
    if (m_LocHDRIIntensity >= 0) glUniform1f(m_LocHDRIIntensity, hdriIntensity);
    if (m_LocHDRIRotation >= 0) glUniform1f(m_LocHDRIRotation, ToRadians(hdriRotationDeg));

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, shadowMap);
    glUniform1i(m_LocShadowMap, 0);

    if (m_LocHDRIMap >= 0) {
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, hdriTexture);
        glUniform1i(m_LocHDRIMap, 1);
    }

    glBindVertexArray(m_VAO);
    glDrawArrays(GL_TRIANGLES, 0, 36);
    glBindVertexArray(0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);

    glDepthMask(GL_TRUE); // Re-enable depth writes for 3D world
    glDepthFunc(GL_LESS);
    if (wasBlend) glEnable(GL_BLEND);
    if (wasCull) glEnable(GL_CULL_FACE);
}

Skybox::~Skybox() {
    if (glfwGetCurrentContext() == nullptr) return;
    if (m_VAO && glDeleteVertexArrays) glDeleteVertexArrays(1, &m_VAO);
    if (m_VBO && glDeleteBuffers) glDeleteBuffers(1, &m_VBO);
    if (m_ShaderProgram && glDeleteProgram) glDeleteProgram(m_ShaderProgram);
}

} // namespace Hela
