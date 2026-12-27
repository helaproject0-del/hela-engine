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
uniform float uWetness;
uniform float uAnimeStyle;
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

// HDRI Equirectangular IBL & 3D Sheltered LightProbeVolume Uniforms
uniform sampler2D uHDRIMap;
uniform int uHasHDRI;
uniform float uHDRIIntensity;
uniform float uHDRIRotation;
uniform sampler3D uLightProbeTex;
uniform int uHasLightProbes;
uniform vec3 uProbeBoundsMin;
uniform vec3 uProbeBoundsMax;
uniform float uProbeIntensity;
uniform float uIsFoliage;
uniform float uSSSStrength;
uniform float uAlphaCutoff;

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

// Epic Games Unreal Engine Split-Sum EnvBRDF Polynomial Approximation (Karis 2013)
vec2 EnvBRDFApprox(float roughness, float NoV) {
    const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
    const vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
    vec4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * NoV)) * r.x + r.y;
    return vec2(-1.04, 0.04) * a004 + r.zw;
}

// Roughness-Prefiltered Physical Sky / Horizon / Ground Environment Radiance (Matches SkyAtmosphere 1:1)
vec3 SampleProceduralSkyIBL(vec3 refDir, vec3 sunDir, vec3 sunColor, vec3 ambColor, float rough, float dayMask, float shadow) {
    float sunHeight = sunDir.y;
    float dayT = clamp((sunHeight + 0.04) / 0.34, 0.0, 1.0);
    float goldenT = clamp(1.0 - abs(sunHeight - 0.10) * 4.2, 0.0, 1.0) * smoothstep(-0.10, 0.02, sunHeight);

    float hBlur = mix(0.03, 0.68, rough * rough);
    float skyMask = smoothstep(-hBlur, hBlur, refDir.y);
    float zenithGrad = pow(clamp(max(refDir.y, 0.0), 0.0, 1.0), mix(0.55, 0.28, rough));

    // Coherent physical Rayleigh zenith & Mie horizon tones
    vec3 zenithCol = mix(ambColor * 1.15, vec3(0.09, 0.25, 0.62) * mix(0.55, 1.10, dayT), dayMask);
    vec3 horizonBase = mix(ambColor * 1.45, vec3(0.52, 0.66, 0.84) * dayT, dayMask);
    vec3 goldenHorizon = vec3(0.95, 0.56, 0.26) * (0.65 + 0.35 * max(dot(normalize(vec3(refDir.x, 0.0, refDir.z) + vec3(1e-5)), normalize(vec3(sunDir.x, 0.0, sunDir.z) + vec3(1e-5))), 0.0));
    vec3 horizonCol = mix(horizonBase, goldenHorizon, goldenT * 0.72);

    vec3 groundCol = ambColor * vec3(0.26, 0.23, 0.19) + sunColor * vec3(0.035, 0.028, 0.020) * (1.0 - shadow * 0.78);
    float horizonBelt = exp(-abs(refDir.y) * mix(6.0, 1.8, rough));
    vec3 skyHem = mix(horizonCol, zenithCol, zenithGrad);
    vec3 baseEnv = mix(groundCol, skyHem, skyMask) + horizonCol * horizonBelt * (0.20 * (1.0 - rough * 0.45));

    float refSunDot = max(dot(refDir, sunDir), 0.0);
    float specExp = mix(180.0, 6.0, sqrt(rough));
    float specNorm = mix(1.15, 0.18, rough);
    vec3 sunLobe = min(sunColor, vec3(4.0)) * pow(refSunDot, specExp) * specNorm * (1.0 - shadow * 0.92);
    return baseEnv + sunLobe;
}

vec2 DirToEquirectUV(vec3 d, float rotRad) {
    float c = cos(rotRad);
    float s = sin(rotRad);
    vec3 rd = vec3(d.x * c - d.z * s, d.y, d.x * s + d.z * c);
    vec2 uv = vec2(atan(rd.z, rd.x) * 0.15915494 + 0.5,
                   asin(clamp(rd.y, -1.0, 1.0)) * 0.31830989 + 0.5);
    uv.y = 1.0 - uv.y;
    return uv;
}

vec3 SampleHDRISpecularIBL(vec3 refDir, float rough) {
    vec2 uv = DirToEquirectUV(normalize(refDir), uHDRIRotation);
    float mip = clamp(rough * rough * 7.5, 0.0, 7.5);
    vec3 rad = textureLod(uHDRIMap, uv, mip).rgb * max(uHDRIIntensity, 0.0);
    return min(max(rad, vec3(0.0)), vec3(12.0));
}

vec3 SampleHDRIDiffuseIBL(vec3 normalDir) {
    vec2 uvN = DirToEquirectUV(normalize(normalDir), uHDRIRotation);
    vec2 uvUp = DirToEquirectUV(vec3(0.0, 1.0, 0.0), uHDRIRotation);
    vec3 irrN = textureLod(uHDRIMap, uvN, 7.5).rgb;
    vec3 irrUp = textureLod(uHDRIMap, uvUp, 8.0).rgb;
    vec3 irr = mix(irrN, irrUp, 0.18) * max(uHDRIIntensity, 0.0);
    return min(max(irr, vec3(0.0)), vec3(4.0));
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
    float bias = max(0.0018 * (1.0 - NdotL), 0.00045);
    vec2 texelSize = 1.0 / vec2(textureSize(shadowMap, 0));

    float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    float angle = ign * 6.2831853;
    float s = sin(angle);
    float c = cos(angle);
    mat2 rot = mat2(c, -s, s, c);

    float blockerDepthSum = 0.0;
    int numBlockers = 0;
    float searchRadius = baseRadius * 1.45;

    for (int i = 0; i < 4; ++i) {
        float tapBias = bias * (1.0 + length(poissonDisk[i * 4]) * searchRadius * 0.85);
        float sampleDepth = texture(shadowMap, projCoords.xy + (rot * poissonDisk[i * 4]) * texelSize * searchRadius).r;
        if (sampleDepth < projCoords.z - tapBias) {
            blockerDepthSum += sampleDepth;
            numBlockers++;
        }
    }

    float filterRadius = 0.65 * baseRadius;

    if (numBlockers == 0) {
        float centerDepth = texture(shadowMap, projCoords.xy).r;
        if (centerDepth >= projCoords.z - bias) {
            return 0.0;
        }
        filterRadius = 0.65 * baseRadius;
    } else {
        float avgBlockerDepth = blockerDepthSum / float(numBlockers);
        float penumbra = (projCoords.z - avgBlockerDepth) / max(avgBlockerDepth, 0.0001);
        filterRadius = clamp(penumbra * 18.0 + 0.65, 0.65, 2.6) * baseRadius;
    }

    float shadow = 0.0;
    for (int i = 0; i < 16; ++i) {
        float tapBias = bias * (1.0 + length(poissonDisk[i]) * filterRadius * 0.90);
        float pcfDepth = texture(shadowMap, projCoords.xy + (rot * poissonDisk[i]) * texelSize * filterRadius).r;
        float depthDiff = (projCoords.z - tapBias) - pcfDepth;
        shadow += clamp(depthDiff * 1100.0, 0.0, 1.0);
    }
    return shadow / 16.0;
}

bool CascadeUVInBounds(vec4 lightSpacePos) {
    vec3 p = lightSpacePos.xyz / lightSpacePos.w * 0.5 + 0.5;
    return (p.x >= 0.02 && p.x <= 0.98 && p.y >= 0.02 && p.y <= 0.98 && p.z >= 0.0 && p.z <= 1.0);
}

float CalculateCascadedShadow(vec3 worldPos, vec3 normal, vec3 lightDir, vec3 viewPos) {
    float distToCam = length(viewPos - worldPos);

    float split0 = 5.8;
    float blend0 = 1.0;
    float split1 = 20.5;
    float blend1 = 2.5;

    float rNear = 0.85 * max(uShadowSoftness, 0.2);
    float rMid  = 1.15 * max(uShadowSoftness, 0.2);
    float rFar  = 1.45 * max(uShadowSoftness, 0.2);

    float NdotL = clamp(dot(normal, lightDir), 0.0, 1.0);
    float slopeScale = clamp(1.0 - NdotL, 0.0, 1.0);

    vec4 lsNear = uLightSpaceMatrixNear * vec4(worldPos + normal * (0.008 * slopeScale + 0.0025), 1.0);
    vec4 lsMid  = uLightSpaceMatrixMid  * vec4(worldPos + normal * (0.024 * slopeScale + 0.0065), 1.0);
    vec4 lsFar  = uLightSpaceMatrixFar  * vec4(worldPos + normal * (0.065 * slopeScale + 0.016), 1.0);

    bool inNear = CascadeUVInBounds(lsNear);
    bool inMid  = CascadeUVInBounds(lsMid);

    if (distToCam < split0 && inNear) {
        return SampleCascadeShadowPCSS(uShadowMapNear, lsNear, normal, lightDir, rNear);
    } else if (distToCam < split0 + blend0 && inNear && inMid) {
        float sNear = SampleCascadeShadowPCSS(uShadowMapNear, lsNear, normal, lightDir, rNear);
        float sMid  = SampleCascadeShadowPCSS(uShadowMapMid,  lsMid,  normal, lightDir, rMid);
        float t = (distToCam - split0) / blend0;
        return mix(sNear, sMid, t);
    } else if (distToCam < split1 && inMid) {
        return SampleCascadeShadowPCSS(uShadowMapMid, lsMid, normal, lightDir, rMid);
    } else if (distToCam < split1 + blend1 && inMid) {
        float sMid = SampleCascadeShadowPCSS(uShadowMapMid, lsMid, normal, lightDir, rMid);
        float sFar = SampleCascadeShadowPCSS(uShadowMapFar, lsFar, normal, lightDir, rFar);
        float t = (distToCam - split1) / blend1;
        return mix(sMid, sFar, t);
    } else if (distToCam < 94.0) {
        return SampleCascadeShadowPCSS(uShadowMapFar, lsFar, normal, lightDir, rFar) * (1.0 - smoothstep(82.0, 94.0, distToCam));
    }
    return 0.0;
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
    vec3 viewDirInit = normalize(uViewPos - FragPos);
    if (!gl_FrontFacing && dot(geomN, viewDirInit) < 0.0) geomN = -geomN;
    vec3 albedo;
    vec3 N = geomN;
    float cavityAO = 1.0;
    float isFoliageCutout = 0.0;
    float camDist = length(uViewPos - FragPos);

    float mapRoughness = 0.0;
    vec4 triArm = vec4(1.0, uRoughness, uMetallic, 1.0);
    bool usedTriplanarArm = false;
    if (uUseTriplanar > 0.5) {
        // World-Space Triplanar PBR Mapping (supports full Albedo + Normal + ORM with zero UV stretching!)
        vec3 blendWeights = pow(abs(geomN), vec3(8.0));
        blendWeights /= (blendWeights.x + blendWeights.y + blendWeights.z);

        const mat2 rot2 = mat2(0.80, -0.60, 0.60, 0.80);
        vec2 uvX = FragPos.zy * uTriplanarScale;
        vec2 uvY = FragPos.xz * uTriplanarScale;
        vec2 uvY2 = (rot2 * uvY) * 0.43 + vec2(0.37, 0.71);
        vec2 uvZ = FragPos.xy * uTriplanarScale;

        // Preserve razor-sharp architectural panel/grate alignment on ORM or satin architectural surfaces; use dual-octave breakup on organic rough ground
        bool crispArch = (uUseMetallicRoughnessMap > 0.5 || uRoughness < 0.52);
        vec4 colX = texture(uAlbedoMap, uvX);
        vec4 colY = crispArch ? texture(uAlbedoMap, uvY) : mix(texture(uAlbedoMap, uvY), texture(uAlbedoMap, uvY2), 0.45);
        vec4 colZ = texture(uAlbedoMap, uvZ);
        albedo = (colX.rgb * blendWeights.x + colY.rgb * blendWeights.y + colZ.rgb * blendWeights.z) * Color;

        // Subtle macro-surface tonal variation on organic stone; razor-clean metric grid on crisp UE5 architecture
        float archJointMask = 0.0;
        if (!crispArch) {
            float macroWarp = sin(FragPos.x * 0.12 + cos(FragPos.z * 0.16)) * 0.5 + 0.5;
            float macroWash = sin(FragPos.z * 0.08 - sin(FragPos.x * 0.10)) * 0.5 + 0.5;
            vec3 macroTint = mix(vec3(0.95, 0.94, 0.92), vec3(1.03, 1.02, 1.00), macroWarp);
            albedo *= macroTint * (0.94 + 0.11 * macroWash);
        } else if (uEmissive < 0.05 && uMetallic < 0.65 && camDist < 55.0) {
            // Anti-aliased 1.0m major & 0.5m minor world-aligned architectural panel joints
            vec2 gCoord = (abs(geomN.y) > 0.72) ? FragPos.xz : ((abs(geomN.x) > abs(geomN.z)) ? FragPos.zy : FragPos.xy);
            vec2 fw = max(fwidth(gCoord), vec2(0.0005));
            vec2 majorDist = abs(fract(gCoord * 0.5 + 0.5) - 0.5) / (fw * 0.5);
            float majorLine = 1.0 - smoothstep(0.0, 1.45, min(majorDist.x, majorDist.y));
            vec2 minorDist = abs(fract(gCoord * 1.0 + 0.5) - 0.5) / fw;
            float minorLine = 1.0 - smoothstep(0.0, 1.35, min(minorDist.x, minorDist.y));
            float distAtten = 1.0 - smoothstep(26.0, 52.0, camDist);
            archJointMask = clamp((majorLine * 0.75 + minorLine * 0.30) * distAtten, 0.0, 1.0);
            albedo *= mix(1.0, 0.91, archJointMask);
        }

        vec4 normX = texture(uNormalMap, uvX);
        vec4 normY = crispArch ? texture(uNormalMap, uvY) : mix(texture(uNormalMap, uvY), texture(uNormalMap, uvY2), 0.45);
        vec4 normZ = texture(uNormalMap, uvZ);

        if (crispArch) {
            vec4 armX = texture(uMetallicRoughnessMap, uvX);
            vec4 armY = texture(uMetallicRoughnessMap, uvY);
            vec4 armZ = texture(uMetallicRoughnessMap, uvZ);
            triArm = armX * blendWeights.x + armY * blendWeights.y + armZ * blendWeights.z;
            usedTriplanarArm = true;
            cavityAO = clamp(triArm.r, 0.22, 1.0);
        } else {
            cavityAO = clamp((colX.a * blendWeights.x + colY.a * blendWeights.y + colZ.a * blendWeights.z), 0.20, 1.0);
        }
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
        float alphaClip = (uAlphaCutoff > 0.01) ? uAlphaCutoff : mix(0.36, 0.18, clamp(camDist / 65.0, 0.0, 1.0));
        if (colSample.a < alphaClip) discard;
        albedo = (length(Color) > 0.05) ? (colSample.rgb * Color) : colSample.rgb;

        // Explicit foliage gating: only foliage meshes receive chlorophyll SSS & canopy normal bending!
        // Never falsely trigger green leaf SSS on double-sided roofs, fences, corrugated metal, or cloth.
        isFoliageCutout = (uIsFoliage > 0.5) ? 1.0 : 0.0;
        bool hasAlphaEdge = (colSample.a < 0.985);
        // Never use colSample.a as cavityAO on alpha-cutout or foliage cards (prevents dark halos)
        cavityAO = (isFoliageCutout > 0.5 || hasAlphaEdge) ? 1.0 : clamp(colSample.a, 0.20, 1.0);

        vec4 normalSample = texture(uNormalMap, TexCoord);
        vec3 tangentNormal = normalSample.rgb * 2.0 - 1.0;
        tangentNormal.xy *= (isFoliageCutout > 0.5) ? 0.90 : 1.40;
        float tnLen = length(tangentNormal);
        tangentNormal = (tnLen > 0.001) ? (tangentNormal / tnLen) : vec3(0.0, 0.0, 1.0);
        if (length(TBN[0]) > 0.1 && length(TBN[1]) > 0.1) {
            vec3 nWorld = TBN * tangentNormal;
            N = (length(nWorld) > 0.001) ? normalize(nWorld) : geomN;
            if (!gl_FrontFacing && dot(N, viewDirInit) < 0.0) N = -N;
        } else {
            N = geomN;
        }
        // Spherical Canopy Normal Bending for Foliage Cards (eliminates harsh flat-card intersection seams)
        if (isFoliageCutout > 0.5) {
            N = normalize(mix(N, normalize(vec3(N.x * 0.65, max(abs(N.y), 0.52), N.z * 0.65)), 0.28));
            geomN = normalize(mix(geomN, N, 0.45));
        }
        mapRoughness = 0.0;
    }
    albedo *= uBaseColor;

    vec3 V = normalize(uViewPos - FragPos);
    vec3 L = normalize(uLightDir);

    // Clamped Roughness against specular aliasing/fireflies
    float rough = (mapRoughness > 0.01) ? clamp(mapRoughness, 0.06, 1.0) : clamp(uRoughness, 0.06, 1.0);
    float metallic = clamp(uMetallic, 0.0, 1.0);

    if (uUseMetallicRoughnessMap > 0.5) {
        vec4 arm = usedTriplanarArm ? triArm : texture(uMetallicRoughnessMap, TexCoord);
        cavityAO = clamp(arm.r, 0.22, 1.0);
        rough = clamp(arm.g, 0.06, 1.0);
        metallic = clamp(arm.b, 0.0, 1.0);
    }

    // Sub-Pixel Geometric Specular Anti-Aliasing (Kaplanyan & Hill 2016) + Micro-Facet Cavity Shadowing
    vec3 dndu = dFdx(N);
    vec3 dndv = dFdy(N);
    float normalVariance = clamp(dot(dndu, dndu) + dot(dndv, dndv), 0.0, 0.35);
    rough = clamp(sqrt(rough * rough + normalVariance * 0.55), 0.06, 1.0);
    float naniteMicroCavity = clamp(1.0 - sqrt(normalVariance) * 0.48, 0.52, 1.0);
    cavityAO *= naniteMicroCavity;

    // Sample 3D Sheltered LightProbeVolume (RGB = indirect local/wall bounce, A = sky visibility)
    float skyVis = 1.0;
    vec3 probeBounce = vec3(0.0);
    if (uHasLightProbes != 0) {
        vec3 bSpan = max(uProbeBoundsMax - uProbeBoundsMin, vec3(0.001));
        vec3 probeUVW = (FragPos - uProbeBoundsMin) / bSpan;
        if (probeUVW.x >= 0.0 && probeUVW.x <= 1.0 &&
            probeUVW.y >= 0.0 && probeUVW.y <= 1.0 &&
            probeUVW.z >= 0.0 && probeUVW.z <= 1.0) {
            vec4 probeSample = texture(uLightProbeTex, probeUVW);
            probeBounce = probeSample.rgb * max(uProbeIntensity, 0.0);
            skyVis = clamp(probeSample.a, 0.06, 1.0);
        }
    }

    // Elevation-Agnostic Rain-Soaked Wetness & Puddle Mirror Reflections (Any sky-exposed horizontal surface!)
    float puddleMask = 0.0;
    float dampMask = 0.0;
    if (uWetness > 0.01 && uEmissive < 0.05 && geomN.y > 0.86 && isFoliageCutout < 0.5 && skyVis > 0.42) {
        float pw1 = sin(FragPos.x * 0.37 + FragPos.z * 0.29 + sin(FragPos.z * 0.16) * 1.5);
        float pw2 = cos(FragPos.x * 0.23 - FragPos.z * 0.39 + cos(FragPos.x * 0.13) * 1.4);
        float pw3 = sin(FragPos.x * 0.71 - FragPos.z * 0.53) * 0.25;
        float puddleField = clamp((pw1 * 0.5 + pw2 * 0.5 + pw3) * 0.5 + 0.5, 0.0, 1.0);
        float upMask = smoothstep(0.86, 0.98, geomN.y) * smoothstep(0.42, 0.78, skyVis);
        dampMask = upMask * smoothstep(0.22, 0.55, puddleField);
        puddleMask = upMask * smoothstep(0.58, 0.76, puddleField) * (1.0 - smoothstep(22.0, 52.0, camDist));

        albedo *= mix(1.0, 0.62, (dampMask * 0.55 + puddleMask * 0.45) * uWetness);
        rough = mix(rough, 0.24, dampMask * 0.62 * uWetness);
        rough = mix(rough, 0.08, puddleMask * 0.90 * uWetness);
        N = normalize(mix(N, vec3(0.0, 1.0, 0.0), puddleMask * 0.78 * uWetness));
    }

    vec3 H = normalize(V + L);
    float NoV = max(dot(N, V), 0.001);
    float NdotL = max(dot(N, L), 0.0);
    float LoH = max(dot(L, H), 0.0);

    // Base Reflectivity F0 (Dielectric 0.04, Metals = Albedo)
    vec3 F0 = vec3(0.04);
    F0 = mix(F0, albedo, metallic);
    F0 = max(F0, vec3(0.055) * (dampMask * 0.35 + puddleMask * 0.85));

    // Kulla-Conty (2017) Multi-Scattering Direct & Indirect Energy Compensation
    vec2 envBRDF = EnvBRDFApprox(rough, NoV);
    vec3 energyCompensation = 1.0 + F0 * (1.0 / max(envBRDF.x + envBRDF.y, 0.001) - 1.0);

    // Physically Grounded Clear-Coat: active on automotive paint, wet surfaces & smooth lacquered materials (never on matte stone/brick!)
    float glossyMask = smoothstep(0.48, 0.14, rough);
    float clearCoatStrength = clamp((glossyMask * 0.42 + metallic * 0.25 * glossyMask + puddleMask * 0.65 + dampMask * 0.18) * (1.0 - isFoliageCutout), 0.0, 0.72);
    float clearCoatRough = mix(0.07, 0.22, rough);

    // 2. Directional Sun/Moon Correlated Smith-GGX + Burley Diffuse + Clear-Coat BRDF
    float NDF = DistributionGGX(N, H, rough);
    float Vis = V_SmithGGXCorrelated(NoV, max(NdotL, 0.001), rough);
    vec3 F    = FresnelSchlick(LoH, F0);
    // Multiply by true NdotL (NEVER wrapped foliage NdotL!) to eliminate 2800x grazing firefly singularities!
    vec3 specular = clamp((NDF * Vis * F) * energyCompensation * NdotL, vec3(0.0), vec3(12.0));

    // Secondary Clear-Coat Specular Lobe (wet sheen / lacquer)
    float ccF = 0.0;
    if (clearCoatStrength > 0.005) {
        float ccNDF = DistributionGGX(N, H, clearCoatRough);
        float ccVis = V_SmithGGXCorrelated(NoV, max(NdotL, 0.001), clearCoatRough);
        ccF = (0.04 + 0.96 * pow(clamp(1.0 - LoH, 0.0, 1.0), 5.0)) * clearCoatStrength;
        vec3 ccSpec = clamp(vec3(ccNDF * ccVis * ccF) * NdotL, vec3(0.0), vec3(12.0));
        specular = specular * (1.0 - ccF) + ccSpec;
    }

    vec3 kS = F;
    vec3 kD = (vec3(1.0) - kS) * (1.0 - metallic) * (1.0 - ccF);
    float burleyDiff = Fd_Burley(NoV, NdotL, LoH, rough);

    float geomNdotL = max(dot(geomN, L), 0.0);
    float foliageWrapNdotL = clamp((dot(N, L) + 0.35) / 1.35, 0.0, 1.0);
    float effDiffNdotL = mix(NdotL, foliageWrapNdotL, isFoliageCutout * 0.72);

    // Smooth Horizon-Based Micro-Shadowing
    float horizonFactor = clamp((NdotL / (geomNdotL + 0.12)) * (geomNdotL * 3.2), 0.0, 1.0);
    float microShadow = mix(mix(0.18, 1.0, horizonFactor), 1.0, isFoliageCutout * 0.78);

    float shadow = CalculateCascadedShadow(FragPos, N, L, uViewPos);
    float effShadow = shadow * mix(1.0, 0.78, isFoliageCutout);
    float totalDirectOcclusion = (1.0 - effShadow) * microShadow;

    // Two-Sided Foliage Chlorophyll Subsurface Transmission (TLOU backlit lush emerald-gold glow)
    float effSSS = isFoliageCutout * ((uSSSStrength > 0.01) ? uSSSStrength : 0.38);
    vec3 sssTint = albedo * vec3(1.12, 1.32, 0.56);
    float backSun = max(dot(-N, L), 0.0) * 0.45 + pow(clamp(dot(V, -L), 0.0, 1.0), 4.0) * 0.75;
    vec3 foliageSunSSS = sssTint * min(uLightColor, vec3(3.5)) * backSun * (1.0 - effShadow * 0.65) * 0.85 * effSSS;

    // Subtle organic diffuse + energy-conserved specular (zero fireflies!)
    vec3 directSun = (kD * albedo * burleyDiff * effDiffNdotL + specular) * uLightColor * totalDirectOcclusion + foliageSunSSS;

    // 3. 16 Local Dynamic Cook-Torrance Point & Conical Spot Lights with Physical Inverse-Square Falloff
    vec3 localLights = vec3(0.0);
    vec3 localRim = vec3(0.0);
    float rimGraze = pow(1.0 - NoV, 3.6);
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
            float pWrapNdotL = clamp((dot(N, pLightDir) + 0.32) / 1.32, 0.0, 1.0);
            float effPDiffNdotL = mix(pNdotL, pWrapNdotL, isFoliageCutout * 0.68);
            float pGeomNdotL = max(dot(geomN, pLightDir), 0.0);
            float pHorizon = clamp((pNdotL / (pGeomNdotL + 0.12)) * (pGeomNdotL * 3.2), 0.0, 1.0);
            float pMicroShadow = mix(mix(0.22, 1.0, pHorizon), 1.0, isFoliageCutout * 0.75);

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

            vec3 radiance = uPointLights[i].colorIntensity.rgb * uPointLights[i].colorIntensity.w * attenuation * spotFactor * 3.2;
            if (i == uSpotShadowLightIdx && uHasSpotShadow != 0) {
                if (cachedSpotShadow < 0.0) {
                    cachedSpotShadow = CalculateSpotShadow(FragPos, N);
                }
                radiance *= (1.0 - cachedSpotShadow * mix(1.0, 0.78, isFoliageCutout));
            } else {
                for (int s = 0; s < uNumPointShadows && s < 4; ++s) {
                    if (uPointShadowLightIdx[s] == i) {
                        float pShadow = CalculatePointShadow(s, FragPos, uPointLights[i].positionRadius.xyz, uPointShadowFarPlane[s], N);
                        radiance *= (1.0 - pShadow * mix(1.0, 0.78, isFoliageCutout));
                        break;
                    }
                }
            }

            float pNDF = DistributionGGX(N, pH, rough);
            float pVis = V_SmithGGXCorrelated(NoV, max(pNdotL, 0.001), rough);
            vec3 pF    = FresnelSchlick(pLoH, F0);

            // Multiply point specular strictly by pNdotL (zero fireflies!)
            vec3 pSpec = clamp((pNDF * pVis * pF) * energyCompensation * pNdotL, vec3(0.0), vec3(10.0));
            vec3 pkS = pF;
            vec3 pkD = (vec3(1.0) - pkS) * (1.0 - metallic);
            float pBurley = Fd_Burley(NoV, pNdotL, pLoH, rough);

            float pBackTrans = (max(dot(-N, pLightDir), 0.0) * 0.45 + pow(clamp(dot(V, -pLightDir), 0.0, 1.0), 3.0) * 0.50) * isFoliageCutout;
            vec3 pFoliageSSS = sssTint * radiance * pBackTrans * 0.28;

            localLights += (pkD * albedo * pBurley * effPDiffNdotL + pSpec * (1.0 + puddleMask * 2.0 + dampMask * 0.5)) * radiance * pMicroShadow + pFoliageSSS;

            // Subtle Grazing Rim Backscatter from warm local campfires/torches
            float backWrap = clamp(dot(N, pLightDir) * 0.5 + 0.5, 0.0, 1.0);
            localRim += radiance * rimGraze * backWrap * 0.06 * albedo;
        }
    }

    // 4. Split-Sum IBL (Equirectangular HDRI + Procedural Fallback) & Sheltered Multi-Lobe Indirect GI
    float dayMask = clamp(dot(uAmbientColor, vec3(0.333)) * 8.0, 0.0, 1.0);
    vec3 refDir = reflect(-V, N);
    vec3 procEnv = SampleProceduralSkyIBL(refDir, L, uLightColor, uAmbientColor, rough, dayMask, shadow);
    vec3 envRadiance = (uHasHDRI != 0) ? SampleHDRISpecularIBL(refDir, rough) : procEnv;
    // Sheltered interiors attenuate outdoor sky reflections cleanly while keeping glossy silhouette Fresnel readable
    float specSkyVis = mix(0.12, 1.0, skyVis);
    envRadiance *= specSkyVis;

    vec3 FssEss = F0 * envBRDF.x + vec3(envBRDF.y) * mix(0.16, 1.0, metallic);
    float Ess = envBRDF.x + envBRDF.y;
    float Ems = 1.0 - Ess;
    vec3 Favg = F0 + (vec3(1.0) - F0) / 21.0;
    vec3 FmsEms = Ems * FssEss * Favg / max(vec3(1.0) - Favg * Ems, vec3(0.0001));
    float horizonSpecAO = clamp(pow(NoV + uAO * cavityAO, exp2(-16.0 * rough - 1.0)) - 1.0 + uAO * cavityAO, 0.0, 1.0);
    // Clear-coat secondary IBL reflection
    vec3 ccEnv = vec3(0.0);
    if (clearCoatStrength > 0.005) {
        ccEnv = ((uHasHDRI != 0) ? SampleHDRISpecularIBL(refDir, clearCoatRough)
                                 : SampleProceduralSkyIBL(refDir, L, uLightColor, uAmbientColor, clearCoatRough, dayMask, shadow)) * specSkyVis;
    }
    float ccF_IBL = (0.04 + 0.96 * pow(clamp(1.0 - NoV, 0.0, 1.0), 5.0)) * clearCoatStrength;
    vec3 iblSpecular = (envRadiance * (FssEss + FmsEms) * (1.0 - ccF_IBL) + ccEnv * ccF_IBL * 0.45) * uAO * cavityAO * horizonSpecAO;

    // Night-only subtle moonlit rim (zero artificial chalky daytime rim!)
    float nightMask = 1.0 - clamp((uLightDir.y + 0.08) / 0.22, 0.0, 1.0);
    float silhouetteMask = clamp(1.0 - abs(geomN.y), 0.0, 1.0);
    vec3 moonRimColor = albedo * uLightColor * rimGraze * silhouetteMask * max(dot(geomN, L) * 0.5 + 0.5, 0.0) * 0.18 * nightMask * uAO * cavityAO * specSkyVis;

    // Physical Multi-Lobe Indirect Global Illumination (HDRI Irradiance / Cool Sky Fill vs Warm Ground Bounce + Sheltered Occlusion)
    float skyHemisphere = clamp(N.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 procSkyLobe = uAmbientColor * mix(vec3(0.42, 0.58, 0.88), vec3(0.96, 1.06, 1.24), skyHemisphere) * 1.06;
    vec3 hdriSkyLobe = (uHasHDRI != 0) ? max(SampleHDRIDiffuseIBL(N) * 0.74, uAmbientColor * 0.78) : procSkyLobe;
    vec3 skyLobe = mix(procSkyLobe, hdriSkyLobe, (uHasHDRI != 0) ? 0.72 : 0.0) * skyVis;

    vec3 groundAlbedo = vec3(0.36, 0.29, 0.21);
    float groundHemisphere = clamp(-N.y * 0.5 + 0.5, 0.0, 1.0);
    float directGroundBounce = max(-N.y, 0.0);
    // Attenuate warm bounce inside deep shadow so shadowed areas stay rich and moody
    float bounceVis = mix(1.0, 0.34, effShadow) * mix(0.28, 1.0, skyVis);
    vec3 groundLobe = min(uLightColor, vec3(2.8)) * groundAlbedo * (directGroundBounce * 0.26 + groundHemisphere * 0.10) * uLumenGroundBounce * bounceVis;

    float lateralSunAngle = max(-dot(N, L), 0.0);
    float verticalMask = clamp(1.0 - abs(N.y), 0.0, 1.0);
    vec3 lateralLobe = min(uLightColor, vec3(2.8)) * albedo * (lateralSunAngle * verticalMask * 0.14) * uLumenWallBleed * bounceVis;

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
            float shWrap = clamp(dot(N, lDir) * 0.55 + 0.45, 0.15, 1.0);
            float floorBounce = clamp(-N.y * 0.4 + 0.6, 0.2, 1.0) * exp(-abs(FragPos.y) * 0.35);
            vec3 bounceRad = uPointLights[i].colorIntensity.rgb * (uPointLights[i].colorIntensity.w * pAtten * bounceSpot);
            pointLightBounce += bounceRad * (shWrap * 0.12 + floorBounce * 0.06 * uLumenGroundBounce);

            float specWrap = pow(max(dot(refDir, lDir), 0.0), mix(24.0, 3.0, rough));
            lumenSpecularGI += bounceRad * specWrap * (FssEss + FmsEms) * 0.16 * horizonSpecAO;
        }
    }

    vec3 totalLumenGI = (skyLobe + groundLobe + lateralLobe + pointLightBounce + probeBounce * 0.46) * uLumenBounceIntensity;
    vec3 iblDiffuse = totalLumenGI * albedo * uAO * cavityAO * (vec3(1.0) - F0) * (1.0 - metallic);
    iblSpecular += lumenSpecularGI * uLumenBounceIntensity;

    // 5. Emissive Core
    vec3 emissive = albedo * uEmissive * uEmissiveColor;

    // 6. Total HDR Radiance
    vec3 color = iblDiffuse + iblSpecular + moonRimColor + localRim + directSun + localLights + emissive;

    // 6b. Anime MToon / Genshin-Style Cel Shading + Crisp Rim Lighting (for VRM Anime Characters)
    if (uAnimeStyle > 0.5) {
        vec3 nAnime = normalize(mix(geomN, N, 0.35));
        float ndlRaw = dot(nAnime, L);
        float softShad = mix(0.68, 1.0, 1.0 - effShadow);
        float toonBand = smoothstep(-0.16, 0.20, ndlRaw) * softShad;
        // Clamp daylight luminance so white hair & pastel outfits stay razor-crisp without bloom blowout
        vec3 animeSun = min(uLightColor, vec3(1.12, 1.08, 1.02));
        vec3 animeAmb = min(uAmbientColor, vec3(0.26, 0.28, 0.34));
        vec3 litTone = albedo * (animeSun * 0.72 + vec3(0.20, 0.19, 0.21));
        vec3 shadeTone = albedo * vec3(0.72, 0.70, 0.84) * (animeAmb * 1.10 + vec3(0.46, 0.45, 0.52));
        vec3 celCol = mix(shadeTone, litTone, toonBand);

        // Crisp stylized Fresnel silhouette rim light (gentle so it accents edges without glowing)
        float fresnelRim = pow(clamp(1.0 - max(dot(nAnime, V), 0.0), 0.0, 1.0), 3.2);
        float rimMask = smoothstep(0.32, 0.76, fresnelRim) * (0.45 + 0.55 * clamp(ndlRaw * 0.5 + 0.5, 0.0, 1.0));
        vec3 rimTint = mix(vec3(0.92, 0.94, 1.06), animeSun, 0.45);
        vec3 animeRim = rimTint * rimMask * 0.20;

        float specSheen = smoothstep(0.88, 0.97, max(dot(nAnime, H), 0.0)) * 0.09 * softShad;
        vec3 animeColor = celCol + animeRim + vec3(specSheen) * animeSun + localLights * 0.38 + emissive;
        // Soft highlight compression keeps white anime hair strands & lace frills crisp below bloom threshold
        animeColor = animeColor / (vec3(1.0) + max(animeColor - vec3(0.92), vec3(0.0)) * 0.45);
        color = mix(color, animeColor, clamp(uAnimeStyle, 0.0, 1.0));
    }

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

    // 8. Exponential Atmospheric Height Fog & Aerial Perspective Scattering
    float fogStart = 8.0; // Foreground and hero subjects stay razor-crisp
    float effectiveDist = max(camDist - fogStart, 0.0);

    // Exponential height falloff (denser in low valleys, clear at elevation)
    float heightDensity = exp(-max(FragPos.y - uFogBaseHeight, 0.0) * max(uFogHeightFalloff, 0.08));
    float fogDensity = 0.0085 * heightDensity * uAtmosphericFogDensity;
    float maxFogOpacity = clamp(0.28 + uAtmosphericFogDensity * 0.32, 0.0, 0.90);
    float fogFactor = clamp(1.0 - exp(-effectiveDist * fogDensity), 0.0, maxFogOpacity);

    // Dual-Lobe Solar Forward Scattering (Warm golden Mie halo when looking towards the sun)
    float cosSunView = max(dot(-V, L), 0.0);
    float mieLobe = pow(cosSunView, 8.0) * 0.65;
    float rayleighLobe = pow(cosSunView, 2.0) * 0.28;
    float sunScattering = clamp(mieLobe + rayleighLobe, 0.0, 1.0);

    vec3 fogSunTone = mix(min(uLightColor, vec3(2.2)) * 0.62, vec3(0.95, 0.68, 0.40) * dayMask, 0.35);
    vec3 fogSkyTone = mix(uAmbientColor * 1.45, vec3(0.32, 0.44, 0.62) * dayMask, 0.38);
    if (uHasHDRI != 0) {
        vec3 horizDir = normalize(vec3(-V.x, 0.04, -V.z) + vec3(1e-5, 0.0, 0.0));
        vec3 hdriFog = min(textureLod(uHDRIMap, DirToEquirectUV(horizDir, uHDRIRotation), 5.5).rgb * max(uHDRIIntensity, 0.0), vec3(2.5));
        fogSkyTone = mix(fogSkyTone, hdriFog * 0.72, 0.82);
    }
    vec3 naturalFogColor = mix(fogSkyTone, fogSunTone, sunScattering * (uHasHDRI != 0 ? 0.45 : 1.0));
    vec3 finalFogColor = mix(naturalFogColor, uFogCustomTint, clamp(uUseCustomFogTint, 0.0, 1.0));

    color = mix(color, finalFogColor, fogFactor) + clamp(localVolumetric, vec3(0.0), vec3(1.8));
    color = clamp(color, vec3(0.0), vec3(40.0));

    // 9. Output Linear High-Dynamic Range (HDR) Color and World Normal + Roughness for SSAO, SSCS & SSR
    FragColor = vec4(color, 1.0);
    FragNormal = vec4(N * 0.5 + 0.5, rough);
}
