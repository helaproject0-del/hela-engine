#include "Foliage.h"
#include <GLFW/glfw3.h>
#include "Terrain.h"
#include <iostream>
#include <fstream>
#include <algorithm>
#include <cmath>
#include <random>

namespace Hela {

static const char* s_FoliageVertexShader = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec3 aColor;
layout (location = 3) in vec3 aTexCoord;

uniform mat4 uView;
uniform mat4 uProjection;
uniform mat4 uLightSpaceMatrix;
uniform mat4 uLightSpaceMatrixMid;
uniform mat4 uLightSpaceMatrixNear;

uniform vec3 uPlayerPos;
uniform float uTime;
uniform float uWindStrength;

out vec3 FragPos;
out vec3 Normal;
out vec3 Color;
out vec3 TexCoord;
out vec4 FragPosLightSpace;
out vec4 FragPosLightSpaceMid;
out vec4 FragPosLightSpaceNear;

void main() {
    float type = aTexCoord.z;
    float stiffness = pow(clamp(aTexCoord.y, 0.0, 1.0), 1.6); // 0.0 at root/anchor, 1.0 at blade/bough tip
    vec3 windOffset = vec3(0.0);

    if (type < 0.5) {
        // 0: GRASS BLADES (Multi-harmonic wind waves + player interaction)
        vec3 windDir = normalize(vec3(0.85, 0.05, 0.52));
        float wave1 = sin(uTime * 2.2 + aPos.x * 0.42 + aPos.z * 0.38);
        float wave2 = sin(uTime * 4.6 + aPos.x * 1.65 + aPos.z * 1.85) * 0.35;
        float wave3 = sin(uTime * 7.8 + aPos.x * 3.80 + aPos.z * 4.10) * 0.15;
        float gust = (wave1 + wave2 + wave3) * uWindStrength * 0.24 * stiffness;
        windOffset = windDir * gust + aNormal * (stiffness * 0.10);

        vec2 toPlayer = aPos.xz - uPlayerPos.xz;
        float distToPlayer = length(toPlayer);
        float pushRadius = 1.35;
        if (distToPlayer < pushRadius && distToPlayer > 0.001) {
            float pushFactor = (1.0 - distToPlayer / pushRadius) * stiffness * 0.65;
            windOffset.xz += normalize(toPlayer) * pushFactor;
            windOffset.y -= pushFactor * 0.35;
        }
    } else if (type < 1.5) {
        // 1: CLIMBING IVY / FERN LEAVES
        float leafFlutter = sin(uTime * 3.8 + dot(aPos, vec3(5.2, 8.4, 6.1))) * 0.035 * uWindStrength * stiffness;
        float vineSway = sin(uTime * 1.6 + aPos.y * 1.2) * 0.015 * uWindStrength * stiffness;
        windOffset = aNormal * leafFlutter + vec3(vineSway, -abs(leafFlutter) * 0.25, vineSway * 0.35);
    } else if (type < 2.5) {
        // 2: WILDFLOWER BLOSSOMS
        vec3 windDir = normalize(vec3(0.85, 0.05, 0.52));
        float wave = sin(uTime * 2.4 + aPos.x * 0.8 + aPos.z * 0.8) * 0.10 * uWindStrength * stiffness;
        windOffset = windDir * wave;
    } else if (type > 4.5) {
        // 5 & 6: PINE BOUGHS & BROADLEAF CROWNS (Gentle organic forest breeze sway at branch tips)
        vec3 windDir = normalize(vec3(0.82, 0.04, 0.57));
        float boughSway = sin(uTime * 1.45 + aPos.x * 0.18 + aPos.z * 0.16 + aPos.y * 0.25) * 0.085 * uWindStrength * stiffness;
        float needleTremor = sin(uTime * 3.6 + dot(aPos, vec3(1.9, 2.3, 1.7))) * 0.022 * uWindStrength * stiffness;
        windOffset = windDir * boughSway + vec3(needleTremor, -abs(boughSway) * 0.18, -needleTremor);
    }

    vec3 animatedPos = aPos + windOffset;

    float distToCam = length(animatedPos.xz - uPlayerPos.xz);
    if (distToCam > 185.0) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        return;
    }

    FragPos = animatedPos;
    Normal = aNormal;
    Color = aColor;
    TexCoord = aTexCoord;
    FragPosLightSpace = uLightSpaceMatrix * vec4(animatedPos, 1.0);
    FragPosLightSpaceMid = uLightSpaceMatrixMid * vec4(animatedPos, 1.0);
    FragPosLightSpaceNear = uLightSpaceMatrixNear * vec4(animatedPos, 1.0);

    gl_Position = uProjection * uView * vec4(animatedPos, 1.0);
}
)";

static const char* s_FoliageShadowVS = R"(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 3) in vec3 aTexCoord;

uniform mat4 uLightSpaceMatrix;
uniform vec3 uPlayerPos;
uniform float uTime;
uniform float uWindStrength;
uniform float uMaxShadowDist;

out vec3 vTexCoord;

void main() {
    float dist = length(aPos.xz - uPlayerPos.xz);
    if (dist > uMaxShadowDist) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        vTexCoord = aTexCoord;
        return;
    }
    float type = aTexCoord.z;
    float stiffness = pow(clamp(aTexCoord.y, 0.0, 1.0), 1.6);
    vec3 windOffset = vec3(0.0);
    if (type > 4.5) {
        vec3 windDir = normalize(vec3(0.82, 0.04, 0.57));
        float boughSway = sin(uTime * 1.45 + aPos.x * 0.18 + aPos.z * 0.16 + aPos.y * 0.25) * 0.085 * uWindStrength * stiffness;
        windOffset = windDir * boughSway;
    }
    vTexCoord = aTexCoord;
    gl_Position = uLightSpaceMatrix * vec4(aPos + windOffset, 1.0);
}
)";

static const char* s_FoliageShadowFS = R"(
#version 330 core
in vec3 vTexCoord;

void main() {
    float type = vTexCoord.z;
    if (type < 3.5) {
        discard;
    } else if (type > 4.5 && type < 5.5) {
        float uDist = abs(vTexCoord.x - 0.5);
        float taper = 0.47 * (1.0 - pow(vTexCoord.y, 1.25) * 0.62);
        float subTwigs = sin(vTexCoord.y * 22.0) * 0.055 + sin(vTexCoord.y * 52.0 + uDist * 18.0) * 0.032;
        if (uDist > taper + subTwigs) discard;
    } else if (type >= 5.5) {
        vec2 p = (vTexCoord.xy - vec2(0.5, 0.5)) * 2.0;
        float r = length(p);
        float theta = atan(p.y, p.x);
        float leafCluster = 0.80 + 0.14 * sin(theta * 6.0) - 0.08 * cos(theta * 12.0);
        if (r > leafCluster) discard;
    }
}
)";

static const char* s_FoliageFragmentShader = R"(
#version 330 core
in vec3 FragPos;
in vec3 Normal;
in vec3 Color;
in vec3 TexCoord;
in vec4 FragPosLightSpace;
in vec4 FragPosLightSpaceMid;
in vec4 FragPosLightSpaceNear;

layout (location = 0) out vec4 FragColor;
layout (location = 1) out vec4 FragNormal;

uniform vec3 uLightDir;
uniform vec3 uLightColor;
uniform vec3 uAmbientColor;
uniform vec3 uViewPos;
uniform sampler2D uShadowMap;
uniform sampler2D uShadowMapMid;
uniform sampler2D uShadowMapNear;
uniform sampler2D uHDRIMap;
uniform int uHasHDRI;
uniform float uHDRIIntensity;
uniform float uHDRIRotation;
uniform float uAtmosphericFogDensity;
uniform float uFogHeightFalloff;
uniform float uFogBaseHeight;
uniform vec3 uFogCustomTint;
uniform float uUseCustomFogTint;

vec2 FolDirToEquirectUV(vec3 d, float rotRad) {
    float c = cos(rotRad);
    float s = sin(rotRad);
    vec3 rd = vec3(d.x * c - d.z * s, d.y, d.x * s + d.z * c);
    vec2 uv = vec2(atan(rd.z, rd.x) * 0.15915494 + 0.5,
                   asin(clamp(rd.y, -1.0, 1.0)) * 0.31830989 + 0.5);
    uv.y = 1.0 - uv.y;
    return uv;
}

float SampleFoliagePCF(sampler2D smap, vec4 lsPos, float bias) {
    vec3 projCoords = lsPos.xyz / lsPos.w * 0.5 + 0.5;
    if (projCoords.z > 1.0 || projCoords.x < 0.01 || projCoords.x > 0.99 || projCoords.y < 0.01 || projCoords.y > 0.99) {
        return 0.0;
    }
    vec2 texelSize = 1.35 / vec2(textureSize(smap, 0));
    float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    float ang = ign * 6.2831853;
    mat2 rot = mat2(cos(ang), -sin(ang), sin(ang), cos(ang));
    const vec2 disk[8] = vec2[](
        vec2(-0.707, -0.707), vec2( 0.707, -0.707), vec2(-0.707,  0.707), vec2( 0.707,  0.707),
        vec2( 0.000, -0.950), vec2( 0.000,  0.950), vec2(-0.950,  0.000), vec2( 0.950,  0.000)
    );
    float shadow = 0.0;
    for (int i = 0; i < 8; ++i) {
        float pcfDepth = texture(smap, projCoords.xy + (rot * disk[i]) * texelSize).r;
        shadow += (projCoords.z - bias > pcfDepth) ? 1.0 : 0.0;
    }
    return shadow * 0.125;
}

float CalculateFoliageCascadedShadow(float distToCam) {
    if (distToCam < 6.0) {
        return SampleFoliagePCF(uShadowMapNear, FragPosLightSpaceNear, 0.0012);
    } else if (distToCam < 22.0) {
        return SampleFoliagePCF(uShadowMapMid, FragPosLightSpaceMid, 0.0020);
    } else if (distToCam < 108.0) {
        float s = SampleFoliagePCF(uShadowMap, FragPosLightSpace, 0.0032);
        return s * (1.0 - smoothstep(88.0, 108.0, distToCam));
    }
    return 0.0;
}

void main() {
    float type = TexCoord.z;
    vec3 baseColor = Color;
    float edgeAlpha = 1.0;
    float distToCam = length(uViewPos - FragPos);
    if (distToCam > 185.0) discard;

    float rawNormLen = length(Normal);
    vec3 N = (rawNormLen > 0.001) ? (Normal / rawNormLen) : vec3(0.0, 1.0, 0.0);
    float canopyAO = clamp(rawNormLen, 0.28, 1.0);
    bool isBark = false;
    float roughOut = 0.86;

    if (type < 0.5) {
        float bladeHalfWidth = 0.46 * (1.0 - TexCoord.y * 0.88);
        float distFromCenter = abs(TexCoord.x - 0.5);
        float edgeDelta = distFromCenter - bladeHalfWidth;
        if (edgeDelta > 0.032) discard;
        edgeAlpha = 1.0 - smoothstep(0.0, 0.032, edgeDelta);

        float contactAO = clamp(TexCoord.y * 1.35 + 0.16, 0.16, 1.0);
        vec3 rootColor = Color * vec3(0.26, 0.42, 0.18);
        vec3 tipColor  = Color * vec3(1.10, 1.18, 0.78);
        baseColor = mix(rootColor, tipColor, TexCoord.y) * contactAO;
    } else if (type < 1.5) {
        vec2 p = (TexCoord.xy - vec2(0.5, 0.42)) * 2.0;
        float r = length(p);
        float theta = atan(p.y, p.x);

        float lobe = 0.78 + 0.28 * sin(theta * 3.0 + 1.57) - 0.18 * cos(theta * 6.0) - 0.35 * p.y;
        float edgeDelta = r - lobe;
        if (edgeDelta > 0.04 || p.y < -0.85) discard;
        edgeAlpha = 1.0 - smoothstep(0.0, 0.04, edgeDelta);

        float centerVein = 1.0 - smoothstep(0.0, 0.06, abs(p.x));
        float sideVeins = 1.0 - smoothstep(0.0, 0.05, abs(abs(p.x) - p.y * 0.65));
        float veins = clamp(centerVein * 0.30 + sideVeins * 0.18, 0.0, 0.42);

        vec3 leafCenter = Color * vec3(0.58, 0.74, 0.48);
        vec3 leafMargin = Color * vec3(1.02, 1.12, 0.76);
        vec3 veinColor  = Color * vec3(0.76, 0.88, 0.54);

        baseColor = mix(leafCenter, leafMargin, smoothstep(0.3, 0.8, r));
        baseColor = mix(baseColor, veinColor, veins);
        baseColor *= clamp(TexCoord.y * 0.45 + 0.55, 0.55, 1.0);
    } else if (type < 2.5) {
        vec2 p = (TexCoord.xy - vec2(0.5, 0.5)) * 2.0;
        float r = length(p);
        float theta = atan(p.y, p.x);

        float petalR = 0.72 + 0.26 * sin(theta * 5.0);
        if (r > petalR) discard;

        if (r < 0.28) {
            baseColor = vec3(0.95, 0.76, 0.12);
        } else {
            baseColor = Color * mix(vec3(0.80), vec3(1.12), TexCoord.y);
        }
    } else if (type < 3.5) {
        vec2 p = (TexCoord.xy - vec2(0.5, 0.5)) * 2.0;
        float r = length(p);
        float noise = sin(p.x * 12.0) * cos(p.y * 12.0) * 0.15;
        if (r + noise > 0.90) discard;
        baseColor = Color * vec3(0.62, 0.96, 0.52);
    } else if (type < 4.5) {
        // 4: REALISTIC WET PACIFIC-NORTHWEST BARK (1-Sided Cylindrical Shading, Zero Leaf SSS!)
        isBark = true;
        roughOut = 0.93;
        float furrow = sin(TexCoord.x * 28.0 + sin(FragPos.y * 3.5) * 1.2) * 0.5 + 0.5;
        float fineScale = cos(TexCoord.x * 62.0 - FragPos.y * 14.0) * 0.5 + 0.5;
        float rootMoss = (1.0 - smoothstep(0.0, 0.24, TexCoord.y)) * 0.45;
        float crownTrunkShade = mix(1.0, 0.32, smoothstep(0.22, 0.72, TexCoord.y));
        float rootGroundAO = smoothstep(0.0, 0.12, TexCoord.y) * 0.45 + 0.55;

        vec3 fissureCol = Color * vec3(0.36, 0.32, 0.28);
        vec3 ridgeCol   = Color * vec3(0.82, 0.74, 0.66);
        vec3 barkAlbedo = mix(fissureCol, ridgeCol, furrow * 0.72 + fineScale * 0.28);
        barkAlbedo = mix(barkAlbedo, vec3(0.10, 0.15, 0.08), rootMoss);
        baseColor = barkAlbedo * crownTrunkShade * rootGroundAO * canopyAO;

        vec3 upVec = vec3(0.0, 1.0, 0.0);
        vec3 bitan = normalize(cross(upVec, N) + vec3(1e-5));
        N = normalize(N + bitan * ((furrow - 0.5) * 0.38));
    } else if (type < 5.5) {
        // 5: BOTANICAL MULTI-SPRIG EVERGREEN PINE BOUGHS (Douglas-Fir / Spruce)
        float uSigned = TexCoord.x - 0.5;
        float uDist = abs(uSigned);
        float v = clamp(TexCoord.y, 0.0, 1.0);

        float mainTaper = 0.48 * (1.0 - pow(v, 1.18) * 0.64);
        float lateralSprigs = sin(v * 20.0 - uDist * 9.0) * 0.065 + cos(v * 41.0 + uDist * 22.0) * 0.032;
        float fineNeedles = sin((uSigned * 58.0) + v * 34.0) * 0.028 * (0.45 + 0.55 * smoothstep(0.05, 0.35, uDist));
        float sprigGap = sin(v * 20.0 - uDist * 11.0);
        if (uDist > 0.11 && v < 0.86 && sprigGap < -0.78) discard;

        float edgeDelta = uDist - (mainTaper + lateralSprigs + fineNeedles);
        if (edgeDelta > 0.032) discard;
        edgeAlpha = 1.0 - smoothstep(-0.01, 0.032, edgeDelta);

        float treeVar = sin(FragPos.x * 0.19 + cos(FragPos.z * 0.17) * 2.3) * 0.5 + 0.5;
        vec3 hueShift = mix(vec3(0.86, 0.95, 0.82), vec3(1.06, 1.02, 0.88), treeVar);

        float twigMask = (1.0 - smoothstep(0.0, 0.026, uDist)) * (1.0 - v * 0.65);
        float radialTip = clamp(v * 0.68 + (uDist / max(mainTaper, 0.08)) * 0.38, 0.0, 1.0);
        vec3 deepInteriorPine = Color * hueShift * vec3(0.30, 0.42, 0.28);
        vec3 outerSunlitTip   = Color * hueShift * vec3(0.92, 1.08, 0.72);
        vec3 needleCol = mix(deepInteriorPine, outerSunlitTip, smoothstep(0.12, 0.92, radialTip));
        vec3 woodyStem = vec3(0.14, 0.10, 0.07);
        baseColor = mix(needleCol, woodyStem, twigMask * 0.75) * canopyAO;

        vec3 sideAxis = normalize(cross(vec3(0.0, 1.0, 0.0), vec3(N.x, 0.0, N.z) + vec3(1e-4, 0.0, 1e-4)));
        N = normalize(N + sideAxis * (uSigned * 0.75));
        roughOut = 0.78;
    } else {
        vec2 p = (TexCoord.xy - vec2(0.5, 0.5)) * 2.0;
        float r = length(p);
        float theta = atan(p.y, p.x);
        float leafCluster = 0.82 + 0.14 * sin(theta * 6.0) - 0.08 * cos(theta * 12.0);
        float subHole = sin(p.x * 9.0 + p.y * 7.0) * cos(p.y * 11.0 - p.x * 6.0);
        if (r > 0.28 && subHole > 0.78) discard;
        float edgeDelta = r - leafCluster;
        if (edgeDelta > 0.038) discard;
        edgeAlpha = 1.0 - smoothstep(0.0, 0.038, edgeDelta);

        vec3 innerLeaf = Color * vec3(0.38, 0.56, 0.30);
        vec3 outerLeaf = Color * vec3(1.02, 1.16, 0.68);
        baseColor = mix(innerLeaf, outerLeaf, smoothstep(0.20, 0.88, r)) * canopyAO;
        roughOut = 0.76;
    }

    if (edgeAlpha < 0.35) discard;

    vec3 L = normalize(uLightDir);
    vec3 V = normalize(uViewPos - FragPos);
    if (!isBark && !gl_FrontFacing && dot(N, V) < 0.0) {
        N = -N;
    }

    float shadow = CalculateFoliageCascadedShadow(distToCam);

    float skyHem = clamp(N.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 skyAmb = uAmbientColor * mix(vec3(0.38, 0.48, 0.65), vec3(0.96, 1.02, 1.12), skyHem);
    if (uHasHDRI != 0) {
        vec3 hdriIrr = min(textureLod(uHDRIMap, FolDirToEquirectUV(N, uHDRIRotation), 7.0).rgb * max(uHDRIIntensity, 0.0), vec3(3.2));
        skyAmb = mix(skyAmb, hdriIrr * 0.48, 0.75);
    }

    vec3 finalColor;
    if (isBark) {
        float NdotL = max(dot(N, L), 0.0);
        vec3 direct = (baseColor / 3.14159265) * uLightColor * NdotL * (1.0 - shadow * 0.94);
        vec3 ambient = skyAmb * baseColor * 0.82;
        finalColor = ambient + direct;
    } else {
        float rawNdotL = dot(N, L);
        float sunWrap = clamp((rawNdotL + 0.24) / 1.24, 0.0, 1.0);
        float backFill = max(-rawNdotL, 0.0) * 0.12 * canopyAO;
        float effNdotL = sunWrap + backFill;

        vec3 H = normalize(L + V);
        float spec = pow(max(dot(N, H), 0.0), 22.0) * 0.045 * max(rawNdotL, 0.0) * (1.0 - shadow) * canopyAO;

        float backLight = pow(clamp(dot(V, -L), 0.0, 1.0), 3.8) * (0.38 * canopyAO);
        vec3 subsurfaceColor = baseColor * vec3(1.12, 1.28, 0.52) * min(uLightColor, vec3(2.6)) * backLight * (1.0 - shadow * 0.80);

        vec3 direct = ((baseColor / 3.14159265) * effNdotL + vec3(spec)) * uLightColor * (1.0 - shadow * 0.88);
        vec3 ambient = skyAmb * baseColor * mix(0.55, 0.95, canopyAO);
        finalColor = clamp(ambient + direct + subsurfaceColor, vec3(0.0), vec3(20.0));
    }

    float dayMask = clamp(dot(uAmbientColor, vec3(0.333)) * 8.0, 0.0, 1.0);
    float fogStart = 8.0;
    float effectiveDist = max(distToCam - fogStart, 0.0);
    float heightDensity = exp(-max(FragPos.y - uFogBaseHeight, 0.0) * max(uFogHeightFalloff, 0.08));
    float fogDensity = 0.0085 * heightDensity * uAtmosphericFogDensity;
    float maxFogOpacity = clamp(0.28 + uAtmosphericFogDensity * 0.32, 0.0, 0.90);
    float fogFactor = clamp(1.0 - exp(-effectiveDist * fogDensity), 0.0, maxFogOpacity);
    float cosSunView = max(dot(-V, L), 0.0);
    float sunScattering = clamp(pow(cosSunView, 8.0) * 0.65 + pow(cosSunView, 2.0) * 0.28, 0.0, 1.0);
    vec3 fogSunTone = mix(min(uLightColor, vec3(2.2)) * 0.62, vec3(0.95, 0.68, 0.40) * dayMask, 0.35);
    vec3 fogSkyTone = mix(uAmbientColor * 1.45, vec3(0.32, 0.44, 0.62) * dayMask, 0.38);
    if (uHasHDRI != 0) {
        vec3 horizDir = normalize(vec3(-V.x, 0.04, -V.z) + vec3(1e-5, 0.0, 0.0));
        vec3 hdriFog = min(textureLod(uHDRIMap, FolDirToEquirectUV(horizDir, uHDRIRotation), 5.5).rgb * max(uHDRIIntensity, 0.0), vec3(2.5));
        fogSkyTone = mix(fogSkyTone, hdriFog * 0.72, 0.82);
    }
    vec3 naturalFogColor = mix(fogSkyTone, fogSunTone, sunScattering * (uHasHDRI != 0 ? 0.45 : 1.0));
    vec3 finalFogColor = mix(naturalFogColor, uFogCustomTint, clamp(uUseCustomFogTint, 0.0, 1.0));
    finalColor = mix(finalColor, finalFogColor, fogFactor);

    FragColor = vec4(finalColor, 1.0);
    FragNormal = vec4(N * 0.5 + 0.5, roughOut);
}
)";

void FoliageSystem::BuildCourtyardFoliage() {
    std::vector<FoliageVertex> vertices;
    std::mt19937 rng(1337);
    std::uniform_real_distribution<float> randCoord(-13.2f, 13.2f);
    std::uniform_real_distribution<float> randScale(0.42f, 0.85f);
    std::uniform_real_distribution<float> randAngle(0.0f, 3.14159f);
    std::uniform_real_distribution<float> randGreen(0.80f, 1.25f);
    std::uniform_real_distribution<float> rand01(0.0f, 1.0f);

    // Helper to add a quad
    auto addQuad = [&](Vec3 p1, Vec3 p2, Vec3 p3, Vec3 p4, Vec3 normal, Vec3 color, float type) {
        vertices.push_back({p1, normal, color, {0.0f, 0.0f, type}});
        vertices.push_back({p2, normal, color, {1.0f, 0.0f, type}});
        vertices.push_back({p3, normal, color, {1.0f, 1.0f, type}});

        vertices.push_back({p1, normal, color, {0.0f, 0.0f, type}});
        vertices.push_back({p3, normal, color, {1.0f, 1.0f, type}});
        vertices.push_back({p4, normal, color, {0.0f, 1.0f, type}});
    };

    // Helper to add an oriented ivy leaf quad clinging to stone
    auto addIvyLeaf = [&](Vec3 centerPos, Vec3 outwardNormal, float size, Vec3 color, float angleRoll = 0.0f) {
        Vec3 up = std::abs(outwardNormal.y) < 0.95f ? Vec3(0.0f, 1.0f, 0.0f) : Vec3(1.0f, 0.0f, 0.0f);
        Vec3 tangent = Vec3::Cross(up, outwardNormal).Normalized();
        Vec3 bitangent = Vec3::Cross(outwardNormal, tangent).Normalized();

        float c = std::cos(angleRoll);
        float s = std::sin(angleRoll);
        Vec3 right = (tangent * c + bitangent * s) * (size * 0.5f);
        Vec3 forward = (bitangent * c - tangent * s) * (size * 0.5f);

        Vec3 p1 = centerPos - right;
        Vec3 p2 = centerPos + right;
        Vec3 p3 = centerPos + right + forward * 2.0f;
        Vec3 p4 = centerPos - right + forward * 2.0f;

        addQuad(p1, p2, p3, p4, outwardNormal, color, 1.0f);
    };

    // -------------------------------------------------------------------------
    // 1. PROCEDURAL CLIMBING IVY (10 COLUMNS, RUINS, ARCHES & WALLS)
    // -------------------------------------------------------------------------

    // 1a. Classical Columns Ivy (All 10 Columns: 8 Intact Fluted + 2 Ruined Columns!)
    struct ColumnFoliageDef {
        Vec3 pos;
        bool isRuined;
    };
    static const ColumnFoliageDef columns[] = {
        {{-7.0f, -0.5f, -7.0f}, false},
        {{ 7.0f, -0.5f, -7.0f}, false},
        {{-7.0f, -0.5f,  7.0f}, false},
        {{ 7.0f, -0.5f,  7.0f}, false},
        {{-7.0f, -0.5f,  0.0f}, false},
        {{ 7.0f, -0.5f,  0.0f}, true }, // Ruined column with fallen drums
        {{-3.5f, -0.5f, -7.0f}, false},
        {{ 3.5f, -0.5f, -7.0f}, false},
        {{-3.5f, -0.5f,  7.0f}, false},
        {{ 3.5f, -0.5f,  7.0f}, true }  // Ruined column with fallen drums
    };

    for (const auto& col : columns) {
        float colRadius = 0.36f; // Column shaft radius
        float maxY = col.isRuined ? 2.1f : 3.6f;

        // 2-3 spiraling ivy vines per column
        int vineCount = col.isRuined ? 4 : 3;
        for (int v = 0; v < vineCount; ++v) {
            float startAngle = v * (6.28318f / vineCount) + randAngle(rng);
            float spiralSpeed = 1.8f + rand01(rng) * 0.8f;
            int leafSteps = col.isRuined ? 28 : 36;

            for (int s = 0; s < leafSteps; ++s) {
                float t = static_cast<float>(s) / static_cast<float>(leafSteps);
                float y = col.pos.y + 0.15f + t * (maxY - col.pos.y);
                float angle = startAngle + t * spiralSpeed * 3.14159f;

                Vec3 norm = {std::cos(angle), 0.0f, std::sin(angle)};
                Vec3 leafPos = {col.pos.x + norm.x * colRadius, y, col.pos.z + norm.z * colRadius};

                float leafSize = 0.28f + rand01(rng) * 0.12f;
                float g = randGreen(rng);
                Vec3 ivyCol = {0.18f * g, 0.58f * g, 0.14f * g};
                float roll = (rand01(rng) - 0.5f) * 0.8f;

                addIvyLeaf(leafPos, norm, leafSize, ivyCol, roll);

                // Secondary cluster leaf
                if (rand01(rng) > 0.45f) {
                    Vec3 offPos = leafPos + Vec3(norm.z * 0.12f, (rand01(rng) - 0.5f) * 0.12f, -norm.x * 0.12f);
                    addIvyLeaf(offPos, norm, leafSize * 0.85f, ivyCol * 0.95f, roll + 0.5f);
                }
            }
        }

        // Ruined columns get dense cascading ivy cap covering fractured tops & fallen drums
        if (col.isRuined) {
            // Overhanging ivy draped over the fractured break
            for (int k = 0; k < 22; ++k) {
                float ang = k * (6.28318f / 22.0f);
                float r = colRadius * (0.85f + rand01(rng) * 0.35f);
                Vec3 topPos = {col.pos.x + std::cos(ang) * r, maxY - 0.05f + (rand01(rng) - 0.5f) * 0.15f, col.pos.z + std::sin(ang) * r};
                Vec3 norm = {std::cos(ang) * 0.7f, 0.7f, std::sin(ang) * 0.7f};
                Vec3 ivyCol = {0.15f, 0.52f, 0.12f};
                addIvyLeaf(topPos, norm.Normalized(), 0.35f, ivyCol, randAngle(rng));
            }

            // Ivy creeping over fallen stone drums on ground
            static const Vec2 drumOffsets[] = {
                {0.95f, 0.45f},
                {-0.85f, 0.75f}
            };
            for (const auto& dOff : drumOffsets) {
                Vec3 drumCenter = {col.pos.x + dOff.x, -0.25f, col.pos.z + dOff.y};
                for (int d = 0; d < 12; ++d) {
                    float dAng = d * (6.28318f / 12.0f);
                    Vec3 dNorm = {std::cos(dAng), 0.4f, std::sin(dAng)};
                    Vec3 dPos = drumCenter + Vec3(std::cos(dAng) * 0.45f, 0.15f + (rand01(rng) - 0.5f) * 0.12f, std::sin(dAng) * 0.45f);
                    addIvyLeaf(dPos, dNorm.Normalized(), 0.32f, {0.16f, 0.50f, 0.13f}, randAngle(rng));
                }
            }
        }
    }

    // 1b. Monumental Roman Triumphal Archways Ivy
    // South Grand Entrance Arch (Z = 11.5m, Left Pier x = -2.45, Right Pier x = +2.45)
    static const Vec3 archPierPositions[] = {
        {-2.45f, -0.45f, 11.5f}, // South Arch Left Pier
        { 2.45f, -0.45f, 11.5f}, // South Arch Right Pier
        {-2.08f, -0.45f, -7.0f}, // North Arch Left Pier
        { 2.08f, -0.45f, -7.0f}  // North Arch Right Pier
    };

    for (const auto& pier : archPierPositions) {
        // Climbing ivy scaling pier corners
        for (int side = 0; side < 2; ++side) {
            Vec3 faceNorm = (side == 0) ? Vec3(0.0f, 0.0f, pier.z > 0 ? -1.0f : 1.0f) : Vec3(pier.x > 0 ? -1.0f : 1.0f, 0.0f, 0.0f);
            for (int step = 0; step < 26; ++step) {
                float y = pier.y + 0.2f + (step / 26.0f) * 4.2f;
                float offsetSide = (rand01(rng) - 0.5f) * 0.65f;
                Vec3 leafPos = pier + faceNorm * 0.75f + Vec3(0.0f, y - pier.y, 0.0f);
                if (std::abs(faceNorm.x) > 0.5f) leafPos.z += offsetSide;
                else leafPos.x += offsetSide;

                float leafSize = 0.32f + rand01(rng) * 0.10f;
                Vec3 ivyCol = {0.15f, 0.54f, 0.12f};
                addIvyLeaf(leafPos, faceNorm, leafSize, ivyCol, randAngle(rng));
            }
        }
    }

    // 1c. Weathered Ancient Ruined Perimeter Walls Ivy
    // East wall (x = 13.5m) and West wall (x = -13.5m)
    for (float z = -12.0f; z <= 12.0f; z += 0.85f) {
        if (std::abs(z) < 1.0f) continue;
        float wallH = 1.2f + std::abs(std::sin(z * 0.5f)) * 1.5f;

        // East wall inward-facing ivy
        for (float y = -0.35f; y < wallH; y += 0.40f) {
            if (rand01(rng) > 0.40f) {
                Vec3 p = {13.45f, y, z + (rand01(rng) - 0.5f) * 0.35f};
                addIvyLeaf(p, {-1.0f, 0.0f, 0.0f}, 0.35f, {0.14f, 0.48f, 0.11f}, randAngle(rng));
            }
        }
        // West wall inward-facing ivy
        for (float y = -0.35f; y < wallH; y += 0.40f) {
            if (rand01(rng) > 0.40f) {
                Vec3 p = {-13.45f, y, z + (rand01(rng) - 0.5f) * 0.35f};
                addIvyLeaf(p, {1.0f, 0.0f, 0.0f}, 0.35f, {0.14f, 0.48f, 0.11f}, randAngle(rng));
            }
        }
    }

    // North ruined wall (z = -13.5m)
    for (float x = -10.0f; x <= 10.0f; x += 0.85f) {
        float wallH = 1.0f + std::abs(std::cos(x * 0.45f)) * 1.6f;
        for (float y = -0.35f; y < wallH; y += 0.40f) {
            if (rand01(rng) > 0.40f) {
                Vec3 p = {x + (rand01(rng) - 0.5f) * 0.35f, y, -13.45f};
                addIvyLeaf(p, {0.0f, 0.0f, 1.0f}, 0.35f, {0.14f, 0.48f, 0.11f}, randAngle(rng));
            }
        }
    }

    // 1d. Statue Pedestals & Altar Step Ivy & Moss
    static const Vec3 pedestalPositions[] = {
        {-4.8f, -0.5f, 3.5f},
        { 4.8f, -0.5f, 3.5f}
    };
    for (const auto& ped : pedestalPositions) {
        for (int p = 0; p < 18; ++p) {
            float ang = p * (6.28318f / 18.0f);
            float y = ped.y + 0.15f + rand01(rng) * 0.85f;
            Vec3 norm = {std::cos(ang), 0.0f, std::sin(ang)};
            Vec3 pos = ped + norm * 0.72f + Vec3(0.0f, y - ped.y, 0.0f);
            addIvyLeaf(pos, norm, 0.28f, {0.17f, 0.55f, 0.13f}, randAngle(rng));
        }
    }

    // -------------------------------------------------------------------------
    // 2. DENSE COURTYARD MEADOW TURF (3,200 3-Blade Star Tufts)
    // -------------------------------------------------------------------------
    auto isInsideAltarShrine = [](float x, float z) {
        return (std::abs(x) < 2.2f && std::abs(z) < 2.2f);
    };

    auto isInsideColumnShaft = [](float x, float z) {
        static const Vec3 cols[] = {
            {-7.0f, 0, -7.0f}, { 7.0f, 0, -7.0f}, {-7.0f, 0,  7.0f}, { 7.0f, 0,  7.0f},
            {-7.0f, 0,  0.0f}, { 7.0f, 0,  0.0f}, {-3.5f, 0, -7.0f}, { 3.5f, 0, -7.0f},
            {-3.5f, 0,  7.0f}, { 3.5f, 0,  7.0f}
        };
        for (const auto& c : cols) {
            if (std::abs(x - c.x) < 0.45f && std::abs(z - c.z) < 0.45f) return true;
        }
        return false;
    };

    int tuftCount = 0;
    while (tuftCount < 3200) {
        float x = randCoord(rng);
        float z = randCoord(rng);

        if (isInsideAltarShrine(x, z) || isInsideColumnShaft(x, z)) continue;

        // Natural organic clustering noise (meadows, paths, stone margins)
        float clusterVal = std::sin(x * 0.38f) * std::cos(z * 0.38f) +
                           std::sin(x * 0.85f + z * 0.65f) * 0.40f;
        float distFromCenter = std::sqrt(x * x + z * z);
        float edgeBias = (distFromCenter > 4.2f) ? 0.35f : -0.15f;

        if ((clusterVal + edgeBias) < -0.32f && rand01(rng) > 0.22f) continue;

        float groundY = -0.49f;
        float h = randScale(rng);
        float w = h * 0.80f;
        float baseAngle = randAngle(rng);

        float gVar = randGreen(rng);
        Vec3 grassColor = {0.24f * gVar, 0.72f * gVar, 0.16f * gVar};

        // 3-Blade Star: 3 intersecting vertical planes at 0, 60, and 120 degrees
        for (int q = 0; q < 3; ++q) {
            float angle = baseAngle + q * (3.14159f / 3.0f);
            float dx = std::cos(angle) * (w * 0.5f);
            float dz = std::sin(angle) * (w * 0.5f);
            Vec3 normal = {-std::sin(angle), 0.0f, std::cos(angle)};

            float curveDx = dx * 1.35f;
            float curveDz = dz * 1.35f;

            Vec3 p1 = {x - dx, groundY,     z - dz};
            Vec3 p2 = {x + dx, groundY,     z + dz};
            Vec3 p3 = {x + curveDx, groundY + h, z + curveDz};
            Vec3 p4 = {x - curveDx, groundY + h, z - curveDz};

            addQuad(p1, p2, p3, p4, normal, grassColor, 0.0f);
        }
        tuftCount++;
    }

    // -------------------------------------------------------------------------
    // 3. TALL WILD REEDS & ALCOVE STALKS (700 Tufts)
    // -------------------------------------------------------------------------
    int reedCount = 0;
    while (reedCount < 700) {
        float x = randCoord(rng);
        float z = randCoord(rng);

        if (isInsideAltarShrine(x, z) || isInsideColumnShaft(x, z)) continue;

        float distFromCenter = std::sqrt(x * x + z * z);
        bool nearWall = (std::abs(x) > 9.0f || std::abs(z) > 9.0f);
        bool nearAltarEdge = (distFromCenter >= 4.2f && distFromCenter <= 6.5f);

        if (!nearWall && !nearAltarEdge && rand01(rng) > 0.15f) continue;

        float groundY = -0.49f;
        float h = randScale(rng) * 1.45f + 0.35f;
        float w = h * 0.45f;
        float baseAngle = randAngle(rng);

        float gVar = randGreen(rng);
        Vec3 reedColor = {0.30f * gVar, 0.62f * gVar, 0.14f * gVar};

        for (int q = 0; q < 2; ++q) {
            float angle = baseAngle + q * (3.14159f * 0.5f);
            float dx = std::cos(angle) * (w * 0.5f);
            float dz = std::sin(angle) * (w * 0.5f);
            Vec3 normal = {-std::sin(angle), 0.0f, std::cos(angle)};

            Vec3 p1 = {x - dx, groundY,     z - dz};
            Vec3 p2 = {x + dx, groundY,     z + dz};
            Vec3 p3 = {x + dx * 1.25f, groundY + h, z + dz * 1.25f};
            Vec3 p4 = {x - dx * 1.25f, groundY + h, z - dz * 1.25f};

            addQuad(p1, p2, p3, p4, normal, reedColor, 0.0f);
        }
        reedCount++;
    }

    // -------------------------------------------------------------------------
    // 4. ANCIENT WILDFLOWERS (550 Blossoms)
    // -------------------------------------------------------------------------
    static const Vec3 flowerPalette[] = {
        {1.0f,  0.82f, 0.12f}, // Golden Temple Marigold
        {0.95f, 0.22f, 0.18f}, // Scarlet Mountain Poppy
        {0.98f, 0.98f, 0.95f}, // White Star Lily
        {0.68f, 0.38f, 0.98f}, // Imperial Violet Bellflower
        {0.25f, 0.75f, 0.98f}  // Azure Forget-Me-Not
    };

    int flowerCount = 0;
    while (flowerCount < 550) {
        float x = randCoord(rng);
        float z = randCoord(rng);

        if (isInsideAltarShrine(x, z) || isInsideColumnShaft(x, z)) continue;

        float groundY = -0.49f;
        float h = randScale(rng) * 0.70f + 0.20f;
        float w = 0.35f;
        float baseAngle = randAngle(rng);

        int paletteIdx = static_cast<int>(rand01(rng) * 4.99f);
        Vec3 petalColor = flowerPalette[paletteIdx];

        for (int q = 0; q < 2; ++q) {
            float angle = baseAngle + q * (3.14159f * 0.5f);
            float dx = std::cos(angle) * (w * 0.5f);
            float dz = std::sin(angle) * (w * 0.5f);
            Vec3 normal = {-std::sin(angle), 0.0f, std::cos(angle)};

            Vec3 p1 = {x - dx, groundY,     z - dz};
            Vec3 p2 = {x + dx, groundY,     z + dz};
            Vec3 p3 = {x + dx, groundY + h, z + dz};
            Vec3 p4 = {x - dx, groundY + h, z - dz};

            addQuad(p1, p2, p3, p4, normal, petalColor, 2.0f);
        }
        flowerCount++;
    }

    // -------------------------------------------------------------------------
    // 5. VELVET MOSS PATCHES IN CRACKS & STONE CREVICES (400 Patches)
    // -------------------------------------------------------------------------
    for (int m = 0; m < 400; ++m) {
        float x = randCoord(rng);
        float z = randCoord(rng);
        if (isInsideAltarShrine(x, z)) continue;

        float groundY = -0.485f;
        float size = 0.40f + rand01(rng) * 0.35f;
        float angle = randAngle(rng);

        float dx = std::cos(angle) * size;
        float dz = std::sin(angle) * size;
        Vec3 normal = {0.0f, 1.0f, 0.0f};
        Vec3 mossColor = {0.18f, 0.65f, 0.12f};

        Vec3 p1 = {x - dx, groundY, z - dz};
        Vec3 p2 = {x + dz, groundY, z - dx};
        Vec3 p3 = {x + dx, groundY, z + dz};
        Vec3 p4 = {x - dz, groundY, z + dx};

        addQuad(p1, p2, p3, p4, normal, mossColor, 3.0f);
    }

    m_Vertices = std::move(vertices);
    m_VertexCount = static_cast<int>(m_Vertices.size());
    ++m_MeshVersion;

    if (glGenVertexArrays != nullptr) {
        glGenVertexArrays(1, &m_VAO);
        glGenBuffers(1, &m_VBO);

        glBindVertexArray(m_VAO);
        glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
        glBufferData(GL_ARRAY_BUFFER, m_Vertices.size() * sizeof(FoliageVertex), m_Vertices.data(), GL_STATIC_DRAW);

    // Position (location = 0)
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(FoliageVertex), (void*)offsetof(FoliageVertex, Position));

    // Normal (location = 1)
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(FoliageVertex), (void*)offsetof(FoliageVertex, Normal));

    // Color (location = 2)
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(FoliageVertex), (void*)offsetof(FoliageVertex, Color));

        // TexCoord (location = 3: x=U, y=V, z=Type)
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(FoliageVertex), (void*)offsetof(FoliageVertex, TexCoord));

        glBindVertexArray(0);
    }
}

bool FoliageSystem::Initialize() {
    auto checkShader = [](GLuint shader, const char* name) {
        GLint success;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
        if (!success) {
            char log[1024];
            glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
            std::cerr << "[HELA FOLIAGE ERROR] " << name << " compile failed:\n" << log << std::endl;
        }
    };

    GLuint vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &s_FoliageVertexShader, nullptr);
    glCompileShader(vs);
    checkShader(vs, "FoliageVertexShader");

    GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &s_FoliageFragmentShader, nullptr);
    glCompileShader(fs);
    checkShader(fs, "FoliageFragmentShader");

    m_ShaderProgram = glCreateProgram();
    glAttachShader(m_ShaderProgram, vs);
    glAttachShader(m_ShaderProgram, fs);
    glLinkProgram(m_ShaderProgram);

    glDeleteShader(vs);
    glDeleteShader(fs);

    m_LocView = glGetUniformLocation(m_ShaderProgram, "uView");
    m_LocProjection = glGetUniformLocation(m_ShaderProgram, "uProjection");
    m_LocLightSpaceMatrix = glGetUniformLocation(m_ShaderProgram, "uLightSpaceMatrix");
    m_LocLightSpaceMatrixMid = glGetUniformLocation(m_ShaderProgram, "uLightSpaceMatrixMid");
    m_LocLightSpaceMatrixNear = glGetUniformLocation(m_ShaderProgram, "uLightSpaceMatrixNear");
    m_LocLightDir = glGetUniformLocation(m_ShaderProgram, "uLightDir");
    m_LocLightColor = glGetUniformLocation(m_ShaderProgram, "uLightColor");
    m_LocAmbientColor = glGetUniformLocation(m_ShaderProgram, "uAmbientColor");
    m_LocViewPos = glGetUniformLocation(m_ShaderProgram, "uViewPos");
    m_LocPlayerPos = glGetUniformLocation(m_ShaderProgram, "uPlayerPos");
    m_LocTime = glGetUniformLocation(m_ShaderProgram, "uTime");
    m_LocWindStrength = glGetUniformLocation(m_ShaderProgram, "uWindStrength");
    m_LocShadowMap = glGetUniformLocation(m_ShaderProgram, "uShadowMap");
    m_LocShadowMapMid = glGetUniformLocation(m_ShaderProgram, "uShadowMapMid");
    m_LocShadowMapNear = glGetUniformLocation(m_ShaderProgram, "uShadowMapNear");
    m_LocHDRIMap = glGetUniformLocation(m_ShaderProgram, "uHDRIMap");
    m_LocHasHDRI = glGetUniformLocation(m_ShaderProgram, "uHasHDRI");
    m_LocHDRIIntensity = glGetUniformLocation(m_ShaderProgram, "uHDRIIntensity");
    m_LocHDRIRotation = glGetUniformLocation(m_ShaderProgram, "uHDRIRotation");
    m_LocFogDensity = glGetUniformLocation(m_ShaderProgram, "uAtmosphericFogDensity");
    m_LocFogHeightFalloff = glGetUniformLocation(m_ShaderProgram, "uFogHeightFalloff");
    m_LocFogBaseHeight = glGetUniformLocation(m_ShaderProgram, "uFogBaseHeight");
    m_LocFogCustomTint = glGetUniformLocation(m_ShaderProgram, "uFogCustomTint");
    m_LocUseCustomFogTint = glGetUniformLocation(m_ShaderProgram, "uUseCustomFogTint");

    // Compile Dedicated Tree Canopy Shadow Pass Shader
    {
        GLuint svs = glCreateShader(GL_VERTEX_SHADER);
        glShaderSource(svs, 1, &s_FoliageShadowVS, nullptr);
        glCompileShader(svs);
        checkShader(svs, "FoliageShadowVS");

        GLuint sfs = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(sfs, 1, &s_FoliageShadowFS, nullptr);
        glCompileShader(sfs);
        checkShader(sfs, "FoliageShadowFS");

        m_ShadowShaderProgram = glCreateProgram();
        glAttachShader(m_ShadowShaderProgram, svs);
        glAttachShader(m_ShadowShaderProgram, sfs);
        glLinkProgram(m_ShadowShaderProgram);

        glDeleteShader(svs);
        glDeleteShader(sfs);

        m_LocShadowLS = glGetUniformLocation(m_ShadowShaderProgram, "uLightSpaceMatrix");
        m_LocShadowPlayerPos = glGetUniformLocation(m_ShadowShaderProgram, "uPlayerPos");
        m_LocShadowTime = glGetUniformLocation(m_ShadowShaderProgram, "uTime");
        m_LocShadowWindStrength = glGetUniformLocation(m_ShadowShaderProgram, "uWindStrength");
        m_LocShadowMaxDist = glGetUniformLocation(m_ShadowShaderProgram, "uMaxShadowDist");
    }

    RebuildMesh();

    std::cout << "[HELA OK] Interactive Next-Gen Procedural Foliage System Initialized!" << std::endl;
    return true;
}

void FoliageSystem::Update(float deltaTime) {
    m_WindTimer += deltaTime;
}

void FoliageSystem::RenderShadowPass(const Camera3D& camera, const Mat4& lightSpaceMatrix, float maxShadowDist) {
    if (m_VertexCount == 0 || m_ShadowShaderProgram == 0 || m_VAO == 0) return;

    GLboolean prevCull = glIsEnabled(GL_CULL_FACE);
    glDisable(GL_CULL_FACE);

    glUseProgram(m_ShadowShaderProgram);
    if (m_LocShadowLS >= 0) glUniformMatrix4fv(m_LocShadowLS, 1, GL_FALSE, lightSpaceMatrix.Data());
    Vec3 camPos = camera.GetPosition();
    if (m_LocShadowPlayerPos >= 0) glUniform3f(m_LocShadowPlayerPos, camPos.x, camPos.y, camPos.z);
    if (m_LocShadowTime >= 0) glUniform1f(m_LocShadowTime, m_WindTimer);
    if (m_LocShadowWindStrength >= 0) glUniform1f(m_LocShadowWindStrength, 1.0f);
    if (m_LocShadowMaxDist >= 0) glUniform1f(m_LocShadowMaxDist, maxShadowDist);

    glBindVertexArray(m_VAO);
    glDrawArrays(GL_TRIANGLES, 0, m_VertexCount);
    glBindVertexArray(0);

    if (prevCull) glEnable(GL_CULL_FACE);
}

void FoliageSystem::Render(const Camera3D& camera, const Mat4& view, const Mat4& projection,
                           const Mat4& lightSpaceMatrix, unsigned int shadowMap,
                           const Vec3& lightDir, const Vec3& lightColor, const Vec3& ambientColor) {
    if (m_VertexCount == 0) return;

    glDisable(GL_CULL_FACE);

    glUseProgram(m_ShaderProgram);
    glUniformMatrix4fv(m_LocView, 1, GL_FALSE, view.Data());
    glUniformMatrix4fv(m_LocProjection, 1, GL_FALSE, projection.Data());
    glUniformMatrix4fv(m_LocLightSpaceMatrix, 1, GL_FALSE, lightSpaceMatrix.Data());
    if (m_LocLightSpaceMatrixMid >= 0) glUniformMatrix4fv(m_LocLightSpaceMatrixMid, 1, GL_FALSE, m_LightMatrixMid.Data());
    if (m_LocLightSpaceMatrixNear >= 0) glUniformMatrix4fv(m_LocLightSpaceMatrixNear, 1, GL_FALSE, m_LightMatrixNear.Data());
    glUniform3f(m_LocLightDir, lightDir.x, lightDir.y, lightDir.z);
    glUniform3f(m_LocLightColor, lightColor.x, lightColor.y, lightColor.z);
    glUniform3f(m_LocAmbientColor, ambientColor.x, ambientColor.y, ambientColor.z);

    Vec3 camPos = camera.GetPosition();
    glUniform3f(m_LocViewPos, camPos.x, camPos.y, camPos.z);
    glUniform3f(m_LocPlayerPos, camPos.x, camPos.y, camPos.z);
    glUniform1f(m_LocTime, m_WindTimer);
    glUniform1f(m_LocWindStrength, 1.0f);
    if (m_LocFogDensity >= 0) glUniform1f(m_LocFogDensity, m_FogDensity);
    if (m_LocFogHeightFalloff >= 0) glUniform1f(m_LocFogHeightFalloff, m_FogHeightFalloff);
    if (m_LocFogBaseHeight >= 0) glUniform1f(m_LocFogBaseHeight, m_FogBaseHeight);
    if (m_LocFogCustomTint >= 0) glUniform3f(m_LocFogCustomTint, m_FogCustomTint.x, m_FogCustomTint.y, m_FogCustomTint.z);
    if (m_LocUseCustomFogTint >= 0) glUniform1f(m_LocUseCustomFogTint, m_UseCustomFogTint ? 1.0f : 0.0f);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, shadowMap);
    glUniform1i(m_LocShadowMap, 0);

    if (m_LocShadowMapMid >= 0) {
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, m_ShadowTexMid != 0 ? m_ShadowTexMid : shadowMap);
        glUniform1i(m_LocShadowMapMid, 1);
    }
    if (m_LocShadowMapNear >= 0) {
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, m_ShadowTexNear != 0 ? m_ShadowTexNear : shadowMap);
        glUniform1i(m_LocShadowMapNear, 2);
    }
    if (m_LocHasHDRI >= 0) glUniform1i(m_LocHasHDRI, m_HDRITex != 0 ? 1 : 0);
    if (m_LocHDRIIntensity >= 0) glUniform1f(m_LocHDRIIntensity, m_HDRIIntensity);
    if (m_LocHDRIRotation >= 0) glUniform1f(m_LocHDRIRotation, ToRadians(m_HDRIRotationDeg));
    if (m_LocHDRIMap >= 0) {
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, m_HDRITex);
        glUniform1i(m_LocHDRIMap, 3);
    }

    glBindVertexArray(m_VAO);
    glDrawArrays(GL_TRIANGLES, 0, m_VertexCount);
    glBindVertexArray(0);

    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_CULL_FACE);
}

void FoliageSystem::AppendInstanceMesh(std::vector<FoliageVertex>& outVerts, const FoliageInstance& inst) {
    auto addQuad = [&](Vec3 p1, Vec3 p2, Vec3 p3, Vec3 p4, Vec3 normal, Vec3 color, float type) {
        outVerts.push_back({p1, normal, color, {0.0f, 0.0f, type}});
        outVerts.push_back({p2, normal, color, {1.0f, 0.0f, type}});
        outVerts.push_back({p3, normal, color, {1.0f, 1.0f, type}});

        outVerts.push_back({p1, normal, color, {0.0f, 0.0f, type}});
        outVerts.push_back({p3, normal, color, {1.0f, 1.0f, type}});
        outVerts.push_back({p4, normal, color, {0.0f, 1.0f, type}});
    };

    auto addCylinder = [&](Vec3 baseCenter, float bottomRadius, float topRadius, float height, int sides, Vec3 barkColor) {
        for (int s = 0; s < sides; ++s) {
            float a1 = (float)s / (float)sides * 6.2831853f;
            float a2 = (float)(s + 1) / (float)sides * 6.2831853f;

            float cos1 = std::cos(a1), sin1 = std::sin(a1);
            float cos2 = std::cos(a2), sin2 = std::sin(a2);

            Vec3 p1 = baseCenter + Vec3(cos1 * bottomRadius, 0.0f, sin1 * bottomRadius);
            Vec3 p2 = baseCenter + Vec3(cos2 * bottomRadius, 0.0f, sin2 * bottomRadius);
            Vec3 p3 = baseCenter + Vec3(cos2 * topRadius, height, sin2 * topRadius);
            Vec3 p4 = baseCenter + Vec3(cos1 * topRadius, height, sin1 * topRadius);

            Vec3 n = Vec3((cos1 + cos2) * 0.5f, 0.0f, (sin1 + sin2) * 0.5f).Normalized();
            addQuad(p1, p2, p3, p4, n, barkColor, 4.0f); // 4.0 = Solid Bark
        }
    };

    if (inst.Type == 0) {
        // 0: Grass Clump (3 intersecting quads)
        float h = 0.85f * inst.Scale;
        float w = h * 0.44f;
        for (int q = 0; q < 3; ++q) {
            float angle = inst.Rotation + q * (3.14159f / 3.0f);
            float dx = std::cos(angle) * (w * 0.5f);
            float dz = std::sin(angle) * (w * 0.5f);
            Vec3 normal = {-std::sin(angle), 0.0f, std::cos(angle)};

            Vec3 p1 = {inst.Position.x - dx, inst.Position.y, inst.Position.z - dz};
            Vec3 p2 = {inst.Position.x + dx, inst.Position.y, inst.Position.z + dz};
            Vec3 p3 = {inst.Position.x + dx * 1.25f, inst.Position.y + h, inst.Position.z + dz * 1.25f};
            Vec3 p4 = {inst.Position.x - dx * 1.25f, inst.Position.y + h, inst.Position.z - dz * 1.25f};
            addQuad(p1, p2, p3, p4, normal, inst.Color, 0.0f);
        }
    } else if (inst.Type == 1) {
        // 1: Fern / Bush (4 outward-fanning broad leaves)
        float h = 0.65f * inst.Scale;
        float w = 0.55f * inst.Scale;
        for (int q = 0; q < 4; ++q) {
            float angle = inst.Rotation + q * 1.5707963f;
            float cosA = std::cos(angle);
            float sinA = std::sin(angle);
            Vec3 p1 = inst.Position;
            Vec3 p2 = inst.Position + Vec3(cosA * w, 0.05f, sinA * w);
            Vec3 p3 = inst.Position + Vec3(cosA * (w * 1.35f), h, sinA * (w * 1.35f));
            Vec3 p4 = inst.Position + Vec3(-sinA * (w * 0.35f), h * 0.95f, cosA * (w * 0.35f));
            Vec3 normal = {0.0f, 1.0f, 0.0f};
            addQuad(p1, p2, p3, p4, normal, inst.Color, 1.0f);
        }
    } else if (inst.Type == 2) {
        // 2: Wildflowers (Stalk and vibrant petals)
        float h = 0.65f * inst.Scale;
        float w = 0.36f * inst.Scale;
        for (int q = 0; q < 2; ++q) {
            float angle = inst.Rotation + q * 1.5707963f;
            float dx = std::cos(angle) * (w * 0.5f);
            float dz = std::sin(angle) * (w * 0.5f);
            Vec3 normal = {-std::sin(angle), 0.0f, std::cos(angle)};

            Vec3 p1 = {inst.Position.x - dx, inst.Position.y, inst.Position.z - dz};
            Vec3 p2 = {inst.Position.x + dx, inst.Position.y, inst.Position.z + dz};
            Vec3 p3 = {inst.Position.x + dx, inst.Position.y + h, inst.Position.z + dz};
            Vec3 p4 = {inst.Position.x - dx, inst.Position.y + h, inst.Position.z - dz};
            addQuad(p1, p2, p3, p4, normal, inst.Color, 2.0f);
        }
    } else if (inst.Type == 3) {
        // 3: Velvet Moss Patch (Horizontal ground decaling)
        float r = 0.55f * inst.Scale;
        Vec3 p1 = {inst.Position.x - r, inst.Position.y + 0.02f, inst.Position.z - r};
        Vec3 p2 = {inst.Position.x + r, inst.Position.y + 0.02f, inst.Position.z - r};
        Vec3 p3 = {inst.Position.x + r, inst.Position.y + 0.02f, inst.Position.z + r};
        Vec3 p4 = {inst.Position.x - r, inst.Position.y + 0.02f, inst.Position.z + r};
        addQuad(p1, p2, p3, p4, {0.0f, 1.0f, 0.0f}, inst.Color, 3.0f);
    } else if (inst.Type == 4) {
        // 4: Pine Sapling / Young Conifer (Dark cedar trunk + 4 lush 3D drooping bough tiers with radial normals & canopy AO)
        float totalH = 2.6f * inst.Scale;
        float trunkClearH = 0.35f * inst.Scale;
        Vec3 barkColor = {0.16f, 0.11f, 0.08f};
        addCylinder(inst.Position, 0.08f * inst.Scale, 0.025f * inst.Scale, totalH * 0.88f, 5, barkColor);

        float tiers[4][3] = {
            {0.42f * inst.Scale, 1.05f * inst.Scale, 0.52f},
            {0.92f * inst.Scale, 0.86f * inst.Scale, 0.68f},
            {1.42f * inst.Scale, 0.64f * inst.Scale, 0.84f},
            {1.90f * inst.Scale, 0.42f * inst.Scale, 0.96f}
        };
        for (int t = 0; t < 4; ++t) {
            float yBase = inst.Position.y + trunkClearH + tiers[t][0];
            float boughLen = tiers[t][1];
            float tierAO = tiers[t][2];
            float boughW = boughLen * 0.72f;
            for (int b = 0; b < 5; ++b) {
                float angle = inst.Rotation + b * 1.256637f + t * 0.52f;
                float cosA = std::cos(angle), sinA = std::sin(angle);
                float px = -sinA * (boughW * 0.5f);
                float pz = cosA * (boughW * 0.5f);

                Vec3 outNorm = Vec3(cosA * 0.68f, 0.73f, sinA * 0.68f).Normalized();
                Vec3 innerNorm = outNorm * (tierAO * 0.62f);
                Vec3 outerNorm = outNorm * tierAO;

                Vec3 p1 = {inst.Position.x - px * 0.55f, yBase + 0.08f * inst.Scale, inst.Position.z - pz * 0.55f};
                Vec3 p2 = {inst.Position.x + px * 0.55f, yBase + 0.08f * inst.Scale, inst.Position.z + pz * 0.55f};
                Vec3 tipCenter = inst.Position + Vec3(cosA * boughLen, (yBase - inst.Position.y) - 0.24f * inst.Scale, sinA * boughLen);
                Vec3 p3 = tipCenter + Vec3(px * 0.52f, 0.0f, pz * 0.52f);
                Vec3 p4 = tipCenter + Vec3(-px * 0.52f, 0.0f, -pz * 0.52f);
                outVerts.push_back({p1, innerNorm, inst.Color, {0.0f, 0.0f, 5.0f}});
                outVerts.push_back({p2, innerNorm, inst.Color, {1.0f, 0.0f, 5.0f}});
                outVerts.push_back({p3, outerNorm, inst.Color, {1.0f, 1.0f, 5.0f}});
                outVerts.push_back({p1, innerNorm, inst.Color, {0.0f, 0.0f, 5.0f}});
                outVerts.push_back({p3, outerNorm, inst.Color, {1.0f, 1.0f, 5.0f}});
                outVerts.push_back({p4, outerNorm, inst.Color, {0.0f, 1.0f, 5.0f}});

                float dropH = boughW * 0.42f;
                Vec3 sideNorm = Vec3(-sinA * 0.75f, 0.55f, cosA * 0.75f).Normalized() * (tierAO * 0.85f);
                Vec3 v1 = {inst.Position.x + cosA * 0.06f * inst.Scale, yBase + dropH * 0.45f, inst.Position.z + sinA * 0.06f * inst.Scale};
                Vec3 v2 = {inst.Position.x + cosA * 0.06f * inst.Scale, yBase - dropH * 0.55f, inst.Position.z + sinA * 0.06f * inst.Scale};
                Vec3 v3 = tipCenter + Vec3(0.0f, -dropH * 0.35f, 0.0f);
                Vec3 v4 = tipCenter + Vec3(0.0f,  dropH * 0.25f, 0.0f);
                addQuad(v1, v2, v3, v4, sideNorm, inst.Color, 5.0f);
            }
        }
    } else if (inst.Type == 5) {
        // 5: Towering Pacific-Northwest Douglas-Fir / Pine (Dark bark + 7 dense 3D drooping tiers + vertical needle curtains)
        float totalH = 6.8f * inst.Scale;
        float trunkClearH = 1.25f * inst.Scale;
        Vec3 barkColor = {0.14f, 0.095f, 0.068f};
        addCylinder(inst.Position, 0.21f * inst.Scale, 0.055f * inst.Scale, totalH * 0.88f, 6, barkColor);

        float tiers[7][3] = {
            {trunkClearH,                      2.15f * inst.Scale, 0.46f},
            {trunkClearH + 0.72f * inst.Scale, 1.96f * inst.Scale, 0.55f},
            {trunkClearH + 1.44f * inst.Scale, 1.72f * inst.Scale, 0.64f},
            {trunkClearH + 2.15f * inst.Scale, 1.46f * inst.Scale, 0.74f},
            {trunkClearH + 2.84f * inst.Scale, 1.18f * inst.Scale, 0.83f},
            {trunkClearH + 3.50f * inst.Scale, 0.88f * inst.Scale, 0.92f},
            {trunkClearH + 4.12f * inst.Scale, 0.56f * inst.Scale, 0.98f}
        };
        for (int t = 0; t < 7; ++t) {
            float yBase = inst.Position.y + tiers[t][0];
            float boughLen = tiers[t][1];
            float tierAO = tiers[t][2];
            float boughW = boughLen * 0.74f;
            int branchesInTier = (t < 4) ? 6 : 5;
            float stepAng = 6.2831853f / static_cast<float>(branchesInTier);
            for (int b = 0; b < branchesInTier; ++b) {
                float angle = inst.Rotation + b * stepAng + t * 0.47f;
                float cosA = std::cos(angle), sinA = std::sin(angle);
                float px = -sinA * (boughW * 0.5f);
                float pz = cosA * (boughW * 0.5f);

                Vec3 outNorm = Vec3(cosA * 0.70f, 0.71f, sinA * 0.70f).Normalized();
                Vec3 innerNorm = outNorm * (tierAO * 0.56f);
                Vec3 outerNorm = outNorm * tierAO;

                float droop = (0.34f - 0.03f * static_cast<float>(t)) * inst.Scale;
                Vec3 p1 = {inst.Position.x - px * 0.52f, yBase + 0.10f * inst.Scale, inst.Position.z - pz * 0.52f};
                Vec3 p2 = {inst.Position.x + px * 0.52f, yBase + 0.10f * inst.Scale, inst.Position.z + pz * 0.52f};
                Vec3 tipCenter = inst.Position + Vec3(cosA * boughLen, (yBase - inst.Position.y) - droop, sinA * boughLen);
                Vec3 p3 = tipCenter + Vec3(px * 0.54f, 0.0f, pz * 0.54f);
                Vec3 p4 = tipCenter + Vec3(-px * 0.54f, 0.0f, -pz * 0.54f);
                outVerts.push_back({p1, innerNorm, inst.Color, {0.0f, 0.0f, 5.0f}});
                outVerts.push_back({p2, innerNorm, inst.Color, {1.0f, 0.0f, 5.0f}});
                outVerts.push_back({p3, outerNorm, inst.Color, {1.0f, 1.0f, 5.0f}});
                outVerts.push_back({p1, innerNorm, inst.Color, {0.0f, 0.0f, 5.0f}});
                outVerts.push_back({p3, outerNorm, inst.Color, {1.0f, 1.0f, 5.0f}});
                outVerts.push_back({p4, outerNorm, inst.Color, {0.0f, 1.0f, 5.0f}});

                float curtainH = boughW * 0.44f;
                Vec3 sideNorm = Vec3(-sinA * 0.78f, 0.52f, cosA * 0.78f).Normalized() * (tierAO * 0.82f);
                Vec3 v1 = {inst.Position.x + cosA * 0.10f * inst.Scale, yBase + curtainH * 0.45f, inst.Position.z + sinA * 0.10f * inst.Scale};
                Vec3 v2 = {inst.Position.x + cosA * 0.10f * inst.Scale, yBase - curtainH * 0.55f, inst.Position.z + sinA * 0.10f * inst.Scale};
                Vec3 v3 = tipCenter + Vec3(0.0f, -curtainH * 0.32f, 0.0f);
                Vec3 v4 = tipCenter + Vec3(0.0f,  curtainH * 0.24f, 0.0f);
                addQuad(v1, v2, v3, v4, sideNorm, inst.Color, 5.0f);
            }
        }
        float spireY = inst.Position.y + totalH * 0.82f;
        float spireW = 0.68f * inst.Scale;
        for (int q = 0; q < 3; ++q) {
            float angle = inst.Rotation + q * 1.0471975f;
            float dx = std::cos(angle) * (spireW * 0.5f);
            float dz = std::sin(angle) * (spireW * 0.5f);
            Vec3 spireNorm = Vec3(-std::sin(angle) * 0.75f, 0.66f, std::cos(angle) * 0.75f).Normalized();
            Vec3 p1 = {inst.Position.x - dx, spireY, inst.Position.z - dz};
            Vec3 p2 = {inst.Position.x + dx, spireY, inst.Position.z + dz};
            Vec3 p3 = {inst.Position.x + dx * 0.25f, inst.Position.y + totalH, inst.Position.z + dz * 0.25f};
            Vec3 p4 = {inst.Position.x - dx * 0.25f, inst.Position.y + totalH, inst.Position.z - dz * 0.25f};
            addQuad(p1, p2, p3, p4, spireNorm, inst.Color, 5.0f);
        }
    } else {
        // 6: Broadleaf Oak / Shade Tree (6-sided round trunk + fork branches + 6 voluminous leaf canopy crowns)
        float totalH = 5.6f * inst.Scale;
        float trunkH = 2.1f * inst.Scale;
        Vec3 barkColor = {0.26f, 0.18f, 0.12f};
        addCylinder(inst.Position, 0.28f * inst.Scale, 0.16f * inst.Scale, trunkH, 6, barkColor);

        // 3 Upward Angled Fork Limbs extending into the canopy
        for (int f = 0; f < 3; ++f) {
            float angle = inst.Rotation + f * 2.0943951f;
            float cosA = std::cos(angle), sinA = std::sin(angle);
            Vec3 forkBase = inst.Position + Vec3(0.0f, trunkH, 0.0f);
            Vec3 forkTop = forkBase + Vec3(cosA * 0.75f * inst.Scale, 1.1f * inst.Scale, sinA * 0.75f * inst.Scale);
            for (int s = 0; s < 3; ++s) {
                float sa1 = (float)s / 3.0f * 6.2831853f;
                float sa2 = (float)(s + 1) / 3.0f * 6.2831853f;
                Vec3 b1 = forkBase + Vec3(std::cos(sa1) * 0.10f * inst.Scale, 0.0f, std::sin(sa1) * 0.10f * inst.Scale);
                Vec3 b2 = forkBase + Vec3(std::cos(sa2) * 0.10f * inst.Scale, 0.0f, std::sin(sa2) * 0.10f * inst.Scale);
                Vec3 t1 = forkTop + Vec3(std::cos(sa2) * 0.05f * inst.Scale, 0.0f, std::sin(sa2) * 0.05f * inst.Scale);
                Vec3 t2 = forkTop + Vec3(std::cos(sa1) * 0.05f * inst.Scale, 0.0f, std::sin(sa1) * 0.05f * inst.Scale);
                addQuad(b1, b2, t1, t2, {0.0f, 1.0f, 0.0f}, barkColor, 4.0f);
            }
        }

        // 6 Voluminous Intersecting Leaf Canopy Crowns
        Vec3 crownCenter = inst.Position + Vec3(0.0f, trunkH + 1.6f * inst.Scale, 0.0f);
        float crownR = 2.3f * inst.Scale;
        for (int c = 0; c < 4; ++c) {
            float angle = inst.Rotation + c * (3.14159f / 4.0f);
            float dx = std::cos(angle) * crownR;
            float dz = std::sin(angle) * crownR;
            Vec3 p1 = {crownCenter.x - dx, crownCenter.y - crownR * 0.65f, crownCenter.z - dz};
            Vec3 p2 = {crownCenter.x + dx, crownCenter.y - crownR * 0.65f, crownCenter.z + dz};
            Vec3 p3 = {crownCenter.x + dx, crownCenter.y + crownR * 0.85f, crownCenter.z + dz};
            Vec3 p4 = {crownCenter.x - dx, crownCenter.y + crownR * 0.85f, crownCenter.z - dz};
            addQuad(p1, p2, p3, p4, {0.0f, 1.0f, 0.0f}, inst.Color, 6.0f); // 6.0 = Broadleaf Canopy
        }
        for (int h = 0; h < 2; ++h) {
            float shelfY = crownCenter.y + (h == 0 ? -0.3f : 0.6f) * crownR;
            float shelfR = crownR * (h == 0 ? 0.92f : 0.75f);
            Vec3 p1 = {crownCenter.x - shelfR, shelfY, crownCenter.z - shelfR};
            Vec3 p2 = {crownCenter.x + shelfR, shelfY, crownCenter.z - shelfR};
            Vec3 p3 = {crownCenter.x + shelfR, shelfY, crownCenter.z + shelfR};
            Vec3 p4 = {crownCenter.x - shelfR, shelfY, crownCenter.z + shelfR};
            addQuad(p1, p2, p3, p4, {0.0f, 1.0f, 0.0f}, inst.Color, 6.0f);
        }
    }
}

void FoliageSystem::RebuildMesh() {
    m_Vertices.clear();
    for (const auto& inst : m_Instances) {
        AppendInstanceMesh(m_Vertices, inst);
    }
    m_VertexCount = static_cast<int>(m_Vertices.size());
    ++m_MeshVersion;

    if (glGenVertexArrays == nullptr) return;
    if (m_VAO == 0) {
        glGenVertexArrays(1, &m_VAO);
        glGenBuffers(1, &m_VBO);
    }
    glBindVertexArray(m_VAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
    if (!m_Vertices.empty()) {
        glBufferData(GL_ARRAY_BUFFER, m_Vertices.size() * sizeof(FoliageVertex), m_Vertices.data(), GL_DYNAMIC_DRAW);
    }

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(FoliageVertex), (void*)offsetof(FoliageVertex, Position));

    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(FoliageVertex), (void*)offsetof(FoliageVertex, Normal));

    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(FoliageVertex), (void*)offsetof(FoliageVertex, Color));

    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(FoliageVertex), (void*)offsetof(FoliageVertex, TexCoord));

    glBindVertexArray(0);
}

void FoliageSystem::PaintFoliageClump(const Vec3& center, float radius, int count, int type, float minScale, float maxScale, const Terrain* terrain) {
    static std::mt19937 rng(1337);
    std::uniform_real_distribution<float> rand01(0.0f, 1.0f);

    static const Vec3 flowerPalette[] = {
        {1.0f,  0.82f, 0.12f}, // Temple Marigold
        {0.95f, 0.22f, 0.18f}, // Scarlet Poppy
        {0.98f, 0.98f, 0.95f}, // White Star Lily
        {0.68f, 0.38f, 0.98f}, // Violet Bellflower
        {0.25f, 0.75f, 0.98f}  // Azure Forget-Me-Not
    };

    for (int i = 0; i < count; ++i) {
        float r = radius * std::sqrt(rand01(rng));
        float theta = rand01(rng) * 6.2831853f;
        float x = center.x + r * std::cos(theta);
        float z = center.z + r * std::sin(theta);
        float y = terrain ? terrain->GetHeightAt(x, z) : center.y;

        FoliageInstance inst;
        inst.Position = {x, y, z};
        inst.Scale = minScale + (maxScale - minScale) * rand01(rng);
        inst.Rotation = rand01(rng) * 6.2831853f;
        inst.Type = type;

        float gVar = 0.85f + rand01(rng) * 0.35f;
        if (type == 0) { // Grass
            inst.Color = {0.28f * gVar, 0.64f * gVar, 0.16f * gVar};
        } else if (type == 1) { // Fern
            inst.Color = {0.18f * gVar, 0.52f * gVar, 0.14f * gVar};
        } else if (type == 2) { // Flower
            int pIdx = static_cast<int>(rand01(rng) * 4.99f);
            inst.Color = flowerPalette[pIdx];
        } else if (type == 3) { // Moss
            inst.Color = {0.32f * gVar, 0.56f * gVar, 0.18f * gVar};
        } else if (type == 4) { // Sapling
            inst.Color = {0.15f * gVar, 0.42f * gVar, 0.12f * gVar};
        } else if (type == 5) { // Tall Forest Pine
            inst.Color = {0.11f * gVar, 0.38f * gVar, 0.13f * gVar};
        } else { // Broadleaf Oak
            inst.Color = {0.22f * gVar, 0.58f * gVar, 0.18f * gVar};
        }

        m_Instances.push_back(inst);
        AppendInstanceMesh(m_Vertices, inst);
    }

    m_VertexCount = static_cast<int>(m_Vertices.size());
    ++m_MeshVersion;
    if (glGenVertexArrays == nullptr) return;
    if (m_VAO == 0) {
        RebuildMesh();
    } else {
        glBindVertexArray(m_VAO);
        glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
        glBufferData(GL_ARRAY_BUFFER, m_Vertices.size() * sizeof(FoliageVertex), m_Vertices.data(), GL_DYNAMIC_DRAW);
        glBindVertexArray(0);
    }
}

void FoliageSystem::RemoveFoliageInRadius(const Vec3& center, float radius) {
    float r2 = radius * radius;
    size_t before = m_Instances.size();
    m_Instances.erase(
        std::remove_if(m_Instances.begin(), m_Instances.end(), [&](const FoliageInstance& inst) {
            float dx = inst.Position.x - center.x;
            float dz = inst.Position.z - center.z;
            return (dx * dx + dz * dz) <= r2;
        }),
        m_Instances.end()
    );
    if (m_Instances.size() != before) {
        RebuildMesh();
    }
}

void FoliageSystem::ClearAllFoliage() {
    m_Instances.clear();
    RebuildMesh();
}

void FoliageSystem::QuickScatterMeadow(float areaSize, int count, const Terrain* terrain) {
    static std::mt19937 rng(42);
    std::uniform_real_distribution<float> randCoord(-areaSize * 0.5f, areaSize * 0.5f);
    std::uniform_real_distribution<float> rand01(0.0f, 1.0f);

    for (int i = 0; i < count; ++i) {
        float x = randCoord(rng);
        float z = randCoord(rng);
        float y = terrain ? terrain->GetHeightAt(x, z) : 0.0f;

        float roll = rand01(rng);
        int type = 0;
        if (roll < 0.70f) type = 0;      // 70% grass
        else if (roll < 0.85f) type = 2; // 15% flowers
        else if (roll < 0.93f) type = 1; // 8% ferns
        else if (roll < 0.97f) type = 3; // 4% moss
        else type = 4;                   // 3% pine saplings

        PaintFoliageClump({x, y, z}, 0.5f, 1, type, 0.75f, 1.4f, terrain);
    }
}

bool FoliageSystem::SaveFoliage(const std::string& path) const {
    std::ofstream f(path);
    if (!f.is_open()) return false;
    f << "HELA_FOLIAGE_V1 " << m_Instances.size() << "\n";
    for (const auto& inst : m_Instances) {
        f << inst.Position.x << " " << inst.Position.y << " " << inst.Position.z << " "
          << inst.Scale << " " << inst.Rotation << " " << inst.Type << " "
          << inst.Color.x << " " << inst.Color.y << " " << inst.Color.z << "\n";
    }
    return true;
}

bool FoliageSystem::LoadFoliage(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) return false;
    std::string header;
    size_t count = 0;
    if (!(f >> header >> count) || header != "HELA_FOLIAGE_V1") return false;
    m_Instances.clear();
    m_Instances.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        FoliageInstance inst;
        if (!(f >> inst.Position.x >> inst.Position.y >> inst.Position.z
                >> inst.Scale >> inst.Rotation >> inst.Type
                >> inst.Color.x >> inst.Color.y >> inst.Color.z)) break;
        m_Instances.push_back(inst);
    }
    RebuildMesh();
    return true;
}

FoliageSystem::~FoliageSystem() {
    if (glfwGetCurrentContext() == nullptr) return;
    if (m_VAO && glDeleteVertexArrays) glDeleteVertexArrays(1, &m_VAO);
    if (m_VBO && glDeleteBuffers) glDeleteBuffers(1, &m_VBO);
    if (m_ShaderProgram && glDeleteProgram) glDeleteProgram(m_ShaderProgram);
    if (m_ShadowShaderProgram && glDeleteProgram) glDeleteProgram(m_ShadowShaderProgram);
}

} // namespace Hela
