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
#include <unordered_set>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wrl/client.h>
#include <d3d12.h>
#include <dxgi1_6.h>

namespace Hela { class Terrain; }

namespace Hela::RHI::D3D12 {

struct D3D12MeshBuffer {
    Microsoft::WRL::ComPtr<ID3D12Resource> VertexBuffer;
    D3D12_VERTEX_BUFFER_VIEW VertexBufferView = {};
    Microsoft::WRL::ComPtr<ID3D12Resource> IndexBuffer;
    D3D12_INDEX_BUFFER_VIEW IndexBufferView = {};
    uint32_t VertexCount = 0;
    uint32_t IndexCount = 0;
    uint32_t Stride = 0;
};

struct D3D12PointLight {
    Vec3 Position = {0.0f, 0.0f, 0.0f};
    float Intensity = 0.0f;
    Vec3 Color = {1.0f, 1.0f, 1.0f};
    float Radius = 10.0f;
};

struct alignas(256) D3D12SceneConstants {
    Mat4 ViewProj;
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
    D3D12PointLight Lights[8];
    uint8_t Padding[48]; // 208 + 256 + 48 = 512 bytes (multiple of 256)
};

enum class D3D12TextureRole {
    Albedo,
    Normal,
    ARM
};

struct alignas(256) D3D12ObjectConstants {
    Mat4 World;
    Vec4 Albedo = {1.0f, 1.0f, 1.0f, 1.0f};
    float Metallic = 0.0f;
    float Roughness = 0.5f;
    float Emissive = 0.0f;
    float Pad0 = 0.0f;
    float HasAlbedoTex = 0.0f;
    float HasNormalTex = 0.0f;
    float HasArmTex = 0.0f;
    float Pad3 = 0.0f;
    uint8_t Padding[144]; // Pad to 256 bytes exactly
};

class D3D12Device final : public RHIDevice {
public:
    static constexpr uint32_t FRAME_COUNT = 2; // Modern Double-Buffering Swapchain
    static constexpr uint32_t MAX_D3D12_OBJECTS = 512;
    static constexpr uint32_t SHADOW_MAP_SIZE = 4096;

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

private:
    bool CreateDeviceAndQueue();
    bool CreateSwapChain(HWND hwnd, uint32_t width, uint32_t height);
    bool CreateDescriptorHeaps();
    bool CreateRenderTargets();
    bool CreateDepthStencilBuffer(uint32_t width, uint32_t height);
    bool CreateShadowMap();
    bool CreateConstantBuffers();
    bool CreateRootSignatureAndPipelines();
    bool CreateSkyboxPipeline();
    bool CreatePrimitiveMeshes();
    bool CreateCommandListAndSync();
    void WaitForPreviousFrame();
    D3D12MeshBuffer LoadCustomMeshFromFile(const std::string& modelPath);

    bool m_Initialized = false;
    uint32_t m_Width = 0;
    uint32_t m_Height = 0;
    RHIDeviceCaps m_Caps;

    Microsoft::WRL::ComPtr<IDXGIFactory6> m_Factory;
    Microsoft::WRL::ComPtr<IDXGIAdapter1> m_Adapter;
    Microsoft::WRL::ComPtr<ID3D12Device> m_Device;
    Microsoft::WRL::ComPtr<ID3D12CommandQueue> m_CommandQueue;
    Microsoft::WRL::ComPtr<IDXGISwapChain4> m_SwapChain;

    // Render Targets (RTV)
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_RtvHeap;
    uint32_t m_RtvDescriptorSize = 0;
    Microsoft::WRL::ComPtr<ID3D12Resource> m_RenderTargets[FRAME_COUNT];

    // Depth Stencil (DSV)
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_DsvHeap;
    uint32_t m_DsvDescriptorSize = 0;
    Microsoft::WRL::ComPtr<ID3D12Resource> m_DepthStencilBuffer;

    // Shader Resources (SRV) for ImGui & Textures
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_SrvHeap;
    uint32_t m_SrvDescriptorSize = 0;
    static constexpr uint32_t MAX_UI_TEXTURES = 2048;
    uint32_t m_NextUITextureDescriptor = 2; // 0 = ImGui font, 1 = shadow map
    std::vector<Microsoft::WRL::ComPtr<ID3D12Resource>> m_UITextures;

    // Root Signature & Pipeline State Object
    Microsoft::WRL::ComPtr<ID3D12RootSignature> m_RootSignature;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> m_PbrPSO;

    // Directional Cascaded Shadow Map (2048x2048 Depth-Only Pass)
    Microsoft::WRL::ComPtr<ID3D12Resource> m_ShadowMap;
    D3D12_CPU_DESCRIPTOR_HANDLE m_ShadowDsvHandle = {};
    D3D12_GPU_DESCRIPTOR_HANDLE m_ShadowSrvGpu = {};
    Microsoft::WRL::ComPtr<ID3D12RootSignature> m_ShadowRootSig;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> m_ShadowPSO;

    // Atmospheric Procedural Skybox (Rayleigh/Mie Scattering Pass)
    Microsoft::WRL::ComPtr<ID3D12RootSignature> m_SkyboxRootSig;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> m_SkyboxPSO;

    // Dynamic Constant Buffers (Upload Heap)
    Microsoft::WRL::ComPtr<ID3D12Resource> m_SceneConstantBuffer[FRAME_COUNT];
    void* m_SceneConstantBufferMapped[FRAME_COUNT] = { nullptr, nullptr };

    Microsoft::WRL::ComPtr<ID3D12Resource> m_ObjectConstantBuffer[FRAME_COUNT];
    void* m_ObjectConstantBufferMapped[FRAME_COUNT] = { nullptr, nullptr };

    // Standard 3D Primitive Meshes & Custom Model Cache
    D3D12MeshBuffer m_CubeMesh;
    D3D12MeshBuffer m_FloorMesh;
    D3D12MeshBuffer m_CylinderMesh;
    D3D12MeshBuffer m_SphereMesh;
    D3D12MeshBuffer m_SkyDomeMesh;
    std::unordered_map<std::string, D3D12MeshBuffer> m_CustomMeshCache;
    std::unordered_map<std::string, D3D12_GPU_DESCRIPTOR_HANDLE> m_CustomTextureCache;
    D3D12_GPU_DESCRIPTOR_HANDLE m_DefaultWhiteSrvGpu = {};
    D3D12_GPU_DESCRIPTOR_HANDLE m_DefaultNormalSrvGpu = {};
    D3D12_GPU_DESCRIPTOR_HANDLE m_DefaultArmSrvGpu = {};
    std::deque<std::string> m_CustomMeshLoadQueue;
    std::unordered_set<std::string> m_CustomMeshLoadQueued;
    std::future<D3D12MeshBuffer> m_CustomMeshLoadFuture;
    std::string m_CustomMeshLoadingPath;
    ::Hela::Terrain* m_Terrain = nullptr;
    D3D12MeshBuffer m_TerrainMesh;
    uint64_t m_TerrainMeshRevision = 0;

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
