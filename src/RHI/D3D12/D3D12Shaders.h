#pragma once

namespace Hela::RHI::D3D12 {

// Shared HLSL constant buffer definitions prepended to every graphics shader so C++ and HLSL layouts stay identical.
inline constexpr const char* kCommonHeaderHLSL = R"hlsl(
struct PointLight {
    float3 Position;
    float Intensity;
    float3 Color;
    float Radius;
    float3 Direction;
    float IsSpotLight;
    float InnerConeCos;
    float OuterConeCos;
    float2 Pad;
};

cbuffer SceneConstants : register(b0) {
    float4x4 g_ViewProj;
    float4x4 g_InvViewProj;
    float4x4 g_LightSpaceMatrix;
    float3 g_CameraPos;
    float g_Time;
    float3 g_SunDir;
    float g_SunIntensity;
    float3 g_SunColor;
    float g_HasShadowMap;
    float3 g_AmbientColor;
    float g_FogDensity;
    float3 g_FogColor;
    float g_TimeOfDay;
    float2 g_ViewportSize;
    float2 g_InvViewportSize;
    float3 g_PlayerPos;
    float g_WindStrength;
    float g_LumenBounceIntensity;
    float g_LumenGroundBounce;
    float g_NumPointLights;
    float g_PadScene;
    PointLight g_PointLights[8];
};

cbuffer ObjectConstants : register(b1) {
    float4x4 g_World;
    float4x4 g_InvWorld;
    float4 g_Albedo;
    float3 g_EmissiveColor;
    float g_EmissiveStrength;
    float g_Metallic;
    float g_Roughness;
    float g_AO;
    float g_UVScale;
    float g_UseTriplanar;
    float g_Opacity;
    float g_IsSkinned;
    float g_HasVertexColors;
};

cbuffer BoneConstants : register(b2) {
    float4x4 g_BoneMatrices[128];
};

Texture2D<float> g_ShadowOrDepthTex : register(t0);
Texture2D g_AlbedoTex : register(t1);
Texture2D g_NormalTex : register(t2);
Texture2D g_ArmTex : register(t3);

SamplerState g_LinearWrapSampler : register(s0);
SamplerComparisonState g_ShadowSampler : register(s1);
SamplerState g_LinearClampSampler : register(s2);

static const float PI = 3.14159265359f;

float3 SafeNormalize(float3 v) {
    float lenSq = dot(v, v);
    return (lenSq > 1e-8f) ? (v * rsqrt(lenSq)) : float3(0.0f, 1.0f, 0.0f);
}

float DistributionGGX(float3 N, float3 H, float roughness) {
    float a = max(roughness, 0.045f);
    a = a * a;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0f);
    float NdotH2 = NdotH * NdotH;
    float denom = (NdotH2 * (a2 - 1.0f) + 1.0f);
    denom = PI * denom * denom;
    return a2 / max(denom, 1e-5f);
}

float GeometrySchlickGGX(float NdotV, float roughness) {
    float r = roughness + 1.0f;
    float k = (r * r) / 8.0f;
    return NdotV / max(NdotV * (1.0f - k) + k, 1e-5f);
}

float GeometrySmith(float3 N, float3 V, float3 L, float roughness) {
    float NdotV = max(dot(N, V), 0.0f);
    float NdotL = max(dot(N, L), 0.0f);
    return GeometrySchlickGGX(NdotV, roughness) * GeometrySchlickGGX(NdotL, roughness);
}

float3 FresnelSchlick(float cosTheta, float3 F0) {
    return F0 + (1.0f - F0) * pow(saturate(1.0f - cosTheta), 5.0f);
}

float ComputeShadowPCF(float4 fragPosLightSpace, float3 N, float3 L) {
    if (g_HasShadowMap < 0.5f) return 1.0f;
    float3 proj = fragPosLightSpace.xyz / max(fragPosLightSpace.w, 1e-5f);
    float2 uv = float2(proj.x * 0.5f + 0.5f, -proj.y * 0.5f + 0.5f);
    if (uv.x < 0.0f || uv.x > 1.0f || uv.y < 0.0f || uv.y > 1.0f || proj.z < 0.0f || proj.z > 1.0f) {
        return 1.0f;
    }
    float bias = max(0.0020f * (1.0f - saturate(dot(N, L))), 0.00045f);
    float texel = 1.0f / 2048.0f;
    float visibility = 0.0f;
    [unroll]
    for (int x = -1; x <= 1; ++x) {
        [unroll]
        for (int y = -1; y <= 1; ++y) {
            visibility += g_ShadowOrDepthTex.SampleCmpLevelZero(
                g_ShadowSampler, uv + float2(x, y) * texel, proj.z - bias);
        }
    }
    return visibility / 9.0f;
}

float3 ComputePointAndSpotLights(float3 worldPos, float3 N, float3 V, float3 albedo, float metallic, float roughness, float3 F0) {
    float3 lo = 0.0f;
    int lightCount = min((int)g_NumPointLights, 8);
    [loop]
    for (int i = 0; i < lightCount; ++i) {
        PointLight light = g_PointLights[i];
        float3 toLight = light.Position - worldPos;
        float dist = length(toLight);
        float radius = max(light.Radius, 0.1f);
        if (dist >= radius || light.Intensity <= 0.0001f) continue;

        float3 L = toLight / max(dist, 1e-4f);
        float normDist = saturate(dist / radius);
        float smoothFade = saturate(1.0f - normDist * normDist);
        smoothFade *= smoothFade;
        float attenuation = smoothFade / (1.0f + dist * dist * 0.12f);

        if (light.IsSpotLight > 0.5f) {
            float3 spotDir = SafeNormalize(light.Direction);
            float theta = dot(-L, spotDir);
            float epsilon = max(light.InnerConeCos - light.OuterConeCos, 0.0001f);
            float spotFactor = saturate((theta - light.OuterConeCos) / epsilon);
            attenuation *= spotFactor;
            if (attenuation <= 0.0001f) continue;
        }

        float3 H = SafeNormalize(V + L);
        float3 radiance = light.Color * light.Intensity * attenuation;

        float NDF = DistributionGGX(N, H, roughness);
        float G = GeometrySmith(N, V, L, roughness);
        float3 F = FresnelSchlick(max(dot(H, V), 0.0f), F0);

        float3 spec = (NDF * G * F) / max(4.0f * max(dot(N, V), 0.0f) * max(dot(N, L), 0.0f), 0.001f);
        float3 kD = (1.0f - F) * (1.0f - metallic);
        float NdotL = max(dot(N, L), 0.0f);
        lo += (kD * albedo / PI + spec) * radiance * NdotL;
    }
    return lo;
}

float3 ApplyAtmosphericFog(float3 color, float3 worldPos) {
    if (g_FogDensity <= 0.0001f) return color;
    float dist = length(worldPos - g_CameraPos);
    float fogFactor = 1.0f - exp(-pow(dist * g_FogDensity * 0.0045f, 1.35f));
    float heightFade = saturate(exp(-max(worldPos.y - 2.0f, 0.0f) * 0.015f));
    fogFactor = saturate(fogFactor * (0.45f + 0.55f * heightFade));
    return lerp(color, g_FogColor, fogFactor);
}

float3 ComputeSkyGradient(float3 dir) {
    float up = saturate(dir.y * 0.5f + 0.5f);
    float horizonFactor = pow(1.0f - abs(dir.y), 4.0f);
    float dayT = saturate((g_SunDir.y + 0.15f) / 0.55f);

    float3 dayZenith = float3(0.08f, 0.24f, 0.62f);
    float3 dayHorizon = float3(0.55f, 0.72f, 0.90f);
    float3 sunsetZenith = float3(0.12f, 0.13f, 0.34f);
    float3 sunsetHorizon = float3(0.95f, 0.42f, 0.18f);
    float3 nightZenith = float3(0.008f, 0.012f, 0.032f);
    float3 nightHorizon = float3(0.025f, 0.035f, 0.070f);

    float sunsetMask = saturate(1.0f - abs(g_SunDir.y) * 3.5f);
    float3 zenith = lerp(nightZenith, dayZenith, dayT);
    zenith = lerp(zenith, sunsetZenith, sunsetMask * 0.65f);
    float3 horizon = lerp(nightHorizon, dayHorizon, dayT);
    horizon = lerp(horizon, sunsetHorizon, sunsetMask * 0.85f);

    float3 sky = lerp(horizon, zenith, pow(saturate(dir.y), 0.55f));
    sky = lerp(sky, horizon, horizonFactor * 0.45f);
    if (dir.y < 0.0f) {
        sky = lerp(horizon * 0.45f, float3(0.03f, 0.03f, 0.04f), saturate(-dir.y * 2.5f));
    }

    float3 sunDir = SafeNormalize(g_SunDir);
    float sunCos = max(dot(dir, sunDir), 0.0f);
    float sunDisc = smoothstep(0.99935f, 0.99975f, sunCos);
    float sunGlow = pow(sunCos, 64.0f) * 0.7f + pow(sunCos, 8.0f) * 0.15f;
    sky += g_SunColor * g_SunIntensity * (sunDisc * 12.0f + sunGlow * 0.45f) * step(-0.08f, g_SunDir.y);
    return max(sky, 0.0f);
}

float3 TransformNormalToWorld(float3 localNormal) {
    // Handles non-uniform scaling accurately via transpose(inverse(World))
    float3x3 normalMat = transpose((float3x3)g_InvWorld);
    return SafeNormalize(mul(normalMat, localNormal));
}
)hlsl";

inline constexpr const char* kShadowShaderHLSL = R"hlsl(
struct StaticVSInput {
    float3 Position : POSITION;
    float3 Normal   : NORMAL;
    float2 TexCoord : TEXCOORD;
    float4 Color    : COLOR0;
};

struct SkinnedVSInput {
    float3 Position    : POSITION;
    float3 Normal      : NORMAL;
    float2 TexCoord    : TEXCOORD;
    float4 Color       : COLOR0;
    int4   BoneIDs     : BONEIDS;
    float4 BoneWeights : BONEWEIGHTS;
};

float4 VSStaticShadow(StaticVSInput input) : SV_POSITION {
    float4 worldPos = mul(g_World, float4(input.Position, 1.0f));
    return mul(g_LightSpaceMatrix, worldPos);
}

float4 VSSkinnedShadow(SkinnedVSInput input) : SV_POSITION {
    float4x4 skinMat = 0.0f;
    float totalW = 0.0f;
    [unroll]
    for (int i = 0; i < 4; ++i) {
        int id = input.BoneIDs[i];
        float w = input.BoneWeights[i];
        if (id >= 0 && id < 128 && w > 0.0f) {
            skinMat += g_BoneMatrices[id] * w;
            totalW += w;
        }
    }
    float4 localPos = (totalW > 0.001f)
        ? mul(skinMat / totalW, float4(input.Position, 1.0f))
        : float4(input.Position, 1.0f);
    float4 worldPos = mul(g_World, localPos);
    return mul(g_LightSpaceMatrix, worldPos);
}
)hlsl";

inline constexpr const char* kSkyboxShaderHLSL = R"hlsl(
struct VSInput {
    float3 Position : POSITION;
    float3 Normal   : NORMAL;
    float2 TexCoord : TEXCOORD;
    float4 Color    : COLOR0;
};

struct PSInput {
    float4 ClipPos  : SV_POSITION;
    float3 WorldDir : TEXCOORD0;
};

PSInput VSSkybox(VSInput input) {
    PSInput output;
    output.WorldDir = input.Position;
    float4 worldPos = float4(input.Position * 80.0f + g_CameraPos, 1.0f);
    float4 clipPos = mul(g_ViewProj, worldPos);
    output.ClipPos = clipPos.xyww;
    return output;
}

float4 PSSkybox(PSInput input) : SV_TARGET {
    float3 dir = SafeNormalize(input.WorldDir);
    float3 sky = ComputeSkyGradient(dir);
    return float4(sky, 1.0f);
}
)hlsl";

inline constexpr const char* kPbrShaderHLSL = R"hlsl(
struct StaticVSInput {
    float3 Position : POSITION;
    float3 Normal   : NORMAL;
    float2 TexCoord : TEXCOORD;
    float4 Color    : COLOR0;
};

struct SkinnedVSInput {
    float3 Position    : POSITION;
    float3 Normal      : NORMAL;
    float2 TexCoord    : TEXCOORD;
    float4 Color       : COLOR0;
    int4   BoneIDs     : BONEIDS;
    float4 BoneWeights : BONEWEIGHTS;
};

struct PSInput {
    float4 ClipPos       : SV_POSITION;
    float3 WorldPos      : TEXCOORD0;
    float3 WorldNormal   : TEXCOORD1;
    float2 TexCoord      : TEXCOORD2;
    float4 VertexColor   : COLOR0;
    float4 LightSpacePos : TEXCOORD3;
};

PSInput BuildPSInput(float4 localPos, float3 localNormal, float2 uv, float4 color) {
    PSInput output;
    float4 worldPos = mul(g_World, localPos);
    output.WorldPos = worldPos.xyz;
    output.WorldNormal = TransformNormalToWorld(localNormal);
    output.TexCoord = uv * max(g_UVScale, 0.001f);
    output.VertexColor = color;
    output.ClipPos = mul(g_ViewProj, worldPos);
    output.LightSpacePos = mul(g_LightSpaceMatrix, worldPos);
    return output;
}

PSInput VSPbrStatic(StaticVSInput input) {
    return BuildPSInput(float4(input.Position, 1.0f), input.Normal, input.TexCoord, input.Color);
}

PSInput VSPbrSkinned(SkinnedVSInput input) {
    float4x4 skinMat = 0.0f;
    float totalW = 0.0f;
    [unroll]
    for (int i = 0; i < 4; ++i) {
        int id = input.BoneIDs[i];
        float w = input.BoneWeights[i];
        if (id >= 0 && id < 128 && w > 0.0f) {
            skinMat += g_BoneMatrices[id] * w;
            totalW += w;
        }
    }
    float4 localPos = float4(input.Position, 1.0f);
    float3 localNorm = input.Normal;
    if (totalW > 0.001f) {
        float4x4 normSkin = skinMat / totalW;
        localPos = mul(normSkin, localPos);
        localNorm = mul((float3x3)normSkin, localNorm);
    }
    return BuildPSInput(localPos, SafeNormalize(localNorm), input.TexCoord, input.Color);
}

float4 SampleTriplanar(Texture2D tex, float3 worldPos, float3 worldNormal, float scale) {
    float3 w = abs(worldNormal);
    w = max(w - 0.2f, 0.0f);
    w /= max(w.x + w.y + w.z, 1e-5f);
    float4 cx = tex.Sample(g_LinearWrapSampler, worldPos.zy * scale);
    float4 cy = tex.Sample(g_LinearWrapSampler, worldPos.xz * scale);
    float4 cz = tex.Sample(g_LinearWrapSampler, worldPos.xy * scale);
    return cx * w.x + cy * w.y + cz * w.z;
}

float4 PSPbrMain(PSInput input) : SV_TARGET {
    float3 N = SafeNormalize(input.WorldNormal);
    float3 V = SafeNormalize(g_CameraPos - input.WorldPos);

    float4 texAlbedo;
    float3 texNormal;
    float4 texArm;
    if (g_UseTriplanar > 0.5f) {
        float s = max(g_UVScale, 0.01f) * 0.25f;
        texAlbedo = SampleTriplanar(g_AlbedoTex, input.WorldPos, N, s);
        texNormal = SampleTriplanar(g_NormalTex, input.WorldPos, N, s).xyz;
        texArm = SampleTriplanar(g_ArmTex, input.WorldPos, N, s);
    } else {
        texAlbedo = g_AlbedoTex.Sample(g_LinearWrapSampler, input.TexCoord);
        texNormal = g_NormalTex.Sample(g_LinearWrapSampler, input.TexCoord).xyz;
        texArm = g_ArmTex.Sample(g_LinearWrapSampler, input.TexCoord);
    }

    if (texAlbedo.a < 0.08f && g_Opacity >= 0.99f) discard;

    float3 vertexTint = (g_HasVertexColors > 0.5f) ? input.VertexColor.rgb : float3(1.0f, 1.0f, 1.0f);
    float3 albedo = texAlbedo.rgb * g_Albedo.rgb * vertexTint;

    // Terrain splatting / height tint modulation when vertex splat weights are present
    float splatSum = input.VertexColor.r + input.VertexColor.g + input.VertexColor.b + input.VertexColor.a;
    if (g_HasVertexColors > 1.5f && splatSum > 0.01f) {
        albedo = texAlbedo.rgb * lerp(g_Albedo.rgb, input.VertexColor.rgb, 0.82f);
    }

    // Screen-space derivative TBN for tangent-space normal maps
    float3 dp1 = ddx(input.WorldPos);
    float3 dp2 = ddy(input.WorldPos);
    float2 duv1 = ddx(input.TexCoord);
    float2 duv2 = ddy(input.TexCoord);
    float3 dp2perp = cross(dp2, N);
    float3 dp1perp = cross(N, dp1);
    float3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    float3 B = dp2perp * duv1.y + dp1perp * duv2.y;
    float invMax = rsqrt(max(dot(T, T), dot(B, B)) + 1e-8f);
    float3x3 TBN = float3x3(T * invMax, B * invMax, N);
    float3 tangentNormal = texNormal * 2.0f - 1.0f;
    if (length(tangentNormal) > 0.1f && abs(tangentNormal.z - 1.0f) > 0.02f) {
        N = SafeNormalize(mul(tangentNormal, TBN));
    }

    float ao = saturate(texArm.r * g_AO);
    float roughness = clamp(texArm.g * g_Roughness, 0.045f, 1.0f);
    float metallic = saturate(max(texArm.b, g_Metallic));
    // Fallback if default ARM (255,128,0) is bound and user set explicit scalar metallic/roughness:
    if (abs(texArm.g - 0.50196f) < 0.02f && texArm.b < 0.02f) {
        roughness = clamp(g_Roughness, 0.045f, 1.0f);
        metallic = saturate(g_Metallic);
    }

    float3 F0 = lerp(float3(0.04f, 0.04f, 0.04f), albedo, metallic);

    // Directional Sun Light
    float3 L = SafeNormalize(g_SunDir);
    float3 H = SafeNormalize(V + L);
    float NdotL = max(dot(N, L), 0.0f);
    float shadow = ComputeShadowPCF(input.LightSpacePos, N, L);

    float NDF = DistributionGGX(N, H, roughness);
    float G = GeometrySmith(N, V, L, roughness);
    float3 F = FresnelSchlick(max(dot(H, V), 0.0f), F0);
    float3 spec = (NDF * G * F) / max(4.0f * max(dot(N, V), 0.0f) * NdotL, 0.001f);
    float3 kD = (1.0f - F) * (1.0f - metallic);
    float3 sunRadiance = g_SunColor * g_SunIntensity;
    float3 lo = (kD * albedo / PI + spec) * sunRadiance * NdotL * shadow;

    // Point & Spot lights
    lo += ComputePointAndSpotLights(input.WorldPos, N, V, albedo, metallic, roughness, F0);

    // Hemisphere + Lumen Bounce + Fresnel IBL Reflection Approximation
    float3 R = reflect(-V, N);
    float3 skyEnv = ComputeSkyGradient(R);
    float3 fresnelIBL = FresnelSchlick(max(dot(N, V), 0.0f), F0);
    float hemi = N.y * 0.5f + 0.5f;
    float3 ambientGI = lerp(g_AmbientColor * (0.45f + g_LumenGroundBounce * 0.55f), g_AmbientColor * 1.35f, hemi);
    float3 lumenBounce = g_SunColor * g_SunIntensity * g_LumenBounceIntensity * 0.14f * (0.5f + 0.5f * hemi);
    float3 diffuseIBL = (1.0f - fresnelIBL) * (1.0f - metallic) * albedo * (ambientGI + lumenBounce);
    float3 specIBL = fresnelIBL * skyEnv * (1.0f - roughness * 0.78f);

    float3 emissive = g_EmissiveColor * g_EmissiveStrength;
    float3 color = (diffuseIBL + specIBL) * ao + lo + emissive;
    color = ApplyAtmosphericFog(color, input.WorldPos);

    return float4(max(color, 0.0f), g_Opacity * texAlbedo.a);
}
)hlsl";

inline constexpr const char* kFoliageShaderHLSL = R"hlsl(
struct VSInput {
    float3 Position   : POSITION;
    float3 Normal     : NORMAL;
    float2 TexCoord   : TEXCOORD;
    float4 ColorSway  : COLOR0;
};

struct PSInput {
    float4 ClipPos       : SV_POSITION;
    float3 WorldPos      : TEXCOORD0;
    float3 WorldNormal   : TEXCOORD1;
    float2 TexCoord      : TEXCOORD2;
    float3 LeafColor     : COLOR0;
    float4 LightSpacePos : TEXCOORD3;
};

PSInput VSFoliage(VSInput input) {
    PSInput output;
    float3 pos = input.Position;
    float swayWeight = input.TexCoord.y; // Tip bends more than base

    float gust = sin(g_Time * 2.1f + pos.x * 0.65f + pos.z * 0.45f)
               + 0.45f * cos(g_Time * 3.7f + pos.z * 1.1f);
    float windAmp = g_WindStrength * swayWeight * 0.16f;
    pos.x += gust * windAmp;
    pos.z += gust * windAmp * 0.55f;

    // Gentle player repulsion radius
    float3 toBlade = pos - g_PlayerPos;
    float dist = length(toBlade.xz);
    if (dist < 1.6f && dist > 0.001f) {
        float push = (1.0f - dist / 1.6f) * swayWeight * 0.45f;
        pos.xz += normalize(toBlade.xz) * push;
        pos.y -= push * 0.25f;
    }

    float4 worldPos = mul(g_World, float4(pos, 1.0f));
    output.WorldPos = worldPos.xyz;
    output.WorldNormal = SafeNormalize(mul((float3x3)g_World, input.Normal));
    output.TexCoord = input.TexCoord;
    output.LeafColor = input.ColorSway.rgb;
    output.ClipPos = mul(g_ViewProj, worldPos);
    output.LightSpacePos = mul(g_LightSpaceMatrix, worldPos);
    return output;
}

float4 PSFoliage(PSInput input) : SV_TARGET {
    float3 N = SafeNormalize(input.WorldNormal);
    float3 V = SafeNormalize(g_CameraPos - input.WorldPos);
    float3 L = SafeNormalize(g_SunDir);

    float heightShade = lerp(0.55f, 1.18f, saturate(input.TexCoord.y));
    float3 albedo = input.LeafColor * heightShade;
    float shadow = ComputeShadowPCF(input.LightSpacePos, N, L);

    float ndl = max(dot(N, L), 0.0f);
    float sss = pow(saturate(dot(V, -L)), 3.0f) * 0.55f * saturate(input.TexCoord.y);
    float3 lit = albedo * (g_AmbientColor * 1.1f + g_SunColor * g_SunIntensity * (ndl * 0.7f + 0.15f + sss) * shadow);
    lit += ComputePointAndSpotLights(input.WorldPos, N, V, albedo, 0.0f, 0.65f, float3(0.03f, 0.03f, 0.03f));
    lit = ApplyAtmosphericFog(lit, input.WorldPos);
    return float4(max(lit, 0.0f), 1.0f);
}
)hlsl";

inline constexpr const char* kWaterShaderHLSL = R"hlsl(
struct VSInput {
    float3 Position : POSITION;
    float3 Normal   : NORMAL;
    float2 TexCoord : TEXCOORD;
    float4 Color    : COLOR0;
};

struct PSInput {
    float4 ClipPos  : SV_POSITION;
    float3 WorldPos : TEXCOORD0;
    float3 Normal   : TEXCOORD1;
    float2 TexCoord : TEXCOORD2;
};

PSInput VSWater(VSInput input) {
    PSInput output;
    float4 worldPos = mul(g_World, float4(input.Position, 1.0f));
    float t = g_Time;
    float w1 = sin(worldPos.x * 0.35f + t * 1.8f) * cos(worldPos.z * 0.25f + t * 1.3f);
    float w2 = sin((worldPos.x + worldPos.z) * 0.65f - t * 2.4f);
    float waveH = w1 * 0.06f + w2 * 0.025f;
    worldPos.y += waveH;

    float dx = 0.35f * 0.06f * cos(worldPos.x * 0.35f + t * 1.8f) * cos(worldPos.z * 0.25f + t * 1.3f)
             + 0.65f * 0.025f * cos((worldPos.x + worldPos.z) * 0.65f - t * 2.4f);
    float dz = -0.25f * 0.06f * sin(worldPos.x * 0.35f + t * 1.8f) * sin(worldPos.z * 0.25f + t * 1.3f)
             + 0.65f * 0.025f * cos((worldPos.x + worldPos.z) * 0.65f - t * 2.4f);

    output.WorldPos = worldPos.xyz;
    output.Normal = SafeNormalize(float3(-dx, 1.0f, -dz));
    output.TexCoord = input.TexCoord;
    output.ClipPos = mul(g_ViewProj, worldPos);
    return output;
}

float4 PSWater(PSInput input) : SV_TARGET {
    float2 uv1 = input.TexCoord * 8.0f + float2(g_Time * 0.025f, g_Time * 0.018f);
    float2 uv2 = input.TexCoord * 13.0f - float2(g_Time * 0.019f, -g_Time * 0.027f);
    float3 n1 = g_NormalTex.Sample(g_LinearWrapSampler, uv1).xyz * 2.0f - 1.0f;
    float3 n2 = g_NormalTex.Sample(g_LinearWrapSampler, uv2).xyz * 2.0f - 1.0f;
    float3 waveTangent = SafeNormalize(n1 + n2);
    float3 N = SafeNormalize(input.Normal + float3(waveTangent.x * 0.22f, 0.0f, waveTangent.y * 0.22f));

    float3 V = SafeNormalize(g_CameraPos - input.WorldPos);
    float3 L = SafeNormalize(g_SunDir);
    float3 R = reflect(-V, N);
    float3 H = SafeNormalize(V + L);

    float fresnel = 0.03f + 0.97f * pow(saturate(1.0f - max(dot(N, V), 0.0f)), 5.0f);
    float3 reflection = ComputeSkyGradient(R);
    float3 deepColor = g_Albedo.rgb * 0.16f;
    float3 shallowColor = g_Albedo.rgb * 0.55f + float3(0.03f, 0.18f, 0.22f);
    float3 waterBase = lerp(deepColor, shallowColor, fresnel * 0.45f);

    float spec = pow(max(dot(N, H), 0.0f), 220.0f) * g_SunIntensity * 2.8f;
    float3 color = lerp(waterBase, reflection, saturate(fresnel * 0.9f)) + g_SunColor * spec;
    color = ApplyAtmosphericFog(color, input.WorldPos);
    float alpha = saturate(g_Opacity * (0.68f + fresnel * 0.30f));
    return float4(max(color, 0.0f), alpha);
}
)hlsl";

inline constexpr const char* kDecalShaderHLSL = R"hlsl(
struct VSInput {
    float3 Position : POSITION;
    float3 Normal   : NORMAL;
    float2 TexCoord : TEXCOORD;
    float4 Color    : COLOR0;
};

struct PSInput {
    float4 ClipPos : SV_POSITION;
};

PSInput VSDecal(VSInput input) {
    PSInput output;
    float4 worldPos = mul(g_World, float4(input.Position, 1.0f));
    output.ClipPos = mul(g_ViewProj, worldPos);
    return output;
}

float4 PSDecal(PSInput input) : SV_TARGET {
    float2 screenUV = input.ClipPos.xy * g_InvViewportSize;
    float depth = g_ShadowOrDepthTex.SampleLevel(g_LinearClampSampler, screenUV, 0).r;
    if (depth >= 0.9999f) discard;

    float2 ndcXY = float2(screenUV.x * 2.0f - 1.0f, (1.0f - screenUV.y) * 2.0f - 1.0f);
    float4 worldH = mul(g_InvViewProj, float4(ndcXY, depth, 1.0f));
    float3 worldPos = worldH.xyz / max(abs(worldH.w), 1e-5f);

    float3 localPos = mul(g_InvWorld, float4(worldPos, 1.0f)).xyz;
    if (abs(localPos.x) > 0.5f || abs(localPos.y) > 0.5f || abs(localPos.z) > 0.5f) discard;

    float2 decalUV = (localPos.xz + 0.5f) * max(g_UVScale, 0.01f);
    float4 tex = g_AlbedoTex.Sample(g_LinearWrapSampler, decalUV);
    float fade = saturate((0.5f - abs(localPos.y)) * 5.0f);
    float alpha = tex.a * g_Albedo.a * g_Opacity * fade;
    if (alpha < 0.01f) discard;

    float3 color = tex.rgb * g_Albedo.rgb + g_EmissiveColor * g_EmissiveStrength;
    color = ApplyAtmosphericFog(color, worldPos);
    return float4(max(color, 0.0f), alpha);
}
)hlsl";

inline constexpr const char* kBillboardShaderHLSL = R"hlsl(
struct VSInput {
    float3 Position : POSITION;
    float2 TexCoord : TEXCOORD;
    float4 Color    : COLOR0;
};

struct PSInput {
    float4 ClipPos  : SV_POSITION;
    float2 TexCoord : TEXCOORD0;
    float4 Color    : COLOR0;
};

PSInput VSBillboard(VSInput input) {
    PSInput output;
    output.ClipPos = mul(g_ViewProj, float4(input.Position, 1.0f));
    output.TexCoord = input.TexCoord;
    output.Color = input.Color;
    return output;
}

float4 PSBillboardParticle(PSInput input) : SV_TARGET {
    float2 centered = input.TexCoord * 2.0f - 1.0f;
    float distSq = dot(centered, centered);
    if (distSq > 1.0f) discard;
    float radial = exp(-distSq * 3.4f);
    float4 tex = g_AlbedoTex.Sample(g_LinearClampSampler, input.TexCoord);
    float3 col = input.Color.rgb * tex.rgb * (1.0f + g_EmissiveStrength);
    return float4(col * radial, input.Color.a * tex.a * radial);
}

float4 PSBillboardGaussian(PSInput input) : SV_TARGET {
    float2 centered = input.TexCoord * 2.0f - 1.0f;
    float r2 = dot(centered, centered);
    if (r2 > 1.0f) discard;
    float weight = exp(-r2 * 4.5f) * input.Color.a;
    if (weight < 0.005f) discard;
    return float4(input.Color.rgb, weight);
}
)hlsl";

inline constexpr const char* kPostProcessShaderHLSL = R"hlsl(
cbuffer PostProcessConstants : register(b0) {
    float2 g_TexelSize;
    float2 g_ViewportSizePP;
    float g_Exposure;
    float g_Gamma;
    float g_BloomThreshold;
    float g_BloomIntensity;
    int g_TonemapperType;
    float g_VignetteIntensity;
    float g_ChromaticAberration;
    float g_Saturation;
    float g_Contrast;
    int g_EnableBloom;
    int g_EnableVignette;
    int g_EnableCA;
};

Texture2D g_SourceTex : register(t0);
Texture2D g_BloomTex  : register(t1);
SamplerState g_LinearClamp : register(s0);

struct FullscreenVSOut {
    float4 ClipPos : SV_POSITION;
    float2 UV      : TEXCOORD0;
};

FullscreenVSOut VSFullscreen(uint vertexID : SV_VertexID) {
    FullscreenVSOut output;
    float2 uv = float2((vertexID << 1) & 2, vertexID & 2);
    output.UV = uv;
    output.ClipPos = float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, 0.0f, 1.0f);
    return output;
}

float3 ACESFilm(float3 x) {
    float a = 2.51f;
    float b = 0.03f;
    float c = 2.43f;
    float d = 0.59f;
    float e = 0.14f;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

float3 Reinhard(float3 x) {
    return x / (1.0f + x);
}

float3 Uncharted2Partial(float3 x) {
    float A = 0.15f, B = 0.50f, C = 0.10f, D = 0.20f, E = 0.02f, F = 0.30f;
    return ((x * (A * x + C * B) + D * E) / (x * (A * x + B) + D * F)) - E / F;
}

float3 Uncharted2(float3 x) {
    return saturate(Uncharted2Partial(x * 2.0f) / Uncharted2Partial(float3(11.2f, 11.2f, 11.2f)));
}

float3 AgXDefaultContrastApprox(float3 x) {
    float3 x2 = x * x;
    float3 x4 = x2 * x2;
    return + 15.5f   * x4 * x2
           - 40.14f  * x4 * x
           + 31.96f  * x4
           - 6.868f  * x2 * x
           + 0.4298f * x2
           + 0.1191f * x
           - 0.00232f;
}

float3 AgXFilm(float3 val) {
    static const float3x3 agxMat = float3x3(
        0.842479062253094f,  0.0784335999999992f, 0.0792237451477643f,
        0.0423282422610123f, 0.878468636469772f,  0.0791661274605434f,
        0.0423756549057051f, 0.0784336f,          0.879142973793104f
    );
    static const float3x3 agxMatInv = float3x3(
         1.19687900512017f,   -0.0980208811401368f, -0.0990297440797205f,
        -0.0528968517574562f,  1.15190312990417f,   -0.0989611768448433f,
        -0.0529716355144438f, -0.0980434501171241f,  1.15107367264116f
    );
    const float minEv = -12.47393f;
    const float maxEv =   4.026069f;
    val = max(val, float3(1e-6f, 1e-6f, 1e-6f));
    val = mul(agxMat, val);
    val = clamp(log2(max(val, float3(1e-6f, 1e-6f, 1e-6f))), minEv, maxEv);
    val = (val - minEv) / (maxEv - minEv);
    val = AgXDefaultContrastApprox(val);
    val = mul(agxMatInv, val);
    val = pow(max(val, 0.0f), 2.2f);
    float luma = dot(val, float3(0.2126f, 0.7152f, 0.0722f));
    val = pow(max(val, 0.0f), 1.14f);
    luma = pow(max(luma, 0.0f), 1.14f);
    val = lerp(float3(luma, luma, luma), val, 1.16f);
    return saturate(val);
}

float4 PSBloomExtract(FullscreenVSOut input) : SV_TARGET {
    float3 hdr = g_SourceTex.Sample(g_LinearClamp, input.UV).rgb;
    float lum = dot(hdr, float3(0.2126f, 0.7152f, 0.0722f));
    float soft = saturate((lum - g_BloomThreshold) / max(g_BloomThreshold * 0.5f, 0.15f));
    float contrib = max(lum - g_BloomThreshold, 0.0f) * soft / max(lum, 1e-4f);
    return float4(min(hdr * contrib, float3(12.0f, 12.0f, 12.0f)), 1.0f);
}

float4 PSBloomBlur(FullscreenVSOut input) : SV_TARGET {
    static const float weights[5] = { 0.227027f, 0.1945946f, 0.1216216f, 0.054054f, 0.016216f };
    float3 sum = g_SourceTex.Sample(g_LinearClamp, input.UV).rgb * weights[0];
    [unroll]
    for (int i = 1; i < 5; ++i) {
        float2 off = g_TexelSize * (float)i * 1.4f;
        sum += g_SourceTex.Sample(g_LinearClamp, input.UV + off).rgb * weights[i];
        sum += g_SourceTex.Sample(g_LinearClamp, input.UV - off).rgb * weights[i];
    }
    return float4(sum, 1.0f);
}

float4 PSTonemapComposite(FullscreenVSOut input) : SV_TARGET {
    float2 uv = input.UV;
    float3 hdr;
    if (g_EnableCA != 0 && g_ChromaticAberration > 0.0001f) {
        float2 dir = (uv - 0.5f) * g_ChromaticAberration * 0.012f;
        hdr.r = g_SourceTex.Sample(g_LinearClamp, uv + dir).r;
        hdr.g = g_SourceTex.Sample(g_LinearClamp, uv).g;
        hdr.b = g_SourceTex.Sample(g_LinearClamp, uv - dir).b;
    } else {
        hdr = g_SourceTex.Sample(g_LinearClamp, uv).rgb;
    }

    if (g_EnableBloom != 0 && g_BloomIntensity > 0.0001f) {
        float3 bloom = g_BloomTex.Sample(g_LinearClamp, uv).rgb;
        hdr += bloom * g_BloomIntensity;
    }

    hdr *= max(g_Exposure, 0.05f);

    float3 ldr;
    if (g_TonemapperType == 0) {
        ldr = ACESFilm(hdr);
    } else if (g_TonemapperType == 1) {
        ldr = Reinhard(hdr);
    } else if (g_TonemapperType == 2) {
        ldr = Uncharted2(hdr);
    } else if (g_TonemapperType == 4) {
        ldr = AgXFilm(hdr);
    } else {
        ldr = saturate(hdr);
    }

    // Contrast & Saturation in linear-mapped LDR before gamma
    float lum = dot(ldr, float3(0.2126f, 0.7152f, 0.0722f));
    ldr = lerp(float3(lum, lum, lum), ldr, max(g_Saturation, 0.0f));
    ldr = saturate((ldr - 0.5f) * max(g_Contrast, 0.0f) + 0.5f);

    if (g_EnableVignette != 0 && g_VignetteIntensity > 0.0001f) {
        float2 centered = uv - 0.5f;
        centered.x *= g_ViewportSizePP.x / max(g_ViewportSizePP.y, 1.0f);
        float vig = 1.0f - dot(centered, centered) * g_VignetteIntensity * 1.4f;
        ldr *= saturate(vig);
    }

    ldr = pow(max(ldr, 1e-6f), 1.0f / max(g_Gamma, 0.1f));
    return float4(ldr, 1.0f);
}
)hlsl";

} // namespace Hela::RHI::D3D12
