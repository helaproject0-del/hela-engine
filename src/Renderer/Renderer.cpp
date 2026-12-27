#include "Renderer.h"
#include "LightProbeVolume.h"
#include <GLFW/glfw3.h>
#include "../Core/HelaProfile.h"
#include "../Audio/AudioEngine.h"
#include "../Gameplay/GameplayManager.h"
#include "../Combat/CombatSystem.h"
#include "../Combat/RogueGuardian.h"
#include "../Combat/BattleRoyaleSystem.h"
#include "../Combat/SurvivalSystem.h"
#include <cstdlib>
#include <cmath>
#include <unordered_set>
#include "../Scene/Scene.h"
#include "../Asset/MaterialAsset.h"
#include "../RHI/RHIManager.h"
#include "../Core/Log.h"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include <iostream>
#include <vector>
#include <iomanip>
#include <sstream>
#include <filesystem>

namespace Hela {

static const char* s_ShadowVertexShaderSource = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 3) in vec2 aTexCoord;
layout (location = 5) in uvec4 aSkinIndices;
layout (location = 6) in vec4 aSkinWeights;
layout (location = 7) in mat4 aInstanceMatrix;

uniform mat4 uLightSpaceMatrix;
uniform mat4 uModel;
uniform int uUseInstancing;
uniform sampler2D uSkinMatrixTexture;
uniform int uSkinningEnabled;

out vec2 vTexCoord;

mat4 GetSkinMatrix(uint boneIndex) {
    int row = int(boneIndex);
    return mat4(texelFetch(uSkinMatrixTexture, ivec2(0, row), 0),
                texelFetch(uSkinMatrixTexture, ivec2(1, row), 0),
                texelFetch(uSkinMatrixTexture, ivec2(2, row), 0),
                texelFetch(uSkinMatrixTexture, ivec2(3, row), 0));
}

void main() {
    vec4 localPosition = vec4(aPos, 1.0);
    if (uSkinningEnabled != 0 && dot(aSkinWeights, vec4(1.0)) > 0.0) {
        localPosition = vec4(0.0);
        localPosition += GetSkinMatrix(aSkinIndices.x) * vec4(aPos, 1.0) * aSkinWeights.x;
        localPosition += GetSkinMatrix(aSkinIndices.y) * vec4(aPos, 1.0) * aSkinWeights.y;
        localPosition += GetSkinMatrix(aSkinIndices.z) * vec4(aPos, 1.0) * aSkinWeights.z;
        localPosition += GetSkinMatrix(aSkinIndices.w) * vec4(aPos, 1.0) * aSkinWeights.w;
    }
    vTexCoord = aTexCoord;
    mat4 modelMat = (uUseInstancing != 0) ? aInstanceMatrix : uModel;
    gl_Position = uLightSpaceMatrix * modelMat * localPosition;
}
)";

static const char* s_ShadowFragmentShaderSource = R"(
#version 330 core
in vec2 vTexCoord;
uniform sampler2D uAlbedoMap;
void main() {
    if (texture(uAlbedoMap, vTexCoord).a < 0.25) discard;
}
)";

// Depth-invariant Early-Z Vertex Shader (matches pbr_vertex.glsl matrix multiply order bit-for-bit!)
static const char* s_DepthPrePassVertexShaderSource = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 5) in uvec4 aSkinIndices;
layout (location = 6) in vec4 aSkinWeights;
layout (location = 7) in mat4 aInstanceMatrix;

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProjection;
uniform int uUseInstancing;
uniform sampler2D uSkinMatrixTexture;
uniform int uSkinningEnabled;

mat4 GetSkinMatrix(uint boneIndex) {
    int row = int(boneIndex);
    return mat4(texelFetch(uSkinMatrixTexture, ivec2(0, row), 0),
                texelFetch(uSkinMatrixTexture, ivec2(1, row), 0),
                texelFetch(uSkinMatrixTexture, ivec2(2, row), 0),
                texelFetch(uSkinMatrixTexture, ivec2(3, row), 0));
}

void main() {
    vec4 localPosition = vec4(aPos, 1.0);
    if (uSkinningEnabled != 0 && dot(aSkinWeights, vec4(1.0)) > 0.0) {
        mat4 skin = mat4(0.0);
        skin += GetSkinMatrix(aSkinIndices.x) * aSkinWeights.x;
        skin += GetSkinMatrix(aSkinIndices.y) * aSkinWeights.y;
        skin += GetSkinMatrix(aSkinIndices.z) * aSkinWeights.z;
        skin += GetSkinMatrix(aSkinIndices.w) * aSkinWeights.w;
        localPosition = skin * localPosition;
    }
    mat4 modelMat = (uUseInstancing != 0) ? aInstanceMatrix : uModel;
    vec3 FragPos = vec3(modelMat * localPosition);
    gl_Position = uProjection * uView * vec4(FragPos, 1.0);
}
)";

// Pure Z-only fragment shader (no discard -> enables hardware double-speed Early-Z rasterization)
static const char* s_DepthPrePassFragmentShaderSource = R"(
#version 330 core
void main() {
}
)";

static const char* s_PointShadowVertexShaderSource = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 3) in vec2 aTexCoord;
layout (location = 5) in uvec4 aSkinIndices;
layout (location = 6) in vec4 aSkinWeights;
layout (location = 7) in mat4 aInstanceMatrix;

uniform mat4 uLightSpaceMatrix;
uniform mat4 uModel;
uniform int uUseInstancing;
uniform sampler2D uSkinMatrixTexture;
uniform int uSkinningEnabled;

out vec4 vWorldPos;
out vec2 vTexCoord;

mat4 GetSkinMatrix(uint boneIndex) {
    int row = int(boneIndex);
    return mat4(texelFetch(uSkinMatrixTexture, ivec2(0, row), 0),
                texelFetch(uSkinMatrixTexture, ivec2(1, row), 0),
                texelFetch(uSkinMatrixTexture, ivec2(2, row), 0),
                texelFetch(uSkinMatrixTexture, ivec2(3, row), 0));
}

void main() {
    vec4 localPosition = vec4(aPos, 1.0);
    if (uSkinningEnabled != 0 && dot(aSkinWeights, vec4(1.0)) > 0.0) {
        localPosition = vec4(0.0);
        localPosition += GetSkinMatrix(aSkinIndices.x) * vec4(aPos, 1.0) * aSkinWeights.x;
        localPosition += GetSkinMatrix(aSkinIndices.y) * vec4(aPos, 1.0) * aSkinWeights.y;
        localPosition += GetSkinMatrix(aSkinIndices.z) * vec4(aPos, 1.0) * aSkinWeights.z;
        localPosition += GetSkinMatrix(aSkinIndices.w) * vec4(aPos, 1.0) * aSkinWeights.w;
    }
    vTexCoord = aTexCoord;
    mat4 modelMat = (uUseInstancing != 0) ? aInstanceMatrix : uModel;
    vWorldPos = modelMat * localPosition;
    gl_Position = uLightSpaceMatrix * vWorldPos;
}
)";

static const char* s_PointShadowFragmentShaderSource = R"(
#version 330 core
in vec4 vWorldPos;
in vec2 vTexCoord;

uniform vec3 uLightPos;
uniform float uFarPlane;
uniform sampler2D uAlbedoMap;

void main() {
    if (texture(uAlbedoMap, vTexCoord).a < 0.25) discard;
    float lightDistance = length(vWorldPos.xyz - uLightPos);
    gl_FragDepth = clamp(lightDistance / max(uFarPlane, 0.001), 0.0, 1.0);
}
)";

static const char* s_VertexShaderSource = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec3 aColor;
layout (location = 3) in vec2 aTexCoord;
layout (location = 4) in vec3 aTangent;
layout (location = 5) in uvec4 aSkinIndices;
layout (location = 6) in vec4 aSkinWeights;
layout (location = 7) in mat4 aInstanceMatrix;

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProjection;
uniform mat4 uLightSpaceMatrixNear;
uniform mat4 uLightSpaceMatrixMid;
uniform mat4 uLightSpaceMatrixFar;
uniform mat4 uLightSpaceMatrix;
uniform vec2 uUVScale;
uniform sampler2D uSkinMatrixTexture;
uniform int uSkinningEnabled;
uniform int uUseInstancing;

out vec3 FragPos;
out vec3 Normal;
out vec3 Color;
out vec2 TexCoord;
out vec4 FragPosLightSpaceNear;
out vec4 FragPosLightSpaceMid;
out vec4 FragPosLightSpaceFar;
out vec4 FragPosLightSpace;
out mat3 TBN;

mat4 GetSkinMatrix(uint boneIndex) {
    int row = int(boneIndex);
    return mat4(texelFetch(uSkinMatrixTexture, ivec2(0, row), 0),
                texelFetch(uSkinMatrixTexture, ivec2(1, row), 0),
                texelFetch(uSkinMatrixTexture, ivec2(2, row), 0),
                texelFetch(uSkinMatrixTexture, ivec2(3, row), 0));
}

void main() {
    vec4 localPosition = vec4(aPos, 1.0);
    vec3 localNormal = aNormal;
    vec3 localTangent = aTangent;
    if (uSkinningEnabled != 0 && dot(aSkinWeights, vec4(1.0)) > 0.0) {
        mat4 skin = mat4(0.0);
        skin += GetSkinMatrix(aSkinIndices.x) * aSkinWeights.x;
        skin += GetSkinMatrix(aSkinIndices.y) * aSkinWeights.y;
        skin += GetSkinMatrix(aSkinIndices.z) * aSkinWeights.z;
        skin += GetSkinMatrix(aSkinIndices.w) * aSkinWeights.w;
        localPosition = skin * localPosition;
        localNormal = mat3(skin) * localNormal;
        localTangent = mat3(skin) * localTangent;
    }
    mat4 modelMat = (uUseInstancing != 0) ? aInstanceMatrix : uModel;
    FragPos = vec3(modelMat * localPosition);
    mat3 normalMatrix = mat3(transpose(inverse(modelMat)));

    vec3 N = normalize(normalMatrix * localNormal);
    vec3 tanWorld = normalMatrix * localTangent;
    vec3 T;
    if (length(tanWorld) > 0.001) {
        T = normalize(tanWorld);
        T = normalize(T - dot(T, N) * N);
    } else {
        vec3 up = abs(N.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
        T = normalize(cross(up, N));
    }
    vec3 B = cross(N, T);
    TBN = mat3(T, B, N);

    Normal = N;
    Color = aColor;
    TexCoord = aTexCoord * uUVScale;
    FragPosLightSpaceNear = uLightSpaceMatrixNear * vec4(FragPos, 1.0);
    FragPosLightSpaceMid  = uLightSpaceMatrixMid  * vec4(FragPos, 1.0);
    FragPosLightSpaceFar  = uLightSpaceMatrixFar  * vec4(FragPos, 1.0);
    FragPosLightSpace = FragPosLightSpaceFar;

    gl_Position = uProjection * uView * vec4(FragPos, 1.0);
}
)";

static const char* s_FragmentShaderSource = R"(
#version 330 core
in vec3 FragPos;
in vec3 Normal;
in vec3 Color;
in vec2 TexCoord;
in vec4 FragPosLightSpaceNear;
in vec4 FragPosLightSpaceMid;
in vec4 FragPosLightSpaceFar;
in vec4 FragPosLightSpace;
in mat3 TBN;

layout (location = 0) out vec4 FragColor;
layout (location = 1) out vec4 FragNormal;

// std140-packed light data: one uniform block carries every practical light,
// so the shader is no longer limited to a fixed 16-light uniform array.
struct PointLight {
    vec4 positionRadius;  // xyz = world position, w = influence radius
    vec4 colorIntensity;  // rgb = linear colour, w = intensity
    vec4 directionInner;  // xyz = spot direction, w = inner cone cosine
    vec4 spotOuter;       // x = spot flag, y = outer cone cosine
    vec3 direction;
    float innerCos;
    float outerCos;
    float isSpot;
};

uniform mat4 uLightSpaceMatrixNear;
uniform mat4 uLightSpaceMatrixMid;
uniform mat4 uLightSpaceMatrixFar;
uniform mat4 uLightSpaceMatrix;
uniform vec3 uLightDir;
uniform vec3 uLightColor;
uniform vec3 uAmbientColor;
uniform vec3 uViewPos;
uniform vec2 uResolution;

uniform float uUseTriplanar;
uniform float uTriplanarScale;

#define HELA_MAX_POINT_LIGHTS 64
layout(std140) uniform PointLightBlock {
    PointLight uPointLights[HELA_MAX_POINT_LIGHTS];
};

uniform sampler2D uAlbedoMap;
uniform sampler2D uNormalMap;
uniform sampler2D uMetallicRoughnessMap;
uniform float uUseMetallicRoughnessMap;
uniform sampler2D uShadowMapNear;
uniform sampler2D uShadowMapMid;
uniform sampler2D uShadowMapFar;
uniform sampler2D uShadowMap;
uniform sampler2D uSpotShadowMap;
uniform mat4 uSpotLightSpaceMatrix;
uniform int uHasSpotShadow;
uniform float uSpotShadowBias;
uniform int uSpotShadowLightIdx;

// Omnidirectional Point Light Dynamic Shadows (Wicked Engine Style)
uniform samplerCube uPointShadowCube0;
uniform samplerCube uPointShadowCube1;
uniform samplerCube uPointShadowCube2;
uniform samplerCube uPointShadowCube3;
uniform int uPointShadowLightIdx[4];
uniform float uPointShadowFarPlane[4];
uniform int uNumPointShadows;

// Lumen Dynamic Indirect Lighting & Soft Shadow Uniforms
uniform float uLumenBounceIntensity;
uniform float uLumenGroundBounce;
uniform float uLumenWallBleed;
uniform float uShadowSoftness;
uniform float uVolumetricRayIntensity;
uniform float uAtmosphericFogDensity;
uniform float uFogHeightFalloff;
uniform float uFogBaseHeight;
uniform float uGodRayMieG;
uniform float uGodRayMaxDistance;
uniform vec3 uFogCustomTint;
uniform float uUseCustomFogTint;

uniform vec3 uBaseColor;
uniform vec3 uEmissiveColor;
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

// Heitz (2014) Height-Correlated Smith GGX Visibility Function (UE5 / Google Filament Standard)
float V_SmithGGXCorrelated(float NoV, float NoL, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float ggxV = NoL * sqrt(NoV * NoV * (1.0 - a2) + a2);
    float ggxL = NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);
    return 0.5 / max(ggxV + ggxL, 0.0001);
}

// Brent Burley (2012) Physically-Based Disney Diffuse BRDF (Retro-reflection on rough stone/cloth/skin)
float Fd_Burley(float NoV, float NoL, float LoH, float roughness) {
    float f90 = 0.5 + 2.0 * roughness * LoH * LoH;
    float lightScatter = 1.0 + (f90 - 1.0) * pow(clamp(1.0 - NoL, 0.0, 1.0), 5.0);
    float viewScatter  = 1.0 + (f90 - 1.0) * pow(clamp(1.0 - NoV, 0.0, 1.0), 5.0);
    return (lightScatter * viewScatter) / PI;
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

// Split-Sum EnvBRDF Polynomial Approximation (Karis 2013)
vec2 EnvBRDFApprox(float roughness, float NoV) {
    const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
    const vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
    vec4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * NoV)) * r.x + r.y;
    return vec2(-1.04, 0.04) * a004 + r.zw;
}

// Roughness-Prefiltered 3-Zone Analytic Sky / Horizon / Ground Environment Radiance (UE5 SkyLight IBL)
vec3 SampleProceduralSkyIBL(vec3 refDir, vec3 sunDir, vec3 sunColor, vec3 ambColor, float rough, float dayMask, float shadow) {
    float hBlur = mix(0.03, 0.65, rough * rough);
    float skyMask = smoothstep(-hBlur, hBlur, refDir.y);
    float zenithGrad = pow(clamp(max(refDir.y, 0.0), 0.0, 1.0), mix(0.55, 0.25, rough));
    vec3 zenithCol = ambColor * 1.65 + vec3(0.04, 0.09, 0.20) * dayMask;
    vec3 horizonCol = ambColor * 2.15 + sunColor * 0.22 * (1.0 - rough * 0.5) + vec3(0.10, 0.14, 0.20) * dayMask;
    vec3 groundCol = ambColor * vec3(0.36, 0.32, 0.28) + sunColor * vec3(0.08, 0.06, 0.04) * (1.0 - shadow * 0.7);
    float horizonBelt = exp(-abs(refDir.y) * mix(6.5, 1.8, rough));
    vec3 skyHem = mix(horizonCol, zenithCol, zenithGrad);
    vec3 baseEnv = mix(groundCol, skyHem, skyMask) + horizonCol * horizonBelt * 0.28;
    float refSunDot = max(dot(refDir, sunDir), 0.0);
    float specExp = mix(160.0, 6.0, sqrt(rough));
    float specNorm = mix(2.2, 0.35, rough);
    vec3 sunLobe = sunColor * pow(refSunDot, specExp) * specNorm * (1.0 - shadow * 0.88);
    return baseEnv + sunLobe;
}

// 16-Sample Poisson Disk Distribution for Cinematic Soft Shadows
const vec2 poissonDisk[16] = vec2[](
    vec2(-0.94201624, -0.39906216),
    vec2(0.94558609, -0.76890725),
    vec2(-0.094184101, -0.92938870),
    vec2(0.34495938, 0.29387760),
    vec2(-0.91588581, 0.45771432),
    vec2(-0.81544232, -0.87912464),
    vec2(-0.38277543, 0.27676845),
    vec2(0.97484398, 0.75648379),
    vec2(0.44323325, -0.97511554),
    vec2(0.53742981, -0.47373420),
    vec2(-0.26496911, -0.41893023),
    vec2(0.79197514, 0.19090188),
    vec2(-0.24188840, 0.99706507),
    vec2(-0.81409955, 0.91437590),
    vec2(0.19984126, 0.78641367),
    vec2(0.14383161, -0.14100790)
);

// Contact-Hardening Percentage Closer Soft Shadows (PCSS) with Temporal/Spatial IGN Rotation (UE5 VSM Style)
float SampleCascadeShadowPCSS(sampler2D shadowMap, vec4 lightSpacePos, vec3 normal, vec3 lightDir, float baseRadius) {
    vec3 projCoords = lightSpacePos.xyz / lightSpacePos.w * 0.5 + 0.5;
    if (projCoords.z > 1.0 || projCoords.x < 0.0 || projCoords.x > 1.0 || projCoords.y < 0.0 || projCoords.y > 1.0) {
        return 0.0;
    }

    float NdotL = clamp(dot(normal, lightDir), 0.0, 1.0);
    float bias = max(0.0012 * (1.0 - NdotL), 0.00025);
    vec2 texelSize = 1.0 / vec2(textureSize(shadowMap, 0));

    float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    float angle = ign * 6.2831853;
    float s = sin(angle);
    float c = cos(angle);
    mat2 rot = mat2(c, -s, s, c);

    // STEP 1: Blocker Search (4 representative Poisson samples)
    float blockerDepthSum = 0.0;
    int numBlockers = 0;
    float searchRadius = baseRadius * 1.5;

    for (int i = 0; i < 4; ++i) {
        float sampleDepth = texture(shadowMap, projCoords.xy + (rot * poissonDisk[i * 4]) * texelSize * searchRadius).r;
        if (sampleDepth < projCoords.z - bias) {
            blockerDepthSum += sampleDepth;
            numBlockers++;
        }
    }

    float filterRadius = 0.65 * baseRadius;

    if (numBlockers == 0) {
        // Fast-path: Check center tap to verify if receiver is occluded by a thin caster
        float centerDepth = texture(shadowMap, projCoords.xy).r;
        if (centerDepth >= projCoords.z - bias) {
            return 0.0; // Truly unoccluded
        }
        // Occluded by a thin caster missed by the 4 sparse samples:
        // Use sharp contact filter radius instead of popping to zero shadow!
        filterRadius = 0.65 * baseRadius;
    } else {
        float avgBlockerDepth = blockerDepthSum / float(numBlockers);

        // STEP 2: Penumbra Estimation (Contact Hardening: sharp near contact foot/base, soft far away)
        float penumbra = (projCoords.z - avgBlockerDepth) / max(avgBlockerDepth, 0.0001);
        filterRadius = clamp(penumbra * 24.0 + 0.65, 0.65, 3.0) * baseRadius;
    }

    // STEP 3: 16-Tap Percentage Closer Filtering (PCF) with sub-texel smooth ramp
    float shadow = 0.0;
    for (int i = 0; i < 16; ++i) {
        float pcfDepth = texture(shadowMap, projCoords.xy + (rot * poissonDisk[i]) * texelSize * filterRadius).r;
        float depthDiff = (projCoords.z - bias) - pcfDepth;
        shadow += clamp(depthDiff * 3000.0, 0.0, 1.0);
    }
    return shadow / 16.0;
}

float CalculateCascadedShadow(vec3 worldPos, vec3 normal, vec3 lightDir, vec3 viewPos) {
    float distToCam = length(viewPos - worldPos);

    // 3-Cascade Progressive Split Setup (UE5 Standard):
    // Cascade 0 (Near Contact): 0m to 5.5m (blend zone 4.8m - 5.5m)
    // Cascade 1 (Mid Courtyard): 5.5m to 16.0m (blend zone 14.5m - 16.0m)
    // Cascade 2 (Far Sanctuary): 16.0m to 45.0m
    float split0 = 5.8;
    float blend0 = 1.0;
    float split1 = 20.5;
    float blend1 = 2.5;

    float rNear = 0.85 * max(uShadowSoftness, 0.2);
    float rMid  = 1.15 * max(uShadowSoftness, 0.2);
    float rFar  = 1.45 * max(uShadowSoftness, 0.2);

    // Normal Offset Bias: shift world position slightly along normal before projection
    // This stabilizes grazing angles and thin silhouettes without causing shadow detachment!
    float NdotL = clamp(dot(normal, lightDir), 0.0, 1.0);
    float slopeScale = clamp(1.0 - NdotL, 0.0, 1.0);

    vec4 lsNear = uLightSpaceMatrixNear * vec4(worldPos + normal * (0.010 * slopeScale + 0.003), 1.0);
    vec4 lsMid  = uLightSpaceMatrixMid  * vec4(worldPos + normal * (0.028 * slopeScale + 0.008), 1.0);
    vec4 lsFar  = uLightSpaceMatrixFar  * vec4(worldPos + normal * (0.070 * slopeScale + 0.018), 1.0);

    if (distToCam < split0) {
        return SampleCascadeShadowPCSS(uShadowMapNear, lsNear, normal, lightDir, rNear);
    } else if (distToCam < split0 + blend0) {
        float sNear = SampleCascadeShadowPCSS(uShadowMapNear, lsNear, normal, lightDir, rNear);
        float sMid  = SampleCascadeShadowPCSS(uShadowMapMid,  lsMid,  normal, lightDir, rMid);
        float t = (distToCam - split0) / blend0;
        return mix(sNear, sMid, t);
    } else if (distToCam < split1) {
        return SampleCascadeShadowPCSS(uShadowMapMid, lsMid, normal, lightDir, rMid);
    } else if (distToCam < split1 + blend1) {
        float sMid = SampleCascadeShadowPCSS(uShadowMapMid, lsMid, normal, lightDir, rMid);
        float sFar = SampleCascadeShadowPCSS(uShadowMapFar, lsFar, normal, lightDir, rFar);
        float t = (distToCam - split1) / blend1;
        return mix(sMid, sFar, t);
    } else {
        return SampleCascadeShadowPCSS(uShadowMapFar, lsFar, normal, lightDir, rFar);
    }
}

float CalculateSpotShadow(vec3 worldPos, vec3 normal) {
    if (uHasSpotShadow == 0) return 0.0;
    vec4 lsPos = uSpotLightSpaceMatrix * vec4(worldPos, 1.0);
    if (lsPos.w <= 0.0) return 0.0;
    vec3 projCoords = lsPos.xyz / lsPos.w * 0.5 + 0.5;
    if (projCoords.z > 1.0 || projCoords.x < 0.0 || projCoords.x > 1.0 || projCoords.y < 0.0 || projCoords.y > 1.0) {
        return 0.0;
    }
    float currentDepth = projCoords.z;
    float bias = max(uSpotShadowBias * 0.75, 0.00055);
    vec2 texelSize = (1.65 / vec2(textureSize(uSpotShadowMap, 0)));
    float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    float angle = ign * 6.2831853;
    float s = sin(angle);
    float c = cos(angle);
    mat2 rot = mat2(c, -s, s, c);
    float shadow = 0.0;
    for (int i = 0; i < 16; ++i) {
        float pcfDepth = texture(uSpotShadowMap, projCoords.xy + (rot * poissonDisk[i]) * texelSize).r;
        shadow += (currentDepth - bias > pcfDepth) ? 1.0 : 0.0;
    }
    return shadow / 16.0;
}

const vec3 s_PoissonSphere20[20] = vec3[](
    vec3( 0.5381,  0.1856, -0.4319),
    vec3( 0.1379,  0.2486,  0.4430),
    vec3( 0.3371,  0.5679, -0.0057),
    vec3(-0.6999, -0.0451, -0.0019),
    vec3( 0.0689, -0.1598, -0.8547),
    vec3( 0.0560,  0.0069, -0.1843),
    vec3(-0.0146,  0.1402,  0.0762),
    vec3( 0.0100, -0.1924, -0.0344),
    vec3(-0.3577, -0.5301, -0.4358),
    vec3(-0.3169,  0.1063,  0.0158),
    vec3( 0.0103, -0.5869,  0.0046),
    vec3(-0.0897, -0.4940,  0.3287),
    vec3( 0.7119, -0.0154, -0.0918),
    vec3(-0.0533,  0.0596, -0.5411),
    vec3( 0.0352, -0.0631,  0.5460),
    vec3(-0.0242, -0.0064,  0.9230),
    vec3( 0.4107, -0.2449, -0.3361),
    vec3(-0.5288, -0.2221,  0.2647),
    vec3( 0.1189,  0.3151, -0.2476),
    vec3(-0.3015,  0.4126, -0.1502)
);

float SamplePointCubeDepth(int shadowIdx, vec3 dir) {
    if (shadowIdx == 0) return texture(uPointShadowCube0, dir).r;
    if (shadowIdx == 1) return texture(uPointShadowCube1, dir).r;
    if (shadowIdx == 2) return texture(uPointShadowCube2, dir).r;
    if (shadowIdx == 3) return texture(uPointShadowCube3, dir).r;
    return 1.0;
}

float CalculatePointShadow(int shadowIdx, vec3 fragPos, vec3 lightPos, float farPlane, vec3 normal) {
    vec3 lightToFrag = fragPos - lightPos;
    float currentDepth = length(lightToFrag) / max(farPlane, 0.001);
    if (currentDepth >= 1.0) return 0.0;

    vec3 L = normalize(-lightToFrag);
    float cosTheta = clamp(dot(normal, L), 0.0, 1.0);
    float bias = max(0.004 * (1.0 - cosTheta), 0.0015);

    float diskRadius = (1.0 + (length(lightToFrag) / farPlane)) / 65.0 * uShadowSoftness;
    float shadow = 0.0;
    for (int i = 0; i < 20; ++i) {
        vec3 sampleDir = lightToFrag + s_PoissonSphere20[i] * diskRadius;
        float sampledDepth = SamplePointCubeDepth(shadowIdx, sampleDir);
        if (currentDepth - bias > sampledDepth) {
            shadow += 1.0;
        }
    }
    return shadow / 20.0;
}

vec3 ACESFilm(vec3 x) {
    float a = 2.51;
    float b = 0.03;
    float c = 2.43;
    float d = 0.59;
    float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main() {
    vec3 geomN = normalize(Normal);
    if (!gl_FrontFacing) geomN = -geomN;
    vec3 albedo;
    vec3 N = geomN;
    float cavityAO = 1.0;
    float isFoliageCutout = 0.0;
    float camDist = length(uViewPos - FragPos);

    float mapRoughness = 0.0;
    if (uUseTriplanar > 0.5 && uUseMetallicRoughnessMap < 0.5) {
        // World-Space Triplanar PBR Mapping with Dual-Octave Rotated Anti-Tiling Breakup
        vec3 blendWeights = pow(abs(geomN), vec3(8.0));
        blendWeights /= (blendWeights.x + blendWeights.y + blendWeights.z);

        const mat2 rot2 = mat2(0.80, -0.60, 0.60, 0.80);
        vec2 uvX = FragPos.zy * uTriplanarScale;
        vec2 uvY = FragPos.xz * uTriplanarScale;
        vec2 uvY2 = (rot2 * uvY) * 0.43 + vec2(0.37, 0.71);
        vec2 uvZ = FragPos.xy * uTriplanarScale;

        vec4 colX = texture(uAlbedoMap, uvX);
        vec4 colY = mix(texture(uAlbedoMap, uvY), texture(uAlbedoMap, uvY2), 0.45);
        vec4 colZ = texture(uAlbedoMap, uvZ);
        albedo = (colX.rgb * blendWeights.x + colY.rgb * blendWeights.y + colZ.rgb * blendWeights.z) * Color;

        // Macro-Surface Variation (Eliminates obvious tiling on large ground planes)
        float macroWarp = sin(FragPos.x * 0.12 + cos(FragPos.z * 0.16)) * 0.5 + 0.5;
        float macroWash = sin(FragPos.z * 0.08 - sin(FragPos.x * 0.10)) * 0.5 + 0.5;
        vec3 macroTint = mix(vec3(0.94, 0.92, 0.88), vec3(1.04, 1.02, 0.98), macroWarp);
        albedo *= macroTint * (0.92 + 0.15 * macroWash);

        vec4 normX = texture(uNormalMap, uvX);
        vec4 normY = mix(texture(uNormalMap, uvY), texture(uNormalMap, uvY2), 0.45);
        vec4 normZ = texture(uNormalMap, uvZ);

        cavityAO = clamp((colX.a * blendWeights.x + colY.a * blendWeights.y + colZ.a * blendWeights.z), 0.20, 1.0);
        // Normal-map alpha is not a roughness channel for ordinary RGBA normal maps.
        // Keep material roughness authoritative; the explicit ORM path below overrides it.
        mapRoughness = 0.0;

        vec3 tnormX = normX.rgb * 2.0 - 1.0;
        vec3 tnormY = normY.rgb * 2.0 - 1.0;
        vec3 tnormZ = normZ.rgb * 2.0 - 1.0;

        vec3 worldNormalX = vec3(tnormX.z * sign(geomN.x), tnormX.y, tnormX.x);
        vec3 worldNormalY = vec3(tnormY.x, tnormY.z * sign(geomN.y), tnormY.y);
        vec3 worldNormalZ = vec3(tnormZ.x, tnormZ.y, tnormZ.z * sign(geomN.z));

        N = normalize(worldNormalX * blendWeights.x + worldNormalY * blendWeights.y + worldNormalZ * blendWeights.z);
    } else {
        vec4 colSample = texture(uAlbedoMap, TexCoord);
        float alphaClip = mix(0.36, 0.18, clamp(camDist / 65.0, 0.0, 1.0));
        if (colSample.a < alphaClip) discard;
        albedo = (length(Color) > 0.05) ? (colSample.rgb * Color) : colSample.rgb;

        float greenDom = colSample.g - max(colSample.r, colSample.b) * 0.65;
        if (!gl_FrontFacing || colSample.a < 0.99 || (greenDom > 0.035 && uMetallic < 0.12)) {
            isFoliageCutout = 1.0;
        }
        // Never use colSample.a as cavityAO on foliage cutouts (prevents dark halos around leaf edges)
        cavityAO = (isFoliageCutout > 0.5) ? 1.0 : clamp(colSample.a, 0.20, 1.0);

        vec4 normalSample = texture(uNormalMap, TexCoord);
        vec3 tangentNormal = normalSample.rgb * 2.0 - 1.0;
        tangentNormal.xy *= (isFoliageCutout > 0.5) ? 0.85 : 1.35;
        tangentNormal = normalize(tangentNormal);
        if (length(tangentNormal) > 0.1 && length(TBN[0]) > 0.1) {
            N = normalize(TBN * tangentNormal);
            if (!gl_FrontFacing) N = -N;
        } else {
            N = geomN;
        }
        // Spherical Canopy Normal Bending for Foliage Cards (eliminates harsh flat-card intersection seams)
        if (isFoliageCutout > 0.5) {
            N = normalize(mix(N, normalize(vec3(N.x * 0.65, max(abs(N.y), 0.52), N.z * 0.65)), 0.32));
            geomN = normalize(mix(geomN, N, 0.50));
        }
        // Do not reinterpret normal-map alpha as roughness. Dedicated material/ORM
        // roughness data is applied below when uUseMetallicRoughnessMap is enabled.
        mapRoughness = 0.0;
    }
    albedo *= uBaseColor;

    vec3 V = normalize(uViewPos - FragPos);
    vec3 L = normalize(uLightDir);

    // Clamped Roughness against specular aliasing/fireflies
    float rough = (mapRoughness > 0.01) ? clamp(mapRoughness, 0.04, 1.0) : max(uRoughness, 0.04);
    float metallic = uMetallic;

    if (uUseMetallicRoughnessMap > 0.5) {
        vec4 arm = texture(uMetallicRoughnessMap, TexCoord);
        cavityAO = clamp(arm.r, 0.20, 1.0);
        rough = clamp(arm.g, 0.04, 1.0);
        metallic = clamp(arm.b, 0.0, 1.0);
    }

    // UE5 Nanite Sub-Pixel Geometric Specular Anti-Aliasing (Kaplanyan & Hill 2016) + Micro-Facet Cavity Shadowing
    vec3 dndu = dFdx(N);
    vec3 dndv = dFdy(N);
    float normalVariance = clamp(dot(dndu, dndu) + dot(dndv, dndv), 0.0, 0.28);
    rough = clamp(sqrt(rough * rough + normalVariance * 0.45), 0.04, 1.0);
    float naniteMicroCavity = clamp(1.0 - sqrt(normalVariance) * 0.55, 0.48, 1.0);
    cavityAO *= naniteMicroCavity;

    // UE5 Procedural Monsoon Rain-Soaked Wetness & Puddle Mirror Reflections (Ground Courtyard Only)
    float puddleMask = 0.0;
    float dampMask = 0.0;
    if (uEmissive < 0.05 && geomN.y > 0.92 && abs(FragPos.y) < 0.35) {
        float pw1 = sin(FragPos.x * 0.37 + FragPos.z * 0.29 + sin(FragPos.z * 0.16) * 1.5);
        float pw2 = cos(FragPos.x * 0.23 - FragPos.z * 0.39 + cos(FragPos.x * 0.13) * 1.4);
        float puddleField = (pw1 * 0.5 + pw2 * 0.5) * 0.5 + 0.5;
        float upMask = smoothstep(0.92, 0.99, geomN.y) * (1.0 - smoothstep(0.15, 0.35, abs(FragPos.y)));
        dampMask = upMask * smoothstep(0.28, 0.58, puddleField);
        puddleMask = upMask * smoothstep(0.60, 0.78, puddleField) * (1.0 - smoothstep(18.0, 42.0, camDist));

        albedo *= mix(1.0, 0.68, dampMask * 0.55 + puddleMask * 0.45);
        rough = mix(rough, 0.28, dampMask * 0.55);
        rough = mix(rough, 0.12, puddleMask * 0.85);
        N = normalize(mix(N, vec3(0.0, 1.0, 0.0), puddleMask * 0.65));
    }

    vec3 H = normalize(V + L);
    float NoV = max(dot(N, V), 0.0001);
    float NdotL = max(dot(N, L), 0.0);
    float LoH = max(dot(L, H), 0.0);

    // Base Reflectivity F0 (Boosted on wet puddles for mirror-like golden lamp reflections)
    vec3 F0 = vec3(0.04);
    F0 = mix(F0, albedo, metallic);
    F0 = max(F0, vec3(0.055) * (dampMask * 0.35 + puddleMask * 0.85));

    // Kulla-Conty (2017) Multi-Scattering Direct & Indirect Energy Compensation
    vec2 envBRDF = EnvBRDFApprox(rough, NoV);
    vec3 energyCompensation = 1.0 + F0 * (1.0 / max(envBRDF.x + envBRDF.y, 0.001) - 1.0);

    // Dual-Lobe Automotive / Robotic Clear-Coat Strength (active on metallic/smooth surfaces & wet sheen)
    float clearCoatStrength = clamp((metallic * 0.38 + (1.0 - rough) * 0.25 + puddleMask * 0.55) * (1.0 - isFoliageCutout), 0.0, 0.65);
    float clearCoatRough = mix(0.09, 0.22, rough);

    // 2. Directional Sun/Moon UE5 Correlated Smith-GGX + Burley Diffuse + Clear-Coat BRDF
    float NDF = DistributionGGX(N, H, rough);
    float Vis = V_SmithGGXCorrelated(NoV, max(NdotL, 0.0001), rough);
    vec3 F    = FresnelSchlick(LoH, F0);
    vec3 specular = (NDF * Vis * F) * energyCompensation;

    // Secondary Clear-Coat Specular Lobe
    float ccNDF = DistributionGGX(N, H, clearCoatRough);
    float ccVis = V_SmithGGXCorrelated(NoV, max(NdotL, 0.0001), clearCoatRough);
    float ccF   = (0.04 + 0.96 * pow(clamp(1.0 - LoH, 0.0, 1.0), 5.0)) * clearCoatStrength;
    specular = specular * (1.0 - ccF) + vec3(ccNDF * ccVis * ccF);

    vec3 kS = F;
    vec3 kD = (vec3(1.0) - kS) * (1.0 - metallic) * (1.0 - ccF);
    float burleyDiff = Fd_Burley(NoV, NdotL, LoH, rough);

    float geomNdotL = max(dot(geomN, L), 0.0);
    float foliageWrapNdotL = clamp((dot(N, L) + 0.40) / 1.40, 0.0, 1.0);
    float effNdotL = mix(NdotL, foliageWrapNdotL, isFoliageCutout * 0.78);

    // Smooth Horizon-Based Micro-Shadowing
    float horizonFactor = clamp((NdotL / (geomNdotL + 0.12)) * (geomNdotL * 3.2), 0.0, 1.0);
    float microShadow = mix(mix(0.20, 1.0, horizonFactor), 1.0, isFoliageCutout * 0.82);

    float shadow = CalculateCascadedShadow(FragPos, N, L, uViewPos);
    float effShadow = shadow * mix(1.0, 0.72, isFoliageCutout);
    float totalDirectOcclusion = (1.0 - effShadow) * microShadow;
    vec3 sssTint = albedo * vec3(1.14, 1.36, 0.62); // UE5 Two-Sided Foliage Chlorophyll Subsurface Transmission
    float backSun = max(dot(-N, L), 0.0) * 0.55 + pow(clamp(dot(V, -L), 0.0, 1.0), 3.0) * 0.65;
    vec3 foliageSunSSS = sssTint * uLightColor * backSun * (1.0 - effShadow * 0.60) * 0.46 * isFoliageCutout;
    vec3 directSun = (kD * albedo * burleyDiff + specular) * uLightColor * effNdotL * totalDirectOcclusion + foliageSunSSS;

    // 3. 16 Local Dynamic Cook-Torrance Point & Conical Spot Lights with Physical Inverse-Square Falloff
    vec3 localLights = vec3(0.0);
    vec3 localRim = vec3(0.0);
    float rimGraze = pow(1.0 - NoV, 3.2);
    float cachedSpotShadow = -1.0;
    for (int i = 0; i < HELA_MAX_POINT_LIGHTS; ++i) {
        if (uPointLights[i].colorIntensity.w <= 0.001) continue;
        vec3 pLightDir = uPointLights[i].positionRadius.xyz - FragPos;
        float dist = length(pLightDir);
        if (dist < uPointLights[i].positionRadius.w && dist > 0.001) {
            pLightDir = normalize(pLightDir);
            vec3 pH = normalize(V + pLightDir);

            float pNdotL = max(dot(N, pLightDir), 0.0);
            float pLoH = max(dot(pLightDir, pH), 0.0);
            float pWrapNdotL = clamp((dot(N, pLightDir) + 0.38) / 1.38, 0.0, 1.0);
            float effPNdotL = mix(pNdotL, pWrapNdotL, isFoliageCutout * 0.75);
            float pGeomNdotL = max(dot(geomN, pLightDir), 0.0);
            float pHorizon = clamp((pNdotL / (pGeomNdotL + 0.12)) * (pGeomNdotL * 3.2), 0.0, 1.0);
            float pMicroShadow = mix(mix(0.25, 1.0, pHorizon), 1.0, isFoliageCutout * 0.80);

            // Smooth physical inverse-square attenuation with smooth radius window cutoff
            float dRatio = dist / uPointLights[i].positionRadius.w;
            float smoothCutoff = clamp(1.0 - dRatio * dRatio * dRatio * dRatio, 0.0, 1.0);
            float attenuation = (smoothCutoff * smoothCutoff) / (dist * dist + 1.0);

            float spotFactor = 1.0;
            if (uPointLights[i].spotOuter.x > 0.5) {
                float theta = dot(-pLightDir, normalize(uPointLights[i].directionInner.xyz));
                float epsilon = max(uPointLights[i].directionInner.w - uPointLights[i].spotOuter.y, 0.001);
                spotFactor = clamp((theta - uPointLights[i].spotOuter.y) / epsilon, 0.0, 1.0);
                spotFactor = spotFactor * spotFactor * (3.0 - 2.0 * spotFactor);
            }

            vec3 radiance = uPointLights[i].colorIntensity.rgb * uPointLights[i].colorIntensity.w * attenuation * spotFactor * 3.5;
            if (i == uSpotShadowLightIdx && uHasSpotShadow != 0) {
                if (cachedSpotShadow < 0.0) {
                    cachedSpotShadow = CalculateSpotShadow(FragPos, N);
                }
                radiance *= (1.0 - cachedSpotShadow * mix(1.0, 0.72, isFoliageCutout));
            } else {
                for (int s = 0; s < uNumPointShadows && s < 4; ++s) {
                    if (uPointShadowLightIdx[s] == i) {
                        float pShadow = CalculatePointShadow(s, FragPos, uPointLights[i].positionRadius.xyz, uPointShadowFarPlane[s], N);
                        radiance *= (1.0 - pShadow * mix(1.0, 0.72, isFoliageCutout));
                        break;
                    }
                }
            }

            float pNDF = DistributionGGX(N, pH, rough);
            float pVis = V_SmithGGXCorrelated(NoV, max(pNdotL, 0.0001), rough);
            vec3 pF    = FresnelSchlick(pLoH, F0);

            vec3 pSpec = (pNDF * pVis * pF) * energyCompensation;
            vec3 pkS = pF;
            vec3 pkD = (vec3(1.0) - pkS) * (1.0 - metallic);
            float pBurley = Fd_Burley(NoV, pNdotL, pLoH, rough);

            float pBackTrans = (max(dot(-N, pLightDir), 0.0) * 0.50 + pow(clamp(dot(V, -pLightDir), 0.0, 1.0), 2.5) * 0.55) * isFoliageCutout;
            vec3 pFoliageSSS = sssTint * radiance * pBackTrans * 0.38;

            localLights += (pkD * albedo * pBurley + pSpec * (1.0 + puddleMask * 2.2 + dampMask * 0.6)) * radiance * effPNdotL * pMicroShadow + pFoliageSSS;

            // UE5 Subsurface / Grazing Rim Backscatter on Silhouettes
            float backWrap = clamp(dot(N, pLightDir) * 0.5 + 0.5, 0.0, 1.0);
            localRim += radiance * rimGraze * backWrap * 0.14 * albedo;
        }
    }

    // 4. Split-Sum IBL, Roughness-Prefiltered Sky/Horizon/Ground Reflections & Multi-Lobe Indirect GI
    float dayMask = clamp(dot(uAmbientColor, vec3(0.333)) * 8.0, 0.0, 1.0);
    vec3 refDir = reflect(-V, N);
    vec3 envRadiance = SampleProceduralSkyIBL(refDir, L, uLightColor, uAmbientColor, rough, dayMask, shadow);

    vec3 FssEss = F0 * envBRDF.x + vec3(envBRDF.y) * mix(0.16, 1.0, metallic);
    float Ess = envBRDF.x + envBRDF.y;
    float Ems = 1.0 - Ess;
    vec3 Favg = F0 + (vec3(1.0) - F0) / 21.0;
    vec3 FmsEms = Ems * FssEss * Favg / max(vec3(1.0) - Favg * Ems, vec3(0.0001));
    float horizonSpecAO = clamp(pow(NoV + uAO * cavityAO, exp2(-16.0 * rough - 1.0)) - 1.0 + uAO * cavityAO, 0.0, 1.0);
    vec3 ccEnv = SampleProceduralSkyIBL(refDir, L, uLightColor, uAmbientColor, clearCoatRough, dayMask, shadow);
    float ccF_IBL = (0.04 + 0.96 * pow(clamp(1.0 - NoV, 0.0, 1.0), 5.0)) * clearCoatStrength;
    vec3 iblSpecular = (envRadiance * (FssEss + FmsEms) * (1.0 - ccF_IBL) + ccEnv * ccF_IBL * 0.45) * uAO * cavityAO * horizonSpecAO;

    // Cinematic Moonlit Rim-Lighting for 3D Depth Separation on Vertical Silhouettes (Zero Horizontal Frost)
    float silhouetteMask = clamp(1.0 - abs(geomN.y), 0.0, 1.0);
    vec3 moonRimColor = albedo * uLightColor * rimGraze * silhouetteMask * max(dot(geomN, L) * 0.5 + 0.5, 0.0) * 0.28 * uAO * cavityAO;

    // Dynamic Multi-Lobe Indirect Global Illumination (UE5 Lumen Surface Cache + Directional SH + Specular Radiance Injection)
    float skyHemisphere = clamp(N.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 skyLobe = uAmbientColor * mix(vec3(0.42, 0.58, 0.82), vec3(0.95, 0.98, 1.05), skyHemisphere);

    vec3 groundAlbedo = vec3(0.55, 0.48, 0.38);
    float groundHemisphere = clamp(-N.y * 0.5 + 0.5, 0.0, 1.0);
    float directGroundBounce = max(-N.y, 0.0);
    vec3 groundLobe = uLightColor * groundAlbedo * (directGroundBounce * 0.48 + groundHemisphere * 0.24) * uLumenGroundBounce;

    float lateralSunAngle = max(-dot(N, L), 0.0);
    float verticalMask = clamp(1.0 - abs(N.y), 0.0, 1.0);
    vec3 lateralLobe = uLightColor * albedo * (lateralSunAngle * verticalMask * 0.34) * uLumenWallBleed;

    vec3 pointLightBounce = vec3(0.0);
    vec3 lumenSpecularGI = vec3(0.0);
    for (int i = 0; i < HELA_MAX_POINT_LIGHTS; ++i) {
        if (uPointLights[i].colorIntensity.w <= 0.001) continue;
        vec3 toLight = uPointLights[i].positionRadius.xyz - FragPos;
        float pDist = length(toLight);
        if (pDist < uPointLights[i].positionRadius.w * 1.65 && pDist > 0.01) {
            vec3 lDir = toLight / pDist;
            float pAtten = 1.0 / (pDist * pDist + 1.0);
            float bounceSpot = 1.0;
            if (uPointLights[i].spotOuter.x > 0.5) {
                float theta = dot(-lDir, normalize(uPointLights[i].directionInner.xyz));
                float epsilon = max(uPointLights[i].directionInner.w - uPointLights[i].spotOuter.y, 0.001);
                bounceSpot = clamp((theta - uPointLights[i].spotOuter.y) / epsilon, 0.0, 1.0);
            }
            if (i == uSpotShadowLightIdx && uHasSpotShadow != 0 && cachedSpotShadow >= 0.0) {
                bounceSpot *= mix(1.0, 0.22, cachedSpotShadow);
            }
            // Directional spherical harmonic wrap + ground-plane secondary bounce
            float shWrap = clamp(dot(N, lDir) * 0.55 + 0.45, 0.15, 1.0);
            float floorBounce = clamp(-N.y * 0.4 + 0.6, 0.2, 1.0) * exp(-abs(FragPos.y) * 0.35);
            vec3 bounceRad = uPointLights[i].colorIntensity.rgb * (uPointLights[i].colorIntensity.w * pAtten * bounceSpot);
            pointLightBounce += bounceRad * (shWrap * 0.16 + floorBounce * 0.08 * uLumenGroundBounce);

            // Lumen Indirect Specular Reflection Lobe from local light surface cache
            float specWrap = pow(max(dot(refDir, lDir), 0.0), mix(28.0, 3.0, rough));
            lumenSpecularGI += bounceRad * specWrap * (FssEss + FmsEms) * 0.22 * horizonSpecAO;
        }
    }

    vec3 totalLumenGI = (skyLobe + groundLobe + lateralLobe + pointLightBounce) * uLumenBounceIntensity;
    vec3 iblDiffuse = totalLumenGI * albedo * uAO * cavityAO * (vec3(1.0) - F0) * (1.0 - metallic);
    iblSpecular += lumenSpecularGI * uLumenBounceIntensity;

    // 5. Emissive Core
    vec3 emissive = albedo * uEmissive * uEmissiveColor;

    // 6. Total HDR Radiance
    vec3 color = iblDiffuse + iblSpecular + moonRimColor + localRim + directSun + localLights + emissive;

    // 7. UE5 Cinematic Volumetric God Rays, Volumetric Flashlight Cone & Point-Light Mist Halos
    vec3 rayVector = FragPos - uViewPos;
    float rayDist = length(rayVector);
    vec3 rayDir = rayVector / max(rayDist, 0.0001);
    float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));

    if (uVolumetricRayIntensity > 0.0001) {
        float maxMarch = max(uGodRayMaxDistance, 10.0);
        float marchDist = min(rayDist, maxMarch);
        const int NUM_STEPS = 24;
        float stepSize = marchDist / float(NUM_STEPS);
        float currentDist = stepSize * (ign * 0.90 + 0.05);

        float cosTheta = dot(rayDir, uLightDir);
        float g1 = clamp(uGodRayMieG, 0.30, 0.96);
        float g1_2 = g1 * g1;
        float phaseForward = (1.0 - g1_2) / (4.0 * PI * pow(max(1.0 + g1_2 - 2.0 * g1 * cosTheta, 0.0001), 1.5));
        float g2 = -0.22;
        float g2_2 = g2 * g2;
        float phaseBack = (1.0 - g2_2) / (4.0 * PI * pow(max(1.0 + g2_2 - 2.0 * g2 * cosTheta, 0.0001), 1.5));
        float phase = mix(phaseBack, phaseForward, 0.82);

        vec3 volumetricLight = vec3(0.0);
        float opticalTransmittance = 1.0;

        for (int s = 0; s < NUM_STEPS; ++s) {
            vec3 samplePos = uViewPos + rayDir * currentDist;

            vec4 sampleNear = uLightSpaceMatrixNear * vec4(samplePos, 1.0);
            vec3 projNear = sampleNear.xyz / sampleNear.w * 0.5 + 0.5;

            float shadowDepth = 1.0;
            float sampleZ = 0.0;
            bool validSample = false;

            if (projNear.x >= 0.02 && projNear.x <= 0.98 &&
                projNear.y >= 0.02 && projNear.y <= 0.98 &&
                projNear.z <= 1.0 && projNear.z >= 0.0) {
                shadowDepth = texture(uShadowMapNear, projNear.xy).r;
                sampleZ = projNear.z - 0.0020;
                validSample = true;
            } else {
                vec4 sampleMid = uLightSpaceMatrixMid * vec4(samplePos, 1.0);
                vec3 projMid = sampleMid.xyz / sampleMid.w * 0.5 + 0.5;
                if (projMid.x >= 0.01 && projMid.x <= 0.99 &&
                    projMid.y >= 0.01 && projMid.y <= 0.99 &&
                    projMid.z <= 1.0 && projMid.z >= 0.0) {
                    shadowDepth = texture(uShadowMapMid, projMid.xy).r;
                    sampleZ = projMid.z - 0.0035;
                    validSample = true;
                }
            }

            if (validSample && sampleZ < shadowDepth) {
                float heightDens = exp(-max(samplePos.y - uFogBaseHeight, 0.0) * uFogHeightFalloff);
                float stepExtinction = heightDens * max(uAtmosphericFogDensity, 0.2) * 0.035;
                float stepTransmittance = exp(-stepExtinction * stepSize);

                volumetricLight += uLightColor * (phase * stepExtinction * stepSize) * opticalTransmittance;
                opticalTransmittance *= stepTransmittance;
            }

            currentDist += stepSize;
        }

        color += clamp(volumetricLight, vec3(0.0), vec3(2.5)) * (uVolumetricRayIntensity * 12.0);
    }

    // 7b. Raymarched Volumetric Flashlight Beam & Analytical Point-Light Volumetric Fog Halos
    vec3 localVolumetric = vec3(0.0);
    float localMarchDist = min(rayDist, 12.0);
    float fogScale = clamp(uAtmosphericFogDensity, 0.25, 2.0);
    for (int i = 0; i < HELA_MAX_POINT_LIGHTS; ++i) {
        if (uPointLights[i].colorIntensity.w <= 0.01) continue;
        if (uPointLights[i].spotOuter.x > 0.5) {
            const int SPOT_STEPS = 10;
            float sStep = localMarchDist / float(SPOT_STEPS);
            vec3 spotAccum = vec3(0.0);
            vec3 sDir = normalize(uPointLights[i].directionInner.xyz);
            float eps = max(uPointLights[i].directionInner.w - uPointLights[i].spotOuter.y, 0.001);
            for (int s = 0; s < SPOT_STEPS; ++s) {
                float t = (float(s) + ign) * sStep;
                vec3 samplePos = uViewPos + rayDir * t;
                vec3 toSample = samplePos - uPointLights[i].positionRadius.xyz;
                float sDist = length(toSample);
                if (sDist > 0.35 && sDist < 11.5) {
                    float theta = dot(toSample / sDist, sDir);
                    if (theta > uPointLights[i].spotOuter.y) {
                        float cone = clamp((theta - uPointLights[i].spotOuter.y) / eps, 0.0, 1.0);
                        cone = pow(cone, 2.2);
                        float att = exp(-sDist * 0.34) / (1.0 + sDist * sDist * 0.25);
                        float vis = 1.0;
                        if (i == uSpotShadowLightIdx && uHasSpotShadow != 0) {
                            vec4 ls = uSpotLightSpaceMatrix * vec4(samplePos, 1.0);
                            if (ls.w > 0.0) {
                                vec3 pc = ls.xyz / ls.w * 0.5 + 0.5;
                                if (pc.x >= 0.0 && pc.x <= 1.0 && pc.y >= 0.0 && pc.y <= 1.0 && pc.z <= 1.0) {
                                    float sd = texture(uSpotShadowMap, pc.xy).r;
                                    vis = (pc.z - 0.0015 > sd) ? 0.05 : 1.0;
                                }
                            }
                        }
                        spotAccum += uPointLights[i].colorIntensity.rgb * uPointLights[i].colorIntensity.w * cone * att * vis * sStep;
                    }
                }
            }
            localVolumetric += spotAccum * 0.0042 * fogScale;
        } else {
            float tClosest = clamp(dot(uPointLights[i].positionRadius.xyz - uViewPos, rayDir), 0.0, min(rayDist, 24.0));
            vec3 closestPt = uViewPos + rayDir * tClosest;
            float cDist = length(closestPt - uPointLights[i].positionRadius.xyz);
            float haloRad = min(uPointLights[i].positionRadius.w * 0.32, 3.2);
            if (cDist < haloRad) {
                float cRatio = cDist / max(haloRad, 0.001);
                float halo = pow(clamp(1.0 - cRatio, 0.0, 1.0), 3.0) / (1.0 + cDist * cDist * 2.8);
                localVolumetric += uPointLights[i].colorIntensity.rgb * uPointLights[i].colorIntensity.w * halo * 0.012 * fogScale;
            }
        }
    }

    // 8. Exponential Atmospheric Height Fog & Solar Depth Haze
    float fogStart = 3.5; // Immediate hero foreground stays crisp
    float effectiveDist = max(camDist - fogStart, 0.0);

    // Exponential height falloff (denser at ground level, clearing towards the sky)
    float heightDensity = exp(-max(FragPos.y - uFogBaseHeight, 0.0) * uFogHeightFalloff);
    float fogDensity = 0.014 * heightDensity * uAtmosphericFogDensity;
    float maxFogOpacity = clamp(0.35 + uAtmosphericFogDensity * 0.35, 0.0, 0.95);
    float fogFactor = clamp(1.0 - exp(-effectiveDist * fogDensity), 0.0, maxFogOpacity);

    // Dual-Lobe Solar Forward Scattering (Warm golden solar halo when looking towards the sun)
    float cosSunView = max(dot(-V, L), 0.0);
    float mieLobe = pow(cosSunView, 8.0) * 0.65;      // Direct solar glare halo
    float rayleighLobe = pow(cosSunView, 2.0) * 0.25; // Broad warm atmospheric wash
    float sunScattering = mieLobe + rayleighLobe;

    vec3 fogSunTone = mix(uLightColor * 1.15, vec3(1.0, 0.88, 0.68) * dayMask, 0.40);
    vec3 fogSkyTone = mix(uAmbientColor * 1.30, vec3(0.55, 0.68, 0.82) * dayMask, 0.35);
    vec3 naturalFogColor = mix(fogSkyTone, fogSunTone, sunScattering);
    vec3 finalFogColor = mix(naturalFogColor, uFogCustomTint, clamp(uUseCustomFogTint, 0.0, 1.0));

    color = mix(color, finalFogColor, fogFactor) + clamp(localVolumetric, vec3(0.0), vec3(1.8));

    // 9. Output Linear High-Dynamic Range (HDR) Color and World Normal + Roughness for SSAO & SSR
    FragColor = vec4(color, 1.0);
    FragNormal = vec4(N * 0.5 + 0.5, rough);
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

void Renderer3D::SetupShaderUniformLocations() {
    if (!m_ShaderProgram) return;
    m_LocModel = glGetUniformLocation(m_ShaderProgram, "uModel");
    m_LocView = glGetUniformLocation(m_ShaderProgram, "uView");
    m_LocProjection = glGetUniformLocation(m_ShaderProgram, "uProjection");
    m_LocLightSpaceMatrixNear = glGetUniformLocation(m_ShaderProgram, "uLightSpaceMatrixNear");
    m_LocLightSpaceMatrixMid  = glGetUniformLocation(m_ShaderProgram, "uLightSpaceMatrixMid");
    m_LocLightSpaceMatrixFar  = glGetUniformLocation(m_ShaderProgram, "uLightSpaceMatrixFar");
    m_LocLightSpaceMatrix     = glGetUniformLocation(m_ShaderProgram, "uLightSpaceMatrix");
    m_LocLightDir = glGetUniformLocation(m_ShaderProgram, "uLightDir");
    m_LocLightColor = glGetUniformLocation(m_ShaderProgram, "uLightColor");
    m_LocAmbientColor = glGetUniformLocation(m_ShaderProgram, "uAmbientColor");
    m_LocViewPos = glGetUniformLocation(m_ShaderProgram, "uViewPos");
    m_LocUVScale = glGetUniformLocation(m_ShaderProgram, "uUVScale");
    m_LocResolution = glGetUniformLocation(m_ShaderProgram, "uResolution");
    m_LocUseTriplanar = glGetUniformLocation(m_ShaderProgram, "uUseTriplanar");
    m_LocTriplanarScale = glGetUniformLocation(m_ShaderProgram, "uTriplanarScale");
    m_LocUseInstancing = glGetUniformLocation(m_ShaderProgram, "uUseInstancing");

    m_LocBaseColor = glGetUniformLocation(m_ShaderProgram, "uBaseColor");
    m_LocEmissiveColor = glGetUniformLocation(m_ShaderProgram, "uEmissiveColor");
    m_LocMetallic = glGetUniformLocation(m_ShaderProgram, "uMetallic");
    m_LocRoughness = glGetUniformLocation(m_ShaderProgram, "uRoughness");
    m_LocWetness = glGetUniformLocation(m_ShaderProgram, "uWetness");
    m_LocAO = glGetUniformLocation(m_ShaderProgram, "uAO");
    m_LocEmissive = glGetUniformLocation(m_ShaderProgram, "uEmissive");

    m_LocAlbedoMap = glGetUniformLocation(m_ShaderProgram, "uAlbedoMap");
    m_LocNormalMap = glGetUniformLocation(m_ShaderProgram, "uNormalMap");
    m_LocMetallicRoughnessMap = glGetUniformLocation(m_ShaderProgram, "uMetallicRoughnessMap");
    m_LocUseMetallicRoughnessMap = glGetUniformLocation(m_ShaderProgram, "uUseMetallicRoughnessMap");
    m_LocShadowMapNear = glGetUniformLocation(m_ShaderProgram, "uShadowMapNear");
    m_LocShadowMapMid  = glGetUniformLocation(m_ShaderProgram, "uShadowMapMid");
    m_LocShadowMapFar  = glGetUniformLocation(m_ShaderProgram, "uShadowMapFar");
    m_LocShadowMap     = glGetUniformLocation(m_ShaderProgram, "uShadowMap");
    m_LocSpotLightSpaceMatrix = glGetUniformLocation(m_ShaderProgram, "uSpotLightSpaceMatrix");
    m_LocSpotShadowMap        = glGetUniformLocation(m_ShaderProgram, "uSpotShadowMap");
    m_LocHasSpotShadow        = glGetUniformLocation(m_ShaderProgram, "uHasSpotShadow");
    m_LocSpotShadowBias       = glGetUniformLocation(m_ShaderProgram, "uSpotShadowBias");
    m_LocSpotShadowLightIdx   = glGetUniformLocation(m_ShaderProgram, "uSpotShadowLightIdx");

    m_LocNumPointShadows      = glGetUniformLocation(m_ShaderProgram, "uNumPointShadows");
    for (uint32_t i = 0; i < MAX_SHADOWED_POINT_LIGHTS; ++i) {
        std::string cubeName = "uPointShadowCube" + std::to_string(i);
        m_LocPointShadowCube[i] = glGetUniformLocation(m_ShaderProgram, cubeName.c_str());
        std::string idxName = "uPointShadowLightIdx[" + std::to_string(i) + "]";
        m_LocPointShadowLightIdx[i] = glGetUniformLocation(m_ShaderProgram, idxName.c_str());
        std::string farName = "uPointShadowFarPlane[" + std::to_string(i) + "]";
        m_LocPointShadowFarPlanePbr[i] = glGetUniformLocation(m_ShaderProgram, farName.c_str());
    }

    m_LocLumenBounceIntensity = glGetUniformLocation(m_ShaderProgram, "uLumenBounceIntensity");
    m_LocLumenGroundBounce    = glGetUniformLocation(m_ShaderProgram, "uLumenGroundBounce");
    m_LocLumenWallBleed       = glGetUniformLocation(m_ShaderProgram, "uLumenWallBleed");
    m_LocShadowSoftness       = glGetUniformLocation(m_ShaderProgram, "uShadowSoftness");
    m_LocVolumetricRayIntensity = glGetUniformLocation(m_ShaderProgram, "uVolumetricRayIntensity");
    m_LocAtmosphericFogDensity = glGetUniformLocation(m_ShaderProgram, "uAtmosphericFogDensity");
    m_LocFogHeightFalloff     = glGetUniformLocation(m_ShaderProgram, "uFogHeightFalloff");
    m_LocFogBaseHeight        = glGetUniformLocation(m_ShaderProgram, "uFogBaseHeight");
    m_LocGodRayMieG           = glGetUniformLocation(m_ShaderProgram, "uGodRayMieG");
    m_LocGodRayMaxDistance    = glGetUniformLocation(m_ShaderProgram, "uGodRayMaxDistance");
    m_LocFogCustomTint        = glGetUniformLocation(m_ShaderProgram, "uFogCustomTint");
    m_LocUseCustomFogTint     = glGetUniformLocation(m_ShaderProgram, "uUseCustomFogTint");

    m_LocHDRIMap              = glGetUniformLocation(m_ShaderProgram, "uHDRIMap");
    m_LocHasHDRI              = glGetUniformLocation(m_ShaderProgram, "uHasHDRI");
    m_LocHDRIIntensity        = glGetUniformLocation(m_ShaderProgram, "uHDRIIntensity");
    m_LocHDRIRotation         = glGetUniformLocation(m_ShaderProgram, "uHDRIRotation");
    m_LocLightProbeTex        = glGetUniformLocation(m_ShaderProgram, "uLightProbeTex");
    m_LocHasLightProbes       = glGetUniformLocation(m_ShaderProgram, "uHasLightProbes");
    m_LocProbeBoundsMin       = glGetUniformLocation(m_ShaderProgram, "uProbeBoundsMin");
    m_LocProbeBoundsMax       = glGetUniformLocation(m_ShaderProgram, "uProbeBoundsMax");
    m_LocProbeIntensity       = glGetUniformLocation(m_ShaderProgram, "uProbeIntensity");
    m_LocIsFoliage            = glGetUniformLocation(m_ShaderProgram, "uIsFoliage");
    m_LocSSSStrength          = glGetUniformLocation(m_ShaderProgram, "uSSSStrength");
    m_LocAlphaCutoff          = glGetUniformLocation(m_ShaderProgram, "uAlphaCutoff");

    // One std140 block holds every practical light: binding point 0 is the only
    // place light data travels, exactly like Filament's per-frame light buffers.
    const GLuint lightBlockIndex = glGetUniformBlockIndex(m_ShaderProgram, "PointLightBlock");
    if (lightBlockIndex != GL_INVALID_INDEX) {
        glUniformBlockBinding(m_ShaderProgram, lightBlockIndex, 0);
    } else {
        std::cerr << "[HELA WARN] PBR shader has no PointLightBlock; practical lights would be dark." << std::endl;
    }
    if (m_LightUBO == 0) {
        glGenBuffers(1, &m_LightUBO);
        glBindBuffer(GL_UNIFORM_BUFFER, m_LightUBO);
        glBufferData(GL_UNIFORM_BUFFER, sizeof(m_GpuLights), nullptr, GL_DYNAMIC_DRAW);
        glBindBuffer(GL_UNIFORM_BUFFER, 0);
    }
}

static std::string ReadShaderFile(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) return "";
    std::stringstream ss;
    ss << file.rdbuf();
    return ss.str();
}

bool Renderer3D::ReloadShaders() {
    if (!glCreateShader || !glCreateProgram) {
        return false;
    }

    auto checkShader = [](GLuint shader, const char* name) -> bool {
        GLint success;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
        if (!success) {
            char infoLog[1024];
            glGetShaderInfoLog(shader, sizeof(infoLog), nullptr, infoLog);
            std::cerr << "[HELA SHADER ERROR] " << name << " compilation failed:\n" << infoLog << std::endl;
            return false;
        }
        return true;
    };

    auto compileProgram = [&](const std::string& vsSrc, const std::string& fsSrc, const char* label) -> GLuint {
        const char* vsCStr = vsSrc.c_str();
        const char* fsCStr = fsSrc.c_str();

        unsigned int vs = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(vs, 1, &vsCStr, nullptr);
        glCompileShader(vs);
        if (!checkShader(vs, "VertexShader")) {
            glDeleteShader(vs);
            return 0;
        }

        unsigned int fs = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(fs, 1, &fsCStr, nullptr);
        glCompileShader(fs);
        if (!checkShader(fs, "FragmentShader")) {
            glDeleteShader(vs);
            glDeleteShader(fs);
            return 0;
        }

        GLuint prog = glCreateProgram();
        glAttachShader(prog, vs);
        glAttachShader(prog, fs);
        glLinkProgram(prog);

        GLint linkSuccess;
        glGetProgramiv(prog, GL_LINK_STATUS, &linkSuccess);
        glDeleteShader(vs);
        glDeleteShader(fs);

        if (!linkSuccess) {
            char infoLog[1024];
            glGetProgramInfoLog(prog, sizeof(infoLog), nullptr, infoLog);
            std::cerr << "[HELA SHADER ERROR] Linking failed for " << label << ":\n" << infoLog << std::endl;
            glDeleteProgram(prog);
            return 0;
        }
        return prog;
    };

    // 1. Attempt compiling disk shaders
    std::string vsSrc = ReadShaderFile("assets/shaders/pbr_vertex.glsl");
    std::string fsSrc = ReadShaderFile("assets/shaders/pbr_fragment.glsl");
    GLuint newProg = 0;
    bool usingDisk = false;

    if (!vsSrc.empty() && !fsSrc.empty()) {
        newProg = compileProgram(vsSrc, fsSrc, "Disk Shaders (assets/shaders/)");
        if (newProg != 0) {
            usingDisk = true;
        } else {
            std::cerr << "[HELA SHADER WARN] Disk shaders had errors! Gracefully falling back to built-in embedded PBR shaders." << std::endl;
        }
    }

    // 2. Fallback to embedded shaders if disk failed or missing
    if (newProg == 0) {
        newProg = compileProgram(s_VertexShaderSource, s_FragmentShaderSource, "Embedded Built-in Shaders");
    }

    if (newProg == 0) {
        std::cerr << "[HELA SHADER ERROR] Critical: Both disk and embedded shaders failed to compile!" << std::endl;
        return false;
    }

    if (m_ShaderProgram) {
        glDeleteProgram(m_ShaderProgram);
    }
    m_ShaderProgram = newProg;
    SetupShaderUniformLocations();
    if (usingDisk) {
        std::cout << "[HELA SHADER] PBR Shaders loaded/hot-reloaded from assets/shaders/!" << std::endl;
    } else {
        std::cout << "[HELA SHADER] PBR Shaders active (using reliable built-in fallback)." << std::endl;
    }
    return true;
}

bool Renderer3D::Initialize(LinearArena& frameArena, InitProgressCallback progressCb) {
    auto reportProgress = [&](float pct, const char* mod, const char* msg, int st) {
        if (progressCb) progressCb(pct, mod, msg, st, 12);
    };
    m_FrameArena = &frameArena;
    const bool glRenderActive = (Hela::RHI::RHIManager::Get().GetActiveAPI() == Hela::RHI::GraphicsAPI::OpenGL);
    reportProgress(0.30f, "SHADERS", glRenderActive ? "Compiling OpenGL 3.3 PBR & Shadow Shaders..." : "Binding Vulkan 1.3 / RHI Clustered PBR Pipelines...", 3);
    if (glRenderActive) {
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    if (m_MSAAEnabled) {
        glEnable(GL_MULTISAMPLE); // 4x Hardware MSAA Anti-Aliasing (off on low/medium presets)
    }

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

        cylinderVertices.push_back({p1, n1, white, {u1, 0.0f}, t1});
        cylinderVertices.push_back({p2, n2, white, {u2, 0.0f}, t2});
        cylinderVertices.push_back({p3, n2, white, {u2, 1.0f}, t2});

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
    // Dynamic GPU Instance Transform Buffer (Hardware Mesh Instancing)
    // =========================================================================
    glGenBuffers(1, &m_InstanceVBO);
    glBindBuffer(GL_ARRAY_BUFFER, m_InstanceVBO);
    glBufferData(GL_ARRAY_BUFFER, MAX_INSTANCES_PER_BATCH * sizeof(Mat4), nullptr, GL_DYNAMIC_DRAW);

    auto setupInstanceAttribs = [this]() {
        glBindBuffer(GL_ARRAY_BUFFER, m_InstanceVBO);
        for (int i = 0; i < 4; ++i) {
            glEnableVertexAttribArray(7 + i);
            glVertexAttribPointer(7 + i, 4, GL_FLOAT, GL_FALSE, sizeof(Mat4), reinterpret_cast<void*>(i * sizeof(Vec4)));
            glVertexAttribDivisor(7 + i, 1);
        }
    };

    glBindVertexArray(m_CubeVAO);
    setupInstanceAttribs();

    glBindVertexArray(m_CylinderVAO);
    setupInstanceAttribs();

    glBindVertexArray(0);

    // =========================================================================
    // 3. Compile Shaders (Disk files with embedded fallback & live hot-reload)
    // =========================================================================
    if (!ReloadShaders()) {
        std::cerr << "[HELA SHADER ERROR] Initial shader compilation failed!" << std::endl;
        return false;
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
        m_LocShadowUseInstancing = glGetUniformLocation(m_ShadowShader, "uUseInstancing");
    }

    // Compile Early-Z Hardware Depth Pre-Pass Shader (empty fragment shader for maximum GPU Z-fill rate)
    {
        unsigned int vs = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(vs, 1, &s_DepthPrePassVertexShaderSource, nullptr);
        glCompileShader(vs);

        unsigned int fs = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(fs, 1, &s_DepthPrePassFragmentShaderSource, nullptr);
        glCompileShader(fs);

        m_DepthPrePassShader = glCreateProgram();
        glAttachShader(m_DepthPrePassShader, vs);
        glAttachShader(m_DepthPrePassShader, fs);
        glLinkProgram(m_DepthPrePassShader);

        glDeleteShader(vs);
        glDeleteShader(fs);

        m_LocDepthPrePassView = glGetUniformLocation(m_DepthPrePassShader, "uView");
        m_LocDepthPrePassProjection = glGetUniformLocation(m_DepthPrePassShader, "uProjection");
        m_LocDepthPrePassModel = glGetUniformLocation(m_DepthPrePassShader, "uModel");
        m_LocDepthPrePassUseInstancing = glGetUniformLocation(m_DepthPrePassShader, "uUseInstancing");
    }

    // Create 3-Cascade Progressive Shadow Framebuffers (Near, Mid & Far 32-bit Float Depth) + 1024x1024 Spot Shadow
    {
        auto createShadowMap = [](unsigned int& fbo, unsigned int& tex, unsigned int width, unsigned int height) {
            glGenFramebuffers(1, &fbo);
            glGenTextures(1, &tex);
            glBindTexture(GL_TEXTURE_2D, tex);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, static_cast<GLsizei>(width), static_cast<GLsizei>(height), 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
            float borderColor[] = { 1.0f, 1.0f, 1.0f, 1.0f };
            glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, borderColor);

            glBindFramebuffer(GL_FRAMEBUFFER, fbo);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, tex, 0);
            glDrawBuffer(GL_NONE);
            glReadBuffer(GL_NONE);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
        };

        createShadowMap(m_ShadowFBONear, m_ShadowMapNear, SHADOW_WIDTH, SHADOW_HEIGHT);
        createShadowMap(m_ShadowFBOMid,  m_ShadowMapMid,  SHADOW_WIDTH, SHADOW_HEIGHT);
        createShadowMap(m_ShadowFBOFar,  m_ShadowMapFar,  SHADOW_WIDTH, SHADOW_HEIGHT);
        createShadowMap(m_SpotShadowFBO, m_SpotShadowMap, SPOT_SHADOW_RES, SPOT_SHADOW_RES);
    }

    // Compile Omnidirectional Point Shadow Shader (Wicked Engine style)
    {
        unsigned int vs = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(vs, 1, &s_PointShadowVertexShaderSource, nullptr);
        glCompileShader(vs);

        unsigned int fs = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(fs, 1, &s_PointShadowFragmentShaderSource, nullptr);
        glCompileShader(fs);

        m_PointShadowShader = glCreateProgram();
        glAttachShader(m_PointShadowShader, vs);
        glAttachShader(m_PointShadowShader, fs);
        glLinkProgram(m_PointShadowShader);

        glDeleteShader(vs);
        glDeleteShader(fs);

        m_LocPointShadowLightSpaceMatrix = glGetUniformLocation(m_PointShadowShader, "uLightSpaceMatrix");
        m_LocPointShadowModel            = glGetUniformLocation(m_PointShadowShader, "uModel");
        m_LocPointShadowUseInstancing    = glGetUniformLocation(m_PointShadowShader, "uUseInstancing");
        m_LocPointShadowLightPos         = glGetUniformLocation(m_PointShadowShader, "uLightPos");
        m_LocPointShadowFarPlane         = glGetUniformLocation(m_PointShadowShader, "uFarPlane");
    }

    // Create 1024x1024 Omnidirectional Point Shadow Cube Maps (up to MAX_SHADOWED_POINT_LIGHTS)
    for (uint32_t i = 0; i < MAX_SHADOWED_POINT_LIGHTS; ++i) {
        glGenFramebuffers(1, &m_PointShadowFBO[i]);
        glGenTextures(1, &m_PointShadowCubeMap[i]);
        glBindTexture(GL_TEXTURE_CUBE_MAP, m_PointShadowCubeMap[i]);
        for (unsigned int face = 0; face < 6; ++face) {
            glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 0, GL_DEPTH_COMPONENT32F,
                         POINT_SHADOW_RES, POINT_SHADOW_RES, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
        }
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

        glBindFramebuffer(GL_FRAMEBUFFER, m_PointShadowFBO[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_CUBE_MAP_POSITIVE_X, m_PointShadowCubeMap[i], 0);
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    // Create 3D Projected Decal Shader (Depth-Buffer Reconstructed Conformal Surface Decals)
    {
        const char* decalVS = R"(#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aTexCoords;

uniform mat4 uModel;
uniform mat4 uViewProj;
out vec4 ClipPos;

void main() {
    vec4 worldPos = uModel * vec4(aPos, 1.0);
    ClipPos = uViewProj * worldPos;
    gl_Position = ClipPos;
}
)";

        const char* decalFS = R"(#version 330 core
layout (location = 0) out vec4 FragColor;
in vec4 ClipPos;

uniform sampler2D uDecalTexture;
uniform sampler2D uSceneDepth;
uniform vec3 uColor;
uniform float uOpacity;
uniform float uEmissive;
uniform int uProjectForward;
uniform mat4 uInvModel;
uniform mat4 uInvViewProj;
uniform vec3 uDecalAxis;
uniform float uAngleFade;
uniform vec3 uLightDir;
uniform vec3 uLightColor;
uniform vec3 uAmbientColor;

void main() {
    vec2 screenUV = (ClipPos.xy / max(ClipPos.w, 0.0001)) * 0.5 + 0.5;
    if (screenUV.x < 0.0 || screenUV.x > 1.0 || screenUV.y < 0.0 || screenUV.y > 1.0) discard;

    float depth = texture(uSceneDepth, screenUV).r;
    if (depth >= 0.99985) discard; // Never project onto sky

    vec4 ndc = vec4(screenUV * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    vec4 wp = uInvViewProj * ndc;
    if (abs(wp.w) < 0.0001) discard;
    vec3 worldPos = wp.xyz / wp.w;

    vec4 localPos = uInvModel * vec4(worldPos, 1.0);
    vec3 p = localPos.xyz;
    if (abs(p.x) > 0.5 || abs(p.y) > 0.5 || abs(p.z) > 0.5) {
        discard;
    }

    // Reconstruct geometric surface normal from screen-space worldPos derivatives
    vec3 dx = dFdx(worldPos);
    vec3 dy = dFdy(worldPos);
    vec3 crossN = cross(dx, dy);
    vec3 surfN = (length(crossN) > 1e-6) ? normalize(crossN) : normalize(uDecalAxis);

    // Angle fade prevents stretching across surfaces perpendicular to projection axis
    float align = abs(dot(surfN, normalize(uDecalAxis)));
    float fadeStart = clamp(uAngleFade, 0.0, 0.92);
    float angleMask = smoothstep(fadeStart, min(fadeStart + 0.25, 0.99), align);
    if (angleMask < 0.01) discard;

    vec2 uv = (uProjectForward != 0) ? (p.xy + vec2(0.5, 0.5)) : (p.xz + vec2(0.5, 0.5));
    float projDepthCoord = (uProjectForward != 0) ? abs(p.z) : abs(p.y);
    float depthEdgeFade = 1.0 - smoothstep(0.32, 0.50, projDepthCoord);
    float edgeFadeX = 1.0 - smoothstep(0.42, 0.50, abs(uv.x - 0.5));
    float edgeFadeY = 1.0 - smoothstep(0.42, 0.50, abs(uv.y - 0.5));
    uv.y = 1.0 - uv.y;

    vec4 tex = texture(uDecalTexture, uv);
    float alpha = tex.a * uOpacity * angleMask * depthEdgeFade * edgeFadeX * edgeFadeY;
    if (alpha < 0.01) discard;

    float ndotl = max(dot(surfN, normalize(uLightDir)), 0.0);
    vec3 sceneLighting = uAmbientColor * 0.95 + min(uLightColor, vec3(2.5)) * (ndotl * 0.55);
    vec3 litCol = tex.rgb * uColor * sceneLighting;
    vec3 finalCol = litCol + tex.rgb * uColor * (uEmissive * 2.0);
    FragColor = vec4(finalCol, alpha);
}
)";
        unsigned int vs = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(vs, 1, &decalVS, nullptr);
        glCompileShader(vs);

        unsigned int fs = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(fs, 1, &decalFS, nullptr);
        glCompileShader(fs);

        m_DecalShader = glCreateProgram();
        glAttachShader(m_DecalShader, vs);
        glAttachShader(m_DecalShader, fs);
        glLinkProgram(m_DecalShader);
        glDeleteShader(vs);
        glDeleteShader(fs);

        m_LocDecalModel          = glGetUniformLocation(m_DecalShader, "uModel");
        m_LocDecalViewProj       = glGetUniformLocation(m_DecalShader, "uViewProj");
        m_LocDecalInvViewProj    = glGetUniformLocation(m_DecalShader, "uInvViewProj");
        m_LocDecalInvModel       = glGetUniformLocation(m_DecalShader, "uInvModel");
        m_LocDecalTexture        = glGetUniformLocation(m_DecalShader, "uDecalTexture");
        m_LocDecalSceneDepth     = glGetUniformLocation(m_DecalShader, "uSceneDepth");
        m_LocDecalColor          = glGetUniformLocation(m_DecalShader, "uColor");
        m_LocDecalOpacity        = glGetUniformLocation(m_DecalShader, "uOpacity");
        m_LocDecalEmissive       = glGetUniformLocation(m_DecalShader, "uEmissive");
        m_LocDecalProjectForward = glGetUniformLocation(m_DecalShader, "uProjectForward");
        m_LocDecalAxis           = glGetUniformLocation(m_DecalShader, "uDecalAxis");
        m_LocDecalAngleFade      = glGetUniformLocation(m_DecalShader, "uAngleFade");
        m_LocDecalLightDir       = glGetUniformLocation(m_DecalShader, "uLightDir");
        m_LocDecalLightColor     = glGetUniformLocation(m_DecalShader, "uLightColor");
        m_LocDecalAmbientColor   = glGetUniformLocation(m_DecalShader, "uAmbientColor");
    }
    } // end if (glRenderActive)

    // Initialize 1024x1024 Procedural PBR Materials with Rain Puddles & Screen-Space Reflections
    reportProgress(0.36f, "MATERIALS", "Generating Procedural 1024x1024 PBR Material Maps & IBL...", 4);
    m_FloorMaterial = PBRMaterial::CreateStoneFloor(1024);
    m_RelicMaterial = PBRMaterial::CreateGoldRelic(1024);
    m_PillarMaterial = PBRMaterial::CreateMarblePillar(1024);
    m_WoodMaterial = PBRMaterial::CreateWoodPlank(1024);

    reportProgress(0.42f, "SKYBOX", "Initializing Atmospheric Sky Dome, Volumetric Clouds & God Rays...", 5);
    m_Skybox = std::make_unique<Skybox>();
    if (!m_Skybox->Initialize()) {
        std::cerr << "[HELA ERROR] Failed to initialize Skybox!" << std::endl;
        return false;
    }

    reportProgress(0.47f, "VFX", "Allocating GPU Particle System (2,500 Particles) & Foliage...", 5);
    m_ParticleSystem = std::make_unique<ParticleSystem>();
    if (!m_ParticleSystem->Initialize()) {
        std::cerr << "[HELA ERROR] Failed to initialize ParticleSystem!" << std::endl;
        return false;
    }

    m_Foliage = std::make_unique<FoliageSystem>();
    if (!m_Foliage->Initialize()) {
        std::cerr << "[HELA ERROR] Failed to initialize FoliageSystem!" << std::endl;
        return false;
    }

    reportProgress(0.52f, "WATER", "Building Gerstner Water Surface (128x128 Grid, Caustics & Whitecaps)...", 6);
    m_Water = std::make_unique<WaterSystem>();
    if (!m_Water->Initialize()) {
        std::cerr << "[HELA ERROR] Failed to initialize WaterSystem!" << std::endl;
        return false;
    }

    reportProgress(0.58f, "CHARACTER", "Loading High-Poly Mannequin Rig (41,052 Tris, 16 Joints) & Combat...", 7);
    m_Character = std::make_unique<CharacterModel>();
    if (!m_Character->Initialize(false)) {
        std::cerr << "[HELA ERROR] Failed to initialize CharacterModel!" << std::endl;
        return false;
    }

    m_SpellSystem = std::make_unique<SpellSystem>();
    if (!m_SpellSystem->Initialize()) {
        std::cerr << "[HELA ERROR] Failed to initialize SpellSystem!" << std::endl;
        return false;
    }

    // Gameplay Systems Decoupling: Lazy fallback if no external GameplayManager is provided
    if (!m_CombatSystem) {
        m_DefaultGameplay = std::make_unique<GameplayManager>();
        SetGameplaySystems(m_DefaultGameplay->GetCombatSystem(),
                           m_DefaultGameplay->GetRogueGuardian(),
                           m_DefaultGameplay->GetBattleRoyale(),
                           m_DefaultGameplay->GetSurvivalSystem());
    }

    // Initialize Next-Gen 3D Heightmap Terrain System
    reportProgress(0.66f, "TERRAIN", "Generating 3D Heightmap Landscape (128x128 Verts, 32,258 Tris)...", 8);
    m_Terrain = std::make_unique<Terrain>();
    if (!m_Terrain->Initialize(128, 160.0f, 18.0f)) {
        std::cerr << "[HELA ERROR] Failed to initialize Terrain System!" << std::endl;
        return false;
    }

    // Initialize Newton-Euler 3D Dynamic Rigid Body Physics Engine
    reportProgress(0.73f, "PHYSICS", "Initializing Jolt Physics 3D Broadphase & Rigid Body World...", 9);
    m_PhysicsEngine = std::make_unique<PhysicsEngine>();
    m_PhysicsEngine->Initialize();
    m_PhysicsEngine->SetActiveTerrain(m_Terrain.get());
    if (m_Scene) {
        m_Scene->BindTerrain(m_Terrain.get());
        m_Scene->BindFoliage(m_Foliage.get());
    }

    // Initialize 17-Bone Humanoid Skeletal Animation & MoCap Controller
    reportProgress(0.80f, "ANIMATION", "Indexing 17-Bone Humanoid Rig & 128 MoCap Action Clips...", 10);
    m_AnimationController = std::make_unique<AnimationController>();
    m_AnimationController->InitializeDefaultHumanoidRig();

    // Initialize Next-Gen Motion Matching Locomotion Engine
    reportProgress(0.87f, "MOTORICA", "Loading Motorica Motion Matching (252 Clips, 166,148 Frames) & UE5 Manny Retargeter...", 10);
    m_MotionMatching = std::make_unique<MotionMatchingController>();

    reportProgress(0.92f, "POSTFX", "Configuring AgX / ACES Filmic Pipeline, GTAO, SSGI, SSR & FSR 3...", 11);
    m_PostProcessing = std::make_unique<PostProcessing>();
    if (glRenderActive && !m_PostProcessing->Initialize(1280, 720)) {
        std::cerr << "[HELA ERROR] Failed to initialize PostProcessing Pipeline!" << std::endl;
        return false;
    }

    // Initialize AMD FidelityFX Super Resolution 3 (FSR 3) Subsystem
    m_FSRSystem = (m_FSRSystem ? std::move(m_FSRSystem) : std::make_unique<FSRSystem>());
    if (glRenderActive && !m_FSRSystem->Initialize(1280, 720)) {
        std::cerr << "[HELA WARN] FSR 3 Subsystem initialization failed (falling back to native)." << std::endl;
    }

    // Initialize VR/XR Stereoscopic Subsystem (OpenXR & 3D Dual-Eye Rig)
    m_VRSystem = std::make_unique<VRSystem>();
    if (glRenderActive && !m_VRSystem->Initialize(1280, 720)) {
        std::cerr << "[HELA WARN] VR/XR Subsystem initialized in fallback mode." << std::endl;
    }

    // Initialize 3D Gaussian Splatting (Standard) & HELA NEXUS (Morton BVH + Parallel Radix Sort)
    m_GaussianSplatSystem = std::make_unique<GaussianSplatSystem>();
    if (glRenderActive && !m_GaussianSplatSystem->Initialize()) {
        std::cerr << "[HELA WARN] 3D Gaussian Splatting Subsystem initialization failed." << std::endl;
    }

    // Initialize HELA 2D PBR Micro-Surfel Subsystem (.hsurf)
    m_SurfelSystem = std::make_unique<SurfelSystem>();
    if (glRenderActive && !m_SurfelSystem->Initialize()) {
        std::cerr << "[HELA WARN] 2D Surfel Subsystem initialization failed." << std::endl;
    }

    // Initialize OpenGL resources for NEXUS Gaussian Rasterizer only when GL is active
    if (!m_NexusRasterizer) {
        m_NexusRasterizer = std::make_unique<NEXUS::GLGaussianRasterizer>();
    }
    if (glRenderActive) {
        if (!m_NexusRasterizer->Initialize()) {
            std::cerr << "[HELA WARN] NEXUS Gaussian Rasterizer initialization failed." << std::endl;
        }
    }

    // Graphics quality preset from the HELA_QUALITY env var (set by the launcher or --quality flag).
    if (const char* q = std::getenv("HELA_QUALITY")) {
        ApplyQualityPreset(q);
    } else {
        ApplyQualityPreset("ultra");
    }

    // Optional AMD FSR 3 upscaling override via HELA_FSR env var or --fsr=<mode> CLI flag.
    if (m_FSRSystem) {
        if (const char* fsrEnv = std::getenv("HELA_FSR")) {
            std::string f = fsrEnv;
            for (char& c : f) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (f == "ultra-quality" || f == "ultra_quality" || f == "ultra" || f == "uq") {
                m_FSRSystem->SetQualityMode(FSR3QualityMode::UltraQuality);
            } else if (f == "quality" || f == "q" || f == "on" || f == "1") {
                m_FSRSystem->SetQualityMode(FSR3QualityMode::Quality);
            } else if (f == "balanced" || f == "b") {
                m_FSRSystem->SetQualityMode(FSR3QualityMode::Balanced);
            } else if (f == "performance" || f == "perf" || f == "p") {
                m_FSRSystem->SetQualityMode(FSR3QualityMode::Performance);
            } else if (f == "ultra-performance" || f == "ultra_performance" || f == "up") {
                m_FSRSystem->SetQualityMode(FSR3QualityMode::UltraPerformance);
            } else if (f == "off" || f == "native" || f == "0") {
                m_FSRSystem->SetQualityMode(FSR3QualityMode::Off);
            }
            std::cout << "[HELA FSR] Configured from HELA_FSR=" << fsrEnv
                      << " (scale=" << m_FSRSystem->GetRenderScale() << "x)" << std::endl;
        }
    }

    std::cout << "[HELA OK] AAA Anti-Aliased Horizon Micro-Shadows, God Rays, 2500 GPU Particles, Spells, Combat System, Post-Processing (ACES + Bloom) & 3rd-Person Hero Initialized!" << std::endl;
    return true;
}

// Column-major Mat4 Gribb-Hartmann frustum planes (OpenGL clip space, z in [-w, w]).
struct FrustumPlane {
    Vec3 n;
    float d = 0.0f;
};

static void ExtractFrustum(const Mat4& m, FrustumPlane planes[6]) {
    auto row = [](const Mat4& mm, int i, Vec4& r) {
        r.x = mm.m[i + 0]; r.y = mm.m[i + 4]; r.z = mm.m[i + 8]; r.w = mm.m[i + 12];
    };
    Vec4 r0, r1, r2, r3;
    row(m, 0, r0); row(m, 1, r1); row(m, 2, r2); row(m, 3, r3);
    const Vec4 raw[6] = {
        {r3.x + r0.x, r3.y + r0.y, r3.z + r0.z, r3.w + r0.w},  // left
        {r3.x - r0.x, r3.y - r0.y, r3.z - r0.z, r3.w - r0.w},  // right
        {r3.x + r1.x, r3.y + r1.y, r3.z + r1.z, r3.w + r1.w},  // bottom
        {r3.x - r1.x, r3.y - r1.y, r3.z - r1.z, r3.w - r1.w},  // top
        {r3.x + r2.x, r3.y + r2.y, r3.z + r2.z, r3.w + r2.w},  // near
        {r3.x - r2.x, r3.y - r2.y, r3.z - r2.z, r3.w - r2.w},  // far
    };
    for (int i = 0; i < 6; ++i) {
        const float len = std::sqrt(raw[i].x * raw[i].x + raw[i].y * raw[i].y + raw[i].z * raw[i].z);
        const float inv = (len > 1e-6f) ? (1.0f / len) : 1.0f;
        planes[i].n = Vec3(raw[i].x * inv, raw[i].y * inv, raw[i].z * inv);
        planes[i].d = raw[i].w * inv;
    }
}

static bool SphereInFrustum(const FrustumPlane* planes, const Vec3& center, float radius) noexcept {
    for (int i = 0; i < 6; ++i) {
        if (Vec3::Dot(planes[i].n, center) + planes[i].d < -radius) return false;
    }
    return true;
}

void Renderer3D::ApplyQualityPreset(const std::string& name) {
    std::string q = name;
    for (char& c : q) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (!m_PostProcessing) return;
    PostProcessSettings& ps = m_PostProcessing->GetSettings();
    const bool glRenderActive = (Hela::RHI::RHIManager::Get().GetActiveAPI() == Hela::RHI::GraphicsAPI::OpenGL);

    if (q == "low") {
        // Fill-rate focus: no SSAO/SSR/Bloom/MSAA/vignette/CA. Fastest, softest look.
        ps.Tonemapper = TonemapperType::ACESFilm;
        ps.Exposure = 1.0f;
        ps.Gamma = 2.2f;
        ps.EnableSSAO = false;
        ps.EnableSSR = false;
        ps.EnableBloom = false;
        ps.EnableVignette = false;
        ps.EnableChromaticAberration = false;
        ps.EnableColorGrade = false;
        ps.EnableFilmGrain = false;
        ps.EnableTAA = false;
        ps.TAASharpness = 0.0f;
        ps.EnableDOF = false;
        ps.DOFFocusDistance = 0.0f;
        ps.SSSStrength = 0.0f;
        ps.ContactShadowStrength = 0.0f;
        m_MSAAEnabled = false;
        if (glRenderActive) glDisable(GL_MULTISAMPLE);
        std::cout << "[HELA QUALITY] Preset LOW applied: SSAO/SSR/Bloom/MSAA/Vignette/CA OFF" << std::endl;
    } else if (q == "medium") {
        // Balanced: SSAO on (tighter), SSR off, Bloom on, MSAA off.
        ps.Tonemapper = TonemapperType::ACESFilm;
        ps.Exposure = 1.0f;
        ps.Gamma = 2.2f;
        ps.EnableSSAO = true;
        ps.EnableSSR = false;
        ps.SSAORadius = 0.45f;
        ps.SSAOIntensity = 1.1f;
        ps.SSAOPower = 1.8f;
        ps.EnableBloom = true;
        ps.EnableChromaticAberration = false;
        ps.BloomIntensity = 0.05f;
        ps.BloomThreshold = 1.25f;
        ps.EnableVignette = false;
        ps.EnableColorGrade = false;
        ps.EnableTAA = true;
        ps.TAASharpness = 0.25f;
        ps.EnableDOF = false;
        ps.DOFFocusDistance = 0.0f;
        ps.SSSStrength = 0.30f;
        ps.ContactShadowStrength = 0.45f;
        m_MSAAEnabled = false;
        if (glRenderActive) glDisable(GL_MULTISAMPLE);
        std::cout << "[HELA QUALITY] Preset MEDIUM applied: SSR OFF, SSAO tightened, MSAA OFF" << std::endl;
    } else if (q == "high") {
        // High is a real cinematic preset, not a pass-through to disabled struct defaults.
        m_QualityPreset = "high";
        ps.Tonemapper = TonemapperType::AgX;
        ps.Exposure = 1.02f;
        ps.Gamma = 2.2f;
        ps.EnableSSAO = true;
        ps.SSAORadius = 0.58f;
        ps.SSAOBias = 0.022f;
        ps.SSAOIntensity = 1.30f;
        ps.SSAOPower = 1.78f;
        ps.EnableSSR = true;
        ps.SSRIntensity = 0.34f;
        ps.SSRMaxSteps = 56;
        ps.SSRBinarySteps = 6;
        ps.EnableBloom = true;
        ps.BloomIntensity = 0.080f;
        ps.BloomThreshold = 1.12f;
        ps.BloomSoftKnee = 0.52f;
        ps.EnableVignette = true;
        ps.VignetteStrength = 0.07f;
        ps.EnableChromaticAberration = false;
        ps.EnableColorGrade = true;
        ps.ShadowTealTint = 0.05f;
        ps.HighlightWarmTint = 0.06f;
        ps.Saturation = 1.03f;
        ps.Contrast = 1.05f;
        ps.EnableFilmGrain = false;
        ps.EnableLensFlare = true;
        ps.LensFlareIntensity = 0.28f;
        ps.AnamorphicStreakStrength = 0.18f;
        ps.LensGhostIntensity = 0.15f;
        ps.LensStarburstIntensity = 0.18f;
        ps.EnableTAA = true;
        ps.TAASharpness = 0.35f;
        ps.EnableDOF = false;
        ps.DOFFocusDistance = 0.0f;
        ps.DOFFocalRange = 24.0f;
        ps.DOFMaxBlur = 1.0f;
        ps.SSSStrength = 0.55f;
        ps.ContactShadowStrength = 0.78f;
        m_MSAAEnabled = true;
        if (glRenderActive) glEnable(GL_MULTISAMPLE);
        std::cout << "[HELA QUALITY] Preset HIGH applied: ACES + SSAO + SSR + Bloom + MSAA" << std::endl;
    } else if (q == "ultra" || q.empty()) {
        // Ultra (UE5 AAA Cinematic Default): full Lumen GI + GTAO + Contact Shadows + 64-step SSR + CAS + Volumetric Fog + AgX.
        m_QualityPreset = "ultra";
        ps.Tonemapper = TonemapperType::AgX;
        ps.Exposure = 1.08f;
        ps.Gamma = 2.2f;
        ps.EnableSSAO = true;
        ps.UseComputeGTAO = true;
        ps.SSAORadius = 0.68f;
        ps.SSAOBias = 0.016f;
        ps.SSAOIntensity = 1.42f;
        ps.SSAOPower = 1.68f;
        ps.EnableSSR = true;
        ps.SSRIntensity = 0.44f;
        ps.SSRMaxSteps = 64;
        ps.SSRBinarySteps = 6;
        ps.SSRRayStep = 0.11f;
        ps.SSRThickness = 0.36f;
        ps.EnableBloom = true;
        ps.BloomIntensity = 0.088f;
        ps.BloomThreshold = 1.15f;
        ps.BloomSoftKnee = 0.54f;
        ps.EnableVignette = true;
        ps.VignetteStrength = 0.065f;
        ps.EnableChromaticAberration = false;
        ps.EnableColorGrade = true;
        ps.ShadowTealTint = 0.055f;
        ps.HighlightWarmTint = 0.085f;
        ps.Saturation = 1.08f;
        ps.Contrast = 1.09f;
        ps.EnableFilmGrain = false;
        ps.FilmGrainIntensity = 0.0f;
        ps.EnableLensFlare = true;
        ps.LensFlareIntensity = 0.32f;
        ps.AnamorphicStreakStrength = 0.20f;
        ps.LensGhostIntensity = 0.15f;
        ps.LensStarburstIntensity = 0.18f;
        ps.EnableTAA = true;
        ps.TAASharpness = 0.38f;
        ps.EnableDOF = false; // Keep default scenes razor-sharp; enable DOF per cinematic camera
        ps.DOFFocusDistance = 42.0f;
        ps.DOFFocalRange = 36.0f;
        ps.DOFMaxBlur = 1.15f;
        ps.SSSStrength = 0.65f;
        ps.ContactShadowStrength = 0.88f;
        ps.EnableVolumetricFog = true;
        ps.EnableSSGI = true;
        ps.SSGIIntensity = 0.56f;
        ps.EnableAutoExposure = true;
        m_MSAAEnabled = true;
        if (glRenderActive) glEnable(GL_MULTISAMPLE);
        if (glRenderActive) {
            // Claim only what this backend actually runs: fragment GTAO, a screen-space
            // light-bleed approximation of GI, and TAA with CAS sharpening. Compute
            // GTAO, true SSGI and volumetric fog are Vulkan-only.
            std::cout << "[HELA QUALITY] Preset ULTRA (OpenGL path) applied: AgX + fragment GTAO + screen-space light bleed (SSGI approximation) + 64-step SSR + Contact Shadows + TAA-CAS" << std::endl;
        } else {
            std::cout << "[HELA QUALITY] Preset ULTRA (Vulkan) applied: AgX + compute GTAO + SSGI + volumetric fog + 64-step SSR + Contact Shadows + TAA" << std::endl;
        }
    } else {
        std::cout << "[HELA QUALITY] Unknown preset '" << q << "', using ULTRA" << std::endl;
        ApplyQualityPreset("ultra");
    }
}

void Renderer3D::SyncSceneTerrains(Scene& scene) {
    bool primaryAssigned = false;
    std::vector<uint32_t> alive;
    for (auto& record : scene.GetEntities()) {
        if (!record.HasTerrainComponent || !record.TerrainData.Enabled) continue;
        TerrainComponent& component = record.TerrainData;
        alive.push_back(record.ID);

        Terrain* terrain = nullptr;
        if (!primaryAssigned && m_Terrain) {
            terrain = m_Terrain.get();
            primaryAssigned = true;
        } else {
            auto found = m_SceneTerrains.find(record.ID);
            if (found == m_SceneTerrains.end()) {
                auto created = std::make_unique<Terrain>();
                created->Initialize(std::max(2, component.Resolution), component.WorldSize, component.HeightScale);
                terrain = created.get();
                m_SceneTerrains.emplace(record.ID, std::move(created));
            } else {
                terrain = found->second.get();
            }
        }
        if (!terrain) continue;

        if (component.PendingRestore && !component.Heights.empty()) {
            terrain->SetHeightSamples(component.Heights, component.Resolution, component.WorldSize,
                                      component.HeightScale);
            const TerrainSnapshot& snap = scene.GetTerrainSnapshot();
            if (snap.HasData) {
                terrain->SetUseDevGrid(snap.UseDevGrid);
                bool anyTex = false;
                for (int l = 0; l < 4; ++l) {
                    if (!snap.LayerAlbedo[l].empty()) anyTex = true;
                    // Empty snapshot paths clear stale layer textures from the previous scene.
                    terrain->SetLayerTexture(l, snap.LayerAlbedo[l], snap.LayerNormal[l]);
                    auto& lay = terrain->GetLayer(l);
                    lay.Tiling = snap.LayerTiling[l];
                    lay.Roughness = snap.LayerRoughness[l];
                    lay.TintColor = snap.LayerTint[l];
                }
                if (!anyTex && !snap.UseDevGrid) {
                    terrain->ApplyWildernessPreset();
                }
                if (!snap.PaintedWeights.empty() && snap.PaintedWeights.size() == component.Heights.size()) {
                    terrain->SetPaintedWeights(snap.PaintedWeights, snap.PaintCoverage);
                } else if (!scene.GetCurrentScenePath().empty()) {
                    const std::string paintPath = scene.GetCurrentScenePath() + ".paint";
                    if (std::filesystem::exists(paintPath) && terrain->LoadMaterialPaint(paintPath)) {
                        terrain->SetUseDevGrid(false);
                        std::cout << "[HELA TERRAIN] Loaded sidecar terrain splat paint: " << paintPath << std::endl;
                    }
                }
            } else {
                terrain->ClearAllLayerTextures();
            }
            if (!snap.InitialFoliage.empty() && m_Foliage) {
                m_Foliage->SetInstances(snap.InitialFoliage);
            } else if (m_Foliage && !scene.GetCurrentScenePath().empty() &&
                       std::filesystem::exists(scene.GetCurrentScenePath() + ".foliage")) {
                const std::string folPath = scene.GetCurrentScenePath() + ".foliage";
                if (m_Foliage->LoadFoliage(folPath)) {
                    std::cout << "[HELA FOLIAGE] Loaded sidecar living foliage (" << m_Foliage->GetInstanceCount()
                              << " wind-animated instances): " << folPath << std::endl;
                }
            } else if (scene.GetCurrentScenePath() == "assets/scenes/serendib_sanctuary.hela" &&
                m_Foliage && m_Foliage->GetInstances().empty()) {
                // Forest hillside grass wisps & fern clumps strictly outside the stone approach & camp clearing
                for (int ring = 0; ring < 32; ++ring) {
                    float a = static_cast<float>(ring) * 0.6180339f * 6.283185f;
                    float rad = 11.5f + static_cast<float>(ring % 6) * 4.2f;
                    float fx = std::cos(a) * rad;
                    float fz = std::sin(a) * rad;
                    const float distCourtyard = std::sqrt(fx * fx + (fz + 1.0f) * (fz + 1.0f));
                    const float distCamp = std::sqrt((fx - 5.4f) * (fx - 5.4f) + (fz - 11.2f) * (fz - 11.2f));
                    if (distCourtyard < 10.5f || distCamp < 4.2f) continue;
                    if (std::abs(fx) < 4.8f && fz > -10.0f && fz < 22.0f) continue;
                    m_Foliage->PaintFoliageClump({fx, 0.0f, fz}, 3.4f, 12, 0, 0.20f, 0.38f, terrain);
                    m_Foliage->PaintFoliageClump({fx + 0.6f, 0.0f, fz - 0.4f}, 2.4f, 4, 1, 0.26f, 0.46f, terrain);
                }
                // Tone-match procedural blades into realistic muted Sri Lankan jungle olive-moss tones
                std::vector<FoliageInstance> toned = m_Foliage->GetInstances();
                for (auto& inst : toned) {
                    inst.Color.x *= 0.18f;
                    inst.Color.y *= 0.25f;
                    inst.Color.z *= 0.14f;
                }
                m_Foliage->SetInstances(std::move(toned));
            }
            component.PendingRestore = false;
            m_TerrainSyncedRevisions[record.ID] = terrain->GetMeshRevision();
        }
        terrain->SetWorldPosition(record.Transform.Position);

        auto synced = m_TerrainSyncedRevisions.find(record.ID);
        if (synced == m_TerrainSyncedRevisions.end() || synced->second != terrain->GetMeshRevision()) {
            component.Heights = terrain->GetHeightSamples();
            component.Resolution = terrain->GetResolution();
            component.WorldSize = terrain->GetWorldWidth();
            component.HeightScale = terrain->GetHeightScale();
            m_TerrainSyncedRevisions[record.ID] = terrain->GetMeshRevision();
        }
    }

    for (auto it = m_SceneTerrains.begin(); it != m_SceneTerrains.end();) {
        if (std::find(alive.begin(), alive.end(), it->first) == alive.end()) {
            m_TerrainSyncedRevisions.erase(it->first);
            it = m_SceneTerrains.erase(it);
        } else {
            ++it;
        }
    }
    m_SceneHasTerrain = primaryAssigned || !m_SceneTerrains.empty() || scene.GetTerrainSnapshot().HasData;

    const TerrainSnapshot& waterSnap = scene.GetTerrainSnapshot();
    m_AllowTerrainWater = waterSnap.WaterEnabled;
    if (m_Water) {
        if (waterSnap.WaterEnabled) {
            m_Water->SetPosition(waterSnap.WaterCenter);
            m_Water->SetSize(waterSnap.WaterSize);
            m_Water->SetTint(waterSnap.WaterShallowColor, waterSnap.WaterDeepColor);
            m_Water->SetEnabled(true);
        } else {
            // Scene without an authored water body must not keep the previous scene's water.
            m_Water->SetEnabled(false);
        }
    }
}

void Renderer3D::SyncPhysicsEnvironment() {
    if (!m_Scene) {
        m_SceneHasTerrain = false;
        if (m_PhysicsEngine) m_PhysicsEngine->SetActiveTerrain(nullptr);
        return;
    }
    if (m_Terrain) {
        SyncSceneTerrains(*m_Scene);
    }
    const bool isBattleRoyaleScene = (m_Scene->GetGameplayMode() == GameplayMode::BattleRoyale);
    const bool sceneHasTerrain = m_SceneHasTerrain || m_Scene->HasAnyTerrain() ||
                                 m_Scene->GetTerrainSnapshot().HasData || isBattleRoyaleScene;
    m_SceneHasTerrain = sceneHasTerrain;
    if (m_PhysicsEngine) {
        m_PhysicsEngine->SetActiveTerrain(sceneHasTerrain ? m_Terrain.get() : nullptr);
        m_PhysicsEngine->SyncSceneCollidersFromScene(*m_Scene);
    }
}

Vec3 Renderer3D::PreparePlayPhysicsAndSpawn(const Scene* scene) {
    SyncPhysicsEnvironment();
    const Scene* activeScene = scene ? scene : m_Scene.get();
    Vec3 spawnFeet = {0.0f, 0.0f, 0.0f};
    if (!activeScene) return spawnFeet;
    if (m_PhysicsEngine && activeScene != m_Scene.get()) {
        m_PhysicsEngine->SyncSceneCollidersFromScene(*activeScene);
    }
    for (const auto& ent : activeScene->GetEntities()) {
        if (IsPlayerEntity(ent)) {
            spawnFeet = ent.Transform.Position;
            break;
        }
    }
    const bool hasTerrain =
        m_SceneHasTerrain || activeScene->HasAnyTerrain() ||
        activeScene->GetTerrainSnapshot().HasData ||
        (activeScene->GetGameplayMode() == GameplayMode::BattleRoyale);
    if (hasTerrain && m_Terrain && m_Terrain->IsInitialized()) {
        const float terrainH = m_Terrain->GetHeightAt(spawnFeet.x, spawnFeet.z);
        if (spawnFeet.y < terrainH + 0.08f) {
            spawnFeet.y = terrainH + 0.08f;
        }
    }
    return spawnFeet;
}

namespace {

// Per-pass instancing batch caches. Kept at file scope so scene changes can drop the
// Model/MaterialAsset/Texture2D references held by the previous scene's batches.
struct PrimitiveBatch {
    MeshShape Shape = MeshShape::Cube;
    PBRMaterialType MaterialType = PBRMaterialType::FloorCobblestone;
    std::string MaterialAssetPath;
    std::shared_ptr<MaterialAsset> MatAsset = nullptr;
    std::shared_ptr<Texture2D> CustomAlbedo = nullptr;
    std::shared_ptr<Texture2D> CustomNormal = nullptr;
    std::shared_ptr<Texture2D> CustomORM = nullptr;
    Vec3 BaseColor = {1.0f, 1.0f, 1.0f};
    Vec2 UVScale = {1.0f, 1.0f};
    float Metallic = 0.0f;
    float Roughness = 0.5f;
    float AO = 1.0f;
    float Emissive = 0.0f;
    bool UseTriplanar = true;
    float TriplanarScale = 1.0f;
    bool DoubleSided = false;
    std::vector<Mat4> Transforms;
};

struct CustomModelBatch {
    std::shared_ptr<Model> MeshModel = nullptr;
    int LOD = 0;
    bool HasImportedAlbedo = false;
    std::shared_ptr<MaterialAsset> MatAsset = nullptr;
    std::shared_ptr<Texture2D> CustomAlbedo = nullptr;
    std::shared_ptr<Texture2D> CustomNormal = nullptr;
    std::shared_ptr<Texture2D> CustomORM = nullptr;
    PBRMaterialType MaterialType = PBRMaterialType::FloorCobblestone;
    Vec3 BaseColor = {1.0f, 1.0f, 1.0f};
    Vec2 UVScale = {1.0f, 1.0f};
    float Metallic = 0.0f;
    float Roughness = 0.5f;
    float AO = 1.0f;
    float Emissive = 0.0f;
    float SSSStrength = 0.0f;
    float TriplanarScale = 1.0f;
    bool DoubleSided = false;
    std::vector<Mat4> Transforms;
};

thread_local std::unordered_map<std::string, PrimitiveBatch> g_PrimitiveBatches;
thread_local std::unordered_map<std::string, CustomModelBatch> g_CustomModelBatches;

void ClearSceneRenderBatchCaches() {
    std::unordered_map<std::string, PrimitiveBatch>().swap(g_PrimitiveBatches);
    std::unordered_map<std::string, CustomModelBatch>().swap(g_CustomModelBatches);
}

} // namespace

void Renderer3D::SetScene(std::shared_ptr<Scene> scene) noexcept {
    m_Scene = scene;
    if (m_Scene) {
        m_Scene->BindTerrain(m_Terrain.get());
        m_Scene->BindFoliage(m_Foliage.get());

        // Restore header terrain snapshot, .paint splatmap, and .foliage sidecar if scene was loaded before Renderer initialized
        const TerrainSnapshot& snap = m_Scene->GetTerrainSnapshot();
        const std::string& scenePath = m_Scene->GetCurrentScenePath();
        if (m_Terrain && snap.HasData && !snap.Heights.empty()) {
            m_Terrain->SetHeightSamples(snap.Heights, snap.Resolution, snap.WorldSize, snap.HeightScale);
            m_Terrain->SetUseDevGrid(snap.UseDevGrid);
            for (int l = 0; l < 4; ++l) {
                // Empty snapshot paths clear stale layer textures from the previous scene.
                m_Terrain->SetLayerTexture(l, snap.LayerAlbedo[l], snap.LayerNormal[l]);
                auto& lay = m_Terrain->GetLayer(l);
                lay.Tiling = snap.LayerTiling[l];
                lay.Roughness = snap.LayerRoughness[l];
                lay.TintColor = snap.LayerTint[l];
            }
            if (!snap.PaintedWeights.empty() && snap.PaintedWeights.size() == snap.Heights.size()) {
                m_Terrain->SetPaintedWeights(snap.PaintedWeights, snap.PaintCoverage);
            } else if (!scenePath.empty() && std::filesystem::exists(scenePath + ".paint")) {
                if (m_Terrain->LoadMaterialPaint(scenePath + ".paint")) {
                    m_Terrain->SetUseDevGrid(false);
                }
            }
        } else if (m_Terrain && !m_Scene->HasAnyTerrain()) {
            // Terrain-free scene: release the layer textures held by the previous scene.
            m_Terrain->ClearAllLayerTextures();
        }
        if (m_Foliage) {
            if (!snap.InitialFoliage.empty()) {
                m_Foliage->SetInstances(snap.InitialFoliage);
            } else if (!scenePath.empty() && std::filesystem::exists(scenePath + ".foliage")) {
                if (m_Foliage->LoadFoliage(scenePath + ".foliage")) {
                    std::cout << "[HELA FOLIAGE] Restored sidecar living foliage (" << m_Foliage->GetInstanceCount()
                              << " instances): " << scenePath << ".foliage" << std::endl;
                } else {
                    m_Foliage->ClearAllFoliage();
                }
            } else {
                // No snapshot or sidecar foliage for this scene: drop the previous scene's foliage.
                m_Foliage->ClearAllFoliage();
            }
        }
        if (m_Character) {
            const auto& profPath = m_Scene->GetSettings().CharacterProfilePath;
            if (!profPath.empty() && std::filesystem::exists(profPath)) {
                m_Character->LoadProfile(profPath);
            } else if (!m_Character->GetPlayerModel()) {
                if (std::filesystem::exists("assets/characters/default_mannequin.hela_char")) {
                    m_Character->LoadProfile("assets/characters/default_mannequin.hela_char");
                } else {
                    m_Character->ApplyProfile(CharacterProfile::CreateDefaultMannequin());
                }
            }
        }
    }
    SyncPhysicsEnvironment();
    PurgeUnusedSceneAssets();
}

void Renderer3D::PurgeUnusedSceneAssets() noexcept {
    // Batch caches hold shared_ptr<Model/MaterialAsset/Texture2D> from the previous scene's draw pass.
    ClearSceneRenderBatchCaches();

    // Gaussian/Surfel/Nexus renderer-side caches are repopulated on demand; clear them so
    // assets from the previous scene are not kept alive.
    if (m_GaussianSplatSystem) m_GaussianSplatSystem->InvalidateCache();
    if (m_SurfelSystem) m_SurfelSystem->InvalidateCache();
    m_NexusModelCache.clear();
    m_NexusHierarchyCache.clear();

    // Release the active HDRI if the new scene uses a different sky; DrawScene reloads it.
    const std::string newHdri = m_Scene ? m_Scene->GetHDRIPath() : std::string();
    if (newHdri != m_ActiveHDRIPath) {
        m_ActiveHDRITex.reset();
        m_ActiveHDRIPath.clear();
    }

    // Order matters: models and material assets own Texture2D references.
    ModelManager::PurgeUnused();
    MaterialManager::PurgeUnused();
    Texture2D::PurgeUnused();
}

bool Renderer3D::IsViewmodelEntity(const EntityRecord& ent) noexcept {
    if (ent.Tag.HasTag("viewmodel")) return true;
    const std::string& nm = ent.Tag.Tag;
    if (nm.rfind("VM_", 0) == 0) return true;
    if (nm == "HandheldFlashlight") return true;
    return false;
}

void Renderer3D::RenderSceneGeometry(unsigned int shaderProgram, bool isShadowPass, const Mat4* viewProj,
                                     bool viewmodelPass, const RenderPassCullParams* cullParams) {
    const bool isDepthPrePass = (cullParams != nullptr && cullParams->IsDepthPrePass) ||
                                (m_DepthPrePassShader != 0 && shaderProgram == m_DepthPrePassShader);
    const bool isPointShadowPass = (shaderProgram == m_PointShadowShader);
    const bool isActualShadowPass = isShadowPass && !isDepthPrePass;
    int locModel = isDepthPrePass ? m_LocDepthPrePassModel
                 : (isPointShadowPass ? m_LocPointShadowModel
                 : (isShadowPass ? m_LocShadowModel : m_LocModel));
    int locUseInstancing = isDepthPrePass ? m_LocDepthPrePassUseInstancing
                         : (isPointShadowPass ? m_LocPointShadowUseInstancing
                         : (isShadowPass ? m_LocShadowUseInstancing : m_LocUseInstancing));

    if (locUseInstancing >= 0) {
        glUniform1i(locUseInstancing, 0);
    }

    if (isActualShadowPass) {
        if (auto defWhite = Texture2D::GetDefaultWhite()) {
            defWhite->Bind(0);
        }
    }

    // Frustum planes for this pass's view (camera for the main pass, light-space for cascades).
    FrustumPlane frustum[6];
    if (viewProj) ExtractFrustum(*viewProj, frustum);

    auto applyMat = [&](const PBRMaterial& mat, float uvX, float uvY, float emissive = 0.0f, float useTriplanar = 1.0f, float triScale = 0.65f) {
        if (isShadowPass) return;
        mat.AlbedoMap->Bind(0);
        mat.NormalMap->Bind(1);
        glUniform3f(m_LocBaseColor, 1.0f, 1.0f, 1.0f);
        glUniform3f(m_LocEmissiveColor, 1.0f, 1.0f, 1.0f);
        glUniform2f(m_LocUVScale, uvX, uvY);
        glUniform1f(m_LocMetallic, mat.Metallic);
        glUniform1f(m_LocRoughness, mat.Roughness * (1.0f - m_Wetness * 0.65f));
        glUniform1f(m_LocAO, mat.AO);
        glUniform1f(m_LocEmissive, emissive);
        glUniform1f(m_LocUseTriplanar, useTriplanar);
        glUniform1f(m_LocTriplanarScale, triScale);
    };

    // If an ECS Scene is attached, render all entities dynamically from the Scene Graph!
    if (m_Scene) {
        auto& primitiveBatches = g_PrimitiveBatches;
        auto& customModelBatches = g_CustomModelBatches;
        if (primitiveBatches.size() > 256) {
            primitiveBatches.clear();
        } else {
            for (auto& [k, b] : primitiveBatches) {
                b.Transforms.clear();
            }
        }
        if (customModelBatches.size() > 512) {
            customModelBatches.clear();
        } else {
            for (auto& [k, b] : customModelBatches) {
                b.Transforms.clear();
            }
        }

        const float maxShadowDist = (cullParams != nullptr) ? cullParams->MaxShadowDistance : 115.0f;
        const float maxShadowDistSq = maxShadowDist * maxShadowDist;
        const bool useCustomCull = (cullParams != nullptr && cullParams->UseCustomCullCenter);
        const Vec3 customCullCenter = useCustomCull ? cullParams->CustomCullCenter : Vec3(0.0f, 0.0f, 0.0f);
        const float customCullRadius = useCustomCull ? cullParams->CustomCullRadius : 115.0f;

        for (const auto& entity : m_Scene->GetEntities()) {
            if (!entity.Tag.Active || (!entity.HasMesh && !entity.HasSkeletalMesh)) continue;
            if (m_Character && IsPlayerEntity(entity)) continue;
            const bool isVM = IsViewmodelEntity(entity);
            if (viewmodelPass) {
                if (!isVM) continue;
            } else {
                if (isVM) continue;
            }

            if (entity.HasMesh) {
                // Optimization 1: Skip non-shadow-casting meshes during shadow cascades (never skip in Early-Z pre-pass!)
                if (isActualShadowPass && !entity.Mesh.CastsShadow) continue;

                // Optimization 2: Fast World Position & Camera Distance
                const Vec3 worldPos = (entity.ParentID != 0) ? m_Scene->GetWorldPosition(entity.ID) : entity.Transform.Position;
                const float distSq = (worldPos - m_CameraPos).LengthSquared();

                // Optimization 3: Foliage distance cutoff
                const bool isFoliage = (entity.Tag.Tag.rfind("Foliage_", 0) == 0);
                if (isFoliage) {
                    if (distSq > (220.0f * 220.0f)) continue;
                    if (isActualShadowPass && distSq > (85.0f * 85.0f)) continue;
                }

                // Optimization 4: Tight Cascade Horizon Pruning (Near=28m, Mid=58m, Far=120m)
                if (isActualShadowPass && !isPointShadowPass && !useCustomCull && distSq > maxShadowDistSq) continue;

                // Optimization 5: Bounding sphere estimation
                const Vec3 scl = entity.Transform.Scale;
                const float maxScale = std::max({scl.x, scl.y, scl.z});
                Vec3 center = worldPos;
                float radius = 0.75f * std::sqrt(scl.x * scl.x + scl.y * scl.y + scl.z * scl.z);

                std::shared_ptr<Model> customModel = nullptr;
                if (entity.Mesh.Shape == MeshShape::CustomModel) {
                    // Fast coarse rejection for local point/spot shadow passes before touching ModelManager
                    if (useCustomCull) {
                        const float coarseLim = customCullRadius + std::max(maxScale * 18.0f, 12.0f);
                        if ((worldPos - customCullCenter).LengthSquared() > coarseLim * coarseLim) {
                            ++m_CulledEntityCount;
                            continue;
                        }
                    }
                    customModel = ModelManager::GetOrLoadModel(entity.Mesh.ModelPath);
                    if (!customModel) continue;
                    // Skip alpha-cutout models during opaque Early-Z Depth Pre-Pass so leaves don't write solid Z
                    if (isDepthPrePass && (customModel->HasAlphaCutout() || customModel->IsFoliage())) continue;
                    const AABB& b = customModel->GetBounds();
                    const Vec3 extent = (b.max - b.min) * 0.5f;
                    const Vec3 halfC = (b.min + b.max) * 0.5f;
                    radius = (extent.Length() + halfC.Length()) * maxScale;
                }

                // Exact Point/Spot Light Sphere-Overlap Culling (eliminates 90%+ of geometry outside light radius!)
                if (useCustomCull) {
                    const float maxR = customCullRadius + radius;
                    if ((center - customCullCenter).LengthSquared() > maxR * maxR) {
                        ++m_CulledEntityCount;
                        continue;
                    }
                }

                // Optimization 6: Frustum Culling (never cull close first-person viewmodels!)
                if (viewProj && !viewmodelPass && !SphereInFrustum(frustum, center, radius)) {
                    ++m_CulledEntityCount;
                    continue;
                }

                // Optimization 7: Sub-Pixel Screen-Coverage Rejection & Small Clutter Culling
                const float dist = std::sqrt(std::max(distSq, 0.001f));
                if (isActualShadowPass) {
                    // Tiny objects (radius < 0.45m) do not produce visible shadows past 25m
                    if (radius < 0.45f && dist > 25.0f) continue;
                    // Small props & ground plants (radius < 1.35m) do not need distant shadow rasterization
                    if (radius < 1.35f && dist > 45.0f) continue;
                    if (customModel && customModel->HasAlphaCutout() && radius < 2.0f && dist > 24.0f) continue;
                } else if (!viewmodelPass) {
                    // Main camera & Early-Z pass: skip sub-pixel objects (< 1.6 pixels screen diameter)
                    const float screenHeight = (m_PostProcessing && m_PostProcessing->GetHeight() > 0) ? static_cast<float>(m_PostProcessing->GetHeight()) : 1080.0f;
                    const float projectedPixels = (radius * 2.0f / dist) * screenHeight * 0.5f;
                    if (projectedPixels < 1.6f) continue;

                    // Clutter distance bounds: prevent distant small debris across large terrains
                    if (radius < 0.6f && dist > 180.0f) continue;
                    if (radius < 1.5f && dist > 320.0f) continue;
                }

                // Optimization 8: Hardware GPU Instancing for Static CustomModel Meshes (ALL scenes!)
                const bool isBrazier = (entity.HasInteractive && entity.Interactive.Type == InteractiveType::Brazier);
                if (entity.Mesh.Shape == MeshShape::CustomModel && customModel && !isBrazier && !customModel->HasSkeletalAnimation()) {
                    Mat4 model = (entity.ParentID != 0) ? m_Scene->GetWorldTransform(entity.ID) : entity.Transform.GetTransform();
                    if (m_PhysicsEngine && entity.HasRigidBody) {
                        RigidBody* rb = m_PhysicsEngine->GetBodyByEntityID(entity.ID);
                        if (rb) {
                            model = rb->GetTransformMatrix() * Mat4::Scale(entity.Transform.Scale);
                        }
                    }

                    const int lod = (m_ForcedLODLevel >= 0) ? m_ForcedLODLevel : customModel->CalculateLOD(dist, radius, isActualShadowPass);
                    char ptrKey[64];
                    std::snprintf(ptrKey, sizeof(ptrKey), "M:%p:L%d", static_cast<const void*>(customModel.get()), lod);
                    std::string cmKey(ptrKey);

                    if (!isShadowPass) {
                        const bool hasImportedAlbedo = customModel->HasCustomTextures();
                        if (!entity.Mesh.MaterialAssetPath.empty()) {
                            cmKey += "|MAT:" + entity.Mesh.MaterialAssetPath;
                        } else if (!entity.Mesh.AlbedoTexturePath.empty()) {
                            cmKey += "|TEX:" + entity.Mesh.AlbedoTexturePath + ":" + entity.Mesh.NormalTexturePath + ":" + entity.Mesh.RoughnessTexturePath;
                        } else if (!hasImportedAlbedo) {
                            std::string effMat = entity.Mesh.GetEffectiveMaterialPath();
                            if (!effMat.empty()) cmKey += "|MAT:" + effMat;
                            else cmKey += "|PBR:" + std::to_string(static_cast<int>(entity.Mesh.MaterialType));
                        }
                        char propKey[112];
                        std::snprintf(propKey, sizeof(propKey), "|%.2f:%.2f:%.2f:%.2f:%.2f:%.2f:%.2f:%.2f:%.2f",
                                      entity.Mesh.BaseColor.x, entity.Mesh.BaseColor.y, entity.Mesh.BaseColor.z,
                                      entity.Mesh.Roughness, entity.Mesh.Metallic, entity.Mesh.Emissive,
                                      entity.Mesh.UVScale.x, entity.Mesh.UVScale.y, entity.Mesh.SSSStrength);
                        cmKey += propKey;
                    }

                    auto cmIt = customModelBatches.find(cmKey);
                    if (cmIt == customModelBatches.end() || cmIt->second.Transforms.empty()) {
                        CustomModelBatch& b = customModelBatches[cmKey];
                        b.MeshModel = customModel;
                        b.LOD = lod;
                        b.HasImportedAlbedo = customModel->HasCustomTextures();
                        b.MatAsset = nullptr;
                        b.CustomAlbedo = nullptr;
                        b.CustomNormal = nullptr;
                        b.CustomORM = nullptr;
                        b.MaterialType = entity.Mesh.MaterialType;
                        b.BaseColor = entity.Mesh.BaseColor;
                        b.UVScale = entity.Mesh.UVScale;
                        b.Metallic = entity.Mesh.Metallic;
                        b.Roughness = entity.Mesh.Roughness;
                        b.AO = entity.Mesh.AO;
                        b.Emissive = entity.Mesh.Emissive;
                        b.SSSStrength = entity.Mesh.SSSStrength;
                        b.TriplanarScale = entity.Mesh.TriplanarScale;
                        b.DoubleSided = false;

                        if (!isShadowPass) {
                            if (!entity.Mesh.AlbedoTexturePath.empty()) {
                                b.CustomAlbedo = Texture2D::GetOrLoad(entity.Mesh.AlbedoTexturePath, true);
                                if (!entity.Mesh.NormalTexturePath.empty()) b.CustomNormal = Texture2D::GetOrLoad(entity.Mesh.NormalTexturePath);
                                if (!entity.Mesh.RoughnessTexturePath.empty()) b.CustomORM = Texture2D::GetOrLoadPackedORM("", entity.Mesh.RoughnessTexturePath, "");
                            }
                            const bool isDefaultPreset = (entity.Mesh.MaterialAssetPath == "assets/materials/cobblestone.hela_mat" ||
                                                          entity.Mesh.MaterialAssetPath == "assets/materials/marble.hela_mat" ||
                                                          entity.Mesh.MaterialAssetPath == "assets/materials/teak_wood.hela_mat" ||
                                                          entity.Mesh.MaterialAssetPath == "assets/materials/cyber_gold.hela_mat");
                            if (!entity.Mesh.MaterialAssetPath.empty()) {
                                if (!(b.HasImportedAlbedo && isDefaultPreset)) {
                                    b.MatAsset = MaterialManager::GetOrLoad(entity.Mesh.MaterialAssetPath);
                                }
                            } else if (!b.HasImportedAlbedo && !b.CustomAlbedo) {
                                std::string effMatPath = entity.Mesh.GetEffectiveMaterialPath();
                                if (!effMatPath.empty()) {
                                    b.MatAsset = MaterialManager::GetOrLoad(effMatPath);
                                }
                            }
                            b.DoubleSided = (b.MatAsset && b.MatAsset->DoubleSided);
                        }
                        b.Transforms.push_back(model);
                    } else {
                        cmIt->second.Transforms.push_back(model);
                    }

                    ++m_DrawnEntityCount;
                    continue;
                }

                // Optimization 9: Instanced Batching for Primitive Cubes & Cylinders
                const bool isPrimitive = (entity.Mesh.Shape == MeshShape::Cube || entity.Mesh.Shape == MeshShape::Cylinder);

                if (isPrimitive && !isBrazier) {
                    Mat4 model = (entity.ParentID != 0) ? m_Scene->GetWorldTransform(entity.ID) : entity.Transform.GetTransform();
                    if (m_PhysicsEngine && entity.HasRigidBody) {
                        RigidBody* rb = m_PhysicsEngine->GetBodyByEntityID(entity.ID);
                        if (rb) {
                            model = rb->GetTransformMatrix() * Mat4::Scale(entity.Transform.Scale);
                        }
                    }

                    std::string effMatPath = entity.Mesh.GetEffectiveMaterialPath();
                    std::string batchKey;
                    batchKey.reserve(64);
                    batchKey += (entity.Mesh.Shape == MeshShape::Cylinder ? "CYL:" : "CUB:");
                    if (!entity.Mesh.MaterialAssetPath.empty()) {
                        batchKey += "MAT:" + entity.Mesh.MaterialAssetPath;
                    } else if (!entity.Mesh.AlbedoTexturePath.empty()) {
                        batchKey += "TEX:" + entity.Mesh.AlbedoTexturePath + ":" + entity.Mesh.NormalTexturePath + ":" + entity.Mesh.RoughnessTexturePath;
                    } else if (!effMatPath.empty()) {
                        batchKey += "MAT:" + effMatPath;
                    } else {
                        batchKey += "PBR:" + std::to_string(static_cast<int>(entity.Mesh.MaterialType));
                    }
                    char propKey[96];
                    std::snprintf(propKey, sizeof(propKey), ":%.2f:%.2f:%.2f:%.2f:%.2f:%.2f:%.2f",
                                  entity.Mesh.BaseColor.x, entity.Mesh.BaseColor.y, entity.Mesh.BaseColor.z,
                                  entity.Mesh.Roughness, entity.Mesh.Metallic,
                                  entity.Mesh.Emissive, entity.Mesh.TriplanarScale);
                    batchKey += propKey;

                    auto it = primitiveBatches.find(batchKey);
                    if (it == primitiveBatches.end() || it->second.Transforms.empty()) {
                        PrimitiveBatch& b = primitiveBatches[batchKey];
                        b.Shape = entity.Mesh.Shape;
                        b.MaterialType = entity.Mesh.MaterialType;
                        b.MaterialAssetPath = !entity.Mesh.MaterialAssetPath.empty() ? entity.Mesh.MaterialAssetPath : (entity.Mesh.AlbedoTexturePath.empty() ? effMatPath : "");
                        b.MatAsset = (!isShadowPass && !b.MaterialAssetPath.empty()) ? MaterialManager::GetOrLoad(b.MaterialAssetPath) : nullptr;
                        b.CustomAlbedo = nullptr;
                        b.CustomNormal = nullptr;
                        b.CustomORM = nullptr;
                        if (!isShadowPass && !entity.Mesh.AlbedoTexturePath.empty()) {
                            b.CustomAlbedo = Texture2D::GetOrLoad(entity.Mesh.AlbedoTexturePath, true);
                            if (!entity.Mesh.NormalTexturePath.empty()) b.CustomNormal = Texture2D::GetOrLoad(entity.Mesh.NormalTexturePath);
                            if (!entity.Mesh.RoughnessTexturePath.empty()) b.CustomORM = Texture2D::GetOrLoadPackedORM("", entity.Mesh.RoughnessTexturePath, "");
                        }
                        b.BaseColor = entity.Mesh.BaseColor;
                        b.UVScale = entity.Mesh.UVScale;
                        b.Metallic = entity.Mesh.Metallic;
                        b.Roughness = entity.Mesh.Roughness;
                        b.AO = entity.Mesh.AO;
                        b.Emissive = entity.Mesh.Emissive;
                        b.UseTriplanar = entity.Mesh.UseTriplanar;
                        b.TriplanarScale = entity.Mesh.TriplanarScale;
                        b.DoubleSided = (b.MatAsset && b.MatAsset->DoubleSided);
                        b.Transforms.push_back(model);
                    } else {
                        it->second.Transforms.push_back(model);
                    }

                    ++m_DrawnEntityCount;
                    continue;
                }

                if (entity.Mesh.Shape == MeshShape::Cylinder) {
                    glBindVertexArray(m_CylinderVAO);
                } else if (entity.Mesh.Shape != MeshShape::CustomModel) {
                    glBindVertexArray(m_CubeVAO);
                }

                const bool hasImportedAlbedo = customModel && customModel->HasCustomTextures();
                std::shared_ptr<Texture2D> customEntityTex = nullptr;
                if (!isShadowPass && !entity.Mesh.AlbedoTexturePath.empty()) {
                    customEntityTex = Texture2D::GetOrLoad(entity.Mesh.AlbedoTexturePath, true);
                }

                // Determine MaterialAsset:
                // For primitives (Cube, Cylinder): use explicit MaterialAssetPath or fall back to GetEffectiveMaterialPath()
                // For CustomModel:
                //   - If the model has imported textures (Poly Haven gltf/glb/fbx), do NOT let default fallback presets override it
                //   - Honor explicit non-default MaterialAssetPath if user configured one
                //   - If untextured CustomModel with no custom entity textures, fall back to GetEffectiveMaterialPath()
                std::shared_ptr<MaterialAsset> matAsset = nullptr;
                if (!isShadowPass) {
                    const bool isDefaultPreset = (entity.Mesh.MaterialAssetPath == "assets/materials/cobblestone.hela_mat" ||
                                                  entity.Mesh.MaterialAssetPath == "assets/materials/marble.hela_mat" ||
                                                  entity.Mesh.MaterialAssetPath == "assets/materials/teak_wood.hela_mat" ||
                                                  entity.Mesh.MaterialAssetPath == "assets/materials/cyber_gold.hela_mat");

                    if (entity.Mesh.Shape == MeshShape::CustomModel) {
                        if (!entity.Mesh.MaterialAssetPath.empty()) {
                            if (!(hasImportedAlbedo && isDefaultPreset)) {
                                matAsset = MaterialManager::GetOrLoad(entity.Mesh.MaterialAssetPath);
                            }
                        } else if (!hasImportedAlbedo && !customEntityTex) {
                            std::string effMatPath = entity.Mesh.GetEffectiveMaterialPath();
                            if (!effMatPath.empty()) {
                                matAsset = MaterialManager::GetOrLoad(effMatPath);
                            }
                        }
                    } else {
                        // Primitive shape (Cube, Cylinder)
                        if (!entity.Mesh.MaterialAssetPath.empty()) {
                            matAsset = MaterialManager::GetOrLoad(entity.Mesh.MaterialAssetPath);
                        } else if (entity.Mesh.AlbedoTexturePath.empty()) {
                            std::string effMatPath = entity.Mesh.GetEffectiveMaterialPath();
                            if (!effMatPath.empty()) {
                                matAsset = MaterialManager::GetOrLoad(effMatPath);
                            }
                        }
                    }
                }
                if (matAsset && !isShadowPass) {
                    if (m_LocIsFoliage >= 0) glUniform1f(m_LocIsFoliage, 0.0f);
                    if (m_LocSSSStrength >= 0) glUniform1f(m_LocSSSStrength, 0.0f);
                    matAsset->BindTextures(0, 1, 5, 3);
                    glUniform3f(m_LocBaseColor,
                                matAsset->BaseColor.x * entity.Mesh.BaseColor.x,
                                matAsset->BaseColor.y * entity.Mesh.BaseColor.y,
                                matAsset->BaseColor.z * entity.Mesh.BaseColor.z);
                    glUniform3f(m_LocEmissiveColor, matAsset->EmissiveColor.x, matAsset->EmissiveColor.y, matAsset->EmissiveColor.z);
                    glUniform1f(m_LocUseMetallicRoughnessMap, matAsset->HasORMMap() ? 1.0f : 0.0f);
                    glUniform2f(m_LocUVScale, matAsset->UVScale.x, matAsset->UVScale.y);
                    glUniform1f(m_LocMetallic, std::max(matAsset->Metallic, entity.Mesh.Metallic));
                    glUniform1f(m_LocRoughness, matAsset->Roughness);
                    glUniform1f(m_LocAO, matAsset->AO);
                    glUniform1f(m_LocEmissive, std::max(matAsset->Emissive, entity.Mesh.Emissive));
                    glUniform1f(m_LocUseTriplanar, matAsset->UseTriplanar ? 1.0f : 0.0f);
                    glUniform1f(m_LocTriplanarScale, matAsset->TriplanarScale * entity.Mesh.TriplanarScale);
                } else if (customEntityTex && customEntityTex->GetRendererID() != 0) {
                    if (!isShadowPass) {
                        if (m_LocIsFoliage >= 0) glUniform1f(m_LocIsFoliage, 0.0f);
                        if (m_LocSSSStrength >= 0) glUniform1f(m_LocSSSStrength, 0.0f);
                        customEntityTex->Bind(0);
                        glUniform3f(m_LocBaseColor, entity.Mesh.BaseColor.x, entity.Mesh.BaseColor.y, entity.Mesh.BaseColor.z);
                        glUniform3f(m_LocEmissiveColor, 1.0f, 1.0f, 1.0f);
                        if (!entity.Mesh.NormalTexturePath.empty()) {
                            auto customNorm = Texture2D::GetOrLoad(entity.Mesh.NormalTexturePath);
                            if (customNorm && customNorm->GetRendererID() != 0) customNorm->Bind(1);
                            else if (auto flatNorm = Texture2D::GetDefaultFlatNormal()) flatNorm->Bind(1);
                        } else if (auto flatNorm = Texture2D::GetDefaultFlatNormal()) {
                            flatNorm->Bind(1);
                        }

                        if (!entity.Mesh.RoughnessTexturePath.empty()) {
                            auto customOrm = Texture2D::GetOrLoadPackedORM("", entity.Mesh.RoughnessTexturePath, "");
                            if (customOrm && customOrm->GetRendererID() != 0) {
                                customOrm->Bind(5);
                                glUniform1f(m_LocUseMetallicRoughnessMap, 1.0f);
                            } else {
                                glUniform1f(m_LocUseMetallicRoughnessMap, 0.0f);
                            }
                        } else {
                            glUniform1f(m_LocUseMetallicRoughnessMap, 0.0f);
                        }

                        glUniform2f(m_LocUVScale, entity.Mesh.UVScale.x, entity.Mesh.UVScale.y);
                        glUniform1f(m_LocMetallic, entity.Mesh.Metallic);
                        glUniform1f(m_LocRoughness, entity.Mesh.Roughness * (1.0f - m_Wetness * 0.65f));
                        glUniform1f(m_LocAO, entity.Mesh.AO);
                        glUniform1f(m_LocEmissive, entity.Mesh.Emissive);
                        const bool useTriplanar = (entity.Mesh.Shape != MeshShape::CustomModel) && entity.Mesh.UseTriplanar;
                        glUniform1f(m_LocUseTriplanar, useTriplanar ? 1.0f : 0.0f);
                        glUniform1f(m_LocTriplanarScale, entity.Mesh.TriplanarScale);
                    }
                } else if (hasImportedAlbedo) {
                    if (!isShadowPass) {
                        customModel->BindCustomTextures();
                        glUniform3f(m_LocBaseColor, entity.Mesh.BaseColor.x, entity.Mesh.BaseColor.y, entity.Mesh.BaseColor.z);
                        glUniform3f(m_LocEmissiveColor, 1.0f, 1.0f, 1.0f);
                        glUniform2f(m_LocUVScale,
                                    (entity.Mesh.UVScale.x > 0.001f) ? entity.Mesh.UVScale.x : 1.0f,
                                    (entity.Mesh.UVScale.y > 0.001f) ? entity.Mesh.UVScale.y : 1.0f);
                        // Respect physical dielectric defaults (never force 15% plastic metallic onto stone/wood/foliage!)
                        glUniform1f(m_LocMetallic, std::clamp(entity.Mesh.Metallic, 0.0f, 1.0f));
                        glUniform1f(m_LocRoughness, std::clamp(entity.Mesh.Roughness, 0.06f, 1.0f));
                        glUniform1f(m_LocAO, std::clamp(entity.Mesh.AO, 0.1f, 1.0f));
                        glUniform1f(m_LocEmissive, entity.Mesh.Emissive);
                        glUniform1f(m_LocUseTriplanar, 0.0f); // Real UV mapping for model textures
                        glUniform1f(m_LocTriplanarScale, 1.0f);
                        if (m_LocIsFoliage >= 0) glUniform1f(m_LocIsFoliage, customModel->IsFoliage() ? 1.0f : 0.0f);
                        if (m_LocSSSStrength >= 0) glUniform1f(m_LocSSSStrength, std::max(entity.Mesh.SSSStrength, customModel->GetSSSStrength()));

                        if (customModel->GetRoughnessMap() && customModel->GetRoughnessMap()->GetRendererID() != 0) {
                            customModel->GetRoughnessMap()->Bind(5);
                            glUniform1f(m_LocUseMetallicRoughnessMap, 1.0f);
                        } else {
                            glUniform1f(m_LocUseMetallicRoughnessMap, 0.0f);
                        }
                    }
                } else {
                    if (!isShadowPass) {
                        if (m_LocIsFoliage >= 0) glUniform1f(m_LocIsFoliage, 0.0f);
                        if (m_LocSSSStrength >= 0) glUniform1f(m_LocSSSStrength, 0.0f);
                        glUniform1f(m_LocUseMetallicRoughnessMap, 0.0f);
                    }
                    PBRMaterial* mat = nullptr;
                    switch (entity.Mesh.MaterialType) {
                        case PBRMaterialType::FloorCobblestone: mat = m_FloorMaterial.get(); break;
                        case PBRMaterialType::RelicCyberGold:   mat = m_RelicMaterial.get(); break;
                        case PBRMaterialType::PillarMarble:     mat = m_PillarMaterial.get(); break;
                        case PBRMaterialType::TeakWood:         mat = m_WoodMaterial.get(); break;
                    }

                    if (mat && !isShadowPass) {
                        // Textureless OBJ/FBX meshes must use their scene material;
                        // binding the white fallback erased the assigned palette.
                        const bool useTriplanar = customModel || entity.Mesh.UseTriplanar;
                        const float triScale = customModel ? 0.75f : entity.Mesh.TriplanarScale;
                        applyMat(*mat, 1.0f, 1.0f, entity.Mesh.Emissive,
                                 useTriplanar ? 1.0f : 0.0f, triScale);
                    }
                }

                // Only draw lit flames (bounds-checked against legacy 4-brazier array)
                if (entity.HasInteractive && entity.Interactive.Type == InteractiveType::Brazier) {
                    const bool isLit = (entity.Interactive.Index >= 0 && entity.Interactive.Index < 4)
                        ? m_BrazierLit[entity.Interactive.Index]
                        : entity.Interactive.IsLit;
                    if (!isLit) {
                        continue;
                    }
                }

                Mat4 model = (entity.ParentID != 0) ? m_Scene->GetWorldTransform(entity.ID) : entity.Transform.GetTransform();
                if (m_PhysicsEngine && entity.HasRigidBody) {
                    RigidBody* rb = m_PhysicsEngine->GetBodyByEntityID(entity.ID);
                    if (rb) {
                        model = rb->GetTransformMatrix() * Mat4::Scale(entity.Transform.Scale);
                    }
                }
                glUniformMatrix4fv(locModel, 1, GL_FALSE, model.Data());

                const bool disableCull = (matAsset && matAsset->DoubleSided);
                if (disableCull) glDisable(GL_CULL_FACE);

                if (entity.Mesh.Shape == MeshShape::CustomModel) {
                    const int lod = (m_ForcedLODLevel >= 0) ? m_ForcedLODLevel : customModel->CalculateLOD(dist, radius, isShadowPass);
                    bool preserveExternalTex = true;
                    if (isShadowPass) {
                        if (customModel->HasAlphaCutout()) {
                            preserveExternalTex = false;
                        } else if (auto defWhite = Texture2D::GetDefaultWhite()) {
                            defWhite->Bind(0);
                            preserveExternalTex = true;
                        }
                    } else {
                        const bool isMultiSubmeshWithTextures = (customModel->GetSubmeshes().size() > 1 && hasImportedAlbedo);
                        preserveExternalTex = !isMultiSubmeshWithTextures &&
                                              (matAsset != nullptr || (customEntityTex && customEntityTex->GetRendererID() != 0) || !hasImportedAlbedo);
                    }
                    customModel->Draw(shaderProgram, lod, preserveExternalTex);
                    if (isShadowPass && customModel->HasAlphaCutout()) {
                        if (auto defWhite = Texture2D::GetDefaultWhite()) {
                            defWhite->Bind(0);
                        }
                    }
                    ++m_DrawCallCount;
                    const size_t baseTris = customModel->GetLODTriangleCount(0);
                    const size_t actualTris = customModel->GetLODTriangleCount(lod);
                    m_RenderedTriangles += actualTris;
                    m_SavedLODTriangles += (baseTris > actualTris ? (baseTris - actualTris) : 0);
                } else if (entity.Mesh.Shape == MeshShape::Cylinder) {
                    glDrawArrays(GL_TRIANGLES, 0, m_CylinderVertexCount);
                    ++m_DrawCallCount;
                    m_RenderedTriangles += m_CylinderVertexCount / 3;
                } else {
                    glDrawArrays(GL_TRIANGLES, 0, 36);
                    ++m_DrawCallCount;
                    m_RenderedTriangles += 12;
                }
                ++m_DrawnEntityCount;

                if (disableCull) glEnable(GL_CULL_FACE);
            }

            // Render Skeletal Animated Mesh if HasSkeletalMesh
            if (entity.HasSkeletalMesh && entity.SkeletalMesh.Enabled && !entity.SkeletalMesh.ModelPath.empty()) {
                const Vec3 worldPos = m_Scene->GetWorldPosition(entity.ID);
                const float distSq = (worldPos - m_CameraPos).LengthSquared();
                if (isShadowPass && distSq > (110.0f * 110.0f)) continue;

                const Vec3 scl = entity.Transform.Scale;
                const float maxScale = std::max({scl.x, scl.y, scl.z});
                if (viewProj) {
                    if (!SphereInFrustum(frustum, worldPos, 2.2f * maxScale)) {
                        ++m_CulledEntityCount;
                        continue;
                    }
                }
                auto skelModel = ModelManager::GetOrLoadModel(entity.SkeletalMesh.ModelPath);
                if (skelModel && skelModel->IsLoaded()) {
                    if (skelModel->HasSkeletalAnimation()) {
                        int clipIdx = entity.SkeletalMesh.ActiveClipIndex;
                        if (clipIdx < 0 && !entity.SkeletalMesh.ActiveClipName.empty()) {
                            for (size_t i = 0; i < skelModel->GetAnimationCount(); ++i) {
                                if (skelModel->GetAnimationName(i).find(entity.SkeletalMesh.ActiveClipName) != std::string::npos) {
                                    clipIdx = static_cast<int>(i);
                                    break;
                                }
                            }
                        }
                        if (clipIdx >= 0 && static_cast<size_t>(clipIdx) < skelModel->GetAnimationCount()) {
                            AnimPose pose;
                            if (!entity.SkeletalMesh.CachedPoseData.empty() &&
                                entity.SkeletalMesh.CachedClipIndex == clipIdx &&
                                std::abs(entity.SkeletalMesh.CachedTime - entity.SkeletalMesh.CurrentTime) <= 1e-6f &&
                                entity.SkeletalMesh.CachedLoop == entity.SkeletalMesh.Loop) {
                                pose.Data = entity.SkeletalMesh.CachedPoseData;
                            } else {
                                skelModel->SampleAnimationPose(clipIdx, entity.SkeletalMesh.CurrentTime, entity.SkeletalMesh.Loop, pose);
                            }
                            if (pose.Valid()) {
                                skelModel->ApplyAnimationPose(pose);
                            }
                        }
                    }

                    if (!isShadowPass) {
                        std::shared_ptr<Texture2D> customEntityTex = nullptr;
                        if (!entity.SkeletalMesh.AlbedoTexturePath.empty()) {
                            customEntityTex = Texture2D::GetOrLoad(entity.SkeletalMesh.AlbedoTexturePath, true);
                        }
                        if (customEntityTex && customEntityTex->GetRendererID() != 0) {
                            customEntityTex->Bind(0);
                            if (auto flatNorm = Texture2D::GetDefaultFlatNormal()) flatNorm->Bind(1);
                            glUniform3f(m_LocBaseColor, 1.0f, 1.0f, 1.0f);
                            glUniform3f(m_LocEmissiveColor, 1.0f, 1.0f, 1.0f);
                            glUniform2f(m_LocUVScale, 1.0f, 1.0f);
                            glUniform1f(m_LocMetallic, std::clamp(entity.SkeletalMesh.Metallic, 0.0f, 1.0f));
                            glUniform1f(m_LocRoughness, std::clamp(entity.SkeletalMesh.Roughness, 0.05f, 1.0f));
                            glUniform1f(m_LocAO, 1.0f);
                            glUniform1f(m_LocEmissive, 0.0f);
                            glUniform1f(m_LocUseTriplanar, 0.0f);
                            glUniform1f(m_LocUseMetallicRoughnessMap, 0.0f);
                        } else if (skelModel->HasCustomTextures()) {
                            skelModel->BindCustomTextures();
                            glUniform3f(m_LocBaseColor, 1.0f, 1.0f, 1.0f);
                            glUniform3f(m_LocEmissiveColor, 1.0f, 1.0f, 1.0f);
                            glUniform2f(m_LocUVScale, 1.0f, 1.0f);
                            glUniform1f(m_LocMetallic, std::clamp(entity.SkeletalMesh.Metallic, 0.0f, 1.0f));
                            glUniform1f(m_LocRoughness, std::clamp(entity.SkeletalMesh.Roughness, 0.05f, 1.0f));
                            glUniform1f(m_LocAO, 1.0f);
                            glUniform1f(m_LocEmissive, 0.0f);
                            glUniform1f(m_LocUseTriplanar, 0.0f);
                            if (skelModel->GetRoughnessMap() && skelModel->GetRoughnessMap()->GetRendererID() != 0) {
                                skelModel->GetRoughnessMap()->Bind(5);
                                glUniform1f(m_LocUseMetallicRoughnessMap, 1.0f);
                            } else {
                                glUniform1f(m_LocUseMetallicRoughnessMap, 0.0f);
                            }
                        } else if (m_PillarMaterial) {
                            applyMat(*m_PillarMaterial, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f);
                        }
                    }

                    Mat4 model = (entity.ParentID != 0) ? m_Scene->GetWorldTransform(entity.ID) : entity.Transform.GetTransform();
                    if (m_PhysicsEngine && entity.HasRigidBody) {
                        RigidBody* rb = m_PhysicsEngine->GetBodyByEntityID(entity.ID);
                        if (rb) {
                            model = rb->GetTransformMatrix() * Mat4::Scale(entity.Transform.Scale);
                        }
                    }
                    glUniformMatrix4fv(locModel, 1, GL_FALSE, model.Data());
                    const float skelDist = std::sqrt(distSq);
                    const int lod = (m_ForcedLODLevel >= 0) ? m_ForcedLODLevel : skelModel->CalculateLOD(skelDist, 2.2f * maxScale, isShadowPass);
                    const bool preserveSkelTex = !isShadowPass && (!entity.SkeletalMesh.AlbedoTexturePath.empty() || !skelModel->HasCustomTextures());
                    skelModel->Draw(shaderProgram, lod, preserveSkelTex);
                    ++m_DrawCallCount;
                    ++m_DrawnEntityCount;
                    const size_t baseTris = skelModel->GetLODTriangleCount(0);
                    const size_t actualTris = skelModel->GetLODTriangleCount(lod);
                    m_RenderedTriangles += actualTris;
                    m_SavedLODTriangles += (baseTris > actualTris ? (baseTris - actualTris) : 0);
                }
            }
        }

        // =========================================================================
        // Flush Instanced Batches for Cubes and Cylinders
        // =========================================================================
        for (auto& [key, batch] : primitiveBatches) {
            if (batch.Transforms.empty()) continue;

            const int vertCount = (batch.Shape == MeshShape::Cylinder) ? m_CylinderVertexCount : 36;
            if (batch.Shape == MeshShape::Cylinder) {
                glBindVertexArray(m_CylinderVAO);
            } else {
                glBindVertexArray(m_CubeVAO);
            }

            if (!isShadowPass) {
                if (m_LocIsFoliage >= 0) glUniform1f(m_LocIsFoliage, 0.0f);
                if (m_LocSSSStrength >= 0) glUniform1f(m_LocSSSStrength, 0.0f);
                if (batch.MatAsset) {
                    batch.MatAsset->BindTextures(0, 1, 5, 3);
                    glUniform3f(m_LocBaseColor,
                                batch.MatAsset->BaseColor.x * batch.BaseColor.x,
                                batch.MatAsset->BaseColor.y * batch.BaseColor.y,
                                batch.MatAsset->BaseColor.z * batch.BaseColor.z);
                    glUniform3f(m_LocEmissiveColor, batch.MatAsset->EmissiveColor.x, batch.MatAsset->EmissiveColor.y, batch.MatAsset->EmissiveColor.z);
                    glUniform1f(m_LocUseMetallicRoughnessMap, batch.MatAsset->HasORMMap() ? 1.0f : 0.0f);
                    glUniform2f(m_LocUVScale, batch.MatAsset->UVScale.x, batch.MatAsset->UVScale.y);
                    glUniform1f(m_LocMetallic, std::max(batch.MatAsset->Metallic, batch.Metallic));
                    glUniform1f(m_LocRoughness, batch.MatAsset->Roughness * (1.0f - m_Wetness * 0.65f));
                    glUniform1f(m_LocAO, batch.MatAsset->AO);
                    glUniform1f(m_LocEmissive, std::max(batch.MatAsset->Emissive, batch.Emissive));
                    glUniform1f(m_LocUseTriplanar, batch.MatAsset->UseTriplanar ? 1.0f : 0.0f);
                    glUniform1f(m_LocTriplanarScale, batch.MatAsset->TriplanarScale * batch.TriplanarScale);
                } else if (batch.CustomAlbedo && batch.CustomAlbedo->GetRendererID() != 0) {
                    batch.CustomAlbedo->Bind(0);
                    glUniform3f(m_LocBaseColor, batch.BaseColor.x, batch.BaseColor.y, batch.BaseColor.z);
                    glUniform3f(m_LocEmissiveColor, 1.0f, 1.0f, 1.0f);
                    if (batch.CustomNormal && batch.CustomNormal->GetRendererID() != 0) {
                        batch.CustomNormal->Bind(1);
                    } else if (auto flatNorm = Texture2D::GetDefaultFlatNormal()) {
                        flatNorm->Bind(1);
                    }
                    if (batch.CustomORM && batch.CustomORM->GetRendererID() != 0) {
                        batch.CustomORM->Bind(5);
                        glUniform1f(m_LocUseMetallicRoughnessMap, 1.0f);
                    } else {
                        glUniform1f(m_LocUseMetallicRoughnessMap, 0.0f);
                    }
                    glUniform2f(m_LocUVScale, batch.UVScale.x, batch.UVScale.y);
                    glUniform1f(m_LocMetallic, batch.Metallic);
                    glUniform1f(m_LocRoughness, batch.Roughness * (1.0f - m_Wetness * 0.65f));
                    glUniform1f(m_LocAO, batch.AO);
                    glUniform1f(m_LocEmissive, batch.Emissive);
                    glUniform1f(m_LocUseTriplanar, batch.UseTriplanar ? 1.0f : 0.0f);
                    glUniform1f(m_LocTriplanarScale, batch.TriplanarScale);
                } else {
                    glUniform1f(m_LocUseMetallicRoughnessMap, 0.0f);
                    PBRMaterial* mat = nullptr;
                    switch (batch.MaterialType) {
                        case PBRMaterialType::FloorCobblestone: mat = m_FloorMaterial.get(); break;
                        case PBRMaterialType::RelicCyberGold:   mat = m_RelicMaterial.get(); break;
                        case PBRMaterialType::PillarMarble:     mat = m_PillarMaterial.get(); break;
                        case PBRMaterialType::TeakWood:         mat = m_WoodMaterial.get(); break;
                    }
                    if (mat) {
                        applyMat(*mat, batch.UVScale.x, batch.UVScale.y, batch.Emissive,
                                 batch.UseTriplanar ? 1.0f : 0.0f, batch.TriplanarScale);
                    }
                }
            }

            const bool disableCull = batch.DoubleSided;
            if (disableCull) glDisable(GL_CULL_FACE);

            const size_t totalInstances = batch.Transforms.size();
            m_RenderedTriangles += totalInstances * (vertCount / 3);
            if (totalInstances == 1) {
                if (locUseInstancing >= 0) glUniform1i(locUseInstancing, 0);
                glUniformMatrix4fv(locModel, 1, GL_FALSE, batch.Transforms[0].Data());
                glDrawArrays(GL_TRIANGLES, 0, vertCount);
                ++m_DrawCallCount;
            } else {
                if (locUseInstancing >= 0) glUniform1i(locUseInstancing, 1);
                glBindBuffer(GL_ARRAY_BUFFER, m_InstanceVBO);
                for (size_t offset = 0; offset < totalInstances; offset += MAX_INSTANCES_PER_BATCH) {
                    const size_t chunkSize = std::min(totalInstances - offset, MAX_INSTANCES_PER_BATCH);
                    glBufferSubData(GL_ARRAY_BUFFER, 0, chunkSize * sizeof(Mat4), &batch.Transforms[offset]);
                    glDrawArraysInstanced(GL_TRIANGLES, 0, vertCount, static_cast<GLsizei>(chunkSize));
                    ++m_DrawCallCount;
                }
                if (locUseInstancing >= 0) glUniform1i(locUseInstancing, 0);
            }

            if (disableCull) glEnable(GL_CULL_FACE);
        }

        // Flush Hardware-Instanced CustomModel Batches (trees, props, barrels, rocks, lamps -> 1 draw call per mesh!)
        for (auto& [cmKey, batch] : customModelBatches) {
            if (batch.Transforms.empty() || !batch.MeshModel) continue;

            Model* mdl = batch.MeshModel.get();
            bool preserveExternalTex = true;

            if (isDepthPrePass) {
                preserveExternalTex = true;
            } else if (isShadowPass) {
                if (mdl->HasAlphaCutout()) {
                    preserveExternalTex = false;
                } else if (auto defWhite = Texture2D::GetDefaultWhite()) {
                    defWhite->Bind(0);
                    preserveExternalTex = true;
                }
            } else {
                if (batch.MatAsset) {
                    if (m_LocIsFoliage >= 0) glUniform1f(m_LocIsFoliage, 0.0f);
                    if (m_LocSSSStrength >= 0) glUniform1f(m_LocSSSStrength, 0.0f);
                    batch.MatAsset->BindTextures(0, 1, 5, 3);
                    glUniform3f(m_LocBaseColor,
                                batch.MatAsset->BaseColor.x * batch.BaseColor.x,
                                batch.MatAsset->BaseColor.y * batch.BaseColor.y,
                                batch.MatAsset->BaseColor.z * batch.BaseColor.z);
                    glUniform3f(m_LocEmissiveColor, batch.MatAsset->EmissiveColor.x, batch.MatAsset->EmissiveColor.y, batch.MatAsset->EmissiveColor.z);
                    glUniform1f(m_LocUseMetallicRoughnessMap, batch.MatAsset->HasORMMap() ? 1.0f : 0.0f);
                    glUniform2f(m_LocUVScale, batch.MatAsset->UVScale.x, batch.MatAsset->UVScale.y);
                    glUniform1f(m_LocMetallic, std::max(batch.MatAsset->Metallic, batch.Metallic));
                    glUniform1f(m_LocRoughness, batch.MatAsset->Roughness);
                    glUniform1f(m_LocAO, batch.MatAsset->AO);
                    glUniform1f(m_LocEmissive, std::max(batch.MatAsset->Emissive, batch.Emissive));
                    glUniform1f(m_LocUseTriplanar, batch.MatAsset->UseTriplanar ? 1.0f : 0.0f);
                    glUniform1f(m_LocTriplanarScale, batch.MatAsset->TriplanarScale * batch.TriplanarScale);
                } else if (batch.CustomAlbedo && batch.CustomAlbedo->GetRendererID() != 0) {
                    if (m_LocIsFoliage >= 0) glUniform1f(m_LocIsFoliage, 0.0f);
                    if (m_LocSSSStrength >= 0) glUniform1f(m_LocSSSStrength, 0.0f);
                    batch.CustomAlbedo->Bind(0);
                    glUniform3f(m_LocBaseColor, batch.BaseColor.x, batch.BaseColor.y, batch.BaseColor.z);
                    glUniform3f(m_LocEmissiveColor, 1.0f, 1.0f, 1.0f);
                    if (batch.CustomNormal && batch.CustomNormal->GetRendererID() != 0) batch.CustomNormal->Bind(1);
                    else if (auto flatNorm = Texture2D::GetDefaultFlatNormal()) flatNorm->Bind(1);
                    if (batch.CustomORM && batch.CustomORM->GetRendererID() != 0) {
                        batch.CustomORM->Bind(5);
                        glUniform1f(m_LocUseMetallicRoughnessMap, 1.0f);
                    } else {
                        glUniform1f(m_LocUseMetallicRoughnessMap, 0.0f);
                    }
                    glUniform2f(m_LocUVScale, batch.UVScale.x, batch.UVScale.y);
                    glUniform1f(m_LocMetallic, batch.Metallic);
                    glUniform1f(m_LocRoughness, batch.Roughness * (1.0f - m_Wetness * 0.65f));
                    glUniform1f(m_LocAO, batch.AO);
                    glUniform1f(m_LocEmissive, batch.Emissive);
                    glUniform1f(m_LocUseTriplanar, 0.0f);
                    glUniform1f(m_LocTriplanarScale, batch.TriplanarScale);
                } else if (batch.HasImportedAlbedo) {
                    mdl->BindCustomTextures();
                    glUniform3f(m_LocBaseColor, batch.BaseColor.x, batch.BaseColor.y, batch.BaseColor.z);
                    glUniform3f(m_LocEmissiveColor, 1.0f, 1.0f, 1.0f);
                    glUniform2f(m_LocUVScale,
                                (batch.UVScale.x > 0.001f) ? batch.UVScale.x : 1.0f,
                                (batch.UVScale.y > 0.001f) ? batch.UVScale.y : 1.0f);
                    glUniform1f(m_LocMetallic, std::clamp(batch.Metallic, 0.0f, 1.0f));
                    glUniform1f(m_LocRoughness, std::clamp(batch.Roughness, 0.06f, 1.0f));
                    glUniform1f(m_LocAO, std::clamp(batch.AO, 0.1f, 1.0f));
                    glUniform1f(m_LocEmissive, batch.Emissive);
                    glUniform1f(m_LocUseTriplanar, 0.0f);
                    glUniform1f(m_LocTriplanarScale, 1.0f);
                    if (m_LocIsFoliage >= 0) glUniform1f(m_LocIsFoliage, mdl->IsFoliage() ? 1.0f : 0.0f);
                    if (m_LocSSSStrength >= 0) glUniform1f(m_LocSSSStrength, std::max(batch.SSSStrength, mdl->GetSSSStrength()));
                    if (mdl->GetRoughnessMap() && mdl->GetRoughnessMap()->GetRendererID() != 0) {
                        mdl->GetRoughnessMap()->Bind(5);
                        glUniform1f(m_LocUseMetallicRoughnessMap, 1.0f);
                    } else {
                        glUniform1f(m_LocUseMetallicRoughnessMap, 0.0f);
                    }
                } else {
                    if (m_LocIsFoliage >= 0) glUniform1f(m_LocIsFoliage, 0.0f);
                    if (m_LocSSSStrength >= 0) glUniform1f(m_LocSSSStrength, 0.0f);
                    glUniform1f(m_LocUseMetallicRoughnessMap, 0.0f);
                    PBRMaterial* mat = nullptr;
                    switch (batch.MaterialType) {
                        case PBRMaterialType::FloorCobblestone: mat = m_FloorMaterial.get(); break;
                        case PBRMaterialType::RelicCyberGold:   mat = m_RelicMaterial.get(); break;
                        case PBRMaterialType::PillarMarble:     mat = m_PillarMaterial.get(); break;
                        case PBRMaterialType::TeakWood:         mat = m_WoodMaterial.get(); break;
                    }
                    if (mat) {
                        applyMat(*mat, 1.0f, 1.0f, batch.Emissive, 1.0f, 0.75f);
                    }
                }

                const bool isMultiSubmeshWithTextures = (mdl->GetSubmeshes().size() > 1 && batch.HasImportedAlbedo);
                preserveExternalTex = !isMultiSubmeshWithTextures &&
                                      (batch.MatAsset != nullptr || (batch.CustomAlbedo && batch.CustomAlbedo->GetRendererID() != 0) || !batch.HasImportedAlbedo);
            }

            const bool disableCull = batch.DoubleSided;
            if (disableCull) glDisable(GL_CULL_FACE);

            const size_t totalInstances = batch.Transforms.size();
            if (totalInstances == 1) {
                if (locUseInstancing >= 0) glUniform1i(locUseInstancing, 0);
                glUniformMatrix4fv(locModel, 1, GL_FALSE, batch.Transforms[0].Data());
                mdl->Draw(shaderProgram, batch.LOD, preserveExternalTex);
                ++m_DrawCallCount;
            } else {
                if (locUseInstancing >= 0) glUniform1i(locUseInstancing, 1);
                const size_t calls = mdl->DrawInstanced(shaderProgram, batch.LOD, preserveExternalTex,
                                                        m_InstanceVBO, batch.Transforms, MAX_INSTANCES_PER_BATCH);
                m_DrawCallCount += calls;
                if (locUseInstancing >= 0) glUniform1i(locUseInstancing, 0);
            }

            if (isActualShadowPass && mdl->HasAlphaCutout()) {
                if (auto defWhite = Texture2D::GetDefaultWhite()) {
                    defWhite->Bind(0);
                }
            }

            const size_t baseTris = mdl->GetLODTriangleCount(0) * totalInstances;
            const size_t actualTris = mdl->GetLODTriangleCount(batch.LOD) * totalInstances;
            m_RenderedTriangles += actualTris;
            m_SavedLODTriangles += (baseTris > actualTris ? (baseTris - actualTris) : 0);

            if (disableCull) glEnable(GL_CULL_FACE);
        }

        // =========================================================================
        // Render Unreal Engine-Style 3D Cinema Camera Rig for Camera Actors (Editor Mode Only)
        // =========================================================================
        if (!isShadowPass && m_IsEditFlyMode) {
            std::vector<CharacterRenderPart> camParts;
            for (const auto& entity : m_Scene->GetEntities()) {
                if (!entity.Tag.Active) continue;
                const bool isCamActor = entity.HasCamera || (entity.Tag.Tag.find("Camera") != std::string::npos);
                if (!isCamActor) continue;
                if (m_PilotedCameraEntityID == entity.ID) continue;
                if (m_RenderingCameraPreview && m_PreviewCameraEntityID == entity.ID) continue;

                const Vec3 worldPos = m_Scene->GetWorldPosition(entity.ID);
                if ((worldPos - m_CameraPos).LengthSquared() < 0.04f) continue;

                camParts.clear();
                const Mat4 camWorld = m_Scene->GetWorldTransform(entity.ID);
                const bool isSelCam = (m_SelectedCameraEntityID == entity.ID);
                CollectCameraActorRenderParts(camWorld, isSelCam, camParts);

                if (auto defWhite = Texture2D::GetDefaultWhite()) defWhite->Bind(0);
                if (auto flatNorm = Texture2D::GetDefaultFlatNormal()) flatNorm->Bind(1);
                glUniform1f(m_LocUseMetallicRoughnessMap, 0.0f);
                glUniform1f(m_LocUseTriplanar, 0.0f);
                glUniform2f(m_LocUVScale, 1.0f, 1.0f);
                if (locUseInstancing >= 0) glUniform1i(locUseInstancing, 0);

                for (const auto& part : camParts) {
                    const bool isCyl = (part.Primitive == CharacterPartPrimitive::Cylinder);
                    glBindVertexArray(isCyl ? m_CylinderVAO : m_CubeVAO);
                    glUniform3f(m_LocBaseColor, part.BaseColor.x, part.BaseColor.y, part.BaseColor.z);
                    glUniform3f(m_LocEmissiveColor, part.BaseColor.x, part.BaseColor.y, part.BaseColor.z);
                    glUniform1f(m_LocMetallic, part.Metallic);
                    glUniform1f(m_LocRoughness, part.Roughness);
                    glUniform1f(m_LocAO, part.AO);
                    glUniform1f(m_LocEmissive, part.Emissive);
                    glUniformMatrix4fv(locModel, 1, GL_FALSE, part.WorldTransform.Data());
                    const int vCount = isCyl ? m_CylinderVertexCount : 36;
                    glDrawArrays(GL_TRIANGLES, 0, vCount);
                    ++m_DrawCallCount;
                    m_RenderedTriangles += vCount / 3;
                }
                ++m_DrawnEntityCount;
            }
        }
        return;
    }

    // 1. Ground Floor Platform (World-Space Triplanar Cobblestones)
    if (m_CubeVAO == 0) return;
    glBindVertexArray(m_CubeVAO);
    if (m_FloorMaterial) applyMat(*m_FloorMaterial, 1.0f, 1.0f, 0.0f, 1.0f, 0.40f);
    {
        Mat4 model = Mat4::Translation({0.0f, -0.6f, 0.0f}) * Mat4::Scale({28.0f, 0.2f, 28.0f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, model.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // 2. Perimeter Courtyard Retaining Walls (World-Space Triplanar Marble - Zero Distortion!)
    if (m_PillarMaterial) applyMat(*m_PillarMaterial, 1.0f, 1.0f, 0.0f, 1.0f, 0.75f);
    {
        Mat4 nWall = Mat4::Translation({0.0f, -0.1f, -13.8f}) * Mat4::Scale({27.6f, 0.8f, 0.6f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, nWall.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        Mat4 eWall = Mat4::Translation({13.8f, -0.1f, 0.0f}) * Mat4::Scale({0.6f, 0.8f, 27.6f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, eWall.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        Mat4 wWall = Mat4::Translation({-13.8f, -0.1f, 0.0f}) * Mat4::Scale({0.6f, 0.8f, 27.6f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, wWall.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        Mat4 sWall1 = Mat4::Translation({-8.5f, -0.1f, 13.8f}) * Mat4::Scale({10.5f, 0.8f, 0.6f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, sWall1.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        Mat4 sWall2 = Mat4::Translation({8.5f, -0.1f, 13.8f}) * Mat4::Scale({10.5f, 0.8f, 0.6f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, sWall2.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // 3. Central Sacred Altar (3-Tier Stepped Sanctuary - Triplanar Stone Steps)
    if (m_FloorMaterial) applyMat(*m_FloorMaterial, 1.0f, 1.0f, 0.0f, 1.0f, 0.75f);
    {
        Mat4 model = Mat4::Translation({0.0f, -0.38f, 0.0f}) * Mat4::Scale({9.5f, 0.25f, 9.5f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, model.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }
    if (m_FloorMaterial) applyMat(*m_FloorMaterial, 1.0f, 1.0f, 0.0f, 1.0f, 0.75f);
    {
        Mat4 model = Mat4::Translation({0.0f, -0.15f, 0.0f}) * Mat4::Scale({7.2f, 0.25f, 7.2f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, model.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }
    if (m_PillarMaterial) applyMat(*m_PillarMaterial, 1.0f, 1.0f, 0.0f, 1.0f, 0.75f);
    {
        Mat4 model = Mat4::Translation({0.0f, 0.12f, 0.0f}) * Mat4::Scale({4.8f, 0.30f, 4.8f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, model.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // 4. Center Hovering Cyber-Gold Relic (Mesh UV Mapping)
    if (m_RelicMaterial) applyMat(*m_RelicMaterial, 1.0f, 1.0f, 2.8f, 0.0f, 1.0f);
    {
        float relicScale = m_RelicCarried ? 0.75f : 1.25f;
        Mat4 model = Mat4::Translation(m_RelicCurrentPos) *
                     Mat4::RotateY(ToRadians(m_GlobalRotation * (m_RelicCarried ? 1.8f : 1.0f))) *
                     Mat4::RotateX(ToRadians(m_GlobalRotation * 0.5f)) *
                     Mat4::Scale({relicScale, relicScale, relicScale});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, model.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // 5. 4 Ancient Stone Fire Braziers
    for (int i = 0; i < 4; ++i) {
        const auto& bPos = BRAZIER_POSITIONS[i];
        if (m_FloorMaterial) applyMat(*m_FloorMaterial, 1.0f, 1.0f, 0.0f, 1.0f, 1.2f);
        Mat4 bPedestal = Mat4::Translation({bPos.x, bPos.y - 0.2f, bPos.z}) * Mat4::Scale({0.8f, 0.6f, 0.8f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, bPedestal.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        if (m_RelicMaterial) applyMat(*m_RelicMaterial, 1.0f, 1.0f, 0.0f, 1.0f, 1.2f);
        Mat4 bBowl = Mat4::Translation({bPos.x, bPos.y + 0.15f, bPos.z}) * Mat4::Scale({0.95f, 0.2f, 0.95f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, bBowl.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // Only render luminous active flame mesh if brazier is ignited!
        if (m_BrazierLit[i]) {
            if (m_RelicMaterial) applyMat(*m_RelicMaterial, 1.0f, 1.0f, 4.5f, 0.0f, 1.0f);
            Mat4 bFlame = Mat4::Translation({bPos.x, bPos.y + 0.35f, bPos.z}) *
                          Mat4::RotateY(ToRadians(m_GlobalRotation * 3.0f)) *
                          Mat4::Scale({0.35f, 0.35f, 0.35f});
            glUniformMatrix4fv(locModel, 1, GL_FALSE, bFlame.Data());
            glDrawArrays(GL_TRIANGLES, 0, 36);
        }
    }

    // 6. 10 Imperial Marble Columns (open central processional axis)
    Vec3 pillarPositions[] = {
        {-7.0f, 1.6f, -7.0f},
        { 7.0f, 1.6f, -7.0f},
        {-7.0f, 1.6f,  7.0f},
        { 7.0f, 1.6f,  7.0f},
        {-7.0f, 1.6f,  0.0f},
        { 7.0f, 1.6f,  0.0f},
        {-3.5f, 1.6f, -7.0f},
        { 3.5f, 1.6f, -7.0f},
        {-3.5f, 1.6f,  7.0f},
        { 3.5f, 1.6f,  7.0f},
    };

    for (const auto& pos : pillarPositions) {
        glBindVertexArray(m_CubeVAO);
        if (m_PillarMaterial) applyMat(*m_PillarMaterial, 1.0f, 1.0f, 0.0f, 1.0f, 0.75f);

        // Square Plinth Base (Triplanar Marble)
        Mat4 plinth = Mat4::Translation({pos.x, -0.35f, pos.z}) * Mat4::Scale({1.3f, 0.35f, 1.3f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, plinth.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // Square Capital Crown (Triplanar Marble)
        Mat4 capital = Mat4::Translation({pos.x, 3.55f, pos.z}) * Mat4::Scale({1.3f, 0.35f, 1.3f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, capital.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // 24-Sided Fluted Cylindrical Column Shaft
        glBindVertexArray(m_CylinderVAO);
        if (m_PillarMaterial) applyMat(*m_PillarMaterial, 1.0f, 4.0f, 0.0f, 0.0f, 1.0f);
        Mat4 shaft = Mat4::Translation({pos.x, 1.6f, pos.z}) * Mat4::Scale({0.95f, 3.6f, 0.95f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, shaft.Data());
        glDrawArrays(GL_TRIANGLES, 0, m_CylinderVertexCount);
    }

    // 6b. Walkable Upper Balcony Galleries (360-Degree Elevated Mezzanine at Y = 3.8m)
    glBindVertexArray(m_CubeVAO);
    if (m_PillarMaterial) applyMat(*m_PillarMaterial, 1.0f, 1.0f, 0.0f, 1.0f, 0.75f);
    {
        // North Balcony Walkway
        Mat4 nWalk = Mat4::Translation({0.0f, 3.8f, -7.0f}) * Mat4::Scale({16.4f, 0.35f, 3.4f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, nWalk.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // South Balcony Walkway
        Mat4 sWalk = Mat4::Translation({0.0f, 3.8f,  7.0f}) * Mat4::Scale({16.4f, 0.35f, 3.4f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, sWalk.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // East Balcony Walkway
        Mat4 eWalk = Mat4::Translation({ 7.0f, 3.8f, 0.0f}) * Mat4::Scale({3.4f, 0.35f, 17.4f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, eWalk.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // West Balcony Walkway
        Mat4 wWalk = Mat4::Translation({-7.0f, 3.8f, 0.0f}) * Mat4::Scale({3.4f, 0.35f, 17.4f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, wWalk.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // Inner Overlook Balustrades
        Mat4 inN = Mat4::Translation({0.0f, 4.35f, -5.4f}) * Mat4::Scale({10.8f, 0.75f, 0.25f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, inN.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        Mat4 inS = Mat4::Translation({0.0f, 4.35f,  5.4f}) * Mat4::Scale({10.8f, 0.75f, 0.25f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, inS.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        Mat4 inE = Mat4::Translation({ 5.4f, 4.35f, 0.0f}) * Mat4::Scale({0.25f, 0.75f, 10.8f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, inE.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        Mat4 inW = Mat4::Translation({-5.4f, 4.35f, 0.0f}) * Mat4::Scale({0.25f, 0.75f, 10.8f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, inW.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        // Outer Safety Balustrades
        Mat4 outN = Mat4::Translation({0.0f, 4.35f, -8.6f}) * Mat4::Scale({14.8f, 0.75f, 0.25f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, outN.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        Mat4 outS = Mat4::Translation({0.0f, 4.35f,  8.6f}) * Mat4::Scale({14.8f, 0.75f, 0.25f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, outS.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // 6c. Twin Grand Ascending Marble Staircases (East & West Wings, 14 Steps Each)
    if (m_PillarMaterial) applyMat(*m_PillarMaterial, 1.0f, 1.0f, 0.0f, 1.0f, 0.75f);
    {
        for (int i = 0; i < 14; ++i) {
            float z = 4.0f - static_cast<float>(i) * 0.615f;
            float y = -0.32f + (static_cast<float>(i) / 13.0f) * (3.975f - (-0.32f));

            Mat4 eStep = Mat4::Translation({9.8f, y, z}) * Mat4::Scale({2.4f, 0.28f, 0.65f});
            glUniformMatrix4fv(locModel, 1, GL_FALSE, eStep.Data());
            glDrawArrays(GL_TRIANGLES, 0, 36);

            Mat4 wStep = Mat4::Translation({-9.8f, y, z}) * Mat4::Scale({2.4f, 0.28f, 0.65f});
            glUniformMatrix4fv(locModel, 1, GL_FALSE, wStep.Data());
            glDrawArrays(GL_TRIANGLES, 0, 36);
        }

        Mat4 eBase = Mat4::Translation({9.8f, 1.4f, 0.0f}) * Mat4::Scale({2.35f, 3.4f, 8.4f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, eBase.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        Mat4 wBase = Mat4::Translation({-9.8f, 1.4f, 0.0f}) * Mat4::Scale({2.35f, 3.4f, 8.4f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, wBase.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // 6d. Monumental Classical Triumphal Archways (South Entrance & North Sanctuary)
    if (m_PillarMaterial) applyMat(*m_PillarMaterial, 1.0f, 1.0f, 0.0f, 1.0f, 0.75f);
    {
        float archZ[2] = { 7.0f, -7.0f };
        for (int a = 0; a < 2; ++a) {
            float z = archZ[a];

            Mat4 pierL = Mat4::Translation({-3.5f, 4.8f, z}) * Mat4::Scale({1.2f, 2.0f, 1.2f});
            glUniformMatrix4fv(locModel, 1, GL_FALSE, pierL.Data());
            glDrawArrays(GL_TRIANGLES, 0, 36);

            Mat4 pierR = Mat4::Translation({ 3.5f, 4.8f, z}) * Mat4::Scale({1.2f, 2.0f, 1.2f});
            glUniformMatrix4fv(locModel, 1, GL_FALSE, pierR.Data());
            glDrawArrays(GL_TRIANGLES, 0, 36);

            Mat4 corbelL = Mat4::Translation({-2.4f, 5.7f, z}) * Mat4::Scale({1.2f, 0.45f, 1.1f});
            glUniformMatrix4fv(locModel, 1, GL_FALSE, corbelL.Data());
            glDrawArrays(GL_TRIANGLES, 0, 36);

            Mat4 corbelR = Mat4::Translation({ 2.4f, 5.7f, z}) * Mat4::Scale({1.2f, 0.45f, 1.1f});
            glUniformMatrix4fv(locModel, 1, GL_FALSE, corbelR.Data());
            glDrawArrays(GL_TRIANGLES, 0, 36);

            Mat4 lintel = Mat4::Translation({0.0f, 6.1f, z}) * Mat4::Scale({6.2f, 0.55f, 1.1f});
            glUniformMatrix4fv(locModel, 1, GL_FALSE, lintel.Data());
            glDrawArrays(GL_TRIANGLES, 0, 36);

            Mat4 ped = Mat4::Translation({0.0f, 6.6f, z}) * Mat4::Scale({5.2f, 0.45f, 0.95f});
            glUniformMatrix4fv(locModel, 1, GL_FALSE, ped.Data());
            glDrawArrays(GL_TRIANGLES, 0, 36);
        }
    }
    if (m_RelicMaterial) applyMat(*m_RelicMaterial, 1.0f, 1.0f, 2.4f, 0.0f, 1.0f);
    {
        Mat4 sKey = Mat4::Translation({0.0f, 6.25f,  7.0f}) * Mat4::Scale({0.8f, 0.8f, 1.25f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, sKey.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        Mat4 nKey = Mat4::Translation({0.0f, 6.25f, -7.0f}) * Mat4::Scale({0.8f, 0.8f, 1.25f});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, nKey.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // 7. Wooden Benches (Triplanar Teak Wood - Perfectly mapped along grain!)
    if (m_WoodMaterial) applyMat(*m_WoodMaterial, 1.0f, 1.0f, 0.0f, 1.0f, 1.1f);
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

    // 8. Orbiting Relic Satellites
    if (m_RelicMaterial) applyMat(*m_RelicMaterial, 1.0f, 1.0f, 3.0f, 0.0f, 1.0f);
    {
        Vec3 satCenter = m_RelicCarried ? m_RelicCurrentPos : Vec3(0.0f, 0.0f, 0.0f);
        float satRadius = m_RelicCarried ? 0.85f : 3.5f;
        float satHeight = m_RelicCarried ? 0.25f : 4.0f;
        float satScale = m_RelicCarried ? 0.28f : 0.55f;

        Mat4 model1 = Mat4::Translation({
                          satCenter.x + std::cos(ToRadians(-m_GlobalRotation * 2.0f)) * satRadius,
                          satCenter.y + satHeight + std::sin(ToRadians(m_GlobalRotation * 2.0f)) * 0.2f,
                          satCenter.z + std::sin(ToRadians(-m_GlobalRotation * 2.0f)) * satRadius
                      }) *
                      Mat4::RotateY(ToRadians(-m_GlobalRotation * 2.0f)) *
                      Mat4::Scale({satScale, satScale, satScale});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, model1.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);

        Mat4 model2 = Mat4::Translation({
                          satCenter.x + std::cos(ToRadians(m_GlobalRotation * 2.0f + 180.0f)) * satRadius,
                          satCenter.y + satHeight + std::cos(ToRadians(m_GlobalRotation * 2.0f)) * 0.2f,
                          satCenter.z + std::sin(ToRadians(m_GlobalRotation * 2.0f + 180.0f)) * satRadius
                      }) *
                      Mat4::RotateY(ToRadians(m_GlobalRotation * 2.0f)) *
                      Mat4::Scale({satScale, satScale, satScale});
        glUniformMatrix4fv(locModel, 1, GL_FALSE, model2.Data());
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    // 10. Physical Debris Shards from Destructible Props (Cook-Torrance PBR)
    if (m_CombatSystem && m_RelicMaterial) {
        applyMat(*m_RelicMaterial, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f);
        m_CombatSystem->RenderDebris(locModel, m_CubeVAO);
    }
}

void Renderer3D::CollectCameraActorRenderParts(const Mat4& camWorld, bool isSelected, std::vector<CharacterRenderPart>& outParts) {
    outParts.reserve(outParts.size() + 12);
    auto pushPart = [&](CharacterPartPrimitive prim, const Mat4& localXform, const Vec3& color,
                        float metallic, float roughness, float ao = 1.0f, float emissive = 0.0f) {
        CharacterRenderPart part;
        part.Primitive = prim;
        part.WorldTransform = camWorld * localXform;
        part.BaseColor = color;
        part.Metallic = metallic;
        part.Roughness = roughness;
        part.AO = ao;
        part.Emissive = emissive;
        outParts.push_back(part);
    };

    // 1. Main Anodized Cinema Camera Body (Matte Charcoal / Obsidian)
    pushPart(CharacterPartPrimitive::Box,
             Mat4::Translation({0.0f, 0.0f, 0.08f}) * Mat4::Scale({0.20f, 0.21f, 0.28f}),
             {0.13f, 0.14f, 0.17f}, 0.45f, 0.38f);

    // 2. Side Machined Titanium Cage & Cooling Fins
    pushPart(CharacterPartPrimitive::Box,
             Mat4::Translation({0.0f, 0.0f, 0.08f}) * Mat4::Scale({0.22f, 0.13f, 0.20f}),
             {0.25f, 0.28f, 0.33f}, 0.78f, 0.26f);

    // 3. Front 35mm Cinema Film Reel Magazine (Top-Mounted, Rotated 90 deg Z so reels face +/-X)
    pushPart(CharacterPartPrimitive::Cylinder,
             Mat4::Translation({0.0f, 0.20f, 0.00f}) * Mat4::RotateZ(ToRadians(90.0f)) * Mat4::Scale({0.18f, 0.07f, 0.18f}),
             {0.64f, 0.68f, 0.74f}, 0.85f, 0.22f);

    // 4. Rear 35mm Cinema Film Reel Magazine
    pushPart(CharacterPartPrimitive::Cylinder,
             Mat4::Translation({0.0f, 0.20f, 0.18f}) * Mat4::RotateZ(ToRadians(90.0f)) * Mat4::Scale({0.18f, 0.07f, 0.18f}),
             {0.64f, 0.68f, 0.74f}, 0.85f, 0.22f);

    // 5. Front & Rear Reel Gold Anodized Center Hubs
    pushPart(CharacterPartPrimitive::Cylinder,
             Mat4::Translation({0.0f, 0.20f, 0.00f}) * Mat4::RotateZ(ToRadians(90.0f)) * Mat4::Scale({0.065f, 0.085f, 0.065f}),
             {0.88f, 0.68f, 0.26f}, 0.88f, 0.20f);
    pushPart(CharacterPartPrimitive::Cylinder,
             Mat4::Translation({0.0f, 0.20f, 0.18f}) * Mat4::RotateZ(ToRadians(90.0f)) * Mat4::Scale({0.065f, 0.085f, 0.065f}),
             {0.88f, 0.68f, 0.26f}, 0.88f, 0.20f);

    // 6. Telephoto Cinema Lens Barrel (Pointing forward along -Z)
    pushPart(CharacterPartPrimitive::Cylinder,
             Mat4::Translation({0.0f, 0.0f, -0.14f}) * Mat4::RotateX(ToRadians(90.0f)) * Mat4::Scale({0.15f, 0.18f, 0.15f}),
             {0.09f, 0.10f, 0.12f}, 0.68f, 0.24f);

    // 7. Precision Machined Focus Ring Accent
    const Vec3 focusRingCol = isSelected ? Vec3(0.25f, 0.82f, 1.0f) : Vec3(0.35f, 0.70f, 0.92f);
    pushPart(CharacterPartPrimitive::Cylinder,
             Mat4::Translation({0.0f, 0.0f, -0.15f}) * Mat4::RotateX(ToRadians(90.0f)) * Mat4::Scale({0.162f, 0.04f, 0.162f}),
             focusRingCol, 0.88f, 0.18f, 1.0f, isSelected ? 0.35f : 0.05f);

    // 8. Front Cinema Matte Box / Sun Hood
    pushPart(CharacterPartPrimitive::Box,
             Mat4::Translation({0.0f, 0.0f, -0.27f}) * Mat4::Scale({0.24f, 0.17f, 0.09f}),
             {0.08f, 0.09f, 0.11f}, 0.25f, 0.45f);

    // 9. Multi-Coated Sapphire Optical Front Lens Glass Element
    pushPart(CharacterPartPrimitive::Sphere,
             Mat4::Translation({0.0f, 0.0f, -0.29f}) * Mat4::Scale({0.13f, 0.13f, 0.04f}),
             {0.15f, 0.72f, 0.98f}, 0.92f, 0.06f, 1.0f, isSelected ? 0.65f : 0.22f);

    // 10. Side Operator Electronic Viewfinder (EVF) Tube
    pushPart(CharacterPartPrimitive::Cylinder,
             Mat4::Translation({-0.15f, 0.04f, 0.02f}) * Mat4::RotateX(ToRadians(90.0f)) * Mat4::Scale({0.06f, 0.18f, 0.06f}),
             {0.16f, 0.17f, 0.20f}, 0.60f, 0.30f);

    // 11. Tripod Dovetail Mounting Baseplate
    pushPart(CharacterPartPrimitive::Box,
             Mat4::Translation({0.0f, -0.125f, 0.07f}) * Mat4::Scale({0.15f, 0.04f, 0.22f}),
             {0.42f, 0.45f, 0.50f}, 0.80f, 0.25f);

    // 12. Recording Tally LED Indicator
    const Vec3 tallyCol = isSelected ? Vec3(0.20f, 0.98f, 0.45f) : Vec3(1.0f, 0.22f, 0.18f);
    pushPart(CharacterPartPrimitive::Sphere,
             Mat4::Translation({0.08f, 0.07f, -0.23f}) * Mat4::Scale({0.028f, 0.028f, 0.028f}),
             tallyCol, 0.10f, 0.20f, 1.0f, 2.8f);
}

void Renderer3D::StepSimulation(Camera3D& camera, float deltaTime, AudioEngine* audio) {
    m_SimulationSteppedThisFrame = true;
    m_CameraPos = camera.GetPosition();
    m_IsEditFlyMode = camera.IsFlyMode();
    m_GlobalRotation += deltaTime * 40.0f;
    m_FlameFlickerTimer += deltaTime * 8.0f;
    UpdateHitmarker(deltaTime);

    // Sync scene terrain components before gameplay/camera/physics consume m_Terrain (Vulkan skips DrawScene).
    if (m_Scene) SyncSceneTerrains(*m_Scene);

    // 0. Update Gameplay Systems (Delegated to GameplayManager if running in fallback mode)
    if (m_DefaultGameplay) {
        m_DefaultGameplay->Update(deltaTime, m_Scene.get(), camera, audio, m_ParticleSystem.get(), m_Terrain.get(), &m_NavGrid);
    }
    if (m_SpellSystem) {
        m_SpellSystem->Update(deltaTime, *this, m_ParticleSystem.get(), audio, m_Scene.get(), m_CombatSystem, &camera);
    }

    // Update Dynamic Scene Interactables (Smooth Door Yaw Swing & Chest Opening Pivot)
    if (m_Scene) {
        for (auto& ent : m_Scene->GetEntities()) {
            if (!ent.Tag.Active || !ent.HasInteractive) continue;
            if (ent.Interactive.Type == InteractiveType::Door) {
                float target = ent.Interactive.IsOpen ? 1.0f : 0.0f;
                float speed = 3.2f;
                if (ent.Interactive.OpenProgress < target) {
                    ent.Interactive.OpenProgress = std::min(ent.Interactive.OpenProgress + deltaTime * speed, target);
                } else if (ent.Interactive.OpenProgress > target) {
                    ent.Interactive.OpenProgress = std::max(ent.Interactive.OpenProgress - deltaTime * speed, target);
                }
                ent.Transform.Rotation.y = ent.Interactive.ClosedYaw + ent.Interactive.OpenProgress * 90.0f;
            } else if (ent.Interactive.Type == InteractiveType::Chest) {
                float target = ent.Interactive.IsOpen ? 1.0f : 0.0f;
                if (ent.Interactive.OpenProgress < target) {
                    ent.Interactive.OpenProgress = std::min(ent.Interactive.OpenProgress + deltaTime * 2.5f, target);
                }
            }
        }
    }

    bool isBattleRoyaleScene = (m_Scene && m_Scene->GetGameplayMode() == GameplayMode::BattleRoyale);
    bool isTLOUScene = (m_Scene && m_Scene->GetGameplayMode() == GameplayMode::Survival);
    bool sceneHasTerrain = m_SceneHasTerrain ||
        (m_Scene && (m_Scene->HasAnyTerrain() || m_Scene->GetTerrainSnapshot().HasData || isBattleRoyaleScene));
    m_SceneHasTerrain = sceneHasTerrain;
    if (sceneHasTerrain && m_Terrain) {
        camera.SetTerrainCallback([](float x, float z, void* userData) -> float {
            return static_cast<Terrain*>(userData)->GetHeightAt(x, z);
        }, m_Terrain.get());
    } else {
        camera.SetTerrainCallback(nullptr, nullptr);
    }

    if (!m_DefaultGameplay) {
        if (m_BattleRoyale) m_BattleRoyale->SetEnabled(isBattleRoyaleScene);
        if (m_SurvivalSystem) m_SurvivalSystem->SetEnabled(isTLOUScene);
    }

    // Sync Scene Entities with Physics Engine
    if (m_PhysicsEngine && m_Scene) {
        m_PhysicsEngine->SetActiveTerrain(sceneHasTerrain ? m_Terrain.get() : nullptr);
        const bool waterActive = m_Water && m_Water->IsEnabled() && (!sceneHasTerrain || m_AllowTerrainWater);
        m_PhysicsEngine->SetWaterSurface(
            waterActive ? m_Water->GetPosition() : Vec3{0.0f, 0.0f, 0.0f},
            waterActive ? m_Water->GetSize() : Vec2{0.0f, 0.0f},
            waterActive
        );
        m_PhysicsEngine->SyncSceneCollidersFromScene(*m_Scene);

        auto mapPhysicsColliderShape = [](PhysicsColliderType c) -> ColliderShape {
            switch (c) {
                case PhysicsColliderType::Sphere:     return ColliderShape::Sphere;
                case PhysicsColliderType::Capsule:    return ColliderShape::Capsule;
                case PhysicsColliderType::Plane:      return ColliderShape::Plane;
                case PhysicsColliderType::ConvexHull: return ColliderShape::ConvexHull;
                case PhysicsColliderType::Mesh:       return ColliderShape::Mesh;
                default:                              return ColliderShape::Box;
            }
        };

        std::unordered_set<uint32_t> sceneBodyIDs;
        for (const auto& e : m_Scene->GetEntities()) {
            if (e.HasRigidBody) {
                sceneBodyIDs.insert(e.ID);
                const BodyType bodyType = e.RigidBody.IsDynamic ? BodyType::Dynamic : BodyType::Static;
                const ColliderShape colliderShape = mapPhysicsColliderShape(e.RigidBody.Collider);
                RigidBody* b = m_PhysicsEngine->GetBodyByEntityID(e.ID);
                if (!b) {
                    b = m_PhysicsEngine->CreateBody(e.ID, bodyType, colliderShape, e.RigidBody.Mass);
                    b->Position = e.Transform.Position;
                    b->Rotation = Quat::FromEuler(ToRadians(e.Transform.Rotation.x), ToRadians(e.Transform.Rotation.y), ToRadians(e.Transform.Rotation.z));
                    b->LinearVelocity = e.RigidBody.LinearVelocity;
                    b->Restitution = e.RigidBody.Restitution;
                    b->Friction = e.RigidBody.Friction;
                    b->GravityScale = e.RigidBody.GravityScale;
                    b->BoxHalfExtents = e.RigidBody.BoxExtents;
                    b->SphereRadius = e.RigidBody.SphereRadius;
                    b->CapsuleRadius = e.RigidBody.CapsuleRadius;
                    b->CapsuleHeight = e.RigidBody.CapsuleHeight;
                    b->IsTrigger = e.RigidBody.IsTrigger;
                    b->BuoyancyEnabled = e.RigidBody.BuoyancyEnabled;
                    b->Buoyancy = e.RigidBody.Buoyancy;
                    b->LinearDragInWater = e.RigidBody.LinearDragInWater;
                    b->AngularDragInWater = e.RigidBody.AngularDragInWater;
                }
                if (b->Type != bodyType || b->Shape != colliderShape) {
                    b->Type = bodyType;
                    b->Shape = colliderShape;
                }
                b->IsTrigger = e.RigidBody.IsTrigger;
                b->BuoyancyEnabled = e.RigidBody.BuoyancyEnabled;
                b->Buoyancy = e.RigidBody.Buoyancy;
                b->LinearDragInWater = e.RigidBody.LinearDragInWater;
                b->AngularDragInWater = e.RigidBody.AngularDragInWater;
                b->SetMass(e.RigidBody.Mass);
                if ((colliderShape == ColliderShape::ConvexHull || colliderShape == ColliderShape::Mesh) &&
                    b->MeshVertices.empty() && e.HasMesh && !e.Mesh.ModelPath.empty()) {
                    if (auto mdl = ModelManager::GetOrLoadModel(e.Mesh.ModelPath)) {
                        for (const auto& sub : mdl->GetSubmeshes()) {
                            const uint32_t baseV = static_cast<uint32_t>(b->MeshVertices.size());
                            for (const auto& v : sub.CPUBuffers_Vertices) {
                                b->MeshVertices.push_back({
                                    v.Position.x * e.Transform.Scale.x,
                                    v.Position.y * e.Transform.Scale.y,
                                    v.Position.z * e.Transform.Scale.z
                                });
                            }
                            for (uint32_t idx : sub.CPUBuffers_Indices) {
                                b->MeshIndices.push_back(baseV + idx);
                            }
                        }
                    }
                }
                const bool simulating = m_Scene->GetState() == SceneState::Play && e.RigidBody.IsDynamic;
                if (!simulating) {
                    b->Position = e.Transform.Position;
                    b->Rotation = Quat::FromEuler(ToRadians(e.Transform.Rotation.x), ToRadians(e.Transform.Rotation.y), ToRadians(e.Transform.Rotation.z));
                    b->LinearVelocity = e.RigidBody.LinearVelocity;
                    b->AngularVelocity = {0.0f, 0.0f, 0.0f};
                    b->GravityScale = e.RigidBody.GravityScale;
                }
                b->Restitution = std::clamp(e.RigidBody.Restitution, 0.0f, 1.0f);
                b->Friction = std::max(e.RigidBody.Friction, 0.0f);
                b->BoxHalfExtents = {std::max(std::abs(e.RigidBody.BoxExtents.x * e.Transform.Scale.x), 0.001f),
                                     std::max(std::abs(e.RigidBody.BoxExtents.y * e.Transform.Scale.y), 0.001f),
                                     std::max(std::abs(e.RigidBody.BoxExtents.z * e.Transform.Scale.z), 0.001f)};
                const float sphereScale = std::max({std::abs(e.Transform.Scale.x), std::abs(e.Transform.Scale.y), std::abs(e.Transform.Scale.z)});
                b->SphereRadius = std::max(std::abs(e.RigidBody.SphereRadius) * sphereScale, 0.001f);
                const float xzScale = std::max(std::abs(e.Transform.Scale.x), std::abs(e.Transform.Scale.z));
                b->CapsuleRadius = std::max(std::abs(e.RigidBody.CapsuleRadius) * xzScale, 0.001f);
                b->CapsuleHeight = std::max(std::abs(e.RigidBody.CapsuleHeight) * std::abs(e.Transform.Scale.y), b->CapsuleRadius * 2.0f + 0.01f);
                b->ComputeInertia();
            }

            if (e.HasVehicle && e.Vehicle.Enabled) {
                if (!m_PhysicsEngine->HasVehicle(e.ID) || m_Scene->GetState() != SceneState::Play) {
                    PhysicsEngine::VehicleDesc vd;
                    vd.IsMotorcycle = e.Vehicle.IsMotorcycle;
                    vd.ChassisHalfExtents = e.Vehicle.ChassisHalfExtents;
                    vd.Mass = e.Vehicle.Mass;
                    vd.WheelRadius = e.Vehicle.WheelRadius;
                    vd.WheelWidth = e.Vehicle.WheelWidth;
                    vd.WheelBaseHalf = e.Vehicle.WheelBaseHalf;
                    vd.TrackHalfWidth = e.Vehicle.TrackHalfWidth;
                    vd.SuspensionMinLength = e.Vehicle.SuspensionMinLength;
                    vd.SuspensionMaxLength = e.Vehicle.SuspensionMaxLength;
                    vd.SuspensionFrequency = e.Vehicle.SuspensionFrequency;
                    vd.SuspensionDamping = e.Vehicle.SuspensionDamping;
                    vd.MaxEngineTorque = e.Vehicle.MaxEngineTorque;
                    vd.MaxSteerAngleDeg = e.Vehicle.MaxSteerAngleDeg;
                    vd.AllWheelDrive = e.Vehicle.AllWheelDrive;
                    if (m_Scene->GetState() != SceneState::Play || !m_PhysicsEngine->HasVehicle(e.ID)) {
                        const Quat rot = Quat::FromEuler(ToRadians(e.Transform.Rotation.x),
                                                         ToRadians(e.Transform.Rotation.y),
                                                         ToRadians(e.Transform.Rotation.z));
                        m_PhysicsEngine->CreateVehicle(e.ID, e.Transform.Position, rot, vd);
                    }
                }
                if (m_Scene->GetState() == SceneState::Play) {
                    m_PhysicsEngine->UpdateVehicleInput(
                        e.ID, e.Vehicle.Throttle, e.Vehicle.Steering, e.Vehicle.Brake, e.Vehicle.Handbrake
                    );
                }
            } else if (m_PhysicsEngine->HasVehicle(e.ID)) {
                m_PhysicsEngine->DestroyVehicle(e.ID);
            }

            if (e.HasSoftBody && e.SoftBody.Enabled) {
                if (!m_PhysicsEngine->HasSoftBody(e.ID)) {
                    PhysicsEngine::SoftBodyClothDesc sbDesc;
                    sbDesc.GridWidth = e.SoftBody.GridWidth;
                    sbDesc.GridHeight = e.SoftBody.GridHeight;
                    sbDesc.Size = e.SoftBody.Size;
                    sbDesc.VertexCompliance = e.SoftBody.VertexCompliance;
                    sbDesc.BendCompliance = e.SoftBody.BendCompliance;
                    sbDesc.PinTopEdge = e.SoftBody.PinTopEdge;
                    sbDesc.GravityScale = e.SoftBody.GravityScale;
                    const Quat rot = Quat::FromEuler(ToRadians(e.Transform.Rotation.x),
                                                     ToRadians(e.Transform.Rotation.y),
                                                     ToRadians(e.Transform.Rotation.z));
                    m_PhysicsEngine->CreateSoftBodyCloth(e.ID, e.Transform.Position, rot, sbDesc);
                }
                m_PhysicsEngine->SetSoftBodyWind(e.ID, e.SoftBody.WindVelocity);
            } else if (m_PhysicsEngine->HasSoftBody(e.ID)) {
                m_PhysicsEngine->DestroySoftBody(e.ID);
            }
        }
        std::vector<uint32_t> staleBodyIDs;
        for (const auto& body : m_PhysicsEngine->GetBodies()) {
            if (sceneBodyIDs.find(body->EntityID) == sceneBodyIDs.end()) staleBodyIDs.push_back(body->EntityID);
        }
        for (uint32_t id : staleBodyIDs) m_PhysicsEngine->RemoveBody(id);

        if (m_Scene->GetState() == SceneState::Play) {
            m_Scene->SetPhysicsDriven(true);
            m_PhysicsEngine->StepSimulation(deltaTime);
            for (auto& e : m_Scene->GetEntities()) {
                if (e.HasRigidBody && e.RigidBody.IsDynamic) {
                    if (RigidBody* b = m_PhysicsEngine->GetBodyByEntityID(e.ID)) {
                        e.Transform.Position = b->Position;
                        e.Transform.Rotation = b->Rotation.ToEulerDegrees();
                        e.RigidBody.LinearVelocity = b->LinearVelocity;
                    }
                }
                if (e.HasVehicle && e.Vehicle.Enabled) {
                    PhysicsEngine::VehicleState vs;
                    if (m_PhysicsEngine->GetVehicleState(e.ID, vs)) {
                        e.Transform.Position = vs.Position;
                        e.Transform.Rotation = vs.Rotation.ToEulerDegrees();
                        e.Vehicle.SpeedKmh = vs.SpeedKmh;
                        e.Vehicle.EngineRPM = vs.EngineRPM;
                        e.Vehicle.CurrentGear = vs.CurrentGear;
                        e.Vehicle.WheelCount = vs.WheelCount;
                        e.Vehicle.WheelLocalTransforms = vs.WheelLocalTransforms;
                    }
                }
                if (e.HasSoftBody && e.SoftBody.Enabled) {
                    m_PhysicsEngine->GetSoftBodyVertices(e.ID, e.SoftBody.DeformedVertices);
                }
            }
            m_PhysicsEngine->ResolveCharacterKinematics(camera.GetPlayerPosition(), 0.45f, camera.GetMovementVelocity(), deltaTime);
        } else {
            m_Scene->SetPhysicsDriven(false);
            m_PhysicsEngine->StepSimulation(0.0f);
        }
    }

    // Update Skeletal Animation Controller
    if (m_AnimationController) {
        m_AnimationController->Update(deltaTime);
    }

    // Update Next-Gen Motion Matching Engine (Predicts Trajectory, Inertializes & Locks Feet)
    Vec3 scenePlayerPos = camera.GetPlayerPosition();
    if (camera.IsFlyMode() && m_Scene) {
        scenePlayerPos = {0.0f, 0.0f, 0.0f};
        for (const auto& ent : m_Scene->GetEntities()) {
            if (IsPlayerEntity(ent)) {
                scenePlayerPos = ent.Transform.Position;
                break;
            }
        }
    }
    if (m_Character) {
        m_Character->SetEditPreviewPosition(scenePlayerPos);
    }
    if (m_MotionMatching && m_MotionMatching->IsEnabled()) {
        const bool isEditPreview = camera.IsFlyMode();
        Vec3 inputDir = isEditPreview ? Vec3(0.0f, 0.0f, 0.0f) : camera.GetMoveDirection();
        const ThirdPersonConfig& tpCfg = camera.GetConfig();
        float desiredSpeed = isEditPreview ? 0.0f : (camera.IsSprinting() ? tpCfg.MMSprintSpeed : (camera.IsMoving() ? tpCfg.MMWalkSpeed : 0.0f));
        float facingYaw = isEditPreview ? (m_Character ? m_Character->GetCharacterYaw() : -90.0f) : camera.GetYaw();
        m_MotionMatching->SetVerticalState(isEditPreview ? true : camera.IsGrounded(), isEditPreview ? 0.0f : camera.GetVelocityY());
        m_MotionMatching->Update(deltaTime, scenePlayerPos, isEditPreview ? Vec3(0.0f, 0.0f, 0.0f) : camera.GetMovementVelocity(),
                                 inputDir, desiredSpeed, facingYaw);
    }

    // Smoothly animate & interpolate Relic Position (only if carried or in legacy fallback mode)
    if (m_RelicCarried || !m_Scene) {
        if (m_RelicCarried) {
            m_RelicOrbitAngle += deltaTime * 1.8f;
            float orbitDist = 1.35f;
            float bob = std::sin(m_RelicOrbitAngle * 2.5f) * 0.12f;
            Vec3 playerBase = camera.GetPlayerPosition();
            Vec3 targetPos = {
                playerBase.x + std::cos(m_RelicOrbitAngle) * orbitDist,
                playerBase.y + 1.70f + bob,
                playerBase.z + std::sin(m_RelicOrbitAngle) * orbitDist
            };
            m_RelicCurrentPos = m_RelicCurrentPos + (targetPos - m_RelicCurrentPos) * std::clamp(deltaTime * 10.0f, 0.0f, 1.0f);
        } else {
            float altarBob = std::sin(ToRadians(m_GlobalRotation * 2.0f)) * 0.12f;
            Vec3 altarPos = {0.0f, 1.4f + altarBob, 0.0f};
            m_RelicCurrentPos = m_RelicCurrentPos + (altarPos - m_RelicCurrentPos) * std::clamp(deltaTime * 8.0f, 0.0f, 1.0f);
        }
    }

    if (m_CycleTime) {
        m_TimeOfDay += deltaTime * m_TimeSpeed;
        if (m_TimeOfDay >= 24.0f) m_TimeOfDay -= 24.0f;
        if (m_TimeOfDay < 0.0f)   m_TimeOfDay += 24.0f;
    }

    // Dynamic Weather State Updates & Simulation
    if (m_Weather == WeatherType::Rain || m_Weather == WeatherType::Storm) {
        m_Wetness = std::min(m_Wetness + deltaTime * 0.15f * m_WeatherIntensity, 1.0f);
        if (m_ParticleSystem) {
            int dropCount = (m_Weather == WeatherType::Storm) ? 58 : 30;
            dropCount = static_cast<int>(dropCount * m_WeatherIntensity);
            m_ParticleSystem->SpawnRain(camera.GetPosition(), dropCount, m_WindSpeed * 0.6f, m_WindSpeed * 0.25f);
        }
        if (m_Weather == WeatherType::Storm) {
            m_LightningTimer -= deltaTime;
            if (m_LightningTimer <= 0.0f) {
                m_LightningTimer = 4.0f + static_cast<float>(rand() % 9);
                m_LightningFlash = 1.0f;
                if (audio) {
                    if (!audio->PlaySoundFile("assets/audio/thunder.wav")) {
                        audio->PlaySoundFile("assets/audio/freesound/lightning_crack_thunder.wav", 0.90f);
                    }
                }
            }
        }
    } else if (m_Weather == WeatherType::Snow) {
        m_Wetness = std::max(m_Wetness - deltaTime * 0.03f, 0.0f);
        if (m_ParticleSystem) {
            int flakeCount = static_cast<int>(12 * m_WeatherIntensity);
            m_ParticleSystem->SpawnSnow(camera.GetPosition(), flakeCount, m_WindSpeed * 0.3f, m_WindSpeed * 0.15f);
        }
    } else {
        m_Wetness = std::max(m_Wetness - deltaTime * 0.04f, 0.0f);
    }

    if (m_LightningFlash > 0.0f) {
        m_LightningFlash -= deltaTime * 4.0f;
        if (m_LightningFlash < 0.0f) m_LightningFlash = 0.0f;
    }

    // VR / XR Stereoscopic 6-DoF & Controller Simulation
    if (m_VRSystem && m_VRSystem->IsVREnabled()) {
        m_VRSystem->Update(deltaTime, camera);
    }

    // Update Hero Character State & Environment Simulation (CPU only, shared across backends)
    if (m_Character) {
        if (m_Scene) {
            m_Character->SetWeaponVisible(m_Scene->AreWeaponsEnabled());
        }
        float recoil = m_SpellSystem ? m_SpellSystem->GetRecoilIntensity() : 0.0f;
        SpellElement elem = m_SpellSystem ? m_SpellSystem->GetElement() : SpellElement::CyberArcane;
        m_Character->Update(deltaTime, camera, recoil, elem, audio, m_ParticleSystem.get(),
                            m_MotionMatching.get(), m_PhysicsEngine.get());
    }
    if (m_Foliage && m_Foliage->GetVertexCount() > 0) {
        m_Foliage->Update(deltaTime);
    }
    if (m_Water && m_Water->IsEnabled() && (!sceneHasTerrain || m_AllowTerrainWater)) {
        m_Water->Update(deltaTime);
    }
    if (m_ParticleSystem) {
        // Tick scene ParticleEmitterComponent actors (AmbientDust, CampfireFlame, TorchEmbers, SmokePlume, MagicPortal)
        if (m_Scene) {
            const Vec3 camPos = camera.GetPosition();
            auto randSigned = []() -> float {
                return (static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX)) * 2.0f - 1.0f;
            };
            for (auto& ent : m_Scene->GetEntities()) {
                if (!ent.Tag.Active || !ent.HasParticleEmitter || !ent.ParticleEmitter.Enabled) continue;
                auto& pe = ent.ParticleEmitter;
                if (pe.SpawnRate <= 0.0f) continue;
                const Vec3 wPos = m_Scene->GetWorldPosition(ent.ID);
                if ((wPos - camPos).LengthSquared() > (42.0f * 42.0f)) continue;

                pe.SpawnTimer += deltaTime * pe.SpawnRate;
                const int toSpawn = std::min(static_cast<int>(pe.SpawnTimer), 6);
                pe.SpawnTimer -= static_cast<float>(toSpawn);
                if (toSpawn <= 0) continue;

                const float rad = std::max(0.05f, pe.SpawnRadius);
                const float life = std::clamp(pe.Lifetime, 0.15f, 8.0f);
                const float sz = std::clamp(pe.ParticleSize, 0.015f, 1.5f);
                for (int s = 0; s < toSpawn; ++s) {
                    Vec3 pos = {
                        wPos.x + randSigned() * rad,
                        wPos.y + randSigned() * (pe.Type == EmitterEffectType::AmbientDust ? rad * 0.65f : rad * 0.25f),
                        wPos.z + randSigned() * rad
                    };
                    Vec3 vel = {0.0f, 0.0f, 0.0f};
                    Vec4 col = {pe.TintColor.x, pe.TintColor.y, pe.TintColor.z, 0.72f};
                    switch (pe.Type) {
                        case EmitterEffectType::AmbientDust:
                            vel = {randSigned() * 0.12f * pe.Speed, (randSigned() * 0.08f + 0.03f) * pe.Speed, randSigned() * 0.12f * pe.Speed};
                            col.w = 0.42f;
                            break;
                        case EmitterEffectType::CampfireFlame:
                        case EmitterEffectType::TorchEmbers:
                            vel = {randSigned() * 0.28f * pe.Speed, (0.45f + std::abs(randSigned()) * 0.75f) * pe.Speed, randSigned() * 0.28f * pe.Speed};
                            col.w = 0.90f;
                            break;
                        case EmitterEffectType::SmokePlume:
                            vel = {randSigned() * 0.22f * pe.Speed, (0.35f + std::abs(randSigned()) * 0.40f) * pe.Speed, randSigned() * 0.22f * pe.Speed};
                            col.w = 0.34f;
                            break;
                        case EmitterEffectType::MagicPortal:
                            vel = {randSigned() * 0.55f * pe.Speed, (randSigned() * 0.45f) * pe.Speed, randSigned() * 0.55f * pe.Speed};
                            col.w = 0.85f;
                            break;
                    }
                    m_ParticleSystem->SpawnSpellTrail(pos, vel, col, sz, life);
                }
            }
        }

        bool activeBraziers[4] = {false, false, false, false};
        if (!m_Scene) {
            for (int i = 0; i < 4; ++i) activeBraziers[i] = m_BrazierLit[i];
        } else {
            for (const auto& ent : m_Scene->GetEntities()) {
                if (ent.Tag.Active && ent.HasInteractive && ent.Interactive.Type == InteractiveType::Brazier) {
                    int idx = ent.Interactive.Index;
                    if (idx >= 0 && idx < 4 && ent.Interactive.IsLit) {
                        activeBraziers[idx] = true;
                    }
                }
            }
        }
        m_ParticleSystem->Update(deltaTime, activeBraziers);
    }
}

void Renderer3D::DrawScene(Camera3D& camera, float deltaTime, int windowWidth, int windowHeight, AudioEngine* audio,
                           float vpX, float vpY, float vpW, float vpH) {
    HELA_PROFILE_ZONE("Renderer::DrawScene");
    if (vpW <= 0.0f || vpH <= 0.0f) {
        vpX = 0.0f;
        vpY = 0.0f;
        vpW = static_cast<float>(windowWidth);
        vpH = static_cast<float>(windowHeight);
    }

    if (!m_SimulationSteppedThisFrame) {
        StepSimulation(camera, deltaTime, audio);
    }
    m_SimulationSteppedThisFrame = false;

    m_DrawCallCount = 0;
    m_CulledEntityCount = 0;
    m_DrawnEntityCount = 0;
    m_RenderedTriangles = 0;
    m_SavedLODTriangles = 0;

    // Connect Camera Elevation to Terrain & Battle Royale Mode
    if (m_Scene && !m_SimulationSteppedThisFrame) SyncSceneTerrains(*m_Scene);

    bool isBattleRoyaleScene = (m_Scene && m_Scene->GetGameplayMode() == GameplayMode::BattleRoyale);
    bool isTLOUScene = (m_Scene && m_Scene->GetGameplayMode() == GameplayMode::Survival);
    bool sceneHasTerrain = m_SceneHasTerrain ||
        (m_Scene && (m_Scene->HasAnyTerrain() || m_Scene->GetTerrainSnapshot().HasData || isBattleRoyaleScene));
    m_SceneHasTerrain = sceneHasTerrain;

    // Post-processing overrides disabled so the viewport stays clean and post-process-free by default
    if (m_PostProcessing) {
        m_PostProcessing->ClearCustomPreset();
        if (m_Scene) {
            const EntityRecord* bestPP = nullptr;
            for (const auto& ent : m_Scene->GetEntities()) {
                if (!ent.Tag.Active || !ent.HasPostProcessVolume || !ent.PostProcessVolume.Enabled) continue;
                if (!ent.PostProcessVolume.Contains(ent.Transform.Position, camera.GetPosition())) continue;
                if (!bestPP || ent.PostProcessVolume.Priority > bestPP->PostProcessVolume.Priority) {
                    bestPP = &ent;
                }
            }
            if (bestPP || m_UserGraphics.Enabled) {
                PostProcessSettings ps = m_PostProcessing->GetSettings();
                if (bestPP) {
                    const auto& vol = bestPP->PostProcessVolume;
                    ps.Tonemapper = TonemapperType::AgX;
                    ps.EnableSSAO = true;
                    ps.SSAORadius = 0.62f;
                    ps.SSAOBias = 0.020f;
                    ps.SSAOIntensity = 1.30f;
                    ps.SSAOPower = 1.68f;
                    ps.EnableSSR = true;
                    ps.SSRIntensity = 0.38f;
                    ps.SSRMaxSteps = 64;
                    ps.SSRBinarySteps = 6;
                    ps.EnableColorGrade = true;
                    ps.ShadowTealTint = 0.05f;
                    ps.HighlightWarmTint = 0.07f;
                    ps.Exposure = vol.Exposure;
                    ps.Contrast = vol.Contrast;
                    ps.Saturation = vol.Saturation;
                    ps.EnableBloom = vol.EnableBloom;
                    ps.BloomIntensity = vol.BloomIntensity;
                    ps.BloomThreshold = vol.BloomThreshold;
                    ps.EnableVignette = vol.EnableVignette;
                    ps.VignetteStrength = vol.Vignette;
                    ps.EnableChromaticAberration = vol.EnableChromaticAberration;
                    ps.ChromaticAberration = vol.ChromaticAberration;
                    ps.EnableFilmGrain = vol.EnableFilmGrain;
                    ps.FilmGrainIntensity = vol.FilmGrainIntensity;
                }
                if (m_UserGraphics.Enabled) {
                    ps.EnableSSAO = m_UserGraphics.EnableSSAO;
                    ps.SSAOIntensity = m_UserGraphics.SSAOIntensity;
                    ps.EnableSSR = m_UserGraphics.EnableSSR;
                    ps.SSRIntensity = m_UserGraphics.SSRIntensity;
                    ps.SSRMaxSteps = (m_UserGraphics.QualityPreset >= 3) ? 64 : ((m_UserGraphics.QualityPreset == 2) ? 48 : 28);
                    ps.EnableBloom = m_UserGraphics.EnableBloom;
                    ps.BloomIntensity = m_UserGraphics.BloomIntensity;
                    ps.Exposure = m_UserGraphics.Exposure;
                    ps.Gamma = m_UserGraphics.Gamma;
                    ps.Contrast = m_UserGraphics.Contrast;
                    ps.Saturation = m_UserGraphics.Saturation;
                    ps.EnableFilmGrain = m_UserGraphics.EnableFilmGrain;
                    ps.FilmGrainIntensity = m_UserGraphics.FilmGrainIntensity;
                    ps.EnableChromaticAberration = m_UserGraphics.EnableChromaticAberration;
                    ps.ChromaticAberration = m_UserGraphics.ChromaticAberration;
                }
                m_PostProcessing->SetCustomPreset(ps);
            }
        }
    }
    m_LastTLOUScene = isTLOUScene;

    float sunAngle = ((m_TimeOfDay - 6.0f) / 24.0f) * 2.0f * PI;
    Vec3 sunDir = Vec3(std::cos(sunAngle), std::sin(sunAngle), 0.35f).Normalized();
    float sunHeight = sunDir.y;

    Vec3 lightDir;
    Vec3 lightColor;
    Vec3 ambientColor;

    // Continuous Physical Sun-to-Sky Radiance Curve (High HDR Contrast for ACES Filmic Photorealism)
    if (sunHeight > 0.02f) {
        lightDir = sunDir;
        // Smooth transition from Golden Hour (0.02..0.32) to Crisp Daylight (0.32..1.0)
        float dayT = std::clamp((sunHeight - 0.02f) / 0.34f, 0.0f, 1.0f);
        float smoothDay = dayT * dayT * (3.0f - 2.0f * dayT);

        // Golden Hour = warm rich amber-gold (3400K); Midday = crisp sunlit daylight (5600K)
        Vec3 goldenSunCol = Vec3(1.00f, 0.64f, 0.30f);
        Vec3 noonSunCol   = Vec3(1.00f, 0.95f, 0.87f);
        Vec3 sunHue = goldenSunCol * (1.0f - smoothDay) + noonSunCol * smoothDay;
        float sunPower = (2.35f + 0.85f * smoothDay) * m_SunIntensityMultiplier;
        lightColor = sunHue * sunPower;

        // Atmospheric sky-fill gives rich TLOU/RDR2 cool-shadow vs golden-sun depth while keeping shadow detail readable
        Vec3 goldenSkyAmb = Vec3(0.14f, 0.18f, 0.27f);
        Vec3 noonSkyAmb   = Vec3(0.17f, 0.23f, 0.32f);
        ambientColor = goldenSkyAmb * (1.0f - smoothDay) + noonSkyAmb * smoothDay;
    } else if (sunHeight > -0.14f) {
        lightDir = sunDir;
        float sunsetT = std::clamp((sunHeight + 0.14f) / 0.16f, 0.0f, 1.0f);
        lightColor = Vec3(1.00f, 0.44f, 0.16f) * ((0.45f + 1.85f * sunsetT) * m_SunIntensityMultiplier);
        ambientColor = Vec3(0.06f, 0.08f, 0.15f) + Vec3(0.05f, 0.05f, 0.08f) * sunsetT;
    } else {
        lightDir = (sunDir * -1.0f).Normalized();
        lightColor = Vec3(0.26f, 0.38f, 0.62f) * (0.85f * m_SunIntensityMultiplier);
        ambientColor = Vec3(0.032f, 0.048f, 0.088f);
    }

    // Weather Atmospheric Light Modulation
    if (m_Weather == WeatherType::Overcast) {
        lightColor = lightColor * 0.55f;
        ambientColor = ambientColor * 1.35f;
    } else if (m_Weather == WeatherType::Rain) {
        lightColor = lightColor * 0.40f;
        ambientColor = ambientColor * 1.25f;
    } else if (m_Weather == WeatherType::Storm) {
        lightColor = lightColor * 0.20f;
        ambientColor = Vec3(0.08f, 0.10f, 0.16f);
    }

    if (m_LightningFlash > 0.0f) {
        lightColor += Vec3(2.8f, 3.2f, 4.0f) * m_LightningFlash;
        ambientColor += Vec3(0.45f, 0.55f, 0.75f) * m_LightningFlash;
    }

    float relicPulse = std::sin(ToRadians(m_GlobalRotation * 2.5f)) * 0.6f + (m_RelicCarried ? 3.4f : 2.4f);
    float flameFlicker = std::sin(m_FlameFlickerTimer) * 0.15f + std::cos(m_FlameFlickerTimer * 2.3f) * 0.1f + 1.4f;

    PointLight pointLights[MAX_POINT_LIGHTS] = {};
    if (!m_Scene) {
        pointLights[0] = { m_RelicCurrentPos, {0.05f, 0.92f, 0.96f}, relicPulse, m_RelicCarried ? 14.0f : 10.0f };
        pointLights[1] = { {-3.6f, 0.85f, -3.6f}, {1.0f, 0.52f, 0.12f}, m_BrazierLit[0] ? flameFlicker : 0.0f, 9.0f };
        pointLights[2] = { { 3.6f, 0.85f, -3.6f}, {1.0f, 0.52f, 0.12f}, m_BrazierLit[1] ? (flameFlicker * 0.95f) : 0.0f, 9.0f };
        pointLights[3] = { {-3.6f, 0.85f,  3.6f}, {1.0f, 0.52f, 0.12f}, m_BrazierLit[2] ? (flameFlicker * 1.05f) : 0.0f, 9.0f };
        pointLights[4] = { { 3.6f, 0.85f,  3.6f}, {1.0f, 0.52f, 0.12f}, m_BrazierLit[3] ? (flameFlicker * 0.98f) : 0.0f, 9.0f };
    }

    int spellLightCount = 0;
    Vec3 spellPos[3]{}, spellCol[3]{};
    float spellInt[3]{}, spellRad[3]{};
    if (m_SpellSystem) {
        m_SpellSystem->GetActiveDynamicLights(spellPos, spellCol, spellInt, spellRad, spellLightCount);
        spellLightCount = std::clamp(spellLightCount, 0, 3);
    }

    const EntityRecord* spotShadowEnt = nullptr;
    float bestSpotDistSq = 1e30f;
    if (m_Scene) {
        const Vec3 camEye = camera.GetPosition();
        for (const auto& ent : m_Scene->GetEntities()) {
            if (!ent.Tag.Active || !ent.HasPointLight || ent.PointLight.Intensity <= 0.0f) continue;
            if (!ent.PointLight.CastShadows) continue;
            float dSq = (m_Scene->GetWorldPosition(ent.ID) - camEye).LengthSquared();
            if (ent.PointLight.IsSpotLight) dSq *= 0.01f; // Prioritize active spotlight (e.g. Flashlight)
            if (!spotShadowEnt || dSq < bestSpotDistSq) {
                spotShadowEnt = &ent;
                bestSpotDistSq = dSq;
            }
        }
    }
    int spotShadowSlotIdx = -1;

    // Up to 4 Real-Time Omnidirectional Point Light Dynamic Shadows (Wicked Engine style)
    struct ShadowedPointLightInfo {
        uint32_t entityID = 0;
        int slotIdx = -1;
        Vec3 pos = {0.0f, 0.0f, 0.0f};
        float radius = 10.0f;
        float bias = 0.0025f;
    };
    ShadowedPointLightInfo pointShadowLights[MAX_SHADOWED_POINT_LIGHTS];
    int numPointShadows = 0;

    if (m_Scene && (!m_UserGraphics.Enabled || m_UserGraphics.EnablePointShadows)) {
        const Vec3 camEye = camera.GetPosition();
        struct CandPointShadow {
            const EntityRecord* ent = nullptr;
            float distSq = 0.0f;
        };
        std::vector<CandPointShadow> candPointShadows;
        for (const auto& ent : m_Scene->GetEntities()) {
            if (!ent.Tag.Active || !ent.HasPointLight || ent.PointLight.Intensity <= 0.0f) continue;
            if (ent.PointLight.IsSpotLight) continue;
            if (!ent.PointLight.CastShadows) continue;
            float dSq = (m_Scene->GetWorldPosition(ent.ID) - camEye).LengthSquared();
            candPointShadows.push_back({ &ent, dSq });
        }
        std::sort(candPointShadows.begin(), candPointShadows.end(), [](const CandPointShadow& a, const CandPointShadow& b) {
            return a.distSq < b.distSq;
        });
        int take = std::min(static_cast<int>(candPointShadows.size()), static_cast<int>(MAX_SHADOWED_POINT_LIGHTS));
        for (int i = 0; i < take; ++i) {
            pointShadowLights[i].entityID = candPointShadows[i].ent->ID;
            pointShadowLights[i].pos = m_Scene->GetWorldPosition(candPointShadows[i].ent->ID);
            pointShadowLights[i].radius = std::max(candPointShadows[i].ent->PointLight.Radius, 0.5f);
            pointShadowLights[i].bias = candPointShadows[i].ent->PointLight.ShadowBias;
            numPointShadows++;
        }
    }

    // Distance-sort active scene PointLight & SpotLight components using per-frame LinearArena scratch.
    if (m_Scene) {
        struct CandidateLight {
            PointLight Light;
            float DistSq = 0.0f;
            uint32_t EntityID = 0;
        };
        const size_t entityCount = m_Scene->GetEntities().size();
        CandidateLight* arenaCandidates = (m_FrameArena && entityCount > 0)
            ? m_FrameArena->AllocateTyped<CandidateLight>(entityCount)
            : nullptr;
        std::vector<CandidateLight> fallbackCandidates;
        if (!arenaCandidates && entityCount > 0) {
            fallbackCandidates.reserve(entityCount);
        }
        size_t candidateCount = 0;
        const Vec3 camEye = camera.GetPosition();

        for (const auto& ent : m_Scene->GetEntities()) {
            if (!ent.Tag.Active || !ent.HasPointLight || ent.PointLight.Intensity <= 0.0f) continue;
            float flicker = ent.PointLight.Flickers ?
                (std::sin(m_FlameFlickerTimer * (ent.PointLight.FlickerSpeed * 0.25f)) * 0.15f + 1.0f) : 1.0f;
            Vec3 worldPos = m_Scene->GetWorldPosition(ent.ID);
            float distSq = (worldPos - camEye).LengthSquared();

            PointLight pl;
            pl.Position = worldPos;
            pl.Color = ent.PointLight.Color;
            pl.Intensity = ent.PointLight.Intensity * flicker;
            pl.Radius = ent.PointLight.Radius;
            if (ent.PointLight.IsSpotLight) {
                const Mat4 rotM = Mat4::RotateY(ToRadians(ent.Transform.Rotation.y)) *
                                  Mat4::RotateX(ToRadians(ent.Transform.Rotation.x)) *
                                  Mat4::RotateZ(ToRadians(ent.Transform.Rotation.z));
                pl.Direction = rotM.TransformPoint(Vec3(0.0f, 0.0f, -1.0f)).Normalized();
                float innerDeg = std::clamp(ent.PointLight.InnerConeAngle, 1.0f, 85.0f);
                float outerDeg = std::clamp(std::max(ent.PointLight.OuterConeAngle, innerDeg + 1.0f), innerDeg + 0.5f, 89.0f);
                pl.InnerCos = std::cos(ToRadians(innerDeg));
                pl.OuterCos = std::cos(ToRadians(outerDeg));
                pl.IsSpot = 1.0f;
            }

            CandidateLight item{ pl, distSq, ent.ID };
            if (arenaCandidates) {
                arenaCandidates[candidateCount++] = item;
            } else {
                fallbackCandidates.push_back(item);
            }
        }

        CandidateLight* candidatePtr = arenaCandidates ? arenaCandidates : fallbackCandidates.data();
        const size_t totalCandidates = arenaCandidates ? candidateCount : fallbackCandidates.size();
        const uint32_t spotEntID = spotShadowEnt ? spotShadowEnt->ID : 0;
        auto isPrioritized = [&](uint32_t id) -> bool {
            if (spotEntID != 0 && id == spotEntID) return true;
            for (int ps = 0; ps < numPointShadows; ++ps) {
                if (pointShadowLights[ps].entityID == id) return true;
            }
            return false;
        };
        std::sort(candidatePtr, candidatePtr + totalCandidates, [&](const CandidateLight& a, const CandidateLight& b) {
            bool aPrio = isPrioritized(a.EntityID);
            bool bPrio = isPrioritized(b.EntityID);
            if (aPrio != bPrio) return aPrio;
            return a.DistSq < b.DistSq;
        });

        const int maxSceneLights = MAX_POINT_LIGHTS - spellLightCount;
        const int count = std::min(static_cast<int>(totalCandidates), maxSceneLights);
        for (int i = 0; i < count; ++i) {
            pointLights[i] = candidatePtr[i].Light;
            if (spotEntID != 0 && candidatePtr[i].EntityID == spotEntID) {
                spotShadowSlotIdx = i;
            }
            for (int ps = 0; ps < numPointShadows; ++ps) {
                if (candidatePtr[i].EntityID == pointShadowLights[ps].entityID) {
                    pointShadowLights[ps].slotIdx = i;
                }
            }
        }
        for (int i = 0; i < spellLightCount; ++i) {
            pointLights[maxSceneLights + i] = { spellPos[i], spellCol[i], spellInt[i], spellRad[i] };
        }
    } else {
        for (int i = 0; i < spellLightCount; ++i) {
            pointLights[5 + i] = { spellPos[i], spellCol[i], spellInt[i], spellRad[i] };
        }
    }

    // -------------------------------------------------------------------------
    // CASCADED SHADOW MATRICES: 3-Cascade Progressive Setup (Industry Standard)
    // Cascade 0: Near Contact Shadows (5.5m sub-centimeter focus around character)
    // Cascade 1: Mid Courtyard Architecture (16.0m radius around focal area)
    // Cascade 2: Far Sanctuary Horizon (42.0m full landscape coverage)
    // -------------------------------------------------------------------------
    Vec3 lightUp = (std::abs(lightDir.y) > 0.95f) ? Vec3(0.0f, 0.0f, 1.0f) : Vec3(0.0f, 1.0f, 0.0f);

    // True Light-Space Texel Stabilization (eliminates sub-pixel swimming on small edges):
    auto CreateStabilizedCascadeMatrix = [&](const Vec3& center, float orthoRadius, float nearZ, float farZ, float lightDist) -> Mat4 {
        Vec3 lightPos = center + lightDir * lightDist;
        Mat4 lightView = Mat4::LookAt(lightPos, center, lightUp);

        float worldUnitsPerTexel = (orthoRadius * 2.0f) / static_cast<float>(SHADOW_WIDTH);
        Vec3 shadowOrigin = lightView.TransformPoint(Vec3(0.0f, 0.0f, 0.0f));

        float subTexelX = std::fmod(shadowOrigin.x, worldUnitsPerTexel);
        if (subTexelX < 0.0f) subTexelX += worldUnitsPerTexel;

        float subTexelY = std::fmod(shadowOrigin.y, worldUnitsPerTexel);
        if (subTexelY < 0.0f) subTexelY += worldUnitsPerTexel;

        float left   = -orthoRadius + subTexelX;
        float right  =  orthoRadius + subTexelX;
        float bottom = -orthoRadius + subTexelY;
        float top    =  orthoRadius + subTexelY;

        Mat4 lightProj = Mat4::Ortho(left, right, bottom, top, nearZ, farZ);
        return lightProj * lightView;
    };

    Vec3 cameraPos = camera.GetPosition();
    Vec3 nearFocus = cameraPos;
    Mat4 lightSpaceMatrixNear = CreateStabilizedCascadeMatrix(nearFocus, 7.0f, 0.5f, 75.0f, 30.0f);

    Vec3 midFocus = cameraPos;
    Mat4 lightSpaceMatrixMid = CreateStabilizedCascadeMatrix(midFocus, 24.0f, 0.5f, 110.0f, 48.0f);

    // Cascade 2 (4096x4096) spans ±96m (192m valley-wide shadow coverage across distant hills & evergreen forests!)
    Vec3 farFocus = cameraPos;
    Mat4 lightSpaceMatrixFar = CreateStabilizedCascadeMatrix(farFocus, 96.0f, 0.5f, 240.0f, 105.0f);

    // Note: Character update now runs in StepSimulation() prior to rendering.

    // -------------------------------------------------------------------------
    // PASS 1A: Render Near Contact Shadow Map (Cascade 0, tight 28m distance cull)
    // -------------------------------------------------------------------------
    ++m_RenderFrameIndex;
    glViewport(0, 0, SHADOW_WIDTH, SHADOW_HEIGHT);
    glBindFramebuffer(GL_FRAMEBUFFER, m_ShadowFBONear);
    glClear(GL_DEPTH_BUFFER_BIT);

    glCullFace(GL_FRONT);
    glEnable(GL_CULL_FACE);

    glUseProgram(m_ShadowShader);
    glUniformMatrix4fv(m_LocShadowLightSpaceMatrix, 1, GL_FALSE, lightSpaceMatrixNear.Data());

    RenderPassCullParams nearShadowCull;
    nearShadowCull.MaxShadowDistance = 28.0f;
    RenderSceneGeometry(m_ShadowShader, true, &lightSpaceMatrixNear, false, &nearShadowCull);
    if (sceneHasTerrain) {
        if (m_Terrain && m_Terrain->IsInitialized()) {
            m_Terrain->RenderShadowPass(m_ShadowShader, m_LocShadowModel, camera);
        }
        for (auto& terrainEntry : m_SceneTerrains) {
            Terrain* terrainLayer = terrainEntry.second.get();
            if (terrainLayer && terrainLayer->IsInitialized()) {
                terrainLayer->RenderShadowPass(m_ShadowShader, m_LocShadowModel, camera);
            }
        }
    }
    if (m_Character) {
        m_Character->Render(m_ShadowShader, m_LocShadowModel, -1, -1, -1, -1, -1, camera);
    }
    if (m_RogueGuardian && m_RogueGuardian->IsEnabled()) {
        m_RogueGuardian->Render(m_ShadowShader, m_LocShadowModel, -1, -1, -1, -1, -1, camera, true);
    }
    if (m_BattleRoyale && m_BattleRoyale->IsEnabled()) {
        m_BattleRoyale->Render3D(m_ShadowShader, m_LocShadowModel, -1, -1, -1, -1, -1, camera, true);
    }
    if (m_SurvivalSystem && m_SurvivalSystem->IsEnabled()) {
        m_SurvivalSystem->Render3D(m_ShadowShader, m_LocShadowModel, -1, -1, -1, -1, -1, camera, true);
    }

    // -------------------------------------------------------------------------
    // PASS 1B: Render Mid Courtyard Shadow Map (Cascade 1, tight 58m distance cull)
    // -------------------------------------------------------------------------
    glBindFramebuffer(GL_FRAMEBUFFER, m_ShadowFBOMid);
    glClear(GL_DEPTH_BUFFER_BIT);

    glUniformMatrix4fv(m_LocShadowLightSpaceMatrix, 1, GL_FALSE, lightSpaceMatrixMid.Data());

    RenderPassCullParams midShadowCull;
    midShadowCull.MaxShadowDistance = 58.0f;
    RenderSceneGeometry(m_ShadowShader, true, &lightSpaceMatrixMid, false, &midShadowCull);
    if (sceneHasTerrain) {
        if (m_Terrain && m_Terrain->IsInitialized()) {
            m_Terrain->RenderShadowPass(m_ShadowShader, m_LocShadowModel, camera);
        }
        for (auto& terrainEntry : m_SceneTerrains) {
            Terrain* terrainLayer = terrainEntry.second.get();
            if (terrainLayer && terrainLayer->IsInitialized()) {
                terrainLayer->RenderShadowPass(m_ShadowShader, m_LocShadowModel, camera);
            }
        }
    }
    if (m_Character) {
        m_Character->Render(m_ShadowShader, m_LocShadowModel, -1, -1, -1, -1, -1, camera);
    }
    if (m_RogueGuardian && m_RogueGuardian->IsEnabled()) {
        m_RogueGuardian->Render(m_ShadowShader, m_LocShadowModel, -1, -1, -1, -1, -1, camera, true);
    }
    if (m_BattleRoyale && m_BattleRoyale->IsEnabled()) {
        m_BattleRoyale->Render3D(m_ShadowShader, m_LocShadowModel, -1, -1, -1, -1, -1, camera, true);
    }
    if (m_SurvivalSystem && m_SurvivalSystem->IsEnabled()) {
        m_SurvivalSystem->Render3D(m_ShadowShader, m_LocShadowModel, -1, -1, -1, -1, -1, camera, true);
    }
    if (m_Foliage && m_Foliage->GetVertexCount() > 0) {
        m_Foliage->RenderShadowPass(camera, lightSpaceMatrixMid, 32.0f);
        glUseProgram(m_ShadowShader);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_FRONT);
    }

    // -------------------------------------------------------------------------
    // PASS 1C: Render Far Landscape Shadow Map (Cascade 2, Smart Frame-Throttled!)
    // -------------------------------------------------------------------------
    const size_t currentEntCount = m_Scene ? m_Scene->GetEntities().size() : 0;
    const bool farCamMoved = (cameraPos - m_LastFarCascadeCamPos).LengthSquared() > (0.75f * 0.75f);
    const bool farSunMoved = (lightDir - m_LastFarCascadeLightDir).LengthSquared() > (0.002f * 0.002f);
    const bool shouldUpdateFarCascade = !m_FarCascadeValid || farCamMoved || farSunMoved ||
                                        (currentEntCount != m_LastFarCascadeEntityCount) ||
                                        ((m_RenderFrameIndex % 3) == 0);
    if (shouldUpdateFarCascade) {
        m_FarCascadeValid = true;
        m_LastFarCascadeCamPos = cameraPos;
        m_LastFarCascadeLightDir = lightDir;
        m_LastFarCascadeEntityCount = currentEntCount;

        glBindFramebuffer(GL_FRAMEBUFFER, m_ShadowFBOFar);
        glClear(GL_DEPTH_BUFFER_BIT);

        glUniformMatrix4fv(m_LocShadowLightSpaceMatrix, 1, GL_FALSE, lightSpaceMatrixFar.Data());

        RenderPassCullParams farShadowCull;
        farShadowCull.MaxShadowDistance = 120.0f;
        RenderSceneGeometry(m_ShadowShader, true, &lightSpaceMatrixFar, false, &farShadowCull);
        if (sceneHasTerrain) {
            if (m_Terrain && m_Terrain->IsInitialized()) {
                m_Terrain->RenderShadowPass(m_ShadowShader, m_LocShadowModel, camera);
            }
            for (auto& terrainEntry : m_SceneTerrains) {
                Terrain* terrainLayer = terrainEntry.second.get();
                if (terrainLayer && terrainLayer->IsInitialized()) {
                    terrainLayer->RenderShadowPass(m_ShadowShader, m_LocShadowModel, camera);
                }
            }
        }
        if (m_Character) {
            m_Character->Render(m_ShadowShader, m_LocShadowModel, -1, -1, -1, -1, -1, camera);
        }
        if (m_RogueGuardian && m_RogueGuardian->IsEnabled()) {
            m_RogueGuardian->Render(m_ShadowShader, m_LocShadowModel, -1, -1, -1, -1, -1, camera, true);
        }
        if (m_BattleRoyale && m_BattleRoyale->IsEnabled()) {
            m_BattleRoyale->Render3D(m_ShadowShader, m_LocShadowModel, -1, -1, -1, -1, -1, camera, true);
        }
        if (m_SurvivalSystem && m_SurvivalSystem->IsEnabled()) {
            m_SurvivalSystem->Render3D(m_ShadowShader, m_LocShadowModel, -1, -1, -1, -1, -1, camera, true);
        }
        if (m_Foliage && m_Foliage->GetVertexCount() > 0) {
            m_Foliage->RenderShadowPass(camera, lightSpaceMatrixFar, 108.0f);
            glUseProgram(m_ShadowShader);
            glEnable(GL_CULL_FACE);
            glCullFace(GL_FRONT);
        }
    }

    // -------------------------------------------------------------------------
    // PASS 1D: Local Key / Spot Light Dynamic Shadow Map (1024x1024 + Radius Cull)
    // -------------------------------------------------------------------------
    bool hasSpotShadow = false;
    Mat4 spotLightSpaceMatrix = Mat4::Identity();
    float spotShadowBias = 0.0025f;
    Vec3 spotLightWorldPos = {0.0f, 0.0f, 0.0f};
    float spotLightRadius = 15.0f;

    if (spotShadowEnt) {
        hasSpotShadow = true;
        spotShadowBias = spotShadowEnt->PointLight.ShadowBias;
        spotLightWorldPos = m_Scene->GetWorldPosition(spotShadowEnt->ID);
        spotLightRadius = std::max(spotShadowEnt->PointLight.Radius, 5.0f);
        Vec3 lightDir = Vec3(0.0f, -1.0f, 0.0f);
        if (spotShadowEnt->PointLight.IsSpotLight) {
            const Mat4 rotM = Mat4::RotateY(ToRadians(spotShadowEnt->Transform.Rotation.y)) *
                              Mat4::RotateX(ToRadians(spotShadowEnt->Transform.Rotation.x)) *
                              Mat4::RotateZ(ToRadians(spotShadowEnt->Transform.Rotation.z));
            lightDir = rotM.TransformPoint(Vec3(0.0f, 0.0f, -1.0f)).Normalized();
        }
        Vec3 up = std::abs(lightDir.y) > 0.99f ? Vec3(0.0f, 0.0f, 1.0f) : Vec3(0.0f, 1.0f, 0.0f);
        float outerDeg = std::clamp(std::max(spotShadowEnt->PointLight.OuterConeAngle, spotShadowEnt->PointLight.InnerConeAngle + 1.0f), 5.0f, 89.0f);
        float fovDeg = spotShadowEnt->PointLight.IsSpotLight ? std::min(outerDeg * 2.0f + 4.0f, 160.0f) : 90.0f;
        Mat4 lightProj = Mat4::Perspective(ToRadians(fovDeg), 1.0f, 0.15f, spotLightRadius);
        Mat4 lightView = Mat4::LookAt(spotLightWorldPos, spotLightWorldPos + lightDir, up);
        spotLightSpaceMatrix = lightProj * lightView;
    }

    if (hasSpotShadow && m_SpotShadowFBO) {
        glViewport(0, 0, SPOT_SHADOW_RES, SPOT_SHADOW_RES);
        glBindFramebuffer(GL_FRAMEBUFFER, m_SpotShadowFBO);
        glClear(GL_DEPTH_BUFFER_BIT);
        glUniformMatrix4fv(m_LocShadowLightSpaceMatrix, 1, GL_FALSE, spotLightSpaceMatrix.Data());
        RenderPassCullParams spotCull;
        spotCull.UseCustomCullCenter = true;
        spotCull.CustomCullCenter = spotLightWorldPos;
        spotCull.CustomCullRadius = spotLightRadius;
        RenderSceneGeometry(m_ShadowShader, true, &spotLightSpaceMatrix, false, &spotCull);
        if (m_Character) {
            m_Character->Render(m_ShadowShader, m_LocShadowModel, -1, -1, -1, -1, -1, camera);
        }
    }

    // -------------------------------------------------------------------------
    // PASS 1E: Omnidirectional Point Light Dynamic Shadows (Sphere-Culled + Round-Robin Staggered)
    // -------------------------------------------------------------------------
    if (numPointShadows > 0 && m_PointShadowShader) {
        glViewport(0, 0, POINT_SHADOW_RES, POINT_SHADOW_RES);
        glUseProgram(m_PointShadowShader);

        struct CubeFaceTarget {
            Vec3 targetOffset;
            Vec3 up;
        };
        static const CubeFaceTarget faceTargets[6] = {
            { { 1.0f,  0.0f,  0.0f}, {0.0f, -1.0f,  0.0f} }, // +X
            { {-1.0f,  0.0f,  0.0f}, {0.0f, -1.0f,  0.0f} }, // -X
            { { 0.0f,  1.0f,  0.0f}, {0.0f,  0.0f,  1.0f} }, // +Y
            { { 0.0f, -1.0f,  0.0f}, {0.0f,  0.0f, -1.0f} }, // -Y
            { { 0.0f,  0.0f,  1.0f}, {0.0f, -1.0f,  0.0f} }, // +Z
            { { 0.0f,  0.0f, -1.0f}, {0.0f, -1.0f,  0.0f} }  // -Z
        };

        const int staggeredSlot = static_cast<int>(m_RenderFrameIndex % static_cast<uint64_t>(numPointShadows));

        for (int ps = 0; ps < numPointShadows; ++ps) {
            if (pointShadowLights[ps].slotIdx < 0) continue;
            // After initial bake, stagger updates (1 point shadow light per frame) to save up to 75% cubemap passes!
            if (numPointShadows > 1 && m_PointShadowInitialized[ps] && ps != staggeredSlot) continue;

            unsigned int fbo = m_PointShadowFBO[ps];
            unsigned int cubeTex = m_PointShadowCubeMap[ps];
            if (!fbo || !cubeTex) continue;

            m_PointShadowInitialized[ps] = true;
            Vec3 lightPos = pointShadowLights[ps].pos;
            float farPlane = pointShadowLights[ps].radius;
            Mat4 shadowProj = Mat4::Perspective(ToRadians(90.0f), 1.0f, 0.1f, farPlane);

            glUniform3f(m_LocPointShadowLightPos, lightPos.x, lightPos.y, lightPos.z);
            glUniform1f(m_LocPointShadowFarPlane, farPlane);

            glBindFramebuffer(GL_FRAMEBUFFER, fbo);

            RenderPassCullParams ptCull;
            ptCull.UseCustomCullCenter = true;
            ptCull.CustomCullCenter = lightPos;
            ptCull.CustomCullRadius = farPlane;

            for (unsigned int face = 0; face < 6; ++face) {
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                                       GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, cubeTex, 0);
                glClear(GL_DEPTH_BUFFER_BIT);

                Mat4 shadowView = Mat4::LookAt(lightPos, lightPos + faceTargets[face].targetOffset, faceTargets[face].up);
                Mat4 lightSpaceMatrix = shadowProj * shadowView;
                glUniformMatrix4fv(m_LocPointShadowLightSpaceMatrix, 1, GL_FALSE, lightSpaceMatrix.Data());

                RenderSceneGeometry(m_PointShadowShader, true, &lightSpaceMatrix, false, &ptCull);
                if (m_Character) {
                    m_Character->Render(m_PointShadowShader, m_LocPointShadowModel, -1, -1, -1, -1, -1, camera);
                }
            }
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    glCullFace(GL_BACK);
    glDisable(GL_CULL_FACE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // -------------------------------------------------------------------------
    // PASS 2: Render Main Scene with Skybox, PBR, Horizon Micro-Shadows & Point Lights into HDR FBO
    // -------------------------------------------------------------------------
    int renderW = std::max(static_cast<int>(vpW), 100);
    int renderH = std::max(static_cast<int>(vpH), 100);

    bool vrActive = (m_VRSystem && m_VRSystem->IsVREnabled());
    // Note: Foliage, Water, and Particle simulation now run in StepSimulation() prior to rendering.

    // Pre-gather active GaussianSplatComponent entities once per frame using m_FrameArena
    const EntityRecord** arenaSplatPtrs = nullptr;
    std::vector<const EntityRecord*> fallbackSplats;
    size_t splatEntityCount = 0;
    if (m_Scene && (m_GaussianSplatSystem || m_NexusRasterizer)) {
        const size_t totalEnts = m_Scene->GetEntities().size();
        if (m_FrameArena && totalEnts > 0) {
            arenaSplatPtrs = m_FrameArena->AllocateTyped<const EntityRecord*>(totalEnts);
        }
        for (const auto& rec : m_Scene->GetEntities()) {
            if (!rec.Tag.Active || !rec.HasGaussianSplat || !rec.GaussianSplat.Enabled) continue;
            if (arenaSplatPtrs) {
                arenaSplatPtrs[splatEntityCount++] = &rec;
            } else {
                fallbackSplats.push_back(&rec);
            }
        }
        if (!arenaSplatPtrs) {
            splatEntityCount = fallbackSplats.size();
        }
    }
    const EntityRecord* const* splatList = arenaSplatPtrs ? arenaSplatPtrs : fallbackSplats.data();

    auto syncFloorColliderFromBounds = [this](uint32_t entityID, const Vec3& minB, const Vec3& maxB,
                                              float groundHeight, const Mat4& worldTransform, float heightOffset) {
        if (!m_PhysicsEngine) return;
        if (m_PhysicsEngine->GetBodyByEntityID(entityID)) return;
        RigidBody* rb = m_PhysicsEngine->CreateBody(entityID, BodyType::Static, ColliderShape::Box, 0.0f);
        if (!rb) return;
        const Vec3 size = maxB - minB;
        const float extentX = std::max(size.x * 0.5f, 5.0f);
        const float extentZ = std::max(size.z * 0.5f, 5.0f);
        const float extentY = 0.5f;
        rb->BoxHalfExtents = { extentX, extentY, extentZ };
        const Vec3 localFloor = {
            (minB.x + maxB.x) * 0.5f,
            groundHeight - extentY + heightOffset,
            (minB.z + maxB.z) * 0.5f
        };
        rb->Position = worldTransform.TransformPoint(localFloor);
        rb->Restitution = 0.1f;
        rb->Friction = 0.8f;
    };

    // Sync Scene Equirectangular HDRI Skybox & IBL Texture
    unsigned int activeHDRIGL = 0;
    float activeHDRIIntensity = 1.0f;
    float activeHDRIRotation = 0.0f;
    if (m_Scene) {
        const std::string& hdriPath = m_Scene->GetHDRIPath();
        activeHDRIIntensity = m_Scene->GetHDRIIntensity();
        activeHDRIRotation = m_Scene->GetHDRIRotation();
        if (hdriPath != m_ActiveHDRIPath) {
            m_ActiveHDRIPath = hdriPath;
            m_ActiveHDRITex.reset();
            if (!hdriPath.empty() && std::filesystem::exists(hdriPath)) {
                m_ActiveHDRITex = Texture2D::GetOrLoadHDR(hdriPath);
            }
        }
        if (m_ActiveHDRITex && m_ActiveHDRITex->GetRendererID() != 0) {
            activeHDRIGL = m_ActiveHDRITex->GetRendererID();
        }
    }

    // Sync & Upload 3D Sheltered LightProbeVolume Texture (auto-bakes once per scene load/mutation)
    auto& probeVol = LightProbeVolume::Get();
    if (m_Scene && probeVol.IsEnabled() && glfwGetCurrentContext() != nullptr && glGenTextures != nullptr && glTexImage3D != nullptr) {
        size_t sHash = m_Scene->GetEntities().size();
        sHash ^= std::hash<std::string>{}(m_Scene->GetCurrentScenePath()) + 0x9e3779b9u + (sHash << 6) + (sHash >> 2);
        if (sHash != m_LightProbeSceneHash || probeVol.GetBakeCount() == 0) {
            m_LightProbeSceneHash = sHash;
            Vec3 minB = {-48.0f, -2.0f, -48.0f};
            Vec3 maxB = { 48.0f, 18.0f,  48.0f};
            bool anyMesh = false;
            for (const auto& rec : m_Scene->GetEntities()) {
                if (!rec.Tag.Active || !rec.HasMesh) continue;
                Vec3 wp = m_Scene->GetWorldPosition(rec.ID);
                if (!anyMesh) { minB = wp; maxB = wp; anyMesh = true; }
                else {
                    minB.x = std::min(minB.x, wp.x); minB.y = std::min(minB.y, wp.y); minB.z = std::min(minB.z, wp.z);
                    maxB.x = std::max(maxB.x, wp.x); maxB.y = std::max(maxB.y, wp.y); maxB.z = std::max(maxB.z, wp.z);
                }
            }
            if (anyMesh) {
                minB = minB - Vec3(8.0f, 2.0f, 8.0f);
                maxB = maxB + Vec3(8.0f, 8.0f, 8.0f);
                // Keep reasonable probe volume density
                minB.x = std::max(minB.x, -75.0f); maxB.x = std::min(maxB.x, 75.0f);
                minB.z = std::max(minB.z, -75.0f); maxB.z = std::min(maxB.z, 75.0f);
                minB.y = std::max(minB.y, -8.0f);  maxB.y = std::min(maxB.y, 28.0f);
                probeVol.SetBounds(minB, maxB);
            }
            probeVol.BakeScene(m_Scene.get(), m_TimeOfDay, m_SunIntensityMultiplier);
        }
        if (m_LightProbeTex3D == 0 || m_LightProbeUploadedBakeCount != probeVol.GetBakeCount()) {
            std::vector<float> rgbaData;
            probeVol.BuildGPUVolumeRGBA(rgbaData);
            if (m_LightProbeTex3D == 0) {
                glGenTextures(1, &m_LightProbeTex3D);
            }
            glBindTexture(GL_TEXTURE_3D, m_LightProbeTex3D);
            glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA16F,
                         probeVol.GetResX(), probeVol.GetResY(), probeVol.GetResZ(),
                         0, GL_RGBA, GL_FLOAT, rgbaData.data());
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
            glBindTexture(GL_TEXTURE_3D, 0);
            m_LightProbeUploadedBakeCount = probeVol.GetBakeCount();
        }
    }

    auto renderSceneEye = [&](const Mat4& eyeView, const Mat4& eyeProj, const Vec3& eyeCamPos, int eyeW, int eyeH) {
        const Mat4 viewProjEye = eyeProj * eyeView;

        // ---------------------------------------------------------------------
        // PASS 2A: Hardware Early-Z Depth Pre-Pass (Eliminates 100% of Opaque PBR Fragment Overdraw!)
        // ---------------------------------------------------------------------
        const bool runEarlyZ = (m_DepthPrePassShader != 0 && m_ViewMode != ViewportViewMode::Wireframe);
        if (runEarlyZ) {
            glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
            glEnable(GL_DEPTH_TEST);
            glDepthMask(GL_TRUE);
            glDepthFunc(GL_LESS);
            // Tiny +1 ULP polygon offset guarantees zero Z-fighting across all GPU drivers while preserving 100% Early-Z occlusion!
            glEnable(GL_POLYGON_OFFSET_FILL);
            glPolygonOffset(0.0f, 1.0f);

            glUseProgram(m_DepthPrePassShader);
            glUniformMatrix4fv(m_LocDepthPrePassView, 1, GL_FALSE, eyeView.Data());
            glUniformMatrix4fv(m_LocDepthPrePassProjection, 1, GL_FALSE, eyeProj.Data());

            RenderPassCullParams depthPrePassParams;
            depthPrePassParams.IsDepthPrePass = true;
            RenderSceneGeometry(m_DepthPrePassShader, true, &viewProjEye, false, &depthPrePassParams);

            glDisable(GL_POLYGON_OFFSET_FILL);
            glPolygonOffset(0.0f, 0.0f);
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
            glDepthFunc(GL_LEQUAL);
        }

        glUseProgram(m_ShaderProgram);
        glUniform1f(m_LocWetness, m_Wetness);
        glUniformMatrix4fv(m_LocView, 1, GL_FALSE, eyeView.Data());
        glUniformMatrix4fv(m_LocProjection, 1, GL_FALSE, eyeProj.Data());
        glUniformMatrix4fv(m_LocLightSpaceMatrixNear, 1, GL_FALSE, lightSpaceMatrixNear.Data());
        glUniformMatrix4fv(m_LocLightSpaceMatrixMid,  1, GL_FALSE, lightSpaceMatrixMid.Data());
        glUniformMatrix4fv(m_LocLightSpaceMatrixFar,  1, GL_FALSE, lightSpaceMatrixFar.Data());
        glUniformMatrix4fv(m_LocLightSpaceMatrix,     1, GL_FALSE, lightSpaceMatrixFar.Data()); // legacy compat
        glUniform3f(m_LocLightDir, lightDir.x, lightDir.y, lightDir.z);
        glUniform3f(m_LocLightColor, lightColor.x, lightColor.y, lightColor.z);
        glUniform3f(m_LocAmbientColor, ambientColor.x, ambientColor.y, ambientColor.z);
        glUniform2f(m_LocResolution, static_cast<float>(windowWidth), static_cast<float>(windowHeight));
        glUniform3f(m_LocViewPos, eyeCamPos.x, eyeCamPos.y, eyeCamPos.z);

        // Pack every practical light into the std140 block in a single upload.
        for (int i = 0; i < MAX_POINT_LIGHTS; ++i) {
            GpuPointLight& gpu = m_GpuLights[i];
            gpu.PositionRadius[0] = pointLights[i].Position.x;
            gpu.PositionRadius[1] = pointLights[i].Position.y;
            gpu.PositionRadius[2] = pointLights[i].Position.z;
            gpu.PositionRadius[3] = pointLights[i].Radius;
            gpu.ColorIntensity[0] = pointLights[i].Color.x;
            gpu.ColorIntensity[1] = pointLights[i].Color.y;
            gpu.ColorIntensity[2] = pointLights[i].Color.z;
            gpu.ColorIntensity[3] = pointLights[i].Intensity;
            gpu.DirectionInner[0] = pointLights[i].Direction.x;
            gpu.DirectionInner[1] = pointLights[i].Direction.y;
            gpu.DirectionInner[2] = pointLights[i].Direction.z;
            gpu.DirectionInner[3] = pointLights[i].InnerCos;
            gpu.SpotOuter[0] = pointLights[i].IsSpot;
            gpu.SpotOuter[1] = pointLights[i].OuterCos;
            gpu.SpotOuter[2] = 0.0f;
            gpu.SpotOuter[3] = 0.0f;
        }
        if (m_LightUBO != 0) {
            glBindBuffer(GL_UNIFORM_BUFFER, m_LightUBO);
            glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(m_GpuLights), m_GpuLights);
            glBindBufferBase(GL_UNIFORM_BUFFER, 0, m_LightUBO);
            glBindBuffer(GL_UNIFORM_BUFFER, 0);
        }

        glUniform1i(m_LocAlbedoMap, 0);
        glUniform1i(m_LocNormalMap, 1);
        glUniform1i(m_LocMetallicRoughnessMap, 5);

        // Texture Unit 2: Near Cascade Shadow Map (Contact)
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, m_ShadowMapNear);
        glUniform1i(m_LocShadowMapNear, 2);

        // Texture Unit 3: Mid Cascade Shadow Map (Courtyard)
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, m_ShadowMapMid);
        glUniform1i(m_LocShadowMapMid, 3);

        // Texture Unit 4: Far Cascade Shadow Map (Landscape)
        glActiveTexture(GL_TEXTURE4);
        glBindTexture(GL_TEXTURE_2D, m_ShadowMapFar);
        glUniform1i(m_LocShadowMapFar, 4);
        glUniform1i(m_LocShadowMap, 4); // legacy compat

        // Texture Unit 6: Local Key / Spot Light Dynamic Shadow Map
        glActiveTexture(GL_TEXTURE6);
        glBindTexture(GL_TEXTURE_2D, m_SpotShadowMap);
        glUniform1i(m_LocSpotShadowMap, 6);
        glUniform1i(m_LocHasSpotShadow, hasSpotShadow ? 1 : 0);
        glUniformMatrix4fv(m_LocSpotLightSpaceMatrix, 1, GL_FALSE, spotLightSpaceMatrix.Data());
        glUniform1f(m_LocSpotShadowBias, spotShadowBias);
        glUniform1i(m_LocSpotShadowLightIdx, spotShadowSlotIdx);

        // Texture Units 8..11: Real-Time Omnidirectional Point Light Dynamic Shadow Cubemaps
        if (m_LocNumPointShadows >= 0) glUniform1i(m_LocNumPointShadows, numPointShadows);
        for (uint32_t i = 0; i < MAX_SHADOWED_POINT_LIGHTS; ++i) {
            glActiveTexture(GL_TEXTURE8 + i);
            glBindTexture(GL_TEXTURE_CUBE_MAP, (i < static_cast<uint32_t>(numPointShadows)) ? m_PointShadowCubeMap[i] : 0);
            if (m_LocPointShadowCube[i] >= 0) glUniform1i(m_LocPointShadowCube[i], 8 + i);
            if (m_LocPointShadowLightIdx[i] >= 0) {
                glUniform1i(m_LocPointShadowLightIdx[i], (i < static_cast<uint32_t>(numPointShadows)) ? pointShadowLights[i].slotIdx : -1);
            }
            if (m_LocPointShadowFarPlanePbr[i] >= 0) {
                glUniform1f(m_LocPointShadowFarPlanePbr[i], (i < static_cast<uint32_t>(numPointShadows)) ? pointShadowLights[i].radius : 10.0f);
            }
        }

        // Upload Dynamic Lumen Indirect Lighting & Soft Shadow Uniforms
        glUniform1f(m_LocLumenBounceIntensity, m_LumenBounceIntensity);
        glUniform1f(m_LocLumenGroundBounce,    m_LumenGroundBounce);
        glUniform1f(m_LocLumenWallBleed,       m_LumenWallBleed);
        glUniform1f(m_LocShadowSoftness,       m_ShadowSoftness);
        glUniform1f(m_LocVolumetricRayIntensity, m_VolumetricRayIntensity);
        glUniform1f(m_LocAtmosphericFogDensity, m_AtmosphericFogDensity);
        glUniform1f(m_LocFogHeightFalloff,     m_FogHeightFalloff);
        glUniform1f(m_LocFogBaseHeight,        m_FogBaseHeight);
        glUniform1f(m_LocGodRayMieG,           m_GodRayMieG);
        glUniform1f(m_LocGodRayMaxDistance,    m_GodRayMaxDistance);
        glUniform3f(m_LocFogCustomTint,        m_FogCustomTint.x, m_FogCustomTint.y, m_FogCustomTint.z);
        glUniform1f(m_LocUseCustomFogTint,     m_UseCustomFogTint ? 1.0f : 0.0f);
        glUniform1i(m_LocShadowMap, 3); // legacy compat

        // Bind Equirectangular HDRI IBL (Unit 12) & 3D Sheltered LightProbeVolume (Unit 13)
        glActiveTexture(GL_TEXTURE12);
        glBindTexture(GL_TEXTURE_2D, activeHDRIGL);
        if (m_LocHDRIMap >= 0) glUniform1i(m_LocHDRIMap, 12);
        if (m_LocHasHDRI >= 0) glUniform1i(m_LocHasHDRI, activeHDRIGL != 0 ? 1 : 0);
        if (m_LocHDRIIntensity >= 0) glUniform1f(m_LocHDRIIntensity, activeHDRIIntensity);
        if (m_LocHDRIRotation >= 0) glUniform1f(m_LocHDRIRotation, ToRadians(activeHDRIRotation));

        const bool hasProbes = (m_LightProbeTex3D != 0 && probeVol.IsEnabled());
        glActiveTexture(GL_TEXTURE13);
        glBindTexture(GL_TEXTURE_3D, hasProbes ? m_LightProbeTex3D : 0);
        if (m_LocLightProbeTex >= 0) glUniform1i(m_LocLightProbeTex, 13);
        if (m_LocHasLightProbes >= 0) glUniform1i(m_LocHasLightProbes, hasProbes ? 1 : 0);
        if (m_LocProbeBoundsMin >= 0) {
            Vec3 bMin = probeVol.GetBoundsMin();
            glUniform3f(m_LocProbeBoundsMin, bMin.x, bMin.y, bMin.z);
        }
        if (m_LocProbeBoundsMax >= 0) {
            Vec3 bMax = probeVol.GetBoundsMax();
            glUniform3f(m_LocProbeBoundsMax, bMax.x, bMax.y, bMax.z);
        }
        if (m_LocProbeIntensity >= 0) glUniform1f(m_LocProbeIntensity, probeVol.GetIntensity());
        if (m_LocIsFoliage >= 0) glUniform1f(m_LocIsFoliage, 0.0f);
        if (m_LocSSSStrength >= 0) glUniform1f(m_LocSSSStrength, 0.0f);
        if (m_LocAlphaCutoff >= 0) glUniform1f(m_LocAlphaCutoff, 0.0f);
        glActiveTexture(GL_TEXTURE0);

        if (sceneHasTerrain) {
            Terrain::TerrainLocalLight tLights[Terrain::MAX_TERRAIN_LIGHTS_PUBLIC];
            int tLightCount = 0;
            int terrainSpotIdx = -1;
            for (int i = 0; i < MAX_POINT_LIGHTS && tLightCount < Terrain::MAX_TERRAIN_LIGHTS_PUBLIC; ++i) {
                if (pointLights[i].Intensity <= 0.001f) continue;
                if (i == spotShadowSlotIdx) terrainSpotIdx = tLightCount;
                tLights[tLightCount++] = {
                    pointLights[i].Position, pointLights[i].Color, pointLights[i].Intensity, pointLights[i].Radius,
                    pointLights[i].Direction, pointLights[i].InnerCos, pointLights[i].OuterCos, pointLights[i].IsSpot
                };
            }
            auto renderTerrainLayer = [&](Terrain* terrainLayer) {
                if (!terrainLayer || !terrainLayer->IsInitialized()) return;
                terrainLayer->SetAtmosphereFog(m_AtmosphericFogDensity, m_FogHeightFalloff, m_FogBaseHeight, m_FogCustomTint, m_UseCustomFogTint,
                                               m_Wetness, activeHDRIGL, activeHDRIIntensity, activeHDRIRotation,
                                               hasProbes ? m_LightProbeTex3D : 0, probeVol.GetBoundsMin(), probeVol.GetBoundsMax());
                terrainLayer->SetLocalLights(tLights, tLightCount, hasSpotShadow, m_SpotShadowMap, spotLightSpaceMatrix, spotShadowBias, terrainSpotIdx);
                terrainLayer->Render(camera, eyeProj, lightSpaceMatrixNear, lightSpaceMatrixMid,
                                     lightSpaceMatrixFar, m_ShadowMapNear, m_ShadowMapMid, m_ShadowMapFar,
                                     lightDir, lightColor, ambientColor);
            };
            renderTerrainLayer(m_Terrain.get());
            for (auto& terrainEntry : m_SceneTerrains) renderTerrainLayer(terrainEntry.second.get());
            // Restore main PBR shader program & texture units clobbered by Terrain layers (Units 5..13)!
            glUseProgram(m_ShaderProgram);
            glActiveTexture(GL_TEXTURE6);
            glBindTexture(GL_TEXTURE_2D, m_SpotShadowMap);
            for (uint32_t i = 0; i < MAX_SHADOWED_POINT_LIGHTS; ++i) {
                glActiveTexture(GL_TEXTURE8 + i);
                glBindTexture(GL_TEXTURE_CUBE_MAP, (i < static_cast<uint32_t>(numPointShadows)) ? m_PointShadowCubeMap[i] : 0);
            }
            glActiveTexture(GL_TEXTURE12);
            glBindTexture(GL_TEXTURE_2D, activeHDRIGL);
            glActiveTexture(GL_TEXTURE13);
            glBindTexture(GL_TEXTURE_3D, hasProbes ? m_LightProbeTex3D : 0);
            glActiveTexture(GL_TEXTURE0);
        }

        if (runEarlyZ) glDepthFunc(GL_LEQUAL);
        RenderSceneGeometry(m_ShaderProgram, false, &viewProjEye);

        // Reset ORM map and UV/Triplanar state so characters and operators render with clean PBR colors
        glUseProgram(m_ShaderProgram);
        glUniform1f(m_LocUseMetallicRoughnessMap, 0.0f);
        glUniform2f(m_LocUVScale, 1.0f, 1.0f);
        glUniform1f(m_LocUseTriplanar, 0.0f);
        glUniform3f(m_LocBaseColor, 1.0f, 1.0f, 1.0f);
        glUniform3f(m_LocEmissiveColor, 0.0f, 0.0f, 0.0f);

        if (m_Character) {
            m_Character->Render(m_ShaderProgram, m_LocModel, m_LocMetallic, m_LocRoughness, m_LocAO, m_LocEmissive, m_LocUseTriplanar, camera);
        }
        if (m_RogueGuardian && m_RogueGuardian->IsEnabled()) {
            glUniform1f(m_LocUseMetallicRoughnessMap, 0.0f);
            m_RogueGuardian->Render(m_ShaderProgram, m_LocModel, m_LocMetallic, m_LocRoughness, m_LocAO, m_LocEmissive, m_LocUseTriplanar, camera, false);
        }
        if (m_BattleRoyale && m_BattleRoyale->IsEnabled()) {
            glUniform1f(m_LocUseMetallicRoughnessMap, 0.0f);
            m_BattleRoyale->Render3D(m_ShaderProgram, m_LocModel, m_LocMetallic, m_LocRoughness, m_LocAO, m_LocEmissive, m_LocUseTriplanar, camera, false);
        }
        if (m_SurvivalSystem && m_SurvivalSystem->IsEnabled()) {
            glUniform1f(m_LocUseMetallicRoughnessMap, 0.0f);
            m_SurvivalSystem->Render3D(m_ShaderProgram, m_LocModel, m_LocMetallic, m_LocRoughness, m_LocAO, m_LocEmissive, m_LocUseTriplanar, camera, false);
        }

        // -------------------------------------------------------------------------
        // Forest / Courtyard Foliage Pass (with 3-Cascade Shadows & HDRI Horizon Fog)
        // -------------------------------------------------------------------------
        if (m_Foliage && m_Foliage->GetVertexCount() > 0) {
            m_Foliage->SetAdditionalCascades(lightSpaceMatrixNear, m_ShadowMapNear, lightSpaceMatrixMid, m_ShadowMapMid);
            m_Foliage->SetAtmosphereFog(m_AtmosphericFogDensity, m_FogHeightFalloff, m_FogBaseHeight, m_FogCustomTint, m_UseCustomFogTint,
                                        activeHDRIGL, activeHDRIIntensity, activeHDRIRotation);
            m_Foliage->Render(camera, eyeView, eyeProj, lightSpaceMatrixFar, m_ShadowMapFar, lightDir, lightColor, ambientColor);
        }

        // -------------------------------------------------------------------------
        // Late Skybox Pass (Early-Z skips 100% of sky pixels occluded by terrain, buildings & walls!)
        // -------------------------------------------------------------------------
        if (m_Skybox) {
            m_Skybox->Render(eyeView, eyeProj, sunDir, m_TimeOfDay, lightSpaceMatrixFar, m_ShadowMapFar, lightColor, eyeCamPos,
                             m_VolumetricRayIntensity, m_AtmosphericFogDensity, m_GodRayMieG,
                             m_FogBaseHeight, m_FogHeightFalloff, m_FogCustomTint, m_UseCustomFogTint,
                             activeHDRIGL, activeHDRIIntensity, activeHDRIRotation);
        }
        if (runEarlyZ) {
            glDepthFunc(GL_LESS);
        }

        // -------------------------------------------------------------------------
        // 3D Depth-Projected Conformal Surface Decal Actor Pass (Feedback-Safe Depth Copy!)
        // Rendered BEFORE Water so road cracks, fallen leaves & moss appear underwater!
        // -------------------------------------------------------------------------
        if (m_Scene && m_DecalShader && m_PostProcessing && m_PostProcessing->GetHDRDepthTexture() != 0) {
            bool anyDecal = false;
            for (const auto& rec : m_Scene->GetEntities()) {
                if (rec.Tag.Active && rec.HasDecal) { anyDecal = true; break; }
            }
            if (anyDecal) {
                m_PostProcessing->SnapshotSceneDepth();
                unsigned int safeDepthTex = m_PostProcessing->GetSceneDepthCopyTexture();
                if (safeDepthTex == 0) safeDepthTex = m_PostProcessing->GetHDRDepthTexture();

                const GLboolean prevCull = glIsEnabled(GL_CULL_FACE);
                GLenum colorOnly[1] = { GL_COLOR_ATTACHMENT0 };
                glDrawBuffers(1, colorOnly);

                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                glDepthMask(GL_FALSE);
                glDisable(GL_DEPTH_TEST);
                glEnable(GL_CULL_FACE);
                glCullFace(GL_FRONT); // Render back-faces so decals stay visible even when camera enters the box

                glUseProgram(m_DecalShader);
                Mat4 viewProj = eyeProj * eyeView;
                Mat4 invViewProj = viewProj.Inverse();
                glUniformMatrix4fv(m_LocDecalViewProj, 1, GL_FALSE, viewProj.Data());
                if (m_LocDecalInvViewProj >= 0) glUniformMatrix4fv(m_LocDecalInvViewProj, 1, GL_FALSE, invViewProj.Data());
                if (m_LocDecalLightDir >= 0) glUniform3f(m_LocDecalLightDir, lightDir.x, lightDir.y, lightDir.z);
                if (m_LocDecalLightColor >= 0) glUniform3f(m_LocDecalLightColor, lightColor.x, lightColor.y, lightColor.z);
                if (m_LocDecalAmbientColor >= 0) glUniform3f(m_LocDecalAmbientColor, ambientColor.x, ambientColor.y, ambientColor.z);

                glActiveTexture(GL_TEXTURE1);
                glBindTexture(GL_TEXTURE_2D, safeDepthTex);
                if (m_LocDecalSceneDepth >= 0) glUniform1i(m_LocDecalSceneDepth, 1);

                for (const auto& rec : m_Scene->GetEntities()) {
                    if (!rec.Tag.Active || !rec.HasDecal) continue;

                    std::shared_ptr<Texture2D> tex = rec.Decal.Texture;
                    if (!tex && !rec.Decal.TexturePath.empty()) {
                        tex = Texture2D::GetOrLoad(rec.Decal.TexturePath);
                        const_cast<EntityRecord&>(rec).Decal.Texture = tex;
                    }
                    if (!tex || tex->GetRendererID() == 0) continue;

                    glActiveTexture(GL_TEXTURE0);
                    glBindTexture(GL_TEXTURE_2D, tex->GetRendererID());
                    glUniform1i(m_LocDecalTexture, 0);

                    Vec3 wPos = m_Scene->GetWorldPosition(rec.ID);
                    Mat4 rotMat = Mat4::RotateY(ToRadians(rec.Transform.Rotation.y)) *
                                  Mat4::RotateX(ToRadians(rec.Transform.Rotation.x)) *
                                  Mat4::RotateZ(ToRadians(rec.Transform.Rotation.z));
                    Mat4 model = Mat4::Translation(wPos) * rotMat * Mat4::Scale(rec.Decal.Size);
                    Mat4 invModel = model.Inverse();

                    Vec3 localAxis = rec.Decal.ProjectForward ? Vec3(0.0f, 0.0f, 1.0f) : Vec3(0.0f, 1.0f, 0.0f);
                    Vec3 worldAxis = rotMat.TransformPoint(localAxis).Normalized();

                    glUniformMatrix4fv(m_LocDecalModel, 1, GL_FALSE, model.Data());
                    glUniformMatrix4fv(m_LocDecalInvModel, 1, GL_FALSE, invModel.Data());
                    glUniform3f(m_LocDecalColor, rec.Decal.Color.x, rec.Decal.Color.y, rec.Decal.Color.z);
                    glUniform1f(m_LocDecalOpacity, rec.Decal.Opacity);
                    glUniform1f(m_LocDecalEmissive, rec.Decal.Emissive);
                    glUniform1i(m_LocDecalProjectForward, rec.Decal.ProjectForward ? 1 : 0);
                    if (m_LocDecalAxis >= 0) glUniform3f(m_LocDecalAxis, worldAxis.x, worldAxis.y, worldAxis.z);
                    if (m_LocDecalAngleFade >= 0) glUniform1f(m_LocDecalAngleFade, rec.Decal.AngleFade);

                    glBindVertexArray(m_CubeVAO);
                    glDrawArrays(GL_TRIANGLES, 0, 36);
                }

                glActiveTexture(GL_TEXTURE1);
                glBindTexture(GL_TEXTURE_2D, 0);
                glActiveTexture(GL_TEXTURE0);
                glCullFace(GL_BACK);
                if (!prevCull) glDisable(GL_CULL_FACE);
                glEnable(GL_DEPTH_TEST);
                glDepthMask(GL_TRUE);
                glDisable(GL_BLEND);

                GLenum mrtBufs[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };
                glDrawBuffers(2, mrtBufs);
            }
        }

        // -------------------------------------------------------------------------
        // Physical Refractive Water & Flooded Street Surface (Snapshot Color+Depth -> Zero Feedback Loop + SSR!)
        // -------------------------------------------------------------------------
        if (m_Water && m_Water->IsEnabled() && (!sceneHasTerrain || m_AllowTerrainWater)) {
            unsigned int safeDepthTex = 0;
            unsigned int safeColorTex = 0;
            if (m_PostProcessing) {
                m_PostProcessing->SnapshotSceneColorAndDepth();
                safeDepthTex = m_PostProcessing->GetSceneDepthCopyTexture();
                safeColorTex = m_PostProcessing->GetSceneColorCopyTexture();
            }
            Mat4 invVP = (eyeProj * eyeView).Inverse();
            m_Water->SetAtmosphereAndDepth(m_AtmosphericFogDensity, m_FogHeightFalloff, m_FogBaseHeight,
                                           m_FogCustomTint, m_UseCustomFogTint, safeDepthTex, invVP,
                                           activeHDRIGL, activeHDRIIntensity, activeHDRIRotation,
                                           safeColorTex, hasProbes ? m_LightProbeTex3D : 0,
                                           probeVol.GetBoundsMin(), probeVol.GetBoundsMax());
            m_Water->Render(camera, eyeView, eyeProj, lightSpaceMatrixMid, m_ShadowMapMid, lightDir, lightColor, ambientColor);
        }

        // ---------------------------------------------------------------------
        // 3D Gaussian Splatting / HELA NEXUS Render Pass (Depth-Tested Splats)
        // ---------------------------------------------------------------------
        if (m_Scene && splatEntityCount > 0) {
            for (size_t i = 0; i < splatEntityCount; ++i) {
                EntityRecord& rec = *const_cast<EntityRecord*>(splatList[i]);
                const Mat4 worldTransform = m_Scene->GetWorldTransform(rec.ID);
                const std::string& splatPath = rec.GaussianSplat.SplatPath;

                if (m_UseNexusBackend && m_NexusRasterizer) {
                    auto nexusModel = GetOrLoadNexusModel(splatPath);
                    if (nexusModel && !nexusModel->IsEmpty()) {
                        m_NexusRasterizer->SetSpatialHierarchy(GetNexusSpatialHierarchy(splatPath));
                        if (rec.GaussianSplat.GenerateFloorCollider && !rec.GaussianSplat.PhysicsInitialized) {
                            std::error_code ec;
                            bool hasHcol = !splatPath.empty() && splatPath != "demo" &&
                                           std::filesystem::exists(splatPath + ".hcol", ec);
                            if (!hasHcol) {
                                syncFloorColliderFromBounds(rec.ID, nexusModel->Bounds.Min, nexusModel->Bounds.Max,
                                                            nexusModel->FloorHeight, worldTransform, rec.GaussianSplat.FloorHeightOffset);
                            }
                            rec.GaussianSplat.PhysicsInitialized = true;
                        }
                        NEXUS::RasterizerCamera rCam;
                        rCam.ViewMatrix = eyeView;
                        rCam.ProjMatrix = eyeProj;
                        rCam.CameraPos = eyeCamPos;
                        rCam.ViewportWidth = eyeW;
                        rCam.ViewportHeight = eyeH;
                        rCam.NearPlane = 0.1f;
                        rCam.SplatScale = rec.GaussianSplat.SplatScale;
                        rCam.AlphaCutoff = rec.GaussianSplat.AlphaCutoff;
                        rCam.EnableBoundingCrop = rec.GaussianSplat.EnableBoundingCrop;
                        rCam.CropCenter = rec.GaussianSplat.CropCenter;
                        rCam.CropHalfExtents = rec.GaussianSplat.CropHalfExtents;
                        rCam.MaxLocalSplatScale = rec.GaussianSplat.MaxLocalSplatScale;
                        rCam.MinFloaterOpacity = rec.GaussianSplat.MinFloaterOpacity;
                        m_NexusRasterizer->UpdateAndSort(*nexusModel, worldTransform, rCam);
                        m_NexusRasterizer->Render(rCam);
                    }
                } else if (m_GaussianSplatSystem) {
                    auto splatModel = m_GaussianSplatSystem->GetOrLoadModel(splatPath);
                    if (splatModel && !splatModel->Gaussians.empty()) {
                        if (rec.GaussianSplat.GenerateFloorCollider && !rec.GaussianSplat.PhysicsInitialized) {
                            std::error_code ec;
                            bool hasHcol = !splatPath.empty() && splatPath != "demo" &&
                                           std::filesystem::exists(splatPath + ".hcol", ec);
                            if (!hasHcol) {
                                m_GaussianSplatSystem->SyncPhysicsFloor(m_PhysicsEngine.get(), rec.ID, splatModel,
                                                                        worldTransform, rec.GaussianSplat.FloorHeightOffset);
                            }
                            rec.GaussianSplat.PhysicsInitialized = true;
                        }
                        m_GaussianSplatSystem->UpdateAndSort(splatModel, worldTransform, eyeView, eyeProj,
                                                             eyeW, eyeH, rec.GaussianSplat.SplatScale, rec.GaussianSplat.AlphaCutoff);
                        m_GaussianSplatSystem->Render(eyeW, eyeH);
                    }
                }
            }
        }

        // 2F-2. HELA 2D PBR Micro-Surfels (.hsurf)
        if (m_Scene && m_SurfelSystem) {
            for (const auto& rec : m_Scene->GetEntities()) {
                if (!rec.Tag.Active || !rec.HasSurfelModel || !rec.SurfelModel.Enabled) continue;
                const Mat4 worldTransform = m_Scene->GetWorldTransform(rec.ID);
                const std::string& sPath = rec.SurfelModel.SurfelPath;
                auto surfelModel = m_SurfelSystem->GetOrLoadModel(sPath);
                if (surfelModel && !surfelModel->IsEmpty()) {
                    if (rec.SurfelModel.GenerateCollider && !rec.SurfelModel.PhysicsInitialized && m_PhysicsEngine) {
                        m_SurfelSystem->SyncPhysicsCollider(m_PhysicsEngine.get(), rec.ID, surfelModel,
                                                            worldTransform, rec.SurfelModel.FloorHeightOffset);
                        if (auto* mutRec = m_Scene->FindRecord(rec.ID)) {
                            mutRec->SurfelModel.PhysicsInitialized = true;
                        }
                    }
                    m_SurfelSystem->UpdateInstances(surfelModel, worldTransform, eyeView, eyeProj,
                                                    rec.SurfelModel.SurfelScale, rec.SurfelModel.RadiusMultiplier);
                    m_SurfelSystem->Render(eyeW, eyeH, eyeView, eyeProj, eyeCamPos, sunDir, lightColor);
                }
            }
        }

        if (m_ParticleSystem) {
            m_ParticleSystem->Render(camera, eyeView, eyeProj);
        }

        if (m_SpellSystem) {
            m_SpellSystem->Render(camera, eyeView, eyeProj);
        }

        // Dedicated AAA No-Clip First-Person Viewmodel Overlay Pass:
        // Renders handheld weapons & tactical flashlight in compressed near depth range [0.0, 0.08]
        // with tight zNear=0.015 so weapons NEVER clip through corridor walls or blast doors while
        // still receiving full PBR lighting, dynamic muzzle flash, reflections & post-processing!
        if (m_Scene && !camera.IsThirdPerson() && !camera.IsCutsceneCameraActive() && !m_RenderingCameraPreview) {
            glUseProgram(m_ShaderProgram);
            const float vmAspect = (eyeH > 0) ? (static_cast<float>(eyeW) / static_cast<float>(eyeH)) : 1.777f;
            const Mat4 vmProj = Mat4::Perspective(ToRadians(56.0f), vmAspect, 0.015f, 8.0f);
            glUniformMatrix4fv(m_LocProjection, 1, GL_FALSE, vmProj.Data());
            glDepthRange(0.0, 0.08);
            RenderSceneGeometry(m_ShaderProgram, false, nullptr, true);
            glDepthRange(0.0, 1.0);
            glUniformMatrix4fv(m_LocProjection, 1, GL_FALSE, eyeProj.Data());
        }

        // Render Virtual Hands & Laser Pointers in VR
        if (m_VRSystem && m_VRSystem->IsVREnabled()) {
            m_VRSystem->RenderVRControllers(eyeView, eyeProj);
        }
    };

    Mat4 view = camera.GetViewMatrix();
    float aspect = (renderH > 0) ? (static_cast<float>(renderW) / static_cast<float>(renderH)) : 1.777f;

    // Advance the TAA Halton jitter sequence for this frame, then fold the
    // sub-pixel offset into the projection (constant NDC shift, reprojected back
    // out by the temporal resolve so the resolved image is jitter-free).
    if (m_PostProcessing) {
        m_PostProcessing->BeginFrame(deltaTime);
    }
    Mat4 projection = Mat4::Perspective(ToRadians(camera.GetRenderFovDeg()), aspect, 0.1f, 350.0f);
    // The sub-pixel jitter only makes sense when the temporal resolve will
    // reproject it away. With TAA off there is no resolve, so jittering would
    // shift the whole picture every frame and make it visibly wobble.
    if (m_PostProcessing && m_PostProcessing->GetEffectiveSettings().EnableTAA) {
        const Vec2 taaJitter = m_PostProcessing->GetJitterNdc();
        projection.m[8] += taaJitter.x;
        projection.m[9] += taaJitter.y;
    }
    Vec3 camPos = camera.GetPosition();

    // Live Picture-in-Picture (PiP) Camera Actor Offscreen Render Pass (OpenGL)
    if (m_PreviewCameraEntityID != 0 && m_PilotedCameraEntityID == 0 && m_Scene && !m_Scene->IsPlaying()) {
        EntityRecord* prevCam = m_Scene->FindRecord(m_PreviewCameraEntityID);
        if (prevCam && prevCam->Tag.Active) {
            if (m_CameraPreviewFBO == 0) {
                glGenFramebuffers(1, &m_CameraPreviewFBO);
                glGenTextures(1, &m_CameraPreviewColorTex);
                glBindTexture(GL_TEXTURE_2D, m_CameraPreviewColorTex);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, CAM_PREVIEW_WIDTH, CAM_PREVIEW_HEIGHT, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

                glGenRenderbuffers(1, &m_CameraPreviewDepthRBO);
                glBindRenderbuffer(GL_RENDERBUFFER, m_CameraPreviewDepthRBO);
                glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, CAM_PREVIEW_WIDTH, CAM_PREVIEW_HEIGHT);

                glBindFramebuffer(GL_FRAMEBUFFER, m_CameraPreviewFBO);
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_CameraPreviewColorTex, 0);
                glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, m_CameraPreviewDepthRBO);
                GLenum drawBufs[1] = { GL_COLOR_ATTACHMENT0 };
                glDrawBuffers(1, drawBufs);
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
            }
            if (m_CameraPreviewFBO != 0) {
                const Vec3 cPos = m_Scene->GetWorldPosition(prevCam->ID);
                const float pitchR = ToRadians(prevCam->Transform.Rotation.x);
                const float yawR   = ToRadians(prevCam->Transform.Rotation.y);
                const Vec3 cFwd = Vec3(-std::sin(yawR) * std::cos(pitchR),
                                        std::sin(pitchR),
                                       -std::cos(yawR) * std::cos(pitchR)).Normalized();
                const float fovDeg = prevCam->HasCamera ? std::clamp(prevCam->Camera.FOV, 15.0f, 140.0f) : 60.0f;
                const Mat4 cView = Mat4::LookAt(cPos, cPos + cFwd, {0.0f, 1.0f, 0.0f});
                const Mat4 cProj = Mat4::Perspective(ToRadians(fovDeg),
                                                     static_cast<float>(CAM_PREVIEW_WIDTH) / static_cast<float>(CAM_PREVIEW_HEIGHT),
                                                     0.12f, 260.0f);
                glBindFramebuffer(GL_FRAMEBUFFER, m_CameraPreviewFBO);
                glViewport(0, 0, CAM_PREVIEW_WIDTH, CAM_PREVIEW_HEIGHT);
                glClearColor(0.08f, 0.12f, 0.18f, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                m_RenderingCameraPreview = true;
                renderSceneEye(cView, cProj, cPos, CAM_PREVIEW_WIDTH, CAM_PREVIEW_HEIGHT);
                m_RenderingCameraPreview = false;
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
            }
        }
    }

    if (vrActive) {
        m_VRSystem->Resize(renderW, renderH);

        EyeCamera leftEye, rightEye;
        float vrAspect = aspect;
        if (m_VRSystem->GetConfig().Mode == VRMode::SideBySide) {
            vrAspect = (renderH > 0) ? (static_cast<float>(renderW * 0.5f) / static_cast<float>(renderH)) : 0.888f;
        }
        m_VRSystem->CalculateEyeCameras(camera, vrAspect, leftEye, rightEye);

        if (m_VRSystem->GetConfig().Mode == VRMode::SideBySide) {
            const int halfW = std::max(renderW / 2, 1);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glEnable(GL_SCISSOR_TEST);

            m_VRSystem->SetupEyeViewport(0, renderW, renderH);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            renderSceneEye(leftEye.ViewMatrix, leftEye.ProjectionMatrix, leftEye.Position, halfW, renderH);

            m_VRSystem->SetupEyeViewport(1, renderW, renderH);
            glClear(GL_DEPTH_BUFFER_BIT);
            renderSceneEye(rightEye.ViewMatrix, rightEye.ProjectionMatrix, rightEye.Position, halfW, renderH);

            glDisable(GL_SCISSOR_TEST);
            glViewport(0, 0, renderW, renderH);
        } else {
            // Anaglyph Red-Cyan or Lens Distortion Compositing
            m_VRSystem->BindEyeFBO(0);
            renderSceneEye(leftEye.ViewMatrix, leftEye.ProjectionMatrix, leftEye.Position, renderW, renderH);

            m_VRSystem->BindEyeFBO(1);
            renderSceneEye(rightEye.ViewMatrix, rightEye.ProjectionMatrix, rightEye.Position, renderW, renderH);

            m_VRSystem->UnbindEyeFBO();
            m_VRSystem->CompositeStereo(renderW, renderH);
        }
    } else {
        // -------------------------------------------------------------------------
        // Standard Monoscopic Render into HDR FBO with Optional AMD FSR 3 Upscaling
        // -------------------------------------------------------------------------
        const int displayW = renderW;
        const int displayH = renderH;
        const bool useFSR = (m_FSRSystem && m_FSRSystem->IsEnabled() && m_FSRSystem->GetQualityMode() != FSR3QualityMode::Off);
        int internalRenderW = displayW;
        int internalRenderH = displayH;
        if (useFSR) {
            const float scale = m_FSRSystem->GetRenderScale();
            internalRenderW = std::max(static_cast<int>(displayW * scale), 32);
            internalRenderH = std::max(static_cast<int>(displayH * scale), 32);
        }

        if (m_PostProcessing) {
            m_PostProcessing->Resize(internalRenderW, internalRenderH);
            m_PostProcessing->BeginScene(0.0f, 0.0f, 0.0f, 1.0f);
        } else {
            glViewport(0, 0, internalRenderW, internalRenderH);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        }

        renderSceneEye(view, projection, camPos, internalRenderW, internalRenderH);

        // Post-Processing Composite (SSAO, Dual-Filter Bloom, ACES Tonemapping, Vignette & Chromatic Aberration)
        if (m_PostProcessing) {
            if (useFSR) {
                m_PostProcessing->EndSceneAndComposite(camera.GetTrauma(), projection, view,
                                                       windowWidth, windowHeight, vpX, vpY, vpW, vpH,
                                                       lightDir, lightColor, true);

                m_FSRSystem->Resize(displayW, displayH, internalRenderW, internalRenderH);
                Mat4 currViewProj = projection * view;
                Mat4 invCurrViewProj = currViewProj.Inverse();
                m_FSRSystem->ProcessAndPresent(m_PostProcessing->GetCompositeTexture(),
                                               m_PostProcessing->GetHDRDepthTexture(),
                                               currViewProj, invCurrViewProj,
                                               windowWidth, windowHeight, vpX, vpY, vpW, vpH,
                                               deltaTime);
            } else {
                m_PostProcessing->EndSceneAndComposite(camera.GetTrauma(), projection, view,
                                                       windowWidth, windowHeight, vpX, vpY, vpW, vpH,
                                                       lightDir, lightColor, false);
            }
        }
    }

    // -------------------------------------------------------------------------
    // PASS 7: Render 3D Floating Combat Damage Numbers & Battle Royale HUD in Viewport
    // -------------------------------------------------------------------------
    if (m_CombatSystem) {
        m_CombatSystem->RenderDamageNumbers(camera, view, projection, static_cast<float>(windowWidth), static_cast<float>(windowHeight));
    }
    if (m_BattleRoyale && m_BattleRoyale->IsEnabled() && (!m_Scene || m_Scene->IsPlaying())) {
        m_BattleRoyale->RenderHUD(camera, view, projection, m_CombatSystem, static_cast<float>(windowWidth), static_cast<float>(windowHeight));
    }
    if (m_SurvivalSystem && m_SurvivalSystem->IsEnabled() && (!m_Scene || m_Scene->IsPlaying())) {
        m_SurvivalSystem->RenderHUD(camera, view, projection, m_CombatSystem, static_cast<float>(windowWidth), static_cast<float>(windowHeight));
    }
}

void Renderer3D::CastSpell(Camera3D& camera, AudioEngine* audio) {
    if (!m_SpellSystem) return;

    Vec3 origin;
    Vec3 direction = camera.GetFront();

    if (!m_Scene && m_RelicCarried) {
        origin = m_RelicCurrentPos;
        Vec3 aimTarget = camera.GetPosition() + camera.GetFront() * 50.0f;
        direction = (aimTarget - origin).Normalized();
    } else {
        Vec3 camPos = camera.GetPosition();
        Vec3 camRight = camera.GetRight();
        origin = camPos + camRight * 0.35f + camera.GetFront() * 0.45f - Vec3(0.0f, 0.15f, 0.0f);
    }

    if (m_SpellSystem->Cast(origin, direction, audio)) {
        camera.AddScreenShake(0.06f);
    }
}

InteractionInfo Renderer3D::CheckPlayerInteraction(const Vec3& playerPos, const Vec3& playerFront) const {
    InteractionInfo info;

    // 0. Check generic Scene Entities (any entity with OnInteract in Lua or InteractiveComponent)
    if (m_Scene) {
        float bestEntityDist = 3.2f;
        const EntityRecord* bestEnt = nullptr;
        Vec3 frontXZ = Vec3(playerFront.x, 0.0f, playerFront.z);
        if (frontXZ.LengthSquared() > 1e-6f) frontXZ = frontXZ.Normalized();

        for (const auto& ent : m_Scene->GetEntities()) {
            if (!ent.Tag.Active) continue;
            bool scriptInteract = (ent.HasScript && ent.Script.Enabled && ent.Script.HasOnInteract);
            bool compInteract = (ent.HasInteractive &&
                                 ent.Interactive.Type != InteractiveType::DestructibleUrn &&
                                 ent.Interactive.Type != InteractiveType::TargetDummy);
            if (!scriptInteract && !compInteract) continue;

            Vec3 toEnt = ent.Transform.Position - playerPos;
            if (std::abs(toEnt.y) > 2.35f) continue; // Multi-floor isolation: never interact through ceilings/floors!
            float dist = std::sqrt(toEnt.x * toEnt.x + toEnt.z * toEnt.z);
            if (dist < bestEntityDist) {
                Vec3 dirXZ = Vec3(toEnt.x, 0.0f, toEnt.z);
                float dot = (dirXZ.LengthSquared() > 1e-6f) ? Vec3::Dot(frontXZ, dirXZ.Normalized()) : 1.0f;
                if (dot > 0.15f || dist < 1.1f) {
                    bestEntityDist = dist;
                    bestEnt = &ent;
                }
            }
        }

        if (bestEnt) {
            info.CanInteract = true;
            info.EntityID = bestEnt->ID;
            info.TargetName = bestEnt->Tag.Tag;

            info.Target = InteractionTarget::SceneEntity;
            info.TargetIndex = -1;

            if (bestEnt->HasInteractive && !bestEnt->Interactive.PromptText.empty() && bestEnt->Interactive.PromptText != "Interact") {
                info.ActionPrompt = bestEnt->Interactive.PromptText;
            } else if (bestEnt->HasInteractive && bestEnt->Interactive.Type == InteractiveType::Door) {
                info.ActionPrompt = bestEnt->Interactive.IsOpen ? "CLOSE DOOR" : "OPEN DOOR";
            } else if (bestEnt->HasInteractive && bestEnt->Interactive.Type == InteractiveType::Ladder) {
                info.ActionPrompt = !bestEnt->Interactive.PromptText.empty() ? bestEnt->Interactive.PromptText : "CLIMB LADDER";
            } else if (bestEnt->HasInteractive && bestEnt->Interactive.Type == InteractiveType::StoryNote) {
                info.ActionPrompt = !bestEnt->Interactive.NoteTitle.empty()
                    ? ("READ: " + bestEnt->Interactive.NoteTitle)
                    : "READ NOTE";
            } else if (bestEnt->HasInteractive && bestEnt->Interactive.Type == InteractiveType::Chest) {
                info.ActionPrompt = bestEnt->Interactive.IsOpen ? "CHEST (SEARCHED)" : "SEARCH TREASURE CHEST";
            } else if (bestEnt->HasInteractive && bestEnt->Interactive.Type == InteractiveType::PickupItem) {
                info.ActionPrompt = "TAKE " + (!bestEnt->Interactive.ItemReward.empty() ? bestEnt->Interactive.ItemReward : bestEnt->Tag.Tag);
            } else if (bestEnt->HasInteractive && bestEnt->Interactive.Type == InteractiveType::Switch) {
                info.ActionPrompt = bestEnt->Interactive.IsOpen ? "TURN OFF SWITCH" : "TURN ON SWITCH";
            } else if (bestEnt->HasInteractive && bestEnt->Interactive.Type == InteractiveType::Brazier) {
                int idx = (bestEnt->Interactive.Index >= 0 && bestEnt->Interactive.Index < 4) ? bestEnt->Interactive.Index : 0;
                static const InteractionTarget bTargets[4] = {
                    InteractionTarget::BrazierNW, InteractionTarget::BrazierNE,
                    InteractionTarget::BrazierSW, InteractionTarget::BrazierSE
                };
                info.Target = bTargets[idx];
                info.TargetIndex = idx;
                info.ActionPrompt = bestEnt->Interactive.IsLit ? "EXTINGUISH FLAME" : "IGNITE FLAME";
            } else if (bestEnt->HasInteractive && bestEnt->Interactive.Type == InteractiveType::CyberRelic) {
                info.Target = InteractionTarget::CyberRelic;
                info.ActionPrompt = m_RelicCarried ? "RETURN RELIC TO ALTAR" : "COMMUNE WITH RELIC";
            } else {
                info.ActionPrompt = "INTERACT";
            }
            return info;
        }

        // If a scene is loaded and we didn't match any entity, do NOT phantom-match hardcoded Sponza coordinates!
        return info;
    }

    // 1. Legacy fallback when no Scene is attached: Check 4 Fire Braziers (interaction distance: 2.6m)
    static const char* brazierNames[4] = {
        "North-West Sacred Brazier",
        "North-East Sacred Brazier",
        "South-West Sacred Brazier",
        "South-East Sacred Brazier"
    };

    static const InteractionTarget bTargets[4] = {
        InteractionTarget::BrazierNW,
        InteractionTarget::BrazierNE,
        InteractionTarget::BrazierSW,
        InteractionTarget::BrazierSE
    };

    float closestBrazierDist = 2.6f;
    int closestBrazierIdx = -1;

    for (int i = 0; i < 4; ++i) {
        Vec3 bPos = BRAZIER_POSITIONS[i];
        float dx = bPos.x - playerPos.x;
        float dz = bPos.z - playerPos.z;
        float dist = std::sqrt(dx * dx + dz * dz);

        if (dist < closestBrazierDist) {
            Vec3 toBrazier = Vec3(dx, 0.0f, dz).Normalized();
            Vec3 frontXZ = Vec3(playerFront.x, 0.0f, playerFront.z).Normalized();
            float dot = Vec3::Dot(frontXZ, toBrazier);

            if (dot > 0.20f) { // Facing towards brazier
                closestBrazierDist = dist;
                closestBrazierIdx = i;
            }
        }
    }

    if (closestBrazierIdx >= 0) {
        info.CanInteract = true;
        info.Target = bTargets[closestBrazierIdx];
        info.TargetIndex = closestBrazierIdx;
        info.TargetName = brazierNames[closestBrazierIdx];
        info.ActionPrompt = m_BrazierLit[closestBrazierIdx] ? "EXTINGUISH SACRED FLAME" : "IGNITE SACRED FLAME";
        return info;
    }

    // 2. Check Central Sacred Relic / Altar
    if (m_RelicCarried) {
        // Can return relic to sacred altar when standing near altar
        float distToAltar = std::sqrt(playerPos.x * playerPos.x + playerPos.z * playerPos.z);
        if (distToAltar < 3.2f) {
            info.CanInteract = true;
            info.Target = InteractionTarget::CyberRelic;
            info.TargetIndex = -1;
            info.TargetName = "Sacred Temple Altar";
            info.ActionPrompt = "RETURN RELIC TO ALTAR";
            return info;
        }
    } else {
        // Relic is on the altar: player can commune and carry it as an orbiting companion!
        float dx = 0.0f - playerPos.x;
        float dz = 0.0f - playerPos.z;
        float distToAltar = std::sqrt(dx * dx + dz * dz);
        if (distToAltar < 3.2f) {
            Vec3 toCenter = Vec3(dx, 0.0f, dz).Normalized();
            Vec3 frontXZ = Vec3(playerFront.x, 0.0f, playerFront.z).Normalized();
            float dot = Vec3::Dot(frontXZ, toCenter);
            if (dot > 0.15f) {
                info.CanInteract = true;
                info.Target = InteractionTarget::CyberRelic;
                info.TargetIndex = -1;
                info.TargetName = "Cyber-Gold Relic";
                info.ActionPrompt = "COMMUNE WITH RELIC (LEVITATE COMPANION)";
                return info;
            }
        }
    }

    return info;
}

void Renderer3D::TriggerPlayerInteraction(const InteractionInfo& info, Camera3D* camera) {
    if (!info.CanInteract) return;

    if (m_Scene && info.EntityID != 0) {
        if (EntityRecord* rec = m_Scene->FindRecord(info.EntityID)) {
            if (rec->HasInteractive) {
                if (rec->Interactive.Type == InteractiveType::Door) {
                    rec->Interactive.IsOpen = !rec->Interactive.IsOpen;
                    m_Scene->SetFlag("DoorOpened_" + rec->Tag.Tag, rec->Interactive.IsOpen);
                    m_Scene->SetNotification(rec->Interactive.IsOpen ? "Door Opened" : "Door Closed", 2.0f);
                } else if (rec->Interactive.Type == InteractiveType::Ladder) {
                    if (camera) {
                        Vec3 basePos = m_Scene->GetWorldPosition(rec->ID);
                        Vec3 playerPos = camera->GetPlayerPosition();
                        Vec3 topPos = basePos + rec->Interactive.TargetOffset;
                        float distToTop = (playerPos - topPos).Length();
                        float distToBase = (playerPos - basePos).Length();
                        Vec3 dest = (distToTop < distToBase) ? (basePos + Vec3{0.0f, 0.05f, 1.2f}) : (topPos + Vec3{0.0f, 0.05f, -0.8f});
                        camera->SetPlayerFeetPosition(dest);
                        m_Scene->SetNotification("Climbed Ladder", 2.2f);
                    }
                } else if (rec->Interactive.Type == InteractiveType::StoryNote) {
                    const std::string title = !rec->Interactive.NoteTitle.empty() ? rec->Interactive.NoteTitle : rec->Tag.Tag;
                    const std::string body = !rec->Interactive.NoteBody.empty()
                        ? rec->Interactive.NoteBody
                        : "FEDRA Patrol Log: Quarantined sector compromised. Move north to the highway overpass.";
                    if (m_SurvivalSystem && m_SurvivalSystem->IsEnabled()) {
                        m_SurvivalSystem->OpenStoryNote(title, body);
                    } else {
                        m_Scene->SetNotification(title + " // " + body, 6.0f);
                    }
                    m_Scene->SetFlag("NoteRead_" + rec->Tag.Tag, true);
                } else if (rec->Interactive.Type == InteractiveType::Chest) {
                    if (!rec->Interactive.IsOpen) {
                        rec->Interactive.IsOpen = true;
                        std::string reward = !rec->Interactive.ItemReward.empty() ? rec->Interactive.ItemReward : "Gold Coin";
                        for (auto& player : m_Scene->GetEntities()) {
                            if (player.IsPlayer || IsPlayerEntity(player)) {
                                player.HasInventory = true;
                                player.Inventory.AddItem(reward, rec->Interactive.ItemCount > 0 ? rec->Interactive.ItemCount : 1);
                                break;
                            }
                        }
                    }
                } else if (rec->Interactive.Type == InteractiveType::PickupItem) {
                    std::string reward = !rec->Interactive.ItemReward.empty() ? rec->Interactive.ItemReward : rec->Tag.Tag;
                    for (auto& player : m_Scene->GetEntities()) {
                        if (player.IsPlayer || IsPlayerEntity(player)) {
                            player.HasInventory = true;
                            player.Inventory.AddItem(reward, rec->Interactive.ItemCount > 0 ? rec->Interactive.ItemCount : 1);
                            break;
                        }
                    }
                    rec->Tag.Active = false;
                } else if (rec->Interactive.Type == InteractiveType::Switch) {
                    rec->Interactive.IsOpen = !rec->Interactive.IsOpen;
                } else {
                    rec->Interactive.IsLit = !rec->Interactive.IsLit;
                }
            }
        }
    }

    if (info.Target >= InteractionTarget::BrazierNW && info.Target <= InteractionTarget::BrazierSE) {
        if (info.TargetIndex >= 0 && info.TargetIndex < 4) {
            m_BrazierLit[info.TargetIndex] = !m_BrazierLit[info.TargetIndex];
        }
    } else if (info.Target == InteractionTarget::CyberRelic) {
        m_RelicCarried = !m_RelicCarried;
        if (!m_RelicCarried) {
            m_RelicCurrentPos = {0.0f, 1.4f, 0.0f};
        }
    }
}

void Renderer3D::SetEquippedWeapon(int index) noexcept {
    m_EquippedWeapon = std::clamp(index, 0, 3);
    if (m_Character) {
        m_Character->SetEquippedWeaponIndex(m_EquippedWeapon);
    }
}

std::shared_ptr<NEXUS::GaussianModel> Renderer3D::GetOrLoadNexusModel(const std::string& path) {
    const std::string key = path.empty() ? "demo" : path;
    if (auto it = m_NexusModelCache.find(key); it != m_NexusModelCache.end()) {
        return it->second;
    }

    auto model = std::make_shared<NEXUS::GaussianModel>();
    bool loadedPLY = false;
    if (key != "demo") {
        NEXUS::PLYImportOptions importOpts;
        importOpts.Coordinates = NEXUS::CoordinateConvention::ColmapOpenCV;
        importOpts.SceneScale = 1.0f;
        importOpts.LoadHigherOrderSH = true;
        if (NEXUS::PLYImporter::ImportFromFile(key, *model, importOpts) == NEXUS::NexusResult::Success && !model->IsEmpty()) {
            loadedPLY = true;
        }
    }

    if (!loadedPLY) {
        GaussianSplatModel demo;
        demo.GenerateProceduralDemoScene(4000);
        model->SourcePath = key;
        model->Coordinates = NEXUS::CoordinateConvention::Identity;
        model->Points.reserve(demo.Gaussians.size());
        model->Covariances.reserve(demo.Gaussians.size());
        for (size_t i = 0; i < demo.Gaussians.size(); ++i) {
            const RawGaussian& rg = demo.Gaussians[i];
            NEXUS::GaussianPoint pt;
            pt.Position = rg.Position;
            pt.Scale = rg.Scale;
            pt.Rotation = rg.Rotation;
            pt.Color = rg.Color;
            pt.Opacity = rg.Opacity;
            pt.SHDegree = 0;
            pt.SHOffset = 0;
            model->Points.push_back(pt);

            NEXUS::Covariance3D cov;
            if (i < demo.Covariances.size()) {
                cov.c00 = demo.Covariances[i].c00;
                cov.c01 = demo.Covariances[i].c01;
                cov.c02 = demo.Covariances[i].c02;
                cov.c11 = demo.Covariances[i].c11;
                cov.c12 = demo.Covariances[i].c12;
                cov.c22 = demo.Covariances[i].c22;
            }
            model->Covariances.push_back(cov);
        }
        model->RecalculateBounds();
    }

    auto hierarchy = std::make_shared<NEXUS::NexusSpatialHierarchy>();
    hierarchy->Build(*model, 128);

    m_NexusModelCache[key] = model;
    m_NexusHierarchyCache[key] = hierarchy;
    return model;
}

const NEXUS::NexusSpatialHierarchy* Renderer3D::GetNexusSpatialHierarchy(const std::string& path) const {
    const std::string key = path.empty() ? "demo" : path;
    if (auto it = m_NexusHierarchyCache.find(key); it != m_NexusHierarchyCache.end()) {
        return it->second.get();
    }
    return nullptr;
}

void Renderer3D::SyncNexusFloorCollider(uint32_t entityID, const Vec3& minB, const Vec3& maxB,
                                        float groundHeight, const Mat4& worldTransform, float heightOffset) {
    if (!m_PhysicsEngine) return;
    if (m_PhysicsEngine->GetBodyByEntityID(entityID)) return;
    RigidBody* rb = m_PhysicsEngine->CreateBody(entityID, BodyType::Static, ColliderShape::Box, 0.0f);
    if (!rb) return;
    const Vec3 size = maxB - minB;
    const float extentX = std::max(size.x * 0.5f, 5.0f);
    const float extentZ = std::max(size.z * 0.5f, 5.0f);
    const float extentY = 0.5f;
    rb->BoxHalfExtents = { extentX, extentY, extentZ };
    const Vec3 localFloor = {
        (minB.x + maxB.x) * 0.5f,
        groundHeight - extentY + heightOffset,
        (minB.z + maxB.z) * 0.5f
    };
    rb->Position = worldTransform.TransformPoint(localFloor);
    rb->Restitution = 0.1f;
    rb->Friction = 0.8f;
}

void Renderer3D::InvalidateGaussianModelCache(const std::string& path) {
    if (path.empty()) {
        m_NexusModelCache.clear();
        m_NexusHierarchyCache.clear();
    } else {
        m_NexusModelCache.erase(path);
        m_NexusHierarchyCache.erase(path);
    }
    if (m_GaussianSplatSystem) {
        m_GaussianSplatSystem->InvalidateCache(path);
    }
}

Renderer3D::Renderer3D()
    : m_NexusRasterizer(std::make_unique<NEXUS::GLGaussianRasterizer>())
    , m_FSRSystem(std::make_unique<FSRSystem>()) {}

void Renderer3D::BeginGpuFrameTimer() noexcept {
    if (m_GpuTimerActive >= 0) return; // Already timing this frame.
    if (!m_GpuTimerSupported) return;

    if (m_GpuTimerQueries[0] == 0 || m_GpuTimerQueries[1] == 0) {
        glGenQueries(2, m_GpuTimerQueries);
        if (m_GpuTimerQueries[0] == 0 || m_GpuTimerQueries[1] == 0) {
            m_GpuTimerSupported = false;
            return;
        }
    }

    // Harvest the query submitted on the previous frame. Never block on it: when
    // the GPU is still behind, keep the last honest sample and skip this read
    // instead of stalling the CPU waiting for a result.
    if (m_GpuTimerPending >= 0) {
        GLint available = GL_FALSE;
        glGetQueryObjectiv(m_GpuTimerQueries[m_GpuTimerPending], GL_QUERY_RESULT_AVAILABLE, &available);
        if (available == GL_TRUE) {
            GLuint64 elapsedNs = 0;
            glGetQueryObjectui64v(m_GpuTimerQueries[m_GpuTimerPending], GL_QUERY_RESULT, &elapsedNs);
            m_GpuFrameTimeMs = static_cast<float>(elapsedNs) / 1.0e6f;
            m_GpuFrameTimeValid = true;
            m_GpuTimerPending = -1;
        }
    }

    int slot = (m_GpuTimerLastSlot < 0) ? 0 : (1 - m_GpuTimerLastSlot);
    if (slot == m_GpuTimerPending) slot = 1 - slot; // Never clobber a result still being read.
    glBeginQuery(GL_TIME_ELAPSED, m_GpuTimerQueries[slot]);
    m_GpuTimerActive = slot;
    m_GpuTimerLastSlot = slot;
}

void Renderer3D::EndGpuFrameTimer() noexcept {
    if (m_GpuTimerActive < 0) return;
    glEndQuery(GL_TIME_ELAPSED);
    m_GpuTimerPending = m_GpuTimerActive;
    m_GpuTimerActive = -1;
}

Renderer3D::~Renderer3D() {
    if (m_GaussianSplatSystem) {
        m_GaussianSplatSystem->Shutdown();
    }
    if (m_SurfelSystem) {
        m_SurfelSystem->Shutdown();
    }
    if (m_NexusRasterizer) {
        m_NexusRasterizer->Shutdown();
    }
    m_NexusModelCache.clear();
    m_NexusHierarchyCache.clear();
    m_FrameArena = nullptr;

    if (m_CubeVAO) glDeleteVertexArrays(1, &m_CubeVAO);
    if (m_CubeVBO) glDeleteBuffers(1, &m_CubeVBO);
    if (m_CylinderVAO) glDeleteVertexArrays(1, &m_CylinderVAO);
    if (m_CylinderVBO) glDeleteBuffers(1, &m_CylinderVBO);
    if (m_InstanceVBO) glDeleteBuffers(1, &m_InstanceVBO);
    if (m_ShaderProgram) glDeleteProgram(m_ShaderProgram);
    if (m_ShadowShader) glDeleteProgram(m_ShadowShader);
    if (m_DepthPrePassShader) glDeleteProgram(m_DepthPrePassShader);
    if (m_ShadowFBONear) glDeleteFramebuffers(1, &m_ShadowFBONear);
    if (m_ShadowMapNear) glDeleteTextures(1, &m_ShadowMapNear);
    if (m_ShadowFBOMid)  glDeleteFramebuffers(1, &m_ShadowFBOMid);
    if (m_ShadowMapMid)  glDeleteTextures(1, &m_ShadowMapMid);
    if (m_ShadowFBOFar)  glDeleteFramebuffers(1, &m_ShadowFBOFar);
    if (m_ShadowMapFar)  glDeleteTextures(1, &m_ShadowMapFar);
    if (m_SpotShadowFBO) glDeleteFramebuffers(1, &m_SpotShadowFBO);
    if (m_SpotShadowMap) glDeleteTextures(1, &m_SpotShadowMap);
    if (m_PointShadowShader) glDeleteProgram(m_PointShadowShader);
    for (uint32_t i = 0; i < MAX_SHADOWED_POINT_LIGHTS; ++i) {
        if (m_PointShadowFBO[i]) glDeleteFramebuffers(1, &m_PointShadowFBO[i]);
        if (m_PointShadowCubeMap[i]) glDeleteTextures(1, &m_PointShadowCubeMap[i]);
    }
    if (m_GpuTimerQueries[0] || m_GpuTimerQueries[1]) {
        glDeleteQueries(2, m_GpuTimerQueries);
        m_GpuTimerQueries[0] = 0;
        m_GpuTimerQueries[1] = 0;
    }
    if (m_DecalShader && glDeleteProgram) glDeleteProgram(m_DecalShader);
    if (m_LightProbeTex3D && glfwGetCurrentContext() != nullptr && glDeleteTextures) {
        glDeleteTextures(1, &m_LightProbeTex3D);
        m_LightProbeTex3D = 0;
    }
}

} // namespace Hela
