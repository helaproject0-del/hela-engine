#include "Water.h"
#include <GLFW/glfw3.h>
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
out vec4 ClipPos;
out mat3 TBN;
out float PlayerDist;
out float WaveCrest;

const float PI = 3.14159265359;

void main() {
    vec3 pos = aPos;

    // 1. Physical Gerstner Wave Harmonics
    // Long harbour swell (wavelength ~39 m), sampled cleanly by the 128x128 grid.
    float w1 = dot(vec2(0.707, 0.707), pos.xz) * 0.16 + uTime * 0.55;
    float waveY = sin(w1) * 0.200;
    pos.y += sin(w1) * 0.200;
    pos.x += cos(w1) * 0.055 * 0.707;
    pos.z += cos(w1) * 0.055 * 0.707;

    // Counter cross swell (wavelength ~17 m).
    float w2 = dot(vec2(-0.8, 0.6), pos.xz) * 0.37 - uTime * 0.78;
    waveY += sin(w2) * 0.085;
    pos.y += sin(w2) * 0.085;

    // Wind chop (wavelength ~7.7 m) - the small hard edges that catch the sky.
    float w3 = dot(vec2(0.3, -0.95), pos.xz) * 0.82 + uTime * 1.18;
    waveY += sin(w3) * 0.035;
    pos.y += sin(w3) * 0.035;
    WaveCrest = clamp(waveY * 1.65 + 0.5, 0.0, 1.0);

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

    ClipPos = uProjection * uView * vec4(FragPos, 1.0);
    gl_Position = ClipPos;
}
)";

static const char* s_WaterFS = R"(
#version 330 core
in vec3 FragPos;
in vec3 Normal;
in vec2 TexCoord;
in vec4 FragPosLightSpace;
in vec4 ClipPos;
in mat3 TBN;
in float PlayerDist;
in float WaveCrest;

layout (location = 0) out vec4 FragColor;
layout (location = 1) out vec4 FragNormal;

uniform sampler2D uWaveNormalMap;
uniform sampler2D uShadowMap;
uniform sampler2D uSceneDepth;
uniform sampler2D uSceneColor;
uniform int uHasSceneDepth;
uniform int uHasSceneColor;
uniform mat4 uInvViewProj;
uniform sampler2D uHDRIMap;
uniform int uHasHDRI;
uniform float uHDRIIntensity;
uniform float uHDRIRotation;
uniform sampler3D uLightProbeTex;
uniform int uHasLightProbes;
uniform vec3 uProbeBoundsMin;
uniform vec3 uProbeBoundsMax;

uniform vec3 uLightDir;
uniform vec3 uLightColor;
uniform vec3 uAmbientColor;
uniform vec3 uViewPos;
uniform float uTime;
uniform vec3 uShallowColor;
uniform vec3 uDeepColor;
uniform float uAtmosphericFogDensity;
uniform float uFogHeightFalloff;
uniform float uFogBaseHeight;
uniform vec3 uFogCustomTint;
uniform float uUseCustomFogTint;

const float PI = 3.14159265359;

vec2 WaterDirToEquirectUV(vec3 d, float rotRad) {
    float c = cos(rotRad);
    float s = sin(rotRad);
    vec3 rd = vec3(d.x * c - d.z * s, d.y, d.x * s + d.z * c);
    vec2 uv = vec2(atan(rd.z, rd.x) * 0.15915494 + 0.5,
                   asin(clamp(rd.y, -1.0, 1.0)) * 0.31830989 + 0.5);
    uv.y = 1.0 - uv.y;
    return uv;
}

void main() {
    vec3 V = normalize(uViewPos - FragPos);
    vec3 L = normalize(uLightDir);

    // 1. World-space Triple-Scrolling Micro-Wave Tangent Normal Map
    vec2 wuv = FragPos.xz;
    vec2 uv1 = wuv * 0.18 + vec2(0.014,  0.009) * uTime;
    vec2 uv2 = (mat2(0.80, -0.60, 0.60, 0.80) * wuv) * 0.34 + vec2(-0.010, 0.013) * uTime;
    vec2 uv3 = (mat2(0.60,  0.80,-0.80, 0.60) * wuv) * 0.62 + vec2(0.007, -0.016) * uTime;

    vec3 n1 = texture(uWaveNormalMap, uv1).rgb * 2.0 - 1.0;
    vec3 n2 = texture(uWaveNormalMap, uv2).rgb * 2.0 - 1.0;
    vec3 n3 = texture(uWaveNormalMap, uv3).rgb * 2.0 - 1.0;
    vec3 rawTangentNormal = normalize(n1 * 0.45 + n2 * 0.35 + n3 * 0.20);

    // 2. Depth-Aware Water Column Reconstruction (Feedback-Safe Copy Texture!)
    float waterDepth = 0.55;
    float shoreFoam = 0.0;
    float edgeFeather = 1.0;
    vec2 screenUV = clamp((ClipPos.xy / max(ClipPos.w, 0.0001)) * 0.5 + 0.5, vec2(0.001), vec2(0.999));

    if (uHasSceneDepth != 0) {
        float sceneD = texture(uSceneDepth, screenUV).r;
        if (sceneD < 0.9998) {
            vec4 ndc = vec4(screenUV * 2.0 - 1.0, sceneD * 2.0 - 1.0, 1.0);
            vec4 bedWp = uInvViewProj * ndc;
            if (abs(bedWp.w) > 0.0001) {
                vec3 bedPos = bedWp.xyz / bedWp.w;
                float signedDepth = FragPos.y - bedPos.y;
                // Discard dry pavement above the water plane (eliminates rectangular border artifacts!)
                if (signedDepth <= 0.0015) {
                    discard;
                }
                waterDepth = signedDepth;
            }
        }
    }

    // Physical depth-driven puddle vs deep-water behavior (shallow < 0.45m = glassy calm street rainwater; > 0.8m = lake/river waves!)
    float colorDarkFactor = 1.0 - smoothstep(0.08, 0.28, length(uShallowColor));
    float shallowBasinFactor = 1.0 - smoothstep(0.18, 0.75, waterDepth);
    float puddleFactor = clamp(max(colorDarkFactor, shallowBasinFactor * 0.88), 0.0, 1.0);

    if (uHasSceneDepth != 0) {
        float foamNoise = sin(wuv.x * 5.2 + wuv.y * 4.7 + uTime * 1.4) * 0.5 + 0.5;
        shoreFoam = (1.0 - smoothstep(0.010, 0.14, waterDepth)) * smoothstep(0.003, 0.026, waterDepth)
                  * (0.45 + 0.55 * foamNoise) * mix(0.24, 0.008, puddleFactor);
        edgeFeather = smoothstep(0.0015, mix(0.075, 0.055, puddleFactor), waterDepth);
    }

    vec3 tangentNormal = rawTangentNormal;
    tangentNormal.xy *= mix(0.14, 0.022, puddleFactor) * smoothstep(0.0, 0.08, waterDepth);
    tangentNormal = normalize(tangentNormal);
    vec3 N = normalize(TBN * tangentNormal);

    // 3. Sample Sheltered Sky Visibility from 3D LightProbeVolume (buildings cast dark reflection occlusion onto street water!)
    float skyVis = 1.0;
    vec3 probeBounce = vec3(0.0);
    if (uHasLightProbes != 0) {
        vec3 bSpan = max(uProbeBoundsMax - uProbeBoundsMin, vec3(0.001));
        vec3 probeUVW = (FragPos + vec3(0.0, 0.65, 0.0) - uProbeBoundsMin) / bSpan;
        if (probeUVW.x >= 0.0 && probeUVW.x <= 1.0 &&
            probeUVW.y >= 0.0 && probeUVW.y <= 1.0 &&
            probeUVW.z >= 0.0 && probeUVW.z <= 1.0) {
            vec4 ps = texture(uLightProbeTex, probeUVW);
            probeBounce = ps.rgb;
            skyVis = clamp(ps.a, 0.14, 1.0);
        }
    }

    // 4. Physical Schlick Fresnel (Water IOR = 1.333 -> F0 = 0.02, mirror reflection at grazing angles)
    float NoV = max(dot(N, V), 0.001);
    float F0 = 0.022;
    float fresnel = F0 + (1.0 - F0) * pow(clamp(1.0 - NoV, 0.0, 1.0), 5.0);

    // 5. True Underwater Refraction & Beer-Lambert Optical Absorption (Organic Normal-Map Caustics — Zero Grid Dots!)
    vec3 shallowColor = uShallowColor;
    vec3 deepColor    = uDeepColor;
    float depthAbsorb = clamp(1.0 - exp(-waterDepth * mix(2.0, 4.2, puddleFactor)), 0.0, 1.0);
    vec3 waterBodyColor = mix(shallowColor, deepColor, depthAbsorb);

    // Derive organic underwater light focusing directly from multi-layered wave normal convergence (zero periodic grid!)
    float waveFocus = clamp((n1.x + n2.y - n3.x) * 0.5 + 0.5, 0.0, 1.0);
    float caustic = pow(waveFocus, 4.0) * mix(0.05, 0.0, puddleFactor) * smoothstep(0.15, 0.85, waterDepth);

    // Shadow Map Occlusion
    vec3 projCoords = FragPosLightSpace.xyz / FragPosLightSpace.w * 0.5 + 0.5;
    float shadow = 0.0;
    if (projCoords.z <= 1.0 && projCoords.x >= 0.0 && projCoords.x <= 1.0 && projCoords.y >= 0.0 && projCoords.y <= 1.0) {
        float shadowDepth = texture(uShadowMap, projCoords.xy).r;
        shadow = (projCoords.z - 0.002 > shadowDepth) ? 0.82 : 0.0;
    }
    float directSunFactor = (1.0 - shadow);

    vec3 dryBedColor = vec3(0.03, 0.035, 0.04);
    vec3 underwaterColor;
    if (uHasSceneColor != 0) {
        vec2 refractOffset = tangentNormal.xy * clamp(waterDepth * mix(0.045, 0.014, puddleFactor), 0.0, 0.025);
        vec2 refractUV = clamp(screenUV + refractOffset, vec2(0.002), vec2(0.998));
        // Reject refraction samples that land on foreground objects above water
        if (uHasSceneDepth != 0) {
            float refD = texture(uSceneDepth, refractUV).r;
            vec4 refWp = uInvViewProj * vec4(refractUV * 2.0 - 1.0, refD * 2.0 - 1.0, 1.0);
            if (abs(refWp.w) > 0.0001 && (FragPos.y - refWp.y / refWp.w) <= 0.0) {
                refractUV = screenUV;
            }
        }
        dryBedColor = texture(uSceneColor, screenUV).rgb;
        vec3 refractedBed = texture(uSceneColor, refractUV).rgb;
        // Wet-darkened roadbed + Beer-Lambert murky turbidity absorption
        vec3 wetDarkenedBed = refractedBed * mix(0.72, 0.52, clamp(waterDepth * 12.0, 0.0, 1.0));
        vec3 extinction = mix(vec3(1.1, 0.55, 0.42), vec3(4.8, 4.4, 4.2), puddleFactor);
        vec3 transmittance = exp(-extinction * waterDepth);
        vec3 inScatter = waterBodyColor * (uAmbientColor * 0.75 + uLightColor * 0.12 * directSunFactor + probeBounce * 0.25);
        underwaterColor = wetDarkenedBed * transmittance + inScatter * (vec3(1.0) - transmittance)
                        + uLightColor * caustic * directSunFactor * transmittance;
    } else {
        underwaterColor = waterBodyColor * (uAmbientColor * 0.80 + uLightColor * caustic * directSunFactor);
    }

    // 6. Crisp Sun Specular Glint + HDRI Sky Reflection (Occluded by Buildings & Shadow so streets never glow neon blue!)
    vec3 H = normalize(V + L);
    float NdotH = max(dot(N, H), 0.0);
    float sunGlint = pow(NdotH, mix(320.0, 520.0, puddleFactor)) * mix(9.0, 12.0, puddleFactor);
    vec3 specularSun = uLightColor * (sunGlint * directSunFactor);

    vec3 refDir = reflect(-V, N);
    refDir.y = abs(refDir.y);
    float refSkyBlend = clamp(refDir.y * 0.92 + 0.08, 0.0, 1.0);
    vec3 horizonColor = mix(uAmbientColor * 0.45, uLightColor * 0.16, 0.25);
    vec3 zenithColor  = uAmbientColor * 0.55;
    vec3 skyReflection = mix(horizonColor, zenithColor, refSkyBlend);
    if (uHasHDRI != 0) {
        vec3 hdriRef = min(textureLod(uHDRIMap, WaterDirToEquirectUV(refDir, uHDRIRotation), mix(0.8, 0.25, puddleFactor)).rgb * max(uHDRIIntensity, 0.0), vec3(6.0));
        skyReflection = hdriRef * mix(0.62, 0.44, puddleFactor);
    }
    // Attenuate sky reflection inside urban canyons / shadows (SSR adds actual local building/car reflections on top!)
    float envOcclusion = mix(0.24, 1.0, skyVis) * mix(1.0, 0.58, shadow);
    skyReflection *= envOcclusion;

    float wakeFoam = shoreFoam;
    // Open-water whitecaps where the swell peaks, broken up by the scrolling normal map.
    float crestNoise = clamp(rawTangentNormal.x * 0.5 + rawTangentNormal.z * 0.5 + 0.55, 0.0, 1.0);
    float openCrest = smoothstep(0.66, 0.94, WaveCrest) * crestNoise
                    * smoothstep(0.28, 1.1, waterDepth) * (1.0 - puddleFactor);
    wakeFoam += openCrest * 0.34;
    if (PlayerDist < 0.65) {
        wakeFoam += pow(clamp(1.0 - PlayerDist / 0.65, 0.0, 1.0), 2.0) * mix(0.45, 0.12, puddleFactor);
    }

    // 7. Physical Dielectric Composite + Smooth Wet-Shoreline Feather
    vec3 reflectedLight = skyReflection + specularSun;
    vec3 waterSurfaceColor = mix(underwaterColor, reflectedLight, clamp(fresnel, 0.02, 0.92));
    waterSurfaceColor += vec3(0.82, 0.85, 0.88) * wakeFoam * (uAmbientColor + uLightColor * 0.25 * directSunFactor);

    // Matching Exponential Height Fog & HDRI Horizon Aerial Perspective
    float camDist = length(uViewPos - FragPos);
    float dayMask = clamp(dot(uAmbientColor, vec3(0.333)) * 8.0, 0.0, 1.0);
    float effectiveDist = max(camDist - 8.0, 0.0);
    float heightDensity = exp(-max(FragPos.y - uFogBaseHeight, 0.0) * max(uFogHeightFalloff, 0.08));
    float fogFactor = clamp(1.0 - exp(-effectiveDist * 0.0085 * heightDensity * uAtmosphericFogDensity), 0.0, clamp(0.28 + uAtmosphericFogDensity * 0.32, 0.0, 0.90));
    float cosSunView = max(dot(-V, L), 0.0);
    float sunScattering = clamp(pow(cosSunView, 8.0) * 0.65 + pow(cosSunView, 2.0) * 0.28, 0.0, 1.0);
    vec3 fogSunTone = mix(min(uLightColor, vec3(2.2)) * 0.62, vec3(0.95, 0.68, 0.40) * dayMask, 0.35);
    vec3 fogSkyTone = mix(uAmbientColor * 1.45, vec3(0.32, 0.44, 0.62) * dayMask, 0.38);
    if (uHasHDRI != 0) {
        vec3 horizDir = normalize(vec3(-V.x, 0.04, -V.z) + vec3(1e-5, 0.0, 0.0));
        vec3 hdriFog = min(textureLod(uHDRIMap, WaterDirToEquirectUV(horizDir, uHDRIRotation), 5.5).rgb * max(uHDRIIntensity, 0.0), vec3(2.5));
        fogSkyTone = mix(fogSkyTone, hdriFog * 0.72, 0.82);
    }
    vec3 finalFogColor = mix(mix(fogSkyTone, fogSunTone, sunScattering * (uHasHDRI != 0 ? 0.45 : 1.0)), uFogCustomTint, clamp(uUseCustomFogTint, 0.0, 1.0));
    waterSurfaceColor = mix(waterSurfaceColor, finalFogColor, fogFactor);

    if (uHasSceneColor != 0) {
        // Opaque refractive path: blend seamlessly into dry roadbed at shoreline, write true water depth & glossy normal for SSR!
        vec3 finalColor = mix(dryBedColor, waterSurfaceColor, edgeFeather);
        FragColor = vec4(finalColor, 1.0);
        float outRough = mix(0.65, mix(0.06, 0.03, puddleFactor), edgeFeather);
        FragNormal = vec4(normalize(mix(vec3(0.0, 1.0, 0.0), N, edgeFeather)) * 0.5 + 0.5, outRough);
    } else {
        float baseAlpha = mix(0.78, 0.22, puddleFactor) * mix(0.32, 1.0, depthAbsorb);
        float alpha = clamp((baseAlpha + fresnel * mix(0.16, 0.72, puddleFactor) + wakeFoam * 0.18) * edgeFeather, 0.0, 0.95);
        FragColor = vec4(waterSurfaceColor, alpha);
        FragNormal = vec4(N * 0.5 + 0.5, mix(0.06, 0.03, puddleFactor));
    }
}
)";

WaterSystem::~WaterSystem() {
    if (glfwGetCurrentContext() == nullptr) return;
    if (m_VAO != 0 && glDeleteVertexArrays) glDeleteVertexArrays(1, &m_VAO);
    if (m_VBO != 0 && glDeleteBuffers) glDeleteBuffers(1, &m_VBO);
    if (m_EBO != 0 && glDeleteBuffers) glDeleteBuffers(1, &m_EBO);
    if (m_ShaderProgram != 0 && glDeleteProgram) glDeleteProgram(m_ShaderProgram);
}

void WaterSystem::BuildWaterGrid(int resolutionX, int resolutionZ) {
    if (m_VAO != 0) {
        glDeleteVertexArrays(1, &m_VAO);
        m_VAO = 0;
    }
    if (m_VBO != 0) {
        glDeleteBuffers(1, &m_VBO);
        m_VBO = 0;
    }
    if (m_EBO != 0) {
        glDeleteBuffers(1, &m_EBO);
        m_EBO = 0;
    }

    std::vector<WaterVertex> vertices;
    std::vector<unsigned int> indices;

    float halfW = m_Size.x * 0.5f;
    float halfL = m_Size.y * 0.5f;
    float uvTileX = m_Size.x * 0.46875f;
    float uvTileZ = m_Size.y * 0.50f;

    for (int z = 0; z <= resolutionZ; ++z) {
        float fz = static_cast<float>(z) / resolutionZ;
        float posZ = -halfL + fz * m_Size.y;

        for (int x = 0; x <= resolutionX; ++x) {
            float fx = static_cast<float>(x) / resolutionX;
            float posX = -halfW + fx * m_Size.x;

            WaterVertex v;
            v.Position = Vec3(posX, 0.0f, posZ);
            v.Normal = Vec3(0.0f, 1.0f, 0.0f);
            v.TexCoord = Vec2(fx * uvTileX, fz * uvTileZ); // Consistent per-meter wave & caustic tiling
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

    m_Vertices = std::move(vertices);
    m_Indices = std::move(indices);
    m_IndexCount = static_cast<int>(m_Indices.size());
    ++m_MeshVersion;

    if (glGenVertexArrays != nullptr) {
        glGenVertexArrays(1, &m_VAO);
        glGenBuffers(1, &m_VBO);
        glGenBuffers(1, &m_EBO);

        glBindVertexArray(m_VAO);

        glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
        glBufferData(GL_ARRAY_BUFFER, m_Vertices.size() * sizeof(WaterVertex), m_Vertices.data(), GL_STATIC_DRAW);

        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_EBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, m_Indices.size() * sizeof(unsigned int), m_Indices.data(), GL_STATIC_DRAW);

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
}

void WaterSystem::GenerateWaveNormalTexture(int size) {
    std::vector<float> heightBuffer(size * size);
    std::vector<float> roughnessBuffer(size * size, 0.04f);

    const float PI = 3.14159265359f;

    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            float fx = static_cast<float>(x) / size;
            float fy = static_cast<float>(y) / size;

            // Smooth toroidal multi-angle organic capillary ripples (soft amplitude, zero geometric grid)
            float p = fx * 2.0f * PI;
            float q = fy * 2.0f * PI;
            float warpX = 0.18f * std::sin(p * 1.0f + q * 2.0f);
            float warpY = 0.18f * std::cos(p * 2.0f - q * 1.0f);
            float wp = p + warpX;
            float wq = q + warpY;
            float h = 0.28f * std::sin(wp * 2.0f + wq * 1.0f)
                    + 0.22f * std::cos(wp * 1.0f - wq * 3.0f + 0.7f)
                    + 0.18f * std::sin(wp * 3.0f + wq * 2.0f + 1.9f)
                    + 0.14f * std::cos(wp * 4.0f - wq * 1.0f + 2.5f)
                    + 0.10f * std::sin(wp * 2.0f - wq * 5.0f + 1.1f)
                    + 0.08f * std::cos(wp * 5.0f + wq * 3.0f + 0.4f);

            heightBuffer[y * size + x] = h * 0.5f + 0.5f;
        }
    }

    m_WaveNormalMap = Texture2D::CreateNormalAndRoughness(size, size, heightBuffer.data(), roughnessBuffer.data(), 0.95f);
}

bool WaterSystem::Initialize() {
    GenerateWaveNormalTexture(256);
    BuildWaterGrid(128, 128);

    if (glCreateShader == nullptr) {
        return true;
    }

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
    m_LocShallowColor     = glGetUniformLocation(m_ShaderProgram, "uShallowColor");
    m_LocDeepColor        = glGetUniformLocation(m_ShaderProgram, "uDeepColor");
    m_LocSceneDepth       = glGetUniformLocation(m_ShaderProgram, "uSceneDepth");
    m_LocSceneColor       = glGetUniformLocation(m_ShaderProgram, "uSceneColor");
    m_LocHasSceneDepth    = glGetUniformLocation(m_ShaderProgram, "uHasSceneDepth");
    m_LocHasSceneColor    = glGetUniformLocation(m_ShaderProgram, "uHasSceneColor");
    m_LocInvViewProj      = glGetUniformLocation(m_ShaderProgram, "uInvViewProj");
    m_LocHDRIMap          = glGetUniformLocation(m_ShaderProgram, "uHDRIMap");
    m_LocHasHDRI          = glGetUniformLocation(m_ShaderProgram, "uHasHDRI");
    m_LocHDRIIntensity    = glGetUniformLocation(m_ShaderProgram, "uHDRIIntensity");
    m_LocHDRIRotation     = glGetUniformLocation(m_ShaderProgram, "uHDRIRotation");
    m_LocLightProbeTex    = glGetUniformLocation(m_ShaderProgram, "uLightProbeTex");
    m_LocHasLightProbes   = glGetUniformLocation(m_ShaderProgram, "uHasLightProbes");
    m_LocProbeBoundsMin   = glGetUniformLocation(m_ShaderProgram, "uProbeBoundsMin");
    m_LocProbeBoundsMax   = glGetUniformLocation(m_ShaderProgram, "uProbeBoundsMax");
    m_LocFogDensity       = glGetUniformLocation(m_ShaderProgram, "uAtmosphericFogDensity");
    m_LocFogHeightFalloff = glGetUniformLocation(m_ShaderProgram, "uFogHeightFalloff");
    m_LocFogBaseHeight    = glGetUniformLocation(m_ShaderProgram, "uFogBaseHeight");
    m_LocFogCustomTint    = glGetUniformLocation(m_ShaderProgram, "uFogCustomTint");
    m_LocUseCustomFogTint = glGetUniformLocation(m_ShaderProgram, "uUseCustomFogTint");

    std::cout << "[HELA OK] WaterSystem initialized (128x128 Gerstner Grid, Whitecaps, Caustics & Physical Waves)!" << std::endl;
    return true;
}

void WaterSystem::SetSize(const Vec2& size) {
    Vec2 clamped{std::max(size.x, 1.0f), std::max(size.y, 1.0f)};
    if (std::abs(clamped.x - m_Size.x) < 1e-3f && std::abs(clamped.y - m_Size.y) < 1e-3f) {
        return;
    }
    m_Size = clamped;
    int res = (std::max(m_Size.x, m_Size.y) > 20.0f) ? 64 : 48;
    BuildWaterGrid(res, res);
}

void WaterSystem::Update(float deltaTime) {
    m_Time += deltaTime;
}

void WaterSystem::Render(const Camera3D& camera, const Mat4& view, const Mat4& projection,
                         const Mat4& lightSpaceMatrix, unsigned int shadowMap,
                         const Vec3& lightDir, const Vec3& lightColor, const Vec3& ambientColor) {
    if (!m_Enabled || !m_ShaderProgram || m_VAO == 0 || m_IndexCount == 0) return;

    const bool useRefractiveOpaque = (m_SceneColorTex != 0 && m_SceneDepthTex != 0);
    glDisable(GL_CULL_FACE);
    if (useRefractiveOpaque) {
        // Refractive path already blends underwater roadbed from m_SceneColorTex and discards above-water pixels:
        // writing opaque color, glossy water normal, and true water depth enables real-time SSR reflections!
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
    } else {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
    }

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
    if (m_LocShallowColor >= 0) {
        glUniform3f(m_LocShallowColor, m_ShallowColor.x, m_ShallowColor.y, m_ShallowColor.z);
    }
    if (m_LocDeepColor >= 0) {
        glUniform3f(m_LocDeepColor, m_DeepColor.x, m_DeepColor.y, m_DeepColor.z);
    }

    // Bind wave normal texture to Unit 0
    if (m_WaveNormalMap) {
        m_WaveNormalMap->Bind(0);
        glUniform1i(m_LocWaveNormalMap, 0);
    }

    // Bind shadow map to Unit 1
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, shadowMap);
    glUniform1i(m_LocShadowMap, 1);

    // Bind feedback-safe scene depth (Unit 2), HDRI reflection map (Unit 3), scene color copy (Unit 4), & LightProbe 3D (Unit 5)
    if (m_LocHasSceneDepth >= 0) glUniform1i(m_LocHasSceneDepth, m_SceneDepthTex != 0 ? 1 : 0);
    if (m_LocHasSceneColor >= 0) glUniform1i(m_LocHasSceneColor, m_SceneColorTex != 0 ? 1 : 0);
    if (m_LocInvViewProj >= 0) glUniformMatrix4fv(m_LocInvViewProj, 1, GL_FALSE, m_InvViewProj.Data());
    if (m_LocSceneDepth >= 0) {
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, m_SceneDepthTex);
        glUniform1i(m_LocSceneDepth, 2);
    }
    if (m_LocHasHDRI >= 0) glUniform1i(m_LocHasHDRI, m_HDRITex != 0 ? 1 : 0);
    if (m_LocHDRIIntensity >= 0) glUniform1f(m_LocHDRIIntensity, m_HDRIIntensity);
    if (m_LocHDRIRotation >= 0) glUniform1f(m_LocHDRIRotation, ToRadians(m_HDRIRotationDeg));
    if (m_LocHDRIMap >= 0) {
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, m_HDRITex);
        glUniform1i(m_LocHDRIMap, 3);
    }
    if (m_LocSceneColor >= 0) {
        glActiveTexture(GL_TEXTURE4);
        glBindTexture(GL_TEXTURE_2D, m_SceneColorTex);
        glUniform1i(m_LocSceneColor, 4);
    }
    if (m_LocHasLightProbes >= 0) glUniform1i(m_LocHasLightProbes, m_LightProbeTex3D != 0 ? 1 : 0);
    if (m_LocProbeBoundsMin >= 0) glUniform3f(m_LocProbeBoundsMin, m_ProbeBoundsMin.x, m_ProbeBoundsMin.y, m_ProbeBoundsMin.z);
    if (m_LocProbeBoundsMax >= 0) glUniform3f(m_LocProbeBoundsMax, m_ProbeBoundsMax.x, m_ProbeBoundsMax.y, m_ProbeBoundsMax.z);
    if (m_LocLightProbeTex >= 0) {
        glActiveTexture(GL_TEXTURE5);
        glBindTexture(GL_TEXTURE_3D, m_LightProbeTex3D);
        glUniform1i(m_LocLightProbeTex, 5);
    }
    if (m_LocFogDensity >= 0) glUniform1f(m_LocFogDensity, m_FogDensity);
    if (m_LocFogHeightFalloff >= 0) glUniform1f(m_LocFogHeightFalloff, m_FogHeightFalloff);
    if (m_LocFogBaseHeight >= 0) glUniform1f(m_LocFogBaseHeight, m_FogBaseHeight);
    if (m_LocFogCustomTint >= 0) glUniform3f(m_LocFogCustomTint, m_FogCustomTint.x, m_FogCustomTint.y, m_FogCustomTint.z);
    if (m_LocUseCustomFogTint >= 0) glUniform1f(m_LocUseCustomFogTint, m_UseCustomFogTint ? 1.0f : 0.0f);

    glBindVertexArray(m_VAO);
    glDrawElements(GL_TRIANGLES, m_IndexCount, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);

    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_3D, 0);
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);

    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

} // namespace Hela
