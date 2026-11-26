import os
import pathlib
import struct
import subprocess
import sys

GLSLANG = r"E:\Temp\shadertools\bin\glslang.exe"
OUT_HDR = pathlib.Path(r"D:\hela\src\RHI\Vulkan\VulkanShaders.h")
TMP_DIR = pathlib.Path(r"E:\Temp\vk_spv")
TMP_DIR.mkdir(parents=True, exist_ok=True)

SET0_BINDINGS = r"""#version 450

struct PointLight {
    vec4 posRadius;
    vec4 colorIntensity;
    vec4 dirInner;
    vec4 spotParams;
};

layout(std140, set = 0, binding = 0) uniform SceneUBO {
    mat4 view;
    mat4 proj;
    mat4 viewProj;
    mat4 invViewProj;
    mat4 prevViewProj;
    mat4 currViewProjUnjittered;
    mat4 lightViewProjCascades[3];
    mat4 spotLightViewProj;
    vec4 cameraPos_Time;
    vec4 sunDir_Intensity;
    vec4 sunColor_Tod;
    vec4 ambientColor_Sky;
    vec4 skyZenith_FogDensity;
    vec4 skyHorizon_FogFalloff;
    vec4 fogColor_BaseHeight;
    vec4 playerPos_Lumen;
    vec4 shadowParams;          // x=bias, y=softness, z=wetness, w=lightCount
    vec4 waterShallow_Time;
    vec4 waterDeep_Extra;       // w=exposure
    vec4 cascadeSplits_SpotIdx; // x=5.5, y=16.0, z=45.0, w=spotLightIdx (-1 if none)
    vec4 jitter_Dof_Sss;        // xy=taaJitterNDC, z=sssStrength, w=iblIntensity
    vec4 terrainLayerTints[4];  // rgb=tint, w=tiling
    vec4 lightProbeMin_Intensity; // xyz=boundsMin, w=intensity (0=off)
    vec4 lightProbeMax_Pad;       // xyz=boundsMax, w=reserved
    PointLight lights[8];
} u_Scene;

layout(set = 0, binding = 1) uniform sampler2DArray u_CsmShadowMap;

layout(std140, set = 0, binding = 2) readonly buffer BonePalette {
    mat4 bones[256];
} u_Bones;

layout(set = 0, binding = 3) uniform sampler2D u_SpotShadowMap;
layout(set = 0, binding = 4) uniform samplerCube u_EnvCubemap;

layout(std140, set = 0, binding = 5) readonly buffer PrevBonePalette {
    mat4 prevBones[256];
} u_PrevBones;

layout(std430, set = 0, binding = 6) readonly buffer ObjectExtraSSBO {
    mat4 prevModels[4096];
} u_ObjExtra;

layout(std430, set = 0, binding = 7) readonly buffer ClusterLightsSSBO {
    uvec4 clusterMeta;    // x=activeLightCount (<=256), y=spotShadowSlot, z=reserved, w=reserved
    vec4 clusterVp;       // x=renderVpX, y=renderVpY, z=renderVpW, w=renderVpH
    vec4 clusterZParams;  // x=zNear, y=zFar, z=clusterX(16), w=clusterY(9)
    PointLight lights[256];
} u_ClusterLights;

layout(std430, set = 0, binding = 8) readonly buffer ClusterGridSSBO {
    uvec2 cells[3456];
    uint indices[3456 * 32];
} u_ClusterGrid;

layout(set = 0, binding = 9) uniform sampler3D u_LightProbeVolume;
layout(set = 0, binding = 10) uniform sampler2D u_PointShadowAtlas;

layout(std140, set = 0, binding = 11) uniform PointShadowUBO {
    mat4 faceVP[24];             // 4 shadow-casting point lights * 6 cubemap faces
    vec4 lightPosFar[4];         // xyz = light world pos, w = far radius (<= 0 disabled)
    vec4 spotNearFar_AtlasInfo;  // x = spotNear, y = spotFar, z = activePointShadowCount, w = tileGuardTan
    vec4 localProbePos_Blend;    // xyz = local reflection probe capture pos, w = blendWeight (0..1)
    vec4 localProbeBoxMin_Pad;   // xyz = parallax box-projection AABB min
    vec4 localProbeBoxMax_Pad;   // xyz = parallax box-projection AABB max
} u_PointShadow;

layout(set = 0, binding = 12) uniform samplerCube u_LocalEnvCubemap;
"""

OBJECT_PUSH_DECL = r"""
layout(push_constant) uniform ObjectPush {
    mat4 model;
    vec4 baseColor_Emissive;
    vec4 pbrParams;   // x=metallic, y=roughness, z=ao, w=uvScale
    vec4 flags;       // x=mode, y=alphaCutout, z=texMask, w=opacity
    vec4 extraVec;    // x=triplanarScale, y=objExtraIdx, z=terrainFlag, w=shadowCascadeIdx
    vec4 advancedMat; // x=clearCoat, y=clearCoatRoughness, z=anisotropy, w=sssStrength
} u_Obj;
"""

COMMON_HEADER = SET0_BINDINGS + r"""
layout(set = 1, binding = 0) uniform sampler2D u_AlbedoTex;
layout(set = 1, binding = 1) uniform sampler2D u_NormalTex;
layout(set = 1, binding = 2) uniform sampler2D u_ArmTex;
""" + OBJECT_PUSH_DECL

TERRAIN_SET1_HEADER = SET0_BINDINGS + r"""
layout(set = 1, binding = 0) uniform sampler2D u_TerrainAlbedo0;
layout(set = 1, binding = 1) uniform sampler2D u_TerrainAlbedo1;
layout(set = 1, binding = 2) uniform sampler2D u_TerrainAlbedo2;
layout(set = 1, binding = 3) uniform sampler2D u_TerrainAlbedo3;
layout(set = 1, binding = 4) uniform sampler2D u_TerrainNormal0;
layout(set = 1, binding = 5) uniform sampler2D u_TerrainNormal1;
layout(set = 1, binding = 6) uniform sampler2D u_TerrainNormal2;
layout(set = 1, binding = 7) uniform sampler2D u_TerrainNormal3;
""" + OBJECT_PUSH_DECL

TONEMAP_LIB = r"""
const float PI = 3.14159265359;

const vec2 kPoisson16[16] = vec2[](
    vec2(-0.94201624, -0.39906216), vec2( 0.94558609, -0.76890725),
    vec2(-0.09418410, -0.92938870), vec2( 0.34495938,  0.29387760),
    vec2(-0.91588581,  0.45771432), vec2(-0.81544232, -0.87912464),
    vec2(-0.38277543,  0.27676845), vec2( 0.97484398,  0.75648379),
    vec2( 0.44323325, -0.97511554), vec2( 0.53742981, -0.47373420),
    vec2(-0.26496911, -0.41893023), vec2( 0.79197514,  0.19090188),
    vec2(-0.24188840,  0.99706507), vec2(-0.81409955,  0.91437590),
    vec2( 0.19984126,  0.78641367), vec2( 0.14383161, -0.14100790)
);

vec3 EncodeDisplay(vec3 hdrLinear) {
    return max(hdrLinear, vec3(0.0));
}

float SampleCascadePCSS(int layer, vec3 worldPos, vec3 N, vec3 L, float baseRadiusScale) {
    float slope = 1.0 - max(dot(N, L), 0.0);
    vec3 normalOffsetPos = worldPos + N * ((0.011 + 0.024 * slope) * (1.0 + float(layer) * 1.10));
    vec4 lsPos = u_Scene.lightViewProjCascades[layer] * vec4(normalOffsetPos, 1.0);
    vec3 proj = lsPos.xyz / max(abs(lsPos.w), 0.0001);
    vec2 uv = proj.xy * 0.5 + 0.5;
    if (proj.z <= 0.0 || proj.z >= 1.0 || uv.x <= 0.002 || uv.x >= 0.998 || uv.y <= 0.002 || uv.y >= 0.998) {
        return 1.0;
    }

    float layerBias = (layer == 0) ? 0.00072 : ((layer == 1) ? 0.00140 : 0.00245);
    float bias = max(layerBias * (0.55 + 1.95 * slope), 0.00042) + u_Scene.shadowParams.x * (0.48 + float(layer) * 0.56);
    float baseRadius = clamp(u_Scene.shadowParams.y, 0.70, 2.4) * baseRadiusScale;
    vec2 texel = 1.0 / vec2(textureSize(u_CsmShadowMap, 0).xy);

    vec2 ignPx = gl_FragCoord.xy + u_Scene.jitter_Dof_Sss.xy * vec2(173.0, 293.0);
    float ign = fract(52.9829189 * fract(dot(ignPx, vec2(0.06711056, 0.00583715))));
    float ang = ign * 6.2831853;
    float s = sin(ang);
    float c = cos(ang);
    mat2 rot = mat2(c, -s, s, c);

    // 6-tap blocker search for fast orthographic contact-hardening PCSS penumbra estimation
    float blockerSum = 0.0;
    int blockers = 0;
    float searchRadius = baseRadius * 1.85;
    for (int i = 0; i < 6; ++i) {
        vec2 off = kPoisson16[i * 2];
        float tapDist = length(off) * searchRadius;
        float tapBias = bias * (1.0 + tapDist * 1.20);
        float d = texture(u_CsmShadowMap, vec3(uv + (rot * off) * texel * searchRadius, float(layer))).r;
        if (d < proj.z - tapBias) {
            blockerSum += d;
            blockers++;
        }
    }

    float filterRadius = 0.45 * baseRadius;
    if (blockers == 0) {
        float centerD = texture(u_CsmShadowMap, vec3(uv, float(layer))).r;
        if (centerD >= proj.z - bias) return 1.0;
    } else {
        // Orthographic CSM depth is already linear in [0..1]; penumbra scales directly with (receiver - avgBlocker)
        float avgBlocker = blockerSum / float(blockers);
        float orthoPenumbra = max(proj.z - avgBlocker, 0.0) * 110.0;
        filterRadius = clamp(orthoPenumbra + 0.42, 0.42, 3.6) * baseRadius;
    }

    float occ = 0.0;
    int taps = (layer == 0) ? 12 : ((layer == 1) ? 8 : 4);
    int stepIdx = (taps == 4) ? 4 : ((taps == 8) ? 2 : 1);
    for (int i = 0; i < taps; ++i) {
        int idx = i * stepIdx;
        float tapDist = length(kPoisson16[idx]) * filterRadius;
        float tapBias = bias * (1.0 + tapDist * 1.25);
        float pcfD = texture(u_CsmShadowMap, vec3(uv + (rot * kPoisson16[idx]) * texel * filterRadius, float(layer))).r;
        occ += clamp(((proj.z - tapBias) - pcfD) * 1400.0, 0.0, 1.0);
    }
    float shadow = occ / float(taps);
    vec2 edge = min(uv, 1.0 - uv);
    float edgeFade = smoothstep(0.0, 0.05, min(edge.x, edge.y));
    return 1.0 - shadow * edgeFade;
}

float CalculateCascadedShadow(vec3 worldPos, vec3 N, vec3 L) {
    float viewDist = length(u_Scene.cameraPos_Time.xyz - worldPos);
    float s0 = u_Scene.cascadeSplits_SpotIdx.x;
    float s1 = u_Scene.cascadeSplits_SpotIdx.y;

    if (viewDist < s0 - 1.2) {
        return SampleCascadePCSS(0, worldPos, N, L, 0.85);
    }
    if (viewDist < s0 + 1.2) {
        float a = SampleCascadePCSS(0, worldPos, N, L, 0.85);
        float b = SampleCascadePCSS(1, worldPos, N, L, 1.05);
        return mix(a, b, smoothstep(s0 - 1.2, s0 + 1.2, viewDist));
    }
    if (viewDist < s1 - 2.5) {
        return SampleCascadePCSS(1, worldPos, N, L, 1.05);
    }
    if (viewDist < s1 + 2.5) {
        float a = SampleCascadePCSS(1, worldPos, N, L, 1.05);
        float b = SampleCascadePCSS(2, worldPos, N, L, 1.35);
        return mix(a, b, smoothstep(s1 - 2.5, s1 + 2.5, viewDist));
    }
    return SampleCascadePCSS(2, worldPos, N, L, 1.35);
}

float LinearizePerspDepth(float d, float zNear, float zFar) {
    return (zNear * zFar) / max(zFar - clamp(d, 0.0, 1.0) * (zFar - zNear), 0.0001);
}

// Linear-Depth PCSS Soft Shadow for Spot Light (6 blocker taps + 12 IGN-rotated Poisson taps)
float SampleSpotShadow(vec3 worldPos, vec3 N, vec3 L) {
    if (u_Scene.cascadeSplits_SpotIdx.w < -0.5) return 1.0;
    float slope = 1.0 - max(dot(N, L), 0.0);
    vec3 offsetPos = worldPos + N * (0.014 + 0.028 * slope);
    vec4 ls = u_Scene.spotLightViewProj * vec4(offsetPos, 1.0);
    if (ls.w <= 0.001) return 1.0;
    vec3 proj = ls.xyz / ls.w;
    vec2 uv = proj.xy * 0.5 + 0.5;
    if (proj.z <= 0.0 || proj.z >= 1.0 || uv.x <= 0.002 || uv.x >= 0.998 || uv.y <= 0.002 || uv.y >= 0.998) {
        return 1.0;
    }

    float zNear = max(u_PointShadow.spotNearFar_AtlasInfo.x, 0.05);
    float zFar  = max(u_PointShadow.spotNearFar_AtlasInfo.y, 4.0);
    float receiverZ = LinearizePerspDepth(proj.z, zNear, zFar);
    float linBias = max(0.018 + receiverZ * 0.0045, 0.014) * (0.65 + 1.45 * slope);
    vec2 texel = 1.0 / vec2(textureSize(u_SpotShadowMap, 0));

    vec2 spotIgnPx = gl_FragCoord.xy + u_Scene.jitter_Dof_Sss.xy * vec2(173.0, 293.0);
    float ign = fract(52.9829189 * fract(dot(spotIgnPx, vec2(0.06711056, 0.00583715))));
    float ang = ign * 6.2831853;
    mat2 rot = mat2(cos(ang), -sin(ang), sin(ang), cos(ang));

    float lightSize = 0.22;
    float searchTexels = clamp((receiverZ - zNear) / max(receiverZ, 0.25) * 8.5, 1.5, 9.0);
    float blockerSum = 0.0;
    int blockers = 0;
    for (int i = 0; i < 6; ++i) {
        vec2 suv = clamp(uv + (rot * kPoisson16[i * 2]) * texel * searchTexels, vec2(0.002), vec2(0.998));
        float bz = LinearizePerspDepth(texture(u_SpotShadowMap, suv).r, zNear, zFar);
        if (bz < receiverZ - linBias) {
            blockerSum += bz;
            blockers++;
        }
    }

    if (blockers == 0) {
        float cz = LinearizePerspDepth(texture(u_SpotShadowMap, uv).r, zNear, zFar);
        if (cz >= receiverZ - linBias) return 1.0;
    }

    float filterTexels = 1.0;
    if (blockers > 0) {
        float avgBlockerZ = blockerSum / float(blockers);
        float penumbra = max(receiverZ - avgBlockerZ, 0.0) / max(avgBlockerZ, 0.08);
        filterTexels = clamp(penumbra * lightSize * 36.0 + 0.9, 0.9, 11.0);
    }

    float occ = 0.0;
    for (int i = 0; i < 12; ++i) {
        vec2 off = rot * kPoisson16[i];
        float tapBias = linBias * (1.0 + length(off) * filterTexels * 0.08);
        vec2 suv = clamp(uv + off * texel * filterTexels, vec2(0.002), vec2(0.998));
        float dz = LinearizePerspDepth(texture(u_SpotShadowMap, suv).r, zNear, zFar);
        occ += smoothstep(0.0, max(0.025 + receiverZ * 0.006, 0.02), (receiverZ - tapBias) - dz);
    }
    return 1.0 - (occ / 12.0);
}

// Vulkan 3072x2048 Point-Light Shadow Atlas (6 cubemap faces x 4 lights, 512x512/tile) with Linear-Depth PCSS
vec2 PointAtlasTileUV(vec2 tileUV, int face, int slot) {
    vec2 clamped = clamp(tileUV, vec2(0.004), vec2(0.996));
    return (vec2(float(face), float(slot)) + clamped) * vec2(1.0 / 6.0, 1.0 / 4.0);
}

float SamplePointShadowPCSS(int slot, float lightSize, vec3 worldPos, vec3 N, vec3 L) {
    if (slot < 0 || slot >= 4) return 1.0;
    float zFar = u_PointShadow.lightPosFar[slot].w;
    if (zFar <= 0.2) return 1.0;

    float slope = 1.0 - max(dot(N, L), 0.0);
    vec3 offsetPos = worldPos + N * (0.018 + 0.032 * slope);
    vec3 dir = offsetPos - u_PointShadow.lightPosFar[slot].xyz;
    vec3 ad = abs(dir);

    int face;
    if (ad.x >= ad.y && ad.x >= ad.z) {
        face = (dir.x >= 0.0) ? 0 : 1;
    } else if (ad.y >= ad.x && ad.y >= ad.z) {
        face = (dir.y >= 0.0) ? 2 : 3;
    } else {
        face = (dir.z >= 0.0) ? 4 : 5;
    }

    vec4 ls = u_PointShadow.faceVP[slot * 6 + face] * vec4(offsetPos, 1.0);
    if (ls.w <= 0.001) return 1.0;
    vec3 proj = ls.xyz / ls.w;
    vec2 tileUV = proj.xy * 0.5 + 0.5;
    if (proj.z <= 0.0 || proj.z >= 1.0 || tileUV.x <= 0.003 || tileUV.x >= 0.997 || tileUV.y <= 0.003 || tileUV.y >= 0.997) {
        return 1.0;
    }

    const float zNear = 0.15;
    float receiverZ = LinearizePerspDepth(proj.z, zNear, zFar);
    float linBias = max(0.024 + receiverZ * 0.0065, 0.018) * (0.65 + 1.45 * slope);
    vec2 tileTexel = vec2(1.0 / 512.0);

    vec2 ptIgnPx = gl_FragCoord.xy + u_Scene.jitter_Dof_Sss.xy * vec2(173.0, 293.0);
    float ign = fract(52.9829189 * fract(dot(ptIgnPx, vec2(0.06711056, 0.00583715)) + float(slot) * 0.27));
    float ang = ign * 6.2831853;
    mat2 rot = mat2(cos(ang), -sin(ang), sin(ang), cos(ang));

    float effSize = clamp(lightSize, 0.08, 0.45);
    float searchTexels = clamp(effSize * 28.0 * (receiverZ - zNear) / max(receiverZ, 0.25), 1.5, 9.5);
    float blockerSum = 0.0;
    int blockers = 0;
    for (int i = 0; i < 4; ++i) {
        vec2 suv = PointAtlasTileUV(tileUV + (rot * kPoisson16[i * 4]) * tileTexel * searchTexels, face, slot);
        float bz = LinearizePerspDepth(texture(u_PointShadowAtlas, suv).r, zNear, zFar);
        if (bz < receiverZ - linBias) {
            blockerSum += bz;
            blockers++;
        }
    }

    if (blockers == 0) {
        float cz = LinearizePerspDepth(texture(u_PointShadowAtlas, PointAtlasTileUV(tileUV, face, slot)).r, zNear, zFar);
        if (cz >= receiverZ - linBias) return 1.0;
    }

    float filterTexels = 0.95;
    if (blockers > 0) {
        float avgBlockerZ = blockerSum / float(blockers);
        float penumbra = max(receiverZ - avgBlockerZ, 0.0) / max(avgBlockerZ, 0.08);
        filterTexels = clamp(penumbra * effSize * 30.0 + 0.90, 0.90, 9.5);
    }

    float occ = 0.0;
    for (int i = 0; i < 8; ++i) {
        vec2 off = rot * kPoisson16[i * 2];
        float tapBias = linBias * (1.0 + length(off) * filterTexels * 0.085);
        vec2 suv = PointAtlasTileUV(tileUV + off * tileTexel * filterTexels, face, slot);
        float dz = LinearizePerspDepth(texture(u_PointShadowAtlas, suv).r, zNear, zFar);
        occ += smoothstep(0.0, max(0.028 + receiverZ * 0.007, 0.022), (receiverZ - tapBias) - dz);
    }
    return 1.0 - (occ / 8.0);
}

// Lagarde Box-Projected Parallax Local Reflection Probe + Seamless Sky Cubemap Handoff
vec3 BoxProjectReflection(vec3 worldPos, vec3 R, vec3 probePos, vec3 boxMin, vec3 boxMax) {
    vec3 safeR = mix(R, vec3(1e-4), lessThan(abs(R), vec3(1e-4)));
    vec3 invR = 1.0 / safeR;
    vec3 firstPlane = (boxMax - worldPos) * invR;
    vec3 secondPlane = (boxMin - worldPos) * invR;
    vec3 furthest = max(firstPlane, secondPlane);
    float dist = max(min(min(furthest.x, furthest.y), furthest.z), 0.05);
    vec3 hitPos = worldPos + R * dist;
    return normalize(hitPos - probePos);
}

vec3 SampleEnvironmentSpecular(vec3 worldPos, vec3 R, float roughness, float probeSkyVis) {
    float lod = clamp(roughness * 4.0, 0.0, 4.0);
    // Physically attenuate outdoor sky reflection inside roofed interiors
    vec3 skySpec = textureLod(u_EnvCubemap, R, lod).rgb * mix(0.08, 1.0, probeSkyVis);
    float localBlend = u_PointShadow.localProbePos_Blend.w;
    if (localBlend > 0.001) {
        vec3 pPos = u_PointShadow.localProbePos_Blend.xyz;
        vec3 bMin = u_PointShadow.localProbeBoxMin_Pad.xyz;
        vec3 bMax = u_PointShadow.localProbeBoxMax_Pad.xyz;
        vec3 extent = max((bMax - bMin) * 0.5, vec3(0.5));
        vec3 center = (bMin + bMax) * 0.5;
        vec3 normD = abs(worldPos - center) / extent;
        float maxAxis = max(normD.x, max(normD.y, normD.z));
        float boxWeight = (1.0 - smoothstep(0.75, 1.08, maxAxis)) * localBlend;
        if (boxWeight > 0.001) {
            vec3 boxR = BoxProjectReflection(worldPos, R, pPos, bMin, bMax);
            vec3 localSpec = textureLod(u_LocalEnvCubemap, boxR, lod).rgb;
            return mix(skySpec, localSpec, boxWeight);
        }
    }
    return skySpec;
}

vec2 ComputeVelocity(vec4 currClipUnjit, vec4 prevClipUnjit) {
    vec2 currNdc = currClipUnjit.xy / max(abs(currClipUnjit.w), 0.0001);
    vec2 prevNdc = prevClipUnjit.xy / max(abs(prevClipUnjit.w), 0.0001);
    // Negative viewport Y in rasterization flips NDC.y relative to UV.y:
    // uv = (ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5)
    vec2 currUV = vec2(currNdc.x * 0.5 + 0.5, 0.5 - currNdc.y * 0.5);
    vec2 prevUV = vec2(prevNdc.x * 0.5 + 0.5, 0.5 - prevNdc.y * 0.5);
    return clamp(currUV - prevUV, vec2(-0.5), vec2(0.5));
}

vec3 ApplyAtmosphericFogVis(vec3 color, vec3 worldPos, float skyVis) {
    vec3 toFrag = worldPos - u_Scene.cameraPos_Time.xyz;
    float dist = length(toFrag);
    // Start outdoor atmospheric haze past 3.5m and attenuate indoors so rooms stay crisp & dark
    float fogDist = max(dist - 3.5, 0.0);
    float density = max(u_Scene.skyZenith_FogDensity.w, 0.0) * mix(0.14, 1.0, clamp(skyVis, 0.0, 1.0));
    float heightFalloff = max(u_Scene.skyHorizon_FogFalloff.w, 0.01);
    float baseH = u_Scene.fogColor_BaseHeight.w;
    float hFactor = exp(-max(worldPos.y - baseH, 0.0) * heightFalloff * 0.22);
    float fogFactor = 1.0 - exp(-fogDist * 0.0082 * density * mix(0.45, 1.35, hFactor));
    fogFactor = clamp(fogFactor, 0.0, 0.86);
    vec3 sunDir = normalize(u_Scene.sunDir_Intensity.xyz);
    vec3 rayDir = (dist > 0.001) ? (toFrag / dist) : vec3(0.0, 0.0, 1.0);
    float mie = pow(max(dot(rayDir, sunDir), 0.0), 6.0);
    vec3 fogCol = u_Scene.fogColor_BaseHeight.rgb + u_Scene.sunColor_Tod.rgb * (0.22 * mie * max(sunDir.y + 0.15, 0.0));
    return mix(color, fogCol, fogFactor);
}

vec3 ApplyAtmosphericFog(vec3 color, vec3 worldPos) {
    return ApplyAtmosphericFogVis(color, worldPos, 1.0);
}

bool SampleLightProbeGI(vec3 worldPos, out vec3 probeBounce, out float skyVis) {
    float intensity = u_Scene.lightProbeMin_Intensity.w;
    if (intensity <= 0.001) {
        probeBounce = vec3(0.0);
        skyVis = 1.0;
        return false;
    }
    vec3 bMin = u_Scene.lightProbeMin_Intensity.xyz;
    vec3 bMax = u_Scene.lightProbeMax_Pad.xyz;
    vec3 uvw = (worldPos - bMin) / max(bMax - bMin, vec3(0.001));
    vec3 edgeDist = min(uvw, vec3(1.0) - uvw);
    float inside = smoothstep(0.0, 0.06, min(edgeDist.x, min(edgeDist.y, edgeDist.z)));
    vec4 s4 = texture(u_LightProbeVolume, clamp(uvw, vec3(0.005), vec3(0.995)));
    probeBounce = max(s4.rgb, vec3(0.0)) * intensity * inside;
    skyVis = mix(1.0, clamp(s4.a, 0.02, 1.0), inside);
    return inside > 0.001;
}
"""

IBL_COMMON_ENV = r"""
float IblHash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float IblHash31(vec3 p) {
    p = fract(p * vec3(443.897, 441.423, 437.195));
    p += dot(p, p.yzx + 19.19);
    return fract((p.x + p.y) * p.z);
}

vec3 IblHash33(vec3 p) {
    p = fract(p * vec3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.xxy + p.yxx) * p.zyx);
}

// Quintic-interpolated 3D value noise (C2-smooth, eliminates derivative banding in clouds)
float IblNoise3D(vec3 p) {
    vec3 i = floor(p);
    vec3 f = fract(p);
    vec3 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    float n000 = IblHash31(i + vec3(0.0, 0.0, 0.0));
    float n100 = IblHash31(i + vec3(1.0, 0.0, 0.0));
    float n010 = IblHash31(i + vec3(0.0, 1.0, 0.0));
    float n110 = IblHash31(i + vec3(1.0, 1.0, 0.0));
    float n001 = IblHash31(i + vec3(0.0, 0.0, 1.0));
    float n101 = IblHash31(i + vec3(1.0, 0.0, 1.0));
    float n011 = IblHash31(i + vec3(0.0, 1.0, 1.0));
    float n111 = IblHash31(i + vec3(1.0, 1.0, 1.0));
    float nx00 = mix(n000, n100, u.x);
    float nx10 = mix(n010, n110, u.x);
    float nx01 = mix(n001, n101, u.x);
    float nx11 = mix(n011, n111, u.x);
    return mix(mix(nx00, nx10, u.y), mix(nx01, nx11, u.y), u.z);
}

// Fast 2x2x2-lattice 3D Inverted Worley Cellular Noise (billowy cumulus cauliflower domes)
float IblWorley3D(vec3 p) {
    vec3 base = floor(p - 0.5);
    float minD2 = 1.5;
    for (int z = 0; z <= 1; ++z) {
        for (int y = 0; y <= 1; ++y) {
            for (int x = 0; x <= 1; ++x) {
                vec3 cell = base + vec3(float(x), float(y), float(z));
                vec3 feature = cell + 0.16 + 0.68 * IblHash33(cell);
                vec3 d = feature - p;
                minD2 = min(minD2, dot(d, d));
            }
        }
    }
    return clamp(1.0 - sqrt(minD2), 0.0, 1.0);
}

float IblRemap(float v, float lo, float hi, float nLo, float nHi) {
    return nLo + (clamp((v - lo) / max(hi - lo, 0.0001), 0.0, 1.0)) * (nHi - nLo);
}

// Worley-Perlin Cloud Base Shape (sculpted sunlit cumulus puffs with vivid sky gaps)
float IblCloudBase3D(vec3 p, float heightFrac) {
    float perlin = IblNoise3D(p) * 0.58 + IblNoise3D(p * 2.09 + vec3(11.3, 5.7, 17.9)) * 0.28 +
                   IblNoise3D(p * 4.21 + vec3(23.1, 13.4, 7.1)) * 0.14;
    float worley0 = IblWorley3D(p * 1.55);
    float worley1 = IblWorley3D(p * 3.25 + vec3(4.2, 9.8, 1.7));
    float worleyFbm = worley0 * 0.68 + worley1 * 0.32;
    float baseShape = perlin * 0.56 + worleyFbm * 0.44;

    // Cumulus vertical profile: crisp condensation flat base, rounded cauliflower towers
    float heightShape = smoothstep(0.0, 0.14, heightFrac) * smoothstep(1.0, 0.46, heightFrac);
    float anvilTaper = mix(1.0, 0.74, smoothstep(0.40, 0.95, heightFrac));
    float coverage = mix(0.55, 0.63, clamp(u_Scene.skyZenith_FogDensity.w * 0.45, 0.0, 1.0));
    float shaped = IblRemap(baseShape * anvilTaper, coverage, 0.92, 0.0, 1.0) * heightShape;
    return max(shaped, 0.0);
}

// Full Worley-Perlin Cloud Density with High-Frequency Cellular Edge Erosion
float IblCloudDensity3D(vec3 p, float heightFrac, bool useDetail) {
    float base = IblCloudBase3D(p, heightFrac);
    if (base <= 0.004 || !useDetail) return base * 2.65;
    float detailWorley = IblWorley3D(p * 6.8 + vec3(0.0, heightFrac * 1.5, 0.0));
    float detailNoise = IblNoise3D(p * 12.2);
    float erode = mix(detailWorley, detailNoise, 0.28);
    // Crisp cellular billowing edges while keeping luminous dense cores
    float erodeAmt = mix(0.28, 0.52, heightFrac) * (1.0 - base * 0.48);
    float d = IblRemap(base, erode * erodeAmt, 1.0, 0.0, 1.0);
    return max(d, 0.0) * 2.85;
}

float IblPhaseHG(float cosTheta, float g) {
    float g2 = g * g;
    return (1.0 - g2) / (4.0 * 3.14159265 * pow(max(1.0 + g2 - 2.0 * g * cosTheta, 0.02), 1.5));
}

vec3 EvalPhysicalAtmosphere(vec3 dir, vec3 sunDir, vec3 sunCol, vec3 zenith, vec3 horizon, float dayAmount) {
    float viewY = max(dir.y, 0.0);
    float cosTheta = dot(dir, sunDir);

    // Analytic Rayleigh + Mie atmospheric optical depth (Kasten-like airmass)
    float viewAirmass = 1.0 / (viewY + 0.085);
    float sunAirmass = 1.0 / (max(sunDir.y, 0.0) + 0.12);
    vec3 betaR = vec3(0.0058, 0.0135, 0.0331) * 18.0;
    vec3 betaM = vec3(0.0042) * 12.0;

    vec3 transView = exp(-(betaR + betaM) * min(viewAirmass, 10.0) * 0.18);
    vec3 transSun  = exp(-(betaR + betaM) * min(sunAirmass, 8.0) * 0.22);

    float phaseR = 0.75 * (1.0 + cosTheta * cosTheta);
    float phaseM = IblPhaseHG(cosTheta, 0.76);

    vec3 rayleighScatter = betaR * phaseR * (vec3(1.0) - transView) * (0.28 + 0.72 * transSun);
    vec3 mieScatter = betaM * phaseM * (vec3(1.0) - transView) * transSun * 1.45;
    vec3 physSky = (rayleighScatter * 1.85 + mieScatter * 1.35) * sunCol * dayAmount;

    // Sunset/sunrise horizon ozone & amber scatter band
    float sunsetFactor = clamp(1.0 - abs(sunDir.y - 0.06) * 4.5, 0.0, 1.0) * clamp(sunDir.y + 0.22, 0.0, 1.0);
    float horizBand = exp(-viewY * 7.0);
    physSky += vec3(1.15, 0.42, 0.14) * sunsetFactor * horizBand * (0.35 + 0.65 * max(cosTheta, 0.0));

    // Blend smoothly with artist-configured scene zenith/horizon so overcast/night/anime moods stay faithful
    float upT = pow(clamp(viewY, 0.0, 1.0), 0.52);
    vec3 artistSky = mix(horizon, zenith, upT);
    float physWeight = clamp(dayAmount * 0.52, 0.0, 0.52);
    vec3 sky = mix(artistSky, max(artistSky * 0.48 + physSky, vec3(0.0)), physWeight);

    // Solar aureole + crisp solar disc
    float sunCos = max(cosTheta, 0.0);
    sky += sunCol * (pow(sunCos, 8.0) * 0.32 + pow(sunCos, 64.0) * 0.85) * dayAmount * transSun;
    float disc = smoothstep(0.99935, 0.99985, sunCos);
    sky += sunCol * disc * 9.5 * clamp(sunDir.y * 4.0 + 0.45, 0.0, 1.0);
    return sky;
}

vec3 EvalProceduralSkySteps(vec3 dir, float time, int cloudSteps, bool twinkleStars, float rayJitter) {
    vec3 zenith = u_Scene.skyZenith_FogDensity.rgb;
    vec3 horizon = u_Scene.skyHorizon_FogFalloff.rgb;
    vec3 nadir = horizon * 0.24 + vec3(0.02, 0.025, 0.035);
    vec3 sunDir = normalize(u_Scene.sunDir_Intensity.xyz);
    vec3 sunCol = u_Scene.sunColor_Tod.rgb * max(u_Scene.sunDir_Intensity.w, 0.4);
    float dayAmount = clamp(sunDir.y * 2.2 + 0.35, 0.0, 1.0);

    vec3 sky = EvalPhysicalAtmosphere(dir, sunDir, sunCol, zenith, horizon, dayAmount);

    // High-altitude wispy Cirrus layer (~7.5km) for atmospheric sky depth
    if (dir.y > 0.03 && cloudSteps >= 8) {
        vec2 cirrusUV = (dir.xz / max(dir.y + 0.08, 0.08)) * 1.15 + vec2(time * 0.0045, time * 0.0018);
        vec2 warp = vec2(IblNoise3D(vec3(cirrusUV * 1.8, 1.2)), IblNoise3D(vec3(cirrusUV * 1.8 + 4.3, 2.7))) - 0.5;
        vec2 stretched = (cirrusUV + warp * 0.55) * vec2(0.85, 2.6);
        float cVal = IblNoise3D(vec3(stretched, 3.1)) * 0.65 + IblNoise3D(vec3(stretched * 2.3 + 5.1, 6.4)) * 0.35;
        float cirrusMask = smoothstep(0.57, 0.86, cVal) * smoothstep(0.03, 0.22, dir.y) * 0.28;
        vec3 cirrusCol = mix(horizon * 0.85 + vec3(0.18), sunCol * 0.95 + vec3(0.35), 0.55) * mix(0.16, 1.0, dayAmount);
        sky = mix(sky, cirrusCol, cirrusMask);
    }

    // Curved-Earth 3D Worley-Perlin Volumetric Cumulus Layer (altitude 1.4km..3.5km)
    if (dir.y > 0.025 && cloudSteps > 0) {
        const float R_EARTH = 6360000.0;
        const float H_BOT = 1400.0;
        const float H_TOP = 3500.0;
        float r0 = R_EARTH;
        float rBot = R_EARTH + H_BOT;
        float rTop = R_EARTH + H_TOP;
        float dy = max(dir.y, 0.025);
        float tBot = sqrt(max(r0 * r0 * dy * dy + (rBot * rBot - r0 * r0), 0.0)) - r0 * dy;
        float tTop = sqrt(max(r0 * r0 * dy * dy + (rTop * rTop - r0 * r0), 0.0)) - r0 * dy;
        float marchSpan = min(tTop - tBot, 16000.0);
        float stepLen = marchSpan / float(cloudSteps);

        vec3 windOff = vec3(time * 24.0, 0.0, time * 11.0);
        float cosTheta = dot(dir, sunDir);
        // Dual-lobe Henyey-Greenstein phase: luminous silver-lining forward scatter + soft back-scatter
        float phaseCloud = mix(IblPhaseHG(cosTheta, 0.74), IblPhaseHG(cosTheta, -0.24), 0.30);
        vec3 cloudSunLight = sunCol * (1.35 + 2.45 * phaseCloud) * mix(0.16, 1.15, dayAmount);
        vec3 cloudAmbTop = mix(zenith * 0.78 + vec3(0.26), vec3(0.66, 0.76, 0.92), dayAmount * 0.50) * mix(0.14, 0.96, dayAmount);
        vec3 cloudAmbBot = mix(zenith * 0.28 + vec3(0.05, 0.07, 0.11), horizon * 0.46, dayAmount) * mix(0.14, 0.58, dayAmount);

        bool useDetail = (cloudSteps >= 12);
        int sunSteps = (cloudSteps >= 12) ? 3 : 1;
        float transmittance = 1.0;
        vec3 scattered = vec3(0.0);
        for (int i = 0; i < cloudSteps; ++i) {
            float t = tBot + (float(i) + rayJitter) * stepLen;
            vec3 p = dir * t;
            float alt = length(vec3(p.x, p.y + R_EARTH, p.z)) - R_EARTH;
            float hFrac = clamp((alt - H_BOT) / (H_TOP - H_BOT), 0.0, 1.0);
            vec3 sampleP = (p + windOff) * 0.00044;
            float dens = IblCloudDensity3D(sampleP, hFrac, useDetail);
            if (dens > 0.003) {
                // Multi-step sun cone self-shadow + dual-octave multiple scattering + Beer-Powder edge glow
                float sunTau = 0.0;
                const float kSunDists[3] = float[](150.0, 440.0, 980.0);
                const float kSunWeights[3] = float[](0.34, 0.44, 0.52);
                for (int s = 0; s < sunSteps; ++s) {
                    vec3 sp = p + sunDir * kSunDists[s];
                    float sAlt = length(vec3(sp.x, sp.y + R_EARTH, sp.z)) - R_EARTH;
                    float sH = clamp((sAlt - H_BOT) / (H_TOP - H_BOT), 0.0, 1.0);
                    sunTau += IblCloudBase3D((sp + windOff) * 0.00044, sH) * kSunWeights[s];
                }
                float beerDirect = exp(-sunTau * 3.3);
                float multiScatter = exp(-sunTau * 0.62) * 0.36;
                float powder = 1.0 - exp(-dens * 2.9);
                float directEnergy = max(beerDirect * (0.45 + 0.55 * powder), multiScatter * (0.32 + 0.68 * hFrac));

                // Vertical ambient gradient: cool-shadowed undersides vs sunlit sky-lit crowns
                vec3 amb = mix(cloudAmbBot, cloudAmbTop, pow(hFrac, 0.68));
                vec3 lum = amb * (0.50 + 0.50 * exp(-dens * 0.72)) + cloudSunLight * directEnergy;
                float sigmaT = dens * stepLen * 0.00155;
                float stepTrans = exp(-sigmaT);
                scattered += transmittance * lum * (1.0 - stepTrans);
                transmittance *= stepTrans;
                if (transmittance < 0.03) break;
            }
        }
        // Aerial perspective distance blend so horizon clouds melt naturally into atmospheric mist
        float aerialVis = exp(-tBot * 0.000038);
        float horizFade = smoothstep(0.025, 0.14, dir.y) * mix(0.28, 1.0, aerialVis);
        vec3 cloudFinal = sky * transmittance + scattered;
        sky = mix(sky, cloudFinal, horizFade);
    }

    // Night moon disc + starfield
    float nightMask = clamp(1.0 - dayAmount * 1.4, 0.0, 1.0);
    if (nightMask > 0.01 && dir.y > 0.02) {
        vec3 moonDir = normalize(vec3(-sunDir.x, max(-sunDir.y, 0.28), -sunDir.z));
        float moonCos = max(dot(dir, moonDir), 0.0);
        float moonHalo = pow(moonCos, 36.0) * 0.28 * nightMask;
        float moonDisc = smoothstep(0.9992, 0.99965, moonCos) * 2.4 * nightMask;
        sky += vec3(0.72, 0.82, 0.98) * (moonHalo + moonDisc);

        vec2 starCell = floor(dir.xz / max(dir.y + 0.35, 0.35) * 140.0);
        float h = IblHash21(starCell);
        if (h > 0.992) {
            float twinkle = twinkleStars ? (0.65 + 0.35 * sin(time * 2.5 + h * 120.0)) : 0.85;
            sky += vec3(0.85, 0.92, 1.0) * twinkle * nightMask * smoothstep(0.02, 0.3, dir.y) * 1.5;
        }
    }

    if (dir.y < 0.04) {
        vec3 groundTint = mix(horizon * 0.48, nadir + u_Scene.ambientColor_Sky.rgb * 0.22, pow(clamp((0.04 - dir.y) * 1.85, 0.0, 1.0), 0.72));
        float gBlend = smoothstep(0.04, -0.10, dir.y);
        sky = mix(sky, groundTint, gBlend);
    }
    return sky;
}

vec3 EvalProceduralSkySteps(vec3 dir, float time, int cloudSteps, bool twinkleStars) {
    return EvalProceduralSkySteps(dir, time, cloudSteps, twinkleStars, 0.5);
}

vec3 EvalProceduralSky(vec3 dir, float time) {
    return EvalProceduralSkySteps(dir, time, 8, false, 0.5);
}
"""

SHADERS = {}

# ==============================================================================
# SHADOW PASS SHADERS (3-Cascade CSM + Spot Light via extraVec.w index)
# ==============================================================================
SHADERS["ShadowStatic_VS"] = ("vert", COMMON_HEADER + r"""
layout(location = 0) in vec3 a_Pos;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_UV;
layout(location = 3) in vec4 a_Color;
layout(location = 4) in vec4 a_Tangent;

layout(location = 0) out vec2 v_UV;

void main() {
    v_UV = a_UV * max(u_Obj.pbrParams.w, 0.001);
    vec4 wp = u_Obj.model * vec4(a_Pos, 1.0);
    int idx = int(u_Obj.extraVec.w + 0.5);
    mat4 lv;
    if (idx >= 4) {
        lv = u_PointShadow.faceVP[clamp(idx - 4, 0, 23)];
    } else if (idx == 3) {
        lv = u_Scene.spotLightViewProj;
    } else {
        lv = u_Scene.lightViewProjCascades[clamp(idx, 0, 2)];
    }
    gl_Position = lv * wp;
}
""")

SHADERS["ShadowSkinned_VS"] = ("vert", COMMON_HEADER + r"""
layout(location = 0) in vec3 a_Pos;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_UV;
layout(location = 3) in vec4 a_Color;
layout(location = 4) in vec4 a_Tangent;
layout(location = 5) in uvec4 a_Joints;
layout(location = 6) in vec4 a_Weights;

layout(location = 0) out vec2 v_UV;

void main() {
    v_UV = a_UV * max(u_Obj.pbrParams.w, 0.001);
    float wSum = a_Weights.x + a_Weights.y + a_Weights.z + a_Weights.w;
    vec4 localPos = vec4(a_Pos, 1.0);
    if (wSum > 0.0001) {
        mat4 skinMat =
            a_Weights.x * u_Bones.bones[min(a_Joints.x, 255u)] +
            a_Weights.y * u_Bones.bones[min(a_Joints.y, 255u)] +
            a_Weights.z * u_Bones.bones[min(a_Joints.z, 255u)] +
            a_Weights.w * u_Bones.bones[min(a_Joints.w, 255u)];
        localPos = skinMat * localPos;
    }
    vec4 wp = u_Obj.model * localPos;
    int idx = int(u_Obj.extraVec.w + 0.5);
    mat4 lv;
    if (idx >= 4) {
        lv = u_PointShadow.faceVP[clamp(idx - 4, 0, 23)];
    } else if (idx == 3) {
        lv = u_Scene.spotLightViewProj;
    } else {
        lv = u_Scene.lightViewProjCascades[clamp(idx, 0, 2)];
    }
    gl_Position = lv * wp;
}
""")

SHADERS["Shadow_FS"] = ("frag", COMMON_HEADER + r"""
layout(location = 0) in vec2 v_UV;

void main() {
    if (u_Obj.flags.y > 0.5) {
        float a = texture(u_AlbedoTex, v_UV).a;
        if (a < 0.45) discard;
    }
}
""")

# ==============================================================================
# REAL-TIME IBL CUBEMAP CAPTURE & GGX PREFILTER SHADERS
# ==============================================================================
SHADERS["IblCapture_FS"] = ("frag", r"""#version 450
struct PointLight { vec4 a,b,c,d; };
layout(std140, set = 0, binding = 0) uniform SceneUBO {
    mat4 view;
    mat4 proj;
    mat4 viewProj;
    mat4 invViewProj;
    mat4 prevViewProj;
    mat4 currViewProjUnjittered;
    mat4 lightViewProjCascades[3];
    mat4 spotLightViewProj;
    vec4 cameraPos_Time;
    vec4 sunDir_Intensity;
    vec4 sunColor_Tod;
    vec4 ambientColor_Sky;
    vec4 skyZenith_FogDensity;
    vec4 skyHorizon_FogFalloff;
    vec4 fogColor_BaseHeight;
    vec4 playerPos_Lumen;
    vec4 shadowParams;
    vec4 waterShallow_Time;
    vec4 waterDeep_Extra;
    vec4 cascadeSplits_SpotIdx;
    vec4 jitter_Dof_Sss;
    vec4 terrainLayerTints[4];
    vec4 lightProbeMin_Intensity;
    vec4 lightProbeMax_Pad;
    PointLight lights[8];
} u_Scene;

layout(set = 0, binding = 1) uniform samplerCube u_BaseCube;

layout(push_constant) uniform IblPush {
    vec4 faceAndRoughness; // x = face (0..5), y = roughness, z = exposure
} u_Ibl;

layout(location = 0) in vec2 v_UV;
layout(location = 0) out vec4 o_Color;
""" + IBL_COMMON_ENV + r"""
vec3 FaceUVToDir(int face, vec2 uv01) {
    vec2 st = uv01 * 2.0 - 1.0;
    // Match Vulkan cubemap face orientation (Y down in face UV space)
    if (face == 0) return normalize(vec3( 1.0, -st.y, -st.x));
    if (face == 1) return normalize(vec3(-1.0, -st.y,  st.x));
    if (face == 2) return normalize(vec3( st.x,  1.0,  st.y));
    if (face == 3) return normalize(vec3( st.x, -1.0, -st.y));
    if (face == 4) return normalize(vec3( st.x, -st.y,  1.0));
    return normalize(vec3(-st.x, -st.y, -1.0));
}

void main() {
    int face = clamp(int(u_Ibl.faceAndRoughness.x + 0.5), 0, 5);
    vec3 dir = FaceUVToDir(face, v_UV);
    o_Color = vec4(EvalProceduralSky(dir, 0.0), 1.0);
}
""")

SHADERS["IblPrefilter_FS"] = ("frag", r"""#version 450
layout(set = 0, binding = 1) uniform samplerCube u_BaseCube;

layout(push_constant) uniform IblPush {
    vec4 faceAndRoughness; // x = face (0..5), y = roughness (0..1)
} u_Ibl;

layout(location = 0) in vec2 v_UV;
layout(location = 0) out vec4 o_Color;

const float PI = 3.14159265359;

vec3 FaceUVToDir(int face, vec2 uv01) {
    vec2 st = uv01 * 2.0 - 1.0;
    if (face == 0) return normalize(vec3( 1.0, -st.y, -st.x));
    if (face == 1) return normalize(vec3(-1.0, -st.y,  st.x));
    if (face == 2) return normalize(vec3( st.x,  1.0,  st.y));
    if (face == 3) return normalize(vec3( st.x, -1.0, -st.y));
    if (face == 4) return normalize(vec3( st.x, -st.y,  1.0));
    return normalize(vec3(-st.x, -st.y, -1.0));
}

float RadicalInverse_VdC(uint bits) {
    bits = (bits << 16u) | (bits >> 16u);
    bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);
    bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);
    bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);
    bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);
    return float(bits) * 2.3283064365386963e-10;
}

vec2 Hammersley(uint i, uint N) {
    return vec2(float(i) / float(N), RadicalInverse_VdC(i));
}

vec3 ImportanceSampleGGX(vec2 Xi, vec3 N, float roughness) {
    float a = roughness * roughness;
    float phi = 2.0 * PI * Xi.x;
    float cosTheta = sqrt((1.0 - Xi.y) / max(1.0 + (a * a - 1.0) * Xi.y, 0.0001));
    float sinTheta = sqrt(max(1.0 - cosTheta * cosTheta, 0.0));
    vec3 H = vec3(cos(phi) * sinTheta, sin(phi) * sinTheta, cosTheta);
    vec3 up = abs(N.z) < 0.999 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
    vec3 tangent = normalize(cross(up, N));
    vec3 bitangent = cross(N, tangent);
    return normalize(tangent * H.x + bitangent * H.y + N * H.z);
}

void main() {
    int face = clamp(int(u_Ibl.faceAndRoughness.x + 0.5), 0, 5);
    float roughness = clamp(u_Ibl.faceAndRoughness.y, 0.04, 1.0);
    vec3 N = FaceUVToDir(face, v_UV);
    vec3 V = N;

    const uint SAMPLE_COUNT = 32u;
    vec3 prefiltered = vec3(0.0);
    float totalWeight = 0.0;
    for (uint i = 0u; i < SAMPLE_COUNT; ++i) {
        vec2 Xi = Hammersley(i, SAMPLE_COUNT);
        vec3 H = ImportanceSampleGGX(Xi, N, roughness);
        vec3 L = normalize(2.0 * dot(V, H) * H - V);
        float NdotL = max(dot(N, L), 0.0);
        if (NdotL > 0.0) {
            vec3 c = min(texture(u_BaseCube, L).rgb, vec3(12.0));
            prefiltered += c * NdotL;
            totalWeight += NdotL;
        }
    }
    o_Color = vec4(prefiltered / max(totalWeight, 0.001), 1.0);
}
""")

# ==============================================================================
# SKYBOX SHADERS (HDR + NormalRough + Velocity MRT)
# ==============================================================================
SHADERS["Skybox_VS"] = ("vert", COMMON_HEADER + r"""
layout(location = 0) out vec2 v_Ndc;

void main() {
    vec2 verts[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));
    v_Ndc = verts[gl_VertexIndex % 3];
    gl_Position = vec4(v_Ndc, 0.999999, 1.0);
}
""")

SHADERS["Skybox_FS"] = ("frag", COMMON_HEADER + TONEMAP_LIB + IBL_COMMON_ENV + r"""
layout(location = 0) in vec2 v_Ndc;
layout(location = 0) out vec4 o_Color;
layout(location = 1) out vec4 o_NormalRough;
layout(location = 2) out vec2 o_Velocity;

void main() {
    vec4 worldFar = u_Scene.invViewProj * vec4(v_Ndc, 1.0, 1.0);
    vec3 dir = normalize(worldFar.xyz / max(abs(worldFar.w), 0.0001) - u_Scene.cameraPos_Time.xyz);
    float time = u_Scene.cameraPos_Time.w;
    vec2 cloudJitterPx = gl_FragCoord.xy + u_Scene.jitter_Dof_Sss.xy * vec2(173.0, 293.0);
    float ign = fract(52.9829189 * fract(dot(cloudJitterPx, vec2(0.06711056, 0.00583715))));
    vec3 sky = EvalProceduralSkySteps(dir, time, 28, true, ign);

    vec3 skyFarPt = u_Scene.cameraPos_Time.xyz + dir * 320.0;
    vec4 currUnjit = u_Scene.currViewProjUnjittered * vec4(skyFarPt, 1.0);
    vec4 prevUnjit = u_Scene.prevViewProj * vec4(skyFarPt, 1.0);

    o_Color = vec4(EncodeDisplay(sky), 1.0);
    o_NormalRough = vec4(0.5, 0.5, 0.5, 1.0);
    o_Velocity = ComputeVelocity(currUnjit, prevUnjit);
}
""")

# ==============================================================================
# PBR STATIC / SKINNED / TERRAIN SHADERS (Explicit Tangents + IBL + CSM + SSS + Velocity)
# ==============================================================================
SHADERS["PbrStatic_VS"] = ("vert", COMMON_HEADER + r"""
layout(location = 0) in vec3 a_Pos;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_UV;
layout(location = 3) in vec4 a_Color;
layout(location = 4) in vec4 a_Tangent;

layout(location = 0) out vec3 v_WorldPos;
layout(location = 1) out vec3 v_Normal;
layout(location = 2) out vec2 v_UV;
layout(location = 3) out vec4 v_Color;
layout(location = 4) out vec4 v_Tangent;
layout(location = 5) out vec4 v_CurrClip;
layout(location = 6) out vec4 v_PrevClip;

void main() {
    vec4 wp = u_Obj.model * vec4(a_Pos, 1.0);
    v_WorldPos = wp.xyz;
    mat3 normalMat = transpose(inverse(mat3(u_Obj.model)));
    v_Normal = normalize(normalMat * a_Normal);
    vec3 worldTan = (dot(a_Tangent.xyz, a_Tangent.xyz) > 0.001)
        ? normalize(mat3(u_Obj.model) * a_Tangent.xyz)
        : vec3(0.0);
    v_Tangent = vec4(worldTan, a_Tangent.w);
    v_UV = a_UV * max(u_Obj.pbrParams.w, 0.001);
    v_Color = a_Color;

    int extraIdx = clamp(int(u_Obj.extraVec.y + 0.5), 0, 4095);
    vec4 prevWp = u_ObjExtra.prevModels[extraIdx] * vec4(a_Pos, 1.0);
    v_CurrClip = u_Scene.currViewProjUnjittered * wp;
    v_PrevClip = u_Scene.prevViewProj * prevWp;
    gl_Position = u_Scene.viewProj * wp;
}
""")

SHADERS["PbrSkinned_VS"] = ("vert", COMMON_HEADER + r"""
layout(location = 0) in vec3 a_Pos;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_UV;
layout(location = 3) in vec4 a_Color;
layout(location = 4) in vec4 a_Tangent;
layout(location = 5) in uvec4 a_Joints;
layout(location = 6) in vec4 a_Weights;

layout(location = 0) out vec3 v_WorldPos;
layout(location = 1) out vec3 v_Normal;
layout(location = 2) out vec2 v_UV;
layout(location = 3) out vec4 v_Color;
layout(location = 4) out vec4 v_Tangent;
layout(location = 5) out vec4 v_CurrClip;
layout(location = 6) out vec4 v_PrevClip;

void main() {
    float wSum = a_Weights.x + a_Weights.y + a_Weights.z + a_Weights.w;
    vec4 localPos = vec4(a_Pos, 1.0);
    vec4 prevLocalPos = localPos;
    vec3 localN = a_Normal;
    vec3 localT = a_Tangent.xyz;
    if (wSum > 0.0001) {
        mat4 skinMat =
            a_Weights.x * u_Bones.bones[min(a_Joints.x, 255u)] +
            a_Weights.y * u_Bones.bones[min(a_Joints.y, 255u)] +
            a_Weights.z * u_Bones.bones[min(a_Joints.z, 255u)] +
            a_Weights.w * u_Bones.bones[min(a_Joints.w, 255u)];
        mat4 prevSkinMat =
            a_Weights.x * u_PrevBones.prevBones[min(a_Joints.x, 255u)] +
            a_Weights.y * u_PrevBones.prevBones[min(a_Joints.y, 255u)] +
            a_Weights.z * u_PrevBones.prevBones[min(a_Joints.z, 255u)] +
            a_Weights.w * u_PrevBones.prevBones[min(a_Joints.w, 255u)];
        localPos = skinMat * localPos;
        prevLocalPos = prevSkinMat * vec4(a_Pos, 1.0);
        mat3 skinRot = mat3(skinMat);
        localN = normalize(skinRot * a_Normal);
        if (dot(localT, localT) > 0.001) localT = normalize(skinRot * localT);
    }
    vec4 wp = u_Obj.model * localPos;
    v_WorldPos = wp.xyz;
    mat3 normalMat = transpose(inverse(mat3(u_Obj.model)));
    v_Normal = normalize(normalMat * localN);
    vec3 worldTan = (dot(localT, localT) > 0.001)
        ? normalize(mat3(u_Obj.model) * localT)
        : vec3(0.0);
    v_Tangent = vec4(worldTan, a_Tangent.w);
    v_UV = a_UV * max(u_Obj.pbrParams.w, 0.001);
    v_Color = a_Color;

    int extraIdx = clamp(int(u_Obj.extraVec.y + 0.5), 0, 4095);
    vec4 prevWp = u_ObjExtra.prevModels[extraIdx] * prevLocalPos;
    v_CurrClip = u_Scene.currViewProjUnjittered * wp;
    v_PrevClip = u_Scene.prevViewProj * prevWp;
    gl_Position = u_Scene.viewProj * wp;
}
""")

PBR_LIGHTING_CORE = r"""
float Hash31(vec2 p) {
    p = fract(p * vec2(234.34, 435.345));
    p += dot(p, p + 34.23);
    return fract(p.x * p.y);
}

float ValueNoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(Hash31(i), Hash31(i + vec2(1.0, 0.0)), u.x),
               mix(Hash31(i + vec2(0.0, 1.0)), Hash31(i + vec2(1.0, 1.0)), u.x), u.y);
}

vec3 PerturbNormalWithTangent(vec3 N, vec3 wp, vec2 uv, vec4 vertTangent, vec3 mapN) {
    if (dot(vertTangent.xyz, vertTangent.xyz) > 0.1) {
        vec3 T = normalize(vertTangent.xyz - N * dot(N, vertTangent.xyz));
        float handed = (vertTangent.w < 0.0) ? -1.0 : 1.0;
        vec3 B = cross(N, T) * handed;
        return normalize(mat3(T, B, N) * mapN);
    }
    vec3 dp1 = dFdx(wp);
    vec3 dp2 = dFdy(wp);
    vec2 duv1 = dFdx(uv);
    vec2 duv2 = dFdy(uv);
    vec3 dp2perp = cross(dp2, N);
    vec3 dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float invmax = inversesqrt(max(dot(T, T), dot(B, B)) + 1e-8);
    return normalize(mat3(T * invmax, B * invmax, N) * mapN);
}

float DistributionGGX(vec3 N, vec3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float denom = (NdotH * NdotH * (a2 - 1.0) + 1.0);
    return a2 / max(PI * denom * denom, 0.0001);
}

float GeometrySchlickGGX(float NdotV, float roughness) {
    float r = (roughness + 1.0);
    float k = (r * r) / 8.0;
    return NdotV / max(NdotV * (1.0 - k) + k, 0.0001);
}

float GeometrySmith(vec3 N, vec3 V, vec3 L, float roughness) {
    return GeometrySchlickGGX(max(dot(N, V), 0.0), roughness) *
           GeometrySchlickGGX(max(dot(N, L), 0.0), roughness);
}

// O3DE Atom Anisotropic GGX NDF & Smith Masking-Shadowing
float DistributionAnisotropicGGX(vec3 N, vec3 H, vec3 T, vec3 B, float at, float ab) {
    float TdotH = dot(T, H);
    float BdotH = dot(B, H);
    float NdotH = max(dot(N, H), 0.0);
    float a2 = at * ab;
    vec3 v = vec3(ab * TdotH, at * BdotH, a2 * NdotH);
    float v2 = dot(v, v);
    float w2 = a2 / max(v2, 0.0001);
    return a2 * w2 * w2 * (1.0 / PI);
}

float GeometrySmithAnisotropic(vec3 N, vec3 V, vec3 L, vec3 T, vec3 B, float at, float ab) {
    float NdotV = max(dot(N, V), 0.0001);
    float NdotL = max(dot(N, L), 0.0001);
    float lambdaV = NdotL * length(vec3(at * dot(T, V), ab * dot(B, V), NdotV));
    float lambdaL = NdotV * length(vec3(at * dot(T, L), ab * dot(B, L), NdotL));
    return 0.5 / max(lambdaV + lambdaL, 0.0001);
}

vec3 FresnelSchlick(float cosTheta, vec3 F0, float roughness) {
    return F0 + (max(vec3(1.0 - roughness), F0) - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

void EvalLocalLightPBR(
    PointLight lt, bool isSpotShadow,
    vec3 worldPos, vec3 puddleN, vec3 V, vec3 surfAlbedo,
    float metallic, float effRoughness, vec3 effF0, float NdotV,
    inout vec3 Lo, inout vec3 localBounceIrradiance
) {
    vec3 lp = lt.posRadius.xyz;
    float radius = max(lt.posRadius.w, 0.1);
    vec3 toL = lp - worldPos;
    float d = length(toL);
    if (d >= radius) return;

    vec3 pL = toL / max(d, 0.0001);
    float att = clamp(1.0 - (d / radius), 0.0, 1.0);
    att = (att * att) / (1.0 + 0.35 * d * d);

    float localVis = 1.0;
    if (lt.spotParams.y > 0.5) {
        float theta = dot(-pL, normalize(lt.dirInner.xyz));
        float innerC = lt.dirInner.w;
        float outerC = lt.spotParams.x;
        att *= clamp((theta - outerC) / max(innerC - outerC, 0.001), 0.0, 1.0);
        if (isSpotShadow) {
            localVis = SampleSpotShadow(worldPos, puddleN, pL);
        }
    } else if (lt.spotParams.z >= -0.5) {
        int ptSlot = clamp(int(lt.spotParams.z + 0.5), 0, 3);
        float lightSize = max(lt.spotParams.w, 0.12);
        localVis = SamplePointShadowPCSS(ptSlot, lightSize, worldPos, puddleN, pL);
    }

    vec3 pH = normalize(V + pL);
    float pNDF = DistributionGGX(puddleN, pH, effRoughness);
    float pG = GeometrySmith(puddleN, V, pL, effRoughness);
    vec3 pF = FresnelSchlick(max(dot(pH, V), 0.0), effF0, effRoughness);
    vec3 pSpec = (pNDF * pG * pF) / max(4.0 * NdotV * max(dot(puddleN, pL), 0.0), 0.001);
    vec3 pkD = (vec3(1.0) - pF) * (1.0 - metallic);
    vec3 lCol = lt.colorIntensity.rgb * lt.colorIntensity.w;
    Lo += (pkD * surfAlbedo / PI + pSpec) * lCol * max(dot(puddleN, pL), 0.0) * att * localVis;
    // Physically grounded bounce: shadow undersides stay dark & high-contrast instead of glowing
    localBounceIrradiance += lCol * att * mix(0.022, 0.085, localVis) * (0.72 + 0.28 * (1.0 - abs(puddleN.y)));
}

void ShadeAAA(
    vec3 worldPos, vec3 N_in, vec3 V, vec4 vertTangent,
    vec3 albedo, float metallic, float roughness, float ao, float emissive, vec4 advancedMat,
    out vec3 outColor, out float outEffRoughness, out vec3 outNormal
) {
    vec3 N = normalize(N_in);

    // Orthonormal tangent frame construction with fallback
    vec3 T, B;
    if (dot(vertTangent.xyz, vertTangent.xyz) > 0.01) {
        T = normalize(vertTangent.xyz - N * dot(N, vertTangent.xyz));
        float handed = (vertTangent.w < 0.0) ? -1.0 : 1.0;
        B = cross(N, T) * handed;
    } else {
        vec3 dp1 = dFdx(worldPos);
        vec3 dp2 = dFdy(worldPos);
        vec3 dp2perp = cross(dp2, N);
        vec3 dp1perp = cross(N, dp1);
        T = normalize(dp2perp + dp1perp + vec3(1e-5, 0.0, 0.0));
        T = normalize(T - N * dot(N, T));
        B = cross(N, T);
    }

    float clearCoat = clamp(advancedMat.x, 0.0, 1.0);
    float clearCoatRoughness = clamp(advancedMat.y, 0.01, 1.0);
    float anisotropy = clamp(advancedMat.z, -1.0, 1.0);
    float sssStrength = clamp(advancedMat.w, 0.0, 1.0);

    float wet = clamp(u_Scene.shadowParams.z, 0.0, 1.0) * smoothstep(0.45, 0.9, N.y);
    roughness = mix(roughness, 0.12, wet * 0.72);
    albedo *= mix(1.0, 0.62, wet * 0.55);

    vec3 dndx = dFdx(N);
    vec3 dndy = dFdy(N);
    float variance = dot(dndx, dndx) + dot(dndy, dndy);
    float kernelRough2 = min(variance * 0.45, 0.18);
    float effRoughness = sqrt(clamp(roughness * roughness + kernelRough2, 0.0016, 1.0));

    float wetGlobal = clamp(u_Scene.shadowParams.z, 0.0, 1.0);
    float upMask = smoothstep(0.76, 0.96, N.y);
    float puddleNoise = ValueNoise(worldPos.xz * 0.35) * 0.65 + ValueNoise(worldPos.xz * 1.15) * 0.35;
    float puddleMask = clamp((puddleNoise - mix(0.72, 0.32, wetGlobal)) * 4.2, 0.0, 1.0) * upMask * mix(0.18, 1.0, wetGlobal);
    vec3 surfAlbedo = albedo * mix(1.0, 0.58, puddleMask);
    effRoughness = mix(effRoughness, 0.045, puddleMask * 0.88);
    vec3 puddleN = normalize(mix(N, vec3(0.0, 1.0, 0.0), puddleMask * 0.85));
    float specF0 = mix(0.04, 0.02, puddleMask);
    vec3 effF0 = mix(vec3(specF0), surfAlbedo, metallic);

    vec3 L = normalize(u_Scene.sunDir_Intensity.xyz);
    vec3 H = normalize(V + L);
    float shadow = CalculateCascadedShadow(worldPos, puddleN, L);
    vec3 sunRadiance = u_Scene.sunColor_Tod.rgb * u_Scene.sunDir_Intensity.w;

    float NdotV = max(dot(puddleN, V), 0.001);
    float NdotL = max(dot(puddleN, L), 0.0);

    // Direct Specular: Anisotropic GGX vs Isotropic GGX
    float NDF;
    float G;
    if (abs(anisotropy) > 0.02) {
        float aspect = sqrt(1.0 - 0.9 * abs(anisotropy));
        float at = (anisotropy >= 0.0) ? (effRoughness / aspect) : (effRoughness * aspect);
        float ab = (anisotropy >= 0.0) ? (effRoughness * aspect) : (effRoughness / aspect);
        at = max(at * at, 0.001);
        ab = max(ab * ab, 0.001);
        NDF = DistributionAnisotropicGGX(puddleN, H, T, B, at, ab);
        G = GeometrySmithAnisotropic(puddleN, V, L, T, B, at, ab) * (4.0 * NdotV * NdotL);
    } else {
        NDF = DistributionGGX(puddleN, H, effRoughness);
        G = GeometrySmith(puddleN, V, L, effRoughness);
    }

    vec3 F = FresnelSchlick(max(dot(H, V), 0.0), effF0, effRoughness);
    vec3 spec = (NDF * G * F) / max(4.0 * NdotV * NdotL, 0.001);

    // O3DE Atom Dual-Lobe Skin Specular (broad porous epidermis + sharp oily sebum layer)
    if (sssStrength > 0.02 && metallic < 0.2) {
        float roughSharp = clamp(effRoughness * 0.45, 0.04, 1.0);
        float NDF_sharp = DistributionGGX(puddleN, H, roughSharp);
        float G_sharp = GeometrySmith(puddleN, V, L, roughSharp);
        vec3 specSharp = (NDF_sharp * G_sharp * F) / max(4.0 * NdotV * NdotL, 0.001);
        spec = mix(spec, spec * 0.80 + specSharp * 0.20, sssStrength * (1.0 - metallic));
    }

    // O3DE Atom Clear Coat Top Specular Lobe (Dual-layer specular reflections for lacquer, cornea, polished stone)
    vec3 coatSpecDirect = vec3(0.0);
    float coatFresnelSun = 0.0;
    if (clearCoat > 0.005) {
        vec3 coatN = normalize(mix(puddleN, N, 0.70));
        float coatNdotH = max(dot(coatN, H), 0.0);
        float coatNdotV = max(dot(coatN, V), 0.001);
        float coatNdotL = max(dot(coatN, L), 0.0);
        float coatNDF = DistributionGGX(coatN, H, clearCoatRoughness);
        float coatG = GeometrySmith(coatN, V, L, clearCoatRoughness);
        coatFresnelSun = 0.04 + 0.96 * pow(clamp(1.0 - max(dot(H, V), 0.0), 0.0, 1.0), 5.0);
        coatSpecDirect = vec3((coatNDF * coatG * coatFresnelSun) / max(4.0 * coatNdotV * coatNdotL, 0.001)) * sunRadiance * coatNdotL * shadow * clearCoat;
    }

    // Energy-conserving transmission through top coat
    float coatAttenSun = 1.0 - coatFresnelSun * clearCoat;
    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    vec3 Lo = (kD * surfAlbedo / PI + spec) * sunRadiance * NdotL * shadow * coatAttenSun + coatSpecDirect;

    // O3DE Atom Curvature-Driven Burley Subsurface Scattering (Skin, ears, cartilage, foliage & organic fabrics)
    float totalSSS = max(sssStrength, (u_Scene.jitter_Dof_Sss.z > 0.01 ? u_Scene.jitter_Dof_Sss.z * 0.35 : 0.0));
    if (totalSSS > 0.01 && metallic < 0.85) {
        float sssWeight = totalSSS * (1.0 - metallic);
        float curvature = clamp((length(dndx) + length(dndy)) * 2.8, 0.0, 1.0);
        float wrapL = max((dot(puddleN, L) + 0.40 * (1.0 + curvature)) / (1.40 + 0.40 * curvature), 0.0);
        float backScatter = pow(clamp(dot(V, -(L + puddleN * 0.38)), 0.0, 1.0), 3.2);
        vec3 sssTint = mix(surfAlbedo, vec3(0.98, 0.42, 0.28) * surfAlbedo + vec3(0.20, 0.03, 0.01), 0.65);
        Lo += sssTint * sunRadiance * (wrapL * 0.32 + backScatter * 0.60) * mix(0.35, 1.0, shadow) * sssWeight * coatAttenSun;
    }

    vec3 localBounceIrradiance = vec3(0.0);
    if (u_ClusterLights.clusterVp.z > 0.5 && u_ClusterLights.clusterVp.w > 0.5) {
        uint totalLights = min(u_ClusterLights.clusterMeta.x, 256u);
        if (totalLights > 0u) {
            uint spotShadowSlot = u_ClusterLights.clusterMeta.y;
            float zNear = max(u_ClusterLights.clusterZParams.x, 0.05);
            float zFar  = max(u_ClusterLights.clusterZParams.y, zNear + 1.0);
            float linZ  = clamp(-(u_Scene.view * vec4(worldPos, 1.0)).z, zNear, zFar);
            vec2 clVpLoc = clamp((gl_FragCoord.xy - u_ClusterLights.clusterVp.xy) / u_ClusterLights.clusterVp.zw,
                                 vec2(0.0), vec2(0.9999));
            uint numX = max(uint(u_ClusterLights.clusterZParams.z + 0.5), 1u);
            uint numY = max(uint(u_ClusterLights.clusterZParams.w + 0.5), 1u);
            uint cx = min(uint(clVpLoc.x * float(numX)), numX - 1u);
            uint cy = min(uint(clVpLoc.y * float(numY)), numY - 1u);
            float zNorm = clamp(log(linZ / zNear) / log(zFar / zNear), 0.0, 0.9999);
            uint cz = min(uint(zNorm * 24.0), 23u);
            uint clusterIdx = (cz * numY + cy) * numX + cx;
            uvec2 cell = u_ClusterGrid.cells[clusterIdx];
            uint count = min(cell.y, 32u);
            for (uint k = 0u; k < count; ++k) {
                uint idx = u_ClusterGrid.indices[cell.x + k];
                if (idx < totalLights) {
                    EvalLocalLightPBR(u_ClusterLights.lights[idx], idx == spotShadowSlot,
                                      worldPos, puddleN, V, surfAlbedo, metallic, effRoughness, effF0, NdotV,
                                      Lo, localBounceIrradiance);
                }
            }
        }
    } else {
        int lightCount = min(int(u_Scene.shadowParams.w + 0.5), 8);
        int spotShadowSlot = int(u_Scene.cascadeSplits_SpotIdx.w + 0.5);
        for (int i = 0; i < lightCount; ++i) {
            EvalLocalLightPBR(u_Scene.lights[i], i == spotShadowSlot,
                              worldPos, puddleN, V, surfAlbedo, metallic, effRoughness, effF0, NdotV,
                              Lo, localBounceIrradiance);
        }
    }

    // Split-Sum EnvBRDF + Kulla-Conty Multi-Scattering Energy Conservation
    const vec4 brdfC0 = vec4(-1.0, -0.0275, -0.572, 0.022);
    const vec4 brdfC1 = vec4( 1.0,  0.0425,  1.04, -0.04);
    vec4 brdfR = effRoughness * brdfC0 + brdfC1;
    float brdfA004 = min(brdfR.x * brdfR.x, exp2(-9.28 * NdotV)) * brdfR.x + brdfR.y;
    vec2 envBRDF = clamp(vec2(-1.04, 0.04) * brdfA004 + brdfR.zw, vec2(0.0), vec2(1.0));

    vec3 F_IBL = FresnelSchlick(NdotV, effF0, effRoughness);
    vec3 FssEss = F_IBL * envBRDF.x + envBRDF.y;
    float Ess = envBRDF.x + envBRDF.y;
    float Ems = max(1.0 - Ess, 0.0);
    vec3 Favg = effF0 + (vec3(1.0) - effF0) / 21.0;
    vec3 Fms = FssEss * Favg / max(vec3(1.0) - (1.0 - Ess) * Favg, vec3(0.001));
    vec3 FmsEms = Fms * Ems;
    vec3 kD_IBL = surfAlbedo * (vec3(1.0) - FssEss - FmsEms) * (1.0 - metallic);

    // Real-Time Filtered Sky IBL + 3D LightProbe GI + Physically Grounded Sun/Shadow Contrast (1/PI normalized)
    float lumenBoost = mix(0.60, 1.15, clamp(u_Scene.playerPos_Lumen.w, 0.0, 1.5));
    vec3 probeBounce = vec3(0.0);
    float probeSkyVis = 1.0;
    SampleLightProbeGI(worldPos, probeBounce, probeSkyVis);
    float indoorSkyScale = mix(0.04, 1.0, probeSkyVis);
    // Physically energy-conserved diffuse sky IBL (normalized by 1/PI so direct sun dominates shadowed ambient!)
    vec3 cubeDiff = textureLod(u_EnvCubemap, puddleN, 4.0).rgb * indoorSkyScale;
    float upSkyWeight = clamp(0.42 + 0.58 * puddleN.y, 0.18, 1.0);
    float downHemisphere = clamp(0.5 - 0.5 * puddleN.y, 0.12, 1.0);
    vec3 outdoorGroundBounce = (sunRadiance * 0.026 * mix(0.12, 1.0, shadow) + u_Scene.ambientColor_Sky.rgb * 0.08)
                             * probeSkyVis * downHemisphere * lumenBoost;
    vec3 irradiance = cubeDiff * (0.155 * upSkyWeight) + u_Scene.ambientColor_Sky.rgb * (0.045 * indoorSkyScale)
                    + outdoorGroundBounce + vec3(0.003, 0.004, 0.006)
                    + localBounceIrradiance + probeBounce * 0.14;
    vec3 diffuseIBL = kD_IBL * irradiance;

    // Anisotropic Bent IBL Reflection Vector + Box-Projected Local Reflection Probe
    vec3 R = reflect(-V, puddleN);
    if (abs(anisotropy) > 0.02) {
        vec3 anisoDir = (anisotropy >= 0.0) ? B : T;
        vec3 bentNormal = normalize(cross(anisoDir, cross(V, anisoDir)));
        R = normalize(reflect(-V, normalize(mix(puddleN, bentNormal, abs(anisotropy) * 0.72))));
    }
    vec3 prefilteredEnv = SampleEnvironmentSpecular(worldPos, R, effRoughness, probeSkyVis);
    float iblWeight = clamp(u_Scene.jitter_Dof_Sss.w, 0.35, 1.5);
    float cavityAO = pow(clamp(ao, 0.04, 1.0), 1.45);
    float horizonSpecAO = clamp(pow(clamp(dot(R, N) + cavityAO, 0.0, 1.0), 2.0) + cavityAO - 1.0, 0.0, 1.0);
    vec3 specularIBL = (FssEss + FmsEms) * prefilteredEnv * iblWeight * horizonSpecAO;

    // Subtle Night-Scene Moonlight Rim & Silhouette Readability (prevents dark vehicles/props crushing to pure black)
    float nightFactor = clamp(1.0 - u_Scene.sunDir_Intensity.y * 4.5, 0.0, 1.0);
    vec3 nightRim = vec3(0.0);
    if (nightFactor > 0.01) {
        float graz = pow(clamp(1.0 - NdotV, 0.0, 1.0), 3.4);
        float upCatch = smoothstep(-0.20, 0.78, puddleN.y);
        vec3 moonRimTint = mix(vec3(0.18, 0.25, 0.38), u_Scene.skyHorizon_FogFalloff.rgb + vec3(0.12, 0.16, 0.24), 0.55);
        float glossBoost = mix(0.45, 1.25, 1.0 - effRoughness);
        nightRim = moonRimTint * (graz * upCatch * glossBoost * 0.24 + 0.010 * surfAlbedo) * nightFactor * probeSkyVis * cavityAO;
    }

    // Clear Coat Environment IBL Reflection (also uses Box-Projected Local Probe)
    vec3 coatIBL = vec3(0.0);
    float coatFresnelIBL = 0.0;
    if (clearCoat > 0.005) {
        vec3 coatN = normalize(mix(puddleN, N, 0.70));
        vec3 coatR = reflect(-V, coatN);
        vec3 coatPrefiltered = SampleEnvironmentSpecular(worldPos, coatR, clearCoatRoughness, probeSkyVis);
        coatFresnelIBL = 0.04 + 0.96 * pow(clamp(1.0 - max(dot(coatN, V), 0.0), 0.0, 1.0), 5.0);
        coatIBL = coatPrefiltered * coatFresnelIBL * clearCoat * iblWeight * horizonSpecAO;
    }

    float coatAttenIBL = 1.0 - coatFresnelIBL * clearCoat;
    vec3 emissiveCol = albedo * emissive;
    vec3 color = (diffuseIBL * cavityAO + specularIBL + nightRim) * coatAttenIBL + coatIBL + Lo + emissiveCol;
    outColor = ApplyAtmosphericFogVis(color, worldPos, probeSkyVis);
    outEffRoughness = clamp(effRoughness, 0.02, 1.0);
    outNormal = puddleN;
}
"""

SHADERS["Pbr_FS"] = ("frag", COMMON_HEADER + TONEMAP_LIB + PBR_LIGHTING_CORE + r"""
layout(location = 0) in vec3 v_WorldPos;
layout(location = 1) in vec3 v_Normal;
layout(location = 2) in vec2 v_UV;
layout(location = 3) in vec4 v_Color;
layout(location = 4) in vec4 v_Tangent;
layout(location = 5) in vec4 v_CurrClip;
layout(location = 6) in vec4 v_PrevClip;

layout(location = 0) out vec4 o_Color;
layout(location = 1) out vec4 o_NormalRough;
layout(location = 2) out vec2 o_Velocity;

vec3 SampleTriplanar(sampler2D tex, vec3 wp, vec3 n, float scale) {
    vec3 blend = pow(abs(n), vec3(4.0));
    blend /= max(blend.x + blend.y + blend.z, 0.0001);
    vec3 xProj = texture(tex, wp.zy * scale).rgb;
    vec3 yProj = texture(tex, wp.xz * scale).rgb;
    vec3 zProj = texture(tex, wp.xy * scale).rgb;
    return xProj * blend.x + yProj * blend.y + zProj * blend.z;
}

float SamplePomHeightGrad(vec2 uv, vec2 dx, vec2 dy, int texMask, bool hasRealDisp) {
    vec4 ns = textureGrad(u_NormalTex, uv, dx, dy);
    if (hasRealDisp) {
        return clamp((ns.a - 0.008) / 0.972, 0.0, 1.0);
    }
    float flatPeak = clamp(1.0 - length(ns.xy * 2.0 - 1.0), 0.0, 1.0);
    if ((texMask & 4) != 0) {
        float aoH = textureGrad(u_ArmTex, uv, dx, dy).r;
        return clamp(aoH * 0.72 + flatPeak * 0.28, 0.0, 1.0);
    }
    if ((texMask & 1) != 0) {
        float lumH = dot(textureGrad(u_AlbedoTex, uv, dx, dy).rgb, vec3(0.299, 0.587, 0.114));
        return clamp(lumH * 0.65 + flatPeak * 0.35, 0.0, 1.0);
    }
    return flatPeak;
}

// Distance-Adaptive Parallax Occlusion Mapping (textureGrad + linear hit refinement + 2-tap micro self-shadow)
vec2 ApplyPOM(vec2 baseUV, vec2 dx, vec2 dy, vec3 viewTS, vec3 lightTS, int texMask, float distFade, out float pomSelfShadow) {
    pomSelfShadow = 1.0;
    if (distFade <= 0.01 || (texMask & 2) == 0) return baseUV;

    vec4 baseN = textureGrad(u_NormalTex, baseUV, dx, dy);
    bool hasRealDisp = (baseN.a < 0.985);
    float heightScale;
    if (hasRealDisp) {
        heightScale = 0.036 * distFade;
    } else {
        // Gate proxy POM strictly on actual normal detail energy so flat surfaces & painted text signage stay razor-sharp
        float relief = length(baseN.xy * 2.0 - 1.0);
        float reliefGate = smoothstep(0.08, 0.28, relief);
        if (reliefGate <= 0.01) return baseUV;
        heightScale = 0.020 * distFade * reliefGate;
    }

    float vz = max(abs(viewTS.z), 0.26);
    float numLayers = mix(12.0, 6.0, clamp(vz, 0.0, 1.0));
    float layerDepth = 1.0 / numLayers;
    vec2 P = (viewTS.xy / vz) * heightScale;
    float pLen = length(P);
    if (pLen > 0.075) P *= (0.075 / pLen);
    vec2 deltaUV = P * layerDepth;

    vec2 curUV = baseUV;
    float curLayerDepth = 0.0;
    float curDepthMap = 1.0 - SamplePomHeightGrad(curUV, dx, dy, texMask, hasRealDisp);
    float prevDepthMap = curDepthMap;
    vec2 prevUV = curUV;

    for (int i = 0; i < 12; ++i) {
        if (curLayerDepth >= curDepthMap || float(i) >= numLayers) break;
        prevUV = curUV;
        prevDepthMap = curDepthMap;
        curUV -= deltaUV;
        curLayerDepth += layerDepth;
        curDepthMap = 1.0 - SamplePomHeightGrad(curUV, dx, dy, texMask, hasRealDisp);
    }

    // Linear intersection refinement: afterDepth = ray depth below surface (>= 0), beforeDepth = ray height above previous surface (>= 0)
    float afterDepth = max(curLayerDepth - curDepthMap, 0.0);
    float beforeDepth = max(prevDepthMap - (curLayerDepth - layerDepth), 0.0);
    float weight = clamp(afterDepth / max(afterDepth + beforeDepth, 0.0001), 0.0, 1.0);
    vec2 finalUV = mix(curUV, prevUV, weight);

    // 2-tap horizon self-shadowing along tangent-space sun vector for crisp masonry/grout micro-shadows
    if (lightTS.z > 0.08) {
        float hitH = SamplePomHeightGrad(finalUV, dx, dy, texMask, hasRealDisp);
        vec2 lStep = (lightTS.xy / max(lightTS.z, 0.25)) * heightScale * 0.45;
        float h1 = SamplePomHeightGrad(finalUV + lStep * 0.55, dx, dy, texMask, hasRealDisp);
        float h2 = SamplePomHeightGrad(finalUV + lStep, dx, dy, texMask, hasRealDisp);
        float occ = max(max(h1 - hitH - 0.06, (h2 - hitH - 0.12) * 0.75), 0.0);
        pomSelfShadow = clamp(1.0 - occ * 2.2 * distFade, 0.45, 1.0);
    }
    return finalUV;
}

void main() {
    int mode = int(u_Obj.flags.x + 0.5);
    int texMask = int(u_Obj.flags.z + 0.5);
    vec3 N = normalize(v_Normal);
    if (!gl_FrontFacing) N = -N;
    vec3 toCam = u_Scene.cameraPos_Time.xyz - v_WorldPos;
    float viewDist = length(toCam);
    vec3 V = toCam / max(viewDist, 0.0001);
    vec3 Lsun = normalize(u_Scene.sunDir_Intensity.xyz);
    float pomDistFade = 1.0 - smoothstep(10.0, 26.0, viewDist);

    vec3 albedo = pow(max(u_Obj.baseColor_Emissive.rgb, vec3(0.0)), vec3(2.2)) *
                  pow(max(v_Color.rgb, vec3(0.0)), vec3(2.2));
    float metallic = clamp(u_Obj.pbrParams.x, 0.0, 1.0);
    float roughness = clamp(u_Obj.pbrParams.y, 0.05, 1.0);
    float ao = clamp(u_Obj.pbrParams.z, 0.0, 1.0);
    float emissive = u_Obj.baseColor_Emissive.a;
    vec4 advMat = u_Obj.advancedMat;
    if (mode == 2) {
        advMat.w = max(advMat.w, 0.55); // Skinned characters default to skin SSS
    }

    if (mode == 3) {
        // Whiteout Triplanar Normal Mapping + Distance-Adaptive Triplanar POM (walls, concrete, cliffs, slate decks)
        float triScale = max(u_Obj.extraVec.x, 0.25);
        vec3 Ngeom = N;
        vec3 blend = pow(abs(Ngeom), vec3(4.0));
        blend /= max(blend.x + blend.y + blend.z, 0.0001);

        // Upright wall UVs (v = -Y so row-0 top of image maps to +Y) and XZ floor UV
        vec2 uvX = vec2(v_WorldPos.z, -v_WorldPos.y) * triScale;
        vec2 uvY = v_WorldPos.xz * triScale;
        vec2 uvZ = vec2(v_WorldPos.x, -v_WorldPos.y) * triScale;
        vec2 dxX = dFdx(uvX), dyX = dFdy(uvX);
        vec2 dxY = dFdx(uvY), dyY = dFdy(uvY);
        vec2 dxZ = dFdx(uvZ), dyZ = dFdy(uvZ);

        float pomShadowAcc = 0.0;
        float pomW = 0.0;
        if ((texMask & 2) != 0 && pomDistFade > 0.01 && u_Obj.flags.y < 0.5) {
            if (blend.x > 0.12) {
                float psX = 1.0;
                uvX = ApplyPOM(uvX, dxX, dyX, vec3(V.z, -V.y, abs(V.x)), vec3(Lsun.z, -Lsun.y, Lsun.x * sign(Ngeom.x)), texMask, pomDistFade, psX);
                pomShadowAcc += psX * blend.x; pomW += blend.x;
            }
            if (blend.y > 0.12) {
                float psY = 1.0;
                uvY = ApplyPOM(uvY, dxY, dyY, vec3(V.x, V.z, abs(V.y)), vec3(Lsun.x, Lsun.z, Lsun.y * sign(Ngeom.y)), texMask, pomDistFade, psY);
                pomShadowAcc += psY * blend.y; pomW += blend.y;
            }
            if (blend.z > 0.12) {
                float psZ = 1.0;
                uvZ = ApplyPOM(uvZ, dxZ, dyZ, vec3(V.x, -V.y, abs(V.z)), vec3(Lsun.x, -Lsun.y, Lsun.z * sign(Ngeom.z)), texMask, pomDistFade, psZ);
                pomShadowAcc += psZ * blend.z; pomW += blend.z;
            }
            if (pomW > 0.001) {
                ao *= mix(0.62, 1.0, pomShadowAcc / pomW);
            }
        }

        if ((texMask & 1) != 0) {
            vec3 aX = textureGrad(u_AlbedoTex, uvX, dxX, dyX).rgb;
            vec3 aY = textureGrad(u_AlbedoTex, uvY, dxY, dyY).rgb;
            vec3 aZ = textureGrad(u_AlbedoTex, uvZ, dxZ, dyZ).rgb;
            albedo *= (aX * blend.x + aY * blend.y + aZ * blend.z);
        }
        if ((texMask & 2) != 0) {
            vec3 tnX = textureGrad(u_NormalTex, uvX, dxX, dyX).xyz * 2.0 - 1.0;
            vec3 tnY = textureGrad(u_NormalTex, uvY, dxY, dyY).xyz * 2.0 - 1.0;
            vec3 tnZ = textureGrad(u_NormalTex, uvZ, dxZ, dyZ).xyz * 2.0 - 1.0;
            tnX.xy *= 1.05; tnY.xy *= 1.05; tnZ.xy *= 1.05;
            // Ben Golus Whiteout Triplanar Normal Blending aligned to OpenGL +R=+u, +G=-v normal maps
            vec3 wX = vec3(abs(tnX.z) * Ngeom.x, tnX.y + Ngeom.y, tnX.x + Ngeom.z);
            vec3 wY = vec3(tnY.x + Ngeom.x, abs(tnY.z) * Ngeom.y, -tnY.y + Ngeom.z);
            vec3 wZ = vec3(tnZ.x + Ngeom.x, tnZ.y + Ngeom.y, abs(tnZ.z) * Ngeom.z);
            N = normalize(wX * blend.x + wY * blend.y + wZ * blend.z);
        }
        if ((texMask & 4) != 0) {
            vec3 mX = textureGrad(u_ArmTex, uvX, dxX, dyX).rgb;
            vec3 mY = textureGrad(u_ArmTex, uvY, dxY, dyY).rgb;
            vec3 mZ = textureGrad(u_ArmTex, uvZ, dxZ, dyZ).rgb;
            vec3 arm = mX * blend.x + mY * blend.y + mZ * blend.z;
            ao *= arm.r;
            roughness = clamp(roughness * arm.g, 0.05, 1.0);
            metallic = clamp(max(metallic, arm.b), 0.0, 1.0);
        }
    } else {
        vec2 uv = v_UV;
        vec2 dUVdx = dFdx(uv);
        vec2 dUVdy = dFdy(uv);
        // Apply Parallax Occlusion Mapping on solid meshes that carry a real companion displacement/height map (normal.a < 0.985)
        // Skipping proxy-POM on standard normal-mapped megascenes eliminates ~14 redundant texture fetches/pixel overdraw!
        if (mode == 0 && (texMask & 2) != 0 && u_Obj.flags.y < 0.5 && pomDistFade > 0.01 &&
            textureGrad(u_NormalTex, uv, dUVdx, dUVdy).a < 0.985) {
            vec3 T, B;
            if (dot(v_Tangent.xyz, v_Tangent.xyz) > 0.1) {
                T = normalize(v_Tangent.xyz - N * dot(N, v_Tangent.xyz));
                float handed = (v_Tangent.w < 0.0) ? -1.0 : 1.0;
                B = cross(N, T) * handed;
            } else {
                vec3 dp1 = dFdx(v_WorldPos);
                vec3 dp2 = dFdy(v_WorldPos);
                vec3 dp2perp = cross(dp2, N);
                vec3 dp1perp = cross(N, dp1);
                T = dp2perp * dUVdx.x + dp1perp * dUVdy.x;
                B = dp2perp * dUVdx.y + dp1perp * dUVdy.y;
                float invmax = inversesqrt(max(dot(T, T), dot(B, B)) + 1e-8);
                T *= invmax; B *= invmax;
            }
            vec3 viewTS  = vec3(dot(V, T), dot(V, B), dot(V, N));
            vec3 lightTS = vec3(dot(Lsun, T), dot(Lsun, B), dot(Lsun, N));
            float pomShadow = 1.0;
            uv = ApplyPOM(uv, dUVdx, dUVdy, viewTS, lightTS, texMask, pomDistFade, pomShadow);
            ao *= mix(0.62, 1.0, pomShadow);
        }
        if ((texMask & 1) != 0) {
            vec4 texSample = textureGrad(u_AlbedoTex, uv, dUVdx, dUVdy);
            if (u_Obj.flags.y > 0.5 && texSample.a < 0.45) discard;
            albedo *= texSample.rgb;
        }
        if ((texMask & 2) != 0) {
            vec3 rawN = textureGrad(u_NormalTex, uv, dUVdx, dUVdy).xyz;
            vec3 mapN;
            mapN.xy = rawN.xy * 2.0 - 1.0;
            mapN.z = (rawN.z < 0.08) ? sqrt(max(1.0 - dot(mapN.xy, mapN.xy), 0.001)) : (rawN.z * 2.0 - 1.0);
            mapN.xy *= (mode == 6) ? 0.35 : 1.0;
            // Use geometric v_UV for cotangent derivatives so POM height discontinuities never warp the tangent basis
            N = PerturbNormalWithTangent(N, v_WorldPos, v_UV, v_Tangent, normalize(mapN));
        }
        if ((texMask & 4) != 0) {
            vec3 arm = textureGrad(u_ArmTex, uv, dUVdx, dUVdy).rgb;
            ao *= arm.r;
            roughness = clamp(roughness * arm.g, 0.05, 1.0);
            metallic = clamp(max(metallic, arm.b), 0.0, 1.0);
        }
    }

    vec3 outCol, outNorm;
    float outRough;
    if (mode == 6) {
        // Stylized Anime MToon / Genshin-Style Cel + Crisp Fresnel Rim Shading (VRM Characters)
        vec3 nGeom = normalize(v_Normal);
        if (!gl_FrontFacing) nGeom = -nGeom;
        vec3 nAnime = normalize(mix(nGeom, N, 0.35));
        vec3 L = normalize(u_Scene.sunDir_Intensity.xyz);
        vec3 H = normalize(V + L);
        float shadow = CalculateCascadedShadow(v_WorldPos, nAnime, L);
        float softShad = mix(0.68, 1.0, shadow);
        float ndlRaw = dot(nAnime, L);
        float toonBand = smoothstep(-0.16, 0.20, ndlRaw) * softShad;

        vec3 sunCol = min(u_Scene.sunColor_Tod.rgb * max(u_Scene.sunDir_Intensity.w, 0.65), vec3(1.12, 1.08, 1.02));
        vec3 ambCol = min(u_Scene.ambientColor_Sky.rgb, vec3(0.26, 0.28, 0.34));
        vec3 litTone = albedo * (sunCol * 0.72 + vec3(0.20, 0.19, 0.21));
        vec3 shadeTone = albedo * vec3(0.72, 0.70, 0.84) * (ambCol * 1.10 + vec3(0.46, 0.45, 0.52));
        vec3 celCol = mix(shadeTone, litTone, toonBand);

        float fresnelRim = pow(clamp(1.0 - max(dot(nAnime, V), 0.0), 0.0, 1.0), 3.2);
        float rimMask = smoothstep(0.32, 0.76, fresnelRim) * (0.45 + 0.55 * clamp(ndlRaw * 0.5 + 0.5, 0.0, 1.0));
        vec3 rimTint = mix(vec3(0.92, 0.94, 1.06), sunCol, 0.45);
        vec3 animeRim = rimTint * rimMask * 0.20;

        float specSheen = smoothstep(0.88, 0.97, max(dot(nAnime, H), 0.0)) * 0.09 * softShad;
        vec3 animeCol = celCol + animeRim + vec3(specSheen) * sunCol + albedo * emissive;
        animeCol = animeCol / (vec3(1.0) + max(animeCol - vec3(0.92), vec3(0.0)) * 0.45);
        outCol = ApplyAtmosphericFog(animeCol, v_WorldPos);
        outRough = 0.72;
        outNorm = nAnime;
    } else {
        ShadeAAA(v_WorldPos, N, V, v_Tangent, albedo, metallic, roughness, ao, emissive, advMat, outCol, outRough, outNorm);
    }
    o_Color = vec4(EncodeDisplay(outCol), clamp(u_Obj.flags.w, 0.0, 1.0));
    o_NormalRough = vec4(outNorm * 0.5 + 0.5, outRough);
    o_Velocity = ComputeVelocity(v_CurrClip, v_PrevClip);
}
""")

SHADERS["Terrain_VS"] = ("vert", TERRAIN_SET1_HEADER + r"""
layout(location = 0) in vec3 a_Pos;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_UV;
layout(location = 3) in vec4 a_Color;   // Normalized SplatWeights (L0, L1, L2, L3)
layout(location = 4) in vec4 a_Tangent;

layout(location = 0) out vec3 v_WorldPos;
layout(location = 1) out vec3 v_Normal;
layout(location = 2) out vec2 v_UV;
layout(location = 3) out vec4 v_SplatWeights;
layout(location = 4) out vec4 v_Tangent;
layout(location = 5) out vec4 v_CurrClip;
layout(location = 6) out vec4 v_PrevClip;

void main() {
    vec4 wp = u_Obj.model * vec4(a_Pos, 1.0);
    v_WorldPos = wp.xyz;
    v_Normal = normalize(mat3(u_Obj.model) * a_Normal);
    v_Tangent = vec4(normalize(mat3(u_Obj.model) * a_Tangent.xyz), a_Tangent.w);
    v_UV = a_UV;
    v_SplatWeights = a_Color;
    v_CurrClip = u_Scene.currViewProjUnjittered * wp;
    v_PrevClip = u_Scene.prevViewProj * wp;
    gl_Position = u_Scene.viewProj * wp;
}
""")

SHADERS["Terrain_FS"] = ("frag", TERRAIN_SET1_HEADER + TONEMAP_LIB + PBR_LIGHTING_CORE + r"""
layout(location = 0) in vec3 v_WorldPos;
layout(location = 1) in vec3 v_Normal;
layout(location = 2) in vec2 v_UV;
layout(location = 3) in vec4 v_SplatWeights;
layout(location = 4) in vec4 v_Tangent;
layout(location = 5) in vec4 v_CurrClip;
layout(location = 6) in vec4 v_PrevClip;

layout(location = 0) out vec4 o_Color;
layout(location = 1) out vec4 o_NormalRough;
layout(location = 2) out vec2 o_Velocity;

vec3 SampleTriplanarTerrain(sampler2D tex, vec3 wp, vec3 n, float scale) {
    vec3 blend = pow(abs(n), vec3(4.0));
    blend /= max(blend.x + blend.y + blend.z, 0.0001);
    return texture(tex, vec2(wp.z, -wp.y) * scale).rgb * blend.x +
           texture(tex, wp.xz * scale).rgb * blend.y +
           texture(tex, vec2(wp.x, -wp.y) * scale).rgb * blend.z;
}

vec3 SampleTriplanarNormalTerrain(sampler2D tex, vec3 wp, vec3 nGeom, float scale, float strength) {
    vec3 blend = pow(abs(nGeom), vec3(4.0));
    blend /= max(blend.x + blend.y + blend.z, 0.0001);
    vec3 tnX = texture(tex, vec2(wp.z, -wp.y) * scale).xyz * 2.0 - 1.0;
    vec3 tnY = texture(tex, wp.xz * scale).xyz * 2.0 - 1.0;
    vec3 tnZ = texture(tex, vec2(wp.x, -wp.y) * scale).xyz * 2.0 - 1.0;
    tnX.xy *= strength; tnY.xy *= strength; tnZ.xy *= strength;
    vec3 wX = vec3(abs(tnX.z) * nGeom.x, tnX.y + nGeom.y, tnX.x + nGeom.z);
    vec3 wY = vec3(tnY.x + nGeom.x, abs(tnY.z) * nGeom.y, -tnY.y + nGeom.z);
    vec3 wZ = vec3(tnZ.x + nGeom.x, tnZ.y + nGeom.y, abs(tnZ.z) * nGeom.z);
    return normalize(wX * blend.x + wY * blend.y + wZ * blend.z);
}

void main() {
    vec3 N = normalize(v_Normal);
    vec3 V = normalize(u_Scene.cameraPos_Time.xyz - v_WorldPos);
    int texMask = int(u_Obj.flags.z + 0.5); // bits 0..3 = layer 0..3 albedo, bits 4..7 = layer 0..3 normal

    float sc0 = max(u_Scene.terrainLayerTints[0].w, 1.0) * 0.015;
    float sc1 = max(u_Scene.terrainLayerTints[1].w, 1.0) * 0.015;
    float sc2 = max(u_Scene.terrainLayerTints[2].w, 1.0) * 0.015;
    float sc3 = max(u_Scene.terrainLayerTints[3].w, 1.0) * 0.015;

    float nMacro = ValueNoise(v_WorldPos.xz * 0.14);
    float nMicro = ValueNoise(v_WorldPos.xz * 1.9);
    float detail = mix(0.84, 1.16, nMacro * 0.6 + nMicro * 0.4);

    vec3 c0 = pow(max(u_Scene.terrainLayerTints[0].rgb * vec3(0.32, 0.56, 0.24), vec3(0.01)), vec3(2.2)) * detail;
    vec3 c1 = pow(max(u_Scene.terrainLayerTints[1].rgb * vec3(0.46, 0.44, 0.42), vec3(0.01)), vec3(2.2)) * detail;
    vec3 c2 = pow(max(u_Scene.terrainLayerTints[2].rgb * vec3(0.36, 0.35, 0.37), vec3(0.01)), vec3(2.2)) * detail;
    vec3 c3 = pow(max(u_Scene.terrainLayerTints[3].rgb * vec3(0.84, 0.86, 0.88), vec3(0.01)), vec3(2.2)) * detail;

    if ((texMask & 1) != 0) c0 = mix(c0, SampleTriplanarTerrain(u_TerrainAlbedo0, v_WorldPos, N, sc0) * u_Scene.terrainLayerTints[0].rgb, 0.78);
    if ((texMask & 2) != 0) c1 = mix(c1, SampleTriplanarTerrain(u_TerrainAlbedo1, v_WorldPos, N, sc1) * u_Scene.terrainLayerTints[1].rgb, 0.78);
    if ((texMask & 4) != 0) c2 = mix(c2, SampleTriplanarTerrain(u_TerrainAlbedo2, v_WorldPos, N, sc2) * u_Scene.terrainLayerTints[2].rgb, 0.82);
    if ((texMask & 8) != 0) c3 = mix(c3, SampleTriplanarTerrain(u_TerrainAlbedo3, v_WorldPos, N, sc3) * u_Scene.terrainLayerTints[3].rgb, 0.78);

    // Height-modulated crisp layer transitions
    vec4 rawW = max(v_SplatWeights, vec4(0.0));
    float wSumRaw = rawW.x + rawW.y + rawW.z + rawW.w;
    if (wSumRaw < 0.001) rawW = vec4(1.0, 0.0, 0.0, 0.0);
    else rawW /= wSumRaw;

    vec4 h = vec4(
        dot(c0, vec3(0.33)) + rawW.x,
        dot(c1, vec3(0.33)) + rawW.y,
        dot(c2, vec3(0.33)) + rawW.z,
        dot(c3, vec3(0.33)) + rawW.w
    );
    float maxH = max(max(h.x, h.y), max(h.z, h.w)) - 0.16;
    vec4 hb = max(h - vec4(maxH), vec4(0.0));
    hb /= max(hb.x + hb.y + hb.z + hb.w, 0.001);

    vec3 albedo = c0 * hb.x + c1 * hb.y + c2 * hb.z + c3 * hb.w;
    float roughness = clamp(0.82 * hb.x + 0.76 * hb.y + 0.70 * hb.z + 0.54 * hb.w + (nMicro - 0.5) * 0.12, 0.15, 0.98);

    if ((texMask & 240) != 0) {
        vec3 nAccum = vec3(0.0);
        float nW = 0.0;
        if ((texMask & 16) != 0 && hb.x > 0.01) { nAccum += SampleTriplanarNormalTerrain(u_TerrainNormal0, v_WorldPos, N, sc0, 0.85) * hb.x; nW += hb.x; }
        if ((texMask & 32) != 0 && hb.y > 0.01) { nAccum += SampleTriplanarNormalTerrain(u_TerrainNormal1, v_WorldPos, N, sc1, 0.85) * hb.y; nW += hb.y; }
        if ((texMask & 64) != 0 && hb.z > 0.01) { nAccum += SampleTriplanarNormalTerrain(u_TerrainNormal2, v_WorldPos, N, sc2, 0.92) * hb.z; nW += hb.z; }
        if ((texMask & 128) != 0 && hb.w > 0.01) { nAccum += SampleTriplanarNormalTerrain(u_TerrainNormal3, v_WorldPos, N, sc3, 0.80) * hb.w; nW += hb.w; }
        if (nW > 0.001) {
            N = normalize(mix(N, normalize(nAccum), clamp(nW, 0.0, 1.0)));
        }
    }

    vec3 outCol, outNorm;
    float outRough;
    vec4 terrainAdvMat = vec4(0.0, 0.1, 0.0, hb.w * 0.25);
    ShadeAAA(v_WorldPos, N, V, v_Tangent, albedo, 0.0, roughness, 1.0, 0.0, terrainAdvMat, outCol, outRough, outNorm);
    o_Color = vec4(EncodeDisplay(outCol), 1.0);
    o_NormalRough = vec4(outNorm * 0.5 + 0.5, outRough);
    o_Velocity = ComputeVelocity(v_CurrClip, v_PrevClip);
}
""")

# ==============================================================================
# LOCAL REFLECTION PROBE CAPTURE SHADERS (Single HDR Color Output, 360-deg Safe)
# ==============================================================================
SHADERS["ProbeSkybox_FS"] = ("frag", COMMON_HEADER + TONEMAP_LIB + IBL_COMMON_ENV + r"""
layout(location = 0) in vec2 v_Ndc;
layout(location = 0) out vec4 o_Color;

void main() {
    vec4 worldFar = u_Scene.invViewProj * vec4(v_Ndc, 1.0, 1.0);
    vec3 dir = normalize(worldFar.xyz / max(abs(worldFar.w), 0.0001) - u_Scene.cameraPos_Time.xyz);
    vec3 sky = EvalProceduralSkySteps(dir, u_Scene.cameraPos_Time.w, 8, false, 0.5);
    o_Color = vec4(EncodeDisplay(sky), 1.0);
}
""")

SHADERS["ProbePbr_FS"] = ("frag", COMMON_HEADER + TONEMAP_LIB + PBR_LIGHTING_CORE + r"""
layout(location = 0) in vec3 v_WorldPos;
layout(location = 1) in vec3 v_Normal;
layout(location = 2) in vec2 v_UV;
layout(location = 3) in vec4 v_Color;
layout(location = 4) in vec4 v_Tangent;
layout(location = 5) in vec4 v_CurrClip;
layout(location = 6) in vec4 v_PrevClip;

layout(location = 0) out vec4 o_Color;

vec3 SampleTriplanarProbe(sampler2D tex, vec3 wp, vec3 n, float scale) {
    vec3 blend = pow(abs(n), vec3(4.0));
    blend /= max(blend.x + blend.y + blend.z, 0.0001);
    return texture(tex, vec2(wp.z, -wp.y) * scale).rgb * blend.x +
           texture(tex, wp.xz * scale).rgb * blend.y +
           texture(tex, vec2(wp.x, -wp.y) * scale).rgb * blend.z;
}

vec3 SampleTriplanarNormalProbe(sampler2D tex, vec3 wp, vec3 nGeom, float scale) {
    vec3 blend = pow(abs(nGeom), vec3(4.0));
    blend /= max(blend.x + blend.y + blend.z, 0.0001);
    vec3 tnX = texture(tex, vec2(wp.z, -wp.y) * scale).xyz * 2.0 - 1.0;
    vec3 tnY = texture(tex, wp.xz * scale).xyz * 2.0 - 1.0;
    vec3 tnZ = texture(tex, vec2(wp.x, -wp.y) * scale).xyz * 2.0 - 1.0;
    vec3 wX = vec3(abs(tnX.z) * nGeom.x, tnX.y + nGeom.y, tnX.x + nGeom.z);
    vec3 wY = vec3(tnY.x + nGeom.x, abs(tnY.z) * nGeom.y, -tnY.y + nGeom.z);
    vec3 wZ = vec3(tnZ.x + nGeom.x, tnZ.y + nGeom.y, abs(tnZ.z) * nGeom.z);
    return normalize(wX * blend.x + wY * blend.y + wZ * blend.z);
}

void main() {
    int mode = int(u_Obj.flags.x + 0.5);
    int texMask = int(u_Obj.flags.z + 0.5);
    vec3 N = normalize(v_Normal);
    if (!gl_FrontFacing) N = -N;
    vec3 V = normalize(u_Scene.cameraPos_Time.xyz - v_WorldPos);

    vec3 albedo = pow(max(u_Obj.baseColor_Emissive.rgb, vec3(0.0)), vec3(2.2)) *
                  pow(max(v_Color.rgb, vec3(0.0)), vec3(2.2));
    float metallic = clamp(u_Obj.pbrParams.x, 0.0, 1.0);
    float roughness = clamp(u_Obj.pbrParams.y, 0.05, 1.0);
    float ao = clamp(u_Obj.pbrParams.z, 0.0, 1.0);
    float emissive = u_Obj.baseColor_Emissive.a;

    if (mode == 3) {
        float triScale = max(u_Obj.extraVec.x, 0.25);
        vec3 Ngeom = N;
        if ((texMask & 1) != 0) albedo *= SampleTriplanarProbe(u_AlbedoTex, v_WorldPos, Ngeom, triScale);
        if ((texMask & 2) != 0) N = SampleTriplanarNormalProbe(u_NormalTex, v_WorldPos, Ngeom, triScale);
        if ((texMask & 4) != 0) {
            vec3 arm = SampleTriplanarProbe(u_ArmTex, v_WorldPos, Ngeom, triScale);
            ao *= arm.r;
            roughness = clamp(roughness * arm.g, 0.05, 1.0);
            metallic = clamp(max(metallic, arm.b), 0.0, 1.0);
        }
    } else {
        if ((texMask & 1) != 0) {
            vec4 texSample = texture(u_AlbedoTex, v_UV);
            if (u_Obj.flags.y > 0.5 && texSample.a < 0.45) discard;
            albedo *= texSample.rgb;
        }
        if ((texMask & 2) != 0) {
            vec3 rawN = texture(u_NormalTex, v_UV).xyz;
            vec3 mapN;
            mapN.xy = rawN.xy * 2.0 - 1.0;
            mapN.z = (rawN.z < 0.08) ? sqrt(max(1.0 - dot(mapN.xy, mapN.xy), 0.001)) : (rawN.z * 2.0 - 1.0);
            N = PerturbNormalWithTangent(N, v_WorldPos, v_UV, v_Tangent, normalize(mapN));
        }
        if ((texMask & 4) != 0) {
            vec3 arm = texture(u_ArmTex, v_UV).rgb;
            ao *= arm.r;
            roughness = clamp(roughness * arm.g, 0.05, 1.0);
            metallic = clamp(max(metallic, arm.b), 0.0, 1.0);
        }
    }

    vec3 L = normalize(u_Scene.sunDir_Intensity.xyz);
    vec3 H = normalize(V + L);
    float shadow = CalculateCascadedShadow(v_WorldPos, N, L);
    vec3 sunRadiance = u_Scene.sunColor_Tod.rgb * u_Scene.sunDir_Intensity.w;
    float NdotV = max(dot(N, V), 0.001);
    float NdotL = max(dot(N, L), 0.0);
    vec3 F0 = mix(vec3(0.04), albedo, metallic);

    float NDF = DistributionGGX(N, H, roughness);
    float G = GeometrySmith(N, V, L, roughness);
    vec3 F = FresnelSchlick(max(dot(H, V), 0.0), F0, roughness);
    vec3 spec = (NDF * G * F) / max(4.0 * NdotV * NdotL, 0.001);
    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    vec3 Lo = (kD * albedo / PI + spec) * sunRadiance * NdotL * shadow;

    // Evaluate up to 32 clustered lights directly (360-deg probe faces are not bound to main-camera frustum clusters)
    vec3 localBounce = vec3(0.0);
    uint clTotal = min(u_ClusterLights.clusterMeta.x, 32u);
    if (clTotal > 0u) {
        uint spotIdx = u_ClusterLights.clusterMeta.y;
        for (uint i = 0u; i < clTotal; ++i) {
            EvalLocalLightPBR(u_ClusterLights.lights[i], i == spotIdx,
                              v_WorldPos, N, V, albedo, metallic, roughness, F0, NdotV,
                              Lo, localBounce);
        }
    } else {
        int lightCount = min(int(u_Scene.shadowParams.w + 0.5), 8);
        int spotShadowSlot = int(u_Scene.cascadeSplits_SpotIdx.w + 0.5);
        for (int i = 0; i < lightCount; ++i) {
            EvalLocalLightPBR(u_Scene.lights[i], i == spotShadowSlot,
                              v_WorldPos, N, V, albedo, metallic, roughness, F0, NdotV,
                              Lo, localBounce);
        }
    }

    vec3 probeBounce = vec3(0.0);
    float probeSkyVis = 1.0;
    SampleLightProbeGI(v_WorldPos, probeBounce, probeSkyVis);
    float indoorSkyScale = mix(0.04, 1.0, probeSkyVis);
    vec3 skyDiff = textureLod(u_EnvCubemap, N, 4.0).rgb * indoorSkyScale;
    vec3 skySpec = textureLod(u_EnvCubemap, reflect(-V, N), roughness * 4.0).rgb * mix(0.08, 1.0, probeSkyVis);
    vec3 amb = albedo * (1.0 - metallic) * (skyDiff * 0.78 + u_Scene.ambientColor_Sky.rgb * (0.14 * indoorSkyScale) + localBounce + probeBounce * 0.45 + vec3(0.006)) * ao;
    vec3 color = amb + F * skySpec * 0.65 * ao + Lo + albedo * emissive;
    color = ApplyAtmosphericFogVis(color, v_WorldPos, probeSkyVis);
    o_Color = vec4(EncodeDisplay(min(color, vec3(16.0))), 1.0);
}
""")

SHADERS["ProbeTerrain_FS"] = ("frag", TERRAIN_SET1_HEADER + TONEMAP_LIB + PBR_LIGHTING_CORE + r"""
layout(location = 0) in vec3 v_WorldPos;
layout(location = 1) in vec3 v_Normal;
layout(location = 2) in vec2 v_UV;
layout(location = 3) in vec4 v_SplatWeights;
layout(location = 4) in vec4 v_Tangent;
layout(location = 5) in vec4 v_CurrClip;
layout(location = 6) in vec4 v_PrevClip;

layout(location = 0) out vec4 o_Color;

vec3 SampleTriplanarTerrainP(sampler2D tex, vec3 wp, vec3 n, float scale) {
    vec3 blend = pow(abs(n), vec3(4.0));
    blend /= max(blend.x + blend.y + blend.z, 0.0001);
    return texture(tex, vec2(wp.z, -wp.y) * scale).rgb * blend.x +
           texture(tex, wp.xz * scale).rgb * blend.y +
           texture(tex, vec2(wp.x, -wp.y) * scale).rgb * blend.z;
}

void main() {
    vec3 N = normalize(v_Normal);
    vec3 V = normalize(u_Scene.cameraPos_Time.xyz - v_WorldPos);
    int texMask = int(u_Obj.flags.z + 0.5);
    float sc0 = max(u_Scene.terrainLayerTints[0].w, 1.0) * 0.015;
    float sc1 = max(u_Scene.terrainLayerTints[1].w, 1.0) * 0.015;
    float sc2 = max(u_Scene.terrainLayerTints[2].w, 1.0) * 0.015;
    float sc3 = max(u_Scene.terrainLayerTints[3].w, 1.0) * 0.015;

    vec3 c0 = pow(max(u_Scene.terrainLayerTints[0].rgb * vec3(0.32, 0.56, 0.24), vec3(0.01)), vec3(2.2));
    vec3 c1 = pow(max(u_Scene.terrainLayerTints[1].rgb * vec3(0.46, 0.44, 0.42), vec3(0.01)), vec3(2.2));
    vec3 c2 = pow(max(u_Scene.terrainLayerTints[2].rgb * vec3(0.36, 0.35, 0.37), vec3(0.01)), vec3(2.2));
    vec3 c3 = pow(max(u_Scene.terrainLayerTints[3].rgb * vec3(0.84, 0.86, 0.88), vec3(0.01)), vec3(2.2));
    if ((texMask & 1) != 0) c0 = mix(c0, SampleTriplanarTerrainP(u_TerrainAlbedo0, v_WorldPos, N, sc0) * u_Scene.terrainLayerTints[0].rgb, 0.78);
    if ((texMask & 2) != 0) c1 = mix(c1, SampleTriplanarTerrainP(u_TerrainAlbedo1, v_WorldPos, N, sc1) * u_Scene.terrainLayerTints[1].rgb, 0.78);
    if ((texMask & 4) != 0) c2 = mix(c2, SampleTriplanarTerrainP(u_TerrainAlbedo2, v_WorldPos, N, sc2) * u_Scene.terrainLayerTints[2].rgb, 0.82);
    if ((texMask & 8) != 0) c3 = mix(c3, SampleTriplanarTerrainP(u_TerrainAlbedo3, v_WorldPos, N, sc3) * u_Scene.terrainLayerTints[3].rgb, 0.78);

    vec4 w = max(v_SplatWeights, vec4(0.0));
    float wSum = w.x + w.y + w.z + w.w;
    w = (wSum > 0.001) ? (w / wSum) : vec4(1.0, 0.0, 0.0, 0.0);
    vec3 albedo = c0 * w.x + c1 * w.y + c2 * w.z + c3 * w.w;

    vec3 L = normalize(u_Scene.sunDir_Intensity.xyz);
    float shadow = CalculateCascadedShadow(v_WorldPos, N, L);
    vec3 sunRadiance = u_Scene.sunColor_Tod.rgb * u_Scene.sunDir_Intensity.w;
    vec3 skyDiff = textureLod(u_EnvCubemap, N, 4.0).rgb;
    vec3 color = albedo * ((sunRadiance * max(dot(N, L), 0.0) * shadow) / PI + skyDiff * 0.78 + u_Scene.ambientColor_Sky.rgb * 0.16);
    color = ApplyAtmosphericFog(color, v_WorldPos);
    o_Color = vec4(EncodeDisplay(min(color, vec3(16.0))), 1.0);
}
""")

# ==============================================================================
# FOLIAGE, WATER & BILLBOARDS
# ==============================================================================
SHADERS["Foliage_VS"] = ("vert", COMMON_HEADER + r"""
layout(location = 0) in vec3 a_Pos;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_UV;
layout(location = 3) in vec4 a_Color;
layout(location = 4) in vec4 a_Tangent;

layout(location = 0) out vec3 v_WorldPos;
layout(location = 1) out vec3 v_Normal;
layout(location = 2) out vec2 v_UV;
layout(location = 3) out vec4 v_Color;
layout(location = 4) out vec4 v_CurrClip;
layout(location = 5) out vec4 v_PrevClip;

void main() {
    vec3 pos = a_Pos;
    float time = u_Scene.ambientColor_Sky.w;
    float windStr = max(u_Obj.extraVec.x, 0.4);
    float tipWeight = clamp(a_UV.y, 0.0, 1.0);

    float gust = sin(time * 2.1 + pos.x * 0.45 + pos.z * 0.35) * 0.65 +
                 cos(time * 3.7 + pos.z * 0.8) * 0.35;
    pos.x += gust * tipWeight * tipWeight * 0.18 * windStr;
    pos.z += cos(time * 1.8 + pos.x * 0.6) * tipWeight * tipWeight * 0.11 * windStr;

    vec3 fromPlayer = pos - u_Scene.playerPos_Lumen.xyz;
    fromPlayer.y = 0.0;
    float dist = length(fromPlayer);
    if (dist < 1.35 && dist > 0.001) {
        pos += normalize(fromPlayer) * ((1.35 - dist) * tipWeight * 0.55);
    }

    vec4 wp = u_Obj.model * vec4(pos, 1.0);
    v_WorldPos = wp.xyz;
    v_Normal = normalize(mat3(u_Obj.model) * a_Normal);
    v_UV = a_UV;
    v_Color = a_Color;
    v_CurrClip = u_Scene.currViewProjUnjittered * wp;
    v_PrevClip = u_Scene.prevViewProj * wp;
    gl_Position = u_Scene.viewProj * wp;
}
""")

SHADERS["Foliage_FS"] = ("frag", COMMON_HEADER + TONEMAP_LIB + r"""
layout(location = 0) in vec3 v_WorldPos;
layout(location = 1) in vec3 v_Normal;
layout(location = 2) in vec2 v_UV;
layout(location = 3) in vec4 v_Color;
layout(location = 4) in vec4 v_CurrClip;
layout(location = 5) in vec4 v_PrevClip;

layout(location = 0) out vec4 o_Color;
layout(location = 1) out vec4 o_NormalRough;
layout(location = 2) out vec2 o_Velocity;

void main() {
    vec3 N = normalize(v_Normal);
    if (!gl_FrontFacing) N = -N;
    vec3 V = normalize(u_Scene.cameraPos_Time.xyz - v_WorldPos);
    vec3 L = normalize(u_Scene.sunDir_Intensity.xyz);

    vec3 baseTint = pow(max(v_Color.rgb, vec3(0.02)), vec3(2.2));
    float tipAO = mix(0.42, 1.15, clamp(v_UV.y, 0.0, 1.0));
    vec3 albedo = baseTint * tipAO;

    float shadow = CalculateCascadedShadow(v_WorldPos, N, L);
    float wrapDiffuse = max((dot(N, L) + 0.48) / 1.48, 0.0);
    float sssScale = clamp(u_Scene.jitter_Dof_Sss.z + 0.35, 0.35, 1.4);
    float backTrans = pow(max(dot(V, -L), 0.0), 3.0) * 0.72 * clamp(v_UV.y, 0.25, 1.0) * sssScale;
    vec3 sssTint = mix(albedo, albedo * vec3(1.18, 1.48, 0.45), 0.65);

    vec3 sunCol = u_Scene.sunColor_Tod.rgb * u_Scene.sunDir_Intensity.w;
    vec3 direct = (albedo * wrapDiffuse + sssTint * backTrans) * sunCol * shadow;
    vec3 probeBounce = vec3(0.0);
    float probeSkyVis = 1.0;
    SampleLightProbeGI(v_WorldPos, probeBounce, probeSkyVis);
    vec3 skyIrr = textureLod(u_EnvCubemap, N, 4.0).rgb * mix(0.32, 1.0, probeSkyVis);
    vec3 ambient = (mix(u_Scene.ambientColor_Sky.rgb * 0.48 * mix(0.45, 1.0, probeSkyVis), skyIrr * 0.65, 0.65) + probeBounce * 0.40) * albedo;

    vec3 localGrassLight = vec3(0.0);
    if (u_ClusterLights.clusterVp.z > 0.5 && u_ClusterLights.clusterVp.w > 0.5) {
        uint totalLights = min(u_ClusterLights.clusterMeta.x, 256u);
        if (totalLights > 0u) {
            float zNear = max(u_ClusterLights.clusterZParams.x, 0.05);
            float zFar  = max(u_ClusterLights.clusterZParams.y, zNear + 1.0);
            float linZ  = clamp(-(u_Scene.view * vec4(v_WorldPos, 1.0)).z, zNear, zFar);
            vec2 clVpLoc = clamp((gl_FragCoord.xy - u_ClusterLights.clusterVp.xy) / u_ClusterLights.clusterVp.zw,
                                 vec2(0.0), vec2(0.9999));
            uint cx = min(uint(clVpLoc.x * 16.0), 15u);
            uint cy = min(uint(clVpLoc.y * 9.0), 8u);
            uint cz = min(uint(clamp(log(linZ / zNear) / log(zFar / zNear), 0.0, 0.9999) * 24.0), 23u);
            uvec2 cell = u_ClusterGrid.cells[(cz * 9u + cy) * 16u + cx];
            uint count = min(cell.y, 32u);
            for (uint k = 0u; k < count; ++k) {
                uint idx = u_ClusterGrid.indices[cell.x + k];
                if (idx >= totalLights) continue;
                vec3 lp = u_ClusterLights.lights[idx].posRadius.xyz;
                float r = max(u_ClusterLights.lights[idx].posRadius.w, 0.1);
                vec3 toL = lp - v_WorldPos;
                float d = length(toL);
                if (d < r) {
                    float att = clamp(1.0 - d / r, 0.0, 1.0);
                    att = (att * att) / (1.0 + 0.35 * d * d);
                    float wDiff = max((dot(N, toL / max(d, 0.001)) + 0.5) / 1.5, 0.15);
                    vec3 lc = u_ClusterLights.lights[idx].colorIntensity.rgb * u_ClusterLights.lights[idx].colorIntensity.w;
                    localGrassLight += albedo * lc * wDiff * att;
                }
            }
        }
    }

    vec3 color = ambient + direct + localGrassLight;
    color = ApplyAtmosphericFog(color, v_WorldPos);
    o_Color = vec4(EncodeDisplay(color), 1.0);
    o_NormalRough = vec4(N * 0.5 + 0.5, 0.72);
    o_Velocity = ComputeVelocity(v_CurrClip, v_PrevClip);
}
""")

SHADERS["Water_VS"] = ("vert", COMMON_HEADER + r"""
layout(location = 0) in vec3 a_Pos;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_UV;
layout(location = 3) in vec4 a_Color;
layout(location = 4) in vec4 a_Tangent;

layout(location = 0) out vec3 v_WorldPos;
layout(location = 1) out vec3 v_Normal;
layout(location = 2) out vec2 v_UV;
layout(location = 3) out vec4 v_CurrClip;
layout(location = 4) out vec4 v_PrevClip;

void main() {
    vec4 wp = u_Obj.model * vec4(a_Pos, 1.0);
    float t = u_Scene.waterShallow_Time.w;

    float w1 = sin(wp.x * 1.4 + t * 1.6) * cos(wp.z * 1.2 - t * 1.3) * 0.018;
    float w2 = sin(wp.x * 2.9 - wp.z * 2.5 + t * 2.3) * 0.008;
    wp.y += w1 + w2;

    float dx = cos(wp.x * 1.4 + t * 1.6) * 1.4 * cos(wp.z * 1.2 - t * 1.3) * 0.018 +
               cos(wp.x * 2.9 - wp.z * 2.5 + t * 2.3) * 2.9 * 0.008;
    float dz = -sin(wp.x * 1.4 + t * 1.6) * sin(wp.z * 1.2 - t * 1.3) * 1.2 * 0.018 -
               cos(wp.x * 2.9 - wp.z * 2.5 + t * 2.3) * 2.5 * 0.008;

    v_WorldPos = wp.xyz;
    v_Normal = normalize(vec3(-dx, 1.0, -dz));
    v_UV = a_UV;
    v_CurrClip = u_Scene.currViewProjUnjittered * wp;
    v_PrevClip = u_Scene.prevViewProj * wp;
    gl_Position = u_Scene.viewProj * wp;
}
""")

SHADERS["Water_FS"] = ("frag", COMMON_HEADER + TONEMAP_LIB + r"""
layout(location = 0) in vec3 v_WorldPos;
layout(location = 1) in vec3 v_Normal;
layout(location = 2) in vec2 v_UV;
layout(location = 3) in vec4 v_CurrClip;
layout(location = 4) in vec4 v_PrevClip;

layout(location = 0) out vec4 o_Color;
layout(location = 1) out vec4 o_NormalRough;
layout(location = 2) out vec2 o_Velocity;

float WaterHash(vec2 p) {
    p = fract(p * vec2(127.1, 311.7));
    p += dot(p, p + 34.5);
    return fract(p.x * p.y);
}

float WaterNoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(WaterHash(i), WaterHash(i + vec2(1.0, 0.0)), u.x),
               mix(WaterHash(i + vec2(0.0, 1.0)), WaterHash(i + vec2(1.0, 1.0)), u.x), u.y);
}

float WaterRippleHeight(vec2 xz, float t) {
    const mat2 kRot = mat2(0.80, -0.60, 0.60, 0.80);
    vec2 p1 = xz * 1.85 + vec2( t * 0.32,  t * 0.19);
    vec2 p2 = (kRot * xz) * 3.90 + vec2(-t * 0.44,  t * 0.28);
    vec2 p3 = (kRot * (kRot * xz)) * 8.20 + vec2( t * 0.56, -t * 0.48);
    float h = 0.0;
    h += WaterNoise(p1) * 0.46;
    h += WaterNoise(p2) * 0.34;
    h += WaterNoise(p3) * 0.20;
    return h;
}

void main() {
    float t = u_Scene.waterShallow_Time.w;
    int texMask = int(u_Obj.flags.z + 0.5);
    vec3 N = normalize(v_Normal);
    if ((texMask & 2) != 0) {
        vec2 uv1 = v_UV * 3.2 + vec2(t * 0.04, t * 0.025);
        vec2 uv2 = v_UV * 5.7 + vec2(-t * 0.03, t * 0.045);
        vec3 n1 = texture(u_NormalTex, uv1).xyz * 2.0 - 1.0;
        vec3 n2 = texture(u_NormalTex, uv2).xyz * 2.0 - 1.0;
        vec3 nSum = normalize(vec3((n1.x + n2.x) * 0.45, 1.0, (n1.y + n2.y) * 0.45));
        N = normalize(vec3(N.x + nSum.x, N.y, N.z + nSum.z));
    } else {
        // Fine domain-rotated wind ripples (distance-faded) for calm flooded urban reflections
        float wDist = length(u_Scene.cameraPos_Time.xyz - v_WorldPos);
        float rippleFade = 1.0 - smoothstep(18.0, 55.0, wDist);
        const float eps = 0.045;
        float hC = WaterRippleHeight(v_WorldPos.xz, t);
        float hX = WaterRippleHeight(v_WorldPos.xz + vec2(eps, 0.0), t);
        float hZ = WaterRippleHeight(v_WorldPos.xz + vec2(0.0, eps), t);
        vec2 grad = vec2(hX - hC, hZ - hC) / eps;
        float amp = 0.042 * rippleFade;
        N = normalize(vec3(N.x - grad.x * amp, N.y, N.z - grad.y * amp));
    }

    vec3 V = normalize(u_Scene.cameraPos_Time.xyz - v_WorldPos);
    vec3 L = normalize(u_Scene.sunDir_Intensity.xyz);
    vec3 H = normalize(V + L);

    float fresnel = 0.04 + 0.96 * pow(clamp(1.0 - max(dot(N, V), 0.0), 0.0, 1.0), 4.2);
    vec3 shallowCol = pow(max(u_Scene.waterShallow_Time.rgb, vec3(0.0)), vec3(2.2)) * vec3(0.45, 0.52, 0.54);
    vec3 deepCol = pow(max(u_Scene.waterDeep_Extra.rgb, vec3(0.0)), vec3(2.2)) * vec3(0.55, 0.62, 0.66);
    vec3 waterBody = mix(shallowCol, deepCol, clamp(fresnel * 0.65 + 0.32, 0.0, 1.0));

    vec3 R = reflect(-V, N);
    vec3 probeBounceW = vec3(0.0);
    float probeSkyVisW = 1.0;
    SampleLightProbeGI(v_WorldPos, probeBounceW, probeSkyVisW);
    vec3 envReflect = SampleEnvironmentSpecular(v_WorldPos, R, 0.06, probeSkyVisW);
    float sunGlint = pow(max(dot(N, H), 0.0), 340.0) * 12.0 * CalculateCascadedShadow(v_WorldPos, N, L);

    vec3 color = mix(waterBody * (0.35 + 0.65 * max(dot(N, L), 0.0)), envReflect, clamp(0.24 + fresnel * 0.72, 0.0, 0.96)) +
                 u_Scene.sunColor_Tod.rgb * u_Scene.sunDir_Intensity.w * sunGlint;
    color = ApplyAtmosphericFogVis(color, v_WorldPos, probeSkyVisW);
    o_Color = vec4(EncodeDisplay(color), clamp(0.80 + fresnel * 0.18, 0.65, 0.97));
    o_NormalRough = vec4(N * 0.5 + 0.5, 0.04);
    o_Velocity = ComputeVelocity(v_CurrClip, v_PrevClip);
}
""")

SHADERS["Billboard_VS"] = ("vert", COMMON_HEADER + r"""
layout(location = 0) in vec3 i_CenterPos;
layout(location = 1) in float i_Size;
layout(location = 2) in vec4 i_Color;
layout(location = 3) in float i_Rotation;

layout(location = 0) out vec2 v_QuadUV;
layout(location = 1) out vec4 v_Color;

void main() {
    vec2 corners[6] = vec2[6](
        vec2(-0.5, -0.5), vec2( 0.5, -0.5), vec2( 0.5,  0.5),
        vec2(-0.5, -0.5), vec2( 0.5,  0.5), vec2(-0.5,  0.5)
    );
    vec2 c = corners[gl_VertexIndex % 6];
    float cr = cos(i_Rotation);
    float sr = sin(i_Rotation);
    vec2 rc = vec2(c.x * cr - c.y * sr, c.x * sr + c.y * cr) * i_Size;

    vec3 camRight = vec3(u_Scene.view[0][0], u_Scene.view[1][0], u_Scene.view[2][0]);
    vec3 camUp    = vec3(u_Scene.view[0][1], u_Scene.view[1][1], u_Scene.view[2][1]);
    vec3 wp = i_CenterPos + camRight * rc.x + camUp * rc.y;

    v_QuadUV = c * 2.0;
    v_Color = i_Color;
    gl_Position = u_Scene.viewProj * vec4(wp, 1.0);
}
""")

SHADERS["Billboard_FS"] = ("frag", COMMON_HEADER + TONEMAP_LIB + r"""
layout(location = 0) in vec2 v_QuadUV;
layout(location = 1) in vec4 v_Color;

layout(location = 0) out vec4 o_Color;
layout(location = 1) out vec4 o_NormalRough;
layout(location = 2) out vec2 o_Velocity;

void main() {
    float r2 = dot(v_QuadUV, v_QuadUV);
    if (r2 > 1.0) discard;
    float radial = exp(-r2 * 3.6);
    float alpha = radial * v_Color.a;
    vec3 hdr = v_Color.rgb * (1.2 + radial * 2.4);
    o_Color = vec4(EncodeDisplay(hdr), clamp(alpha, 0.0, 1.0));
    o_NormalRough = vec4(0.5, 0.5, 0.5, 1.0);
    o_Velocity = vec2(0.0);
}
""")

# ==============================================================================
# NATIVE 3D GAUSSIAN SPLATTING (EWA 2D COVARIANCE CONIC RASTERIZER)
# ==============================================================================
SHADERS["GaussianSplat_VS"] = ("vert", COMMON_HEADER + r"""
layout(location = 0) in vec4 i_ScreenPosRadius; // x=screenX, y=screenY, z=vkDepth [0..1], w=radiusPx
layout(location = 1) in vec4 i_Conic;           // x=A, y=B, z=C of inverse 2D cov, w=clampFactor
layout(location = 2) in vec4 i_ColorAlpha;      // rgb=SH sRGB [0..1], a=opacity

layout(location = 0) out vec2 v_OffsetPixels;
layout(location = 1) out vec4 v_Conic;
layout(location = 2) out vec4 v_ColorAlpha;
layout(location = 3) out vec2 v_QuadCoord;

void main() {
    const vec2 corners[6] = vec2[6](
        vec2(-1.0, -1.0), vec2( 1.0, -1.0), vec2(-1.0,  1.0),
        vec2(-1.0,  1.0), vec2( 1.0, -1.0), vec2( 1.0,  1.0)
    );
    vec2 quadCorner = corners[gl_VertexIndex % 6];
    vec2 vpSize = max(u_Obj.extraVec.xy, vec2(1.0));

    float radius = i_ScreenPosRadius.w;
    vec2 screenCenter = i_ScreenPosRadius.xy;
    float depthNDC = clamp(i_ScreenPosRadius.z, 0.0, 1.0);

    vec2 offset = quadCorner * radius;
    vec2 pixelPos = screenCenter + offset;

    vec2 ndcPos;
    ndcPos.x = (pixelPos.x / vpSize.x) * 2.0 - 1.0;
    ndcPos.y = 1.0 - (pixelPos.y / vpSize.y) * 2.0;

    // Align sub-pixel TAA jitter with opaque PBR depth buffer
    ndcPos += u_Scene.jitter_Dof_Sss.xy;

    gl_Position = vec4(ndcPos, depthNDC, 1.0);
    v_OffsetPixels = offset;
    v_Conic = i_Conic;
    v_ColorAlpha = i_ColorAlpha;
    v_QuadCoord = quadCorner;
}
""")

SHADERS["GaussianSplat_FS"] = ("frag", COMMON_HEADER + TONEMAP_LIB + r"""
layout(location = 0) in vec2 v_OffsetPixels;
layout(location = 1) in vec4 v_Conic;
layout(location = 2) in vec4 v_ColorAlpha;
layout(location = 3) in vec2 v_QuadCoord;

layout(location = 0) out vec4 o_Color;
layout(location = 1) out vec4 o_NormalRough;
layout(location = 2) out vec2 o_Velocity;

void main() {
    // Exact anisotropic 2D EWA Gaussian conic exponent
    float power = -0.5 * (v_Conic.x * v_OffsetPixels.x * v_OffsetPixels.x +
                          2.0 * v_Conic.y * v_OffsetPixels.x * v_OffsetPixels.y +
                          v_Conic.z * v_OffsetPixels.y * v_OffsetPixels.y);

    if (power > 0.0 || power < -4.5) {
        discard;
    }

    float gaussianWeight = exp(power);
    float alpha = min(0.99, v_ColorAlpha.a * gaussianWeight);

    // Smooth boundary taper when Gaussian radius is clamped to prevent visible quad clipping
    float clampFactor = v_Conic.w;
    if (clampFactor > 0.0 && clampFactor < 0.999) {
        float boxDist = max(abs(v_QuadCoord.x), abs(v_QuadCoord.y));
        if (boxDist > 0.7) {
            float edgeFade = 1.0 - smoothstep(0.7, 1.0, boxDist);
            alpha *= edgeFade;
        }
    }

    if (alpha < 0.004) {
        discard;
    }

    // Convert sRGB SH radiance [0..1] into Linear HDR space for ACES Filmic tonemapping
    vec3 linearColor = pow(max(v_ColorAlpha.rgb, vec3(0.0)), vec3(2.2));
    o_Color = vec4(EncodeDisplay(linearColor), alpha);
    o_NormalRough = vec4(0.5, 0.5, 0.5, 1.0);
    o_Velocity = vec2(0.0);
}
""")

SHADERS["Decal_VS"] = ("vert", COMMON_HEADER + r"""
layout(location = 0) in vec3 a_Pos;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_UV;
layout(location = 3) in vec4 a_Color;
layout(location = 4) in vec4 a_Tangent;

layout(location = 0) out vec4 v_ClipPos;

void main() {
    v_ClipPos = u_Scene.viewProj * u_Obj.model * vec4(a_Pos, 1.0);
    gl_Position = v_ClipPos;
}
""")

SHADERS["Decal_FS"] = ("frag", COMMON_HEADER + TONEMAP_LIB + PBR_LIGHTING_CORE + r"""
layout(location = 0) in vec4 v_ClipPos;
layout(location = 0) out vec4 o_Color;

void main() {
    float invW = 1.0 / ((v_ClipPos.w >= 0.0) ? max(v_ClipPos.w, 1e-5) : min(v_ClipPos.w, -1e-5));
    vec2 ndcXY = v_ClipPos.xy * invW;
    vec2 depthUV = gl_FragCoord.xy / max(vec2(textureSize(u_ArmTex, 0)), vec2(1.0));
    float depth = texture(u_ArmTex, depthUV).r;
    if (depth >= 0.9999) discard;

    vec4 worldH = u_Scene.invViewProj * vec4(ndcXY, depth, 1.0);
    vec3 worldPos = worldH.xyz / max(abs(worldH.w), 1e-5) * ((worldH.w >= 0.0) ? 1.0 : -1.0);

    int extraIdx = clamp(int(u_Obj.extraVec.y + 0.5), 0, 4095);
    vec3 localPos = (u_ObjExtra.prevModels[extraIdx] * vec4(worldPos, 1.0)).xyz;
    if (abs(localPos.x) > 0.5 || abs(localPos.y) > 0.5 || abs(localPos.z) > 0.5) discard;

    vec2 decalUV = (localPos.xz + 0.5) * max(u_Obj.pbrParams.w, 0.01);
    vec4 tex = texture(u_AlbedoTex, decalUV);
    float fade = clamp((0.5 - abs(localPos.y)) * 5.0, 0.0, 1.0);
    float alpha = tex.a * u_Obj.flags.w * fade;
    if (alpha < 0.01) discard;

    vec3 color = tex.rgb * u_Obj.baseColor_Emissive.rgb +
                 u_Obj.baseColor_Emissive.rgb * u_Obj.baseColor_Emissive.a;
    color = ApplyAtmosphericFog(color, worldPos);
    o_Color = vec4(max(color, 0.0), clamp(alpha, 0.0, 1.0));
}
""")

# ==============================================================================
# CLUSTERED FORWARD+ LIGHT CULLING COMPUTE SHADER (16 x 9 x 24 = 3456 CLUSTERS)
# ==============================================================================
SHADERS["ClusterCull_CS"] = ("comp", r"""#version 450
layout(local_size_x = 4, local_size_y = 3, local_size_z = 4) in;

struct PointLight {
    vec4 posRadius;
    vec4 colorIntensity;
    vec4 dirInner;
    vec4 spotParams;
};

layout(std140, set = 0, binding = 0) uniform SceneUBO {
    mat4 view;
    mat4 proj;
    mat4 viewProj;
    mat4 invViewProj;
    mat4 prevViewProj;
    mat4 currViewProjUnjittered;
    mat4 lightViewProjCascades[3];
    mat4 spotLightViewProj;
    vec4 cameraPos_Time;
    vec4 sunDir_Intensity;
    vec4 sunColor_Tod;
    vec4 ambientColor_Sky;
    vec4 skyZenith_FogDensity;
    vec4 skyHorizon_FogFalloff;
    vec4 fogColor_BaseHeight;
    vec4 playerPos_Lumen;
    vec4 shadowParams;
    vec4 waterShallow_Time;
    vec4 waterDeep_Extra;
    vec4 cascadeSplits_SpotIdx;
    vec4 jitter_Dof_Sss;
    vec4 terrainLayerTints[4];
    vec4 lightProbeMin_Intensity;
    vec4 lightProbeMax_Pad;
    PointLight lights[8];
} u_Scene;

layout(std430, set = 0, binding = 7) readonly buffer ClusterLightsSSBO {
    uvec4 clusterMeta;    // x=activeLightCount (<=256), y=spotShadowSlot
    vec4 clusterVp;       // x=renderVpX, y=renderVpY, z=renderVpW, w=renderVpH
    vec4 clusterZParams;  // x=zNear, y=zFar, z=16, w=9
    PointLight lights[256];
} u_ClusterLights;

layout(std430, set = 0, binding = 8) buffer ClusterGridSSBO {
    uvec2 cells[3456];
    uint indices[3456 * 32];
} u_ClusterGrid;

void main() {
    const uint NUM_X = 16u;
    const uint NUM_Y = 9u;
    const uint NUM_Z = 24u;
    const uint MAX_LIGHTS_PER_CLUSTER = 32u;

    uint cx = gl_GlobalInvocationID.x;
    uint cy = gl_GlobalInvocationID.y;
    uint cz = gl_GlobalInvocationID.z;
    if (cx >= NUM_X || cy >= NUM_Y || cz >= NUM_Z) return;

    uint clusterIdx = (cz * NUM_Y + cy) * NUM_X + cx;
    float zNear = max(u_ClusterLights.clusterZParams.x, 0.05);
    float zFar  = max(u_ClusterLights.clusterZParams.y, zNear + 1.0);

    vec2 vpMin = vec2(float(cx), float(cy)) / vec2(float(NUM_X), float(NUM_Y));
    vec2 vpMax = vec2(float(cx + 1u), float(cy + 1u)) / vec2(float(NUM_X), float(NUM_Y));

    float ndcMinX = vpMin.x * 2.0 - 1.0;
    float ndcMaxX = vpMax.x * 2.0 - 1.0;
    float ndcMinY = 1.0 - vpMax.y * 2.0;
    float ndcMaxY = 1.0 - vpMin.y * 2.0;

    float tileNear = zNear * pow(zFar / zNear, float(cz) / float(NUM_Z));
    float tileFar  = zNear * pow(zFar / zNear, float(cz + 1u) / float(NUM_Z));

    float p00 = max(abs(u_Scene.proj[0][0]), 0.0001);
    float p11 = max(abs(u_Scene.proj[1][1]), 0.0001);
    vec2 kMin = vec2(ndcMinX / p00, ndcMinY / p11);
    vec2 kMax = vec2(ndcMaxX / p00, ndcMaxY / p11);

    vec2 xyMinNear = kMin * tileNear;
    vec2 xyMinFar  = kMin * tileFar;
    vec2 xyMaxNear = kMax * tileNear;
    vec2 xyMaxFar  = kMax * tileFar;

    vec3 aabbMin = vec3(min(xyMinNear, xyMinFar), -tileFar);
    vec3 aabbMax = vec3(max(xyMaxNear, xyMaxFar), -tileNear);

    uint lightCount = min(u_ClusterLights.clusterMeta.x, 256u);
    uint baseOffset = clusterIdx * MAX_LIGHTS_PER_CLUSTER;
    uint visibleCount = 0u;

    for (uint i = 0u; i < lightCount; ++i) {
        vec3 worldLP = u_ClusterLights.lights[i].posRadius.xyz;
        float radius = max(u_ClusterLights.lights[i].posRadius.w, 0.1) + 0.35;
        vec3 viewLP = (u_Scene.view * vec4(worldLP, 1.0)).xyz;
        vec3 closest = clamp(viewLP, aabbMin, aabbMax);
        vec3 diff = viewLP - closest;
        if (dot(diff, diff) <= radius * radius) {
            u_ClusterGrid.indices[baseOffset + visibleCount] = i;
            visibleCount++;
            if (visibleCount >= MAX_LIGHTS_PER_CLUSTER) break;
        }
    }

    u_ClusterGrid.cells[clusterIdx] = uvec2(baseOffset, visibleCount);
}
""")

# ==============================================================================
# AAA POST-PROCESSING SHADERS (SSAO, SSR, TAA, BLOOM, CONTACT SHADOWS, BOKEH DOF, COMPOSITE)
# ==============================================================================
POST_COMMON = r"""#version 450
struct PointLight {
    vec4 posRadius;
    vec4 colorIntensity;
    vec4 dirInner;
    vec4 spotParams;
};

layout(std140, set = 0, binding = 0) uniform PostUBO {
    mat4 proj;
    mat4 invProj;
    mat4 view;
    mat4 invView;
    mat4 lightViewProj;
    vec4 cameraPos_Time;
    vec4 sunDir_Intensity;
    vec4 sunColor_Tod;
    vec4 sunScreen_On;
    vec4 vpRect;
    vec4 fbSize;
    vec4 ssaoParams;
    vec4 ssrParams;
    vec4 bloomParams;
    vec4 gradeParams;
    vec4 volumetricParams;
    vec4 fogColor_Ca;
    vec4 dofParams;         // x=focusDist(0=off), y=focalRange, z=maxBlur, w=casSharpness
    vec4 taaParams;         // x=enableTAA, y=taaBlendWeight, z=contactShadowStr, w=frameIdx
    vec4 ssgiParams;        // x=ssgiIntensity(0=off), y=autoExposureEnable, z=minEV, w=maxEV
    vec4 ssaoKernel[16];
} u_Post;

layout(set = 0, binding = 1) uniform sampler2D u_Tex0;
layout(set = 0, binding = 2) uniform sampler2D u_Tex1;
layout(set = 0, binding = 3) uniform sampler2D u_Tex2;
layout(set = 0, binding = 4) uniform sampler2D u_Tex3;
layout(set = 0, binding = 5) uniform sampler2D u_Tex4;
layout(set = 0, binding = 6) uniform sampler2D u_Tex5;
layout(set = 0, binding = 7) uniform sampler2D u_ShadowMap;

layout(std430, set = 0, binding = 8) readonly buffer PostClusterLightsSSBO {
    uvec4 clusterMeta;    // x=activeLightCount (<=256), y=spotShadowSlot
    vec4 clusterVp;
    vec4 clusterZParams;
    PointLight lights[256];
} u_PostLights;

layout(set = 0, binding = 9) uniform sampler3D u_VolumetricFog;
layout(set = 0, binding = 10) uniform sampler2D u_SsgiTex;

layout(std430, set = 0, binding = 11) readonly buffer AutoExposureSSBO {
    float adaptedLuminance;
    float adaptedExposure;
    float targetExposure;
    float activeFlag;
} u_AutoExposure;

layout(push_constant) uniform PostPush {
    vec4 texelAndMode; // xy=1/srcW, 1/srcH, z=mipLevel/historyValid, w=filterRadius
    vec4 extraParams;
} u_Push;

vec2 VpMinUV() { return (u_Post.vpRect.xy + vec2(0.5)) * u_Post.fbSize.zw; }
vec2 VpMaxUV() { return (u_Post.vpRect.xy + max(u_Post.vpRect.zw, vec2(1.0)) - vec2(0.5)) * u_Post.fbSize.zw; }
vec2 ClampToVpUV(vec2 uv) { return clamp(uv, VpMinUV(), VpMaxUV()); }
vec2 TexUVToVpLocal(vec2 texUV) { return (texUV * u_Post.fbSize.xy - u_Post.vpRect.xy) / max(u_Post.vpRect.zw, vec2(1.0)); }
vec2 VpLocalToTexUV(vec2 vpLocalUV) { return (u_Post.vpRect.xy + vpLocalUV * u_Post.vpRect.zw) * u_Post.fbSize.zw; }
vec2 NdcToVpLocal(vec2 ndcXY) { return vec2(ndcXY.x * 0.5 + 0.5, 0.5 - ndcXY.y * 0.5); }
vec2 VpLocalToNdc(vec2 vpLoc) { return vec2(vpLoc.x * 2.0 - 1.0, 1.0 - vpLoc.y * 2.0); }
vec3 ReconstructViewPos(vec2 texUV, float depth) {
    vec2 ndcXY = VpLocalToNdc(TexUVToVpLocal(texUV));
    vec4 viewPos = u_Post.invProj * vec4(ndcXY, depth, 1.0);
    return viewPos.xyz / max(abs(viewPos.w), 0.00001) * (viewPos.w >= 0.0 ? 1.0 : -1.0);
}
"""

SHADERS["Fullscreen_VS"] = ("vert", r"""#version 450
layout(location = 0) out vec2 v_UV;
void main() {
    vec2 pos = vec2((gl_VertexIndex == 1) ? 3.0 : -1.0,
                    (gl_VertexIndex == 2) ? 3.0 : -1.0);
    v_UV = pos * 0.5 + 0.5;
    gl_Position = vec4(pos, 0.0, 1.0);
}
""")

SHADERS["Ssao_FS"] = ("frag", POST_COMMON + r"""
layout(location = 0) in vec2 v_UV;
layout(location = 0) out vec4 o_AO;

void main() {
    vec2 texUV = ClampToVpUV(v_UV);
    float fullDepth = texture(u_Tex0, texUV).r;
    if (fullDepth >= 0.9998) { o_AO = vec4(1.0); return; }

    vec3 fragPos = ReconstructViewPos(texUV, fullDepth);
    vec3 worldNormal = texture(u_Tex1, texUV).rgb * 2.0 - 1.0;
    vec3 normal = normalize(mat3(u_Post.view) * worldNormal);

    float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    vec3 noiseVec = texture(u_Tex2, gl_FragCoord.xy * 0.25).xyz * 2.0 - 1.0;
    float ang = ign * 6.2831853;
    vec3 rotRand = normalize(vec3(cos(ang) * noiseVec.x - sin(ang) * noiseVec.y,
                                  sin(ang) * noiseVec.x + cos(ang) * noiseVec.y, 0.0));
    vec3 tangent = normalize(rotRand - normal * dot(rotRand, normal));
    vec3 bitangent = cross(normal, tangent);
    mat3 TBN = mat3(tangent, bitangent, normal);

    float radius = max(u_Post.ssaoParams.x, 0.1);
    float bias = u_Post.ssaoParams.y;
    float intensity = u_Post.ssaoParams.z;
    float occ = 0.0;
    for (int i = 0; i < 16; ++i) {
        vec3 samplePos = fragPos + (TBN * u_Post.ssaoKernel[i].xyz) * radius;
        vec4 off = u_Post.proj * vec4(samplePos, 1.0);
        if (abs(off.w) < 0.0001) continue;
        vec2 vpLoc = NdcToVpLocal(off.xy / off.w);
        vec2 sUV = ClampToVpUV(VpLocalToTexUV(vpLoc));
        float sDepth = texture(u_Tex0, sUV).r;
        if (sDepth >= 0.9999) continue;
        vec3 sViewPos = ReconstructViewPos(sUV, sDepth);
        float rangeCheck = smoothstep(0.0, 1.0, radius / (abs(fragPos.z - sViewPos.z) + 0.0005));
        occ += ((sViewPos.z >= samplePos.z + bias) ? 1.0 : 0.0) * rangeCheck;
    }
    float ao = clamp(1.0 - (occ / 16.0) * intensity, 0.0, 1.0);
    o_AO = vec4(ao, ao, ao, 1.0);
}
""")

SHADERS["SsaoBlur_FS"] = ("frag", POST_COMMON + r"""
layout(location = 0) in vec2 v_UV;
layout(location = 0) out vec4 o_AO;

void main() {
    vec2 texUV = ClampToVpUV(v_UV);
    vec2 texel = u_Push.texelAndMode.xy;
    float cDepth = texture(u_Tex1, texUV).r;
    if (cDepth >= 0.9998) { o_AO = vec4(1.0); return; }
    vec3 cNorm = normalize(texture(u_Tex2, texUV).rgb * 2.0 - 1.0);

    float sumAO = 0.0;
    float sumW = 0.0;
    for (int x = -2; x <= 2; ++x) {
        for (int y = -2; y <= 2; ++y) {
            vec2 sUV = ClampToVpUV(texUV + vec2(float(x), float(y)) * texel);
            float sAO = texture(u_Tex0, sUV).r;
            float sDepth = texture(u_Tex1, sUV).r;
            vec3 sNorm = normalize(texture(u_Tex2, sUV).rgb * 2.0 - 1.0);
            float dW = exp(-abs(cDepth - sDepth) * 400.0);
            float nW = pow(max(dot(cNorm, sNorm), 0.0), 8.0);
            float kW = exp(-float(x * x + y * y) * 0.18);
            float w = dW * nW * kW + 0.0001;
            sumAO += sAO * w;
            sumW += w;
        }
    }
    float finalAO = clamp(sumAO / max(sumW, 0.0001), 0.0, 1.0);
    o_AO = vec4(finalAO, finalAO, finalAO, 1.0);
}
""")

SHADERS["Ssr_FS"] = ("frag", POST_COMMON + r"""
layout(location = 0) in vec2 v_UV;
layout(location = 0) out vec4 o_SSR;

void main() {
    vec2 texUV = ClampToVpUV(v_UV);
    float depth = texture(u_Tex0, texUV).r;
    if (depth >= 0.9998) { o_SSR = vec4(0.0); return; }

    vec4 normRough = texture(u_Tex1, texUV);
    float roughness = normRough.a;
    if (roughness > 0.72) { o_SSR = vec4(0.0); return; }

    vec3 viewPos = ReconstructViewPos(texUV, depth);
    vec3 worldNormal = normalize(normRough.rgb * 2.0 - 1.0);
    vec3 viewNormal = normalize(mat3(u_Post.view) * worldNormal);
    vec3 viewDir = normalize(viewPos);
    vec3 reflectDir = normalize(reflect(viewDir, viewNormal));

    float dither = texture(u_Tex3, gl_FragCoord.xy * 0.25).r;
    int maxSteps = clamp(int(u_Post.ssrParams.y + 0.5), 16, 48);
    float stepSize = max(u_Post.ssrParams.z, 0.08);
    float thickness = max(u_Post.ssrParams.w, 0.15);

    vec3 curPos = viewPos + reflectDir * (stepSize * (0.65 + dither * 0.6));
    vec2 hitUV = vec2(0.0);
    bool hit = false;
    float finalDiff = 0.0;
    vec2 vpMin = VpMinUV();
    vec2 vpMax = VpMaxUV();

    for (int i = 0; i < maxSteps; ++i) {
        vec4 p = u_Post.proj * vec4(curPos, 1.0);
        if (abs(p.w) < 0.0001) break;
        vec2 sUV = VpLocalToTexUV(NdcToVpLocal(p.xy / p.w));
        if (sUV.x <= vpMin.x || sUV.x >= vpMax.x || sUV.y <= vpMin.y || sUV.y >= vpMax.y) break;

        float sDepth = texture(u_Tex0, sUV).r;
        float curThick = max(thickness, stepSize * 1.75);
        if (sDepth < 0.9998) {
            vec3 sViewPos = ReconstructViewPos(sUV, sDepth);
            float diff = sViewPos.z - curPos.z;
            if (diff >= 0.0 && diff < curThick) {
                hit = true;
                hitUV = sUV;
                finalDiff = diff;
                vec3 aPos = curPos - reflectDir * stepSize;
                vec3 bPos = curPos;
                for (int b = 0; b < 5; ++b) {
                    vec3 mPos = 0.5 * (aPos + bPos);
                    vec4 pm = u_Post.proj * vec4(mPos, 1.0);
                    vec2 mUV = ClampToVpUV(VpLocalToTexUV(NdcToVpLocal(pm.xy / pm.w)));
                    float md = texture(u_Tex0, mUV).r;
                    vec3 mv = ReconstructViewPos(mUV, md);
                    float mdiff = mv.z - mPos.z;
                    if (mdiff >= 0.0 && mdiff < curThick) {
                        bPos = mPos; hitUV = mUV; finalDiff = mdiff;
                    } else {
                        aPos = mPos;
                    }
                }
                break;
            }
        }
        curPos += reflectDir * stepSize;
        stepSize *= 1.055;
    }

    if (!hit) { o_SSR = vec4(0.0); return; }

    vec3 hitWorldN = normalize(texture(u_Tex1, hitUV).rgb * 2.0 - 1.0);
    vec3 hitViewN = normalize(mat3(u_Post.view) * hitWorldN);
    float edgeHitFade = smoothstep(0.02, 0.22, clamp(-dot(reflectDir, hitViewN), 0.0, 1.0));
    float maxThickFade = max(thickness, stepSize * 1.75);
    float thicknessFade = 1.0 - smoothstep(maxThickFade * 0.45, maxThickFade * 1.15, finalDiff);
    vec2 vpLocHit = TexUVToVpLocal(hitUV);
    vec2 border = smoothstep(vec2(0.0), vec2(0.12), vpLocHit) * (1.0 - smoothstep(vec2(0.88), vec2(1.0), vpLocHit));
    float screenFade = clamp(border.x * border.y, 0.0, 1.0);

    float NoV = max(dot(viewNormal, -viewDir), 0.0);
    float fresnel = 0.04 + 0.96 * pow(1.0 - NoV, 5.0);
    float camFade = clamp(1.0 - max(dot(-viewDir, reflectDir), 0.0), 0.0, 1.0);
    float smoothness = 1.0 - smoothstep(0.08, 0.72, roughness);

    vec3 reflCol = min(texture(u_Tex2, hitUV).rgb, vec3(8.0));
    float weight = screenFade * camFade * edgeHitFade * thicknessFade * smoothness;
    o_SSR = vec4(reflCol * fresnel, clamp(weight, 0.0, 1.0));
}
""")

SHADERS["SsrBlur_FS"] = ("frag", POST_COMMON + r"""
layout(location = 0) in vec2 v_UV;
layout(location = 0) out vec4 o_SSR;

void main() {
    vec2 texUV = ClampToVpUV(v_UV);
    vec2 texel = u_Push.texelAndMode.xy;
    vec4 centerSSR = texture(u_Tex0, texUV);
    float cDepth = texture(u_Tex1, texUV).r;
    if (cDepth >= 0.9998) { o_SSR = vec4(0.0); return; }
    vec4 normRough = texture(u_Tex2, texUV);
    vec3 cNorm = normalize(normRough.rgb * 2.0 - 1.0);
    float blurRadius = mix(0.85, 2.0, clamp(normRough.a, 0.0, 1.0));

    vec4 total = vec4(0.0);
    float sumW = 0.0;
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            vec2 sUV = ClampToVpUV(texUV + vec2(float(x), float(y)) * texel * blurRadius);
            vec4 sSSR = texture(u_Tex0, sUV);
            float sDepth = texture(u_Tex1, sUV).r;
            vec3 sNorm = normalize(texture(u_Tex2, sUV).rgb * 2.0 - 1.0);
            float w = exp(-abs(cDepth - sDepth) * 350.0) * pow(max(dot(cNorm, sNorm), 0.0), 8.0) + 0.001;
            total += sSSR * w;
            sumW += w;
        }
    }
    o_SSR = (sumW > 0.001) ? (total / sumW) : centerSSR;
}
""")

SHADERS["TaaResolve_FS"] = ("frag", POST_COMMON + r"""
layout(location = 0) in vec2 v_UV;
layout(location = 0) out vec4 o_Color;

vec3 RGBToYCoCg(vec3 rgb) {
    return vec3(
         0.25 * rgb.r + 0.5 * rgb.g + 0.25 * rgb.b,
         0.5  * rgb.r               - 0.5  * rgb.b,
        -0.25 * rgb.r + 0.5 * rgb.g - 0.25 * rgb.b
    );
}

vec3 YCoCgToRGB(vec3 ycocg) {
    float y  = ycocg.x;
    float co = ycocg.y;
    float cg = ycocg.z;
    return max(vec3(y + co - cg, y + cg, y - co - cg), vec3(0.0));
}

void main() {
    // u_Tex0 = Curr HDR, u_Tex1 = Prev History HDR, u_Tex2 = Velocity RG16F, u_Tex3 = Depth
    vec2 texel = u_Post.fbSize.zw;
    vec2 uv = gl_FragCoord.xy * texel;
    vec3 curr = texture(u_Tex0, uv).rgb;
    if (u_Push.texelAndMode.z < 0.5 || u_Post.taaParams.x < 0.5) {
        o_Color = vec4(curr, 1.0);
        return;
    }

    // Closest-depth 3x3 velocity dilation for clean thin silhouettes
    vec2 bestVelUV = uv;
    float bestDepth = texture(u_Tex3, uv).r;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            if (x == 0 && y == 0) continue;
            vec2 sUV = ClampToVpUV(uv + vec2(float(x), float(y)) * texel);
            float d = texture(u_Tex3, sUV).r;
            if (d < bestDepth) { bestDepth = d; bestVelUV = sUV; }
        }
    }

    vec2 velVp = texture(u_Tex2, bestVelUV).rg;
    vec2 vpLoc = TexUVToVpLocal(uv);
    vec2 prevVpLoc = vpLoc - velVp;
    if (prevVpLoc.x <= 0.0 || prevVpLoc.x >= 1.0 || prevVpLoc.y <= 0.0 || prevVpLoc.y >= 1.0) {
        o_Color = vec4(curr, 1.0);
        return;
    }

    vec2 prevUV = ClampToVpUV(VpLocalToTexUV(prevVpLoc));
    vec3 history = texture(u_Tex1, prevUV).rgb;

    // 3x3 neighborhood YCoCg variance clipping
    vec3 m1 = vec3(0.0);
    vec3 m2 = vec3(0.0);
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec2 sUV = ClampToVpUV(uv + vec2(float(x), float(y)) * texel);
            vec3 c = RGBToYCoCg(texture(u_Tex0, sUV).rgb);
            m1 += c;
            m2 += c * c;
        }
    }
    vec3 mu = m1 / 9.0;
    vec3 sigma = sqrt(max(m2 / 9.0 - mu * mu, vec3(0.0)));
    float gamma = mix(1.45, 0.90, clamp(length(velVp) * 28.0, 0.0, 1.0));
    vec3 minC = mu - gamma * sigma;
    vec3 maxC = mu + gamma * sigma;

    vec3 histY = RGBToYCoCg(history);
    histY = clamp(histY, minC, maxC);
    vec3 clippedHist = YCoCgToRGB(histY);

    float lumCurr = dot(curr, vec3(0.2126, 0.7152, 0.0722));
    float lumHist = dot(clippedHist, vec3(0.2126, 0.7152, 0.0722));
    float unbiasedDiff = abs(lumCurr - lumHist) / max(lumCurr, max(lumHist, 0.2));
    float blendFactor = clamp(mix(0.08, 0.28, unbiasedDiff), 0.06, 0.35);

    o_Color = vec4(mix(clippedHist, curr, blendFactor), 1.0);
}
""")

SHADERS["BloomDown_FS"] = ("frag", POST_COMMON + r"""
layout(location = 0) in vec2 v_UV;
layout(location = 0) out vec4 o_Color;

vec3 Prefilter(vec3 c, float threshold, float knee) {
    float br = max(c.r, max(c.g, c.b));
    float soft = br - threshold + knee;
    soft = clamp(soft, 0.0, 2.0 * knee);
    soft = soft * soft / max(4.0 * knee, 0.00001);
    float contrib = max(soft, br - threshold) / max(br, 0.00001);
    return min(c * clamp(contrib, 0.0, 1.0), vec3(16.0));
}

void main() {
    vec2 uv = ClampToVpUV(v_UV);
    vec2 e = u_Push.texelAndMode.xy;
    vec3 a = texture(u_Tex0, ClampToVpUV(uv + vec2(-2.0 * e.x,  2.0 * e.y))).rgb;
    vec3 b = texture(u_Tex0, ClampToVpUV(uv + vec2( 0.0,        2.0 * e.y))).rgb;
    vec3 c = texture(u_Tex0, ClampToVpUV(uv + vec2( 2.0 * e.x,  2.0 * e.y))).rgb;
    vec3 d = texture(u_Tex0, ClampToVpUV(uv + vec2(-1.0 * e.x,  1.0 * e.y))).rgb;
    vec3 g = texture(u_Tex0, ClampToVpUV(uv + vec2( 1.0 * e.x,  1.0 * e.y))).rgb;
    vec3 f = texture(u_Tex0, ClampToVpUV(uv + vec2(-2.0 * e.x,  0.0))).rgb;
    vec3 h = texture(u_Tex0, uv).rgb;
    vec3 i = texture(u_Tex0, ClampToVpUV(uv + vec2( 2.0 * e.x,  0.0))).rgb;
    vec3 j = texture(u_Tex0, ClampToVpUV(uv + vec2(-1.0 * e.x, -1.0 * e.y))).rgb;
    vec3 k = texture(u_Tex0, ClampToVpUV(uv + vec2( 1.0 * e.x, -1.0 * e.y))).rgb;
    vec3 l = texture(u_Tex0, ClampToVpUV(uv + vec2(-2.0 * e.x, -2.0 * e.y))).rgb;
    vec3 m = texture(u_Tex0, ClampToVpUV(uv + vec2( 0.0,       -2.0 * e.y))).rgb;
    vec3 n = texture(u_Tex0, ClampToVpUV(uv + vec2( 2.0 * e.x, -2.0 * e.y))).rgb;

    vec3 down = h * 0.125 + (a + c + l + n) * 0.03125 + (b + f + i + m) * 0.0625 + (d + g + j + k) * 0.125;
    if (u_Push.texelAndMode.z < 0.5) {
        down = Prefilter(down, u_Post.bloomParams.x, u_Post.bloomParams.y);
    }
    o_Color = vec4(max(down, vec3(0.0)), 1.0);
}
""")

SHADERS["BloomUp_FS"] = ("frag", POST_COMMON + r"""
layout(location = 0) in vec2 v_UV;
layout(location = 0) out vec4 o_Color;

void main() {
    vec2 uv = ClampToVpUV(v_UV);
    vec2 r = u_Push.texelAndMode.xy * u_Push.texelAndMode.w;
    vec3 s = vec3(0.0);
    s += texture(u_Tex0, ClampToVpUV(uv + vec2(-r.x,  r.y))).rgb * 1.0;
    s += texture(u_Tex0, ClampToVpUV(uv + vec2( 0.0,  r.y))).rgb * 2.0;
    s += texture(u_Tex0, ClampToVpUV(uv + vec2( r.x,  r.y))).rgb * 1.0;
    s += texture(u_Tex0, ClampToVpUV(uv + vec2(-r.x,  0.0))).rgb * 2.0;
    s += texture(u_Tex0, uv).rgb                                 * 4.0;
    s += texture(u_Tex0, ClampToVpUV(uv + vec2( r.x,  0.0))).rgb * 2.0;
    s += texture(u_Tex0, ClampToVpUV(uv + vec2(-r.x, -r.y))).rgb * 1.0;
    s += texture(u_Tex0, ClampToVpUV(uv + vec2( 0.0, -r.y))).rgb * 2.0;
    s += texture(u_Tex0, ClampToVpUV(uv + vec2( r.x, -r.y))).rgb * 1.0;
    o_Color = vec4(s / 16.0, 1.0);
}
""")

SHADERS["AaaComposite_FS"] = ("frag", POST_COMMON + r"""
layout(location = 0) in vec2 v_UV;
layout(location = 0) out vec4 o_Color;

vec3 RRTAndODTFit(vec3 v) {
    vec3 a = v * (v + 0.0245786) - 0.000090537;
    vec3 b = v * (0.983729 * v + 0.4329510) + 0.238081;
    return a / b;
}

vec3 ACESFilm(vec3 color) {
    const mat3 ACESInputMat = mat3(
        0.59719, 0.07600, 0.02840,
        0.35458, 0.90834, 0.13383,
        0.04823, 0.01566, 0.83777
    );
    const mat3 ACESOutputMat = mat3(
         1.60475, -0.10208, -0.00327,
        -0.53108,  1.10813, -0.07276,
        -0.07367, -0.00605,  1.07602
    );
    vec3 ap1 = ACESInputMat * max(color, vec3(0.0));
    vec3 fitted = RRTAndODTFit(ap1);
    return clamp(ACESOutputMat * fitted, 0.0, 1.0);
}

// Troy Sobotka AgX Filmic Punchy (linear-in -> linear-out, rich deep shadows & clean highlight desaturation)
vec3 AgXDefaultContrastApprox(vec3 x) {
    vec3 x2 = x * x;
    vec3 x4 = x2 * x2;
    return + 15.5   * x4 * x2
           - 40.14  * x4 * x
           + 31.96  * x4
           - 6.868  * x2 * x
           + 0.4298 * x2
           + 0.1191 * x
           - 0.00232;
}

vec3 AgXFilm(vec3 val) {
    const mat3 agxMat = mat3(
        0.842479062253094,  0.0423282422610123, 0.0423756549057051,
        0.0784335999999992, 0.878468636469772,  0.0784336,
        0.0792237451477643, 0.0791661274605434, 0.879142973793104
    );
    const mat3 agxMatInv = mat3(
         1.19687900512017,   -0.0528968517574562, -0.0529716355144438,
        -0.0980208811401368,  1.15190312990417,   -0.0980434501171241,
        -0.0990297440797205, -0.0989611768448433,  1.15107367264116
    );
    const float minEv = -12.47393;
    const float maxEv =   4.026069;
    val = max(val, vec3(1e-6));
    val = agxMat * val;
    val = clamp(log2(max(val, vec3(1e-6))), minEv, maxEv);
    val = (val - minEv) / (maxEv - minEv);
    val = AgXDefaultContrastApprox(val);
    val = agxMatInv * val;
    // Convert AgX display-encoded [0..1] back to linear with AgX Punchy film look & perceptual vibrance
    // (enriches muted architectural bricks, painted wood, stone & foliage without oversaturating neon lights)
    val = pow(max(val, vec3(0.0)), vec3(2.2));
    val = pow(max(val, vec3(0.0)), vec3(1.16));
    float luma = dot(val, vec3(0.2126, 0.7152, 0.0722));
    float maxC = max(val.r, max(val.g, val.b));
    float minC = min(val.r, min(val.g, val.b));
    float satAmt = (maxC - minC) / max(maxC, 0.001);
    float vibGain = mix(1.34, 1.14, smoothstep(0.25, 0.85, satAmt));
    val = mix(vec3(luma), val, vibGain);
    return clamp(val, 0.0, 1.0);
}

vec3 ReinhardTonemap(vec3 x) {
    return clamp(max(x, vec3(0.0)) / (max(x, vec3(0.0)) + vec3(1.0)), 0.0, 1.0);
}

vec3 Uncharted2Partial(vec3 x) {
    const float A = 0.15, B = 0.50, C = 0.10, D = 0.20, E = 0.02, F = 0.30;
    return ((x * (A * x + C * B) + D * E) / (x * (A * x + B) + D * F)) - E / F;
}

vec3 Uncharted2Tonemap(vec3 x) {
    return clamp(Uncharted2Partial(max(x, vec3(0.0)) * 2.0) / Uncharted2Partial(vec3(11.2)), 0.0, 1.0);
}

float HexBlade(vec2 p, float r) {
    vec2 q = abs(p);
    float d = max(q.x * 0.866025 + q.y * 0.5, q.y);
    return smoothstep(r, r * 0.58, d);
}

float LensDonut(vec2 p, float r, float w) {
    float d = abs(length(p) - r);
    return smoothstep(w, w * 0.25, d);
}

float SampleShadowOccRay(vec3 wp) {
    vec4 ls = u_Post.lightViewProj * vec4(wp, 1.0);
    vec3 proj = ls.xyz / max(ls.w, 0.0001);
    vec2 suv = proj.xy * 0.5 + 0.5;
    if (proj.z <= 0.0 || proj.z >= 1.0 || suv.x <= 0.0 || suv.x >= 1.0 || suv.y <= 0.0 || suv.y >= 1.0) {
        return 1.0;
    }
    float d = texture(u_ShadowMap, suv).r;
    return (proj.z - 0.0025 <= d) ? 1.0 : 0.0;
}

float ScreenContactShadow(vec2 uv, vec3 viewP, float sceneDepth) {
    float str = clamp(u_Post.taaParams.z, 0.0, 1.0);
    if (str <= 0.01 || sceneDepth >= 0.9998) return 1.0;
    vec3 worldN = normalize(texture(u_Tex1, uv).rgb * 2.0 - 1.0);
    vec3 viewN = normalize(mat3(u_Post.view) * worldN);
    vec3 viewSun = normalize(mat3(u_Post.view) * normalize(u_Post.sunDir_Intensity.xyz));
    float NdotL = dot(viewN, viewSun);
    if (NdotL <= 0.08) return 1.0;
    float rayLen = clamp(-viewP.z * 0.018, 0.08, 0.38);
    vec3 startViewP = viewP + viewN * clamp(-viewP.z * 0.0035, 0.008, 0.045);
    const int CSTEPS = 8;
    float occ = 0.0;
    for (int i = 0; i < CSTEPS; ++i) {
        float t = ((float(i) + 0.5) / float(CSTEPS)) * rayLen;
        vec3 sp = startViewP + viewSun * t;
        vec4 cp = u_Post.proj * vec4(sp, 1.0);
        if (abs(cp.w) < 0.0001) continue;
        vec2 sUV = VpLocalToTexUV(NdcToVpLocal(cp.xy / cp.w));
        if (sUV.x <= 0.0 || sUV.x >= 1.0 || sUV.y <= 0.0 || sUV.y >= 1.0) break;
        float sd = texture(u_Tex2, ClampToVpUV(sUV)).r;
        if (sd < 0.9998) {
            vec3 sv = ReconstructViewPos(ClampToVpUV(sUV), sd);
            float diff = sv.z - sp.z;
            float minThick = 0.032 + t * 0.25;
            if (diff > minThick && diff < 0.22) {
                occ = max(occ, (1.0 - float(i) / float(CSTEPS)) * smoothstep(minThick, minThick + 0.03, diff));
            }
        }
    }
    return 1.0 - occ * str * 0.45;
}

float Hash21Post(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

void main() {
    vec2 texel = u_Post.fbSize.zw;
    vec2 vpLoc = (u_Push.extraParams.z > 0.5 && u_Push.extraParams.w > 0.5)
        ? clamp((gl_FragCoord.xy - u_Push.extraParams.xy) / u_Push.extraParams.zw, vec2(0.0), vec2(1.0))
        : TexUVToVpLocal(gl_FragCoord.xy * texel);
    vec2 uv = ClampToVpUV(VpLocalToTexUV(vpLoc));
    float fsrUpscaleRatio = (u_Push.extraParams.z > 0.5) ? clamp(u_Push.extraParams.z / max(u_Post.vpRect.z, 1.0), 1.0, 3.0) : 1.0;
    float sceneDepth = texture(u_Tex2, uv).r;

    // 1. Chromatic Aberration + Bokeh Depth-of-Field (distant horizon) + RCAS/CAS Micro-Sharpening
    float ca = u_Post.fogColor_Ca.w;
    vec3 sceneColor;
    if (ca > 0.0001) {
        vec2 dir = vpLoc - vec2(0.5);
        vec2 off = dir * dot(dir, dir) * ca * 2.0;
        sceneColor.r = texture(u_Tex0, ClampToVpUV(uv - off)).r;
        sceneColor.g = texture(u_Tex0, uv).g;
        sceneColor.b = texture(u_Tex0, ClampToVpUV(uv + off)).b;
    } else {
        sceneColor = texture(u_Tex0, uv).rgb;
    }

    vec3 viewP = ReconstructViewPos(uv, sceneDepth);
    float viewDist = max(-viewP.z, 0.1);

    if (u_Post.dofParams.x > 0.5 && sceneDepth < 0.9997) {
        float focusDist = u_Post.dofParams.x;
        float focalRange = max(u_Post.dofParams.y, 4.0);
        float coc = clamp((viewDist - focusDist) / focalRange, 0.0, 1.0);
        float blurPx = coc * u_Post.dofParams.z;
        if (blurPx > 0.18) {
            vec3 dofAcc = sceneColor;
            float wSum = 1.0;
            const vec2 kBokeh[8] = vec2[](
                vec2( 1.0,  0.0), vec2(-0.766,  0.643), vec2( 0.174, -0.985), vec2( 0.500,  0.866),
                vec2(-0.940, -0.342), vec2( 0.940, -0.342), vec2(-0.174,  0.985), vec2(-0.500, -0.866)
            );
            for (int i = 0; i < 8; ++i) {
                float r = (0.35 + 0.65 * (float(i) / 7.0)) * blurPx;
                vec2 sUV = ClampToVpUV(uv + kBokeh[i] * texel * r);
                float sd = texture(u_Tex2, sUV).r;
                if (sd < 0.9997) {
                    dofAcc += texture(u_Tex0, sUV).rgb;
                    wSum += 1.0;
                }
            }
            sceneColor = mix(sceneColor, dofAcc / wSum, clamp(coc * 0.75, 0.0, 0.75));
        }
    }

    if (sceneDepth < 0.9998) {
        // Gentle halo-free luminance-clamped CAS micro-sharpening (prevents HDR edge ringing & static sparkle)
        float sharpGain = clamp(0.04 + u_Post.dofParams.w * 0.08 + (fsrUpscaleRatio - 1.0) * 0.06, 0.03, 0.14);
        vec3 cN = texture(u_Tex0, ClampToVpUV(uv + vec2(0.0, -texel.y))).rgb;
        vec3 cS = texture(u_Tex0, ClampToVpUV(uv + vec2(0.0,  texel.y))).rgb;
        vec3 cW = texture(u_Tex0, ClampToVpUV(uv + vec2(-texel.x, 0.0))).rgb;
        vec3 cE = texture(u_Tex0, ClampToVpUV(uv + vec2( texel.x, 0.0))).rgb;
        vec3 minCol = min(sceneColor, min(min(cN, cS), min(cW, cE)));
        vec3 maxCol = max(sceneColor, max(max(cN, cS), max(cW, cE)));
        vec3 amp = clamp(min(minCol, max(vec3(1.2) - maxCol, vec3(0.001))) / max(maxCol, vec3(0.001)), 0.0, 1.0);
        amp = sqrt(amp);
        vec3 w = -amp * sharpGain;
        vec3 sharpened = max((sceneColor + (cN + cS + cW + cE) * w) / (vec3(1.0) + 4.0 * w), vec3(0.0));
        sceneColor = clamp(sharpened, sceneColor * 0.85, sceneColor * 1.15 + vec3(0.02));
    }

    // 2. Multi-Bounce Colored GTAO + Screen-Space Contact Shadows + Half-Res Compute SSGI
    float finalAO = 1.0;
    if (u_Post.ssaoParams.z > 0.001 && sceneDepth < 0.9998) {
        float rawAO = texture(u_Tex3, uv).r;
        float ssao = clamp(pow(rawAO, max(u_Post.ssaoParams.w * 1.05, 0.65)), 0.08, 1.0);
        float contactShadow = ScreenContactShadow(uv, viewP, sceneDepth);
        ssao *= mix(1.0, contactShadow, 0.65);
        finalAO = ssao;

        vec3 chroma = clamp(sceneColor / max(max(sceneColor.r, max(sceneColor.g, sceneColor.b)), 0.05), 0.0, 1.0);
        vec3 a =  2.0404 * chroma - 0.3324;
        vec3 b = -4.7951 * chroma + 0.6417;
        vec3 c =  2.7552 * chroma + 0.6903;
        vec3 multiBounceAO = max(vec3(ssao), ((ssao * a + b) * ssao + c) * ssao);

        float lum = dot(sceneColor, vec3(0.2126, 0.7152, 0.0722));
        float aoWeight = clamp(1.0 - lum * 0.30, 0.35, 0.95);
        sceneColor *= mix(vec3(1.0), multiBounceAO, aoWeight);
    }

    if (u_Post.ssgiParams.x > 0.001 && sceneDepth < 0.9997) {
        vec4 ssgi = texture(u_SsgiTex, uv);
        float ssgiStr = clamp(u_Post.ssgiParams.x, 0.0, 2.0);
        vec3 surfChroma = clamp(sceneColor / max(max(sceneColor.r, max(sceneColor.g, sceneColor.b)), 0.14), vec3(0.16), vec3(1.0));
        vec3 bounceTint = mix(vec3(0.25), surfChroma, 0.75);
        sceneColor += min(max(ssgi.rgb, vec3(0.0)), vec3(1.5)) * bounceTint * (0.14 * ssgiStr * mix(0.32, 1.0, finalAO));
    }

    // 3. Screen-Space Reflections
    if (u_Post.ssrParams.x > 0.001) {
        vec4 ssr = texture(u_Tex4, uv);
        sceneColor += ssr.rgb * ssr.a * u_Post.ssrParams.x;
    }

    // 4. 3D Froxel Volumetric Fog (160x90x32, 3-Cascade CSM + 64 Lights) + Smooth Analytic Local Haze
    vec3 rayWorld = vec3(0.0);
    {
        float godRayStrength = u_Post.volumetricParams.x;
        if (godRayStrength > 0.001 && sceneDepth < 0.9999) {
            float froxelLinZ = clamp(viewDist, 0.1, 120.0);
            float froxelZ = clamp(log(froxelLinZ / 0.1) / log(120.0 / 0.1), 0.0, 1.0);
            vec4 vol = texture(u_VolumetricFog, vec3(clamp(vpLoc, vec2(0.002), vec2(0.998)), froxelZ));
            float trans = clamp(vol.a, 0.68, 1.0);
            vec3 inScatter = min(max(vol.rgb, vec3(0.0)), vec3(3.0));
            sceneColor = sceneColor * trans + inScatter * clamp(godRayStrength * 0.55, 0.0, 0.78);
        }

        vec3 camPos = u_Post.cameraPos_Time.xyz;
        vec3 worldP = (u_Post.invView * vec4(viewP, 1.0)).xyz;
        vec3 toFrag = worldP - camPos;
        float distFrag = length(toFrag);
        vec3 rayDir = toFrag / max(distFrag, 0.0001);
        float maxRayDist = min(distFrag, 64.0);

        if (u_Push.texelAndMode.w < 0.5 && godRayStrength > 0.001 && maxRayDist > 0.5) {
            // Fallback analytic ray-sphere volumetric scattering only when 3D froxel fog is disabled
            uint volLights = min(u_PostLights.clusterMeta.x, 16u);
            float fogDens = clamp(godRayStrength, 0.18, 1.25);
            if (volLights > 0u && fogDens > 0.001) {
                vec3 localHaze = vec3(0.0);
                const float kMidpoints[3] = float[](0.18, 0.50, 0.82);
                for (uint li = 0u; li < volLights; ++li) {
                    vec3 lp = u_PostLights.lights[li].posRadius.xyz;
                    float r = max(u_PostLights.lights[li].posRadius.w, 0.25);
                    vec3 oc = lp - camPos;
                    float tClosest = clamp(dot(oc, rayDir), 0.0, maxRayDist);
                    vec3 pClosest = camPos + rayDir * tClosest;
                    vec3 dVec = lp - pClosest;
                    float dMin2 = dot(dVec, dVec);
                    if (dMin2 >= r * r) continue;

                    float halfSpan = sqrt(r * r - dMin2);
                    float t0 = max(0.0, tClosest - halfSpan);
                    float t1 = min(maxRayDist, tClosest + halfSpan);
                    float span = t1 - t0;
                    if (span <= 0.05) continue;

                    vec3 lAccum = vec3(0.0);
                    float dt = span * 0.333333;
                    for (int s = 0; s < 3; ++s) {
                        float t = t0 + kMidpoints[s] * span;
                        vec3 sp = camPos + rayDir * t;
                        float dL = length(lp - sp);
                        float att = clamp(1.0 - dL / r, 0.0, 1.0);
                        att = (att * att) / (1.0 + 0.45 * dL * dL);
                        if (u_PostLights.lights[li].spotParams.y > 0.5) {
                            vec3 pL = normalize(sp - lp);
                            float theta = dot(pL, normalize(u_PostLights.lights[li].dirInner.xyz));
                            att *= clamp((theta - u_PostLights.lights[li].spotParams.x) /
                                         max(u_PostLights.lights[li].dirInner.w - u_PostLights.lights[li].spotParams.x, 0.001), 0.0, 1.0);
                        }
                        float hFog = exp(-max(sp.y + 0.5, 0.0) * 0.14);
                        lAccum += vec3(att * hFog);
                    }
                    vec3 lCol = u_PostLights.lights[li].colorIntensity.rgb * u_PostLights.lights[li].colorIntensity.w;
                    localHaze += lCol * lAccum * dt;
                }
                float nearFade = smoothstep(2.0, 6.5, maxRayDist);
                rayWorld += localHaze * (0.007 * fogDens * nearFade * clamp(godRayStrength, 0.2, 1.1));
            }
        }
    }

    // 5. Dual-Filter 5-Mip Bloom & Optical Solar Glare
    vec3 bloomColor = texture(u_Tex5, uv).rgb * u_Post.bloomParams.z;
    vec3 lensFlare = vec3(0.0);
    if (u_Post.sunScreen_On.z > 0.5) {
        vec2 sunUV = u_Post.sunScreen_On.xy;
        float visSum = 0.0;
        for (int ox = -1; ox <= 1; ++ox) {
            for (int oy = -1; oy <= 1; ++oy) {
                vec2 sUV = ClampToVpUV(sunUV + vec2(float(ox), float(oy)) * texel * 6.0);
                visSum += (texture(u_Tex2, sUV).r >= 0.9998) ? 1.0 : 0.0;
            }
        }
        float sunVis = visSum / 9.0;
        vec2 sunLoc = TexUVToVpLocal(sunUV);
        vec2 edgeD = abs(sunLoc - vec2(0.5));
        float totalVis = sunVis * (1.0 - smoothstep(0.42, 0.72, max(edgeD.x, edgeD.y)));
        if (totalVis > 0.001) {
            vec2 toSun = vpLoc - sunLoc;
            float aspect = max(u_Post.vpRect.z / max(u_Post.vpRect.w, 1.0), 0.5);
            float distSun = length(toSun * vec2(aspect, 1.0));
            float coreGlow = exp(-distSun * 6.5) * 0.36;
            float wideGlow = exp(-distSun * 1.9) * 0.11;
            float anamorphic = exp(-abs(toSun.y) * 32.0) * exp(-abs(toSun.x) * 4.5) * 0.12;
            float ang = atan(toSun.y, toSun.x);
            float rays = pow(abs(cos(ang * 5.0)), 26.0) * exp(-distSun * 5.0) * 0.18;
            vec2 axis = vec2(0.5) - sunLoc;
            float g1 = HexBlade((vpLoc - (sunLoc + axis * 0.72)) * vec2(aspect, 1.0), 0.05) * 0.12;
            float g2 = HexBlade((vpLoc - (sunLoc + axis * 1.35)) * vec2(aspect, 1.0), 0.085) * 0.09;
            float g3 = LensDonut((vpLoc - (sunLoc + axis * 1.85)) * vec2(aspect, 1.0), 0.15, 0.032) * 0.07;
            vec3 sunTone = mix(u_Post.sunColor_Tod.rgb, vec3(1.0, 0.92, 0.78), 0.45);
            lensFlare = (coreGlow + wideGlow + anamorphic + rays + g1 + g2 + g3) * sunTone * totalVis * 0.45;
        }
    }

    float autoExp = (u_Post.ssgiParams.y > 0.5 && u_AutoExposure.activeFlag > 0.5)
        ? clamp(u_AutoExposure.adaptedExposure, exp2(u_Post.ssgiParams.z), exp2(u_Post.ssgiParams.w))
        : 1.0;
    vec3 hdr = (sceneColor + rayWorld + bloomColor + lensFlare) * (u_Post.sunScreen_On.w * autoExp);
    int tmMode = int(u_Push.texelAndMode.z + 0.5);
    vec3 mapped;
    if (tmMode == 4) {
        mapped = AgXFilm(hdr);
    } else if (tmMode == 1) {
        mapped = ReinhardTonemap(hdr);
    } else if (tmMode == 2) {
        mapped = Uncharted2Tonemap(hdr);
    } else if (tmMode == 3) {
        mapped = clamp(hdr, 0.0, 1.0);
    } else {
        mapped = ACESFilm(hdr);
    }

    // 6. Color Grading + Grain + Vignette + sRGB S-Curve
    float luma = dot(mapped, vec3(0.2126, 0.7152, 0.0722));
    vec3 shadowTint = vec3(0.95, 0.98, 1.05) * (1.0 - smoothstep(0.0, 0.45, luma));
    vec3 highTint   = vec3(1.12, 1.03, 0.90) * smoothstep(0.55, 1.0, luma);
    mapped *= mix(vec3(1.0), shadowTint, u_Post.gradeParams.x);
    mapped *= mix(vec3(1.0), highTint,   u_Post.gradeParams.y);
    float gray = dot(mapped, vec3(0.2126, 0.7152, 0.0722));
    mapped = clamp(mix(vec3(gray), mapped, u_Post.gradeParams.z), 0.0, 1.0);

    float grain = Hash21Post(gl_FragCoord.xy + fract(u_Post.cameraPos_Time.w * 7.13));
    mapped += (grain - 0.5) * u_Post.volumetricParams.w * ((1.0 - pow(luma, 0.75)) * 0.85 + 0.15);

    if (u_Post.bloomParams.w > 0.001) {
        float vDist = length((vpLoc - vec2(0.5)) * vec2(1.0, 0.92));
        float vig = smoothstep(0.92, 0.25, vDist * (1.0 + u_Post.bloomParams.w * 0.65));
        mapped *= mix(0.86, 1.0, vig);
    }

    vec3 srgb = pow(clamp(mapped, 0.0, 1.0), vec3(1.0 / 2.2));
    float cStr = clamp((u_Post.gradeParams.w - 1.0) * 0.65, -0.35, 0.35);
    srgb = clamp(srgb + cStr * (srgb * srgb * (3.0 - 2.0 * srgb) - srgb), 0.0, 1.0);
    o_Color = vec4(srgb, 1.0);
}
""")

SHADERS["HiZGen_CS"] = ("comp", r"""#version 450
layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

layout(set = 0, binding = 0) uniform sampler2D u_SrcDepth;
layout(set = 0, binding = 1, r32f) writeonly uniform image2D u_DstHiZ;

layout(push_constant) uniform HiZGenPush {
    uvec4 params; // x=dstW, y=dstH, z=srcW, w=srcH
} u_Push;

void main() {
    ivec2 dst = ivec2(gl_GlobalInvocationID.xy);
    if (dst.x >= int(u_Push.params.x) || dst.y >= int(u_Push.params.y)) {
        return;
    }

    ivec2 maxSrc = ivec2(max(1u, u_Push.params.z) - 1u, max(1u, u_Push.params.w) - 1u);
    ivec2 base = dst * 2;
    float d00 = texelFetch(u_SrcDepth, clamp(base + ivec2(0, 0), ivec2(0), maxSrc), 0).r;
    float d10 = texelFetch(u_SrcDepth, clamp(base + ivec2(1, 0), ivec2(0), maxSrc), 0).r;
    float d01 = texelFetch(u_SrcDepth, clamp(base + ivec2(0, 1), ivec2(0), maxSrc), 0).r;
    float d11 = texelFetch(u_SrcDepth, clamp(base + ivec2(1, 1), ivec2(0), maxSrc), 0).r;
    float m = max(max(d00, d10), max(d01, d11));

    if ((u_Push.params.z & 1u) != 0u && dst.x + 1 == int(u_Push.params.x)) {
        float d20 = texelFetch(u_SrcDepth, clamp(base + ivec2(2, 0), ivec2(0), maxSrc), 0).r;
        float d21 = texelFetch(u_SrcDepth, clamp(base + ivec2(2, 1), ivec2(0), maxSrc), 0).r;
        m = max(m, max(d20, d21));
    }
    if ((u_Push.params.w & 1u) != 0u && dst.y + 1 == int(u_Push.params.y)) {
        float d02 = texelFetch(u_SrcDepth, clamp(base + ivec2(0, 2), ivec2(0), maxSrc), 0).r;
        float d12 = texelFetch(u_SrcDepth, clamp(base + ivec2(1, 2), ivec2(0), maxSrc), 0).r;
        m = max(m, max(d02, d12));
    }
    imageStore(u_DstHiZ, dst, vec4(m, 0.0, 0.0, 1.0));
}
""")

SHADERS["HiZCull_CS"] = ("comp", r"""#version 450
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

struct CullItem {
    vec4  centerRadius;
    uvec4 drawTemplate;
};

struct DrawIndexedIndirectCmd {
    uint indexCount;
    uint instanceCount;
    uint firstIndex;
    int  vertexOffset;
    uint firstInstance;
};

layout(std430, set = 0, binding = 0) readonly buffer HiZCullInputSSBO {
    mat4  prevViewProj;
    vec4  frustumPlanes[6];
    vec4  camForward_NearZ;
    vec4  vpNorm;
    uvec4 meta;     // x=itemCount, y=hiZW, z=hiZH, w=hiZMipCount
    vec4  flags;    // x=hiZEnable(0/1), y=depthBias, z=frustumEnable(0/1), w=0
    CullItem items[2048];
} u_Cull;

layout(set = 0, binding = 1) uniform sampler2D u_HiZPyramid;

layout(std430, set = 0, binding = 2) writeonly buffer IndirectCmdSSBO {
    DrawIndexedIndirectCmd cmds[2048];
} u_OutCmds;

layout(std430, set = 0, binding = 3) buffer HiZStatsSSBO {
    uint visibleCount;
    uint culledCount;
} u_Stats;

void main() {
    uint idx = gl_GlobalInvocationID.x;
    if (idx >= u_Cull.meta.x) {
        return;
    }

    CullItem it = u_Cull.items[idx];
    vec3 center = it.centerRadius.xyz;
    float radius = it.centerRadius.w;
    bool visible = (radius >= 0.0 && it.drawTemplate.x > 0u);

    // 1. GPU 6-Plane Camera Frustum Culling
    if (visible && u_Cull.flags.z > 0.5) {
        for (int p = 0; p < 6; ++p) {
            vec4 pl = u_Cull.frustumPlanes[p];
            if (dot(pl.xyz, center) + pl.w < -radius) {
                visible = false;
                break;
            }
        }
    }

    // 2. GPU Hierarchical-Z Occlusion Culling (conservative screen AABB vs max depth mip)
    if (visible && u_Cull.flags.x > 0.5 && radius > 0.05 && radius < 24.0) {
        vec3 fwd = u_Cull.camForward_NearZ.xyz;
        float fwdLen = length(fwd);
        fwd = (fwdLen > 0.0001) ? (fwd / fwdLen) : vec3(0.0, 0.0, -1.0);
        vec3 nearestWorld = center - fwd * radius;
        vec4 clipNear = u_Cull.prevViewProj * vec4(nearestWorld, 1.0);
        vec4 clipCenter = u_Cull.prevViewProj * vec4(center, 1.0);
        if (clipNear.w > 0.15 && clipCenter.w > 0.15) {
            float p00 = abs(u_Cull.prevViewProj[0][0]);
            float p11 = abs(u_Cull.prevViewProj[1][1]);
            vec2 ndcCenter = clipCenter.xy / clipCenter.w;
            vec2 ndcHalf = vec2((radius * max(p00, 0.25)) / clipNear.w,
                                (radius * max(p11, 0.25)) / clipNear.w);

            // Vulkan negative viewport height: vpLoc.y = 0.5 - ndc.y * 0.5
            vec2 vpLocCenter = vec2(ndcCenter.x * 0.5 + 0.5, 0.5 - ndcCenter.y * 0.5);
            vec2 vpHalf = ndcHalf * 0.5;
            vec2 vpMin = vpLocCenter - vpHalf;
            vec2 vpMax = vpLocCenter + vpHalf;

            if (vpMin.x > 0.02 && vpMin.y > 0.02 && vpMax.x < 0.98 && vpMax.y < 0.98) {
                float minZ = clipNear.z / clipNear.w;
                if (minZ > 0.001 && minZ < 1.0) {
                    vec2 uvMin = u_Cull.vpNorm.xy + vpMin * u_Cull.vpNorm.zw;
                    vec2 uvMax = u_Cull.vpNorm.xy + vpMax * u_Cull.vpNorm.zw;
                    vec2 pxSize = (uvMax - uvMin) * vec2(float(u_Cull.meta.y), float(u_Cull.meta.z));
                    float maxDim = max(pxSize.x, pxSize.y);
                    float lod = clamp(ceil(log2(max(maxDim, 1.0))), 0.0, float(max(u_Cull.meta.w, 1u) - 1u));
                    float d0 = textureLod(u_HiZPyramid, vec2(uvMin.x, uvMin.y), lod).r;
                    float d1 = textureLod(u_HiZPyramid, vec2(uvMax.x, uvMin.y), lod).r;
                    float d2 = textureLod(u_HiZPyramid, vec2(uvMin.x, uvMax.y), lod).r;
                    float d3 = textureLod(u_HiZPyramid, vec2(uvMax.x, uvMax.y), lod).r;
                    float maxHiZ = max(max(d0, d1), max(d2, d3));
                    if (minZ > maxHiZ + u_Cull.flags.y) {
                        visible = false;
                    }
                }
            }
        }
    }

    u_OutCmds.cmds[idx].indexCount    = it.drawTemplate.x;
    u_OutCmds.cmds[idx].instanceCount = visible ? 1u : 0u;
    u_OutCmds.cmds[idx].firstIndex    = it.drawTemplate.y;
    u_OutCmds.cmds[idx].vertexOffset  = int(it.drawTemplate.z);
    u_OutCmds.cmds[idx].firstInstance = it.drawTemplate.w;

    if (visible) {
        atomicAdd(u_Stats.visibleCount, 1u);
    } else {
        atomicAdd(u_Stats.culledCount, 1u);
    }
}
""")

SHADERS["ParticleEmit_CS"] = ("comp", r"""#version 450
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

struct GpuParticle {
    vec4 posLife;
    vec4 velMaxLife;
    vec4 color;
    vec4 params;
};

layout(std430, set = 0, binding = 0) buffer ParticleBuffer {
    GpuParticle particles[65536];
} u_Particles;

struct DrawIndirectCmd {
    uint vertexCount;
    uint instanceCount;
    uint firstVertex;
    uint firstInstance;
};

layout(std430, set = 0, binding = 1) buffer IndirectDrawBuffer {
    DrawIndirectCmd cmd;
    uint aliveCount;
    uint emitCursor;
    uint pad0;
    uint pad1;
} u_Indirect;

layout(push_constant) uniform EmitPush {
    vec4 spawnPosRadius;
    vec4 baseVelSpread;
    vec4 spawnColor;
    vec4 spawnParams;
    uvec4 emitMeta;
} u_Emit;

uint PCGHash(uint seed) {
    uint state = seed * 747796405u + 2891336453u;
    uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

float RandomFloat(inout uint seed) {
    seed = PCGHash(seed);
    return float(seed) * (1.0 / 4294967296.0);
}

void main() {
    uint idx = gl_GlobalInvocationID.x;
    if (idx >= u_Emit.emitMeta.x) return;

    uint seed = u_Emit.emitMeta.z + idx * 1973u;
    float r1 = RandomFloat(seed) * 2.0 - 1.0;
    float r2 = RandomFloat(seed) * 2.0 - 1.0;
    float r3 = RandomFloat(seed) * 2.0 - 1.0;
    vec3 dir = vec3(r1, r2, r3);
    float dLen = length(dir);
    dir = (dLen > 0.001) ? (dir / dLen) : vec3(0.0, 1.0, 0.0);

    float posJitter = RandomFloat(seed) * u_Emit.spawnPosRadius.w;
    vec3 pos = u_Emit.spawnPosRadius.xyz + dir * posJitter;

    float speedSpread = (RandomFloat(seed) * 2.0 - 1.0) * u_Emit.baseVelSpread.w;
    vec3 vel = u_Emit.baseVelSpread.xyz + dir * speedSpread;

    float lifeJitter = u_Emit.spawnParams.y * (0.8 + 0.4 * RandomFloat(seed));
    float sizeJitter = u_Emit.spawnParams.x * (0.85 + 0.3 * RandomFloat(seed));

    uint slot = atomicAdd(u_Indirect.emitCursor, 1u) % u_Emit.emitMeta.y;

    u_Particles.particles[slot].posLife    = vec4(pos, lifeJitter);
    u_Particles.particles[slot].velMaxLife = vec4(vel, lifeJitter);
    u_Particles.particles[slot].color      = u_Emit.spawnColor;
    u_Particles.particles[slot].params     = vec4(sizeJitter, float(seed), u_Emit.spawnParams.z, u_Emit.spawnParams.w);
}
""")

SHADERS["ParticleSim_CS"] = ("comp", r"""#version 450
layout(local_size_x = 256, local_size_y = 1, local_size_z = 1) in;

struct GpuParticle {
    vec4 posLife;
    vec4 velMaxLife;
    vec4 color;
    vec4 params;
};

layout(std430, set = 0, binding = 0) buffer ParticleBuffer {
    GpuParticle particles[65536];
} u_Particles;

struct DrawIndirectCmd {
    uint vertexCount;
    uint instanceCount;
    uint firstVertex;
    uint firstInstance;
};

layout(std430, set = 0, binding = 1) buffer IndirectDrawBuffer {
    DrawIndirectCmd cmd;
    uint aliveCount;
    uint emitCursor;
    uint pad0;
    uint pad1;
} u_Indirect;

layout(std430, set = 0, binding = 2) writeonly buffer AliveIndicesBuffer {
    uint aliveIndices[65536];
} u_Alive;

layout(push_constant) uniform SimPush {
    vec4 timeParams;
    vec4 windParams;
} u_Sim;

vec3 FastNoise3D(vec3 p) {
    return sin(p.xyz * 1.7 + p.yzx * 2.3 + vec3(0.0, 1.5, 3.1));
}

vec3 CurlNoise(vec3 p) {
    const float e = 0.1;
    vec3 dx = vec3(e, 0.0, 0.0);
    vec3 dy = vec3(0.0, e, 0.0);
    vec3 dz = vec3(0.0, 0.0, e);

    vec3 p_x0 = FastNoise3D(p - dx);
    vec3 p_x1 = FastNoise3D(p + dx);
    vec3 p_y0 = FastNoise3D(p - dy);
    vec3 p_y1 = FastNoise3D(p + dy);
    vec3 p_z0 = FastNoise3D(p - dz);
    vec3 p_z1 = FastNoise3D(p + dz);

    float x = (p_y1.z - p_y0.z) - (p_z1.y - p_z0.y);
    float y = (p_z1.x - p_z0.x) - (p_x1.z - p_x0.z);
    float z = (p_x1.y - p_x0.y) - (p_y1.x - p_y0.x);
    return vec3(x, y, z) / (2.0 * e);
}

void main() {
    uint idx = gl_GlobalInvocationID.x;
    uint maxP = uint(u_Sim.windParams.w);
    if (idx >= maxP) return;

    GpuParticle p = u_Particles.particles[idx];
    if (p.posLife.w <= 0.0) return;

    float dt = u_Sim.timeParams.x;
    p.posLife.w -= dt;

    if (p.posLife.w > 0.0) {
        p.velMaxLife.y -= p.params.z * dt;

        vec3 curl = CurlNoise(p.posLife.xyz * 0.25 + vec3(u_Sim.timeParams.y * 0.1)) * u_Sim.timeParams.z;
        vec3 totalVel = p.velMaxLife.xyz + u_Sim.windParams.xyz + curl;

        p.velMaxLife.xyz *= clamp(1.0 - u_Sim.timeParams.w * dt, 0.0, 1.0);
        p.posLife.xyz += totalVel * dt;

        u_Particles.particles[idx] = p;

        uint outSlot = atomicAdd(u_Indirect.cmd.instanceCount, 1u);
        if (outSlot < maxP) {
            u_Alive.aliveIndices[outSlot] = idx;
        }
    } else {
        p.posLife.w = -1.0;
        u_Particles.particles[idx] = p;
    }
}
""")

SHADERS["GpuParticle_VS"] = ("vert", r"""#version 450
layout(location = 0) out vec2 v_UV;
layout(location = 1) out vec4 v_Color;

struct GpuParticle {
    vec4 posLife;
    vec4 velMaxLife;
    vec4 color;
    vec4 params;
};

layout(std430, set = 0, binding = 0) readonly buffer ParticleBuffer {
    GpuParticle particles[65536];
} u_Particles;

layout(std430, set = 0, binding = 2) readonly buffer AliveIndicesBuffer {
    uint aliveIndices[65536];
} u_Alive;

layout(push_constant) uniform ParticlePush {
    mat4 viewProj;
    vec4 camRight;
    vec4 camUp;
} u_Push;

const vec2 kQuadCorners[6] = vec2[](
    vec2(-0.5, -0.5), vec2( 0.5, -0.5), vec2( 0.5,  0.5),
    vec2(-0.5, -0.5), vec2( 0.5,  0.5), vec2(-0.5,  0.5)
);

const vec2 kQuadUVs[6] = vec2[](
    vec2(0.0, 1.0), vec2(1.0, 1.0), vec2(1.0, 0.0),
    vec2(0.0, 1.0), vec2(1.0, 0.0), vec2(0.0, 0.0)
);

void main() {
    uint vertIdx = gl_VertexIndex % 6;
    uint particleSlot = u_Alive.aliveIndices[gl_InstanceIndex];
    GpuParticle p = u_Particles.particles[particleSlot];

    float lifeNorm = clamp(p.posLife.w / max(p.velMaxLife.w, 0.001), 0.0, 1.0);
    float fade = lifeNorm * (2.0 - lifeNorm);

    vec3 camRight = u_Push.camRight.xyz;
    vec3 camUp    = u_Push.camUp.xyz;

    vec2 corner = kQuadCorners[vertIdx] * p.params.x;
    vec3 worldPos = p.posLife.xyz + camRight * corner.x + camUp * corner.y;

    gl_Position = u_Push.viewProj * vec4(worldPos, 1.0);
    v_UV = kQuadUVs[vertIdx];
    v_Color = vec4(p.color.rgb, p.color.a * fade);
}
""")

SHADERS["GpuParticle_FS"] = ("frag", r"""#version 450
layout(location = 0) in vec2 v_UV;
layout(location = 1) in vec4 v_Color;
layout(location = 0) out vec4 o_Color;

void main() {
    vec2 p = v_UV - vec2(0.5);
    float dist = length(p) * 2.0;
    if (dist > 1.0) discard;

    float radialAlpha = clamp(1.0 - dist * dist, 0.0, 1.0);
    radialAlpha = radialAlpha * radialAlpha;

    o_Color = vec4(v_Color.rgb, v_Color.a * radialAlpha);
}
""")

SHADERS["Gtao_CS"] = ("comp", r"""#version 450
layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(set = 0, binding = 0) uniform sampler2D u_HdrDepth;
layout(set = 0, binding = 1) uniform sampler2D u_HdrNormal;
layout(set = 0, binding = 2, rgba16f) uniform writeonly image2D u_OutAO;

layout(std140, set = 0, binding = 3) uniform PostUBO {
    mat4 proj;
    mat4 invProj;
    mat4 view;
    mat4 invView;
    mat4 lightViewProj;
    vec4 cameraPos_Time;
    vec4 sunDir_Intensity;
    vec4 sunColor_Tod;
    vec4 sunScreen_On;
    vec4 vpRect;
    vec4 fbSize;
    vec4 ssaoParams;
    vec4 ssrParams;
    vec4 bloomParams;
    vec4 gradeParams;
    vec4 volumetricParams;
    vec4 fogColor_Ca;
    vec4 dofParams;
    vec4 taaParams;
    vec4 ssgiParams;
    vec4 ssaoKernel[16];
} u_Post;

layout(push_constant) uniform GtaoPush {
    vec4 screenParams; // xy = 1/aoW, 1/aoH; zw = aoW, aoH
} u_Gtao;

vec2 VpMinUV() { return (u_Post.vpRect.xy + vec2(0.5)) * u_Post.fbSize.zw; }
vec2 VpMaxUV() { return (u_Post.vpRect.xy + max(u_Post.vpRect.zw, vec2(1.0)) - vec2(0.5)) * u_Post.fbSize.zw; }
vec2 ClampToVpUV(vec2 uv) { return clamp(uv, VpMinUV(), VpMaxUV()); }
vec2 TexUVToVpLocal(vec2 texUV) { return (texUV * u_Post.fbSize.xy - u_Post.vpRect.xy) / max(u_Post.vpRect.zw, vec2(1.0)); }
vec2 VpLocalToNdc(vec2 vpLoc) { return vec2(vpLoc.x * 2.0 - 1.0, 1.0 - vpLoc.y * 2.0); }

vec3 ReconstructViewPos(vec2 texUV, float depth) {
    vec2 ndcXY = VpLocalToNdc(TexUVToVpLocal(texUV));
    vec4 viewPos = u_Post.invProj * vec4(ndcXY, depth, 1.0);
    return viewPos.xyz / max(abs(viewPos.w), 0.00001) * (viewPos.w >= 0.0 ? 1.0 : -1.0);
}

float InterleavedGradientNoise(vec2 screenPos) {
    return fract(52.9829189 * fract(dot(screenPos, vec2(0.06711056, 0.00583715))));
}

float IntegrateHorizonArc(float h1, float h2, float n) {
    float cosN = cos(n);
    float sinN = sin(n);
    float a1 = -cos(2.0 * h1 - n) + cosN + 2.0 * h1 * sinN;
    float a2 = -cos(2.0 * h2 - n) + cosN + 2.0 * h2 * sinN;
    return 0.25 * (a1 + a2);
}

void main() {
    ivec2 pixelCoord = ivec2(gl_GlobalInvocationID.xy);
    if (pixelCoord.x >= int(u_Gtao.screenParams.z) || pixelCoord.y >= int(u_Gtao.screenParams.w)) return;

    vec2 texUV = ClampToVpUV((vec2(pixelCoord) + 0.5) * u_Gtao.screenParams.xy);
    float depth = texture(u_HdrDepth, texUV).r;
    if (depth >= 0.9998) {
        imageStore(u_OutAO, pixelCoord, vec4(1.0));
        return;
    }

    vec3 viewPos = ReconstructViewPos(texUV, depth);
    vec3 worldN = texture(u_HdrNormal, texUV).rgb * 2.0 - 1.0;
    vec3 viewN = normalize(mat3(u_Post.view) * worldN);
    vec3 viewDir = normalize(-viewPos);

    float radiusWorld = max(u_Post.ssaoParams.x, 0.15);
    float bias = u_Post.ssaoParams.y;
    float intensity = max(u_Post.ssaoParams.z, 0.0);

    float projScale = abs(u_Post.proj[1][1]) * u_Post.vpRect.w * 0.25;
    float radiusPx = clamp((radiusWorld * projScale) / max(-viewPos.z, 0.15), 3.0, 48.0);
    float invFalloffSq = 1.0 / max(radiusWorld * radiusWorld * 2.25, 0.05);

    float ign = InterleavedGradientNoise(vec2(pixelCoord) + vec2(mod(u_Post.taaParams.w, 64.0) * 5.588238));
    float angleOffset = ign * 3.14159265;
    float stepJitter = fract(ign * 7.31) * 0.5 + 0.5;

    const int NUM_SLICES = 3;
    const int NUM_STEPS = 4;
    vec2 stepUVScale = u_Post.fbSize.zw * 2.0; // half-res texel -> full-res UV step
    float visibilitySum = 0.0;

    for (int s = 0; s < NUM_SLICES; ++s) {
        float phi = angleOffset + float(s) * (3.14159265 / float(NUM_SLICES));
        vec2 dir2D = vec2(cos(phi), sin(phi));
        vec3 sliceDir = vec3(dir2D.x, -dir2D.y, 0.0);
        vec3 orthoDir = sliceDir - dot(sliceDir, viewDir) * viewDir;
        vec3 axis = normalize(cross(sliceDir, viewDir));
        vec3 projN = viewN - axis * dot(viewN, axis);
        float projNLen = length(projN);
        if (projNLen < 0.001) {
            visibilitySum += 1.0;
            continue;
        }
        float cosN = clamp(dot(projN / projNLen, viewDir), -1.0, 1.0);
        float signN = (dot(orthoDir, projN) >= 0.0) ? 1.0 : -1.0;
        float nAng = signN * acos(cosN);

        float cosH1 = -1.0;
        float cosH2 = -1.0;

        for (int step = 1; step <= NUM_STEPS; ++step) {
            float frac = (float(step) - 0.5 + stepJitter * 0.45) / float(NUM_STEPS);
            float r = max(frac * frac * radiusPx, 1.0);
            vec2 offUV = dir2D * (r * stepUVScale);

            vec2 uv1 = ClampToVpUV(texUV + offUV);
            float d1 = texture(u_HdrDepth, uv1).r;
            if (d1 < 0.9998) {
                vec3 p1 = ReconstructViewPos(uv1, d1);
                vec3 diff1 = p1 - viewPos;
                float distSq1 = dot(diff1, diff1);
                if (distSq1 > bias * bias && distSq1 < radiusWorld * radiusWorld * 4.0) {
                    float falloff1 = clamp(1.0 - distSq1 * invFalloffSq, 0.0, 1.0);
                    float hCos1 = dot(diff1, viewDir) * inversesqrt(distSq1);
                    cosH1 = max(cosH1, mix(-1.0, hCos1, falloff1));
                }
            }

            vec2 uv2 = ClampToVpUV(texUV - offUV);
            float d2 = texture(u_HdrDepth, uv2).r;
            if (d2 < 0.9998) {
                vec3 p2 = ReconstructViewPos(uv2, d2);
                vec3 diff2 = p2 - viewPos;
                float distSq2 = dot(diff2, diff2);
                if (distSq2 > bias * bias && distSq2 < radiusWorld * radiusWorld * 4.0) {
                    float falloff2 = clamp(1.0 - distSq2 * invFalloffSq, 0.0, 1.0);
                    float hCos2 = dot(diff2, viewDir) * inversesqrt(distSq2);
                    cosH2 = max(cosH2, mix(-1.0, hCos2, falloff2));
                }
            }
        }

        float h1 = nAng + max(-acos(clamp(cosH2, -1.0, 1.0)) - nAng, -1.5707963);
        float h2 = nAng + min( acos(clamp(cosH1, -1.0, 1.0)) - nAng,  1.5707963);
        visibilitySum += projNLen * clamp(IntegrateHorizonArc(h1, h2, nAng), 0.0, 1.0);
    }

    float rawVis = clamp(visibilitySum / float(NUM_SLICES), 0.0, 1.0);
    float ao = clamp(1.0 - (1.0 - rawVis) * clamp(intensity * 0.92, 0.0, 2.0), 0.08, 1.0);
    imageStore(u_OutAO, pixelCoord, vec4(ao, ao, ao, 1.0));
}
""")

SHADERS["VolumetricInject_CS"] = ("comp", r"""#version 450
layout(local_size_x = 8, local_size_y = 8, local_size_z = 4) in;

layout(set = 0, binding = 0) uniform sampler2DArray u_CsmShadowMap;
layout(set = 0, binding = 1, rgba16f) uniform writeonly image3D u_FroxelInject;

struct PointLight {
    vec4 posRadius;
    vec4 colorIntensity;
    vec4 dirInner;
    vec4 spotParams;
};

layout(std430, set = 0, binding = 2) readonly buffer ClusterLightsSSBO {
    uvec4 clusterMeta;
    vec4 clusterVp;
    vec4 clusterZParams;
    PointLight lights[256];
} u_ClusterLights;

layout(std140, set = 0, binding = 3) uniform SceneUBO {
    mat4 view;
    mat4 proj;
    mat4 viewProj;
    mat4 invViewProj;
    mat4 prevViewProj;
    mat4 currViewProjUnjittered;
    mat4 lightViewProjCascades[3];
    mat4 spotLightViewProj;
    vec4 cameraPos_Time;
    vec4 sunDir_Intensity;
    vec4 sunColor_Tod;
    vec4 ambientColor_Sky;
    vec4 skyZenith_FogDensity;
    vec4 skyHorizon_FogFalloff;
    vec4 fogColor_BaseHeight;
    vec4 playerPos_Lumen;
    vec4 shadowParams;
    vec4 waterShallow_Time;
    vec4 waterDeep_Extra;
    vec4 cascadeSplits_SpotIdx;
    vec4 jitter_Dof_Sss;
    vec4 terrainLayerTints[4];
    vec4 lightProbeMin_Intensity;
    vec4 lightProbeMax_Pad;
    PointLight lights[8];
} u_Scene;

layout(push_constant) uniform VolumetricPush {
    vec4 fogParams;
    vec4 zParams;
} u_Vol;

float HenyeyGreenstein(float cosTheta, float g) {
    float g2 = g * g;
    return (1.0 - g2) / (4.0 * 3.14159265 * pow(max(1.0 + g2 - 2.0 * g * cosTheta, 0.01), 1.5));
}

float SampleCascadeShadow(vec3 worldPos, float linearZ) {
    int cascade = 2;
    if (linearZ < u_Scene.cascadeSplits_SpotIdx.x) cascade = 0;
    else if (linearZ < u_Scene.cascadeSplits_SpotIdx.y) cascade = 1;

    vec4 ls = u_Scene.lightViewProjCascades[cascade] * vec4(worldPos, 1.0);
    vec3 proj = ls.xyz / max(ls.w, 0.0001);
    vec2 uv = proj.xy * 0.5 + 0.5;
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0 || proj.z < 0.0 || proj.z > 1.0) {
        return 1.0;
    }
    float mapDepth = texture(u_CsmShadowMap, vec3(uv, float(cascade))).r;
    return (proj.z <= mapDepth + 0.002) ? 1.0 : 0.0;
}

void main() {
    ivec3 id = ivec3(gl_GlobalInvocationID.xyz);
    if (id.x >= 160 || id.y >= 90 || id.z >= 32) return;

    float zNear = u_Vol.zParams.x;
    float zFar  = u_Vol.zParams.y;

    float sliceNorm = (float(id.z) + 0.5) / 32.0;
    float linearZ = zNear * pow(zFar / zNear, sliceNorm);

    vec2 uv = (vec2(id.xy) + 0.5) / vec2(160.0, 90.0);
    vec2 ndc = vec2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
    float camNear = max(u_ClusterLights.clusterZParams.x, 0.05);
    float camFar  = max(u_ClusterLights.clusterZParams.y, camNear + 1.0);
    vec4 nearH = u_Scene.invViewProj * vec4(ndc, 0.0, 1.0);
    vec4 farH  = u_Scene.invViewProj * vec4(ndc, 1.0, 1.0);
    vec3 pNear = nearH.xyz / max(abs(nearH.w), 0.0001);
    vec3 pFar  = farH.xyz  / max(abs(farH.w),  0.0001);
    float rayT = clamp((linearZ - camNear) / max(camFar - camNear, 0.001), 0.0, 1.0);
    vec3 worldPos = mix(pNear, pFar, rayT);

    float heightFog = exp(-max(worldPos.y - u_Vol.fogParams.z, 0.0) * max(u_Vol.fogParams.y, 0.01));
    float density = max(u_Vol.fogParams.x, 0.0) * heightFog;

    vec3 camToVoxel = normalize(worldPos - u_Scene.cameraPos_Time.xyz);
    float cosTheta = dot(camToVoxel, normalize(u_Scene.sunDir_Intensity.xyz));
    float phase = HenyeyGreenstein(cosTheta, u_Vol.fogParams.w);

    float shadow = SampleCascadeShadow(worldPos, linearZ);
    float nearFade = smoothstep(1.8, 7.5, linearZ);
    vec3 sunLight = u_Scene.sunColor_Tod.rgb * (u_Scene.sunDir_Intensity.w * phase * shadow * 0.52 * nearFade);
    vec3 ambientFog = (u_Scene.fogColor_BaseHeight.rgb * 0.011 + u_Scene.ambientColor_Sky.rgb * 0.007) * nearFade;

    vec3 localLight = vec3(0.0);
    float localNearFade = smoothstep(2.4, 7.5, linearZ);
    uint numLights = min(u_ClusterLights.clusterMeta.x, 64u);
    for (uint i = 0u; i < numLights; ++i) {
        vec3 lPos = u_ClusterLights.lights[i].posRadius.xyz;
        float lRadius = max(u_ClusterLights.lights[i].posRadius.w, 0.1);
        vec3 toLight = lPos - worldPos;
        float dist = length(toLight);
        if (dist < lRadius) {
            float atten = clamp(1.0 - (dist / lRadius), 0.0, 1.0);
            atten = (atten * atten) / (1.0 + 0.55 * dist * dist);
            vec3 lDir = toLight / max(dist, 0.001);
            if (u_ClusterLights.lights[i].spotParams.y > 0.5) {
                float theta = dot(-lDir, normalize(u_ClusterLights.lights[i].dirInner.xyz));
                atten *= clamp((theta - u_ClusterLights.lights[i].spotParams.x) /
                               max(u_ClusterLights.lights[i].dirInner.w - u_ClusterLights.lights[i].spotParams.x, 0.001), 0.0, 1.0);
            }
            float localCos = dot(camToVoxel, lDir);
            float localPhase = HenyeyGreenstein(localCos, 0.42);
            localLight += u_ClusterLights.lights[i].colorIntensity.rgb * (u_ClusterLights.lights[i].colorIntensity.w * atten * localPhase * 0.08 * localNearFade);
        }
    }

    vec3 inScattering = (sunLight + ambientFog + localLight) * density;
    float extinction = density;

    imageStore(u_FroxelInject, id, vec4(inScattering, extinction));
}
""")

SHADERS["VolumetricAccum_CS"] = ("comp", r"""#version 450
layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(set = 0, binding = 0, rgba16f) uniform readonly image3D u_FroxelInject;
layout(set = 0, binding = 1, rgba16f) uniform writeonly image3D u_FroxelAccum;

layout(push_constant) uniform AccumPush {
    vec4 zParams;
} u_Accum;

void main() {
    ivec2 rayCoord = ivec2(gl_GlobalInvocationID.xy);
    if (rayCoord.x >= 160 || rayCoord.y >= 90) return;

    float zNear = u_Accum.zParams.x;
    float zFar  = u_Accum.zParams.y;

    vec3 accumScattering = vec3(0.0);
    float accumTransmittance = 1.0;

    for (int z = 0; z < 32; ++z) {
        vec4 voxel = imageLoad(u_FroxelInject, ivec3(rayCoord, z));
        vec3 inScattering = voxel.rgb;
        float extinction = voxel.a;

        float z0 = (z == 0) ? zNear : (zNear * pow(zFar / zNear, float(z) / 32.0));
        float z1 = zNear * pow(zFar / zNear, float(z + 1) / 32.0);
        float stepLength = z1 - z0;

        float stepTransmittance = exp(-extinction * stepLength);
        vec3 integratedLight = inScattering * ((1.0 - stepTransmittance) / max(extinction, 0.0001));

        accumScattering += integratedLight * accumTransmittance;
        accumTransmittance *= stepTransmittance;

        imageStore(u_FroxelAccum, ivec3(rayCoord, z), vec4(accumScattering, accumTransmittance));
    }
}
""")

SHADERS["MeshletCull_CS"] = ("comp", r"""#version 450
layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

struct MeshletClusterGpu {
    vec4 boundsCenterRadius;
    vec4 coneAxisCutoff;
    uvec4 drawParams;
};

layout(std430, set = 0, binding = 0) readonly buffer MeshletInputSSBO {
    mat4 viewProj;
    mat4 prevViewProj;
    vec4 frustumPlanes[6];
    vec4 cameraPos_Time;
    vec4 hiZParams;        // x=hiZW, y=hiZH, z=maxMip, w=hiZEnable(0/1)
    vec4 vpNorm;           // x=vpX/hdrW, y=vpY/hdrH, z=vpW/hdrW, w=vpH/hdrH
    vec4 camForward_NearZ; // xyz=camFwd, w=nearZ
    uvec4 meta;            // x=totalMeshlets, y=frustumEnable, z=coneEnable, w=reserved
    MeshletClusterGpu clusters[];
} u_Meshlets;

struct VkDrawIndexedIndirectCommand {
    uint indexCount;
    uint instanceCount;
    uint firstIndex;
    int  vertexOffset;
    uint firstInstance;
};

layout(std430, set = 0, binding = 1) writeonly buffer IndirectCmdSSBO {
    VkDrawIndexedIndirectCommand cmds[];
} u_OutCmds;

layout(std430, set = 0, binding = 2) buffer MeshletStatsSSBO {
    uint visibleCount;
    uint culledFrustum;
    uint culledCone;
    uint culledHiZ;
} u_Stats;

layout(set = 0, binding = 3) uniform sampler2D u_HiZPyramid;

void main() {
    uint idx = gl_GlobalInvocationID.x;
    if (idx >= u_Meshlets.meta.x) return;

    MeshletClusterGpu cl = u_Meshlets.clusters[idx];
    vec3 center = cl.boundsCenterRadius.xyz;
    float radius = cl.boundsCenterRadius.w;

    bool visible = (cl.drawParams.x > 0u);

    // 1. 6-Plane Camera Frustum Culling
    if (visible && u_Meshlets.meta.y != 0u) {
        for (int p = 0; p < 6; ++p) {
            vec4 plane = u_Meshlets.frustumPlanes[p];
            if (dot(plane.xyz, center) + plane.w < -radius) {
                visible = false;
                atomicAdd(u_Stats.culledFrustum, 1u);
                break;
            }
        }
    }

    // 2. Conservative Normal Cone Backface Culling (zeux/meshoptimizer sphere-center formula)
    if (visible && u_Meshlets.meta.z != 0u && cl.coneAxisCutoff.w < 0.99) {
        vec3 toCenter = center - u_Meshlets.cameraPos_Time.xyz;
        float dist = length(toCenter);
        if (dot(toCenter, cl.coneAxisCutoff.xyz) >= cl.coneAxisCutoff.w * dist + radius) {
            visible = false;
            atomicAdd(u_Stats.culledCone, 1u);
        }
    }

    // 3. Conservative Hi-Z Occlusion Culling (matches Vulkan negative-viewport Y-flip & vpNorm)
    if (visible && u_Meshlets.hiZParams.w > 0.5 && radius > 0.05) {
        vec3 camFwd = u_Meshlets.camForward_NearZ.xyz;
        vec3 nearPt = center - camFwd * radius;
        vec4 clipNear = u_Meshlets.prevViewProj * vec4(nearPt, 1.0);
        vec4 clipCenter = u_Meshlets.prevViewProj * vec4(center, 1.0);
        if (clipNear.w > u_Meshlets.camForward_NearZ.w && clipCenter.w > 0.15) {
            vec2 ndc = clipCenter.xy / clipCenter.w;
            vec2 vpLoc = vec2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5);
            float nearDepth = clamp(clipNear.z / clipNear.w, 0.0, 1.0);
            if (vpLoc.x > 0.02 && vpLoc.x < 0.98 && vpLoc.y > 0.02 && vpLoc.y < 0.98 && nearDepth > 0.0 && nearDepth < 1.0) {
                vec2 uv = u_Meshlets.vpNorm.xy + vpLoc * u_Meshlets.vpNorm.zw;
                float screenRadius = (radius / clipCenter.w) * (u_Meshlets.hiZParams.y * u_Meshlets.vpNorm.w) * 0.5;
                float lod = clamp(ceil(log2(max(screenRadius * 2.0, 1.0))), 0.0, u_Meshlets.hiZParams.z);
                float maxDepth = textureLod(u_HiZPyramid, uv, lod).r;
                if (nearDepth > maxDepth + 0.004) {
                    visible = false;
                    atomicAdd(u_Stats.culledHiZ, 1u);
                }
            }
        }
    }

    u_OutCmds.cmds[idx].indexCount    = cl.drawParams.x;
    u_OutCmds.cmds[idx].instanceCount = visible ? 1u : 0u;
    u_OutCmds.cmds[idx].firstIndex    = cl.drawParams.y;
    u_OutCmds.cmds[idx].vertexOffset  = int(cl.drawParams.z);
    u_OutCmds.cmds[idx].firstInstance = cl.drawParams.w;

    if (visible) {
        atomicAdd(u_Stats.visibleCount, 1u);
    }
}
""")

# ==============================================================================
# PHASE 3 NEXT-GEN: HALF-RES SCREEN-SPACE GI (SSGI) + BILATERAL DENOISE
# ==============================================================================
SHADERS["Ssgi_CS"] = ("comp", r"""#version 450
layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(set = 0, binding = 0) uniform sampler2D u_HdrColor;
layout(set = 0, binding = 1) uniform sampler2D u_HdrNormal;
layout(set = 0, binding = 2) uniform sampler2D u_HdrDepth;
layout(set = 0, binding = 3) uniform sampler2D u_HdrVelocity;
layout(set = 0, binding = 4) uniform sampler2D u_SsgiPrev;
layout(set = 0, binding = 5, rgba16f) uniform writeonly image2D u_OutSsgi;

layout(std140, set = 0, binding = 6) uniform PostUBO {
    mat4 proj;
    mat4 invProj;
    mat4 view;
    mat4 invView;
    mat4 lightViewProj;
    vec4 cameraPos_Time;
    vec4 sunDir_Intensity;
    vec4 sunColor_Tod;
    vec4 sunScreen_On;
    vec4 vpRect;
    vec4 fbSize;
    vec4 ssaoParams;
    vec4 ssrParams;
    vec4 bloomParams;
    vec4 gradeParams;
    vec4 volumetricParams;
    vec4 fogColor_Ca;
    vec4 dofParams;
    vec4 taaParams;
    vec4 ssgiParams;
    vec4 ssaoKernel[16];
} u_Post;

layout(push_constant) uniform SsgiPush {
    vec4 screenParams; // xy = 1/halfW, 1/halfH; z = historyValid(0/1); w = frameIdx
} u_Ssgi;

vec2 VpMinUV() { return (u_Post.vpRect.xy + vec2(0.5)) * u_Post.fbSize.zw; }
vec2 VpMaxUV() { return (u_Post.vpRect.xy + max(u_Post.vpRect.zw, vec2(1.0)) - vec2(0.5)) * u_Post.fbSize.zw; }
vec2 ClampToVpUV(vec2 uv) { return clamp(uv, VpMinUV(), VpMaxUV()); }
vec2 TexUVToVpLocal(vec2 texUV) { return (texUV * u_Post.fbSize.xy - u_Post.vpRect.xy) / max(u_Post.vpRect.zw, vec2(1.0)); }
vec2 VpLocalToTexUV(vec2 vpLocalUV) { return (u_Post.vpRect.xy + vpLocalUV * u_Post.vpRect.zw) * u_Post.fbSize.zw; }
vec2 NdcToVpLocal(vec2 ndcXY) { return vec2(ndcXY.x * 0.5 + 0.5, 0.5 - ndcXY.y * 0.5); }
vec2 VpLocalToNdc(vec2 vpLoc) { return vec2(vpLoc.x * 2.0 - 1.0, 1.0 - vpLoc.y * 2.0); }

vec3 ReconstructViewPos(vec2 texUV, float depth) {
    vec2 ndcXY = VpLocalToNdc(TexUVToVpLocal(texUV));
    vec4 viewPos = u_Post.invProj * vec4(ndcXY, depth, 1.0);
    return viewPos.xyz / max(abs(viewPos.w), 0.00001) * (viewPos.w >= 0.0 ? 1.0 : -1.0);
}

float InterleavedGradientNoise(vec2 p) {
    return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715))));
}

void main() {
    ivec2 px = ivec2(gl_GlobalInvocationID.xy);
    ivec2 outSize = imageSize(u_OutSsgi);
    if (px.x >= outSize.x || px.y >= outSize.y) return;

    vec2 texUV = (vec2(px) + 0.5) * u_Ssgi.screenParams.xy;
    vec2 vpLoc = TexUVToVpLocal(texUV);
    if (vpLoc.x < 0.0 || vpLoc.x > 1.0 || vpLoc.y < 0.0 || vpLoc.y > 1.0) {
        imageStore(u_OutSsgi, px, vec4(0.0));
        return;
    }

    vec2 clampedUV = ClampToVpUV(texUV);
    float depth = texture(u_HdrDepth, clampedUV).r;
    if (depth >= 0.9997) {
        imageStore(u_OutSsgi, px, vec4(0.0));
        return;
    }

    vec3 viewPos = ReconstructViewPos(clampedUV, depth);
    vec3 worldN = normalize(texture(u_HdrNormal, clampedUV).rgb * 2.0 - 1.0);
    vec3 viewN = normalize(mat3(u_Post.view) * worldN);

    // Orthonormal tangent basis around view-space surface normal
    vec3 up = (abs(viewN.z) < 0.999) ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
    vec3 tangent = normalize(cross(up, viewN));
    vec3 bitangent = cross(viewN, tangent);

    float frameRot = fract(u_Ssgi.screenParams.w * 0.61803399);
    float baseIgn = InterleavedGradientNoise(vec2(px) + vec2(frameRot * 37.0, frameRot * 71.0));
    float baseAngle = baseIgn * 6.2831853;

    const int NUM_RAYS = 4;
    const int NUM_STEPS = 5;
    float viewDist = max(-viewPos.z, 0.2);
    float maxRayDist = clamp(viewDist * 0.38, 1.4, 6.0);
    vec3 rayStart = viewPos + viewN * clamp(viewDist * 0.012, 0.03, 0.16);

    vec3 accumGI = vec3(0.0);
    float hitCount = 0.0;

    for (int r = 0; r < NUM_RAYS; ++r) {
        float phi = baseAngle + (float(r) + 0.5) * (6.2831853 / float(NUM_RAYS));
        float u = clamp((float(r) + fract(baseIgn * 3.7 + float(r) * 0.37)) / float(NUM_RAYS), 0.08, 0.94);
        float cosTheta = sqrt(1.0 - u);
        float sinTheta = sqrt(u);
        vec3 localDir = vec3(cos(phi) * sinTheta, sin(phi) * sinTheta, cosTheta);
        vec3 rayDir = normalize(tangent * localDir.x + bitangent * localDir.y + viewN * localDir.z);

        float stepJitter = fract(baseIgn * 11.3 + float(r) * 0.75487766);
        for (int s = 1; s <= NUM_STEPS; ++s) {
            float frac = (float(s) - 0.5 + stepJitter * 0.45) / float(NUM_STEPS);
            float t = frac * frac * maxRayDist;
            vec3 sp = rayStart + rayDir * t;
            vec4 cp = u_Post.proj * vec4(sp, 1.0);
            if (cp.w <= 0.05) break;
            vec2 sVpLoc = NdcToVpLocal(cp.xy / cp.w);
            if (sVpLoc.x <= 0.005 || sVpLoc.x >= 0.995 || sVpLoc.y <= 0.005 || sVpLoc.y >= 0.995) break;

            vec2 sUV = ClampToVpUV(VpLocalToTexUV(sVpLoc));
            float sd = texture(u_HdrDepth, sUV).r;
            if (sd >= 0.9997) continue;

            vec3 sv = ReconstructViewPos(sUV, sd);
            float diff = sv.z - sp.z;
            float minThick = 0.04 + t * 0.08;
            float maxThick = 0.55 + t * 0.25;
            if (diff > minThick && diff < maxThick) {
                vec3 hitWorldN = normalize(texture(u_HdrNormal, sUV).rgb * 2.0 - 1.0);
                vec3 hitViewN = normalize(mat3(u_Post.view) * hitWorldN);
                float facing = smoothstep(-0.25, 0.25, dot(hitViewN, -rayDir));
                if (facing > 0.05) {
                    vec3 radiance = min(texture(u_HdrColor, sUV).rgb, vec3(4.5));
                    float distFade = 1.0 - smoothstep(maxRayDist * 0.35, maxRayDist, t);
                    accumGI += radiance * (facing * distFade);
                    hitCount += 1.0;
                }
                break;
            }
        }
    }

    vec3 currGI = accumGI / float(NUM_RAYS);
    float confidence = hitCount / float(NUM_RAYS);

    // Motion-vector temporal accumulation for smooth multi-frame convergence
    vec3 finalGI = currGI;
    if (u_Ssgi.screenParams.z > 0.5) {
        vec2 vel = texture(u_HdrVelocity, clampedUV).rg;
        vec2 prevVpLoc = vpLoc - vel;
        if (prevVpLoc.x > 0.005 && prevVpLoc.x < 0.995 && prevVpLoc.y > 0.005 && prevVpLoc.y < 0.995) {
            vec2 prevUV = ClampToVpUV(VpLocalToTexUV(prevVpLoc));
            vec3 prevGI = texture(u_SsgiPrev, prevUV).rgb;
            // Softly clamp history against sudden lighting / disocclusion jumps
            vec3 clampHi = currGI * 2.2 + vec3(0.35);
            vec3 clampLo = currGI * 0.35;
            prevGI = clamp(prevGI, clampLo, clampHi);
            float blend = clamp(mix(0.14, 0.32, clamp(length(vel) * 20.0, 0.0, 1.0)), 0.10, 0.40);
            finalGI = mix(prevGI, currGI, blend);
        }
    }

    imageStore(u_OutSsgi, px, vec4(max(finalGI, vec3(0.0)), confidence));
}
""")

SHADERS["SsgiDenoise_CS"] = ("comp", r"""#version 450
layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;

layout(set = 0, binding = 0) uniform sampler2D u_SsgiRaw;
layout(set = 0, binding = 1) uniform sampler2D u_HdrDepth;
layout(set = 0, binding = 2) uniform sampler2D u_HdrNormal;
layout(set = 0, binding = 3, rgba16f) uniform writeonly image2D u_OutSsgi;

layout(std140, set = 0, binding = 4) uniform PostUBO {
    mat4 proj;
    mat4 invProj;
    mat4 view;
    mat4 invView;
    mat4 lightViewProj;
    vec4 cameraPos_Time;
    vec4 sunDir_Intensity;
    vec4 sunColor_Tod;
    vec4 sunScreen_On;
    vec4 vpRect;
    vec4 fbSize;
    vec4 ssaoParams;
    vec4 ssrParams;
    vec4 bloomParams;
    vec4 gradeParams;
    vec4 volumetricParams;
    vec4 fogColor_Ca;
    vec4 dofParams;
    vec4 taaParams;
    vec4 ssgiParams;
    vec4 ssaoKernel[16];
} u_Post;

layout(push_constant) uniform DenoisePush {
    vec4 screenParams; // xy = 1/halfW, 1/halfH; zw = halfW, halfH
} u_Den;

vec2 VpMinUV() { return (u_Post.vpRect.xy + vec2(0.5)) * u_Post.fbSize.zw; }
vec2 VpMaxUV() { return (u_Post.vpRect.xy + max(u_Post.vpRect.zw, vec2(1.0)) - vec2(0.5)) * u_Post.fbSize.zw; }
vec2 ClampToVpUV(vec2 uv) { return clamp(uv, VpMinUV(), VpMaxUV()); }
vec2 TexUVToVpLocal(vec2 texUV) { return (texUV * u_Post.fbSize.xy - u_Post.vpRect.xy) / max(u_Post.vpRect.zw, vec2(1.0)); }
vec2 VpLocalToNdc(vec2 vpLoc) { return vec2(vpLoc.x * 2.0 - 1.0, 1.0 - vpLoc.y * 2.0); }

float LinearViewZ(vec2 texUV, float depth) {
    vec2 ndcXY = VpLocalToNdc(TexUVToVpLocal(texUV));
    vec4 vp = u_Post.invProj * vec4(ndcXY, depth, 1.0);
    return abs(vp.z / max(abs(vp.w), 0.00001));
}

void main() {
    ivec2 px = ivec2(gl_GlobalInvocationID.xy);
    ivec2 outSize = imageSize(u_OutSsgi);
    if (px.x >= outSize.x || px.y >= outSize.y) return;

    vec2 texel = u_Den.screenParams.xy;
    vec2 centerUV = ClampToVpUV((vec2(px) + 0.5) * texel);
    float centerDepth = texture(u_HdrDepth, centerUV).r;
    if (centerDepth >= 0.9997) {
        imageStore(u_OutSsgi, px, vec4(0.0));
        return;
    }

    float centerZ = LinearViewZ(centerUV, centerDepth);
    vec3 centerN = normalize(texture(u_HdrNormal, centerUV).rgb * 2.0 - 1.0);
    vec4 centerVal = texture(u_SsgiRaw, centerUV);

    const float kGauss[3] = float[](1.0, 0.6065, 0.1353);
    vec4 accum = centerVal * 1.0;
    float wSum = 1.0;

    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (dx == 0 && dy == 0) continue;
            vec2 sUV = ClampToVpUV(centerUV + vec2(float(dx), float(dy)) * texel * 1.85);
            float sd = texture(u_HdrDepth, sUV).r;
            if (sd >= 0.9997) continue;
            float sz = LinearViewZ(sUV, sd);
            float zDiff = abs(centerZ - sz) / max(centerZ * 0.12, 0.08);
            float wDepth = exp(-zDiff * zDiff * 2.5);
            vec3 sN = normalize(texture(u_HdrNormal, sUV).rgb * 2.0 - 1.0);
            float wNorm = pow(max(dot(centerN, sN), 0.0), 8.0);
            float wSpatial = kGauss[abs(dx)] * kGauss[abs(dy)];
            float w = wSpatial * wDepth * wNorm;
            accum += texture(u_SsgiRaw, sUV) * w;
            wSum += w;
        }
    }

    imageStore(u_OutSsgi, px, max(accum / max(wSum, 0.0001), vec4(0.0)));
}
""")

# ==============================================================================
# PHASE 3 NEXT-GEN: GPU 256-BIN LUMINANCE HISTOGRAM & EYE ADAPTATION
# ==============================================================================
SHADERS["LumHistogram_CS"] = ("comp", r"""#version 450
layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

layout(set = 0, binding = 0) uniform sampler2D u_HdrColor;

layout(std430, set = 0, binding = 1) buffer HistogramSSBO {
    uint bins[256];
} u_Hist;

layout(push_constant) uniform HistPush {
    vec4 vpRect;    // x=vpX, y=vpY, z=vpW, w=vpH (in HDR pixels)
    vec4 logParams; // x=minLogLum, y=invLogLumRange, z=invHdrW, w=invHdrH
} u_Push;

shared uint s_Bins[256];

void main() {
    uint localIdx = gl_LocalInvocationIndex;
    s_Bins[localIdx] = 0u;
    barrier();

    // Sub-sample every 2x2 pixel block inside active viewport
    vec2 samplePx = u_Push.vpRect.xy + (vec2(gl_GlobalInvocationID.xy) * 2.0 + 1.0);
    if (samplePx.x < u_Push.vpRect.x + u_Push.vpRect.z &&
        samplePx.y < u_Push.vpRect.y + u_Push.vpRect.w) {
        vec2 uv = clamp(samplePx * u_Push.logParams.zw, vec2(0.0005), vec2(0.9995));
        vec3 col = max(texture(u_HdrColor, uv).rgb, vec3(0.0));
        float lum = dot(col, vec3(0.2126, 0.7152, 0.0722));
        uint bin = 0u;
        if (lum >= 0.001) {
            float logNorm = clamp((log2(lum) - u_Push.logParams.x) * u_Push.logParams.y, 0.0, 1.0);
            bin = clamp(uint(logNorm * 254.0 + 1.0), 1u, 255u);
        }
        atomicAdd(s_Bins[bin], 1u);
    }

    barrier();
    uint count = s_Bins[localIdx];
    if (count > 0u) {
        atomicAdd(u_Hist.bins[localIdx], count);
    }
}
""")

SHADERS["LumAdapt_CS"] = ("comp", r"""#version 450
layout(local_size_x = 256, local_size_y = 1, local_size_z = 1) in;

layout(std430, set = 0, binding = 0) buffer HistogramSSBO {
    uint bins[256];
} u_Hist;

layout(std430, set = 0, binding = 1) buffer AutoExposureSSBO {
    float adaptedLuminance;
    float adaptedExposure;
    float targetExposure;
    float activeFlag;
} u_Exp;

layout(push_constant) uniform AdaptPush {
    vec4 adaptParams; // x=minLogLum, y=logLumRange, z=deltaTime, w=adaptSpeed
    vec4 clampParams; // x=minEV, y=maxEV, z=keyValue, w=enableFlag
} u_Push;

shared uint s_Counts[256];

void main() {
    uint idx = gl_LocalInvocationIndex;
    s_Counts[idx] = u_Hist.bins[idx];
    u_Hist.bins[idx] = 0u;
    barrier();

    if (idx != 0u) return;

    float minExp = exp2(u_Push.clampParams.x);
    float maxExp = exp2(u_Push.clampParams.y);
    if (u_Push.clampParams.w < 0.5) {
        u_Exp.adaptedLuminance = 0.18;
        u_Exp.adaptedExposure = 1.0;
        u_Exp.targetExposure = 1.0;
        u_Exp.activeFlag = 0.0;
        return;
    }

    uint totalLit = 0u;
    for (uint i = 1u; i < 256u; ++i) {
        totalLit += s_Counts[i];
    }

    if (totalLit < 16u) {
        float fallbackExp = clamp(1.0, minExp, maxExp);
        u_Exp.adaptedLuminance = 0.18;
        u_Exp.adaptedExposure = fallbackExp;
        u_Exp.targetExposure = fallbackExp;
        u_Exp.activeFlag = 1.0;
        return;
    }

    // Trim lowest 12% (deep shadows/black bars) and highest 8% (sun disc/lamps)
    uint lowTrim = uint(float(totalLit) * 0.12);
    uint highTrim = uint(float(totalLit) * 0.92);
    uint running = 0u;
    float weightedLogSum = 0.0;
    float weightTotal = 0.0;

    for (uint i = 1u; i < 256u; ++i) {
        uint c = s_Counts[i];
        uint nextRun = running + c;
        uint lo = max(running, lowTrim);
        uint hi = min(nextRun, highTrim);
        if (hi > lo) {
            float keep = float(hi - lo);
            float binNorm = (float(i) - 0.5) / 254.0;
            float logLum = u_Push.adaptParams.x + binNorm * u_Push.adaptParams.y;
            weightedLogSum += logLum * keep;
            weightTotal += keep;
        }
        running = nextRun;
    }

    float avgLogLum = (weightTotal > 0.5) ? (weightedLogSum / weightTotal) : -2.5;
    float avgLum = max(exp2(avgLogLum), 0.012);
    float keyVal = max(u_Push.clampParams.z, 0.04);
    float targetExp = clamp(keyVal / avgLum, minExp, maxExp);

    float prevExp = u_Exp.adaptedExposure;
    float adaptedExp = targetExp;
    if (u_Exp.activeFlag > 0.5 && prevExp > 0.001) {
        float dt = clamp(u_Push.adaptParams.z, 0.001, 0.1);
        float speed = max(u_Push.adaptParams.w, 0.25);
        // Eyes adapt faster to bright flashes than dark rooms (human/UE5 eye adaptation curve)
        float rate = (targetExp < prevExp) ? (speed * 1.45) : (speed * 0.78);
        float alpha = 1.0 - exp(-dt * rate);
        adaptedExp = clamp(prevExp + (targetExp - prevExp) * alpha, minExp, maxExp);
    }

    u_Exp.adaptedLuminance = avgLum;
    u_Exp.adaptedExposure = adaptedExp;
    u_Exp.targetExposure = targetExp;
    u_Exp.activeFlag = 1.0;
}
""")

lines = [
    "// AUTO-GENERATED SPIR-V SHADERS FOR HELA ENGINE VULKAN 1.3 RHI (PHASE 2 AAA)",
    "// Compiled via Khronos glslang.exe from GLSL 450 (tools/compile_vulkan_shaders.py)",
    "#pragma once",
    "#include <cstdint>",
    "#include <cstddef>",
    "",
    "namespace Hela::RHI::Vulkan::Shaders {",
    ""
]

for name, (stage, src) in SHADERS.items():
    src_path = TMP_DIR / f"{name}.{stage}"
    spv_path = TMP_DIR / f"{name}.spv"
    src_path.write_text(src, encoding="utf-8")
    res = subprocess.run([GLSLANG, "-V", "-S", stage, str(src_path), "-o", str(spv_path)],
                         capture_output=True, text=True)
    if res.returncode != 0:
        print(f"FAILED {name}:")
        print(res.stdout)
        print(res.stderr)
        sys.exit(1)
    data = spv_path.read_bytes()
    assert len(data) % 4 == 0
    words = struct.unpack(f"<{len(data)//4}I", data)
    assert words[0] == 0x07230203
    print(f"OK {name}: {len(words)} uint32 words ({len(data)} bytes)")
    lines.append(f"inline constexpr uint32_t kShader_{name}[] = {{")
    for i in range(0, len(words), 10):
        chunk = ", ".join(f"0x{w:08X}u" for w in words[i:i+10])
        lines.append(f"    {chunk},")
    lines.append("};")
    lines.append("")

lines.append("} // namespace Hela::RHI::Vulkan::Shaders")
OUT_HDR.write_text("\n".join(lines), encoding="utf-8")
print(f"Successfully wrote {OUT_HDR}")
