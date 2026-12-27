import os
import pathlib
import struct
import subprocess
import sys

GLSLANG = r"E:\Temp\shadertools\bin\glslang.exe"
OUT_HDR = pathlib.Path(r"D:\hela\src\RHI\Vulkan\VulkanShaders.h")
TMP_DIR = pathlib.Path(r"E:\Temp\vk_spv")
TMP_DIR.mkdir(parents=True, exist_ok=True)

SET0_BINDINGS_BODY = r"""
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

struct MaterialGpu {
    vec4 advancedMat;         // x=clearCoat, y=clearCoatRoughness, z=anisotropy, w=sssStrength
    vec4 shadeColor_Shift;    // rgb=shadeColorFactor(linear), w=shadingShiftFactor
    vec4 toony_Gi_RimMix_Pow; // x=toony, y=giEq, z=rimLightingMix, w=rimFresnelPow
    vec4 rimColor_Lift;       // rgb=parametricRimColor(linear), w=rimLift
    vec4 matcap_AlphaScale;   // rgb=matcapFactor(linear), w=baseColorAlpha
    vec4 outlineCol_Width;    // rgb=outlineColor(linear), w=outlineWidth
    vec4 outlineMix_Flags;    // x=outlineLightingMix, y=outlineWidthMode(0/1/2), z=animeFlagsBits, w=outlineZPush
    vec4 headFwd_Pad;         // xyz=headForwardWorld (0,0,0 = disabled), w=reserved
    uvec4 bindlessTex0;       // x=albedoSlot, y=normalSlot, z=armSlot, w=shadeSlot
    uvec4 bindlessTex1;       // x=matcapSlot, y=impostorAlbedoSlot, z=impostorNormalSlot, w=flags
};

layout(std430, set = 0, binding = 13) readonly buffer MaterialParamsSSBO {
    MaterialGpu mats[4096];
} u_Materials;

struct GpuInstanceData {
    mat4 model;
    vec4 baseColor_Emissive;
    vec4 pbrParams;   // x=metallic, y=roughness, z=ao, w=uvScale
    vec4 flags;       // x=mode, y=alphaCutout, z=texMask, w=opacity
    vec4 extraVec;    // x=triplanarScale, y=objExtraIdx, z=materialIdx, w=lodDither
};

layout(std430, set = 0, binding = 14) readonly buffer InstanceDataSSBO {
    GpuInstanceData instances[];
} u_Instances;

layout(std430, set = 0, binding = 15) readonly buffer VisibleInstanceIdsSSBO {
    uint ids[];
} u_VisIds;
"""

SET0_BINDINGS = "#version 450\n" + SET0_BINDINGS_BODY

OBJECT_PUSH_DECL = r"""
layout(push_constant) uniform ObjectPush {
    mat4 model;
    vec4 baseColor_Emissive;
    vec4 pbrParams;   // x=metallic, y=roughness, z=ao, w=uvScale
    vec4 flags;       // x=mode, y=alphaCutout, z=texMask, w=opacity / useVisIndirection
    vec4 extraVec;    // x=triplanarScale, y=objExtraIdx/baseInstanceOff, z=materialIdx, w=shadowCascadeIdx/lodDither
} u_Obj;
"""

COMMON_HEADER = SET0_BINDINGS + r"""
layout(set = 1, binding = 0) uniform sampler2D u_AlbedoTex;
layout(set = 1, binding = 1) uniform sampler2D u_NormalTex;
layout(set = 1, binding = 2) uniform sampler2D u_ArmTex;
layout(set = 1, binding = 3) uniform sampler2D u_ShadeTex;
layout(set = 1, binding = 4) uniform sampler2D u_MatcapTex;
""" + OBJECT_PUSH_DECL

COMMON_BINDLESS_HEADER = "#version 450\n#extension GL_EXT_nonuniform_qualifier : require\n" + SET0_BINDINGS_BODY + r"""
layout(set = 1, binding = 0) uniform sampler2D u_AlbedoTex;
layout(set = 1, binding = 1) uniform sampler2D u_NormalTex;
layout(set = 1, binding = 2) uniform sampler2D u_ArmTex;
layout(set = 1, binding = 3) uniform sampler2D u_ShadeTex;
layout(set = 1, binding = 4) uniform sampler2D u_MatcapTex;
layout(set = 2, binding = 0) uniform sampler2D u_BindlessTextures[];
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
    float lod = clamp(roughness * 5.0, 0.0, 5.0);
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

// Complementary screen-space IGN dithered LOD/Impostor crossfade (zero popping, TAA-convergent)
void ApplyLodDither(float lodDither) {
    if (abs(lodDither) > 0.001) {
        vec2 dPx = gl_FragCoord.xy + u_Scene.jitter_Dof_Sss.xy * vec2(173.0, 293.0);
        float ign = fract(52.9829189 * fract(dot(dPx, vec2(0.06711056, 0.00583715))));
        if (lodDither > 0.0) {
            if (ign >= lodDither) discard;
        } else {
            if (ign < -lodDither) discard;
        }
    }
}
"""

LOD_DITHER_HELPER = r"""
void ApplyLodDither(float lodDither) {
    if (abs(lodDither) > 0.001) {
        vec2 dPx = gl_FragCoord.xy + u_Scene.jitter_Dof_Sss.xy * vec2(173.0, 293.0);
        float ign = fract(52.9829189 * fract(dot(dPx, vec2(0.06711056, 0.00583715))));
        if (lodDither > 0.0) {
            if (ign >= lodDither) discard;
        } else {
            if (ign < -lodDither) discard;
        }
    }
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
        // Energy-conserving hemispherical sunlit ground bounce for physical Sky-IBL reflections
        float sunElev = max(sunDir.y, 0.0);
        vec3 warmGroundBounce = sunCol * vec3(0.16, 0.145, 0.125) * (0.35 + 0.65 * sunElev) * dayAmount;
        vec3 groundTint = mix(horizon * 0.50 + warmGroundBounce * 0.45,
                              nadir + u_Scene.ambientColor_Sky.rgb * 0.24 + warmGroundBounce,
                              pow(clamp((0.04 - dir.y) * 1.85, 0.0, 1.0), 0.72));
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
    if (u_Obj.flags.y > 0.005) {
        float a = texture(u_AlbedoTex, v_UV).a;
        if (a < u_Obj.flags.y) discard;
    }
}
""")

SHADERS["ShadowInstanced_VS"] = ("vert", COMMON_HEADER + r"""
layout(location = 0) in vec3 a_Pos;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_UV;
layout(location = 3) in vec4 a_Color;
layout(location = 4) in vec4 a_Tangent;

layout(location = 0) out vec2 v_UV;
layout(location = 1) flat out uint v_InstIdx;

void main() {
    uint baseOff = uint(max(u_Obj.extraVec.y, 0.0) + 0.5);
    uint slot = gl_InstanceIndex + baseOff;
    uint instIdx = (u_Obj.flags.w > 0.5) ? u_VisIds.ids[slot] : slot;
    GpuInstanceData inst = u_Instances.instances[instIdx];
    v_InstIdx = instIdx;
    v_UV = a_UV * max(inst.pbrParams.w, 0.001);
    vec4 wp = inst.model * vec4(a_Pos, 1.0);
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

SHADERS["ShadowInstanced_FS"] = ("frag", COMMON_HEADER + r"""
layout(location = 0) in vec2 v_UV;
layout(location = 1) flat in uint v_InstIdx;

void main() {
    GpuInstanceData inst = u_Instances.instances[v_InstIdx];
    int texMask = int(inst.flags.z + 0.5);
    if ((texMask & 1) != 0 && inst.flags.y > 0.005) {
        float a = texture(u_AlbedoTex, v_UV).a;
        if (a < inst.flags.y) discard;
    }
}
""")

SHADERS["ShadowInstancedBindless_FS"] = ("frag", COMMON_BINDLESS_HEADER + r"""
layout(location = 0) in vec2 v_UV;
layout(location = 1) flat in uint v_InstIdx;

void main() {
    GpuInstanceData inst = u_Instances.instances[v_InstIdx];
    int texMask = int(inst.flags.z + 0.5);
    if ((texMask & 1) != 0 && inst.flags.y > 0.005) {
        int matIdx = clamp(int(inst.extraVec.z + 0.5), 0, 4095);
        uint albSlot = u_Materials.mats[matIdx].bindlessTex0.x;
        float a = texture(u_BindlessTextures[nonuniformEXT(albSlot)], v_UV).a;
        if (a < inst.flags.y) discard;
    }
}
""")

# ==============================================================================
# STRICT DEPTH PRE-PASS SHADERS (Zero Fragment Overdraw, Bit-Identical Invariant Z)
# ==============================================================================
SHADERS["DepthPrePassStatic_VS"] = ("vert", COMMON_HEADER + r"""
layout(location = 0) in vec3 a_Pos;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_UV;
layout(location = 3) in vec4 a_Color;
layout(location = 4) in vec4 a_Tangent;

layout(location = 0) out vec2 v_UV;
invariant gl_Position;

void main() {
    vec4 wp = u_Obj.model * vec4(a_Pos, 1.0);
    v_UV = a_UV * max(u_Obj.pbrParams.w, 0.001);
    gl_Position = u_Scene.viewProj * wp;
}
""")

SHADERS["DepthPrePassSkinned_VS"] = ("vert", COMMON_HEADER + r"""
layout(location = 0) in vec3 a_Pos;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_UV;
layout(location = 3) in vec4 a_Color;
layout(location = 4) in vec4 a_Tangent;
layout(location = 5) in uvec4 a_Joints;
layout(location = 6) in vec4 a_Weights;

layout(location = 0) out vec2 v_UV;
invariant gl_Position;

void main() {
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
    v_UV = a_UV * max(u_Obj.pbrParams.w, 0.001);
    gl_Position = u_Scene.viewProj * wp;
}
""")

SHADERS["DepthPrePassInstanced_VS"] = ("vert", COMMON_HEADER + r"""
layout(location = 0) in vec3 a_Pos;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_UV;
layout(location = 3) in vec4 a_Color;
layout(location = 4) in vec4 a_Tangent;

layout(location = 0) out vec2 v_UV;
layout(location = 1) flat out uint v_InstIdx;
invariant gl_Position;

void main() {
    uint baseOff = uint(max(u_Obj.extraVec.y, 0.0) + 0.5);
    uint slot = gl_InstanceIndex + baseOff;
    uint instIdx = (u_Obj.flags.w > 0.5) ? u_VisIds.ids[slot] : slot;
    GpuInstanceData inst = u_Instances.instances[instIdx];
    v_InstIdx = instIdx;
    v_UV = a_UV * max(inst.pbrParams.w, 0.001);
    vec4 wp = inst.model * vec4(a_Pos, 1.0);
    gl_Position = u_Scene.viewProj * wp;
}
""")

SHADERS["DepthPrePassMasked_FS"] = ("frag", COMMON_HEADER + LOD_DITHER_HELPER + r"""
layout(location = 0) in vec2 v_UV;

void main() {
    ApplyLodDither(u_Obj.extraVec.w);
    int texMask = int(u_Obj.flags.z + 0.5);
    if ((texMask & 1) != 0 && u_Obj.flags.y > 0.005) {
        float a = texture(u_AlbedoTex, v_UV).a;
        if (a < u_Obj.flags.y) discard;
    }
}
""")

SHADERS["DepthPrePassInstancedMasked_FS"] = ("frag", COMMON_HEADER + LOD_DITHER_HELPER + r"""
layout(location = 0) in vec2 v_UV;
layout(location = 1) flat in uint v_InstIdx;

void main() {
    GpuInstanceData inst = u_Instances.instances[v_InstIdx];
    ApplyLodDither(inst.extraVec.w);
    int texMask = int(inst.flags.z + 0.5);
    if ((texMask & 1) != 0 && inst.flags.y > 0.005) {
        float a = texture(u_AlbedoTex, v_UV).a;
        if (a < inst.flags.y) discard;
    }
}
""")

SHADERS["DepthPrePassInstancedBindlessMasked_FS"] = ("frag", COMMON_BINDLESS_HEADER + LOD_DITHER_HELPER + r"""
layout(location = 0) in vec2 v_UV;
layout(location = 1) flat in uint v_InstIdx;

void main() {
    GpuInstanceData inst = u_Instances.instances[v_InstIdx];
    ApplyLodDither(inst.extraVec.w);
    int texMask = int(inst.flags.z + 0.5);
    if ((texMask & 1) != 0 && inst.flags.y > 0.005) {
        int matIdx = clamp(int(inst.extraVec.z + 0.5), 0, 4095);
        uint albSlot = u_Materials.mats[matIdx].bindlessTex0.x;
        float a = texture(u_BindlessTextures[nonuniformEXT(albSlot)], v_UV).a;
        if (a < inst.flags.y) discard;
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

    const uint SAMPLE_COUNT = 64u;
    vec3 prefiltered = vec3(0.0);
    float totalWeight = 0.0;
    for (uint i = 0u; i < SAMPLE_COUNT; ++i) {
        vec2 Xi = Hammersley(i, SAMPLE_COUNT);
        vec3 H = ImportanceSampleGGX(Xi, N, roughness);
        vec3 L = normalize(2.0 * dot(V, H) * H - V);
        float NdotL = max(dot(N, L), 0.0);
        if (NdotL > 0.0) {
            vec3 c = min(texture(u_BaseCube, L).rgb, vec3(16.0));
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

    // Storm overcast deck. Wetness is the weather-severity signal (rain/storm),
    // so the harbour opens under a heavy slate ceiling instead of a pink dawn postcard.
    float storm = smoothstep(0.30, 0.72, u_Scene.shadowParams.z);
    if (storm > 0.001) {
        vec3 sunDir = normalize(u_Scene.sunDir_Intensity.xyz);
        float h = clamp(dir.y, 0.0, 1.0);
        vec3 deck = mix(vec3(0.245, 0.275, 0.305), vec3(0.052, 0.066, 0.092), pow(h, 0.32));
        vec2 cuv = (dir.xz / max(dir.y + 0.09, 0.09)) * 0.33 + vec2(time * 0.0026, time * 0.0014);
        float n = IblNoise3D(vec3(cuv * 1.10, 3.7)) * 0.58
                + IblNoise3D(vec3(cuv * 2.55 + 7.3, 9.1)) * 0.30
                + IblNoise3D(vec3(cuv * 6.10 + 2.1, 15.4)) * 0.12;
        float lump = smoothstep(0.24, 0.63, n);
        float belly = smoothstep(0.48, 0.86, IblNoise3D(vec3(cuv * 4.3 + 11.0, 5.8)));
        deck = mix(deck * 1.12 + vec3(0.020, 0.025, 0.033), deck * 0.38 + vec3(0.016, 0.020, 0.028), lump * 0.88);
        deck += vec3(0.055, 0.062, 0.072) * belly * smoothstep(0.18, 0.65, dir.y);
        float rift = pow(max(dot(dir, sunDir), 0.0), 5.0) * (1.0 - lump);
        deck += vec3(0.20, 0.14, 0.10) * rift * 0.26;
        // Horizon rain haze closes the distance.
        deck = mix(deck, vec3(0.235, 0.265, 0.295), smoothstep(0.12, 0.0, dir.y) * 0.55);
        sky = mix(sky, deck, storm * 0.95);
    }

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
invariant gl_Position;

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
    vec4 prevWp = (extraIdx > 0) ? (u_ObjExtra.prevModels[extraIdx] * vec4(a_Pos, 1.0)) : wp;
    v_CurrClip = u_Scene.currViewProjUnjittered * wp;
    v_PrevClip = u_Scene.prevViewProj * prevWp;
    gl_Position = u_Scene.viewProj * wp;
}
""")

SHADERS["PbrInstanced_VS"] = ("vert", COMMON_HEADER + r"""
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
layout(location = 7) flat out uint v_InstIdx;
invariant gl_Position;

void main() {
    uint baseOff = uint(max(u_Obj.extraVec.y, 0.0) + 0.5);
    uint slot = gl_InstanceIndex + baseOff;
    uint instIdx = (u_Obj.flags.w > 0.5) ? u_VisIds.ids[slot] : slot;
    GpuInstanceData inst = u_Instances.instances[instIdx];
    v_InstIdx = instIdx;

    vec4 wp = inst.model * vec4(a_Pos, 1.0);
    v_WorldPos = wp.xyz;
    mat3 normalMat = transpose(inverse(mat3(inst.model)));
    v_Normal = normalize(normalMat * a_Normal);
    vec3 worldTan = (dot(a_Tangent.xyz, a_Tangent.xyz) > 0.001)
        ? normalize(mat3(inst.model) * a_Tangent.xyz)
        : vec3(0.0);
    v_Tangent = vec4(worldTan, a_Tangent.w);
    v_UV = a_UV * max(inst.pbrParams.w, 0.001);
    v_Color = a_Color;

    int extraIdx = clamp(int(inst.extraVec.y + 0.5), 0, 4095);
    vec4 prevWp = (extraIdx > 0) ? (u_ObjExtra.prevModels[extraIdx] * vec4(a_Pos, 1.0)) : wp;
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
invariant gl_Position;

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
    vec4 prevWp = (extraIdx > 0) ? (u_ObjExtra.prevModels[extraIdx] * prevLocalPos) : wp;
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
    float localNdotL = max(dot(puddleN, pL), 0.0);
    if (localNdotL <= 0.001) return;

    float att = clamp(1.0 - (d / radius), 0.0, 1.0);
    att = (att * att) / (1.0 + 0.35 * d * d);

    float localVis = 1.0;
    if (lt.spotParams.y > 0.5) {
        float theta = dot(-pL, normalize(lt.dirInner.xyz));
        float innerC = lt.dirInner.w;
        float outerC = lt.spotParams.x;
        att *= clamp((theta - outerC) / max(innerC - outerC, 0.001), 0.0, 1.0);
        if (att <= 0.0005) return;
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
    vec3 pSpec = (pNDF * pG * pF) / max(4.0 * NdotV * localNdotL, 0.001);
    vec3 pkD = (vec3(1.0) - pF) * (1.0 - metallic);
    vec3 lCol = lt.colorIntensity.rgb * lt.colorIntensity.w;
    Lo += (pkD * surfAlbedo / PI + pSpec) * lCol * localNdotL * att * localVis;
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
    float puddleMask = 0.0;
    if (wetGlobal > 0.01 && upMask > 0.01) {
        float puddleNoise = ValueNoise(worldPos.xz * 0.35) * 0.65 + ValueNoise(worldPos.xz * 1.15) * 0.35;
        puddleMask = clamp((puddleNoise - mix(0.72, 0.32, wetGlobal)) * 4.2, 0.0, 1.0) * upMask * mix(0.18, 1.0, wetGlobal);
    }
    vec3 surfAlbedo = albedo * mix(1.0, 0.58, puddleMask);
    effRoughness = mix(effRoughness, 0.045, puddleMask * 0.88);
    vec3 puddleN = (puddleMask > 0.005) ? normalize(mix(N, vec3(0.0, 1.0, 0.0), puddleMask * 0.85)) : N;
    float specF0 = mix(0.04, 0.02, puddleMask);
    vec3 effF0 = mix(vec3(specF0), surfAlbedo, metallic);

    vec3 L = normalize(u_Scene.sunDir_Intensity.xyz);
    vec3 H = normalize(V + L);
    float NdotV = max(dot(puddleN, V), 0.001);
    float NdotL = max(dot(puddleN, L), 0.0);
    float totalSSS = max(sssStrength, (u_Scene.jitter_Dof_Sss.z > 0.01 ? u_Scene.jitter_Dof_Sss.z * 0.35 : 0.0));
    // Skip 18-tap PCSS sun shadow lookup on back-lit walls facing away from the sun
    float shadow = (NdotL > 0.001 || (totalSSS > 0.01 && metallic < 0.85))
        ? CalculateCascadedShadow(worldPos, puddleN, L)
        : 0.0;
    vec3 sunRadiance = u_Scene.sunColor_Tod.rgb * u_Scene.sunDir_Intensity.w;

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
    vec3 cubeDiff = textureLod(u_EnvCubemap, puddleN, 5.0).rgb * indoorSkyScale;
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

void EvalLocalLightCel(
    PointLight lt, bool isSpotShadow,
    vec3 worldPos, vec3 nAnime, vec3 V,
    vec3 litTone, vec3 shadeTone, float shift, float feather,
    inout vec3 celBounce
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
        if (att <= 0.0005) return;
        if (isSpotShadow) {
            localVis = SampleSpotShadow(worldPos, nAnime, pL);
        }
    } else if (lt.spotParams.z >= -0.5) {
        int ptSlot = clamp(int(lt.spotParams.z + 0.5), 0, 3);
        float lightSize = max(lt.spotParams.w, 0.12);
        localVis = SamplePointShadowPCSS(ptSlot, lightSize, worldPos, nAnime, pL);
    }

    float band = smoothstep(-feather, feather, dot(nAnime, pL) + shift) * mix(0.35, 1.0, localVis);
    vec3 lCol = min(lt.colorIntensity.rgb * lt.colorIntensity.w, vec3(3.0));
    celBounce += mix(shadeTone * 0.15, litTone, band) * lCol * att * 0.45;
}
"""

def make_pbr_fs(instanced: bool, bindless: bool, early_z_opaque: bool) -> str:
    hdr = COMMON_BINDLESS_HEADER if bindless else COMMON_HEADER
    early_z_decl = "layout(early_fragment_tests) in;\n" if early_z_opaque else ""
    inst_in_decl = "layout(location = 7) flat in uint v_InstIdx;\n" if instanced else ""
    if bindless:
        tex_helpers = r"""
vec4 SampleAlbedoGrad(vec2 uv, vec2 dx, vec2 dy, uvec4 slots) { return textureGrad(u_BindlessTextures[nonuniformEXT(slots.x)], uv, dx, dy); }
vec4 SampleNormalGrad(vec2 uv, vec2 dx, vec2 dy, uvec4 slots) { return textureGrad(u_BindlessTextures[nonuniformEXT(slots.y)], uv, dx, dy); }
vec4 SampleArmGrad(vec2 uv, vec2 dx, vec2 dy, uvec4 slots)    { return textureGrad(u_BindlessTextures[nonuniformEXT(slots.z)], uv, dx, dy); }
vec4 SampleShadeGrad(vec2 uv, vec2 dx, vec2 dy, uvec4 slots)  { return textureGrad(u_BindlessTextures[nonuniformEXT(slots.w)], uv, dx, dy); }
vec4 SampleMatcapTex(vec2 uv, uint slot)                      { return texture(u_BindlessTextures[nonuniformEXT(slot)], uv); }
"""
    else:
        tex_helpers = r"""
vec4 SampleAlbedoGrad(vec2 uv, vec2 dx, vec2 dy, uvec4 slots) { return textureGrad(u_AlbedoTex, uv, dx, dy); }
vec4 SampleNormalGrad(vec2 uv, vec2 dx, vec2 dy, uvec4 slots) { return textureGrad(u_NormalTex, uv, dx, dy); }
vec4 SampleArmGrad(vec2 uv, vec2 dx, vec2 dy, uvec4 slots)    { return textureGrad(u_ArmTex, uv, dx, dy); }
vec4 SampleShadeGrad(vec2 uv, vec2 dx, vec2 dy, uvec4 slots)  { return textureGrad(u_ShadeTex, uv, dx, dy); }
vec4 SampleMatcapTex(vec2 uv, uint slot)                      { return texture(u_MatcapTex, uv); }
"""
    if instanced:
        obj_fetch = r"""
    GpuInstanceData objData = u_Instances.instances[v_InstIdx];
    mat4 objModel = objData.model;
    vec4 objBaseColorEmissive = objData.baseColor_Emissive;
    vec4 objPbrParams = objData.pbrParams;
    vec4 objFlags = objData.flags;
    vec4 objExtraVec = objData.extraVec;
"""
    else:
        obj_fetch = r"""
    mat4 objModel = u_Obj.model;
    vec4 objBaseColorEmissive = u_Obj.baseColor_Emissive;
    vec4 objPbrParams = u_Obj.pbrParams;
    vec4 objFlags = u_Obj.flags;
    vec4 objExtraVec = u_Obj.extraVec;
"""
    dither_stmt = "" if early_z_opaque else "    ApplyLodDither(objExtraVec.w);\n"
    cutout_stmt = "" if early_z_opaque else "            if (objFlags.y > 0.005 && texAlpha < objFlags.y) discard;\n"

    return hdr + TONEMAP_LIB + PBR_LIGHTING_CORE + early_z_decl + r"""
layout(location = 0) in vec3 v_WorldPos;
layout(location = 1) in vec3 v_Normal;
layout(location = 2) in vec2 v_UV;
layout(location = 3) in vec4 v_Color;
layout(location = 4) in vec4 v_Tangent;
layout(location = 5) in vec4 v_CurrClip;
layout(location = 6) in vec4 v_PrevClip;
""" + inst_in_decl + r"""
layout(location = 0) out vec4 o_Color;
layout(location = 1) out vec4 o_NormalRough;
layout(location = 2) out vec2 o_Velocity;
""" + tex_helpers + r"""
float SamplePomHeightGrad(vec2 uv, vec2 dx, vec2 dy, int texMask, bool hasRealDisp, uvec4 texSlots) {
    vec4 ns = SampleNormalGrad(uv, dx, dy, texSlots);
    if (hasRealDisp) {
        return clamp((ns.a - 0.008) / 0.972, 0.0, 1.0);
    }
    float flatPeak = clamp(1.0 - length(ns.xy * 2.0 - 1.0), 0.0, 1.0);
    if ((texMask & 4) != 0) {
        float aoH = SampleArmGrad(uv, dx, dy, texSlots).r;
        return clamp(aoH * 0.72 + flatPeak * 0.28, 0.0, 1.0);
    }
    if ((texMask & 1) != 0) {
        float lumH = dot(SampleAlbedoGrad(uv, dx, dy, texSlots).rgb, vec3(0.299, 0.587, 0.114));
        return clamp(lumH * 0.65 + flatPeak * 0.35, 0.0, 1.0);
    }
    return flatPeak;
}

// Distance-Adaptive Parallax Occlusion Mapping (textureGrad + linear hit refinement + 2-tap micro self-shadow)
vec2 ApplyPOM(vec2 baseUV, vec2 dx, vec2 dy, vec3 viewTS, vec3 lightTS, int texMask, float distFade, uvec4 texSlots, out float pomSelfShadow) {
    pomSelfShadow = 1.0;
    if (distFade <= 0.01 || (texMask & 2) == 0) return baseUV;

    vec4 baseN = SampleNormalGrad(baseUV, dx, dy, texSlots);
    bool hasRealDisp = (baseN.a < 0.985);
    float heightScale;
    if (hasRealDisp) {
        heightScale = 0.036 * distFade;
    } else {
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
    float curDepthMap = 1.0 - SamplePomHeightGrad(curUV, dx, dy, texMask, hasRealDisp, texSlots);
    float prevDepthMap = curDepthMap;
    vec2 prevUV = curUV;

    for (int i = 0; i < 12; ++i) {
        if (curLayerDepth >= curDepthMap || float(i) >= numLayers) break;
        prevUV = curUV;
        prevDepthMap = curDepthMap;
        curUV -= deltaUV;
        curLayerDepth += layerDepth;
        curDepthMap = 1.0 - SamplePomHeightGrad(curUV, dx, dy, texMask, hasRealDisp, texSlots);
    }

    float afterDepth = max(curLayerDepth - curDepthMap, 0.0);
    float beforeDepth = max(prevDepthMap - (curLayerDepth - layerDepth), 0.0);
    float weight = clamp(afterDepth / max(afterDepth + beforeDepth, 0.0001), 0.0, 1.0);
    vec2 finalUV = mix(curUV, prevUV, weight);

    if (lightTS.z > 0.08) {
        float hitH = SamplePomHeightGrad(finalUV, dx, dy, texMask, hasRealDisp, texSlots);
        vec2 lStep = (lightTS.xy / max(lightTS.z, 0.25)) * heightScale * 0.45;
        float h1 = SamplePomHeightGrad(finalUV + lStep * 0.55, dx, dy, texMask, hasRealDisp, texSlots);
        float h2 = SamplePomHeightGrad(finalUV + lStep, dx, dy, texMask, hasRealDisp, texSlots);
        float occ = max(max(h1 - hitH - 0.06, (h2 - hitH - 0.12) * 0.75), 0.0);
        pomSelfShadow = clamp(1.0 - occ * 2.2 * distFade, 0.45, 1.0);
    }
    return finalUV;
}

void main() {
""" + obj_fetch + dither_stmt + r"""
    int mode = int(objFlags.x + 0.5);
    int texMask = int(objFlags.z + 0.5);
    int matIdx = clamp(int(objExtraVec.z + 0.5), 0, 4095);
    MaterialGpu mat = u_Materials.mats[matIdx];
    uvec4 texSlots = mat.bindlessTex0;

    vec3 N = normalize(v_Normal);
    if (!gl_FrontFacing) N = -N;
    vec3 toCam = u_Scene.cameraPos_Time.xyz - v_WorldPos;
    float viewDist = length(toCam);
    vec3 V = toCam / max(viewDist, 0.0001);
    vec3 Lsun = normalize(u_Scene.sunDir_Intensity.xyz);
    float pomDistFade = 1.0 - smoothstep(10.0, 26.0, viewDist);

    vec3 baseTintLinear = max(objBaseColorEmissive.rgb, vec3(0.0)) *
                          max(v_Color.rgb, vec3(0.0));
    vec3 albedo = baseTintLinear;
    float metallic = clamp(objPbrParams.x, 0.0, 1.0);
    float roughness = clamp(objPbrParams.y, 0.05, 1.0);
    float ao = clamp(objPbrParams.z, 0.0, 1.0);
    float emissive = objBaseColorEmissive.a;
    vec4 advMat = mat.advancedMat;
    if (mode == 2) {
        advMat.w = max(advMat.w, 0.55); // Skinned characters default to skin SSS
    }
    vec2 finalTexUV = v_UV;
    vec2 finalUVdx = dFdx(v_UV);
    vec2 finalUVdy = dFdy(v_UV);
    float texAlpha = 1.0;

    if (mode == 3) {
        float triScale = max(objExtraVec.x, 0.25);
        vec3 Ngeom = N;
        vec3 blend = pow(abs(Ngeom), vec3(4.0));
        blend /= max(blend.x + blend.y + blend.z, 0.0001);

        vec2 uvX = vec2(v_WorldPos.z, -v_WorldPos.y) * triScale;
        vec2 uvY = v_WorldPos.xz * triScale;
        vec2 uvZ = vec2(v_WorldPos.x, -v_WorldPos.y) * triScale;
        vec2 dxX = dFdx(uvX), dyX = dFdy(uvX);
        vec2 dxY = dFdx(uvY), dyY = dFdy(uvY);
        vec2 dxZ = dFdx(uvZ), dyZ = dFdy(uvZ);

        float pomShadowAcc = 0.0;
        float pomW = 0.0;
        if ((texMask & 2) != 0 && pomDistFade > 0.01 && objFlags.y < 0.005) {
            if (blend.x > 0.12) {
                float psX = 1.0;
                uvX = ApplyPOM(uvX, dxX, dyX, vec3(V.z, -V.y, abs(V.x)), vec3(Lsun.z, -Lsun.y, Lsun.x * sign(Ngeom.x)), texMask, pomDistFade, texSlots, psX);
                pomShadowAcc += psX * blend.x; pomW += blend.x;
            }
            if (blend.y > 0.12) {
                float psY = 1.0;
                uvY = ApplyPOM(uvY, dxY, dyY, vec3(V.x, V.z, abs(V.y)), vec3(Lsun.x, Lsun.z, Lsun.y * sign(Ngeom.y)), texMask, pomDistFade, texSlots, psY);
                pomShadowAcc += psY * blend.y; pomW += blend.y;
            }
            if (blend.z > 0.12) {
                float psZ = 1.0;
                uvZ = ApplyPOM(uvZ, dxZ, dyZ, vec3(V.x, -V.y, abs(V.z)), vec3(Lsun.x, -Lsun.y, Lsun.z * sign(Ngeom.z)), texMask, pomDistFade, texSlots, psZ);
                pomShadowAcc += psZ * blend.z; pomW += blend.z;
            }
            if (pomW > 0.001) {
                ao *= mix(0.62, 1.0, pomShadowAcc / pomW);
            }
        }

        if ((texMask & 1) != 0) {
            vec3 aX = SampleAlbedoGrad(uvX, dxX, dyX, texSlots).rgb;
            vec3 aY = SampleAlbedoGrad(uvY, dxY, dyY, texSlots).rgb;
            vec3 aZ = SampleAlbedoGrad(uvZ, dxZ, dyZ, texSlots).rgb;
            albedo *= (aX * blend.x + aY * blend.y + aZ * blend.z);
        }
        if ((texMask & 2) != 0) {
            vec3 tnX = SampleNormalGrad(uvX, dxX, dyX, texSlots).xyz * 2.0 - 1.0;
            vec3 tnY = SampleNormalGrad(uvY, dxY, dyY, texSlots).xyz * 2.0 - 1.0;
            vec3 tnZ = SampleNormalGrad(uvZ, dxZ, dyZ, texSlots).xyz * 2.0 - 1.0;
            tnX.xy *= 1.05; tnY.xy *= 1.05; tnZ.xy *= 1.05;
            vec3 wX = vec3(abs(tnX.z) * Ngeom.x, tnX.y + Ngeom.y, tnX.x + Ngeom.z);
            vec3 wY = vec3(tnY.x + Ngeom.x, abs(tnY.z) * Ngeom.y, -tnY.y + Ngeom.z);
            vec3 wZ = vec3(tnZ.x + Ngeom.x, tnZ.y + Ngeom.y, abs(tnZ.z) * Ngeom.z);
            N = normalize(wX * blend.x + wY * blend.y + wZ * blend.z);
        }
        if ((texMask & 4) != 0) {
            vec3 mX = SampleArmGrad(uvX, dxX, dyX, texSlots).rgb;
            vec3 mY = SampleArmGrad(uvY, dxY, dyY, texSlots).rgb;
            vec3 mZ = SampleArmGrad(uvZ, dxZ, dyZ, texSlots).rgb;
            vec3 arm = mX * blend.x + mY * blend.y + mZ * blend.z;
            ao *= arm.r;
            roughness = clamp(roughness * arm.g, 0.05, 1.0);
            metallic = clamp(max(metallic, arm.b), 0.0, 1.0);
        }
    } else {
        vec2 uv = v_UV;
        vec2 dUVdx = dFdx(uv);
        vec2 dUVdy = dFdy(uv);
        if (mode == 0 && (texMask & 2) != 0 && objFlags.y < 0.005 && pomDistFade > 0.01 &&
            SampleNormalGrad(uv, dUVdx, dUVdy, texSlots).a < 0.985) {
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
            uv = ApplyPOM(uv, dUVdx, dUVdy, viewTS, lightTS, texMask, pomDistFade, texSlots, pomShadow);
            ao *= mix(0.62, 1.0, pomShadow);
        }
        finalTexUV = uv;
        finalUVdx = dUVdx;
        finalUVdy = dUVdy;
        if ((texMask & 1) != 0) {
            vec4 texSample = SampleAlbedoGrad(uv, dUVdx, dUVdy, texSlots);
            texAlpha = texSample.a;
""" + cutout_stmt + r"""            albedo *= texSample.rgb;
        }
        if ((texMask & 2) != 0) {
            vec3 rawN = SampleNormalGrad(uv, dUVdx, dUVdy, texSlots).xyz;
            vec3 mapN;
            mapN.xy = rawN.xy * 2.0 - 1.0;
            mapN.z = (rawN.z < 0.08) ? sqrt(max(1.0 - dot(mapN.xy, mapN.xy), 0.001)) : (rawN.z * 2.0 - 1.0);
            int animeFlagsPre = int(mat.outlineMix_Flags.z + 0.5);
            float normalScale = (mode == 6 || mode == 7) ? (((animeFlagsPre & 1) != 0) ? 0.05 : 0.35) : 1.0;
            mapN.xy *= normalScale;
            N = PerturbNormalWithTangent(N, v_WorldPos, v_UV, v_Tangent, normalize(mapN));
        }
        if ((texMask & 4) != 0) {
            vec3 arm = SampleArmGrad(uv, dUVdx, dUVdy, texSlots).rgb;
            ao *= arm.r;
            roughness = clamp(roughness * arm.g, 0.05, 1.0);
            metallic = clamp(max(metallic, arm.b), 0.0, 1.0);
        }
    }

    vec3 outCol, outNorm;
    float outRough;
    if (mode == 6 || mode == 7) {
        int animeFlags = int(mat.outlineMix_Flags.z + 0.5);
        bool isFace = (animeFlags & 1) != 0;
        bool isHair = (animeFlags & 2) != 0;

        vec3 nGeom = normalize(v_Normal);
        if (!gl_FrontFacing) nGeom = -nGeom;
        vec3 nAnime = isFace
            ? normalize(mix(nGeom, vec3(nGeom.x, max(nGeom.y, 0.15), nGeom.z), 0.30))
            : normalize(mix(nGeom, N, 0.35));

        vec3 L = normalize(u_Scene.sunDir_Intensity.xyz);
        vec3 H = normalize(V + L);
        float shadow = CalculateCascadedShadow(v_WorldPos, nAnime, L);
        float softShad = isFace ? mix(0.84, 1.0, shadow) : mix(0.68, 1.0, shadow);

        float ndl = dot(nAnime, L);
        if (isFace && length(mat.headFwd_Pad.xyz) > 0.1) {
            vec2 lHoriz = normalize(vec2(L.x, L.z) + vec2(1e-5));
            vec2 fHoriz = normalize(vec2(mat.headFwd_Pad.x, mat.headFwd_Pad.z) + vec2(1e-5));
            float faceDot = dot(lHoriz, fHoriz);
            ndl = mix(ndl, faceDot, 0.65);
        }

        float shift = mat.shadeColor_Shift.w;
        float toony = clamp(mat.toony_Gi_RimMix_Pow.x, 0.0, 0.999);
        float feather = max(1.0 - toony, 0.008);
        float toonBand = smoothstep(-feather, feather, ndl + shift) * softShad;

        vec3 sunCol = min(u_Scene.sunColor_Tod.rgb * max(u_Scene.sunDir_Intensity.w, 0.65), vec3(1.15, 1.10, 1.05));
        vec3 shadeBase = ((texMask & 8) != 0)
            ? (SampleShadeGrad(finalTexUV, finalUVdx, finalUVdy, texSlots).rgb * baseTintLinear)
            : albedo;
        vec3 shadeCol = shadeBase * mat.shadeColor_Shift.rgb;

        vec3 probeBounce = vec3(0.0);
        float probeSkyVis = 1.0;
        SampleLightProbeGI(v_WorldPos, probeBounce, probeSkyVis);
        float indoorSkyScale = mix(0.08, 1.0, probeSkyVis);
        vec3 skyEnvDiff = textureLod(u_EnvCubemap, nAnime, 5.0).rgb * indoorSkyScale;
        vec3 giRaw = skyEnvDiff * 0.28 + u_Scene.ambientColor_Sky.rgb * (0.30 * indoorSkyScale) + probeBounce * 0.35;
        float giMax = max(giRaw.r, max(giRaw.g, giRaw.b));
        vec3 giEq = mix(giRaw, vec3(giMax), clamp(mat.toony_Gi_RimMix_Pow.y, 0.0, 1.0));
        vec3 ambientFloor = giEq * 0.45 + vec3(0.16, 0.15, 0.19);

        vec3 litTone = albedo * (sunCol * 0.72 + ambientFloor);
        vec3 shadeTone = shadeCol * (ambientFloor * 1.15 + vec3(0.28, 0.26, 0.34));
        vec3 celCol = mix(shadeTone, litTone, toonBand);

        if (mode == 7) {
            float backLight = pow(clamp(dot(V, -L), 0.0, 1.0), 3.0) * 0.45 * softShad;
            vec3 sssTint = mix(albedo, albedo * vec3(1.18, 1.10, 0.88), 0.50);
            celCol += sssTint * sunCol * backLight;
        }

        vec3 celLocal = vec3(0.0);
        if (u_ClusterLights.clusterVp.z > 0.5 && u_ClusterLights.clusterVp.w > 0.5) {
            uint totalLights = min(u_ClusterLights.clusterMeta.x, 256u);
            if (totalLights > 0u) {
                uint spotShadowSlot = u_ClusterLights.clusterMeta.y;
                float zNear = max(u_ClusterLights.clusterZParams.x, 0.05);
                float zFar  = max(u_ClusterLights.clusterZParams.y, zNear + 1.0);
                float linZ  = clamp(-(u_Scene.view * vec4(v_WorldPos, 1.0)).z, zNear, zFar);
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
                        EvalLocalLightCel(u_ClusterLights.lights[idx], idx == spotShadowSlot,
                                          v_WorldPos, nAnime, V, litTone, shadeTone, shift, feather, celLocal);
                    }
                }
            }
        } else {
            int lightCount = min(int(u_Scene.shadowParams.w + 0.5), 8);
            int spotShadowSlot = int(u_Scene.cascadeSplits_SpotIdx.w + 0.5);
            for (int i = 0; i < lightCount; ++i) {
                EvalLocalLightCel(u_Scene.lights[i], i == spotShadowSlot,
                                  v_WorldPos, nAnime, V, litTone, shadeTone, shift, feather, celLocal);
            }
        }
        celCol += celLocal;

        if ((texMask & 16) != 0) {
            vec3 vNorm = normalize(mat3(u_Scene.view) * nAnime);
            vec2 mcUV = clamp(vec2(vNorm.x * 0.5 + 0.5, 0.5 - vNorm.y * 0.5), vec2(0.01), vec2(0.99));
            vec3 mcSample = SampleMatcapTex(mcUV, mat.bindlessTex1.x).rgb * mat.matcap_AlphaScale.rgb;
            celCol += mcSample * (0.45 + 0.55 * toonBand);
        }

        vec3 hairSpec = vec3(0.0);
        if (isHair) {
            vec3 hUp = normalize(mat3(objModel) * vec3(0.0, 1.0, 0.0));
            vec3 T_hair = normalize(hUp - nAnime * dot(hUp, nAnime) + vec3(1e-5, 0.0, 0.0));
            vec3 T1 = normalize(T_hair - 0.10 * nAnime);
            vec3 T2 = normalize(T_hair + 0.08 * nAnime);
            float t1h = clamp(dot(T1, H), -1.0, 1.0);
            float t2h = clamp(dot(T2, H), -1.0, 1.0);
            float sin1 = sqrt(max(1.0 - t1h * t1h, 0.0));
            float sin2 = sqrt(max(1.0 - t2h * t2h, 0.0));
            float angelRing = pow(sin1, 28.0) * 0.45 + pow(sin2, 96.0) * 0.85;
            float ringMask = smoothstep(0.32, 0.58, angelRing) * softShad;
            hairSpec = mix(albedo, vec3(1.0), 0.55) * sunCol * ringMask * 0.42;
        }

        float ndv = max(dot(nAnime, V), 0.0);
        float rimPow = max(mat.toony_Gi_RimMix_Pow.w, 0.5);
        float rimLift = mat.rimColor_Lift.w;
        float rimVal = pow(clamp(1.0 - ndv + rimLift, 0.0, 1.0), rimPow);
        float rimMix = clamp(mat.toony_Gi_RimMix_Pow.z, 0.0, 1.0);
        vec3 rimCol = mat.rimColor_Lift.rgb;
        vec3 animeRim = vec3(0.0);
        if (max(rimCol.r, max(rimCol.g, rimCol.b)) > 0.002) {
            animeRim = rimCol * rimVal * mix(vec3(1.0), sunCol * toonBand + vec3(0.25), rimMix);
        } else {
            float fresnelRim = pow(clamp(1.0 - ndv, 0.0, 1.0), 3.4);
            float rimMask = smoothstep(0.34, 0.78, fresnelRim) * (0.40 + 0.60 * clamp(ndl * 0.5 + 0.5, 0.0, 1.0));
            animeRim = mix(vec3(0.92, 0.94, 1.06), sunCol, 0.45) * rimMask * 0.16;
        }

        float specSheen = isFace ? 0.0 : (smoothstep(0.88, 0.97, max(dot(nAnime, H), 0.0)) * 0.07 * softShad);
        vec3 animeCol = celCol + hairSpec + animeRim + vec3(specSheen) * sunCol + albedo * emissive;
        animeCol = animeCol / (vec3(1.0) + max(animeCol - vec3(1.05), vec3(0.0)) * 0.35);
        outCol = ApplyAtmosphericFogVis(animeCol, v_WorldPos, probeSkyVis);
        outRough = clamp(roughness, 0.02, 1.0);
        outNorm = nAnime;
    } else {
        ShadeAAA(v_WorldPos, N, V, v_Tangent, albedo, metallic, roughness, ao, emissive, advMat, outCol, outRough, outNorm);
    }
    o_Color = vec4(EncodeDisplay(outCol), clamp(objFlags.w * texAlpha * mat.matcap_AlphaScale.w, 0.0, 1.0));
    float encodedRough = (mode == 6 || mode == 7) ? (2.0 + clamp(outRough, 0.02, 1.0)) : clamp(outRough, 0.02, 1.0);
    o_NormalRough = vec4(outNorm * 0.5 + 0.5, encodedRough);
    o_Velocity = ComputeVelocity(v_CurrClip, v_PrevClip);
}
"""

SHADERS["Pbr_FS"] = ("frag", make_pbr_fs(False, False, False))
SHADERS["PbrOpaque_FS"] = ("frag", make_pbr_fs(False, False, True))
SHADERS["PbrInstancedOpaque_FS"] = ("frag", make_pbr_fs(True, False, True))
SHADERS["PbrInstancedMasked_FS"] = ("frag", make_pbr_fs(True, False, False))
SHADERS["PbrInstancedBindlessOpaque_FS"] = ("frag", make_pbr_fs(True, True, True))
SHADERS["PbrInstancedBindlessMasked_FS"] = ("frag", make_pbr_fs(True, True, False))

SHADERS["OutlineStatic_VS"] = ("vert", COMMON_HEADER + r"""
layout(location = 0) in vec3 a_Pos;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_UV;
layout(location = 3) in vec4 a_Color;
layout(location = 4) in vec4 a_Tangent;
layout(location = 5) in vec3 a_SmoothNormal;

layout(location = 0) out vec3 v_WorldPos;
layout(location = 1) out vec3 v_Normal;
layout(location = 2) out vec2 v_UV;
layout(location = 3) out vec4 v_CurrClip;
layout(location = 4) out vec4 v_PrevClip;

void main() {
    int matIdx = clamp(int(u_Obj.extraVec.z + 0.5), 0, 4095);
    MaterialGpu mat = u_Materials.mats[matIdx];
    vec3 smoothN = (dot(a_SmoothNormal, a_SmoothNormal) > 0.0001) ? normalize(a_SmoothNormal) : normalize(a_Normal);

    vec4 wp = u_Obj.model * vec4(a_Pos, 1.0);
    mat3 normalMat = transpose(inverse(mat3(u_Obj.model)));
    vec3 worldSmoothN = normalize(normalMat * smoothN);

    vec4 clipPos = u_Scene.viewProj * wp;
    vec4 clipN = u_Scene.viewProj * vec4(worldSmoothN, 0.0);
    vec2 screenDir = (dot(clipN.xy, clipN.xy) > 1e-8) ? normalize(clipN.xy) : vec2(0.0, 1.0);

    vec2 vpSize = max(u_ClusterLights.clusterVp.zw, vec2(640.0, 360.0));
    float outlineMode = mat.outlineMix_Flags.y;
    float wFactor = mat.outlineCol_Width.w;
    float camDist = max(length(u_Scene.cameraPos_Time.xyz - wp.xyz), 0.35);
    float rawPx = (outlineMode > 1.5)
        ? (wFactor * vpSize.y)
        : (wFactor * 1600.0 / camDist);
    float clampedPx = clamp(rawPx, 0.75, 2.5);
    clipPos.xy += screenDir * (clampedPx * 2.0 / vpSize) * max(clipPos.w, 0.001);
    clipPos.z += 0.00005 * clipPos.w;

    v_WorldPos = wp.xyz;
    v_Normal = worldSmoothN;
    v_UV = a_UV * max(u_Obj.pbrParams.w, 0.001);

    int extraIdx = clamp(int(u_Obj.extraVec.y + 0.5), 0, 4095);
    vec4 prevWp = u_ObjExtra.prevModels[extraIdx] * vec4(a_Pos, 1.0);
    v_CurrClip = u_Scene.currViewProjUnjittered * wp;
    v_PrevClip = u_Scene.prevViewProj * prevWp;
    gl_Position = clipPos;
}
""")

SHADERS["OutlineSkinned_VS"] = ("vert", COMMON_HEADER + r"""
layout(location = 0) in vec3 a_Pos;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_UV;
layout(location = 3) in vec4 a_Color;
layout(location = 4) in vec4 a_Tangent;
layout(location = 5) in uvec4 a_Joints;
layout(location = 6) in vec4 a_Weights;
layout(location = 7) in vec3 a_SmoothNormal;

layout(location = 0) out vec3 v_WorldPos;
layout(location = 1) out vec3 v_Normal;
layout(location = 2) out vec2 v_UV;
layout(location = 3) out vec4 v_CurrClip;
layout(location = 4) out vec4 v_PrevClip;

void main() {
    int matIdx = clamp(int(u_Obj.extraVec.z + 0.5), 0, 4095);
    MaterialGpu mat = u_Materials.mats[matIdx];
    vec3 smoothN = (dot(a_SmoothNormal, a_SmoothNormal) > 0.0001) ? normalize(a_SmoothNormal) : normalize(a_Normal);

    float wSum = a_Weights.x + a_Weights.y + a_Weights.z + a_Weights.w;
    vec4 localPos = vec4(a_Pos, 1.0);
    vec4 prevLocalPos = localPos;
    vec3 localN = smoothN;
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
        localN = normalize(mat3(skinMat) * smoothN);
    }

    vec4 wp = u_Obj.model * localPos;
    mat3 normalMat = transpose(inverse(mat3(u_Obj.model)));
    vec3 worldSmoothN = normalize(normalMat * localN);

    vec4 clipPos = u_Scene.viewProj * wp;
    vec4 clipN = u_Scene.viewProj * vec4(worldSmoothN, 0.0);
    vec2 screenDir = (dot(clipN.xy, clipN.xy) > 1e-8) ? normalize(clipN.xy) : vec2(0.0, 1.0);

    vec2 vpSize = max(u_ClusterLights.clusterVp.zw, vec2(640.0, 360.0));
    float outlineMode = mat.outlineMix_Flags.y;
    float wFactor = mat.outlineCol_Width.w;
    float camDist = max(length(u_Scene.cameraPos_Time.xyz - wp.xyz), 0.35);
    float rawPx = (outlineMode > 1.5)
        ? (wFactor * vpSize.y)
        : (wFactor * 1600.0 / camDist);
    float clampedPx = clamp(rawPx, 0.75, 2.5);
    clipPos.xy += screenDir * (clampedPx * 2.0 / vpSize) * max(clipPos.w, 0.001);
    clipPos.z += 0.00005 * clipPos.w;

    v_WorldPos = wp.xyz;
    v_Normal = worldSmoothN;
    v_UV = a_UV * max(u_Obj.pbrParams.w, 0.001);

    int extraIdx = clamp(int(u_Obj.extraVec.y + 0.5), 0, 4095);
    vec4 prevWp = (extraIdx > 0) ? (u_ObjExtra.prevModels[extraIdx] * prevLocalPos) : wp;
    v_CurrClip = u_Scene.currViewProjUnjittered * wp;
    v_PrevClip = u_Scene.prevViewProj * prevWp;
    gl_Position = clipPos;
}
""")

SHADERS["Outline_FS"] = ("frag", COMMON_HEADER + TONEMAP_LIB + r"""
layout(location = 0) in vec3 v_WorldPos;
layout(location = 1) in vec3 v_Normal;
layout(location = 2) in vec2 v_UV;
layout(location = 3) in vec4 v_CurrClip;
layout(location = 4) in vec4 v_PrevClip;

layout(location = 0) out vec4 o_Color;
layout(location = 1) out vec4 o_NormalRough;
layout(location = 2) out vec2 o_Velocity;

void main() {
    int texMask = int(u_Obj.flags.z + 0.5);
    vec4 texSample = ((texMask & 1) != 0) ? texture(u_AlbedoTex, v_UV) : vec4(1.0);
    if (u_Obj.flags.y > 0.005 && texSample.a < u_Obj.flags.y) discard;

    int matIdx = clamp(int(u_Obj.extraVec.z + 0.5), 0, 4095);
    MaterialGpu mat = u_Materials.mats[matIdx];

    vec3 baseCol = max(u_Obj.baseColor_Emissive.rgb, vec3(0.0)) * texSample.rgb;
    vec3 outBase = mat.outlineCol_Width.rgb;
    if (max(outBase.r, max(outBase.g, outBase.b)) < 0.005) {
        outBase = baseCol * 0.22;
    }
    vec3 sunCol = min(u_Scene.sunColor_Tod.rgb * max(u_Scene.sunDir_Intensity.w, 0.5), vec3(1.15));
    vec3 litCol = outBase * max(baseCol, vec3(0.18)) * (sunCol * 0.65 + vec3(0.35));
    vec3 outCol = mix(outBase, litCol, clamp(mat.outlineMix_Flags.x, 0.0, 1.0));
    outCol = ApplyAtmosphericFog(outCol, v_WorldPos);

    vec3 outNorm = normalize(v_Normal);
    o_Color = vec4(EncodeDisplay(outCol), 1.0);
    o_NormalRough = vec4(outNorm * 0.5 + 0.5, 2.85);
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
invariant gl_Position;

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
layout(early_fragment_tests) in;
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
    float detail = mix(0.88, 1.12, nMacro * 0.6 + nMicro * 0.4);

    vec3 tint0 = pow(max(u_Scene.terrainLayerTints[0].rgb, vec3(0.0)), vec3(2.2));
    vec3 tint1 = pow(max(u_Scene.terrainLayerTints[1].rgb, vec3(0.0)), vec3(2.2));
    vec3 tint2 = pow(max(u_Scene.terrainLayerTints[2].rgb, vec3(0.0)), vec3(2.2));
    vec3 tint3 = pow(max(u_Scene.terrainLayerTints[3].rgb, vec3(0.0)), vec3(2.2));

    vec3 c0 = tint0 * pow(vec3(0.32, 0.58, 0.24), vec3(2.2)) * detail;
    vec3 c1 = tint1 * pow(vec3(0.50, 0.46, 0.40), vec3(2.2)) * detail;
    vec3 c2 = tint2 * pow(vec3(0.38, 0.37, 0.40), vec3(2.2)) * detail;
    vec3 c3 = tint3 * pow(vec3(0.84, 0.86, 0.88), vec3(2.2)) * detail;

    if ((texMask & 1) != 0) c0 = SampleTriplanarTerrain(u_TerrainAlbedo0, v_WorldPos, N, sc0) * tint0 * mix(0.92, 1.08, nMacro);
    if ((texMask & 2) != 0) c1 = SampleTriplanarTerrain(u_TerrainAlbedo1, v_WorldPos, N, sc1) * tint1 * mix(0.92, 1.08, nMacro);
    if ((texMask & 4) != 0) c2 = SampleTriplanarTerrain(u_TerrainAlbedo2, v_WorldPos, N, sc2) * tint2 * mix(0.92, 1.08, nMacro);
    if ((texMask & 8) != 0) c3 = SampleTriplanarTerrain(u_TerrainAlbedo3, v_WorldPos, N, sc3) * tint3 * mix(0.92, 1.08, nMacro);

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
    float maxH = max(max(h.x, h.y), max(h.z, h.w)) - 0.14;
    vec4 hb = max(h - vec4(maxH), vec4(0.0));
    hb /= max(hb.x + hb.y + hb.z + hb.w, 0.001);

    vec3 albedo = c0 * hb.x + c1 * hb.y + c2 * hb.z + c3 * hb.w;
    float roughness = clamp(0.84 * hb.x + 0.78 * hb.y + 0.72 * hb.z + 0.62 * hb.w + (nMicro - 0.5) * 0.08, 0.55, 0.95);

    vec3 geomN = N;
    if ((texMask & 240) != 0) {
        vec3 nAccum = vec3(0.0);
        float nW = 0.0;
        if ((texMask & 16) != 0 && hb.x > 0.01) { nAccum += SampleTriplanarNormalTerrain(u_TerrainNormal0, v_WorldPos, geomN, sc0, 0.55) * hb.x; nW += hb.x; }
        if ((texMask & 32) != 0 && hb.y > 0.01) { nAccum += SampleTriplanarNormalTerrain(u_TerrainNormal1, v_WorldPos, geomN, sc1, 0.55) * hb.y; nW += hb.y; }
        if ((texMask & 64) != 0 && hb.z > 0.01) { nAccum += SampleTriplanarNormalTerrain(u_TerrainNormal2, v_WorldPos, geomN, sc2, 0.72) * hb.z; nW += hb.z; }
        if ((texMask & 128) != 0 && hb.w > 0.01) { nAccum += SampleTriplanarNormalTerrain(u_TerrainNormal3, v_WorldPos, geomN, sc3, 0.52) * hb.w; nW += hb.w; }
        if (nW > 0.001) {
            N = normalize(mix(geomN, normalize(nAccum), clamp(nW, 0.0, 1.0) * 0.75));
        }
    }

    // Slope-aware softened normal for clean stylized anime terrain shading (no muddy puddles)
    float slopeWeight = clamp(1.0 - geomN.y, 0.0, 1.0);
    vec3 nSoft = normalize(mix(geomN, N, mix(0.45, 0.75, slopeWeight)));
    vec3 L = normalize(u_Scene.sunDir_Intensity.xyz);
    float shadow = CalculateCascadedShadow(v_WorldPos, nSoft, L);
    float softShad = mix(0.46, 1.0, shadow);
    float ndl = dot(nSoft, L);
    float wrapDiff = clamp((ndl + 0.34) / 1.34, 0.0, 1.0);
    float celRamp = mix(wrapDiff, smoothstep(-0.14, 0.36, ndl), 0.42) * softShad;

    vec3 sunCol = min(u_Scene.sunColor_Tod.rgb * max(u_Scene.sunDir_Intensity.w, 0.65), vec3(1.25, 1.18, 1.10));
    vec3 probeBounce = vec3(0.0);
    float probeSkyVis = 1.0;
    SampleLightProbeGI(v_WorldPos, probeBounce, probeSkyVis);
    float indoorSkyScale = mix(0.08, 1.0, probeSkyVis);
    vec3 skyEnvDiff = textureLod(u_EnvCubemap, nSoft, 5.0).rgb * indoorSkyScale;
    vec3 skyVioletFill = mix(vec3(0.36, 0.38, 0.54), vec3(0.62, 0.68, 0.88), clamp(nSoft.y * 0.5 + 0.5, 0.0, 1.0)) * (0.26 + 0.38 * indoorSkyScale);
    vec3 giAmb = skyEnvDiff * 0.28 + u_Scene.ambientColor_Sky.rgb * (0.26 * indoorSkyScale) + probeBounce * 0.36 + skyVioletFill;

    vec3 litTone = albedo * (sunCol * 0.86 + giAmb * 0.82);
    vec3 shadeTone = albedo * mix(vec3(0.76, 0.78, 0.96), vec3(0.88, 0.90, 1.0), 0.35) * (giAmb * 1.10);
    vec3 outCol = mix(shadeTone, litTone, celRamp);

    // Subtle sunlit grass slope rim lift
    float rimFres = pow(clamp(1.0 - max(dot(nSoft, V), 0.0), 0.0, 1.0), 4.0) * celRamp * 0.08;
    outCol += albedo * sunCol * rimFres;

    // Local Clustered Point / Spot Lights on Stylized Terrain
    vec3 localTerrainLight = vec3(0.0);
    if (u_ClusterLights.clusterVp.z > 0.5 && u_ClusterLights.clusterVp.w > 0.5) {
        uint totalLights = min(u_ClusterLights.clusterMeta.x, 256u);
        if (totalLights > 0u) {
            uint spotShadowSlot = u_ClusterLights.clusterMeta.y;
            float zNear = max(u_ClusterLights.clusterZParams.x, 0.05);
            float zFar  = max(u_ClusterLights.clusterZParams.y, zNear + 1.0);
            float linZ  = clamp(-(u_Scene.view * vec4(v_WorldPos, 1.0)).z, zNear, zFar);
            vec2 clVpLoc = clamp((gl_FragCoord.xy - u_ClusterLights.clusterVp.xy) / u_ClusterLights.clusterVp.zw,
                                 vec2(0.0), vec2(0.9999));
            uint numX = max(uint(u_ClusterLights.clusterZParams.z + 0.5), 1u);
            uint numY = max(uint(u_ClusterLights.clusterZParams.w + 0.5), 1u);
            uint cx = min(uint(clVpLoc.x * float(numX)), numX - 1u);
            uint cy = min(uint(clVpLoc.y * float(numY)), numY - 1u);
            float zNorm = clamp(log(linZ / zNear) / log(zFar / zNear), 0.0, 0.9999);
            uint cz = min(uint(zNorm * 24.0), 23u);
            uvec2 cell = u_ClusterGrid.cells[(cz * numY + cy) * numX + cx];
            uint count = min(cell.y, 32u);
            for (uint k = 0u; k < count; ++k) {
                uint idx = u_ClusterGrid.indices[cell.x + k];
                if (idx < totalLights) {
                    EvalLocalLightCel(u_ClusterLights.lights[idx], idx == spotShadowSlot,
                                      v_WorldPos, nSoft, V, litTone, shadeTone, -0.10, 0.35, localTerrainLight);
                }
            }
        }
    } else {
        int lightCount = min(int(u_Scene.shadowParams.w + 0.5), 8);
        int spotShadowSlot = int(u_Scene.cascadeSplits_SpotIdx.w + 0.5);
        for (int i = 0; i < lightCount; ++i) {
            EvalLocalLightCel(u_Scene.lights[i], i == spotShadowSlot,
                              v_WorldPos, nSoft, V, litTone, shadeTone, -0.10, 0.35, localTerrainLight);
        }
    }
    outCol += localTerrainLight;
    outCol = ApplyAtmosphericFogVis(outCol, v_WorldPos, probeSkyVis);

    o_Color = vec4(EncodeDisplay(outCol), 1.0);
    o_NormalRough = vec4(nSoft * 0.5 + 0.5, roughness);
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

    vec3 albedo = max(u_Obj.baseColor_Emissive.rgb, vec3(0.0)) *
                  max(v_Color.rgb, vec3(0.0));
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
            if (u_Obj.flags.y > 0.005 && texSample.a < u_Obj.flags.y) discard;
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
    vec3 skyDiff = textureLod(u_EnvCubemap, N, 5.0).rgb * indoorSkyScale;
    vec3 skySpec = textureLod(u_EnvCubemap, reflect(-V, N), roughness * 5.0).rgb * mix(0.08, 1.0, probeSkyVis);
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

    vec3 tint0 = pow(max(u_Scene.terrainLayerTints[0].rgb, vec3(0.0)), vec3(2.2));
    vec3 tint1 = pow(max(u_Scene.terrainLayerTints[1].rgb, vec3(0.0)), vec3(2.2));
    vec3 tint2 = pow(max(u_Scene.terrainLayerTints[2].rgb, vec3(0.0)), vec3(2.2));
    vec3 tint3 = pow(max(u_Scene.terrainLayerTints[3].rgb, vec3(0.0)), vec3(2.2));

    vec3 c0 = tint0 * pow(vec3(0.32, 0.58, 0.24), vec3(2.2));
    vec3 c1 = tint1 * pow(vec3(0.50, 0.46, 0.40), vec3(2.2));
    vec3 c2 = tint2 * pow(vec3(0.38, 0.37, 0.40), vec3(2.2));
    vec3 c3 = tint3 * pow(vec3(0.84, 0.86, 0.88), vec3(2.2));
    if ((texMask & 1) != 0) c0 = SampleTriplanarTerrainP(u_TerrainAlbedo0, v_WorldPos, N, sc0) * tint0;
    if ((texMask & 2) != 0) c1 = SampleTriplanarTerrainP(u_TerrainAlbedo1, v_WorldPos, N, sc1) * tint1;
    if ((texMask & 4) != 0) c2 = SampleTriplanarTerrainP(u_TerrainAlbedo2, v_WorldPos, N, sc2) * tint2;
    if ((texMask & 8) != 0) c3 = SampleTriplanarTerrainP(u_TerrainAlbedo3, v_WorldPos, N, sc3) * tint3;

    vec4 w = max(v_SplatWeights, vec4(0.0));
    float wSum = w.x + w.y + w.z + w.w;
    w = (wSum > 0.001) ? (w / wSum) : vec4(1.0, 0.0, 0.0, 0.0);
    vec3 albedo = c0 * w.x + c1 * w.y + c2 * w.z + c3 * w.w;

    vec3 L = normalize(u_Scene.sunDir_Intensity.xyz);
    float shadow = CalculateCascadedShadow(v_WorldPos, N, L);
    vec3 sunRadiance = u_Scene.sunColor_Tod.rgb * u_Scene.sunDir_Intensity.w;
    vec3 skyDiff = textureLod(u_EnvCubemap, N, 5.0).rgb;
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
    float fType = a_Color.a; // 0=Grass, 1=Fern, 2=Flower, 3=Moss, 4=Bark, 5=TallPine, 6=BroadleafOak

    if (fType > 3.5 && fType < 4.5) {
        // Rigid tree bark / trunk: zero sway
    } else if (fType >= 4.5) {
        // Gentle canopy bough / crown sway
        float boughSway = sin(time * 1.45 + pos.x * 0.18 + pos.z * 0.16 + pos.y * 0.25) * 0.08 * windStr;
        float leafTremor = cos(time * 3.4 + pos.x * 1.7 + pos.z * 1.9) * 0.02 * windStr;
        pos.x += (boughSway + leafTremor) * tipWeight * tipWeight;
        pos.z += (boughSway * 0.65 - leafTremor) * tipWeight * tipWeight;
    } else {
        // Breezy multi-harmonic meadow wind + interactive player push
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
    int texMask = int(u_Obj.flags.z + 0.5);
    float fType = v_Color.a;
    bool isBark = (fType > 3.5 && fType < 4.5);

    vec3 baseTint = pow(max(v_Color.rgb, vec3(0.02)), vec3(2.2));
    float tipAO = mix(0.55, 1.15, clamp(v_UV.y, 0.0, 1.0));
    vec3 albedo = baseTint * tipAO;

    bool hasTex = (!isBark && (texMask & 1) != 0);
    bool hasTexAlpha = (hasTex && (texMask & 8) != 0);
    if (hasTex) {
        vec4 texSample = texture(u_AlbedoTex, v_UV);
        if (hasTexAlpha) {
            float cutoff = (u_Obj.flags.y > 0.005) ? u_Obj.flags.y : 0.35;
            if (texSample.a < cutoff) discard;
        }
        albedo *= texSample.rgb;
    }
    if (!hasTexAlpha) {
        // Procedural silhouette cutout for untextured FoliageSystem, opaque-RGB textures, & bark furrow shading
        if (fType < 0.5) {
            float bladeHalfW = 0.46 * (1.0 - clamp(v_UV.y, 0.0, 1.0) * 0.88);
            if (abs(v_UV.x - 0.5) > bladeHalfW + 0.032) discard;
        } else if (fType < 1.5) {
            vec2 p = (v_UV - vec2(0.5, 0.42)) * 2.0;
            float r = length(p);
            float theta = atan(p.y, p.x);
            float lobe = 0.78 + 0.28 * sin(theta * 3.0 + 1.57) - 0.18 * cos(theta * 6.0) - 0.35 * p.y;
            if (r - lobe > 0.04 || p.y < -0.85) discard;
        } else if (fType < 2.5) {
            vec2 p = (v_UV - vec2(0.5, 0.5)) * 2.0;
            float r = length(p);
            float theta = atan(p.y, p.x);
            float petalR = 0.72 + 0.26 * sin(theta * 5.0);
            if (r > petalR) discard;
            if (r < 0.28) albedo = pow(vec3(0.95, 0.76, 0.16), vec3(2.2));
        } else if (fType < 3.5) {
            vec2 p = (v_UV - vec2(0.5, 0.5)) * 2.0;
            if (length(p) + sin(p.x * 12.0) * cos(p.y * 12.0) * 0.15 > 0.90) discard;
        } else if (isBark) {
            float furrow = sin(v_UV.x * 28.0 + sin(v_WorldPos.y * 3.5) * 1.2) * 0.5 + 0.5;
            albedo *= mix(0.55, 1.05, furrow);
        } else if (fType < 5.5) {
            float uDist = abs(v_UV.x - 0.5);
            float v = clamp(v_UV.y, 0.0, 1.0);
            float mainTaper = 0.48 * (1.0 - pow(v, 1.18) * 0.64);
            float lateralSprigs = sin(v * 20.0 - uDist * 9.0) * 0.065 + cos(v * 41.0 + uDist * 22.0) * 0.032;
            if (uDist > mainTaper + lateralSprigs + 0.032) discard;
        } else {
            vec2 p = (v_UV - vec2(0.5, 0.5)) * 2.0;
            float r = length(p);
            float theta = atan(p.y, p.x);
            float leafCluster = 0.82 + 0.14 * sin(theta * 6.0) - 0.08 * cos(theta * 12.0);
            if (r > leafCluster + 0.038) discard;
        }
    }

    float shadow = CalculateCascadedShadow(v_WorldPos, N, L);
    float softShad = mix(0.55, 1.0, shadow);
    float ndl = dot(N, L);
    float wrapDiffuse = max((ndl + 0.48) / 1.48, 0.0);
    float celRamp = mix(wrapDiffuse, smoothstep(-0.20, 0.35, ndl), 0.48) * softShad;

    float sssScale = clamp(u_Scene.jitter_Dof_Sss.z + 0.35, 0.35, 1.4);
    float backTrans = isBark ? 0.0 : (pow(max(dot(V, -L), 0.0), 3.0) * 0.72 * clamp(v_UV.y, 0.25, 1.0) * sssScale * softShad);
    vec3 sssTint = mix(albedo, albedo * vec3(1.20, 1.38, 0.62), 0.55);

    vec3 sunCol = min(u_Scene.sunColor_Tod.rgb * max(u_Scene.sunDir_Intensity.w, 0.65), vec3(1.22, 1.16, 1.08));
    vec3 probeBounce = vec3(0.0);
    float probeSkyVis = 1.0;
    SampleLightProbeGI(v_WorldPos, probeBounce, probeSkyVis);
    float indoorSkyScale = mix(0.25, 1.0, probeSkyVis);
    vec3 skyIrr = textureLod(u_EnvCubemap, N, 5.0).rgb * indoorSkyScale;
    vec3 skyFill = mix(vec3(0.42, 0.44, 0.62), vec3(0.70, 0.78, 0.94), 0.5) * (0.28 * indoorSkyScale);
    vec3 ambient = (mix(u_Scene.ambientColor_Sky.rgb * 0.48 * indoorSkyScale, skyIrr * 0.65, 0.60) + probeBounce * 0.40 + skyFill) * albedo;
    vec3 direct = (albedo * celRamp + sssTint * backTrans) * sunCol;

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
    color = ApplyAtmosphericFogVis(color, v_WorldPos, probeSkyVis);
    o_Color = vec4(EncodeDisplay(color), 1.0);
    o_NormalRough = vec4(N * 0.5 + 0.5, 2.65); // Cel-safe mask >= 1.5 prevents muddy GTAO grass blobs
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
layout(location = 5) out float v_Crest;

void main() {
    vec4 wp = u_Obj.model * vec4(a_Pos, 1.0);
    float t = u_Scene.waterShallow_Time.w;

    // Long harbour swell resolved by the 128x128 grid, with analytic normals.
    vec2 d1 = normalize(vec2(0.707, 0.707));
    vec2 d2 = normalize(vec2(-0.8, 0.6));
    vec2 d3 = normalize(vec2(0.3, -0.95));
    float w1 = dot(d1, wp.xz) * 0.16 + t * 0.55;
    float w2 = dot(d2, wp.xz) * 0.37 - t * 0.78;
    float w3 = dot(d3, wp.xz) * 0.82 + t * 1.18;
    float waveY = sin(w1) * 0.450 + sin(w2) * 0.170 + sin(w3) * 0.060;
    float pDist = length(wp.xz - u_Scene.playerPos_Lumen.xz);
    float wake = sin(pDist * 16.0 - t * 10.0) * exp(-pDist * 2.2) * 0.026;
    wp.y += waveY + wake;

    float dhx = cos(w1) * 0.450 * 0.16 * d1.x +
                cos(w2) * 0.170 * 0.37 * d2.x +
                cos(w3) * 0.060 * 0.82 * d3.x;
    float dhz = cos(w1) * 0.450 * 0.16 * d1.y +
                cos(w2) * 0.170 * 0.37 * d2.y +
                cos(w3) * 0.060 * 0.82 * d3.y;

    v_WorldPos = wp.xyz;
    v_Normal = normalize(vec3(-dhx * 5.2, 1.0, -dhz * 5.2));
    v_Crest = clamp(waveY * 1.65 + 0.5, 0.0, 1.0);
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
layout(location = 5) in float v_Crest;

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
        // Three world-scale scrolling ripple layers. Large tiles avoid the
        // sub-metre normal-map moire that read as woven fabric on open water.
        const mat2 rotA = mat2(0.825, -0.565, 0.565, 0.825);
        const mat2 rotB = mat2(-0.505, 0.863, -0.863, -0.505);
        const mat2 rotC = mat2(-0.654, -0.757, 0.757, -0.654);
        vec2 warpUV = vec2(WaterNoise(v_UV * 0.17 + vec2(t * 0.020, 0.0)),
                           WaterNoise(v_UV * 0.13 - vec2(0.0, t * 0.017)));
        vec2 baseUV = v_UV + (warpUV - 0.5) * 2.6;
        vec2 uv1 = (rotA * baseUV) * 0.105 + vec2(t * 0.0040, t * 0.0025);
        vec2 uv2 = (rotB * baseUV) * 0.265 + vec2(-t * 0.0030, t * 0.0045);
        vec2 uv3 = (rotC * baseUV) * 0.470 + vec2(t * 0.0060, -t * 0.0038);
        vec3 n1 = texture(u_NormalTex, uv1).xyz * 2.0 - 1.0;
        vec3 n2 = texture(u_NormalTex, uv2).xyz * 2.0 - 1.0;
        vec3 n3 = texture(u_NormalTex, uv3).xyz * 2.0 - 1.0;
        vec3 nSum = normalize(vec3(n1.x * 0.34 + n2.x * 0.26 + n3.x * 0.18, 1.0,
                                   n1.y * 0.34 + n2.y * 0.26 + n3.y * 0.18));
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

    // Rain dimples near the camera keep the surface alive even when the normal map
    // would otherwise settle into a static, lacquer-like sheen.
    float rainDist = length(u_Scene.cameraPos_Time.xyz - v_WorldPos);
    float rainFade = 1.0 - smoothstep(8.0, 32.0, rainDist);
    if (rainFade > 0.001) {
        vec2 rp = v_WorldPos.xz * 1.9;
        const float rEps = 0.075;
        float rhC = WaterRippleHeight(rp, t * 1.7);
        float rhX = WaterRippleHeight(rp + vec2(rEps, 0.0), t * 1.7);
        float rhZ = WaterRippleHeight(rp + vec2(0.0, rEps), t * 1.7);
        N = normalize(N + vec3(-(rhX - rhC) * 1.9, 0.0, -(rhZ - rhC) * 1.9) * rainFade);
    }

    vec3 V = normalize(u_Scene.cameraPos_Time.xyz - v_WorldPos);
    vec3 L = normalize(u_Scene.sunDir_Intensity.xyz);
    vec3 H = normalize(V + L);

    // Reconstruct water depth from read-only m_HdrDepth (bound at set=1, binding=2 when (texMask & 4) != 0)
    float waterDepth = 1.6;
    if ((texMask & 4) != 0) {
        vec2 depthUV = clamp(gl_FragCoord.xy / max(vec2(textureSize(u_ArmTex, 0)), vec2(1.0)), vec2(0.001), vec2(0.999));
        float sceneD = texture(u_ArmTex, depthUV).r;
        if (sceneD < 0.9998) {
            vec2 vpLoc = (u_ClusterLights.clusterVp.z > 0.5 && u_ClusterLights.clusterVp.w > 0.5)
                ? clamp((gl_FragCoord.xy - u_ClusterLights.clusterVp.xy) / u_ClusterLights.clusterVp.zw, vec2(0.001), vec2(0.999))
                : depthUV;
            vec2 ndcXY = vec2(vpLoc.x * 2.0 - 1.0, 1.0 - vpLoc.y * 2.0);
            vec4 bedH = u_Scene.invViewProj * vec4(ndcXY, sceneD, 1.0);
            vec3 bedPos = bedH.xyz / max(abs(bedH.w), 0.0001);
            waterDepth = max(v_WorldPos.y - bedPos.y, 0.0);
        } else {
            waterDepth = 4.0;
        }
    }

    float fresnel = 0.04 + 0.96 * pow(clamp(1.0 - max(dot(N, V), 0.0), 0.0, 1.0), 4.2);
    vec3 shallowCol = pow(max(u_Scene.waterShallow_Time.rgb, vec3(0.0)), vec3(2.2));
    vec3 deepCol = pow(max(u_Scene.waterDeep_Extra.rgb, vec3(0.0)), vec3(2.2));
    float depthFactor = 1.0 - exp(-waterDepth * 1.35);
    vec3 waterBody = mix(shallowCol, deepCol, clamp(depthFactor * 0.85 + fresnel * 0.22, 0.0, 1.0));

    // Animated shoreline foam + smooth shoreline edge feathering
    float foamNoise = WaterNoise(v_WorldPos.xz * 3.8 + vec2(t * 0.45, -t * 0.32)) * 0.65 +
                      WaterNoise(v_WorldPos.xz * 9.5 - vec2(t * 0.70,  t * 0.50)) * 0.35;
    float shoreBand = 1.0 - smoothstep(0.02, 0.34, waterDepth);
    float shoreRipple = sin(waterDepth * 26.0 - t * 3.2) * 0.5 + 0.5;
    float foamMask = clamp(shoreBand * smoothstep(0.30, 0.66, foamNoise + shoreRipple * 0.35), 0.0, 1.0);
    // Open-water whitecaps riding the swell crests.
    float openFoam = smoothstep(0.72, 0.97, v_Crest) * smoothstep(0.38, 0.72, foamNoise)
                   * smoothstep(6.0, 22.0, length(u_Scene.cameraPos_Time.xyz - v_WorldPos))
                   * (1.0 - shoreBand) * (1.0 - smoothstep(55.0, 110.0, length(u_Scene.cameraPos_Time.xyz - v_WorldPos)));
    foamMask = max(foamMask, openFoam * 0.42);
    float edgeFeather = smoothstep(0.0, 0.08, waterDepth);

    vec3 R = reflect(-V, N);
    vec3 probeBounceW = vec3(0.0);
    float probeSkyVisW = 1.0;
    SampleLightProbeGI(v_WorldPos, probeBounceW, probeSkyVisW);
    vec3 envReflect = SampleEnvironmentSpecular(v_WorldPos, R, 0.04, probeSkyVisW);
    // Cold North Atlantic cast: storm light reads slate, never milky beige.
    envReflect *= vec3(0.48, 0.65, 0.78);
    envReflect = min(envReflect, vec3(0.30, 0.35, 0.38));
    envReflect = mix(envReflect, vec3(0.140, 0.172, 0.188), 0.72);
    vec3 animeSkyLift = mix(u_Scene.skyHorizon_FogFalloff.rgb, u_Scene.skyZenith_FogDensity.rgb, clamp(R.y * 1.4, 0.0, 1.0));
    envReflect = mix(envReflect, max(envReflect, animeSkyLift * 0.55), 0.12);

    float sunShadow = CalculateCascadedShadow(v_WorldPos, N, L);
    float sunGlint = min(pow(max(dot(N, H), 0.0), 280.0) * 10.0 * sunShadow, 3.5);
    float sparkleNoise = WaterNoise(v_WorldPos.xz * 14.0 + vec2(t * 1.6, -t * 1.2));
    float sparkle = min(smoothstep(0.84, 0.98, sparkleNoise) * pow(max(dot(N, H), 0.0), 32.0) * 3.2 * sunShadow, 1.8);

    vec3 sunCol = min(mix(u_Scene.sunColor_Tod.rgb, vec3(0.72, 0.82, 0.90), 0.62) * max(u_Scene.sunDir_Intensity.w, 0.65), vec3(1.05));
    vec3 foamCol = vec3(0.82, 0.89, 0.93) * (0.46 + 0.54 * max(dot(N, L), 0.0));
    vec3 color = mix(waterBody * (0.52 + 0.48 * max(dot(N, L), 0.0)), envReflect, clamp(0.08 + fresnel * 0.36, 0.0, 0.56));
    color = mix(color, vec3(0.028, 0.062, 0.072), 0.24);
    // Long wind streaks break the mirror into moving bands of dark upwelling and pale sky.
    float streak = WaterNoise(vec2(v_WorldPos.x * 0.040, v_WorldPos.z * 0.19) + vec2(t * 0.018, -t * 0.045));
    color = mix(color, color * vec3(0.58, 0.72, 0.80), smoothstep(0.44, 0.84, streak) * 0.26);
    color *= mix(0.74, 1.12, v_Crest);
    color = mix(color, color * vec3(0.58, 0.82, 0.90), 0.52);
    color = mix(color, min(color, vec3(0.30, 0.38, 0.41)), 0.70);
    color = mix(color, foamCol, foamMask * 0.72) + sunCol * (sunGlint + sparkle) * 0.55;
    color = ApplyAtmosphericFogVis(color, v_WorldPos, probeSkyVisW);
    float alphaOut = clamp((0.68 + depthFactor * 0.22 + fresnel * 0.14) * mix(0.28, 1.0, edgeFeather) + foamMask * 0.35, 0.18, 0.96);
    o_Color = vec4(EncodeDisplay(color), alphaOut);
    // Water runs with read-only depth (m_HdrDepth holds seabed underneath); mark roughness >= 0.99
    // so screen-space SSR skips seabed-vs-wave-normal self-intersection flicker while preserving
    // Water_FS cubemap/probe reflections and o_Velocity for TAA.
    o_NormalRough = vec4(N * 0.5 + 0.5, 0.99);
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
float LinearizeViewZ(float depth) {
    float z = u_Post.invProj[2][2] * depth + u_Post.invProj[3][2];
    float w = u_Post.invProj[2][3] * depth + u_Post.invProj[3][3];
    return z / max(abs(w), 0.00001) * (w >= 0.0 ? 1.0 : -1.0);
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
    vec2 blurStep = texel * 1.65;
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            vec2 sUV = ClampToVpUV(texUV + vec2(float(x), float(y)) * blurStep);
            float sAO = texture(u_Tex0, sUV).r;
            float sDepth = texture(u_Tex1, sUV).r;
            vec3 sNorm = normalize(texture(u_Tex2, sUV).rgb * 2.0 - 1.0);
            float dW = exp(-abs(cDepth - sDepth) * 400.0);
            float nW = pow(max(dot(cNorm, sNorm), 0.0), 8.0);
            float kW = exp(-float(x * x + y * y) * 0.35);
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
    if (roughness > 0.58) { o_SSR = vec4(0.0); return; }

    vec3 viewPos = ReconstructViewPos(texUV, depth);
    vec3 worldNormal = normalize(normRough.rgb * 2.0 - 1.0);
    vec3 viewNormal = normalize(mat3(u_Post.view) * worldNormal);

    // Depth-aware 5-tap normal prefilter at half-res to suppress high-frequency
    // normal-map aliasing under sub-pixel TAA jitter.
    {
        vec2 fullTexel = u_Post.fbSize.zw;
        float cZ = abs(viewPos.z);
        vec3 nSum = viewNormal * 2.0;
        const vec2 kOff[4] = vec2[](
            vec2(-1.0,  0.0), vec2( 1.0,  0.0),
            vec2( 0.0, -1.0), vec2( 0.0,  1.0)
        );
        for (int k = 0; k < 4; ++k) {
            vec2 nUV = ClampToVpUV(texUV + kOff[k] * fullTexel);
            float nd = texture(u_Tex0, nUV).r;
            if (nd < 0.9998) {
                float nZ = abs(LinearizeViewZ(nd));
                float zW = exp(-abs(cZ - nZ) / max(cZ, 0.15) * 35.0);
                vec4 nr = texture(u_Tex1, nUV);
                if (nr.a <= 0.65) {
                    vec3 nv = normalize(mat3(u_Post.view) * normalize(nr.rgb * 2.0 - 1.0));
                    float alignW = smoothstep(0.65, 0.98, dot(viewNormal, nv));
                    nSum += nv * (zW * alignW);
                }
            }
        }
        viewNormal = normalize(nSum);
    }

    vec3 viewDir = normalize(viewPos);
    vec3 reflectDir = normalize(reflect(viewDir, viewNormal));
    float camFade = clamp(1.0 - max(dot(-viewDir, reflectDir), 0.0), 0.0, 1.0);
    if (camFade <= 0.005) { o_SSR = vec4(0.0); return; }

    // Temporally animated Interleaved Gradient Noise (accumulated cleanly by SsrBlur_FS)
    float framePhase = mod(u_Post.taaParams.w, 16.0);
    vec2 ignCoord = gl_FragCoord.xy + vec2(framePhase * 5.588238, framePhase * 3.719214);
    float ign = fract(52.9829189 * fract(dot(ignCoord, vec2(0.06711056, 0.00583715))));
    float texDither = texture(u_Tex3, gl_FragCoord.xy * 0.25).r;
    float dither = fract(ign * 0.75 + texDither * 0.25);

    int maxSteps = clamp(int(u_Post.ssrParams.y + 0.5), 24, 48);
    float stepSize = max(u_Post.ssrParams.z, 0.10);
    float baseThickness = max(u_Post.ssrParams.w, 0.18);

    // Normal + distance self-intersection bias prevents floor/wall reflection acne flicker
    float startBias = max(0.025, abs(viewPos.z) * 0.0035);
    vec3 curPos = viewPos + viewNormal * startBias + reflectDir * (stepSize * (0.35 + dither * 0.65));
    vec2 hitUV = vec2(0.0);
    bool hit = false;
    float finalDiff = 0.0;
    float hitThick = baseThickness;
    vec2 vpMin = VpMinUV();
    vec2 vpMax = VpMaxUV();

    for (int i = 0; i < maxSteps; ++i) {
        if (curPos.z >= -0.05) break;
        vec4 p = u_Post.proj * vec4(curPos, 1.0);
        if (abs(p.w) < 0.0001) break;
        vec2 sUV = VpLocalToTexUV(NdcToVpLocal(p.xy / p.w));
        if (sUV.x <= vpMin.x || sUV.x >= vpMax.x || sUV.y <= vpMin.y || sUV.y >= vpMax.y) break;

        float sDepth = texture(u_Tex0, sUV).r;
        float curThick = max(baseThickness, stepSize * 1.65);
        if (sDepth < 0.9998) {
            float sViewZ = LinearizeViewZ(sDepth);
            float diff = sViewZ - curPos.z;
            if (diff >= 0.0 && diff < curThick) {
                hit = true;
                hitUV = sUV;
                finalDiff = diff;
                hitThick = curThick;
                vec3 aPos = curPos - reflectDir * stepSize;
                vec3 bPos = curPos;
                for (int b = 0; b < 5; ++b) {
                    vec3 mPos = 0.5 * (aPos + bPos);
                    vec4 pm = u_Post.proj * vec4(mPos, 1.0);
                    if (abs(pm.w) < 0.0001) break;
                    vec2 mUV = ClampToVpUV(VpLocalToTexUV(NdcToVpLocal(pm.xy / pm.w)));
                    float md = texture(u_Tex0, mUV).r;
                    float mdiff = LinearizeViewZ(md) - mPos.z;
                    if (md < 0.9998 && mdiff >= 0.0 && mdiff < curThick) {
                        bPos = mPos; hitUV = mUV; finalDiff = mdiff;
                    } else {
                        aPos = mPos;
                    }
                }
                break;
            }
        }
        curPos += reflectDir * stepSize;
        stepSize *= 1.05;
    }

    if (!hit) { o_SSR = vec4(0.0); return; }

    vec3 hitWorldN = normalize(texture(u_Tex1, hitUV).rgb * 2.0 - 1.0);
    vec3 hitViewN = normalize(mat3(u_Post.view) * hitWorldN);
    float edgeHitFade = smoothstep(0.04, 0.28, clamp(-dot(reflectDir, hitViewN), 0.0, 1.0));
    float thicknessFade = 1.0 - smoothstep(hitThick * 0.40, hitThick * 1.05, finalDiff);
    vec2 vpLocHit = TexUVToVpLocal(hitUV);
    vec2 border = smoothstep(vec2(0.0), vec2(0.14), vpLocHit) * (1.0 - smoothstep(vec2(0.86), vec2(1.0), vpLocHit));
    float screenFade = clamp(border.x * border.y, 0.0, 1.0);

    float NoV = max(dot(viewNormal, -viewDir), 0.0);
    float fresnel = 0.04 + 0.96 * pow(1.0 - NoV, 5.0);
    float smoothness = 1.0 - smoothstep(0.08, 0.58, roughness);

    // Soft luminance firefly compression on TAA-resolved HDR scene color
    vec3 rawRefl = max(texture(u_Tex2, hitUV).rgb, vec3(0.0));
    float reflLum = dot(rawRefl, vec3(0.2126, 0.7152, 0.0722));
    float softScale = (reflLum > 0.0001) ? (min(reflLum, 4.5 * reflLum / (reflLum + 1.5)) / reflLum) : 1.0;
    vec3 reflCol = rawRefl * softScale;

    float weight = screenFade * camFade * edgeHitFade * thicknessFade * smoothness;
    o_SSR = vec4(reflCol * fresnel, clamp(weight, 0.0, 1.0));
}
""")

SHADERS["SsrBlur_FS"] = ("frag", POST_COMMON + r"""
layout(location = 0) in vec2 v_UV;
layout(location = 0) out vec4 o_SSR;

void main() {
    // u_Tex0 = SsrRaw (half-res), u_Tex1 = HdrDepth, u_Tex2 = HdrNormalRough,
    // u_Tex3 = Prev SsrHistory (half-res), u_Tex4 = HdrVelocity
    vec2 texUV = ClampToVpUV(v_UV);
    vec2 texel = u_Push.texelAndMode.xy;
    float cDepth = texture(u_Tex1, texUV).r;
    if (cDepth >= 0.9998) { o_SSR = vec4(0.0); return; }
    vec4 normRough = texture(u_Tex2, texUV);
    float cRough = normRough.a;
    if (cRough > 0.58) { o_SSR = vec4(0.0); return; }

    float cZ = abs(LinearizeViewZ(cDepth));
    vec3 cNorm = normalize(normRough.rgb * 2.0 - 1.0);
    float blurRadius = mix(0.85, 1.65, clamp(cRough * 1.7, 0.0, 1.0));

    // 1. 5x5 Linear-Depth, Normal & Roughness Edge-Preserving Bilateral Spatial Filter
    //    RGB is hit-weighted (by sSSR.a) so single-pixel misses never leave black holes.
    vec3 sumRGB = vec3(0.0);
    float sumHitW = 0.0;
    float sumA = 0.0;
    float sumW = 0.0;

    vec4 m1 = vec4(0.0);
    vec4 m2 = vec4(0.0);
    float mCount = 0.0;

    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            vec2 sUV = ClampToVpUV(texUV + vec2(float(x), float(y)) * texel * blurRadius);
            float sDepth = texture(u_Tex1, sUV).r;
            if (sDepth >= 0.9998) continue;

            vec4 sNR = texture(u_Tex2, sUV);
            float sZ = abs(LinearizeViewZ(sDepth));
            vec3 sNorm = normalize(sNR.rgb * 2.0 - 1.0);

            float relZ = abs(cZ - sZ) / max(cZ, 0.15);
            float dW = exp(-relZ * 26.0);
            float nW = pow(max(dot(cNorm, sNorm), 0.0), 8.0);
            float rW = exp(-abs(cRough - sNR.a) * 10.0);
            float kW = exp(-float(x * x + y * y) * 0.24);
            float w = dW * nW * rW * kW + 0.0001;

            vec4 sSSR = max(texture(u_Tex0, sUV), vec4(0.0));
            sumRGB += sSSR.rgb * (sSSR.a * w);
            sumHitW += sSSR.a * w;
            sumA += sSSR.a * w;
            sumW += w;

            if (abs(x) <= 1 && abs(y) <= 1 && (dW * nW) > 0.15) {
                m1 += sSSR;
                m2 += sSSR * sSSR;
                mCount += 1.0;
            }
        }
    }

    vec4 spatialSSR = vec4(0.0);
    if (sumW > 0.0001) {
        float avgA = clamp(sumA / sumW, 0.0, 1.0);
        vec3 avgRGB = (sumHitW > 0.0001) ? (sumRGB / sumHitW) : vec3(0.0);
        spatialSSR = vec4(avgRGB, avgA);
    }

    // 2. Temporal Reprojection & YCoCg-like RGBA Variance Clamping against Previous SSR History
    if (u_Push.texelAndMode.z < 0.5) {
        o_SSR = spatialSSR;
        return;
    }

    vec2 fullTexel = u_Post.fbSize.zw;
    vec2 bestVelUV = texUV;
    float bestDepth = cDepth;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            if (x == 0 && y == 0) continue;
            vec2 vUV = ClampToVpUV(texUV + vec2(float(x), float(y)) * fullTexel);
            float d = texture(u_Tex1, vUV).r;
            if (d < bestDepth) { bestDepth = d; bestVelUV = vUV; }
        }
    }

    vec2 velVp = texture(u_Tex4, bestVelUV).rg;
    vec2 vpLoc = TexUVToVpLocal(texUV);
    vec2 prevVpLoc = vpLoc - velVp;
    if (prevVpLoc.x <= 0.002 || prevVpLoc.x >= 0.998 || prevVpLoc.y <= 0.002 || prevVpLoc.y >= 0.998) {
        o_SSR = spatialSSR;
        return;
    }

    vec2 prevUV = ClampToVpUV(VpLocalToTexUV(prevVpLoc));
    vec4 prevSSR = max(texture(u_Tex3, prevUV), vec4(0.0));

    float zPrev = abs(LinearizeViewZ(texture(u_Tex1, prevUV).r));
    float relDepth = abs(cZ - zPrev) / max(min(cZ, zPrev), 0.05);
    vec3 nPrev = normalize(texture(u_Tex2, prevUV).rgb * 2.0 - 1.0);
    float normDiff = 1.0 - max(dot(cNorm, nPrev), 0.0);
    float disocc = clamp(smoothstep(0.08, 0.30, relDepth) + smoothstep(0.08, 0.35, normDiff), 0.0, 1.0);

    // Include spatialSSR in neighborhood moments so clamped history smoothly tracks valid hits
    m1 += spatialSSR;
    m2 += spatialSSR * spatialSSR;
    mCount += 1.0;
    vec4 mu = m1 / max(mCount, 1.0);
    vec4 sigma = sqrt(max(m2 / max(mCount, 1.0) - mu * mu, vec4(0.0)));

    float speedPx = length(velVp * max(u_Post.vpRect.zw, vec2(1.0)));
    float gamma = mix(1.85, 0.95, clamp(speedPx * 0.40, 0.0, 1.0));
    vec4 minBox = max(mu - gamma * sigma, vec4(0.0));
    vec4 maxBox = mu + gamma * sigma;
    vec4 clampedHist = clamp(prevSSR, minBox, maxBox);

    float blend = mix(0.09, 0.32, clamp(speedPx * 0.30, 0.0, 1.0));
    blend = mix(blend, 0.88, disocc);
    o_SSR = max(mix(clampedHist, spatialSSR, blend), vec4(0.0));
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

// 5-tap bilinear-optimised Catmull-Rom history reconstruction.
// Bilinear history sampling is the main source of TAA softness: bicubic keeps
// sub-pixel detail alive in the accumulated history (TSR-style history filter).
vec3 SampleHistoryCatmullRom(vec2 uv) {
    vec2 sizePx = max(u_Post.fbSize.xy, vec2(1.0));
    vec2 samplePos = uv * sizePx;
    vec2 tc1 = floor(samplePos - 0.5) + 0.5;
    vec2 f = samplePos - tc1;

    vec2 f2 = f * f;
    vec2 f3 = f2 * f;

    vec2 w0 = -0.5 * f3 + f2 - 0.5 * f;
    vec2 w1 =  1.5 * f3 - 2.5 * f2 + 1.0;
    vec2 w2 = -1.5 * f3 + 2.0 * f2 + 0.5 * f;
    vec2 w3 =  0.5 * f3 - 0.5 * f2;
    vec2 w12 = w1 + w2;

    vec2 tc0  = tc1 - 1.0;
    vec2 tc3  = tc1 + 2.0;
    vec2 tc12 = tc1 + w2 / max(w12, vec2(1e-5));

    vec3 c = texture(u_Tex1, ClampToVpUV(tc12 / sizePx)).rgb * (w12.x * w12.y);
    c += texture(u_Tex1, ClampToVpUV(vec2(tc0.x, tc12.y) / sizePx)).rgb * (w0.x * w12.y);
    c += texture(u_Tex1, ClampToVpUV(vec2(tc3.x, tc12.y) / sizePx)).rgb * (w3.x * w12.y);
    c += texture(u_Tex1, ClampToVpUV(vec2(tc12.x, tc0.y) / sizePx)).rgb * (w12.x * w0.y);
    c += texture(u_Tex1, ClampToVpUV(vec2(tc12.x, tc3.y) / sizePx)).rgb * (w12.x * w3.y);

    float wsum = w12.y * (w0.x + w12.x + w3.x) + w12.x * (w0.y + w3.y);
    return max(c / max(wsum, 1e-5), vec3(0.0));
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

    // 3x3 neighborhood YCoCg moments -> variance clipping bounds (plus hard
    // neighborhood extents so a rejected sample can never invent a new colour).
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

    float speedPx = length(velVp * max(u_Post.vpRect.zw, vec2(1.0)));
    float gamma = mix(1.60, 0.95, clamp(speedPx * 0.45, 0.0, 1.0));
    vec3 minC = mu - gamma * sigma;
    vec3 maxC = mu + gamma * sigma;

    vec3 histY = clamp(RGBToYCoCg(SampleHistoryCatmullRom(prevUV)), minC, maxC);
    vec3 clippedHist = YCoCgToRGB(histY);

    // Depth-based disocclusion rejection: the reprojected texel has to belong to
    // the same surface in the current frame, otherwise the history is stale.
    float zCurr = abs(LinearizeViewZ(texture(u_Tex3, uv).r));
    float zPrev = abs(LinearizeViewZ(texture(u_Tex3, prevUV).r));
    float relDepth = abs(zCurr - zPrev) / max(min(zCurr, zPrev), 1e-3);
    float disocclusion = smoothstep(0.06, 0.35, relDepth);

    float lumCurr = dot(curr, vec3(0.2126, 0.7152, 0.0722));
    float lumHist = dot(clippedHist, vec3(0.2126, 0.7152, 0.0722));
    float unbiasedDiff = abs(lumCurr - lumHist) / max(lumCurr, max(lumHist, 0.2));
    float blendFactor = clamp(mix(0.075, 0.32, unbiasedDiff), 0.05, 0.34);

    // Static / slow pixels converge harder (many samples, low noise); fast motion
    // and disocclusions fall back to the current frame (no ghosting).
    float staticW = 1.0 - clamp(speedPx / 1.25, 0.0, 1.0);
    blendFactor = mix(blendFactor, 0.052, staticW * 0.9);
    blendFactor = mix(blendFactor, 0.90, disocclusion);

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
    // Calibrated 18% middle-gray pre-gain so linear 0.18 maps accurately to ~0.18 linear (~0.46 sRGB)
    val = max(val * 1.06, vec3(1e-6));
    val = agxMat * val;
    val = clamp(log2(max(val, vec3(1e-6))), minEv, maxEv);
    val = (val - minEv) / (maxEv - minEv);
    val = AgXDefaultContrastApprox(val);
    val = agxMatInv * val;
    val = clamp(val, 0.0, 1.0);
    // Official AgX Punchy look applied in AgX display space before clean linear decode (no shadow crush)
    val = pow(max(val, vec3(0.0)), vec3(1.12));
    float dispLuma = dot(val, vec3(0.2126, 0.7152, 0.0722));
    float maxC = max(val.r, max(val.g, val.b));
    float minC = min(val.r, min(val.g, val.b));
    float satAmt = (maxC - minC) / max(maxC, 0.001);
    float vibGain = mix(1.18, 1.06, smoothstep(0.25, 0.85, satAmt));
    val = clamp(mix(vec3(dispLuma), val, vibGain), 0.0, 1.0);
    return pow(val, vec3(2.2));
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
    if (str <= 0.01 || sceneDepth >= 0.9998 || u_Post.sunDir_Intensity.w <= 0.01) return 1.0;
    float viewDist = max(-viewP.z, 0.05);
    float distFade = 1.0 - smoothstep(18.0, 44.0, viewDist);
    if (distFade <= 0.005) return 1.0;

    vec3 rawWorldN = texture(u_Tex1, uv).rgb * 2.0 - 1.0;
    if (dot(rawWorldN, rawWorldN) < 0.0001) return 1.0;
    vec3 worldN = normalize(rawWorldN);
    vec3 viewN = normalize(mat3(u_Post.view) * worldN);
    vec3 rawSunDir = u_Post.sunDir_Intensity.xyz;
    if (dot(rawSunDir, rawSunDir) < 0.0001) return 1.0;
    vec3 viewSun = normalize(mat3(u_Post.view) * normalize(rawSunDir));
    float NdotL = dot(viewN, viewSun);
    if (NdotL <= 0.05) return 1.0;

    // Spatiotemporal Interleaved Gradient Noise jitter along the contact ray (TAA-convergent)
    vec2 ignCoord = gl_FragCoord.xy + vec2(mod(u_Post.taaParams.w, 64.0) * 5.588238);
    float ign = fract(52.9829189 * fract(dot(ignCoord, vec2(0.06711056, 0.00583715))));

    float rayLen = clamp(viewDist * 0.095, 0.42, 1.25);
    float slopeBias = clamp(1.0 - NdotL, 0.0, 1.0);
    vec3 startViewP = viewP + viewN * clamp(viewDist * (0.0020 + 0.0035 * slopeBias), 0.005, 0.050);

    const int CSTEPS = 12;
    float occ = 0.0;
    for (int i = 0; i < CSTEPS; ++i) {
        float frac = (float(i) + ign) / float(CSTEPS);
        // Progressive spacing concentrates fine samples near the contact point (toes, grass roots, foliage)
        float t = pow(frac, 1.20) * rayLen;
        vec3 sp = startViewP + viewSun * t;
        vec4 cp = u_Post.proj * vec4(sp, 1.0);
        if (cp.w <= 0.0001) continue;
        vec2 sVp = NdcToVpLocal(cp.xy / cp.w);
        if (sVp.x <= 0.002 || sVp.x >= 0.998 || sVp.y <= 0.002 || sVp.y >= 0.998) break;
        vec2 sUV = VpLocalToTexUV(sVp);
        float sd = texture(u_Tex2, ClampToVpUV(sUV)).r;
        if (sd < 0.9998) {
            float sampleZ = LinearizeViewZ(sd);
            // View-space Z is negative forward: occluder closer to camera has sampleZ > sp.z
            float diff = sampleZ - sp.z;
            float minThick = 0.012 + t * 0.07 + viewDist * 0.0018;
            float maxThick = clamp(0.32 + t * 0.85 + viewDist * 0.020, 0.35, 1.15);
            if (diff > minThick && diff < maxThick) {
                vec2 border = min(sVp, vec2(1.0) - sVp);
                float edgeFade = smoothstep(0.0, 0.04, min(border.x, border.y));
                float stepFade = 1.0 - frac * 0.72;
                float hitWeight = smoothstep(minThick, minThick + 0.020, diff) *
                                  (1.0 - smoothstep(maxThick * 0.70, maxThick, diff));
                occ = max(occ, stepFade * hitWeight * edgeFade);
            }
        }
    }
    float sunVis = smoothstep(0.05, 0.22, NdotL);
    return 1.0 - occ * str * distFade * sunVis * 0.78;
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
        if (blurPx > 0.35) {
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

    // 2. Multi-Bounce Colored GTAO + Dedicated 12-Step IGN Screen-Space Contact Shadows + Half-Res Compute SSGI
    // Cel-safe mask: u_Tex1.a >= 1.5 marks anime cel / outline pixels so GTAO/SSGI/ContactShadows don't muddy cel skin/hair
    float isCelSurface = (sceneDepth < 0.9998) ? step(1.5, texture(u_Tex1, uv).a) : 0.0;
    float finalAO = 1.0;
    if (u_Post.ssaoParams.z > 0.001 && sceneDepth < 0.9998) {
        float rawAO = texture(u_Tex3, uv).r;
        float ssao = clamp(pow(rawAO, max(u_Post.ssaoParams.w * 1.05, 0.65)), 0.08, 1.0);
        ssao = mix(ssao, 1.0, isCelSurface * 0.85);
        finalAO = ssao;

        vec3 chroma = clamp(sceneColor / max(max(sceneColor.r, max(sceneColor.g, sceneColor.b)), 0.05), 0.0, 1.0);
        vec3 a =  2.0404 * chroma - 0.3324;
        vec3 b = -4.7951 * chroma + 0.6417;
        vec3 c =  2.7552 * chroma + 0.6903;
        vec3 multiBounceAO = max(vec3(ssao), ((ssao * a + b) * ssao + c) * ssao);

        float lum = dot(sceneColor, vec3(0.2126, 0.7152, 0.0722));
        float aoWeight = clamp(1.0 - lum * 0.30, 0.35, 0.95) * (1.0 - isCelSurface * 0.85);
        sceneColor *= mix(vec3(1.0), multiBounceAO, aoWeight);
    }

    // Apply dedicated Screen-Space Contact Shadows independently of SSAO (crisp micro-shadows for foliage, feet, props)
    if (u_Post.taaParams.z > 0.01 && sceneDepth < 0.9998 && isCelSurface < 0.5) {
        float contactShadow = ScreenContactShadow(uv, viewP, sceneDepth);
        sceneColor *= contactShadow;
        finalAO *= mix(1.0, contactShadow, 0.50);
    }

    if (u_Post.ssgiParams.x > 0.001 && sceneDepth < 0.9997) {
        vec4 ssgi = texture(u_SsgiTex, uv);
        float ssgiStr = clamp(u_Post.ssgiParams.x, 0.0, 2.0) * mix(1.0, 0.08, isCelSurface);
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
    float shadowMask = 1.0 - smoothstep(0.0, 0.45, luma);
    float highMask   = smoothstep(0.55, 1.0, luma);
    bool isAnimeGrade = (u_Post.volumetricParams.y > 0.5);
    vec3 shadowBaseTint = isAnimeGrade ? vec3(0.95, 0.92, 1.08) : vec3(0.95, 0.98, 1.05);
    vec3 highBaseTint   = isAnimeGrade ? vec3(1.10, 1.03, 0.90) : vec3(1.12, 1.03, 0.90);
    vec3 shadowTint = mix(vec3(1.0), shadowBaseTint, shadowMask);
    vec3 highTint   = mix(vec3(1.0), highBaseTint,   highMask);
    mapped *= mix(vec3(1.0), shadowTint, clamp(u_Post.gradeParams.x, 0.0, 1.0));
    mapped *= mix(vec3(1.0), highTint,   clamp(u_Post.gradeParams.y, 0.0, 1.0));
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
    vec4  flags;    // x=hiZEnable(0/1), y=depthBias, z=frustumEnable(0/1), w=batchedInstancedMode(0/1)
    CullItem items[16384];
} u_Cull;

layout(set = 0, binding = 1) uniform sampler2D u_HiZPyramid;

layout(std430, set = 0, binding = 2) buffer IndirectCmdSSBO {
    DrawIndexedIndirectCmd cmds[4096];
} u_OutCmds;

layout(std430, set = 0, binding = 3) buffer HiZStatsSSBO {
    uint visibleCount;
    uint culledCount;
} u_Stats;

layout(std430, set = 0, binding = 4) writeonly buffer VisibleIdsSSBO {
    uint ids[16384];
} u_VisIds;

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

    if (u_Cull.flags.w > 0.5) {
        if (visible) {
            uint batchIdx = it.drawTemplate.y;
            uint instDataIdx = it.drawTemplate.z;
            uint batchFirstInst = it.drawTemplate.w;
            uint localSlot = atomicAdd(u_OutCmds.cmds[batchIdx].instanceCount, 1u);
            u_VisIds.ids[batchFirstInst + localSlot] = instDataIdx;
            atomicAdd(u_Stats.visibleCount, 1u);
        } else {
            atomicAdd(u_Stats.culledCount, 1u);
        }
    } else {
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
float LinearizeViewZ(float depth) {
    float z = u_Post.invProj[2][2] * depth + u_Post.invProj[3][2];
    float w = u_Post.invProj[2][3] * depth + u_Post.invProj[3][3];
    return z / max(abs(w), 0.00001) * (w >= 0.0 ? 1.0 : -1.0);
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

layout(set = 0, binding = 4) uniform sampler3D u_PrevFroxelInject;

layout(push_constant) uniform VolumetricPush {
    vec4 fogParams; // x=density, y=heightFalloff, z=baseHeight, w=anisotropyG
    vec4 zParams;   // x=zNear, y=zFar, z=frameIndex, w=temporalBlendWeight(0..0.88)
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
    if (id.x >= 160 || id.y >= 90 || id.z >= 64) return;

    float zNear = u_Vol.zParams.x;
    float zFar  = u_Vol.zParams.y;
    float frameIdx = u_Vol.zParams.z;

    // 3D Spatiotemporal IGN Z-jitter eliminates depth-slicing artifacts in sun shafts
    vec2 ignPx = vec2(id.xy) + vec2(float(id.z) * 17.0, mod(frameIdx, 64.0) * 5.588238);
    float zJitter = fract(52.9829189 * fract(dot(ignPx, vec2(0.06711056, 0.00583715))));
    float sliceNorm = (float(id.z) + mix(0.5, zJitter, clamp(u_Vol.zParams.w * 1.15, 0.0, 1.0))) / 64.0;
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
    vec3 sunDir = normalize(u_Scene.sunDir_Intensity.xyz);
    float cosTheta = dot(camToVoxel, sunDir);
    // Dual-lobe Henyey-Greenstein phase: forward Mie shaft + soft back-scatter mist
    float phaseFwd = HenyeyGreenstein(cosTheta, clamp(u_Vol.fogParams.w, 0.35, 0.85));
    float phaseBack = HenyeyGreenstein(cosTheta, -0.22);
    float phase = mix(phaseFwd, phaseBack, 0.22);

    float shadow = SampleCascadeShadow(worldPos, linearZ);
    float nearFade = smoothstep(1.8, 7.5, linearZ);
    vec3 sunLight = u_Scene.sunColor_Tod.rgb * (u_Scene.sunDir_Intensity.w * phase * shadow * 0.56 * nearFade);
    float upGrad = clamp(camToVoxel.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 skyAmb = mix(u_Scene.fogColor_BaseHeight.rgb, u_Scene.skyZenith_FogDensity.rgb, upGrad * 0.55);
    vec3 ambientFog = (skyAmb * 0.012 + u_Scene.ambientColor_Sky.rgb * 0.008) * nearFade;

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

    vec4 currVoxel = vec4((sunLight + ambientFog + localLight) * density, density);

    // Temporal Froxel Reprojection (smooths 3D IGN Z-jitter into film-grade noise-free sun shafts)
    float temporalBlend = clamp(u_Vol.zParams.w, 0.0, 0.88);
    if (temporalBlend > 0.01) {
        float unjitSliceNorm = (float(id.z) + 0.5) / 64.0;
        float unjitLinZ = zNear * pow(zFar / zNear, unjitSliceNorm);
        float unjitRayT = clamp((unjitLinZ - camNear) / max(camFar - camNear, 0.001), 0.0, 1.0);
        vec3 unjitWorldPos = mix(pNear, pFar, unjitRayT);
        vec4 prevClip = u_Scene.prevViewProj * vec4(unjitWorldPos, 1.0);
        if (prevClip.w > zNear) {
            vec2 prevNdc = prevClip.xy / prevClip.w;
            vec2 prevUV = vec2(prevNdc.x * 0.5 + 0.5, 0.5 - prevNdc.y * 0.5);
            float prevZ = clamp(log(clamp(prevClip.w, zNear, zFar) / zNear) / log(zFar / zNear), 0.0, 1.0);
            if (prevUV.x > 0.005 && prevUV.x < 0.995 && prevUV.y > 0.005 && prevUV.y < 0.995 && prevZ > 0.002 && prevZ < 0.998) {
                vec4 prevVoxel = texture(u_PrevFroxelInject, vec3(prevUV, prevZ));
                currVoxel = mix(currVoxel, prevVoxel, temporalBlend);
            }
        }
    }

    imageStore(u_FroxelInject, id, currVoxel);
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

    for (int z = 0; z < 64; ++z) {
        vec4 voxel = imageLoad(u_FroxelInject, ivec3(rayCoord, z));
        vec3 inScattering = voxel.rgb;
        float extinction = voxel.a;

        float z0 = (z == 0) ? zNear : (zNear * pow(zFar / zNear, float(z) / 64.0));
        float z1 = zNear * pow(zFar / zNear, float(z + 1) / 64.0);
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
float LinearizeViewZ(float depth) {
    float z = u_Post.invProj[2][2] * depth + u_Post.invProj[3][2];
    float w = u_Post.invProj[2][3] * depth + u_Post.invProj[3][3];
    return z / max(abs(w), 0.00001) * (w >= 0.0 ? 1.0 : -1.0);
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

    // Center-weighted metering across active viewport so bright sky does not underexpose foreground subjects
    vec2 samplePx = u_Push.vpRect.xy + (vec2(gl_GlobalInvocationID.xy) * 2.0 + 1.0);
    if (samplePx.x < u_Push.vpRect.x + u_Push.vpRect.z &&
        samplePx.y < u_Push.vpRect.y + u_Push.vpRect.w) {
        vec2 uv = clamp(samplePx * u_Push.logParams.zw, vec2(0.0005), vec2(0.9995));
        vec2 vpNorm = (samplePx - u_Push.vpRect.xy) / max(u_Push.vpRect.zw, vec2(1.0));
        vec2 centered = (vpNorm - vec2(0.5, 0.56)) * vec2(1.45, 1.55);
        float radial = clamp(1.0 - dot(centered, centered), 0.0, 1.0);
        uint weight = 1u + uint(radial * 3.0 + 0.5); // 1 at sky/corners -> 4 near focal center
        vec3 col = max(texture(u_HdrColor, uv).rgb, vec3(0.0));
        float lum = dot(col, vec3(0.2126, 0.7152, 0.0722));
        uint bin = 0u;
        if (lum >= 0.001) {
            float logNorm = clamp((log2(lum) - u_Push.logParams.x) * u_Push.logParams.y, 0.0, 1.0);
            bin = clamp(uint(logNorm * 254.0 + 1.0), 1u, 255u);
        }
        atomicAdd(s_Bins[bin], weight);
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

# ==============================================================================
# PHASE 3: HEMI-OCTAHEDRAL TREE / PROP IMPOSTOR BAKE, RENDER & SHADOW SHADERS
# ==============================================================================
SHADERS["ImpostorBake_VS"] = ("vert", COMMON_HEADER + r"""
layout(location = 0) in vec3 a_Pos;
layout(location = 1) in vec3 a_Normal;
layout(location = 2) in vec2 a_UV;
layout(location = 3) in vec4 a_Color;
layout(location = 4) in vec4 a_Tangent;

layout(location = 0) out vec3 v_ObjNormal;
layout(location = 1) out vec2 v_UV;
layout(location = 2) out vec4 v_Color;
layout(location = 3) out float v_Depth01;

void main() {
    // u_Obj.model carries the orthographic tile ViewProj matrix during impostor atlas bake
    vec4 clipPos = u_Obj.model * vec4(a_Pos, 1.0);
    v_ObjNormal = normalize(a_Normal);
    v_UV = a_UV * max(u_Obj.pbrParams.w, 0.001);
    v_Color = a_Color;
    v_Depth01 = clamp(clipPos.z / max(abs(clipPos.w), 0.0001), 0.0, 1.0);
    gl_Position = clipPos;
}
""")

SHADERS["ImpostorBake_FS"] = ("frag", COMMON_HEADER + r"""
layout(location = 0) in vec3 v_ObjNormal;
layout(location = 1) in vec2 v_UV;
layout(location = 2) in vec4 v_Color;
layout(location = 3) in float v_Depth01;

layout(location = 0) out vec4 o_AlbedoAlpha;
layout(location = 1) out vec4 o_NormalDepth;

void main() {
    int texMask = int(u_Obj.flags.z + 0.5);
    vec3 albedo = max(u_Obj.baseColor_Emissive.rgb, vec3(0.0)) * max(v_Color.rgb, vec3(0.0));
    float alpha = 1.0;
    if ((texMask & 1) != 0) {
        vec4 s = texture(u_AlbedoTex, v_UV);
        alpha = s.a;
        if (u_Obj.flags.y > 0.005 && alpha < u_Obj.flags.y) discard;
        albedo *= s.rgb;
    }
    vec3 n = normalize(v_ObjNormal);
    if (!gl_FrontFacing) n = -n;
    // Store gamma-encoded albedo in R8G8B8A8_UNORM for clean precision and universal GPU support
    o_AlbedoAlpha = vec4(pow(clamp(albedo, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0);
    o_NormalDepth = vec4(n * 0.5 + 0.5, clamp(v_Depth01, 0.0, 1.0));
}
""")

IMPOSTOR_OCT_MATH = r"""
vec2 DirToHemiOctahedron(vec3 dir) {
    dir.y = max(dir.y, 0.001);
    dir /= (abs(dir.x) + abs(dir.y) + abs(dir.z));
    vec2 oct = vec2(dir.x + dir.z, dir.x - dir.z);
    return clamp(oct * 0.5 + 0.5, vec2(0.0), vec2(1.0));
}

void ComputeOctCells(vec3 localDir, float gridN, out vec2 c0, out vec2 c1, out vec2 c2, out vec3 weights) {
    vec2 octUV = DirToHemiOctahedron(localDir);
    float maxCell = max(gridN - 1.0, 1.0);
    vec2 g = octUV * maxCell;
    vec2 base = min(floor(g), vec2(maxCell - 1.0));
    vec2 f = clamp(g - base, vec2(0.0), vec2(1.0));
    c0 = base;
    c2 = base + vec2(1.0, 1.0);
    if (f.x > f.y) {
        c1 = base + vec2(1.0, 0.0);
        weights = vec3(1.0 - f.x, f.x - f.y, f.y);
    } else {
        c1 = base + vec2(0.0, 1.0);
        weights = vec3(1.0 - f.y, f.y - f.x, f.x);
    }
}
"""

SHADERS["Impostor_VS"] = ("vert", COMMON_HEADER + IMPOSTOR_OCT_MATH + r"""
layout(location = 0) in vec4 a_CenterRadius;     // xyz=worldCenter, w=worldRadius
layout(location = 1) in vec4 a_RotSinCos_Dither; // x=sin(yaw), y=cos(yaw), z=lodDither, w=roughness
layout(location = 2) in vec4 a_Tint_GridN;       // rgb=linearTint, w=gridN (8.0)
layout(location = 3) in uvec4 a_TexSlots;        // x=bindlessAlbedo, y=bindlessNormal, z=matIdx, w=flags

layout(location = 0) out vec2 v_QuadUV;
layout(location = 1) out vec3 v_WorldPos;
layout(location = 2) out vec4 v_CurrClip;
layout(location = 3) out vec4 v_PrevClip;
layout(location = 4) flat out vec4 v_Cell01;
layout(location = 5) flat out vec4 v_Cell2W01;
layout(location = 6) flat out vec4 v_TintDither;
layout(location = 7) flat out vec4 v_YawGridW2;
layout(location = 8) flat out uvec4 v_Slots;
invariant gl_Position;

void main() {
    const vec2 kCorners[6] = vec2[](
        vec2(-1.0, -1.0), vec2( 1.0, -1.0), vec2( 1.0,  1.0),
        vec2(-1.0, -1.0), vec2( 1.0,  1.0), vec2(-1.0,  1.0)
    );
    vec2 corner = kCorners[gl_VertexIndex % 6];
    vec3 center = a_CenterRadius.xyz;
    float radius = max(a_CenterRadius.w, 0.1);

    vec3 toCam = u_Scene.cameraPos_Time.xyz - center;
    float camDist = max(length(toCam), 0.001);
    vec3 viewDir = toCam / camDist;

    vec3 worldUp = (abs(viewDir.y) > 0.96) ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0);
    vec3 right = normalize(cross(worldUp, viewDir));
    vec3 up = normalize(cross(viewDir, right));

    // Align quad orientation with ortho bake camera (negative viewport height flip)
    vec3 wp = center + (right * corner.x + up * corner.y) * radius;
    v_WorldPos = wp;
    v_QuadUV = vec2(corner.x * 0.5 + 0.5, 0.5 - corner.y * 0.5);

    // Transform viewDir into object local space via inverse yaw rotation
    float sn = a_RotSinCos_Dither.x;
    float cs = a_RotSinCos_Dither.y;
    vec3 localDir = normalize(vec3(
        viewDir.x * cs - viewDir.z * sn,
        viewDir.y,
        viewDir.x * sn + viewDir.z * cs
    ));

    float gridN = max(a_Tint_GridN.w, 2.0);
    vec2 c0, c1, c2;
    vec3 w;
    ComputeOctCells(localDir, gridN, c0, c1, c2, w);

    v_Cell01 = vec4(c0, c1);
    v_Cell2W01 = vec4(c2, w.x, w.y);
    v_TintDither = vec4(a_Tint_GridN.rgb, a_RotSinCos_Dither.z);
    v_YawGridW2 = vec4(-sn, cs, gridN, w.z);
    v_Slots = a_TexSlots;

    v_CurrClip = u_Scene.currViewProjUnjittered * vec4(wp, 1.0);
    v_PrevClip = u_Scene.prevViewProj * vec4(wp, 1.0);
    gl_Position = u_Scene.viewProj * vec4(wp, 1.0);
}
""")

def make_impostor_fs(bindless: bool, depth_only: bool) -> str:
    hdr = COMMON_BINDLESS_HEADER if bindless else COMMON_HEADER
    if bindless:
        sample_alb = "texture(u_BindlessTextures[nonuniformEXT(v_Slots.x)], uv)"
        sample_nor = "texture(u_BindlessTextures[nonuniformEXT(v_Slots.y)], uv)"
    else:
        sample_alb = "texture(u_AlbedoTex, uv)"
        sample_nor = "texture(u_NormalTex, uv)"

    common_in = r"""
layout(location = 0) in vec2 v_QuadUV;
layout(location = 1) in vec3 v_WorldPos;
layout(location = 2) in vec4 v_CurrClip;
layout(location = 3) in vec4 v_PrevClip;
layout(location = 4) flat in vec4 v_Cell01;
layout(location = 5) flat in vec4 v_Cell2W01;
layout(location = 6) flat in vec4 v_TintDither;
layout(location = 7) flat in vec4 v_YawGridW2;
layout(location = 8) flat in uvec4 v_Slots;
"""
    sample_block = f"""
    ApplyLodDither(v_TintDither.w);
    float invGrid = 1.0 / max(v_YawGridW2.z, 2.0);
    vec2 subUV = clamp(v_QuadUV, vec2(0.015), vec2(0.985));
    vec2 uv0 = (v_Cell01.xy + subUV) * invGrid;
    vec2 uv1 = (v_Cell01.zw + subUV) * invGrid;
    vec2 uv2 = (v_Cell2W01.xy + subUV) * invGrid;

    vec4 a0 = {sample_alb.replace('uv', 'uv0')};
    vec4 a1 = {sample_alb.replace('uv', 'uv1')};
    vec4 a2 = {sample_alb.replace('uv', 'uv2')};
    float w0 = v_Cell2W01.z;
    float w1 = v_Cell2W01.w;
    float w2 = v_YawGridW2.w;
    float alpha = a0.a * w0 + a1.a * w1 + a2.a * w2;
    if (alpha < 0.42) discard;
"""
    if depth_only:
        return hdr + LOD_DITHER_HELPER + common_in + "\nvoid main() {" + sample_block + "\n}\n"

    return hdr + TONEMAP_LIB + PBR_LIGHTING_CORE + common_in + r"""
layout(location = 0) out vec4 o_Color;
layout(location = 1) out vec4 o_NormalRough;
layout(location = 2) out vec2 o_Velocity;

void main() {
""" + sample_block + f"""
    vec3 colSrgb = (a0.rgb * a0.a * w0 + a1.rgb * a1.a * w1 + a2.rgb * a2.a * w2) / max(alpha, 0.001);
    vec3 albedo = pow(clamp(colSrgb, 0.0, 1.0), vec3(2.2)) * max(v_TintDither.rgb, vec3(0.0));

    vec4 n0 = {sample_nor.replace('uv', 'uv0')};
    vec4 n1 = {sample_nor.replace('uv', 'uv1')};
    vec4 n2 = {sample_nor.replace('uv', 'uv2')};
    vec3 objN = normalize((n0.xyz * 2.0 - 1.0) * (a0.a * w0) +
                          (n1.xyz * 2.0 - 1.0) * (a1.a * w1) +
                          (n2.xyz * 2.0 - 1.0) * (a2.a * w2) + vec3(0.0, 0.001, 0.0));
    float sn = v_YawGridW2.x;
    float cs = v_YawGridW2.y;
    vec3 N = normalize(vec3(
        objN.x * cs - objN.z * sn,
        objN.y,
        objN.x * sn + objN.z * cs
    ));

    vec3 V = normalize(u_Scene.cameraPos_Time.xyz - v_WorldPos);
    vec3 outCol, outNorm;
    float outRough;
    ShadeAAA(v_WorldPos, N, V, vec4(0.0), albedo, 0.0, 0.82, 1.0, 0.0, vec4(0.0, 0.1, 0.0, 0.15), outCol, outRough, outNorm);
    o_Color = vec4(EncodeDisplay(outCol), 1.0);
    o_NormalRough = vec4(outNorm * 0.5 + 0.5, clamp(outRough, 0.05, 1.0));
    o_Velocity = ComputeVelocity(v_CurrClip, v_PrevClip);
}}
"""

SHADERS["Impostor_FS"] = ("frag", make_impostor_fs(False, False))
SHADERS["ImpostorBindless_FS"] = ("frag", make_impostor_fs(True, False))
SHADERS["ImpostorDepthPrePass_FS"] = ("frag", make_impostor_fs(False, True))
SHADERS["ImpostorDepthPrePassBindless_FS"] = ("frag", make_impostor_fs(True, True))

SHADERS["ImpostorShadow_VS"] = ("vert", COMMON_HEADER + IMPOSTOR_OCT_MATH + r"""
layout(location = 0) in vec4 a_CenterRadius;
layout(location = 1) in vec4 a_RotSinCos_Dither;
layout(location = 2) in vec4 a_Tint_GridN;
layout(location = 3) in uvec4 a_TexSlots;

layout(location = 0) out vec2 v_QuadUV;
layout(location = 1) flat out vec4 v_Cell01;
layout(location = 2) flat out vec4 v_Cell2W01;
layout(location = 3) flat out vec4 v_YawGridW2;
layout(location = 4) flat out uvec4 v_Slots;

void main() {
    const vec2 kCorners[6] = vec2[](
        vec2(-1.0, -1.0), vec2( 1.0, -1.0), vec2( 1.0,  1.0),
        vec2(-1.0, -1.0), vec2( 1.0,  1.0), vec2(-1.0,  1.0)
    );
    vec2 corner = kCorners[gl_VertexIndex % 6];
    vec3 center = a_CenterRadius.xyz;
    float radius = max(a_CenterRadius.w, 0.1);

    vec3 sunDir = normalize(u_Scene.sunDir_Intensity.xyz);
    vec3 upRef = (abs(sunDir.y) > 0.96) ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0);
    vec3 right = normalize(cross(upRef, sunDir));
    vec3 up = normalize(cross(sunDir, right));
    vec3 wp = center + (right * corner.x + up * corner.y) * radius;
    v_QuadUV = vec2(corner.x * 0.5 + 0.5, 0.5 - corner.y * 0.5);

    float sn = a_RotSinCos_Dither.x;
    float cs = a_RotSinCos_Dither.y;
    vec3 localSun = normalize(vec3(
        sunDir.x * cs - sunDir.z * sn,
        sunDir.y,
        sunDir.x * sn + sunDir.z * cs
    ));
    float gridN = max(a_Tint_GridN.w, 2.0);
    vec2 c0, c1, c2;
    vec3 w;
    ComputeOctCells(localSun, gridN, c0, c1, c2, w);

    v_Cell01 = vec4(c0, c1);
    v_Cell2W01 = vec4(c2, w.x, w.y);
    v_YawGridW2 = vec4(-sn, cs, gridN, w.z);
    v_Slots = a_TexSlots;

    int idx = clamp(int(u_Obj.extraVec.w + 0.5), 0, 2);
    gl_Position = u_Scene.lightViewProjCascades[idx] * vec4(wp, 1.0);
}
""")

SHADERS["ImpostorShadow_FS"] = ("frag", COMMON_HEADER + r"""
layout(location = 0) in vec2 v_QuadUV;
layout(location = 1) flat in vec4 v_Cell01;
layout(location = 2) flat in vec4 v_Cell2W01;
layout(location = 3) flat in vec4 v_YawGridW2;
layout(location = 4) flat in uvec4 v_Slots;

void main() {
    float invGrid = 1.0 / max(v_YawGridW2.z, 2.0);
    vec2 subUV = clamp(v_QuadUV, vec2(0.015), vec2(0.985));
    vec2 uv0 = (v_Cell01.xy + subUV) * invGrid;
    if (texture(u_AlbedoTex, uv0).a < 0.42) discard;
}
""")

SHADERS["ImpostorShadowBindless_FS"] = ("frag", COMMON_BINDLESS_HEADER + r"""
layout(location = 0) in vec2 v_QuadUV;
layout(location = 1) flat in vec4 v_Cell01;
layout(location = 2) flat in vec4 v_Cell2W01;
layout(location = 3) flat in vec4 v_YawGridW2;
layout(location = 4) flat in uvec4 v_Slots;

void main() {
    float invGrid = 1.0 / max(v_YawGridW2.z, 2.0);
    vec2 subUV = clamp(v_QuadUV, vec2(0.015), vec2(0.985));
    vec2 uv0 = (v_Cell01.xy + subUV) * invGrid;
    if (texture(u_BindlessTextures[nonuniformEXT(v_Slots.x)], uv0).a < 0.42) discard;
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
    res = subprocess.run([GLSLANG, "-V", "--target-env", "vulkan1.2", "-S", stage, str(src_path), "-o", str(spv_path)],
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
