#include "D3D12Device.h"
#ifndef D3D12MA_D3D12_HEADERS_ALREADY_INCLUDED
#define D3D12MA_D3D12_HEADERS_ALREADY_INCLUDED
#endif
#include <D3D12MemAlloc.h>
#include "../../Scene/Scene.h"
#include "../../Renderer/Camera.h"
#include "../../Renderer/Terrain.h"
#include "../../Vendor/cgltf.h"
#include "../../Vendor/ufbx.h"
#include "../../Vendor/stb_image.h"
#include <backends/imgui_impl_dx12.h>
#include <iostream>
#include <vector>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <sstream>
#include <cstring>
#include <limits>
#include <filesystem>
#include <d3dcompiler.h>

// Dynamic Shim for D3DCompile across Windows versions (Load d3dcompiler_47.dll at runtime)
extern "C" HRESULT WINAPI D3DCompile(
    LPCVOID pSrcData,
    SIZE_T SrcDataSize,
    LPCSTR pSourceName,
    const D3D_SHADER_MACRO* pDefines,
    ID3DInclude* pInclude,
    LPCSTR pEntrypoint,
    LPCSTR pTarget,
    UINT Flags1,
    UINT Flags2,
    ID3DBlob** ppCode,
    ID3DBlob** ppErrorMsgs
) {
    static HMODULE s_D3DCompilerDll = nullptr;
    if (!s_D3DCompilerDll) {
        s_D3DCompilerDll = LoadLibraryA("d3dcompiler_47.dll");
        if (!s_D3DCompilerDll) s_D3DCompilerDll = LoadLibraryA("d3dcompiler_46.dll");
        if (!s_D3DCompilerDll) s_D3DCompilerDll = LoadLibraryA("d3dcompiler_43.dll");
    }
    if (!s_D3DCompilerDll) {
        std::cerr << "[D3D12 ERROR] Failed to load d3dcompiler_47.dll!" << std::endl;
        return E_FAIL;
    }
    typedef HRESULT (WINAPI* PFN_D3DCompile)(
        LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*, ID3DInclude*,
        LPCSTR, LPCSTR, UINT, UINT, ID3DBlob**, ID3DBlob**
    );
    static PFN_D3DCompile s_Fn = (PFN_D3DCompile)GetProcAddress(s_D3DCompilerDll, "D3DCompile");
    if (!s_Fn) {
        std::cerr << "[D3D12 ERROR] Failed to find D3DCompile function in d3dcompiler_47.dll!" << std::endl;
        return E_FAIL;
    }
    return s_Fn(pSrcData, SrcDataSize, pSourceName, pDefines, pInclude, pEntrypoint, pTarget, Flags1, Flags2, ppCode, ppErrorMsgs);
}

namespace Hela::RHI::D3D12 {

struct Vertex3D {
    float px, py, pz;
    float nx, ny, nz;
    float u, v;
    float splatGrass = 1.0f;
    float splatDirt = 0.0f;
    float splatRock = 0.0f;
    float splatSnow = 0.0f;
};
static_assert(sizeof(Vertex3D) == 48, "Vertex3D stride must be 48 bytes");

D3D12Device::D3D12Device() = default;

D3D12Device::~D3D12Device() {
    Shutdown();
}

bool D3D12Device::Initialize(void* windowHandle, uint32_t width, uint32_t height) {
    if (m_Initialized) return true;

    HWND hwnd = static_cast<HWND>(windowHandle);
    if (!hwnd) {
        std::cerr << "[D3D12 ERROR] Invalid HWND passed to D3D12Device::Initialize!" << std::endl;
        return false;
    }

    m_Width = width;
    m_Height = height;

    std::cout << "[D3D12] Initializing DirectX 12 Next-Gen RHI Device (" << width << "x" << height << ")..." << std::endl;

    if (!CreateDeviceAndQueue()) return false;
    if (!CreateSwapChain(hwnd, width, height)) return false;
    if (!CreateDescriptorHeaps()) return false;
    if (!CreateRenderTargets()) return false;
    if (!CreateDepthStencilBuffer(width, height)) return false;
    if (!CreateHdrAndBloomTargets(width, height)) return false;
    if (!CreateShadowMap()) return false;
    if (!CreateConstantBuffers()) return false;
    if (!CreateRootSignatureAndPipelines()) return false;
    if (!CreatePrimitiveMeshes()) return false;
    if (!CreateCommandListAndSync()) return false;

    m_Initialized = true;
    std::cout << "[D3D12 SUCCESS] DirectX 12 Device initialized successfully on " << m_Caps.DeviceName << " ("
              << (m_Caps.DedicatedVideoMemory / (1024 * 1024)) << " MB VRAM)!" << std::endl;
    return true;
}

void D3D12Device::Shutdown() {
    if (!m_Initialized && !m_Device) return;

    // Mesh parsing and upload runs away from the render loop. Join the active job
    // before releasing the D3D12 device it uses.
    if (m_CustomMeshLoadFuture.valid()) {
        m_CustomMeshLoadFuture.wait();
        if (!m_CustomMeshLoadingPath.empty()) {
            try {
                m_CustomMeshCache[m_CustomMeshLoadingPath] = m_CustomMeshLoadFuture.get();
            } catch (...) {
                m_CustomMeshCache[m_CustomMeshLoadingPath] = m_CubeMesh;
            }
        }
    }
    m_CustomMeshLoadingPath.clear();
    m_CustomMeshLoadQueue.clear();
    m_CustomMeshLoadQueued.clear();

    if (m_Initialized) {
        WaitForPreviousFrame();
    }

    if (m_ImGuiInitialized) {
        if (ImGui::GetCurrentContext() != nullptr && ImGui::GetIO().BackendRendererUserData != nullptr) {
            ImGui_ImplDX12_Shutdown();
        }
        m_ImGuiInitialized = false;
    }

    for (uint32_t i = 0; i < FRAME_COUNT; ++i) {
        if (m_SceneConstantBuffer[i]) {
            m_SceneConstantBuffer[i]->Unmap(0, nullptr);
            m_SceneConstantBuffer[i].Reset();
            m_SceneConstantBufferMapped[i] = nullptr;
        }
        m_SceneConstantAllocation[i].reset();
        if (m_ObjectConstantBuffer[i]) {
            m_ObjectConstantBuffer[i]->Unmap(0, nullptr);
            m_ObjectConstantBuffer[i].Reset();
            m_ObjectConstantBufferMapped[i] = nullptr;
        }
        m_ObjectConstantAllocation[i].reset();
        if (m_BoneConstantBuffer[i]) {
            m_BoneConstantBuffer[i]->Unmap(0, nullptr);
            m_BoneConstantBuffer[i].Reset();
            m_BoneConstantBufferMapped[i] = nullptr;
        }
        m_BoneConstantAllocation[i].reset();
        if (m_PostProcessConstantBuffer[i]) {
            m_PostProcessConstantBuffer[i]->Unmap(0, nullptr);
            m_PostProcessConstantBuffer[i].Reset();
            m_PostProcessConstantBufferMapped[i] = nullptr;
        }
        m_PostProcessConstantAllocation[i].reset();
        if (m_DynamicBillboardVB[i]) {
            m_DynamicBillboardVB[i]->Unmap(0, nullptr);
            m_DynamicBillboardVB[i].Reset();
            m_DynamicBillboardMapped[i] = nullptr;
        }
        m_DynamicBillboardAllocation[i].reset();
        m_RenderTargets[i].Reset();
        m_CommandAllocators[i].Reset();
    }

    m_ModelSubmeshCache.clear();
    for (auto& [path, mesh] : m_CustomMeshCache) {
        mesh.VertexBuffer.Reset();
        mesh.VertexAllocation.reset();
        mesh.IndexBuffer.Reset();
        mesh.IndexAllocation.reset();
    }
    m_CustomMeshCache.clear();
    m_CustomTextureCache.clear();
    m_RetiredTerrainMeshes.clear();
    m_TerrainMesh = {};
    m_FoliageMesh = {};
    m_WaterMesh = {};
    m_Terrain = nullptr;
    m_TerrainMeshRevision = 0;
    m_FoliageMeshVersion = 0;
    m_UITextures.clear();
    m_UITextureAllocations.clear();
    m_NextUITextureDescriptor = SRV_DYNAMIC_START;

    m_SkyDomeMesh = {};
    m_CylinderMesh = {};
    m_SphereMesh = {};
    m_FloorMesh = {};
    m_CubeMesh = {};

    m_HdrTarget.Reset();
    m_HdrTargetAllocation.reset();
    for (uint32_t i = 0; i < BLOOM_MIP_COUNT; ++i) {
        m_BloomTargets[i].Reset();
        m_BloomTargetAllocations[i].reset();
    }
    m_SceneDepthCopy.Reset();
    m_SceneDepthCopyAllocation.reset();

    m_TonemapPSO.Reset();
    m_BloomBlurPSO.Reset();
    m_BloomExtractPSO.Reset();
    m_PostProcessRootSig.Reset();
    m_SkyboxPSO.Reset();
    m_SkyboxRootSig.Reset();
    m_SkinnedShadowPSO.Reset();
    m_ShadowPSO.Reset();
    m_ShadowRootSig.Reset();
    m_ShadowMap.Reset();
    m_ShadowMapAllocation.reset();
    m_AlphaSplatPSO.Reset();
    m_ParticlePSO.Reset();
    m_DecalPSO.Reset();
    m_WaterPSO.Reset();
    m_FoliagePSO.Reset();
    m_SkinnedPbrPSO.Reset();
    m_PbrPSO.Reset();
    m_RootSignature.Reset();
    m_DepthStencilBuffer.Reset();
    m_DepthStencilAllocation.reset();
    m_DsvHeap.Reset();
    m_SrvHeap.Reset();
    m_RtvHeap.Reset();

    if (m_FenceEvent) {
        CloseHandle(m_FenceEvent);
        m_FenceEvent = nullptr;
    }

    m_Fence.Reset();
    m_CommandList.Reset();
    m_SwapChain.Reset();
    m_CommandQueue.Reset();
    if (m_D3D12MaAllocator) {
        static_cast<D3D12MA::Allocator*>(m_D3D12MaAllocator)->Release();
        m_D3D12MaAllocator = nullptr;
    }
    m_Device.Reset();
    m_Adapter.Reset();
    m_Factory.Reset();

    m_Initialized = false;
    std::cout << "[D3D12] DirectX 12 Device shutdown complete." << std::endl;
}

bool D3D12Device::CreateDeviceAndQueue() {
    UINT dxgiFactoryFlags = 0;
#if defined(_DEBUG)
    Microsoft::WRL::ComPtr<ID3D12Debug> debugController;
    if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debugController)))) {
        debugController->EnableDebugLayer();
        dxgiFactoryFlags |= DXGI_CREATE_FACTORY_DEBUG;
        std::cout << "[D3D12] D3D12 Debug Layer Enabled." << std::endl;
    }
#endif

    HRESULT hr = CreateDXGIFactory2(dxgiFactoryFlags, IID_PPV_ARGS(&m_Factory));
    if (FAILED(hr)) {
        hr = CreateDXGIFactory1(IID_PPV_ARGS(&m_Factory));
        if (FAILED(hr)) {
            std::cerr << "[D3D12 ERROR] Failed to create DXGI Factory! HRESULT: " << hr << std::endl;
            return false;
        }
    }

    // Enumerate hardware adapters
    Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
    for (UINT i = 0; m_Factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
        DXGI_ADAPTER_DESC1 desc;
        adapter->GetDesc1(&desc);

        if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) {
            continue; // Skip software WARP adapter
        }

        // Try creating device to verify compatibility
        if (SUCCEEDED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device), nullptr))) {
            m_Adapter = adapter;

            // Convert wide name to string
            char devName[128];
            WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, devName, sizeof(devName), nullptr, nullptr);
            m_Caps.DeviceName = devName;
            m_Caps.DedicatedVideoMemory = desc.DedicatedVideoMemory;
            m_Caps.DedicatedSystemMemory = desc.DedicatedSystemMemory;
            m_Caps.SharedSystemMemory = desc.SharedSystemMemory;
            break;
        }
    }

    if (!m_Adapter) {
        std::cerr << "[D3D12 ERROR] No compatible DirectX 12 GPU adapter found!" << std::endl;
        return false;
    }

    // Create actual D3D12 Device
    hr = D3D12CreateDevice(m_Adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&m_Device));
    if (FAILED(hr)) {
        std::cerr << "[D3D12 ERROR] Failed to create ID3D12Device! HRESULT: " << hr << std::endl;
        return false;
    }

    // Initialize upstream GPUOpen D3D12 Memory Allocator (v3.0.1) for pooled VRAM heaps
    {
        D3D12MA::ALLOCATOR_DESC maDesc = {};
        maDesc.Flags = D3D12MA::ALLOCATOR_FLAG_NONE;
        maDesc.pDevice = m_Device.Get();
        maDesc.pAdapter = m_Adapter.Get();
        D3D12MA::Allocator* maAllocator = nullptr;
        if (SUCCEEDED(D3D12MA::CreateAllocator(&maDesc, &maAllocator)) && maAllocator) {
            m_D3D12MaAllocator = maAllocator;
            std::cout << "[D3D12] GPUOpen D3D12MemoryAllocator (D3D12MA v3.0.1) initialized." << std::endl;
        }
    }

    // Check Raytracing Capability (DirectX Raytracing DXR)
    D3D12_FEATURE_DATA_D3D12_OPTIONS5 options5 = {};
    if (SUCCEEDED(m_Device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5, &options5, sizeof(options5)))) {
        m_Caps.SupportsRaytracing = (options5.RaytracingTier != D3D12_RAYTRACING_TIER_NOT_SUPPORTED);
    }

    // Create Direct Command Queue
    D3D12_COMMAND_QUEUE_DESC queueDesc = {};
    queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    queueDesc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
    hr = m_Device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&m_CommandQueue));
    if (FAILED(hr)) {
        std::cerr << "[D3D12 ERROR] Failed to create D3D12 Command Queue! HRESULT: " << hr << std::endl;
        return false;
    }

    return true;
}

bool D3D12Device::CreateSwapChain(HWND hwnd, uint32_t width, uint32_t height) {
    DXGI_SWAP_CHAIN_DESC1 swapChainDesc = {};
    swapChainDesc.Width = width;
    swapChainDesc.Height = height;
    swapChainDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    swapChainDesc.Stereo = FALSE;
    swapChainDesc.SampleDesc.Count = 1;
    swapChainDesc.SampleDesc.Quality = 0;
    swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    swapChainDesc.BufferCount = FRAME_COUNT;
    swapChainDesc.Scaling = DXGI_SCALING_STRETCH;
    swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    swapChainDesc.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;
    swapChainDesc.Flags = 0;

    Microsoft::WRL::ComPtr<IDXGISwapChain1> swapChain1;
    HRESULT hr = m_Factory->CreateSwapChainForHwnd(
        m_CommandQueue.Get(),
        hwnd,
        &swapChainDesc,
        nullptr,
        nullptr,
        &swapChain1
    );

    if (FAILED(hr)) {
        std::cerr << "[D3D12 ERROR] Failed to create Swap Chain! HRESULT: " << hr << std::endl;
        return false;
    }

    // Disable DXGI full screen Alt+Enter transition
    m_Factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);

    hr = swapChain1.As(&m_SwapChain);
    if (FAILED(hr)) {
        std::cerr << "[D3D12 ERROR] Failed to query IDXGISwapChain4 interface!" << std::endl;
        return false;
    }

    m_FrameIndex = m_SwapChain->GetCurrentBackBufferIndex();
    return true;
}

bool D3D12Device::CreateDescriptorHeaps() {
    // 1. Render Target Views (RTV): [0..1] swapchain, [2] HDR scene, [3..6] Bloom mips
    D3D12_DESCRIPTOR_HEAP_DESC rtvHeapDesc = {};
    rtvHeapDesc.NumDescriptors = TOTAL_RTV_COUNT;
    rtvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    rtvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;

    HRESULT hr = m_Device->CreateDescriptorHeap(&rtvHeapDesc, IID_PPV_ARGS(&m_RtvHeap));
    if (FAILED(hr)) {
        std::cerr << "[D3D12 ERROR] Failed to create RTV Descriptor Heap!" << std::endl;
        return false;
    }
    m_RtvDescriptorSize = m_Device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

    // 2. Depth Stencil View (DSV): 0 = Main Depth-Stencil, 1 = Directional Shadow Map
    D3D12_DESCRIPTOR_HEAP_DESC dsvHeapDesc = {};
    dsvHeapDesc.NumDescriptors = 2;
    dsvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
    dsvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;

    hr = m_Device->CreateDescriptorHeap(&dsvHeapDesc, IID_PPV_ARGS(&m_DsvHeap));
    if (FAILED(hr)) {
        std::cerr << "[D3D12 ERROR] Failed to create DSV Descriptor Heap!" << std::endl;
        return false;
    }
    m_DsvDescriptorSize = m_Device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);

    // 3. Shader Resource Views (SRV) for ImGui & PBR Textures
    D3D12_DESCRIPTOR_HEAP_DESC srvHeapDesc = {};
    srvHeapDesc.NumDescriptors = MAX_UI_TEXTURES;
    srvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    srvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;

    hr = m_Device->CreateDescriptorHeap(&srvHeapDesc, IID_PPV_ARGS(&m_SrvHeap));
    if (FAILED(hr)) {
        std::cerr << "[D3D12 ERROR] Failed to create SRV Descriptor Heap!" << std::endl;
        return false;
    }
    m_SrvDescriptorSize = m_Device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

    return true;
}

bool D3D12Device::CreateRenderTargets() {
    D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = m_RtvHeap->GetCPUDescriptorHandleForHeapStart();

    for (uint32_t i = 0; i < FRAME_COUNT; ++i) {
        HRESULT hr = m_SwapChain->GetBuffer(i, IID_PPV_ARGS(&m_RenderTargets[i]));
        if (FAILED(hr)) {
            std::cerr << "[D3D12 ERROR] Failed to get SwapChain back buffer " << i << "!" << std::endl;
            return false;
        }

        m_Device->CreateRenderTargetView(m_RenderTargets[i].Get(), nullptr, rtvHandle);
        rtvHandle.ptr += m_RtvDescriptorSize;
    }

    return true;
}

bool D3D12Device::CreateCommandListAndSync() {
    m_NextFenceValue = 1;
    m_LastSubmittedFenceValue = 0;
    m_FenceValues[0] = 0;
    m_FenceValues[1] = 0;
    m_RetiredTerrainMeshes.clear();
    for (uint32_t i = 0; i < FRAME_COUNT; ++i) {
        HRESULT hr = m_Device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&m_CommandAllocators[i]));
        if (FAILED(hr)) {
            std::cerr << "[D3D12 ERROR] Failed to create Command Allocator " << i << "!" << std::endl;
            return false;
        }
    }

    HRESULT hr = m_Device->CreateCommandList(
        0,
        D3D12_COMMAND_LIST_TYPE_DIRECT,
        m_CommandAllocators[m_FrameIndex].Get(),
        nullptr,
        IID_PPV_ARGS(&m_CommandList)
    );

    if (FAILED(hr)) {
        std::cerr << "[D3D12 ERROR] Failed to create Graphics Command List!" << std::endl;
        return false;
    }

    // Command lists are created in recording state; close it initially
    m_CommandList->Close();

    // Synchronization Fence
    hr = m_Device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_Fence));
    if (FAILED(hr)) {
        std::cerr << "[D3D12 ERROR] Failed to create D3D12 Synchronization Fence!" << std::endl;
        return false;
    }
    m_FenceEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);
    if (!m_FenceEvent) {
        std::cerr << "[D3D12 ERROR] Failed to create Fence Event handle!" << std::endl;
        return false;
    }

    return true;
}

void D3D12Device::WaitForPreviousFrame() {
    if (!m_Device || !m_CommandQueue || !m_Fence) return;

    const uint64_t fence = m_NextFenceValue++;
    if (FAILED(m_CommandQueue->Signal(m_Fence.Get(), fence))) return;

    if (m_Fence->GetCompletedValue() < fence) {
        if (SUCCEEDED(m_Fence->SetEventOnCompletion(fence, m_FenceEvent)))
            WaitForSingleObject(m_FenceEvent, INFINITE);
    }

    if (m_SwapChain) m_FrameIndex = m_SwapChain->GetCurrentBackBufferIndex();
}

void D3D12Device::BeginFrame() {
    if (!m_Initialized || m_Width == 0 || m_Height == 0) return;

    m_DynamicBillboardOffset = 0;

    // Reset allocator and command list
    m_CommandAllocators[m_FrameIndex]->Reset();
    m_CommandList->Reset(m_CommandAllocators[m_FrameIndex].Get(), nullptr);

    // Transition SwapChain Back Buffer from PRESENT to RENDER_TARGET state
    D3D12_RESOURCE_BARRIER barrier = {};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
    barrier.Transition.pResource = m_RenderTargets[m_FrameIndex].Get();
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    m_CommandList->ResourceBarrier(1, &barrier);

    // Set Viewport and Scissor Rect
    D3D12_VIEWPORT viewport = { 0.0f, 0.0f, static_cast<float>(m_Width), static_cast<float>(m_Height), 0.0f, 1.0f };
    D3D12_RECT scissorRect = { 0, 0, static_cast<LONG>(m_Width), static_cast<LONG>(m_Height) };
    m_CommandList->RSSetViewports(1, &viewport);
    m_CommandList->RSSetScissorRects(1, &scissorRect);

    D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = m_RtvHeap->GetCPUDescriptorHandleForHeapStart();
    rtvHandle.ptr += m_FrameIndex * m_RtvDescriptorSize;
    D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = m_DsvHeap->GetCPUDescriptorHandleForHeapStart();
    m_CommandList->OMSetRenderTargets(1, &rtvHandle, FALSE, &dsvHandle);

    // Clear Back Buffer to neutral dark editor frame
    const float clearColor[4] = { 0.06f, 0.07f, 0.10f, 1.0f };
    m_CommandList->ClearRenderTargetView(rtvHandle, clearColor, 0, nullptr);
    m_CommandList->ClearDepthStencilView(dsvHandle, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
}

void D3D12Device::EndFrame() {
    if (!m_Initialized || m_Width == 0 || m_Height == 0) return;

    // Transition SwapChain Back Buffer from RENDER_TARGET to PRESENT state
    D3D12_RESOURCE_BARRIER barrier = {};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
    barrier.Transition.pResource = m_RenderTargets[m_FrameIndex].Get();
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    m_CommandList->ResourceBarrier(1, &barrier);

    // Close command list and execute on GPU queue
    m_CommandList->Close();
    ID3D12CommandList* const commandLists[] = { m_CommandList.Get() };
    m_CommandQueue->ExecuteCommandLists(1, commandLists);

    m_SwapChain->Present(m_VSync ? 1 : 0, 0);

    // Signal this submitted frame, then wait only if the next buffer is still in use.
    const uint32_t submittedFrameIndex = m_FrameIndex;
    const uint64_t currentFenceValue = m_NextFenceValue++;
    if (SUCCEEDED(m_CommandQueue->Signal(m_Fence.Get(), currentFenceValue))) {
        m_FenceValues[submittedFrameIndex] = currentFenceValue;
        m_LastSubmittedFenceValue = currentFenceValue;
    }

    m_FrameIndex = m_SwapChain->GetCurrentBackBufferIndex();

    // If next frame is still being processed on GPU, wait for its fence
    const uint64_t nextFrameFence = m_FenceValues[m_FrameIndex];
    if (nextFrameFence != 0 && m_Fence->GetCompletedValue() < nextFrameFence) {
        if (SUCCEEDED(m_Fence->SetEventOnCompletion(nextFrameFence, m_FenceEvent)))
            WaitForSingleObject(m_FenceEvent, INFINITE);
    }
}

void D3D12Device::Resize(uint32_t width, uint32_t height) {
    if (!m_Initialized || width == 0 || height == 0 || (width == m_Width && height == m_Height)) return;

    WaitForPreviousFrame();

    for (uint32_t i = 0; i < FRAME_COUNT; ++i) {
        m_RenderTargets[i].Reset();
    }
    m_DepthStencilBuffer.Reset();
    m_DepthStencilAllocation.reset();

    m_Width = width;
    m_Height = height;

    HRESULT hr = m_SwapChain->ResizeBuffers(
        FRAME_COUNT,
        width,
        height,
        DXGI_FORMAT_R8G8B8A8_UNORM,
        0
    );

    if (FAILED(hr)) {
        std::cerr << "[D3D12 ERROR] Failed to resize SwapChain buffers! HRESULT: " << hr << std::endl;
        return;
    }

    m_FrameIndex = m_SwapChain->GetCurrentBackBufferIndex();
    CreateRenderTargets();
    CreateDepthStencilBuffer(width, height);
    CreateHdrAndBloomTargets(width, height);

    std::cout << "[D3D12] SwapChain, Depth-Stencil and HDR/Bloom targets resized to " << width << "x" << height << "." << std::endl;
}

bool D3D12Device::AllocateD3D12Resource(
    D3D12_HEAP_TYPE heapType,
    const D3D12_RESOURCE_DESC& desc,
    D3D12_RESOURCE_STATES initialState,
    const D3D12_CLEAR_VALUE* clearValue,
    Microsoft::WRL::ComPtr<ID3D12Resource>& outResource,
    std::shared_ptr<void>& outAllocation) {
    outResource.Reset();
    outAllocation.reset();
    if (!m_Device) return false;

    if (m_D3D12MaAllocator) {
        auto* maAllocator = static_cast<D3D12MA::Allocator*>(m_D3D12MaAllocator);
        D3D12MA::ALLOCATION_DESC allocDesc = {};
        allocDesc.HeapType = heapType;
        D3D12MA::Allocation* alloc = nullptr;
        HRESULT hr = maAllocator->CreateResource(
            &allocDesc,
            &desc,
            initialState,
            clearValue,
            &alloc,
            IID_PPV_ARGS(&outResource)
        );
        if (SUCCEEDED(hr) && alloc) {
            outAllocation = std::shared_ptr<void>(alloc, [](void* p) {
                if (p) static_cast<D3D12MA::Allocation*>(p)->Release();
            });
            return true;
        }
    }

    D3D12_HEAP_PROPERTIES heapProps = {};
    heapProps.Type = heapType;
    return SUCCEEDED(m_Device->CreateCommittedResource(
        &heapProps,
        D3D12_HEAP_FLAG_NONE,
        &desc,
        initialState,
        clearValue,
        IID_PPV_ARGS(&outResource)
    ));
}

bool D3D12Device::GetD3D12MemoryBudget(uint64_t& outUsedBytes, uint64_t& outBudgetBytes) const noexcept {
    outUsedBytes = 0;
    outBudgetBytes = 0;
    if (!m_D3D12MaAllocator) return false;
    D3D12MA::Budget localBudget = {};
    D3D12MA::Budget nonLocalBudget = {};
    static_cast<D3D12MA::Allocator*>(m_D3D12MaAllocator)->GetBudget(&localBudget, &nonLocalBudget);
    outUsedBytes = localBudget.UsageBytes;
    outBudgetBytes = localBudget.BudgetBytes;
    return true;
}

bool D3D12Device::CreateDepthStencilBuffer(uint32_t width, uint32_t height) {
    if (width == 0 || height == 0) return false;

    D3D12_RESOURCE_DESC depthDesc = {};
    depthDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    depthDesc.Width = width;
    depthDesc.Height = height;
    depthDesc.DepthOrArraySize = 1;
    depthDesc.MipLevels = 1;
    depthDesc.Format = DXGI_FORMAT_R32_TYPELESS;
    depthDesc.SampleDesc.Count = 1;
    depthDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

    D3D12_CLEAR_VALUE clearVal = {};
    clearVal.Format = DXGI_FORMAT_D32_FLOAT;
    clearVal.DepthStencil.Depth = 1.0f;
    clearVal.DepthStencil.Stencil = 0;

    if (!AllocateD3D12Resource(D3D12_HEAP_TYPE_DEFAULT, depthDesc, D3D12_RESOURCE_STATE_DEPTH_WRITE,
                               &clearVal, m_DepthStencilBuffer, m_DepthStencilAllocation)) {
        std::cerr << "[D3D12 ERROR] Failed to allocate Depth-Stencil Resource!" << std::endl;
        return false;
    }

    D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc = {};
    dsvDesc.Format = DXGI_FORMAT_D32_FLOAT;
    dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
    dsvDesc.Flags = D3D12_DSV_FLAG_NONE;

    D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = m_DsvHeap->GetCPUDescriptorHandleForHeapStart();
    m_Device->CreateDepthStencilView(m_DepthStencilBuffer.Get(), &dsvDesc, dsvHandle);

    return true;
}

bool D3D12Device::CreateShadowMap() {
    D3D12_RESOURCE_DESC shadowDesc = {};
    shadowDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    shadowDesc.Width = SHADOW_MAP_SIZE;
    shadowDesc.Height = SHADOW_MAP_SIZE;
    shadowDesc.DepthOrArraySize = 1;
    shadowDesc.MipLevels = 1;
    shadowDesc.Format = DXGI_FORMAT_R32_TYPELESS;
    shadowDesc.SampleDesc.Count = 1;
    shadowDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

    D3D12_CLEAR_VALUE clearVal = {};
    clearVal.Format = DXGI_FORMAT_D32_FLOAT;
    clearVal.DepthStencil.Depth = 1.0f;
    clearVal.DepthStencil.Stencil = 0;

    if (!AllocateD3D12Resource(D3D12_HEAP_TYPE_DEFAULT, shadowDesc, D3D12_RESOURCE_STATE_DEPTH_WRITE,
                               &clearVal, m_ShadowMap, m_ShadowMapAllocation)) {
        std::cerr << "[D3D12 ERROR] Failed to create Shadow Map Resource!" << std::endl;
        return false;
    }

    // 1. Create DSV at Heap Index 1
    D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc = {};
    dsvDesc.Format = DXGI_FORMAT_D32_FLOAT;
    dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
    dsvDesc.Flags = D3D12_DSV_FLAG_NONE;

    m_ShadowDsvHandle = m_DsvHeap->GetCPUDescriptorHandleForHeapStart();
    m_ShadowDsvHandle.ptr += 1 * m_DsvDescriptorSize;
    m_Device->CreateDepthStencilView(m_ShadowMap.Get(), &dsvDesc, m_ShadowDsvHandle);

    // 2. Create SRV at Heap Index 1
    D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
    srvDesc.Format = DXGI_FORMAT_R32_FLOAT;
    srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srvDesc.Texture2D.MipLevels = 1;

    D3D12_CPU_DESCRIPTOR_HANDLE srvCpu = m_SrvHeap->GetCPUDescriptorHandleForHeapStart();
    srvCpu.ptr += SRV_SLOT_SHADOW_MAP * m_SrvDescriptorSize;
    m_Device->CreateShaderResourceView(m_ShadowMap.Get(), &srvDesc, srvCpu);

    m_ShadowSrvGpu = m_SrvHeap->GetGPUDescriptorHandleForHeapStart();
    m_ShadowSrvGpu.ptr += SRV_SLOT_SHADOW_MAP * m_SrvDescriptorSize;

    std::cout << "[D3D12 SUCCESS] Directional Shadow Map created (" << SHADOW_MAP_SIZE << "x" << SHADOW_MAP_SIZE << " D32_FLOAT)!" << std::endl;
    return true;
}

bool D3D12Device::CreateConstantBuffers() {
    auto createUploadBuffer = [&](UINT64 byteSize, Microsoft::WRL::ComPtr<ID3D12Resource>& outBuf,
                                  std::shared_ptr<void>& outAlloc, void** outMapped, const char* name) -> bool {
        D3D12_RESOURCE_DESC desc = {};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        desc.Width = byteSize;
        desc.Height = 1;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.Format = DXGI_FORMAT_UNKNOWN;
        desc.SampleDesc.Count = 1;
        desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

        if (!AllocateD3D12Resource(D3D12_HEAP_TYPE_UPLOAD, desc, D3D12_RESOURCE_STATE_GENERIC_READ,
                                   nullptr, outBuf, outAlloc)) {
            std::cerr << "[D3D12 ERROR] Failed to create Upload Buffer (" << name << ")!" << std::endl;
            return false;
        }
        D3D12_RANGE readRange = { 0, 0 };
        outBuf->Map(0, &readRange, outMapped);
        return true;
    };

    for (uint32_t i = 0; i < FRAME_COUNT; ++i) {
        if (!createUploadBuffer(sizeof(D3D12SceneConstants), m_SceneConstantBuffer[i], m_SceneConstantAllocation[i], &m_SceneConstantBufferMapped[i], "SceneCB")) return false;
        if (!createUploadBuffer(MAX_D3D12_OBJECTS * sizeof(D3D12ObjectConstants), m_ObjectConstantBuffer[i], m_ObjectConstantAllocation[i], &m_ObjectConstantBufferMapped[i], "ObjectCB")) return false;
        if (!createUploadBuffer(MAX_SKINNED_DRAWS_PER_FRAME * sizeof(D3D12BoneConstants), m_BoneConstantBuffer[i], m_BoneConstantAllocation[i], &m_BoneConstantBufferMapped[i], "BoneCB")) return false;
        if (!createUploadBuffer(MAX_POST_PROCESS_PASSES * sizeof(D3D12PostProcessConstants), m_PostProcessConstantBuffer[i], m_PostProcessConstantAllocation[i], &m_PostProcessConstantBufferMapped[i], "PostProcessCB")) return false;
        if (!createUploadBuffer(MAX_BILLBOARD_VERTS_PER_FRAME * sizeof(D3D12BillboardVertex), m_DynamicBillboardVB[i], m_DynamicBillboardAllocation[i], &m_DynamicBillboardMapped[i], "DynamicBillboardVB")) return false;
    }

    std::cout << "[D3D12] Upload Constant & Billboard Buffers created (Capacity: " << MAX_D3D12_OBJECTS << " objects, "
              << MAX_SKINNED_DRAWS_PER_FRAME << " skinned rigs/frame)." << std::endl;
    return true;
}

D3D12MeshBuffer D3D12Device::CreateMeshBuffer(const void* vertices, size_t vertSize, size_t stride, const uint32_t* indices, uint32_t indexCount) {
    D3D12MeshBuffer mesh = {};
    if (!m_Device || !vertices || vertSize == 0 || stride == 0) return mesh;

    D3D12_RESOURCE_DESC vBufferDesc = {};
    vBufferDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    vBufferDesc.Width = vertSize;
    vBufferDesc.Height = 1;
    vBufferDesc.DepthOrArraySize = 1;
    vBufferDesc.MipLevels = 1;
    vBufferDesc.Format = DXGI_FORMAT_UNKNOWN;
    vBufferDesc.SampleDesc.Count = 1;
    vBufferDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

    if (!AllocateD3D12Resource(D3D12_HEAP_TYPE_UPLOAD, vBufferDesc, D3D12_RESOURCE_STATE_GENERIC_READ,
                               nullptr, mesh.VertexBuffer, mesh.VertexAllocation)) {
        std::cerr << "[D3D12 ERROR] Failed to create Vertex Buffer!" << std::endl;
        return mesh;
    }

    void* pVData = nullptr;
    D3D12_RANGE readRange = {0, 0};
    mesh.VertexBuffer->Map(0, &readRange, &pVData);
    memcpy(pVData, vertices, vertSize);
    mesh.VertexBuffer->Unmap(0, nullptr);

    mesh.VertexBufferView.BufferLocation = mesh.VertexBuffer->GetGPUVirtualAddress();
    mesh.VertexBufferView.StrideInBytes = static_cast<UINT>(stride);
    mesh.VertexBufferView.SizeInBytes = static_cast<UINT>(vertSize);
    mesh.VertexCount = static_cast<uint32_t>(vertSize / stride);
    mesh.Stride = static_cast<uint32_t>(stride);

    if (indices && indexCount > 0) {
        size_t indexSize = indexCount * sizeof(uint32_t);
        D3D12_RESOURCE_DESC iBufferDesc = vBufferDesc;
        iBufferDesc.Width = indexSize;

        if (AllocateD3D12Resource(D3D12_HEAP_TYPE_UPLOAD, iBufferDesc, D3D12_RESOURCE_STATE_GENERIC_READ,
                                  nullptr, mesh.IndexBuffer, mesh.IndexAllocation)) {
            void* pIData = nullptr;
            mesh.IndexBuffer->Map(0, &readRange, &pIData);
            memcpy(pIData, indices, indexSize);
            mesh.IndexBuffer->Unmap(0, nullptr);

            mesh.IndexBufferView.BufferLocation = mesh.IndexBuffer->GetGPUVirtualAddress();
            mesh.IndexBufferView.Format = DXGI_FORMAT_R32_UINT;
            mesh.IndexBufferView.SizeInBytes = static_cast<UINT>(indexSize);
            mesh.IndexCount = indexCount;
        }
    }

    return mesh;
}

bool D3D12Device::CreatePrimitiveMeshes() {
    Vertex3D cubeVertices[] = {
        // Front face (+Z)
        {-0.5f, -0.5f,  0.5f,  0.0f,  0.0f,  1.0f, 0.0f, 0.0f},
        { 0.5f, -0.5f,  0.5f,  0.0f,  0.0f,  1.0f, 1.0f, 0.0f},
        { 0.5f,  0.5f,  0.5f,  0.0f,  0.0f,  1.0f, 1.0f, 1.0f},
        { 0.5f,  0.5f,  0.5f,  0.0f,  0.0f,  1.0f, 1.0f, 1.0f},
        {-0.5f,  0.5f,  0.5f,  0.0f,  0.0f,  1.0f, 0.0f, 1.0f},
        {-0.5f, -0.5f,  0.5f,  0.0f,  0.0f,  1.0f, 0.0f, 0.0f},

        // Back face (-Z)
        {-0.5f, -0.5f, -0.5f,  0.0f,  0.0f, -1.0f, 1.0f, 0.0f},
        {-0.5f,  0.5f, -0.5f,  0.0f,  0.0f, -1.0f, 1.0f, 1.0f},
        { 0.5f,  0.5f, -0.5f,  0.0f,  0.0f, -1.0f, 0.0f, 1.0f},
        { 0.5f,  0.5f, -0.5f,  0.0f,  0.0f, -1.0f, 0.0f, 1.0f},
        { 0.5f, -0.5f, -0.5f,  0.0f,  0.0f, -1.0f, 0.0f, 0.0f},
        {-0.5f, -0.5f, -0.5f,  0.0f,  0.0f, -1.0f, 1.0f, 0.0f},

        // Top face (+Y)
        {-0.5f,  0.5f, -0.5f,  0.0f,  1.0f,  0.0f, 0.0f, 1.0f},
        {-0.5f,  0.5f,  0.5f,  0.0f,  1.0f,  0.0f, 0.0f, 0.0f},
        { 0.5f,  0.5f,  0.5f,  0.0f,  1.0f,  0.0f, 1.0f, 0.0f},
        { 0.5f,  0.5f,  0.5f,  0.0f,  1.0f,  0.0f, 1.0f, 0.0f},
        { 0.5f,  0.5f, -0.5f,  0.0f,  1.0f,  0.0f, 1.0f, 1.0f},
        {-0.5f,  0.5f, -0.5f,  0.0f,  1.0f,  0.0f, 0.0f, 1.0f},

        // Bottom face (-Y)
        {-0.5f, -0.5f, -0.5f,  0.0f, -1.0f,  0.0f, 0.0f, 0.0f},
        { 0.5f, -0.5f, -0.5f,  0.0f, -1.0f,  0.0f, 1.0f, 0.0f},
        { 0.5f, -0.5f,  0.5f,  0.0f, -1.0f,  0.0f, 1.0f, 1.0f},
        { 0.5f, -0.5f,  0.5f,  0.0f, -1.0f,  0.0f, 1.0f, 1.0f},
        {-0.5f, -0.5f,  0.5f,  0.0f, -1.0f,  0.0f, 0.0f, 1.0f},
        {-0.5f, -0.5f, -0.5f,  0.0f, -1.0f,  0.0f, 0.0f, 0.0f},

        // Left face (-X)
        {-0.5f, -0.5f, -0.5f, -1.0f,  0.0f,  0.0f, 0.0f, 0.0f},
        {-0.5f, -0.5f,  0.5f, -1.0f,  0.0f,  0.0f, 1.0f, 0.0f},
        {-0.5f,  0.5f,  0.5f, -1.0f,  0.0f,  0.0f, 1.0f, 1.0f},
        {-0.5f,  0.5f,  0.5f, -1.0f,  0.0f,  0.0f, 1.0f, 1.0f},
        {-0.5f,  0.5f, -0.5f, -1.0f,  0.0f,  0.0f, 0.0f, 1.0f},
        {-0.5f, -0.5f, -0.5f, -1.0f,  0.0f,  0.0f, 0.0f, 0.0f},

        // Right face (+X)
        { 0.5f, -0.5f, -0.5f,  1.0f,  0.0f,  0.0f, 1.0f, 0.0f},
        { 0.5f,  0.5f, -0.5f,  1.0f,  0.0f,  0.0f, 1.0f, 1.0f},
        { 0.5f,  0.5f,  0.5f,  1.0f,  0.0f,  0.0f, 0.0f, 1.0f},
        { 0.5f,  0.5f,  0.5f,  1.0f,  0.0f,  0.0f, 0.0f, 1.0f},
        { 0.5f, -0.5f,  0.5f,  1.0f,  0.0f,  0.0f, 0.0f, 0.0f},
        { 0.5f, -0.5f, -0.5f,  1.0f,  0.0f,  0.0f, 1.0f, 0.0f}
    };

    m_CubeMesh = CreateMeshBuffer(cubeVertices, sizeof(cubeVertices), sizeof(Vertex3D));

    // Floor Quad (6 vertices)
    Vertex3D floorVertices[] = {
        {-50.0f, -0.5f, -50.0f,  0.0f, 1.0f, 0.0f,  0.0f, 50.0f},
        {-50.0f, -0.5f,  50.0f,  0.0f, 1.0f, 0.0f,  0.0f,  0.0f},
        { 50.0f, -0.5f,  50.0f,  0.0f, 1.0f, 0.0f, 50.0f,  0.0f},
        { 50.0f, -0.5f,  50.0f,  0.0f, 1.0f, 0.0f, 50.0f,  0.0f},
        { 50.0f, -0.5f, -50.0f,  0.0f, 1.0f, 0.0f, 50.0f, 50.0f},
        {-50.0f, -0.5f, -50.0f,  0.0f, 1.0f, 0.0f,  0.0f, 50.0f}
    };
    m_FloorMesh = CreateMeshBuffer(floorVertices, sizeof(floorVertices), sizeof(Vertex3D));

    // 3. Generate High-Detail 32-Segment Cylinder Mesh (Columns & Pillars)
    std::vector<Vertex3D> cylinderVerts;
    const int segments = 32;
    for (int i = 0; i < segments; ++i) {
        float theta0 = 2.0f * PI * i / segments;
        float theta1 = 2.0f * PI * (i + 1) / segments;
        float c0 = std::cos(theta0) * 0.5f, s0 = std::sin(theta0) * 0.5f;
        float c1 = std::cos(theta1) * 0.5f, s1 = std::sin(theta1) * 0.5f;

        // Side Quad (2 Triangles)
        cylinderVerts.push_back({c0, -0.5f, s0, c0 * 2.0f, 0.0f, s0 * 2.0f, (float)i / segments, 0.0f});
        cylinderVerts.push_back({c1, -0.5f, s1, c1 * 2.0f, 0.0f, s1 * 2.0f, (float)(i + 1) / segments, 0.0f});
        cylinderVerts.push_back({c1,  0.5f, s1, c1 * 2.0f, 0.0f, s1 * 2.0f, (float)(i + 1) / segments, 1.0f});

        cylinderVerts.push_back({c1,  0.5f, s1, c1 * 2.0f, 0.0f, s1 * 2.0f, (float)(i + 1) / segments, 1.0f});
        cylinderVerts.push_back({c0,  0.5f, s0, c0 * 2.0f, 0.0f, s0 * 2.0f, (float)i / segments, 1.0f});
        cylinderVerts.push_back({c0, -0.5f, s0, c0 * 2.0f, 0.0f, s0 * 2.0f, (float)i / segments, 0.0f});

        // Top Cap
        cylinderVerts.push_back({0.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0.0f, 0.5f, 0.5f});
        cylinderVerts.push_back({c1, 0.5f, s1, 0.0f, 1.0f, 0.0f, c1 + 0.5f, s1 + 0.5f});
        cylinderVerts.push_back({c0, 0.5f, s0, 0.0f, 1.0f, 0.0f, c0 + 0.5f, s0 + 0.5f});

        // Bottom Cap
        cylinderVerts.push_back({0.0f, -0.5f, 0.0f, 0.0f, -1.0f, 0.0f, 0.5f, 0.5f});
        cylinderVerts.push_back({c0, -0.5f, s0, 0.0f, -1.0f, 0.0f, c0 + 0.5f, s0 + 0.5f});
        cylinderVerts.push_back({c1, -0.5f, s1, 0.0f, -1.0f, 0.0f, c1 + 0.5f, s1 + 0.5f});
    }
    m_CylinderMesh = CreateMeshBuffer(cylinderVerts.data(), cylinderVerts.size() * sizeof(Vertex3D), sizeof(Vertex3D));

    // UV sphere with smooth normals, matching the primitive shapes exposed by the editor.
    std::vector<Vertex3D> sphereVerts;
    constexpr int sphereSegments = 32;
    constexpr int sphereRings = 16;
    sphereVerts.reserve(sphereSegments * sphereRings * 6);
    auto appendSphereVertex = [&sphereVerts](float u, float v) {
        const float phi = v * PI;
        const float theta = u * 2.0f * PI;
        const float nx = std::sin(phi) * std::cos(theta);
        const float ny = std::cos(phi);
        const float nz = std::sin(phi) * std::sin(theta);
        sphereVerts.push_back({ nx * 0.5f, ny * 0.5f, nz * 0.5f, nx, ny, nz, u, v });
    };
    for (int ring = 0; ring < sphereRings; ++ring) {
        const float v0 = static_cast<float>(ring) / sphereRings;
        const float v1 = static_cast<float>(ring + 1) / sphereRings;
        for (int segment = 0; segment < sphereSegments; ++segment) {
            const float u0 = static_cast<float>(segment) / sphereSegments;
            const float u1 = static_cast<float>(segment + 1) / sphereSegments;
            appendSphereVertex(u0, v0);
            appendSphereVertex(u0, v1);
            appendSphereVertex(u1, v1);
            appendSphereVertex(u0, v0);
            appendSphereVertex(u1, v1);
            appendSphereVertex(u1, v0);
        }
    }
    m_SphereMesh = CreateMeshBuffer(sphereVerts.data(), sphereVerts.size() * sizeof(Vertex3D), sizeof(Vertex3D));
    m_SkyDomeMesh = m_CubeMesh;

    std::cout << "[D3D12] Native 3D Primitive Meshes (Cube: " << m_CubeMesh.VertexCount
              << " verts, Floor: " << m_FloorMesh.VertexCount
              << " verts, Cylinder: " << m_CylinderMesh.VertexCount
              << " verts, Sphere: " << m_SphereMesh.VertexCount << " verts) created in GPU memory." << std::endl;

    // Create 1x1 Default Textures at fixed reserved SRV slots [2..4] + 128x128 Wave Normal at [11]
    uint8_t whitePixel[4] = { 255, 255, 255, 255 };
    CreateTextureAtSlot(SRV_SLOT_DEFAULT_WHITE, 1, 1, whitePixel, false, m_DefaultWhiteSrvGpu);

    uint8_t normalPixel[4] = { 128, 128, 255, 255 };
    CreateTextureAtSlot(SRV_SLOT_DEFAULT_NORMAL, 1, 1, normalPixel, false, m_DefaultNormalSrvGpu);

    uint8_t armPixel[4] = { 255, 128, 0, 255 };
    CreateTextureAtSlot(SRV_SLOT_DEFAULT_ARM, 1, 1, armPixel, false, m_DefaultArmSrvGpu);

    {
        constexpr int kWaveRes = 128;
        std::vector<uint8_t> waveNormalPixels(static_cast<size_t>(kWaveRes) * kWaveRes * 4);
        for (int y = 0; y < kWaveRes; ++y) {
            for (int x = 0; x < kWaveRes; ++x) {
                const float u = (static_cast<float>(x) / kWaveRes) * 6.2831853f;
                const float v = (static_cast<float>(y) / kWaveRes) * 6.2831853f;
                float dhdx = std::cos(u * 2.0f + v * 1.0f) * 0.22f + std::cos(u * 5.0f - v * 3.0f) * 0.10f;
                float dhdy = std::sin(v * 3.0f + u * 1.0f) * 0.20f + std::cos(v * 6.0f + u * 2.0f) * 0.09f;
                Vec3 n(-dhdx, -dhdy, 1.0f);
                n = n.Normalized();
                size_t idx = (static_cast<size_t>(y) * kWaveRes + x) * 4;
                waveNormalPixels[idx + 0] = static_cast<uint8_t>(std::clamp((n.x * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f));
                waveNormalPixels[idx + 1] = static_cast<uint8_t>(std::clamp((n.y * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f));
                waveNormalPixels[idx + 2] = static_cast<uint8_t>(std::clamp((n.z * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f));
                waveNormalPixels[idx + 3] = 255;
            }
        }
        CreateTextureAtSlot(SRV_SLOT_WATER_NORMAL, kWaveRes, kWaveRes, waveNormalPixels.data(), false, m_WaterNormalSrvGpu);
    }

    return (m_CubeMesh.VertexCount > 0 && m_FloorMesh.VertexCount > 0 &&
            m_CylinderMesh.VertexCount > 0 && m_SphereMesh.VertexCount > 0);
}

static std::string FindAlbedoTextureForModel(const std::string& modelPath) {
    if (modelPath.empty()) return "";
    std::filesystem::path p(modelPath);
    std::filesystem::path dir = p.parent_path();
    if (!std::filesystem::exists(dir)) return "";

    std::vector<std::filesystem::path> searchDirs = { dir, dir / "textures", dir / "Textures", dir / "tex", dir / "Tex" };
    if (dir.has_parent_path()) {
        searchDirs.push_back(dir.parent_path() / "textures");
    }

    // 1. First priority: files containing 'diff', 'albedo', 'basecolor', 'color', 'col', 'd_1k'
    for (const auto& d : searchDirs) {
        if (!std::filesystem::exists(d) || !std::filesystem::is_directory(d)) continue;
        for (const auto& entry : std::filesystem::directory_iterator(d)) {
            if (!entry.is_regular_file()) continue;
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (ext != ".jpg" && ext != ".png" && ext != ".jpeg" && ext != ".tga" && ext != ".bmp") continue;

            std::string stem = entry.path().stem().string();
            std::string stemLower = stem;
            std::transform(stemLower.begin(), stemLower.end(), stemLower.begin(), ::tolower);

            if (stemLower.find("nor") != std::string::npos || stemLower.find("normal") != std::string::npos ||
                stemLower.find("rough") != std::string::npos || stemLower.find("arm") != std::string::npos ||
                stemLower.find("metal") != std::string::npos || stemLower.find("spec") != std::string::npos ||
                stemLower.find("disp") != std::string::npos || stemLower.find("bump") != std::string::npos) {
                continue;
            }

            if (stemLower.find("diff") != std::string::npos || stemLower.find("albedo") != std::string::npos ||
                stemLower.find("basecolor") != std::string::npos || stemLower.find("color") != std::string::npos ||
                stemLower.find("col") != std::string::npos || stemLower.find("d_1k") != std::string::npos) {
                return entry.path().string();
            }
        }
    }

    // 2. Second pass: any valid image in textures/ that isn't normal/roughness/metallic
    for (const auto& d : searchDirs) {
        if (!std::filesystem::exists(d) || !std::filesystem::is_directory(d)) continue;
        for (const auto& entry : std::filesystem::directory_iterator(d)) {
            if (!entry.is_regular_file()) continue;
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (ext != ".jpg" && ext != ".png" && ext != ".jpeg") continue;

            std::string stem = entry.path().stem().string();
            std::transform(stem.begin(), stem.end(), stem.begin(), ::tolower);
            if (stem.find("nor") == std::string::npos && stem.find("rough") == std::string::npos &&
                stem.find("arm") == std::string::npos && stem.find("metal") == std::string::npos &&
                stem.find("bump") == std::string::npos) {
                return entry.path().string();
            }
        }
    }
    return "";
}

static std::string FindNormalTextureForModel(const std::string& modelPath) {
    if (modelPath.empty()) return "";
    std::filesystem::path p(modelPath);
    std::filesystem::path dir = p.parent_path();
    if (!std::filesystem::exists(dir)) return "";

    std::vector<std::filesystem::path> searchDirs = { dir, dir / "textures", dir / "Textures", dir / "tex", dir / "Tex" };
    if (dir.has_parent_path()) {
        searchDirs.push_back(dir.parent_path() / "textures");
    }

    // 1. First priority: OpenGL / glTF standard normal map (_nor_gl, _normal_gl)
    for (const auto& d : searchDirs) {
        if (!std::filesystem::exists(d) || !std::filesystem::is_directory(d)) continue;
        for (const auto& entry : std::filesystem::directory_iterator(d)) {
            if (!entry.is_regular_file()) continue;
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (ext != ".jpg" && ext != ".png" && ext != ".jpeg" && ext != ".tga" && ext != ".bmp") continue;

            std::string stemLower = entry.path().stem().string();
            std::transform(stemLower.begin(), stemLower.end(), stemLower.begin(), ::tolower);

            if (stemLower.find("nor_gl") != std::string::npos || stemLower.find("normal_gl") != std::string::npos) {
                return entry.path().string();
            }
        }
    }

    // 2. Second priority: standard normal maps
    for (const auto& d : searchDirs) {
        if (!std::filesystem::exists(d) || !std::filesystem::is_directory(d)) continue;
        for (const auto& entry : std::filesystem::directory_iterator(d)) {
            if (!entry.is_regular_file()) continue;
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (ext != ".jpg" && ext != ".png" && ext != ".jpeg" && ext != ".tga" && ext != ".bmp") continue;

            std::string stemLower = entry.path().stem().string();
            std::transform(stemLower.begin(), stemLower.end(), stemLower.begin(), ::tolower);

            if (stemLower.find("nor") != std::string::npos || stemLower.find("normal") != std::string::npos ||
                stemLower.find("norm") != std::string::npos || stemLower.find("nor_dx") != std::string::npos ||
                stemLower.find("_n_1k") != std::string::npos || stemLower.find("_n_2k") != std::string::npos) {
                return entry.path().string();
            }
        }
    }
    return "";
}

static std::string FindArmTextureForModel(const std::string& modelPath) {
    if (modelPath.empty()) return "";
    std::filesystem::path p(modelPath);
    std::filesystem::path dir = p.parent_path();
    if (!std::filesystem::exists(dir)) return "";

    std::vector<std::filesystem::path> searchDirs = { dir, dir / "textures", dir / "Textures", dir / "tex", dir / "Tex" };
    if (dir.has_parent_path()) {
        searchDirs.push_back(dir.parent_path() / "textures");
    }

    // 1. First priority: ARM / ORM packed textures
    for (const auto& d : searchDirs) {
        if (!std::filesystem::exists(d) || !std::filesystem::is_directory(d)) continue;
        for (const auto& entry : std::filesystem::directory_iterator(d)) {
            if (!entry.is_regular_file()) continue;
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (ext != ".jpg" && ext != ".png" && ext != ".jpeg" && ext != ".tga" && ext != ".bmp") continue;

            std::string stemLower = entry.path().stem().string();
            std::transform(stemLower.begin(), stemLower.end(), stemLower.begin(), ::tolower);

            if (stemLower.find("arm") != std::string::npos || stemLower.find("orm") != std::string::npos) {
                return entry.path().string();
            }
        }
    }

    // 2. Second priority: pure roughness or metalness textures
    for (const auto& d : searchDirs) {
        if (!std::filesystem::exists(d) || !std::filesystem::is_directory(d)) continue;
        for (const auto& entry : std::filesystem::directory_iterator(d)) {
            if (!entry.is_regular_file()) continue;
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (ext != ".jpg" && ext != ".png" && ext != ".jpeg" && ext != ".tga" && ext != ".bmp") continue;

            std::string stemLower = entry.path().stem().string();
            std::transform(stemLower.begin(), stemLower.end(), stemLower.begin(), ::tolower);

            if (stemLower.find("rough") != std::string::npos || stemLower.find("rgh") != std::string::npos ||
                stemLower.find("_r_1k") != std::string::npos || stemLower.find("_r_2k") != std::string::npos ||
                stemLower.find("metal") != std::string::npos) {
                return entry.path().string();
            }
        }
    }
    return "";
}

D3D12_GPU_DESCRIPTOR_HANDLE D3D12Device::GetOrCreateCustomTexture(const std::string& modelPath, const std::string& explicitTexPath, D3D12TextureRole role) {
    std::string prefix = (role == D3D12TextureRole::Normal) ? "[NORM]" : ((role == D3D12TextureRole::ARM) ? "[ARM]" : "[ALB]");
    std::string key = !explicitTexPath.empty() ? (prefix + explicitTexPath) : (!modelPath.empty() ? (prefix + modelPath) : "");

    D3D12_GPU_DESCRIPTOR_HANDLE fallbackHandle = (role == D3D12TextureRole::Normal) ? m_DefaultNormalSrvGpu :
        ((role == D3D12TextureRole::ARM) ? m_DefaultArmSrvGpu : m_DefaultWhiteSrvGpu);

    if (key.empty()) return fallbackHandle;

    auto it = m_CustomTextureCache.find(key);
    if (it != m_CustomTextureCache.end()) return it->second;

    std::string texPath = explicitTexPath;
    if (texPath.empty() && !modelPath.empty()) {
        if (role == D3D12TextureRole::Normal) {
            texPath = FindNormalTextureForModel(modelPath);
        } else if (role == D3D12TextureRole::ARM) {
            texPath = FindArmTextureForModel(modelPath);
        } else {
            texPath = FindAlbedoTextureForModel(modelPath);
        }
    }

    if (!texPath.empty() && std::filesystem::exists(texPath)) {
        int tw = 0, th = 0, channels = 0;
        stbi_set_flip_vertically_on_load(0);
        unsigned char* pixels = stbi_load(texPath.c_str(), &tw, &th, &channels, 4);
        if (pixels) {
            // Only Albedo textures should be sRGB format. Normal and ARM (Roughness) maps are linear data!
            bool sRGB = (role == D3D12TextureRole::Albedo);
            uintptr_t handle = CreateUITexture(tw, th, pixels, sRGB);
            stbi_image_free(pixels);
            if (handle != 0) {
                D3D12_GPU_DESCRIPTOR_HANDLE gpuHandle;
                gpuHandle.ptr = handle;
                m_CustomTextureCache[key] = gpuHandle;
                std::cout << "[D3D12 SUCCESS] PBR " << (role == D3D12TextureRole::Normal ? "Normal" : (role == D3D12TextureRole::ARM ? "ARM (Roughness/Metallic)" : "Albedo"))
                          << " Texture Loaded (" << tw << "x" << th << ") for: " << key << std::endl;
                return gpuHandle;
            }
        }
    }

    m_CustomTextureCache[key] = fallbackHandle;
    return fallbackHandle;
}

D3D12MeshBuffer D3D12Device::GetOrCreateCustomMesh(const std::string& modelPath) {
    if (modelPath.empty()) return m_CubeMesh;

    // Promote completed background work to the render-thread cache.
    if (m_CustomMeshLoadFuture.valid() &&
        m_CustomMeshLoadFuture.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        D3D12MeshBuffer loaded = m_CubeMesh;
        try {
            loaded = m_CustomMeshLoadFuture.get();
        } catch (const std::exception& error) {
            std::cerr << "[D3D12 WARNING] Background mesh load failed: " << error.what() << std::endl;
        } catch (...) {
            std::cerr << "[D3D12 WARNING] Background mesh load failed with an unknown error." << std::endl;
        }
        if (!m_CustomMeshLoadingPath.empty()) {
            m_CustomMeshCache[m_CustomMeshLoadingPath] = std::move(loaded);
            m_CustomMeshLoadQueued.erase(m_CustomMeshLoadingPath);
            std::cout << "[D3D12] Mesh ready: " << m_CustomMeshLoadingPath << std::endl;
        }
        m_CustomMeshLoadingPath.clear();
    }

    auto cached = m_CustomMeshCache.find(modelPath);
    if (cached != m_CustomMeshCache.end()) return cached->second;

    // Large demo glTF files can contain tens of megabytes of geometry. Parse and
    // stage only one at a time on a worker so the editor keeps pumping frames.
    if (m_CustomMeshLoadQueued.insert(modelPath).second) {
        m_CustomMeshLoadQueue.push_back(modelPath);
    }
    if (!m_CustomMeshLoadFuture.valid() && !m_CustomMeshLoadQueue.empty()) {
        m_CustomMeshLoadingPath = std::move(m_CustomMeshLoadQueue.front());
        m_CustomMeshLoadQueue.pop_front();
        const std::string path = m_CustomMeshLoadingPath;
        std::cout << "[D3D12] Loading mesh in background: " << path << std::endl;
        try {
            m_CustomMeshLoadFuture = std::async(std::launch::async, [this, path]() {
                try {
                    return LoadCustomMeshFromFile(path);
                } catch (const std::exception& error) {
                    std::cerr << "[D3D12 WARNING] Background mesh load failed for " << path << ": "
                              << error.what() << std::endl;
                    return m_CubeMesh;
                } catch (...) {
                    std::cerr << "[D3D12 WARNING] Background mesh load failed for " << path << std::endl;
                    return m_CubeMesh;
                }
            });
        } catch (const std::exception& error) {
            std::cerr << "[D3D12 WARNING] Could not start mesh loader: " << error.what() << std::endl;
            m_CustomMeshCache[path] = m_CubeMesh;
            m_CustomMeshLoadQueued.erase(path);
            m_CustomMeshLoadingPath.clear();
        }
    }
    return m_CubeMesh;
}

D3D12MeshBuffer D3D12Device::LoadCustomMeshFromFile(const std::string& modelPath) {
    std::string extension = std::filesystem::path(modelPath).extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    if (extension == ".gltf" || extension == ".glb") {
        cgltf_options options = {};
        cgltf_data* data = nullptr;
        cgltf_result result = cgltf_parse_file(&options, modelPath.c_str(), &data);
        if (result != cgltf_result_success || !data) {
            std::cerr << "[D3D12 WARNING] Failed to parse glTF mesh: " << modelPath << std::endl;
            if (data) cgltf_free(data);
            return m_CubeMesh;
        }

        result = cgltf_load_buffers(&options, data, modelPath.c_str());
        if (result != cgltf_result_success) {
            std::cerr << "[D3D12 WARNING] Failed to load glTF buffers: " << modelPath << std::endl;
            cgltf_free(data);
            return m_CubeMesh;
        }

        std::vector<Vertex3D> gltfVertices;
        std::vector<uint32_t> gltfIndices;
        for (cgltf_size meshIndex = 0; meshIndex < data->meshes_count; ++meshIndex) {
            const cgltf_mesh& sourceMesh = data->meshes[meshIndex];
            for (cgltf_size primitiveIndex = 0; primitiveIndex < sourceMesh.primitives_count; ++primitiveIndex) {
                const cgltf_primitive& primitive = sourceMesh.primitives[primitiveIndex];
                if (primitive.type != cgltf_primitive_type_triangles) continue;

                const cgltf_accessor* positions = nullptr;
                const cgltf_accessor* normals = nullptr;
                const cgltf_accessor* texCoords = nullptr;
                for (cgltf_size attributeIndex = 0; attributeIndex < primitive.attributes_count; ++attributeIndex) {
                    const cgltf_attribute& attribute = primitive.attributes[attributeIndex];
                    if (attribute.type == cgltf_attribute_type_position) positions = attribute.data;
                    else if (attribute.type == cgltf_attribute_type_normal) normals = attribute.data;
                    else if (attribute.type == cgltf_attribute_type_texcoord && attribute.index == 0) texCoords = attribute.data;
                }
                if (!positions || positions->count == 0 || positions->count > std::numeric_limits<uint32_t>::max() - gltfVertices.size()) continue;

                const uint32_t vertexBase = static_cast<uint32_t>(gltfVertices.size());
                const size_t vertexCount = static_cast<size_t>(positions->count);
                gltfVertices.resize(gltfVertices.size() + vertexCount);
                for (cgltf_size vertexIndex = 0; vertexIndex < positions->count; ++vertexIndex) {
                    Vertex3D& vertex = gltfVertices[vertexBase + vertexIndex];
                    float position[3] = { 0.0f, 0.0f, 0.0f };
                    if (!cgltf_accessor_read_float(positions, vertexIndex, position, 3)) continue;
                    vertex.px = position[0];
                    vertex.py = position[1];
                    vertex.pz = position[2];
                    if (normals) {
                        float normal[3] = { 0.0f, 1.0f, 0.0f };
                        if (cgltf_accessor_read_float(normals, vertexIndex, normal, 3)) {
                            Vec3 n(normal[0], normal[1], normal[2]);
                            n = n.Normalized();
                            vertex.nx = n.x; vertex.ny = n.y; vertex.nz = n.z;
                        }
                    } else {
                        vertex.ny = 1.0f;
                    }
                    if (texCoords) {
                        float uv[2] = { 0.0f, 0.0f };
                        if (cgltf_accessor_read_float(texCoords, vertexIndex, uv, 2)) {
                            vertex.u = uv[0]; vertex.v = uv[1];
                        }
                    } else {
                        vertex.u = vertex.px; vertex.v = vertex.pz;
                    }
                }

                const size_t primitiveIndexCount = primitive.indices ?
                    static_cast<size_t>(primitive.indices->count) : vertexCount;
                const size_t usableIndexCount = primitiveIndexCount - primitiveIndexCount % 3;
                for (size_t index = 0; index < usableIndexCount; ++index) {
                    const size_t localIndex = primitive.indices ?
                        cgltf_accessor_read_index(primitive.indices, index) : index;
                    if (localIndex < vertexCount) gltfIndices.push_back(vertexBase + static_cast<uint32_t>(localIndex));
                }
            }
        }
        cgltf_free(data);

        if (gltfVertices.empty() || gltfIndices.empty()) {
            std::cerr << "[D3D12 WARNING] glTF mesh had no triangle geometry: " << modelPath << std::endl;
            return m_CubeMesh;
        }
        D3D12MeshBuffer mesh = CreateMeshBuffer(gltfVertices.data(), gltfVertices.size() * sizeof(Vertex3D),
            sizeof(Vertex3D), gltfIndices.data(), static_cast<uint32_t>(gltfIndices.size()));
        if (mesh.VertexCount == 0 || mesh.IndexCount == 0) return m_CubeMesh;
        std::cout << "[D3D12] Parsed glTF mesh: " << modelPath << " (" << mesh.IndexCount / 3 << " triangles)." << std::endl;
        return mesh;
    }

    if (extension == ".fbx") {
        ufbx_load_opts options = {};
        options.target_axes = ufbx_axes_right_handed_y_up;
        options.target_unit_meters = 1.0f;
        options.generate_missing_normals = true;
        ufbx_error error = {};
        ufbx_scene* scene = ufbx_load_file(modelPath.c_str(), &options, &error);
        if (!scene) {
            std::cerr << "[D3D12 WARNING] Failed to load FBX model: " << modelPath << " ("
                      << error.description.data << ")." << std::endl;
            return m_CubeMesh;
        }

        std::vector<Vertex3D> fbxVertices;
        for (size_t meshIndex = 0; meshIndex < scene->meshes.count; ++meshIndex) {
            ufbx_mesh* mesh = scene->meshes.data[meshIndex];
            if (!mesh || mesh->num_triangles == 0) continue;
            ufbx_node* meshNode = mesh->instances.count > 0 ? mesh->instances.data[0] : nullptr;
            const bool hasSkin = mesh->skin_deformers.count > 0;
            std::vector<uint32_t> triangleIndices(mesh->max_face_triangles * 3 + 1);
            for (size_t faceIndex = 0; faceIndex < mesh->faces.count; ++faceIndex) {
                const ufbx_face face = mesh->faces.data[faceIndex];
                if (face.num_indices < 3) continue;
                const uint32_t triangleCount = ufbx_triangulate_face(
                    triangleIndices.data(), triangleIndices.size(), mesh, face);
                for (uint32_t corner = 0; corner < triangleCount * 3; ++corner) {
                    const uint32_t vertexIndex = triangleIndices[corner];
                    Vertex3D vertex = {};
                    ufbx_vec3 position = ufbx_get_vertex_vec3(&mesh->vertex_position, vertexIndex);
                    if (meshNode && !hasSkin) position = ufbx_transform_position(&meshNode->geometry_to_world, position);
                    vertex.px = static_cast<float>(position.x);
                    vertex.py = static_cast<float>(position.y);
                    vertex.pz = static_cast<float>(position.z);
                    if (mesh->vertex_normal.exists) {
                        ufbx_vec3 normal = ufbx_get_vertex_vec3(&mesh->vertex_normal, vertexIndex);
                        if (meshNode && !hasSkin) normal = ufbx_transform_direction(&meshNode->geometry_to_world, normal);
                        Vec3 normalized(static_cast<float>(normal.x), static_cast<float>(normal.y), static_cast<float>(normal.z));
                        normalized = normalized.Normalized();
                        vertex.nx = normalized.x;
                        vertex.ny = normalized.y;
                        vertex.nz = normalized.z;
                    } else {
                        vertex.ny = 1.0f;
                    }
                    if (mesh->vertex_uv.exists) {
                        const ufbx_vec2 uv = ufbx_get_vertex_vec2(&mesh->vertex_uv, vertexIndex);
                        vertex.u = static_cast<float>(uv.x);
                        vertex.v = static_cast<float>(uv.y);
                    } else {
                        vertex.u = vertex.px;
                        vertex.v = vertex.pz;
                    }
                    fbxVertices.push_back(vertex);
                }
            }
        }
        ufbx_free_scene(scene);

        if (fbxVertices.empty()) {
            std::cerr << "[D3D12 WARNING] FBX contained no renderable triangles: " << modelPath << std::endl;
            return m_CubeMesh;
        }
        D3D12MeshBuffer mesh = CreateMeshBuffer(
            fbxVertices.data(), fbxVertices.size() * sizeof(Vertex3D), sizeof(Vertex3D));
        std::cout << "[D3D12 SUCCESS] Cached FBX model: " << modelPath << " ("
                  << fbxVertices.size() / 3 << " triangles)." << std::endl;
        return mesh;
    }

    std::ifstream file(modelPath);
    if (!file.is_open()) {
        std::cerr << "[D3D12 WARNING] Could not open model file: " << modelPath << ", fallback to cube." << std::endl;
        return m_CubeMesh;
    }

    std::vector<Vec3> positions;
    std::vector<Vec2> uvs;
    std::vector<Vec3> normals;
    std::vector<Vertex3D> vertices;

    struct FaceVertex {
        int p = 0, t = 0, n = 0;
    };

    auto parseFaceToken = [](const std::string& token) -> FaceVertex {
        FaceVertex fv;
        size_t slash1 = token.find('/');
        if (slash1 == std::string::npos) {
            try { fv.p = std::stoi(token); } catch (...) {}
            return fv;
        }
        try { fv.p = std::stoi(token.substr(0, slash1)); } catch (...) {}

        size_t slash2 = token.find('/', slash1 + 1);
        if (slash2 == std::string::npos) {
            std::string tStr = token.substr(slash1 + 1);
            if (!tStr.empty()) {
                try { fv.t = std::stoi(tStr); } catch (...) {}
            }
            return fv;
        }

        std::string tStr = token.substr(slash1 + 1, slash2 - slash1 - 1);
        if (!tStr.empty()) {
            try { fv.t = std::stoi(tStr); } catch (...) {}
        }
        std::string nStr = token.substr(slash2 + 1);
        if (!nStr.empty()) {
            try { fv.n = std::stoi(nStr); } catch (...) {}
        }
        return fv;
    };

    auto resolve = [](int idx, size_t count) -> int {
        if (idx > 0) return idx - 1;
        if (idx < 0) return static_cast<int>(count) + idx;
        return -1;
    };

    std::string line;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;

        std::stringstream ss(line);
        std::string prefix;
        ss >> prefix;

        if (prefix == "v") {
            Vec3 pos;
            ss >> pos.x >> pos.y >> pos.z;
            positions.push_back(pos);
        } else if (prefix == "vt") {
            Vec2 uv;
            ss >> uv.x >> uv.y;
            uvs.push_back(uv);
        } else if (prefix == "vn") {
            Vec3 norm;
            ss >> norm.x >> norm.y >> norm.z;
            normals.push_back(norm);
        } else if (prefix == "f") {
            std::vector<FaceVertex> faceVerts;
            std::string token;
            while (ss >> token) {
                faceVerts.push_back(parseFaceToken(token));
            }
            if (faceVerts.size() < 3) continue;

            for (size_t i = 1; i + 1 < faceVerts.size(); ++i) {
                FaceVertex tri[3] = { faceVerts[0], faceVerts[i], faceVerts[i + 1] };
                for (int j = 0; j < 3; ++j) {
                    Vertex3D v = {};
                    int pIdx = resolve(tri[j].p, positions.size());
                    if (pIdx >= 0 && pIdx < static_cast<int>(positions.size())) {
                        v.px = positions[pIdx].x;
                        v.py = positions[pIdx].y;
                        v.pz = positions[pIdx].z;
                    }
                    int nIdx = resolve(tri[j].n, normals.size());
                    if (nIdx >= 0 && nIdx < static_cast<int>(normals.size())) {
                        v.nx = normals[nIdx].x;
                        v.ny = normals[nIdx].y;
                        v.nz = normals[nIdx].z;
                    } else {
                        v.ny = 1.0f;
                    }
                    int tIdx = resolve(tri[j].t, uvs.size());
                    if (tIdx >= 0 && tIdx < static_cast<int>(uvs.size())) {
                        v.u = uvs[tIdx].x;
                        v.v = uvs[tIdx].y;
                    }
                    vertices.push_back(v);
                }
            }
        }
    }

    if (normals.empty() && vertices.size() >= 3) {
        for (size_t i = 0; i + 2 < vertices.size(); i += 3) {
            Vec3 p0(vertices[i].px, vertices[i].py, vertices[i].pz);
            Vec3 p1(vertices[i + 1].px, vertices[i + 1].py, vertices[i + 1].pz);
            Vec3 p2(vertices[i + 2].px, vertices[i + 2].py, vertices[i + 2].pz);
            Vec3 norm = Vec3::Cross(p1 - p0, p2 - p0).Normalized();
            for (size_t k = 0; k < 3; ++k) {
                vertices[i + k].nx = norm.x;
                vertices[i + k].ny = norm.y;
                vertices[i + k].nz = norm.z;
            }
        }
    }

    if (vertices.empty()) {
        std::cerr << "[D3D12 WARNING] Model had no valid geometry: " << modelPath << ", fallback to cube." << std::endl;
        return m_CubeMesh;
    }

    D3D12MeshBuffer mesh = CreateMeshBuffer(vertices.data(), vertices.size() * sizeof(Vertex3D), sizeof(Vertex3D));
    std::cout << "[D3D12 SUCCESS] Cached Custom 3D Model: " << modelPath << " (" << vertices.size() / 3 << " Tris, "
              << vertices.size() << " Vertices) in GPU Memory." << std::endl;
    return mesh;
}

uintptr_t D3D12Device::CreateUITexture(int width, int height, const uint8_t* rgbaPixels, bool sRGB) {
    if (!m_Device || !m_CommandQueue || !m_SrvHeap || !rgbaPixels || width <= 0 || height <= 0 ||
        m_NextUITextureDescriptor >= MAX_UI_TEXTURES) {
        return 0;
    }

    D3D12_GPU_DESCRIPTOR_HANDLE gpu = {};
    CreateTextureAtSlot(m_NextUITextureDescriptor, width, height, rgbaPixels, sRGB, gpu);
    if (gpu.ptr != 0) {
        ++m_NextUITextureDescriptor;
    }
    return static_cast<uintptr_t>(gpu.ptr);
}

void D3D12Device::CreateTextureAtSlot(
    uint32_t descriptorSlot,
    int width,
    int height,
    const uint8_t* rgbaPixels,
    bool sRGB,
    D3D12_GPU_DESCRIPTOR_HANDLE& outGpuHandle) {
    outGpuHandle = {};
    if (!m_Device || !m_CommandQueue || !m_SrvHeap || !rgbaPixels || width <= 0 || height <= 0 ||
        descriptorSlot >= MAX_UI_TEXTURES) {
        return;
    }

    // Determine mip levels: generate full mip chain for textures larger than 4x4
    UINT mipLevels = 1;
    if (width > 4 && height > 4) {
        UINT maxDim = static_cast<UINT>(std::max(width, height));
        mipLevels = 1 + static_cast<UINT>(std::floor(std::log2(static_cast<double>(maxDim))));
    }

    D3D12_RESOURCE_DESC textureDesc = {};
    textureDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    textureDesc.Width = static_cast<UINT64>(width);
    textureDesc.Height = static_cast<UINT>(height);
    textureDesc.DepthOrArraySize = 1;
    textureDesc.MipLevels = static_cast<UINT16>(mipLevels);
    textureDesc.Format = sRGB ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
    textureDesc.SampleDesc.Count = 1;
    textureDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;

    Microsoft::WRL::ComPtr<ID3D12Resource> texture;
    std::shared_ptr<void> textureAlloc;
    if (!AllocateD3D12Resource(D3D12_HEAP_TYPE_DEFAULT, textureDesc, D3D12_RESOURCE_STATE_COPY_DEST,
                               nullptr, texture, textureAlloc)) {
        return;
    }

    std::vector<D3D12_PLACED_SUBRESOURCE_FOOTPRINT> layouts(mipLevels);
    std::vector<UINT> numRows(mipLevels);
    std::vector<UINT64> rowSizesInBytes(mipLevels);
    UINT64 uploadBytes = 0;
    m_Device->GetCopyableFootprints(&textureDesc, 0, mipLevels, 0, layouts.data(), numRows.data(), rowSizesInBytes.data(), &uploadBytes);
    if (uploadBytes == 0) return;

    D3D12_RESOURCE_DESC uploadDesc = {};
    uploadDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    uploadDesc.Alignment = 0;
    uploadDesc.Width = uploadBytes;
    uploadDesc.Height = 1;
    uploadDesc.DepthOrArraySize = 1;
    uploadDesc.MipLevels = 1;
    uploadDesc.Format = DXGI_FORMAT_UNKNOWN;
    uploadDesc.SampleDesc.Count = 1;
    uploadDesc.SampleDesc.Quality = 0;
    uploadDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    uploadDesc.Flags = D3D12_RESOURCE_FLAG_NONE;
    Microsoft::WRL::ComPtr<ID3D12Resource> uploadBuffer;
    std::shared_ptr<void> uploadAlloc;
    if (!AllocateD3D12Resource(D3D12_HEAP_TYPE_UPLOAD, uploadDesc, D3D12_RESOURCE_STATE_GENERIC_READ,
                               nullptr, uploadBuffer, uploadAlloc)) {
        return;
    }

    uint8_t* mapped = nullptr;
    D3D12_RANGE noRead = { 0, 0 };
    HRESULT hr = uploadBuffer->Map(0, &noRead, reinterpret_cast<void**>(&mapped));
    if (FAILED(hr) || !mapped) return;

    std::vector<uint8_t> prevMipPixels;
    UINT curW = static_cast<UINT>(width);
    UINT curH = static_cast<UINT>(height);

    for (UINT m = 0; m < mipLevels; ++m) {
        const uint8_t* srcPixels = nullptr;
        std::vector<uint8_t> currentMipPixels;

        if (m == 0) {
            srcPixels = rgbaPixels;
            if (mipLevels > 1) {
                prevMipPixels.assign(rgbaPixels, rgbaPixels + (static_cast<size_t>(width) * height * 4));
            }
        } else {
            UINT nextW = std::max(1u, curW / 2);
            UINT nextH = std::max(1u, curH / 2);
            currentMipPixels.resize(static_cast<size_t>(nextW) * nextH * 4);

            for (UINT y = 0; y < nextH; ++y) {
                for (UINT x = 0; x < nextW; ++x) {
                    UINT srcX0 = x * 2;
                    UINT srcY0 = y * 2;
                    UINT srcX1 = std::min(srcX0 + 1, curW - 1);
                    UINT srcY1 = std::min(srcY0 + 1, curH - 1);

                    const uint8_t* p00 = &prevMipPixels[(srcY0 * curW + srcX0) * 4];
                    const uint8_t* p10 = &prevMipPixels[(srcY0 * curW + srcX1) * 4];
                    const uint8_t* p01 = &prevMipPixels[(srcY1 * curW + srcX0) * 4];
                    const uint8_t* p11 = &prevMipPixels[(srcY1 * curW + srcX1) * 4];

                    uint8_t* dst = &currentMipPixels[(y * nextW + x) * 4];
                    for (int c = 0; c < 4; ++c) {
                        uint32_t sum = static_cast<uint32_t>(p00[c]) + static_cast<uint32_t>(p10[c]) +
                                       static_cast<uint32_t>(p01[c]) + static_cast<uint32_t>(p11[c]);
                        dst[c] = static_cast<uint8_t>((sum + 2) / 4);
                    }
                }
            }

            curW = nextW;
            curH = nextH;
            srcPixels = currentMipPixels.data();
            prevMipPixels = std::move(currentMipPixels);
        }

        for (UINT row = 0; row < numRows[m]; ++row) {
            std::memcpy(mapped + layouts[m].Offset + static_cast<size_t>(row) * layouts[m].Footprint.RowPitch,
                        srcPixels + static_cast<size_t>(row) * curW * 4,
                        static_cast<size_t>(rowSizesInBytes[m]));
        }
    }
    uploadBuffer->Unmap(0, nullptr);

    Microsoft::WRL::ComPtr<ID3D12CommandAllocator> allocator;
    hr = m_Device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator));
    if (FAILED(hr)) return;
    Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> commandList;
    hr = m_Device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr,
                                    IID_PPV_ARGS(&commandList));
    if (FAILED(hr)) return;

    for (UINT m = 0; m < mipLevels; ++m) {
        D3D12_TEXTURE_COPY_LOCATION dst = {};
        dst.pResource = texture.Get();
        dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dst.SubresourceIndex = m;
        D3D12_TEXTURE_COPY_LOCATION src = {};
        src.pResource = uploadBuffer.Get();
        src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        src.PlacedFootprint = layouts[m];
        commandList->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    }

    D3D12_RESOURCE_BARRIER barrier = {};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = texture.Get();
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    commandList->ResourceBarrier(1, &barrier);
    if (FAILED(commandList->Close())) return;

    Microsoft::WRL::ComPtr<ID3D12Fence> uploadFence;
    hr = m_Device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&uploadFence));
    if (FAILED(hr)) return;
    HANDLE completionEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);
    if (!completionEvent) return;
    ID3D12CommandList* lists[] = { commandList.Get() };
    m_CommandQueue->ExecuteCommandLists(1, lists);
    hr = m_CommandQueue->Signal(uploadFence.Get(), 1);
    if (SUCCEEDED(hr) && uploadFence->GetCompletedValue() < 1) {
        hr = uploadFence->SetEventOnCompletion(1, completionEvent);
        if (SUCCEEDED(hr)) WaitForSingleObject(completionEvent, INFINITE);
    }
    CloseHandle(completionEvent);
    if (FAILED(hr)) return;

    D3D12_SHADER_RESOURCE_VIEW_DESC srv = {};
    srv.Format = textureDesc.Format;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv.Texture2D.MipLevels = mipLevels;
    D3D12_CPU_DESCRIPTOR_HANDLE cpu = m_SrvHeap->GetCPUDescriptorHandleForHeapStart();
    cpu.ptr += static_cast<SIZE_T>(descriptorSlot) * m_SrvDescriptorSize;
    m_Device->CreateShaderResourceView(texture.Get(), &srv, cpu);

    D3D12_GPU_DESCRIPTOR_HANDLE gpu = m_SrvHeap->GetGPUDescriptorHandleForHeapStart();
    gpu.ptr += static_cast<UINT64>(descriptorSlot) * m_SrvDescriptorSize;
    m_UITextures.push_back(std::move(texture));
    m_UITextureAllocations.push_back(std::move(textureAlloc));
    outGpuHandle = gpu;
}

void D3D12Device::SetTerrain(::Hela::Terrain* terrain) noexcept {
    if (m_Terrain == terrain) return;
    m_Terrain = terrain;
    m_TerrainMeshRevision = std::numeric_limits<uint64_t>::max();
}

void D3D12Device::SpawnHitSparks(const Vec3& pos, const Vec3& normal, const Vec4& color, int count) {
    int spawned = 0;
    for (auto& spark : m_Sparks) {
        if (!spark.Active) {
            spark.Active = true;
            spark.Position = pos + normal * 0.04f;

            float speed = 4.2f + static_cast<float>(rand() % 100) * 0.045f;
            Vec3 spread = Vec3(
                (static_cast<float>(rand() % 100) - 50.0f) * 0.020f,
                (static_cast<float>(rand() % 100) - 15.0f) * 0.020f,
                (static_cast<float>(rand() % 100) - 50.0f) * 0.020f
            );
            Vec3 dir = (normal + spread).Normalized();
            spark.Velocity = dir * speed;
            spark.Life = 0.32f + static_cast<float>(rand() % 100) * 0.0022f;
            spark.MaxLife = spark.Life;
            spark.Color = color;
            spark.Size = 0.038f + static_cast<float>(rand() % 100) * 0.0003f;

            spawned++;
            if (spawned >= count) break;
        }
    }
}

bool D3D12Device::InitImGuiBackend() {
    if (!m_Initialized || !m_Device || !m_SrvHeap) return false;
    if (m_ImGuiInitialized) return true;
    D3D12_CPU_DESCRIPTOR_HANDLE fontCpu = m_SrvHeap->GetCPUDescriptorHandleForHeapStart();
    D3D12_GPU_DESCRIPTOR_HANDLE fontGpu = m_SrvHeap->GetGPUDescriptorHandleForHeapStart();
    if (!ImGui_ImplDX12_Init(m_Device.Get(), FRAME_COUNT, DXGI_FORMAT_R8G8B8A8_UNORM, m_SrvHeap.Get(), fontCpu, fontGpu)) {
        return false;
    }
    m_ImGuiInitialized = true;
    return true;
}

void D3D12Device::RenderUI() {
    if (!m_Initialized || !m_ImGuiInitialized || !m_CommandList || !m_SrvHeap) return;

    ImDrawData* drawData = ImGui::GetDrawData();
    if (!drawData) return;

    ID3D12DescriptorHeap* heaps[] = { m_SrvHeap.Get() };
    m_CommandList->SetDescriptorHeaps(1, heaps);
    ImGui_ImplDX12_RenderDrawData(drawData, m_CommandList.Get());
}

} // namespace Hela::RHI::D3D12
