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

// Epic Games Unreal Engine Split-Sum EnvBRDF Polynomial Approximation (Karis 2013)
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

// Unreal Engine Level Contact-Hardening Percentage Closer Soft Shadows (PCSS)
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

        // Unreal Engine 5 Style Macro-Surface Variation (Eliminates obvious tiling on large ground planes)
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

    // 3. 8 Local Dynamic Cook-Torrance Point Lights with Unreal Engine 5 Physical Inverse-Square Falloff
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

    // 4. Epic Games Split-Sum IBL & Hemispheric Diffuse Bounce (Simulating UE5 Lumen GI)
    vec3 refDir = reflect(-V, N);
    float refSkyBlend = clamp(refDir.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 envSkyColor = mix(uAmbientColor * 0.55, uAmbientColor * 2.2 + vec3(0.08, 0.14, 0.22), refSkyBlend);
    float refSunDot = max(dot(refDir, L), 0.0);
    vec3 envSunColor = uLightColor * pow(refSunDot, mix(96.0, 8.0, rough)) * 1.5;
    vec3 envRadiance = envSkyColor + envSunColor;

    float NoV = max(dot(N, V), 0.0);
    vec2 envBRDF = EnvBRDFApprox(rough, NoV);
    vec3 iblSpecular = envRadiance * (F0 * envBRDF.x + vec3(envBRDF.y)) * uAO * cavityAO;

    // Unreal Engine 5 Lumen-Grade Dynamic Multi-Lobe Indirect Global Illumination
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

    // 8. Unreal Engine 5 Exponential Atmospheric Height Fog & Solar Depth Haze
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
