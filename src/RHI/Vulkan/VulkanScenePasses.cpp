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
#include "../../Core/HelaProfile.h"

#include <algorithm>
#include <array>
#include <cctype>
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
    float Mode = 0.0f;         // 0=mesh, 1=terrain, 2=skinned, 3=triplanar
    float AlphaCutout = 0.0f;
    float TextureMask = 0.0f;  // bit0=albedo, bit1=normal, bit2=arm
    float Opacity = 1.0f;
    float TriplanarScale = 1.0f;
    float ClearCoat = 0.0f;
    float ClearCoatRoughness = 0.1f;
    float Anisotropy = 0.0f;
    float SSSStrength = 0.0f;
    bool CastsShadow = true;
    bool ShadowOnly = false;
    bool VisibleInMainView = true;
    uint32_t SelectedLod = 0;
    Vec3 WorldCenter = {0.0f, 0.0f, 0.0f};
    float WorldRadius = 1.0f;
    float MaxWorldScale = 1.0f;
    VkDescriptorSet MaterialSet = VK_NULL_HANDLE;
    uint32_t BoneOffset = 0;      // byte offset into BoneSSBO & PrevBoneSSBO
    uint32_t ObjExtraIndex = 0;   // index into ObjectExtraSSBO.prevModels[1024]
    VkImageView AlbedoView = VK_NULL_HANDLE;
    VkImageView NormalView = VK_NULL_HANDLE;
    VkImageView ArmView = VK_NULL_HANDLE;
};

} // namespace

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
    FoliageSystem* foliage = renderer ? renderer->GetFoliageSystem() : nullptr;
    WaterSystem* water = renderer ? renderer->GetWaterSystem() : nullptr;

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
    if (renderer && renderer->GetPostProcessing()) {
        pp = renderer->GetPostProcessing()->GetSettings();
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
        ubo.LightViewProjCascades[c] = BuildSnappedShadowCascade(sunDir, cTarget, cascadeExtents[c], SHADOW_MAP_SIZE);
    }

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
    struct PointShadowCandidate {
        uint32_t EntityID = 0;
        int ClusterSlot = -1;
        Vec3 Position = {0.0f, 0.0f, 0.0f};
        float Radius = 8.0f;
        float SourceRadius = 0.18f;
        float Priority = 0.0f;
    };
    std::vector<PointShadowCandidate> ptShadowCandidates;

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
                           [](const PointShadowCandidate& c) { return c.Priority < 900.0f; }),
            ptShadowCandidates.end());
    }
    std::sort(ptShadowCandidates.begin(), ptShadowCandidates.end(),
              [](const PointShadowCandidate& a, const PointShadowCandidate& b) { return a.Priority > b.Priority; });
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

    Vec3 shallowCol(0.18f, 0.68f, 0.74f);
    Vec3 deepCol(0.03f, 0.16f, 0.36f);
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
    if (sceneHasTerrain && terrain->GetMeshRevision() != m_TerrainMeshRevision) {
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
            }
        }
    }

    if (foliage && foliage->GetMeshVersion() != m_FoliageMeshVersion) {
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
            }
        }
    }

    if (water && water->IsEnabled()) {
        const auto& wVerts = water->GetVertices();
        const auto& wIdx = water->GetIndices();
        if (!wVerts.empty() && !wIdx.empty() && wVerts.size() != m_WaterCachedVertexCount) {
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
            }
        }
    }

    // -------------------------------------------------------------------------
    // 4. Gather Static PBR, PolyHaven Model, Skinned Character, & Billboards
    // -------------------------------------------------------------------------
    std::vector<VulkanDrawItem> staticItems;
    std::vector<VulkanDrawItem> skinnedItems;
    std::vector<VulkanDrawItem> decalItems;
    uint32_t nextBonePaletteSlot = 1; // Slot 0 reserved for identity palette
    uint32_t nextObjExtraSlot = 1;    // Slot 0 reserved for identity matrix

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
                               float anisotropy = 0.0f, float sssStrength = 0.0f) {
        if (!mdl) return;
        const VulkanModelCacheEntry* gpuModel = GetOrCreateModelSubmeshes(mdl);
        if (!gpuModel) return;
        const auto& cpuSubs = mdl->GetSubmeshes();
        const bool isSingleSubmesh = gpuModel->Submeshes.size() <= 1;

        for (size_t si = 0; si < gpuModel->Submeshes.size(); ++si) {
            const VulkanGpuMesh& subMesh = gpuModel->Submeshes[si];
            if (subMesh.VertexBuffer == VK_NULL_HANDLE || subMesh.IndexBuffer == VK_NULL_HANDLE || subMesh.IndexCount == 0) {
                continue;
            }
            const uint64_t subKey = objBaseKey ^ (static_cast<uint64_t>(si) * 0x9E3779B97F4A7C15ull);
            VulkanDrawItem item;
            item.Mesh = &subMesh;
            item.Model = worldXform;
            item.ObjExtraIndex = allocObjExtra(subKey, worldXform);
            item.AlbedoTint = tint;
            item.Metallic = metallic;
            item.Roughness = roughness;
            item.AO = ao;
            item.Emissive = emissive;
            item.UVScale = uvScale;
            item.CastsShadow = castsShadow;
            item.ShadowOnly = shadowOnly;
            item.AlphaCutout = subMesh.HasAlphaCutout ? 1.0f : 0.0f;
            item.ClearCoat = clearCoat;
            item.ClearCoatRoughness = clearCoatRoughness;
            item.Anisotropy = anisotropy;
            item.SSSStrength = sssStrength;

            // Honor per-submesh PBR material factors (BaseColorFactor, Metallic, Roughness, Emissive, ClearCoat, SSS)
            // for multi-material glTF/FBX worlds (e.g. Amazon Lumberyard Bistro, Khronos Sponza, Hero vehicles/characters).
            const bool hasCpuSub = (si < cpuSubs.size());
            bool useEmissiveAsAlbedo = false;
            if (hasCpuSub) {
                const Submesh& cpuSub = cpuSubs[si];
                item.AlbedoTint = Vec3(tint.x * cpuSub.BaseColorFactor.x,
                                       tint.y * cpuSub.BaseColorFactor.y,
                                       tint.z * cpuSub.BaseColorFactor.z);
                const bool subHasArm = (subMesh.ArmView != VK_NULL_HANDLE && subMesh.ArmView != m_DefaultArmView);
                if (!isSingleSubmesh) {
                    item.Metallic = subHasArm ? 0.0f : std::clamp(std::max(metallic, cpuSub.MetallicFactor), 0.0f, 1.0f);
                    item.Roughness = subHasArm
                        ? std::clamp(cpuSub.RoughnessFactor, 0.05f, 1.0f)
                        : ((cpuSub.RoughnessFactor < 0.99f) ? std::clamp(cpuSub.RoughnessFactor, 0.05f, 1.0f) : roughness);
                } else {
                    if (!subHasArm && metallic <= 0.001f && cpuSub.MetallicFactor > 0.001f) {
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
            }

            // Preserve distinct per-submesh textures (e.g. multi-material characters & manny.emm)
            // when already resolved, while allowing explicit overrides on single-material parts or missing slots.
            VkImageView alView = useEmissiveAsAlbedo ? subMesh.EmissiveView : subMesh.AlbedoView;
            VkImageView noView = subMesh.NormalView;
            VkImageView arView = subMesh.ArmView;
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

            int mask = 0;
            if (item.AlbedoView != m_DefaultWhiteView)  mask |= 1;
            if (item.NormalView != m_DefaultNormalView) mask |= 2;
            if (item.ArmView    != m_DefaultArmView)    mask |= 4;
            item.TextureMask = static_cast<float>(mask);

            if (allowSkinning && subMesh.IsSkinned && si < cpuSubs.size() && !cpuSubs[si].SkinMatrixData.empty()) {
                item.Mode = mdl->IsVRMModel() ? 6.0f : 2.0f;
                item.BoneOffset = allocBonePalette(subKey, cpuSubs[si].SkinMatrixData.data(), cpuSubs[si].SkinMatrixData.size());
                skinnedItems.push_back(item);
            } else {
                item.Mode = 0.0f;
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
                                        clearCoat, clearCoatRoughness, anisotropy, sssStrength);
                        continue;
                    }
                }

                // Procedural Primitive Shapes (Cube / Sphere / Cylinder / Plane)
                VulkanDrawItem item;
                if (ent.Mesh.Shape == MeshShape::Sphere)        item.Mesh = &m_SphereMesh;
                else if (ent.Mesh.Shape == MeshShape::Cylinder) item.Mesh = &m_CylinderMesh;
                else                                            item.Mesh = &m_CubeMesh;

                item.Model = world;
                item.ObjExtraIndex = allocObjExtra(entKey ^ 0x200002ull, world);
                const bool defaultTint = (std::fabs(effBaseColor.x - 1.0f) < 0.01f &&
                                          std::fabs(effBaseColor.y - 1.0f) < 0.01f &&
                                          std::fabs(effBaseColor.z - 1.0f) < 0.01f &&
                                          effAlbedoPath.empty());
                item.AlbedoTint = defaultTint ? GetMaterialPresetColor(ent.Mesh.MaterialType) : effBaseColor;
                item.Metallic = effMetallic;
                item.Roughness = effRoughness;
                item.AO = effAO;
                item.Emissive = effEmissive;
                item.UVScale = effUVScale;
                item.CastsShadow = ent.Mesh.CastsShadow;
                item.Mode = effUseTriplanar ? 3.0f : 0.0f;
                item.TriplanarScale = effTriplanarScale;
                item.ClearCoat = clearCoat;
                item.ClearCoatRoughness = clearCoatRoughness;
                item.Anisotropy = anisotropy;
                item.SSSStrength = sssStrength;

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

                int mask = 0;
                if (item.AlbedoView != m_DefaultWhiteView)  mask |= 1;
                if (item.NormalView != m_DefaultNormalView) mask |= 2;
                if (item.ArmView    != m_DefaultArmView)    mask |= 4;
                item.TextureMask = static_cast<float>(mask);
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
                    std::vector<CharacterRenderPart> camParts;
                    Renderer3D::CollectCameraActorRenderParts(world, isSelCam, camParts);
                    for (size_t cpIdx = 0; cpIdx < camParts.size(); ++cpIdx) {
                        const auto& part = camParts[cpIdx];
                        VulkanDrawItem item;
                        if (part.Primitive == CharacterPartPrimitive::Sphere)        item.Mesh = &m_SphereMesh;
                        else if (part.Primitive == CharacterPartPrimitive::Cylinder) item.Mesh = &m_CylinderMesh;
                        else                                                         item.Mesh = &m_CubeMesh;
                        item.Model = part.WorldTransform;
                        item.ObjExtraIndex = allocObjExtra(entKey ^ (0x770000ull + cpIdx), part.WorldTransform);
                        item.AlbedoTint = part.BaseColor;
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
        std::vector<CharacterRenderPart> parts;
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
                item.ObjExtraIndex = allocObjExtra(partKey, part.WorldTransform);
                item.AlbedoTint = part.BaseColor;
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
        struct SplatEntityEntry {
            const EntityRecord* Rec = nullptr;
            Mat4 World;
            float DistSq = 0.0f;
        };
        std::vector<SplatEntityEntry> splatEnts;
        for (const auto& ent : scene->GetEntities()) {
            if (!ent.Tag.Active || !ent.HasGaussianSplat || !ent.GaussianSplat.Enabled || ent.GaussianSplat.SplatPath.empty()) continue;
            const Mat4 world = scene->GetWorldTransform(ent.ID);
            const Vec3 wp = world.TransformPoint(Vec3(0.0f, 0.0f, 0.0f));
            splatEnts.push_back({ &ent, world, (wp - camPos).LengthSquared() });
        }

        if (splatEnts.size() > 1) {
            std::sort(splatEnts.begin(), splatEnts.end(), [](const SplatEntityEntry& a, const SplatEntityEntry& b) {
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
    std::vector<VulkanBillboardVertex> alphaBillboards;
    std::vector<VulkanBillboardVertex> additiveBillboards;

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

    // Helper to populate push constant cleanly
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
        push.ExtraVec[2] = 0.0f;
        push.ExtraVec[3] = shadowCascadeIdx;
        push.AdvancedMat[0] = it.ClearCoat;
        push.AdvancedMat[1] = it.ClearCoatRoughness;
        push.AdvancedMat[2] = it.Anisotropy;
        push.AdvancedMat[3] = it.SSSStrength;
        return push;
    };

    const std::array<uint32_t, 2> zeroDynOffsets = { 0u, 0u };

    // 6-Plane Camera Frustum Culling & Auto-LOD Selection
    const std::array<VulkanFrustumPlane, 6> frustumPlanes = ExtractFrustumPlanesVK(unjitteredViewProj);
    auto assignCullingAndLod = [&](std::vector<VulkanDrawItem>& items, bool allowLod) {
        for (auto& item : items) {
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
            item.VisibleInMainView = IsSphereInFrustumVK(frustumPlanes, worldCenter, worldRadius);
            item.SelectedLod = 0;
            const bool isMegascene = (items.size() > 256);
            if (allowLod && item.Mesh->MaxLodLevel > 0) {
                const float dist = (worldCenter - camPos).Length() * (isMegascene ? 1.45f : 1.0f);
                const int lod = MeshOptimizer::CalculateOptimalLOD(dist, worldRadius, false, static_cast<int>(item.Mesh->MaxLodLevel));
                item.SelectedLod = static_cast<uint32_t>(std::clamp(lod, 0, static_cast<int>(item.Mesh->MaxLodLevel)));
            }
            if (item.VisibleInMainView || item.AlphaCutout > 0.5f) {
                item.MaterialSet = GetOrCreateMaterialSet(item.AlbedoView, item.NormalView, item.ArmView);
            }
        }
    };
    assignCullingAndLod(staticItems, true);
    assignCullingAndLod(skinnedItems, false);

    // =========================================================================
    // PASS 0.45 & 0.46: GPU Compute Frustum + Hi-Z Occlusion Culling + GPU Meshlet Culling
    // =========================================================================
    struct MeshletDrawRange {
        uint32_t Offset = 0;
        uint32_t Count = 0;
    };
    std::vector<uint32_t> staticIndirectSlot(staticItems.size(), 0xFFFFFFFFu);
    std::vector<MeshletDrawRange> staticMeshletRange(staticItems.size());
    uint32_t gpuCullCount = 0u;
    uint32_t gpuMeshletCount = 0u;
    const bool hasHiZPipeline = (m_HiZCullPipeline && m_HiZCullPipelineLayout &&
                                 m_CurrentFrame < m_HiZCullSets.size() && m_HiZCullSets[m_CurrentFrame] &&
                                 m_CurrentFrame < m_HiZCullInputMapped.size() && m_HiZCullInputMapped[m_CurrentFrame] &&
                                 m_CurrentFrame < m_HiZStatsMapped.size() && m_HiZStatsMapped[m_CurrentFrame] &&
                                 m_CurrentFrame < m_IndirectCmdBuffers.size() && m_IndirectCmdBuffers[m_CurrentFrame]);
    const bool hasMeshletPipeline = (m_MeshletCullPipeline && m_MeshletCullPipelineLayout &&
                                     m_CurrentFrame < m_MeshletCullSets.size() && m_MeshletCullSets[m_CurrentFrame] &&
                                     m_CurrentFrame < m_MeshletInputMapped.size() && m_MeshletInputMapped[m_CurrentFrame] &&
                                     m_CurrentFrame < m_MeshletStatsMapped.size() && m_MeshletStatsMapped[m_CurrentFrame] &&
                                     m_CurrentFrame < m_MeshletIndirectCmdBuffers.size() && m_MeshletIndirectCmdBuffers[m_CurrentFrame]);
    if (!staticItems.empty()) {
        for (size_t i = 0; i < staticItems.size(); ++i) {
            const auto& item = staticItems[i];
            if (item.ShadowOnly || !item.VisibleInMainView || !item.Mesh || item.Mesh->IndexCount == 0) continue;
            if (hasMeshletPipeline && item.SelectedLod == 0 &&
                item.Mesh->MeshletIndexBuffer != VK_NULL_HANDLE &&
                !item.Mesh->Meshlets.empty() &&
                gpuMeshletCount + static_cast<uint32_t>(item.Mesh->Meshlets.size()) <= VULKAN_MAX_MESHLET_CLUSTERS) {
                const uint32_t cnt = static_cast<uint32_t>(item.Mesh->Meshlets.size());
                staticMeshletRange[i] = { gpuMeshletCount, cnt };
                gpuMeshletCount += cnt;
            } else if (hasHiZPipeline && gpuCullCount < VULKAN_MAX_GPU_CULL_ITEMS) {
                staticIndirectSlot[i] = gpuCullCount++;
            }
        }
    }
    if (m_CurrentFrame < m_HiZSubmittedItemCounts.size()) {
        m_HiZSubmittedItemCounts[m_CurrentFrame] = gpuCullCount;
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

    if (hasHiZPipeline && gpuCullCount > 0u) {
        auto* cullData = static_cast<VulkanHiZCullSSBO*>(m_HiZCullInputMapped[m_CurrentFrame]);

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
        cullData->Flags[3] = 0.0f;

        for (size_t i = 0; i < staticItems.size(); ++i) {
            const uint32_t slot = staticIndirectSlot[i];
            if (slot == 0xFFFFFFFFu) continue;
            const auto& item = staticItems[i];
            const uint32_t lod = std::min<uint32_t>(item.SelectedLod, 3u);
            const uint32_t idxCount = item.Mesh->LodIndexCounts[lod] > 0 ? item.Mesh->LodIndexCounts[lod] : item.Mesh->IndexCount;

            auto& dst = cullData->Items[slot];
            dst.CenterRadius[0] = item.WorldCenter.x;
            dst.CenterRadius[1] = item.WorldCenter.y;
            dst.CenterRadius[2] = item.WorldCenter.z;
            dst.CenterRadius[3] = item.WorldRadius;
            dst.DrawTemplate[0] = idxCount;
            dst.DrawTemplate[1] = 0u;
            dst.DrawTemplate[2] = 0u;
            dst.DrawTemplate[3] = 0u;
        }

        uint32_t zeroStats[4] = { 0u, 0u, 0u, 0u };
        std::memcpy(m_HiZStatsMapped[m_CurrentFrame], zeroStats, sizeof(zeroStats));

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_HiZCullPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_HiZCullPipelineLayout,
                                0, 1, &m_HiZCullSets[m_CurrentFrame], 0, nullptr);
        vkCmdDispatch(cmd, (gpuCullCount + 63u) / 64u, 1u, 1u);

        VkMemoryBarrier indBar{ VK_STRUCTURE_TYPE_MEMORY_BARRIER };
        indBar.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        indBar.dstAccessMask = VK_ACCESS_INDIRECT_COMMAND_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT,
                             0, 1, &indBar, 0, nullptr, 0, nullptr);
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

        for (size_t i = 0; i < staticItems.size(); ++i) {
            const auto& rng = staticMeshletRange[i];
            if (rng.Count == 0u) continue;
            const auto& item = staticItems[i];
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
    const bool needLocalProbeCapture =
        (m_LocalProbeCaptureRenderPass != VK_NULL_HANDLE && m_ProbeStaticPipeline != VK_NULL_HANDLE && m_ProbeSkyboxPipeline != VK_NULL_HANDLE) &&
        (!m_LocalProbeValid ||
         scenePtr != m_LastLocalProbeScenePtr ||
         (probeTargetPos - m_LastLocalProbePos).LengthSquared() > (10.0f * 10.0f) ||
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
    // PASS 1: 3-Cascade CSM (2048x2048x3) + Spot Light Shadow Map (1024x1024) + Point Shadow Atlas (3072x2048)
    // =========================================================================
    VkDescriptorSet shadowDefaultMat = GetOrCreateMaterialSet(m_DefaultWhiteView, m_DefaultNormalView, m_DefaultArmView);
    if (m_ShadowRenderPass && m_ShadowStaticPipeline) {
        auto recordShadowTarget = [&](VkFramebuffer fb, uint32_t mapDim, float cascadeIdx, const Mat4& shadowVP, uint32_t minShadowLod, bool renderTerrain) {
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

            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_ShadowStaticPipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                    0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                    static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());

            VkDescriptorSet lastMatSet = VK_NULL_HANDLE;
            if (shadowDefaultMat) {
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &shadowDefaultMat, 0, nullptr);
                lastMatSet = shadowDefaultMat;
            }
            const float minShadowRad = (minShadowLod >= 2u) ? 0.70f : ((minShadowLod == 1u) ? 0.28f : 0.0f);
            for (const auto& item : staticItems) {
                if (!item.CastsShadow || !item.Mesh || item.Mesh->IndexCount == 0) continue;
                if (minShadowRad > 0.0f && item.WorldRadius < minShadowRad) continue;
                if (!IsSphereInFrustumVK(shadowFrustum, item.WorldCenter, item.WorldRadius)) continue;
                // Only rebind texture descriptor for alpha-cutout shadow casters; opaque Shadow_FS never samples textures!
                VkDescriptorSet needSet = (item.AlphaCutout > 0.5f)
                    ? (item.MaterialSet ? item.MaterialSet : GetOrCreateMaterialSet(item.AlbedoView, item.NormalView, item.ArmView))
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
            }

            if (renderTerrain && sceneHasTerrain && m_TerrainMesh.IndexCount > 0) {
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
            }

            if (m_ShadowSkinnedPipeline && !skinnedItems.empty()) {
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_ShadowSkinnedPipeline);
                for (const auto& item : skinnedItems) {
                    if (!item.CastsShadow || !item.Mesh || item.Mesh->IndexCount == 0) continue;
                    const std::array<uint32_t, 2> boneOffs = { item.BoneOffset, item.BoneOffset };
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                            0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                            static_cast<uint32_t>(boneOffs.size()), boneOffs.data());
                    VkDescriptorSet matSet = item.MaterialSet ? item.MaterialSet : GetOrCreateMaterialSet(item.AlbedoView, item.NormalView, item.ArmView);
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
                }
            }

            vkCmdEndRenderPass(cmd);
        };

        for (uint32_t c = 0; c < CSM_CASCADE_COUNT; ++c) {
            recordShadowTarget(m_CsmFramebuffers[c], SHADOW_MAP_SIZE, static_cast<float>(c),
                               ubo.LightViewProjCascades[c], c, true);
        }
        if (spotShadowSlot >= 0) {
            recordShadowTarget(m_SpotShadowFramebuffer, SPOT_SHADOW_SIZE, 3.0f,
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

                        VkDescriptorSet needSet = (item.AlphaCutout > 0.5f)
                            ? (item.MaterialSet ? item.MaterialSet : GetOrCreateMaterialSet(item.AlbedoView, item.NormalView, item.ArmView))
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
                            VkDescriptorSet matSet = GetOrCreateMaterialSet(item.AlbedoView, item.NormalView, item.ArmView);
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
                if (item.ShadowOnly || !item.Mesh || item.Mesh->IndexCount == 0) continue;
                if (item.WorldRadius < 0.45f) continue; // Skip tiny sub-pixel clutter in 128px reflection probe
                const float maxD = 45.0f + item.WorldRadius;
                if ((item.WorldCenter - m_LastLocalProbePos).LengthSquared() > maxD * maxD) continue;
                if (!IsSphereInFrustumVK(fFrustum, item.WorldCenter, item.WorldRadius)) continue;

                VkDescriptorSet matSet = item.MaterialSet ? item.MaterialSet : GetOrCreateMaterialSet(item.AlbedoView, item.NormalView, item.ArmView);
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
    // PASS 2: AAA HDR MRT Scene RenderPass (Color + NormalRough + Velocity + Depth)
    // =========================================================================
    if (!m_HdrRenderPass || !m_HdrFramebuffer || !m_PostColorRenderPass || !m_BloomAddRenderPass) {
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

    // Negative viewport height aligns Vulkan clip Y with OpenGL/DX12 Y-up world matrices
    VkViewport mainVp{};
    mainVp.x = renderVpX;
    mainVp.y = renderVpY + renderVpH;
    mainVp.width = renderVpW;
    mainVp.height = -renderVpH;
    mainVp.minDepth = 0.0f;
    mainVp.maxDepth = 1.0f;
    vkCmdSetViewport(cmd, 0, 1, &mainVp);

    VkRect2D mainScissor{};
    mainScissor.offset = { hdrScOffX, hdrScOffY };
    mainScissor.extent = { hdrScExtW, hdrScExtH };
    vkCmdSetScissor(cmd, 0, 1, &mainScissor);

    VkRect2D dispScissor{};
    dispScissor.offset = { dispScOffX, dispScOffY };
    dispScissor.extent = { dispScExtW, dispScExtH };

    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                            0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                            static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
    VkDescriptorSet defaultMatSet = GetOrCreateMaterialSet(m_DefaultWhiteView, m_DefaultNormalView, m_DefaultArmView);

    // 2A. Opaque Static PBR + PolyHaven Models (CPU Frustum + GPU Meshlet Indirect + Hi-Z Occlusion Culled + Material-Sorted)
    if (m_PbrStaticPipeline) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_PbrStaticPipeline);
        // Sort front-to-back so GPU Early-Z rejects occluded building/wall pixels before Pbr_FS runs!
        std::vector<std::pair<float, size_t>> visibleOrder;
        visibleOrder.reserve(staticItems.size());
        for (size_t i = 0; i < staticItems.size(); ++i) {
            const auto& item = staticItems[i];
            if (item.ShadowOnly || !item.VisibleInMainView || !item.Mesh || item.Mesh->IndexCount == 0) continue;
            // Draw opaque geometry before alpha-cutout foliage (alpha-cutout disables Early-Z)
            const float distSq = (item.WorldCenter - camPos).LengthSquared() + (item.AlphaCutout > 0.5f ? 1e7f : 0.0f);
            visibleOrder.emplace_back(distSq, i);
        }
        std::sort(visibleOrder.begin(), visibleOrder.end(), [](const auto& a, const auto& b) {
            return a.first < b.first;
        });

        VkDescriptorSet lastMatSet = VK_NULL_HANDLE;
        VkBuffer lastVB = VK_NULL_HANDLE;
        for (const auto& entry : visibleOrder) {
            const size_t i = entry.second;
            const auto& item = staticItems[i];
            const uint32_t indirectSlot = staticIndirectSlot[i];
            const auto& mRange = staticMeshletRange[i];

            VkDescriptorSet matSet = item.MaterialSet ? item.MaterialSet : GetOrCreateMaterialSet(item.AlbedoView, item.NormalView, item.ArmView);
            if (matSet && matSet != lastMatSet) {
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &matSet, 0, nullptr);
                lastMatSet = matSet;
            }
            VulkanObjectPush push = fillPush(item);
            vkCmdPushConstants(cmd, m_GraphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0, sizeof(push), &push);
            if (item.Mesh->VertexBuffer != lastVB) {
                VkDeviceSize vbOff = 0;
                vkCmdBindVertexBuffers(cmd, 0, 1, &item.Mesh->VertexBuffer, &vbOff);
                lastVB = item.Mesh->VertexBuffer;
            }
            if (mRange.Count > 0u) {
                vkCmdBindIndexBuffer(cmd, item.Mesh->MeshletIndexBuffer, 0, VK_INDEX_TYPE_UINT32);
                const VkDeviceSize stride = sizeof(VkDrawIndexedIndirectCommand);
                if (m_SupportsMultiDrawIndirect) {
                    vkCmdDrawIndexedIndirect(
                        cmd,
                        m_MeshletIndirectCmdBuffers[m_CurrentFrame],
                        static_cast<VkDeviceSize>(mRange.Offset) * stride,
                        mRange.Count,
                        static_cast<uint32_t>(stride)
                    );
                } else {
                    for (uint32_t c = 0; c < mRange.Count; ++c) {
                        vkCmdDrawIndexedIndirect(
                            cmd,
                            m_MeshletIndirectCmdBuffers[m_CurrentFrame],
                            static_cast<VkDeviceSize>(mRange.Offset + c) * stride,
                            1u,
                            static_cast<uint32_t>(stride)
                        );
                    }
                }
            } else {
                const uint32_t lod = std::min<uint32_t>(item.SelectedLod, 3u);
                VkBuffer ib = item.Mesh->LodIndexBuffers[lod] ? item.Mesh->LodIndexBuffers[lod] : item.Mesh->IndexBuffer;
                uint32_t idxCount = item.Mesh->LodIndexCounts[lod] > 0 ? item.Mesh->LodIndexCounts[lod] : item.Mesh->IndexCount;
                vkCmdBindIndexBuffer(cmd, ib, 0, VK_INDEX_TYPE_UINT32);
                if (indirectSlot != 0xFFFFFFFFu) {
                    vkCmdDrawIndexedIndirect(
                        cmd,
                        m_IndirectCmdBuffers[m_CurrentFrame],
                        static_cast<VkDeviceSize>(indirectSlot) * sizeof(VkDrawIndexedIndirectCommand),
                        1u,
                        sizeof(VkDrawIndexedIndirectCommand)
                    );
                } else {
                    vkCmdDrawIndexed(cmd, idxCount, 1, 0, 0, 0);
                }
            }
        }
    }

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
            if (item.ShadowOnly || !item.VisibleInMainView || !item.Mesh || item.Mesh->IndexCount == 0) continue;
            const std::array<uint32_t, 2> boneOffs = { item.BoneOffset, item.BoneOffset };
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                    0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                    static_cast<uint32_t>(boneOffs.size()), boneOffs.data());
            VkDescriptorSet matSet = GetOrCreateMaterialSet(item.AlbedoView, item.NormalView, item.ArmView);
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
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout,
                                0, 1, &m_GlobalDescriptorSets[m_CurrentFrame],
                                static_cast<uint32_t>(zeroDynOffsets.size()), zeroDynOffsets.data());
    }

    // 2D. Wind-Animated Foliage
    if (m_FoliagePipeline && m_FoliageMesh.VertexCount > 0 && foliage && foliage->GetInstanceCount() > 0) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_FoliagePipeline);
        if (defaultMatSet) {
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &defaultMatSet, 0, nullptr);
        }
        VulkanDrawItem fItem;
        fItem.Mode = 5.0f;
        fItem.TriplanarScale = renderer ? renderer->GetWindSpeed() : 1.0f;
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
        if (defaultMatSet) {
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &defaultMatSet, 0, nullptr);
        }
        VulkanObjectPush skyPush{};
        skyPush.Model = Mat4::Identity();
        vkCmdPushConstants(cmd, m_GraphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(skyPush), &skyPush);
        vkCmdDraw(cmd, 3, 1, 0, 0);
    }

    // 2F. Gerstner Wave Water
    if (m_WaterPipeline && water && water->IsEnabled() && m_WaterMesh.IndexCount > 0) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_WaterPipeline);
        VkImageView waveNormView = ResolveTextureView(water->GetWaveNormalMap(), "", false, m_DefaultNormalView);
        VkDescriptorSet waterMatSet = GetOrCreateMaterialSet(m_DefaultWhiteView, waveNormView, m_DefaultArmView);
        if (waterMatSet) {
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_GraphicsPipelineLayout, 1, 1, &waterMatSet, 0, nullptr);
        }
        VulkanDrawItem wItem;
        wItem.Model = Mat4::Translation(water->GetPosition());
        wItem.Mode = 4.0f;
        wItem.TextureMask = (waveNormView != m_DefaultNormalView) ? 2.0f : 0.0f;
        VulkanObjectPush push = fillPush(wItem);
        vkCmdPushConstants(cmd, m_GraphicsPipelineLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(push), &push);
        VkDeviceSize vbOff = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &m_WaterMesh.VertexBuffer, &vbOff);
        vkCmdBindIndexBuffer(cmd, m_WaterMesh.IndexBuffer, 0, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(cmd, m_WaterMesh.IndexCount, 1, 0, 0, 0);
    }

    // 2G-1. Native 3D Gaussian Splatting (EWA 2D Covariance Conic + SH 0..3 + Parallel Radix Sort)
    if (gaussianInstanceCount > 0 && m_GaussianSplatPipeline &&
        m_CurrentFrame < m_GaussianVBBuffers.size() && m_GaussianVBBuffers[m_CurrentFrame]) {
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
    if ((!alphaBillboards.empty() || !additiveBillboards.empty()) &&
        m_BillboardVBMapped[m_CurrentFrame] && m_BillboardVBBuffers[m_CurrentFrame]) {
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
    if (m_GpuParticleAlphaPipeline && m_GpuParticleIndirectBuffer && m_GpuParticleDescriptorSet && m_GpuParticleRenderLayout) {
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
        0.68f,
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
    const VkDescriptorImageInfo ssrRawImg{ m_PostLinearSampler, m_SsrRaw.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    const VkDescriptorImageInfo ssrBlurImg{ m_PostLinearSampler, m_SsrBlur.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    const VkDescriptorImageInfo bloom0Img{ m_PostLinearSampler, m_BloomMips[0].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    const VkDescriptorImageInfo volumetricFogImg{
        m_VolumetricLinearSampler ? m_VolumetricLinearSampler : m_PostLinearSampler,
        m_VolumetricAccumView,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
    };
    const VkDescriptorImageInfo ssgiHist0Img{ m_PostLinearSampler, m_SsgiHistory[0].view ? m_SsgiHistory[0].view : m_DefaultWhiteView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    const VkDescriptorImageInfo ssgiHist1Img{ m_PostLinearSampler, m_SsgiHistory[1].view ? m_SsgiHistory[1].view : m_DefaultWhiteView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    const VkDescriptorBufferInfo autoExpInfo{ m_AutoExposureBuffer, 0, sizeof(VulkanAutoExposureGpu) };

    std::vector<VkDescriptorImageInfo> imgInfos;
    imgInfos.reserve(POST_SETS_PER_FRAME * 9);
    std::vector<VkWriteDescriptorSet> postWrites;
    postWrites.reserve(POST_SETS_PER_FRAME * 12);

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
    pushSetWrites(2, hdrDepthImg, hdrNormImg, hdrColorImg, noiseImg, dummyImg, dummyImg);   // 2: SSR
    pushSetWrites(3, ssrRawImg, hdrDepthImg, hdrNormImg, dummyImg, dummyImg, dummyImg);     // 3: SSR Blur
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
    pushSetWrites(16u, taaHist0Img, hdrNormImg, hdrDepthImg, ssaoBlurImg, ssrBlurImg, bloom0Img, ssgiHist0Img); // 16: Composite (parity 0)
    pushSetWrites(17u, taaHist1Img, hdrNormImg, hdrDepthImg, ssaoBlurImg, ssrBlurImg, bloom0Img, ssgiHist1Img); // 17: Composite (parity 1)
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

    // Pass 4: Screen-Space Reflections + Bilateral Roughness Blur
    if (pp.EnableSSR && pp.SSRIntensity > 0.001f) {
        VulkanPostPush p{};
        p.texelAndMode = { 1.0f / static_cast<float>(m_SsrRaw.width), 1.0f / static_cast<float>(m_SsrRaw.height), 0.0f, 0.0f };
        runOffscreenPostPass(m_PostColorRenderPass, m_SsrRaw.framebuffer, m_SsrRaw.width, m_SsrRaw.height, m_SsrPipeline, 2, p);
        runOffscreenPostPass(m_PostColorRenderPass, m_SsrBlur.framebuffer, m_SsrBlur.width, m_SsrBlur.height, m_SsrBlurPipeline, 3, p);
    }

    // =========================================================================
    // PASS 3.5: 3D Froxel Volumetric Fog (Inject & Accumulate: 160 x 90 x 32) (Phase 6B -> Wired to Composite)
    // =========================================================================
    m_LastFrameRanVolumetricFog = false;
    if (pp.EnableVolumetricFog && m_VolumetricInjectPipeline && m_VolumetricAccumPipeline &&
        m_CurrentFrame < m_VolumetricInjectSets.size() && m_CurrentFrame < m_VolumetricAccumSets.size()) {
        VkDescriptorSet injSet = m_VolumetricInjectSets[m_CurrentFrame];
        VkDescriptorSet accSet = m_VolumetricAccumSets[m_CurrentFrame];
        VkDescriptorImageInfo csmInfo{ m_ShadowSampler, m_CsmArrayView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo injImgInfo{ VK_NULL_HANDLE, m_VolumetricInjectView, VK_IMAGE_LAYOUT_GENERAL };
        VkDescriptorBufferInfo clLightsInfo{ (m_CurrentFrame < m_ClusterLightSSBOBuffers.size()) ? m_ClusterLightSSBOBuffers[m_CurrentFrame] : VK_NULL_HANDLE, 0, sizeof(VulkanClusterLightsSSBO) };
        VkDescriptorBufferInfo uboInfo{ (m_CurrentFrame < m_SceneUBOBuffers.size()) ? m_SceneUBOBuffers[m_CurrentFrame] : VK_NULL_HANDLE, 0, sizeof(VulkanSceneUBO) };

        std::array<VkWriteDescriptorSet, 4> injWrites{};
        injWrites[0] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, injSet, 0, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &csmInfo, nullptr, nullptr };
        injWrites[1] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, injSet, 1, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &injImgInfo, nullptr, nullptr };
        injWrites[2] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, injSet, 2, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &clLightsInfo, nullptr };
        injWrites[3] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, injSet, 3, 0, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, nullptr, &uboInfo, nullptr };
        vkUpdateDescriptorSets(m_Device, 4, injWrites.data(), 0, nullptr);

        struct alignas(16) VolumetricInjectPush {
            Vec4 fogParams;
            Vec4 zParams;
        } injPush;
        const float clampedVolFog = std::min(std::max(fogDensity, 0.0f), 0.30f);
        injPush.fogParams = Vec4(clampedVolFog * 0.018f, std::max(fogFalloff, 0.02f) * 0.35f, fogBaseH, 0.65f);
        injPush.zParams = Vec4(0.1f, 120.0f, 160.0f, 90.0f);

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

        VkDescriptorImageInfo accInInfo{ VK_NULL_HANDLE, m_VolumetricInjectView, VK_IMAGE_LAYOUT_GENERAL };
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

        VkImageMemoryBarrier accToRead{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
        accToRead.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        accToRead.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        accToRead.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        accToRead.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        accToRead.image = m_VolumetricAccumImg;
        accToRead.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        accToRead.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        accToRead.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &accToRead);
        m_LastFrameRanVolumetricFog = true;
    }

    // Pass 4B: YCoCg Variance-Clipped Temporal Anti-Aliasing (TAA) Resolve -> m_TaaHistory[parity]
    const uint32_t taaParity = m_TaaFrameIndex & 1u;
    if (m_TaaResolvePipeline) {
        VulkanPostPush taaPush{};
        taaPush.texelAndMode = { 1.0f / hdrWf, 1.0f / hdrHf, (pp.EnableTAA && m_TaaHistoryValid) ? 1.0f : 0.0f, 0.0f };
        runOffscreenPostPass(m_PostColorRenderPass, m_TaaHistory[taaParity].framebuffer,
                             m_TaaHistory[taaParity].width, m_TaaHistory[taaParity].height,
                             m_TaaResolvePipeline, 4u + taaParity, taaPush);
    }

    // =========================================================================
    // PASS 4.2 (Boost Phase 3): Half-Res Screen-Space GI (Ssgi_CS) + Edge-Stopping Bilateral Denoise
    // =========================================================================
    m_LastFrameRanSSGI = false;
    if (pp.EnableSSGI && pp.SSGIIntensity > 0.001f && m_SsgiPipeline && m_SsgiDenoisePipeline &&
        m_CurrentFrame < m_SsgiSets.size() && m_CurrentFrame < m_SsgiDenoiseSets.size() &&
        m_SsgiRaw.image != VK_NULL_HANDLE && m_SsgiHistory[taaParity].image != VK_NULL_HANDLE) {
        const uint32_t prevParity = 1u - taaParity;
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

    m_TaaHistoryValid = pp.EnableTAA;
    m_PrevViewProj = ubo.ViewProj;
    m_PrevUnjitteredViewProj = unjitteredViewProj;
    m_HasPrevCamera = true;
    ++m_TaaFrameIndex;
}

} // namespace Hela::RHI::Vulkan
