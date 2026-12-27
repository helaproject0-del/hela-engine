#pragma once

#include "RHI/RHIDevice.h"
#include "../../Math/HelaMath.h"
#include <unordered_map>
#include <string>
#include <vector>
#include <array>
#include <chrono>
#include <cstdint>
#include <deque>
#include <future>
#include <memory>
#include <unordered_set>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <wrl/client.h>
#include <d3d12.h>
#include <dxgi1_6.h>

namespace Hela {
class Terrain;
class Model;
}

namespace Hela::RHI::D3D12 {

struct D3D12Vertex {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float nx = 0.0f, ny = 1.0f, nz = 0.0f;
    float u = 0.0f, v = 0.0f;
    float r = 1.0f, g = 1.0f, b = 1.0f, a = 0.0f;
};

struct D3D12SkinnedVertex {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float nx = 0.0f, ny = 1.0f, nz = 0.0f;
    float u = 0.0f, v = 0.0f;
    float r = 1.0f, g = 1.0f, b = 1.0f, a = 0.0f;
    int32_t BoneIDs[4] = { 0, 0, 0, 0 };
    float BoneWeights[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
};

struct D3D12BillboardVertex {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float u = 0.0f, v = 0.0f;
    float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f;
};

struct D3D12MeshBuffer {
    Microsoft::WRL::ComPtr<ID3D12Resource> VertexBuffer;
    std::shared_ptr<void> VertexAllocation;
    D3D12_VERTEX_BUFFER_VIEW VertexBufferView = {};
    Microsoft::WRL::ComPtr<ID3D12Resource> IndexBuffer;
    std::shared_ptr<void> IndexAllocation;
    D3D12_INDEX_BUFFER_VIEW IndexBufferView = {};
    uint32_t VertexCount = 0;
    uint32_t IndexCount = 0;
    uint32_t Stride = 0;
    bool IsSkinned = false;
    D3D12_GPU_DESCRIPTOR_HANDLE AlbedoSrv = {};
    D3D12_GPU_DESCRIPTOR_HANDLE NormalSrv = {};
    D3D12_GPU_DESCRIPTOR_HANDLE ArmSrv = {};
};

struct alignas(16) D3D12PointLight {
    Vec3 Position = {0.0f, 0.0f, 0.0f};
    float Intensity = 0.0f;
    Vec3 Color = {1.0f, 1.0f, 1.0f};
    float Radius = 10.0f;
    Vec3 Direction = {0.0f, -1.0f, 0.0f};
    float IsSpotLight = 0.0f;
    float InnerConeCos = 0.9f;
    float OuterConeCos = 0.7f;
    float Pad0 = 0.0f;
    float Pad1 = 0.0f;
};
static_assert(sizeof(D3D12PointLight) == 64, "D3D12PointLight must be 64 bytes");

struct alignas(256) D3D12SceneConstants {
    Mat4 ViewProj;
    Mat4 InvViewProj;
    Mat4 LightSpaceMatrix;
    Vec3 CameraPos = {0.0f, 2.5f, 9.0f};
    float Time = 0.0f;
    Vec3 SunDir = {0.4f, 0.8f, 0.4f};
    float SunIntensity = 3.5f;
    Vec3 SunColor = {1.0f, 0.95f, 0.85f};
    float HasShadowMap = 1.0f;
    Vec3 AmbientColor = {0.18f, 0.22f, 0.32f};
    float FogDensity = 0.45f;
    Vec3 FogColor = {0.68f, 0.74f, 0.85f};
    float TimeOfDay = 12.0f;
    Vec2 ViewportSize = {1280.0f, 720.0f};
    Vec2 InvViewportSize = {1.0f / 1280.0f, 1.0f / 720.0f};
    Vec3 PlayerPos = {0.0f, 0.0f, 0.0f};
    float WindStrength = 1.0f;
    float LumenBounceIntensity = 0.85f;
    float LumenGroundBounce = 0.5f;
    float NumPointLights = 0.0f;
    float PadScene = 0.0f;
    D3D12PointLight Lights[8];
    float TailPad[48] = {};
};
static_assert(sizeof(D3D12SceneConstants) == 1024, "D3D12SceneConstants must be 1024 bytes");

enum class D3D12TextureRole {
    Albedo,
    Normal,
    ARM
};

struct alignas(256) D3D12ObjectConstants {
    Mat4 World;
    Mat4 InvWorld;
    Vec4 Albedo = {1.0f, 1.0f, 1.0f, 1.0f};
    Vec3 EmissiveColor = {1.0f, 1.0f, 1.0f};
    float EmissiveStrength = 0.0f;
    float Metallic = 0.0f;
    float Roughness = 0.5f;
    float AO = 1.0f;
    float UVScale = 1.0f;
    float UseTriplanar = 0.0f;
    float Opacity = 1.0f;
    float IsSkinned = 0.0f;
    float HasVertexColors = 0.0f;
    float TailPad[16] = {};
};
static_assert(sizeof(D3D12ObjectConstants) == 256, "D3D12ObjectConstants must be 256 bytes");

struct alignas(256) D3D12BoneConstants {
    Mat4 BoneMatrices[128];
};
static_assert(sizeof(D3D12BoneConstants) == 8192, "D3D12BoneConstants must be 8192 bytes");

struct alignas(256) D3D12PostProcessConstants {
    Vec2 TexelSize = {1.0f / 1280.0f, 1.0f / 720.0f};
    Vec2 ViewportSizePP = {1280.0f, 720.0f};
    float Exposure = 1.0f;
    float Gamma = 2.2f;
    float BloomThreshold = 1.0f;
    float BloomIntensity = 0.35f;
    int32_t TonemapperType = 0;
    float VignetteIntensity = 0.25f;
    float ChromaticAberration = 0.0f;
    float Saturation = 1.0f;
    float Contrast = 1.0f;
    int32_t EnableBloom = 1;
    int32_t EnableVignette = 1;
    int32_t EnableCA = 0;
    float TailPad[48] = {};
};
static_assert(sizeof(D3D12PostProcessConstants) == 256, "D3D12PostProcessConstants must be 256 bytes");

class D3D12Device final : public RHIDevice {
public:
    static constexpr uint32_t FRAME_COUNT = 2; // Modern Double-Buffering Swapchain
    static constexpr uint32_t MAX_D3D12_OBJECTS = 4096;
    static constexpr uint32_t MAX_SKINNED_DRAWS_PER_FRAME = 128;
    static constexpr uint32_t MAX_POST_PROCESS_PASSES = 16;
    static constexpr uint32_t SHADOW_MAP_SIZE = 2048;

    D3D12Device();
    ~D3D12Device() override;

    bool Initialize(void* windowHandle, uint32_t width, uint32_t height) override;
    void Shutdown() override;

    void BeginFrame() override;
    void EndFrame() override;
    void Resize(uint32_t width, uint32_t height) override;
    void SetViewport(float x, float y, float w, float h) override {
        m_ViewportX = x;
        m_ViewportY = y;
        m_ViewportWidth = w;
        m_ViewportHeight = h;
    }
    void RenderScene(const void* scene, const void* camera, float deltaTime) override;
    void RenderUI() override;
    bool InitImGuiBackend() override;
    [[nodiscard]] bool IsImGuiBackendInitialized() const noexcept override { return m_ImGuiInitialized; }

    void SpawnHitSparks(const Vec3& pos, const Vec3& normal, const Vec4& color, int count) override;

    [[nodiscard]] GraphicsAPI GetAPI() const noexcept override { return GraphicsAPI::DirectX12; }
    [[nodiscard]] const RHIDeviceCaps& GetCaps() const noexcept override { return m_Caps; }
    [[nodiscard]] bool IsInitialized() const noexcept override { return m_Initialized; }

    [[nodiscard]] ID3D12Device* GetD3D12Device() const noexcept { return m_Device.Get(); }
    [[nodiscard]] ID3D12GraphicsCommandList* GetCommandList() const noexcept { return m_CommandList.Get(); }
    [[nodiscard]] ID3D12CommandQueue* GetCommandQueue() const noexcept { return m_CommandQueue.Get(); }
    [[nodiscard]] IDXGISwapChain4* GetSwapChain() const noexcept { return m_SwapChain.Get(); }
    [[nodiscard]] ID3D12DescriptorHeap* GetSrvHeap() const noexcept { return m_SrvHeap.Get(); }

    D3D12MeshBuffer CreateMeshBuffer(const void* vertices, size_t vertSize, size_t stride, const uint32_t* indices = nullptr, uint32_t indexCount = 0);
    D3D12MeshBuffer GetOrCreateCustomMesh(const std::string& modelPath);
    D3D12_GPU_DESCRIPTOR_HANDLE GetOrCreateCustomTexture(const std::string& modelPath, const std::string& explicitTexPath = "", D3D12TextureRole role = D3D12TextureRole::Albedo);
    uintptr_t CreateUITexture(int width, int height, const uint8_t* rgbaPixels, bool sRGB = false) override;
    void SetTerrain(::Hela::Terrain* terrain) noexcept;
    void SetTerrain(void* terrain) override {
        SetTerrain(static_cast<::Hela::Terrain*>(terrain));
    }
    void SetRenderer(void* renderer) noexcept override { m_RendererPtr = renderer; }
    void SetVSync(bool vsync) noexcept override { m_VSync = vsync; }

    [[nodiscard]] bool HasD3D12MemoryAllocator() const noexcept { return m_D3D12MaAllocator != nullptr; }
    bool GetD3D12MemoryBudget(uint64_t& outUsedBytes, uint64_t& outBudgetBytes) const noexcept;

private:
    bool AllocateD3D12Resource(
        D3D12_HEAP_TYPE heapType,
        const D3D12_RESOURCE_DESC& desc,
        D3D12_RESOURCE_STATES initialState,
        const D3D12_CLEAR_VALUE* clearValue,
        Microsoft::WRL::ComPtr<ID3D12Resource>& outResource,
        std::shared_ptr<void>& outAllocation);
    bool CreateDeviceAndQueue();
    bool CreateSwapChain(HWND hwnd, uint32_t width, uint32_t height);
    bool CreateDescriptorHeaps();
    bool CreateRenderTargets();
    bool CreateDepthStencilBuffer(uint32_t width, uint32_t height);
    bool CreateShadowMap();
    bool CreateConstantBuffers();
    bool CreateRootSignatureAndPipelines();
    bool CreateHdrAndBloomTargets(uint32_t width, uint32_t height);
    void ExecutePostProcessAndBlit(void* postProcessingPtr);
    void CopySceneDepthForDecals();
    bool CreatePrimitiveMeshes();
    bool CreateCommandListAndSync();
    void WaitForPreviousFrame();
    void FlushAndRetireAllMeshes();
    void RetireMeshBuffer(D3D12MeshBuffer& mesh);
    void CreateTextureAtSlot(uint32_t descriptorSlot, int width, int height, const uint8_t* rgbaPixels, bool sRGB, D3D12_GPU_DESCRIPTOR_HANDLE& outGpuHandle);
    D3D12MeshBuffer LoadCustomMeshFromFile(const std::string& modelPath);
    const std::vector<D3D12MeshBuffer>& GetOrCreateModelSubmeshes(const ::Hela::Model* model);
    void UploadDynamicBillboards(const D3D12BillboardVertex* verts, uint32_t vertCount);

    // Reserved fixed SRV slots [0..11]; dynamic textures/materials start at 12.
    static constexpr uint32_t SRV_SLOT_IMGUI_FONT = 0;
    static constexpr uint32_t SRV_SLOT_SHADOW_MAP = 1;
    static constexpr uint32_t SRV_SLOT_DEFAULT_WHITE = 2;
    static constexpr uint32_t SRV_SLOT_DEFAULT_NORMAL = 3;
    static constexpr uint32_t SRV_SLOT_DEFAULT_ARM = 4;
    static constexpr uint32_t SRV_SLOT_HDR_COLOR = 5;
    static constexpr uint32_t SRV_SLOT_BLOOM_MIP0 = 6;
    static constexpr uint32_t SRV_SLOT_BLOOM_MIP1 = 7;
    static constexpr uint32_t SRV_SLOT_BLOOM_MIP2 = 8;
    static constexpr uint32_t SRV_SLOT_BLOOM_MIP3 = 9;
    static constexpr uint32_t SRV_SLOT_SCENE_DEPTH = 10;
    static constexpr uint32_t SRV_SLOT_WATER_NORMAL = 11;
    static constexpr uint32_t SRV_DYNAMIC_START = 12;

    // Reserved fixed RTV slots [0..6]: [0..1] swapchain backbuffers, [2] HDR color, [3..6] bloom mips 0..3
    static constexpr uint32_t RTV_SLOT_HDR_COLOR = FRAME_COUNT;
    static constexpr uint32_t RTV_SLOT_BLOOM_BASE = FRAME_COUNT + 1;
    static constexpr uint32_t TOTAL_RTV_COUNT = FRAME_COUNT + 5;
    static constexpr uint32_t BLOOM_MIP_COUNT = 4;

    bool m_Initialized = false;
    bool m_ImGuiInitialized = false;
    bool m_VSync = false;
    uint32_t m_Width = 0;
    uint32_t m_Height = 0;
    RHIDeviceCaps m_Caps;
    void* m_RendererPtr = nullptr;

    Microsoft::WRL::ComPtr<IDXGIFactory6> m_Factory;
    Microsoft::WRL::ComPtr<IDXGIAdapter1> m_Adapter;
    Microsoft::WRL::ComPtr<ID3D12Device> m_Device;
    Microsoft::WRL::ComPtr<ID3D12CommandQueue> m_CommandQueue;
    Microsoft::WRL::ComPtr<IDXGISwapChain4> m_SwapChain;

    // Render Targets (RTV)
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_RtvHeap;
    uint32_t m_RtvDescriptorSize = 0;
    Microsoft::WRL::ComPtr<ID3D12Resource> m_RenderTargets[FRAME_COUNT];
    Microsoft::WRL::ComPtr<ID3D12Resource> m_HdrTarget;
    std::shared_ptr<void> m_HdrTargetAllocation;
    D3D12_CPU_DESCRIPTOR_HANDLE m_HdrRtvHandle = {};
    D3D12_GPU_DESCRIPTOR_HANDLE m_HdrSrvGpu = {};
    Microsoft::WRL::ComPtr<ID3D12Resource> m_BloomTargets[BLOOM_MIP_COUNT];
    std::shared_ptr<void> m_BloomTargetAllocations[BLOOM_MIP_COUNT];
    D3D12_CPU_DESCRIPTOR_HANDLE m_BloomRtvHandles[BLOOM_MIP_COUNT] = {};
    D3D12_GPU_DESCRIPTOR_HANDLE m_BloomSrvGpus[BLOOM_MIP_COUNT] = {};
    uint32_t m_BloomWidths[BLOOM_MIP_COUNT] = {};
    uint32_t m_BloomHeights[BLOOM_MIP_COUNT] = {};

    // Depth Stencil (DSV) + Scene Depth Copy for Decals
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_DsvHeap;
    uint32_t m_DsvDescriptorSize = 0;
    Microsoft::WRL::ComPtr<ID3D12Resource> m_DepthStencilBuffer;
    std::shared_ptr<void> m_DepthStencilAllocation;
    Microsoft::WRL::ComPtr<ID3D12Resource> m_SceneDepthCopy;
    std::shared_ptr<void> m_SceneDepthCopyAllocation;
    D3D12_GPU_DESCRIPTOR_HANDLE m_SceneDepthSrvGpu = {};

    // Shader Resources (SRV) for ImGui, Materials & Offscreen Targets
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_SrvHeap;
    uint32_t m_SrvDescriptorSize = 0;
    static constexpr uint32_t MAX_UI_TEXTURES = 4096;
    uint32_t m_NextUITextureDescriptor = SRV_DYNAMIC_START;
    std::vector<Microsoft::WRL::ComPtr<ID3D12Resource>> m_UITextures;
    std::vector<std::shared_ptr<void>> m_UITextureAllocations;

    // Root Signatures & Pipeline State Objects
    Microsoft::WRL::ComPtr<ID3D12RootSignature> m_RootSignature;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> m_PbrPSO;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> m_SkinnedPbrPSO;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> m_FoliagePSO;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> m_WaterPSO;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> m_DecalPSO;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> m_ParticlePSO;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> m_AlphaSplatPSO;

    // Directional Shadow Map (2048x2048 Depth-Only Pass)
    Microsoft::WRL::ComPtr<ID3D12Resource> m_ShadowMap;
    std::shared_ptr<void> m_ShadowMapAllocation;
    D3D12_CPU_DESCRIPTOR_HANDLE m_ShadowDsvHandle = {};
    D3D12_GPU_DESCRIPTOR_HANDLE m_ShadowSrvGpu = {};
    Microsoft::WRL::ComPtr<ID3D12RootSignature> m_ShadowRootSig;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> m_ShadowPSO;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> m_SkinnedShadowPSO;

    // Skybox & Post-Processing (HDR Bloom + Tonemap Composite)
    Microsoft::WRL::ComPtr<ID3D12RootSignature> m_SkyboxRootSig;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> m_SkyboxPSO;
    Microsoft::WRL::ComPtr<ID3D12RootSignature> m_PostProcessRootSig;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> m_BloomExtractPSO;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> m_BloomBlurPSO;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> m_TonemapPSO;

    // Dynamic Constant Buffers (Upload Heap)
    Microsoft::WRL::ComPtr<ID3D12Resource> m_SceneConstantBuffer[FRAME_COUNT];
    std::shared_ptr<void> m_SceneConstantAllocation[FRAME_COUNT];
    void* m_SceneConstantBufferMapped[FRAME_COUNT] = { nullptr, nullptr };

    Microsoft::WRL::ComPtr<ID3D12Resource> m_ObjectConstantBuffer[FRAME_COUNT];
    std::shared_ptr<void> m_ObjectConstantAllocation[FRAME_COUNT];
    void* m_ObjectConstantBufferMapped[FRAME_COUNT] = { nullptr, nullptr };

    Microsoft::WRL::ComPtr<ID3D12Resource> m_BoneConstantBuffer[FRAME_COUNT];
    std::shared_ptr<void> m_BoneConstantAllocation[FRAME_COUNT];
    void* m_BoneConstantBufferMapped[FRAME_COUNT] = { nullptr, nullptr };

    Microsoft::WRL::ComPtr<ID3D12Resource> m_PostProcessConstantBuffer[FRAME_COUNT];
    std::shared_ptr<void> m_PostProcessConstantAllocation[FRAME_COUNT];
    void* m_PostProcessConstantBufferMapped[FRAME_COUNT] = { nullptr, nullptr };

    // Dynamic Billboard Vertex Stream (Particles / Spell Projectiles / 3D Gaussian Splats)
    static constexpr uint32_t MAX_BILLBOARD_VERTS_PER_FRAME = 16384;
    Microsoft::WRL::ComPtr<ID3D12Resource> m_DynamicBillboardVB[FRAME_COUNT];
    std::shared_ptr<void> m_DynamicBillboardAllocation[FRAME_COUNT];
    void* m_DynamicBillboardMapped[FRAME_COUNT] = { nullptr, nullptr };
    uint32_t m_DynamicBillboardOffset = 0;

    void* m_D3D12MaAllocator = nullptr;

    // Standard 3D Primitive Meshes & Cached Meshes
    D3D12MeshBuffer m_CubeMesh;
    D3D12MeshBuffer m_FloorMesh;
    D3D12MeshBuffer m_CylinderMesh;
    D3D12MeshBuffer m_SphereMesh;
    D3D12MeshBuffer m_SkyDomeMesh;
    std::unordered_map<std::string, D3D12MeshBuffer> m_CustomMeshCache;
    std::unordered_map<const ::Hela::Model*, std::vector<D3D12MeshBuffer>> m_ModelSubmeshCache;
    std::unordered_map<std::string, D3D12_GPU_DESCRIPTOR_HANDLE> m_CustomTextureCache;
    D3D12_GPU_DESCRIPTOR_HANDLE m_DefaultWhiteSrvGpu = {};
    D3D12_GPU_DESCRIPTOR_HANDLE m_DefaultNormalSrvGpu = {};
    D3D12_GPU_DESCRIPTOR_HANDLE m_DefaultArmSrvGpu = {};
    D3D12_GPU_DESCRIPTOR_HANDLE m_WaterNormalSrvGpu = {};
    std::deque<std::string> m_CustomMeshLoadQueue;
    std::unordered_set<std::string> m_CustomMeshLoadQueued;
    std::future<D3D12MeshBuffer> m_CustomMeshLoadFuture;
    std::string m_CustomMeshLoadingPath;
    ::Hela::Terrain* m_Terrain = nullptr;
    D3D12MeshBuffer m_TerrainMesh;
    uint64_t m_TerrainMeshRevision = 0;
    D3D12MeshBuffer m_FoliageMesh;
    uint64_t m_FoliageMeshVersion = 0;
    D3D12MeshBuffer m_WaterMesh;
    uint32_t m_WaterMeshVertCount = 0;

    // Command Allocation & Recording
    Microsoft::WRL::ComPtr<ID3D12CommandAllocator> m_CommandAllocators[FRAME_COUNT];
    Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> m_CommandList;

    // Synchronization primitives
    uint32_t m_FrameIndex = 0;
    HANDLE m_FenceEvent = nullptr;
    Microsoft::WRL::ComPtr<ID3D12Fence> m_Fence;
    uint64_t m_FenceValues[FRAME_COUNT] = { 0, 0 };
    uint64_t m_NextFenceValue = 1;
    uint64_t m_LastSubmittedFenceValue = 0;
    struct RetiredTerrainMesh {
        D3D12MeshBuffer Mesh;
        uint64_t FenceValue = 0;
    };
    std::vector<RetiredTerrainMesh> m_RetiredTerrainMeshes;

    // GPU Hit Sparks System
    struct D3D12SparkParticle {
        Vec3 Position{0.0f, 0.0f, 0.0f};
        Vec3 Velocity{0.0f, 0.0f, 0.0f};
        Vec4 Color{1.0f, 0.85f, 0.2f, 1.0f};
        float Life = 0.0f;
        float MaxLife = 0.45f;
        float Size = 0.045f;
        bool Active = false;
    };
    static constexpr size_t MAX_D3D12_SPARKS = 128;
    std::array<D3D12SparkParticle, MAX_D3D12_SPARKS> m_Sparks;

    // Atmosphere & Volumetric Fog
    float m_TimeOfDay = 17.2f;
    float m_FogDensity = 0.85f;
    float m_SunIntensityMultiplier = 1.0f;
    Vec3 m_FogColor = {0.85f, 0.55f, 0.40f};

    // Editor Viewport Offsets & Dimensions
    float m_ViewportX = 0.0f;
    float m_ViewportY = 0.0f;
    float m_ViewportWidth = 0.0f;
    float m_ViewportHeight = 0.0f;

public:
    void SetTimeOfDay(float tod) override { m_TimeOfDay = tod; }
    [[nodiscard]] float GetTimeOfDay() const noexcept override { return m_TimeOfDay; }
    void SetFogDensity(float density) override { m_FogDensity = density; }
    [[nodiscard]] float GetFogDensity() const noexcept override { return m_FogDensity; }
    void SetSunIntensityMultiplier(float mult) override { m_SunIntensityMultiplier = mult; }
    [[nodiscard]] float GetSunIntensityMultiplier() const noexcept override { return m_SunIntensityMultiplier; }
    void SetFogColor(const Vec3& color) override { m_FogColor = color; }
    [[nodiscard]] Vec3 GetFogColor() const noexcept override { return m_FogColor; }
};

} // namespace Hela::RHI::D3D12
