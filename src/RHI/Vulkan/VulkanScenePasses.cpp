#include "VulkanDevice.h"
#include "../../Scene/Scene.h"
#include "../../Scene/Components.h"
#include "../../Renderer/Camera.h"
#include "../../Renderer/Renderer.h"
#include "../../Renderer/Model.h"
#include "../../Renderer/Texture.h"
#include "../../Asset/MaterialAsset.h"
#include "../../Renderer/Character.h"
#include "../../Renderer/Terrain.h"
#include "../../Renderer/Foliage.h"
#include "../../Renderer/Water.h"
#include "../../Renderer/ParticleSystem.h"
#include "../../Renderer/SpellSystem.h"
#include "../../Renderer/GaussianSplatting.h"
#include "../../Renderer/PostProcessing.h"
#include "../../Renderer/FSRSystem.h"
#include "../../Renderer/MeshOptimizer.h"
#include "../../Renderer/LightProbeVolume.h"
#include "../../Core/JobSystem.h"
#include "../../Core/HelaProfile.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <vector>

namespace Hela::RHI::Vulkan {

namespace {

bool IsStandaloneRoughnessPathVK(const std::string& path) {
    if (path.empty()) return false;
    std::string lower = path;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (lower.find("_arm") != std::string::npos ||
        lower.find("_orm") != std::string::npos ||
        lower.find("metallicroughness") != std::string::npos ||
        lower.find("metallic_roughness") != std::string::npos) {
        return false;
    }
    return lower.find("_rough") != std::string::npos ||
           lower.find("roughness") != std::string::npos;
}

// Vulkan cubemap face directions & ups verified to match FaceUVToDir() with positive viewport height
constexpr std::array<Vec3, 6> kCubeFaceDirsVK = {{
    { 1.0f,  0.0f,  0.0f}, {-1.0f,  0.0f,  0.0f},
    { 0.0f,  1.0f,  0.0f}, { 0.0f, -1.0f,  0.0f},
    { 0.0f,  0.0f,  1.0f}, { 0.0f,  0.0f, -1.0f}
}};
constexpr std::array<Vec3, 6> kCubeFaceUpsVK = {{
    { 0.0f, -1.0f,  0.0f}, { 0.0f, -1.0f,  0.0f},
    { 0.0f,  0.0f,  1.0f}, { 0.0f,  0.0f, -1.0f},
    { 0.0f, -1.0f,  0.0f}, { 0.0f, -1.0f,  0.0f}
}};

Mat4 BuildPerspectiveVK(float fovYRadians, float aspect, float zNear, float zFar) noexcept {
    Mat4 r;
    std::memset(r.m, 0, sizeof(r.m));
    const float safeAspect = std::max(aspect, 0.01f);
    const float tanHalfFov = std::tan(fovYRadians * 0.5f);
    r.m[0] = 1.0f / (safeAspect * tanHalfFov);
    r.m[5] = 1.0f / tanHalfFov;
    r.m[10] = -zFar / (zFar - zNear);
    r.m[11] = -1.0f;
    r.m[14] = -(zFar * zNear) / (zFar - zNear);
    return r;
}

Mat4 BuildOrthoVK(float left, float right, float bottom, float top, float zNear, float zFar) noexcept {
    Mat4 r = Mat4::Identity();
    r.m[0] = 2.0f / (right - left);
    r.m[5] = 2.0f / (top - bottom);
    r.m[10] = -1.0f / (zFar - zNear);
    r.m[12] = -(right + left) / (right - left);
    r.m[13] = -(top + bottom) / (top - bottom);
    r.m[14] = -zNear / (zFar - zNear);
    return r;
}

bool InvertMatrix4x4(const Mat4& in, Mat4& out) noexcept {
    const float* m = in.m;
    float inv[16];

    inv[0] = m[5]  * m[10] * m[15] - m[5]  * m[11] * m[14] - m[9]  * m[6]  * m[15] +
             m[9]  * m[7]  * m[14] + m[13] * m[6]  * m[11] - m[13] * m[7]  * m[10];
    inv[4] = -m[4]  * m[10] * m[15] + m[4]  * m[11] * m[14] + m[8]  * m[6]  * m[15] -
              m[8]  * m[7]  * m[14] - m[12] * m[6]  * m[11] + m[12] * m[7]  * m[10];
    inv[8] = m[4]  * m[9] * m[15] - m[4]  * m[11] * m[13] - m[8]  * m[5] * m[15] +
             m[8]  * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4]  * m[9] * m[14] + m[4]  * m[10] * m[13] + m[8]  * m[5] * m[14] -
               m[8]  * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];

    inv[1] = -m[1]  * m[10] * m[15] + m[1]  * m[11] * m[14] + m[9]  * m[2] * m[15] -
              m[9]  * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    inv[5] = m[0]  * m[10] * m[15] - m[0]  * m[11] * m[14] - m[8]  * m[2] * m[15] +
             m[8]  * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    inv[9] = -m[0]  * m[9] * m[15] + m[0]  * m[11] * m[13] + m[8]  * m[1] * m[15] -
              m[8]  * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    inv[13] = m[0]  * m[9] * m[14] - m[0]  * m[10] * m[13] - m[8]  * m[1] * m[14] +
              m[8]  * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];

    inv[2] = m[1]  * m[6] * m[15] - m[1]  * m[7] * m[14] - m[5]  * m[2] * m[15] +
             m[5]  * m[3] * m[14] + m[13] * m[2] * m[7]  - m[13] * m[3] * m[6];
    inv[6] = -m[0]  * m[6] * m[15] + m[0]  * m[7] * m[14] + m[4]  * m[2] * m[15] -
              m[4]  * m[3] * m[14] - m[12] * m[2] * m[7]  + m[12] * m[3] * m[6];
    inv[10] = m[0]  * m[5] * m[15] - m[0]  * m[7] * m[13] - m[4]  * m[1] * m[15] +
              m[4]  * m[3] * m[13] + m[12] * m[1] * m[7]  - m[12] * m[3] * m[5];
    inv[14] = -m[0]  * m[5] * m[14] + m[0]  * m[6] * m[13] + m[4]  * m[1] * m[14] -
               m[4]  * m[2] * m[13] - m[12] * m[1] * m[6]  + m[12] * m[2] * m[5];

    inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] -
              m[5] * m[3] * m[10] - m[9] * m[2] * m[7]  + m[9] * m[3] * m[6];
    inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] +
             m[4] * m[3] * m[10] + m[8] * m[2] * m[7]  - m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9]  + m[4] * m[1] * m[11] -
               m[4] * m[3] * m[9]  - m[8] * m[1] * m[7]  + m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9]  - m[4] * m[1] * m[10] +
              m[4] * m[2] * m[9]  + m[8] * m[1] * m[6]  - m[8] * m[2] * m[5];

    float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    if (std::fabs(det) < 1e-8f) {
        out = Mat4::Identity();
        return false;
    }
    const float invDet = 1.0f / det;
    for (int i = 0; i < 16; ++i) {
        out.m[i] = inv[i] * invDet;
    }
    return true;
}

Vec3 GetMaterialPresetColor(PBRMaterialType type) noexcept {
    switch (type) {
        case PBRMaterialType::FloorCobblestone:   return {0.55f, 0.56f, 0.58f};
        case PBRMaterialType::RelicCyberGold:     return {0.95f, 0.78f, 0.34f};
        case PBRMaterialType::PillarMarble:       return {0.88f, 0.87f, 0.84f};
        case PBRMaterialType::TeakWood:           return {0.48f, 0.33f, 0.21f};
        default:                                  return {0.82f, 0.82f, 0.85f};
    }
}

Vec3 MulVec3(const Vec3& a, const Vec3& b) noexcept {
    return { a.x * b.x, a.y * b.y, a.z * b.z };
}

Vec3 SrgbToLinearVec3(const Vec3& c) noexcept {
    auto ch = [](float v) noexcept -> float {
        if (v <= 0.0f) return 0.0f;
        return (v <= 0.04045f) ? (v / 12.92f) : std::pow((v + 0.055f) / 1.055f, 2.4f);
    };
    return { ch(c.x), ch(c.y), ch(c.z) };
}

float HaltonSeq(uint32_t index, uint32_t base) noexcept {
    float f = 1.0f;
    float r = 0.0f;
    uint32_t i = index;
    while (i > 0u) {
        f /= static_cast<float>(base);
        r += f * static_cast<float>(i % base);
        i /= base;
    }
    return r;
}

Vec4 ComputeOrthoTangent(const Vec3& n) noexcept {
    Vec3 fallback = (std::fabs(n.y) < 0.99f) ? Vec3(0.0f, 1.0f, 0.0f) : Vec3(1.0f, 0.0f, 0.0f);
    Vec3 t = Vec3::Cross(fallback, n).Normalized();
    return Vec4(t.x, t.y, t.z, 1.0f);
}

Mat4 BuildSnappedShadowCascade(const Vec3& sunDir, const Vec3& target, float extent, uint32_t mapSize) noexcept {
    const Vec3 up = (std::fabs(sunDir.y) > 0.95f) ? Vec3(0.0f, 0.0f, 1.0f) : Vec3(0.0f, 1.0f, 0.0f);
    const Mat4 baseView = Mat4::LookAt(sunDir * 90.0f, Vec3(0.0f, 0.0f, 0.0f), up);
    const float worldUnitsPerTexel = (extent * 2.0f) / static_cast<float>(std::max(1u, mapSize));
    Vec3 lv = baseView.TransformPoint(target);
    lv.x = std::floor(lv.x / worldUnitsPerTexel) * worldUnitsPerTexel;
    lv.y = std::floor(lv.y / worldUnitsPerTexel) * worldUnitsPerTexel;
    const Mat4 ortho = BuildOrthoVK(lv.x - extent, lv.x + extent, lv.y - extent, lv.y + extent, 1.0f, 220.0f);
    return ortho * baseView;
}

void ComputeAtmosphereVK(float tod, float sunMult, float sunAzimuthDeg,
                         Vec3& outSunDir, Vec3& outSunColor, float& outSunIntensity,
                         Vec3& outAmbient, Vec3& outZenith, Vec3& outHorizon, Vec3& outFogTint) noexcept {
    const float sunAngle = ((tod - 6.0f) / 24.0f) * 2.0f * PI;
    outSunDir = Vec3(std::cos(sunAngle), std::sin(sunAngle), 0.35f).Normalized();
    if (std::fabs(sunAzimuthDeg) > 0.001f) {
        const float azRad = ToRadians(sunAzimuthDeg);
        const float c = std::cos(azRad);
        const float s = std::sin(azRad);
        const float rx = outSunDir.x * c - outSunDir.z * s;
        const float rz = outSunDir.x * s + outSunDir.z * c;
        outSunDir.x = rx;
        outSunDir.z = rz;
    }

    if (outSunDir.y >= 0.05f) {
        const float elev = std::clamp(outSunDir.y, 0.05f, 1.0f);
        const float warm = std::pow(1.0f - elev, 1.75f);
        outSunColor = Vec3(1.0f, 0.94f - warm * 0.36f, 0.85f - warm * 0.56f);
        outSunIntensity = (2.15f + elev * 1.40f) * sunMult;
        outAmbient = Vec3(0.24f, 0.30f, 0.42f) * (0.5f + 0.5f * elev);
        outZenith = Vec3(0.08f, 0.25f, 0.62f) * (1.0f - warm * 0.45f) + Vec3(0.18f, 0.12f, 0.28f) * (warm * 0.45f);
        outHorizon = Vec3(0.45f, 0.68f, 0.92f) * (1.0f - warm * 0.65f) + Vec3(0.95f, 0.48f, 0.22f) * (warm * 0.65f);
        outFogTint = outHorizon;
    } else if (outSunDir.y > -0.15f) {
        outSunDir = Vec3(outSunDir.x, 0.14f, outSunDir.z).Normalized();
        outSunColor = Vec3(0.98f, 0.48f, 0.24f);
        outSunIntensity = 1.25f * sunMult;
        outAmbient = Vec3(0.16f, 0.14f, 0.22f);
        outZenith = Vec3(0.06f, 0.09f, 0.24f);
        outHorizon = Vec3(0.68f, 0.34f, 0.24f);
        outFogTint = Vec3(0.42f, 0.28f, 0.32f);
    } else {
        // Moonlit night
        outSunDir = Vec3(-0.35f, 0.58f, -0.45f).Normalized();
        outSunColor = Vec3(0.55f, 0.68f, 0.96f);
        outSunIntensity = 0.72f * sunMult;
        outAmbient = Vec3(0.09f, 0.12f, 0.22f);
        outZenith = Vec3(0.015f, 0.025f, 0.07f);
        outHorizon = Vec3(0.06f, 0.10f, 0.20f);
        outFogTint = Vec3(0.05f, 0.08f, 0.16f);
    }
}

struct VulkanFrustumPlane {
    Vec3 Normal;
    float Distance = 0.0f;
};

std::array<VulkanFrustumPlane, 6> ExtractFrustumPlanesVK(const Mat4& vp) noexcept {
    // Column-major Mat4::m[col*4 + row]: row r is (m[r], m[4+r], m[8+r], m[12+r])
    auto makePlane = [](float a, float b, float c, float d) -> VulkanFrustumPlane {
        const float len = std::sqrt(a * a + b * b + c * c);
        if (len < 1e-6f) return {{0.0f, 1.0f, 0.0f}, 1e6f};
        const float inv = 1.0f / len;
        return {{a * inv, b * inv, c * inv}, d * inv};
    };
    const float r0x = vp.m[0], r0y = vp.m[4], r0z = vp.m[8],  r0w = vp.m[12];
    const float r1x = vp.m[1], r1y = vp.m[5], r1z = vp.m[9],  r1w = vp.m[13];
    const float r2x = vp.m[2], r2y = vp.m[6], r2z = vp.m[10], r2w = vp.m[14];
    const float r3x = vp.m[3], r3y = vp.m[7], r3z = vp.m[11], r3w = vp.m[15];
    return {{
        makePlane(r3x + r0x, r3y + r0y, r3z + r0z, r3w + r0w), // Left
        makePlane(r3x - r0x, r3y - r0y, r3z - r0z, r3w - r0w), // Right
        makePlane(r3x + r1x, r3y + r1y, r3z + r1z, r3w + r1w), // Bottom
        makePlane(r3x - r1x, r3y - r1y, r3z - r1z, r3w - r1w), // Top
        makePlane(r2x,       r2y,       r2z,       r2w),       // Near (VK depth [0, 1])
        makePlane(r3x - r2x, r3y - r2y, r3z - r2z, r3w - r2w)  // Far
    }};
}

bool IsSphereInFrustumVK(const std::array<VulkanFrustumPlane, 6>& planes, const Vec3& center, float radius) noexcept {
    for (const auto& p : planes) {
        if (Vec3::Dot(p.Normal, center) + p.Distance < -radius) {
            return false;
        }
    }
    return true;
}

struct VulkanDrawItem {
    const VulkanGpuMesh* Mesh = nullptr;
    Mat4 Model = Mat4::Identity();
    Vec3 AlbedoTint = {1.0f, 1.0f, 1.0f};
    float Emissive = 0.0f;
    float Metallic = 0.0f;
    float Roughness = 0.55f;
    float AO = 1.0f;
    float UVScale = 1.0f;
    float Mode = 0.0f;         // 0=mesh, 1=terrain, 2=skinned, 3=triplanar, 6=animeCel, 7=animeFoliage
    float AlphaCutout = 0.0f;  // <=0.005 off, else alpha cutoff threshold
    float TextureMask = 0.0f;  // bit0=albedo, bit1=normal, bit2=arm, bit3=shade, bit4=matcap
    float Opacity = 1.0f;
    float TriplanarScale = 1.0f;
    float ClearCoat = 0.0f;
    float ClearCoatRoughness = 0.1f;
    float Anisotropy = 0.0f;
    float SSSStrength = 0.0f;
    uint8_t AlphaMode = 0;     // 0=Opaque, 1=Mask, 2=Blend
    int RenderQueueOffset = 0;
    uint32_t MaterialIndex = 0;
    uint8_t OutlineWidthMode = 0; // 0=None, 1=WorldCoordinates, 2=ScreenCoordinates
    float OutlineWidthFactor = 0.0f;
    Vec3 OutlineColor = {0.0f, 0.0f, 0.0f};
    float OutlineLightingMix = 1.0f;
    Vec3 ShadeColor = {0.75f, 0.75f, 0.85f};
    float ShadingShift = 0.0f;
    float ShadingToony = 0.9f;
    Vec3 RimColor = {0.0f, 0.0f, 0.0f};
    float RimFresnelPower = 5.0f;
    float RimLightingMix = 1.0f;
    float RimLift = 0.0f;
    Vec3 MatcapFactor = {0.0f, 0.0f, 0.0f};
    float BaseColorAlpha = 1.0f;
    float GiEqualization = 0.9f;
    uint32_t AnimeFlags = 0;   // bit0=Face, bit1=Hair, bit2=Eye, bit3=Skin
    Vec3 HeadForward = {0.0f, 0.0f, 0.0f};
    bool CastsShadow = true;
    bool ShadowOnly = false;
    bool VisibleInMainView = true;
    uint32_t SelectedLod = 0;
    int SecondaryLod = -1;
    float LodCrossfade = 0.0f;
    float LodDither = 0.0f;
    float DistSq = 0.0f;
    bool ReplacedByImpostor = false;
    bool ImpostorCrossfading = false;
    float ImpostorFade = 0.0f;
    uint64_t ObjKey = 0;
    uint64_t ModelEntityKey = 0;
    const Hela::Model* SourceModel = nullptr;
    Vec3 ModelLocalCenter = {0.0f, 0.0f, 0.0f};
    float ModelBoundingRadius = 1.0f;
    Vec3 EntityTint = {1.0f, 1.0f, 1.0f};
    uint32_t InstanceDataIdx = 0xFFFFFFFFu;
    Vec3 WorldCenter = {0.0f, 0.0f, 0.0f};
    float WorldRadius = 1.0f;
    float MaxWorldScale = 1.0f;
    VkDescriptorSet MaterialSet = VK_NULL_HANDLE;
    uint32_t BoneOffset = 0;      // byte offset into BoneSSBO & PrevBoneSSBO
    uint32_t ObjExtraIndex = 0;   // index into ObjectExtraSSBO.prevModels[4096]
    VkImageView AlbedoView = VK_NULL_HANDLE;
    VkImageView NormalView = VK_NULL_HANDLE;
    VkImageView ArmView = VK_NULL_HANDLE;
    VkImageView ShadeView = VK_NULL_HANDLE;
    VkImageView MatcapView = VK_NULL_HANDLE;
};

struct VulkanPointShadowCandidate {
    uint32_t EntityID = 0;
    int ClusterSlot = -1;
    Vec3 Position = {0.0f, 0.0f, 0.0f};
    float Radius = 8.0f;
    float SourceRadius = 0.18f;
    float Priority = 0.0f;
};

struct VulkanSplatEntityEntry {
    const EntityRecord* Rec = nullptr;
    Mat4 World;
    float DistSq = 0.0f;
};

struct VulkanMeshletDrawRange {
    uint32_t Offset = 0;
    uint32_t Count = 0;
};

struct VulkanAutoBatch {
    VkBuffer VertexBuffer = VK_NULL_HANDLE;
    VkBuffer IndexBuffer = VK_NULL_HANDLE;
    uint32_t IndexCount = 0;
    VkDescriptorSet MaterialSet = VK_NULL_HANDLE;
    uint32_t FirstVisSlot = 0;
    uint32_t InstanceCount = 0;
    uint32_t StartCursor = 0; // start offset into sorted index array
    float MinDistSq = 0.0f;
    bool IsMasked = false;
};

struct VulkanImpostorBatch {
    VkDescriptorSet FallbackMatSet = VK_NULL_HANDLE;
    uint32_t FirstInstance = 0;
    uint32_t InstanceCount = 0;
};

struct VulkanBlendEntry {
    const VulkanDrawItem* Item = nullptr;
    bool IsSkinned = false;
    float DistSq = 0.0f;
};

struct VulkanMatCacheSlot {
    uint32_t Generation = 0;
    uint32_t MaterialSlot = 0;
    uint64_t Hash = 0;
};

struct VulkanImpostorEntitySlot {
    uint32_t Generation = 0;
    uint64_t Key = 0;
};

uint64_t HashMaterialGpuVK(const VulkanMaterialGpu& gpu) noexcept {
    const uint64_t* words = reinterpret_cast<const uint64_t*>(&gpu);
    constexpr size_t kWordCount = sizeof(VulkanMaterialGpu) / sizeof(uint64_t);
    uint64_t h = 14695981039346656037ull;
    for (size_t i = 0; i < kWordCount; ++i) {
        h ^= words[i];
        h *= 1099511628211ull;
    }
    return h;
}

struct VulkanAnimeOverride {
    uint8_t ShadingModel = 0; // 0=PBR, 6=AnimeCel, 7=AnimeFoliage
    uint8_t AlphaMode = 0;    // 0=Opaque, 1=Mask, 2=Blend
    float AlphaCutoff = 0.5f;
    bool DoubleSided = false;
    Vec3 ShadeColor = {0.85f, 0.78f, 0.82f};
    float ShadingShift = -0.1f;
    float ShadingToony = 0.9f;
    Vec3 RimColor = {0.0f, 0.0f, 0.0f};
    float RimPower = 3.0f;
    float RimLift = 0.1f;
    uint8_t OutlineWidthMode = 1; // 0=None, 1=World, 2=Screen
    float OutlineWidth = 0.0f;
    Vec3 OutlineColor = {0.05f, 0.04f, 0.06f};
    float OutlineLightingMix = 1.0f;
    float GiEqualization = 0.9f;
    Vec3 MatcapFactor = {1.0f, 1.0f, 1.0f};
    std::string ShadeMapPath;
    std::string MatcapMapPath;
    bool HasMatAssetAnime = false;
    bool HasMatAssetAlpha = false;
};

} // namespace

// Phase 1.1: Persistent Per-Frame Scratch Buffers (zero per-frame heap allocations in steady state)
struct VulkanRenderScratch {
    std::vector<VulkanDrawItem> StaticItems;
    std::vector<VulkanDrawItem> SecondaryCrossfadeItems;
    std::vector<VulkanDrawItem> SkinnedItems;
    std::vector<VulkanDrawItem> DecalItems;
    std::vector<VulkanBillboardVertex> AlphaBillboards;
    std::vector<VulkanBillboardVertex> AdditiveBillboards;
    std::vector<VulkanPointShadowCandidate> PtShadowCandidates;
    std::vector<VulkanSplatEntityEntry> SplatEnts;
    std::vector<CharacterRenderPart> CamParts;
    std::vector<CharacterRenderPart> HeroParts;
    std::vector<VulkanBlendEntry> BlendQueue;
    std::vector<VulkanMeshletDrawRange> StaticMeshletRange;
    std::vector<uint32_t> MeshletItemIndices;
    std::vector<uint32_t> FallbackStaticIndices;
    std::vector<uint32_t> MainInstItemIndices;
    std::vector<VulkanAutoBatch> MainBatches;
    std::vector<uint32_t> ShadowItemIndices;
    std::vector<VulkanAutoBatch> ShadowBatches;
    std::vector<VulkanImpostorInstance> MainImpostorInstances;
    std::vector<VkDescriptorSet> MainImpostorMatSets;
    std::vector<uint32_t> MainImpostorOrder;
    std::vector<VulkanImpostorBatch> MainImpostorBatches;
    static constexpr size_t kImpostorEntityTableSize = 16384;
    std::vector<VulkanImpostorEntitySlot> EmittedImpostorTable;
    uint32_t EmittedImpostorGen = 0;
    std::vector<VkDescriptorImageInfo> PostImgInfos;
    std::vector<VkWriteDescriptorSet> PostWrites;
    static constexpr size_t kMatCacheSize = 8192;
    std::vector<VulkanMatCacheSlot> MatCache;
    uint32_t MatCacheGen = 0;
    bool Initialized = false;

    VulkanRenderScratch() {
        StaticItems.reserve(2048);
        SecondaryCrossfadeItems.reserve(256);
        SkinnedItems.reserve(64);
        DecalItems.reserve(64);
        AlphaBillboards.reserve(512);
        AdditiveBillboards.reserve(512);
        PtShadowCandidates.reserve(64);
        SplatEnts.reserve(8);
        CamParts.reserve(32);
        HeroParts.reserve(64);
        BlendQueue.reserve(128);
        StaticMeshletRange.reserve(2048);
        MeshletItemIndices.reserve(256);
        FallbackStaticIndices.reserve(64);
        MainInstItemIndices.reserve(2048);
        MainBatches.reserve(512);
        ShadowItemIndices.reserve(2048);
        ShadowBatches.reserve(512);
        MainImpostorInstances.reserve(512);
        MainImpostorMatSets.reserve(512);
        MainImpostorOrder.reserve(512);
        MainImpostorBatches.reserve(64);
        EmittedImpostorTable.resize(kImpostorEntityTableSize);
        PostImgInfos.reserve(256);
        PostWrites.reserve(256);
        MatCache.resize(kMatCacheSize);
    }

    // O(1) generation-stamped insertion for per-entity impostor emission deduplication
    bool TryMarkImpostorEntityEmitted(uint64_t key) noexcept {
        const size_t mask = kImpostorEntityTableSize - 1u;
        uint64_t h = key ^ (key >> 33);
        h *= 0xff51afd7ed558ccdull;
        h ^= (h >> 33);
        size_t idx = static_cast<size_t>(h) & mask;
        for (size_t probe = 0; probe < 32u; ++probe) {
            auto& slot = EmittedImpostorTable[idx];
            if (slot.Generation != EmittedImpostorGen) {
                slot.Generation = EmittedImpostorGen;
                slot.Key = key;
                return true;
            }
            if (slot.Key == key) {
                return false;
            }
            idx = (idx + 1u) & mask;
        }
        return true;
    }
};

void VulkanDevice::VulkanRenderScratchDeleter::operator()(VulkanRenderScratch* p) const noexcept {
    delete p;
}

void VulkanDevice::RecordIblBakePass(VkCommandBuffer cmd, uint32_t frameIdx) {
    if (!m_IblRenderPass || !m_IblCapturePipeline || !m_IblPrefilterPipeline ||
        frameIdx >= m_IblCaptureSets.size() || frameIdx >= m_IblPrefilterSets.size()) {
        return;
    }

    // 1. Capture Procedural Sky & Atmosphere -> Cubemap Mip 0 (64x64x6)
    for (uint32_t face = 0; face < 6; ++face) {
        if (!m_IblFaceFramebuffers[0][face]) continue;
        VkRenderPassBeginInfo rpBi{ VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
        rpBi.renderPass = m_IblRenderPass;
        rpBi.framebuffer = m_IblFaceFramebuffers[0][face];
        rpBi.renderArea.offset = {0, 0};
        rpBi.renderArea.extent = { IBL_ENV_SIZE, IBL_ENV_SIZE };
        vkCmdBeginRenderPass(cmd, &rpBi, VK_SUBPASS_CONTENTS_INLINE);

        VkViewport vp{ 0.0f, 0.0f, static_cast<float>(IBL_ENV_SIZE), static_cast<float>(IBL_ENV_SIZE), 0.0f, 1.0f };
        VkRect2D sc{ {0, 0}, {IBL_ENV_SIZE, IBL_ENV_SIZE} };
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &sc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_IblCapturePipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_IblPipelineLayout,
                                0, 1, &m_IblCaptureSets[frameIdx], 0, nullptr);
        Vec4 pushVal(static_cast<float>(face), 0.0f, 1.0f, 0.0f);
        vkCmdPushConstants(cmd, m_IblPipelineLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pushVal), &pushVal);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRenderPass(cmd);
    }

    // 2. GGX Importance-Sampled Prefilter Mips 1..4 (32..4 per face, reading only mip 0 via m_IblBaseCubeView)
    for (uint32_t mip = 1; mip < IBL_MIP_COUNT; ++mip) {
        const uint32_t dim = std::max(1u, IBL_ENV_SIZE >> mip);
        const float rough = static_cast<float>(mip) / static_cast<float>(IBL_MIP_COUNT - 1u);
        for (uint32_t face = 0; face < 6; ++face) {
            if (!m_IblFaceFramebuffers[mip][face]) continue;
            VkRenderPassBeginInfo rpBi{ VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
            rpBi.renderPass = m_IblRenderPass;
            rpBi.framebuffer = m_IblFaceFramebuffers[mip][face];
            rpBi.renderArea.offset = {0, 0};
            rpBi.renderArea.extent = { dim, dim };
            vkCmdBeginRenderPass(cmd, &rpBi, VK_SUBPASS_CONTENTS_INLINE);

            VkViewport vp{ 0.0f, 0.0f, static_cast<float>(dim), static_cast<float>(dim), 0.0f, 1.0f };
            VkRect2D sc{ {0, 0}, {dim, dim} };
            vkCmdSetViewport(cmd, 0, 1, &vp);
            vkCmdSetScissor(cmd, 0, 1, &sc);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_IblPrefilterPipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_IblPipelineLayout,
                                    0, 1, &m_IblPrefilterSets[frameIdx], 0, nullptr);
            Vec4 pushVal(static_cast<float>(face), rough, 1.0f, 0.0f);
            vkCmdPushConstants(cmd, m_IblPipelineLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pushVal), &pushVal);
            vkCmdDraw(cmd, 3, 1, 0, 0);
            vkCmdEndRenderPass(cmd);
        }
    }
}

void VulkanDevice::RenderScene(const void* scenePtr, const void* cameraPtr, float deltaTime) {
    HELA_PROFILE_ZONE("Vulkan::RenderScene");
    if (!m_FrameInProgress || !m_PipelinesInitialized) return;

    if (!m_RenderScratch) {
        m_RenderScratch.reset(new VulkanRenderScratch());
    }
    VulkanRenderScratch& scratch = *m_RenderScratch;
    const size_t prevStaticCap = scratch.StaticItems.capacity();
    const bool scratchWasInit = scratch.Initialized;
    scratch.Initialized = true;
    ++scratch.MatCacheGen;
    if (scratch.MatCacheGen == 0u) {
        std::memset(scratch.MatCache.data(), 0, scratch.MatCache.size() * sizeof(VulkanMatCacheSlot));
        scratch.MatCacheGen = 1u;
    }

    m_LastDepthPrePassDrawCount = 0u;
    m_LastAutoInstancedBatchCount = 0u;
    m_LastMainDrawCallCount = 0u;
    m_LastShadowDrawCallCount = 0u;
    m_LastLodCrossfadeCount = 0u;
    m_LastParallelCulledCount = 0u;
    m_LastImpostorDrawCount = 0u;

    m_ElapsedTime += std::clamp(deltaTime, 0.0f, 0.1f);
    VkCommandBuffer cmd = m_CommandBuffers[m_CurrentFrame];

    const Scene* scene = static_cast<const Scene*>(scenePtr);
    const Camera3D* camera = static_cast<const Camera3D*>(cameraPtr);
    Terrain* terrain = static_cast<Terrain*>(m_TerrainPtr);
    Renderer3D* renderer = static_cast<Renderer3D*>(m_RendererPtr);
    const bool sceneHasTerrain =
        terrain && terrain->IsInitialized() &&
        (!scene || scene->HasAnyTerrain() ||
         scene->GetGameplayMode() == GameplayMode::BattleRoyale ||
         (renderer && renderer->IsSceneTerrainActive()));
    FoliageSystem* foliage = m_FoliagePtr ? static_cast<FoliageSystem*>(m_FoliagePtr) : (renderer ? renderer->GetFoliageSystem() : nullptr);
    WaterSystem* water = m_WaterPtr ? static_cast<WaterSystem*>(m_WaterPtr) : (renderer ? renderer->GetWaterSystem() : nullptr);

    // -------------------------------------------------------------------------
    // 1. Update Transient Hit Sparks & Determine Camera View/Proj
    // -------------------------------------------------------------------------
    for (size_t i = 0; i < m_Sparks.size();) {
        m_Sparks[i].Life -= deltaTime;
        if (m_Sparks[i].Life <= 0.0f) {
            m_Sparks[i] = m_Sparks.back();
            m_Sparks.pop_back();
            continue;
        }
        m_Sparks[i].Velocity.y -= 9.8f * deltaTime;
        m_Sparks[i].Position = m_Sparks[i].Position + m_Sparks[i].Velocity * deltaTime;
        ++i;
    }

    // Collect GPU Hi-Z stats from the fence-completed previous usage of this frame slot
    if (m_CurrentFrame < m_HiZStatsMapped.size() && m_HiZStatsMapped[m_CurrentFrame]) {
        const uint32_t submitted = (m_CurrentFrame < m_HiZSubmittedItemCounts.size()) ? m_HiZSubmittedItemCounts[m_CurrentFrame] : 0u;
        const uint32_t* st = static_cast<const uint32_t*>(m_HiZStatsMapped[m_CurrentFrame]);
        if (submitted > 0u) {
            m_LastHiZStats.Active = true;
            m_LastHiZStats.TotalStaticItems = submitted;
            m_LastHiZStats.VisibleItems = st[0];
            m_LastHiZStats.OccludedOrCulledItems = st[1];
            m_LastHiZStats.MipCount = m_HiZMipCount;
            m_LastHiZStats.HiZWidth = m_HiZWidth;
            m_LastHiZStats.HiZHeight = m_HiZHeight;
        }
    }

    // Collect GPU Meshlet culling stats & Auto-Exposure telemetry from fence-completed frame slot
    if (m_CurrentFrame < m_MeshletStatsMapped.size() && m_MeshletStatsMapped[m_CurrentFrame]) {
        const uint32_t submittedMeshlets = (m_CurrentFrame < m_MeshletSubmittedCounts.size()) ? m_MeshletSubmittedCounts[m_CurrentFrame] : 0u;
        if (submittedMeshlets > 0u) {
            std::memcpy(&m_LastMeshletStats, m_MeshletStatsMapped[m_CurrentFrame], sizeof(VulkanMeshletStatsGpu));
        }
    }
    if (m_AutoExposureMapped) {
        std::memcpy(&m_LastAutoExposure, m_AutoExposureMapped, sizeof(VulkanAutoExposureGpu));
    }

    const auto profRenderStart = std::chrono::steady_clock::now();
    uint32_t profShadowDrawCount = 0u;
    FSRSystem* fsr = renderer ? renderer->GetFSRSystem() : nullptr;
    const float desiredFsrScale = fsr ? std::clamp(fsr->GetRenderScale(), 0.30f, 1.0f) : 1.0f;
    if (std::fabs(desiredFsrScale - m_FsrRenderScale) > 0.005f || m_HdrRenderWidth == 0 || m_HdrRenderHeight == 0) {
        m_FsrRenderScale = desiredFsrScale;
        if (m_SwapChainExtent.width > 0 && m_SwapChainExtent.height > 0) {
            vkDeviceWaitIdle(m_Device);
            CreatePostProcessResources();
        }
    }

    const uint32_t dispW = std::max(1u, m_SwapChainExtent.width);
    const uint32_t dispH = std::max(1u, m_SwapChainExtent.height);
    const uint32_t hdrW  = std::max(1u, m_HdrRenderWidth > 0 ? m_HdrRenderWidth : dispW);
    const uint32_t hdrH  = std::max(1u, m_HdrRenderHeight > 0 ? m_HdrRenderHeight : dispH);

    const float vpW = std::max(m_VpW, 1.0f);
    const float vpH = std::max(m_VpH, 1.0f);
    const float scaleX = static_cast<float>(hdrW) / static_cast<float>(dispW);
    const float scaleY = static_cast<float>(hdrH) / static_cast<float>(dispH);
    const float renderVpX = m_VpX * scaleX;
    const float renderVpY = m_VpY * scaleY;
    const float renderVpW = std::max(1.0f, vpW * scaleX);
    const float renderVpH = std::max(1.0f, vpH * scaleY);
    const float aspect = vpW / vpH;

    Vec3 camPos = camera ? camera->GetPosition() : Vec3(0.0f, 3.0f, 8.0f);
    Mat4 view = camera ? camera->GetViewMatrix() : Mat4::LookAt(camPos, {0.0f, 0.5f, 0.0f}, {0.0f, 1.0f, 0.0f});
    float fovRad = camera ? ToRadians(camera->GetFOV()) : ToRadians(55.0f);

    const Mat4 projUnjittered = BuildPerspectiveVK(fovRad, aspect, 0.1f, 450.0f);
    const Mat4 unjitteredViewProj = projUnjittered * view;

    PostProcessSettings pp{};
    if (m_PostSettingsOverride) {
        pp = *static_cast<const PostProcessSettings*>(m_PostSettingsOverride);
    } else if (renderer && renderer->GetPostProcessing()) {
        pp = renderer->GetPostProcessing()->GetEffectiveSettings();
    }
    if (!m_PostSettingsOverride && scene) {
        const EntityRecord* bestPP = nullptr;
        for (const auto& ent : scene->GetEntities()) {
            if (!ent.Tag.Active || !ent.HasPostProcessVolume || !ent.PostProcessVolume.Enabled) continue;
            if (!ent.PostProcessVolume.Contains(ent.Transform.Position, camPos)) continue;
            if (!bestPP || ent.PostProcessVolume.Priority > bestPP->PostProcessVolume.Priority) {
                bestPP = &ent;
            }
        }
        if (bestPP) {
            const auto& vol = bestPP->PostProcessVolume;
            if (vol.AnimeGrading) {
                pp = PostProcessSettings::CreateAnimePreset(vol.RX580Headroom);
                if (std::fabs(vol.Exposure - 1.0f) > 1e-3f) pp.Exposure = vol.Exposure;
                if (std::fabs(vol.Contrast - 1.0f) > 1e-3f) pp.Contrast = vol.Contrast;
                if (std::fabs(vol.Saturation - 1.0f) > 1e-3f) pp.Saturation = vol.Saturation;
                pp.EnableBloom = vol.EnableBloom;
                if (std::fabs(vol.BloomIntensity - 0.85f) > 1e-3f) pp.BloomIntensity = vol.BloomIntensity;
                if (std::fabs(vol.BloomThreshold - 1.10f) > 1e-3f) pp.BloomThreshold = vol.BloomThreshold;
                pp.EnableVignette = vol.EnableVignette;
                if (std::fabs(vol.Vignette - 0.35f) > 1e-3f) pp.VignetteStrength = vol.Vignette;
                pp.EnableChromaticAberration = vol.EnableChromaticAberration;
                if (vol.EnableChromaticAberration) pp.ChromaticAberration = vol.ChromaticAberration;
                pp.EnableFilmGrain = vol.EnableFilmGrain;
                if (vol.EnableFilmGrain) pp.FilmGrainIntensity = vol.FilmGrainIntensity;
            } else {
                pp.Exposure = vol.Exposure;
                pp.Contrast = vol.Contrast;
                pp.Saturation = vol.Saturation;
                pp.EnableBloom = vol.EnableBloom;
                pp.BloomIntensity = vol.BloomIntensity;
                pp.BloomThreshold = vol.BloomThreshold;
                pp.EnableVignette = vol.EnableVignette;
                pp.VignetteStrength = vol.Vignette;
                pp.EnableChromaticAberration = vol.EnableChromaticAberration;
                pp.ChromaticAberration = vol.ChromaticAberration;
                pp.EnableFilmGrain = vol.EnableFilmGrain;
                pp.FilmGrainIntensity = vol.FilmGrainIntensity;
                if (vol.RX580Headroom) pp.RX580Headroom = true;
            }
        }
    }
    if (pp.RX580Headroom) {
        pp.EnableSSGI = false;
        pp.EnableVolumetricFog = false;
        pp.EnableSSR = false;
    }

    float jitterNdcX = 0.0f;
    float jitterNdcY = 0.0f;
    Mat4 proj = projUnjittered;
    if (pp.EnableTAA && renderVpW > 1.0f && renderVpH > 1.0f) {
        const uint32_t haltonIdx = (m_TaaFrameIndex % 8u) + 1u;
        jitterNdcX = (HaltonSeq(haltonIdx, 2u) - 0.5f) * (2.0f / renderVpW);
        jitterNdcY = (HaltonSeq(haltonIdx, 3u) - 0.5f) * (2.0f / renderVpH);
        proj.m[8] += jitterNdcX;
        proj.m[9] += jitterNdcY;
    }

    const Mat4 viewProj = proj * view;
    Mat4 invViewProj = Mat4::Identity();
    InvertMatrix4x4(viewProj, invViewProj);

    // -------------------------------------------------------------------------
    // 2. Atmosphere, 3-Cascade CSM, Spot Shadow & Scene Constants UBO
    // -------------------------------------------------------------------------
    const float tod = renderer ? renderer->GetTimeOfDay() : m_TimeOfDay;
    const float sunMult = renderer ? renderer->GetSunIntensityMultiplier() : m_SunIntensityMultiplier;
    const float fogDensity = renderer ? renderer->GetAtmosphericFogDensity() : m_FogDensity;
    const float fogFalloff = renderer ? renderer->GetFogHeightFalloff() : 0.18f;
    const float fogBaseH = renderer ? renderer->GetFogBaseHeight() : -0.5f;
    const float lumenBounce = renderer ? renderer->GetLumenBounceIntensity() : 0.85f;
    const float shadowSoftness = renderer ? renderer->GetShadowSoftness() : 1.0f;
    float wetness = renderer ? renderer->GetWetness() : 0.0f;
    if (renderer && (renderer->GetWeather() == WeatherType::Rain || renderer->GetWeather() == WeatherType::Storm)) {
        wetness = std::max(wetness, std::clamp(renderer->GetWeatherIntensity() * 0.8f, 0.25f, 1.0f));
    }

    const float sunAzimuthDeg = scene ? scene->GetSunAzimuth() : 0.0f;
    Vec3 sunDir, sunColor, ambientColor, skyZenith, skyHorizon, fogTint;
    float sunIntensity = 2.5f;
    ComputeAtmosphereVK(tod, sunMult, sunAzimuthDeg, sunDir, sunColor, sunIntensity, ambientColor, skyZenith, skyHorizon, fogTint);
    if (renderer && renderer->GetUseCustomFogTint()) {
        fogTint = renderer->GetFogCustomTint();
    } else if (!renderer) {
        fogTint = m_FogColor;
    }

    // 3 Texel-Snapped Directional Shadow Cascades (Near 7.5m, Mid 22m, Far 68m)
    Vec3 camFwd = camera ? camera->GetFront() : Vec3(0.0f, -0.25f, -1.0f);
    Vec3 camFwdFlat(camFwd.x, 0.0f, camFwd.z);
    if (camFwdFlat.LengthSquared() > 1e-4f) camFwdFlat = camFwdFlat.Normalized();
    else camFwdFlat = Vec3(0.0f, 0.0f, -1.0f);
    const float camBaseY = std::clamp(camPos.y - 2.0f, -8.0f, 20.0f);
    const std::array<float, CSM_CASCADE_COUNT> cascadeExtents = { 7.5f, 22.0f, 68.0f };
    const std::array<float, CSM_CASCADE_COUNT> cascadeLead    = { 2.5f, 9.0f, 24.0f };

    // Phase 1.4: Far-Cascade Shadow Throttling & Caching (Cascades 0 & 1 crisp every frame, Cascade 2 cached)
    ++m_ShadowFrameCounter;
    const size_t currentSceneEntCount = scene ? scene->GetEntities().size() : 0u;
    uint64_t shadowEntitySig = 14695981039346656037ull;
    if (scene) {
        for (const auto& ent : scene->GetEntities()) {
            if (!ent.Tag.Active || !ent.HasMesh || !ent.Mesh.CastsShadow) continue;
            uint64_t tag = (static_cast<uint64_t>(ent.ID) << 16) ^
                           (static_cast<uint64_t>(static_cast<uint32_t>(ent.Mesh.Shape)) << 8) ^
                           static_cast<uint64_t>(ent.Mesh.ModelPath.size());
            shadowEntitySig ^= tag;
            shadowEntitySig *= 1099511628211ull;
        }
    }
    if (scenePtr != m_LastShadowScenePtr ||
        currentSceneEntCount != m_LastShadowStaticCount ||
        shadowEntitySig != m_LastShadowEntitySig ||
        std::fabs(tod - m_LastShadowTod) > 0.01f) {
        m_CascadeValid.fill(false);
    }

    std::array<bool, CSM_CASCADE_COUNT> renderCascade = { true, true, true };
    VulkanSceneUBO ubo{};
    ubo.View = view;
    ubo.Proj = proj;
    ubo.ViewProj = viewProj;
    ubo.InvViewProj = invViewProj;
    ubo.PrevViewProj = m_HasPrevCamera ? m_PrevUnjitteredViewProj : unjitteredViewProj;
    ubo.CurrViewProjUnjittered = unjitteredViewProj;
    for (uint32_t c = 0; c < CSM_CASCADE_COUNT; ++c) {
        Vec3 cTarget = camPos + camFwdFlat * cascadeLead[c];
        cTarget.y = camBaseY;
        if (c == CSM_CASCADE_COUNT - 1u && m_FarCascadeThrottleInterval > 1u) {
            const bool needRefresh =
                !m_CascadeValid[c] ||
                (cTarget - m_CachedCascadeTarget[c]).LengthSquared() > (4.0f * 4.0f) ||
                (sunDir - m_CachedCascadeSunDir[c]).LengthSquared() > 1e-4f ||
                (m_ShadowFrameCounter - m_CascadeLastUpdateFrame[c]) >= static_cast<uint64_t>(m_FarCascadeThrottleInterval);
            if (!needRefresh) {
                renderCascade[c] = false;
                ubo.LightViewProjCascades[c] = m_CachedCascadeVP[c];
                ++m_FarCascadeSkipCount;
                continue;
            }
        }
        const Mat4 cascadeVP = BuildSnappedShadowCascade(sunDir, cTarget, cascadeExtents[c], SHADOW_MAP_SIZE);
        ubo.LightViewProjCascades[c] = cascadeVP;
        m_CachedCascadeVP[c] = cascadeVP;
        m_CachedCascadeTarget[c] = cTarget;
        m_CachedCascadeSunDir[c] = sunDir;
        m_CascadeLastUpdateFrame[c] = m_ShadowFrameCounter;
        m_CascadeValid[c] = true;
        renderCascade[c] = true;
    }
    m_LastShadowScenePtr = scenePtr;
    m_LastShadowStaticCount = currentSceneEntCount;
    m_LastShadowEntitySig = shadowEntitySig;
    m_LastShadowTod = tod;
    m_LastFrameRenderedCascadeMask =
        (renderCascade[0] ? 1u : 0u) |
        (renderCascade[1] ? 2u : 0u) |
        (renderCascade[2] ? 4u : 0u);

    ubo.CameraPos_Time[0] = camPos.x;
    ubo.CameraPos_Time[1] = camPos.y;
    ubo.CameraPos_Time[2] = camPos.z;
    ubo.CameraPos_Time[3] = m_ElapsedTime;

    ubo.SunDir_Intensity[0] = sunDir.x;
    ubo.SunDir_Intensity[1] = sunDir.y;
    ubo.SunDir_Intensity[2] = sunDir.z;
    ubo.SunDir_Intensity[3] = sunIntensity;

    ubo.SunColor_Tod[0] = sunColor.x;
    ubo.SunColor_Tod[1] = sunColor.y;
    ubo.SunColor_Tod[2] = sunColor.z;
    ubo.SunColor_Tod[3] = tod;

    ubo.AmbientColor_Sky[0] = ambientColor.x;
    ubo.AmbientColor_Sky[1] = ambientColor.y;
    ubo.AmbientColor_Sky[2] = ambientColor.z;
    ubo.AmbientColor_Sky[3] = foliage ? foliage->GetWindTimer() : m_ElapsedTime;

    ubo.SkyZenith_FogDensity[0] = skyZenith.x;
    ubo.SkyZenith_FogDensity[1] = skyZenith.y;
    ubo.SkyZenith_FogDensity[2] = skyZenith.z;
    ubo.SkyZenith_FogDensity[3] = fogDensity;

    ubo.SkyHorizon_FogFalloff[0] = skyHorizon.x;
    ubo.SkyHorizon_FogFalloff[1] = skyHorizon.y;
    ubo.SkyHorizon_FogFalloff[2] = skyHorizon.z;
    ubo.SkyHorizon_FogFalloff[3] = fogFalloff;

    ubo.FogColor_BaseHeight[0] = fogTint.x;
    ubo.FogColor_BaseHeight[1] = fogTint.y;
    ubo.FogColor_BaseHeight[2] = fogTint.z;
    ubo.FogColor_BaseHeight[3] = fogBaseH;

    Vec3 playerPos = camera ? camera->GetPlayerPosition() : Vec3(0.0f, 0.0f, 0.0f);
    ubo.PlayerPos_Lumen[0] = playerPos.x;
    ubo.PlayerPos_Lumen[1] = playerPos.y;
    ubo.PlayerPos_Lumen[2] = playerPos.z;
    ubo.PlayerPos_Lumen[3] = lumenBounce;

    // Collect up to 256 Clustered Point/Spot lights + first active Spot shadow caster
    VulkanClusterLightsSSBO clusterLights{};
    clusterLights.ClusterMeta[1] = 0xFFFFFFFFu;
    clusterLights.ClusterVp[0] = renderVpX;
    clusterLights.ClusterVp[1] = renderVpY;
    clusterLights.ClusterVp[2] = renderVpW;
    clusterLights.ClusterVp[3] = renderVpH;
    clusterLights.ClusterZParams[0] = 0.1f;
    clusterLights.ClusterZParams[1] = 450.0f;
    clusterLights.ClusterZParams[2] = static_cast<float>(VULKAN_CLUSTER_X);
    clusterLights.ClusterZParams[3] = static_cast<float>(VULKAN_CLUSTER_Y);

    uint32_t clusterLightCount = 0;
    int spotShadowSlot = -1;
    float spotShadowNear = 0.25f;
    float spotShadowFar = 20.0f;
    Mat4 spotShadowVP = Mat4::Identity();
    auto& ptShadowCandidates = scratch.PtShadowCandidates;
    ptShadowCandidates.clear();

    auto pushLight = [&](const VulkanPointLight& src) -> int {
        if (clusterLightCount >= VULKAN_MAX_CLUSTER_LIGHTS) return -1;
        const int slot = static_cast<int>(clusterLightCount++);
        clusterLights.Lights[slot] = src;
        if (slot < 8) {
            ubo.Lights[slot] = src;
        }
        return slot;
    };

    if (scene) {
        for (const auto& ent : scene->GetEntities()) {
            if (!ent.Tag.Active || !ent.HasPointLight) continue;
            if (clusterLightCount >= VULKAN_MAX_CLUSTER_LIGHTS) break;
            const Mat4 lw = scene->GetWorldTransform(ent.ID);
            float intensity = ent.PointLight.Intensity;
            if (ent.PointLight.Flickers) {
                intensity *= 0.82f + 0.18f * std::sin(m_ElapsedTime * ent.PointLight.FlickerSpeed + static_cast<float>(ent.ID));
            }
            VulkanPointLight dst{};
            dst.PosRadius[0] = lw.m[12];
            dst.PosRadius[1] = lw.m[13];
            dst.PosRadius[2] = lw.m[14];
            dst.PosRadius[3] = ent.PointLight.Radius;

            dst.ColorIntensity[0] = ent.PointLight.Color.x;
            dst.ColorIntensity[1] = ent.PointLight.Color.y;
            dst.ColorIntensity[2] = ent.PointLight.Color.z;
            dst.ColorIntensity[3] = intensity;

            Vec3 spotDir(lw.m[8], lw.m[9], lw.m[10]);
            if (spotDir.LengthSquared() < 0.001f) spotDir = {0.0f, -1.0f, 0.0f};
            else spotDir = spotDir.Normalized();
            dst.DirInner[0] = spotDir.x;
            dst.DirInner[1] = spotDir.y;
            dst.DirInner[2] = spotDir.z;
            dst.DirInner[3] = std::cos(ToRadians(ent.PointLight.InnerConeAngle));
            dst.SpotParams[0] = std::cos(ToRadians(ent.PointLight.OuterConeAngle));
            dst.SpotParams[1] = ent.PointLight.IsSpotLight ? 1.0f : 0.0f;
            dst.SpotParams[2] = -1.0f; // Point-light shadow atlas slot (-1 = unshadowed)
            dst.SpotParams[3] = std::clamp(ent.PointLight.Radius * 0.022f, 0.12f, 0.28f);

            const int slot = pushLight(dst);
            if (slot >= 0 && ent.PointLight.IsSpotLight && spotShadowSlot < 0) {
                spotShadowSlot = slot;
                clusterLights.ClusterMeta[1] = static_cast<uint32_t>(slot);
                const Vec3 sPos(lw.m[12], lw.m[13], lw.m[14]);
                const Vec3 sUp = (std::fabs(spotDir.y) > 0.95f) ? Vec3(0.0f, 0.0f, 1.0f) : Vec3(0.0f, 1.0f, 0.0f);
                const Mat4 sView = Mat4::LookAt(sPos, sPos + spotDir, sUp);
                const float sFov = std::clamp(ToRadians(ent.PointLight.OuterConeAngle * 2.0f), 0.35f, 2.3f);
                spotShadowNear = 0.25f;
                spotShadowFar = std::max(ent.PointLight.Radius, 6.0f);
                const Mat4 sProj = BuildPerspectiveVK(sFov, 1.0f, spotShadowNear, spotShadowFar);
                spotShadowVP = sProj * sView;
            } else if (slot >= 0 && !ent.PointLight.IsSpotLight && intensity > 0.05f && ent.PointLight.Radius >= 1.5f) {
                const Vec3 lPos(lw.m[12], lw.m[13], lw.m[14]);
                const float dist = (lPos - camPos).Length();
                if (dist < ent.PointLight.Radius + 42.0f) {
                    float hystBonus = 0.0f;
                    for (uint32_t prevId : m_LastPointShadowEntityIDs) {
                        if (prevId != 0u && prevId == ent.ID) {
                            hystBonus = 18.0f;
                            break;
                        }
                    }
                    const float prio = (ent.PointLight.CastShadows ? 1000.0f : 0.0f) + hystBonus +
                                       (intensity * ent.PointLight.Radius) / (1.0f + dist * 0.18f);
                    ptShadowCandidates.push_back({ ent.ID, slot, lPos, ent.PointLight.Radius, dst.SpotParams[3], prio });
                }
            }
        }
    }
    ubo.SpotLightViewProj = spotShadowVP;

    // Select top <= 4 active point lights for the 3072x2048 Vulkan Point-Light Shadow Atlas (6 faces x 4 rows)
    VulkanPointShadowUBO ptShadowUBO{};
    std::memset(&ptShadowUBO, 0, sizeof(ptShadowUBO));
    for (uint32_t f = 0; f < 24; ++f) ptShadowUBO.FaceVP[f] = Mat4::Identity();

    // If the scene explicitly marks shadow-casting point lights (LIGHT_CAST_SHADOWS 1),
    // honor that artist budget so unshadowed fill lamps don't burn 6 cubemap shadow faces each!
    bool anyExplicitPointShadow = false;
    for (const auto& c : ptShadowCandidates) {
        if (c.Priority >= 900.0f) { anyExplicitPointShadow = true; break; }
    }
    if (anyExplicitPointShadow) {
        ptShadowCandidates.erase(
            std::remove_if(ptShadowCandidates.begin(), ptShadowCandidates.end(),
                           [](const VulkanPointShadowCandidate& c) { return c.Priority < 900.0f; }),
            ptShadowCandidates.end());
    }
    std::sort(ptShadowCandidates.begin(), ptShadowCandidates.end(),
              [](const VulkanPointShadowCandidate& a, const VulkanPointShadowCandidate& b) { return a.Priority > b.Priority; });
    const uint32_t activePtShadows = std::min<uint32_t>(static_cast<uint32_t>(ptShadowCandidates.size()), MAX_POINT_SHADOW_LIGHTS);
    m_LastPointShadowEntityIDs.fill(0u);
    const float ptShadowFovRad = ToRadians(92.0f); // 1-deg guard band per side prevents PCSS tile-edge bleed
    for (uint32_t s = 0; s < activePtShadows; ++s) {
        const auto& c = ptShadowCandidates[s];
        m_LastPointShadowEntityIDs[s] = c.EntityID;
        const float zFar = std::max(c.Radius, 1.5f);
        const Mat4 ptProj = BuildPerspectiveVK(ptShadowFovRad, 1.0f, 0.15f, zFar);
        ptShadowUBO.LightPosFar[s][0] = c.Position.x;
        ptShadowUBO.LightPosFar[s][1] = c.Position.y;
        ptShadowUBO.LightPosFar[s][2] = c.Position.z;
        ptShadowUBO.LightPosFar[s][3] = zFar;
        for (uint32_t face = 0; face < 6; ++face) {
            const Mat4 ptView = Mat4::LookAt(c.Position, c.Position + kCubeFaceDirsVK[face], kCubeFaceUpsVK[face]);
            ptShadowUBO.FaceVP[s * 6u + face] = ptProj * ptView;
        }
        if (c.ClusterSlot >= 0 && static_cast<uint32_t>(c.ClusterSlot) < VULKAN_MAX_CLUSTER_LIGHTS) {
            clusterLights.Lights[c.ClusterSlot].SpotParams[2] = static_cast<float>(s);
            clusterLights.Lights[c.ClusterSlot].SpotParams[3] = c.SourceRadius;
            if (c.ClusterSlot < 8) {
                ubo.Lights[c.ClusterSlot].SpotParams[2] = static_cast<float>(s);
                ubo.Lights[c.ClusterSlot].SpotParams[3] = c.SourceRadius;
            }
        }
    }
    ptShadowUBO.SpotNearFar_AtlasInfo[0] = spotShadowNear;
    ptShadowUBO.SpotNearFar_AtlasInfo[1] = spotShadowFar;
    ptShadowUBO.SpotNearFar_AtlasInfo[2] = static_cast<float>(activePtShadows);
    ptShadowUBO.SpotNearFar_AtlasInfo[3] = std::tan(ptShadowFovRad * 0.5f);
    m_LastPointShadowLightCount = activePtShadows;

    if (renderer && renderer->GetSpellSystem()) {
        for (const auto& projItem : renderer->GetSpellSystem()->GetProjectiles()) {
            if (!projItem.Active || clusterLightCount >= VULKAN_MAX_CLUSTER_LIGHTS) break;
            VulkanPointLight dst{};
            dst.PosRadius[0] = projItem.Position.x;
            dst.PosRadius[1] = projItem.Position.y;
            dst.PosRadius[2] = projItem.Position.z;
            dst.PosRadius[3] = 9.0f;
            dst.ColorIntensity[0] = projItem.Color.x;
            dst.ColorIntensity[1] = projItem.Color.y;
            dst.ColorIntensity[2] = projItem.Color.z;
            dst.ColorIntensity[3] = projItem.LightIntensity;
            dst.SpotParams[1] = 0.0f;
            dst.SpotParams[2] = -1.0f;
            dst.SpotParams[3] = 0.16f;
            pushLight(dst);
        }
        for (const auto& flash : renderer->GetSpellSystem()->GetFlashes()) {
            if (!flash.Active || clusterLightCount >= VULKAN_MAX_CLUSTER_LIGHTS) break;
            VulkanPointLight dst{};
            dst.PosRadius[0] = flash.Position.x;
            dst.PosRadius[1] = flash.Position.y;
            dst.PosRadius[2] = flash.Position.z;
            dst.PosRadius[3] = 12.0f;
            dst.ColorIntensity[0] = flash.Color.x;
            dst.ColorIntensity[1] = flash.Color.y;
            dst.ColorIntensity[2] = flash.Color.z;
            dst.ColorIntensity[3] = flash.Intensity;
            dst.SpotParams[1] = 0.0f;
            dst.SpotParams[2] = -1.0f;
            dst.SpotParams[3] = 0.20f;
            pushLight(dst);
        }
    }

    clusterLights.ClusterMeta[0] = clusterLightCount;
    if (m_CurrentFrame < m_ClusterLightSSBOMapped.size() && m_ClusterLightSSBOMapped[m_CurrentFrame]) {
        std::memcpy(m_ClusterLightSSBOMapped[m_CurrentFrame], &clusterLights, sizeof(clusterLights));
    }

    const int lightCount = static_cast<int>(std::min<uint32_t>(clusterLightCount, 8u));
    ubo.ShadowParams[0] = 0.00045f;
    ubo.ShadowParams[1] = shadowSoftness;
    ubo.ShadowParams[2] = wetness;
    ubo.ShadowParams[3] = static_cast<float>(lightCount);

    Vec3 shallowCol = water ? water->GetShallowColor() : Vec3(0.18f, 0.68f, 0.74f);
    Vec3 deepCol = water ? water->GetDeepColor() : Vec3(0.03f, 0.16f, 0.36f);
    ubo.WaterShallow_Time[0] = shallowCol.x;
    ubo.WaterShallow_Time[1] = shallowCol.y;
    ubo.WaterShallow_Time[2] = shallowCol.z;
    ubo.WaterShallow_Time[3] = water ? water->GetTime() : m_ElapsedTime;

    ubo.WaterDeep_Extra[0] = deepCol.x;
    ubo.WaterDeep_Extra[1] = deepCol.y;
    ubo.WaterDeep_Extra[2] = deepCol.z;
    ubo.WaterDeep_Extra[3] = 1.12f; // Filmic Exposure

    ubo.CascadeSplits_SpotIdx[0] = 5.5f;
    ubo.CascadeSplits_SpotIdx[1] = 16.0f;
    ubo.CascadeSplits_SpotIdx[2] = 45.0f;
    ubo.CascadeSplits_SpotIdx[3] = static_cast<float>(spotShadowSlot);

    ubo.Jitter_Dof_Sss[0] = jitterNdcX;
    ubo.Jitter_Dof_Sss[1] = jitterNdcY;
    ubo.Jitter_Dof_Sss[2] = pp.SSSStrength;
    ubo.Jitter_Dof_Sss[3] = 1.0f; // IBL Intensity multiplier

    for (int l = 0; l < 4; ++l) {
        if (terrain && terrain->IsInitialized()) {
            const auto& lay = terrain->GetLayer(l);
            ubo.TerrainLayerTints[l][0] = lay.TintColor.x;
            ubo.TerrainLayerTints[l][1] = lay.TintColor.y;
            ubo.TerrainLayerTints[l][2] = lay.TintColor.z;
            ubo.TerrainLayerTints[l][3] = lay.Tiling;
        } else {
            ubo.TerrainLayerTints[l][0] = 1.0f;
            ubo.TerrainLayerTints[l][1] = 1.0f;
            ubo.TerrainLayerTints[l][2] = 1.0f;
            ubo.TerrainLayerTints[l][3] = 24.0f;
        }
    }

    // Sync 3D SH LightProbe Volume (auto-bakes once if needed, uploads RGBA16F 3D texture on bake change)
    SyncLightProbeVolume(cmd, scene, tod, ubo.SunDir_Intensity[3]);
    {
        const auto& lpv = LightProbeVolume::Get();
        const Vec3 bMin = lpv.GetBoundsMin();
        const Vec3 bMax = lpv.GetBoundsMax();
        const bool lpvActive = lpv.IsEnabled() && m_UploadedLightProbeBakeCount > 0u;
        ubo.LightProbeMin_Intensity[0] = bMin.x;
        ubo.LightProbeMin_Intensity[1] = bMin.y;
        ubo.LightProbeMin_Intensity[2] = bMin.z;
        ubo.LightProbeMin_Intensity[3] = lpvActive ? lpv.GetIntensity() : 0.0f;
        ubo.LightProbeMax_Pad[0] = bMax.x;
        ubo.LightProbeMax_Pad[1] = bMax.y;
        ubo.LightProbeMax_Pad[2] = bMax.z;
        ubo.LightProbeMax_Pad[3] = 1.0f;
    }

    std::memcpy(m_SceneUBOMapped[m_CurrentFrame], &ubo, sizeof(ubo));

    // Pass 0: Real-Time Sky IBL Cubemap Capture & GGX Prefilter when atmosphere or wetness shifts
    if (m_IblDirty || std::fabs(tod - m_LastIblTod) > 0.03f || std::fabs(wetness - m_LastIblWetness) > 0.03f) {
        RecordIblBakePass(cmd, static_cast<uint32_t>(m_CurrentFrame));
        m_LastIblTod = tod;
        m_LastIblWetness = wetness;
        m_IblDirty = false;
    }

    // -------------------------------------------------------------------------
    // 3. Synchronize Terrain, Foliage, Water Dynamic Meshes
    // -------------------------------------------------------------------------
    if (sceneHasTerrain && (terrain->GetMeshRevision() != m_TerrainMeshRevision || terrain != m_LastTerrainPtr)) {
        const auto& tVerts = terrain->GetMeshVertices();
        const auto& tIdx = terrain->GetMeshIndices();
        if (!tVerts.empty() && !tIdx.empty()) {
            QueueDeferredMeshDestroy(m_TerrainMesh);

            std::vector<VulkanVertex> gpuVerts(tVerts.size());
            for (size_t i = 0; i < tVerts.size(); ++i) {
                const auto& tv = tVerts[i];
                const Vec4& sw = tv.SplatWeights;
                const float wSum = std::max(sw.x + sw.y + sw.z + sw.w, 0.001f);
                gpuVerts[i].Position = tv.Position;
                gpuVerts[i].Normal = tv.Normal;
                gpuVerts[i].TexCoord = tv.TexCoord;
                gpuVerts[i].Color = { sw.x / wSum, sw.y / wSum, sw.z / wSum, sw.w / wSum };
                gpuVerts[i].Tangent = ComputeOrthoTangent(tv.Normal);
            }
            if (UploadStaticBuffer(gpuVerts.data(), gpuVerts.size() * sizeof(VulkanVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                   m_TerrainMesh.VertexBuffer, m_TerrainMesh.VertexMemory, &m_TerrainMesh.VertexVmaAlloc) &&
                UploadStaticBuffer(tIdx.data(), tIdx.size() * sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                                   m_TerrainMesh.IndexBuffer, m_TerrainMesh.IndexMemory, &m_TerrainMesh.IndexVmaAlloc)) {
                m_TerrainMesh.VertexCount = static_cast<uint32_t>(gpuVerts.size());
                m_TerrainMesh.IndexCount = static_cast<uint32_t>(tIdx.size());
                m_TerrainMeshRevision = terrain->GetMeshRevision();
                m_LastTerrainPtr = terrain;
            }
        }
    }

    if (foliage && (foliage->GetMeshVersion() != m_FoliageMeshVersion || foliage != m_LastFoliagePtr)) {
        const auto& fVerts = foliage->GetVertices();
        if (!fVerts.empty()) {
            QueueDeferredMeshDestroy(m_FoliageMesh);
            std::vector<VulkanVertex> gpuVerts(fVerts.size());
            for (size_t i = 0; i < fVerts.size(); ++i) {
                const auto& fv = fVerts[i];
                gpuVerts[i].Position = fv.Position;
                gpuVerts[i].Normal = fv.Normal;
                gpuVerts[i].TexCoord = { fv.TexCoord.x, fv.TexCoord.y };
                gpuVerts[i].Color = { fv.Color.x, fv.Color.y, fv.Color.z, fv.TexCoord.z };
                gpuVerts[i].Tangent = ComputeOrthoTangent(fv.Normal);
            }
            if (UploadStaticBuffer(gpuVerts.data(), gpuVerts.size() * sizeof(VulkanVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                   m_FoliageMesh.VertexBuffer, m_FoliageMesh.VertexMemory, &m_FoliageMesh.VertexVmaAlloc)) {
                m_FoliageMesh.VertexCount = static_cast<uint32_t>(gpuVerts.size());
                m_FoliageMeshVersion = foliage->GetMeshVersion();
                m_LastFoliagePtr = foliage;
            }
        }
    }

    if (water && water->IsEnabled()) {
        const auto& wVerts = water->GetVertices();
        const auto& wIdx = water->GetIndices();
        if (!wVerts.empty() && !wIdx.empty() &&
            (water->GetMeshVersion() != m_WaterMeshVersion ||
             water != m_LastWaterPtr ||
             wVerts.size() != m_WaterCachedVertexCount)) {
            QueueDeferredMeshDestroy(m_WaterMesh);
            std::vector<VulkanVertex> gpuVerts(wVerts.size());
            for (size_t i = 0; i < wVerts.size(); ++i) {
                gpuVerts[i].Position = wVerts[i].Position;
                gpuVerts[i].Normal = wVerts[i].Normal;
                gpuVerts[i].TexCoord = wVerts[i].TexCoord;
                gpuVerts[i].Color = {1.0f, 1.0f, 1.0f, 1.0f};
                gpuVerts[i].Tangent = Vec4(1.0f, 0.0f, 0.0f, 1.0f);
            }
            if (UploadStaticBuffer(gpuVerts.data(), gpuVerts.size() * sizeof(VulkanVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                   m_WaterMesh.VertexBuffer, m_WaterMesh.VertexMemory, &m_WaterMesh.VertexVmaAlloc) &&
                UploadStaticBuffer(wIdx.data(), wIdx.size() * sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                                   m_WaterMesh.IndexBuffer, m_WaterMesh.IndexMemory, &m_WaterMesh.IndexVmaAlloc)) {
                m_WaterMesh.VertexCount = static_cast<uint32_t>(gpuVerts.size());
                m_WaterMesh.IndexCount = static_cast<uint32_t>(wIdx.size());
                m_WaterCachedVertexCount = wVerts.size();
                m_WaterMeshVersion = water->GetMeshVersion();
                m_LastWaterPtr = water;
            }
        }
    }

    // -------------------------------------------------------------------------
    // 4. Gather Static PBR, PolyHaven Model, Skinned Character, & Billboards
    // -------------------------------------------------------------------------
    auto& staticItems = scratch.StaticItems;
    auto& skinnedItems = scratch.SkinnedItems;
    auto& decalItems = scratch.DecalItems;
    staticItems.clear();
    skinnedItems.clear();
    decalItems.clear();
    uint32_t nextBonePaletteSlot = 1; // Slot 0 reserved for identity palette
    uint32_t nextObjExtraSlot = 1;    // Slot 0 reserved for identity matrix
    uint32_t nextMaterialSlot = 1;    // Slot 0 reserved for default PBR material
    const bool bindlessActive = SupportsBindlessTextures();

    auto allocMaterialSlot = [&](const VulkanDrawItem& it) -> uint32_t {
        if (m_CurrentFrame >= m_MaterialSSBOMapped.size() || !m_MaterialSSBOMapped[m_CurrentFrame]) {
            return 0;
        }
        VulkanMaterialGpu gpu{};
        gpu.AdvancedMat[0] = it.ClearCoat;
        gpu.AdvancedMat[1] = it.ClearCoatRoughness;
        gpu.AdvancedMat[2] = it.Anisotropy;
        gpu.AdvancedMat[3] = it.SSSStrength;
        gpu.ShadeColor_Shift[0] = it.ShadeColor.x;
        gpu.ShadeColor_Shift[1] = it.ShadeColor.y;
        gpu.ShadeColor_Shift[2] = it.ShadeColor.z;
        gpu.ShadeColor_Shift[3] = it.ShadingShift;
        gpu.Toony_Gi_RimMix_Pow[0] = it.ShadingToony;
        gpu.Toony_Gi_RimMix_Pow[1] = it.GiEqualization;
        gpu.Toony_Gi_RimMix_Pow[2] = it.RimLightingMix;
        gpu.Toony_Gi_RimMix_Pow[3] = it.RimFresnelPower;
        gpu.RimColor_Lift[0] = it.RimColor.x;
        gpu.RimColor_Lift[1] = it.RimColor.y;
        gpu.RimColor_Lift[2] = it.RimColor.z;
        gpu.RimColor_Lift[3] = it.RimLift;
        gpu.Matcap_AlphaScale[0] = it.MatcapFactor.x;
        gpu.Matcap_AlphaScale[1] = it.MatcapFactor.y;
        gpu.Matcap_AlphaScale[2] = it.MatcapFactor.z;
        gpu.Matcap_AlphaScale[3] = it.BaseColorAlpha;
        gpu.OutlineCol_Width[0] = it.OutlineColor.x;
        gpu.OutlineCol_Width[1] = it.OutlineColor.y;
        gpu.OutlineCol_Width[2] = it.OutlineColor.z;
        gpu.OutlineCol_Width[3] = it.OutlineWidthFactor;
        gpu.OutlineMix_Flags[0] = it.OutlineLightingMix;
        gpu.OutlineMix_Flags[1] = static_cast<float>(it.OutlineWidthMode);
        gpu.OutlineMix_Flags[2] = static_cast<float>(it.AnimeFlags);
        gpu.OutlineMix_Flags[3] = 0.0f;
        gpu.HeadFwd_Pad[0] = it.HeadForward.x;
        gpu.HeadFwd_Pad[1] = it.HeadForward.y;
        gpu.HeadFwd_Pad[2] = it.HeadForward.z;
        gpu.HeadFwd_Pad[3] = 0.0f;
        if (bindlessActive) {
            gpu.BindlessTex0[0] = RegisterBindlessTexture(it.AlbedoView ? it.AlbedoView : m_DefaultWhiteView, VK_NULL_HANDLE, 0u);
            gpu.BindlessTex0[1] = RegisterBindlessTexture(it.NormalView ? it.NormalView : m_DefaultNormalView, VK_NULL_HANDLE, 1u);
            gpu.BindlessTex0[2] = RegisterBindlessTexture(it.ArmView ? it.ArmView : m_DefaultArmView, VK_NULL_HANDLE, 2u);
            gpu.BindlessTex0[3] = RegisterBindlessTexture(it.ShadeView ? it.ShadeView : m_DefaultWhiteView, VK_NULL_HANDLE, 0u);
            gpu.BindlessTex1[0] = RegisterBindlessTexture(it.MatcapView ? it.MatcapView : m_DefaultBlackView, VK_NULL_HANDLE, 3u);
            gpu.BindlessTex1[1] = 0u;
            gpu.BindlessTex1[2] = 1u;
            gpu.BindlessTex1[3] = 0u;
        }

        // O(1) generation-stamped material deduplication (prevents 4096 SSBO overflow on megascenes)
        auto* mappedMats = static_cast<VulkanMaterialGpu*>(m_MaterialSSBOMapped[m_CurrentFrame]);
        const uint64_t h = HashMaterialGpuVK(gpu);
        const size_t mask = VulkanRenderScratch::kMatCacheSize - 1u;
        size_t idx = static_cast<size_t>(h) & mask;
        for (size_t probe = 0; probe < 16u; ++probe) {
            auto& entry = scratch.MatCache[idx];
            if (entry.Generation != scratch.MatCacheGen) {
                if (nextMaterialSlot >= MAX_MATERIALS_PER_FRAME) {
                    return 0;
                }
                const uint32_t slot = nextMaterialSlot++;
                mappedMats[slot] = gpu;
                entry.Generation = scratch.MatCacheGen;
                entry.Hash = h;
                entry.MaterialSlot = slot;
                return slot;
            }
            if (entry.Hash == h &&
                std::memcmp(&mappedMats[entry.MaterialSlot], &gpu, sizeof(VulkanMaterialGpu)) == 0) {
                return entry.MaterialSlot;
            }
            idx = (idx + 1u) & mask;
        }
        if (nextMaterialSlot >= MAX_MATERIALS_PER_FRAME) {
            return 0;
        }
        const uint32_t slot = nextMaterialSlot++;
        mappedMats[slot] = gpu;
        return slot;
    };

    auto allocExtraMatrix = [&](const Mat4& mat) -> uint32_t {
        if (!m_ObjExtraSSBOMapped[m_CurrentFrame] || nextObjExtraSlot >= MAX_OBJECT_EXTRA) {
            return 0;
        }
        const uint32_t slot = nextObjExtraSlot++;
        static_cast<Mat4*>(m_ObjExtraSSBOMapped[m_CurrentFrame])[slot] = mat;
        return slot;
    };

    auto allocObjExtra = [&](uint64_t objKey, const Mat4& currModel) -> uint32_t {
        if (!m_ObjExtraSSBOMapped[m_CurrentFrame] || nextObjExtraSlot >= MAX_OBJECT_EXTRA) {
            return 0;
        }
        const uint32_t slot = nextObjExtraSlot++;
        Mat4 prevModel = currModel;
        auto it = m_PrevModelMap.find(objKey);
        if (it != m_PrevModelMap.end()) {
            prevModel = it->second;
        }
        static_cast<Mat4*>(m_ObjExtraSSBOMapped[m_CurrentFrame])[slot] = prevModel;
        m_PrevModelMap[objKey] = currModel;
        return slot;
    };

    auto allocBonePalette = [&](uint64_t objKey, const float* matData, size_t floatCount) -> uint32_t {
        if (!matData || floatCount == 0 || nextBonePaletteSlot >= MAX_SKIN_PALETTES_PER_FRAME) {
            return 0;
        }
        const uint32_t slot = nextBonePaletteSlot++;
        const uint32_t byteOffset = slot * static_cast<uint32_t>(BONE_PALETTE_STRIDE);
        const size_t copyBytes = std::min<size_t>(floatCount * sizeof(float), static_cast<size_t>(BONE_PALETTE_STRIDE));
        uint8_t* dstCurr = static_cast<uint8_t*>(m_BoneSSBOMapped[m_CurrentFrame]) + byteOffset;
        std::memcpy(dstCurr, matData, copyBytes);

        uint8_t* dstPrev = static_cast<uint8_t*>(m_PrevBoneSSBOMapped[m_CurrentFrame]) + byteOffset;
        const size_t matCount = std::min<size_t>(floatCount / 16u, 256u);
        auto it = m_PrevBoneMap.find(objKey);
        if (it != m_PrevBoneMap.end() && it->second.size() == matCount && matCount > 0) {
            std::memcpy(dstPrev, it->second.data(), matCount * sizeof(Mat4));
        } else {
            std::memcpy(dstPrev, matData, copyBytes);
        }
        if (matCount > 0) {
            auto& saved = m_PrevBoneMap[objKey];
            saved.resize(matCount);
            std::memcpy(saved.data(), matData, matCount * sizeof(Mat4));
        }
        return byteOffset;
    };

    auto appendModelDraw = [&](uint64_t objBaseKey, const Model* mdl, const Mat4& worldXform,
                               const Vec3& tint, float metallic, float roughness, float ao, float emissive,
                               float uvScale, bool castsShadow,
                               Texture2D* overrideAlbedoTex, const std::string& overrideAlbedoPath,
                               Texture2D* overrideNormalTex, const std::string& overrideNormalPath,
                               Texture2D* overrideArmTex, const std::string& overrideArmPath,
                               bool allowSkinning, bool shadowOnly = false,
                               float clearCoat = 0.0f, float clearCoatRoughness = 0.1f,
                               float anisotropy = 0.0f, float sssStrength = 0.0f,
                               const VulkanAnimeOverride* animeOverride = nullptr) {
        if (!mdl) return;
        const VulkanModelCacheEntry* gpuModel = GetOrCreateModelSubmeshes(mdl);
        if (!gpuModel) return;
        const auto& cpuSubs = mdl->GetSubmeshes();
        const bool isSingleSubmesh = gpuModel->Submeshes.size() <= 1;

        Vec3 modelHeadFwd{0.0f, 0.0f, 0.0f};
        if (mdl->IsVRMModel()) {
            Mat4 headLocal = Mat4::Identity();
            if (mdl->GetBoneTransform("head", headLocal)) {
                const Vec3 fwdLocal = mdl->FacesPositiveZ() ? Vec3(0.0f, 0.0f, 1.0f) : Vec3(0.0f, 0.0f, -1.0f);
                const Mat4 headWorld = worldXform * headLocal;
                const Vec3 hw = Vec3(
                    headWorld.m[0] * fwdLocal.x + headWorld.m[4] * fwdLocal.y + headWorld.m[8]  * fwdLocal.z,
                    headWorld.m[1] * fwdLocal.x + headWorld.m[5] * fwdLocal.y + headWorld.m[9]  * fwdLocal.z,
                    headWorld.m[2] * fwdLocal.x + headWorld.m[6] * fwdLocal.y + headWorld.m[10] * fwdLocal.z);
                if (hw.LengthSquared() > 1e-6f) modelHeadFwd = hw.Normalized();
            }
        }

        for (size_t si = 0; si < gpuModel->Submeshes.size(); ++si) {
            const VulkanGpuMesh& subMesh = gpuModel->Submeshes[si];
            if (subMesh.VertexBuffer == VK_NULL_HANDLE || subMesh.IndexBuffer == VK_NULL_HANDLE || subMesh.IndexCount == 0) {
                continue;
            }
            const uint64_t subKey = objBaseKey ^ (static_cast<uint64_t>(si) * 0x9E3779B97F4A7C15ull);
            VulkanDrawItem item;
            const Vec3 linearTint = SrgbToLinearVec3(tint);
            item.Mesh = &subMesh;
            item.Model = worldXform;
            item.ObjKey = subKey;
            item.ModelEntityKey = objBaseKey;
            item.SourceModel = gpuModel->HasImpostorEligibleSubmeshes ? mdl : nullptr;
            item.ModelLocalCenter = gpuModel->CombinedBoundsCenter;
            item.ModelBoundingRadius = gpuModel->CombinedBoundingRadius;
            item.EntityTint = linearTint;
            item.AlbedoTint = linearTint;
            item.Metallic = metallic;
            item.Roughness = roughness;
            item.AO = ao;
            item.Emissive = emissive;
            item.UVScale = uvScale;
            item.ShadowOnly = shadowOnly;
            item.AlphaMode = subMesh.AlphaMode;
            item.RenderQueueOffset = subMesh.RenderQueueOffset;
            item.CastsShadow = castsShadow && (subMesh.AlphaMode != static_cast<uint8_t>(MaterialAlphaMode::Blend));
            item.AlphaCutout = (subMesh.AlphaMode == static_cast<uint8_t>(MaterialAlphaMode::Mask) || subMesh.HasAlphaCutout)
                ? std::clamp(subMesh.AlphaCutoff > 0.01f ? subMesh.AlphaCutoff : 0.5f, 0.01f, 0.99f)
                : 0.0f;
            if (animeOverride && animeOverride->HasMatAssetAlpha) {
                item.AlphaMode = animeOverride->AlphaMode;
                item.CastsShadow = castsShadow && (item.AlphaMode != static_cast<uint8_t>(MaterialAlphaMode::Blend));
                item.AlphaCutout = (item.AlphaMode == static_cast<uint8_t>(MaterialAlphaMode::Mask))
                    ? std::clamp(animeOverride->AlphaCutoff > 0.01f ? animeOverride->AlphaCutoff : 0.5f, 0.01f, 0.99f)
                    : 0.0f;
            }
            item.ClearCoat = clearCoat;
            item.ClearCoatRoughness = clearCoatRoughness;
            item.Anisotropy = anisotropy;
            item.SSSStrength = sssStrength;
            item.HeadForward = modelHeadFwd;

            // Honor per-submesh PBR & VRM MToon material factors
            const bool hasCpuSub = (si < cpuSubs.size());
            bool useEmissiveAsAlbedo = false;
            bool isSubMToon = false;
            bool isSubFoliage = false;
            if (hasCpuSub) {
                const Submesh& cpuSub = cpuSubs[si];
                isSubMToon = cpuSub.IsMToon;
                isSubFoliage = cpuSub.IsFoliage;
                item.AlbedoTint = Vec3(linearTint.x * cpuSub.BaseColorFactor.x,
                                       linearTint.y * cpuSub.BaseColorFactor.y,
                                       linearTint.z * cpuSub.BaseColorFactor.z);
                item.BaseColorAlpha = std::clamp(cpuSub.BaseColorFactor.w, 0.0f, 1.0f);
                const bool subHasArm = (subMesh.ArmView != VK_NULL_HANDLE && subMesh.ArmView != m_DefaultArmView);
                if (!isSingleSubmesh) {
                    item.Metallic = (subHasArm || cpuSub.IsMToon) ? 0.0f : std::clamp(std::max(metallic, cpuSub.MetallicFactor), 0.0f, 1.0f);
                    item.Roughness = subHasArm
                        ? std::clamp(cpuSub.RoughnessFactor, 0.05f, 1.0f)
                        : ((cpuSub.RoughnessFactor < 0.99f) ? std::clamp(cpuSub.RoughnessFactor, 0.05f, 1.0f) : roughness);
                } else {
                    if (!subHasArm && !cpuSub.IsMToon && metallic <= 0.001f && cpuSub.MetallicFactor > 0.001f) {
                        item.Metallic = std::clamp(cpuSub.MetallicFactor, 0.0f, 1.0f);
                    }
                    if (std::fabs(roughness - 0.5f) < 0.02f && cpuSub.RoughnessFactor < 0.99f) {
                        item.Roughness = std::clamp(cpuSub.RoughnessFactor, 0.05f, 1.0f);
                    }
                }
                if (cpuSub.ClearCoat > item.ClearCoat) {
                    item.ClearCoat = cpuSub.ClearCoat;
                    item.ClearCoatRoughness = cpuSub.ClearCoatRoughness;
                }
                item.SSSStrength = std::max(item.SSSStrength, cpuSub.SSSStrength);
                const float emMax = std::max(cpuSub.EmissiveFactor.x, std::max(cpuSub.EmissiveFactor.y, cpuSub.EmissiveFactor.z));
                if (emMax > 0.05f) {
                    item.Emissive = std::max(item.Emissive, emMax * 4.2f);
                    if (subMesh.EmissiveView != VK_NULL_HANDLE) {
                        useEmissiveAsAlbedo = true;
                    } else {
                        item.AlbedoTint = Vec3(
                            std::max(item.AlbedoTint.x, cpuSub.EmissiveFactor.x),
                            std::max(item.AlbedoTint.y, cpuSub.EmissiveFactor.y),
                            std::max(item.AlbedoTint.z, cpuSub.EmissiveFactor.z));
                    }
                }

                const bool useMToonParams = cpuSub.IsMToon ||
                    (animeOverride && (animeOverride->ShadingModel == 6u || animeOverride->ShadingModel == 7u));
                if (useMToonParams) {
                    item.Metallic = 0.0f;
                    item.ShadeColor = cpuSub.ShadeColorFactor;
                    item.ShadingShift = cpuSub.ShadingShiftFactor;
                    item.ShadingToony = cpuSub.ShadingToonyFactor;
                    item.RimColor = cpuSub.RimColorFactor;
                    item.RimFresnelPower = cpuSub.RimFresnelPower;
                    item.RimLightingMix = cpuSub.RimLightingMixFactor;
                    item.RimLift = cpuSub.RimLiftFactor;
                    item.MatcapFactor = cpuSub.MatcapFactor;
                    item.GiEqualization = cpuSub.GiEqualizationFactor;
                    item.OutlineWidthMode = static_cast<uint8_t>(cpuSub.OutlineMode);
                    item.OutlineWidthFactor = cpuSub.OutlineWidthFactor;
                    item.OutlineColor = cpuSub.OutlineColorFactor;
                    item.OutlineLightingMix = cpuSub.OutlineLightingMixFactor;
                    if (cpuSub.Role == SubmeshRole::Face) item.AnimeFlags |= 1u;
                    if (cpuSub.Role == SubmeshRole::Hair) item.AnimeFlags |= 2u;
                    if (cpuSub.Role == SubmeshRole::Eye)  item.AnimeFlags |= 4u;
                    if (cpuSub.Role == SubmeshRole::Skin) item.AnimeFlags |= 8u;
                }
            }

            VkImageView alView = useEmissiveAsAlbedo ? subMesh.EmissiveView : subMesh.AlbedoView;
            VkImageView noView = subMesh.NormalView;
            VkImageView arView = subMesh.ArmView;
            VkImageView shView = subMesh.ShadeView ? subMesh.ShadeView : m_DefaultWhiteView;
            VkImageView mcView = subMesh.MatcapView ? subMesh.MatcapView : m_DefaultBlackView;

            if (animeOverride && (animeOverride->ShadingModel == 6u || animeOverride->ShadingModel == 7u ||
                                  animeOverride->OutlineWidth > 0.00001f || animeOverride->HasMatAssetAnime)) {
                item.ShadeColor = SrgbToLinearVec3(animeOverride->ShadeColor);
                item.ShadingShift = animeOverride->ShadingShift;
                item.ShadingToony = animeOverride->ShadingToony;
                item.RimColor = SrgbToLinearVec3(animeOverride->RimColor);
                item.RimFresnelPower = animeOverride->RimPower;
                item.RimLift = animeOverride->RimLift;
                item.OutlineLightingMix = animeOverride->OutlineLightingMix;
                item.GiEqualization = animeOverride->GiEqualization;
                if (animeOverride->OutlineWidth > 0.00001f && animeOverride->OutlineWidthMode != 0u) {
                    item.OutlineWidthMode = animeOverride->OutlineWidthMode;
                    item.OutlineWidthFactor = animeOverride->OutlineWidth;
                    item.OutlineColor = SrgbToLinearVec3(animeOverride->OutlineColor);
                } else if (animeOverride->OutlineWidthMode == 0u) {
                    item.OutlineWidthMode = 0u;
                    item.OutlineWidthFactor = 0.0f;
                }
                if (!animeOverride->ShadeMapPath.empty()) {
                    shView = ResolveTextureView(nullptr, animeOverride->ShadeMapPath, true, shView);
                }
                if (!animeOverride->MatcapMapPath.empty()) {
                    mcView = ResolveTextureView(nullptr, animeOverride->MatcapMapPath, true, mcView);
                    item.MatcapFactor = animeOverride->MatcapFactor;
                }
            }

            if (isSingleSubmesh || alView == m_DefaultWhiteView) {
                if (overrideAlbedoTex) {
                    alView = ResolveTextureView(overrideAlbedoTex, "", true, alView);
                } else if (!overrideAlbedoPath.empty()) {
                    alView = ResolveTextureView(nullptr, overrideAlbedoPath, true, alView);
                }
            }
            if (isSingleSubmesh || noView == m_DefaultNormalView) {
                if (overrideNormalTex) {
                    noView = ResolveTextureView(overrideNormalTex, "", false, noView);
                } else if (!overrideNormalPath.empty()) {
                    noView = ResolveTextureView(nullptr, overrideNormalPath, false, noView);
                }
            }
            if (isSingleSubmesh || arView == m_DefaultArmView) {
                if (overrideArmTex) {
                    arView = ResolveTextureView(overrideArmTex, "", false, arView);
                } else if (!overrideArmPath.empty()) {
                    if (IsStandaloneRoughnessPathVK(overrideArmPath)) {
                        auto packedOrm = Texture2D::GetOrLoadPackedORM("", overrideArmPath, "");
                        arView = ResolveTextureView(packedOrm.get(), "", false, arView);
                    } else {
                        arView = ResolveTextureView(nullptr, overrideArmPath, false, arView);
                    }
                }
            }

            item.AlbedoView = alView ? alView : m_DefaultWhiteView;
            item.NormalView = noView ? noView : m_DefaultNormalView;
            item.ArmView    = arView ? arView : m_DefaultArmView;
            item.ShadeView  = shView ? shView : m_DefaultWhiteView;
            item.MatcapView = mcView ? mcView : m_DefaultBlackView;

            int mask = 0;
            if (item.AlbedoView != m_DefaultWhiteView)  mask |= 1;
            if (item.NormalView != m_DefaultNormalView) mask |= 2;
            if (item.ArmView    != m_DefaultArmView)    mask |= 4;
            if (item.ShadeView  != m_DefaultWhiteView)  mask |= 8;
            if (item.MatcapView != m_DefaultBlackView)  mask |= 16;
            item.TextureMask = static_cast<float>(mask);

            item.MaterialIndex = allocMaterialSlot(item);

            const uint8_t ovShading = animeOverride ? animeOverride->ShadingModel : 0u;
            const bool isSkinnedDraw = allowSkinning && subMesh.IsSkinned && si < cpuSubs.size() && !cpuSubs[si].SkinMatrixData.empty();
            if (ovShading == 7u || (ovShading == 0u && isSubFoliage && isSubMToon)) {
                item.Mode = 7.0f;
            } else if (ovShading == 6u || isSubMToon) {
                item.Mode = 6.0f;
            } else if (isSkinnedDraw) {
                item.Mode = 2.0f;
            } else {
                item.Mode = 0.0f;
            }

            if (isSkinnedDraw) {
                item.ObjExtraIndex = allocObjExtra(subKey, worldXform);
                item.BoneOffset = allocBonePalette(subKey, cpuSubs[si].SkinMatrixData.data(), cpuSubs[si].SkinMatrixData.size());
                skinnedItems.push_back(item);
            } else {
                staticItems.push_back(item);
            }
        }
    };

    if (scene) {
        for (const auto& ent : scene->GetEntities()) {
            if (!ent.Tag.Active) continue;
            // Dedicated CharacterModel handles player mesh, rig animation & weapon orientation cleanly
            if (renderer && renderer->GetCharacter() && IsPlayerEntity(ent)) continue;
            const Mat4 world = scene->GetWorldTransform(ent.ID);
            const uint64_t entKey = (static_cast<uint64_t>(ent.ID) << 20) ^ 0x100001ull;

            if (ent.HasMesh) {
                float clearCoat = ent.Mesh.ClearCoat;
                float clearCoatRoughness = ent.Mesh.ClearCoatRoughness;
                float anisotropy = ent.Mesh.Anisotropy;
                float sssStrength = ent.Mesh.SSSStrength;
                Vec3 effBaseColor = ent.Mesh.BaseColor;
                float effMetallic = ent.Mesh.Metallic;
                float effRoughness = ent.Mesh.Roughness;
                float effAO = ent.Mesh.AO;
                float effEmissive = ent.Mesh.Emissive;
                float effUVScale = ent.Mesh.UVScale.x;
                bool effUseTriplanar = ent.Mesh.UseTriplanar;
                float effTriplanarScale = ent.Mesh.TriplanarScale;
                std::string effAlbedoPath = ent.Mesh.AlbedoTexturePath;
                std::string effNormalPath = ent.Mesh.NormalTexturePath;
                std::string effArmPath = ent.Mesh.RoughnessTexturePath;
                VulkanAnimeOverride animeOv{};
                animeOv.ShadingModel = ent.Mesh.ShadingModel;
                animeOv.ShadeColor = ent.Mesh.ShadeColor;
                animeOv.ShadingShift = ent.Mesh.ShadingShift;
                animeOv.ShadingToony = ent.Mesh.ShadingToony;
                animeOv.RimColor = ent.Mesh.RimColor;
                animeOv.RimPower = ent.Mesh.RimPower;
                animeOv.RimLift = ent.Mesh.RimLift;
                animeOv.OutlineWidth = ent.Mesh.OutlineWidth;
                animeOv.OutlineColor = ent.Mesh.OutlineColor;
                std::shared_ptr<MaterialAsset> matAsset = nullptr;

                if (!ent.Mesh.MaterialAssetPath.empty()) {
                    matAsset = MaterialManager::GetOrLoad(ent.Mesh.MaterialAssetPath);
                    if (matAsset) {
                        if (effAlbedoPath.empty()) effAlbedoPath = matAsset->AlbedoMapPath;
                        if (effNormalPath.empty()) effNormalPath = matAsset->NormalMapPath;
                        if (effArmPath.empty())    effArmPath    = matAsset->MetallicRoughnessMapPath;
                        if (std::fabs(effBaseColor.x - 1.0f) < 0.01f &&
                            std::fabs(effBaseColor.y - 1.0f) < 0.01f &&
                            std::fabs(effBaseColor.z - 1.0f) < 0.01f) {
                            effBaseColor = matAsset->BaseColor;
                        }
                        if (effEmissive <= 0.001f && matAsset->Emissive > 0.001f) {
                            effEmissive = matAsset->Emissive;
                            if (matAsset->EmissiveColor.x + matAsset->EmissiveColor.y + matAsset->EmissiveColor.z > 0.01f) {
                                effBaseColor = matAsset->EmissiveColor;
                            }
                        }
                        if (ent.Mesh.Metallic == 0.0f && matAsset->Metallic > 0.0f) effMetallic = matAsset->Metallic;
                        if (std::fabs(ent.Mesh.Roughness - 0.5f) < 0.01f) effRoughness = matAsset->Roughness;
                        if (std::fabs(ent.Mesh.AO - 1.0f) < 0.01f) effAO = matAsset->AO;
                        if (std::fabs(ent.Mesh.UVScale.x - 1.0f) < 0.01f && matAsset->UVScale.x > 0.01f) effUVScale = matAsset->UVScale.x;
                        if (!effUseTriplanar && matAsset->UseTriplanar) {
                            effUseTriplanar = true;
                            effTriplanarScale = matAsset->TriplanarScale;
                        }
                        if (clearCoat == 0.0f) clearCoat = matAsset->ClearCoat;
                        if (clearCoatRoughness == 0.1f && matAsset->ClearCoatRoughness != 0.1f) clearCoatRoughness = matAsset->ClearCoatRoughness;
                        if (anisotropy == 0.0f) anisotropy = matAsset->Anisotropy;
                        if (sssStrength == 0.0f) sssStrength = matAsset->SSSStrength;

                        animeOv.DoubleSided = matAsset->DoubleSided;
                        if (matAsset->AlphaMode != 0 || std::fabs(matAsset->AlphaCutoff - 0.5f) > 1e-4f) {
                            animeOv.AlphaMode = matAsset->AlphaMode;
                            animeOv.AlphaCutoff = matAsset->AlphaCutoff;
                            animeOv.HasMatAssetAlpha = true;
                        }
                        const bool matHasAnime = (matAsset->Shading != ShadingModel::PBR ||
                                                  matAsset->OutlineWidth > 0.0f ||
                                                  matAsset->AlphaMode != 0 ||
                                                  !matAsset->ShadeTexturePath.empty() ||
                                                  !matAsset->MatcapTexturePath.empty());
                        if (matHasAnime) {
                            animeOv.HasMatAssetAnime = true;
                            animeOv.ShadingModel = (ent.Mesh.ShadingModel != 0u) ? ent.Mesh.ShadingModel : static_cast<uint8_t>(matAsset->Shading);
                            animeOv.ShadeColor = matAsset->ShadeColor;
                            animeOv.ShadingShift = matAsset->ShadingShift;
                            animeOv.ShadingToony = matAsset->ShadingToony;
                            animeOv.RimColor = matAsset->RimColor;
                            animeOv.RimPower = matAsset->RimPower;
                            animeOv.RimLift = matAsset->RimLift;
                            animeOv.OutlineWidthMode = matAsset->OutlineWidthMode;
                            animeOv.OutlineWidth = matAsset->OutlineWidth;
                            animeOv.OutlineColor = matAsset->OutlineColor;
                            animeOv.OutlineLightingMix = matAsset->OutlineLightingMix;
                            animeOv.GiEqualization = matAsset->GiEqualization;
                            animeOv.MatcapFactor = matAsset->MatcapFactor;

                            // Re-apply explicit non-default entity-level MeshComponent overrides on top
                            if (std::fabs(ent.Mesh.ShadeColor.x - 0.85f) > 1e-3f ||
                                std::fabs(ent.Mesh.ShadeColor.y - 0.78f) > 1e-3f ||
                                std::fabs(ent.Mesh.ShadeColor.z - 0.82f) > 1e-3f) {
                                animeOv.ShadeColor = ent.Mesh.ShadeColor;
                            }
                            if (std::fabs(ent.Mesh.ShadingShift - (-0.1f)) > 1e-3f) animeOv.ShadingShift = ent.Mesh.ShadingShift;
                            if (std::fabs(ent.Mesh.ShadingToony - 0.9f) > 1e-3f) animeOv.ShadingToony = ent.Mesh.ShadingToony;
                            if (ent.Mesh.RimColor.x > 1e-4f || ent.Mesh.RimColor.y > 1e-4f || ent.Mesh.RimColor.z > 1e-4f) {
                                animeOv.RimColor = ent.Mesh.RimColor;
                            }
                            if (std::fabs(ent.Mesh.RimPower - 3.0f) > 1e-3f) animeOv.RimPower = ent.Mesh.RimPower;
                            if (std::fabs(ent.Mesh.RimLift - 0.1f) > 1e-3f) animeOv.RimLift = ent.Mesh.RimLift;
                            if (ent.Mesh.OutlineWidth > 0.00001f) {
                                animeOv.OutlineWidth = ent.Mesh.OutlineWidth;
                                if (animeOv.OutlineWidthMode == 0u) animeOv.OutlineWidthMode = 1u;
                            }
                            if (std::fabs(ent.Mesh.OutlineColor.x - 0.05f) > 1e-3f ||
                                std::fabs(ent.Mesh.OutlineColor.y - 0.04f) > 1e-3f ||
                                std::fabs(ent.Mesh.OutlineColor.z - 0.06f) > 1e-3f) {
                                animeOv.OutlineColor = ent.Mesh.OutlineColor;
                            }
                        }
                        animeOv.ShadeMapPath = matAsset->ShadeTexturePath;
                        animeOv.MatcapMapPath = matAsset->MatcapTexturePath;
                    }
                }

                if (!ent.Mesh.ModelPath.empty()) {
                    auto mdl = ModelManager::GetOrLoadModel(ent.Mesh.ModelPath);
                    if (mdl) {
                        appendModelDraw(entKey, mdl.get(), world, effBaseColor,
                                        effMetallic, effRoughness, effAO, effEmissive,
                                        effUVScale, ent.Mesh.CastsShadow,
                                        nullptr, effAlbedoPath,
                                        nullptr, effNormalPath,
                                        nullptr, effArmPath, false, false,
                                        clearCoat, clearCoatRoughness, anisotropy, sssStrength,
                                        &animeOv);
                        continue;
                    }
                }

                // Procedural Primitive Shapes (Cube / Sphere / Cylinder / Plane)
                VulkanDrawItem item;
                if (ent.Mesh.Shape == MeshShape::Sphere)        item.Mesh = &m_SphereMesh;
                else if (ent.Mesh.Shape == MeshShape::Cylinder) item.Mesh = &m_CylinderMesh;
                else                                            item.Mesh = &m_CubeMesh;

                item.Model = world;
                item.ObjKey = entKey ^ 0x200002ull;
                const bool defaultTint = (std::fabs(effBaseColor.x - 1.0f) < 0.01f &&
                                          std::fabs(effBaseColor.y - 1.0f) < 0.01f &&
                                          std::fabs(effBaseColor.z - 1.0f) < 0.01f &&
                                          effAlbedoPath.empty() &&
                                          matAsset == nullptr &&
                                          animeOv.ShadingModel == 0u);
                item.AlbedoTint = SrgbToLinearVec3(defaultTint ? GetMaterialPresetColor(ent.Mesh.MaterialType) : effBaseColor);
                item.Metallic = effMetallic;
                item.Roughness = effRoughness;
                item.AO = effAO;
                item.Emissive = effEmissive;
                item.UVScale = effUVScale;
                item.AlphaMode = animeOv.AlphaMode;
                item.CastsShadow = ent.Mesh.CastsShadow && (item.AlphaMode != static_cast<uint8_t>(MaterialAlphaMode::Blend));
                item.AlphaCutout = (item.AlphaMode == static_cast<uint8_t>(MaterialAlphaMode::Mask))
                    ? std::clamp(animeOv.AlphaCutoff > 0.01f ? animeOv.AlphaCutoff : 0.5f, 0.01f, 0.99f)
                    : 0.0f;
                item.Mode = (animeOv.ShadingModel == 6u || animeOv.ShadingModel == 7u)
                    ? static_cast<float>(animeOv.ShadingModel)
                    : (effUseTriplanar ? 3.0f : 0.0f);
                item.TriplanarScale = effTriplanarScale;
                item.ClearCoat = clearCoat;
                item.ClearCoatRoughness = clearCoatRoughness;
                item.Anisotropy = anisotropy;
                item.SSSStrength = sssStrength;
                item.ShadeColor = SrgbToLinearVec3(animeOv.ShadeColor);
                item.ShadingShift = animeOv.ShadingShift;
                item.ShadingToony = animeOv.ShadingToony;
                item.RimColor = SrgbToLinearVec3(animeOv.RimColor);
                item.RimFresnelPower = animeOv.RimPower;
                item.RimLift = animeOv.RimLift;
                item.OutlineLightingMix = animeOv.OutlineLightingMix;
                item.GiEqualization = animeOv.GiEqualization;
                if (animeOv.OutlineWidth > 0.00001f && animeOv.OutlineWidthMode != 0u) {
                    item.OutlineWidthMode = animeOv.OutlineWidthMode;
                    item.OutlineWidthFactor = animeOv.OutlineWidth;
                    item.OutlineColor = SrgbToLinearVec3(animeOv.OutlineColor);
                }

                item.AlbedoView = !effAlbedoPath.empty()
                    ? ResolveTextureView(nullptr, effAlbedoPath, true, m_DefaultWhiteView)
                    : m_DefaultWhiteView;
                item.NormalView = !effNormalPath.empty()
                    ? ResolveTextureView(nullptr, effNormalPath, false, m_DefaultNormalView)
                    : m_DefaultNormalView;
                if (!effArmPath.empty()) {
                    if (matAsset && matAsset->MetallicRoughnessTexture && effArmPath == matAsset->MetallicRoughnessMapPath) {
                        item.ArmView = ResolveTextureView(matAsset->MetallicRoughnessTexture.get(), "", false, m_DefaultArmView);
                    } else if (IsStandaloneRoughnessPathVK(effArmPath)) {
                        auto packedOrm = Texture2D::GetOrLoadPackedORM(matAsset ? matAsset->AOMapPath : "", effArmPath, "");
                        item.ArmView = ResolveTextureView(packedOrm.get(), "", false, m_DefaultArmView);
                    } else {
                        item.ArmView = ResolveTextureView(nullptr, effArmPath, false, m_DefaultArmView);
                    }
                } else {
                    item.ArmView = m_DefaultArmView;
                }
                item.ShadeView = !animeOv.ShadeMapPath.empty()
                    ? ResolveTextureView(nullptr, animeOv.ShadeMapPath, true, m_DefaultWhiteView)
                    : m_DefaultWhiteView;
                item.MatcapView = !animeOv.MatcapMapPath.empty()
                    ? ResolveTextureView(nullptr, animeOv.MatcapMapPath, true, m_DefaultBlackView)
                    : m_DefaultBlackView;
                if (item.MatcapView != m_DefaultBlackView) {
                    item.MatcapFactor = animeOv.MatcapFactor;
                }

                int mask = 0;
                if (item.AlbedoView != m_DefaultWhiteView)  mask |= 1;
                if (item.NormalView != m_DefaultNormalView) mask |= 2;
                if (item.ArmView    != m_DefaultArmView)    mask |= 4;
                if (item.ShadeView  != m_DefaultWhiteView)  mask |= 8;
                if (item.MatcapView != m_DefaultBlackView)  mask |= 16;
                item.TextureMask = static_cast<float>(mask);
                item.MaterialIndex = allocMaterialSlot(item);
                staticItems.push_back(item);
            }

            if (ent.HasSkeletalMesh && ent.SkeletalMesh.Enabled && !ent.SkeletalMesh.ModelPath.empty()) {
                auto mdl = ModelManager::GetOrLoadModel(ent.SkeletalMesh.ModelPath);
                if (mdl) {
                    if (!ent.SkeletalMesh.CachedPoseData.empty()) {
                        AnimPose npcPose;
                        npcPose.Data = ent.SkeletalMesh.CachedPoseData;
                        mdl->ApplyAnimationPose(npcPose);
                    }
                    float skelSss = 0.65f;
                    appendModelDraw(entKey ^ 0x300003ull, mdl.get(), world, {1.0f, 1.0f, 1.0f},
                                    0.05f, 0.55f, 1.0f, 0.0f, 1.0f, ent.SkeletalMesh.CastsShadow,
                                    nullptr, ent.SkeletalMesh.AlbedoTexturePath,
                                    nullptr, "", nullptr, "", true, false,
                                    0.0f, 0.1f, 0.0f, skelSss);
                }
            }

            if (ent.HasDecal && ent.Decal.Opacity > 0.005f) {
                const Mat4 decalWorld = world * Mat4::Scale(ent.Decal.Size);
                Mat4 invDecalWorld = Mat4::Identity();
                InvertMatrix4x4(decalWorld, invDecalWorld);
                VulkanDrawItem dec{};
                dec.Mesh = &m_CubeMesh;
                dec.Model = decalWorld;
                dec.ObjExtraIndex = allocExtraMatrix(invDecalWorld);
                dec.AlbedoTint = ent.Decal.Color;
                dec.Emissive = ent.Decal.Emissive;
                dec.UVScale = 1.0f;
                dec.Opacity = ent.Decal.Opacity;
                VkImageView decView = ent.Decal.Texture
                    ? ResolveTextureView(ent.Decal.Texture.get(), "", true, m_DefaultWhiteView)
                    : ResolveTextureView(nullptr, ent.Decal.TexturePath, true, m_DefaultWhiteView);
                dec.AlbedoView = decView ? decView : m_DefaultWhiteView;
                decalItems.push_back(dec);
            }

            // Unreal Engine-Style 3D Cinema Camera Rig (Editor Mode Only)
            const bool isCamActor = ent.HasCamera || (ent.Tag.Tag.find("Camera") != std::string::npos);
            if (isCamActor && camera && camera->IsFlyMode()) {
                const bool isPiloted = (renderer && renderer->GetPilotedCameraEntityID() == ent.ID) ||
                                       ((scene->GetWorldPosition(ent.ID) - camPos).LengthSquared() < 0.04f);
                if (!isPiloted) {
                    const bool isSelCam = (renderer && renderer->GetSelectedCameraEntityID() == ent.ID);
                    auto& camParts = scratch.CamParts;
                    camParts.clear();
                    Renderer3D::CollectCameraActorRenderParts(world, isSelCam, camParts);
                    for (size_t cpIdx = 0; cpIdx < camParts.size(); ++cpIdx) {
                        const auto& part = camParts[cpIdx];
                        VulkanDrawItem item;
                        if (part.Primitive == CharacterPartPrimitive::Sphere)        item.Mesh = &m_SphereMesh;
                        else if (part.Primitive == CharacterPartPrimitive::Cylinder) item.Mesh = &m_CylinderMesh;
                        else                                                         item.Mesh = &m_CubeMesh;
                        item.Model = part.WorldTransform;
                        item.ObjKey = entKey ^ (0x770000ull + cpIdx);
                        item.AlbedoTint = SrgbToLinearVec3(part.BaseColor);
                        item.Metallic = part.Metallic;
                        item.Roughness = part.Roughness;
                        item.AO = part.AO;
                        item.Emissive = part.Emissive;
                        item.CastsShadow = false;
                        item.ShadowOnly = false;
                        item.AlbedoView = m_DefaultWhiteView;
                        item.NormalView = m_DefaultNormalView;
                        item.ArmView    = m_DefaultArmView;
                        item.TextureMask = 0.0f;
                        staticItems.push_back(item);
                    }
                }
            }
        }
    }

    // Collect Hero Character Parts (Third Person full render+shadow, First Person shadow caster)
    if (renderer && renderer->GetCharacter()) {
        Camera3D fallbackCam;
        const Camera3D& camRef = camera ? *camera : fallbackCam;
        const bool isFirstPerson = (scene && scene->IsFirstPerson());
        auto& parts = scratch.HeroParts;
        parts.clear();
        renderer->GetCharacter()->CollectD3D12RenderParts(camRef, isFirstPerson, parts);
        for (size_t partIdx = 0; partIdx < parts.size(); ++partIdx) {
            const auto& part = parts[partIdx];
            const uint64_t partKey = 0xCAFE000000000000ull | (static_cast<uint64_t>(partIdx) << 16);
            if (part.Primitive == CharacterPartPrimitive::ModelAsset && part.MeshModel) {
                float heroSss = part.UseSkinning ? 0.65f : 0.0f;
                appendModelDraw(partKey, part.MeshModel, part.WorldTransform, part.BaseColor,
                                part.Metallic, part.Roughness, part.AO, part.Emissive,
                                1.0f, true,
                                part.AlbedoTex, "", part.NormalTex, "", part.ArmTex, "",
                                part.UseSkinning, isFirstPerson,
                                0.0f, 0.1f, 0.0f, heroSss);
            } else {
                VulkanDrawItem item;
                if (part.Primitive == CharacterPartPrimitive::Sphere)        item.Mesh = &m_SphereMesh;
                else if (part.Primitive == CharacterPartPrimitive::Cylinder) item.Mesh = &m_CylinderMesh;
                else                                                         item.Mesh = &m_CubeMesh;
                item.Model = part.WorldTransform;
                item.ObjKey = partKey;
                item.AlbedoTint = SrgbToLinearVec3(part.BaseColor);
                item.Metallic = part.Metallic;
                item.Roughness = part.Roughness;
                item.AO = part.AO;
                item.Emissive = part.Emissive;
                item.CastsShadow = true;
                item.ShadowOnly = isFirstPerson;
                item.SSSStrength = part.UseSkinning ? 0.65f : 0.0f;
                item.AlbedoView = part.AlbedoTex ? ResolveTextureView(part.AlbedoTex, "", true, m_DefaultWhiteView) : m_DefaultWhiteView;
                item.NormalView = part.NormalTex ? ResolveTextureView(part.NormalTex, "", false, m_DefaultNormalView) : m_DefaultNormalView;
                item.ArmView    = part.ArmTex    ? ResolveTextureView(part.ArmTex,    "", false, m_DefaultArmView)    : m_DefaultArmView;
                int mask = 0;
                if (item.AlbedoView != m_DefaultWhiteView)  mask |= 1;
                if (item.NormalView != m_DefaultNormalView) mask |= 2;
                if (item.ArmView    != m_DefaultArmView)    mask |= 4;
                item.TextureMask = static_cast<float>(mask);
                item.MaterialIndex = allocMaterialSlot(item);
                staticItems.push_back(item);
            }
        }
    }

    // Collect Native 3DGS EWA Conic Splats (HELA NEXUS: Morton BVH + SH 0..3 + Parallel LSD Radix Sort)
    static_assert(sizeof(VulkanGaussianInstance) == sizeof(NEXUS::GPUGaussianInstance),
                  "VulkanGaussianInstance layout must match NEXUS::GPUGaussianInstance");
    static_assert(offsetof(VulkanGaussianInstance, ScreenPosRadius) == offsetof(NEXUS::GPUGaussianInstance, ScreenPosRadius));
    static_assert(offsetof(VulkanGaussianInstance, Conic) == offsetof(NEXUS::GPUGaussianInstance, Conic));
    static_assert(offsetof(VulkanGaussianInstance, ColorAlpha) == offsetof(NEXUS::GPUGaussianInstance, ColorAlpha));

    size_t gaussianInstanceCount = 0;
    const int gsViewportW = std::max(1, static_cast<int>(std::lround(renderVpW)));
    const int gsViewportH = std::max(1, static_cast<int>(std::lround(renderVpH)));

    if (scene && renderer && renderer->GetNexusRasterizer() && m_GaussianSplatPipeline) {
        auto* nexus = renderer->GetNexusRasterizer();
        auto& splatEnts = scratch.SplatEnts;
        splatEnts.clear();
        for (const auto& ent : scene->GetEntities()) {
            if (!ent.Tag.Active || !ent.HasGaussianSplat || !ent.GaussianSplat.Enabled || ent.GaussianSplat.SplatPath.empty()) continue;
            const Mat4 world = scene->GetWorldTransform(ent.ID);
            const Vec3 wp = world.TransformPoint(Vec3(0.0f, 0.0f, 0.0f));
            splatEnts.push_back({ &ent, world, (wp - camPos).LengthSquared() });
        }

        if (splatEnts.size() > 1) {
            std::sort(splatEnts.begin(), splatEnts.end(), [](const VulkanSplatEntityEntry& a, const VulkanSplatEntityEntry& b) {
                return a.DistSq > b.DistSq;
            });
        }

        NEXUS::RasterizerCamera rCam;
        rCam.ViewMatrix = view;
        rCam.ProjMatrix = projUnjittered;
        rCam.CameraPos = camPos;
        rCam.ViewportWidth = gsViewportW;
        rCam.ViewportHeight = gsViewportH;
        rCam.NearPlane = 0.1f;
        rCam.EnableSpatialCulling = true;
        rCam.ZeroToOneDepth = true;

        if (splatEnts.size() == 1) {
            EntityRecord& rec = *const_cast<EntityRecord*>(splatEnts[0].Rec);
            const std::string& splatPath = rec.GaussianSplat.SplatPath;
            auto nexusModel = renderer->GetOrLoadNexusModel(splatPath);
            if (nexusModel && !nexusModel->IsEmpty()) {
                if (rec.GaussianSplat.GenerateFloorCollider && !rec.GaussianSplat.PhysicsInitialized) {
                    std::error_code ec;
                    const bool hasHcol = !splatPath.empty() && splatPath != "demo" &&
                                         std::filesystem::exists(splatPath + ".hcol", ec);
                    if (!hasHcol) {
                        renderer->SyncNexusFloorCollider(rec.ID, nexusModel->Bounds.Min, nexusModel->Bounds.Max,
                                                         nexusModel->FloorHeight, splatEnts[0].World,
                                                         rec.GaussianSplat.FloorHeightOffset);
                    }
                    rec.GaussianSplat.PhysicsInitialized = true;
                }
                nexus->SetSpatialHierarchy(renderer->GetNexusSpatialHierarchy(splatPath));
                rCam.SplatScale = rec.GaussianSplat.SplatScale;
                rCam.AlphaCutoff = rec.GaussianSplat.AlphaCutoff;
                rCam.EnableBoundingCrop = rec.GaussianSplat.EnableBoundingCrop;
                rCam.CropCenter = rec.GaussianSplat.CropCenter;
                rCam.CropHalfExtents = rec.GaussianSplat.CropHalfExtents;
                rCam.MaxLocalSplatScale = rec.GaussianSplat.MaxLocalSplatScale;
                rCam.MinFloaterOpacity = rec.GaussianSplat.MinFloaterOpacity;
                const bool hugeScene = nexusModel->Count() > 350000;
                rCam.EnableLOD = hugeScene;
                rCam.LODMinRadiusPixels = 0.75f;
                rCam.LODFadeRangePixels = 0.35f;
                nexus->UpdateAndSortCPU(*nexusModel, splatEnts[0].World, rCam);
                const auto& sortedInsts = nexus->GetSortedInstances();
                if (!sortedInsts.empty()) {
                    const VkDeviceSize neededBytes = static_cast<VkDeviceSize>(sortedInsts.size()) * sizeof(VulkanGaussianInstance);
                    if (EnsureGaussianBufferCapacity(m_CurrentFrame, neededBytes)) {
                        std::memcpy(m_GaussianVBMapped[m_CurrentFrame], sortedInsts.data(), static_cast<size_t>(neededBytes));
                        gaussianInstanceCount = sortedInsts.size();
                    }
                }
            }
        } else if (splatEnts.size() > 1) {
            thread_local static std::vector<VulkanGaussianInstance> s_MultiEntitySplats;
            s_MultiEntitySplats.clear();
            for (const auto& entry : splatEnts) {
                EntityRecord& rec = *const_cast<EntityRecord*>(entry.Rec);
                const std::string& splatPath = rec.GaussianSplat.SplatPath;
                auto nexusModel = renderer->GetOrLoadNexusModel(splatPath);
                if (!nexusModel || nexusModel->IsEmpty()) continue;
                if (rec.GaussianSplat.GenerateFloorCollider && !rec.GaussianSplat.PhysicsInitialized) {
                    std::error_code ec;
                    const bool hasHcol = !splatPath.empty() && splatPath != "demo" &&
                                         std::filesystem::exists(splatPath + ".hcol", ec);
                    if (!hasHcol) {
                        renderer->SyncNexusFloorCollider(rec.ID, nexusModel->Bounds.Min, nexusModel->Bounds.Max,
                                                         nexusModel->FloorHeight, entry.World,
                                                         rec.GaussianSplat.FloorHeightOffset);
                    }
                    rec.GaussianSplat.PhysicsInitialized = true;
                }
                nexus->SetSpatialHierarchy(renderer->GetNexusSpatialHierarchy(splatPath));
                rCam.SplatScale = rec.GaussianSplat.SplatScale;
                rCam.AlphaCutoff = rec.GaussianSplat.AlphaCutoff;
                rCam.EnableBoundingCrop = rec.GaussianSplat.EnableBoundingCrop;
                rCam.CropCenter = rec.GaussianSplat.CropCenter;
                rCam.CropHalfExtents = rec.GaussianSplat.CropHalfExtents;
                rCam.MaxLocalSplatScale = rec.GaussianSplat.MaxLocalSplatScale;
                rCam.MinFloaterOpacity = rec.GaussianSplat.MinFloaterOpacity;
                const bool hugeScene = nexusModel->Count() > 350000;
                rCam.EnableLOD = hugeScene;
                rCam.LODMinRadiusPixels = 0.75f;
                rCam.LODFadeRangePixels = 0.35f;
                nexus->UpdateAndSortCPU(*nexusModel, entry.World, rCam);
                const auto& sortedInsts = nexus->GetSortedInstances();
                if (!sortedInsts.empty()) {
                    const size_t prevSize = s_MultiEntitySplats.size();
                    s_MultiEntitySplats.resize(prevSize + sortedInsts.size());
                    std::memcpy(s_MultiEntitySplats.data() + prevSize, sortedInsts.data(),
                                sortedInsts.size() * sizeof(VulkanGaussianInstance));
                }
            }
            if (!s_MultiEntitySplats.empty()) {
                const VkDeviceSize neededBytes = static_cast<VkDeviceSize>(s_MultiEntitySplats.size()) * sizeof(VulkanGaussianInstance);
                if (EnsureGaussianBufferCapacity(m_CurrentFrame, neededBytes)) {
                    std::memcpy(m_GaussianVBMapped[m_CurrentFrame], s_MultiEntitySplats.data(), static_cast<size_t>(neededBytes));
                    gaussianInstanceCount = s_MultiEntitySplats.size();
                }
            }
        }
    }
    m_LastGaussianSplatCount = gaussianInstanceCount;

    // Collect Particles / Dust / Sparks / Spells (Alpha & Additive Billboards)
    auto& alphaBillboards = scratch.AlphaBillboards;
    auto& additiveBillboards = scratch.AdditiveBillboards;
    alphaBillboards.clear();
    additiveBillboards.clear();

    if (renderer && renderer->GetParticleSystem()) {
        for (const auto& p : renderer->GetParticleSystem()->GetParticles()) {
            if (p.Life <= 0.0f) continue;
            float fade = std::clamp(p.Life / std::max(p.MaxLife, 0.001f), 0.0f, 1.0f);
            Vec4 c(p.Color.x, p.Color.y, p.Color.z, p.Color.w * fade);
            if (p.Type == ParticleType::FootstepDust || p.Type == ParticleType::DustMote || p.Type == ParticleType::SnowFlake) {
                alphaBillboards.push_back({p.Position, std::max(p.Size, 0.05f), c, p.Seed});
            } else {
                additiveBillboards.push_back({p.Position, std::max(p.Size, 0.05f), c, p.Seed});
            }
        }
    }

    if (renderer && renderer->GetSpellSystem()) {
        for (const auto& projItem : renderer->GetSpellSystem()->GetProjectiles()) {
            if (!projItem.Active) continue;
            additiveBillboards.push_back({projItem.Position, projItem.Radius * 2.4f, projItem.Color, m_ElapsedTime * 4.0f});
        }
    }

    for (const auto& sp : m_Sparks) {
        float fade = std::clamp(sp.Life / std::max(sp.MaxLife, 0.001f), 0.0f, 1.0f);
        additiveBillboards.push_back({sp.Position, sp.Size * (0.5f + 0.5f * fade),
                                      {sp.Color.x, sp.Color.y, sp.Color.z, sp.Color.w * fade}, 0.0f});
    }

    // Helper to populate push constant cleanly (128B)
    auto fillPush = [&](const VulkanDrawItem& it, float shadowCascadeIdx = 0.0f) -> VulkanObjectPush {
        VulkanObjectPush push{};
        push.Model = it.Model;
        push.BaseColor_Emissive[0] = it.AlbedoTint.x;
        push.BaseColor_Emissive[1] = it.AlbedoTint.y;
        push.BaseColor_Emissive[2] = it.AlbedoTint.z;
        push.BaseColor_Emissive[3] = it.Emissive;
        push.PbrParams[0] = it.Metallic;
        push.PbrParams[1] = it.Roughness;
        push.PbrParams[2] = it.AO;
        push.PbrParams[3] = it.UVScale;
        push.Flags[0] = it.Mode;
        push.Flags[1] = it.AlphaCutout;
        push.Flags[2] = it.TextureMask;
        push.Flags[3] = it.Opacity;
        push.ExtraVec[0] = it.TriplanarScale;
        push.ExtraVec[1] = static_cast<float>(it.ObjExtraIndex);
        push.ExtraVec[2] = static_cast<float>(it.MaterialIndex);
        push.ExtraVec[3] = shadowCascadeIdx;
        return push;
    };

    const std::array<uint32_t, 2> zeroDynOffsets = { 0u, 0u };

    // 6-Plane Camera Frustum Culling, Parallel LOD Crossfade & Impostor Promotion (Phases 2.2, 3.2, 3.3)
    const std::array<VulkanFrustumPlane, 6> frustumPlanes = ExtractFrustumPlanesVK(unjitteredViewProj);
    const bool useBindlessMain = bindlessActive &&
                                 m_GraphicsBindlessPipelineLayout != VK_NULL_HANDLE &&
                                 m_PbrInstancedBindlessOpaquePipeline != VK_NULL_HANDLE &&
                                 m_PbrInstancedBindlessMaskedPipeline != VK_NULL_HANDLE &&
                                 m_DepthPrePassInstancedBindlessMaskedPipeline != VK_NULL_HANDLE;
    const bool useBindlessImpostor = bindlessActive &&
                                     m_GraphicsBindlessPipelineLayout != VK_NULL_HANDLE &&
                                     m_ImpostorBindlessPipeline != VK_NULL_HANDLE &&
                                     m_ImpostorDepthPrePassBindlessPipeline != VK_NULL_HANDLE;
    const bool hasImpostors = HasImpostorSystem() &&
                              m_CurrentFrame < m_ImpostorInstanceBuffers.size() &&
                              m_ImpostorInstanceMapped[m_CurrentFrame] != nullptr;

    // Stage 1: Multi-threaded sphere culling, LOD crossfade band & impostor distance evaluation
    const size_t baseStaticCount = staticItems.size();
    const bool isMegascene = (baseStaticCount > 256u);
    const float impRatioThresh = m_ImpostorDistanceRatio;
    const float impRatioStart = impRatioThresh * 0.85f;
    const float impRatioSpan = std::max(impRatioThresh - impRatioStart, 0.01f);

    if (baseStaticCount > 0u) {
        JobSystem::Get().ParallelFor(baseStaticCount, 64u, [&](size_t begin, size_t end) {
            for (size_t idx = begin; idx < end; ++idx) {
                auto& item = staticItems[idx];
                if (!item.Mesh) {
                    item.VisibleInMainView = false;
                    continue;
                }
                const Vec3 localCenter = (item.Mesh->BoundsMin + item.Mesh->BoundsMax) * 0.5f;
                const Vec3 worldCenter = item.Model.TransformPoint(localCenter);
                const float sx = Vec3(item.Model.m[0], item.Model.m[1], item.Model.m[2]).Length();
                const float sy = Vec3(item.Model.m[4], item.Model.m[5], item.Model.m[6]).Length();
                const float sz = Vec3(item.Model.m[8], item.Model.m[9], item.Model.m[10]).Length();
                const float maxScale = std::max({sx, sy, sz, 0.01f});
                const float minScale = std::max(std::min({sx, sy, sz}), 0.01f);
                const float worldRadius = std::max(item.Mesh->BoundingRadius * maxScale, 0.25f);
                item.WorldCenter = worldCenter;
                item.WorldRadius = worldRadius;
                item.MaxWorldScale = maxScale;
                item.DistSq = (worldCenter - camPos).LengthSquared();
                item.VisibleInMainView = IsSphereInFrustumVK(frustumPlanes, worldCenter, worldRadius);
                item.SelectedLod = 0;
                item.SecondaryLod = -1;
                item.LodCrossfade = 0.0f;
                item.LodDither = 0.0f;
                item.ReplacedByImpostor = false;
                item.ImpostorCrossfading = false;
                item.ImpostorFade = 0.0f;

                // Evaluate impostor transition using the combined MODEL bounding sphere so multi-submesh
                // models (e.g. trunk + canopy) transition coherently without split-brain double-rendering.
                if (hasImpostors && !item.ShadowOnly && item.SourceModel != nullptr &&
                    item.AlphaMode != static_cast<uint8_t>(MaterialAlphaMode::Blend) &&
                    item.Mode < 5.5f) {
                    const float upY = (sy > 1e-4f) ? (item.Model.m[5] / sy) : 1.0f;
                    const bool uprightUniform = (upY >= 0.94f) && ((maxScale / minScale) <= 1.35f);
                    const float modelWorldRadius = std::max(item.ModelBoundingRadius * maxScale, 0.25f);
                    if (uprightUniform && modelWorldRadius <= 25.0f) {
                        const Vec3 modelWorldCenter = item.Model.TransformPoint(item.ModelLocalCenter);
                        if (IsSphereInFrustumVK(frustumPlanes, modelWorldCenter, modelWorldRadius)) {
                            const float modelDist = (modelWorldCenter - camPos).Length();
                            const float impRatio = modelDist / std::max(modelWorldRadius, 0.5f);
                            if (impRatio >= impRatioStart) {
                                item.ImpostorCrossfading = true;
                                item.ImpostorFade = std::clamp((impRatio - impRatioStart) / impRatioSpan, 0.0f, 1.0f);
                            }
                        }
                    }
                }

                if (item.VisibleInMainView && !item.ShadowOnly) {
                    const float rawDist = std::sqrt(item.DistSq);
                    if (item.Mesh->MaxLodLevel > 0) {
                        const float lodDist = rawDist * (isMegascene ? 1.45f : 1.0f);
                        const auto sel = MeshOptimizer::CalculateLODWithCrossfade(
                            lodDist, worldRadius, static_cast<int>(item.Mesh->MaxLodLevel));
                        item.SelectedLod = static_cast<uint32_t>(std::clamp(sel.PrimaryLOD, 0, static_cast<int>(item.Mesh->MaxLodLevel)));
                        item.SecondaryLod = sel.SecondaryLOD;
                        item.LodCrossfade = sel.CrossfadeFactor;
                    }
                }
            }
        });
        m_LastParallelCulledCount = static_cast<uint32_t>(baseStaticCount);
    }

    for (auto& item : skinnedItems) {
        if (!item.Mesh) {
            item.VisibleInMainView = false;
            continue;
        }
        const Vec3 localCenter = (item.Mesh->BoundsMin + item.Mesh->BoundsMax) * 0.5f;
        const Vec3 worldCenter = item.Model.TransformPoint(localCenter);
        const float sx = Vec3(item.Model.m[0], item.Model.m[1], item.Model.m[2]).Length();
        const float sy = Vec3(item.Model.m[4], item.Model.m[5], item.Model.m[6]).Length();
        const float sz = Vec3(item.Model.m[8], item.Model.m[9], item.Model.m[10]).Length();
        const float maxScale = std::max({sx, sy, sz, 0.01f});
        const float worldRadius = std::max(item.Mesh->BoundingRadius * maxScale, 0.25f);
        item.WorldCenter = worldCenter;
        item.WorldRadius = worldRadius;
        item.MaxWorldScale = maxScale;
        item.DistSq = (worldCenter - camPos).LengthSquared();
        item.VisibleInMainView = IsSphereInFrustumVK(frustumPlanes, worldCenter, worldRadius);
        item.SelectedLod = 0;
        if (item.VisibleInMainView || item.AlphaCutout > 0.005f) {
            item.MaterialSet = GetOrCreateMaterialSet(item.AlbedoView, item.NormalView, item.ArmView, item.ShadeView, item.MatcapView);
        }
    }

    // Stage 2 (Main Thread): Impostor atlas emission, complementary IGN LOD crossfade, ObjExtra & MaterialSet resolve
    scratch.SecondaryCrossfadeItems.clear();
    scratch.MainImpostorInstances.clear();
    scratch.MainImpostorMatSets.clear();
    scratch.MainImpostorOrder.clear();
    scratch.MainImpostorBatches.clear();
    ++scratch.EmittedImpostorGen;
    if (scratch.EmittedImpostorGen == 0u) {
        std::memset(scratch.EmittedImpostorTable.data(), 0, scratch.EmittedImpostorTable.size() * sizeof(VulkanImpostorEntitySlot));
        scratch.EmittedImpostorGen = 1u;
    }
    uint32_t impostorBakesThisFrame = 0u;

    for (size_t i = 0; i < baseStaticCount; ++i) {
        auto& item = staticItems[i];
        if (!item.Mesh) continue;

        if (item.ImpostorCrossfading && item.SourceModel != nullptr && hasImpostors) {
            const VulkanImpostorAtlas* atlas = nullptr;
            auto cacheIt = m_ImpostorCache.find(item.SourceModel);
            if (cacheIt != m_ImpostorCache.end()) {
                atlas = cacheIt->second.Valid ? &cacheIt->second : nullptr;
            } else if (impostorBakesThisFrame < 2u) {
                atlas = GetOrBakeImpostorAtlas(item.SourceModel);
                ++impostorBakesThisFrame;
            }
            if (atlas && atlas->Valid) {
                const bool fullImpostor = (item.ImpostorFade >= 0.995f);
                const float keepMesh = fullImpostor ? 0.0f : std::clamp(1.0f - item.ImpostorFade, 0.01f, 0.99f);
                if (fullImpostor) {
                    item.ReplacedByImpostor = true;
                } else {
                    item.LodDither = keepMesh;
                    item.SecondaryLod = -1;
                }

                // O(1) per-entity deduplication: emit exactly ONE impostor billboard per multi-submesh model entity
                if (scratch.MainImpostorInstances.size() < MAX_IMPOSTOR_INSTANCES_PER_FRAME &&
                    scratch.TryMarkImpostorEntityEmitted(item.ModelEntityKey)) {
                    const Vec3 impCenter = item.Model.TransformPoint(atlas->BoundsCenter);
                    const float impRadius = std::max(atlas->BoundingRadius * item.MaxWorldScale, 0.25f);
                    const float col0Len = std::sqrt(item.Model.m[0] * item.Model.m[0] + item.Model.m[2] * item.Model.m[2]);
                    float cs = 1.0f;
                    float sn = 0.0f;
                    if (col0Len > 1e-4f) {
                        cs = item.Model.m[0] / col0Len;
                        sn = -item.Model.m[2] / col0Len;
                    }
                    VulkanImpostorInstance inst{};
                    inst.CenterRadius = Vec4(impCenter.x, impCenter.y, impCenter.z, impRadius);
                    inst.RotSinCos_Dither = Vec4(sn, cs, fullImpostor ? 0.0f : -keepMesh, 0.82f);
                    inst.Tint_GridN = Vec4(item.EntityTint.x, item.EntityTint.y, item.EntityTint.z, static_cast<float>(IMPOSTOR_GRID_SIZE));
                    inst.TexSlots[0] = atlas->BindlessAlbedoSlot;
                    inst.TexSlots[1] = atlas->BindlessNormalSlot;
                    inst.TexSlots[2] = item.MaterialIndex;
                    inst.TexSlots[3] = 0u;
                    scratch.MainImpostorInstances.push_back(inst);
                    scratch.MainImpostorMatSets.push_back(atlas->FallbackMaterialSet);
                }
            }
        }

        if (!item.ReplacedByImpostor && item.VisibleInMainView && !item.ShadowOnly) {
            item.ObjExtraIndex = allocObjExtra(item.ObjKey, item.Model);

            // Complementary IGN-dithered LOD crossfade (zero hard popping!)
            if (item.SecondaryLod >= 0 &&
                item.SecondaryLod != static_cast<int>(item.SelectedLod) &&
                item.SecondaryLod < 4 &&
                std::fabs(item.LodDither) < 0.001f &&
                item.AlphaMode != static_cast<uint8_t>(MaterialAlphaMode::Blend) &&
                item.Mesh->LodIndexBuffers[item.SecondaryLod] != VK_NULL_HANDLE &&
                item.Mesh->LodIndexCounts[item.SecondaryLod] > 0u) {
                const float keepPrimary = std::clamp(1.0f - item.LodCrossfade, 0.01f, 0.99f);
                item.LodDither = keepPrimary;
                VulkanDrawItem sec = item;
                sec.SelectedLod = static_cast<uint32_t>(item.SecondaryLod);
                sec.SecondaryLod = -1;
                sec.LodDither = -keepPrimary;
                sec.CastsShadow = false;
                scratch.SecondaryCrossfadeItems.push_back(sec);
                ++m_LastLodCrossfadeCount;
            }
        }

        const bool needMatSet = !useBindlessMain ||
                                item.AlphaMode == static_cast<uint8_t>(MaterialAlphaMode::Blend) ||
                                item.OutlineWidthMode != 0u ||
                                (item.SelectedLod == 0u && item.Mesh->MeshletIndexBuffer != VK_NULL_HANDLE) ||
                                (item.CastsShadow && item.AlphaCutout > 0.005f);
        if (needMatSet && (item.VisibleInMainView || item.AlphaCutout > 0.005f)) {
            item.MaterialSet = GetOrCreateMaterialSet(item.AlbedoView, item.NormalView, item.ArmView, item.ShadeView, item.MatcapView);
        }
    }

    if (!scratch.SecondaryCrossfadeItems.empty()) {
        for (auto& sec : scratch.SecondaryCrossfadeItems) {
            if (!useBindlessMain) {
                sec.MaterialSet = GetOrCreateMaterialSet(sec.AlbedoView, sec.NormalView, sec.ArmView, sec.ShadeView, sec.MatcapView);
            }
            staticItems.push_back(sec);
        }
    }

    // Upload Impostor Instances & Build Impostor Draw Batches (1 single draw call with bindless!)
    if (hasImpostors && !scratch.MainImpostorInstances.empty()) {
        const size_t impCount = scratch.MainImpostorInstances.size();
        auto* dstImp = static_cast<VulkanImpostorInstance*>(m_ImpostorInstanceMapped[m_CurrentFrame]);
        if (useBindlessImpostor) {
            std::memcpy(dstImp, scratch.MainImpostorInstances.data(), impCount * sizeof(VulkanImpostorInstance));
            VulkanImpostorBatch b{};
            b.FallbackMatSet = VK_NULL_HANDLE;
            b.FirstInstance = 0u;
            b.InstanceCount = static_cast<uint32_t>(impCount);
            scratch.MainImpostorBatches.push_back(b);
        } else {
            scratch.MainImpostorOrder.resize(impCount);
            for (size_t k = 0; k < impCount; ++k) scratch.MainImpostorOrder[k] = static_cast<uint32_t>(k);
            std::sort(scratch.MainImpostorOrder.begin(), scratch.MainImpostorOrder.end(),
                      [&](uint32_t a, uint32_t b) {
                          return scratch.MainImpostorMatSets[a] < scratch.MainImpostorMatSets[b];
                      });
            uint32_t cursor = 0u;
            while (cursor < impCount) {
                VkDescriptorSet curSet = scratch.MainImpostorMatSets[scratch.MainImpostorOrder[cursor]];
                const uint32_t start = cursor;
                while (cursor < impCount && scratch.MainImpostorMatSets[scratch.MainImpostorOrder[cursor]] == curSet) {
                    dstImp[cursor] = scratch.MainImpostorInstances[scratch.MainImpostorOrder[cursor]];
                    ++cursor;
                }
                scratch.MainImpostorBatches.push_back({ curSet, start, cursor - start });
            }
        }
        m_LastImpostorDrawCount = static_cast<uint32_t>(impCount);
    }

    // Pack per-instance 128B GPU structs into InstanceDataSSBO (main-view items prioritized, then shadow casters)
    uint32_t nextInstanceDataIdx = 0u;
    const bool hasInstanceBuffer = (m_CurrentFrame < m_InstanceDataMapped.size() && m_InstanceDataMapped[m_CurrentFrame] != nullptr &&
                                    m_CurrentFrame < m_VisibleInstanceIdsMapped.size() && m_VisibleInstanceIdsMapped[m_CurrentFrame] != nullptr);
    auto writeInstanceData = [&](VulkanDrawItem& item) {
        if (!hasInstanceBuffer || nextInstanceDataIdx >= VULKAN_MAX_INSTANCES_PER_FRAME) {
            item.InstanceDataIdx = 0xFFFFFFFFu;
            return;
        }
        const uint32_t idx = nextInstanceDataIdx++;
        VulkanGpuInstanceData gpu{};
        gpu.Model = item.Model;
        gpu.BaseColor_Emissive[0] = item.AlbedoTint.x;
        gpu.BaseColor_Emissive[1] = item.AlbedoTint.y;
        gpu.BaseColor_Emissive[2] = item.AlbedoTint.z;
        gpu.BaseColor_Emissive[3] = item.Emissive;
        gpu.PbrParams[0] = item.Metallic;
        gpu.PbrParams[1] = item.Roughness;
        gpu.PbrParams[2] = item.AO;
        gpu.PbrParams[3] = item.UVScale;
        gpu.Flags[0] = item.Mode;
        gpu.Flags[1] = item.AlphaCutout;
        gpu.Flags[2] = item.TextureMask;
        gpu.Flags[3] = item.Opacity;
        gpu.ExtraVec[0] = item.TriplanarScale;
        gpu.ExtraVec[1] = static_cast<float>(item.ObjExtraIndex);
        gpu.ExtraVec[2] = static_cast<float>(item.MaterialIndex);
        gpu.ExtraVec[3] = item.LodDither;
        static_cast<VulkanGpuInstanceData*>(m_InstanceDataMapped[m_CurrentFrame])[idx] = gpu;
        item.InstanceDataIdx = idx;
    };

    for (auto& item : staticItems) {
        item.InstanceDataIdx = 0xFFFFFFFFu;
        if (item.VisibleInMainView && !item.ShadowOnly && !item.ReplacedByImpostor &&
            item.AlphaMode != static_cast<uint8_t>(MaterialAlphaMode::Blend) &&
            item.Mesh && item.Mesh->IndexCount > 0) {
            writeInstanceData(item);
        }
    }
    for (auto& item : staticItems) {
        if (item.InstanceDataIdx == 0xFFFFFFFFu && item.CastsShadow &&
            item.Mesh && item.Mesh->IndexCount > 0) {
            writeInstanceData(item);
        }
    }

    // =========================================================================
    // PASS 0.45 & 0.46: Auto-Instancing Batcher + GPU Hi-Z Occlusion Culling + GPU Meshlet Culling
    // =========================================================================
    scratch.StaticMeshletRange.assign(staticItems.size(), VulkanMeshletDrawRange{});
    scratch.MeshletItemIndices.clear();
    scratch.MainInstItemIndices.clear();
    scratch.FallbackStaticIndices.clear();
    scratch.MainBatches.clear();
    uint32_t gpuCullCount = 0u;
    uint32_t gpuMeshletCount = 0u;

    const bool hasHiZPipeline = (m_HiZCullPipeline && m_HiZCullPipelineLayout &&
                                 m_CurrentFrame < m_HiZCullSets.size() && m_HiZCullSets[m_CurrentFrame] &&
                                 m_CurrentFrame < m_HiZCullInputMapped.size() && m_HiZCullInputMapped[m_CurrentFrame] &&
                                 m_CurrentFrame < m_HiZStatsMapped.size() && m_HiZStatsMapped[m_CurrentFrame] &&
                                 m_CurrentFrame < m_IndirectCmdBuffers.size() && m_IndirectCmdBuffers[m_CurrentFrame] &&
                                 m_CurrentFrame < m_IndirectInitBuffers.size() && m_IndirectInitMapped[m_CurrentFrame] != nullptr);
    const bool hasMeshletPipeline = (m_MeshletCullPipeline && m_MeshletCullPipelineLayout &&
                                     m_CurrentFrame < m_MeshletCullSets.size() && m_MeshletCullSets[m_CurrentFrame] &&
                                     m_CurrentFrame < m_MeshletInputMapped.size() && m_MeshletInputMapped[m_CurrentFrame] &&
                                     m_CurrentFrame < m_MeshletStatsMapped.size() && m_MeshletStatsMapped[m_CurrentFrame] &&
                                     m_CurrentFrame < m_MeshletIndirectCmdBuffers.size() && m_MeshletIndirectCmdBuffers[m_CurrentFrame]);

    for (size_t i = 0; i < staticItems.size(); ++i) {
        const auto& item = staticItems[i];
        if (item.ShadowOnly || !item.VisibleInMainView || item.ReplacedByImpostor || !item.Mesh || item.Mesh->IndexCount == 0 ||
            item.AlphaMode == static_cast<uint8_t>(MaterialAlphaMode::Blend)) {
            continue;
        }
        if (hasMeshletPipeline && item.SelectedLod == 0u &&
            item.AlphaCutout <= 0.005f && std::fabs(item.LodDither) < 0.001f &&
            item.Mesh->MeshletIndexBuffer != VK_NULL_HANDLE &&
            !item.Mesh->Meshlets.empty() &&
            gpuMeshletCount + static_cast<uint32_t>(item.Mesh->Meshlets.size()) <= VULKAN_MAX_MESHLET_CLUSTERS) {
            const uint32_t cnt = static_cast<uint32_t>(item.Mesh->Meshlets.size());
            scratch.StaticMeshletRange[i] = { gpuMeshletCount, cnt };
            scratch.MeshletItemIndices.push_back(static_cast<uint32_t>(i));
            gpuMeshletCount += cnt;
        } else if (item.InstanceDataIdx != 0xFFFFFFFFu &&
                   scratch.MainInstItemIndices.size() < VULKAN_MAX_GPU_CULL_ITEMS) {
            scratch.MainInstItemIndices.push_back(static_cast<uint32_t>(i));
        } else {
            scratch.FallbackStaticIndices.push_back(static_cast<uint32_t>(i));
        }
    }

    auto getLodIB = [](const VulkanDrawItem& it, uint32_t& outIdxCount) -> VkBuffer {
        const uint32_t lod = std::min<uint32_t>(it.SelectedLod, 3u);
        outIdxCount = it.Mesh->LodIndexCounts[lod] > 0 ? it.Mesh->LodIndexCounts[lod] : it.Mesh->IndexCount;
        return it.Mesh->LodIndexBuffers[lod] ? it.Mesh->LodIndexBuffers[lod] : it.Mesh->IndexBuffer;
    };

    // Sort instanced static items in parallel by (isMasked, VB, IB, MaterialSet-if-not-bindless, front-to-back)
    if (!scratch.MainInstItemIndices.empty()) {
        JobSystem::Get().ParallelSort(
            scratch.MainInstItemIndices.begin(),
            scratch.MainInstItemIndices.end(),
            [&](uint32_t ia, uint32_t ib) {
                const auto& a = staticItems[ia];
                const auto& b = staticItems[ib];
                const bool ma = (a.AlphaCutout > 0.005f || std::fabs(a.LodDither) > 0.001f);
                const bool mb = (b.AlphaCutout > 0.005f || std::fabs(b.LodDither) > 0.001f);
                if (ma != mb) return !ma && mb;
                if (a.Mesh->VertexBuffer != b.Mesh->VertexBuffer) return a.Mesh->VertexBuffer < b.Mesh->VertexBuffer;
                uint32_t ca = 0, cb = 0;
                VkBuffer iba = getLodIB(a, ca);
                VkBuffer ibb = getLodIB(b, cb);
                if (iba != ibb) return iba < ibb;
                if (!useBindlessMain && a.MaterialSet != b.MaterialSet) return a.MaterialSet < b.MaterialSet;
                return a.DistSq < b.DistSq;
            });

        // Collapse contiguous identical-mesh(+material) runs into GPU Auto-Instanced Batches
        const size_t totalInst = scratch.MainInstItemIndices.size();
        size_t cursor = 0;
        while (cursor < totalInst) {
            const auto& firstItem = staticItems[scratch.MainInstItemIndices[cursor]];
            const bool isMasked = (firstItem.AlphaCutout > 0.005f || std::fabs(firstItem.LodDither) > 0.001f);
            uint32_t idxCount = 0u;
            VkBuffer ib = getLodIB(firstItem, idxCount);
            VkBuffer vb = firstItem.Mesh->VertexBuffer;
            VkDescriptorSet matSet = useBindlessMain ? VK_NULL_HANDLE : firstItem.MaterialSet;
            const uint32_t startCursor = static_cast<uint32_t>(cursor);
            float minDistSq = firstItem.DistSq;

            ++cursor;
            while (cursor < totalInst) {
                const auto& cur = staticItems[scratch.MainInstItemIndices[cursor]];
                const bool curMasked = (cur.AlphaCutout > 0.005f || std::fabs(cur.LodDither) > 0.001f);
                if (curMasked != isMasked || cur.Mesh->VertexBuffer != vb) break;
                uint32_t curIdxCnt = 0u;
                if (getLodIB(cur, curIdxCnt) != ib) break;
                if (!useBindlessMain && cur.MaterialSet != matSet) break;
                minDistSq = std::min(minDistSq, cur.DistSq);
                ++cursor;
            }

            if (scratch.MainBatches.size() < VULKAN_MAX_INDIRECT_BATCHES) {
                VulkanAutoBatch batch{};
                batch.VertexBuffer = vb;
                batch.IndexBuffer = ib;
                batch.IndexCount = idxCount;
                batch.MaterialSet = matSet;
                batch.StartCursor = startCursor;
                batch.InstanceCount = static_cast<uint32_t>(cursor) - startCursor;
                batch.MinDistSq = minDistSq;
                batch.IsMasked = isMasked;
                scratch.MainBatches.push_back(batch);
            } else {
                for (uint32_t k = startCursor; k < static_cast<uint32_t>(cursor); ++k) {
                    scratch.FallbackStaticIndices.push_back(scratch.MainInstItemIndices[k]);
                }
            }
        }

        // Front-to-back sort batches (opaque first, then masked) so Depth Pre-Pass & Early-Z reject far geometry early
        std::sort(scratch.MainBatches.begin(), scratch.MainBatches.end(),
                  [](const VulkanAutoBatch& a, const VulkanAutoBatch& b) {
                      if (a.IsMasked != b.IsMasked) return !a.IsMasked && b.IsMasked;
                      return a.MinDistSq < b.MinDistSq;
                  });

        uint32_t visCursor = 0u;
        for (auto& batch : scratch.MainBatches) {
            batch.FirstVisSlot = visCursor;
            visCursor += batch.InstanceCount;
        }
        gpuCullCount = visCursor;
    }

    m_LastAutoInstancedBatchCount = static_cast<uint32_t>(scratch.MainBatches.size());
    if (m_CurrentFrame < m_HiZSubmittedItemCounts.size()) {
        m_HiZSubmittedItemCounts[m_CurrentFrame] = hasHiZPipeline ? gpuCullCount : 0u;
    }
    if (m_CurrentFrame < m_MeshletSubmittedCounts.size()) {
        m_MeshletSubmittedCounts[m_CurrentFrame] = gpuMeshletCount;
    }

    const bool vpSameHiZ = (std::fabs(m_PrevHiZVpRect[0] - renderVpX) < 1.0f &&
                            std::fabs(m_PrevHiZVpRect[1] - renderVpY) < 1.0f &&
                            std::fabs(m_PrevHiZVpRect[2] - renderVpW) < 1.0f &&
                            std::fabs(m_PrevHiZVpRect[3] - renderVpH) < 1.0f);
    const bool useHiZGlobal = (m_HiZValid && m_HasPrevCamera && vpSameHiZ && m_HiZWidth > 0 && m_HiZMipCount > 0);
    const Vec3 camFwdCull = camera ? camera->GetFront() : Vec3(0.0f, 0.0f, -1.0f);
    const float invHdrWCull = 1.0f / static_cast<float>(hdrW);
    const float invHdrHCull = 1.0f / static_cast<float>(hdrH);

    if (!scratch.MainBatches.empty() && gpuCullCount > 0u) {
        if (hasHiZPipeline) {
            auto* cullData = static_cast<VulkanHiZCullSSBO*>(m_HiZCullInputMapped[m_CurrentFrame]);
            auto* initCmds = static_cast<VkDrawIndexedIndirectCommand*>(m_IndirectInitMapped[m_CurrentFrame]);

            cullData->PrevViewProj = m_PrevUnjitteredViewProj;
            for (int p = 0; p < 6; ++p) {
                cullData->FrustumPlanes[p][0] = frustumPlanes[p].Normal.x;
                cullData->FrustumPlanes[p][1] = frustumPlanes[p].Normal.y;
                cullData->FrustumPlanes[p][2] = frustumPlanes[p].Normal.z;
                cullData->FrustumPlanes[p][3] = frustumPlanes[p].Distance;
            }
            cullData->CamForward_NearZ[0] = camFwdCull.x;
            cullData->CamForward_NearZ[1] = camFwdCull.y;
            cullData->CamForward_NearZ[2] = camFwdCull.z;
            cullData->CamForward_NearZ[3] = 0.1f;

            cullData->VpNorm[0] = renderVpX * invHdrWCull;
            cullData->VpNorm[1] = renderVpY * invHdrHCull;
            cullData->VpNorm[2] = renderVpW * invHdrWCull;
            cullData->VpNorm[3] = renderVpH * invHdrHCull;

            cullData->Meta[0] = gpuCullCount;
            cullData->Meta[1] = m_HiZWidth;
            cullData->Meta[2] = m_HiZHeight;
            cullData->Meta[3] = m_HiZMipCount;

            cullData->Flags[0] = useHiZGlobal ? 1.0f : 0.0f;
            cullData->Flags[1] = 0.002f;
            cullData->Flags[2] = 1.0f;
            cullData->Flags[3] = 1.0f; // Batched Auto-Instanced Compaction Mode!

            for (uint32_t b = 0; b < static_cast<uint32_t>(scratch.MainBatches.size()); ++b) {
                const auto& batch = scratch.MainBatches[b];
                initCmds[b].indexCount = batch.IndexCount;
                initCmds[b].instanceCount = 0u;
                initCmds[b].firstIndex = 0u;
                initCmds[b].vertexOffset = 0;
                initCmds[b].firstInstance = SupportsDrawIndirectFirstInstance() ? batch.FirstVisSlot : 0u;

                for (uint32_t k = 0; k < batch.InstanceCount; ++k) {
                    const uint32_t itemIdx = scratch.MainInstItemIndices[batch.StartCursor + k];
                    const auto& item = staticItems[itemIdx];
                    auto& dst = cullData->Items[batch.FirstVisSlot + k];
                    dst.CenterRadius[0] = item.WorldCenter.x;
                    dst.CenterRadius[1] = item.WorldCenter.y;
                    dst.CenterRadius[2] = item.WorldCenter.z;
                    dst.CenterRadius[3] = item.WorldRadius;
                    dst.DrawTemplate[0] = batch.IndexCount;
                    dst.DrawTemplate[1] = b;
                    dst.DrawTemplate[2] = item.InstanceDataIdx;
                    dst.DrawTemplate[3] = batch.FirstVisSlot;
                }
            }

            uint32_t zeroStats[4] = { 0u, 0u, 0u, 0u };
            std::memcpy(m_HiZStatsMapped[m_CurrentFrame], zeroStats, sizeof(zeroStats));

            VkBufferCopy copyRegion{};
            copyRegion.srcOffset = 0;
            copyRegion.dstOffset = 0;
            copyRegion.size = static_cast<VkDeviceSize>(scratch.MainBatches.size()) * sizeof(VkDrawIndexedIndirectCommand);
            vkCmdCopyBuffer(cmd, m_IndirectInitBuffers[m_CurrentFrame], m_IndirectCmdBuffers[m_CurrentFrame], 1, &copyRegion);

            VkMemoryBarrier initBar{ VK_STRUCTURE_TYPE_MEMORY_BARRIER };
            initBar.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            initBar.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                                 0, 1, &initBar, 0, nullptr, 0, nullptr);

            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_HiZCullPipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_HiZCullPipelineLayout,
                                    0, 1, &m_HiZCullSets[m_CurrentFrame], 0, nullptr);
            vkCmdDispatch(cmd, (gpuCullCount + 63u) / 64u, 1u, 1u);

            VkMemoryBarrier indBar{ VK_STRUCTURE_TYPE_MEMORY_BARRIER };
            indBar.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
            indBar.dstAccessMask = VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                                 VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT,
                                 0, 1, &indBar, 0, nullptr, 0, nullptr);
        } else if (hasInstanceBuffer) {
            auto* visIds = static_cast<uint32_t*>(m_VisibleInstanceIdsMapped[m_CurrentFrame]);
            for (const auto& batch : scratch.MainBatches) {
                for (uint32_t k = 0; k < batch.InstanceCount; ++k) {
                    const uint32_t itemIdx = scratch.MainInstItemIndices[batch.StartCursor + k];
                    visIds[batch.FirstVisSlot + k] = staticItems[itemIdx].InstanceDataIdx;
                }
            }
        }
    }

    if (hasMeshletPipeline && gpuMeshletCount > 0u) {
        auto* rawBase = static_cast<uint8_t*>(m_MeshletInputMapped[m_CurrentFrame]);
        auto* hdr = reinterpret_cast<VulkanMeshletCullHeader*>(rawBase);
        auto* clustersOut = reinterpret_cast<VulkanMeshletClusterGpu*>(rawBase + sizeof(VulkanMeshletCullHeader));

        hdr->viewProj = unjitteredViewProj;
        hdr->prevViewProj = m_PrevUnjitteredViewProj;
        for (int p = 0; p < 6; ++p) {
            hdr->frustumPlanes[p][0] = frustumPlanes[p].Normal.x;
            hdr->frustumPlanes[p][1] = frustumPlanes[p].Normal.y;
            hdr->frustumPlanes[p][2] = frustumPlanes[p].Normal.z;
            hdr->frustumPlanes[p][3] = frustumPlanes[p].Distance;
        }
        hdr->cameraPos_Time[0] = camPos.x;
        hdr->cameraPos_Time[1] = camPos.y;
        hdr->cameraPos_Time[2] = camPos.z;
        hdr->cameraPos_Time[3] = m_ElapsedTime;
        hdr->hiZParams[0] = static_cast<float>(m_HiZWidth);
        hdr->hiZParams[1] = static_cast<float>(m_HiZHeight);
        hdr->hiZParams[2] = static_cast<float>(m_HiZMipCount > 0 ? m_HiZMipCount - 1u : 0u);
        hdr->hiZParams[3] = useHiZGlobal ? 1.0f : 0.0f;
        hdr->vpNorm[0] = renderVpX * invHdrWCull;
        hdr->vpNorm[1] = renderVpY * invHdrHCull;
        hdr->vpNorm[2] = renderVpW * invHdrWCull;
        hdr->vpNorm[3] = renderVpH * invHdrHCull;
        hdr->camForward_NearZ[0] = camFwdCull.x;
        hdr->camForward_NearZ[1] = camFwdCull.y;
        hdr->camForward_NearZ[2] = camFwdCull.z;
        hdr->camForward_NearZ[3] = 0.1f;
        hdr->meta[0] = gpuMeshletCount;
        hdr->meta[1] = 1u; // frustumEnable
        hdr->meta[2] = 0u; // coneEnable disabled because PbrStaticPipeline renders two-sided (VK_CULL_MODE_NONE)
        hdr->meta[3] = 0u;

        for (uint32_t itemIdx : scratch.MeshletItemIndices) {
            const auto& rng = scratch.StaticMeshletRange[itemIdx];
            if (rng.Count == 0u) continue;
            const auto& item = staticItems[itemIdx];
            const float maxScale = item.MaxWorldScale;

            for (uint32_t c = 0; c < rng.Count; ++c) {
                const auto& src = item.Mesh->Meshlets[c];
                const Vec3 wCenter = item.Model.TransformPoint(src.BoundsCenter);
                const float wRadius = std::max(src.BoundsRadius * maxScale, 0.02f);
                Vec3 wCone(
                    item.Model.m[0] * src.ConeAxis.x + item.Model.m[4] * src.ConeAxis.y + item.Model.m[8]  * src.ConeAxis.z,
                    item.Model.m[1] * src.ConeAxis.x + item.Model.m[5] * src.ConeAxis.y + item.Model.m[9]  * src.ConeAxis.z,
                    item.Model.m[2] * src.ConeAxis.x + item.Model.m[6] * src.ConeAxis.y + item.Model.m[10] * src.ConeAxis.z
                );
                const float wConeLen = wCone.Length();
                if (wConeLen > 0.0001f) wCone = wCone * (1.0f / wConeLen);
                else wCone = {0.0f, 1.0f, 0.0f};

                auto& dst = clustersOut[rng.Offset + c];
                dst.boundsCenterRadius = Vec4(wCenter.x, wCenter.y, wCenter.z, wRadius);
                dst.coneAxisCutoff = Vec4(wCone.x, wCone.y, wCone.z, src.ConeCutoff);
                dst.indexCount = src.IndexCount;
                dst.firstIndex = src.FirstIndex;
                dst.vertexOffset = 0;
                dst.firstInstance = 0u;
            }
        }

        VulkanMeshletStatsGpu zeroMStats{};
        std::memcpy(m_MeshletStatsMapped[m_CurrentFrame], &zeroMStats, sizeof(zeroMStats));

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_MeshletCullPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_MeshletCullPipelineLayout,
                                0, 1, &m_MeshletCullSets[m_CurrentFrame], 0, nullptr);
        vkCmdDispatch(cmd, (gpuMeshletCount + 63u) / 64u, 1u, 1u);

        VkMemoryBarrier mBar{ VK_STRUCTURE_TYPE_MEMORY_BARRIER };
        mBar.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        mBar.dstAccessMask = VK_ACCESS_INDIRECT_COMMAND_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT,
                             0, 1, &mBar, 0, nullptr, 0, nullptr);
    }

    // =========================================================================
    // PASS 0.2: Compute GPU Particle Simulation & Indirect Compaction (65k particles)
    // =========================================================================
    if (m_ParticleSimPipeline && m_GpuParticlePipelineLayout && m_GpuParticleDescriptorSet) {
        if (!m_Sparks.empty() && m_ParticleEmitPipeline) {
            const uint32_t sparkCount = std::min<uint32_t>(static_cast<uint32_t>(m_Sparks.size()), 512u);
            for (uint32_t si = 0; si < sparkCount; ++si) {
                const auto& sp = m_Sparks[si];
                VulkanParticleEmitPush emitPush{};
                emitPush.spawnPosRadius = Vec4(sp.Position.x, sp.Position.y, sp.Position.z, 0.25f);
                emitPush.baseVelSpread  = Vec4(sp.Velocity.x, sp.Velocity.y, sp.Velocity.z, 2.5f);
                emitPush.spawnColor     = sp.Color;
                emitPush.spawnParams    = Vec4(sp.Size, sp.MaxLife, 9.8f, 0.0f);
                emitPush.emitCount      = 16u;
                emitPush.maxCapacity    = VULKAN_MAX_GPU_PARTICLES;
                emitPush.randomSeed     = static_cast<uint32_t>(si * 1013 + m_CurrentFrame * 7919);

                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_ParticleEmitPipeline);
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_GpuParticlePipelineLayout, 0, 1, &m_GpuParticleDescriptorSet, 0, nullptr);
                vkCmdPushConstants(cmd, m_GpuParticlePipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(emitPush), &emitPush);
                vkCmdDispatch(cmd, 1, 1, 1);
            }
            m_Sparks.clear();
        }

        VulkanParticleIndirectCmd initCmd{};
        initCmd.vertexCount = 6;
        initCmd.instanceCount = 0;
        initCmd.firstVertex = 0;
        initCmd.firstInstance = 0;
        initCmd.aliveCount = 0;
        vkCmdUpdateBuffer(cmd, m_GpuParticleIndirectBuffer, 0, sizeof(initCmd), &initCmd);

        VkMemoryBarrier initBar{ VK_STRUCTURE_TYPE_MEMORY_BARRIER };
        initBar.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        initBar.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             0, 1, &initBar, 0, nullptr, 0, nullptr);

        VulkanParticleSimPush simPush{};
        simPush.timeParams = Vec4(std::clamp(deltaTime, 0.0001f, 0.05f), m_ElapsedTime, 1.25f, 0.15f);
        simPush.windParams = Vec4(0.35f, 0.05f, 0.15f, static_cast<float>(VULKAN_MAX_GPU_PARTICLES));

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_ParticleSimPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_GpuParticlePipelineLayout, 0, 1, &m_GpuParticleDescriptorSet, 0, nullptr);
        vkCmdPushConstants(cmd, m_GpuParticlePipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(simPush), &simPush);
        vkCmdDispatch(cmd, (VULKAN_MAX_GPU_PARTICLES + 255u) / 256u, 1, 1);

        VkMemoryBarrier partBar{ VK_STRUCTURE_TYPE_MEMORY_BARRIER };
        partBar.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        partBar.dstAccessMask = VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT,
                             0, 1, &partBar, 0, nullptr, 0, nullptr);
    }

    // =========================================================================
    // PASS 0.5: Compute Clustered Forward+ Light Grid (16 x 9 x 24, up to 256 lights)
    // =========================================================================
    if (m_ClusterCullPipeline && m_ClusterPipelineLayout && clusterLightCount > 0u) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_ClusterCullPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_ClusterPipelineLayout,
                                0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
        vkCmdDispatch(cmd, VULKAN_CLUSTER_X / 4u, VULKAN_CLUSTER_Y / 3u, VULKAN_CLUSTER_Z / 4u);

        VkMemoryBarrier clBar{ VK_STRUCTURE_TYPE_MEMORY_BARRIER };
        clBar.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        clBar.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             0, 1, &clBar, 0, nullptr, 0, nullptr);
    }

    // =========================================================================
    // PASS 0.9: Fit Box-Projected Local Reflection Probe AABB & Upload PointShadowUBO
    // =========================================================================
    const Vec3 probeTargetPos = camPos + Vec3(0.0f, 0.15f, 0.0f);
    const float probeMoveThresh = (staticItems.size() > 256u) ? 10.0f : 3.5f;
    const bool needLocalProbeCapture =
        (m_LocalProbeCaptureRenderPass != VK_NULL_HANDLE && m_ProbeStaticPipeline != VK_NULL_HANDLE && m_ProbeSkyboxPipeline != VK_NULL_HANDLE) &&
        (!m_LocalProbeValid ||
         scenePtr != m_LastLocalProbeScenePtr ||
         (probeTargetPos - m_LastLocalProbePos).LengthSquared() > (probeMoveThresh * probeMoveThresh) ||
         std::fabs(tod - m_LastLocalProbeTod) > 0.08f ||
         std::fabs(wetness - m_LastLocalProbeWetness) > 0.05f ||
         staticItems.size() != m_LastLocalProbeItemCount);

    if (needLocalProbeCapture) {
        // Fit parallax box-projection AABB around probe from nearby architectural floors/ceilings/walls
        Vec3 boxMin = probeTargetPos - Vec3(16.0f, 3.0f, 16.0f);
        Vec3 boxMax = probeTargetPos + Vec3(16.0f, 12.0f, 16.0f);
        for (const auto& item : staticItems) {
            if (item.ShadowOnly || item.AlphaCutout > 0.5f || !item.Mesh) continue;
            const Vec3 localCenter = (item.Mesh->BoundsMin + item.Mesh->BoundsMax) * 0.5f;
            const Vec3 localHalf   = (item.Mesh->BoundsMax - item.Mesh->BoundsMin) * 0.5f;
            const Vec3 wCenter = item.Model.TransformPoint(localCenter);
            const Vec3 wHalf(
                std::fabs(item.Model.m[0]) * localHalf.x + std::fabs(item.Model.m[4]) * localHalf.y + std::fabs(item.Model.m[8])  * localHalf.z,
                std::fabs(item.Model.m[1]) * localHalf.x + std::fabs(item.Model.m[5]) * localHalf.y + std::fabs(item.Model.m[9])  * localHalf.z,
                std::fabs(item.Model.m[2]) * localHalf.x + std::fabs(item.Model.m[6]) * localHalf.y + std::fabs(item.Model.m[10]) * localHalf.z
            );
            const Vec3 bMin = wCenter - wHalf;
            const Vec3 bMax = wCenter + wHalf;
            const float spanX = bMax.x - bMin.x;
            const float spanY = bMax.y - bMin.y;
            const float spanZ = bMax.z - bMin.z;
            // Horizontal slab (floor / roof / ceiling)
            if (spanX >= 2.0f && spanZ >= 2.0f &&
                probeTargetPos.x >= bMin.x - 0.5f && probeTargetPos.x <= bMax.x + 0.5f &&
                probeTargetPos.z >= bMin.z - 0.5f && probeTargetPos.z <= bMax.z + 0.5f) {
                if (bMax.y <= probeTargetPos.y - 0.4f && bMax.y > boxMin.y) {
                    boxMin.y = bMax.y;
                } else if (bMin.y >= probeTargetPos.y + 0.6f && bMin.y < boxMax.y) {
                    boxMax.y = bMin.y;
                }
            }
            // Vertical wall along X or Z
            if (spanY >= 1.8f && probeTargetPos.y >= bMin.y - 1.0f && probeTargetPos.y <= bMax.y + 1.0f) {
                if (spanZ >= 2.0f && probeTargetPos.z >= bMin.z - 0.5f && probeTargetPos.z <= bMax.z + 0.5f) {
                    if (bMax.x <= probeTargetPos.x - 1.0f && bMax.x > boxMin.x) boxMin.x = bMax.x;
                    else if (bMin.x >= probeTargetPos.x + 1.0f && bMin.x < boxMax.x) boxMax.x = bMin.x;
                }
                if (spanX >= 2.0f && probeTargetPos.x >= bMin.x - 0.5f && probeTargetPos.x <= bMax.x + 0.5f) {
                    if (bMax.z <= probeTargetPos.z - 1.0f && bMax.z > boxMin.z) boxMin.z = bMax.z;
                    else if (bMin.z >= probeTargetPos.z + 1.0f && bMin.z < boxMax.z) boxMax.z = bMin.z;
                }
            }
        }
        // Clamp bounds so box-projection never degenerates on small enclosures or open landscapes
        boxMin.x = std::clamp(boxMin.x, probeTargetPos.x - 22.0f, probeTargetPos.x - 2.0f);
        boxMax.x = std::clamp(boxMax.x, probeTargetPos.x + 2.0f,  probeTargetPos.x + 22.0f);
        boxMin.y = std::clamp(boxMin.y, probeTargetPos.y - 14.0f, probeTargetPos.y - 1.2f);
        boxMax.y = std::clamp(boxMax.y, probeTargetPos.y + 2.0f,  probeTargetPos.y + 18.0f);
        boxMin.z = std::clamp(boxMin.z, probeTargetPos.z - 22.0f, probeTargetPos.z - 2.0f);
        boxMax.z = std::clamp(boxMax.z, probeTargetPos.z + 2.0f,  probeTargetPos.z + 22.0f);

        m_LastLocalProbePos = probeTargetPos;
        m_LocalProbeBoxMin = boxMin;
        m_LocalProbeBoxMax = boxMax;
    }

    const bool localProbeActive = m_LocalProbeValid || needLocalProbeCapture;
    ptShadowUBO.LocalProbePos_Blend[0] = m_LastLocalProbePos.x;
    ptShadowUBO.LocalProbePos_Blend[1] = m_LastLocalProbePos.y;
    ptShadowUBO.LocalProbePos_Blend[2] = m_LastLocalProbePos.z;
    ptShadowUBO.LocalProbePos_Blend[3] = localProbeActive ? 0.92f : 0.0f;
    ptShadowUBO.LocalProbeBoxMin_Pad[0] = m_LocalProbeBoxMin.x;
    ptShadowUBO.LocalProbeBoxMin_Pad[1] = m_LocalProbeBoxMin.y;
    ptShadowUBO.LocalProbeBoxMin_Pad[2] = m_LocalProbeBoxMin.z;
    ptShadowUBO.LocalProbeBoxMin_Pad[3] = 0.0f;
    ptShadowUBO.LocalProbeBoxMax_Pad[0] = m_LocalProbeBoxMax.x;
    ptShadowUBO.LocalProbeBoxMax_Pad[1] = m_LocalProbeBoxMax.y;
    ptShadowUBO.LocalProbeBoxMax_Pad[2] = m_LocalProbeBoxMax.z;
    ptShadowUBO.LocalProbeBoxMax_Pad[3] = 0.0f;
    if (m_CurrentFrame < m_PointShadowUBOMapped.size() && m_PointShadowUBOMapped[m_CurrentFrame]) {
        std::memcpy(m_PointShadowUBOMapped[m_CurrentFrame], &ptShadowUBO, sizeof(ptShadowUBO));
    }

    // =========================================================================
    // PASS 1: 3-Cascade CSM (Auto-Instanced + Far-Cascade Cached) + Spot + Point Shadow Atlas
    // =========================================================================
    VkDescriptorSet shadowDefaultMat = GetOrCreateMaterialSet(m_DefaultWhiteView, m_DefaultNormalView, m_DefaultArmView);
    const bool useBindlessShadow = bindlessActive &&
                                   m_GraphicsBindlessPipelineLayout != VK_NULL_HANDLE &&
                                   m_ShadowInstancedBindlessMaskedPipeline != VK_NULL_HANDLE;
    const bool canAutoInstanceShadows = hasInstanceBuffer &&
                                        m_ShadowInstancedOpaquePipeline != VK_NULL_HANDLE &&
                                        m_ShadowInstancedMaskedPipeline != VK_NULL_HANDLE;

    if (m_ShadowRenderPass && m_ShadowStaticPipeline) {
        auto recordShadowTarget = [&](VkFramebuffer fb, uint32_t mapDim, uint32_t passSliceIdx,
                                      float cascadeIdx, const Mat4& shadowVP, uint32_t minShadowLod, bool renderTerrain) {
            if (!fb) return;
            const auto shadowFrustum = ExtractFrustumPlanesVK(shadowVP);
            VkRenderPassBeginInfo shadowRP{ VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
            shadowRP.renderPass = m_ShadowRenderPass;
            shadowRP.framebuffer = fb;
            shadowRP.renderArea.offset = {0, 0};
            shadowRP.renderArea.extent = { mapDim, mapDim };
            VkClearValue clearDepth{};
            clearDepth.depthStencil = {1.0f, 0};
            shadowRP.clearValueCount = 1;
            shadowRP.pClearValues = &clearDepth;
            vkCmdBeginRenderPass(cmd, &shadowRP, VK_SUBPASS_CONTENTS_INLINE);

            VkViewport shadowVp{ 0.0f, 0.0f, static_cast<float>(mapDim), static_cast<float>(mapDim), 0.0f, 1.0f };
            VkRect2D shadowScissor{ {0, 0}, {mapDim, mapDim} };
            vkCmdSetViewport(cmd, 0, 1, &shadowVp);
            vkCmdSetScissor(cmd, 0, 1, &shadowScissor);

            const float minShadowRad = (minShadowLod >= 2u) ? 0.70f : ((minShadowLod == 1u) ? 0.28f : 0.0f);
            VkDescriptorSet lastMatSet = VK_NULL_HANDLE;

            if (canAutoInstanceShadows) {
                scratch.ShadowItemIndices.clear();
                scratch.ShadowBatches.clear();
                const uint32_t visSliceBase = VULKAN_SHADOW_VIS_IDS_OFFSET + passSliceIdx * VULKAN_MAX_INSTANCES_PER_FRAME;
                auto* visIds = static_cast<uint32_t*>(m_VisibleInstanceIdsMapped[m_CurrentFrame]);

                for (size_t i = 0; i < staticItems.size(); ++i) {
                    const auto& item = staticItems[i];
                    if (!item.CastsShadow || item.ReplacedByImpostor || !item.Mesh || item.Mesh->IndexCount == 0 ||
                        item.InstanceDataIdx == 0xFFFFFFFFu) continue;
                    if (minShadowRad > 0.0f && item.WorldRadius < minShadowRad) continue;
                    if (!IsSphereInFrustumVK(shadowFrustum, item.WorldCenter, item.WorldRadius)) continue;
                    if (scratch.ShadowItemIndices.size() < VULKAN_MAX_INSTANCES_PER_FRAME) {
                        scratch.ShadowItemIndices.push_back(static_cast<uint32_t>(i));
                    }
                }

                auto getShadowIB = [&](const VulkanDrawItem& it, uint32_t& outIdxCnt) -> VkBuffer {
                    const uint32_t sLod = std::min<uint32_t>(it.Mesh->MaxLodLevel, minShadowLod);
                    outIdxCnt = it.Mesh->LodIndexCounts[sLod] > 0 ? it.Mesh->LodIndexCounts[sLod] : it.Mesh->IndexCount;
                    return it.Mesh->LodIndexBuffers[sLod] ? it.Mesh->LodIndexBuffers[sLod] : it.Mesh->IndexBuffer;
                };

                if (!scratch.ShadowItemIndices.empty()) {
                    JobSystem::Get().ParallelSort(
                        scratch.ShadowItemIndices.begin(),
                        scratch.ShadowItemIndices.end(),
                        [&](uint32_t ia, uint32_t ib) {
                            const auto& a = staticItems[ia];
                            const auto& b = staticItems[ib];
                            const bool ma = (a.AlphaCutout > 0.005f);
                            const bool mb = (b.AlphaCutout > 0.005f);
                            if (ma != mb) return !ma && mb;
                            if (a.Mesh->VertexBuffer != b.Mesh->VertexBuffer) return a.Mesh->VertexBuffer < b.Mesh->VertexBuffer;
                            uint32_t ca = 0, cb = 0;
                            VkBuffer iba = getShadowIB(a, ca);
                            VkBuffer ibb = getShadowIB(b, cb);
                            if (iba != ibb) return iba < ibb;
                            if (ma && !useBindlessShadow && a.MaterialSet != b.MaterialSet) return a.MaterialSet < b.MaterialSet;
                            return ia < ib;
                        });

                    uint32_t writeOff = 0u;
                    const size_t totalS = scratch.ShadowItemIndices.size();
                    size_t cursor = 0;
                    while (cursor < totalS) {
                        const auto& firstItem = staticItems[scratch.ShadowItemIndices[cursor]];
                        const bool isMasked = (firstItem.AlphaCutout > 0.005f);
                        uint32_t idxCnt = 0u;
                        VkBuffer ib = getShadowIB(firstItem, idxCnt);
                        VkBuffer vb = firstItem.Mesh->VertexBuffer;
                        VkDescriptorSet matSet = (isMasked && !useBindlessShadow)
                            ? (firstItem.MaterialSet ? firstItem.MaterialSet : GetOrCreateMaterialSet(firstItem.AlbedoView, firstItem.NormalView, firstItem.ArmView, firstItem.ShadeView, firstItem.MatcapView))
                            : VK_NULL_HANDLE;
                        const uint32_t batchFirstVis = visSliceBase + writeOff;
                        uint32_t instCount = 0u;

                        while (cursor < totalS) {
                            const auto& cur = staticItems[scratch.ShadowItemIndices[cursor]];
                            const bool curMasked = (cur.AlphaCutout > 0.005f);
                            if (curMasked != isMasked || cur.Mesh->VertexBuffer != vb) break;
                            uint32_t curCnt = 0u;
                            if (getShadowIB(cur, curCnt) != ib) break;
                            if (isMasked && !useBindlessShadow) {
                                VkDescriptorSet curSet = cur.MaterialSet ? cur.MaterialSet : GetOrCreateMaterialSet(cur.AlbedoView, cur.NormalView, cur.ArmView, cur.ShadeView, cur.MatcapView);
                                if (curSet != matSet) break;
                            }
                            visIds[visSliceBase + writeOff] = cur.InstanceDataIdx;
                            ++writeOff;
                            ++instCount;
                            ++cursor;
                        }
                        scratch.ShadowBatches.push_back({ vb, ib, idxCnt, matSet, batchFirstVis, instCount, 0u, 0.0f, isMasked });
                    }
                }

                // Draw Opaque Shadow Batches (Vertex-only pipeline, zero fragment shader!)
                bool boundOpaque = false;
                bool boundMasked = false;
                VkBuffer lastVB = VK_NULL_HANDLE;
                VulkanObjectPush instPush{};
                instPush.Flags[3] = 1.0f; // useVisIndirection
                instPush.ExtraVec[1] = 0.0f;
                instPush.ExtraVec[3] = cascadeIdx;

                for (const auto& batch : scratch.ShadowBatches) {
                    if (!batch.IsMasked) {
                        if (!boundOpaque) {
                            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_ShadowInstancedOpaquePipeline);
                            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                                    0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                                    static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
                            vkCmdPushConstants(cmd, m_GraphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                               0, sizeof(instPush), &instPush);
                            boundOpaque = true;
                        }
                    } else {
                        if (!boundMasked) {
                            VkPipeline mPipe = useBindlessShadow ? m_ShadowInstancedBindlessMaskedPipeline : m_ShadowInstancedMaskedPipeline;
                            VkPipelineLayout mLay = useBindlessShadow ? m_GraphicsBindlessPipelineLayout : m_GraphicsPipelineLayout;
                            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mPipe);
                            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLay,
                                                    0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                                    static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
                            if (shadowDefaultMat) {
                                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLay, 1, 1, &shadowDefaultMat, 0, nullptr);
                                lastMatSet = shadowDefaultMat;
                            }
                            if (useBindlessShadow && m_BindlessDescriptorSet) {
                                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLay, 2, 1, &m_BindlessDescriptorSet, 0, nullptr);
                            }
                            vkCmdPushConstants(cmd, mLay, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                               0, sizeof(instPush), &instPush);
                            boundMasked = true;
                        }
                        if (!useBindlessShadow && batch.MaterialSet && batch.MaterialSet != lastMatSet) {
                            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &batch.MaterialSet, 0, nullptr);
                            lastMatSet = batch.MaterialSet;
                        }
                    }
                    if (batch.VertexBuffer != lastVB) {
                        VkDeviceSize vbOff = 0;
                        vkCmdBindVertexBuffers(cmd, 0, 1, &batch.VertexBuffer, &vbOff);
                        lastVB = batch.VertexBuffer;
                    }
                    vkCmdBindIndexBuffer(cmd, batch.IndexBuffer, 0, VK_INDEX_TYPE_UINT32);
                    vkCmdDrawIndexed(cmd, batch.IndexCount, batch.InstanceCount, 0, 0, batch.FirstVisSlot);
                    ++profShadowDrawCount;
                }
            } else {
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_ShadowStaticPipeline);
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                        0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                        static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
                if (shadowDefaultMat) {
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &shadowDefaultMat, 0, nullptr);
                    lastMatSet = shadowDefaultMat;
                }
                for (const auto& item : staticItems) {
                    if (!item.CastsShadow || !item.Mesh || item.Mesh->IndexCount == 0) continue;
                    if (minShadowRad > 0.0f && item.WorldRadius < minShadowRad) continue;
                    if (!IsSphereInFrustumVK(shadowFrustum, item.WorldCenter, item.WorldRadius)) continue;
                    VkDescriptorSet needSet = (item.AlphaCutout > 0.005f)
                        ? (item.MaterialSet ? item.MaterialSet : GetOrCreateMaterialSet(item.AlbedoView, item.NormalView, item.ArmView, item.ShadeView, item.MatcapView))
                        : shadowDefaultMat;
                    if (needSet && needSet != lastMatSet) {
                        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &needSet, 0, nullptr);
                        lastMatSet = needSet;
                    }
                    VulkanObjectPush push = fillPush(item, cascadeIdx);
                    vkCmdPushConstants(cmd, m_GraphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                       0, sizeof(push), &push);
                    VkDeviceSize vbOff = 0;
                    vkCmdBindVertexBuffers(cmd, 0, 1, &item.Mesh->VertexBuffer, &vbOff);
                    const uint32_t sLod = std::min<uint32_t>(item.Mesh->MaxLodLevel, minShadowLod);
                    VkBuffer ib = item.Mesh->LodIndexBuffers[sLod] ? item.Mesh->LodIndexBuffers[sLod] : item.Mesh->IndexBuffer;
                    const uint32_t idxCnt = item.Mesh->LodIndexCounts[sLod] > 0 ? item.Mesh->LodIndexCounts[sLod] : item.Mesh->IndexCount;
                    vkCmdBindIndexBuffer(cmd, ib, 0, VK_INDEX_TYPE_UINT32);
                    vkCmdDrawIndexed(cmd, idxCnt, 1, 0, 0, 0);
                    ++profShadowDrawCount;
                }
            }

            // Distant Octahedral Impostor Shadow Casters (CSM cascades 0..2)
            if (cascadeIdx < 2.5f && hasImpostors && !scratch.MainImpostorBatches.empty()) {
                const bool impBindlessShadow = useBindlessImpostor && m_ImpostorShadowBindlessPipeline != VK_NULL_HANDLE;
                VkPipeline impSPipe = impBindlessShadow ? m_ImpostorShadowBindlessPipeline : m_ImpostorShadowPipeline;
                VkPipelineLayout impSLay = impBindlessShadow ? m_GraphicsBindlessPipelineLayout : m_GraphicsPipelineLayout;
                if (impSPipe) {
                    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, impSPipe);
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, impSLay,
                                            0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                            static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
                    if (shadowDefaultMat) {
                        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, impSLay, 1, 1, &shadowDefaultMat, 0, nullptr);
                    }
                    if (impBindlessShadow && m_BindlessDescriptorSet) {
                        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, impSLay, 2, 1, &m_BindlessDescriptorSet, 0, nullptr);
                    }
                    VulkanObjectPush impPush{};
                    impPush.ExtraVec[3] = cascadeIdx;
                    vkCmdPushConstants(cmd, impSLay, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                       0, sizeof(impPush), &impPush);
                    VkDeviceSize impOff = 0;
                    vkCmdBindVertexBuffers(cmd, 0, 1, &m_ImpostorInstanceBuffers[m_CurrentFrame], &impOff);
                    for (const auto& ibatch : scratch.MainImpostorBatches) {
                        if (!impBindlessShadow && ibatch.FallbackMatSet) {
                            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, impSLay, 1, 1, &ibatch.FallbackMatSet, 0, nullptr);
                        }
                        vkCmdDraw(cmd, 6u, ibatch.InstanceCount, 0u, ibatch.FirstInstance);
                        ++profShadowDrawCount;
                    }
                }
            }

            if (renderTerrain && sceneHasTerrain && m_TerrainMesh.IndexCount > 0) {
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_ShadowStaticPipeline);
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                        0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                        static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
                if (shadowDefaultMat) {
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &shadowDefaultMat, 0, nullptr);
                    lastMatSet = shadowDefaultMat;
                }
                VulkanDrawItem tItem;
                // Terrain::BuildMesh() already bakes m_WorldPosition into vertices.
                tItem.Model = Mat4::Identity();
                VulkanObjectPush push = fillPush(tItem, cascadeIdx);
                vkCmdPushConstants(cmd, m_GraphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                   0, sizeof(push), &push);
                VkDeviceSize vbOff = 0;
                vkCmdBindVertexBuffers(cmd, 0, 1, &m_TerrainMesh.VertexBuffer, &vbOff);
                vkCmdBindIndexBuffer(cmd, m_TerrainMesh.IndexBuffer, 0, VK_INDEX_TYPE_UINT32);
                vkCmdDrawIndexed(cmd, m_TerrainMesh.IndexCount, 1, 0, 0, 0);
                ++profShadowDrawCount;
            }

            if (m_ShadowSkinnedPipeline && !skinnedItems.empty()) {
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_ShadowSkinnedPipeline);
                lastMatSet = VK_NULL_HANDLE;
                for (const auto& item : skinnedItems) {
                    if (!item.CastsShadow || !item.Mesh || item.Mesh->IndexCount == 0) continue;
                    const std::array<uint32_t, 2> boneOffs = { item.BoneOffset, item.BoneOffset };
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                            0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                            static_cast<uint32_t>(boneOffs.size()), boneOffs.data());
                    VkDescriptorSet matSet = item.MaterialSet ? item.MaterialSet : GetOrCreateMaterialSet(item.AlbedoView, item.NormalView, item.ArmView, item.ShadeView, item.MatcapView);
                    if (matSet && matSet != lastMatSet) {
                        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &matSet, 0, nullptr);
                        lastMatSet = matSet;
                    }
                    VulkanObjectPush push = fillPush(item, cascadeIdx);
                    vkCmdPushConstants(cmd, m_GraphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                       0, sizeof(push), &push);
                    VkDeviceSize vbOff = 0;
                    vkCmdBindVertexBuffers(cmd, 0, 1, &item.Mesh->VertexBuffer, &vbOff);
                    vkCmdBindIndexBuffer(cmd, item.Mesh->IndexBuffer, 0, VK_INDEX_TYPE_UINT32);
                    vkCmdDrawIndexed(cmd, item.Mesh->IndexCount, 1, 0, 0, 0);
                    ++profShadowDrawCount;
                }
            }

            vkCmdEndRenderPass(cmd);
        };

        const uint32_t megaShadowLodBias = (staticItems.size() > 256u) ? 1u : 0u;
        for (uint32_t c = 0; c < CSM_CASCADE_COUNT; ++c) {
            if (!renderCascade[c]) continue; // Phase 1.4: Far-Cascade Shadow Cache Hit!
            const uint32_t csmLod = std::min<uint32_t>(2u, c + megaShadowLodBias);
            recordShadowTarget(m_CsmFramebuffers[c], SHADOW_MAP_SIZE, c, static_cast<float>(c),
                               ubo.LightViewProjCascades[c], csmLod, true);
        }
        if (spotShadowSlot >= 0) {
            recordShadowTarget(m_SpotShadowFramebuffer, SPOT_SHADOW_SIZE, 3u, 3.0f,
                               ubo.SpotLightViewProj, 1u, true);
        }

        // Pass 1B: 3072x2048 Vulkan Point-Light Shadow Atlas (up to 4 lights x 6 cubemap faces in 1 render pass)
        if (activePtShadows > 0u && m_PointShadowAtlasFramebuffer) {
            VkRenderPassBeginInfo atlasRP{ VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
            atlasRP.renderPass = m_ShadowRenderPass;
            atlasRP.framebuffer = m_PointShadowAtlasFramebuffer;
            atlasRP.renderArea.offset = {0, 0};
            atlasRP.renderArea.extent = { POINT_SHADOW_ATLAS_W, POINT_SHADOW_ATLAS_H };
            VkClearValue clearDepth{};
            clearDepth.depthStencil = { 1.0f, 0 };
            atlasRP.clearValueCount = 1;
            atlasRP.pClearValues = &clearDepth;
            vkCmdBeginRenderPass(cmd, &atlasRP, VK_SUBPASS_CONTENTS_INLINE);

            for (uint32_t s = 0; s < activePtShadows; ++s) {
                const Vec3 lPos(ptShadowUBO.LightPosFar[s][0], ptShadowUBO.LightPosFar[s][1], ptShadowUBO.LightPosFar[s][2]);
                const float lFar = ptShadowUBO.LightPosFar[s][3];
                for (uint32_t face = 0; face < 6; ++face) {
                    const uint32_t tileX = face * POINT_SHADOW_TILE_SIZE;
                    const uint32_t tileY = s * POINT_SHADOW_TILE_SIZE;
                    VkViewport tileVp{
                        static_cast<float>(tileX), static_cast<float>(tileY),
                        static_cast<float>(POINT_SHADOW_TILE_SIZE), static_cast<float>(POINT_SHADOW_TILE_SIZE),
                        0.0f, 1.0f
                    };
                    VkRect2D tileSc{ { static_cast<int32_t>(tileX), static_cast<int32_t>(tileY) },
                                     { POINT_SHADOW_TILE_SIZE, POINT_SHADOW_TILE_SIZE } };
                    vkCmdSetViewport(cmd, 0, 1, &tileVp);
                    vkCmdSetScissor(cmd, 0, 1, &tileSc);

                    const auto faceFrustum = ExtractFrustumPlanesVK(ptShadowUBO.FaceVP[s * 6u + face]);
                    const float faceIdx = static_cast<float>(4u + s * 6u + face);

                    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_ShadowStaticPipeline);
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                            0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                            static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());

                    VkDescriptorSet lastPtMat = VK_NULL_HANDLE;
                    if (shadowDefaultMat) {
                        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &shadowDefaultMat, 0, nullptr);
                        lastPtMat = shadowDefaultMat;
                    }
                    for (const auto& item : staticItems) {
                        if (!item.CastsShadow || !item.Mesh || item.Mesh->IndexCount == 0) continue;
                        if (item.WorldRadius < 0.28f) continue; // Skip tiny decorative clutter in 512px point-shadow tiles
                        const float maxRange = lFar + item.WorldRadius;
                        if ((item.WorldCenter - lPos).LengthSquared() > maxRange * maxRange) continue;
                        if (!IsSphereInFrustumVK(faceFrustum, item.WorldCenter, item.WorldRadius)) continue;

                        VkDescriptorSet needSet = (item.AlphaCutout > 0.005f)
                            ? (item.MaterialSet ? item.MaterialSet : GetOrCreateMaterialSet(item.AlbedoView, item.NormalView, item.ArmView, item.ShadeView, item.MatcapView))
                            : shadowDefaultMat;
                        if (needSet && needSet != lastPtMat) {
                            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &needSet, 0, nullptr);
                            lastPtMat = needSet;
                        }
                        VulkanObjectPush push = fillPush(item, faceIdx);
                        vkCmdPushConstants(cmd, m_GraphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                           0, sizeof(push), &push);
                        VkDeviceSize vbOff = 0;
                        vkCmdBindVertexBuffers(cmd, 0, 1, &item.Mesh->VertexBuffer, &vbOff);
                        const uint32_t ptLod = std::min<uint32_t>(item.Mesh->MaxLodLevel, 2u);
                        VkBuffer ib = item.Mesh->LodIndexBuffers[ptLod] ? item.Mesh->LodIndexBuffers[ptLod] : item.Mesh->IndexBuffer;
                        const uint32_t idxCnt = item.Mesh->LodIndexCounts[ptLod] > 0 ? item.Mesh->LodIndexCounts[ptLod] : item.Mesh->IndexCount;
                        vkCmdBindIndexBuffer(cmd, ib, 0, VK_INDEX_TYPE_UINT32);
                        vkCmdDrawIndexed(cmd, idxCnt, 1, 0, 0, 0);
                    }

                    if (m_ShadowSkinnedPipeline && !skinnedItems.empty()) {
                        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_ShadowSkinnedPipeline);
                        for (const auto& item : skinnedItems) {
                            if (!item.CastsShadow || !item.Mesh || item.Mesh->IndexCount == 0) continue;
                            const Vec3 wCenter = item.Model.TransformPoint((item.Mesh->BoundsMin + item.Mesh->BoundsMax) * 0.5f);
                            const float maxRange = lFar + 3.0f;
                            if ((wCenter - lPos).LengthSquared() > maxRange * maxRange) continue;
                            const std::array<uint32_t, 2> boneOffs = { item.BoneOffset, item.BoneOffset };
                            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                                    0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                                    static_cast<uint32_t>(boneOffs.size()), boneOffs.data());
                            VkDescriptorSet matSet = item.MaterialSet ? item.MaterialSet : GetOrCreateMaterialSet(item.AlbedoView, item.NormalView, item.ArmView, item.ShadeView, item.MatcapView);
                            if (matSet) {
                                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &matSet, 0, nullptr);
                            }
                            VulkanObjectPush push = fillPush(item, faceIdx);
                            vkCmdPushConstants(cmd, m_GraphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                               0, sizeof(push), &push);
                            VkDeviceSize vbOff = 0;
                            vkCmdBindVertexBuffers(cmd, 0, 1, &item.Mesh->VertexBuffer, &vbOff);
                            vkCmdBindIndexBuffer(cmd, item.Mesh->IndexBuffer, 0, VK_INDEX_TYPE_UINT32);
                            vkCmdDrawIndexed(cmd, item.Mesh->IndexCount, 1, 0, 0, 0);
                        }
                    }
                }
            }
            vkCmdEndRenderPass(cmd);
        }
    }

    // =========================================================================
    // PASS 1.5: Live Box-Projected Local Reflection Probe Capture (128x128x6) + GGX Prefilter
    // =========================================================================
    if (needLocalProbeCapture && m_CurrentFrame < m_ProbeCaptureGlobalSets.size()) {
        const Mat4 probeProj = BuildPerspectiveVK(ToRadians(90.0f), 1.0f, 0.15f, 220.0f);
        VkDescriptorSet probeTerrainSet = VK_NULL_HANDLE;
        int probeTerrainMask = 0;
        if (sceneHasTerrain && m_TerrainMesh.IndexCount > 0 && m_ProbeTerrainPipeline) {
            std::array<VkImageView, 8> tViews{};
            for (int l = 0; l < 4; ++l) {
                const auto& lay = terrain->GetLayer(l);
                tViews[l]     = ResolveTextureView(lay.AlbedoTex.get(), lay.AlbedoPath, true, m_DefaultWhiteView);
                tViews[l + 4] = ResolveTextureView(lay.NormalTex.get(), lay.NormalPath, false, m_DefaultNormalView);
                if (tViews[l] != m_DefaultWhiteView)      probeTerrainMask |= (1 << l);
                if (tViews[l + 4] != m_DefaultNormalView) probeTerrainMask |= (1 << (l + 4));
            }
            probeTerrainSet = UpdateTerrainDescriptorSet(static_cast<uint32_t>(m_CurrentFrame), tViews);
        }
        VkDescriptorSet probeDefaultMat = GetOrCreateMaterialSet(m_DefaultWhiteView, m_DefaultNormalView, m_DefaultArmView);

        for (uint32_t face = 0; face < 6; ++face) {
            if (!m_LocalProbeCaptureFramebuffers[face] || !m_ProbeFaceUBOMapped[m_CurrentFrame][face]) continue;
            const Mat4 fView = Mat4::LookAt(m_LastLocalProbePos, m_LastLocalProbePos + kCubeFaceDirsVK[face], kCubeFaceUpsVK[face]);
            const Mat4 fVP = probeProj * fView;
            Mat4 fInvVP = Mat4::Identity();
            InvertMatrix4x4(fVP, fInvVP);

            VulkanSceneUBO faceUbo = ubo;
            faceUbo.View = fView;
            faceUbo.Proj = probeProj;
            faceUbo.ViewProj = fVP;
            faceUbo.InvViewProj = fInvVP;
            faceUbo.CurrViewProjUnjittered = fVP;
            faceUbo.CameraPos_Time[0] = m_LastLocalProbePos.x;
            faceUbo.CameraPos_Time[1] = m_LastLocalProbePos.y;
            faceUbo.CameraPos_Time[2] = m_LastLocalProbePos.z;
            std::memcpy(m_ProbeFaceUBOMapped[m_CurrentFrame][face], &faceUbo, sizeof(faceUbo));

            VkRenderPassBeginInfo capRP{ VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
            capRP.renderPass = m_LocalProbeCaptureRenderPass;
            capRP.framebuffer = m_LocalProbeCaptureFramebuffers[face];
            capRP.renderArea.offset = {0, 0};
            capRP.renderArea.extent = { LOCAL_PROBE_ENV_SIZE, LOCAL_PROBE_ENV_SIZE };
            std::array<VkClearValue, 2> capClears{};
            capClears[0].color = {{ 0.0f, 0.0f, 0.0f, 1.0f }};
            capClears[1].depthStencil = { 1.0f, 0 };
            capRP.clearValueCount = static_cast<uint32_t>(capClears.size());
            capRP.pClearValues = capClears.data();
            vkCmdBeginRenderPass(cmd, &capRP, VK_SUBPASS_CONTENTS_INLINE);

            // Positive viewport height aligns Mat4::LookAt(kCubeFaceDirsVK, kCubeFaceUpsVK) directly with FaceUVToDir()
            VkViewport pVp{ 0.0f, 0.0f, static_cast<float>(LOCAL_PROBE_ENV_SIZE), static_cast<float>(LOCAL_PROBE_ENV_SIZE), 0.0f, 1.0f };
            VkRect2D pSc{ {0, 0}, {LOCAL_PROBE_ENV_SIZE, LOCAL_PROBE_ENV_SIZE} };
            vkCmdSetViewport(cmd, 0, 1, &pVp);
            vkCmdSetScissor(cmd, 0, 1, &pSc);

            const auto fFrustum = ExtractFrustumPlanesVK(fVP);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_ProbeStaticPipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                    0, 1, &m_ProbeCaptureGlobalSets[m_CurrentFrame][face],
                                    static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());

            VkDescriptorSet lastProbeMat = VK_NULL_HANDLE;
            for (const auto& item : staticItems) {
                if (item.ShadowOnly || !item.Mesh || item.Mesh->IndexCount == 0 ||
                    item.AlphaMode == static_cast<uint8_t>(MaterialAlphaMode::Blend)) continue;
                if (item.WorldRadius < 0.45f) continue; // Skip tiny sub-pixel clutter in 128px reflection probe
                const float maxD = 45.0f + item.WorldRadius;
                if ((item.WorldCenter - m_LastLocalProbePos).LengthSquared() > maxD * maxD) continue;
                if (!IsSphereInFrustumVK(fFrustum, item.WorldCenter, item.WorldRadius)) continue;

                VkDescriptorSet matSet = item.MaterialSet ? item.MaterialSet : GetOrCreateMaterialSet(item.AlbedoView, item.NormalView, item.ArmView, item.ShadeView, item.MatcapView);
                if (matSet && matSet != lastProbeMat) {
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &matSet, 0, nullptr);
                    lastProbeMat = matSet;
                }
                VulkanObjectPush push = fillPush(item);
                vkCmdPushConstants(cmd, m_GraphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                   0, sizeof(push), &push);
                VkDeviceSize vbOff = 0;
                vkCmdBindVertexBuffers(cmd, 0, 1, &item.Mesh->VertexBuffer, &vbOff);
                const uint32_t probeLod = std::min<uint32_t>(item.Mesh->MaxLodLevel, 2u);
                VkBuffer ib = item.Mesh->LodIndexBuffers[probeLod] ? item.Mesh->LodIndexBuffers[probeLod] : item.Mesh->IndexBuffer;
                uint32_t idxCnt = item.Mesh->LodIndexCounts[probeLod] > 0 ? item.Mesh->LodIndexCounts[probeLod] : item.Mesh->IndexCount;
                vkCmdBindIndexBuffer(cmd, ib, 0, VK_INDEX_TYPE_UINT32);
                vkCmdDrawIndexed(cmd, idxCnt, 1, 0, 0, 0);
            }

            if (sceneHasTerrain && m_TerrainMesh.IndexCount > 0 && m_ProbeTerrainPipeline && probeTerrainSet) {
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_ProbeTerrainPipeline);
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_TerrainPipelineLayout,
                                        0, 1, &m_ProbeCaptureGlobalSets[m_CurrentFrame][face],
                                        static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_TerrainPipelineLayout, 1, 1, &probeTerrainSet, 0, nullptr);
                VulkanDrawItem tItem;
                tItem.Model = Mat4::Identity();
                tItem.Mode = 1.0f;
                tItem.TextureMask = static_cast<float>(probeTerrainMask);
                VulkanObjectPush push = fillPush(tItem);
                vkCmdPushConstants(cmd, m_TerrainPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                   0, sizeof(push), &push);
                VkDeviceSize vbOff = 0;
                vkCmdBindVertexBuffers(cmd, 0, 1, &m_TerrainMesh.VertexBuffer, &vbOff);
                vkCmdBindIndexBuffer(cmd, m_TerrainMesh.IndexBuffer, 0, VK_INDEX_TYPE_UINT32);
                vkCmdDrawIndexed(cmd, m_TerrainMesh.IndexCount, 1, 0, 0, 0);
            }

            // Procedural Sky & Worley-Perlin Clouds background for open-sky faces
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_ProbeSkyboxPipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                    0, 1, &m_ProbeCaptureGlobalSets[m_CurrentFrame][face],
                                    static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
            if (probeDefaultMat) {
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &probeDefaultMat, 0, nullptr);
            }
            vkCmdDraw(cmd, 3, 1, 0, 0);

            vkCmdEndRenderPass(cmd);
        }

        // GGX Importance-Sampled Prefilter Mips 1..4 of Local Reflection Probe (reading only mip 0 via m_LocalProbeBaseCubeView)
        if (m_IblRenderPass && m_IblPrefilterPipeline && m_CurrentFrame < m_LocalProbePrefilterSets.size() && m_LocalProbePrefilterSets[m_CurrentFrame]) {
            for (uint32_t mip = 1; mip < IBL_MIP_COUNT; ++mip) {
                const uint32_t dim = std::max(1u, LOCAL_PROBE_ENV_SIZE >> mip);
                const float rough = static_cast<float>(mip) / static_cast<float>(IBL_MIP_COUNT - 1u);
                for (uint32_t face = 0; face < 6; ++face) {
                    if (!m_LocalProbePrefilterFramebuffers[mip][face]) continue;
                    VkRenderPassBeginInfo pfRP{ VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
                    pfRP.renderPass = m_IblRenderPass;
                    pfRP.framebuffer = m_LocalProbePrefilterFramebuffers[mip][face];
                    pfRP.renderArea.offset = {0, 0};
                    pfRP.renderArea.extent = { dim, dim };
                    vkCmdBeginRenderPass(cmd, &pfRP, VK_SUBPASS_CONTENTS_INLINE);

                    VkViewport vp{ 0.0f, 0.0f, static_cast<float>(dim), static_cast<float>(dim), 0.0f, 1.0f };
                    VkRect2D sc{ {0, 0}, {dim, dim} };
                    vkCmdSetViewport(cmd, 0, 1, &vp);
                    vkCmdSetScissor(cmd, 0, 1, &sc);
                    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_IblPrefilterPipeline);
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_IblPipelineLayout,
                                            0, 1, &m_LocalProbePrefilterSets[m_CurrentFrame], 0, nullptr);
                    Vec4 pushVal(static_cast<float>(face), rough, 1.0f, 0.0f);
                    vkCmdPushConstants(cmd, m_IblPipelineLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pushVal), &pushVal);
                    vkCmdDraw(cmd, 3, 1, 0, 0);
                    vkCmdEndRenderPass(cmd);
                }
            }
        }

        m_LastLocalProbeTod = tod;
        m_LastLocalProbeWetness = wetness;
        m_LastLocalProbeScenePtr = scenePtr;
        m_LastLocalProbeItemCount = staticItems.size();
        m_LocalProbeValid = true;
        ++m_LocalProbeCaptureCount;
    }

    // =========================================================================
    // PASS 1.9 & PASS 2: Strict Depth Pre-Pass (0% Opaque Overdraw) + AAA HDR MRT
    // =========================================================================
    if (!m_DepthPrePassRenderPass || !m_DepthPrePassFramebuffer ||
        !m_HdrRenderPass || !m_HdrFramebuffer || !m_PostColorRenderPass || !m_BloomAddRenderPass) {
        BeginMainRenderPass();
        return;
    }

    const int32_t hdrScOffX = std::clamp(static_cast<int32_t>(renderVpX), 0, static_cast<int32_t>(hdrW) - 1);
    const int32_t hdrScOffY = std::clamp(static_cast<int32_t>(renderVpY), 0, static_cast<int32_t>(hdrH) - 1);
    const uint32_t hdrScExtW = std::max(1u, std::min(static_cast<uint32_t>(renderVpW), hdrW - static_cast<uint32_t>(hdrScOffX)));
    const uint32_t hdrScExtH = std::max(1u, std::min(static_cast<uint32_t>(renderVpH), hdrH - static_cast<uint32_t>(hdrScOffY)));

    const int32_t dispScOffX = std::clamp(static_cast<int32_t>(m_VpX), 0, static_cast<int32_t>(dispW) - 1);
    const int32_t dispScOffY = std::clamp(static_cast<int32_t>(m_VpY), 0, static_cast<int32_t>(dispH) - 1);
    const uint32_t dispScExtW = std::max(1u, std::min(static_cast<uint32_t>(vpW), dispW - static_cast<uint32_t>(dispScOffX)));
    const uint32_t dispScExtH = std::max(1u, std::min(static_cast<uint32_t>(vpH), dispH - static_cast<uint32_t>(dispScOffY)));

    // Negative viewport height aligns Vulkan clip Y with OpenGL/DX12 Y-up world matrices
    VkViewport mainVp{};
    mainVp.x = renderVpX;
    mainVp.y = renderVpY + renderVpH;
    mainVp.width = renderVpW;
    mainVp.height = -renderVpH;
    mainVp.minDepth = 0.0f;
    mainVp.maxDepth = 1.0f;

    VkRect2D mainScissor{};
    mainScissor.offset = { hdrScOffX, hdrScOffY };
    mainScissor.extent = { hdrScExtW, hdrScExtH };

    VkRect2D dispScissor{};
    dispScissor.offset = { dispScOffX, dispScOffY };
    dispScissor.extent = { dispScExtW, dispScExtH };

    VkDescriptorSet defaultMatSet = GetOrCreateMaterialSet(m_DefaultWhiteView, m_DefaultNormalView, m_DefaultArmView);

    // -------------------------------------------------------------------------
    // PASS 1.9: Strict Depth Pre-Pass (Opaque Vertex-Only -> Meshlets -> Terrain -> Skinned -> Masked -> Impostors)
    // -------------------------------------------------------------------------
    {
        VkRenderPassBeginInfo preRP{ VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
        preRP.renderPass = m_DepthPrePassRenderPass;
        preRP.framebuffer = m_DepthPrePassFramebuffer;
        preRP.renderArea.offset = {0, 0};
        preRP.renderArea.extent = { hdrW, hdrH };
        VkClearValue clearDepth{};
        clearDepth.depthStencil = { 1.0f, 0 };
        preRP.clearValueCount = 1;
        preRP.pClearValues = &clearDepth;
        vkCmdBeginRenderPass(cmd, &preRP, VK_SUBPASS_CONTENTS_INLINE);

        vkCmdSetViewport(cmd, 0, 1, &mainVp);
        vkCmdSetScissor(cmd, 0, 1, &mainScissor);

        uint32_t preDrawCount = 0u;

        // 1.9A. Auto-Instanced Opaque & Masked Batches (Indirect Hi-Z Culled)
        if (!scratch.MainBatches.empty()) {
            bool boundOpaque = false;
            bool boundMasked = false;
            VkBuffer lastVB = VK_NULL_HANDLE;
            VkDescriptorSet lastMatSet = VK_NULL_HANDLE;
            VulkanObjectPush instPush{};
            instPush.Flags[3] = 1.0f; // useVisIndirection
            instPush.ExtraVec[1] = 0.0f;

            for (uint32_t b = 0; b < static_cast<uint32_t>(scratch.MainBatches.size()); ++b) {
                const auto& batch = scratch.MainBatches[b];
                VkPipelineLayout curLayout = m_GraphicsPipelineLayout;
                if (!batch.IsMasked) {
                    if (!boundOpaque) {
                        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_DepthPrePassInstancedOpaquePipeline);
                        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                                0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                                static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
                        if (SupportsDrawIndirectFirstInstance() || !hasHiZPipeline) {
                            instPush.ExtraVec[1] = 0.0f;
                            vkCmdPushConstants(cmd, m_GraphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                               0, sizeof(instPush), &instPush);
                        }
                        boundOpaque = true;
                    }
                } else {
                    curLayout = useBindlessMain ? m_GraphicsBindlessPipelineLayout : m_GraphicsPipelineLayout;
                    if (!boundMasked) {
                        VkPipeline mPipe = useBindlessMain ? m_DepthPrePassInstancedBindlessMaskedPipeline : m_DepthPrePassInstancedMaskedPipeline;
                        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mPipe);
                        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, curLayout,
                                                0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                                static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
                        if (defaultMatSet) {
                            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, curLayout, 1, 1, &defaultMatSet, 0, nullptr);
                            lastMatSet = defaultMatSet;
                        }
                        if (useBindlessMain && m_BindlessDescriptorSet) {
                            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, curLayout, 2, 1, &m_BindlessDescriptorSet, 0, nullptr);
                        }
                        if (SupportsDrawIndirectFirstInstance() || !hasHiZPipeline) {
                            instPush.ExtraVec[1] = 0.0f;
                            vkCmdPushConstants(cmd, curLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                               0, sizeof(instPush), &instPush);
                        }
                        boundMasked = true;
                    }
                    if (!useBindlessMain && batch.MaterialSet && batch.MaterialSet != lastMatSet) {
                        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, curLayout, 1, 1, &batch.MaterialSet, 0, nullptr);
                        lastMatSet = batch.MaterialSet;
                    }
                }

                if (hasHiZPipeline && !SupportsDrawIndirectFirstInstance()) {
                    instPush.ExtraVec[1] = static_cast<float>(batch.FirstVisSlot);
                    vkCmdPushConstants(cmd, curLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                       0, sizeof(instPush), &instPush);
                }
                if (batch.VertexBuffer != lastVB) {
                    VkDeviceSize vbOff = 0;
                    vkCmdBindVertexBuffers(cmd, 0, 1, &batch.VertexBuffer, &vbOff);
                    lastVB = batch.VertexBuffer;
                }
                vkCmdBindIndexBuffer(cmd, batch.IndexBuffer, 0, VK_INDEX_TYPE_UINT32);
                if (hasHiZPipeline) {
                    vkCmdDrawIndexedIndirect(cmd, m_IndirectCmdBuffers[m_CurrentFrame],
                                             static_cast<VkDeviceSize>(b) * sizeof(VkDrawIndexedIndirectCommand),
                                             1u, sizeof(VkDrawIndexedIndirectCommand));
                } else {
                    vkCmdDrawIndexed(cmd, batch.IndexCount, batch.InstanceCount, 0u, 0, batch.FirstVisSlot);
                }
                ++preDrawCount;
            }
        }

        // 1.9B. Opaque Meshlet Static Models (Vertex-only Depth Pre-Pass)
        if (!scratch.MeshletItemIndices.empty() && m_DepthPrePassStaticPipeline) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_DepthPrePassStaticPipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                    0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                    static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
            VkBuffer lastVB = VK_NULL_HANDLE;
            const VkDeviceSize stride = sizeof(VkDrawIndexedIndirectCommand);
            for (uint32_t itemIdx : scratch.MeshletItemIndices) {
                const auto& item = staticItems[itemIdx];
                const auto& mRange = scratch.StaticMeshletRange[itemIdx];
                if (mRange.Count == 0u) continue;
                VulkanObjectPush push = fillPush(item, item.LodDither);
                vkCmdPushConstants(cmd, m_GraphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                   0, sizeof(push), &push);
                if (item.Mesh->VertexBuffer != lastVB) {
                    VkDeviceSize vbOff = 0;
                    vkCmdBindVertexBuffers(cmd, 0, 1, &item.Mesh->VertexBuffer, &vbOff);
                    lastVB = item.Mesh->VertexBuffer;
                }
                vkCmdBindIndexBuffer(cmd, item.Mesh->MeshletIndexBuffer, 0, VK_INDEX_TYPE_UINT32);
                if (m_SupportsMultiDrawIndirect) {
                    vkCmdDrawIndexedIndirect(cmd, m_MeshletIndirectCmdBuffers[m_CurrentFrame],
                                             static_cast<VkDeviceSize>(mRange.Offset) * stride,
                                             mRange.Count, static_cast<uint32_t>(stride));
                } else {
                    for (uint32_t c = 0; c < mRange.Count; ++c) {
                        vkCmdDrawIndexedIndirect(cmd, m_MeshletIndirectCmdBuffers[m_CurrentFrame],
                                                 static_cast<VkDeviceSize>(mRange.Offset + c) * stride,
                                                 1u, static_cast<uint32_t>(stride));
                    }
                }
                ++preDrawCount;
            }
        }

        // 1.9C. Terrain Depth Pre-Pass (Vertex-only)
        if (m_DepthPrePassTerrainPipeline && sceneHasTerrain && m_TerrainMesh.IndexCount > 0) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_DepthPrePassTerrainPipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_TerrainPipelineLayout,
                                    0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                    static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
            VulkanDrawItem tItem;
            tItem.Model = Mat4::Identity();
            VulkanObjectPush push = fillPush(tItem);
            vkCmdPushConstants(cmd, m_TerrainPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0, sizeof(push), &push);
            VkDeviceSize vbOff = 0;
            vkCmdBindVertexBuffers(cmd, 0, 1, &m_TerrainMesh.VertexBuffer, &vbOff);
            vkCmdBindIndexBuffer(cmd, m_TerrainMesh.IndexBuffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, m_TerrainMesh.IndexCount, 1, 0, 0, 0);
            ++preDrawCount;
        }

        // 1.9D. Skinned Non-Blend Characters Depth Pre-Pass
        if (m_DepthPrePassSkinnedPipeline && !skinnedItems.empty()) {
            bool boundSkinPre = false;
            VkDescriptorSet lastMat = VK_NULL_HANDLE;
            for (const auto& item : skinnedItems) {
                if (item.ShadowOnly || !item.VisibleInMainView || !item.Mesh || item.Mesh->IndexCount == 0 ||
                    item.AlphaMode == static_cast<uint8_t>(MaterialAlphaMode::Blend)) continue;
                if (!boundSkinPre) {
                    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_DepthPrePassSkinnedPipeline);
                    boundSkinPre = true;
                }
                const std::array<uint32_t, 2> boneOffs = { item.BoneOffset, item.BoneOffset };
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                        0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                        static_cast<uint32_t>(boneOffs.size()), boneOffs.data());
                VkDescriptorSet matSet = item.MaterialSet ? item.MaterialSet : GetOrCreateMaterialSet(item.AlbedoView, item.NormalView, item.ArmView, item.ShadeView, item.MatcapView);
                if (matSet && matSet != lastMat) {
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &matSet, 0, nullptr);
                    lastMat = matSet;
                }
                VulkanObjectPush push = fillPush(item, 0.0f);
                vkCmdPushConstants(cmd, m_GraphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                   0, sizeof(push), &push);
                VkDeviceSize vbOff = 0;
                vkCmdBindVertexBuffers(cmd, 0, 1, &item.Mesh->VertexBuffer, &vbOff);
                const uint32_t lod = std::min<uint32_t>(item.SelectedLod, 3u);
                VkBuffer ib = item.Mesh->LodIndexBuffers[lod] ? item.Mesh->LodIndexBuffers[lod] : item.Mesh->IndexBuffer;
                uint32_t idxCount = item.Mesh->LodIndexCounts[lod] > 0 ? item.Mesh->LodIndexCounts[lod] : item.Mesh->IndexCount;
                vkCmdBindIndexBuffer(cmd, ib, 0, VK_INDEX_TYPE_UINT32);
                vkCmdDrawIndexed(cmd, idxCount, 1, 0, 0, 0);
                ++preDrawCount;
            }
        }

        // 1.9E. Distant Hemi-Octahedral Impostors Depth Pre-Pass
        if (hasImpostors && !scratch.MainImpostorBatches.empty()) {
            VkPipeline impPrePipe = useBindlessImpostor ? m_ImpostorDepthPrePassBindlessPipeline : m_ImpostorDepthPrePassPipeline;
            VkPipelineLayout impPreLay = useBindlessImpostor ? m_GraphicsBindlessPipelineLayout : m_GraphicsPipelineLayout;
            if (impPrePipe) {
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, impPrePipe);
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, impPreLay,
                                        0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                        static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
                if (defaultMatSet) {
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, impPreLay, 1, 1, &defaultMatSet, 0, nullptr);
                }
                if (useBindlessImpostor && m_BindlessDescriptorSet) {
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, impPreLay, 2, 1, &m_BindlessDescriptorSet, 0, nullptr);
                }
                VkDeviceSize impOff = 0;
                vkCmdBindVertexBuffers(cmd, 0, 1, &m_ImpostorInstanceBuffers[m_CurrentFrame], &impOff);
                for (const auto& ibatch : scratch.MainImpostorBatches) {
                    if (!useBindlessImpostor && ibatch.FallbackMatSet) {
                        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, impPreLay, 1, 1, &ibatch.FallbackMatSet, 0, nullptr);
                    }
                    vkCmdDraw(cmd, 6u, ibatch.InstanceCount, 0u, ibatch.FirstInstance);
                    ++preDrawCount;
                }
            }
        }

        vkCmdEndRenderPass(cmd);
        m_LastDepthPrePassDrawCount = preDrawCount;
    }

    // -------------------------------------------------------------------------
    // PASS 2: AAA HDR MRT Scene RenderPass (LOAD Pre-Passed D32 Depth -> EQUAL Early-Z!)
    // -------------------------------------------------------------------------
    VkRenderPassBeginInfo hdrRP{};
    hdrRP.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    hdrRP.renderPass = m_HdrRenderPass;
    hdrRP.framebuffer = m_HdrFramebuffer;
    hdrRP.renderArea.offset = {0, 0};
    hdrRP.renderArea.extent = { hdrW, hdrH };
    std::array<VkClearValue, 4> hdrClears{};
    hdrClears[0].color = {{ 0.0f, 0.0f, 0.0f, 1.0f }};
    hdrClears[1].color = {{ 0.5f, 1.0f, 0.5f, 1.0f }};
    hdrClears[2].color = {{ 0.0f, 0.0f, 0.0f, 0.0f }};
    hdrClears[3].depthStencil = { 1.0f, 0 };
    hdrRP.clearValueCount = static_cast<uint32_t>(hdrClears.size());
    hdrRP.pClearValues = hdrClears.data();
    vkCmdBeginRenderPass(cmd, &hdrRP, VK_SUBPASS_CONTENTS_INLINE);

    vkCmdSetViewport(cmd, 0, 1, &mainVp);
    vkCmdSetScissor(cmd, 0, 1, &mainScissor);

    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                            0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                            static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());

    uint32_t mainDrawCallCount = 0u;

    // 2A-1. Auto-Instanced Static PBR & Anime Models (Bindless Set 2 + EQUAL Early-Z + Indirect Hi-Z Culled)
    if (!scratch.MainBatches.empty()) {
        VkPipelineLayout instLayout = useBindlessMain ? m_GraphicsBindlessPipelineLayout : m_GraphicsPipelineLayout;
        VkPipeline opaquePipe = useBindlessMain ? m_PbrInstancedBindlessOpaquePipeline : m_PbrInstancedOpaquePipeline;
        VkPipeline maskedPipe = useBindlessMain ? m_PbrInstancedBindlessMaskedPipeline : m_PbrInstancedMaskedPipeline;
        bool boundOpaque = false;
        bool boundMasked = false;
        VkBuffer lastVB = VK_NULL_HANDLE;
        VkDescriptorSet lastMatSet = VK_NULL_HANDLE;
        VulkanObjectPush instPush{};
        instPush.Flags[3] = 1.0f; // useVisIndirection
        instPush.ExtraVec[1] = 0.0f;

        for (uint32_t b = 0; b < static_cast<uint32_t>(scratch.MainBatches.size()); ++b) {
            const auto& batch = scratch.MainBatches[b];
            if (!batch.IsMasked) {
                if (!boundOpaque) {
                    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, opaquePipe);
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, instLayout,
                                            0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                            static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
                    if (defaultMatSet) {
                        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, instLayout, 1, 1, &defaultMatSet, 0, nullptr);
                        lastMatSet = defaultMatSet;
                    }
                    if (useBindlessMain && m_BindlessDescriptorSet) {
                        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, instLayout, 2, 1, &m_BindlessDescriptorSet, 0, nullptr);
                    }
                    if (SupportsDrawIndirectFirstInstance() || !hasHiZPipeline) {
                        instPush.ExtraVec[1] = 0.0f;
                        vkCmdPushConstants(cmd, instLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                           0, sizeof(instPush), &instPush);
                    }
                    boundOpaque = true;
                }
            } else {
                if (!boundMasked) {
                    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, maskedPipe);
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, instLayout,
                                            0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                            static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
                    if (defaultMatSet) {
                        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, instLayout, 1, 1, &defaultMatSet, 0, nullptr);
                        lastMatSet = defaultMatSet;
                    }
                    if (useBindlessMain && m_BindlessDescriptorSet) {
                        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, instLayout, 2, 1, &m_BindlessDescriptorSet, 0, nullptr);
                    }
                    if (SupportsDrawIndirectFirstInstance() || !hasHiZPipeline) {
                        instPush.ExtraVec[1] = 0.0f;
                        vkCmdPushConstants(cmd, instLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                           0, sizeof(instPush), &instPush);
                    }
                    boundMasked = true;
                }
            }
            if (!useBindlessMain && batch.MaterialSet && batch.MaterialSet != lastMatSet) {
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, instLayout, 1, 1, &batch.MaterialSet, 0, nullptr);
                lastMatSet = batch.MaterialSet;
            }
            if (hasHiZPipeline && !SupportsDrawIndirectFirstInstance()) {
                instPush.ExtraVec[1] = static_cast<float>(batch.FirstVisSlot);
                vkCmdPushConstants(cmd, instLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                   0, sizeof(instPush), &instPush);
            }
            if (batch.VertexBuffer != lastVB) {
                VkDeviceSize vbOff = 0;
                vkCmdBindVertexBuffers(cmd, 0, 1, &batch.VertexBuffer, &vbOff);
                lastVB = batch.VertexBuffer;
            }
            vkCmdBindIndexBuffer(cmd, batch.IndexBuffer, 0, VK_INDEX_TYPE_UINT32);
            if (hasHiZPipeline) {
                vkCmdDrawIndexedIndirect(cmd, m_IndirectCmdBuffers[m_CurrentFrame],
                                         static_cast<VkDeviceSize>(b) * sizeof(VkDrawIndexedIndirectCommand),
                                         1u, sizeof(VkDrawIndexedIndirectCommand));
            } else {
                vkCmdDrawIndexed(cmd, batch.IndexCount, batch.InstanceCount, 0u, 0, batch.FirstVisSlot);
            }
            ++mainDrawCallCount;
        }
    }

    // 2A-2. High-Poly Meshlet Static Models (GPU Meshlet Indirect + EQUAL Early-Z)
    if (!scratch.MeshletItemIndices.empty() && m_PbrStaticOpaquePipeline) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_PbrStaticOpaquePipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
        VkDescriptorSet lastMatSet = VK_NULL_HANDLE;
        VkBuffer lastVB = VK_NULL_HANDLE;
        const VkDeviceSize stride = sizeof(VkDrawIndexedIndirectCommand);
        for (uint32_t itemIdx : scratch.MeshletItemIndices) {
            const auto& item = staticItems[itemIdx];
            const auto& mRange = scratch.StaticMeshletRange[itemIdx];
            if (mRange.Count == 0u) continue;
            VkDescriptorSet matSet = item.MaterialSet ? item.MaterialSet : GetOrCreateMaterialSet(item.AlbedoView, item.NormalView, item.ArmView, item.ShadeView, item.MatcapView);
            if (matSet && matSet != lastMatSet) {
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &matSet, 0, nullptr);
                lastMatSet = matSet;
            }
            VulkanObjectPush push = fillPush(item, item.LodDither);
            vkCmdPushConstants(cmd, m_GraphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0, sizeof(push), &push);
            if (item.Mesh->VertexBuffer != lastVB) {
                VkDeviceSize vbOff = 0;
                vkCmdBindVertexBuffers(cmd, 0, 1, &item.Mesh->VertexBuffer, &vbOff);
                lastVB = item.Mesh->VertexBuffer;
            }
            vkCmdBindIndexBuffer(cmd, item.Mesh->MeshletIndexBuffer, 0, VK_INDEX_TYPE_UINT32);
            if (m_SupportsMultiDrawIndirect) {
                vkCmdDrawIndexedIndirect(cmd, m_MeshletIndirectCmdBuffers[m_CurrentFrame],
                                         static_cast<VkDeviceSize>(mRange.Offset) * stride,
                                         mRange.Count, static_cast<uint32_t>(stride));
            } else {
                for (uint32_t c = 0; c < mRange.Count; ++c) {
                    vkCmdDrawIndexedIndirect(cmd, m_MeshletIndirectCmdBuffers[m_CurrentFrame],
                                             static_cast<VkDeviceSize>(mRange.Offset + c) * stride,
                                             1u, static_cast<uint32_t>(stride));
                }
            }
            ++mainDrawCallCount;
        }
    }

    // 2A-3. Overflow Fallback Static Items (>16k instances edge case)
    if (!scratch.FallbackStaticIndices.empty() && m_PbrStaticPipeline) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_PbrStaticPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
        VkDescriptorSet lastMatSet = VK_NULL_HANDLE;
        VkBuffer lastVB = VK_NULL_HANDLE;
        for (uint32_t itemIdx : scratch.FallbackStaticIndices) {
            const auto& item = staticItems[itemIdx];
            VkDescriptorSet matSet = item.MaterialSet ? item.MaterialSet : GetOrCreateMaterialSet(item.AlbedoView, item.NormalView, item.ArmView, item.ShadeView, item.MatcapView);
            if (matSet && matSet != lastMatSet) {
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &matSet, 0, nullptr);
                lastMatSet = matSet;
            }
            VulkanObjectPush push = fillPush(item, item.LodDither);
            vkCmdPushConstants(cmd, m_GraphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0, sizeof(push), &push);
            if (item.Mesh->VertexBuffer != lastVB) {
                VkDeviceSize vbOff = 0;
                vkCmdBindVertexBuffers(cmd, 0, 1, &item.Mesh->VertexBuffer, &vbOff);
                lastVB = item.Mesh->VertexBuffer;
            }
            uint32_t idxCount = 0u;
            VkBuffer ib = getLodIB(item, idxCount);
            vkCmdBindIndexBuffer(cmd, ib, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, idxCount, 1u, 0u, 0, 0u);
            ++mainDrawCallCount;
        }
    }

    // 2A-4. Distant Hemi-Octahedral Tree/Prop Impostors (1 Single Bindless Draw Call!)
    if (hasImpostors && !scratch.MainImpostorBatches.empty()) {
        VkPipeline impPipe = useBindlessImpostor ? m_ImpostorBindlessPipeline : m_ImpostorPipeline;
        VkPipelineLayout impLay = useBindlessImpostor ? m_GraphicsBindlessPipelineLayout : m_GraphicsPipelineLayout;
        if (impPipe) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, impPipe);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, impLay,
                                    0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                    static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
            if (defaultMatSet) {
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, impLay, 1, 1, &defaultMatSet, 0, nullptr);
            }
            if (useBindlessImpostor && m_BindlessDescriptorSet) {
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, impLay, 2, 1, &m_BindlessDescriptorSet, 0, nullptr);
            }
            VkDeviceSize impOff = 0;
            vkCmdBindVertexBuffers(cmd, 0, 1, &m_ImpostorInstanceBuffers[m_CurrentFrame], &impOff);
            for (const auto& ibatch : scratch.MainImpostorBatches) {
                if (!useBindlessImpostor && ibatch.FallbackMatSet) {
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, impLay, 1, 1, &ibatch.FallbackMatSet, 0, nullptr);
                }
                vkCmdDraw(cmd, 6u, ibatch.InstanceCount, 0u, ibatch.FirstInstance);
                ++mainDrawCallCount;
            }
        }
    }
    m_LastMainDrawCallCount = mainDrawCallCount;

    // 2B. Dedicated 4-Layer Height-Blended PBR Terrain Splatting
    if (m_TerrainPipeline && sceneHasTerrain && m_TerrainMesh.IndexCount > 0) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_TerrainPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_TerrainPipelineLayout,
                                0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());

        std::array<VkImageView, 8> tViews{};
        int tMask = 0;
        for (int l = 0; l < 4; ++l) {
            const auto& lay = terrain->GetLayer(l);
            tViews[l]     = ResolveTextureView(lay.AlbedoTex.get(), lay.AlbedoPath, true, m_DefaultWhiteView);
            tViews[l + 4] = ResolveTextureView(lay.NormalTex.get(), lay.NormalPath, false, m_DefaultNormalView);
            if (tViews[l] != m_DefaultWhiteView)      tMask |= (1 << l);
            if (tViews[l + 4] != m_DefaultNormalView) tMask |= (1 << (l + 4));
        }
        VkDescriptorSet tSet = UpdateTerrainDescriptorSet(static_cast<uint32_t>(m_CurrentFrame), tViews);
        if (tSet) {
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_TerrainPipelineLayout, 1, 1, &tSet, 0, nullptr);
        }

        VulkanDrawItem tItem;
        // Terrain::BuildMesh() already bakes m_WorldPosition into vertices.
        tItem.Model = Mat4::Identity();
        tItem.Mode = 1.0f;
        tItem.TextureMask = static_cast<float>(tMask);
        VulkanObjectPush push = fillPush(tItem);
        vkCmdPushConstants(cmd, m_TerrainPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(push), &push);
        VkDeviceSize vbOff = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &m_TerrainMesh.VertexBuffer, &vbOff);
        vkCmdBindIndexBuffer(cmd, m_TerrainMesh.IndexBuffer, 0, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(cmd, m_TerrainMesh.IndexCount, 1, 0, 0, 0);
    }

    // 2C. GPU Skinned Characters & Skeletal NPCs (with PrevBonePalette velocity!)
    if (m_PbrSkinnedPipeline && !skinnedItems.empty()) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_PbrSkinnedPipeline);
        for (const auto& item : skinnedItems) {
            if (item.ShadowOnly || !item.VisibleInMainView || !item.Mesh || item.Mesh->IndexCount == 0 ||
                item.AlphaMode == static_cast<uint8_t>(MaterialAlphaMode::Blend)) continue;
            const std::array<uint32_t, 2> boneOffs = { item.BoneOffset, item.BoneOffset };
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                    0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                    static_cast<uint32_t>(boneOffs.size()), boneOffs.data());
            VkDescriptorSet matSet = item.MaterialSet ? item.MaterialSet : GetOrCreateMaterialSet(item.AlbedoView, item.NormalView, item.ArmView, item.ShadeView, item.MatcapView);
            if (matSet) {
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &matSet, 0, nullptr);
            }
            VulkanObjectPush push = fillPush(item);
            vkCmdPushConstants(cmd, m_GraphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0, sizeof(push), &push);
            VkDeviceSize vbOff = 0;
            vkCmdBindVertexBuffers(cmd, 0, 1, &item.Mesh->VertexBuffer, &vbOff);
            const uint32_t lod = std::min<uint32_t>(item.SelectedLod, 3u);
            VkBuffer ib = item.Mesh->LodIndexBuffers[lod] ? item.Mesh->LodIndexBuffers[lod] : item.Mesh->IndexBuffer;
            uint32_t idxCount = item.Mesh->LodIndexCounts[lod] > 0 ? item.Mesh->LodIndexCounts[lod] : item.Mesh->IndexCount;
            vkCmdBindIndexBuffer(cmd, ib, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, idxCount, 1, 0, 0, 0);
        }
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
    }

    // 2C-Outline. Inverted-Hull Anime Outlines (front-face culled, smooth-normal screen-clamped)
    if (m_OutlineStaticPipeline && !staticItems.empty()) {
        bool boundStaticOutline = false;
        VkDescriptorSet lastMatSet = VK_NULL_HANDLE;
        for (const auto& item : staticItems) {
            if (item.ShadowOnly || !item.VisibleInMainView || item.ReplacedByImpostor ||
                item.LodDither < -0.001f || !item.Mesh || item.Mesh->IndexCount == 0 ||
                item.AlphaMode == static_cast<uint8_t>(MaterialAlphaMode::Blend) ||
                item.OutlineWidthMode == 0u || item.OutlineWidthFactor <= 0.00001f) {
                continue;
            }
            if (!boundStaticOutline) {
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_OutlineStaticPipeline);
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                        0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                        static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
                boundStaticOutline = true;
            }
            VkDescriptorSet matSet = item.MaterialSet ? item.MaterialSet : GetOrCreateMaterialSet(item.AlbedoView, item.NormalView, item.ArmView, item.ShadeView, item.MatcapView);
            if (matSet && matSet != lastMatSet) {
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &matSet, 0, nullptr);
                lastMatSet = matSet;
            }
            VulkanObjectPush push = fillPush(item);
            vkCmdPushConstants(cmd, m_GraphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0, sizeof(push), &push);
            VkDeviceSize vbOff = 0;
            vkCmdBindVertexBuffers(cmd, 0, 1, &item.Mesh->VertexBuffer, &vbOff);
            const uint32_t lod = std::min<uint32_t>(item.SelectedLod, 3u);
            VkBuffer ib = item.Mesh->LodIndexBuffers[lod] ? item.Mesh->LodIndexBuffers[lod] : item.Mesh->IndexBuffer;
            uint32_t idxCount = item.Mesh->LodIndexCounts[lod] > 0 ? item.Mesh->LodIndexCounts[lod] : item.Mesh->IndexCount;
            vkCmdBindIndexBuffer(cmd, ib, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, idxCount, 1, 0, 0, 0);
        }
    }
    if (m_OutlineSkinnedPipeline && !skinnedItems.empty()) {
        bool boundSkinnedOutline = false;
        for (const auto& item : skinnedItems) {
            if (item.ShadowOnly || !item.VisibleInMainView || !item.Mesh || item.Mesh->IndexCount == 0 ||
                item.AlphaMode == static_cast<uint8_t>(MaterialAlphaMode::Blend) ||
                item.OutlineWidthMode == 0u || item.OutlineWidthFactor <= 0.00001f) {
                continue;
            }
            if (!boundSkinnedOutline) {
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_OutlineSkinnedPipeline);
                boundSkinnedOutline = true;
            }
            const std::array<uint32_t, 2> boneOffs = { item.BoneOffset, item.BoneOffset };
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                    0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                    static_cast<uint32_t>(boneOffs.size()), boneOffs.data());
            VkDescriptorSet matSet = item.MaterialSet ? item.MaterialSet : GetOrCreateMaterialSet(item.AlbedoView, item.NormalView, item.ArmView, item.ShadeView, item.MatcapView);
            if (matSet) {
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &matSet, 0, nullptr);
            }
            VulkanObjectPush push = fillPush(item);
            vkCmdPushConstants(cmd, m_GraphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0, sizeof(push), &push);
            VkDeviceSize vbOff = 0;
            vkCmdBindVertexBuffers(cmd, 0, 1, &item.Mesh->VertexBuffer, &vbOff);
            const uint32_t lod = std::min<uint32_t>(item.SelectedLod, 3u);
            VkBuffer ib = item.Mesh->LodIndexBuffers[lod] ? item.Mesh->LodIndexBuffers[lod] : item.Mesh->IndexBuffer;
            uint32_t idxCount = item.Mesh->LodIndexCounts[lod] > 0 ? item.Mesh->LodIndexCounts[lod] : item.Mesh->IndexCount;
            vkCmdBindIndexBuffer(cmd, ib, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, idxCount, 1, 0, 0, 0);
        }
        if (boundSkinnedOutline) {
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                    0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                    static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
        }
    }

    // 2D. Wind-Animated Foliage
    if (m_FoliagePipeline && m_FoliageMesh.VertexCount > 0 && foliage && foliage->GetInstanceCount() > 0) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_FoliagePipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
        Texture2D* folTex = foliage->GetAlbedoTexture();
        VkImageView folAlbView = folTex
            ? ResolveTextureView(folTex, "", true, m_DefaultWhiteView)
            : m_DefaultWhiteView;
        VkDescriptorSet folMatSet = GetOrCreateMaterialSet(folAlbView, m_DefaultNormalView, m_DefaultArmView);
        if (folMatSet) {
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &folMatSet, 0, nullptr);
        } else if (defaultMatSet) {
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &defaultMatSet, 0, nullptr);
        }
        const bool hasFolTex = (folAlbView != m_DefaultWhiteView);
        const bool hasFolAlpha = (hasFolTex && folTex && folTex->HasAlphaCutout());
        VulkanDrawItem fItem;
        fItem.Mode = 5.0f;
        fItem.TriplanarScale = renderer ? renderer->GetWindSpeed() : 1.0f;
        fItem.TextureMask = (hasFolTex ? 1.0f : 0.0f) + (hasFolAlpha ? 8.0f : 0.0f);
        fItem.AlphaCutout = 0.35f;
        VulkanObjectPush push = fillPush(fItem);
        vkCmdPushConstants(cmd, m_GraphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(push), &push);
        VkDeviceSize vbOff = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &m_FoliageMesh.VertexBuffer, &vbOff);
        vkCmdDraw(cmd, m_FoliageMesh.VertexCount, 1, 0, 0);
    }

    // 2E. Atmospheric Procedural Sky Dome (drawn behind distant mountains via LESS_OR_EQUAL depth)
    if (m_SkyboxPipeline) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_SkyboxPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
        if (defaultMatSet) {
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &defaultMatSet, 0, nullptr);
        }
        VulkanObjectPush skyPush{};
        skyPush.Model = Mat4::Identity();
        vkCmdPushConstants(cmd, m_GraphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(skyPush), &skyPush);
        vkCmdDraw(cmd, 3, 1, 0, 0);
    }

    // 2F-0. Alpha-Blend Mesh Pass (VRM EyeIris/EyeHighlight/FaceBrow/FaceEyelash/FaceEyeline & translucent overlays)
    if (m_PbrStaticBlendPipeline && m_PbrSkinnedBlendPipeline) {
        auto& blendQueue = scratch.BlendQueue;
        blendQueue.clear();
        for (const auto& item : staticItems) {
            if (item.ShadowOnly || !item.VisibleInMainView || item.ReplacedByImpostor || !item.Mesh || item.Mesh->IndexCount == 0) continue;
            if (item.AlphaMode == static_cast<uint8_t>(MaterialAlphaMode::Blend)) {
                blendQueue.push_back({ &item, false, (item.WorldCenter - camPos).LengthSquared() });
            }
        }
        for (const auto& item : skinnedItems) {
            if (item.ShadowOnly || !item.VisibleInMainView || !item.Mesh || item.Mesh->IndexCount == 0) continue;
            if (item.AlphaMode == static_cast<uint8_t>(MaterialAlphaMode::Blend)) {
                blendQueue.push_back({ &item, true, (item.WorldCenter - camPos).LengthSquared() });
            }
        }
        if (!blendQueue.empty()) {
            std::sort(blendQueue.begin(), blendQueue.end(), [](const VulkanBlendEntry& a, const VulkanBlendEntry& b) {
                if (a.Item->RenderQueueOffset != b.Item->RenderQueueOffset) {
                    return a.Item->RenderQueueOffset < b.Item->RenderQueueOffset;
                }
                return a.DistSq > b.DistSq;
            });
            VkPipeline curPipe = VK_NULL_HANDLE;
            bool needResetDynOff = false;
            for (const auto& be : blendQueue) {
                const VulkanDrawItem& item = *be.Item;
                VkPipeline targetPipe = be.IsSkinned ? m_PbrSkinnedBlendPipeline : m_PbrStaticBlendPipeline;
                if (targetPipe != curPipe) {
                    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, targetPipe);
                    curPipe = targetPipe;
                }
                if (be.IsSkinned) {
                    const std::array<uint32_t, 2> boneOffs = { item.BoneOffset, item.BoneOffset };
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                            0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                            static_cast<uint32_t>(boneOffs.size()), boneOffs.data());
                    needResetDynOff = true;
                } else if (needResetDynOff) {
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                            0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                            static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
                    needResetDynOff = false;
                }
                VkDescriptorSet matSet = item.MaterialSet ? item.MaterialSet : GetOrCreateMaterialSet(item.AlbedoView, item.NormalView, item.ArmView, item.ShadeView, item.MatcapView);
                if (matSet) {
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &matSet, 0, nullptr);
                }
                VulkanObjectPush push = fillPush(item);
                vkCmdPushConstants(cmd, m_GraphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                   0, sizeof(push), &push);
                VkDeviceSize vbOff = 0;
                vkCmdBindVertexBuffers(cmd, 0, 1, &item.Mesh->VertexBuffer, &vbOff);
                vkCmdBindIndexBuffer(cmd, item.Mesh->IndexBuffer, 0, VK_INDEX_TYPE_UINT32);
                vkCmdDrawIndexed(cmd, item.Mesh->IndexCount, 1, 0, 0, 0);
            }
            if (needResetDynOff) {
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                        0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                        static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
            }
        }
    }

    vkCmdEndRenderPass(cmd);

    // =========================================================================
    // PASS 2F-2G: Post-Opaque Water (Read-Only Depth Sampling) & Translucent Draws
    // =========================================================================
    const bool drawWater = (m_WaterPipeline && water && water->IsEnabled() && m_WaterMesh.IndexCount > 0);
    const bool drawGaussians = (gaussianInstanceCount > 0 && m_GaussianSplatPipeline &&
                                m_CurrentFrame < m_GaussianVBBuffers.size() && m_GaussianVBBuffers[m_CurrentFrame]);
    const bool drawBillboards = ((!alphaBillboards.empty() || !additiveBillboards.empty()) &&
                                 m_BillboardVBMapped[m_CurrentFrame] && m_BillboardVBBuffers[m_CurrentFrame]);
    const bool drawGpuParticles = (m_GpuParticleAlphaPipeline && m_GpuParticleIndirectBuffer &&
                                   m_GpuParticleDescriptorSet && m_GpuParticleRenderLayout);

    if (m_WaterRenderPass && m_WaterFramebuffer && (drawWater || drawGaussians || drawBillboards || drawGpuParticles)) {
        VkRenderPassBeginInfo waterRP{ VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
        waterRP.renderPass = m_WaterRenderPass;
        waterRP.framebuffer = m_WaterFramebuffer;
        waterRP.renderArea.offset = {0, 0};
        waterRP.renderArea.extent = { hdrW, hdrH };
        vkCmdBeginRenderPass(cmd, &waterRP, VK_SUBPASS_CONTENTS_INLINE);

        vkCmdSetViewport(cmd, 0, 1, &mainVp);
        vkCmdSetScissor(cmd, 0, 1, &mainScissor);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());

        // 2F. Stylized / Gerstner Wave Water (with true scene-depth shoreline & foam)
        if (drawWater) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_WaterPipeline);
            VkImageView waveNormView = ResolveTextureView(water->GetWaveNormalMap(), "", false, m_DefaultNormalView);
            VkDescriptorSet waterMatSet = GetOrCreateWaterMaterialSet(m_DefaultWhiteView, waveNormView);
            if (!waterMatSet) {
                waterMatSet = GetOrCreateMaterialSet(m_DefaultWhiteView, waveNormView, m_DefaultArmView);
            }
            if (waterMatSet) {
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &waterMatSet, 0, nullptr);
            }
            VulkanDrawItem wItem;
            wItem.Model = Mat4::Translation(water->GetPosition());
            wItem.Mode = 4.0f;
            wItem.TextureMask = ((waveNormView != m_DefaultNormalView) ? 2.0f : 0.0f) + (m_HdrDepth.view ? 4.0f : 0.0f);
            VulkanObjectPush push = fillPush(wItem);
            vkCmdPushConstants(cmd, m_GraphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0, sizeof(push), &push);
            VkDeviceSize vbOff = 0;
            vkCmdBindVertexBuffers(cmd, 0, 1, &m_WaterMesh.VertexBuffer, &vbOff);
            vkCmdBindIndexBuffer(cmd, m_WaterMesh.IndexBuffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, m_WaterMesh.IndexCount, 1, 0, 0, 0);
        }

        // 2G-1. Native 3D Gaussian Splatting (EWA 2D Covariance Conic + SH 0..3 + Parallel Radix Sort)
        if (drawGaussians) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GaussianSplatPipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                    0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                    static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
            if (defaultMatSet) {
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                        1, 1, &defaultMatSet, 0, nullptr);
            }
            VulkanObjectPush gsPush{};
            gsPush.Model = Mat4::Identity();
            gsPush.ExtraVec[0] = static_cast<float>(gsViewportW);
            gsPush.ExtraVec[1] = static_cast<float>(gsViewportH);
            vkCmdPushConstants(cmd, m_GraphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0, sizeof(gsPush), &gsPush);
            VkDeviceSize gsOff = 0;
            vkCmdBindVertexBuffers(cmd, 0, 1, &m_GaussianVBBuffers[m_CurrentFrame], &gsOff);
            vkCmdDraw(cmd, 6, static_cast<uint32_t>(gaussianInstanceCount), 0, 0);
        }

        // 2G-2. Alpha & Additive Particles / Dust Motes / Projectiles / Hit Sparks
        if (drawBillboards) {
            const size_t maxInstances = static_cast<size_t>(m_BillboardVBCapacity[m_CurrentFrame] / sizeof(VulkanBillboardVertex));
            auto* mappedVerts = static_cast<VulkanBillboardVertex*>(m_BillboardVBMapped[m_CurrentFrame]);
            size_t writeCursor = 0;

            const size_t alphaCount = std::min(alphaBillboards.size(), maxInstances);
            if (alphaCount > 0 && m_BillboardAlphaPipeline) {
                std::memcpy(mappedVerts + writeCursor, alphaBillboards.data(), alphaCount * sizeof(VulkanBillboardVertex));
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_BillboardAlphaPipeline);
                if (defaultMatSet) {
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &defaultMatSet, 0, nullptr);
                }
                VkDeviceSize vbOff = static_cast<VkDeviceSize>(writeCursor) * sizeof(VulkanBillboardVertex);
                vkCmdBindVertexBuffers(cmd, 0, 1, &m_BillboardVBBuffers[m_CurrentFrame], &vbOff);
                vkCmdDraw(cmd, 6, static_cast<uint32_t>(alphaCount), 0, 0);
                writeCursor += alphaCount;
            }

            const size_t rem = (maxInstances > writeCursor) ? (maxInstances - writeCursor) : 0;
            const size_t addCount = std::min(additiveBillboards.size(), rem);
            if (addCount > 0 && m_BillboardAdditivePipeline) {
                std::memcpy(mappedVerts + writeCursor, additiveBillboards.data(), addCount * sizeof(VulkanBillboardVertex));
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_BillboardAdditivePipeline);
                if (defaultMatSet) {
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &defaultMatSet, 0, nullptr);
                }
                VkDeviceSize vbOff = static_cast<VkDeviceSize>(writeCursor) * sizeof(VulkanBillboardVertex);
                vkCmdBindVertexBuffers(cmd, 0, 1, &m_BillboardVBBuffers[m_CurrentFrame], &vbOff);
                vkCmdDraw(cmd, 6, static_cast<uint32_t>(addCount), 0, 0);
            }
        }

        // 2G. Indirect GPU Compute Particles (65,536 particles, curl-noise simulated)
        if (drawGpuParticles) {
            struct alignas(16) ParticleVertexPush {
                Mat4 viewProj;
                Vec4 camRight;
                Vec4 camUp;
            } partPush;
            partPush.viewProj = ubo.ViewProj;
            partPush.camRight = Vec4(ubo.View.m[0], ubo.View.m[4], ubo.View.m[8], 0.0f);
            partPush.camUp    = Vec4(ubo.View.m[1], ubo.View.m[5], ubo.View.m[9], 0.0f);

            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GpuParticleAlphaPipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GpuParticleRenderLayout,
                                    0, 1, &m_GpuParticleDescriptorSet, 0, nullptr);
            vkCmdPushConstants(cmd, m_GpuParticleRenderLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(partPush), &partPush);
            vkCmdDrawIndirect(cmd, m_GpuParticleIndirectBuffer, 0, 1, sizeof(VkDrawIndirectCommand));
        }

        vkCmdEndRenderPass(cmd);
    }

    // =========================================================================
    // PASS 2H: Projected World-Space Decals onto m_HdrColor (reconstructing from m_HdrDepth)
    // =========================================================================
    if (m_DecalPipeline && m_HdrDecalFramebuffer && !decalItems.empty() && m_CubeMesh.IndexCount > 0) {
        VkRenderPassBeginInfo decRP{ VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
        decRP.renderPass = m_BloomAddRenderPass;
        decRP.framebuffer = m_HdrDecalFramebuffer;
        decRP.renderArea.offset = {0, 0};
        decRP.renderArea.extent = { hdrW, hdrH };
        vkCmdBeginRenderPass(cmd, &decRP, VK_SUBPASS_CONTENTS_INLINE);

        vkCmdSetViewport(cmd, 0, 1, &mainVp);
        vkCmdSetScissor(cmd, 0, 1, &mainScissor);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_DecalPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());

        for (const auto& dec : decalItems) {
            VkDescriptorSet decMat = GetOrCreateDecalMaterialSet(dec.AlbedoView);
            if (!decMat) continue;
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &decMat, 0, nullptr);
            VulkanObjectPush push = fillPush(dec);
            vkCmdPushConstants(cmd, m_GraphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0, sizeof(push), &push);
            VkDeviceSize vbOff = 0;
            vkCmdBindVertexBuffers(cmd, 0, 1, &m_CubeMesh.VertexBuffer, &vbOff);
            vkCmdBindIndexBuffer(cmd, m_CubeMesh.IndexBuffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, m_CubeMesh.IndexCount, 1, 0, 0, 0);
        }
        vkCmdEndRenderPass(cmd);
    }

    // =========================================================================
    // PASS 2.9: Build Hierarchical-Z (Hi-Z) Max-Depth Mip Pyramid (HiZGen_CS)
    // =========================================================================
    if (m_HiZGenPipeline && m_HiZGenPipelineLayout && m_HiZImage && m_HiZMipCount > 0 && m_HiZMipCount <= m_HiZGenSets.size()) {
        VkMemoryBarrier preHiZBar{ VK_STRUCTURE_TYPE_MEMORY_BARRIER };
        preHiZBar.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT;
        preHiZBar.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd,
                             VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             0, 1, &preHiZBar, 0, nullptr, 0, nullptr);

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_HiZGenPipeline);
        uint32_t srcW = hdrW;
        uint32_t srcH = hdrH;
        for (uint32_t m = 0; m < m_HiZMipCount; ++m) {
            const uint32_t dstW = std::max(1u, m_HiZWidth >> m);
            const uint32_t dstH = std::max(1u, m_HiZHeight >> m);
            const uint32_t pushParams[4] = { dstW, dstH, srcW, srcH };
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_HiZGenPipelineLayout,
                                    0, 1, &m_HiZGenSets[m], 0, nullptr);
            vkCmdPushConstants(cmd, m_HiZGenPipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pushParams), pushParams);
            vkCmdDispatch(cmd, (dstW + 15u) / 16u, (dstH + 15u) / 16u, 1u);

            VkMemoryBarrier mipBar{ VK_STRUCTURE_TYPE_MEMORY_BARRIER };
            mipBar.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
            mipBar.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                                 0, 1, &mipBar, 0, nullptr, 0, nullptr);
            srcW = dstW;
            srcH = dstH;
        }
        m_HiZValid = true;
        m_PrevHiZVpRect[0] = renderVpX;
        m_PrevHiZVpRect[1] = renderVpY;
        m_PrevHiZVpRect[2] = renderVpW;
        m_PrevHiZVpRect[3] = renderVpH;
    }

    // =========================================================================
    // PASSES 3-5B: Half-Res SSAO(+Blur), Half-Res SSR(+Blur), TAA Resolve, 5-Mip Dual-Filter Bloom
    // =========================================================================
    VulkanPostUBO postUbo{};
    postUbo.proj = proj;
    if (!InvertMatrix4x4(proj, postUbo.invProj)) postUbo.invProj = Mat4::Identity();
    postUbo.view = view;
    if (!InvertMatrix4x4(view, postUbo.invView)) postUbo.invView = Mat4::Identity();
    postUbo.lightViewProj = ubo.LightViewProjCascades[2];
    postUbo.cameraPos_Time = { camPos.x, camPos.y, camPos.z, m_ElapsedTime };
    postUbo.sunDir_Intensity = { sunDir.x, sunDir.y, sunDir.z, sunIntensity };
    postUbo.sunColor_Tod = { sunColor.x, sunColor.y, sunColor.z, tod };

    const float hdrWf = static_cast<float>(hdrW);
    const float hdrHf = static_cast<float>(hdrH);
    const Vec3 sunWorldPos = camPos + sunDir * 200.0f;
    const float svZ = view.m[2] * sunWorldPos.x + view.m[6] * sunWorldPos.y + view.m[10] * sunWorldPos.z + view.m[14];
    const float scX = viewProj.m[0] * sunWorldPos.x + viewProj.m[4] * sunWorldPos.y + viewProj.m[8]  * sunWorldPos.z + viewProj.m[12];
    const float scY = viewProj.m[1] * sunWorldPos.x + viewProj.m[5] * sunWorldPos.y + viewProj.m[9]  * sunWorldPos.z + viewProj.m[13];
    const float scW = viewProj.m[3] * sunWorldPos.x + viewProj.m[7] * sunWorldPos.y + viewProj.m[11] * sunWorldPos.z + viewProj.m[15];
    float sunTexU = 0.5f;
    float sunTexV = 0.5f;
    float sunOn = 0.0f;
    if (pp.EnableLensFlare && svZ < -0.001f && scW > 0.001f && sunDir.y > -0.15f) {
        const float ndcX = scX / scW;
        const float ndcY = scY / scW;
        const float vpLocX = ndcX * 0.5f + 0.5f;
        const float vpLocY = 0.5f - ndcY * 0.5f; // negative viewport height Y-flip
        if (vpLocX > -0.35f && vpLocX < 1.35f && vpLocY > -0.35f && vpLocY < 1.35f) {
            sunTexU = (renderVpX + vpLocX * renderVpW) / hdrWf;
            sunTexV = (renderVpY + vpLocY * renderVpH) / hdrHf;
            sunOn = 1.0f;
        }
    }

    postUbo.sunScreen_On = { sunTexU, sunTexV, sunOn, pp.Exposure };
    postUbo.vpRect = { renderVpX, renderVpY, renderVpW, renderVpH };
    postUbo.fbSize = { hdrWf, hdrHf, 1.0f / hdrWf, 1.0f / hdrHf };
    postUbo.ssaoParams = { pp.SSAORadius, pp.SSAOBias, pp.EnableSSAO ? pp.SSAOIntensity : 0.0f, pp.SSAOPower };
    postUbo.ssrParams = { pp.EnableSSR ? pp.SSRIntensity : 0.0f, static_cast<float>(pp.SSRMaxSteps), pp.SSRRayStep, pp.SSRThickness };
    postUbo.bloomParams = { pp.BloomThreshold, pp.BloomSoftKnee, pp.EnableBloom ? pp.BloomIntensity : 0.0f,
                            pp.EnableVignette ? pp.VignetteStrength : 0.0f };
    postUbo.gradeParams = { pp.EnableColorGrade ? pp.ShadowTealTint : 0.0f,
                            pp.EnableColorGrade ? pp.HighlightWarmTint : 0.0f,
                            pp.EnableColorGrade ? pp.Saturation : 1.0f,
                            pp.EnableColorGrade ? pp.Contrast : 1.0f };
    postUbo.volumetricParams = {
        pp.EnableVolumetricFog ? std::clamp(0.45f + fogDensity * 18.0f + wetness * 0.25f, 0.35f, 1.35f) : 0.0f,
        pp.AnimeGrading ? 1.0f : 0.0f,
        pp.EnableLensFlare ? pp.LensFlareIntensity : 0.0f,
        pp.EnableFilmGrain ? pp.FilmGrainIntensity : 0.0f
    };
    postUbo.fogColor_Ca = { fogTint.x, fogTint.y, fogTint.z, pp.EnableChromaticAberration ? pp.ChromaticAberration : 0.0f };
    postUbo.dofParams = { pp.EnableDOF ? pp.DOFFocusDistance : 0.0f, pp.DOFFocalRange, pp.DOFMaxBlur, pp.TAASharpness };
    postUbo.taaParams = { pp.EnableTAA ? 1.0f : 0.0f, pp.EnableTAA ? 0.12f : 1.0f, pp.ContactShadowStrength, static_cast<float>(m_TaaFrameIndex) };
    postUbo.ssgiParams = {
        (pp.EnableSSGI && m_SsgiPipeline && m_SsgiDenoisePipeline) ? pp.SSGIIntensity : 0.0f,
        (pp.EnableAutoExposure && m_LumHistogramPipeline && m_LumAdaptPipeline) ? 1.0f : 0.0f,
        pp.AutoExposureMinEV,
        pp.AutoExposureMaxEV
    };

    // Deterministic cosine-weighted tangent hemisphere kernel for 16-tap SSAO
    static const std::array<Vec4, 16> kSsaoKernel = []() {
        std::array<Vec4, 16> kern{};
        for (int i = 0; i < 16; ++i) {
            const float fi = static_cast<float>(i);
            const float phi = fi * 2.39996323f; // golden angle
            const float z = 0.14f + 0.84f * ((fi + 0.5f) / 16.0f);
            const float r = std::sqrt(std::max(0.0f, 1.0f - z * z));
            const float t = fi / 16.0f;
            const float scale = 0.1f + 0.9f * (t * t);
            kern[i] = Vec4(std::cos(phi) * r * scale, std::sin(phi) * r * scale, z * scale, 0.0f);
        }
        return kern;
    }();
    for (int i = 0; i < 16; ++i) postUbo.ssaoKernel[i] = kSsaoKernel[i];

    std::memcpy(m_PostUBOMapped[m_CurrentFrame], &postUbo, sizeof(postUbo));

    // Populate the 18 per-frame descriptor sets for Passes 3-6 (including even/odd TAA history parity sets)
    const size_t setBase = static_cast<size_t>(m_CurrentFrame) * POST_SETS_PER_FRAME;
    VkDescriptorBufferInfo postUboInfo{ m_PostUBOBuffers[m_CurrentFrame], 0, sizeof(VulkanPostUBO) };
    VkDescriptorBufferInfo postClusterLightsInfo{ m_ClusterLightSSBOBuffers[m_CurrentFrame], 0, sizeof(VulkanClusterLightsSSBO) };
    const VkDescriptorImageInfo dummyImg{ m_PostLinearSampler, m_DefaultWhiteView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    const VkDescriptorImageInfo farCascadeImg{ m_ShadowSampler, m_CsmSliceViews[2] ? m_CsmSliceViews[2] : m_CsmSliceViews[0], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    const VkDescriptorImageInfo hdrColorImg{ m_PostLinearSampler, m_HdrColor.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    const VkDescriptorImageInfo hdrNormImg{ m_PostNearestSampler, m_HdrNormal.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    const VkDescriptorImageInfo hdrVelImg{ m_PostNearestSampler, m_HdrVelocity.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    const VkDescriptorImageInfo hdrDepthImg{ m_PostNearestSampler, m_HdrDepth.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL };
    const VkDescriptorImageInfo taaHist0Img{ m_PostLinearSampler, m_TaaHistory[0].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    const VkDescriptorImageInfo taaHist1Img{ m_PostLinearSampler, m_TaaHistory[1].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    const VkDescriptorImageInfo noiseImg{ m_PbrSampler, m_NoiseTex4x4.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    const VkDescriptorImageInfo ssaoRawImg{ m_PostLinearSampler, m_SsaoRaw.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    const VkDescriptorImageInfo ssaoBlurImg{ m_PostLinearSampler, m_SsaoBlur.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    const uint32_t taaParity = m_TaaFrameIndex & 1u;
    const uint32_t prevParity = 1u - taaParity;
    const VkDescriptorImageInfo taaCurrImg = m_TaaResolvePipeline
        ? ((taaParity == 0u) ? taaHist0Img : taaHist1Img)
        : hdrColorImg;
    const VkDescriptorImageInfo ssrRawImg{ m_PostLinearSampler, m_SsrRaw.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    const VkDescriptorImageInfo ssrHist0Img{ m_PostLinearSampler, m_SsrHistory[0].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    const VkDescriptorImageInfo ssrHist1Img{ m_PostLinearSampler, m_SsrHistory[1].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    const VkDescriptorImageInfo ssrHistPrevImg = (prevParity == 0u) ? ssrHist0Img : ssrHist1Img;
    const VkDescriptorImageInfo bloom0Img{ m_PostLinearSampler, m_BloomMips[0].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    const VkDescriptorImageInfo volumetricFogImg{
        m_VolumetricLinearSampler ? m_VolumetricLinearSampler : m_PostLinearSampler,
        m_VolumetricAccumView,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
    };
    const VkDescriptorImageInfo ssgiHist0Img{ m_PostLinearSampler, m_SsgiHistory[0].view ? m_SsgiHistory[0].view : m_DefaultWhiteView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    const VkDescriptorImageInfo ssgiHist1Img{ m_PostLinearSampler, m_SsgiHistory[1].view ? m_SsgiHistory[1].view : m_DefaultWhiteView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    const VkDescriptorBufferInfo autoExpInfo{ m_AutoExposureBuffer, 0, sizeof(VulkanAutoExposureGpu) };

    auto& imgInfos = scratch.PostImgInfos;
    auto& postWrites = scratch.PostWrites;
    imgInfos.clear();
    postWrites.clear();

    auto pushSetWrites = [&](uint32_t slotOffset,
                             VkDescriptorImageInfo t0, VkDescriptorImageInfo t1, VkDescriptorImageInfo t2,
                             VkDescriptorImageInfo t3, VkDescriptorImageInfo t4, VkDescriptorImageInfo t5,
                             VkDescriptorImageInfo ssgiImg = {}) {
        if (ssgiImg.imageView == VK_NULL_HANDLE) ssgiImg = ssgiHist0Img;
        VkDescriptorSet dstSet = m_PostDescriptorSets[setBase + slotOffset];
        VkWriteDescriptorSet wUbo{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        wUbo.dstSet = dstSet;
        wUbo.dstBinding = 0;
        wUbo.descriptorCount = 1;
        wUbo.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        wUbo.pBufferInfo = &postUboInfo;
        postWrites.push_back(wUbo);

        VkWriteDescriptorSet wLights{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        wLights.dstSet = dstSet;
        wLights.dstBinding = 8;
        wLights.descriptorCount = 1;
        wLights.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        wLights.pBufferInfo = &postClusterLightsInfo;
        postWrites.push_back(wLights);

        const size_t baseIdx = imgInfos.size();
        imgInfos.push_back(t0);
        imgInfos.push_back(t1);
        imgInfos.push_back(t2);
        imgInfos.push_back(t3);
        imgInfos.push_back(t4);
        imgInfos.push_back(t5);
        imgInfos.push_back(farCascadeImg);
        imgInfos.push_back(ssgiImg);
        for (uint32_t b = 0; b < 7; ++b) {
            VkWriteDescriptorSet wImg{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
            wImg.dstSet = dstSet;
            wImg.dstBinding = b + 1;
            wImg.descriptorCount = 1;
            wImg.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            wImg.pImageInfo = &imgInfos[baseIdx + b];
            postWrites.push_back(wImg);
        }

        if (m_VolumetricAccumView != VK_NULL_HANDLE) {
            VkWriteDescriptorSet wVol{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
            wVol.dstSet = dstSet;
            wVol.dstBinding = 9;
            wVol.descriptorCount = 1;
            wVol.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            wVol.pImageInfo = &volumetricFogImg;
            postWrites.push_back(wVol);
        }

        {
            VkWriteDescriptorSet wSsgi{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
            wSsgi.dstSet = dstSet;
            wSsgi.dstBinding = 10;
            wSsgi.descriptorCount = 1;
            wSsgi.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            wSsgi.pImageInfo = &imgInfos[baseIdx + 7];
            postWrites.push_back(wSsgi);
        }

        if (m_AutoExposureBuffer != VK_NULL_HANDLE) {
            VkWriteDescriptorSet wExp{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
            wExp.dstSet = dstSet;
            wExp.dstBinding = 11;
            wExp.descriptorCount = 1;
            wExp.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            wExp.pBufferInfo = &autoExpInfo;
            postWrites.push_back(wExp);
        }
    };

    pushSetWrites(0, hdrDepthImg, hdrNormImg, noiseImg, dummyImg, dummyImg, dummyImg);      // 0: SSAO
    pushSetWrites(1, ssaoRawImg, hdrDepthImg, hdrNormImg, dummyImg, dummyImg, dummyImg);    // 1: SSAO Blur
    pushSetWrites(2, hdrDepthImg, hdrNormImg, taaCurrImg, noiseImg, dummyImg, dummyImg);    // 2: SSR (TAA-resolved HDR color)
    pushSetWrites(3, ssrRawImg, hdrDepthImg, hdrNormImg, ssrHistPrevImg, hdrVelImg, dummyImg); // 3: SSR Spatial+Temporal Denoise -> m_SsrHistory[parity]
    pushSetWrites(4, hdrColorImg, taaHist1Img, hdrVelImg, hdrDepthImg, dummyImg, dummyImg); // 4: TAA -> Hist[0]
    pushSetWrites(5, hdrColorImg, taaHist0Img, hdrVelImg, hdrDepthImg, dummyImg, dummyImg); // 5: TAA -> Hist[1]
    pushSetWrites(6, taaHist0Img, dummyImg, dummyImg, dummyImg, dummyImg, dummyImg);        // 6: BloomDown 0 (parity 0)
    pushSetWrites(7, taaHist1Img, dummyImg, dummyImg, dummyImg, dummyImg, dummyImg);        // 7: BloomDown 0 (parity 1)
    for (uint32_t m = 1; m < BLOOM_MIP_COUNT; ++m) {
        const VkDescriptorImageInfo srcInfo{ m_PostLinearSampler, m_BloomMips[m - 1].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        pushSetWrites(7u + m, srcInfo, dummyImg, dummyImg, dummyImg, dummyImg, dummyImg);   // 8..11: BloomDown 1..4
    }
    for (uint32_t dst = 0; dst + 1 < BLOOM_MIP_COUNT; ++dst) {
        const VkDescriptorImageInfo srcInfo{ m_PostLinearSampler, m_BloomMips[dst + 1].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        pushSetWrites(12u + dst, srcInfo, dummyImg, dummyImg, dummyImg, dummyImg, dummyImg); // 12..15: BloomUp 0..3
    }
    pushSetWrites(16u, taaHist0Img, hdrNormImg, hdrDepthImg, ssaoBlurImg, ssrHist0Img, bloom0Img, ssgiHist0Img); // 16: Composite (parity 0)
    pushSetWrites(17u, taaHist1Img, hdrNormImg, hdrDepthImg, ssaoBlurImg, ssrHist1Img, bloom0Img, ssgiHist1Img); // 17: Composite (parity 1)
    vkUpdateDescriptorSets(m_Device, static_cast<uint32_t>(postWrites.size()), postWrites.data(), 0, nullptr);

    auto runOffscreenPostPass = [&](VkRenderPass rp, VkFramebuffer fb, uint32_t dstW, uint32_t dstH,
                                    VkPipeline pipe, uint32_t setSlot, const VulkanPostPush& pushData) {
        VkRenderPassBeginInfo rpBi{ VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
        rpBi.renderPass = rp;
        rpBi.framebuffer = fb;
        rpBi.renderArea.offset = {0, 0};
        rpBi.renderArea.extent = { dstW, dstH };
        vkCmdBeginRenderPass(cmd, &rpBi, VK_SUBPASS_CONTENTS_INLINE);

        VkViewport vp{ 0.0f, 0.0f, static_cast<float>(dstW), static_cast<float>(dstH), 0.0f, 1.0f };
        VkRect2D sc{ {0, 0}, {dstW, dstH} };
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &sc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_PostPipelineLayout,
                                0, 1, &m_PostDescriptorSets[setBase + setSlot], 0, nullptr);
        vkCmdPushConstants(cmd, m_PostPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(pushData), &pushData);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRenderPass(cmd);
    };

    // Pass 3: Viewport-Aware Compute GTAO (or Fragment SSAO fallback) + Bilateral Blur
    m_LastFrameUsedComputeGTAO = false;
    if (pp.EnableSSAO && pp.SSAOIntensity > 0.001f) {
        const bool canUseComputeGtao = pp.UseComputeGTAO && m_GtaoPipeline && m_GtaoPipelineLayout &&
                                       m_CurrentFrame < m_GtaoDescriptorSets.size() &&
                                       m_GtaoDescriptorSets[m_CurrentFrame] != VK_NULL_HANDLE &&
                                       m_SsaoRaw.image != VK_NULL_HANDLE && m_SsaoRaw.view != VK_NULL_HANDLE;
        if (canUseComputeGtao) {
            VkDescriptorSet gtaoSet = m_GtaoDescriptorSets[m_CurrentFrame];
            VkDescriptorImageInfo gtaoOutInfo{ VK_NULL_HANDLE, m_SsaoRaw.view, VK_IMAGE_LAYOUT_GENERAL };
            std::array<VkWriteDescriptorSet, 4> gtaoWrites{};
            gtaoWrites[0] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, gtaoSet, 0, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &hdrDepthImg, nullptr, nullptr };
            gtaoWrites[1] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, gtaoSet, 1, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &hdrNormImg, nullptr, nullptr };
            gtaoWrites[2] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, gtaoSet, 2, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &gtaoOutInfo, nullptr, nullptr };
            gtaoWrites[3] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, gtaoSet, 3, 0, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, nullptr, &postUboInfo, nullptr };
            vkUpdateDescriptorSets(m_Device, static_cast<uint32_t>(gtaoWrites.size()), gtaoWrites.data(), 0, nullptr);

            VkImageMemoryBarrier toGen{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
            toGen.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            toGen.newLayout = VK_IMAGE_LAYOUT_GENERAL;
            toGen.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            toGen.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            toGen.image = m_SsaoRaw.image;
            toGen.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            toGen.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
            toGen.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                                 0, 0, nullptr, 0, nullptr, 1, &toGen);

            const Vec4 gtaoPush(1.0f / static_cast<float>(m_SsaoRaw.width),
                                1.0f / static_cast<float>(m_SsaoRaw.height),
                                static_cast<float>(m_SsaoRaw.width),
                                static_cast<float>(m_SsaoRaw.height));
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_GtaoPipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_GtaoPipelineLayout, 0, 1, &gtaoSet, 0, nullptr);
            vkCmdPushConstants(cmd, m_GtaoPipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(gtaoPush), &gtaoPush);
            vkCmdDispatch(cmd, (m_SsaoRaw.width + 7u) / 8u, (m_SsaoRaw.height + 7u) / 8u, 1u);

            VkImageMemoryBarrier toRead{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
            toRead.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
            toRead.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            toRead.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            toRead.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            toRead.image = m_SsaoRaw.image;
            toRead.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            toRead.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
            toRead.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                 0, 0, nullptr, 0, nullptr, 1, &toRead);
            m_LastFrameUsedComputeGTAO = true;
        } else {
            VulkanPostPush p{};
            p.texelAndMode = { 1.0f / static_cast<float>(m_SsaoRaw.width), 1.0f / static_cast<float>(m_SsaoRaw.height), 0.0f, 0.0f };
            runOffscreenPostPass(m_PostColorRenderPass, m_SsaoRaw.framebuffer, m_SsaoRaw.width, m_SsaoRaw.height, m_SsaoPipeline, 0, p);
        }

        VulkanPostPush pBlur{};
        pBlur.texelAndMode = { 1.0f / static_cast<float>(m_SsaoRaw.width), 1.0f / static_cast<float>(m_SsaoRaw.height), 0.0f, 0.0f };
        runOffscreenPostPass(m_PostColorRenderPass, m_SsaoBlur.framebuffer, m_SsaoBlur.width, m_SsaoBlur.height, m_SsaoBlurPipeline, 1, pBlur);
    }

    // Pass 3B: YCoCg Variance-Clipped Temporal Anti-Aliasing (TAA) Resolve -> m_TaaHistory[parity]
    // Runs BEFORE SSR/SSGI so screen-space reflections sample firefly-free TAA-stabilized HDR color.
    if (m_TaaResolvePipeline) {
        VulkanPostPush taaPush{};
        taaPush.texelAndMode = { 1.0f / hdrWf, 1.0f / hdrHf, (pp.EnableTAA && m_TaaHistoryValid) ? 1.0f : 0.0f, 0.0f };
        runOffscreenPostPass(m_PostColorRenderPass, m_TaaHistory[taaParity].framebuffer,
                             m_TaaHistory[taaParity].width, m_TaaHistory[taaParity].height,
                             m_TaaResolvePipeline, 4u + taaParity, taaPush);
    }

    // Pass 4: Screen-Space Reflections + Temporal/Bilateral Denoise -> m_SsrHistory[parity]
    if (pp.EnableSSR && pp.SSRIntensity > 0.001f) {
        VulkanPostPush pRaw{};
        pRaw.texelAndMode = { 1.0f / static_cast<float>(m_SsrRaw.width), 1.0f / static_cast<float>(m_SsrRaw.height), 0.0f, 0.0f };
        runOffscreenPostPass(m_PostColorRenderPass, m_SsrRaw.framebuffer, m_SsrRaw.width, m_SsrRaw.height, m_SsrPipeline, 2, pRaw);

        VulkanPostPush pDenoise{};
        pDenoise.texelAndMode = {
            1.0f / static_cast<float>(m_SsrRaw.width),
            1.0f / static_cast<float>(m_SsrRaw.height),
            m_SsrHistoryValid ? 1.0f : 0.0f,
            0.0f
        };
        runOffscreenPostPass(m_PostColorRenderPass, m_SsrHistory[taaParity].framebuffer,
                             m_SsrHistory[taaParity].width, m_SsrHistory[taaParity].height,
                             m_SsrBlurPipeline, 3, pDenoise);
        m_SsrHistoryValid = true;
    } else {
        m_SsrHistoryValid = false;
    }

    // =========================================================================
    // PASS 3.5: 64-Slice Temporal Froxel Volumetric Fog (160 x 90 x 64 + Ping-Pong History)
    // =========================================================================
    m_LastFrameRanVolumetricFog = false;
    if (pp.EnableVolumetricFog && m_VolumetricInjectPipeline && m_VolumetricAccumPipeline &&
        m_CurrentFrame < m_VolumetricInjectSets.size() && m_CurrentFrame < m_VolumetricAccumSets.size() &&
        m_VolumetricInjectImgs[0] != VK_NULL_HANDLE && m_VolumetricInjectImgs[1] != VK_NULL_HANDLE) {
        const uint32_t currVol = m_VolumetricPingPong & 1u;
        const uint32_t prevVol = 1u - currVol;

        VkImageMemoryBarrier curToGen{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
        curToGen.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        curToGen.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        curToGen.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        curToGen.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        curToGen.image = m_VolumetricInjectImgs[currVol];
        curToGen.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        curToGen.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
        curToGen.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &curToGen);

        VkDescriptorSet injSet = m_VolumetricInjectSets[m_CurrentFrame];
        VkDescriptorSet accSet = m_VolumetricAccumSets[m_CurrentFrame];
        VkDescriptorImageInfo csmInfo{ m_ShadowSampler, m_CsmArrayView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo injImgInfo{ VK_NULL_HANDLE, m_VolumetricInjectViews[currVol], VK_IMAGE_LAYOUT_GENERAL };
        VkDescriptorBufferInfo clLightsInfo{ (m_CurrentFrame < m_ClusterLightSSBOBuffers.size()) ? m_ClusterLightSSBOBuffers[m_CurrentFrame] : VK_NULL_HANDLE, 0, sizeof(VulkanClusterLightsSSBO) };
        VkDescriptorBufferInfo uboInfo{ (m_CurrentFrame < m_SceneUBOBuffers.size()) ? m_SceneUBOBuffers[m_CurrentFrame] : VK_NULL_HANDLE, 0, sizeof(VulkanSceneUBO) };
        VkDescriptorImageInfo prevInjInfo{
            m_VolumetricLinearSampler ? m_VolumetricLinearSampler : m_PostLinearSampler,
            m_VolumetricInjectViews[prevVol],
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
        };

        std::array<VkWriteDescriptorSet, 5> injWrites{};
        injWrites[0] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, injSet, 0, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &csmInfo, nullptr, nullptr };
        injWrites[1] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, injSet, 1, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &injImgInfo, nullptr, nullptr };
        injWrites[2] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, injSet, 2, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &clLightsInfo, nullptr };
        injWrites[3] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, injSet, 3, 0, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, nullptr, &uboInfo, nullptr };
        injWrites[4] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, injSet, 4, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &prevInjInfo, nullptr, nullptr };
        vkUpdateDescriptorSets(m_Device, static_cast<uint32_t>(injWrites.size()), injWrites.data(), 0, nullptr);

        struct alignas(16) VolumetricInjectPush {
            Vec4 fogParams;
            Vec4 zParams;
        } injPush;
        const float clampedVolFog = std::min(std::max(fogDensity, 0.0f), 0.30f);
        injPush.fogParams = Vec4(clampedVolFog * 0.018f, std::max(fogFalloff, 0.02f) * 0.35f, fogBaseH, 0.68f);
        injPush.zParams = Vec4(0.1f, 120.0f, static_cast<float>(m_TaaFrameIndex),
                               (m_VolumetricHistoryValid && m_HasPrevCamera) ? 0.85f : 0.0f);

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_VolumetricInjectPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_VolumetricInjectPipelineLayout, 0, 1, &injSet, 0, nullptr);
        vkCmdPushConstants(cmd, m_VolumetricInjectPipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(injPush), &injPush);
        vkCmdDispatch(cmd, (VOLUMETRIC_FROXEL_X + 7u) / 8u, (VOLUMETRIC_FROXEL_Y + 7u) / 8u, (VOLUMETRIC_FROXEL_Z + 3u) / 4u);

        VkMemoryBarrier injBar{ VK_STRUCTURE_TYPE_MEMORY_BARRIER };
        injBar.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        injBar.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

        VkImageMemoryBarrier accToGen{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
        accToGen.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        accToGen.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        accToGen.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        accToGen.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        accToGen.image = m_VolumetricAccumImg;
        accToGen.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        accToGen.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
        accToGen.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             0, 1, &injBar, 0, nullptr, 1, &accToGen);

        VkDescriptorImageInfo accInInfo{ VK_NULL_HANDLE, m_VolumetricInjectViews[currVol], VK_IMAGE_LAYOUT_GENERAL };
        VkDescriptorImageInfo accOutInfo{ VK_NULL_HANDLE, m_VolumetricAccumView, VK_IMAGE_LAYOUT_GENERAL };
        std::array<VkWriteDescriptorSet, 2> accWrites{};
        accWrites[0] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, accSet, 0, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &accInInfo, nullptr, nullptr };
        accWrites[1] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, accSet, 1, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &accOutInfo, nullptr, nullptr };
        vkUpdateDescriptorSets(m_Device, 2, accWrites.data(), 0, nullptr);

        Vec4 accPush = Vec4(0.1f, 120.0f, 160.0f, 90.0f);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_VolumetricAccumPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_VolumetricAccumPipelineLayout, 0, 1, &accSet, 0, nullptr);
        vkCmdPushConstants(cmd, m_VolumetricAccumPipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(accPush), &accPush);
        vkCmdDispatch(cmd, (VOLUMETRIC_FROXEL_X + 7u) / 8u, (VOLUMETRIC_FROXEL_Y + 7u) / 8u, 1u);

        std::array<VkImageMemoryBarrier, 2> volToRead{};
        volToRead[0] = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
        volToRead[0].oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        volToRead[0].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        volToRead[0].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        volToRead[0].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        volToRead[0].image = m_VolumetricAccumImg;
        volToRead[0].subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        volToRead[0].srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        volToRead[0].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

        volToRead[1] = volToRead[0];
        volToRead[1].image = m_VolumetricInjectImgs[currVol];
        volToRead[1].srcAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;

        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             0, 0, nullptr, 0, nullptr,
                             static_cast<uint32_t>(volToRead.size()), volToRead.data());

        m_VolumetricPingPong ^= 1u;
        m_VolumetricHistoryValid = true;
        m_LastFrameRanVolumetricFog = true;
    } else {
        m_VolumetricHistoryValid = false;
    }

    // =========================================================================
    // PASS 4.2 (Boost Phase 3): Half-Res Screen-Space GI (Ssgi_CS) + Edge-Stopping Bilateral Denoise
    // =========================================================================
    m_LastFrameRanSSGI = false;
    if (pp.EnableSSGI && pp.SSGIIntensity > 0.001f && m_SsgiPipeline && m_SsgiDenoisePipeline &&
        m_CurrentFrame < m_SsgiSets.size() && m_CurrentFrame < m_SsgiDenoiseSets.size() &&
        m_SsgiRaw.image != VK_NULL_HANDLE && m_SsgiHistory[taaParity].image != VK_NULL_HANDLE) {
        VkDescriptorSet ssgiSet = m_SsgiSets[m_CurrentFrame];
        VkDescriptorSet denSet = m_SsgiDenoiseSets[m_CurrentFrame];

        const VkDescriptorImageInfo ssgiColorSrc = m_TaaResolvePipeline
            ? ((taaParity == 0u) ? taaHist0Img : taaHist1Img)
            : hdrColorImg;
        const VkDescriptorImageInfo ssgiPrevSrc = (prevParity == 0u) ? ssgiHist0Img : ssgiHist1Img;
        const VkDescriptorImageInfo ssgiRawOut{ VK_NULL_HANDLE, m_SsgiRaw.view, VK_IMAGE_LAYOUT_GENERAL };
        const VkDescriptorImageInfo ssgiRawIn{ m_PostLinearSampler, m_SsgiRaw.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        const VkDescriptorImageInfo ssgiDenOut{ VK_NULL_HANDLE, m_SsgiHistory[taaParity].view, VK_IMAGE_LAYOUT_GENERAL };

        std::array<VkWriteDescriptorSet, 7> sWrites{};
        sWrites[0] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, ssgiSet, 0, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &ssgiColorSrc, nullptr, nullptr };
        sWrites[1] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, ssgiSet, 1, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &hdrNormImg, nullptr, nullptr };
        sWrites[2] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, ssgiSet, 2, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &hdrDepthImg, nullptr, nullptr };
        sWrites[3] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, ssgiSet, 3, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &hdrVelImg, nullptr, nullptr };
        sWrites[4] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, ssgiSet, 4, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &ssgiPrevSrc, nullptr, nullptr };
        sWrites[5] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, ssgiSet, 5, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &ssgiRawOut, nullptr, nullptr };
        sWrites[6] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, ssgiSet, 6, 0, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, nullptr, &postUboInfo, nullptr };
        vkUpdateDescriptorSets(m_Device, static_cast<uint32_t>(sWrites.size()), sWrites.data(), 0, nullptr);

        VkImageMemoryBarrier rawToGen{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
        rawToGen.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        rawToGen.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        rawToGen.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        rawToGen.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        rawToGen.image = m_SsgiRaw.image;
        rawToGen.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        rawToGen.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
        rawToGen.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &rawToGen);

        const Vec4 ssgiPush(1.0f / static_cast<float>(m_SsgiRaw.width),
                            1.0f / static_cast<float>(m_SsgiRaw.height),
                            m_SsgiHistoryValid ? 1.0f : 0.0f,
                            static_cast<float>(m_TaaFrameIndex));
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_SsgiPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_SsgiPipelineLayout, 0, 1, &ssgiSet, 0, nullptr);
        vkCmdPushConstants(cmd, m_SsgiPipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(ssgiPush), &ssgiPush);
        vkCmdDispatch(cmd, (m_SsgiRaw.width + 7u) / 8u, (m_SsgiRaw.height + 7u) / 8u, 1u);

        std::array<VkImageMemoryBarrier, 2> midBars{};
        midBars[0] = rawToGen;
        midBars[0].oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        midBars[0].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        midBars[0].srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        midBars[0].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

        midBars[1] = rawToGen;
        midBars[1].image = m_SsgiHistory[taaParity].image;
        midBars[1].oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        midBars[1].newLayout = VK_IMAGE_LAYOUT_GENERAL;
        midBars[1].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
        midBars[1].dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr,
                             static_cast<uint32_t>(midBars.size()), midBars.data());

        std::array<VkWriteDescriptorSet, 5> dWrites{};
        dWrites[0] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, denSet, 0, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &ssgiRawIn, nullptr, nullptr };
        dWrites[1] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, denSet, 1, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &hdrDepthImg, nullptr, nullptr };
        dWrites[2] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, denSet, 2, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &hdrNormImg, nullptr, nullptr };
        dWrites[3] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, denSet, 3, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &ssgiDenOut, nullptr, nullptr };
        dWrites[4] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, denSet, 4, 0, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, nullptr, &postUboInfo, nullptr };
        vkUpdateDescriptorSets(m_Device, static_cast<uint32_t>(dWrites.size()), dWrites.data(), 0, nullptr);

        const Vec4 denPush(1.0f / static_cast<float>(m_SsgiHistory[taaParity].width),
                           1.0f / static_cast<float>(m_SsgiHistory[taaParity].height),
                           static_cast<float>(m_SsgiHistory[taaParity].width),
                           static_cast<float>(m_SsgiHistory[taaParity].height));
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_SsgiDenoisePipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_SsgiDenoisePipelineLayout, 0, 1, &denSet, 0, nullptr);
        vkCmdPushConstants(cmd, m_SsgiDenoisePipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(denPush), &denPush);
        vkCmdDispatch(cmd, (m_SsgiHistory[taaParity].width + 7u) / 8u, (m_SsgiHistory[taaParity].height + 7u) / 8u, 1u);

        VkImageMemoryBarrier histToRead{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
        histToRead.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        histToRead.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        histToRead.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        histToRead.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        histToRead.image = m_SsgiHistory[taaParity].image;
        histToRead.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        histToRead.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        histToRead.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &histToRead);

        m_SsgiHistoryValid = true;
        m_LastFrameRanSSGI = true;
    }

    // =========================================================================
    // PASS 4.6 (Boost Phase 3): GPU 256-Bin Luminance Histogram + Eye Adaptation
    // =========================================================================
    m_LastFrameRanAutoExposure = false;
    if (pp.EnableAutoExposure && m_LumHistogramPipeline && m_LumAdaptPipeline &&
        m_LumHistogramBuffer && m_AutoExposureBuffer &&
        m_CurrentFrame < m_LumHistogramSets.size() && m_CurrentFrame < m_LumAdaptSets.size()) {
        VkDescriptorSet histSet = m_LumHistogramSets[m_CurrentFrame];
        VkDescriptorSet adaptSet = m_LumAdaptSets[m_CurrentFrame];
        const VkDescriptorImageInfo histSrcImg = m_TaaResolvePipeline
            ? ((taaParity == 0u) ? taaHist0Img : taaHist1Img)
            : hdrColorImg;
        const VkDescriptorBufferInfo histBufInfo{ m_LumHistogramBuffer, 0, 256u * sizeof(uint32_t) };
        std::array<VkWriteDescriptorSet, 2> hWrites{};
        hWrites[0] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, histSet, 0, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &histSrcImg, nullptr, nullptr };
        hWrites[1] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, histSet, 1, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &histBufInfo, nullptr };
        vkUpdateDescriptorSets(m_Device, static_cast<uint32_t>(hWrites.size()), hWrites.data(), 0, nullptr);

        vkCmdFillBuffer(cmd, m_LumHistogramBuffer, 0, 256u * sizeof(uint32_t), 0u);
        VkMemoryBarrier fillBar{ VK_STRUCTURE_TYPE_MEMORY_BARRIER };
        fillBar.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        fillBar.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             0, 1, &fillBar, 0, nullptr, 0, nullptr);

        struct alignas(16) LumHistPush {
            Vec4 vpRect;
            Vec4 logParams;
        } hPush;
        hPush.vpRect = Vec4(renderVpX, renderVpY, renderVpW, renderVpH);
        hPush.logParams = Vec4(-8.0f, 1.0f / 12.0f, 1.0f / hdrWf, 1.0f / hdrHf);

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_LumHistogramPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_LumHistogramPipelineLayout, 0, 1, &histSet, 0, nullptr);
        vkCmdPushConstants(cmd, m_LumHistogramPipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(hPush), &hPush);
        const uint32_t sampleW = std::max(1u, static_cast<uint32_t>(std::ceil(renderVpW * 0.5f)));
        const uint32_t sampleH = std::max(1u, static_cast<uint32_t>(std::ceil(renderVpH * 0.5f)));
        vkCmdDispatch(cmd, (sampleW + 15u) / 16u, (sampleH + 15u) / 16u, 1u);

        VkMemoryBarrier histToAdapt{ VK_STRUCTURE_TYPE_MEMORY_BARRIER };
        histToAdapt.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        histToAdapt.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             0, 1, &histToAdapt, 0, nullptr, 0, nullptr);

        // Adapt target key value & cap indoor EV boost so deep shadows stay rich & dramatic
        const float dayAmountExp = std::clamp(ubo.SunDir_Intensity[1] * 2.5f + 0.30f, 0.0f, 1.0f);
        const float targetKeyVal = 0.046f + 0.130f * dayAmountExp;
        const float effectiveMaxEV = std::min(pp.AutoExposureMaxEV, 0.14f + 0.40f * dayAmountExp);
        struct alignas(16) LumAdaptPush {
            Vec4 adaptParams;
            Vec4 clampParams;
        } aPush;
        aPush.adaptParams = Vec4(-8.0f, 12.0f, std::clamp(deltaTime, 0.001f, 0.1f), pp.AutoExposureSpeed);
        aPush.clampParams = Vec4(pp.AutoExposureMinEV, effectiveMaxEV, targetKeyVal, 1.0f);

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_LumAdaptPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_LumAdaptPipelineLayout, 0, 1, &adaptSet, 0, nullptr);
        vkCmdPushConstants(cmd, m_LumAdaptPipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(aPush), &aPush);
        vkCmdDispatch(cmd, 1u, 1u, 1u);

        VkMemoryBarrier expToFrag{ VK_STRUCTURE_TYPE_MEMORY_BARRIER };
        expToFrag.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        expToFrag.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             0, 1, &expToFrag, 0, nullptr, 0, nullptr);
        m_LastFrameRanAutoExposure = true;
    }

    // Pass 5: 5-Mip Dual-Filter Bloom Downsample & Additive Tent Upsample
    if (pp.EnableBloom && pp.BloomIntensity > 0.001f) {
        for (uint32_t m = 0; m < BLOOM_MIP_COUNT; ++m) {
            const uint32_t srcW = (m == 0) ? hdrW : m_BloomMips[m - 1].width;
            const uint32_t srcH = (m == 0) ? hdrH : m_BloomMips[m - 1].height;
            const uint32_t slot = (m == 0) ? (6u + taaParity) : (7u + m);
            VulkanPostPush p{};
            p.texelAndMode = { 1.0f / static_cast<float>(srcW), 1.0f / static_cast<float>(srcH), (m == 0) ? 0.0f : 1.0f, 0.0f };
            runOffscreenPostPass(m_PostColorRenderPass, m_BloomMips[m].framebuffer,
                                 m_BloomMips[m].width, m_BloomMips[m].height, m_BloomDownPipeline, slot, p);
        }

        for (int dst = static_cast<int>(BLOOM_MIP_COUNT) - 2; dst >= 0; --dst) {
            VkImageMemoryBarrier b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
            b.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            b.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.image = m_BloomMips[dst].image;
            b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            b.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
            b.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                                 0, 0, nullptr, 0, nullptr, 1, &b);

            const uint32_t srcW = m_BloomMips[dst + 1].width;
            const uint32_t srcH = m_BloomMips[dst + 1].height;
            VulkanPostPush p{};
            p.texelAndMode = { 1.0f / static_cast<float>(srcW), 1.0f / static_cast<float>(srcH), 0.0f, 1.15f };
            runOffscreenPostPass(m_BloomAddRenderPass, m_BloomUpFramebuffers[dst],
                                 m_BloomMips[dst].width, m_BloomMips[dst].height, m_BloomUpPipeline, 12u + static_cast<uint32_t>(dst), p);
        }
    }

    // =========================================================================
    // PASS 6: AAA Final Composite (Contact Shadows, DoF, RCAS, God Rays, FSR Scale) -> Swapchain
    // =========================================================================
    BeginMainRenderPass();

    if (m_AaaCompositePipeline) {
        VkViewport compVp{ m_VpX, m_VpY, vpW, vpH, 0.0f, 1.0f };
        vkCmdSetViewport(cmd, 0, 1, &compVp);
        vkCmdSetScissor(cmd, 0, 1, &dispScissor);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_AaaCompositePipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_PostPipelineLayout,
                                0, 1, &m_PostDescriptorSets[setBase + 16u + taaParity], 0, nullptr);
        VulkanPostPush compPush{};
        compPush.texelAndMode = { 1.0f / hdrWf, 1.0f / hdrHf, static_cast<float>(pp.Tonemapper), m_LastFrameRanVolumetricFog ? 1.0f : 0.0f };
        compPush.extraParams = { m_VpX, m_VpY, vpW, vpH };
        vkCmdPushConstants(cmd, m_PostPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(compPush), &compPush);
        vkCmdDraw(cmd, 3, 1, 0, 0);
    }

    if (fsr) {
        fsr->RecordExternalFrameMetrics(static_cast<int>(dispW), static_cast<int>(dispH),
                                        static_cast<int>(hdrW), static_cast<int>(hdrH),
                                        std::max(deltaTime, 0.0001f));
    }
    m_ProfRenderCpuMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - profRenderStart).count();
    m_ProfTotalStatic = static_cast<uint32_t>(staticItems.size());
    m_ProfVisibleMain = gpuCullCount + (gpuMeshletCount > 0u ? 1u : 0u);
    {
        uint32_t visCnt = 0u;
        for (const auto& it : staticItems) if (it.VisibleInMainView && !it.ShadowOnly) ++visCnt;
        m_ProfVisibleMain = visCnt;
    }
    m_ProfMeshletClusters = gpuMeshletCount;
    m_ProfShadowDraws = profShadowDrawCount;
    m_LastShadowDrawCallCount = profShadowDrawCount;
    m_LastFrameScratchCapacity = scratch.StaticItems.capacity();
    if (scratchWasInit && scratch.StaticItems.capacity() > prevStaticCap) {
        ++m_FrameScratchReallocCount;
    }

    m_TaaHistoryValid = pp.EnableTAA;
    m_PrevViewProj = ubo.ViewProj;
    m_PrevUnjitteredViewProj = unjitteredViewProj;
    m_HasPrevCamera = true;
    ++m_TaaFrameIndex;
}

} // namespace Hela::RHI::Vulkan
