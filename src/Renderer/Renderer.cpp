#include "Renderer.h"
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
#include <iostream>
#include <vector>
#include <iomanip>
#include <sstream>

namespace Hela {

static const char* s_ShadowVertexShaderSource = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 5) in uvec4 aSkinIndices;
layout (location = 6) in vec4 aSkinWeights;
layout (location = 7) in mat4 aInstanceMatrix;

uniform mat4 uLightSpaceMatrix;
uniform mat4 uModel;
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
        localPosition = vec4(0.0);
        localPosition += GetSkinMatrix(aSkinIndices.x) * vec4(aPos, 1.0) * aSkinWeights.x;
        localPosition += GetSkinMatrix(aSkinIndices.y) * vec4(aPos, 1.0) * aSkinWeights.y;
        localPosition += GetSkinMatrix(aSkinIndices.z) * vec4(aPos, 1.0) * aSkinWeights.z;
        localPosition += GetSkinMatrix(aSkinIndices.w) * vec4(aPos, 1.0) * aSkinWeights.w;
    }
    mat4 modelMat = (uUseInstancing != 0) ? aInstanceMatrix : uModel;
    gl_Position = uLightSpaceMatrix * modelMat * localPosition;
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

struct PointLight {
    vec3 position;
    vec3 color;
    float intensity;
    float radius;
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

uniform PointLight uPointLights[16];

uniform sampler2D uAlbedoMap;
uniform sampler2D uNormalMap;
uniform sampler2D uMetallicRoughnessMap;
uniform float uUseMetallicRoughnessMap;
uniform sampler2D uShadowMapNear;
uniform sampler2D uShadowMapMid;
uniform sampler2D uShadowMapFar;
uniform sampler2D uShadowMap;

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

// Contact-Hardening Percentage Closer Soft Shadows (PCSS)
float SampleCascadeShadowPCSS(sampler2D shadowMap, vec4 lightSpacePos, vec3 normal, vec3 lightDir, float baseRadius) {
    vec3 projCoords = lightSpacePos.xyz / lightSpacePos.w * 0.5 + 0.5;
    if (projCoords.z > 1.0 || projCoords.x < 0.0 || projCoords.x > 1.0 || projCoords.y < 0.0 || projCoords.y > 1.0) {
        return 0.0;
    }

    float NdotL = clamp(dot(normal, lightDir), 0.0, 1.0);
    float bias = max(0.0012 * (1.0 - NdotL), 0.00025);
    vec2 texelSize = 1.0 / vec2(textureSize(shadowMap, 0));

    // STEP 1: Blocker Search (4 representative Poisson samples)
    float blockerDepthSum = 0.0;
    int numBlockers = 0;
    float searchRadius = baseRadius * 1.5;

    for (int i = 0; i < 4; ++i) {
        float sampleDepth = texture(shadowMap, projCoords.xy + poissonDisk[i * 4] * texelSize * searchRadius).r;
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
        float pcfDepth = texture(shadowMap, projCoords.xy + poissonDisk[i] * texelSize * filterRadius).r;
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
    float split0 = 4.8;
    float blend0 = 0.7;
    float split1 = 14.5;
    float blend1 = 1.5;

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
    vec3 albedo;
    vec3 N = geomN;
    float cavityAO = 1.0;

    float mapRoughness = 0.0;
    if (uUseTriplanar > 0.5) {
        // World-Space Triplanar PBR Mapping (Guaranteed 0% Stretching on ALL architecture!)
        vec3 blendWeights = pow(abs(geomN), vec3(8.0));
        blendWeights /= (blendWeights.x + blendWeights.y + blendWeights.z);

        vec2 uvX = FragPos.zy * uTriplanarScale;
        vec2 uvY = FragPos.xz * uTriplanarScale;
        vec2 uvZ = FragPos.xy * uTriplanarScale;

        vec4 colX = texture(uAlbedoMap, uvX);
        vec4 colY = texture(uAlbedoMap, uvY);
        vec4 colZ = texture(uAlbedoMap, uvZ);
        albedo = (colX.rgb * blendWeights.x + colY.rgb * blendWeights.y + colZ.rgb * blendWeights.z) * Color;

        // Macro-Surface Variation (Eliminates obvious tiling on large ground planes)
        float macroWarp = sin(FragPos.x * 0.12 + cos(FragPos.z * 0.16)) * 0.5 + 0.5;
        float macroWash = sin(FragPos.z * 0.08 - sin(FragPos.x * 0.10)) * 0.5 + 0.5;
        vec3 macroTint = mix(vec3(0.94, 0.92, 0.88), vec3(1.04, 1.02, 0.98), macroWarp);
        albedo *= macroTint * (0.92 + 0.15 * macroWash);

        vec4 normX = texture(uNormalMap, uvX);
        vec4 normY = texture(uNormalMap, uvY);
        vec4 normZ = texture(uNormalMap, uvZ);

        cavityAO = clamp((colX.a * blendWeights.x + colY.a * blendWeights.y + colZ.a * blendWeights.z), 0.20, 1.0);
        mapRoughness = (normX.a * blendWeights.x + normY.a * blendWeights.y + normZ.a * blendWeights.z);
        mapRoughness = clamp(mapRoughness * (0.92 + 0.16 * macroWarp), 0.04, 1.0);

        vec3 tnormX = normX.rgb * 2.0 - 1.0;
        vec3 tnormY = normY.rgb * 2.0 - 1.0;
        vec3 tnormZ = normZ.rgb * 2.0 - 1.0;

        vec3 worldNormalX = vec3(tnormX.z * sign(geomN.x), tnormX.y, tnormX.x);
        vec3 worldNormalY = vec3(tnormY.x, tnormY.z * sign(geomN.y), tnormY.y);
        vec3 worldNormalZ = vec3(tnormZ.x, tnormZ.y, tnormZ.z * sign(geomN.z));

        N = normalize(worldNormalX * blendWeights.x + worldNormalY * blendWeights.y + worldNormalZ * blendWeights.z);
    } else {
        vec4 colSample = texture(uAlbedoMap, TexCoord);
        if (colSample.a < 0.25) discard;
        albedo = (length(Color) > 0.05) ? (colSample.rgb * Color) : colSample.rgb;
        cavityAO = clamp(colSample.a, 0.20, 1.0);

        vec4 normalSample = texture(uNormalMap, TexCoord);
        vec3 tangentNormal = normalSample.rgb * 2.0 - 1.0;
        tangentNormal.xy *= 1.35; // Enhanced normal depth for razor-sharp micro-crevices
        tangentNormal = normalize(tangentNormal);
        if (length(tangentNormal) > 0.1 && length(TBN[0]) > 0.1) {
            N = normalize(TBN * tangentNormal);
        } else {
            N = geomN;
        }
        mapRoughness = normalSample.a;
    }
    albedo *= uBaseColor;

    vec3 V = normalize(uViewPos - FragPos);
    vec3 L = normalize(uLightDir);
    vec3 H = normalize(V + L);

    // Clamped Roughness against specular aliasing/fireflies
    float rough = (mapRoughness > 0.01) ? clamp(mapRoughness, 0.04, 1.0) : max(uRoughness, 0.04);
    float metallic = uMetallic;

    if (uUseMetallicRoughnessMap > 0.5) {
        vec4 arm = texture(uMetallicRoughnessMap, TexCoord);
        cavityAO = clamp(arm.r, 0.20, 1.0);
        rough = clamp(arm.g, 0.04, 1.0);
        metallic = clamp(arm.b, 0.0, 1.0);
    }

    // Base Reflectivity F0
    vec3 F0 = vec3(0.04);
    F0 = mix(F0, albedo, metallic);

    // 2. Directional Sun/Moon Cook-Torrance BRDF
    float NDF = DistributionGGX(N, H, rough);
    float G   = GeometrySmith(N, V, L, rough);
    vec3 F    = FresnelSchlick(max(dot(H, V), 0.0), F0);

    vec3 numerator    = NDF * G * F;
    float denominator = 4.0 * max(dot(N, V), 0.0) * max(dot(N, L), 0.0) + 0.0001;
    vec3 specular     = numerator / denominator;

    vec3 kS = F;
    vec3 kD = (vec3(1.0) - kS) * (1.0 - metallic);

    float NdotL = max(dot(N, L), 0.0);
    float geomNdotL = max(dot(geomN, L), 0.0);

    // Smooth Horizon-Based Micro-Shadowing
    float horizonFactor = clamp((NdotL / (geomNdotL + 0.12)) * (geomNdotL * 3.2), 0.0, 1.0);
    float microShadow = mix(0.20, 1.0, horizonFactor);

    float shadow = CalculateCascadedShadow(FragPos, N, L, uViewPos);
    float totalDirectOcclusion = (1.0 - shadow) * microShadow;
    vec3 directSun = (kD * albedo / PI + specular) * uLightColor * NdotL * totalDirectOcclusion;

    // 3. 8 Local Dynamic Cook-Torrance Point Lights with Physical Inverse-Square Falloff
    vec3 localLights = vec3(0.0);
    for (int i = 0; i < 16; ++i) {
        if (uPointLights[i].intensity <= 0.001) continue;
        vec3 pLightDir = uPointLights[i].position - FragPos;
        float dist = length(pLightDir);
        if (dist < uPointLights[i].radius && dist > 0.001) {
            pLightDir = normalize(pLightDir);
            vec3 pH = normalize(V + pLightDir);

            float pNdotL = max(dot(N, pLightDir), 0.0);
            float pGeomNdotL = max(dot(geomN, pLightDir), 0.0);
            float pHorizon = clamp((pNdotL / (pGeomNdotL + 0.12)) * (pGeomNdotL * 3.2), 0.0, 1.0);
            float pMicroShadow = mix(0.25, 1.0, pHorizon);

            // Smooth physical inverse-square attenuation with smooth radius window cutoff
            float dRatio = dist / uPointLights[i].radius;
            float smoothCutoff = clamp(1.0 - dRatio * dRatio * dRatio * dRatio, 0.0, 1.0);
            float attenuation = (smoothCutoff * smoothCutoff) / (dist * dist + 1.0);
            vec3 radiance = uPointLights[i].color * uPointLights[i].intensity * attenuation * 3.2;

            float pNDF = DistributionGGX(N, pH, rough);
            float pG   = GeometrySmith(N, V, pLightDir, rough);
            vec3 pF    = FresnelSchlick(max(dot(pH, V), 0.0), F0);

            vec3 pSpec = (pNDF * pG * pF) / (4.0 * max(dot(N, V), 0.0) * max(dot(N, pLightDir), 0.0) + 0.0001);
            vec3 pkS = pF;
            vec3 pkD = (vec3(1.0) - pkS) * (1.0 - metallic);

            localLights += (pkD * albedo / PI + pSpec) * radiance * pNdotL * pMicroShadow;
        }
    }

    // 4. Split-Sum IBL & Hemispheric Diffuse Bounce (Multi-Lobe Indirect GI)
    vec3 refDir = reflect(-V, N);
    float refSkyBlend = clamp(refDir.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 envSkyColor = mix(uAmbientColor * 0.55, uAmbientColor * 2.2 + vec3(0.08, 0.14, 0.22), refSkyBlend);
    float refSunDot = max(dot(refDir, L), 0.0);
    vec3 envSunColor = uLightColor * pow(refSunDot, mix(96.0, 8.0, rough)) * 1.5;
    vec3 envRadiance = envSkyColor + envSunColor;

    float NoV = max(dot(N, V), 0.0);
    vec2 envBRDF = EnvBRDFApprox(rough, NoV);
    vec3 iblSpecular = envRadiance * (F0 * envBRDF.x + vec3(envBRDF.y)) * uAO * cavityAO;

    // Dynamic Multi-Lobe Indirect Global Illumination
    // 1. Hemispheric Sky Dome Diffuse
    float skyHemisphere = clamp(N.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 skyLobe = uAmbientColor * mix(vec3(0.42, 0.58, 0.82), vec3(0.95, 0.98, 1.05), skyHemisphere);

    // 2. Secondary Sunlit Ground Bounce (Golden Stone Albedo Radiation into underside of arches/hero)
    vec3 groundAlbedo = vec3(0.55, 0.48, 0.38);
    float groundHemisphere = clamp(-N.y * 0.5 + 0.5, 0.0, 1.0);
    float directGroundBounce = max(-N.y, 0.0);
    vec3 groundLobe = uLightColor * groundAlbedo * (directGroundBounce * 0.45 + groundHemisphere * 0.20) * uLumenGroundBounce;

    // 3. Lateral Diffuse Wall-to-Wall Color Bleeding (Sun bounce on vertical surfaces)
    float lateralSunAngle = max(-dot(N, L), 0.0);
    float verticalMask = clamp(1.0 - abs(N.y), 0.0, 1.0);
    vec3 lateralLobe = uLightColor * albedo * (lateralSunAngle * verticalMask * 0.30) * uLumenWallBleed;

    // 4. Local Dynamic Light Indirect Spherical Radiance (Soft fire bounce into shadowed alcoves)
    vec3 pointLightBounce = vec3(0.0);
    for (int i = 0; i < 16; ++i) {
        if (uPointLights[i].intensity <= 0.001) continue;
        vec3 toLight = uPointLights[i].position - FragPos;
        float pDist = length(toLight);
        if (pDist < uPointLights[i].radius * 1.5 && pDist > 0.01) {
            float pAtten = 1.0 / (pDist * pDist + 1.0);
            pointLightBounce += uPointLights[i].color * (uPointLights[i].intensity * pAtten * 0.10);
        }
    }

    vec3 totalLumenGI = (skyLobe + groundLobe + lateralLobe + pointLightBounce) * uLumenBounceIntensity;
    vec3 iblDiffuse = totalLumenGI * albedo * uAO * cavityAO * (vec3(1.0) - F0) * (1.0 - metallic);

    // 5. Emissive Core
    vec3 emissive = albedo * uEmissive * uEmissiveColor;

    // 6. Total HDR Radiance
    vec3 color = iblDiffuse + iblSpecular + directSun + localLights + emissive;

    // 7. Ghost of Tsushima / UE5 Cinematic Volumetric God Rays & Henyey-Greenstein Light Scattering
    if (uVolumetricRayIntensity > 0.0001) {
        vec3 rayVector = FragPos - uViewPos;
        float rayDist = length(rayVector);
        vec3 rayDir = rayVector / max(rayDist, 0.0001);

        float maxMarch = max(uGodRayMaxDistance, 10.0);
        float marchDist = min(rayDist, maxMarch);
        const int NUM_STEPS = 28;
        float stepSize = marchDist / float(NUM_STEPS);

        // Jimenez Interleaved Gradient Noise (suppresses banding artifact seamlessly)
        float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
        float currentDist = stepSize * (ign * 0.90 + 0.05);

        // Dual-Lobe Henyey-Greenstein Phase Function (Forward Mie golden shaft + subtle Back-scatter silver rim)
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

            // Dual Cascade Shadow Occlusion: Near Cascade for foreground arches/statues, Mid Cascade for midground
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
                // Height-based exponential attenuation & Beer-Lambert transmittance extinction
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

    // 8. Exponential Atmospheric Height Fog & Solar Depth Haze
    float camDist = length(uViewPos - FragPos);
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

    vec3 fogSunTone = mix(uLightColor * 1.15, vec3(1.0, 0.88, 0.68), 0.40);
    vec3 fogSkyTone = mix(uAmbientColor * 1.30, vec3(0.55, 0.68, 0.82), 0.35);
    vec3 naturalFogColor = mix(fogSkyTone, fogSunTone, sunScattering);
    vec3 finalFogColor = mix(naturalFogColor, uFogCustomTint, clamp(uUseCustomFogTint, 0.0, 1.0));

    color = mix(color, finalFogColor, fogFactor);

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

    for (int i = 0; i < MAX_POINT_LIGHTS; ++i) {
        std::string base = "uPointLights[" + std::to_string(i) + "].";
        m_LocPointLightPos[i] = glGetUniformLocation(m_ShaderProgram, (base + "position").c_str());
        m_LocPointLightCol[i] = glGetUniformLocation(m_ShaderProgram, (base + "color").c_str());
        m_LocPointLightInt[i] = glGetUniformLocation(m_ShaderProgram, (base + "intensity").c_str());
        m_LocPointLightRad[i] = glGetUniformLocation(m_ShaderProgram, (base + "radius").c_str());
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

bool Renderer3D::Initialize(LinearArena& frameArena) {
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

    // Create 2048x2048 3-Cascade Progressive Shadow Framebuffers (Near, Mid & Far 32-bit Float Depth)
    {
        auto createShadowMap = [](unsigned int& fbo, unsigned int& tex) {
            glGenFramebuffers(1, &fbo);
            glGenTextures(1, &tex);
            glBindTexture(GL_TEXTURE_2D, tex);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, SHADOW_WIDTH, SHADOW_HEIGHT, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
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

        createShadowMap(m_ShadowFBONear, m_ShadowMapNear);
        createShadowMap(m_ShadowFBOMid,  m_ShadowMapMid);
        createShadowMap(m_ShadowFBOFar,  m_ShadowMapFar);
    }

    // Initialize 2048x2048 Ultra-High-Resolution PBR Materials with Rain Puddles & Screen-Space Reflections
    m_FloorMaterial = PBRMaterial::CreateStoneFloor(2048);
    m_RelicMaterial = PBRMaterial::CreateGoldRelic(2048);
    m_PillarMaterial = PBRMaterial::CreateMarblePillar(2048);
    m_WoodMaterial = PBRMaterial::CreateWoodPlank(2048);

    m_Skybox = std::make_unique<Skybox>();
    if (!m_Skybox->Initialize()) {
        std::cerr << "[HELA ERROR] Failed to initialize Skybox!" << std::endl;
        return false;
    }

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

    m_Water = std::make_unique<WaterSystem>();
    if (!m_Water->Initialize()) {
        std::cerr << "[HELA ERROR] Failed to initialize WaterSystem!" << std::endl;
        return false;
    }

    m_Character = std::make_unique<CharacterModel>();
    if (!m_Character->Initialize()) {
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
    m_Terrain = std::make_unique<Terrain>();
    if (!m_Terrain->Initialize(128, 160.0f, 18.0f)) {
        std::cerr << "[HELA ERROR] Failed to initialize Terrain System!" << std::endl;
        return false;
    }

    // Initialize Newton-Euler 3D Dynamic Rigid Body Physics Engine
    m_PhysicsEngine = std::make_unique<PhysicsEngine>();
    m_PhysicsEngine->Initialize();
    m_PhysicsEngine->SetActiveTerrain(m_Terrain.get());
    if (m_Scene) {
        m_Scene->BindTerrain(m_Terrain.get());
        m_Scene->BindFoliage(m_Foliage.get());
    }

    // Initialize 17-Bone Humanoid Skeletal Animation & MoCap Controller
    m_AnimationController = std::make_unique<AnimationController>();
    m_AnimationController->InitializeDefaultHumanoidRig();

    // Initialize Next-Gen Motion Matching Locomotion Engine
    m_MotionMatching = std::make_unique<MotionMatchingController>();

    m_PostProcessing = std::make_unique<PostProcessing>();
    if (!m_PostProcessing->Initialize(1280, 720)) {
        std::cerr << "[HELA ERROR] Failed to initialize PostProcessing Pipeline!" << std::endl;
        return false;
    }

    // Initialize AMD FidelityFX Super Resolution 3 (FSR 3) Subsystem
    m_FSRSystem = std::make_unique<FSRSystem>();
    if (!m_FSRSystem->Initialize(1280, 720)) {
        std::cerr << "[HELA WARN] FSR 3 Subsystem initialization failed (falling back to native)." << std::endl;
    }

    // Initialize VR/XR Stereoscopic Subsystem (OpenXR & 3D Dual-Eye Rig)
    m_VRSystem = std::make_unique<VRSystem>();
    if (!m_VRSystem->Initialize(1280, 720)) {
        std::cerr << "[HELA WARN] VR/XR Subsystem initialized in fallback mode." << std::endl;
    }

    // Graphics quality preset from the HELA_QUALITY env var (set by the launcher or --quality flag).
    if (const char* q = std::getenv("HELA_QUALITY")) {
        ApplyQualityPreset(q);
    } else {
        ApplyQualityPreset("high");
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

    if (q == "low") {
        // Fill-rate focus: no SSAO/SSR/Bloom/MSAA/vignette/CA. Fastest, softest look.
        ps.EnableSSAO = false;
        ps.EnableSSR = false;
        ps.EnableBloom = false;
        ps.EnableVignette = false;
        ps.EnableChromaticAberration = false;
        m_MSAAEnabled = false;
        glDisable(GL_MULTISAMPLE);
        std::cout << "[HELA QUALITY] Preset LOW applied: SSAO/SSR/Bloom/MSAA/Vignette/CA OFF" << std::endl;
    } else if (q == "medium") {
        // Balanced: SSAO on (tighter), SSR off, Bloom on, MSAA off.
        ps.EnableSSR = false;
        ps.SSAORadius = 0.45f;
        ps.SSAOIntensity = 1.1f;
        ps.EnableChromaticAberration = false;
        ps.BloomIntensity = 0.05f;
        m_MSAAEnabled = false;
        glDisable(GL_MULTISAMPLE);
        std::cout << "[HELA QUALITY] Preset MEDIUM applied: SSR OFF, SSAO tightened, MSAA OFF" << std::endl;
    } else if (q == "high" || q == "ultra" || q.empty()) {
        std::cout << "[HELA QUALITY] Preset HIGH applied: engine defaults" << std::endl;
    } else {
        std::cout << "[HELA QUALITY] Unknown preset '" << q << "', using HIGH (engine defaults)" << std::endl;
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
}

void Renderer3D::SetScene(std::shared_ptr<Scene> scene) noexcept {
    m_Scene = scene;
    if (m_Scene) {
        m_Scene->BindTerrain(m_Terrain.get());
        m_Scene->BindFoliage(m_Foliage.get());
        if (m_Character) {
            const auto& profPath = m_Scene->GetSettings().CharacterProfilePath;
            if (!profPath.empty() && std::filesystem::exists(profPath)) {
                m_Character->LoadProfile(profPath);
            }
        }
    }
}

void Renderer3D::RenderSceneGeometry(unsigned int shaderProgram, bool isShadowPass, const Mat4* viewProj) {
    int locModel = isShadowPass ? m_LocShadowModel : m_LocModel;
    int locUseInstancing = isShadowPass ? m_LocShadowUseInstancing : m_LocUseInstancing;

    if (locUseInstancing >= 0) {
        glUniform1i(locUseInstancing, 0);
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
        static thread_local std::unordered_map<std::string, PrimitiveBatch> primitiveBatches;
        if (primitiveBatches.size() > 256) {
            primitiveBatches.clear();
        } else {
            for (auto& [k, b] : primitiveBatches) {
                b.Transforms.clear();
            }
        }

        for (const auto& entity : m_Scene->GetEntities()) {
            if (!entity.Tag.Active || (!entity.HasMesh && !entity.HasSkeletalMesh)) continue;
            if (m_Character && IsPlayerEntity(entity)) continue;

            if (entity.HasMesh) {
                // Optimization 1: Skip non-shadow-casting meshes during shadow cascades!
                if (isShadowPass && !entity.Mesh.CastsShadow) continue;

                // Optimization 2: Fast World Position & Camera Distance
                const Vec3 worldPos = (entity.ParentID != 0) ? m_Scene->GetWorldPosition(entity.ID) : entity.Transform.Position;
                const float distSq = (worldPos - m_CameraPos).LengthSquared();

                // Optimization 3: Foliage distance cutoff
                const bool isFoliage = (entity.Tag.Tag.rfind("Foliage_", 0) == 0);
                if (isFoliage) {
                    if (distSq > (220.0f * 220.0f)) continue;
                    if (isShadowPass && distSq > (85.0f * 85.0f)) continue;
                }

                // Optimization 4: Shadow Cascade Horizon Pruning
                // Directional shadows beyond 115m have sub-pixel screen footprint
                if (isShadowPass && distSq > (115.0f * 115.0f)) continue;

                // Optimization 5: Bounding sphere estimation
                const Vec3 scl = entity.Transform.Scale;
                const float maxScale = std::max({scl.x, scl.y, scl.z});
                Vec3 center = worldPos;
                float radius = 0.75f * std::sqrt(scl.x * scl.x + scl.y * scl.y + scl.z * scl.z);

                std::shared_ptr<Model> customModel = nullptr;
                if (entity.Mesh.Shape == MeshShape::CustomModel) {
                    customModel = ModelManager::GetOrLoadModel(entity.Mesh.ModelPath);
                    if (!customModel) continue;
                    const AABB& b = customModel->GetBounds();
                    const Vec3 extent = (b.max - b.min) * 0.5f;
                    const Vec3 halfC = (b.min + b.max) * 0.5f;
                    radius = (extent.Length() + halfC.Length()) * maxScale;
                }

                // Optimization 6: Frustum Culling
                if (viewProj && !SphereInFrustum(frustum, center, radius)) {
                    ++m_CulledEntityCount;
                    continue;
                }

                // Optimization 7: Sub-Pixel Screen-Coverage Rejection & Small Clutter Culling
                const float dist = std::sqrt(std::max(distSq, 0.001f));
                if (isShadowPass) {
                    // Tiny objects (radius < 0.45m) do not produce visible shadows past 35m
                    if (radius < 0.45f && dist > 35.0f) continue;
                    // Small props (radius < 1.0m) do not produce visible shadows past 70m
                    if (radius < 1.0f && dist > 70.0f) continue;
                } else {
                    // Main camera pass: skip sub-pixel objects (< 1.6 pixels screen diameter)
                    const float screenHeight = (m_PostProcessing && m_PostProcessing->GetHeight() > 0) ? static_cast<float>(m_PostProcessing->GetHeight()) : 1080.0f;
                    const float projectedPixels = (radius * 2.0f / dist) * screenHeight * 0.5f;
                    if (projectedPixels < 1.6f) continue;

                    // Clutter distance bounds: prevent distant small debris across large terrains
                    if (radius < 0.6f && dist > 180.0f) continue;
                    if (radius < 1.5f && dist > 320.0f) continue;
                }

                // Optimization 8: Instanced Batching for Primitive Cubes & Cylinders
                const bool isPrimitive = (entity.Mesh.Shape == MeshShape::Cube || entity.Mesh.Shape == MeshShape::Cylinder);
                const bool isBrazier = (entity.HasInteractive && entity.Interactive.Type == InteractiveType::Brazier);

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
                    batchKey += ":" + std::to_string(entity.Mesh.Emissive) + ":" + std::to_string(entity.Mesh.TriplanarScale);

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
                            if (!entity.Mesh.RoughnessTexturePath.empty()) b.CustomORM = Texture2D::GetOrLoad(entity.Mesh.RoughnessTexturePath);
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
                    matAsset->BindTextures(0, 1, 5, 3);
                    glUniform3f(m_LocBaseColor, matAsset->BaseColor.x, matAsset->BaseColor.y, matAsset->BaseColor.z);
                    glUniform3f(m_LocEmissiveColor, matAsset->EmissiveColor.x, matAsset->EmissiveColor.y, matAsset->EmissiveColor.z);
                    glUniform1f(m_LocUseMetallicRoughnessMap, matAsset->HasORMMap() ? 1.0f : 0.0f);
                    glUniform2f(m_LocUVScale, matAsset->UVScale.x, matAsset->UVScale.y);
                    glUniform1f(m_LocMetallic, matAsset->Metallic);
                    glUniform1f(m_LocRoughness, matAsset->Roughness);
                    glUniform1f(m_LocAO, matAsset->AO);
                    glUniform1f(m_LocEmissive, matAsset->Emissive);
                    glUniform1f(m_LocUseTriplanar, matAsset->UseTriplanar ? 1.0f : 0.0f);
                    glUniform1f(m_LocTriplanarScale, matAsset->TriplanarScale);
                } else if (customEntityTex && customEntityTex->GetRendererID() != 0) {
                    if (!isShadowPass) {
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
                            auto customOrm = Texture2D::GetOrLoad(entity.Mesh.RoughnessTexturePath);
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
                        glUniform1f(m_LocUseTriplanar, entity.Mesh.UseTriplanar ? 1.0f : 0.0f);
                        glUniform1f(m_LocTriplanarScale, entity.Mesh.TriplanarScale);
                    }
                } else if (hasImportedAlbedo) {
                    if (!isShadowPass) {
                        customModel->BindCustomTextures();
                        glUniform3f(m_LocBaseColor, entity.Mesh.BaseColor.x, entity.Mesh.BaseColor.y, entity.Mesh.BaseColor.z);
                        glUniform3f(m_LocEmissiveColor, 1.0f, 1.0f, 1.0f);
                        glUniform2f(m_LocUVScale, 1.0f, 1.0f);
                        glUniform1f(m_LocMetallic, 0.15f);
                        glUniform1f(m_LocRoughness, 0.50f);
                        glUniform1f(m_LocAO, 1.0f);
                        glUniform1f(m_LocEmissive, entity.Mesh.Emissive);
                        glUniform1f(m_LocUseTriplanar, 0.0f); // Real UV mapping for model textures
                        glUniform1f(m_LocTriplanarScale, 1.0f);

                        if (customModel->GetRoughnessMap() && customModel->GetRoughnessMap()->GetRendererID() != 0) {
                            customModel->GetRoughnessMap()->Bind(5);
                            glUniform1f(m_LocUseMetallicRoughnessMap, 1.0f);
                        } else {
                            glUniform1f(m_LocUseMetallicRoughnessMap, 0.0f);
                        }
                    }
                } else {
                    if (!isShadowPass) {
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
                    customModel->Draw(shaderProgram, lod);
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
                    if (skelModel->HasSkeletalAnimation() && entity.SkeletalMesh.ActiveClipIndex >= 0) {
                        AnimPose pose;
                        if (!entity.SkeletalMesh.CachedPoseData.empty() &&
                            entity.SkeletalMesh.CachedClipIndex == entity.SkeletalMesh.ActiveClipIndex &&
                            std::abs(entity.SkeletalMesh.CachedTime - entity.SkeletalMesh.CurrentTime) <= 1e-6f &&
                            entity.SkeletalMesh.CachedLoop == entity.SkeletalMesh.Loop) {
                            pose.Data = entity.SkeletalMesh.CachedPoseData;
                        } else {
                            skelModel->SampleAnimationPose(entity.SkeletalMesh.ActiveClipIndex, entity.SkeletalMesh.CurrentTime, entity.SkeletalMesh.Loop, pose);
                        }
                        if (pose.Valid()) {
                            skelModel->ApplyAnimationPose(pose);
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
                            glUniform2f(m_LocUVScale, 1.0f, 1.0f);
                            glUniform1f(m_LocMetallic, 0.15f);
                            glUniform1f(m_LocRoughness, 0.50f);
                            glUniform1f(m_LocAO, 1.0f);
                            glUniform1f(m_LocEmissive, 0.0f);
                            glUniform1f(m_LocUseTriplanar, 0.0f);
                            glUniform1f(m_LocUseMetallicRoughnessMap, 0.0f);
                        } else if (skelModel->HasCustomTextures()) {
                            skelModel->BindCustomTextures();
                            glUniform2f(m_LocUVScale, 1.0f, 1.0f);
                            glUniform1f(m_LocMetallic, 0.15f);
                            glUniform1f(m_LocRoughness, 0.50f);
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
                    skelModel->Draw(shaderProgram, lod);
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
                if (batch.MatAsset) {
                    batch.MatAsset->BindTextures(0, 1, 5, 3);
                    glUniform3f(m_LocBaseColor, batch.MatAsset->BaseColor.x, batch.MatAsset->BaseColor.y, batch.MatAsset->BaseColor.z);
                    glUniform3f(m_LocEmissiveColor, batch.MatAsset->EmissiveColor.x, batch.MatAsset->EmissiveColor.y, batch.MatAsset->EmissiveColor.z);
                    glUniform1f(m_LocUseMetallicRoughnessMap, batch.MatAsset->HasORMMap() ? 1.0f : 0.0f);
                    glUniform2f(m_LocUVScale, batch.MatAsset->UVScale.x, batch.MatAsset->UVScale.y);
                    glUniform1f(m_LocMetallic, batch.MatAsset->Metallic);
                    glUniform1f(m_LocRoughness, batch.MatAsset->Roughness * (1.0f - m_Wetness * 0.65f));
                    glUniform1f(m_LocAO, batch.MatAsset->AO);
                    glUniform1f(m_LocEmissive, batch.MatAsset->Emissive);
                    glUniform1f(m_LocUseTriplanar, batch.MatAsset->UseTriplanar ? 1.0f : 0.0f);
                    glUniform1f(m_LocTriplanarScale, batch.MatAsset->TriplanarScale);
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
        return;
    }

    // 1. Ground Floor Platform (World-Space Triplanar Cobblestones)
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

void Renderer3D::DrawScene(Camera3D& camera, float deltaTime, int windowWidth, int windowHeight, AudioEngine* audio,
                           float vpX, float vpY, float vpW, float vpH) {
    if (vpW <= 0.0f || vpH <= 0.0f) {
        vpX = 0.0f;
        vpY = 0.0f;
        vpW = static_cast<float>(windowWidth);
        vpH = static_cast<float>(windowHeight);
    }

    m_CameraPos = camera.GetPosition();
    m_GlobalRotation += deltaTime * 40.0f;
    m_FlameFlickerTimer += deltaTime * 8.0f;
    UpdateHitmarker(deltaTime);

    m_DrawCallCount = 0;
    m_CulledEntityCount = 0;
    m_DrawnEntityCount = 0;
    m_RenderedTriangles = 0;
    m_SavedLODTriangles = 0;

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

    // Connect Camera Elevation to Terrain & Battle Royale Mode
    if (m_Scene) SyncSceneTerrains(*m_Scene);

    bool isBattleRoyaleScene = (m_Scene && m_Scene->GetGameplayMode() == GameplayMode::BattleRoyale);
    bool isTLOUScene = (m_Scene && m_Scene->GetGameplayMode() == GameplayMode::Survival);
    bool sceneHasTerrain = m_SceneHasTerrain ||
        (m_Scene && (m_Scene->HasAnyTerrain() || m_Scene->GetTerrainSnapshot().HasData || isBattleRoyaleScene));
    if (sceneHasTerrain && m_Terrain) {
        camera.SetTerrainCallback([](float x, float z, void* userData) -> float {
            return static_cast<Terrain*>(userData)->GetHeightAt(x, z);
        }, m_Terrain.get());
    } else {
        camera.SetTerrainCallback(nullptr, nullptr);
    }

    // Post-processing overrides disabled so the viewport stays clean and post-process-free by default
    if (m_PostProcessing) {
        m_PostProcessing->ClearCustomPreset();
    }
    m_LastTLOUScene = isTLOUScene;

    // ---- Next-Gen Technologies: Nanite & Hardware Ray Tracing feature switches ----
    if (m_EnableNanite) {
        // Nanite-style virtualized static geometry: elevate full-scene indirect GI quality
        m_LumenBounceIntensity = (m_LumenBounceIntensity < 0.80f) ? 0.80f : m_LumenBounceIntensity;
        m_LumenGroundBounce = (m_LumenGroundBounce < 0.70f) ? 0.70f : m_LumenGroundBounce;
    }

    if (!m_DefaultGameplay) {
        if (m_BattleRoyale) m_BattleRoyale->SetEnabled(isBattleRoyaleScene);
        if (m_SurvivalSystem) m_SurvivalSystem->SetEnabled(isTLOUScene);
    }

    // Sync Scene Entities with Physics Engine
    if (m_PhysicsEngine && m_Scene) {
        static uint64_t lastColliderSyncFrame = 0;
        m_PhysicsEngine->SetActiveTerrain(m_SceneHasTerrain ? m_Terrain.get() : nullptr);
        m_PhysicsEngine->SyncSceneColliders(m_Scene->GetActiveColliders());

        std::unordered_set<uint32_t> sceneBodyIDs;
        for (const auto& e : m_Scene->GetEntities()) {
            if (e.HasRigidBody) {
                sceneBodyIDs.insert(e.ID);
                RigidBody* b = m_PhysicsEngine->GetBodyByEntityID(e.ID);
                if (!b) {
                    BodyType bt = e.RigidBody.IsDynamic ? BodyType::Dynamic : BodyType::Static;
                    ColliderShape cs = (e.RigidBody.Collider == PhysicsColliderType::Sphere) ? ColliderShape::Sphere : ColliderShape::Box;
                    b = m_PhysicsEngine->CreateBody(e.ID, bt, cs, e.RigidBody.Mass);
                    b->Position = e.Transform.Position;
                    b->Rotation = Quat::FromEuler(ToRadians(e.Transform.Rotation.x), ToRadians(e.Transform.Rotation.y), ToRadians(e.Transform.Rotation.z));
                    b->LinearVelocity = e.RigidBody.LinearVelocity;
                    b->Restitution = e.RigidBody.Restitution;
                    b->Friction = e.RigidBody.Friction;
                    b->BoxHalfExtents = e.RigidBody.BoxExtents;
                    b->SphereRadius = e.RigidBody.SphereRadius;
                }
                const BodyType bodyType = e.RigidBody.IsDynamic ? BodyType::Dynamic : BodyType::Static;
                const ColliderShape colliderShape = e.RigidBody.Collider == PhysicsColliderType::Sphere
                    ? ColliderShape::Sphere : ColliderShape::Box;
                if (b->Type != bodyType || b->Shape != colliderShape) {
                    b->Type = bodyType;
                    b->Shape = colliderShape;
                }
                b->SetMass(e.RigidBody.Mass);
                const bool simulating = m_Scene->GetState() == SceneState::Play && e.RigidBody.IsDynamic;
                if (!simulating) {
                    b->Position = e.Transform.Position;
                    b->Rotation = Quat::FromEuler(ToRadians(e.Transform.Rotation.x), ToRadians(e.Transform.Rotation.y), ToRadians(e.Transform.Rotation.z));
                    b->LinearVelocity = e.RigidBody.LinearVelocity;
                    b->AngularVelocity = {0.0f, 0.0f, 0.0f};
                }
                b->Restitution = std::clamp(e.RigidBody.Restitution, 0.0f, 1.0f);
                b->Friction = std::max(e.RigidBody.Friction, 0.0f);
                b->BoxHalfExtents = {std::max(std::abs(e.RigidBody.BoxExtents.x * e.Transform.Scale.x), 0.001f),
                                     std::max(std::abs(e.RigidBody.BoxExtents.y * e.Transform.Scale.y), 0.001f),
                                     std::max(std::abs(e.RigidBody.BoxExtents.z * e.Transform.Scale.z), 0.001f)};
                const float sphereScale = std::max({std::abs(e.Transform.Scale.x), std::abs(e.Transform.Scale.y), std::abs(e.Transform.Scale.z)});
                b->SphereRadius = std::max(std::abs(e.RigidBody.SphereRadius) * sphereScale, 0.001f);
                b->ComputeInertia();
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
                        e.RigidBody.LinearVelocity = b->LinearVelocity;
                    }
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
            // Glide smoothly towards companion orbit position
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
            int dropCount = (m_Weather == WeatherType::Storm) ? 45 : 22;
            dropCount = static_cast<int>(dropCount * m_WeatherIntensity);
            m_ParticleSystem->SpawnRain(camera.GetPosition(), dropCount, m_WindSpeed * 0.6f, m_WindSpeed * 0.25f);
        }
        if (m_Weather == WeatherType::Storm) {
            m_LightningTimer -= deltaTime;
            if (m_LightningTimer <= 0.0f) {
                m_LightningTimer = 4.0f + static_cast<float>(rand() % 9);
                m_LightningFlash = 1.0f;
                if (audio) {
                    audio->PlaySoundFile("assets/audio/thunder.wav");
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

    float sunAngle = ((m_TimeOfDay - 6.0f) / 24.0f) * 2.0f * PI;
    Vec3 sunDir = Vec3(std::cos(sunAngle), std::sin(sunAngle), 0.35f).Normalized();
    float sunHeight = sunDir.y;

    Vec3 lightDir;
    Vec3 lightColor;
    Vec3 ambientColor;

    if (sunHeight > 0.08f) {
        lightDir = sunDir;
        float dayT = std::clamp((sunHeight - 0.08f) / 0.40f, 0.0f, 1.0f);
        lightColor = Vec3(1.0f, 0.95f, 0.88f) * ((1.25f + 0.35f * dayT) * m_SunIntensityMultiplier);
        ambientColor = Vec3(0.14f, 0.18f, 0.26f) * (0.65f + 0.20f * dayT);
    } else if (sunHeight > -0.15f) {
        lightDir = sunDir;
        float sunsetT = (sunHeight + 0.15f) / 0.23f;
        lightColor = Vec3(1.0f, 0.58f, 0.24f) * ((0.95f + 0.55f * sunsetT) * m_SunIntensityMultiplier);
        ambientColor = Vec3(0.16f, 0.12f, 0.18f) * (0.60f + 0.25f * sunsetT);
    } else {
        lightDir = (sunDir * -1.0f).Normalized();
        lightColor = Vec3(0.22f, 0.32f, 0.52f) * (0.70f * m_SunIntensityMultiplier);
        ambientColor = Vec3(0.04f, 0.06f, 0.10f);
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

    // Distance-sort active scene PointLight components so the closest lights to the camera are always rendered!
    if (m_Scene) {
        struct CandidateLight {
            PointLight Light;
            float DistSq = 0.0f;
        };
        std::vector<CandidateLight> candidates;
        candidates.reserve(m_Scene->GetEntities().size());
        const Vec3 camEye = camera.GetPosition();

        for (const auto& ent : m_Scene->GetEntities()) {
            if (!ent.Tag.Active || !ent.HasPointLight || ent.PointLight.Intensity <= 0.0f) continue;
            float flicker = ent.PointLight.Flickers ?
                (std::sin(m_FlameFlickerTimer * (ent.PointLight.FlickerSpeed * 0.25f)) * 0.15f + 1.0f) : 1.0f;
            Vec3 worldPos = m_Scene->GetWorldPosition(ent.ID);
            float distSq = (worldPos - camEye).LengthSquared();
            candidates.push_back({ { worldPos, ent.PointLight.Color, ent.PointLight.Intensity * flicker, ent.PointLight.Radius }, distSq });
        }

        std::sort(candidates.begin(), candidates.end(), [](const CandidateLight& a, const CandidateLight& b) {
            return a.DistSq < b.DistSq;
        });

        const int maxSceneLights = MAX_POINT_LIGHTS - spellLightCount;
        const int count = std::min(static_cast<int>(candidates.size()), maxSceneLights);
        for (int i = 0; i < count; ++i) {
            pointLights[i] = candidates[i].Light;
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
    nearFocus.y = 0.5f;
    Mat4 lightSpaceMatrixNear = CreateStabilizedCascadeMatrix(nearFocus, 5.5f, 1.0f, 48.0f, 20.0f);

    Vec3 midFocus = cameraPos;
    midFocus.y = 0.5f;
    Mat4 lightSpaceMatrixMid = CreateStabilizedCascadeMatrix(midFocus, 16.0f, 1.0f, 58.0f, 28.0f);

    Vec3 farFocus = Vec3(0.0f, 0.0f, 0.0f);
    Mat4 lightSpaceMatrixFar = CreateStabilizedCascadeMatrix(farFocus, 42.0f, 1.0f, 75.0f, 38.0f);

    // Update the character once before all four render passes so the color pass and
    // each shadow cascade use the same animation pose.
    if (m_Character) {
        if (m_Scene) {
            m_Character->SetWeaponVisible(m_Scene->AreWeaponsEnabled());
        }
        float recoil = m_SpellSystem ? m_SpellSystem->GetRecoilIntensity() : 0.0f;
        SpellElement elem = m_SpellSystem ? m_SpellSystem->GetElement() : SpellElement::CyberArcane;
        m_Character->Update(deltaTime, camera, recoil, elem, audio, m_ParticleSystem.get(), m_MotionMatching.get());
    }

    // -------------------------------------------------------------------------
    // PASS 1A: Render Near Contact Shadow Map (Cascade 0, 2048x2048)
    // -------------------------------------------------------------------------
    glViewport(0, 0, SHADOW_WIDTH, SHADOW_HEIGHT);
    glBindFramebuffer(GL_FRAMEBUFFER, m_ShadowFBONear);
    glClear(GL_DEPTH_BUFFER_BIT);

    glCullFace(GL_FRONT);
    glEnable(GL_CULL_FACE);

    glUseProgram(m_ShadowShader);
    glUniformMatrix4fv(m_LocShadowLightSpaceMatrix, 1, GL_FALSE, lightSpaceMatrixNear.Data());

    RenderSceneGeometry(m_ShadowShader, true, &lightSpaceMatrixNear);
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
    // PASS 1B: Render Mid Courtyard Shadow Map (Cascade 1, 2048x2048)
    // -------------------------------------------------------------------------
    glBindFramebuffer(GL_FRAMEBUFFER, m_ShadowFBOMid);
    glClear(GL_DEPTH_BUFFER_BIT);

    glUniformMatrix4fv(m_LocShadowLightSpaceMatrix, 1, GL_FALSE, lightSpaceMatrixMid.Data());

    RenderSceneGeometry(m_ShadowShader, true, &lightSpaceMatrixMid);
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
    // PASS 1C: Render Far Landscape Shadow Map (Cascade 2, 2048x2048)
    // -------------------------------------------------------------------------
    glBindFramebuffer(GL_FRAMEBUFFER, m_ShadowFBOFar);
    glClear(GL_DEPTH_BUFFER_BIT);

    glUniformMatrix4fv(m_LocShadowLightSpaceMatrix, 1, GL_FALSE, lightSpaceMatrixFar.Data());

    RenderSceneGeometry(m_ShadowShader, true, &lightSpaceMatrixFar);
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

    glCullFace(GL_BACK);
    glDisable(GL_CULL_FACE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // -------------------------------------------------------------------------
    // PASS 2: Render Main Scene with Skybox, PBR, Horizon Micro-Shadows & Point Lights into HDR FBO
    // -------------------------------------------------------------------------
    int renderW = std::max(static_cast<int>(vpW), 100);
    int renderH = std::max(static_cast<int>(vpH), 100);

    bool vrActive = (m_VRSystem && m_VRSystem->IsVREnabled());

    // Single-frame simulation updates (run once per frame, shared across eyes)
    if (m_Foliage && m_Foliage->GetVertexCount() > 0) {
        m_Foliage->Update(deltaTime);
    }
    if (m_Water && m_Water->IsEnabled() && !sceneHasTerrain) {
        m_Water->Update(deltaTime);
    }
    if (m_ParticleSystem) {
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

    auto renderSceneEye = [&](const Mat4& eyeView, const Mat4& eyeProj, const Vec3& eyeCamPos) {
        if (m_Skybox) {
            m_Skybox->Render(eyeView, eyeProj, sunDir, m_TimeOfDay, lightSpaceMatrixFar, m_ShadowMapFar, lightColor, eyeCamPos,
                             m_VolumetricRayIntensity, m_AtmosphericFogDensity, m_GodRayMieG,
                             m_FogBaseHeight, m_FogHeightFalloff, m_FogCustomTint, m_UseCustomFogTint);
        }

        glUseProgram(m_ShaderProgram);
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

        // Upload 8 Point Lights (Relic, 4 Braziers, 3 Dynamic Spell Projectile / Flash Lights)
        for (int i = 0; i < MAX_POINT_LIGHTS; ++i) {
            glUniform3f(m_LocPointLightPos[i], pointLights[i].Position.x, pointLights[i].Position.y, pointLights[i].Position.z);
            glUniform3f(m_LocPointLightCol[i], pointLights[i].Color.x, pointLights[i].Color.y, pointLights[i].Color.z);
            glUniform1f(m_LocPointLightInt[i], pointLights[i].Intensity);
            glUniform1f(m_LocPointLightRad[i], pointLights[i].Radius);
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

        if (sceneHasTerrain) {
            auto renderTerrainLayer = [&](Terrain* terrainLayer) {
                if (!terrainLayer || !terrainLayer->IsInitialized()) return;
                terrainLayer->SetAtmosphereFog(m_AtmosphericFogDensity, m_FogHeightFalloff, m_FogBaseHeight, m_FogCustomTint, m_UseCustomFogTint);
                terrainLayer->Render(camera, eyeProj, lightSpaceMatrixNear, lightSpaceMatrixMid,
                                     lightSpaceMatrixFar, m_ShadowMapNear, m_ShadowMapMid, m_ShadowMapFar,
                                     lightDir, lightColor, ambientColor);
            };
            renderTerrainLayer(m_Terrain.get());
            for (auto& terrainEntry : m_SceneTerrains) renderTerrainLayer(terrainEntry.second.get());
            // Restore main PBR shader program after Terrain shader finishes!
            glUseProgram(m_ShaderProgram);
        }

        const Mat4 viewProjEye = eyeProj * eyeView;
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
        // Courtyard foliage and reflecting pool
        // -------------------------------------------------------------------------
        if (m_Foliage && m_Foliage->GetVertexCount() > 0) {
            m_Foliage->Render(camera, eyeView, eyeProj, lightSpaceMatrixFar, m_ShadowMapFar, lightDir, lightColor, ambientColor);
        }

        if (m_Water && m_Water->IsEnabled() && !sceneHasTerrain) {
            m_Water->Render(camera, eyeView, eyeProj, lightSpaceMatrixMid, m_ShadowMapMid, lightDir, lightColor, ambientColor);
        }

        if (m_ParticleSystem) {
            m_ParticleSystem->Render(camera, eyeView, eyeProj);
        }

        if (m_SpellSystem) {
            m_SpellSystem->Render(camera, eyeView, eyeProj);
        }

        // Render Virtual Hands & Laser Pointers in VR
        if (m_VRSystem && m_VRSystem->IsVREnabled()) {
            m_VRSystem->RenderVRControllers(eyeView, eyeProj);
        }
    };

    Mat4 view = camera.GetViewMatrix();
    float aspect = (renderH > 0) ? (static_cast<float>(renderW) / static_cast<float>(renderH)) : 1.777f;
    Mat4 projection = Mat4::Perspective(ToRadians(camera.GetRenderFovDeg()), aspect, 0.1f, 150.0f);
    Vec3 camPos = camera.GetPosition();

    if (vrActive) {
        m_VRSystem->Resize(renderW, renderH);

        EyeCamera leftEye, rightEye;
        float vrAspect = aspect;
        if (m_VRSystem->GetConfig().Mode == VRMode::SideBySide) {
            vrAspect = (renderH > 0) ? (static_cast<float>(renderW * 0.5f) / static_cast<float>(renderH)) : 0.888f;
        }
        m_VRSystem->CalculateEyeCameras(camera, vrAspect, leftEye, rightEye);

        if (m_VRSystem->GetConfig().Mode == VRMode::SideBySide) {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glEnable(GL_SCISSOR_TEST);

            m_VRSystem->SetupEyeViewport(0, renderW, renderH);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            renderSceneEye(leftEye.ViewMatrix, leftEye.ProjectionMatrix, leftEye.Position);

            m_VRSystem->SetupEyeViewport(1, renderW, renderH);
            glClear(GL_DEPTH_BUFFER_BIT);
            renderSceneEye(rightEye.ViewMatrix, rightEye.ProjectionMatrix, rightEye.Position);

            glDisable(GL_SCISSOR_TEST);
            glViewport(0, 0, renderW, renderH);
        } else {
            // Anaglyph Red-Cyan or Lens Distortion Compositing
            m_VRSystem->BindEyeFBO(0);
            renderSceneEye(leftEye.ViewMatrix, leftEye.ProjectionMatrix, leftEye.Position);

            m_VRSystem->BindEyeFBO(1);
            renderSceneEye(rightEye.ViewMatrix, rightEye.ProjectionMatrix, rightEye.Position);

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

        renderSceneEye(view, projection, camPos);

        // Post-Processing Composite (SSAO, Dual-Filter Bloom, ACES Tonemapping, Vignette & Chromatic Aberration)
        if (m_PostProcessing) {
            if (useFSR) {
                m_PostProcessing->EndSceneAndComposite(camera.GetTrauma(), projection, view,
                                                       windowWidth, windowHeight, vpX, vpY, vpW, vpH,
                                                       sunDir, lightColor, true);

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
                                                       sunDir, lightColor, false);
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

void Renderer3D::TriggerPlayerInteraction(const InteractionInfo& info) {
    if (!info.CanInteract) return;

    if (m_Scene && info.EntityID != 0) {
        if (EntityRecord* rec = m_Scene->FindRecord(info.EntityID)) {
            if (rec->HasInteractive) {
                if (rec->Interactive.Type == InteractiveType::Door) {
                    rec->Interactive.IsOpen = !rec->Interactive.IsOpen;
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

Renderer3D::~Renderer3D() {
    if (m_CubeVAO) glDeleteVertexArrays(1, &m_CubeVAO);
    if (m_CubeVBO) glDeleteBuffers(1, &m_CubeVBO);
    if (m_CylinderVAO) glDeleteVertexArrays(1, &m_CylinderVAO);
    if (m_CylinderVBO) glDeleteBuffers(1, &m_CylinderVBO);
    if (m_InstanceVBO) glDeleteBuffers(1, &m_InstanceVBO);
    if (m_ShaderProgram) glDeleteProgram(m_ShaderProgram);
    if (m_ShadowShader) glDeleteProgram(m_ShadowShader);
    if (m_ShadowFBONear) glDeleteFramebuffers(1, &m_ShadowFBONear);
    if (m_ShadowMapNear) glDeleteTextures(1, &m_ShadowMapNear);
    if (m_ShadowFBOMid)  glDeleteFramebuffers(1, &m_ShadowFBOMid);
    if (m_ShadowMapMid)  glDeleteTextures(1, &m_ShadowMapMid);
    if (m_ShadowFBOFar)  glDeleteFramebuffers(1, &m_ShadowFBOFar);
    if (m_ShadowMapFar)  glDeleteTextures(1, &m_ShadowMapFar);
}

} // namespace Hela
