#pragma once

#include "../RHIDevice.h"
#include "../../Math/HelaMath.h"
#include <vector>
#include <array>
#include <string>
#include <cstdint>
#include <unordered_map>
#include <memory>

#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include <volk.h>

namespace Hela::RHI::Vulkan {

struct VulkanQueueFamilyIndices {
    int GraphicsFamily = -1;
    int PresentFamily = -1;
    [[nodiscard]] bool IsComplete() const noexcept {
        return GraphicsFamily >= 0 && PresentFamily >= 0;
    }
};

struct VulkanVertex {
    Vec3 Position;
    Vec3 Normal;
    Vec2 TexCoord;
    Vec4 Color;
    Vec4 Tangent = Vec4(1.0f, 0.0f, 0.0f, 1.0f);
    Vec3 SmoothNormal = Vec3(0.0f, 1.0f, 0.0f);
};

struct VulkanSkinnedVertex {
    Vec3 Position;
    Vec3 Normal;
    Vec2 TexCoord;
    Vec4 Color;
    Vec4 Tangent = Vec4(1.0f, 0.0f, 0.0f, 1.0f);
    uint32_t JointIndices[4];
    float JointWeights[4];
    Vec3 SmoothNormal = Vec3(0.0f, 1.0f, 0.0f);
};

struct VulkanBillboardVertex {
    Vec3 CenterPos;
    float Size;
    Vec4 Color;
    float Rotation;
};

// Native 3DGS EWA Conic Per-Instance Data (byte-for-byte compatible with NEXUS::GPUGaussianInstance)
struct VulkanGaussianInstance {
    Vec4 ScreenPosRadius; // x: screenX, y: screenY, z: vkDepth [0..1], w: radius in pixels
    Vec4 Conic;           // x: A, y: B, z: C of inverse 2D covariance, w: clampFactor
    Vec4 ColorAlpha;      // x: R, y: G, z: B (SH sRGB 0..1), w: Alpha
};
static_assert(sizeof(VulkanGaussianInstance) == 48, "VulkanGaussianInstance must be 48 bytes");

struct alignas(16) VulkanPointLight {
    float PosRadius[4];
    float ColorIntensity[4];
    float DirInner[4];
    float SpotParams[4];
};

static constexpr uint32_t VULKAN_MAX_CLUSTER_LIGHTS = 256;
static constexpr uint32_t VULKAN_CLUSTER_X = 16;
static constexpr uint32_t VULKAN_CLUSTER_Y = 9;
static constexpr uint32_t VULKAN_CLUSTER_Z = 24;
static constexpr uint32_t VULKAN_CLUSTER_COUNT = VULKAN_CLUSTER_X * VULKAN_CLUSTER_Y * VULKAN_CLUSTER_Z;
static constexpr uint32_t VULKAN_MAX_LIGHTS_PER_CLUSTER = 32;
static constexpr uint32_t VULKAN_MAX_GPU_CULL_ITEMS = 16384;
static constexpr uint32_t VULKAN_MAX_INDIRECT_BATCHES = 4096;
static constexpr uint32_t VULKAN_MAX_INSTANCES_PER_FRAME = 16384;
static constexpr uint32_t VULKAN_SHADOW_VIS_IDS_OFFSET = 16384;
static constexpr uint32_t VULKAN_TOTAL_VIS_IDS = 81920;

struct alignas(16) VulkanGpuInstanceData {
    Mat4 Model;
    float BaseColor_Emissive[4];
    float PbrParams[4];
    float Flags[4];
    float ExtraVec[4]; // x=TriplanarScale, y=ObjExtraIndex, z=MaterialIndex, w=LodDither
};
static_assert(sizeof(VulkanGpuInstanceData) == 128, "VulkanGpuInstanceData must be 128B std430");

struct alignas(16) VulkanImpostorInstance {
    Vec4 CenterRadius;      // xyz=worldCenter, w=worldRadius
    Vec4 RotSinCos_Dither;  // x=sin(yaw), y=cos(yaw), z=lodDither, w=roughness
    Vec4 Tint_GridN;        // rgb=linearTint, w=gridN (8.0)
    uint32_t TexSlots[4];   // x=bindlessAlbedo, y=bindlessNormal, z=materialIdx, w=flags
};
static_assert(sizeof(VulkanImpostorInstance) == 64, "VulkanImpostorInstance must be 64B");

struct VulkanRenderScratch;

struct alignas(16) VulkanGpuCullItem {
    float CenterRadius[4];
    uint32_t DrawTemplate[4];
};
static_assert(sizeof(VulkanGpuCullItem) == 32, "VulkanGpuCullItem must be 32 bytes std430");

struct alignas(16) VulkanHiZCullSSBO {
    Mat4 PrevViewProj;
    float FrustumPlanes[6][4];
    float CamForward_NearZ[4];
    float VpNorm[4];
    uint32_t Meta[4];
    float Flags[4];
    VulkanGpuCullItem Items[VULKAN_MAX_GPU_CULL_ITEMS];
};

struct VulkanHiZStats {
    bool Active = false;
    uint32_t TotalStaticItems = 0;
    uint32_t VisibleItems = 0;
    uint32_t OccludedOrCulledItems = 0;
    uint32_t MipCount = 0;
    uint32_t HiZWidth = 0;
    uint32_t HiZHeight = 0;
};

struct alignas(16) VulkanMeshletStatsGpu {
    uint32_t visibleCount = 0;
    uint32_t culledFrustum = 0;
    uint32_t culledCone = 0;
    uint32_t culledHiZ = 0;
};

struct alignas(16) VulkanAutoExposureGpu {
    float AdaptedLuminance = 0.18f;
    float AdaptedExposure = 1.0f;
    float TargetExposure = 1.0f;
    float Active = 0.0f;
};
static_assert(sizeof(VulkanAutoExposureGpu) == 16, "VulkanAutoExposureGpu must be 16 bytes");

struct VulkanMeshletCpuMeta {
    Vec3 BoundsCenter = {0.0f, 0.0f, 0.0f};
    float BoundsRadius = 0.0f;
    Vec3 ConeAxis = {0.0f, 1.0f, 0.0f};
    float ConeCutoff = 1.0f;
    uint32_t FirstIndex = 0;
    uint32_t IndexCount = 0;
};

struct alignas(16) VulkanClusterLightsSSBO {
    uint32_t ClusterMeta[4];   // x=activeLightCount, y=spotShadowSlot
    float ClusterVp[4];        // x=renderVpX, y=renderVpY, z=renderVpW, w=renderVpH
    float ClusterZParams[4];   // x=zNear, y=zFar, z=clusterX, w=clusterY
    VulkanPointLight Lights[VULKAN_MAX_CLUSTER_LIGHTS];
};
static_assert(sizeof(VulkanClusterLightsSSBO) == 48 + VULKAN_MAX_CLUSTER_LIGHTS * 64,
              "VulkanClusterLightsSSBO must match GLSL std430 layout");

struct alignas(16) VulkanSceneUBO {
    Mat4 View;
    Mat4 Proj;
    Mat4 ViewProj;
    Mat4 InvViewProj;
    Mat4 PrevViewProj;
    Mat4 CurrViewProjUnjittered;
    Mat4 LightViewProjCascades[3];
    Mat4 SpotLightViewProj;
    float CameraPos_Time[4];
    float SunDir_Intensity[4];
    float SunColor_Tod[4];
    float AmbientColor_Sky[4];
    float SkyZenith_FogDensity[4];
    float SkyHorizon_FogFalloff[4];
    float FogColor_BaseHeight[4];
    float PlayerPos_Lumen[4];
    float ShadowParams[4];          // x=bias, y=softness, z=wetness, w=lightCount
    float WaterShallow_Time[4];
    float WaterDeep_Extra[4];       // w=exposure
    float CascadeSplits_SpotIdx[4]; // x=5.5, y=16.0, z=45.0, w=spotLightIdx (-1 if none)
    float Jitter_Dof_Sss[4];        // xy=taaJitterNDC, z=sssStrength, w=iblIntensity
    float TerrainLayerTints[4][4];  // rgb=tint, w=tiling
    float LightProbeMin_Intensity[4]; // xyz=boundsMin, w=intensity (0=off)
    float LightProbeMax_Pad[4];       // xyz=boundsMax, w=reserved
    VulkanPointLight Lights[8];
};
static_assert(sizeof(VulkanSceneUBO) == 1456, "VulkanSceneUBO must match GLSL std140 layout");

static constexpr uint32_t MAX_POINT_SHADOW_LIGHTS = 4;
static constexpr uint32_t POINT_SHADOW_TILE_SIZE  = 512;
static constexpr uint32_t POINT_SHADOW_ATLAS_W    = POINT_SHADOW_TILE_SIZE * 6;
static constexpr uint32_t POINT_SHADOW_ATLAS_H    = POINT_SHADOW_TILE_SIZE * MAX_POINT_SHADOW_LIGHTS;
static constexpr uint32_t LOCAL_PROBE_ENV_SIZE    = 128;

struct alignas(16) VulkanPointShadowUBO {
    Mat4 FaceVP[24];                 // 4 shadow-casting point lights * 6 cubemap faces
    float LightPosFar[4][4];         // xyz=world pos, w=far radius (<=0 disabled)
    float SpotNearFar_AtlasInfo[4];  // x=spotNear, y=spotFar, z=activePointShadowCount, w=tileGuardTan
    float LocalProbePos_Blend[4];    // xyz=local reflection probe pos, w=blendWeight (0..1)
    float LocalProbeBoxMin_Pad[4];   // xyz=parallax AABB min, w=reserved
    float LocalProbeBoxMax_Pad[4];   // xyz=parallax AABB max, w=reserved
};
static_assert(sizeof(VulkanPointShadowUBO) == 1664, "VulkanPointShadowUBO must match GLSL std140 layout");

struct alignas(16) VulkanObjectPush {
    Mat4 Model;
    float BaseColor_Emissive[4];
    float PbrParams[4];
    float Flags[4];
    float ExtraVec[4]; // x=TriplanarScale, y=ObjExtraIndex, z=MaterialIndex, w=ShadowCascadeIdx
};
static_assert(sizeof(VulkanObjectPush) == 128, "VulkanObjectPush must fit 128B Vulkan minimum");

static constexpr uint32_t MAX_MATERIALS_PER_FRAME = 4096;
struct alignas(16) VulkanMaterialGpu {
    float AdvancedMat[4]         = {0.0f, 0.1f, 0.0f, 0.0f};   // x=ClearCoat, y=ClearCoatRoughness, z=Anisotropy, w=SSSStrength
    float ShadeColor_Shift[4]    = {0.75f, 0.75f, 0.85f, 0.0f}; // rgb=shadeColorFactor(linear), w=shadingShiftFactor
    float Toony_Gi_RimMix_Pow[4] = {0.9f, 0.9f, 1.0f, 5.0f};    // x=toony, y=giEq, z=rimLightingMix, w=rimFresnelPow
    float RimColor_Lift[4]       = {0.0f, 0.0f, 0.0f, 0.0f};    // rgb=parametricRimColor(linear), w=rimLift
    float Matcap_AlphaScale[4]   = {0.0f, 0.0f, 0.0f, 1.0f};    // rgb=matcapFactor(linear), w=baseColorAlpha
    float OutlineCol_Width[4]    = {0.0f, 0.0f, 0.0f, 0.0f};    // rgb=outlineColor(linear), w=outlineWidth
    float OutlineMix_Flags[4]    = {1.0f, 0.0f, 0.0f, 0.0f};    // x=outlineLightingMix, y=outlineWidthMode(0/1/2), z=animeFlagsBits, w=outlineZPush
    float HeadFwd_Pad[4]         = {0.0f, 0.0f, 0.0f, 0.0f};    // xyz=headForwardWorld (0,0,0 = disabled), w=reserved
    uint32_t BindlessTex0[4]     = {0u, 1u, 2u, 0u};            // x=albedoSlot, y=normalSlot, z=armSlot, w=shadeSlot
    uint32_t BindlessTex1[4]     = {3u, 0u, 1u, 0u};            // x=matcapSlot, y=impostorAlbedoSlot, z=impostorNormalSlot, w=flags
};
static_assert(sizeof(VulkanMaterialGpu) == 160, "VulkanMaterialGpu must be 160B std430");

struct VulkanGpuMesh {
    VkBuffer VertexBuffer = VK_NULL_HANDLE;
    VkDeviceMemory VertexMemory = VK_NULL_HANDLE;
    void* VertexVmaAlloc = nullptr;
    VkBuffer IndexBuffer = VK_NULL_HANDLE;
    VkDeviceMemory IndexMemory = VK_NULL_HANDLE;
    void* IndexVmaAlloc = nullptr;
    uint32_t IndexCount = 0;
    uint32_t VertexCount = 0;
    std::array<VkBuffer, 4> LodIndexBuffers{};
    std::array<VkDeviceMemory, 4> LodIndexMemories{};
    std::array<void*, 4> LodIndexVmaAllocs{};
    std::array<uint32_t, 4> LodIndexCounts{};
    uint32_t MaxLodLevel = 0;
    Vec3 BoundsMin = { -0.5f, -0.5f, -0.5f };
    Vec3 BoundsMax = {  0.5f,  0.5f,  0.5f };
    float BoundingRadius = 1.0f;
    bool IsSkinned = false;
    bool HasAlphaCutout = false;
    uint8_t AlphaMode = 0; // 0=Opaque, 1=Mask, 2=Blend
    float AlphaCutoff = 0.5f;
    int RenderQueueOffset = 0;
    bool DoubleSided = false;
    uint32_t MorphVersion = 0; // Submesh::MorphVersion the vertex buffer was built from
    VkImageView AlbedoView = VK_NULL_HANDLE;
    VkImageView NormalView = VK_NULL_HANDLE;
    VkImageView ArmView = VK_NULL_HANDLE;
    VkImageView EmissiveView = VK_NULL_HANDLE;
    VkImageView ShadeView = VK_NULL_HANDLE;
    VkImageView MatcapView = VK_NULL_HANDLE;

    // GPU Meshlets (Phase 6C)
    VkBuffer MeshletIndexBuffer = VK_NULL_HANDLE;
    VkDeviceMemory MeshletIndexMemory = VK_NULL_HANDLE;
    void* MeshletIndexVmaAlloc = nullptr;
    uint32_t MeshletIndexCount = 0;
    uint32_t MeshletClusterCount = 0;
    uint32_t MeshletClusterOffset = 0;
    std::vector<VulkanMeshletCpuMeta> Meshlets;
};

struct VulkanModelCacheEntry {
    std::vector<VulkanGpuMesh> Submeshes;
    Vec3 CombinedBoundsCenter = { 0.0f, 0.0f, 0.0f };
    float CombinedBoundingRadius = 1.0f;
    bool HasImpostorEligibleSubmeshes = false;
};

struct VulkanHitSpark {
    Vec3 Position;
    Vec3 Velocity;
    Vec4 Color;
    float Life = 0.0f;
    float MaxLife = 0.3f;
    float Size = 0.14f;
};

struct VulkanMaterialKey {
    uintptr_t Albedo = 0;
    uintptr_t Normal = 0;
    uintptr_t Arm = 0;
    uintptr_t Shade = 0;
    uintptr_t Matcap = 0;
    bool operator==(const VulkanMaterialKey& o) const noexcept {
        return Albedo == o.Albedo && Normal == o.Normal && Arm == o.Arm &&
               Shade == o.Shade && Matcap == o.Matcap;
    }
};

struct VulkanMaterialKeyHash {
    size_t operator()(const VulkanMaterialKey& k) const noexcept {
        size_t h1 = std::hash<uintptr_t>{}(k.Albedo);
        size_t h2 = std::hash<uintptr_t>{}(k.Normal);
        size_t h3 = std::hash<uintptr_t>{}(k.Arm);
        size_t h4 = std::hash<uintptr_t>{}(k.Shade);
        size_t h5 = std::hash<uintptr_t>{}(k.Matcap);
        return h1 ^ (h2 * 0x9e3779b97f4a7c15ull) ^ (h3 * 0xbf58476d1ce4e5b9ull) ^
               (h4 * 0x94d049bb133111ebull) ^ (h5 * 0x517cc1b727220a95ull);
    }
};

class VulkanDevice final : public RHIDevice {
public:
    VulkanDevice();
    ~VulkanDevice() override;

    bool Initialize(void* windowHandle, uint32_t width, uint32_t height) override;
    void Shutdown() override;

    void BeginFrame() override;
    void EndFrame() override;
    void Resize(uint32_t width, uint32_t height) override;
    void SetViewport(float x, float y, float w, float h) override;
    void RenderScene(const void* scene, const void* camera, float deltaTime) override;
    void RenderUI() override;
    bool InitImGuiBackend() override;
    [[nodiscard]] bool IsImGuiBackendInitialized() const noexcept override { return m_ImGuiBackendInitialized; }

    void SetTerrain(void* terrain) override { m_TerrainPtr = terrain; }
    void SetRenderer(void* renderer) override { m_RendererPtr = renderer; }
    void SetFoliage(void* foliage) noexcept { m_FoliagePtr = foliage; }
    void SetWater(void* water) noexcept { m_WaterPtr = water; }
    void SetPostProcessOverride(const void* settingsPtr) noexcept { m_PostSettingsOverride = settingsPtr; }
    void SetVSync(bool enabled) override;

    uintptr_t CreateUITexture(int width, int height, const uint8_t* rgbaPixels, bool sRGB = false) override;
    uintptr_t CreateCompressedTexture(RHICompressedFormat fmt, const RHICompressedMip* mips, uint32_t mipCount) override;
    void SpawnHitSparks(const Vec3& pos, const Vec3& normal, const Vec4& color = Vec4(0.2f, 0.85f, 1.0f, 1.0f), int count = 25) override;

    // Atmosphere & Volumetric Fog
    void SetTimeOfDay(float tod) override { m_TimeOfDay = tod; }
    [[nodiscard]] float GetTimeOfDay() const noexcept override { return m_TimeOfDay; }
    void SetFogDensity(float density) override { m_FogDensity = density; }
    [[nodiscard]] float GetFogDensity() const noexcept override { return m_FogDensity; }
    void SetSunIntensityMultiplier(float mult) override { m_SunIntensityMultiplier = mult; }
    [[nodiscard]] float GetSunIntensityMultiplier() const noexcept override { return m_SunIntensityMultiplier; }
    void SetFogColor(const Vec3& color) override { m_FogColor = color; }
    [[nodiscard]] Vec3 GetFogColor() const noexcept override { return m_FogColor; }

    // Viewport Screenshot Readback (Phase 1: Vulkan Staging Buffer Copy)
    void RequestNextFrameCapture() override { m_CaptureRequested = true; }
    bool CaptureViewportRGBA(int x, int y, int width, int height,
                             std::vector<uint8_t>& outRGBA, bool flipY = false) override;

    [[nodiscard]] GraphicsAPI GetAPI() const noexcept override { return GraphicsAPI::Vulkan; }
    [[nodiscard]] const RHIDeviceCaps& GetCaps() const noexcept override { return m_Caps; }
    [[nodiscard]] bool IsInitialized() const noexcept override { return m_Initialized; }

    // Vulkan-specific accessors
    [[nodiscard]] VkInstance GetVkInstance() const noexcept { return m_Instance; }
    [[nodiscard]] VkDevice GetVkDevice() const noexcept { return m_Device; }
    [[nodiscard]] VkPhysicalDevice GetVkPhysicalDevice() const noexcept { return m_PhysicalDevice; }
    [[nodiscard]] VkQueue GetGraphicsQueue() const noexcept { return m_GraphicsQueue; }
    [[nodiscard]] VulkanHiZStats GetLastHiZStats() const noexcept { return m_LastHiZStats; }
    [[nodiscard]] bool HasHiZPipeline() const noexcept {
        return m_HiZGenPipeline != VK_NULL_HANDLE && m_HiZCullPipeline != VK_NULL_HANDLE && m_HiZMipCount > 0;
    }
    [[nodiscard]] bool HasGpuParticles() const noexcept {
        return m_GpuParticleBuffer != VK_NULL_HANDLE && m_ParticleSimPipeline != VK_NULL_HANDLE;
    }
    [[nodiscard]] bool HasVolumetricFog() const noexcept {
        return m_VolumetricAccumImg != VK_NULL_HANDLE && m_VolumetricAccumPipeline != VK_NULL_HANDLE;
    }
    [[nodiscard]] bool HasGTAO() const noexcept {
        return m_GtaoPipeline != VK_NULL_HANDLE;
    }
    [[nodiscard]] bool DidLastFrameUseComputeGTAO() const noexcept {
        return m_LastFrameUsedComputeGTAO;
    }
    [[nodiscard]] bool DidLastFrameRunVolumetricFog() const noexcept {
        return m_LastFrameRanVolumetricFog;
    }
    [[nodiscard]] bool HasMeshletCulling() const noexcept {
        return m_MeshletCullPipeline != VK_NULL_HANDLE && !m_MeshletInputBuffers.empty();
    }
    [[nodiscard]] bool HasPointShadowAtlas() const noexcept {
        return m_PointShadowAtlasImage != VK_NULL_HANDLE && m_PointShadowAtlasFramebuffer != VK_NULL_HANDLE;
    }
    [[nodiscard]] uint32_t GetLastPointShadowLightCount() const noexcept {
        return m_LastPointShadowLightCount;
    }
    [[nodiscard]] bool HasLocalReflectionProbe() const noexcept {
        return m_LocalProbeEnvImage != VK_NULL_HANDLE && m_LocalProbeFullCubeView != VK_NULL_HANDLE &&
               m_ProbeStaticPipeline != VK_NULL_HANDLE && m_ProbeSkyboxPipeline != VK_NULL_HANDLE;
    }
    [[nodiscard]] uint32_t GetLocalReflectionProbeCaptureCount() const noexcept {
        return m_LocalProbeCaptureCount;
    }
    [[nodiscard]] bool HasGaussianSplatPipeline() const noexcept {
        return m_GaussianSplatPipeline != VK_NULL_HANDLE && !m_GaussianVBBuffers.empty();
    }
    [[nodiscard]] size_t GetLastGaussianSplatCount() const noexcept {
        return m_LastGaussianSplatCount;
    }
    [[nodiscard]] VkDeviceSize GetGaussianBufferCapacity(size_t frameIdx = 0) const noexcept {
        return (frameIdx < m_GaussianVBCapacity.size()) ? m_GaussianVBCapacity[frameIdx] : 0;
    }
    [[nodiscard]] bool SupportsMultiDrawIndirect() const noexcept {
        return m_SupportsMultiDrawIndirect;
    }
    [[nodiscard]] VulkanMeshletStatsGpu GetLastMeshletStats() const noexcept {
        return m_LastMeshletStats;
    }
    [[nodiscard]] bool HasLightProbeVolume() const noexcept {
        return m_LightProbeImg != VK_NULL_HANDLE && m_LightProbeView != VK_NULL_HANDLE;
    }
    [[nodiscard]] uint32_t GetUploadedLightProbeBakeCount() const noexcept {
        return m_UploadedLightProbeBakeCount;
    }
    [[nodiscard]] bool HasSSGI() const noexcept {
        return m_SsgiPipeline != VK_NULL_HANDLE && m_SsgiDenoisePipeline != VK_NULL_HANDLE && m_SsgiRaw.view != VK_NULL_HANDLE;
    }
    [[nodiscard]] bool DidLastFrameRunSSGI() const noexcept {
        return m_LastFrameRanSSGI;
    }
    [[nodiscard]] bool HasAutoExposure() const noexcept {
        return m_LumHistogramPipeline != VK_NULL_HANDLE && m_LumAdaptPipeline != VK_NULL_HANDLE && m_AutoExposureBuffer != VK_NULL_HANDLE;
    }
    [[nodiscard]] bool DidLastFrameRunAutoExposure() const noexcept {
        return m_LastFrameRanAutoExposure;
    }
    [[nodiscard]] VulkanAutoExposureGpu GetLastAutoExposure() const noexcept {
        return m_LastAutoExposure;
    }
    [[nodiscard]] bool SupportsSamplerAnisotropy() const noexcept { return m_SamplerAnisotropySupported; }
    [[nodiscard]] float GetMaxSamplerAnisotropy() const noexcept { return m_MaxAnisotropy; }
    [[nodiscard]] uint32_t GetMaxPushConstantsSize() const noexcept { return m_MaxPushConstantsSize; }
    [[nodiscard]] bool HasAnimePipelines() const noexcept {
        return m_PbrStaticBlendPipeline != VK_NULL_HANDLE &&
               m_PbrSkinnedBlendPipeline != VK_NULL_HANDLE &&
               m_OutlineStaticPipeline != VK_NULL_HANDLE &&
               m_OutlineSkinnedPipeline != VK_NULL_HANDLE;
    }

    // Lumix-Grade Boost Phases 1-3 Accessors & Controls
    [[nodiscard]] bool SupportsDrawIndirectFirstInstance() const noexcept {
        return m_SupportsDrawIndirectFirstInstance && !m_ForceDisableDrawIndirectFirstInstance;
    }
    [[nodiscard]] bool SupportsBindlessTextures() const noexcept {
        return m_SupportsBindless && !m_ForceDisableBindless && m_BindlessDescriptorSet != VK_NULL_HANDLE;
    }
    void SetForceDisableBindless(bool disable) noexcept { m_ForceDisableBindless = disable; }
    void SetForceDisableDrawIndirectFirstInstance(bool disable) noexcept { m_ForceDisableDrawIndirectFirstInstance = disable; }
    [[nodiscard]] uint32_t GetBindlessTextureCount() const noexcept {
        return static_cast<uint32_t>(m_BindlessViewToSlot.size());
    }
    [[nodiscard]] uint32_t GetBindlessCapacity() const noexcept { return m_BindlessCapacity; }

    [[nodiscard]] bool HasDepthPrePass() const noexcept {
        return m_DepthPrePassRenderPass != VK_NULL_HANDLE &&
               m_DepthPrePassStaticPipeline != VK_NULL_HANDLE &&
               m_DepthPrePassInstancedOpaquePipeline != VK_NULL_HANDLE;
    }
    [[nodiscard]] uint32_t GetLastDepthPrePassDrawCount() const noexcept { return m_LastDepthPrePassDrawCount; }
    [[nodiscard]] uint32_t GetLastAutoInstancedBatchCount() const noexcept { return m_LastAutoInstancedBatchCount; }
    [[nodiscard]] uint32_t GetLastMainDrawCallCount() const noexcept { return m_LastMainDrawCallCount; }
    [[nodiscard]] uint32_t GetLastShadowDrawCallCount() const noexcept { return m_LastShadowDrawCallCount; }
    [[nodiscard]] uint32_t GetLastLodCrossfadeCount() const noexcept { return m_LastLodCrossfadeCount; }
    [[nodiscard]] uint32_t GetLastParallelCulledCount() const noexcept { return m_LastParallelCulledCount; }

    void SetFarCascadeThrottleInterval(uint32_t frames) noexcept { m_FarCascadeThrottleInterval = std::max(1u, frames); }
    [[nodiscard]] uint32_t GetFarCascadeThrottleInterval() const noexcept { return m_FarCascadeThrottleInterval; }
    [[nodiscard]] uint32_t GetLastFrameRenderedCascadeMask() const noexcept { return m_LastFrameRenderedCascadeMask; }
    [[nodiscard]] uint32_t GetFarCascadeSkipCount() const noexcept { return m_FarCascadeSkipCount; }

    [[nodiscard]] uint32_t GetIblResolution() const noexcept { return IBL_ENV_SIZE; }
    [[nodiscard]] uint32_t GetIblMipCount() const noexcept { return IBL_MIP_COUNT; }
    [[nodiscard]] uint32_t GetVolumetricFroxelDepth() const noexcept { return VOLUMETRIC_FROXEL_Z; }

    [[nodiscard]] bool HasImpostorSystem() const noexcept {
        return m_ImpostorBakeRenderPass != VK_NULL_HANDLE &&
               m_ImpostorBakePipeline != VK_NULL_HANDLE &&
               m_ImpostorPipeline != VK_NULL_HANDLE;
    }
    bool BakeModelImpostor(const void* modelPtr);
    [[nodiscard]] bool HasImpostorForModel(const void* modelPtr) const noexcept {
        auto it = m_ImpostorCache.find(modelPtr);
        return it != m_ImpostorCache.end() && it->second.Valid;
    }
    [[nodiscard]] size_t GetBakedImpostorCount() const noexcept {
        size_t validCount = 0;
        for (const auto& [ptr, atlas] : m_ImpostorCache) {
            if (atlas.Valid) ++validCount;
        }
        return validCount;
    }
    [[nodiscard]] uint32_t GetLastImpostorDrawCount() const noexcept { return m_LastImpostorDrawCount; }
    void SetImpostorDistanceRatio(float ratio) noexcept { m_ImpostorDistanceRatio = std::max(4.0f, ratio); }
    [[nodiscard]] float GetImpostorDistanceRatio() const noexcept { return m_ImpostorDistanceRatio; }

    [[nodiscard]] size_t GetFrameScratchCapacity() const noexcept { return m_LastFrameScratchCapacity; }
    [[nodiscard]] uint32_t GetFrameScratchReallocCount() const noexcept { return m_FrameScratchReallocCount; }

    enum class BuiltInPrimitive { Cube, Sphere, Cylinder, Plane };
    static void BuildBuiltInPrimitive(BuiltInPrimitive prim,
                                      std::vector<VulkanVertex>& outVerts,
                                      std::vector<uint32_t>& outIndices);

private:
    bool CreateInstance();
    bool CreateSurface(void* windowHandle);
    bool PickPhysicalDevice();
    bool CreateLogicalDevice();
    bool CreateSwapChain(uint32_t width, uint32_t height);
    bool CreateRenderPass();
    bool CreateDepthResources();
    bool CreateFramebuffers();
    bool CreateCommandPoolAndBuffers();
    bool CreateSyncObjects();
    void CleanupSwapChain();
    void RecreateSwapChain();

    RHIDeviceCaps m_Caps;
    void* m_WindowHandle = nullptr;
    uint32_t m_Width = 1280;
    uint32_t m_Height = 720;
    bool m_Initialized = false;
    bool m_ImGuiBackendInitialized = false;
    bool m_VSync = true;
    bool m_SupportsMultiDrawIndirect = false;
    bool m_SupportsDrawIndirectFirstInstance = false;
    bool m_SupportsBindless = false;
    bool m_ForceDisableBindless = false;
    bool m_ForceDisableDrawIndirectFirstInstance = false;
    uint32_t m_BindlessCapacity = 0;
    bool m_SamplerAnisotropySupported = false;
    float m_MaxAnisotropy = 1.0f;
    uint32_t m_MaxPushConstantsSize = 128u;

    float m_TimeOfDay = 12.0f;
    float m_FogDensity = 0.45f;
    float m_SunIntensityMultiplier = 1.0f;
    Vec3 m_FogColor = Vec3(0.68f, 0.74f, 0.85f);
    void* m_TerrainPtr = nullptr;
    void* m_RendererPtr = nullptr;
    void* m_FoliagePtr = nullptr;
    void* m_WaterPtr = nullptr;
    const void* m_PostSettingsOverride = nullptr;

    float m_VpX = 0.0f;
    float m_VpY = 0.0f;
    float m_VpW = 1280.0f;
    float m_VpH = 720.0f;

    VkInstance m_Instance = VK_NULL_HANDLE;
    VkSurfaceKHR m_Surface = VK_NULL_HANDLE;
    VkPhysicalDevice m_PhysicalDevice = VK_NULL_HANDLE;
    VkDevice m_Device = VK_NULL_HANDLE;
    VulkanQueueFamilyIndices m_QueueIndices;
    VkQueue m_GraphicsQueue = VK_NULL_HANDLE;
    VkQueue m_PresentQueue = VK_NULL_HANDLE;

    VkSwapchainKHR m_SwapChain = VK_NULL_HANDLE;
    VkFormat m_SwapChainImageFormat = VK_FORMAT_B8G8R8A8_UNORM;
    VkExtent2D m_SwapChainExtent = {1280, 720};
    std::vector<VkImage> m_SwapChainImages;
    std::vector<VkImageView> m_SwapChainImageViews;
    std::vector<VkFramebuffer> m_SwapChainFramebuffers;

    VkRenderPass m_RenderPass = VK_NULL_HANDLE;
    VkDescriptorPool m_ImGuiDescriptorPool = VK_NULL_HANDLE;

    VkImage m_DepthImage = VK_NULL_HANDLE;
    VkDeviceMemory m_DepthImageMemory = VK_NULL_HANDLE;
    VkImageView m_DepthImageView = VK_NULL_HANDLE;
    VkFormat m_DepthFormat = VK_FORMAT_D32_SFLOAT;

    VkCommandPool m_CommandPool = VK_NULL_HANDLE;
    static constexpr size_t MAX_FRAMES_IN_FLIGHT = 2;
    std::vector<VkCommandBuffer> m_CommandBuffers;
    std::vector<VkSemaphore> m_ImageAvailableSemaphores;
    std::vector<VkSemaphore> m_RenderFinishedSemaphores;
    std::vector<VkFence> m_InFlightFences;

    size_t m_CurrentFrame = 0;
    uint32_t m_CurrentImageIndex = 0;
    uint32_t m_LastPresentedImageIndex = UINT32_MAX;
    uint32_t m_ActivePresentMode = 2u; // 0=IMMEDIATE, 1=MAILBOX, 2=FIFO
    float m_ProfWaitFenceMs = 0.0f;
    float m_ProfAcquireMs = 0.0f;
    float m_ProfRenderCpuMs = 0.0f;
    float m_ProfPresentMs = 0.0f;
    uint32_t m_ProfTotalStatic = 0u;
    uint32_t m_ProfVisibleMain = 0u;
    uint32_t m_ProfShadowDraws = 0u;
    uint32_t m_ProfMeshletClusters = 0u;
    uint32_t m_ProfFrameCounter = 0u;
    bool m_FrameInProgress = false;
    bool m_ResizePending = false;
    uint32_t m_PendingWidth = 0;
    uint32_t m_PendingHeight = 0;

    // Vulkan Viewport Screenshot Readback Staging Resources
    bool m_SwapChainSupportsTransferSrc = false;
    bool m_CaptureRequested = false;
    VkBuffer m_CaptureStagingBuffer = VK_NULL_HANDLE;
    VkDeviceMemory m_CaptureStagingMemory = VK_NULL_HANDLE;
    VkDeviceSize m_CaptureStagingCapacity = 0;
    std::vector<uint8_t> m_LastCaptureRGBA;
    uint32_t m_LastCaptureW = 0;
    uint32_t m_LastCaptureH = 0;
    bool EnsureCaptureStagingBuffer(VkDeviceSize requiredBytes);
    void DestroyCaptureStagingBuffer();
    void ConvertSwapchainPixelsToRGBA(const uint8_t* src, uint32_t w, uint32_t h, std::vector<uint8_t>& dst) const;

    struct VulkanUITexture {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkSampler sampler = VK_NULL_HANDLE;
        VkDescriptorSet descriptorSet = VK_NULL_HANDLE;
    };
    VkSampler m_DefaultUISampler = VK_NULL_HANDLE;
    std::vector<VulkanUITexture> m_UITextures;
    std::unordered_map<uintptr_t, VkImageView> m_DescriptorViewMap;

    // 3D PBR Rendering Infrastructure (VulkanPipelines.cpp & VulkanScenePasses.cpp)
    bool CreateShadowResources();
    bool CreateGraphicsResources();
    void DestroyGraphicsResources();
    void BeginMainRenderPass();

    // AAA Multi-Pass HDR + SSAO + SSR + Bloom + Volumetric Composite Resources
    struct alignas(16) VulkanPostUBO {
        Mat4 proj;
        Mat4 invProj;
        Mat4 view;
        Mat4 invView;
        Mat4 lightViewProj;
        Vec4 cameraPos_Time;
        Vec4 sunDir_Intensity;
        Vec4 sunColor_Tod;
        Vec4 sunScreen_On;
        Vec4 vpRect;
        Vec4 fbSize;
        Vec4 ssaoParams;
        Vec4 ssrParams;
        Vec4 bloomParams;
        Vec4 gradeParams;
        Vec4 volumetricParams;
        Vec4 fogColor_Ca;
        Vec4 dofParams;         // x=focusDist(0=off), y=focalRange, z=maxBlur, w=casSharpness
        Vec4 taaParams;         // x=enableTAA, y=taaBlendWeight, z=contactShadowStr, w=frameIdx
        Vec4 ssgiParams;        // x=ssgiIntensity(0=off), y=autoExposureEnable, z=minEV, w=maxEV
        Vec4 ssaoKernel[16];
    };
    static_assert(sizeof(VulkanPostUBO) == 816, "VulkanPostUBO must match GLSL std140 layout");

    struct alignas(16) VulkanPostPush {
        Vec4 texelAndMode;
        Vec4 extraParams;
    };

    struct VulkanPostImage {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkFramebuffer framebuffer = VK_NULL_HANDLE;
        uint32_t width = 0;
        uint32_t height = 0;
    };

    bool CreateIblResources();
    void DestroyIblResources();
    void RecordIblBakePass(VkCommandBuffer cmd, uint32_t frameIdx);
    bool CreatePostProcessRenderPasses();
    bool CreatePostProcessResources();
    void DestroyPostProcessResources();
    bool CreatePostImage(uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage,
                         VkImageAspectFlags aspect, VkRenderPass rpForFb, VulkanPostImage& outImg);
    void DestroyPostImage(VulkanPostImage& img);
    bool CreateNoiseTexture4x4();
    bool CreateHiZComputePipelines();
    void DestroyHiZComputePipelines();
    bool CreateHiZPyramidResources();
    void DestroyHiZPyramidResources();
    void RefreshHiZDescriptorSets();

    bool CreateBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties,
                      VkBuffer& outBuffer, VkDeviceMemory& outMemory, void** outVmaAlloc = nullptr,
                      bool mapPersistent = false, void** outMapped = nullptr);
    bool UploadStaticBuffer(const void* data, VkDeviceSize size, VkBufferUsageFlags usage,
                            VkBuffer& outBuffer, VkDeviceMemory& outMemory, void** outVmaAlloc = nullptr);
    void DestroyMesh(VulkanGpuMesh& mesh);
    void QueueDeferredBufferDestroy(VkBuffer& buf, VkDeviceMemory& mem, void*& vmaAlloc);
    void QueueDeferredMeshDestroy(VulkanGpuMesh& mesh);
    void TickDeferredDeletes(bool flushAll = false);
    bool CreateSolidTexture2D(uint8_t r, uint8_t g, uint8_t b, uint8_t a, bool sRGB,
                              VkImage& outImg, VkDeviceMemory& outMem, VkImageView& outView);
    VkShaderModule CreateShaderModule(const uint32_t* code, size_t sizeBytes);
    bool CreateBuiltInPrimitives();
    const VulkanModelCacheEntry* GetOrCreateModelSubmeshes(const void* modelPtr);
    void RefreshMorphSubmeshes(const void* modelPtr, VulkanModelCacheEntry& entry);
    VkImageView ResolveTextureView(void* texture2DPtr, const std::string& path, bool isSRGB, VkImageView fallback);
    VkDescriptorSet GetOrCreateMaterialSet(VkImageView albedo, VkImageView normal, VkImageView arm,
                                           VkImageView shade = VK_NULL_HANDLE, VkImageView matcap = VK_NULL_HANDLE);
    VkDescriptorSet GetOrCreateDecalMaterialSet(VkImageView albedo);
    void RefreshDecalMaterialSets();
    VkDescriptorSet GetOrCreateWaterMaterialSet(VkImageView albedo, VkImageView waveNormal);
    void RefreshWaterMaterialSets();
    VkDescriptorSet UpdateTerrainDescriptorSet(uint32_t frameIdx, const std::array<VkImageView, 8>& views);

    static constexpr uint32_t CSM_CASCADE_COUNT = 3;
    static constexpr uint32_t SHADOW_MAP_SIZE = 2048;
    static constexpr uint32_t SPOT_SHADOW_SIZE = 1024;
    static constexpr uint32_t IBL_ENV_SIZE = 128;
    static constexpr uint32_t IBL_MIP_COUNT = 6;
    static constexpr uint32_t MAX_SKIN_PALETTES_PER_FRAME = 64;
    static constexpr VkDeviceSize BONE_PALETTE_STRIDE = 256 * sizeof(Mat4); // 16384 bytes (multiple of 256)
    static constexpr uint32_t MAX_OBJECT_EXTRA = 4096;
    static constexpr uint32_t BLOOM_MIP_COUNT = 5;
    static constexpr uint32_t POST_SETS_PER_FRAME = 18;
    static constexpr uint32_t IMPOSTOR_GRID_SIZE = 8;
    static constexpr uint32_t IMPOSTOR_CELL_SIZE = 128;
    static constexpr uint32_t IMPOSTOR_ATLAS_SIZE = IMPOSTOR_GRID_SIZE * IMPOSTOR_CELL_SIZE; // 1024
    static constexpr uint32_t MAX_IMPOSTOR_INSTANCES_PER_FRAME = 16384;

    bool m_PipelinesInitialized = false;
    bool m_MainRenderPassActive = false;
    float m_ElapsedTime = 0.0f;

    // 3-Cascade CSM Array (2048x2048x3 D32_SFLOAT) + Spot Shadow Map (1024x1024 D32_SFLOAT)
    VkImage m_CsmImage = VK_NULL_HANDLE;
    VkDeviceMemory m_CsmMemory = VK_NULL_HANDLE;
    VkImageView m_CsmArrayView = VK_NULL_HANDLE;
    std::array<VkImageView, CSM_CASCADE_COUNT> m_CsmSliceViews{};
    std::array<VkFramebuffer, CSM_CASCADE_COUNT> m_CsmFramebuffers{};

    VkImage m_SpotShadowImage = VK_NULL_HANDLE;
    VkDeviceMemory m_SpotShadowMemory = VK_NULL_HANDLE;
    VkImageView m_SpotShadowView = VK_NULL_HANDLE;
    VkFramebuffer m_SpotShadowFramebuffer = VK_NULL_HANDLE;

    // 3072x2048 Point-Light Shadow Atlas (6 cubemap faces x 4 lights, 512x512/tile, D32_SFLOAT)
    VkImage m_PointShadowAtlasImage = VK_NULL_HANDLE;
    VkDeviceMemory m_PointShadowAtlasMemory = VK_NULL_HANDLE;
    VkImageView m_PointShadowAtlasView = VK_NULL_HANDLE;
    VkFramebuffer m_PointShadowAtlasFramebuffer = VK_NULL_HANDLE;
    std::vector<VkBuffer> m_PointShadowUBOBuffers;
    std::vector<VkDeviceMemory> m_PointShadowUBOMemory;
    std::vector<void*> m_PointShadowUBOMapped;
    uint32_t m_LastPointShadowLightCount = 0;
    std::array<uint32_t, MAX_POINT_SHADOW_LIGHTS> m_LastPointShadowEntityIDs{};

    VkRenderPass m_ShadowRenderPass = VK_NULL_HANDLE;
    VkSampler m_ShadowSampler = VK_NULL_HANDLE;
    VkSampler m_PbrSampler = VK_NULL_HANDLE;

    // Real-Time Sky IBL Cubemap (64x64x6, 5 mips, R16G16B16A16_SFLOAT) + Box-Projected Local Reflection Probe (128x128x6, 5 mips)
    VkImage m_IblEnvImage = VK_NULL_HANDLE;
    VkDeviceMemory m_IblEnvMemory = VK_NULL_HANDLE;
    VkImageView m_IblFullCubeView = VK_NULL_HANDLE;
    VkImageView m_IblBaseCubeView = VK_NULL_HANDLE;
    VkImageView m_IblFaceViews[IBL_MIP_COUNT][6]{};
    VkFramebuffer m_IblFaceFramebuffers[IBL_MIP_COUNT][6]{};
    VkImage m_LocalProbeEnvImage = VK_NULL_HANDLE;
    VkDeviceMemory m_LocalProbeEnvMemory = VK_NULL_HANDLE;
    VkImageView m_LocalProbeFullCubeView = VK_NULL_HANDLE;
    VkImageView m_LocalProbeBaseCubeView = VK_NULL_HANDLE;
    VkImageView m_LocalProbeFaceViews[IBL_MIP_COUNT][6]{};
    VkImage m_LocalProbeDepthImage = VK_NULL_HANDLE;
    VkDeviceMemory m_LocalProbeDepthMemory = VK_NULL_HANDLE;
    VkImageView m_LocalProbeDepthView = VK_NULL_HANDLE;
    VkRenderPass m_LocalProbeCaptureRenderPass = VK_NULL_HANDLE;
    VkFramebuffer m_LocalProbeCaptureFramebuffers[6]{};
    VkFramebuffer m_LocalProbePrefilterFramebuffers[IBL_MIP_COUNT][6]{};
    VkImage m_IblDummyCubeImage = VK_NULL_HANDLE;
    VkDeviceMemory m_IblDummyCubeMemory = VK_NULL_HANDLE;
    VkImageView m_IblDummyCubeView = VK_NULL_HANDLE;
    VkRenderPass m_IblRenderPass = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_IblSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_IblPipelineLayout = VK_NULL_HANDLE;
    VkDescriptorPool m_IblDescriptorPool = VK_NULL_HANDLE;
    std::vector<VkDescriptorSet> m_IblCaptureSets;
    std::vector<VkDescriptorSet> m_IblPrefilterSets;
    std::vector<VkDescriptorSet> m_LocalProbePrefilterSets;
    std::vector<std::array<VkBuffer, 6>> m_ProbeFaceUBOBuffers;
    std::vector<std::array<VkDeviceMemory, 6>> m_ProbeFaceUBOMemory;
    std::vector<std::array<void*, 6>> m_ProbeFaceUBOMapped;
    std::vector<std::array<VkDescriptorSet, 6>> m_ProbeCaptureGlobalSets;
    VkPipeline m_IblCapturePipeline = VK_NULL_HANDLE;
    VkPipeline m_IblPrefilterPipeline = VK_NULL_HANDLE;
    VkPipeline m_ProbeSkyboxPipeline = VK_NULL_HANDLE;
    VkPipeline m_ProbeStaticPipeline = VK_NULL_HANDLE;
    VkPipeline m_ProbeTerrainPipeline = VK_NULL_HANDLE;
    float m_LastIblTod = -999.0f;
    float m_LastIblWetness = -1.0f;
    bool m_IblDirty = true;
    Vec3 m_LastLocalProbePos = { 0.0f, 0.0f, 0.0f };
    Vec3 m_LocalProbeBoxMin = { -16.0f, -2.0f, -16.0f };
    Vec3 m_LocalProbeBoxMax = {  16.0f, 12.0f,  16.0f };
    float m_LastLocalProbeTod = -999.0f;
    float m_LastLocalProbeWetness = -1.0f;
    const void* m_LastLocalProbeScenePtr = nullptr;
    size_t m_LastLocalProbeItemCount = 0;
    bool m_LocalProbeValid = false;
    uint32_t m_LocalProbeCaptureCount = 0;

    VkRenderPass m_DepthPrePassRenderPass = VK_NULL_HANDLE;
    VkFramebuffer m_DepthPrePassFramebuffer = VK_NULL_HANDLE;
    VkRenderPass m_HdrRenderPass = VK_NULL_HANDLE;
    VkRenderPass m_WaterRenderPass = VK_NULL_HANDLE;
    VkRenderPass m_PostColorRenderPass = VK_NULL_HANDLE;
    VkRenderPass m_BloomAddRenderPass = VK_NULL_HANDLE;
    VkFramebuffer m_HdrFramebuffer = VK_NULL_HANDLE;
    VkFramebuffer m_WaterFramebuffer = VK_NULL_HANDLE;
    VkFramebuffer m_HdrDecalFramebuffer = VK_NULL_HANDLE;
    VulkanPostImage m_HdrColor;
    VulkanPostImage m_HdrNormal;
    VulkanPostImage m_HdrVelocity;
    VulkanPostImage m_HdrDepth;
    VulkanPostImage m_TaaHistory[2];
    VulkanPostImage m_SsaoRaw;
    VulkanPostImage m_SsaoBlur;
    VulkanPostImage m_SsrRaw;
    VulkanPostImage m_SsrHistory[2];
    VulkanPostImage m_SsgiRaw;
    VulkanPostImage m_SsgiHistory[2];
    VulkanPostImage m_BloomMips[BLOOM_MIP_COUNT];
    VkFramebuffer m_BloomUpFramebuffers[BLOOM_MIP_COUNT] = {};
    VulkanPostImage m_NoiseTex4x4;

    bool m_TaaHistoryValid = false;
    bool m_SsrHistoryValid = false;
    bool m_SsgiHistoryValid = false;
    uint32_t m_TaaFrameIndex = 0;
    Mat4 m_PrevViewProj = Mat4::Identity();
    Mat4 m_PrevUnjitteredViewProj = Mat4::Identity();
    bool m_HasPrevCamera = false;

    VkSampler m_PostLinearSampler = VK_NULL_HANDLE;
    VkSampler m_PostNearestSampler = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_PostSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_PostPipelineLayout = VK_NULL_HANDLE;
    VkDescriptorPool m_PostDescriptorPool = VK_NULL_HANDLE;
    std::vector<VkDescriptorSet> m_PostDescriptorSets;
    std::vector<VkBuffer> m_PostUBOBuffers;
    std::vector<VkDeviceMemory> m_PostUBOMemory;
    std::vector<void*> m_PostUBOMapped;

    VkPipeline m_SsaoPipeline = VK_NULL_HANDLE;
    VkPipeline m_SsaoBlurPipeline = VK_NULL_HANDLE;
    VkPipeline m_SsrPipeline = VK_NULL_HANDLE;
    VkPipeline m_SsrBlurPipeline = VK_NULL_HANDLE;
    VkPipeline m_TaaResolvePipeline = VK_NULL_HANDLE;
    VkPipeline m_BloomDownPipeline = VK_NULL_HANDLE;
    VkPipeline m_BloomUpPipeline = VK_NULL_HANDLE;
    VkPipeline m_AaaCompositePipeline = VK_NULL_HANDLE;

    VkImage m_DefaultWhiteImg = VK_NULL_HANDLE;
    VkDeviceMemory m_DefaultWhiteMem = VK_NULL_HANDLE;
    VkImageView m_DefaultWhiteView = VK_NULL_HANDLE;
    VkImage m_DefaultNormalImg = VK_NULL_HANDLE;
    VkDeviceMemory m_DefaultNormalMem = VK_NULL_HANDLE;
    VkImageView m_DefaultNormalView = VK_NULL_HANDLE;
    VkImage m_DefaultArmImg = VK_NULL_HANDLE;
    VkDeviceMemory m_DefaultArmMem = VK_NULL_HANDLE;
    VkImageView m_DefaultArmView = VK_NULL_HANDLE;
    VkImage m_DefaultBlackImg = VK_NULL_HANDLE;
    VkDeviceMemory m_DefaultBlackMem = VK_NULL_HANDLE;
    VkImageView m_DefaultBlackView = VK_NULL_HANDLE;

    VkDescriptorSetLayout m_GlobalSetLayout = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_MaterialSetLayout = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_TerrainSetLayout = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_BindlessSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_GraphicsPipelineLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_GraphicsBindlessPipelineLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_TerrainPipelineLayout = VK_NULL_HANDLE;
    VkDescriptorPool m_SceneDescriptorPool = VK_NULL_HANDLE;

    // Phase 3.1: Vulkan Bindless Descriptor Indexing Texture Heap (Set 2, binding 0)
    VkDescriptorPool m_BindlessDescriptorPool = VK_NULL_HANDLE;
    VkDescriptorSet m_BindlessDescriptorSet = VK_NULL_HANDLE;
    std::unordered_map<VkImageView, uint32_t> m_BindlessViewToSlot;
    std::vector<uint32_t> m_FreeBindlessSlots;
    uint32_t m_NextBindlessSlot = 0;
    bool CreateBindlessResources();
    void DestroyBindlessResources();
    uint32_t RegisterBindlessTexture(VkImageView view, VkSampler sampler = VK_NULL_HANDLE, uint32_t fallbackSlot = 0u);
    void UnregisterBindlessTexture(VkImageView view);

    std::vector<VkBuffer> m_SceneUBOBuffers;
    std::vector<VkDeviceMemory> m_SceneUBOMemory;
    std::vector<void*> m_SceneUBOMapped;

    std::vector<VkBuffer> m_BoneSSBOBuffers;
    std::vector<VkDeviceMemory> m_BoneSSBOMemory;
    std::vector<void*> m_BoneSSBOMapped;

    std::vector<VkBuffer> m_PrevBoneSSBOBuffers;
    std::vector<VkDeviceMemory> m_PrevBoneSSBOMemory;
    std::vector<void*> m_PrevBoneSSBOMapped;

    std::vector<VkBuffer> m_ObjExtraSSBOBuffers;
    std::vector<VkDeviceMemory> m_ObjExtraSSBOMemory;
    std::vector<void*> m_ObjExtraSSBOMapped;

    std::vector<VkBuffer> m_MaterialSSBOBuffers;
    std::vector<VkDeviceMemory> m_MaterialSSBOMemory;
    std::vector<void*> m_MaterialSSBOMapped;

    // Phase 1.2: Per-Frame GPU Auto-Instancing & Indirect Draw Buffers
    std::vector<VkBuffer> m_InstanceDataBuffers;
    std::vector<VkDeviceMemory> m_InstanceDataMemories;
    std::vector<void*> m_InstanceDataMapped;

    std::vector<VkBuffer> m_VisibleInstanceIdsBuffers;
    std::vector<VkDeviceMemory> m_VisibleInstanceIdsMemories;
    std::vector<void*> m_VisibleInstanceIdsMapped;

    std::vector<VkBuffer> m_IndirectInitBuffers;
    std::vector<VkDeviceMemory> m_IndirectInitMemories;
    std::vector<void*> m_IndirectInitMapped;

    std::vector<VkBuffer> m_ClusterLightSSBOBuffers;
    std::vector<VkDeviceMemory> m_ClusterLightSSBOMemory;
    std::vector<void*> m_ClusterLightSSBOMapped;

    std::vector<VkBuffer> m_ClusterGridSSBOBuffers;
    std::vector<VkDeviceMemory> m_ClusterGridSSBOMemory;
    std::vector<void*> m_ClusterGridVmaAllocs;

    VkPipelineLayout m_ClusterPipelineLayout = VK_NULL_HANDLE;
    VkPipeline m_ClusterCullPipeline = VK_NULL_HANDLE;

    // GPU Hi-Z Depth Pyramid + Compute Frustum/Occlusion Culling + Indirect Draw (Phase 5C)
    static constexpr uint32_t MAX_HIZ_MIPS = 12;
    VkImage m_HiZImage = VK_NULL_HANDLE;
    VkDeviceMemory m_HiZMemory = VK_NULL_HANDLE;
    VkImageView m_HiZFullView = VK_NULL_HANDLE;
    std::vector<VkImageView> m_HiZMipViews;
    VkSampler m_HiZSampler = VK_NULL_HANDLE;
    uint32_t m_HiZWidth = 0;
    uint32_t m_HiZHeight = 0;
    uint32_t m_HiZMipCount = 0;
    bool m_HiZValid = false;
    float m_PrevHiZVpRect[4] = {0.0f, 0.0f, 0.0f, 0.0f};

    VkDescriptorPool m_HiZDescriptorPool = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_HiZGenSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_HiZGenPipelineLayout = VK_NULL_HANDLE;
    VkPipeline m_HiZGenPipeline = VK_NULL_HANDLE;
    std::vector<VkDescriptorSet> m_HiZGenSets;

    VkDescriptorSetLayout m_HiZCullSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_HiZCullPipelineLayout = VK_NULL_HANDLE;
    VkPipeline m_HiZCullPipeline = VK_NULL_HANDLE;
    std::vector<VkDescriptorSet> m_HiZCullSets;

    std::vector<VkBuffer> m_HiZCullInputBuffers;
    std::vector<VkDeviceMemory> m_HiZCullInputMemories;
    std::vector<void*> m_HiZCullInputMapped;
    std::vector<VkBuffer> m_IndirectCmdBuffers;
    std::vector<VkDeviceMemory> m_IndirectCmdMemories;
    std::vector<VkBuffer> m_HiZStatsBuffers;
    std::vector<VkDeviceMemory> m_HiZStatsMemories;
    std::vector<void*> m_HiZStatsMapped;
    std::vector<uint32_t> m_HiZSubmittedItemCounts;
    VulkanHiZStats m_LastHiZStats{};

    uint32_t m_HdrRenderWidth = 0;
    uint32_t m_HdrRenderHeight = 0;
    float m_FsrRenderScale = 1.0f;

    std::vector<VkDescriptorSet> m_GlobalDescriptorSets;
    std::vector<VkDescriptorSet> m_TerrainDescriptorSets;
    std::vector<std::array<VkImageView, 8>> m_LastTerrainViews;

    std::unordered_map<uint64_t, Mat4> m_PrevModelMap;
    std::unordered_map<uint64_t, std::vector<Mat4>> m_PrevBoneMap;

    std::vector<VkBuffer> m_BillboardVBBuffers;
    std::vector<VkDeviceMemory> m_BillboardVBMemory;
    std::vector<void*> m_BillboardVBMapped;
    std::vector<VkDeviceSize> m_BillboardVBCapacity;

    // Native 3DGS EWA Conic Per-Frame Dynamically Growing Instance Buffers
    std::vector<VkBuffer> m_GaussianVBBuffers;
    std::vector<VkDeviceMemory> m_GaussianVBMemory;
    std::vector<void*> m_GaussianVBVmaAllocs;
    std::vector<void*> m_GaussianVBMapped;
    std::vector<VkDeviceSize> m_GaussianVBCapacity;
    size_t m_LastGaussianSplatCount = 0;
    bool EnsureGaussianBufferCapacity(size_t frameIdx, VkDeviceSize requiredBytes);

    VkPipeline m_ShadowStaticPipeline = VK_NULL_HANDLE;
    VkPipeline m_ShadowSkinnedPipeline = VK_NULL_HANDLE;
    VkPipeline m_ShadowInstancedOpaquePipeline = VK_NULL_HANDLE;
    VkPipeline m_ShadowInstancedMaskedPipeline = VK_NULL_HANDLE;
    VkPipeline m_ShadowInstancedBindlessMaskedPipeline = VK_NULL_HANDLE;

    // Phase 1.3: Strict Depth Pre-Pass Pipelines
    VkPipeline m_DepthPrePassStaticPipeline = VK_NULL_HANDLE;
    VkPipeline m_DepthPrePassStaticMaskedPipeline = VK_NULL_HANDLE;
    VkPipeline m_DepthPrePassSkinnedPipeline = VK_NULL_HANDLE;
    VkPipeline m_DepthPrePassInstancedOpaquePipeline = VK_NULL_HANDLE;
    VkPipeline m_DepthPrePassInstancedMaskedPipeline = VK_NULL_HANDLE;
    VkPipeline m_DepthPrePassInstancedBindlessMaskedPipeline = VK_NULL_HANDLE;
    VkPipeline m_DepthPrePassTerrainPipeline = VK_NULL_HANDLE;

    VkPipeline m_SkyboxPipeline = VK_NULL_HANDLE;
    VkPipeline m_PbrStaticPipeline = VK_NULL_HANDLE;
    VkPipeline m_PbrStaticOpaquePipeline = VK_NULL_HANDLE;
    VkPipeline m_PbrInstancedOpaquePipeline = VK_NULL_HANDLE;
    VkPipeline m_PbrInstancedMaskedPipeline = VK_NULL_HANDLE;
    VkPipeline m_PbrInstancedBindlessOpaquePipeline = VK_NULL_HANDLE;
    VkPipeline m_PbrInstancedBindlessMaskedPipeline = VK_NULL_HANDLE;
    VkPipeline m_PbrSkinnedPipeline = VK_NULL_HANDLE;
    VkPipeline m_PbrStaticBlendPipeline = VK_NULL_HANDLE;
    VkPipeline m_PbrSkinnedBlendPipeline = VK_NULL_HANDLE;
    VkPipeline m_OutlineStaticPipeline = VK_NULL_HANDLE;
    VkPipeline m_OutlineSkinnedPipeline = VK_NULL_HANDLE;
    VkPipeline m_TerrainPipeline = VK_NULL_HANDLE;
    VkPipeline m_FoliagePipeline = VK_NULL_HANDLE;
    VkPipeline m_WaterPipeline = VK_NULL_HANDLE;
    VkPipeline m_DecalPipeline = VK_NULL_HANDLE;
    VkPipeline m_BillboardAlphaPipeline = VK_NULL_HANDLE;
    VkPipeline m_BillboardAdditivePipeline = VK_NULL_HANDLE;
    VkPipeline m_GaussianSplatPipeline = VK_NULL_HANDLE;

    // GPU Compute Particles (Phase 6A: 65,536 particles, curl-noise simulation & indirect draw)
    static constexpr uint32_t VULKAN_MAX_GPU_PARTICLES = 65536;
    struct alignas(16) VulkanGpuParticle {
        Vec4 posLife;
        Vec4 velMaxLife;
        Vec4 color;
        Vec4 params;
    };
    struct alignas(16) VulkanParticleIndirectCmd {
        uint32_t vertexCount = 6;
        uint32_t instanceCount = 0;
        uint32_t firstVertex = 0;
        uint32_t firstInstance = 0;
        uint32_t aliveCount = 0;
        uint32_t emitCursor = 0;
        uint32_t pad0 = 0;
        uint32_t pad1 = 0;
    };
    struct alignas(16) VulkanParticleEmitPush {
        Vec4 spawnPosRadius;
        Vec4 baseVelSpread;
        Vec4 spawnColor;
        Vec4 spawnParams;
        uint32_t emitCount = 0;
        uint32_t maxCapacity = VULKAN_MAX_GPU_PARTICLES;
        uint32_t randomSeed = 0;
        uint32_t pad = 0;
    };
    struct alignas(16) VulkanParticleSimPush {
        Vec4 timeParams;
        Vec4 windParams;
    };

    VkBuffer m_GpuParticleBuffer = VK_NULL_HANDLE;
    VkDeviceMemory m_GpuParticleMemory = VK_NULL_HANDLE;
    void* m_GpuParticleVmaAlloc = nullptr;

    VkBuffer m_GpuParticleIndirectBuffer = VK_NULL_HANDLE;
    VkDeviceMemory m_GpuParticleIndirectMemory = VK_NULL_HANDLE;
    void* m_GpuParticleIndirectVmaAlloc = nullptr;

    VkBuffer m_GpuParticleAliveBuffer = VK_NULL_HANDLE;
    VkDeviceMemory m_GpuParticleAliveMemory = VK_NULL_HANDLE;
    void* m_GpuParticleAliveVmaAlloc = nullptr;

    VkDescriptorSetLayout m_GpuParticleSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_GpuParticlePipelineLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_GpuParticleRenderLayout = VK_NULL_HANDLE;
    VkDescriptorPool m_GpuParticleDescriptorPool = VK_NULL_HANDLE;
    VkDescriptorSet m_GpuParticleDescriptorSet = VK_NULL_HANDLE;

    VkPipeline m_ParticleEmitPipeline = VK_NULL_HANDLE;
    VkPipeline m_ParticleSimPipeline = VK_NULL_HANDLE;
    VkPipeline m_GpuParticleAlphaPipeline = VK_NULL_HANDLE;
    VkPipeline m_GpuParticleAdditivePipeline = VK_NULL_HANDLE;

    bool CreateGpuParticleResources();
    void DestroyGpuParticleResources();

    // GTAO (Phase 6B: Compute Horizon Ground-Truth Ambient Occlusion)
    VkDescriptorSetLayout m_GtaoSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_GtaoPipelineLayout = VK_NULL_HANDLE;
    VkPipeline m_GtaoPipeline = VK_NULL_HANDLE;
    VkDescriptorPool m_GtaoDescriptorPool = VK_NULL_HANDLE;
    std::vector<VkDescriptorSet> m_GtaoDescriptorSets;
    bool m_LastFrameUsedComputeGTAO = false;

    // Volumetric Fog Froxel Grid (Phase 2.3 Upgrade: 160 x 90 x 64 + Temporal Ping-Pong History)
    static constexpr uint32_t VOLUMETRIC_FROXEL_X = 160;
    static constexpr uint32_t VOLUMETRIC_FROXEL_Y = 90;
    static constexpr uint32_t VOLUMETRIC_FROXEL_Z = 64;

    VkImage m_VolumetricInjectImgs[2] = { VK_NULL_HANDLE, VK_NULL_HANDLE };
    VkDeviceMemory m_VolumetricInjectMems[2] = { VK_NULL_HANDLE, VK_NULL_HANDLE };
    VkImageView m_VolumetricInjectViews[2] = { VK_NULL_HANDLE, VK_NULL_HANDLE };
    bool m_VolumetricHistoryValid = false;
    uint32_t m_VolumetricPingPong = 0;

    VkImage m_VolumetricAccumImg = VK_NULL_HANDLE;
    VkDeviceMemory m_VolumetricAccumMem = VK_NULL_HANDLE;
    VkImageView m_VolumetricAccumView = VK_NULL_HANDLE;
    VkSampler m_VolumetricLinearSampler = VK_NULL_HANDLE;

    VkDescriptorSetLayout m_VolumetricInjectSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_VolumetricInjectPipelineLayout = VK_NULL_HANDLE;
    VkPipeline m_VolumetricInjectPipeline = VK_NULL_HANDLE;

    VkDescriptorSetLayout m_VolumetricAccumSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_VolumetricAccumPipelineLayout = VK_NULL_HANDLE;
    VkPipeline m_VolumetricAccumPipeline = VK_NULL_HANDLE;

    VkDescriptorPool m_VolumetricDescriptorPool = VK_NULL_HANDLE;
    std::vector<VkDescriptorSet> m_VolumetricInjectSets;
    std::vector<VkDescriptorSet> m_VolumetricAccumSets;
    bool m_LastFrameRanVolumetricFog = false;

    bool CreateVolumetricFogResources();
    void DestroyVolumetricFogResources();

    // GPU Meshlet Compute Culling (Phase 6C + Boost Phase 3: Frustum + Cone + Hi-Z via SSBO header)
    static constexpr uint32_t VULKAN_MAX_MESHLET_CLUSTERS = 32768;
    struct alignas(16) VulkanMeshletClusterGpu {
        Vec4 boundsCenterRadius;
        Vec4 coneAxisCutoff;
        uint32_t indexCount = 0;
        uint32_t firstIndex = 0;
        int32_t  vertexOffset = 0;
        uint32_t firstInstance = 0;
    };
    struct alignas(16) VulkanMeshletCullHeader {
        Mat4 viewProj;
        Mat4 prevViewProj;
        float frustumPlanes[6][4];
        float cameraPos_Time[4];
        float hiZParams[4];       // x=hiZW, y=hiZH, z=maxMip, w=hiZEnable(0/1)
        float vpNorm[4];          // x=vpX/hdrW, y=vpY/hdrH, z=vpW/hdrW, w=vpH/hdrH
        float camForward_NearZ[4];// xyz=camFwd, w=nearZ
        uint32_t meta[4];         // x=totalMeshlets, y=frustumEnable, z=coneEnable, w=0
    };
    static_assert(sizeof(VulkanMeshletCullHeader) == 304, "VulkanMeshletCullHeader must match MeshletCull_CS std430 header");

    VkDescriptorSetLayout m_MeshletCullSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_MeshletCullPipelineLayout = VK_NULL_HANDLE;
    VkPipeline m_MeshletCullPipeline = VK_NULL_HANDLE;
    VkDescriptorPool m_MeshletDescriptorPool = VK_NULL_HANDLE;

    std::vector<VkBuffer> m_MeshletInputBuffers;
    std::vector<VkDeviceMemory> m_MeshletInputMemories;
    std::vector<void*> m_MeshletInputMapped;
    std::vector<VkBuffer> m_MeshletIndirectCmdBuffers;
    std::vector<VkDeviceMemory> m_MeshletIndirectCmdMemories;
    std::vector<VkBuffer> m_MeshletStatsBuffers;
    std::vector<VkDeviceMemory> m_MeshletStatsMemories;
    std::vector<void*> m_MeshletStatsMapped;
    std::vector<VkDescriptorSet> m_MeshletCullSets;
    std::vector<uint32_t> m_MeshletSubmittedCounts;
    VulkanMeshletStatsGpu m_LastMeshletStats{};

    bool CreateMeshletComputeResources();
    void DestroyMeshletComputeResources();

    // Boost Phase 3: 3D SH LightProbe Volume (RGBA16F 3D Texture, set=0 binding=9)
    VkImage m_LightProbeImg = VK_NULL_HANDLE;
    VkDeviceMemory m_LightProbeMem = VK_NULL_HANDLE;
    VkImageView m_LightProbeView = VK_NULL_HANDLE;
    VkSampler m_LightProbeSampler = VK_NULL_HANDLE;
    uint32_t m_LightProbeResX = 20;
    uint32_t m_LightProbeResY = 7;
    uint32_t m_LightProbeResZ = 20;
    uint32_t m_UploadedLightProbeBakeCount = 0;
    size_t m_LastLightProbeSceneHash = 0;
    std::vector<VkBuffer> m_LightProbeStagingBuffers;
    std::vector<VkDeviceMemory> m_LightProbeStagingMemories;
    std::vector<void*> m_LightProbeStagingMapped;
    VkDeviceSize m_LightProbeStagingSize = 0;
    bool CreateLightProbeVolumeResources();
    void DestroyLightProbeVolumeResources();
    void SyncLightProbeVolume(VkCommandBuffer cmd, const void* scenePtr, float tod, float sunIntensity);

    // Boost Phase 3: Half-Res SSGI + Bilateral Denoise & GPU 256-Bin Auto-Exposure
    VkDescriptorSetLayout m_SsgiSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_SsgiPipelineLayout = VK_NULL_HANDLE;
    VkPipeline m_SsgiPipeline = VK_NULL_HANDLE;

    VkDescriptorSetLayout m_SsgiDenoiseSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_SsgiDenoisePipelineLayout = VK_NULL_HANDLE;
    VkPipeline m_SsgiDenoisePipeline = VK_NULL_HANDLE;

    VkDescriptorSetLayout m_LumHistogramSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_LumHistogramPipelineLayout = VK_NULL_HANDLE;
    VkPipeline m_LumHistogramPipeline = VK_NULL_HANDLE;

    VkDescriptorSetLayout m_LumAdaptSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_LumAdaptPipelineLayout = VK_NULL_HANDLE;
    VkPipeline m_LumAdaptPipeline = VK_NULL_HANDLE;

    VkDescriptorPool m_Phase3ComputePool = VK_NULL_HANDLE;
    std::vector<VkDescriptorSet> m_SsgiSets;
    std::vector<VkDescriptorSet> m_SsgiDenoiseSets;
    std::vector<VkDescriptorSet> m_LumHistogramSets;
    std::vector<VkDescriptorSet> m_LumAdaptSets;

    VkBuffer m_LumHistogramBuffer = VK_NULL_HANDLE;
    VkDeviceMemory m_LumHistogramMemory = VK_NULL_HANDLE;
    VkBuffer m_AutoExposureBuffer = VK_NULL_HANDLE;
    VkDeviceMemory m_AutoExposureMemory = VK_NULL_HANDLE;
    void* m_AutoExposureMapped = nullptr;
    VulkanAutoExposureGpu m_LastAutoExposure{};
    bool m_LastFrameRanSSGI = false;
    bool m_LastFrameRanAutoExposure = false;

    bool CreatePhase3ComputeResources();
    void DestroyPhase3ComputeResources();

    struct VulkanDeferredDelete {
        uint32_t FramesLeft = 0;
        VkBuffer Buffer = VK_NULL_HANDLE;
        VkDeviceMemory Memory = VK_NULL_HANDLE;
        void* VmaAlloc = nullptr;
    };
    void* m_VmaAllocator = nullptr;
    std::vector<VulkanDeferredDelete> m_DeferredDeletes;
    std::unordered_map<uintptr_t, VkDescriptorSet> m_DecalMaterialSetCache;
    std::unordered_map<VulkanMaterialKey, VkDescriptorSet, VulkanMaterialKeyHash> m_WaterMaterialSetCache;

    VulkanGpuMesh m_CubeMesh;
    VulkanGpuMesh m_SphereMesh;
    VulkanGpuMesh m_CylinderMesh;
    VulkanGpuMesh m_PlaneMesh;
    VulkanGpuMesh m_TerrainMesh;
    VulkanGpuMesh m_FoliageMesh;
    VulkanGpuMesh m_WaterMesh;
    uint64_t m_TerrainMeshRevision = 0xFFFFFFFFFFFFFFFFull;
    const void* m_LastTerrainPtr = nullptr;
    uint64_t m_FoliageMeshVersion = 0xFFFFFFFFFFFFFFFFull;
    const void* m_LastFoliagePtr = nullptr;
    uint64_t m_WaterMeshVersion = 0;
    const void* m_LastWaterPtr = nullptr;
    size_t m_WaterCachedVertexCount = 0;

    // Phase 3.2: Hemi-Octahedral Tree/Prop Impostor Baking & Instanced Rendering
    struct VulkanImpostorAtlas {
        VkImage AlbedoImage = VK_NULL_HANDLE;
        VkDeviceMemory AlbedoMemory = VK_NULL_HANDLE;
        VkImageView AlbedoView = VK_NULL_HANDLE;
        VkImage NormalImage = VK_NULL_HANDLE;
        VkDeviceMemory NormalMemory = VK_NULL_HANDLE;
        VkImageView NormalView = VK_NULL_HANDLE;
        VkFramebuffer BakeFramebuffer = VK_NULL_HANDLE;
        Vec3 BoundsCenter = {0.0f, 0.0f, 0.0f};
        float BoundingRadius = 1.0f;
        uint32_t BindlessAlbedoSlot = 0u;
        uint32_t BindlessNormalSlot = 1u;
        VkDescriptorSet FallbackMaterialSet = VK_NULL_HANDLE;
        bool Valid = false;
    };
    VkRenderPass m_ImpostorBakeRenderPass = VK_NULL_HANDLE;
    VkImage m_ImpostorBakeDepthImg = VK_NULL_HANDLE;
    VkDeviceMemory m_ImpostorBakeDepthMem = VK_NULL_HANDLE;
    VkImageView m_ImpostorBakeDepthView = VK_NULL_HANDLE;
    VkPipeline m_ImpostorBakePipeline = VK_NULL_HANDLE;
    VkPipeline m_ImpostorPipeline = VK_NULL_HANDLE;
    VkPipeline m_ImpostorBindlessPipeline = VK_NULL_HANDLE;
    VkPipeline m_ImpostorDepthPrePassPipeline = VK_NULL_HANDLE;
    VkPipeline m_ImpostorDepthPrePassBindlessPipeline = VK_NULL_HANDLE;
    VkPipeline m_ImpostorShadowPipeline = VK_NULL_HANDLE;
    VkPipeline m_ImpostorShadowBindlessPipeline = VK_NULL_HANDLE;
    std::vector<VkBuffer> m_ImpostorInstanceBuffers;
    std::vector<VkDeviceMemory> m_ImpostorInstanceMemories;
    std::vector<void*> m_ImpostorInstanceMapped;
    std::unordered_map<const void*, VulkanImpostorAtlas> m_ImpostorCache;
    float m_ImpostorDistanceRatio = 58.0f;
    uint32_t m_LastImpostorDrawCount = 0;

    bool CreateImpostorResources();
    void DestroyImpostorResources();
    const VulkanImpostorAtlas* GetOrBakeImpostorAtlas(const void* modelPtr);

    // Phase 1.4: Far-Cascade Shadow Throttling & Caching
    std::array<Mat4, CSM_CASCADE_COUNT> m_CachedCascadeVP{};
    std::array<Vec3, CSM_CASCADE_COUNT> m_CachedCascadeTarget{};
    std::array<Vec3, CSM_CASCADE_COUNT> m_CachedCascadeSunDir{};
    std::array<uint64_t, CSM_CASCADE_COUNT> m_CascadeLastUpdateFrame{};
    std::array<bool, CSM_CASCADE_COUNT> m_CascadeValid = { false, false, false };
    uint64_t m_ShadowFrameCounter = 0;
    uint32_t m_FarCascadeThrottleInterval = 4u;
    const void* m_LastShadowScenePtr = nullptr;
    size_t m_LastShadowStaticCount = 0;
    uint64_t m_LastShadowEntitySig = 0;
    float m_LastShadowTod = -999.0f;
    uint32_t m_LastFrameRenderedCascadeMask = 0;
    uint32_t m_FarCascadeSkipCount = 0;

    // Phase 1-3 Telemetry & Persistent Per-Frame Draw Scratch Buffer
    uint32_t m_LastDepthPrePassDrawCount = 0;
    uint32_t m_LastAutoInstancedBatchCount = 0;
    uint32_t m_LastMainDrawCallCount = 0;
    uint32_t m_LastShadowDrawCallCount = 0;
    uint32_t m_LastLodCrossfadeCount = 0;
    uint32_t m_LastParallelCulledCount = 0;
    size_t m_LastFrameScratchCapacity = 0;
    uint32_t m_FrameScratchReallocCount = 0;

    struct VulkanRenderScratchDeleter {
        void operator()(VulkanRenderScratch* p) const noexcept;
    };
    std::unique_ptr<VulkanRenderScratch, VulkanRenderScratchDeleter> m_RenderScratch;

    std::unordered_map<const void*, VulkanModelCacheEntry> m_ModelCache;
    std::unordered_map<VulkanMaterialKey, VkDescriptorSet, VulkanMaterialKeyHash> m_MaterialSetCache;
    std::vector<VulkanHitSpark> m_Sparks;
};

} // namespace Hela::RHI::Vulkan
