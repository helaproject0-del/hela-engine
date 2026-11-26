#include "PostProcessing.h"
#include <glad/glad.h>
#include <iostream>
#include <cmath>
#include <algorithm>
#include <random>
#include <string>

namespace Hela {

static const char* s_FullscreenVS = R"(
#version 330 core
out vec2 TexCoords;

void main() {
    float x = -1.0 + float((gl_VertexID & 1) << 2);
    float y = -1.0 + float((gl_VertexID & 2) << 1);
    TexCoords = vec2(x * 0.5 + 0.5, y * 0.5 + 0.5);
    gl_Position = vec4(x, y, 0.0, 1.0);
}
)";

static const char* s_DownsampleFS = R"(
#version 330 core
in vec2 TexCoords;
out vec3 FragColor;

uniform sampler2D u_SrcTexture;
uniform vec2 u_SrcResolution;
uniform int u_MipLevel;
uniform float u_Threshold;
uniform float u_SoftKnee;

vec3 Prefilter(vec3 color) {
    float brightness = max(color.r, max(color.g, color.b));
    float knee = u_Threshold * u_SoftKnee;
    float soft = brightness - u_Threshold + knee;
    soft = clamp(soft, 0.0, 2.0 * knee);
    soft = (soft * soft) / (4.0 * knee + 0.00001);
    float contribution = max(soft, brightness - u_Threshold);
    contribution /= max(brightness, 0.00001);
    return color * max(contribution, 0.0);
}

void main() {
    vec2 texelSize = 1.0 / u_SrcResolution;
    float x = texelSize.x;
    float y = texelSize.y;

    // 13-tap tent filter sampling pattern (Call of Duty / Jorge Jimenez)
    vec3 a = texture(u_SrcTexture, vec2(TexCoords.x - 2.0 * x, TexCoords.y + 2.0 * y)).rgb;
    vec3 b = texture(u_SrcTexture, vec2(TexCoords.x,           TexCoords.y + 2.0 * y)).rgb;
    vec3 c = texture(u_SrcTexture, vec2(TexCoords.x + 2.0 * x, TexCoords.y + 2.0 * y)).rgb;

    vec3 d = texture(u_SrcTexture, vec2(TexCoords.x - x,       TexCoords.y + y)).rgb;
    vec3 e = texture(u_SrcTexture, vec2(TexCoords.x + x,       TexCoords.y + y)).rgb;

    vec3 f = texture(u_SrcTexture, vec2(TexCoords.x - 2.0 * x, TexCoords.y)).rgb;
    vec3 g = texture(u_SrcTexture, vec2(TexCoords.x,           TexCoords.y)).rgb;
    vec3 h = texture(u_SrcTexture, vec2(TexCoords.x + 2.0 * x, TexCoords.y)).rgb;

    vec3 i = texture(u_SrcTexture, vec2(TexCoords.x - x,       TexCoords.y - y)).rgb;
    vec3 j = texture(u_SrcTexture, vec2(TexCoords.x + x,       TexCoords.y - y)).rgb;

    vec3 k = texture(u_SrcTexture, vec2(TexCoords.x - 2.0 * x, TexCoords.y - 2.0 * y)).rgb;
    vec3 l = texture(u_SrcTexture, vec2(TexCoords.x,           TexCoords.y - 2.0 * y)).rgb;
    vec3 m = texture(u_SrcTexture, vec2(TexCoords.x + 2.0 * x, TexCoords.y - 2.0 * y)).rgb;

    // Prefilter threshold on first downsample step (Mip 0)
    if (u_MipLevel == 0) {
        a = Prefilter(a); b = Prefilter(b); c = Prefilter(c);
        d = Prefilter(d); e = Prefilter(e);
        f = Prefilter(f); g = Prefilter(g); h = Prefilter(h);
        i = Prefilter(i); j = Prefilter(j);
        k = Prefilter(k); l = Prefilter(l); m = Prefilter(m);
    }

    vec3 downsampled = e * 0.125 +
                       (a + c + k + m) * 0.03125 +
                       (b + f + h + l) * 0.0625 +
                       (d + e + i + j) * 0.125;

    downsampled = clamp(downsampled, vec3(0.0), vec3(65000.0));
    FragColor = downsampled;
}
)";

static const char* s_UpsampleFS = R"(
#version 330 core
in vec2 TexCoords;
out vec3 FragColor;

uniform sampler2D u_SrcTexture;
uniform float u_FilterRadius;

void main() {
    float x = u_FilterRadius;
    float y = u_FilterRadius;

    // 9-tap 3x3 tent filter
    vec3 a = texture(u_SrcTexture, vec2(TexCoords.x - x, TexCoords.y + y)).rgb;
    vec3 b = texture(u_SrcTexture, vec2(TexCoords.x,     TexCoords.y + y)).rgb;
    vec3 c = texture(u_SrcTexture, vec2(TexCoords.x + x, TexCoords.y + y)).rgb;

    vec3 d = texture(u_SrcTexture, vec2(TexCoords.x - x, TexCoords.y)).rgb;
    vec3 e = texture(u_SrcTexture, vec2(TexCoords.x,     TexCoords.y)).rgb;
    vec3 f = texture(u_SrcTexture, vec2(TexCoords.x + x, TexCoords.y)).rgb;

    vec3 g = texture(u_SrcTexture, vec2(TexCoords.x - x, TexCoords.y - y)).rgb;
    vec3 h = texture(u_SrcTexture, vec2(TexCoords.x,     TexCoords.y - y)).rgb;
    vec3 i = texture(u_SrcTexture, vec2(TexCoords.x + x, TexCoords.y - y)).rgb;

    vec3 upsampled = e * 4.0;
    upsampled += (b + d + f + h) * 2.0;
    upsampled += (a + c + g + i);
    upsampled *= (1.0 / 16.0);

    FragColor = clamp(upsampled, vec3(0.0), vec3(65000.0));
}
)";

static const char* s_SSAOFS = R"(
#version 330 core
in vec2 TexCoords;
out vec2 FragColor; // R = Dual-Scale GTAO, G = Screen-Space Sun Contact Shadow Visibility (1=lit, 0=shadowed)

uniform sampler2D u_DepthTexture;
uniform sampler2D u_NormalTexture;
uniform sampler2D u_NoiseTexture;

uniform vec3 u_Samples[32];
uniform mat4 u_Projection;
uniform mat4 u_InvProjection;
uniform mat4 u_View;
uniform vec2 u_NoiseScale;

uniform float u_Radius;
uniform float u_Bias;
uniform float u_Intensity;
uniform vec3  u_SunViewDir;
uniform float u_ContactStrength;

vec3 ReconstructViewPos(vec2 uv, float depth) {
    vec4 clip = vec4(uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    vec4 viewPos = u_InvProjection * clip;
    return viewPos.xyz / max(viewPos.w, 0.00001);
}

void main() {
    float depth = texture(u_DepthTexture, TexCoords).r;
    if (depth >= 0.9999) {
        FragColor = vec2(1.0, 1.0);
        return;
    }

    vec3 fragPos = ReconstructViewPos(TexCoords, depth);
    float viewDist = -fragPos.z;
    vec3 worldNormal = texture(u_NormalTexture, TexCoords).rgb * 2.0 - 1.0;
    float wnLen = length(worldNormal);
    vec3 normal = (wnLen > 0.001) ? normalize(mat3(u_View) * (worldNormal / wnLen)) : vec3(0.0, 0.0, 1.0);

    vec3 randomVec = texture(u_NoiseTexture, TexCoords * u_NoiseScale).xyz;
    vec3 orthoRand = randomVec - normal * dot(randomVec, normal);
    vec3 tangent = (length(orthoRand) > 0.001) ? normalize(orthoRand) : normalize(cross(normal, abs(normal.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0)));
    vec3 bitangent = cross(normal, tangent);
    mat3 TBN = mat3(tangent, bitangent, normal);

    // 1. 3-Tier Multi-Scale UE5 GTAO (Micro Contact + Medium Prop + Wide Architectural Room/Chassis Occlusion):
    //    Samples  0..9  (10) = tight micro-contact grounding (rocks, tires, crates, ferns, feet)
    //    Samples 10..21 (12) = medium prop/ledge crevices (barriers, furniture, doorways)
    //    Samples 22..31 (10) = wide architectural room corners, overhangs, ceilings & under-car chassis!
    float microOcc = 0.0, microWeight = 0.0;
    float macroOcc = 0.0, macroWeight = 0.0;
    float archOcc  = 0.0, archWeight  = 0.0;
    float microRadius = u_Radius * 0.24;
    float archRadius  = clamp(u_Radius * 2.85, 1.15, 2.40);

    for (int i = 0; i < 32; ++i) {
        vec3 sampleDir = TBN * u_Samples[i];
        float cosWeight = clamp(dot(normal, normalize(sampleDir)), 0.15, 1.0);
        int tier = (i < 10) ? 0 : ((i < 22) ? 1 : 2);
        float curRadius = (tier == 0) ? microRadius : ((tier == 1) ? u_Radius : archRadius);
        float curBias   = (tier == 0) ? (u_Bias * 0.45) : ((tier == 1) ? u_Bias : (u_Bias * 2.2));
        vec3 samplePos  = fragPos + sampleDir * curRadius;

        vec4 offset = u_Projection * vec4(samplePos, 1.0);
        if (offset.w <= 0.0001) continue;
        offset.xyz /= offset.w;
        offset.xyz = offset.xyz * 0.5 + 0.5;
        if (offset.x < 0.002 || offset.x > 0.998 || offset.y < 0.002 || offset.y > 0.998) continue;

        float sampleDepth = texture(u_DepthTexture, offset.xy).r;
        if (sampleDepth >= 0.9999) continue;
        vec3 sampleGeomPos = ReconstructViewPos(offset.xy, sampleDepth);

        float zDist = abs(fragPos.z - sampleGeomPos.z);
        float rangeCheck = smoothstep(0.0, 1.0, (curRadius * 1.25) / (zDist + 0.0001));
        float occ = (sampleGeomPos.z >= samplePos.z + curBias ? 1.0 : 0.0) * rangeCheck;
        if (tier == 0) {
            microOcc += occ * cosWeight;
            microWeight += cosWeight;
        } else if (tier == 1) {
            macroOcc += occ * cosWeight;
            macroWeight += cosWeight;
        } else {
            archOcc += occ * cosWeight;
            archWeight += cosWeight;
        }
    }

    float aoMicro = 1.0 - (microOcc / max(microWeight, 0.001)) * (u_Intensity * 1.15);
    float aoMacro = 1.0 - (macroOcc / max(macroWeight, 0.001)) * u_Intensity;
    float aoArch  = 1.0 - (archOcc  / max(archWeight,  0.001)) * (u_Intensity * 0.88);
    float combinedAO = min(aoMicro, aoMacro * 0.65 + aoMicro * 0.35) * mix(1.0, clamp(aoArch, 0.35, 1.0), 0.62);
    float ao = clamp(combinedAO, 0.0, 1.0);

    // 2. Real-Time 12-Step Screen-Space Sun Contact Shadows (TLOU / UE5 Depth Raymarch)
    //    Casts millimeter-crisp shadows where objects meet dirt, stone, grass & ledges!
    float contactVis = 1.0;
    if (u_ContactStrength > 0.01 && viewDist < 34.0) {
        vec3 sunDirV = normalize(u_SunViewDir);
        float ndlV = dot(normal, sunDirV);
        if (ndlV > 0.02) {
            float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
            // Adaptive ray length grows slightly with distance so pixels march across 15..55cm
            float rayLength = clamp(0.18 + viewDist * 0.022, 0.18, 0.65);
            const int CS_STEPS = 12;
            float stepLen = rayLength / float(CS_STEPS);
            float thickness = clamp(0.055 + viewDist * 0.008, 0.055, 0.22);
            float shadowHit = 0.0;

            vec3 rayStart = fragPos + normal * (0.008 + viewDist * 0.0012);
            for (int s = 1; s <= CS_STEPS; ++s) {
                float t = (float(s) - 0.5 + ign * 0.65) * stepLen;
                vec3 marchPos = rayStart + sunDirV * t;

                vec4 proj = u_Projection * vec4(marchPos, 1.0);
                if (proj.w <= 0.0001) break;
                vec2 uvS = (proj.xy / proj.w) * 0.5 + 0.5;
                if (uvS.x < 0.004 || uvS.x > 0.996 || uvS.y < 0.004 || uvS.y > 0.996) break;

                float dSample = texture(u_DepthTexture, uvS).r;
                if (dSample >= 0.9999) continue;
                vec3 geomPos = ReconstructViewPos(uvS, dSample);

                // In OpenGL view space (-Z is forward): surface closer to camera has larger (less negative) Z
                float deltaZ = geomPos.z - marchPos.z;
                if (deltaZ > 0.008 && deltaZ < thickness) {
                    float stepFade = 1.0 - float(s) / float(CS_STEPS + 1);
                    shadowHit = max(shadowHit, smoothstep(thickness, thickness * 0.25, deltaZ) * (0.65 + 0.35 * stepFade));
                    if (shadowHit > 0.95) break;
                }
            }
            float distFade = 1.0 - smoothstep(20.0, 34.0, viewDist);
            float angleFade = smoothstep(0.02, 0.16, ndlV);
            contactVis = clamp(1.0 - shadowHit * u_ContactStrength * distFade * angleFade, 0.0, 1.0);
        }
    }

    FragColor = vec2(ao, contactVis);
}
)";

static const char* s_SSAOBlurFS = R"(
#version 330 core
in vec2 TexCoords;
out vec2 FragColor;

uniform sampler2D u_SSAOTexture;
uniform sampler2D u_DepthTexture;

void main() {
    vec2 texelSize = 1.0 / vec2(textureSize(u_SSAOTexture, 0));
    float centerDepth = texture(u_DepthTexture, TexCoords).r;
    vec2 centerData = texture(u_SSAOTexture, TexCoords).rg;

    if (centerDepth >= 0.9999) {
        FragColor = vec2(1.0, 1.0);
        return;
    }

    float totalWeightAO = 0.0;
    float totalAO = 0.0;
    float totalWeightCS = 0.0;
    float totalCS = 0.0;

    // 5x5 Bilateral Depth-Aware Filter (Edge-Preserving Discontinuity Rejection)
    for (int x = -2; x <= 2; ++x) {
        for (int y = -2; y <= 2; ++y) {
            vec2 offset = vec2(float(x), float(y)) * texelSize;
            float sampleDepth = texture(u_DepthTexture, TexCoords + offset).r;
            vec2 sampleData = texture(u_SSAOTexture, TexCoords + offset).rg;

            float r2 = float(x * x + y * y);
            float spatialAO = exp(-r2 / 3.8);
            float depthDiff = abs(centerDepth - sampleDepth);
            float rangeWeight = exp(-depthDiff * 550.0);

            float wAO = spatialAO * rangeWeight;
            totalAO += sampleData.r * wAO;
            totalWeightAO += wAO;

            // Tighter 3x3 edge-preserving filter for razor-crisp contact shadows
            if (abs(x) <= 1 && abs(y) <= 1) {
                float spatialCS = exp(-r2 / 1.4);
                float wCS = spatialCS * exp(-depthDiff * 900.0);
                totalCS += sampleData.g * wCS;
                totalWeightCS += wCS;
            }
        }
    }

    float finalAO = (totalWeightAO > 0.0001) ? (totalAO / totalWeightAO) : centerData.r;
    float finalCS = (totalWeightCS > 0.0001) ? (totalCS / totalWeightCS) : centerData.g;
    FragColor = vec2(finalAO, finalCS);
}
)";

// -----------------------------------------------------------------------------
// Real-Time Screen-Space Reflections (SSR) Shader
// -----------------------------------------------------------------------------
static const char* s_SSRFS = R"(
#version 330 core
in vec2 TexCoords;
layout (location = 0) out vec4 FragColor;

uniform sampler2D u_DepthTexture;
uniform sampler2D u_NormalTexture;
uniform sampler2D u_SceneTexture;
uniform sampler2D u_NoiseTexture;

uniform mat4 u_Projection;
uniform mat4 u_InvProjection;
uniform mat4 u_View;

uniform int   u_MaxSteps;
uniform int   u_BinarySteps;
uniform float u_RayStep;
uniform float u_Thickness;
uniform float u_Intensity;
uniform vec2  u_NoiseScale;

vec3 ReconstructViewPos(vec2 uv, float depth) {
    vec4 clip = vec4(uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    vec4 viewPos = u_InvProjection * clip;
    return viewPos.xyz / viewPos.w;
}

void main() {
    float depth = texture(u_DepthTexture, TexCoords).r;
    if (depth >= 0.9999) {
        FragColor = vec4(0.0);
        return;
    }

    vec4 normSample = texture(u_NormalTexture, TexCoords);
    vec3 worldNormal = normSample.rgb * 2.0 - 1.0;
    float roughness = normSample.a;

    // Skip reflection on very rough surfaces (roughness > 0.78)
    if (roughness > 0.78) {
        FragColor = vec4(0.0);
        return;
    }

    vec3 viewPos = ReconstructViewPos(TexCoords, depth);
    vec3 viewNormal = normalize(mat3(u_View) * worldNormal);

    vec3 viewDir = normalize(viewPos);
    vec3 reflectDir = normalize(reflect(viewDir, viewNormal));

    // Jitter ray starting position with 4x4 dither noise to eliminate banding
    float dither = texture(u_NoiseTexture, TexCoords * u_NoiseScale).r;

    float stepSize = u_RayStep;
    vec3 currentPos = viewPos + reflectDir * (stepSize * (1.0 + dither * 0.45));

    vec2 hitUV = vec2(0.0);
    bool hitFound = false;
    float finalDiff = 0.0;

    for (int i = 0; i < u_MaxSteps; ++i) {
        vec4 projPos = u_Projection * vec4(currentPos, 1.0);
        vec3 ndc = projPos.xyz / projPos.w;
        vec2 sampleUV = ndc.xy * 0.5 + 0.5;

        // Screen boundaries check
        if (sampleUV.x < 0.002 || sampleUV.x > 0.998 || sampleUV.y < 0.002 || sampleUV.y > 0.998) {
            break;
        }

        float sampleDepth = texture(u_DepthTexture, sampleUV).r;
        if (sampleDepth < 0.9999) {
            vec3 sampleViewPos = ReconstructViewPos(sampleUV, sampleDepth);

            float depthDiff = sampleViewPos.z - currentPos.z;

            // Hit test: Ray is behind front surface and within thickness
            if (depthDiff >= 0.0 && depthDiff < u_Thickness) {
                // Binary refinement for sub-pixel precision
                vec3 startPos = currentPos - reflectDir * stepSize;
                vec3 endPos = currentPos;

                for (int b = 0; b < u_BinarySteps; ++b) {
                    vec3 midPos = (startPos + endPos) * 0.5;
                    vec4 pMid = u_Projection * vec4(midPos, 1.0);
                    vec2 midUV = (pMid.xy / pMid.w) * 0.5 + 0.5;

                    float midDepth = texture(u_DepthTexture, midUV).r;
                    vec3 midViewPos = ReconstructViewPos(midUV, midDepth);
                    float diff = midViewPos.z - midPos.z;

                    if (diff >= 0.0 && diff < u_Thickness) {
                        endPos = midPos;
                        hitUV = midUV;
                        hitFound = true;
                        finalDiff = diff;
                    } else {
                        startPos = midPos;
                    }
                }
                break;
            }
        }

        currentPos += reflectDir * stepSize;
        stepSize *= 1.030; // Exponential step growth for distant objects
    }

    if (!hitFound) {
        FragColor = vec4(0.0);
        return;
    }

    // Hit surface normal validation: Reject back-facing and grazing edge hits (prevents edge sparkling/fireflies)
    vec3 hitNormalWorld = texture(u_NormalTexture, hitUV).rgb * 2.0 - 1.0;
    vec3 hitNormalView = normalize(mat3(u_View) * hitNormalWorld);
    float hitFacing = clamp(-dot(reflectDir, hitNormalView), 0.0, 1.0);
    float edgeHitFade = smoothstep(0.02, 0.22, hitFacing);

    // Smooth thickness falloff: smoothly fade reflection as ray approaches the back thickness limit
    // This eliminates abrupt on/off popping and firefly shimmering on thin objects
    float thicknessFade = 1.0 - smoothstep(u_Thickness * 0.30, u_Thickness, finalDiff);

    // Screen border falloff
    vec2 borderFactor = smoothstep(vec2(0.0), vec2(0.12), hitUV) * (1.0 - smoothstep(vec2(0.88), vec2(1.0), hitUV));
    float screenFade = clamp(borderFactor.x * borderFactor.y, 0.0, 1.0);

    // Fresnel reflectance factor (boosted slightly on ultra-smooth rainwater & lacquered car paint!)
    float NdotV = max(dot(viewNormal, -viewDir), 0.0);
    float baseF0 = mix(0.08, 0.04, smoothstep(0.02, 0.18, roughness));
    float fresnel = baseF0 + (1.0 - baseF0) * pow(1.0 - NdotV, 4.2);

    // Camera facing rejection (rays pointing straight at camera)
    float cameraFacingFade = clamp(1.0 - max(dot(-viewDir, reflectDir), 0.0), 0.0, 1.0);

    vec3 reflectedColor = min(texture(u_SceneTexture, hitUV).rgb, vec3(6.0));
    float smoothness = 1.0 - smoothstep(0.06, 0.78, roughness);
    float waterBoost = mix(1.55, 1.0, smoothstep(0.02, 0.12, roughness));
    float weight = clamp(screenFade * cameraFacingFade * edgeHitFade * thicknessFade * smoothness * u_Intensity * waterBoost, 0.0, 0.92);

    FragColor = vec4(reflectedColor * fresnel, weight);
}
)";

// -----------------------------------------------------------------------------
// Bilateral Blur for Screen-Space Reflections
// -----------------------------------------------------------------------------
static const char* s_SSRBlurFS = R"(
#version 330 core
in vec2 TexCoords;
out vec4 FragColor;

uniform sampler2D u_SSRTexture;
uniform sampler2D u_DepthTexture;
uniform sampler2D u_NormalTexture;

void main() {
    vec2 texelSize = 1.0 / vec2(textureSize(u_SSRTexture, 0));
    float centerDepth = texture(u_DepthTexture, TexCoords).r;
    vec4 centerSSR = texture(u_SSRTexture, TexCoords);

    if (centerDepth >= 0.9999 || centerSSR.a <= 0.001) {
        FragColor = centerSSR;
        return;
    }

    vec3 centerNormal = texture(u_NormalTexture, TexCoords).rgb * 2.0 - 1.0;

    vec4 totalSSR = vec4(0.0);
    float totalWeight = 0.0;

    // 5x5 Bilateral Depth & Normal Edge-Preserving Blur
    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            vec2 offset = vec2(float(x), float(y)) * texelSize;
            float sampleDepth = texture(u_DepthTexture, TexCoords + offset).r;
            vec3 sampleNormal = texture(u_NormalTexture, TexCoords + offset).rgb * 2.0 - 1.0;
            vec4 sampleSSR = texture(u_SSRTexture, TexCoords + offset);

            float spatialDistSq = float(x * x + y * y);
            float spatialWeight = exp(-spatialDistSq * 0.35);

            float depthDiff = abs(centerDepth - sampleDepth);
            float depthWeight = exp(-depthDiff * 160.0);

            float normalWeight = clamp(dot(centerNormal, sampleNormal), 0.0, 1.0);
            normalWeight = pow(normalWeight, 4.0);

            float weight = spatialWeight * depthWeight * normalWeight;
            totalSSR += sampleSSR * weight;
            totalWeight += weight;
        }
    }

    FragColor = (totalWeight > 0.0001) ? (totalSSR / totalWeight) : centerSSR;
}
)";

static const char* s_CompositeFS = R"(
#version 330 core
in vec2 TexCoords;
out vec4 FragColor;

uniform sampler2D u_SceneTexture;
uniform sampler2D u_BloomTexture;
uniform sampler2D u_SSAOTexture;
uniform sampler2D u_SSRTexture;
uniform bool u_SSAOEnabled;
uniform bool u_SSREnabled;
uniform float u_SSAOPower;
uniform float u_ContactShadowStrength;
uniform float u_SSRIntensity;
uniform float u_BloomIntensity;
uniform bool u_BloomEnabled;
uniform float u_Exposure;
uniform int u_Tonemapper;
uniform float u_VignetteStrength;
uniform float u_ChromaticAberration;
uniform float u_Gamma;

// Cinematic Anamorphic Lens Flare & Sun Glare
uniform sampler2D u_DepthTexture;
uniform bool u_LensFlareEnabled;
uniform bool u_SunOnScreen;
uniform vec2 u_SunScreenPos;
uniform vec3 u_SunColor;
uniform float u_LensFlareIntensity;
uniform float u_AnamorphicStreak;
uniform float u_LensGhostIntensity;
uniform float u_LensStarburst;

// Cinematic Color Grading & Organic Film Grain
uniform bool u_FilmGrainEnabled;
uniform float u_FilmGrainIntensity;
uniform bool u_ColorGradeEnabled;
uniform float u_ShadowTeal;
uniform float u_HighlightWarm;
uniform float u_Saturation;
uniform float u_Contrast;

// Academy Color Encoding System (ACES) Stephen Hill Fitted RRT + ODT Tonemapper (Unreal Engine 5 Standard)
// Performs sRGB -> AP1 Input Matrix -> RRT+ODT Rational Fit -> AP1 -> sRGB Output Matrix for true filmic highlight desaturation
vec3 RRTAndODTFit(vec3 v) {
    vec3 a = v * (v + 0.0245786) - 0.000090537;
    vec3 b = v * (0.983729 * v + 0.4329510) + 0.238081;
    return a / b;
}

vec3 ACESFilm(vec3 color) {
    // sRGB / Rec.709 to ACES AP1 (column-major GLSL mat3)
    const mat3 ACESInputMat = mat3(
        0.59719, 0.07600, 0.02840,
        0.35458, 0.90834, 0.13383,
        0.04823, 0.01566, 0.83777
    );
    // ACES AP1 to sRGB / Rec.709 (column-major GLSL mat3)
    const mat3 ACESOutputMat = mat3(
         1.60475, -0.10208, -0.00327,
        -0.53108,  1.10813, -0.07276,
        -0.07367, -0.00605,  1.07602
    );
    vec3 ap1 = ACESInputMat * max(color, vec3(0.0));
    vec3 fitted = RRTAndODTFit(ap1);
    return clamp(ACESOutputMat * fitted, 0.0, 1.0);
}

vec3 Reinhard(vec3 x) {
    return x / (x + vec3(1.0));
}

vec3 Uncharted2Tonemap(vec3 x) {
    float A = 0.15; float B = 0.50; float C = 0.10;
    float D = 0.20; float E = 0.02; float F = 0.30;
    return ((x * (A * x + C * B) + D * E) / (x * (A * x + B) + D * F)) - E / F;
}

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
    val = pow(max(val, vec3(0.0)), vec3(2.2));
    float luma = dot(val, vec3(0.2126, 0.7152, 0.0722));
    val = pow(max(val, vec3(0.0)), vec3(1.14));
    luma = pow(max(luma, 0.0), 1.14);
    val = mix(vec3(luma), val, 1.16);
    return clamp(val, 0.0, 1.0);
}

// Pseudo-random hash for organic 35mm film grain
float Hash21(vec2 p) {
    p = fract(p * vec2(234.34, 435.345));
    p += dot(p, p + 34.23);
    return fract(p.x * p.y);
}

// Hexagonal aperture iris blade shape for optical ghost flares
float HexBlade(vec2 p, float rad) {
    vec2 ap = abs(p);
    float d = max(ap.x * 0.866025 + ap.y * 0.5, ap.y);
    return smoothstep(rad, rad * 0.75, d);
}

// Donut ring for chromatic optical diffraction
float LensDonut(vec2 p, float rad, float thick) {
    return smoothstep(thick, 0.0, abs(length(p) - rad));
}

// -----------------------------------------------------------------------------
// NVIDIA FXAA 3.11 Sub-Pixel Anti-Aliasing & Edge Smoothing
// High-performance screen-space anti-aliasing to smooth harsh geometric edges
// -----------------------------------------------------------------------------
vec3 ApplyFXAA(sampler2D tex, vec2 uv, vec2 texelSize) {
    vec3 rgbM  = texture(tex, uv).rgb;
    vec3 rgbNW = texture(tex, uv + vec2(-1.0,  1.0) * texelSize).rgb;
    vec3 rgbNE = texture(tex, uv + vec2( 1.0,  1.0) * texelSize).rgb;
    vec3 rgbSW = texture(tex, uv + vec2(-1.0, -1.0) * texelSize).rgb;
    vec3 rgbSE = texture(tex, uv + vec2( 1.0, -1.0) * texelSize).rgb;

    const vec3 lumaWeight = vec3(0.299, 0.587, 0.114);
    float lumaM  = dot(rgbM,  lumaWeight);
    float lumaNW = dot(rgbNW, lumaWeight);
    float lumaNE = dot(rgbNE, lumaWeight);
    float lumaSW = dot(rgbSW, lumaWeight);
    float lumaSE = dot(rgbSE, lumaWeight);

    float lumaMin = min(lumaM, min(min(lumaNW, lumaNE), min(lumaSW, lumaSE)));
    float lumaMax = max(lumaM, max(max(lumaNW, lumaNE), max(lumaSW, lumaSE)));
    float lumaRange = lumaMax - lumaMin;

    // Fast-path: early exit on non-edge flat regions with 0 extra samples
    if (lumaRange < max(0.03125, lumaMax * 0.125)) {
        return rgbM;
    }

    // Directional Sobel-like edge gradient
    vec2 dir;
    dir.x = -((lumaNW + lumaNE) - (lumaSW + lumaSE));
    dir.y =  ((lumaNW + lumaSW) - (lumaNE + lumaSE));

    float dirReduce = max((lumaNW + lumaNE + lumaSW + lumaSE) * (0.25 * 0.125), 0.0078125);
    float rcpDirMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + dirReduce);
    dir = min(vec2(8.0), max(vec2(-8.0), dir * rcpDirMin)) * texelSize;

    // Sub-pixel edge filtering
    vec3 rgbA = 0.5 * (
        texture(tex, uv + dir * (1.0 / 3.0 - 0.5)).rgb +
        texture(tex, uv + dir * (2.0 / 3.0 - 0.5)).rgb);

    vec3 rgbB = rgbA * 0.5 + 0.25 * (
        texture(tex, uv + dir * -0.5).rgb +
        texture(tex, uv + dir *  0.5).rgb);

    float lumaB = dot(rgbB, lumaWeight);
    if ((lumaB < lumaMin) || (lumaB > lumaMax)) {
        return rgbA;
    }
    return rgbB;
}

void main() {
    vec2 uv = TexCoords;
    vec2 texelSize = 1.0 / vec2(textureSize(u_SceneTexture, 0));

    // 1. Anti-Aliasing (FXAA 3.11 Edge Smoothing) + AMD FidelityFX CAS Micro-Detail Sharpening + Chromatic Aberration
    vec3 sceneColor;
    if (u_ChromaticAberration > 0.0001) {
        vec2 dir = uv - vec2(0.5);
        float distSq = dot(dir, dir);
        vec2 offset = dir * distSq * u_ChromaticAberration * 2.2;

        float r = texture(u_SceneTexture, uv - offset).r;
        float g = ApplyFXAA(u_SceneTexture, uv, texelSize).g;
        float b = texture(u_SceneTexture, uv + offset).b;
        sceneColor = vec3(r, g, b);
    } else {
        sceneColor = ApplyFXAA(u_SceneTexture, uv, texelSize);
    }

    // 2. Dual-Scale GTAO + Real-Time Screen-Space Sun Contact Shadows (TLOU / GTA 6 Grounding)
    if (u_SSAOEnabled) {
        float sceneDepth = texture(u_DepthTexture, uv).r;
        if (sceneDepth < 0.9998) {
            vec2 aoAndContact = texture(u_SSAOTexture, uv).rg;
            float rawAO = aoAndContact.r;
            float contactVis = aoAndContact.g;
            float ssao = clamp(pow(rawAO, u_SSAOPower), 0.0, 1.0);

            // Multi-Bounce Color-Preserving GTAO (Jimenez et al. 2016)
            vec3 chroma = clamp(sceneColor / max(max(sceneColor.r, max(sceneColor.g, sceneColor.b)), 0.05), 0.0, 1.0);
            vec3 a =  2.0404 * chroma - 0.3324;
            vec3 b = -4.7951 * chroma + 0.6417;
            vec3 c =  2.7552 * chroma + 0.6903;
            vec3 multiBounceAO = max(vec3(ssao), ((ssao * a + b) * ssao + c) * ssao);

            // Crisp crevice grounding while preserving readable soil & stone texture in shadows
            float lum = dot(sceneColor, vec3(0.2126, 0.7152, 0.0722));
            float aoWeight = clamp(1.0 - lum * 0.26, 0.42, 1.0);
            sceneColor *= mix(vec3(1.0), multiBounceAO, aoWeight);

            // Apply Screen-Space Sun Contact Shadows (grounds rocks, vases, ferns, feet to earth!)
            float csDarken = mix(1.0, mix(0.32, 1.0, contactVis), clamp(u_ContactShadowStrength, 0.0, 1.0));
            sceneColor *= csDarken;
        }
    }

    // 3. Screen-Space Reflections (SSR) Real-Time Wet & Mirror Reflections
    if (u_SSREnabled) {
        vec4 ssr = texture(u_SSRTexture, uv);
        sceneColor += ssr.rgb * ssr.a * u_SSRIntensity;
    }

    // 4. Multi-Scale Dual-Filter Bloom Blend
    vec3 bloomColor = vec3(0.0);
    if (u_BloomEnabled) {
        bloomColor = texture(u_BloomTexture, uv).rgb * u_BloomIntensity;
    }

    // 5. Physically-Based Camera Solar Glare & Veiling Diffusion
    vec3 lensFlareTotal = vec3(0.0);
    if (u_LensFlareEnabled && u_SunOnScreen) {
        vec2 sunUV = u_SunScreenPos;
        vec2 texelSize = 1.0 / vec2(textureSize(u_DepthTexture, 0));
        float visibilitySum = 0.0;

        // 9-tap occlusion test against hardware depth buffer
        for (int ox = -1; ox <= 1; ++ox) {
            for (int oy = -1; oy <= 1; ++oy) {
                vec2 sampleUV = clamp(sunUV + vec2(float(ox), float(oy)) * texelSize * 6.0, 0.0, 1.0);
                float d = texture(u_DepthTexture, sampleUV).r;
                visibilitySum += (d >= 0.9998) ? 1.0 : 0.0;
            }
        }
        float sunVisibility = visibilitySum / 9.0;

        // Smooth screen edge fade
        vec2 edgeDist = abs(sunUV - vec2(0.5));
        float screenFade = 1.0 - smoothstep(0.40, 0.70, max(edgeDist.x, edgeDist.y));
        float totalVisibility = sunVisibility * screenFade;

        if (totalVisibility > 0.001) {
            vec2 toSun = uv - sunUV;
            vec2 toSunAspect = toSun * vec2(1.777, 1.0);
            float distToSun = length(toSunAspect);

            // A. Natural Solar In-Camera Glare (Soft photographic halo surrounding sun)
            float coreGlow = exp(-distToSun * 6.5) * 0.40;
            float wideGlow = exp(-distToSun * 1.8) * 0.12;

            // B. Subtle Anamorphic Optical Diffusion (Soft golden bloom without sharp horizontal line)
            float dy = abs(toSun.y);
            float dx = abs(toSun.x);
            float anamorphicStreak = exp(-dy * 32.0) * exp(-dx * 4.5) * 0.14 * u_AnamorphicStreak;

            // C. Fine Optical Starburst (Delicate golden micro-diffraction)
            float angle = atan(toSun.y, toSun.x);
            float rays = pow(abs(cos(angle * 5.0)), 28.0) * exp(-distToSun * 5.0) * 0.20 * u_LensStarburst;

            // D. Optical Hexagonal Iris Ghosts & Chromatic Diffraction Ring across Lens Axis
            vec2 centerToSun = vec2(0.5) - sunUV;
            float ghost1 = HexBlade((uv - (sunUV + centerToSun * 0.72)) * vec2(1.777, 1.0), 0.055) * 0.14;
            float ghost2 = HexBlade((uv - (sunUV + centerToSun * 1.35)) * vec2(1.777, 1.0), 0.095) * 0.10;
            float ghost3 = LensDonut((uv - (sunUV + centerToSun * 1.85)) * vec2(1.777, 1.0), 0.16, 0.035) * 0.08;
            float ghosts = (ghost1 + ghost2 + ghost3) * u_LensGhostIntensity;

            // Blend with warm sun spectrum
            vec3 sunTone = mix(u_SunColor, vec3(1.0, 0.92, 0.78), 0.45);
            lensFlareTotal = (coreGlow + wideGlow + anamorphicStreak + rays + ghosts) * sunTone * totalVisibility * (u_LensFlareIntensity * 0.50);
        }
    }

    vec3 hdrColor = sceneColor + bloomColor + lensFlareTotal;

    // 4. Exposure Adjustment
    hdrColor *= u_Exposure;

    // 5. Tonemapping Operator
    vec3 mapped;
    if (u_Tonemapper == 0) {
        mapped = ACESFilm(hdrColor);
    } else if (u_Tonemapper == 1) {
        mapped = Reinhard(hdrColor);
    } else if (u_Tonemapper == 2) {
        vec3 curr = Uncharted2Tonemap(hdrColor * 2.0);
        vec3 whiteScale = 1.0 / Uncharted2Tonemap(vec3(11.2));
        mapped = clamp(curr * whiteScale, 0.0, 1.0);
    } else if (u_Tonemapper == 4) {
        mapped = AgXFilm(hdrColor);
    } else {
        mapped = clamp(hdrColor, 0.0, 1.0);
    }

    // 6. Photoreal Cinema Split-Tone Color Grading (Zero Midtone Crush!)
    if (u_ColorGradeEnabled) {
        float luma = dot(mapped, vec3(0.2126, 0.7152, 0.0722));
        float shadowMask = 1.0 - smoothstep(0.0, 0.42, luma);
        float highlightMask = smoothstep(0.48, 1.0, luma);

        // Shadows: Subtle cool atmospheric indigo/slate; Highlights: Warm sunlit cinema gold
        mapped *= mix(vec3(1.0), vec3(0.88, 0.97, 1.12), clamp(shadowMask * u_ShadowTeal * 2.2, 0.0, 0.55));
        mapped *= mix(vec3(1.0), vec3(1.08, 1.02, 0.92), clamp(highlightMask * u_HighlightWarm * 1.8, 0.0, 0.55));

        // Natural filmic saturation
        float gray = dot(mapped, vec3(0.2126, 0.7152, 0.0722));
        mapped = clamp(mix(vec3(gray), mapped, u_Saturation), 0.0, 1.0);
    }

    // 7. Film-Grade Optical Lens Vignette
    if (u_VignetteStrength > 0.001) {
        vec2 vCoord = (uv - vec2(0.5)) * vec2(1.0, 0.92);
        float vDist = length(vCoord);
        float vig = smoothstep(0.92, 0.24, vDist * (1.0 + u_VignetteStrength * 0.70));
        mapped *= mix(0.72, 1.0, vig);
    }

    // 8. Gamma Correction (Linear -> sRGB) + Smooth Filmic S-Curve Contrast (No Highlight Clipping)
    mapped = pow(clamp(mapped, 0.0, 1.0), vec3(1.0 / u_Gamma));
    if (u_ColorGradeEnabled) {
        float cAmount = clamp((u_Contrast - 1.0) * 1.15, 0.0, 0.45);
        vec3 sCurve = mapped * mapped * (3.0 - 2.0 * mapped);
        mapped = clamp(mix(mapped, sCurve, cAmount), 0.0, 1.0);
    }

    // 9. Post-Tonemap Subtle Micro-Detail Clarity (Respects Active Tonemapper, Zero HDR Haloing)
    {
        float centerDepth = texture(u_DepthTexture, uv).r;
        if (centerDepth < 0.9998) {
            vec3 rawM = texture(u_SceneTexture, uv).rgb * u_Exposure;
            vec3 rawN = texture(u_SceneTexture, uv + vec2(0.0, -texelSize.y)).rgb * u_Exposure;
            vec3 rawS = texture(u_SceneTexture, uv + vec2(0.0,  texelSize.y)).rgb * u_Exposure;
            vec3 rawW = texture(u_SceneTexture, uv + vec2(-texelSize.x, 0.0)).rgb * u_Exposure;
            vec3 rawE = texture(u_SceneTexture, uv + vec2( texelSize.x, 0.0)).rgb * u_Exposure;
            vec3 tmM = (u_Tonemapper == 4) ? AgXFilm(rawM) : ((u_Tonemapper == 0) ? ACESFilm(rawM) : ((u_Tonemapper == 1) ? Reinhard(rawM) : clamp(rawM, 0.0, 1.0)));
            vec3 tmN = (u_Tonemapper == 4) ? AgXFilm(rawN) : ((u_Tonemapper == 0) ? ACESFilm(rawN) : ((u_Tonemapper == 1) ? Reinhard(rawN) : clamp(rawN, 0.0, 1.0)));
            vec3 tmS = (u_Tonemapper == 4) ? AgXFilm(rawS) : ((u_Tonemapper == 0) ? ACESFilm(rawS) : ((u_Tonemapper == 1) ? Reinhard(rawS) : clamp(rawS, 0.0, 1.0)));
            vec3 tmW = (u_Tonemapper == 4) ? AgXFilm(rawW) : ((u_Tonemapper == 0) ? ACESFilm(rawW) : ((u_Tonemapper == 1) ? Reinhard(rawW) : clamp(rawW, 0.0, 1.0)));
            vec3 tmE = (u_Tonemapper == 4) ? AgXFilm(rawE) : ((u_Tonemapper == 0) ? ACESFilm(rawE) : ((u_Tonemapper == 1) ? Reinhard(rawE) : clamp(rawE, 0.0, 1.0)));
            vec3 cM = pow(clamp(tmM, 0.0, 1.0), vec3(1.0 / u_Gamma));
            vec3 avg = (pow(clamp(tmN, 0.0, 1.0), vec3(1.0 / u_Gamma)) +
                        pow(clamp(tmS, 0.0, 1.0), vec3(1.0 / u_Gamma)) +
                        pow(clamp(tmW, 0.0, 1.0), vec3(1.0 / u_Gamma)) +
                        pow(clamp(tmE, 0.0, 1.0), vec3(1.0 / u_Gamma))) * 0.25;
            vec3 detail = clamp(cM - avg, vec3(-0.07), vec3(0.07));
            mapped = clamp(mapped + detail * 0.24, 0.0, 1.0);
        }
    }

    // 10. Perceptual sRGB Organic 35mm Filmic Grain (Applied AFTER gamma so deep blacks stay silky & clean!)
    {
        float grainStr = (u_FilmGrainEnabled && u_FilmGrainIntensity > 0.0001) ? u_FilmGrainIntensity : 0.0035;
        float noise = Hash21(uv * vec2(1920.0, 1080.0) + vec2(u_Gamma * 12.34, u_Exposure * 56.78));
        float luma = dot(mapped, vec3(0.2126, 0.7152, 0.0722));
        // Photographic silver-halide response: peaks gently in low-midtones, fades out in pure black & bright highlights
        float grainMask = smoothstep(0.015, 0.14, luma) * (1.0 - smoothstep(0.65, 1.0, luma)) * 0.85 + 0.15;
        mapped = clamp(mapped + (noise - 0.5) * grainStr * grainMask, 0.0, 1.0);
    }

    FragColor = vec4(mapped, 1.0);
}
)";

static unsigned int CompileShader(unsigned int type, const char* source) {
    unsigned int id = glCreateShader(type);
    glShaderSource(id, 1, &source, nullptr);
    glCompileShader(id);

    int result;
    glGetShaderiv(id, GL_COMPILE_STATUS, &result);
    if (result == GL_FALSE) {
        int length;
        glGetShaderiv(id, GL_INFO_LOG_LENGTH, &length);
        std::vector<char> message(length);
        glGetShaderInfoLog(id, length, &length, message.data());
        std::cerr << "[HELA ERROR] Failed to compile "
                  << (type == GL_VERTEX_SHADER ? "Vertex" : "Fragment")
                  << " Post-Processing shader: " << message.data() << std::endl;
        glDeleteShader(id);
        return 0;
    }
    return id;
}

static unsigned int CreateProgram(const char* vsSource, const char* fsSource) {
    unsigned int program = glCreateProgram();
    unsigned int vs = CompileShader(GL_VERTEX_SHADER, vsSource);
    unsigned int fs = CompileShader(GL_FRAGMENT_SHADER, fsSource);

    if (vs == 0 || fs == 0) return 0;

    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);

    int isLinked = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &isLinked);
    if (isLinked == GL_FALSE) {
        int length;
        glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
        std::vector<char> message(length);
        glGetProgramInfoLog(program, length, &length, message.data());
        std::cerr << "[HELA ERROR] Failed to link Post-Processing program: " << message.data() << std::endl;
        glDeleteProgram(program);
        glDeleteShader(vs);
        glDeleteShader(fs);
        return 0;
    }

    glDeleteShader(vs);
    glDeleteShader(fs);
    return program;
}

PostProcessing::~PostProcessing() {
    DestroyBuffers();
    if (m_DownsampleShader != 0) glDeleteProgram(m_DownsampleShader);
    if (m_UpsampleShader != 0) glDeleteProgram(m_UpsampleShader);
    if (m_CompositeShader != 0) glDeleteProgram(m_CompositeShader);
    if (m_SSAOShader != 0) glDeleteProgram(m_SSAOShader);
    if (m_SSAOBlurShader != 0) glDeleteProgram(m_SSAOBlurShader);
    if (m_SSRShader != 0) glDeleteProgram(m_SSRShader);
    if (m_SSRBlurShader != 0) glDeleteProgram(m_SSRBlurShader);
    if (m_EmptyVAO != 0) glDeleteVertexArrays(1, &m_EmptyVAO);
}

void PostProcessing::DestroyBuffers() {
    if (m_HDRFBO != 0) {
        glDeleteFramebuffers(1, &m_HDRFBO);
        glDeleteTextures(1, &m_HDRColorTexture);
        glDeleteTextures(1, &m_HDRNormalTexture);
        glDeleteTextures(1, &m_HDRDepthTexture);
        m_HDRFBO = 0;
        m_HDRColorTexture = 0;
        m_HDRNormalTexture = 0;
        m_HDRDepthTexture = 0;
    }

    if (m_SceneCopyFBO != 0) {
        glDeleteFramebuffers(1, &m_SceneCopyFBO);
        glDeleteTextures(1, &m_SceneColorCopyTexture);
        glDeleteTextures(1, &m_SceneDepthCopyTexture);
        m_SceneCopyFBO = 0;
        m_SceneColorCopyTexture = 0;
        m_SceneDepthCopyTexture = 0;
    }

    if (m_CompositeFBO != 0) {
        glDeleteFramebuffers(1, &m_CompositeFBO);
        glDeleteTextures(1, &m_CompositeTexture);
        m_CompositeFBO = 0;
        m_CompositeTexture = 0;
    }

    if (m_SSAOFBO != 0) {
        glDeleteFramebuffers(1, &m_SSAOFBO);
        glDeleteTextures(1, &m_SSAOColorTexture);
        m_SSAOFBO = 0;
        m_SSAOColorTexture = 0;
    }

    if (m_SSAOBlurFBO != 0) {
        glDeleteFramebuffers(1, &m_SSAOBlurFBO);
        glDeleteTextures(1, &m_SSAOBlurTexture);
        m_SSAOBlurFBO = 0;
        m_SSAOBlurTexture = 0;
    }

    if (m_SSRFBO != 0) {
        glDeleteFramebuffers(1, &m_SSRFBO);
        glDeleteTextures(1, &m_SSRColorTexture);
        m_SSRFBO = 0;
        m_SSRColorTexture = 0;
    }

    if (m_SSRBlurFBO != 0) {
        glDeleteFramebuffers(1, &m_SSRBlurFBO);
        glDeleteTextures(1, &m_SSRBlurTexture);
        m_SSRBlurFBO = 0;
        m_SSRBlurTexture = 0;
    }

    if (m_SSAONoiseTexture != 0) {
        glDeleteTextures(1, &m_SSAONoiseTexture);
        m_SSAONoiseTexture = 0;
    }

    for (auto& mip : m_BloomMips) {
        if (mip.FBO != 0) glDeleteFramebuffers(1, &mip.FBO);
        if (mip.Texture != 0) glDeleteTextures(1, &mip.Texture);
    }
    m_BloomMips.clear();
}

bool PostProcessing::CompileShaders() {
    m_DownsampleShader = CreateProgram(s_FullscreenVS, s_DownsampleFS);
    m_UpsampleShader   = CreateProgram(s_FullscreenVS, s_UpsampleFS);
    m_CompositeShader  = CreateProgram(s_FullscreenVS, s_CompositeFS);
    m_SSAOShader       = CreateProgram(s_FullscreenVS, s_SSAOFS);
    m_SSAOBlurShader   = CreateProgram(s_FullscreenVS, s_SSAOBlurFS);
    m_SSRShader        = CreateProgram(s_FullscreenVS, s_SSRFS);
    m_SSRBlurShader    = CreateProgram(s_FullscreenVS, s_SSRBlurFS);

    if (!m_DownsampleShader || !m_UpsampleShader || !m_CompositeShader || !m_SSAOShader || !m_SSAOBlurShader || !m_SSRShader || !m_SSRBlurShader) {
        return false;
    }

    // Downsample Uniforms
    m_LocDownSrcTexture    = glGetUniformLocation(m_DownsampleShader, "u_SrcTexture");
    m_LocDownSrcResolution = glGetUniformLocation(m_DownsampleShader, "u_SrcResolution");
    m_LocDownMipLevel      = glGetUniformLocation(m_DownsampleShader, "u_MipLevel");
    m_LocDownThreshold     = glGetUniformLocation(m_DownsampleShader, "u_Threshold");
    m_LocDownSoftKnee      = glGetUniformLocation(m_DownsampleShader, "u_SoftKnee");

    // Upsample Uniforms
    m_LocUpSrcTexture      = glGetUniformLocation(m_UpsampleShader, "u_SrcTexture");
    m_LocUpFilterRadius    = glGetUniformLocation(m_UpsampleShader, "u_FilterRadius");

    // Composite Uniforms
    m_LocCompSceneTexture       = glGetUniformLocation(m_CompositeShader, "u_SceneTexture");
    m_LocCompBloomTexture       = glGetUniformLocation(m_CompositeShader, "u_BloomTexture");
    m_LocCompBloomIntensity     = glGetUniformLocation(m_CompositeShader, "u_BloomIntensity");
    m_LocCompBloomEnabled       = glGetUniformLocation(m_CompositeShader, "u_BloomEnabled");
    m_LocCompExposure           = glGetUniformLocation(m_CompositeShader, "u_Exposure");
    m_LocCompTonemapper         = glGetUniformLocation(m_CompositeShader, "u_Tonemapper");
    m_LocCompVignette           = glGetUniformLocation(m_CompositeShader, "u_VignetteStrength");
    m_LocCompChromaticAberration = glGetUniformLocation(m_CompositeShader, "u_ChromaticAberration");
    m_LocCompGamma              = glGetUniformLocation(m_CompositeShader, "u_Gamma");

    // Film Grain & Color Grading Uniforms
    m_LocCompFilmGrainEnabled   = glGetUniformLocation(m_CompositeShader, "u_FilmGrainEnabled");
    m_LocCompFilmGrainIntensity = glGetUniformLocation(m_CompositeShader, "u_FilmGrainIntensity");
    m_LocCompColorGradeEnabled  = glGetUniformLocation(m_CompositeShader, "u_ColorGradeEnabled");
    m_LocCompShadowTeal         = glGetUniformLocation(m_CompositeShader, "u_ShadowTeal");
    m_LocCompHighlightWarm      = glGetUniformLocation(m_CompositeShader, "u_HighlightWarm");
    m_LocCompSaturation         = glGetUniformLocation(m_CompositeShader, "u_Saturation");
    m_LocCompContrast           = glGetUniformLocation(m_CompositeShader, "u_Contrast");

    // SSAO & Contact Shadow Composite Uniforms
    m_LocCompSSAOTexture        = glGetUniformLocation(m_CompositeShader, "u_SSAOTexture");
    m_LocCompSSAOEnabled        = glGetUniformLocation(m_CompositeShader, "u_SSAOEnabled");
    m_LocCompSSAOPower          = glGetUniformLocation(m_CompositeShader, "u_SSAOPower");
    m_LocCompContactShadowStrength = glGetUniformLocation(m_CompositeShader, "u_ContactShadowStrength");

    // SSR Composite Uniforms
    m_LocCompSSRTexture         = glGetUniformLocation(m_CompositeShader, "u_SSRTexture");
    m_LocCompSSREnabled         = glGetUniformLocation(m_CompositeShader, "u_SSREnabled");
    m_LocCompSSRIntensity       = glGetUniformLocation(m_CompositeShader, "u_SSRIntensity");

    // Anamorphic Lens Flare Uniforms
    m_LocCompDepthTexture       = glGetUniformLocation(m_CompositeShader, "u_DepthTexture");
    m_LocCompLensFlareEnabled   = glGetUniformLocation(m_CompositeShader, "u_LensFlareEnabled");
    m_LocCompSunOnScreen        = glGetUniformLocation(m_CompositeShader, "u_SunOnScreen");
    m_LocCompSunScreenPos       = glGetUniformLocation(m_CompositeShader, "u_SunScreenPos");
    m_LocCompSunColor           = glGetUniformLocation(m_CompositeShader, "u_SunColor");
    m_LocCompLensFlareIntensity = glGetUniformLocation(m_CompositeShader, "u_LensFlareIntensity");
    m_LocCompAnamorphicStreak   = glGetUniformLocation(m_CompositeShader, "u_AnamorphicStreak");
    m_LocCompLensGhostIntensity = glGetUniformLocation(m_CompositeShader, "u_LensGhostIntensity");
    m_LocCompLensStarburst      = glGetUniformLocation(m_CompositeShader, "u_LensStarburst");

    // SSAO Kernel & Geometry Uniforms
    m_LocSSAODepthTexture       = glGetUniformLocation(m_SSAOShader, "u_DepthTexture");
    m_LocSSAONormalTexture      = glGetUniformLocation(m_SSAOShader, "u_NormalTexture");
    m_LocSSAONoiseTexture       = glGetUniformLocation(m_SSAOShader, "u_NoiseTexture");
    m_LocSSAOProjection        = glGetUniformLocation(m_SSAOShader, "u_Projection");
    m_LocSSAOInvProjection     = glGetUniformLocation(m_SSAOShader, "u_InvProjection");
    m_LocSSAOView               = glGetUniformLocation(m_SSAOShader, "u_View");
    m_LocSSAONoiseScale         = glGetUniformLocation(m_SSAOShader, "u_NoiseScale");
    m_LocSSAORadius             = glGetUniformLocation(m_SSAOShader, "u_Radius");
    m_LocSSAOBias               = glGetUniformLocation(m_SSAOShader, "u_Bias");
    m_LocSSAOIntensity          = glGetUniformLocation(m_SSAOShader, "u_Intensity");
    m_LocSSAOSunViewDir         = glGetUniformLocation(m_SSAOShader, "u_SunViewDir");
    m_LocSSAOContactStrength    = glGetUniformLocation(m_SSAOShader, "u_ContactStrength");

    for (int i = 0; i < 32; ++i) {
        std::string name = "u_Samples[" + std::to_string(i) + "]";
        m_LocSSAOSamples[i] = glGetUniformLocation(m_SSAOShader, name.c_str());
    }

    // SSAO Bilateral Blur Uniforms
    m_LocSSAOBlurTexture        = glGetUniformLocation(m_SSAOBlurShader, "u_SSAOTexture");
    m_LocSSAOBlurDepthTexture   = glGetUniformLocation(m_SSAOBlurShader, "u_DepthTexture");

    // SSR Uniforms
    m_LocSSRDepthTexture        = glGetUniformLocation(m_SSRShader, "u_DepthTexture");
    m_LocSSRNormalTexture       = glGetUniformLocation(m_SSRShader, "u_NormalTexture");
    m_LocSSRSceneTexture        = glGetUniformLocation(m_SSRShader, "u_SceneTexture");
    m_LocSSRNoiseTexture        = glGetUniformLocation(m_SSRShader, "u_NoiseTexture");
    m_LocSSRProjection          = glGetUniformLocation(m_SSRShader, "u_Projection");
    m_LocSSRInvProjection       = glGetUniformLocation(m_SSRShader, "u_InvProjection");
    m_LocSSRView                = glGetUniformLocation(m_SSRShader, "u_View");
    m_LocSSRNoiseScale          = glGetUniformLocation(m_SSRShader, "u_NoiseScale");
    m_LocSSRMaxSteps            = glGetUniformLocation(m_SSRShader, "u_MaxSteps");
    m_LocSSRBinarySteps         = glGetUniformLocation(m_SSRShader, "u_BinarySteps");
    m_LocSSRRayStep             = glGetUniformLocation(m_SSRShader, "u_RayStep");
    m_LocSSRThickness           = glGetUniformLocation(m_SSRShader, "u_Thickness");
    m_LocSSRIntensity           = glGetUniformLocation(m_SSRShader, "u_Intensity");

    // SSR Bilateral Blur Uniforms
    m_LocSSRBlurTexture         = glGetUniformLocation(m_SSRBlurShader, "u_SSRTexture");
    m_LocSSRBlurDepthTexture    = glGetUniformLocation(m_SSRBlurShader, "u_DepthTexture");
    m_LocSSRBlurNormalTexture   = glGetUniformLocation(m_SSRBlurShader, "u_NormalTexture");

    return true;
}

void PostProcessing::CreateHDRFramebuffer(int width, int height) {
    if (m_HDRFBO != 0) {
        glDeleteFramebuffers(1, &m_HDRFBO);
        glDeleteTextures(1, &m_HDRColorTexture);
        glDeleteTextures(1, &m_HDRNormalTexture);
        glDeleteTextures(1, &m_HDRDepthTexture);
        m_HDRFBO = 0;
        m_HDRColorTexture = 0;
        m_HDRNormalTexture = 0;
        m_HDRDepthTexture = 0;
    }

    if (m_SceneCopyFBO != 0) {
        glDeleteFramebuffers(1, &m_SceneCopyFBO);
        glDeleteTextures(1, &m_SceneColorCopyTexture);
        glDeleteTextures(1, &m_SceneDepthCopyTexture);
        m_SceneCopyFBO = 0;
        m_SceneColorCopyTexture = 0;
        m_SceneDepthCopyTexture = 0;
    }

    if (m_CompositeFBO != 0) {
        glDeleteFramebuffers(1, &m_CompositeFBO);
        glDeleteTextures(1, &m_CompositeTexture);
        m_CompositeFBO = 0;
        m_CompositeTexture = 0;
    }

    glGenFramebuffers(1, &m_HDRFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_HDRFBO);

    // 16-bit Floating-Point HDR Color Target (Attachment 0)
    glGenTextures(1, &m_HDRColorTexture);
    glBindTexture(GL_TEXTURE_2D, m_HDRColorTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_HDRColorTexture, 0);

    // 16-bit Floating-Point World Normal Target (Attachment 1)
    glGenTextures(1, &m_HDRNormalTexture);
    glBindTexture(GL_TEXTURE_2D, m_HDRNormalTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, m_HDRNormalTexture, 0);

    // 24-bit Depth + 8-bit Stencil Texture
    glGenTextures(1, &m_HDRDepthTexture);
    glBindTexture(GL_TEXTURE_2D, m_HDRDepthTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8, width, height, 0, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, m_HDRDepthTexture, 0);

    GLenum attachments[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };
    glDrawBuffers(2, attachments);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "[HELA ERROR] Failed to create HDR MRT Framebuffer with Depth Texture!" << std::endl;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // Intermediate Composite Target (for FSR 3 Upscaling & Post-Processing Pipeline)
    if (m_CompositeFBO != 0) {
        glDeleteFramebuffers(1, &m_CompositeFBO);
        glDeleteTextures(1, &m_CompositeTexture);
        m_CompositeFBO = 0;
        m_CompositeTexture = 0;
    }
    glGenFramebuffers(1, &m_CompositeFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_CompositeFBO);
    glGenTextures(1, &m_CompositeTexture);
    glBindTexture(GL_TEXTURE_2D, m_CompositeTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_CompositeTexture, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // Feedback-Safe Opaque Scene Color + Depth Snapshot Target (for Decals & Refractive Water)
    glGenFramebuffers(1, &m_SceneCopyFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_SceneCopyFBO);

    glGenTextures(1, &m_SceneColorCopyTexture);
    glBindTexture(GL_TEXTURE_2D, m_SceneColorCopyTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_SceneColorCopyTexture, 0);

    glGenTextures(1, &m_SceneDepthCopyTexture);
    glBindTexture(GL_TEXTURE_2D, m_SceneDepthCopyTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8, width, height, 0, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, m_SceneDepthCopyTexture, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void PostProcessing::CreateSSAOBuffers(int width, int height) {
    if (m_SSAOFBO != 0) {
        glDeleteFramebuffers(1, &m_SSAOFBO);
        glDeleteTextures(1, &m_SSAOColorTexture);
        m_SSAOFBO = 0;
        m_SSAOColorTexture = 0;
    }
    if (m_SSAOBlurFBO != 0) {
        glDeleteFramebuffers(1, &m_SSAOBlurFBO);
        glDeleteTextures(1, &m_SSAOBlurTexture);
        m_SSAOBlurFBO = 0;
        m_SSAOBlurTexture = 0;
    }

    int ssaoW = std::max(width / 2, 1);
    int ssaoH = std::max(height / 2, 1);

    // 1. Raw Dual-Scale GTAO + Screen-Space Contact Shadows Framebuffer (RG8 Half-Res)
    glGenFramebuffers(1, &m_SSAOFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_SSAOFBO);

    glGenTextures(1, &m_SSAOColorTexture);
    glBindTexture(GL_TEXTURE_2D, m_SSAOColorTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG8, ssaoW, ssaoH, 0, GL_RG, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_SSAOColorTexture, 0);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "[HELA ERROR] Failed to create SSAO Framebuffer!" << std::endl;
    }

    // 2. Blurred GTAO + Contact Shadows Framebuffer (RG8 Half-Res)
    glGenFramebuffers(1, &m_SSAOBlurFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_SSAOBlurFBO);

    glGenTextures(1, &m_SSAOBlurTexture);
    glBindTexture(GL_TEXTURE_2D, m_SSAOBlurTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG8, ssaoW, ssaoH, 0, GL_RG, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_SSAOBlurTexture, 0);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "[HELA ERROR] Failed to create SSAO Blur Framebuffer!" << std::endl;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // 3. 4x4 Tangent Space Noise Texture (16 Random Rotation Vectors)
    if (m_SSAONoiseTexture == 0) {
        std::vector<Vec3> ssaoNoise;
        std::mt19937 rng(42);
        std::uniform_real_distribution<float> rand01(0.0f, 1.0f);
        for (unsigned int i = 0; i < 16; ++i) {
            Vec3 noise(
                rand01(rng) * 2.0f - 1.0f,
                rand01(rng) * 2.0f - 1.0f,
                0.0f
            );
            noise = noise.Normalized();
            ssaoNoise.push_back(noise);
        }

        glGenTextures(1, &m_SSAONoiseTexture);
        glBindTexture(GL_TEXTURE_2D, m_SSAONoiseTexture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB16F, 4, 4, 0, GL_RGB, GL_FLOAT, ssaoNoise.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    }
}

void PostProcessing::CreateSSRBuffers(int width, int height) {
    if (m_SSRFBO != 0) {
        glDeleteFramebuffers(1, &m_SSRFBO);
        glDeleteTextures(1, &m_SSRColorTexture);
        m_SSRFBO = 0;
        m_SSRColorTexture = 0;
    }
    if (m_SSRBlurFBO != 0) {
        glDeleteFramebuffers(1, &m_SSRBlurFBO);
        glDeleteTextures(1, &m_SSRBlurTexture);
        m_SSRBlurFBO = 0;
        m_SSRBlurTexture = 0;
    }

    int ssrW = width;
    int ssrH = height;

    // 1. Raw SSR Framebuffer (Full-Res RGBA16F for HDR Specular Reflections)
    glGenFramebuffers(1, &m_SSRFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_SSRFBO);

    glGenTextures(1, &m_SSRColorTexture);
    glBindTexture(GL_TEXTURE_2D, m_SSRColorTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, ssrW, ssrH, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_SSRColorTexture, 0);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "[HELA ERROR] Failed to create SSR Framebuffer!" << std::endl;
    }

    // 2. Blurred SSR Framebuffer (Full-Res RGBA16F)
    glGenFramebuffers(1, &m_SSRBlurFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_SSRBlurFBO);

    glGenTextures(1, &m_SSRBlurTexture);
    glBindTexture(GL_TEXTURE_2D, m_SSRBlurTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, ssrW, ssrH, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_SSRBlurTexture, 0);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "[HELA ERROR] Failed to create SSR Blur Framebuffer!" << std::endl;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void PostProcessing::GenerateSSAOKernel() {
    if (!m_SSAOKernel.empty()) return;

    std::mt19937 rng(1337);
    std::uniform_real_distribution<float> rand01(0.0f, 1.0f);

    for (unsigned int i = 0; i < 32; ++i) {
        Vec3 sample(
            rand01(rng) * 2.0f - 1.0f,
            rand01(rng) * 2.0f - 1.0f,
            rand01(rng) * 0.85f + 0.15f // Oriented in hemisphere (+Z)
        );
        sample = sample.Normalized();
        sample *= rand01(rng);

        // Quadratic acceleration towards center (more samples closer to surface)
        float scale = static_cast<float>(i) / 32.0f;
        scale = 0.1f + scale * scale * 0.9f;
        sample *= scale;

        m_SSAOKernel.push_back(sample);
    }
}

void PostProcessing::CreateBloomChain(int width, int height) {
    for (auto& mip : m_BloomMips) {
        if (mip.FBO != 0) glDeleteFramebuffers(1, &mip.FBO);
        if (mip.Texture != 0) glDeleteTextures(1, &mip.Texture);
    }
    m_BloomMips.clear();

    int curW = width;
    int curH = height;

    for (size_t i = 0; i < BLOOM_MIP_COUNT; ++i) {
        curW = std::max(curW >> 1, 1);
        curH = std::max(curH >> 1, 1);

        BloomMip mip;
        mip.Width = curW;
        mip.Height = curH;

        glGenFramebuffers(1, &mip.FBO);
        glBindFramebuffer(GL_FRAMEBUFFER, mip.FBO);

        glGenTextures(1, &mip.Texture);
        glBindTexture(GL_TEXTURE_2D, mip.Texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, curW, curH, 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mip.Texture, 0);

        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            std::cerr << "[HELA ERROR] Failed to create Bloom Mip level " << i << std::endl;
        }

        m_BloomMips.push_back(mip);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

bool PostProcessing::Initialize(int width, int height) {
    m_Width = std::max(width, 1);
    m_Height = std::max(height, 1);

    if (!CompileShaders()) {
        std::cerr << "[HELA ERROR] Failed to initialize Post-Processing Shaders!" << std::endl;
        return false;
    }

    // Zero-VBO Fullscreen VAO (required in OpenGL Core Profile)
    glGenVertexArrays(1, &m_EmptyVAO);

    GenerateSSAOKernel();
    CreateHDRFramebuffer(m_Width, m_Height);
    CreateSSAOBuffers(m_Width, m_Height);
    CreateSSRBuffers(m_Width, m_Height);
    CreateBloomChain(m_Width, m_Height);

    // Upload 32 Hemisphere Kernel Samples to SSAO Shader
    glUseProgram(m_SSAOShader);
    for (int i = 0; i < 32 && i < static_cast<int>(m_SSAOKernel.size()); ++i) {
        glUniform3f(m_LocSSAOSamples[i], m_SSAOKernel[i].x, m_SSAOKernel[i].y, m_SSAOKernel[i].z);
    }
    glUseProgram(0);

    std::cout << "[HELA OK] Next-Gen HDR Post-Processing Initialized (SSAO Contact Shadows, Dual-Filter Bloom, ACES Tonemapping, Vignette & Chromatic Aberration)!" << std::endl;
    return true;
}

void PostProcessing::Resize(int width, int height) {
    if (width <= 0 || height <= 0) return;
    if (width == m_Width && height == m_Height) return;

    m_Width = width;
    m_Height = height;

    CreateHDRFramebuffer(m_Width, m_Height);
    CreateSSAOBuffers(m_Width, m_Height);
    CreateSSRBuffers(m_Width, m_Height);
    CreateBloomChain(m_Width, m_Height);
}

void PostProcessing::BeginScene(float r, float g, float b, float a) {
    glBindFramebuffer(GL_FRAMEBUFFER, m_HDRFBO);
    GLenum attachments[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };
    glDrawBuffers(2, attachments);
    glViewport(0, 0, m_Width, m_Height);
    glClearColor(r, g, b, a);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
}

void PostProcessing::SnapshotSceneDepth() {
    if (m_HDRFBO == 0 || m_SceneCopyFBO == 0 || m_Width <= 0 || m_Height <= 0) return;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_HDRFBO);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_SceneCopyFBO);
    glBlitFramebuffer(0, 0, m_Width, m_Height, 0, 0, m_Width, m_Height, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, m_HDRFBO);
    GLenum attachments[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };
    glDrawBuffers(2, attachments);
}

void PostProcessing::SnapshotSceneColorAndDepth() {
    if (m_HDRFBO == 0 || m_SceneCopyFBO == 0 || m_Width <= 0 || m_Height <= 0) return;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_HDRFBO);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_SceneCopyFBO);
    GLenum copyDraw[1] = { GL_COLOR_ATTACHMENT0 };
    glDrawBuffers(1, copyDraw);
    glBlitFramebuffer(0, 0, m_Width, m_Height, 0, 0, m_Width, m_Height, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, m_HDRFBO);
    GLenum attachments[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };
    glDrawBuffers(2, attachments);
}

void PostProcessing::EndSceneAndComposite(float cameraTrauma, const Mat4& projection, const Mat4& view,
                                          int targetWindowWidth, int targetWindowHeight,
                                          float vpX, float vpY, float vpW, float vpH,
                                          const Vec3& sunDir, const Vec3& sunColor,
                                          bool renderToCompositeTexture) {
    glBindVertexArray(m_EmptyVAO);

    // Calculate Sun Screen-Space Position for Anamorphic Lens Flare
    Vec3 sunViewDir = view.TransformVector(sunDir).Normalized();
    bool isSunInFront = (sunViewDir.z < -0.02f);
    Vec2 sunScreenUV = {0.5f, 0.5f};
    bool isSunOnScreen = false;

    if (isSunInFront) {
        Vec3 sunViewPos = sunViewDir * 100.0f;
        Vec4 sunClip = projection * Vec4(sunViewPos.x, sunViewPos.y, sunViewPos.z, 1.0f);
        if (sunClip.w > 0.001f) {
            float ndcX = sunClip.x / sunClip.w;
            float ndcY = sunClip.y / sunClip.w;
            sunScreenUV.x = ndcX * 0.5f + 0.5f;
            sunScreenUV.y = ndcY * 0.5f + 0.5f;
            if (sunScreenUV.x >= -0.35f && sunScreenUV.x <= 1.35f &&
                sunScreenUV.y >= -0.35f && sunScreenUV.y <= 1.35f) {
                isSunOnScreen = true;
            }
        }
    }

    const PostProcessSettings& activePS = m_UsingCustomPreset ? m_CustomPreset : m_Settings;

    // -------------------------------------------------------------------------
    // PASS 1: Screen-Space Ambient Occlusion (SSAO) Half-Res Generation & Blur
    // -------------------------------------------------------------------------
    if (activePS.EnableSSAO && m_SSAOFBO != 0) {
        int ssaoW = std::max(m_Width / 2, 1);
        int ssaoH = std::max(m_Height / 2, 1);

        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);

        // 1a. Raw SSAO Occlusion Pass
        glBindFramebuffer(GL_FRAMEBUFFER, m_SSAOFBO);
        glViewport(0, 0, ssaoW, ssaoH);
        glUseProgram(m_SSAOShader);

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_HDRDepthTexture);
        glUniform1i(m_LocSSAODepthTexture, 0);

        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, m_HDRNormalTexture);
        glUniform1i(m_LocSSAONormalTexture, 1);

        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, m_SSAONoiseTexture);
        glUniform1i(m_LocSSAONoiseTexture, 2);

        glUniformMatrix4fv(m_LocSSAOProjection, 1, GL_FALSE, projection.Data());
        Mat4 invProj = projection.Inverse();
        glUniformMatrix4fv(m_LocSSAOInvProjection, 1, GL_FALSE, invProj.Data());
        glUniformMatrix4fv(m_LocSSAOView, 1, GL_FALSE, view.Data());

        glUniform2f(m_LocSSAONoiseScale, static_cast<float>(ssaoW) / 4.0f, static_cast<float>(ssaoH) / 4.0f);
        glUniform1f(m_LocSSAORadius, activePS.SSAORadius);
        glUniform1f(m_LocSSAOBias, activePS.SSAOBias);
        glUniform1f(m_LocSSAOIntensity, activePS.SSAOIntensity);
        if (m_LocSSAOSunViewDir >= 0) {
            glUniform3f(m_LocSSAOSunViewDir, sunViewDir.x, sunViewDir.y, sunViewDir.z);
        }
        if (m_LocSSAOContactStrength >= 0) {
            glUniform1f(m_LocSSAOContactStrength, activePS.ContactShadowStrength > 0.0f ? activePS.ContactShadowStrength : 0.75f);
        }

        glDrawArrays(GL_TRIANGLES, 0, 3);

        // 1b. Bilateral Depth-Aware Edge-Preserving Blur Pass
        glBindFramebuffer(GL_FRAMEBUFFER, m_SSAOBlurFBO);
        glViewport(0, 0, ssaoW, ssaoH);
        glUseProgram(m_SSAOBlurShader);

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_SSAOColorTexture);
        glUniform1i(m_LocSSAOBlurTexture, 0);

        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, m_HDRDepthTexture);
        glUniform1i(m_LocSSAOBlurDepthTexture, 1);

        glDrawArrays(GL_TRIANGLES, 0, 3);
    }

    // -------------------------------------------------------------------------
    // PASS 2: Screen-Space Reflections (SSR) & Bilateral Blur
    // -------------------------------------------------------------------------
    if (activePS.EnableSSR && m_SSRFBO != 0) {
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);

        // 2a. Raw SSR Raymarching Pass
        glBindFramebuffer(GL_FRAMEBUFFER, m_SSRFBO);
        glViewport(0, 0, m_Width, m_Height);
        glUseProgram(m_SSRShader);

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_HDRDepthTexture);
        glUniform1i(m_LocSSRDepthTexture, 0);

        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, m_HDRNormalTexture);
        glUniform1i(m_LocSSRNormalTexture, 1);

        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, m_HDRColorTexture);
        glUniform1i(m_LocSSRSceneTexture, 2);

        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, m_SSAONoiseTexture);
        glUniform1i(m_LocSSRNoiseTexture, 3);

        glUniformMatrix4fv(m_LocSSRProjection, 1, GL_FALSE, projection.Data());
        Mat4 invProj = projection.Inverse();
        glUniformMatrix4fv(m_LocSSRInvProjection, 1, GL_FALSE, invProj.Data());
        glUniformMatrix4fv(m_LocSSRView, 1, GL_FALSE, view.Data());

        glUniform2f(m_LocSSRNoiseScale, static_cast<float>(m_Width) / 4.0f, static_cast<float>(m_Height) / 4.0f);
        glUniform1i(m_LocSSRMaxSteps, activePS.SSRMaxSteps);
        glUniform1i(m_LocSSRBinarySteps, activePS.SSRBinarySteps);
        glUniform1f(m_LocSSRRayStep, activePS.SSRRayStep);
        glUniform1f(m_LocSSRThickness, activePS.SSRThickness);
        glUniform1f(m_LocSSRIntensity, activePS.SSRIntensity);

        glDrawArrays(GL_TRIANGLES, 0, 3);

        // 2b. Bilateral Edge-Preserving Blur Pass
        glBindFramebuffer(GL_FRAMEBUFFER, m_SSRBlurFBO);
        glViewport(0, 0, m_Width, m_Height);
        glUseProgram(m_SSRBlurShader);

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_SSRColorTexture);
        glUniform1i(m_LocSSRBlurTexture, 0);

        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, m_HDRDepthTexture);
        glUniform1i(m_LocSSRBlurDepthTexture, 1);

        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, m_HDRNormalTexture);
        glUniform1i(m_LocSSRBlurNormalTexture, 2);

        glDrawArrays(GL_TRIANGLES, 0, 3);
    }

    // -------------------------------------------------------------------------
    // PASS 3: Dual-Filter Bloom Downsample & Progressive Upsample Chain
    // -------------------------------------------------------------------------
    if (activePS.EnableBloom && !m_BloomMips.empty()) {
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);

        // --- Progressive Downsampling ---
        glUseProgram(m_DownsampleShader);
        glUniform1f(m_LocDownThreshold, activePS.BloomThreshold);
        glUniform1f(m_LocDownSoftKnee, activePS.BloomSoftKnee);

        unsigned int inputTex = m_HDRColorTexture;
        int inputW = m_Width;
        int inputH = m_Height;

        for (size_t i = 0; i < m_BloomMips.size(); ++i) {
            const auto& mip = m_BloomMips[i];
            glViewport(0, 0, mip.Width, mip.Height);
            glBindFramebuffer(GL_FRAMEBUFFER, mip.FBO);

            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, inputTex);
            glUniform1i(m_LocDownSrcTexture, 0);
            glUniform2f(m_LocDownSrcResolution, static_cast<float>(inputW), static_cast<float>(inputH));
            glUniform1i(m_LocDownMipLevel, static_cast<int>(i));

            glDrawArrays(GL_TRIANGLES, 0, 3);

            inputTex = mip.Texture;
            inputW = mip.Width;
            inputH = mip.Height;
        }

        // --- Progressive Upsampling with Additive Blending (Tent Filter) ---
        glUseProgram(m_UpsampleShader);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);

        for (int i = static_cast<int>(m_BloomMips.size()) - 1; i > 0; --i) {
            const auto& currentMip = m_BloomMips[i];
            const auto& nextMip = m_BloomMips[i - 1];

            glViewport(0, 0, nextMip.Width, nextMip.Height);
            glBindFramebuffer(GL_FRAMEBUFFER, nextMip.FBO);

            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, currentMip.Texture);
            glUniform1i(m_LocUpSrcTexture, 0);
            glUniform1f(m_LocUpFilterRadius, 0.005f);

            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        glDisable(GL_BLEND);
    }

    // -------------------------------------------------------------------------
    // PASS 3: Final Composite Pass onto Target Framebuffer (Screen 0 or Composite FBO)
    // -------------------------------------------------------------------------
    if (renderToCompositeTexture && m_CompositeFBO != 0) {
        glBindFramebuffer(GL_FRAMEBUFFER, m_CompositeFBO);
        glViewport(0, 0, m_Width, m_Height);
    } else {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);

        if (targetWindowWidth > 0 && targetWindowHeight > 0 && vpW > 0.0f && vpH > 0.0f) {
            // Clear entire window buffer to dark slate background
            glViewport(0, 0, targetWindowWidth, targetWindowHeight);
            glClearColor(0.07f, 0.08f, 0.10f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);

            // Map top-left (vpX, vpY) to OpenGL bottom-left
            int glX = static_cast<int>(vpX);
            int glY = static_cast<int>(targetWindowHeight - vpY - vpH);
            int glW = static_cast<int>(vpW);
            int glH = static_cast<int>(vpH);
            glViewport(glX, glY, glW, glH);
        } else {
            glViewport(0, 0, m_Width, m_Height);
        }
    }

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    glUseProgram(m_CompositeShader);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_HDRColorTexture);
    glUniform1i(m_LocCompSceneTexture, 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, (!m_BloomMips.empty() && activePS.EnableBloom) ? m_BloomMips[0].Texture : 0);
    glUniform1i(m_LocCompBloomTexture, 1);

    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, m_SSAOBlurTexture);
    glUniform1i(m_LocCompSSAOTexture, 2);

    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, m_SSRBlurTexture);
    glUniform1i(m_LocCompSSRTexture, 3);

    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, m_HDRDepthTexture);
    glUniform1i(m_LocCompDepthTexture, 4);

    // ---- Apply TLOU custom preset overrides (if active) ----
    bool tloUPresetActive = m_UsingCustomPreset;
    float expos = tloUPresetActive ? m_CustomPreset.Exposure : m_Settings.Exposure;
    float ssaoRad = tloUPresetActive ? m_CustomPreset.SSAORadius : m_Settings.SSAORadius;
    float ssaoBias = tloUPresetActive ? m_CustomPreset.SSAOBias : m_Settings.SSAOBias;
    float ssaoInt = tloUPresetActive ? m_CustomPreset.SSAOIntensity : m_Settings.SSAOIntensity;
    float ssaoPow = tloUPresetActive ? m_CustomPreset.SSAOPower : m_Settings.SSAOPower;
    bool ssaoEn = tloUPresetActive ? m_CustomPreset.EnableSSAO : m_Settings.EnableSSAO;
    float ssrInt = tloUPresetActive ? m_CustomPreset.SSRIntensity : m_Settings.SSRIntensity;
    int ssrMax = tloUPresetActive ? m_CustomPreset.SSRMaxSteps : m_Settings.SSRMaxSteps;
    int ssrBins = tloUPresetActive ? m_CustomPreset.SSRBinarySteps : m_Settings.SSRBinarySteps;
    float ssrStep = tloUPresetActive ? m_CustomPreset.SSRRayStep : m_Settings.SSRRayStep;
    float ssrThk = tloUPresetActive ? m_CustomPreset.SSRThickness : m_Settings.SSRThickness;
    bool ssrEn = tloUPresetActive ? m_CustomPreset.EnableSSR : m_Settings.EnableSSR;
    bool filmGrainEn = tloUPresetActive ? m_CustomPreset.EnableFilmGrain : m_Settings.EnableFilmGrain;
    float filmGrain = tloUPresetActive ? m_CustomPreset.FilmGrainIntensity : m_Settings.FilmGrainIntensity;
    float shadowTeal = tloUPresetActive ? m_CustomPreset.ShadowTealTint : m_Settings.ShadowTealTint;
    float highlightWarm = tloUPresetActive ? m_CustomPreset.HighlightWarmTint : m_Settings.HighlightWarmTint;
    float sat = tloUPresetActive ? m_CustomPreset.Saturation : m_Settings.Saturation;
    float cont = tloUPresetActive ? m_CustomPreset.Contrast : m_Settings.Contrast;
    bool bloomEn = tloUPresetActive ? m_CustomPreset.EnableBloom : m_Settings.EnableBloom;
    float bloomInt = tloUPresetActive ? m_CustomPreset.BloomIntensity : m_Settings.BloomIntensity;
    float bloomThresh = tloUPresetActive ? m_CustomPreset.BloomThreshold : m_Settings.BloomThreshold;
    float bloomSoft = tloUPresetActive ? m_CustomPreset.BloomSoftKnee : m_Settings.BloomSoftKnee;
    bool vignetteEn = tloUPresetActive ? m_CustomPreset.EnableVignette : m_Settings.EnableVignette;
    float vignetteStr = tloUPresetActive ? m_CustomPreset.VignetteStrength : m_Settings.VignetteStrength;
    bool chromAb = tloUPresetActive ? m_CustomPreset.EnableChromaticAberration : m_Settings.EnableChromaticAberration;
    float chromAbVal = tloUPresetActive ? m_CustomPreset.ChromaticAberration : m_Settings.ChromaticAberration;
    bool lensFlareEn = tloUPresetActive ? m_CustomPreset.EnableLensFlare : m_Settings.EnableLensFlare;
    float lensFlareInt = tloUPresetActive ? m_CustomPreset.LensFlareIntensity : m_Settings.LensFlareIntensity;
    float anamStreak = tloUPresetActive ? m_CustomPreset.AnamorphicStreakStrength : m_Settings.AnamorphicStreakStrength;
    float lensGhost = tloUPresetActive ? m_CustomPreset.LensGhostIntensity : m_Settings.LensGhostIntensity;
    float lensStar = tloUPresetActive ? m_CustomPreset.LensStarburstIntensity : m_Settings.LensStarburstIntensity;
    bool colorGrdEn = tloUPresetActive ? m_CustomPreset.EnableColorGrade : m_Settings.EnableColorGrade;
    TonemapperType tonemapper = tloUPresetActive ? m_CustomPreset.Tonemapper : m_Settings.Tonemapper;
    // ---- End TLOU custom preset overrides ----

    glUniform1i(m_LocCompTonemapper, static_cast<int>(tonemapper));
    glUniform1f(m_LocCompExposure, expos);

    glUniform1i(m_LocCompSSAOEnabled, ssaoEn ? 1 : 0);
    glUniform1f(m_LocCompSSAOPower, ssaoPow);
    if (m_LocCompContactShadowStrength >= 0) {
        float contactStr = tloUPresetActive ? m_CustomPreset.ContactShadowStrength : m_Settings.ContactShadowStrength;
        glUniform1f(m_LocCompContactShadowStrength, contactStr > 0.0f ? contactStr : 0.75f);
    }

    glUniform1i(m_LocCompSSREnabled, ssrEn ? 1 : 0);
    glUniform1f(m_LocCompSSRIntensity, ssrInt);

    // Upload Anamorphic Lens Flare Uniforms
    glUniform1i(m_LocCompLensFlareEnabled, lensFlareEn ? 1 : 0);
    glUniform1i(m_LocCompSunOnScreen, isSunOnScreen ? 1 : 0);
    glUniform2f(m_LocCompSunScreenPos, sunScreenUV.x, sunScreenUV.y);
    glUniform3f(m_LocCompSunColor, sunColor.x, sunColor.y, sunColor.z);
    glUniform1f(m_LocCompLensFlareIntensity, lensFlareInt);
    glUniform1f(m_LocCompAnamorphicStreak, anamStreak);
    glUniform1f(m_LocCompLensGhostIntensity, lensGhost);
    glUniform1f(m_LocCompLensStarburst, lensStar);

    glUniform1f(m_LocCompBloomIntensity, bloomInt);
    glUniform1i(m_LocCompBloomEnabled, bloomEn ? 1 : 0);
    glUniform1f(m_LocCompVignette, vignetteEn ? vignetteStr : 0.0f);

    float aberration = chromAb ? (chromAbVal * (1.0f + cameraTrauma * 3.5f)) : 0.0f;
    glUniform1f(m_LocCompChromaticAberration, aberration);
    float activeGamma = tloUPresetActive ? m_CustomPreset.Gamma : m_Settings.Gamma;
    glUniform1f(m_LocCompGamma, activeGamma > 0.1f ? activeGamma : 2.2f);

    // Upload Film Grain & Color Grading Uniforms
    glUniform1i(m_LocCompFilmGrainEnabled, (filmGrainEn && filmGrain > 0.0f) ? 1 : 0);
    glUniform1f(m_LocCompFilmGrainIntensity, filmGrain);
    glUniform1i(m_LocCompColorGradeEnabled, colorGrdEn ? 1 : 0);
    glUniform1f(m_LocCompShadowTeal, shadowTeal);
    glUniform1f(m_LocCompHighlightWarm, highlightWarm);
    glUniform1f(m_LocCompSaturation, sat);
    glUniform1f(m_LocCompContrast, cont);

    glDrawArrays(GL_TRIANGLES, 0, 3);

    glEnable(GL_DEPTH_TEST);
}

} // namespace Hela
