#include "Foliage.h"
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

uniform vec3 uPlayerPos;
uniform float uTime;
uniform float uWindStrength;

out vec3 FragPos;
out vec3 Normal;
out vec3 Color;
out vec3 TexCoord;
out vec4 FragPosLightSpace;

void main() {
    float type = aTexCoord.z;
    float stiffness = pow(aTexCoord.y, 1.6); // 0.0 at root/anchor, 1.0 at blade/leaf tip
    vec3 windOffset = vec3(0.0);

    if (type < 0.5) {
        // -------------------------------------------------------------
        // 0: GRASS BLADES (Multi-harmonic wind waves + player interaction)
        // -------------------------------------------------------------
        vec3 windDir = normalize(vec3(0.85, 0.05, 0.52));
        float wave1 = sin(uTime * 2.2 + aPos.x * 0.42 + aPos.z * 0.38);
        float wave2 = sin(uTime * 4.6 + aPos.x * 1.65 + aPos.z * 1.85) * 0.35;
        float wave3 = sin(uTime * 7.8 + aPos.x * 3.80 + aPos.z * 4.10) * 0.15;
        float gust = (wave1 + wave2 + wave3) * uWindStrength * 0.26 * stiffness;
        windOffset = windDir * gust + aNormal * (stiffness * 0.12);

        // Interactive Player Bending (Grass bends smoothly away from camera/player)
        vec2 toPlayer = aPos.xz - uPlayerPos.xz;
        float distToPlayer = length(toPlayer);
        float pushRadius = 1.35;
        if (distToPlayer < pushRadius && distToPlayer > 0.001) {
            float pushFactor = (1.0 - distToPlayer / pushRadius) * stiffness * 0.65;
            windOffset.xz += normalize(toPlayer) * pushFactor;
            windOffset.y -= pushFactor * 0.35;
        }
    } else if (type < 1.5) {
        // -------------------------------------------------------------
        // 1: CLIMBING IVY LEAVES (High-frequency organic flutter on stone)
        // -------------------------------------------------------------
        float leafFlutter = sin(uTime * 3.8 + dot(aPos, vec3(5.2, 8.4, 6.1))) * 0.038 * uWindStrength * stiffness;
        float vineSway = sin(uTime * 1.6 + aPos.y * 1.2) * 0.016 * uWindStrength * stiffness;
        windOffset = aNormal * leafFlutter + vec3(vineSway, -abs(leafFlutter) * 0.25, vineSway * 0.35);
    } else if (type < 2.5) {
        // -------------------------------------------------------------
        // 2: WILDFLOWER BLOSSOMS (Gentle nodding in the wind)
        // -------------------------------------------------------------
        vec3 windDir = normalize(vec3(0.85, 0.05, 0.52));
        float wave = sin(uTime * 2.4 + aPos.x * 0.8 + aPos.z * 0.8) * 0.10 * uWindStrength * stiffness;
        windOffset = windDir * wave;
    } else {
        // -------------------------------------------------------------
        // 3: VELVET MOSS PATCHES (Static, clinging to damp stone crevices)
        // -------------------------------------------------------------
        windOffset = vec3(0.0);
    }

    vec3 animatedPos = aPos + windOffset;

    // High-performance distance clipping: discard distant foliage beyond 180m directly in vertex shader
    float distToCam = length(animatedPos.xz - uPlayerPos.xz);
    if (distToCam > 180.0) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0); // Outside NDC clip volume -> hardware clipper discards!
        return;
    }

    FragPos = animatedPos;
    Normal = aNormal;
    Color = aColor;
    TexCoord = aTexCoord;
    FragPosLightSpace = uLightSpaceMatrix * vec4(animatedPos, 1.0);

    gl_Position = uProjection * uView * vec4(animatedPos, 1.0);
}
)";

static const char* s_FoliageFragmentShader = R"(
#version 330 core
in vec3 FragPos;
in vec3 Normal;
in vec3 Color;
in vec3 TexCoord;
in vec4 FragPosLightSpace;

layout (location = 0) out vec4 FragColor;
layout (location = 1) out vec4 FragNormal;

uniform vec3 uLightDir;
uniform vec3 uLightColor;
uniform vec3 uAmbientColor;
uniform vec3 uViewPos;
uniform sampler2D uShadowMap;

float CalculateFoliageShadow(vec4 fragPosLightSpace) {
    vec3 projCoords = fragPosLightSpace.xyz / fragPosLightSpace.w * 0.5 + 0.5;
    if (projCoords.z > 1.0) return 0.0;

    float shadow = 0.0;
    vec2 texelSize = 1.0 / textureSize(uShadowMap, 0);
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float pcfDepth = texture(uShadowMap, projCoords.xy + vec2(x, y) * texelSize).r;
            shadow += (projCoords.z - 0.0035 > pcfDepth) ? 1.0 : 0.0;
        }
    }
    return shadow / 9.0;
}

void main() {
    float type = TexCoord.z;
    vec3 baseColor = Color;
    float edgeAlpha = 1.0;
    float distToCam = length(uViewPos - FragPos);
    if (distToCam > 180.0) discard;

    if (type < 0.5) {
        // -------------------------------------------------------------
        // 0: GRASS BLADE SILHOUETTE & GRADIENT (Sub-pixel Anti-Aliased)
        // -------------------------------------------------------------
        float bladeHalfWidth = 0.48 * (1.0 - TexCoord.y * 0.88);
        float distFromCenter = abs(TexCoord.x - 0.5);
        float edgeDelta = distFromCenter - bladeHalfWidth;
        if (edgeDelta > 0.035) discard;
        edgeAlpha = 1.0 - smoothstep(0.0, 0.035, edgeDelta);

        float contactAO = clamp(TexCoord.y * 1.5 + 0.18, 0.18, 1.0);
        vec3 rootColor = Color * vec3(0.32, 0.50, 0.22);
        vec3 tipColor  = Color * vec3(1.25, 1.35, 0.90);
        baseColor = mix(rootColor, tipColor, TexCoord.y) * contactAO;
    } else if (type < 1.5) {
        // -------------------------------------------------------------
        // 1: CLIMBING IVY LEAF (3-Lobed Hedera Helix leaf silhouette & venation)
        // -------------------------------------------------------------
        vec2 p = (TexCoord.xy - vec2(0.5, 0.42)) * 2.0;
        float r = length(p);
        float theta = atan(p.y, p.x);

        // 3-lobed classic English Ivy leaf polar equation
        float lobe = 0.78 + 0.28 * sin(theta * 3.0 + 1.57) - 0.18 * cos(theta * 6.0) - 0.35 * p.y;
        float edgeDelta = r - lobe;
        if (edgeDelta > 0.04 || p.y < -0.85) discard;
        edgeAlpha = 1.0 - smoothstep(0.0, 0.04, edgeDelta);

        // Leaf venation (central rib and lateral veins)
        float centerVein = 1.0 - smoothstep(0.0, 0.06, abs(p.x));
        float sideVeins = 1.0 - smoothstep(0.0, 0.05, abs(abs(p.x) - p.y * 0.65));
        float veins = clamp(centerVein * 0.35 + sideVeins * 0.22, 0.0, 0.5);

        // Rich English Ivy color gradient (Dark forest green center to spring-green margins)
        vec3 leafCenter = Color * vec3(0.70, 0.85, 0.60);
        vec3 leafMargin = Color * vec3(1.15, 1.25, 0.85);
        vec3 veinColor  = vec3(0.85, 0.95, 0.60);

        baseColor = mix(leafCenter, leafMargin, smoothstep(0.3, 0.8, r));
        baseColor = mix(baseColor, veinColor, veins);

        // Contact shadow against stone wall/column
        baseColor *= clamp(TexCoord.y * 0.4 + 0.65, 0.65, 1.0);
    } else if (type < 2.5) {
        // -------------------------------------------------------------
        // 2: WILDFLOWER BLOSSOM (5-Petal Star with golden center)
        // -------------------------------------------------------------
        vec2 p = (TexCoord.xy - vec2(0.5, 0.5)) * 2.0;
        float r = length(p);
        float theta = atan(p.y, p.x);

        float petalR = 0.72 + 0.26 * sin(theta * 5.0);
        if (r > petalR) discard;

        if (r < 0.28) {
            baseColor = vec3(1.0, 0.82, 0.12); // Golden pollen center
        } else {
            baseColor = Color * mix(vec3(0.85), vec3(1.2), TexCoord.y);
        }
    } else if (type < 3.5) {
        // -------------------------------------------------------------
        // 3: VELVET MOSS PATCH
        // -------------------------------------------------------------
        vec2 p = (TexCoord.xy - vec2(0.5, 0.5)) * 2.0;
        float r = length(p);
        float noise = sin(p.x * 12.0) * cos(p.y * 12.0) * 0.15;
        if (r + noise > 0.90) discard;

        baseColor = Color * vec3(0.75, 1.15, 0.65);
    } else if (type < 4.5) {
        // -------------------------------------------------------------
        // 4: TREE BARK (3D Solid Cylindrical Trunk & Heavy Limbs)
        // -------------------------------------------------------------
        // Vertical fibrous wood grain with contact ambient occlusion at tree root
        float grain = sin(TexCoord.x * 32.0) * cos(TexCoord.y * 64.0) * 0.12;
        vec3 darkBark = vec3(0.20, 0.14, 0.09);
        vec3 lightBark = vec3(0.38, 0.28, 0.19);
        float ao = clamp(TexCoord.y * 2.5 + 0.35, 0.35, 1.0);
        baseColor = mix(darkBark, lightBark, 0.5 + grain) * ao;
    } else if (type < 5.5) {
        // -------------------------------------------------------------
        // 5: CONIFER & PINE NEEDLE BOUGHS (Dense Pine Foliage Sprays - Sub-pixel Smoothed)
        // -------------------------------------------------------------
        float uDist = abs(TexCoord.x - 0.5);
        float branchWidth = 0.46 * (1.0 - TexCoord.y * 0.55);
        float needleFringe = sin(TexCoord.y * 24.0 + uDist * 14.0) * 0.06;
        float edgeDelta = uDist - (branchWidth + needleFringe);
        if (edgeDelta > 0.04) discard;
        edgeAlpha = 1.0 - smoothstep(0.0, 0.04, edgeDelta);

        vec3 deepPine   = Color * vec3(0.48, 0.78, 0.42);
        vec3 brightPine = Color * vec3(1.15, 1.35, 0.88);
        baseColor = mix(deepPine, brightPine, TexCoord.y * 0.8 + uDist * 0.4);
    } else {
        // -------------------------------------------------------------
        // 6: LUSH BROADLEAF CANOPY CLUSTERS (Oak / Beech Deciduous - Sub-pixel Smoothed)
        // -------------------------------------------------------------
        vec2 p = (TexCoord.xy - vec2(0.5, 0.5)) * 2.0;
        float r = length(p);
        float theta = atan(p.y, p.x);
        float leafCluster = 0.82 + 0.14 * sin(theta * 6.0) - 0.08 * cos(theta * 12.0);
        float edgeDelta = r - leafCluster;
        if (edgeDelta > 0.04) discard;
        edgeAlpha = 1.0 - smoothstep(0.0, 0.04, edgeDelta);

        vec3 innerLeaf = Color * vec3(0.60, 0.82, 0.45);
        vec3 outerLeaf = Color * vec3(1.22, 1.38, 0.80);
        baseColor = mix(innerLeaf, outerLeaf, smoothstep(0.25, 0.85, r));
    }

    vec3 N = normalize(Normal);
    vec3 L = normalize(uLightDir);
    vec3 V = normalize(uViewPos - FragPos);

    // Two-sided thin foliage lighting with back-scattering
    float NdotL = max(dot(N, L), dot(-N, L)) * 0.88 + 0.12;

    // Subsurface Scattering (Backlight Translucency through leaf chlorophyll)
    float backLight = pow(max(dot(-L, V), 0.0), 3.0) * 0.65;
    vec3 subsurfaceColor = vec3(0.60, 0.92, 0.25) * uLightColor * backLight;

    // Dynamic Shadow LOD: skip expensive 9-tap PCF for distant foliage beyond 45m!
    float shadow = 0.0;
    if (distToCam < 45.0) {
        shadow = CalculateFoliageShadow(FragPosLightSpace);
        shadow *= 1.0 - smoothstep(32.0, 45.0, distToCam);
    }

    vec3 direct = baseColor * uLightColor * NdotL * (1.0 - shadow);
    vec3 ambient = uAmbientColor * baseColor * 1.40;

    vec3 finalColor = ambient + direct + subsurfaceColor * (1.0 - shadow * 0.80);

    FragColor = vec4(finalColor, edgeAlpha);
    FragNormal = vec4(N * 0.5 + 0.5, 1.0);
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

    m_VertexCount = static_cast<int>(vertices.size());

    glGenVertexArrays(1, &m_VAO);
    glGenBuffers(1, &m_VBO);

    glBindVertexArray(m_VAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(FoliageVertex), vertices.data(), GL_STATIC_DRAW);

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
    m_LocLightDir = glGetUniformLocation(m_ShaderProgram, "uLightDir");
    m_LocLightColor = glGetUniformLocation(m_ShaderProgram, "uLightColor");
    m_LocAmbientColor = glGetUniformLocation(m_ShaderProgram, "uAmbientColor");
    m_LocViewPos = glGetUniformLocation(m_ShaderProgram, "uViewPos");
    m_LocPlayerPos = glGetUniformLocation(m_ShaderProgram, "uPlayerPos");
    m_LocTime = glGetUniformLocation(m_ShaderProgram, "uTime");
    m_LocWindStrength = glGetUniformLocation(m_ShaderProgram, "uWindStrength");
    m_LocShadowMap = glGetUniformLocation(m_ShaderProgram, "uShadowMap");

    RebuildMesh();

    std::cout << "[HELA OK] Interactive Next-Gen Procedural Foliage System Initialized!" << std::endl;
    return true;
}

void FoliageSystem::Update(float deltaTime) {
    m_WindTimer += deltaTime;
}

void FoliageSystem::Render(const Camera3D& camera, const Mat4& view, const Mat4& projection,
                           const Mat4& lightSpaceMatrix, unsigned int shadowMap,
                           const Vec3& lightDir, const Vec3& lightColor, const Vec3& ambientColor) {
    if (m_VertexCount == 0) return;

    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glUseProgram(m_ShaderProgram);
    glUniformMatrix4fv(m_LocView, 1, GL_FALSE, view.Data());
    glUniformMatrix4fv(m_LocProjection, 1, GL_FALSE, projection.Data());
    glUniformMatrix4fv(m_LocLightSpaceMatrix, 1, GL_FALSE, lightSpaceMatrix.Data());
    glUniform3f(m_LocLightDir, lightDir.x, lightDir.y, lightDir.z);
    glUniform3f(m_LocLightColor, lightColor.x, lightColor.y, lightColor.z);
    glUniform3f(m_LocAmbientColor, ambientColor.x, ambientColor.y, ambientColor.z);

    Vec3 camPos = camera.GetPosition();
    glUniform3f(m_LocViewPos, camPos.x, camPos.y, camPos.z);
    glUniform3f(m_LocPlayerPos, camPos.x, camPos.y, camPos.z);
    glUniform1f(m_LocTime, m_WindTimer);
    glUniform1f(m_LocWindStrength, 1.25f);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, shadowMap);
    glUniform1i(m_LocShadowMap, 0);

    glBindVertexArray(m_VAO);
    glDrawArrays(GL_TRIANGLES, 0, m_VertexCount);
    glBindVertexArray(0);

    glDisable(GL_BLEND);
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
        // 4: Pine Sapling / Young Conifer (Solid 4-sided round trunk + 3 radiating needle tiers)
        float totalH = 2.4f * inst.Scale;
        float trunkH = 0.50f * inst.Scale;
        Vec3 barkColor = {0.28f, 0.18f, 0.12f};
        addCylinder(inst.Position, 0.10f * inst.Scale, 0.04f * inst.Scale, totalH * 0.90f, 4, barkColor);

        // 3 Tiers of Radiating Pine Needle Boughs
        float tiers[3][2] = {
            {0.50f * inst.Scale, 0.95f * inst.Scale},
            {1.10f * inst.Scale, 0.72f * inst.Scale},
            {1.65f * inst.Scale, 0.48f * inst.Scale}
        };
        for (int t = 0; t < 3; ++t) {
            float yBase = inst.Position.y + trunkH + tiers[t][0];
            float boughLen = tiers[t][1];
            float boughW = boughLen * 0.55f;
            for (int b = 0; b < 4; ++b) {
                float angle = inst.Rotation + b * 1.5707963f + t * 0.42f;
                float cosA = std::cos(angle), sinA = std::sin(angle);
                float px = -sinA * (boughW * 0.5f);
                float pz = cosA * (boughW * 0.5f);

                Vec3 p1 = {inst.Position.x - px, yBase, inst.Position.z - pz};
                Vec3 p2 = {inst.Position.x + px, yBase, inst.Position.z + pz};
                Vec3 tipCenter = inst.Position + Vec3(cosA * boughLen, yBase - inst.Position.y - 0.18f * inst.Scale, sinA * boughLen);
                Vec3 p3 = tipCenter + Vec3(px * 0.4f, 0.0f, pz * 0.4f);
                Vec3 p4 = tipCenter + Vec3(-px * 0.4f, 0.0f, -pz * 0.4f);
                addQuad(p1, p2, p3, p4, {0.0f, 1.0f, 0.0f}, inst.Color, 5.0f); // 5.0 = Pine Needle Spray
            }
        }
    } else if (inst.Type == 5) {
        // 5: Tall Forest Pine Tree (6-sided round solid trunk + 5 lush evergreen conifer bough tiers)
        float totalH = 6.2f * inst.Scale;
        float trunkH = 1.6f * inst.Scale;
        Vec3 barkColor = {0.24f, 0.16f, 0.10f};
        addCylinder(inst.Position, 0.24f * inst.Scale, 0.08f * inst.Scale, totalH * 0.95f, 6, barkColor);

        // 5 Dense Bough Tiers from lower crown to spire top
        float tiers[5][2] = {
            {trunkH,                         1.95f * inst.Scale},
            {trunkH + 0.95f * inst.Scale,    1.65f * inst.Scale},
            {trunkH + 1.85f * inst.Scale,    1.35f * inst.Scale},
            {trunkH + 2.70f * inst.Scale,    1.05f * inst.Scale},
            {trunkH + 3.50f * inst.Scale,    0.65f * inst.Scale}
        };
        for (int t = 0; t < 5; ++t) {
            float yBase = inst.Position.y + tiers[t][0];
            float boughLen = tiers[t][1];
            float boughW = boughLen * 0.58f;
            for (int b = 0; b < 6; ++b) {
                float angle = inst.Rotation + b * 1.0471975f + t * 0.35f;
                float cosA = std::cos(angle), sinA = std::sin(angle);
                float px = -sinA * (boughW * 0.5f);
                float pz = cosA * (boughW * 0.5f);

                Vec3 p1 = {inst.Position.x - px, yBase, inst.Position.z - pz};
                Vec3 p2 = {inst.Position.x + px, yBase, inst.Position.z + pz};
                Vec3 tipCenter = inst.Position + Vec3(cosA * boughLen, yBase - inst.Position.y - 0.25f * inst.Scale, sinA * boughLen);
                Vec3 p3 = tipCenter + Vec3(px * 0.45f, 0.0f, pz * 0.45f);
                Vec3 p4 = tipCenter + Vec3(-px * 0.45f, 0.0f, -pz * 0.45f);
                addQuad(p1, p2, p3, p4, {0.0f, 1.0f, 0.0f}, inst.Color, 5.0f); // 5.0 = Pine Needle Spray
            }
        }
        // Spire terminal crown
        float spireY = inst.Position.y + totalH * 0.88f;
        float spireW = 0.55f * inst.Scale;
        for (int q = 0; q < 3; ++q) {
            float angle = inst.Rotation + q * 1.0471975f;
            float dx = std::cos(angle) * (spireW * 0.5f);
            float dz = std::sin(angle) * (spireW * 0.5f);
            Vec3 p1 = {inst.Position.x - dx, spireY, inst.Position.z - dz};
            Vec3 p2 = {inst.Position.x + dx, spireY, inst.Position.z + dz};
            Vec3 p3 = {inst.Position.x + dx * 0.5f, inst.Position.y + totalH, inst.Position.z + dz * 0.5f};
            Vec3 p4 = {inst.Position.x - dx * 0.5f, inst.Position.y + totalH, inst.Position.z - dz * 0.5f};
            addQuad(p1, p2, p3, p4, {-std::sin(angle), 0.0f, std::cos(angle)}, inst.Color, 5.0f);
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
    if (m_VAO) glDeleteVertexArrays(1, &m_VAO);
    if (m_VBO) glDeleteBuffers(1, &m_VBO);
    if (m_ShaderProgram) glDeleteProgram(m_ShaderProgram);
}

} // namespace Hela
