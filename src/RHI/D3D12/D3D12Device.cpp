#include "D3D12Device.h"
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
    if (!CreateShadowMap()) return false;
    if (!CreateConstantBuffers()) return false;
    if (!CreateRootSignatureAndPipelines()) return false;
    if (!CreateSkyboxPipeline()) return false;
    if (!CreatePrimitiveMeshes()) return false;
    if (!CreateCommandListAndSync()) return false;

    m_Initialized = true;
    std::cout << "[D3D12 SUCCESS] DirectX 12 Device initialized successfully on " << m_Caps.DeviceName << " ("
              << (m_Caps.DedicatedVideoMemory / (1024 * 1024)) << " MB VRAM)!" << std::endl;
    return true;
}

void D3D12Device::Shutdown() {
    if (!m_Initialized) return;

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

    WaitForPreviousFrame();

    for (uint32_t i = 0; i < FRAME_COUNT; ++i) {
        if (m_SceneConstantBuffer[i]) {
            m_SceneConstantBuffer[i]->Unmap(0, nullptr);
            m_SceneConstantBuffer[i].Reset();
            m_SceneConstantBufferMapped[i] = nullptr;
        }
        if (m_ObjectConstantBuffer[i]) {
            m_ObjectConstantBuffer[i]->Unmap(0, nullptr);
            m_ObjectConstantBuffer[i].Reset();
            m_ObjectConstantBufferMapped[i] = nullptr;
        }
        m_RenderTargets[i].Reset();
        m_CommandAllocators[i].Reset();
    }

    for (auto& [path, mesh] : m_CustomMeshCache) {
        mesh.VertexBuffer.Reset();
        mesh.IndexBuffer.Reset();
    }
    m_CustomMeshCache.clear();
    m_RetiredTerrainMeshes.clear();
    m_TerrainMesh = {};
    m_Terrain = nullptr;
    m_TerrainMeshRevision = 0;
    m_UITextures.clear();
    m_NextUITextureDescriptor = 2;

    m_CylinderMesh.VertexBuffer.Reset();
    m_CylinderMesh.IndexBuffer.Reset();
    m_SphereMesh.VertexBuffer.Reset();
    m_SphereMesh.IndexBuffer.Reset();
    m_FloorMesh.VertexBuffer.Reset();
    m_FloorMesh.IndexBuffer.Reset();
    m_CubeMesh.VertexBuffer.Reset();
    m_CubeMesh.IndexBuffer.Reset();

    m_SkyboxPSO.Reset();
    m_SkyboxRootSig.Reset();
    m_ShadowPSO.Reset();
    m_ShadowRootSig.Reset();
    m_ShadowMap.Reset();
    m_PbrPSO.Reset();
    m_RootSignature.Reset();
    m_DepthStencilBuffer.Reset();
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
    // 1. Render Target Views (RTV)
    D3D12_DESCRIPTOR_HEAP_DESC rtvHeapDesc = {};
    rtvHeapDesc.NumDescriptors = FRAME_COUNT;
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
    if (!m_Initialized) return;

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

    // Clear Render Target to Daytime Atmospheric Sky Blue (#85B3EB)
    const float clearColor[4] = { 0.52f, 0.70f, 0.92f, 1.0f };
    m_CommandList->ClearRenderTargetView(rtvHandle, clearColor, 0, nullptr);
    m_CommandList->ClearDepthStencilView(dsvHandle, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
}

void D3D12Device::EndFrame() {
    if (!m_Initialized) return;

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

    // Present swap chain buffer with 60 FPS V-Sync
    m_SwapChain->Present(1, 0);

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
    if (!m_Initialized || (width == m_Width && height == m_Height) || width == 0 || height == 0) return;

    WaitForPreviousFrame();

    for (uint32_t i = 0; i < FRAME_COUNT; ++i) {
        m_RenderTargets[i].Reset();
    }
    m_DepthStencilBuffer.Reset();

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

    std::cout << "[D3D12] SwapChain and Depth-Stencil resized to " << width << "x" << height << "." << std::endl;
}

bool D3D12Device::CreateDepthStencilBuffer(uint32_t width, uint32_t height) {
    if (width == 0 || height == 0) return false;

    D3D12_HEAP_PROPERTIES heapProps = {};
    heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;

    D3D12_RESOURCE_DESC depthDesc = {};
    depthDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    depthDesc.Width = width;
    depthDesc.Height = height;
    depthDesc.DepthOrArraySize = 1;
    depthDesc.MipLevels = 1;
    depthDesc.Format = DXGI_FORMAT_D32_FLOAT;
    depthDesc.SampleDesc.Count = 1;
    depthDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

    D3D12_CLEAR_VALUE clearVal = {};
    clearVal.Format = DXGI_FORMAT_D32_FLOAT;
    clearVal.DepthStencil.Depth = 1.0f;
    clearVal.DepthStencil.Stencil = 0;

    HRESULT hr = m_Device->CreateCommittedResource(
        &heapProps,
        D3D12_HEAP_FLAG_NONE,
        &depthDesc,
        D3D12_RESOURCE_STATE_DEPTH_WRITE,
        &clearVal,
        IID_PPV_ARGS(&m_DepthStencilBuffer)
    );

    if (FAILED(hr)) {
        std::cerr << "[D3D12 ERROR] Failed to create Depth-Stencil Committed Resource! HRESULT: " << hr << std::endl;
        return false;
    }

    D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc = {};
    dsvDesc.Format = DXGI_FORMAT_D32_FLOAT;
    dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
    dsvDesc.Flags = D3D12_DSV_FLAG_NONE;

    D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = m_DsvHeap->GetCPUDescriptorHandleForHeapStart();
    m_Device->CreateDepthStencilView(m_DepthStencilBuffer.Get(), &dsvDesc, dsvHandle);

    std::cout << "[D3D12] Depth Stencil buffer created (DXGI_FORMAT_D32_FLOAT, " << width << "x" << height << ")." << std::endl;
    return true;
}

bool D3D12Device::CreateShadowMap() {
    D3D12_HEAP_PROPERTIES heapProps = {};
    heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;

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

    HRESULT hr = m_Device->CreateCommittedResource(
        &heapProps,
        D3D12_HEAP_FLAG_NONE,
        &shadowDesc,
        D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
        &clearVal,
        IID_PPV_ARGS(&m_ShadowMap)
    );

    if (FAILED(hr)) {
        std::cerr << "[D3D12 ERROR] Failed to create Shadow Map Resource! HRESULT: " << hr << std::endl;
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
    srvCpu.ptr += 1 * m_SrvDescriptorSize;
    m_Device->CreateShaderResourceView(m_ShadowMap.Get(), &srvDesc, srvCpu);

    m_ShadowSrvGpu = m_SrvHeap->GetGPUDescriptorHandleForHeapStart();
    m_ShadowSrvGpu.ptr += 1 * m_SrvDescriptorSize;

    std::cout << "[D3D12 SUCCESS] Directional Cascaded Shadow Map created (2048x2048 DXGI_FORMAT_D32_FLOAT, DSV[1], SRV[1])!" << std::endl;
    return true;
}

bool D3D12Device::CreateConstantBuffers() {
    D3D12_HEAP_PROPERTIES uploadHeap = {};
    uploadHeap.Type = D3D12_HEAP_TYPE_UPLOAD;

    D3D12_RESOURCE_DESC sceneDesc = {};
    sceneDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    sceneDesc.Width = sizeof(D3D12SceneConstants);
    sceneDesc.Height = 1;
    sceneDesc.DepthOrArraySize = 1;
    sceneDesc.MipLevels = 1;
    sceneDesc.Format = DXGI_FORMAT_UNKNOWN;
    sceneDesc.SampleDesc.Count = 1;
    sceneDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

    D3D12_RESOURCE_DESC objDesc = sceneDesc;
    objDesc.Width = MAX_D3D12_OBJECTS * sizeof(D3D12ObjectConstants);

    D3D12_RANGE readRange = { 0, 0 };

    for (uint32_t i = 0; i < FRAME_COUNT; ++i) {
        HRESULT hr = m_Device->CreateCommittedResource(
            &uploadHeap,
            D3D12_HEAP_FLAG_NONE,
            &sceneDesc,
            D3D12_RESOURCE_STATE_GENERIC_READ,
            nullptr,
            IID_PPV_ARGS(&m_SceneConstantBuffer[i])
        );
        if (FAILED(hr)) {
            std::cerr << "[D3D12 ERROR] Failed to create Scene Constant Buffer " << i << "!" << std::endl;
            return false;
        }
        m_SceneConstantBuffer[i]->Map(0, &readRange, &m_SceneConstantBufferMapped[i]);

        hr = m_Device->CreateCommittedResource(
            &uploadHeap,
            D3D12_HEAP_FLAG_NONE,
            &objDesc,
            D3D12_RESOURCE_STATE_GENERIC_READ,
            nullptr,
            IID_PPV_ARGS(&m_ObjectConstantBuffer[i])
        );
        if (FAILED(hr)) {
            std::cerr << "[D3D12 ERROR] Failed to create Object Constant Buffer " << i << "!" << std::endl;
            return false;
        }
        m_ObjectConstantBuffer[i]->Map(0, &readRange, &m_ObjectConstantBufferMapped[i]);
    }

    std::cout << "[D3D12] Upload Constant Buffers created (Capacity: " << MAX_D3D12_OBJECTS << " objects/frame)." << std::endl;
    return true;
}

bool D3D12Device::CreateRootSignatureAndPipelines() {
    typedef HRESULT (WINAPI* PFN_D3D12SerializeRootSignature)(
        const D3D12_ROOT_SIGNATURE_DESC*,
        D3D_ROOT_SIGNATURE_VERSION,
        ID3DBlob**,
        ID3DBlob**
    );
    static PFN_D3D12SerializeRootSignature s_SerializeRootSigFn = nullptr;
    if (!s_SerializeRootSigFn) {
        HMODULE hD3D12 = GetModuleHandleA("d3d12.dll");
        if (!hD3D12) hD3D12 = LoadLibraryA("d3d12.dll");
        if (hD3D12) {
            s_SerializeRootSigFn = (PFN_D3D12SerializeRootSignature)GetProcAddress(hD3D12, "D3D12SerializeRootSignature");
        }
    }

    auto createRootSig = [&](const D3D12_ROOT_SIGNATURE_DESC& desc, Microsoft::WRL::ComPtr<ID3D12RootSignature>& outSig) -> bool {
        Microsoft::WRL::ComPtr<ID3DBlob> blob, errBlob;
        HRESULT hr = E_FAIL;
        if (s_SerializeRootSigFn) {
            hr = s_SerializeRootSigFn(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &errBlob);
        } else {
            hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &errBlob);
        }
        if (FAILED(hr)) {
            if (errBlob) std::cerr << "[D3D12 ERROR] Root Signature Serialization failed: " << (char*)errBlob->GetBufferPointer() << std::endl;
            return false;
        }
        hr = m_Device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&outSig));
        return SUCCEEDED(hr);
    };

    D3D12_INPUT_ELEMENT_DESC inputElementDescs[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 32, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
    };

    // -------------------------------------------------------------------------
    // 1. Directional Cascaded Shadow Map Pipeline (2048x2048 Depth-Only)
    // -------------------------------------------------------------------------
    {
        D3D12_ROOT_PARAMETER shadowParams[2] = {};
        shadowParams[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        shadowParams[0].Descriptor.ShaderRegister = 0; // b0 SceneConstants
        shadowParams[0].Descriptor.RegisterSpace = 0;
        shadowParams[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;

        shadowParams[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        shadowParams[1].Descriptor.ShaderRegister = 1; // b1 ObjectConstants
        shadowParams[1].Descriptor.RegisterSpace = 0;
        shadowParams[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;

        D3D12_ROOT_SIGNATURE_DESC shadowSigDesc = {};
        shadowSigDesc.NumParameters = 2;
        shadowSigDesc.pParameters = shadowParams;
        shadowSigDesc.NumStaticSamplers = 0;
        shadowSigDesc.pStaticSamplers = nullptr;
        shadowSigDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

        if (!createRootSig(shadowSigDesc, m_ShadowRootSig)) {
            std::cerr << "[D3D12 ERROR] Failed to create Shadow Root Signature!" << std::endl;
            return false;
        }

        static const char* s_ShadowShaderHLSL = R"hlsl(
struct PointLight {
    float3 Position;
    float Intensity;
    float3 Color;
    float Radius;
};

cbuffer SceneConstants : register(b0) {
    float4x4 g_ViewProj;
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
    PointLight g_PointLights[8];
};

cbuffer ObjectConstants : register(b1) {
    float4x4 g_World;
    float4 g_Albedo;
    float g_Metallic;
    float g_Roughness;
    float g_Emissive;
    float g_ObjPad;
};

struct VS_INPUT {
    float3 Position : POSITION;
    float3 Normal   : NORMAL;
    float2 TexCoord : TEXCOORD;
    float4 SplatWeights : COLOR0;
};

float4 VSShadow(VS_INPUT input) : SV_POSITION {
    float4 worldPos = mul(g_World, float4(input.Position, 1.0f));
    return mul(g_LightSpaceMatrix, worldPos);
}
)hlsl";

        Microsoft::WRL::ComPtr<ID3DBlob> vsShadowBlob;
        Microsoft::WRL::ComPtr<ID3DBlob> shaderErrors;
        HRESULT hr = D3DCompile(s_ShadowShaderHLSL, strlen(s_ShadowShaderHLSL), "ShadowMap.hlsl", nullptr, nullptr, "VSShadow", "vs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &vsShadowBlob, &shaderErrors);
        if (FAILED(hr)) {
            if (shaderErrors) std::cerr << "[D3D12 ERROR] Shadow VS Compilation Failed: " << (char*)shaderErrors->GetBufferPointer() << std::endl;
            return false;
        }

        D3D12_GRAPHICS_PIPELINE_STATE_DESC shadowPsoDesc = {};
        shadowPsoDesc.InputLayout = { inputElementDescs, _countof(inputElementDescs) };
        shadowPsoDesc.pRootSignature = m_ShadowRootSig.Get();
        shadowPsoDesc.VS = { vsShadowBlob->GetBufferPointer(), vsShadowBlob->GetBufferSize() };
        shadowPsoDesc.PS = { nullptr, 0 }; // Depth-only, zero pixel shader cost!

        shadowPsoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        shadowPsoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        shadowPsoDesc.RasterizerState.FrontCounterClockwise = FALSE;
        shadowPsoDesc.RasterizerState.DepthBias = 2500;
        shadowPsoDesc.RasterizerState.DepthBiasClamp = 0.0f;
        shadowPsoDesc.RasterizerState.SlopeScaledDepthBias = 2.0f;
        shadowPsoDesc.RasterizerState.DepthClipEnable = TRUE;

        shadowPsoDesc.DepthStencilState.DepthEnable = TRUE;
        shadowPsoDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
        shadowPsoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
        shadowPsoDesc.DepthStencilState.StencilEnable = FALSE;

        shadowPsoDesc.SampleMask = UINT_MAX;
        shadowPsoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        shadowPsoDesc.NumRenderTargets = 0;
        shadowPsoDesc.DSVFormat = DXGI_FORMAT_D32_FLOAT;
        shadowPsoDesc.SampleDesc.Count = 1;

        hr = m_Device->CreateGraphicsPipelineState(&shadowPsoDesc, IID_PPV_ARGS(&m_ShadowPSO));
        if (FAILED(hr)) {
            std::cerr << "[D3D12 ERROR] Failed to create Shadow Map PSO! HRESULT: " << hr << std::endl;
            return false;
        }
        std::cout << "[D3D12 SUCCESS] Native 2048x2048 Directional Shadow Depth Pipeline active!" << std::endl;
    }

    // -------------------------------------------------------------------------
    // 2. Main PBR Cook-Torrance GGX Pipeline with 3x3 PCF Soft Shadows & Albedo Texturing
    // -------------------------------------------------------------------------
    {
        D3D12_DESCRIPTOR_RANGE srvTableRange = {};
        srvTableRange.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        srvTableRange.NumDescriptors = 1;
        srvTableRange.BaseShaderRegister = 0; // t0: Shadow Map
        srvTableRange.RegisterSpace = 0;
        srvTableRange.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

        D3D12_DESCRIPTOR_RANGE albedoTableRange = {};
        albedoTableRange.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        albedoTableRange.NumDescriptors = 1;
        albedoTableRange.BaseShaderRegister = 1; // t1: Albedo Map
        albedoTableRange.RegisterSpace = 0;
        albedoTableRange.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

        D3D12_DESCRIPTOR_RANGE normalTableRange = {};
        normalTableRange.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        normalTableRange.NumDescriptors = 1;
        normalTableRange.BaseShaderRegister = 2; // t2: Normal Map
        normalTableRange.RegisterSpace = 0;
        normalTableRange.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

        D3D12_DESCRIPTOR_RANGE armTableRange = {};
        armTableRange.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        armTableRange.NumDescriptors = 1;
        armTableRange.BaseShaderRegister = 3; // t3: ARM (AO, Roughness, Metallic) Map
        armTableRange.RegisterSpace = 0;
        armTableRange.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

        D3D12_ROOT_PARAMETER rootParams[6] = {};
        rootParams[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        rootParams[0].Descriptor.ShaderRegister = 0; // b0 SceneConstants
        rootParams[0].Descriptor.RegisterSpace = 0;
        rootParams[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

        rootParams[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        rootParams[1].Descriptor.ShaderRegister = 1; // b1 ObjectConstants
        rootParams[1].Descriptor.RegisterSpace = 0;
        rootParams[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

        rootParams[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        rootParams[2].DescriptorTable.NumDescriptorRanges = 1;
        rootParams[2].DescriptorTable.pDescriptorRanges = &srvTableRange;
        rootParams[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        rootParams[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        rootParams[3].DescriptorTable.NumDescriptorRanges = 1;
        rootParams[3].DescriptorTable.pDescriptorRanges = &albedoTableRange;
        rootParams[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        rootParams[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        rootParams[4].DescriptorTable.NumDescriptorRanges = 1;
        rootParams[4].DescriptorTable.pDescriptorRanges = &normalTableRange;
        rootParams[4].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        rootParams[5].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        rootParams[5].DescriptorTable.NumDescriptorRanges = 1;
        rootParams[5].DescriptorTable.pDescriptorRanges = &armTableRange;
        rootParams[5].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        D3D12_STATIC_SAMPLER_DESC staticSamplers[2] = {};
        // s0: Shadow Sampler (Clamp)
        staticSamplers[0].Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        staticSamplers[0].AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        staticSamplers[0].AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        staticSamplers[0].AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        staticSamplers[0].MipLODBias = 0;
        staticSamplers[0].MaxAnisotropy = 1;
        staticSamplers[0].ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
        staticSamplers[0].BorderColor = D3D12_STATIC_BORDER_COLOR_OPAQUE_WHITE;
        staticSamplers[0].MinLOD = 0.0f;
        staticSamplers[0].MaxLOD = D3D12_FLOAT32_MAX;
        staticSamplers[0].ShaderRegister = 0; // s0
        staticSamplers[0].RegisterSpace = 0;
        staticSamplers[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        // s1: Material Sampler (Anisotropic Wrap for rich PBR detail)
        staticSamplers[1].Filter = D3D12_FILTER_ANISOTROPIC;
        staticSamplers[1].AddressU = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
        staticSamplers[1].AddressV = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
        staticSamplers[1].AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
        staticSamplers[1].MipLODBias = 0;
        staticSamplers[1].MaxAnisotropy = 16;
        staticSamplers[1].ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
        staticSamplers[1].BorderColor = D3D12_STATIC_BORDER_COLOR_TRANSPARENT_BLACK;
        staticSamplers[1].MinLOD = 0.0f;
        staticSamplers[1].MaxLOD = D3D12_FLOAT32_MAX;
        staticSamplers[1].ShaderRegister = 1; // s1
        staticSamplers[1].RegisterSpace = 0;
        staticSamplers[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        D3D12_ROOT_SIGNATURE_DESC rootSigDesc = {};
        rootSigDesc.NumParameters = 6;
        rootSigDesc.pParameters = rootParams;
        rootSigDesc.NumStaticSamplers = 2;
        rootSigDesc.pStaticSamplers = staticSamplers;
        rootSigDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

        if (!createRootSig(rootSigDesc, m_RootSignature)) {
            std::cerr << "[D3D12 ERROR] Failed to create PBR Root Signature!" << std::endl;
            return false;
        }

        static const char* s_PbrShaderHLSL = R"hlsl(
struct PointLight {
    float3 Position;
    float Intensity;
    float3 Color;
    float Radius;
};

cbuffer SceneConstants : register(b0) {
    float4x4 g_ViewProj;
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
    PointLight g_PointLights[8];
};

cbuffer ObjectConstants : register(b1) {
    float4x4 g_World;
    float4 g_Albedo;
    float g_Metallic;
    float g_Roughness;
    float g_Emissive;
    float g_ObjPad;
    float g_HasAlbedoTex;
    float g_HasNormalTex;
    float g_HasArmTex;
    float g_ObjPad3;
};

Texture2D g_ShadowMap : register(t0);
Texture2D g_AlbedoMap : register(t1);
Texture2D g_NormalMap : register(t2);
Texture2D g_ArmMap    : register(t3);
SamplerState g_ShadowSampler : register(s0);
SamplerState g_MaterialSampler : register(s1);

struct VS_INPUT {
    float3 Position : POSITION;
    float3 Normal   : NORMAL;
    float2 TexCoord : TEXCOORD;
    float4 SplatWeights : COLOR0;
};

struct PS_INPUT {
    float4 PositionH     : SV_POSITION;
    float3 WorldPos      : POSITION;
    float3 Normal        : NORMAL;
    float2 TexCoord      : TEXCOORD;
    float4 LightSpacePos : TEXCOORD1;
    float4 SplatWeights  : COLOR0;
};

PS_INPUT VSMain(VS_INPUT input) {
    PS_INPUT output;
    float4 worldPos = mul(g_World, float4(input.Position, 1.0f));
    output.WorldPos = worldPos.xyz;
    output.PositionH = mul(g_ViewProj, worldPos);
    output.Normal = normalize(mul((float3x3)g_World, input.Normal));
    output.TexCoord = input.TexCoord;
    output.LightSpacePos = mul(g_LightSpaceMatrix, worldPos);
    output.SplatWeights = input.SplatWeights;
    return output;
}

static const float PI = 3.14159265359f;

// -----------------------------------------------------------------------------
// Procedural Shader Noise & Hash Utilities for AAA PBR Detail
// -----------------------------------------------------------------------------
float Hash21(float2 p) {
    p = frac(p * float2(123.34f, 456.21f));
    p += dot(p, p + 45.32f);
    return frac(p.x * p.y);
}

float Noise2D(float2 p) {
    float2 i = floor(p);
    float2 f = frac(p);
    float2 u = f * f * (3.0f - 2.0f * f);
    return lerp(lerp(Hash21(i + float2(0.0f, 0.0f)), Hash21(i + float2(1.0f, 0.0f)), u.x),
                lerp(Hash21(i + float2(0.0f, 1.0f)), Hash21(i + float2(1.0f, 1.0f)), u.x), u.y);
}

float FBM2D(float2 p) {
    float v = 0.0f;
    float a = 0.5f;
    [unroll]
    for (int i = 0; i < 4; ++i) {
        v += a * Noise2D(p);
        p *= 2.05f;
        a *= 0.5f;
    }
    return v;
}

// -----------------------------------------------------------------------------
// PBR Cook-Torrance GGX Functions & Karis 2013 EnvBRDF Approximation
// -----------------------------------------------------------------------------
float DistributionGGX(float3 N, float3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0f);
    float NdotH2 = NdotH * NdotH;
    float num = a2;
    float denom = (NdotH2 * (a2 - 1.0f) + 1.0f);
    denom = PI * denom * denom;
    return num / max(denom, 0.0000001f);
}

float GeometrySchlickGGX(float NdotV, float roughness) {
    float r = (roughness + 1.0f);
    float k = (r * r) / 8.0f;
    float num = NdotV;
    float denom = NdotV * (1.0f - k) + k;
    return num / max(denom, 0.0000001f);
}

float GeometrySmith(float3 N, float3 V, float3 L, float roughness) {
    float NdotV = max(dot(N, V), 0.0f);
    float NdotL = max(dot(N, L), 0.0f);
    float ggx2 = GeometrySchlickGGX(NdotV, roughness);
    float ggx1 = GeometrySchlickGGX(NdotL, roughness);
    return ggx1 * ggx2;
}

float3 FresnelSchlick(float cosTheta, float3 F0) {
    return F0 + (1.0f - F0) * pow(clamp(1.0f - cosTheta, 0.0f, 1.0f), 5.0f);
}

float2 EnvBRDFApprox(float roughness, float NoV) {
    const float4 c0 = float4(-1.0f, -0.0275f, -0.572f, 0.022f);
    const float4 c1 = float4(1.0f, 0.0425f, 1.04f, -0.04f);
    float4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28f * NoV)) * r.x + r.y;
    return float2(-1.04f, 0.04f) * a004 + r.zw;
}

float3 ACESFilm(float3 x) {
    float a = 2.51f;
    float b = 0.03f;
    float c = 2.43f;
    float d = 0.59f;
    float e = 0.14f;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

static const float2 PoissonDisk16[16] = {
    float2(-0.94201624, -0.39906216),
    float2( 0.94558609, -0.76890725),
    float2(-0.09418410, -0.92938870),
    float2( 0.34495938,  0.29387760),
    float2(-0.91588581,  0.45771432),
    float2(-0.81544232, -0.87912464),
    float2(-0.38277543,  0.27676845),
    float2( 0.97484398,  0.75648379),
    float2( 0.44323325, -0.97511554),
    float2( 0.53742981, -0.47373420),
    float2(-0.26496911, -0.41893023),
    float2( 0.79197514,  0.19090188),
    float2(-0.24188840,  0.99706507),
    float2(-0.81409955,  0.91437590),
    float2( 0.19984126,  0.78641367),
    float2( 0.14383161, -0.14100790)
};

float CalculateShadow(float4 lightSpacePos, float3 normal, float3 lightDir) {
    if (g_HasShadowMap < 0.5f) return 1.0f;

    float3 projCoords = lightSpacePos.xyz / lightSpacePos.w;
    float2 shadowUV;
    shadowUV.x = projCoords.x * 0.5f + 0.5f;
    shadowUV.y = -projCoords.y * 0.5f + 0.5f;

    if (shadowUV.x < 0.001f || shadowUV.x > 0.999f ||
        shadowUV.y < 0.001f || shadowUV.y > 0.999f ||
        projCoords.z > 1.0f || projCoords.z < 0.0f) {
        return 1.0f;
    }

    float NdotL = max(dot(normal, lightDir), 0.0f);
    float bias = max(0.0018f * (1.0f - NdotL), 0.00045f);
    float currentDepth = projCoords.z - bias;

    // Contact-Hardening / High-Fidelity 16-tap Poisson PCF Soft Shadows (4096x4096 Resolution)
    float2 texelSize = float2(1.0f / 4096.0f, 1.0f / 4096.0f);

    // Blocker search for contact-hardening penumbra
    float blockerDepthSum = 0.0f;
    int numBlockers = 0;
    float searchRadius = 1.6f;

    [unroll]
    for (int b = 0; b < 4; ++b) {
        float sampleDepth = g_ShadowMap.Sample(g_ShadowSampler, shadowUV + PoissonDisk16[b * 4] * texelSize * searchRadius).r;
        if (sampleDepth < currentDepth) {
            blockerDepthSum += sampleDepth;
            numBlockers++;
        }
    }

    if (numBlockers == 0) {
        return 1.0f; // Fully lit
    }

    float avgBlockerDepth = blockerDepthSum / float(numBlockers);
    float penumbra = (currentDepth - avgBlockerDepth) / max(avgBlockerDepth, 0.0001f);
    float filterRadius = clamp(penumbra * 18.0f + 0.75f, 0.75f, 2.5f);

    float shadow = 0.0f;
    [unroll]
    for (int i = 0; i < 16; ++i) {
        float pcfDepth = g_ShadowMap.Sample(g_ShadowSampler, shadowUV + PoissonDisk16[i] * texelSize * filterRadius).r;
        shadow += (currentDepth <= pcfDepth) ? 1.0f : 0.0f;
    }
    return shadow * (1.0f / 16.0f);
}

float4 PSMain(PS_INPUT input) : SV_TARGET {
    float3 geomN = normalize(input.Normal);
    float3 V = normalize(g_CameraPos - input.WorldPos);
    if (dot(geomN, V) < 0.0f) {
        geomN = -geomN;
    }
    float3 N = geomN;
    float3 L = normalize(g_SunDir);
    float3 H = normalize(V + L);

    // -------------------------------------------------------------------------
    // 1. Analytical Cotangent Frame Normal Perturbation (Exact 2x2 Inversion)
    // -------------------------------------------------------------------------
    if (g_HasNormalTex > 0.5f) {
        float4 normTex = g_NormalMap.Sample(g_MaterialSampler, input.TexCoord);
        float3 mapN = normTex.xyz * 2.0f - 1.0f;
        mapN.xy *= 1.45f; // Enhanced micro-surface bump depth
        mapN = normalize(mapN);

        float3 dp1 = ddx(input.WorldPos);
        float3 dp2 = ddy(input.WorldPos);
        float2 duv1 = ddx(input.TexCoord);
        float2 duv2 = ddy(input.TexCoord);

        float det = duv1.x * duv2.y - duv1.y * duv2.x;
        if (abs(det) > 1e-7f) {
            float invDet = 1.0f / det;
            float3 T = (dp1 * duv2.y - dp2 * duv1.y) * invDet;
            float3 B = (dp2 * duv1.x - dp1 * duv2.x) * invDet;
            T = normalize(T - geomN * dot(geomN, T));
            B = normalize(B - geomN * dot(geomN, B));
            // In glTF format normal maps, green (+Y) points UP (towards -B)
            N = normalize(mapN.x * T - mapN.y * B + mapN.z * geomN);
        }
    }

    float3 albedo = g_Albedo.rgb;
    float metallic = g_Metallic;
    float roughness = max(g_Roughness, 0.04f);
    float emissive = g_Emissive;
    float cavityAO = 1.0f;

    // -------------------------------------------------------------------------
    // TEXTURED / PROCEDURAL MATERIAL SYNTHESIS (100% Visual Parity with OpenGL PBR)
    // -------------------------------------------------------------------------
    if (g_HasAlbedoTex > 0.5f) {
        float4 texColor = g_AlbedoMap.Sample(g_MaterialSampler, input.TexCoord);
        albedo = texColor.rgb * g_Albedo.rgb;
        cavityAO = clamp(texColor.a, 0.20f, 1.0f);
    } else {
        float matType = g_ObjPad;

    if (matType >= 99.0f) {
        // --- 1. Next-Gen 4-Layer Heightmap Terrain Splatting ---
        float4 weights = max(input.SplatWeights, 0.0f);
        weights /= max(dot(weights, float4(1.0f, 1.0f, 1.0f, 1.0f)), 0.0001f);

        float grassNoise = FBM2D(input.WorldPos.xz * 1.8f);
        float3 grassColor = lerp(float3(0.24f, 0.44f, 0.16f), float3(0.36f, 0.58f, 0.22f), grassNoise);

        float dirtNoise = FBM2D(input.WorldPos.xz * 2.5f);
        float3 dirtColor = lerp(float3(0.36f, 0.24f, 0.15f), float3(0.46f, 0.32f, 0.22f), dirtNoise);

        float rockNoise = FBM2D(input.WorldPos.xz * 1.2f + input.WorldPos.yy * 0.8f);
        float3 rockColor = lerp(float3(0.32f, 0.33f, 0.35f), float3(0.52f, 0.54f, 0.58f), rockNoise);

        float snowNoise = Noise2D(input.WorldPos.xz * 5.0f);
        float3 snowColor = lerp(float3(0.88f, 0.92f, 0.98f), float3(0.98f, 1.0f, 1.02f), snowNoise * 0.3f);

        albedo = grassColor * weights.x + dirtColor * weights.y + rockColor * weights.z + snowColor * weights.w;
        metallic = 0.0f;
        roughness = lerp(0.82f, 0.35f, weights.w);
        cavityAO = lerp(0.90f, 1.0f, weights.w);
    }
    else if (matType < 0.5f) {
        // --- 2. Roman Cobblestone Courtyard Paving (Voronoi Cellular Slabs) ---
        float2 uvStone = input.WorldPos.xz * 1.15f;
        float2 g = floor(uvStone);
        float2 f = frac(uvStone);
        float d1 = 1.0f, d2 = 1.0f;
        float2 bestCell = float2(0.0f, 0.0f);

        [unroll]
        for (int dy = -1; dy <= 1; ++dy) {
            [unroll]
            for (int dx = -1; dx <= 1; ++dx) {
                float2 neighbor = float2(dx, dy);
                float2 p = 0.5f + 0.32f * sin(Hash21(g + neighbor) * 6.28318f + float2(0.0f, 1.5707f));
                float d = length(neighbor + p - f);
                if (d < d1) {
                    d2 = d1;
                    d1 = d;
                    bestCell = neighbor;
                } else if (d < d2) {
                    d2 = d;
                }
            }
        }
        float edgeDist = d2 - d1;
        float mortar = smoothstep(0.035f, 0.11f, edgeDist);
        float stoneSeed = Hash21(g + bestCell);

        // Classical Travertine, Basalt, and Sandstone variation
        float3 travertine = float3(0.84f, 0.78f, 0.70f);
        float3 sandstone  = float3(0.76f, 0.68f, 0.58f);
        float3 basalt     = float3(0.60f, 0.58f, 0.54f);
        float3 stoneTone = (stoneSeed < 0.5f) ? lerp(travertine, sandstone, stoneSeed * 2.0f) :
                                                lerp(sandstone, basalt, (stoneSeed - 0.5f) * 2.0f);
        stoneTone *= (0.88f + 0.24f * FBM2D(uvStone * 3.5f));

        albedo = lerp(float3(0.24f, 0.22f, 0.20f), stoneTone, mortar);
        cavityAO = lerp(0.35f, 1.0f, mortar);
        roughness = lerp(0.92f, 0.62f, mortar);
        metallic = 0.0f;

        // Normal perturbation for stone edges
        float bumpX = (Noise2D(uvStone * 12.0f + float2(0.1f, 0.0f)) - Noise2D(uvStone * 12.0f)) * 0.35f;
        float bumpZ = (Noise2D(uvStone * 12.0f + float2(0.0f, 0.1f)) - Noise2D(uvStone * 12.0f)) * 0.35f;
        N = normalize(N + float3(bumpX, 0.0f, bumpZ) * mortar);
    }
    else if (matType < 1.5f) {
        // --- 3. Ancient Cyber Gold Relic (Gleaming Metal + Animated Runic Glow) ---
        float metallicGrain = FBM2D(input.WorldPos.xy * 6.0f) * 0.08f;
        albedo = float3(1.0f, 0.82f + metallicGrain * 0.4f, 0.26f + metallicGrain * 0.2f);
        metallic = 0.94f;
        roughness = 0.22f;

        // Glowing cyan/solar cyber runes
        float runeWave = sin(g_Time * 2.5f + input.WorldPos.y * 3.0f) * 0.5f + 0.5f;
        float runePattern = FBM2D(input.WorldPos.xz * 5.0f + input.WorldPos.yy * 3.0f);
        if (runePattern > 0.62f) {
            albedo = float3(0.25f, 0.92f, 1.0f);
            emissive = 3.5f * (0.6f + 0.4f * runeWave);
            roughness = 0.10f;
            metallic = 0.10f;
        }
    }
    else if (matType < 2.5f) {
        // --- 4. Imperial Roman Marble Pillar (Veined White/Cream Polish) ---
        float2 uvM = input.WorldPos.xz * 1.8f + input.WorldPos.yy * 0.65f;
        float vein1 = sin(uvM.x * 2.8f + sin(uvM.y * 3.5f) * 1.8f + FBM2D(uvM * 2.5f) * 3.5f);
        vein1 = smoothstep(0.68f, 0.98f, abs(vein1));
        float vein2 = sin(uvM.y * 4.0f + FBM2D(uvM * 3.5f) * 2.5f);
        vein2 = smoothstep(0.72f, 0.98f, abs(vein2));

        float3 marbleBase = float3(0.92f, 0.90f, 0.86f);
        float3 veinColor  = float3(0.52f, 0.48f, 0.44f);
        albedo = lerp(marbleBase, veinColor, max(vein1 * 0.6f, vein2 * 0.4f));
        albedo *= (0.94f + 0.12f * Noise2D(uvM * 8.0f));
        metallic = 0.0f;
        roughness = lerp(0.38f, 0.58f, max(vein1, vein2));
        cavityAO = 0.98f;
    }
    else if (matType < 3.5f) {
        // --- 5. Teak Wood Timber (Organic Grain Stripes) ---
        float2 uvW = input.WorldPos.xz * 2.5f + input.WorldPos.yy * 0.4f;
        float grain = sin(uvW.x * 22.0f + sin(uvW.y * 5.0f) * 3.2f);
        float3 darkWood = float3(0.42f, 0.24f, 0.12f);
        float3 lightWood = float3(0.58f, 0.36f, 0.22f);
        albedo = lerp(darkWood, lightWood, grain * 0.5f + 0.5f);
        metallic = 0.0f;
        roughness = 0.65f;
    }
    }

    // -------------------------------------------------------------------------
    // 3. PBR ARM / Roughness Map (Handles Packed ARM & Poly Haven Grayscale Roughness)
    // -------------------------------------------------------------------------
    if (g_HasArmTex > 0.5f) {
        float4 arm = g_ArmMap.Sample(g_MaterialSampler, input.TexCoord);
        // Poly Haven and many PBR texture packs provide standalone grayscale roughness textures where R == G == B.
        // A true packed glTF ARM texture has Red = AO, Green = Roughness, Blue = Metallic.
        bool isGrayscaleRoughness = (abs(arm.r - arm.g) < 0.04f) && (abs(arm.g - arm.b) < 0.04f);
        if (isGrayscaleRoughness) {
            roughness = clamp(arm.r, 0.04f, 1.0f);
            metallic = g_Metallic;
        } else {
            cavityAO = min(cavityAO, saturate(arm.r));
            roughness = clamp(arm.g, 0.04f, 1.0f);
            metallic = saturate(arm.b);
        }
    } else if (g_HasNormalTex > 0.5f) {
        // Fallback: check if roughness is stored in normal map alpha channel (Unreal/Source format)
        float4 normTex = g_NormalMap.Sample(g_MaterialSampler, input.TexCoord);
        if (normTex.a > 0.01f && normTex.a < 0.99f) {
            roughness = clamp(normTex.a, 0.04f, 1.0f);
        }
    }

    // -------------------------------------------------------------------------
    // Cook-Torrance GGX Lighting (Sun & Indirect GI)
    // -------------------------------------------------------------------------
    float3 F0 = float3(0.04f, 0.04f, 0.04f);
    F0 = lerp(F0, albedo, metallic);

    float NDF = DistributionGGX(N, H, roughness);
    float G = GeometrySmith(N, V, L, roughness);
    float3 F = FresnelSchlick(max(dot(H, V), 0.0f), F0);

    float3 numerator = NDF * G * F;
    float denominator = 4.0f * max(dot(N, V), 0.0f) * max(dot(N, L), 0.0f) + 0.0001f;
    float3 specular = numerator / denominator;

    float3 kS = F;
    float3 kD = (float3(1.0f, 1.0f, 1.0f) - kS) * (1.0f - metallic);

    float NdotL = max(dot(N, L), 0.0f);
    float shadow = CalculateShadow(input.LightSpacePos, N, L);

    // Horizon micro-shadowing
    float geomNdotL = max(dot(geomN, L), 0.0f);
    float horizonFactor = saturate((NdotL / (geomNdotL + 0.12f)) * (geomNdotL * 3.2f));
    float microShadow = lerp(0.20f, 1.0f, horizonFactor);
    float totalDirectOcclusion = shadow * microShadow;

    float3 sunRadiance = g_SunColor * g_SunIntensity;
    float3 directSun = (kD * albedo / PI + specular) * sunRadiance * NdotL * totalDirectOcclusion;

    // -------------------------------------------------------------------------
    // Dynamic Scene Point Lights with Full Cook-Torrance GGX PBR Specular
    // -------------------------------------------------------------------------
    float3 localLights = float3(0.0f, 0.0f, 0.0f);
    [unroll]
    for (int i = 0; i < 8; ++i) {
        if (g_PointLights[i].Intensity <= 0.001f) continue;
        float3 toLight = g_PointLights[i].Position - input.WorldPos;
        float dist = length(toLight);
        if (dist < g_PointLights[i].Radius && dist > 0.001f) {
            float3 pL = toLight / dist;
            float3 pH = normalize(V + pL);

            float pNdotL = max(dot(N, pL), 0.0f);
            float pGeomNdotL = max(dot(geomN, pL), 0.0f);
            float pHorizon = saturate((pNdotL / (pGeomNdotL + 0.12f)) * (pGeomNdotL * 3.2f));
            float pMicroShadow = lerp(0.25f, 1.0f, pHorizon);

            float dRatio = dist / g_PointLights[i].Radius;
            float smoothCutoff = saturate(1.0f - dRatio * dRatio * dRatio * dRatio);
            float attenuation = (smoothCutoff * smoothCutoff) / (dist * dist + 1.0f);
            float3 radiance = g_PointLights[i].Color * (g_PointLights[i].Intensity * attenuation * 3.2f);

            float pNDF = DistributionGGX(N, pH, roughness);
            float pG   = GeometrySmith(N, V, pL, roughness);
            float3 pF  = FresnelSchlick(max(dot(pH, V), 0.0f), F0);

            float3 pSpec = (pNDF * pG * pF) / (4.0f * max(dot(N, V), 0.0f) * max(dot(N, pL), 0.0f) + 0.0001f);
            float3 pkS = pF;
            float3 pkD = (float3(1.0f, 1.0f, 1.0f) - pkS) * (1.0f - metallic);

            localLights += (pkD * albedo / PI + pSpec) * radiance * pNdotL * pMicroShadow;
        }
    }

    // -------------------------------------------------------------------------
    // Unreal Engine 5 Lumen Multi-Lobe Indirect GI & Split-Sum IBL
    // -------------------------------------------------------------------------
    // 1. Sky Dome Hemispheric Diffuse
    float skyHemisphere = saturate(N.y * 0.5f + 0.5f);
    float3 skyLobe = g_AmbientColor * lerp(float3(0.42f, 0.58f, 0.82f), float3(0.95f, 0.98f, 1.05f), skyHemisphere);

    // 2. Secondary Sunlit Golden Ground Bounce
    float3 groundAlbedo = float3(0.55f, 0.48f, 0.38f);
    float groundHemisphere = saturate(-N.y * 0.5f + 0.5f);
    float directGroundBounce = max(-N.y, 0.0f);
    float3 groundLobe = g_SunColor * groundAlbedo * (directGroundBounce * 0.45f + groundHemisphere * 0.20f) * 0.85f;

    // 3. Lateral Diffuse Wall-to-Wall Color Bleeding
    float lateralSunAngle = max(-dot(N, L), 0.0f);
    float verticalMask = saturate(1.0f - abs(N.y));
    float3 lateralLobe = g_SunColor * albedo * (lateralSunAngle * verticalMask * 0.30f) * 0.65f;

    float3 indirectGI = (skyLobe + groundLobe + lateralLobe);
    float3 iblDiffuse = indirectGI * albedo * cavityAO * (float3(1.0f, 1.0f, 1.0f) - F0) * (1.0f - metallic);

    // 4. Epic Games Split-Sum Specular Reflection
    float3 refDir = reflect(-V, N);
    float refSkyBlend = saturate(refDir.y * 0.5f + 0.5f);
    float3 envSkyColor = lerp(g_AmbientColor * 0.55f, g_AmbientColor * 2.2f + float3(0.08f, 0.14f, 0.22f), refSkyBlend);

    float refSunDot = max(dot(refDir, L), 0.0f);
    float r4 = max(roughness * roughness * roughness * roughness, 0.0001f);
    float specPower = clamp(2.0f / r4 - 2.0f, 2.0f, 2048.0f);
    float sunGlossGain = lerp(4.5f, 0.5f, roughness);
    float3 envSunColor = g_SunColor * pow(refSunDot, specPower) * sunGlossGain;

    float3 envRadiance = envSkyColor + envSunColor;
    float NoV = max(dot(N, V), 0.001f);
    float2 envBRDF = EnvBRDFApprox(roughness, NoV);
    float3 iblSpecular = envRadiance * (F0 * envBRDF.x + envBRDF.y) * cavityAO;

    // Emissive
    float3 totalEmissive = albedo * emissive;

    // High-energy specular glint halo (Natural Bloom)
    float3 highSpecular = max(specular * NdotL * totalDirectOcclusion - 1.0f, 0.0f) * 0.30f;

    float3 color = directSun + localLights + iblDiffuse + iblSpecular + totalEmissive + highSpecular;

    // -------------------------------------------------------------------------
    // Unreal Engine 5 Volumetric Exponential Height Fog & Solar Halo
    // -------------------------------------------------------------------------
    if (g_FogDensity > 0.001f) {
        float dist = length(g_CameraPos - input.WorldPos);
        float heightFactor = exp(-max(input.WorldPos.y + 0.5f, 0.0f) * 0.12f);
        float fogFactor = saturate((1.0f - exp(-dist * 0.015f * g_FogDensity * heightFactor)) * 0.75f);

        float cosSunView = max(dot(-V, L), 0.0f);
        float sunHalo = pow(cosSunView, 8.0f) * 0.55f + pow(cosSunView, 2.0f) * 0.25f;
        float3 fogSunTone = lerp(g_SunColor * 1.15f, float3(1.0f, 0.88f, 0.68f), 0.45f);
        float3 finalFogColor = lerp(g_FogColor, fogSunTone, sunHalo);

        color = lerp(color, finalFogColor, fogFactor);
    }

    // -------------------------------------------------------------------------
    // Cinematic ACES Film Tonemapping & Color Grading (Matching OpenGL HDR Pipeline)
    // -------------------------------------------------------------------------
    color = ACESFilm(color * 1.02f);

    // Filmic Saturation & Contrast Enhancement
    float luma = dot(color, float3(0.2126f, 0.7152f, 0.0722f));
    color = lerp(float3(luma, luma, luma), color, 1.06f);

    // Subtle Cinematic Vignette
    float2 screenUV = input.PositionH.xy / float2(1280.0f, 720.0f);
    float vig = length((screenUV - float2(0.5f, 0.5f)) * float2(1.0f, 0.9f));
    color *= smoothstep(1.10f, 0.30f, vig * 0.65f);

    // Gamma Correction (Linear -> sRGB swapchain)
    color = pow(saturate(color), float3(1.0f / 2.2f, 1.0f / 2.2f, 1.0f / 2.2f));

    return float4(color, g_Albedo.a);
}
)hlsl";

        UINT compileFlags = D3DCOMPILE_OPTIMIZATION_LEVEL3;
        Microsoft::WRL::ComPtr<ID3DBlob> vsBlob;
        Microsoft::WRL::ComPtr<ID3DBlob> psBlob;
        Microsoft::WRL::ComPtr<ID3DBlob> shaderErrors;

        HRESULT hr = D3DCompile(s_PbrShaderHLSL, strlen(s_PbrShaderHLSL), "PbrShader.hlsl", nullptr, nullptr, "VSMain", "vs_5_0", compileFlags, 0, &vsBlob, &shaderErrors);
        if (FAILED(hr)) {
            if (shaderErrors) std::cerr << "[D3D12 ERROR] HLSL Vertex Shader Compilation Failed:\n" << (char*)shaderErrors->GetBufferPointer() << std::endl;
            return false;
        }

        hr = D3DCompile(s_PbrShaderHLSL, strlen(s_PbrShaderHLSL), "PbrShader.hlsl", nullptr, nullptr, "PSMain", "ps_5_0", compileFlags, 0, &psBlob, &shaderErrors);
        if (FAILED(hr)) {
            if (shaderErrors) std::cerr << "[D3D12 ERROR] HLSL Pixel Shader Compilation Failed:\n" << (char*)shaderErrors->GetBufferPointer() << std::endl;
            return false;
        }

        D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};
        psoDesc.InputLayout = { inputElementDescs, _countof(inputElementDescs) };
        psoDesc.pRootSignature = m_RootSignature.Get();
        psoDesc.VS = { vsBlob->GetBufferPointer(), vsBlob->GetBufferSize() };
        psoDesc.PS = { psBlob->GetBufferPointer(), psBlob->GetBufferSize() };

        psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        psoDesc.RasterizerState.FrontCounterClockwise = FALSE;
        psoDesc.RasterizerState.DepthBias = D3D12_DEFAULT_DEPTH_BIAS;
        psoDesc.RasterizerState.DepthBiasClamp = D3D12_DEFAULT_DEPTH_BIAS_CLAMP;
        psoDesc.RasterizerState.SlopeScaledDepthBias = D3D12_DEFAULT_SLOPE_SCALED_DEPTH_BIAS;
        psoDesc.RasterizerState.DepthClipEnable = TRUE;

        psoDesc.BlendState.AlphaToCoverageEnable = FALSE;
        psoDesc.BlendState.IndependentBlendEnable = FALSE;
        const D3D12_RENDER_TARGET_BLEND_DESC defaultRTBlend = {
            FALSE, FALSE,
            D3D12_BLEND_ONE, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD,
            D3D12_BLEND_ONE, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD,
            D3D12_LOGIC_OP_NOOP,
            D3D12_COLOR_WRITE_ENABLE_ALL,
        };
        for (UINT i = 0; i < D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT; ++i)
            psoDesc.BlendState.RenderTarget[i] = defaultRTBlend;

        psoDesc.DepthStencilState.DepthEnable = TRUE;
        psoDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
        psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
        psoDesc.DepthStencilState.StencilEnable = FALSE;

        psoDesc.SampleMask = UINT_MAX;
        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        psoDesc.NumRenderTargets = 1;
        psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
        psoDesc.DSVFormat = DXGI_FORMAT_D32_FLOAT;
        psoDesc.SampleDesc.Count = 1;

        hr = m_Device->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&m_PbrPSO));
        if (FAILED(hr)) {
            std::cerr << "[D3D12 ERROR] Failed to create PBR Graphics Pipeline State! HRESULT: " << hr << std::endl;
            return false;
        }
        std::cout << "[D3D12 SUCCESS] Native PBR Graphics Pipeline State (Cook-Torrance GGX + 3x3 PCF Shadows) active!" << std::endl;
    }

    return true;
}

bool D3D12Device::CreateSkyboxPipeline() {
    typedef HRESULT (WINAPI* PFN_D3D12SerializeRootSignature)(
        const D3D12_ROOT_SIGNATURE_DESC*,
        D3D_ROOT_SIGNATURE_VERSION,
        ID3DBlob**,
        ID3DBlob**
    );
    static PFN_D3D12SerializeRootSignature s_SerializeRootSigFn = nullptr;
    if (!s_SerializeRootSigFn) {
        HMODULE hD3D12 = GetModuleHandleA("d3d12.dll");
        if (!hD3D12) hD3D12 = LoadLibraryA("d3d12.dll");
        if (hD3D12) {
            s_SerializeRootSigFn = (PFN_D3D12SerializeRootSignature)GetProcAddress(hD3D12, "D3D12SerializeRootSignature");
        }
    }

    D3D12_ROOT_PARAMETER skyRootParam = {};
    skyRootParam.ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    skyRootParam.Descriptor.ShaderRegister = 0; // b0 SceneConstants
    skyRootParam.Descriptor.RegisterSpace = 0;
    skyRootParam.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    D3D12_ROOT_SIGNATURE_DESC skySigDesc = {};
    skySigDesc.NumParameters = 1;
    skySigDesc.pParameters = &skyRootParam;
    skySigDesc.NumStaticSamplers = 0;
    skySigDesc.pStaticSamplers = nullptr;
    skySigDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

    Microsoft::WRL::ComPtr<ID3DBlob> serialized;
    Microsoft::WRL::ComPtr<ID3DBlob> errBlob;
    HRESULT hr = E_FAIL;
    if (s_SerializeRootSigFn) {
        hr = s_SerializeRootSigFn(&skySigDesc, D3D_ROOT_SIGNATURE_VERSION_1, &serialized, &errBlob);
    } else {
        hr = D3D12SerializeRootSignature(&skySigDesc, D3D_ROOT_SIGNATURE_VERSION_1, &serialized, &errBlob);
    }
    if (FAILED(hr)) {
        if (errBlob) std::cerr << "[D3D12 ERROR] Skybox Root Signature Serialization failed: " << (char*)errBlob->GetBufferPointer() << std::endl;
        return false;
    }

    hr = m_Device->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(), IID_PPV_ARGS(&m_SkyboxRootSig));
    if (FAILED(hr)) {
        std::cerr << "[D3D12 ERROR] Failed to create Skybox Root Signature! HRESULT: " << hr << std::endl;
        return false;
    }

    static const char* s_SkyboxShaderHLSL = R"hlsl(
struct PointLight {
    float3 Position;
    float Intensity;
    float3 Color;
    float Radius;
};

cbuffer SceneConstants : register(b0) {
    float4x4 g_ViewProj;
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
    PointLight g_PointLights[8];
};

struct VS_INPUT {
    float3 Position : POSITION;
    float3 Normal   : NORMAL;
    float2 TexCoord : TEXCOORD;
};

struct PS_SKY_INPUT {
    float4 PositionH : SV_POSITION;
    float3 WorldDir  : TEXCOORD0;
};

PS_SKY_INPUT VSSky(VS_INPUT input) {
    PS_SKY_INPUT output;
    output.WorldDir = input.Position;
    float4 pos = mul(g_ViewProj, float4(input.Position * 600.0f + g_CameraPos, 1.0f));
    output.PositionH = pos.xyww;
    return output;
}

float StarHash(float2 p) {
    p = frac(p * float2(123.34f, 456.21f));
    p += dot(p, p + 45.32f);
    return frac(p.x * p.y);
}

float3 ACESFilm(float3 x) {
    float a = 2.51f;
    float b = 0.03f;
    float c = 2.43f;
    float d = 0.59f;
    float e = 0.14f;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

float4 PSSky(PS_SKY_INPUT input) : SV_TARGET {
    float3 dir = normalize(input.WorldDir);
    float elevation = dir.y;

    float3 sunDir = normalize(g_SunDir);
    float sunDot = max(dot(dir, sunDir), 0.0f);
    float sunHeight = sunDir.y;

    float3 dayZenith = float3(0.14f, 0.42f, 0.92f);
    float3 dayHorizon = float3(0.65f, 0.82f, 0.98f);
    float3 sunsetZenith = float3(0.18f, 0.12f, 0.35f);
    float3 sunsetHorizon = float3(1.0f, 0.44f, 0.14f);
    float3 nightZenith = float3(0.012f, 0.016f, 0.038f);
    float3 nightHorizon = float3(0.045f, 0.065f, 0.12f);

    float dayFactor = saturate((sunHeight + 0.10f) / 0.45f);
    float sunsetFactor = saturate(1.0f - abs(sunHeight) * 3.5f);

    float3 baseZenith = lerp(nightZenith, dayZenith, dayFactor);
    baseZenith = lerp(baseZenith, sunsetZenith, sunsetFactor * (1.0f - dayFactor * 0.7f));

    float3 baseHorizon = lerp(nightHorizon, dayHorizon, dayFactor);
    baseHorizon = lerp(baseHorizon, sunsetHorizon, sunsetFactor);

    float h = saturate(elevation * 1.4f);
    float3 skyColor = lerp(baseHorizon, baseZenith, pow(h, 0.65f));

    if (elevation < 0.0f) {
        skyColor = lerp(baseHorizon, float3(0.06f, 0.08f, 0.12f), saturate(-elevation * 4.0f));
    }

    if (sunHeight > -0.22f) {
        float sunCorona = pow(sunDot, 128.0f) * 1.5f;
        float sunGlow = pow(sunDot, 36.0f) * 0.40f * (sunsetFactor * 0.6f + 0.4f);
        float sunDisk = smoothstep(0.9992f, 0.9996f, sunDot) * 12.0f;
        float3 sunColor = lerp(float3(1.0f, 0.42f, 0.08f), float3(1.0f, 0.96f, 0.88f), saturate(sunHeight * 2.5f));
        skyColor += (sunDisk + sunCorona + sunGlow) * sunColor;
    }

    float3 moonDir = -sunDir;
    float moonDot = max(dot(dir, moonDir), 0.0f);
    if (sunHeight < 0.12f) {
        float moonDisk = smoothstep(0.9993f, 0.9997f, moonDot) * 2.2f;
        float moonHalo = pow(moonDot, 180.0f) * 0.45f;
        float3 moonColor = float3(0.85f, 0.92f, 1.0f);
        skyColor += (moonDisk + moonHalo) * moonColor * (1.0f - dayFactor);
    }

    if (dayFactor < 0.6f && elevation > 0.04f) {
        float2 starCoord = dir.xz / (elevation + 0.18f) * 160.0f;
        float starSeed = StarHash(floor(starCoord));
        if (starSeed > 0.975f) {
            float twinkle = sin(g_Time * 3.0f + starSeed * 100.0f) * 0.5f + 0.5f;
            float starBrightness = pow((starSeed - 0.975f) / 0.025f, 3.0f) * (0.6f + 0.4f * twinkle);
            skyColor += float3(starBrightness, starBrightness, starBrightness * 1.2f) * (1.0f - dayFactor);
        }
    }

    skyColor = ACESFilm(skyColor);
    skyColor = pow(skyColor, float3(1.0f / 2.2f, 1.0f / 2.2f, 1.0f / 2.2f));

    return float4(skyColor, 1.0f);
}
)hlsl";

    UINT compileFlags = D3DCOMPILE_OPTIMIZATION_LEVEL3;
    Microsoft::WRL::ComPtr<ID3DBlob> vsSkyBlob;
    Microsoft::WRL::ComPtr<ID3DBlob> psSkyBlob;
    Microsoft::WRL::ComPtr<ID3DBlob> shaderErrors;

    hr = D3DCompile(s_SkyboxShaderHLSL, strlen(s_SkyboxShaderHLSL), "Skybox.hlsl", nullptr, nullptr, "VSSky", "vs_5_0", compileFlags, 0, &vsSkyBlob, &shaderErrors);
    if (FAILED(hr)) {
        if (shaderErrors) std::cerr << "[D3D12 ERROR] Skybox VS Compilation Failed: " << (char*)shaderErrors->GetBufferPointer() << std::endl;
        return false;
    }

    hr = D3DCompile(s_SkyboxShaderHLSL, strlen(s_SkyboxShaderHLSL), "Skybox.hlsl", nullptr, nullptr, "PSSky", "ps_5_0", compileFlags, 0, &psSkyBlob, &shaderErrors);
    if (FAILED(hr)) {
        if (shaderErrors) std::cerr << "[D3D12 ERROR] Skybox PS Compilation Failed: " << (char*)shaderErrors->GetBufferPointer() << std::endl;
        return false;
    }

    D3D12_INPUT_ELEMENT_DESC inputElementDescs[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
    };

    D3D12_GRAPHICS_PIPELINE_STATE_DESC skyPsoDesc = {};
    skyPsoDesc.InputLayout = { inputElementDescs, _countof(inputElementDescs) };
    skyPsoDesc.pRootSignature = m_SkyboxRootSig.Get();
    skyPsoDesc.VS = { vsSkyBlob->GetBufferPointer(), vsSkyBlob->GetBufferSize() };
    skyPsoDesc.PS = { psSkyBlob->GetBufferPointer(), psSkyBlob->GetBufferSize() };

    skyPsoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    skyPsoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    skyPsoDesc.RasterizerState.FrontCounterClockwise = FALSE;
    skyPsoDesc.RasterizerState.DepthClipEnable = TRUE;

    skyPsoDesc.BlendState.AlphaToCoverageEnable = FALSE;
    skyPsoDesc.BlendState.IndependentBlendEnable = FALSE;
    const D3D12_RENDER_TARGET_BLEND_DESC defaultRTBlend = {
        FALSE, FALSE,
        D3D12_BLEND_ONE, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD,
        D3D12_BLEND_ONE, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD,
        D3D12_LOGIC_OP_NOOP,
        D3D12_COLOR_WRITE_ENABLE_ALL,
    };
    for (UINT i = 0; i < D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT; ++i)
        skyPsoDesc.BlendState.RenderTarget[i] = defaultRTBlend;

    skyPsoDesc.DepthStencilState.DepthEnable = TRUE;
    skyPsoDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
    skyPsoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
    skyPsoDesc.DepthStencilState.StencilEnable = FALSE;

    skyPsoDesc.SampleMask = UINT_MAX;
    skyPsoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    skyPsoDesc.NumRenderTargets = 1;
    skyPsoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
    skyPsoDesc.DSVFormat = DXGI_FORMAT_D32_FLOAT;
    skyPsoDesc.SampleDesc.Count = 1;

    hr = m_Device->CreateGraphicsPipelineState(&skyPsoDesc, IID_PPV_ARGS(&m_SkyboxPSO));
    if (FAILED(hr)) {
        std::cerr << "[D3D12 ERROR] Failed to create Skybox PSO! HRESULT: " << hr << std::endl;
        return false;
    }

    std::cout << "[D3D12 SUCCESS] Atmospheric Procedural Skybox Pipeline State active!" << std::endl;
    return true;
}

D3D12MeshBuffer D3D12Device::CreateMeshBuffer(const void* vertices, size_t vertSize, size_t stride, const uint32_t* indices, uint32_t indexCount) {
    D3D12MeshBuffer mesh = {};
    if (!m_Device || !vertices || vertSize == 0 || stride == 0) return mesh;

    D3D12_HEAP_PROPERTIES uploadHeap = {};
    uploadHeap.Type = D3D12_HEAP_TYPE_UPLOAD;

    D3D12_RESOURCE_DESC vBufferDesc = {};
    vBufferDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    vBufferDesc.Width = vertSize;
    vBufferDesc.Height = 1;
    vBufferDesc.DepthOrArraySize = 1;
    vBufferDesc.MipLevels = 1;
    vBufferDesc.Format = DXGI_FORMAT_UNKNOWN;
    vBufferDesc.SampleDesc.Count = 1;
    vBufferDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

    HRESULT hr = m_Device->CreateCommittedResource(
        &uploadHeap,
        D3D12_HEAP_FLAG_NONE,
        &vBufferDesc,
        D3D12_RESOURCE_STATE_GENERIC_READ,
        nullptr,
        IID_PPV_ARGS(&mesh.VertexBuffer)
    );

    if (FAILED(hr)) {
        std::cerr << "[D3D12 ERROR] Failed to create Vertex Buffer! HRESULT: " << hr << std::endl;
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

        hr = m_Device->CreateCommittedResource(
            &uploadHeap,
            D3D12_HEAP_FLAG_NONE,
            &iBufferDesc,
            D3D12_RESOURCE_STATE_GENERIC_READ,
            nullptr,
            IID_PPV_ARGS(&mesh.IndexBuffer)
        );

        if (SUCCEEDED(hr)) {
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

    std::cout << "[D3D12] Native 3D Primitive Meshes (Cube: " << m_CubeMesh.VertexCount
              << " verts, Floor: " << m_FloorMesh.VertexCount
              << " verts, Cylinder: " << m_CylinderMesh.VertexCount
              << " verts, Sphere: " << m_SphereMesh.VertexCount << " verts) created in GPU memory." << std::endl;

    // Create 1x1 Default White Texture at Descriptor Index 2
    uint8_t whitePixel[4] = { 255, 255, 255, 255 };
    uintptr_t whiteHandle = CreateUITexture(1, 1, whitePixel, false);
    if (whiteHandle != 0) {
        m_DefaultWhiteSrvGpu.ptr = whiteHandle;
        std::cout << "[D3D12 SUCCESS] Default 1x1 White Texture active at SRV Heap[2]!" << std::endl;
    }

    // Create 1x1 Default Flat Normal Texture at Descriptor Index 3 (0, 0, 1 tangent normal)
    uint8_t normalPixel[4] = { 128, 128, 255, 255 };
    uintptr_t normalHandle = CreateUITexture(1, 1, normalPixel, false);
    if (normalHandle != 0) {
        m_DefaultNormalSrvGpu.ptr = normalHandle;
        std::cout << "[D3D12 SUCCESS] Default 1x1 Flat Normal Texture active at SRV Heap[3]!" << std::endl;
    }

    // Create 1x1 Default ARM Texture at Descriptor Index 4 (AO=1.0, Roughness=0.5, Metallic=0.0)
    uint8_t armPixel[4] = { 255, 128, 0, 255 };
    uintptr_t armHandle = CreateUITexture(1, 1, armPixel, false);
    if (armHandle != 0) {
        m_DefaultArmSrvGpu.ptr = armHandle;
        std::cout << "[D3D12 SUCCESS] Default 1x1 ARM (Roughness/Metal) Texture active at SRV Heap[4]!" << std::endl;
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
    if (!m_Initialized || !m_Device || !m_CommandQueue || !m_SrvHeap || !rgbaPixels || width <= 0 || height <= 0 ||
        m_NextUITextureDescriptor >= MAX_UI_TEXTURES) {
        return 0;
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

    D3D12_HEAP_PROPERTIES defaultHeap = {};
    defaultHeap.Type = D3D12_HEAP_TYPE_DEFAULT;
    Microsoft::WRL::ComPtr<ID3D12Resource> texture;
    HRESULT hr = m_Device->CreateCommittedResource(&defaultHeap, D3D12_HEAP_FLAG_NONE, &textureDesc,
        D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&texture));
    if (FAILED(hr)) return 0;

    std::vector<D3D12_PLACED_SUBRESOURCE_FOOTPRINT> layouts(mipLevels);
    std::vector<UINT> numRows(mipLevels);
    std::vector<UINT64> rowSizesInBytes(mipLevels);
    UINT64 uploadBytes = 0;
    m_Device->GetCopyableFootprints(&textureDesc, 0, mipLevels, 0, layouts.data(), numRows.data(), rowSizesInBytes.data(), &uploadBytes);
    if (uploadBytes == 0) return 0;

    D3D12_HEAP_PROPERTIES uploadHeap = {};
    uploadHeap.Type = D3D12_HEAP_TYPE_UPLOAD;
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
    hr = m_Device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &uploadDesc,
        D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&uploadBuffer));
    if (FAILED(hr)) return 0;

    uint8_t* mapped = nullptr;
    D3D12_RANGE noRead = { 0, 0 };
    hr = uploadBuffer->Map(0, &noRead, reinterpret_cast<void**>(&mapped));
    if (FAILED(hr) || !mapped) return 0;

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
    if (FAILED(hr)) return 0;
    Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> commandList;
    hr = m_Device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr,
                                    IID_PPV_ARGS(&commandList));
    if (FAILED(hr)) return 0;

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
    if (FAILED(commandList->Close())) return 0;

    Microsoft::WRL::ComPtr<ID3D12Fence> uploadFence;
    hr = m_Device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&uploadFence));
    if (FAILED(hr)) return 0;
    HANDLE completionEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);
    if (!completionEvent) return 0;
    ID3D12CommandList* lists[] = { commandList.Get() };
    m_CommandQueue->ExecuteCommandLists(1, lists);
    hr = m_CommandQueue->Signal(uploadFence.Get(), 1);
    if (SUCCEEDED(hr) && uploadFence->GetCompletedValue() < 1) {
        hr = uploadFence->SetEventOnCompletion(1, completionEvent);
        if (SUCCEEDED(hr)) WaitForSingleObject(completionEvent, INFINITE);
    }
    CloseHandle(completionEvent);
    if (FAILED(hr)) return 0;

    const uint32_t descriptorIndex = m_NextUITextureDescriptor++;
    D3D12_SHADER_RESOURCE_VIEW_DESC srv = {};
    srv.Format = textureDesc.Format;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv.Texture2D.MipLevels = mipLevels;
    D3D12_CPU_DESCRIPTOR_HANDLE cpu = m_SrvHeap->GetCPUDescriptorHandleForHeapStart();
    cpu.ptr += static_cast<SIZE_T>(descriptorIndex) * m_SrvDescriptorSize;
    m_Device->CreateShaderResourceView(texture.Get(), &srv, cpu);

    D3D12_GPU_DESCRIPTOR_HANDLE gpu = m_SrvHeap->GetGPUDescriptorHandleForHeapStart();
    gpu.ptr += static_cast<UINT64>(descriptorIndex) * m_SrvDescriptorSize;
    m_UITextures.push_back(std::move(texture));
    return static_cast<uintptr_t>(gpu.ptr);
}

void D3D12Device::SetTerrain(::Hela::Terrain* terrain) noexcept {
    if (m_Terrain == terrain) return;
    m_Terrain = terrain;
    m_TerrainMeshRevision = std::numeric_limits<uint64_t>::max();
}

void D3D12Device::RenderScene(const void* scenePtr, const void* cameraPtr, float deltaTime) {
    if (!m_Initialized || !m_CommandList) return;

    const uint64_t completedFence = m_Fence ? m_Fence->GetCompletedValue() : 0;
    std::erase_if(m_RetiredTerrainMeshes, [completedFence](const RetiredTerrainMesh& retired) {
        return retired.FenceValue == 0 || completedFence >= retired.FenceValue;
    });
    auto retireCurrentTerrainMesh = [&]() {
        if (!m_TerrainMesh.VertexBuffer && !m_TerrainMesh.IndexBuffer) return;
        const uint64_t fence = m_LastSubmittedFenceValue;
        if (fence != 0 && completedFence < fence) {
            m_RetiredTerrainMeshes.push_back({ std::move(m_TerrainMesh), fence });
        } else {
            m_TerrainMesh = {};
        }
    };

    if (!m_Terrain) {
        retireCurrentTerrainMesh();
        m_TerrainMeshRevision = 0;
    } else if (m_Terrain->IsInitialized() && m_TerrainMeshRevision != m_Terrain->GetMeshRevision()) {
        const auto& sourceVertices = m_Terrain->GetMeshVertices();
        const auto& indices = m_Terrain->GetMeshIndices();
        if (!sourceVertices.empty() && !indices.empty() && indices.size() <= std::numeric_limits<uint32_t>::max()) {
            retireCurrentTerrainMesh();
            std::vector<Vertex3D> vertices;
            vertices.reserve(sourceVertices.size());
            for (const auto& source : sourceVertices) {
                Vertex3D vertex = {};
                vertex.px = source.Position.x;
                vertex.py = source.Position.y;
                vertex.pz = source.Position.z;
                vertex.nx = source.Normal.x;
                vertex.ny = source.Normal.y;
                vertex.nz = source.Normal.z;
                vertex.u = source.TexCoord.x;
                vertex.v = source.TexCoord.y;
                vertex.splatGrass = source.SplatWeights.x;
                vertex.splatDirt = source.SplatWeights.y;
                vertex.splatRock = source.SplatWeights.z;
                vertex.splatSnow = source.SplatWeights.w;
                vertices.push_back(vertex);
            }
            m_TerrainMesh = CreateMeshBuffer(vertices.data(), vertices.size() * sizeof(Vertex3D), sizeof(Vertex3D),
                indices.data(), static_cast<uint32_t>(indices.size()));
        } else {
            retireCurrentTerrainMesh();
            m_TerrainMesh = {};
        }
        m_TerrainMeshRevision = m_Terrain->GetMeshRevision();
    }

    static float s_TimeAccumulator = 0.0f;
    s_TimeAccumulator += deltaTime;

    // 1. Camera View and Native Direct3D 12 Perspective Projection (Z in [0, 1])
    Mat4 view = Mat4::Identity();
    Vec3 camPos = {0.0f, 2.7f, 9.0f};
    const Camera3D* camera = static_cast<const Camera3D*>(cameraPtr);

    if (camera) {
        view = camera->GetViewMatrix();
        camPos = camera->GetPosition();
    }

    float vpX = (m_ViewportWidth > 0.0f) ? m_ViewportX : 0.0f;
    float vpY = (m_ViewportHeight > 0.0f) ? m_ViewportY : 0.0f;
    float vpW = (m_ViewportWidth > 0.0f) ? m_ViewportWidth : static_cast<float>(m_Width);
    float vpH = (m_ViewportHeight > 0.0f) ? m_ViewportHeight : static_cast<float>(m_Height);

    float fov = ToRadians(55.0f);
    float aspect = (vpH > 0.0f) ? (vpW / vpH) : (16.0f / 9.0f);

    Mat4 proj;
    float tanHalfFov = std::tan(fov / 2.0f);
    float zNear = 0.1f;
    float zFar = 1000.0f;
    proj.m[0] = 1.0f / (aspect * tanHalfFov);
    proj.m[5] = 1.0f / tanHalfFov;
    proj.m[10] = -zFar / (zFar - zNear);
    proj.m[11] = -1.0f;
    proj.m[14] = -(zFar * zNear) / (zFar - zNear);
    proj.m[15] = 0.0f;

    Mat4 viewProj = proj * view;

    // Fast Frustum Culler for Zero-Overhead Entity Visibility Pruning
    struct FrustumCuller {
        Vec4 planes[6];

        void Extract(const Mat4& m) {
            planes[0] = Vec4(m.m[3] + m.m[0], m.m[7] + m.m[4], m.m[11] + m.m[8], m.m[15] + m.m[12]);
            planes[1] = Vec4(m.m[3] - m.m[0], m.m[7] - m.m[4], m.m[11] - m.m[8], m.m[15] - m.m[12]);
            planes[2] = Vec4(m.m[3] + m.m[1], m.m[7] + m.m[5], m.m[11] + m.m[9], m.m[15] + m.m[13]);
            planes[3] = Vec4(m.m[3] - m.m[1], m.m[7] - m.m[5], m.m[11] - m.m[9], m.m[15] - m.m[13]);
            planes[4] = Vec4(m.m[2], m.m[6], m.m[10], m.m[14]);
            planes[5] = Vec4(m.m[3] - m.m[2], m.m[7] - m.m[6], m.m[11] - m.m[10], m.m[15] - m.m[14]);

            for (int i = 0; i < 6; ++i) {
                float len = std::sqrt(planes[i].x * planes[i].x + planes[i].y * planes[i].y + planes[i].z * planes[i].z);
                if (len > 1e-6f) planes[i] = planes[i] / len;
            }
        }

        bool IsSphereVisible(const Vec3& center, float radius) const {
            for (int i = 0; i < 6; ++i) {
                float dist = planes[i].x * center.x + planes[i].y * center.y + planes[i].z * center.z + planes[i].w;
                if (dist < -radius) return false;
            }
            return true;
        }
    };
    FrustumCuller cameraFrustum;
    cameraFrustum.Extract(viewProj);

    // 2. Compute Directional Sun & Atmosphere from Real-Time TimeOfDay
    float sunAngle = ((m_TimeOfDay - 6.0f) / 24.0f) * 2.0f * PI;
    Vec3 sunDir = Vec3(std::cos(sunAngle), std::sin(sunAngle), 0.35f).Normalized();
    float sunHeight = sunDir.y;

    Vec3 sunColor;
    Vec3 ambientColor;
    float sunIntensity = 3.6f * m_SunIntensityMultiplier;
    Vec3 fogColor = m_FogColor;

    if (sunHeight > 0.08f) {
        float dayT = std::clamp((sunHeight - 0.08f) / 0.40f, 0.0f, 1.0f);
        sunColor = Vec3(1.0f, 0.96f, 0.88f) * (1.15f + 0.35f * dayT);
        // A neutral daylight fill keeps unlit stone faces from falling to black.
        ambientColor = Vec3(0.32f, 0.30f, 0.26f) * (0.85f + 0.30f * dayT);
        fogColor = Vec3(0.68f, 0.78f, 0.92f);
    } else if (sunHeight > -0.15f) {
        float sunsetT = (sunHeight + 0.15f) / 0.23f;
        sunColor = Vec3(1.0f, 0.58f, 0.22f) * (1.20f + 0.45f * sunsetT);
        ambientColor = Vec3(0.18f, 0.12f, 0.16f) * (0.75f + 0.30f * sunsetT);
        fogColor = Vec3(0.85f, 0.55f, 0.40f);
    } else {
        sunColor = Vec3(0.22f, 0.32f, 0.55f) * 0.75f;
        ambientColor = Vec3(0.04f, 0.06f, 0.10f);
        fogColor = Vec3(0.06f, 0.09f, 0.16f);
    }

    Vec3 effectiveLightDir = (sunHeight > -0.15f) ? sunDir : (sunDir * -1.0f).Normalized();
    Vec3 focusPos = camPos;
    focusPos.y = 0.5f;

    float shadowTexel = 48.0f / static_cast<float>(SHADOW_MAP_SIZE);
    focusPos.x = std::floor(focusPos.x / shadowTexel) * shadowTexel;
    focusPos.z = std::floor(focusPos.z / shadowTexel) * shadowTexel;

    Vec3 lightPos = focusPos + effectiveLightDir * 40.0f;
    Vec3 lightUp = (std::abs(effectiveLightDir.y) > 0.95f) ? Vec3(0.0f, 0.0f, 1.0f) : Vec3(0.0f, 1.0f, 0.0f);
    Mat4 lightView = Mat4::LookAt(lightPos, focusPos, lightUp);

    float orthoHalfWidth = 24.0f;
    float orthoHalfHeight = 24.0f;
    float lzNear = 0.5f;
    float lzFar = 85.0f;
    Mat4 lightProj = Mat4::Identity();
    lightProj.m[0] = 1.0f / orthoHalfWidth;
    lightProj.m[5] = 1.0f / orthoHalfHeight;
    lightProj.m[10] = -1.0f / (lzFar - lzNear);
    lightProj.m[14] = -lzNear / (lzFar - lzNear);
    lightProj.m[15] = 1.0f;

    Mat4 lightSpaceMatrix = lightProj * lightView;

    // 3. Update Scene Constants (b0)
    D3D12SceneConstants sceneConsts = {};
    sceneConsts.ViewProj = viewProj;
    sceneConsts.LightSpaceMatrix = lightSpaceMatrix;
    sceneConsts.CameraPos = camPos;
    sceneConsts.Time = s_TimeAccumulator;
    sceneConsts.SunDir = sunDir;
    sceneConsts.SunIntensity = sunIntensity;
    sceneConsts.SunColor = sunColor;
    sceneConsts.HasShadowMap = (m_ShadowMap != nullptr) ? 1.0f : 0.0f;
    sceneConsts.AmbientColor = ambientColor;
    sceneConsts.FogDensity = m_FogDensity;
    sceneConsts.FogColor = fogColor;
    sceneConsts.TimeOfDay = m_TimeOfDay;

    // Collect up to 8 Point Lights from active Scene entities
    int lightCount = 0;
    if (scenePtr) {
        const auto* scene = static_cast<const Scene*>(scenePtr);
        struct CandidateLight {
            D3D12PointLight Light;
            float DistSq = 0.0f;
        };
        std::vector<CandidateLight> candidates;
        candidates.reserve(scene->GetEntities().size());
        for (const auto& ent : scene->GetEntities()) {
            if (!ent.Tag.Active || !ent.HasPointLight || ent.PointLight.Intensity <= 0.0f) continue;
            float flicker = ent.PointLight.Flickers ?
                (std::sin(s_TimeAccumulator * (ent.PointLight.FlickerSpeed * 0.25f)) * 0.15f + 1.0f) : 1.0f;
            Vec3 worldPos = scene->GetWorldPosition(ent.ID);
            float distSq = (worldPos - camPos).LengthSquared();
            candidates.push_back({ { worldPos, ent.PointLight.Intensity * flicker, ent.PointLight.Color, ent.PointLight.Radius }, distSq });
        }
        std::sort(candidates.begin(), candidates.end(), [](const CandidateLight& a, const CandidateLight& b) {
            return a.DistSq < b.DistSq;
        });
        for (size_t i = 0; i < candidates.size() && lightCount < 8; ++i) {
            sceneConsts.Lights[lightCount++] = candidates[i].Light;
        }
    }
    // Atmospheric fallback lights if scene has no active point lights
    if (lightCount == 0) {
        float flameFlicker = std::sin(s_TimeAccumulator * 8.0f) * 0.15f + std::cos(s_TimeAccumulator * 18.4f) * 0.1f + 1.4f;
        sceneConsts.Lights[0] = { {0.0f, 1.8f, 0.0f}, 2.5f, {0.1f, 0.85f, 1.0f}, 12.0f }; // Central Cyber Relic
        sceneConsts.Lights[1] = { {-3.6f, 1.2f, -3.6f}, flameFlicker * 1.8f, {1.0f, 0.55f, 0.15f}, 9.0f };
        sceneConsts.Lights[2] = { { 3.6f, 1.2f, -3.6f}, flameFlicker * 1.7f, {1.0f, 0.55f, 0.15f}, 9.0f };
        sceneConsts.Lights[3] = { {-3.6f, 1.2f,  3.6f}, flameFlicker * 1.9f, {1.0f, 0.55f, 0.15f}, 9.0f };
        sceneConsts.Lights[4] = { { 3.6f, 1.2f,  3.6f}, flameFlicker * 1.8f, {1.0f, 0.55f, 0.15f}, 9.0f };
    }

    if (m_SceneConstantBufferMapped[m_FrameIndex]) {
        memcpy(m_SceneConstantBufferMapped[m_FrameIndex], &sceneConsts, sizeof(D3D12SceneConstants));
    }

    uint8_t* objMappedBase = static_cast<uint8_t*>(m_ObjectConstantBufferMapped[m_FrameIndex]);
    if (!objMappedBase) return;

    // 4. Setup Floor Object Constants (Slot 0)
    uint32_t floorObjIdx = 0;
    D3D12ObjectConstants floorObj = {};
    floorObj.World = Mat4::Identity();
    floorObj.Albedo = Vec4(0.38f, 0.39f, 0.42f, 1.0f); // Sleek stone courtyard ground
    floorObj.Metallic = 0.05f;
    floorObj.Roughness = 0.85f;
    floorObj.Emissive = 0.0f;
    floorObj.Pad0 = 0.0f; // Material: Cobblestone
    memcpy(objMappedBase + (floorObjIdx * sizeof(D3D12ObjectConstants)), &floorObj, sizeof(D3D12ObjectConstants));

    // 5. Setup terrain then scene object constants.
    struct EntityRenderItem {
        uint32_t ObjIndex = 0;
        const EntityRecord* Entity = nullptr;
        D3D12_GPU_DESCRIPTOR_HANDLE AlbedoHandle = {};
        D3D12_GPU_DESCRIPTOR_HANDLE NormalHandle = {};
        D3D12_GPU_DESCRIPTOR_HANDLE ArmHandle = {};
    };
    std::vector<EntityRenderItem> entitiesToRender;
    uint32_t nextObjIdx = 1;
    uint32_t terrainObjIdx = 0xFFFFFFFF;
    if (m_TerrainMesh.IndexCount > 0 && nextObjIdx < MAX_D3D12_OBJECTS) {
        D3D12ObjectConstants terrainObj = {};
        terrainObj.World = Mat4::Identity();
        terrainObj.Albedo = Vec4(1.0f, 1.0f, 1.0f, 1.0f);
        terrainObj.Metallic = 0.0f;
        terrainObj.Roughness = 0.88f;
        terrainObj.Emissive = 0.0f;
        terrainObj.Pad0 = 100.0f; // Material: Procedural Terrain Splatting
        terrainObjIdx = nextObjIdx++;
        memcpy(objMappedBase + (terrainObjIdx * sizeof(D3D12ObjectConstants)), &terrainObj, sizeof(D3D12ObjectConstants));
    }

    if (scenePtr) {
        const auto* scene = static_cast<const Scene*>(scenePtr);
        for (const auto& entity : scene->GetEntities()) {
            if (!entity.Tag.Active || !entity.HasMesh || entity.Mesh.Shape == MeshShape::None) continue;
            // The player character is rendered by the dedicated CharacterModel (OpenGL skinned path).
            // Skip it here so the D3D12 ECS pass never overlays a static cube/unskinned mesh on top.
            if (IsPlayerEntity(entity)) continue;
            if (nextObjIdx >= MAX_D3D12_OBJECTS) break;

            // Frustum Culling Optimization: Skip off-screen entities
            Vec3 pos = entity.Transform.Position;
            Vec3 scale = entity.Transform.Scale;
            float maxDim = std::max({ std::abs(scale.x), std::abs(scale.y), std::abs(scale.z) });
            float boundRadius = maxDim * 2.2f + 0.8f;
            if (!cameraFrustum.IsSphereVisible(pos, boundRadius)) {
                continue; // Offscreen entity culled!
            }

            D3D12ObjectConstants obj = {};
            obj.World = entity.Transform.GetTransform();
            obj.Metallic = entity.Mesh.Metallic;
            obj.Roughness = entity.Mesh.Roughness;
            obj.Emissive = entity.Mesh.Emissive;

            D3D12_GPU_DESCRIPTOR_HANDLE albHandle = m_DefaultWhiteSrvGpu;
            D3D12_GPU_DESCRIPTOR_HANDLE normHandle = m_DefaultNormalSrvGpu;
            D3D12_GPU_DESCRIPTOR_HANDLE armHandle = m_DefaultArmSrvGpu;

            if (entity.Mesh.Shape == MeshShape::CustomModel && !entity.Mesh.ModelPath.empty()) {
                albHandle = GetOrCreateCustomTexture(entity.Mesh.ModelPath, entity.Mesh.AlbedoTexturePath, D3D12TextureRole::Albedo);
                normHandle = GetOrCreateCustomTexture(entity.Mesh.ModelPath, entity.Mesh.NormalTexturePath, D3D12TextureRole::Normal);
                armHandle = GetOrCreateCustomTexture(entity.Mesh.ModelPath, entity.Mesh.RoughnessTexturePath, D3D12TextureRole::ARM);

                if (albHandle.ptr != m_DefaultWhiteSrvGpu.ptr && albHandle.ptr != 0) {
                    obj.HasAlbedoTex = 1.0f;
                    obj.Albedo = Vec4(1.0f, 1.0f, 1.0f, 1.0f);
                    obj.Pad0 = 4.0f;
                }
                if (normHandle.ptr != m_DefaultNormalSrvGpu.ptr && normHandle.ptr != 0) {
                    obj.HasNormalTex = 1.0f;
                }
                if (armHandle.ptr != m_DefaultArmSrvGpu.ptr && armHandle.ptr != 0) {
                    obj.HasArmTex = 1.0f;
                }
            } else {
                if (!entity.Mesh.AlbedoTexturePath.empty()) {
                    albHandle = GetOrCreateCustomTexture("", entity.Mesh.AlbedoTexturePath, D3D12TextureRole::Albedo);
                    if (albHandle.ptr != m_DefaultWhiteSrvGpu.ptr && albHandle.ptr != 0) {
                        obj.HasAlbedoTex = 1.0f;
                        obj.Albedo = Vec4(1.0f, 1.0f, 1.0f, 1.0f);
                        obj.Pad0 = 4.0f;
                    }
                }
                if (!entity.Mesh.NormalTexturePath.empty()) {
                    normHandle = GetOrCreateCustomTexture("", entity.Mesh.NormalTexturePath, D3D12TextureRole::Normal);
                    if (normHandle.ptr != m_DefaultNormalSrvGpu.ptr && normHandle.ptr != 0) {
                        obj.HasNormalTex = 1.0f;
                    }
                }
                if (!entity.Mesh.RoughnessTexturePath.empty()) {
                    armHandle = GetOrCreateCustomTexture("", entity.Mesh.RoughnessTexturePath, D3D12TextureRole::ARM);
                    if (armHandle.ptr != m_DefaultArmSrvGpu.ptr && armHandle.ptr != 0) {
                        obj.HasArmTex = 1.0f;
                    }
                }
            }

            if (obj.HasAlbedoTex < 0.5f) {
                switch (entity.Mesh.MaterialType) {
                    case PBRMaterialType::FloorCobblestone:
                        obj.Albedo = Vec4(0.38f, 0.34f, 0.29f, 1.0f);
                        if (obj.Roughness == 0.5f) obj.Roughness = 0.85f;
                        obj.Metallic = 0.04f;
                        obj.Pad0 = 0.0f;
                        break;
                    case PBRMaterialType::RelicCyberGold:
                        obj.Albedo = Vec4(1.0f, 0.84f, 0.32f, 1.0f);
                        obj.Metallic = 0.92f;
                        obj.Roughness = 0.20f;
                        obj.Emissive = 0.55f;
                        obj.Pad0 = 1.0f;
                        break;
                    case PBRMaterialType::PillarMarble:
                        obj.Albedo = Vec4(0.50f, 0.44f, 0.36f, 1.0f);
                        if (obj.Roughness == 0.5f) obj.Roughness = 0.72f;
                        obj.Metallic = 0.02f;
                        obj.Pad0 = 2.0f;
                        break;
                    case PBRMaterialType::TeakWood:
                        obj.Albedo = Vec4(0.48f, 0.30f, 0.18f, 1.0f);
                        if (obj.Roughness == 0.5f) obj.Roughness = 0.65f;
                        obj.Metallic = 0.0f;
                        obj.Pad0 = 3.0f;
                        break;
                    default:
                        obj.Albedo = Vec4(0.72f, 0.74f, 0.78f, 1.0f);
                        if (obj.Roughness == 0.5f) obj.Roughness = 0.45f;
                        obj.Metallic = 0.1f;
                        obj.Pad0 = 4.0f;
                        break;
                }

                // Custom Crystalline glow for crystal obelisks
                if (entity.Mesh.ModelPath.find("crystal") != std::string::npos) {
                    obj.Albedo = Vec4(0.25f, 0.80f, 1.0f, 1.0f);
                    obj.Emissive = 1.25f + 0.35f * std::sin(s_TimeAccumulator * 2.5f);
                    obj.Roughness = 0.12f;
                    obj.Metallic = 0.08f;
                }
            }

            memcpy(objMappedBase + (nextObjIdx * sizeof(D3D12ObjectConstants)), &obj, sizeof(D3D12ObjectConstants));
            entitiesToRender.push_back({ nextObjIdx, &entity, albHandle, normHandle, armHandle });
            nextObjIdx++;
        }
    }

    // -------------------------------------------------------------------------
    // 5. GPU Hit Sparks Physics Update & Constants
    // -------------------------------------------------------------------------
    std::vector<uint32_t> sparkObjIndices;
    for (auto& s : m_Sparks) {
        if (!s.Active) continue;
        s.Position = s.Position + s.Velocity * deltaTime;
        s.Velocity.y -= 14.5f * deltaTime; // Gravity
        s.Velocity.x *= 0.95f; // Drag
        s.Velocity.z *= 0.95f;
        s.Life -= deltaTime;
        if (s.Life <= 0.0f) {
            s.Active = false;
            continue;
        }

        if (nextObjIdx < MAX_D3D12_OBJECTS) {
            float lifePct = std::clamp(s.Life / s.MaxLife, 0.0f, 1.0f);
            float sz = s.Size * (0.4f + 0.6f * lifePct);

            TransformComponent sparkTr(s.Position, Vec3(0, 0, 0), Vec3(sz, sz, sz));
            D3D12ObjectConstants sparkObj = {};
            sparkObj.World = sparkTr.GetTransform();
            sparkObj.Albedo = s.Color;
            sparkObj.Emissive = 14.0f * lifePct; // Blazing radiant flash
            sparkObj.Roughness = 0.0f;
            sparkObj.Metallic = 0.9f;

            uint32_t sparkIdx = nextObjIdx++;
            memcpy(objMappedBase + (sparkIdx * sizeof(D3D12ObjectConstants)), &sparkObj, sizeof(D3D12ObjectConstants));
            sparkObjIndices.push_back(sparkIdx);
        }
    }

    auto resolveEntityMesh = [this](const EntityRecord& entity) -> D3D12MeshBuffer {
        if (entity.Mesh.Shape == MeshShape::CustomModel && !entity.Mesh.ModelPath.empty()) {
            return GetOrCreateCustomMesh(entity.Mesh.ModelPath);
        }
        switch (entity.Mesh.Shape) {
            case MeshShape::Cylinder: return m_CylinderMesh;
            case MeshShape::Sphere: return m_SphereMesh;
            case MeshShape::Cube: return m_CubeMesh;
            case MeshShape::None:
            case MeshShape::CustomModel:
            default: return {};
        }
    };
    auto drawEntityMesh = [this, &resolveEntityMesh](uint32_t objectIndex, const EntityRecord& entity) {
        D3D12MeshBuffer mesh = resolveEntityMesh(entity);
        if (mesh.VertexCount == 0) return;
        m_CommandList->SetGraphicsRootConstantBufferView(
            1, m_ObjectConstantBuffer[m_FrameIndex]->GetGPUVirtualAddress() +
                (objectIndex * sizeof(D3D12ObjectConstants)));
        m_CommandList->IASetVertexBuffers(0, 1, &mesh.VertexBufferView);
        if (mesh.IndexCount > 0) {
            m_CommandList->IASetIndexBuffer(&mesh.IndexBufferView);
            m_CommandList->DrawIndexedInstanced(mesh.IndexCount, 1, 0, 0, 0);
        } else {
            m_CommandList->DrawInstanced(mesh.VertexCount, 1, 0, 0);
        }
    };

    // =========================================================================
    // PASS 1: Directional Cascaded Shadow Map Pass (2048x2048 Depth-Only)
    // =========================================================================
    if (m_ShadowMap && m_ShadowPSO && m_ShadowRootSig) {
        // Transition Shadow Map to DEPTH_WRITE
        D3D12_RESOURCE_BARRIER barrier = {};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
        barrier.Transition.pResource = m_ShadowMap.Get();
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_DEPTH_WRITE;
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        m_CommandList->ResourceBarrier(1, &barrier);

        D3D12_VIEWPORT shadowVp = { 0.0f, 0.0f, static_cast<float>(SHADOW_MAP_SIZE), static_cast<float>(SHADOW_MAP_SIZE), 0.0f, 1.0f };
        D3D12_RECT shadowScissor = { 0, 0, static_cast<LONG>(SHADOW_MAP_SIZE), static_cast<LONG>(SHADOW_MAP_SIZE) };
        m_CommandList->RSSetViewports(1, &shadowVp);
        m_CommandList->RSSetScissorRects(1, &shadowScissor);

        m_CommandList->OMSetRenderTargets(0, nullptr, FALSE, &m_ShadowDsvHandle);
        m_CommandList->ClearDepthStencilView(m_ShadowDsvHandle, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);

        m_CommandList->SetGraphicsRootSignature(m_ShadowRootSig.Get());
        m_CommandList->SetPipelineState(m_ShadowPSO.Get());
        m_CommandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        m_CommandList->SetGraphicsRootConstantBufferView(0, m_SceneConstantBuffer[m_FrameIndex]->GetGPUVirtualAddress());

        if (terrainObjIdx != 0xFFFFFFFF && m_TerrainMesh.IndexBuffer) {
            m_CommandList->SetGraphicsRootConstantBufferView(1, m_ObjectConstantBuffer[m_FrameIndex]->GetGPUVirtualAddress() + (terrainObjIdx * sizeof(D3D12ObjectConstants)));
            m_CommandList->IASetVertexBuffers(0, 1, &m_TerrainMesh.VertexBufferView);
            m_CommandList->IASetIndexBuffer(&m_TerrainMesh.IndexBufferView);
            m_CommandList->DrawIndexedInstanced(m_TerrainMesh.IndexCount, 1, 0, 0, 0);
        }

        for (const auto& item : entitiesToRender) {
            uint32_t objIdx = item.ObjIndex;
            const auto* entity = item.Entity;
            if (!entity->Mesh.CastsShadow) continue;
            drawEntityMesh(objIdx, *entity);
        }

        // Transition Shadow Map back to PIXEL_SHADER_RESOURCE
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_DEPTH_WRITE;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        m_CommandList->ResourceBarrier(1, &barrier);
    }

    // =========================================================================
    // PASS 2: Main SwapChain BackBuffer Pass (Skybox + PBR Geometry + Shadows)
    // =========================================================================
    D3D12_VIEWPORT vp = { vpX, vpY, vpW, vpH, 0.0f, 1.0f };
    D3D12_RECT scissor = { static_cast<LONG>(vpX), static_cast<LONG>(vpY), static_cast<LONG>(vpX + vpW), static_cast<LONG>(vpY + vpH) };
    m_CommandList->RSSetViewports(1, &vp);
    m_CommandList->RSSetScissorRects(1, &scissor);

    D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = m_RtvHeap->GetCPUDescriptorHandleForHeapStart();
    rtvHandle.ptr += m_FrameIndex * m_RtvDescriptorSize;
    D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = m_DsvHeap->GetCPUDescriptorHandleForHeapStart();
    m_CommandList->OMSetRenderTargets(1, &rtvHandle, FALSE, &dsvHandle);

    // 2A. Procedural Atmospheric Skybox Pass
    if (m_SkyboxPSO && m_SkyboxRootSig && m_CubeMesh.VertexCount > 0) {
        m_CommandList->SetGraphicsRootSignature(m_SkyboxRootSig.Get());
        m_CommandList->SetPipelineState(m_SkyboxPSO.Get());
        m_CommandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        m_CommandList->SetGraphicsRootConstantBufferView(0, m_SceneConstantBuffer[m_FrameIndex]->GetGPUVirtualAddress());
        m_CommandList->IASetVertexBuffers(0, 1, &m_CubeMesh.VertexBufferView);
        m_CommandList->DrawInstanced(m_CubeMesh.VertexCount, 1, 0, 0);
    }

    // 2B. Main PBR Geometry Pass with Cook-Torrance GGX & 3x3 PCF Soft Shadows
    if (m_PbrPSO && m_RootSignature) {
        m_CommandList->SetGraphicsRootSignature(m_RootSignature.Get());
        m_CommandList->SetPipelineState(m_PbrPSO.Get());
        m_CommandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        m_CommandList->SetGraphicsRootConstantBufferView(0, m_SceneConstantBuffer[m_FrameIndex]->GetGPUVirtualAddress());

        // Bind Shadow Map SRV Table at Root Parameter 2
        ID3D12DescriptorHeap* heaps[] = { m_SrvHeap.Get() };
        m_CommandList->SetDescriptorHeaps(1, heaps);
        m_CommandList->SetGraphicsRootDescriptorTable(2, m_ShadowSrvGpu);

        // Bind default textures for terrain / floor at Root Parameters 3, 4, 5
        m_CommandList->SetGraphicsRootDescriptorTable(3, m_DefaultWhiteSrvGpu);
        m_CommandList->SetGraphicsRootDescriptorTable(4, m_DefaultNormalSrvGpu);
        m_CommandList->SetGraphicsRootDescriptorTable(5, m_DefaultArmSrvGpu);

        // Draw terrain when a project has one; otherwise use the starter floor.
        if (terrainObjIdx != 0xFFFFFFFF && m_TerrainMesh.IndexBuffer) {
            m_CommandList->SetGraphicsRootConstantBufferView(1, m_ObjectConstantBuffer[m_FrameIndex]->GetGPUVirtualAddress() + (terrainObjIdx * sizeof(D3D12ObjectConstants)));
            m_CommandList->IASetVertexBuffers(0, 1, &m_TerrainMesh.VertexBufferView);
            m_CommandList->IASetIndexBuffer(&m_TerrainMesh.IndexBufferView);
            m_CommandList->DrawIndexedInstanced(m_TerrainMesh.IndexCount, 1, 0, 0, 0);
        } else if (m_FloorMesh.VertexCount > 0) {
            m_CommandList->SetGraphicsRootConstantBufferView(1, m_ObjectConstantBuffer[m_FrameIndex]->GetGPUVirtualAddress() + (floorObjIdx * sizeof(D3D12ObjectConstants)));
            m_CommandList->IASetVertexBuffers(0, 1, &m_FloorMesh.VertexBufferView);
            m_CommandList->DrawInstanced(m_FloorMesh.VertexCount, 1, 0, 0);
        }

        // Draw Scene Entities
        for (const auto& item : entitiesToRender) {
            uint32_t objIdx = item.ObjIndex;
            const auto* entity = item.Entity;
            D3D12_GPU_DESCRIPTOR_HANDLE alb = (item.AlbedoHandle.ptr != 0) ? item.AlbedoHandle : m_DefaultWhiteSrvGpu;
            D3D12_GPU_DESCRIPTOR_HANDLE norm = (item.NormalHandle.ptr != 0) ? item.NormalHandle : m_DefaultNormalSrvGpu;
            D3D12_GPU_DESCRIPTOR_HANDLE arm = (item.ArmHandle.ptr != 0) ? item.ArmHandle : m_DefaultArmSrvGpu;

            m_CommandList->SetGraphicsRootDescriptorTable(3, alb);
            m_CommandList->SetGraphicsRootDescriptorTable(4, norm);
            m_CommandList->SetGraphicsRootDescriptorTable(5, arm);

            drawEntityMesh(objIdx, *entity);
        }

        // Restore default textures for hero, sword, ribbons, sparks
        m_CommandList->SetGraphicsRootDescriptorTable(3, m_DefaultWhiteSrvGpu);
        m_CommandList->SetGraphicsRootDescriptorTable(4, m_DefaultNormalSrvGpu);
        m_CommandList->SetGraphicsRootDescriptorTable(5, m_DefaultArmSrvGpu);

        // Draw Real-Time GPU Hit Sparks (Glowing radiant particle bursts)
        if (!sparkObjIndices.empty() && m_CubeMesh.VertexCount > 0) {
            m_CommandList->IASetVertexBuffers(0, 1, &m_CubeMesh.VertexBufferView);
            for (uint32_t sIdx : sparkObjIndices) {
                m_CommandList->SetGraphicsRootConstantBufferView(1, m_ObjectConstantBuffer[m_FrameIndex]->GetGPUVirtualAddress() + (sIdx * sizeof(D3D12ObjectConstants)));
                m_CommandList->DrawInstanced(m_CubeMesh.VertexCount, 1, 0, 0);
            }
        }
    }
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
    if (!m_Device || !m_SrvHeap) return false;
    D3D12_CPU_DESCRIPTOR_HANDLE fontCpu = m_SrvHeap->GetCPUDescriptorHandleForHeapStart();
    D3D12_GPU_DESCRIPTOR_HANDLE fontGpu = m_SrvHeap->GetGPUDescriptorHandleForHeapStart();
    return ImGui_ImplDX12_Init(m_Device.Get(), FRAME_COUNT, DXGI_FORMAT_R8G8B8A8_UNORM, m_SrvHeap.Get(), fontCpu, fontGpu);
}

void D3D12Device::RenderUI() {
    if (!m_Initialized || !m_CommandList || !m_SrvHeap) return;

    ImDrawData* drawData = ImGui::GetDrawData();
    if (!drawData) return;

    ID3D12DescriptorHeap* heaps[] = { m_SrvHeap.Get() };
    m_CommandList->SetDescriptorHeaps(1, heaps);
    ImGui_ImplDX12_RenderDrawData(drawData, m_CommandList.Get());
}

} // namespace Hela::RHI::D3D12
