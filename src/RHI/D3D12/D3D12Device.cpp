#include "D3D12Device.h"
#include "../../Scene/Scene.h"
#include "../../Renderer/Camera.h"
#include <backends/imgui_impl_dx12.h>
#include <iostream>
#include <vector>
#include <cmath>
#include <fstream>
#include <sstream>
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
};
static_assert(sizeof(Vertex3D) == 32, "Vertex3D stride must be 32 bytes");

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
        if (m_RibbonVertexBuffer[i]) {
            m_RibbonVertexBuffer[i]->Unmap(0, nullptr);
            m_RibbonVertexBuffer[i].Reset();
            m_RibbonVertexBufferMapped[i] = nullptr;
        }
        m_RenderTargets[i].Reset();
        m_CommandAllocators[i].Reset();
    }

    for (auto& [path, mesh] : m_CustomMeshCache) {
        mesh.VertexBuffer.Reset();
        mesh.IndexBuffer.Reset();
    }
    m_CustomMeshCache.clear();

    m_CylinderMesh.VertexBuffer.Reset();
    m_CylinderMesh.IndexBuffer.Reset();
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
    srvHeapDesc.NumDescriptors = 64;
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
    hr = m_Device->CreateFence(m_FenceValues[m_FrameIndex], D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_Fence));
    if (FAILED(hr)) {
        std::cerr << "[D3D12 ERROR] Failed to create D3D12 Synchronization Fence!" << std::endl;
        return false;
    }
    m_FenceValues[m_FrameIndex]++;

    m_FenceEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);
    if (!m_FenceEvent) {
        std::cerr << "[D3D12 ERROR] Failed to create Fence Event handle!" << std::endl;
        return false;
    }

    return true;
}

void D3D12Device::WaitForPreviousFrame() {
    if (!m_Device || !m_CommandQueue || !m_Fence) return;

    const uint64_t fence = m_FenceValues[m_FrameIndex];
    m_CommandQueue->Signal(m_Fence.Get(), fence);
    m_FenceValues[m_FrameIndex]++;

    if (m_Fence->GetCompletedValue() < fence) {
        m_Fence->SetEventOnCompletion(fence, m_FenceEvent);
        WaitForSingleObject(m_FenceEvent, INFINITE);
    }

    m_FrameIndex = m_SwapChain->GetCurrentBackBufferIndex();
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

    // Advance frame index and synchronize
    const uint64_t currentFenceValue = m_FenceValues[m_FrameIndex];
    m_CommandQueue->Signal(m_Fence.Get(), currentFenceValue);

    m_FrameIndex = m_SwapChain->GetCurrentBackBufferIndex();

    // If next frame is still being processed on GPU, wait for its fence
    if (m_Fence->GetCompletedValue() < m_FenceValues[m_FrameIndex]) {
        m_Fence->SetEventOnCompletion(m_FenceValues[m_FrameIndex], m_FenceEvent);
        WaitForSingleObject(m_FenceEvent, INFINITE);
    }

    m_FenceValues[m_FrameIndex] = currentFenceValue + 1;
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

        D3D12_RESOURCE_DESC ribbonDesc = {};
        ribbonDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        ribbonDesc.Width = sizeof(Vertex3D) * MAX_RIBBON_VERTS;
        ribbonDesc.Height = 1;
        ribbonDesc.DepthOrArraySize = 1;
        ribbonDesc.MipLevels = 1;
        ribbonDesc.Format = DXGI_FORMAT_UNKNOWN;
        ribbonDesc.SampleDesc.Count = 1;
        ribbonDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

        hr = m_Device->CreateCommittedResource(
            &uploadHeap,
            D3D12_HEAP_FLAG_NONE,
            &ribbonDesc,
            D3D12_RESOURCE_STATE_GENERIC_READ,
            nullptr,
            IID_PPV_ARGS(&m_RibbonVertexBuffer[i])
        );
        if (SUCCEEDED(hr)) {
            m_RibbonVertexBuffer[i]->Map(0, &readRange, &m_RibbonVertexBufferMapped[i]);
        }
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
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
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
        shadowPsoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_BACK;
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
    // 2. Main PBR Cook-Torrance GGX Pipeline with 3x3 PCF Soft Shadows
    // -------------------------------------------------------------------------
    {
        D3D12_DESCRIPTOR_RANGE srvTableRange = {};
        srvTableRange.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        srvTableRange.NumDescriptors = 1;
        srvTableRange.BaseShaderRegister = 0; // t0: Shadow Map
        srvTableRange.RegisterSpace = 0;
        srvTableRange.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

        D3D12_ROOT_PARAMETER rootParams[3] = {};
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

        D3D12_STATIC_SAMPLER_DESC shadowSamplerDesc = {};
        shadowSamplerDesc.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        shadowSamplerDesc.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        shadowSamplerDesc.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        shadowSamplerDesc.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        shadowSamplerDesc.MipLODBias = 0;
        shadowSamplerDesc.MaxAnisotropy = 1;
        shadowSamplerDesc.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
        shadowSamplerDesc.BorderColor = D3D12_STATIC_BORDER_COLOR_OPAQUE_WHITE;
        shadowSamplerDesc.MinLOD = 0.0f;
        shadowSamplerDesc.MaxLOD = D3D12_FLOAT32_MAX;
        shadowSamplerDesc.ShaderRegister = 0; // s0
        shadowSamplerDesc.RegisterSpace = 0;
        shadowSamplerDesc.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        D3D12_ROOT_SIGNATURE_DESC rootSigDesc = {};
        rootSigDesc.NumParameters = 3;
        rootSigDesc.pParameters = rootParams;
        rootSigDesc.NumStaticSamplers = 1;
        rootSigDesc.pStaticSamplers = &shadowSamplerDesc;
        rootSigDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

        if (!createRootSig(rootSigDesc, m_RootSignature)) {
            std::cerr << "[D3D12 ERROR] Failed to create PBR Root Signature!" << std::endl;
            return false;
        }

        static const char* s_PbrShaderHLSL = R"hlsl(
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
};

cbuffer ObjectConstants : register(b1) {
    float4x4 g_World;
    float4 g_Albedo;
    float g_Metallic;
    float g_Roughness;
    float g_Emissive;
    float g_ObjPad;
};

Texture2D g_ShadowMap : register(t0);
SamplerState g_ShadowSampler : register(s0);

struct VS_INPUT {
    float3 Position : POSITION;
    float3 Normal   : NORMAL;
    float2 TexCoord : TEXCOORD;
};

struct PS_INPUT {
    float4 PositionH     : SV_POSITION;
    float3 WorldPos      : POSITION;
    float3 Normal        : NORMAL;
    float2 TexCoord      : TEXCOORD;
    float4 LightSpacePos : TEXCOORD1;
};

PS_INPUT VSMain(VS_INPUT input) {
    PS_INPUT output;
    float4 worldPos = mul(g_World, float4(input.Position, 1.0f));
    output.WorldPos = worldPos.xyz;
    output.PositionH = mul(g_ViewProj, worldPos);
    output.Normal = normalize(mul((float3x3)g_World, input.Normal));
    output.TexCoord = input.TexCoord;
    output.LightSpacePos = mul(g_LightSpaceMatrix, worldPos);
    return output;
}

static const float PI = 3.14159265359f;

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

float3 ACESFilm(float3 x) {
    float a = 2.51f;
    float b = 0.03f;
    float c = 2.43f;
    float d = 0.59f;
    float e = 0.14f;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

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
    float bias = max(0.0028f * (1.0f - NdotL), 0.0009f);
    float currentDepth = projCoords.z - bias;

    // 3x3 Percentage-Closer Filtering (PCF) Soft Shadowing
    float shadow = 0.0f;
    float2 texelSize = float2(1.0f / 2048.0f, 1.0f / 2048.0f);

    [unroll]
    for (int x = -1; x <= 1; ++x) {
        [unroll]
        for (int y = -1; y <= 1; ++y) {
            float pcfDepth = g_ShadowMap.Sample(g_ShadowSampler, shadowUV + float2(x, y) * texelSize).r;
            shadow += (currentDepth <= pcfDepth) ? 1.0f : 0.0f;
        }
    }
    return shadow / 9.0f;
}

float4 PSMain(PS_INPUT input) : SV_TARGET {
    float3 N = normalize(input.Normal);
    float3 V = normalize(g_CameraPos - input.WorldPos);
    float3 L = normalize(g_SunDir);
    float3 H = normalize(V + L);

    float3 albedo = g_Albedo.rgb;
    float metallic = g_Metallic;
    float roughness = max(g_Roughness, 0.04f);

    float3 F0 = float3(0.04f, 0.04f, 0.04f);
    F0 = lerp(F0, albedo, metallic);

    float3 radiance = g_SunColor * g_SunIntensity;

    float NDF = DistributionGGX(N, H, roughness);
    float G = GeometrySmith(N, V, L, roughness);
    float3 F = FresnelSchlick(max(dot(H, V), 0.0f), F0);

    float3 numerator = NDF * G * F;
    float denominator = 4.0f * max(dot(N, V), 0.0f) * max(dot(N, L), 0.0f) + 0.0001f;
    float3 specular = numerator / denominator;

    float3 kS = F;
    float3 kD = float3(1.0f, 1.0f, 1.0f) - kS;
    kD *= 1.0f - metallic;

    float NdotL = max(dot(N, L), 0.0f);
    float shadow = CalculateShadow(input.LightSpacePos, N, L);

    float3 Lo = (kD * albedo / PI + specular) * radiance * NdotL * shadow;
    float3 ambient = g_AmbientColor * albedo;
    float3 color = ambient + Lo + (albedo * g_Emissive);

    // Unreal Engine 5 Volumetric Exponential Height Fog
    if (g_FogDensity > 0.001f) {
        float dist = length(g_CameraPos - input.WorldPos);
        float heightFactor = exp(-max(input.WorldPos.y, 0.0f) * 0.10f);
        float fogFactor = 1.0f - exp(-dist * 0.016f * g_FogDensity * heightFactor);
        fogFactor = saturate(fogFactor * 0.85f);
        color = lerp(color, g_FogColor, fogFactor);
    }

    // Keep the D3D12 path on the same neutral exposure as the material values.
    color = ACESFilm(color);
    color = pow(color, float3(1.0f / 2.2f, 1.0f / 2.2f, 1.0f / 2.2f));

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
        psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_BACK;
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

    std::cout << "[D3D12] Native 3D Primitive Meshes (Cube: " << m_CubeMesh.VertexCount
              << " verts, Floor: " << m_FloorMesh.VertexCount
              << " verts, Cylinder: " << m_CylinderMesh.VertexCount << " verts) created in GPU memory." << std::endl;
    return (m_CubeMesh.VertexCount > 0 && m_FloorMesh.VertexCount > 0 && m_CylinderMesh.VertexCount > 0);
}

D3D12MeshBuffer D3D12Device::GetOrCreateCustomMesh(const std::string& modelPath) {
    if (modelPath.empty()) return m_CubeMesh;

    auto it = m_CustomMeshCache.find(modelPath);
    if (it != m_CustomMeshCache.end()) {
        return it->second;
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
    m_CustomMeshCache[modelPath] = mesh;

    std::cout << "[D3D12 SUCCESS] Cached Custom 3D Model: " << modelPath << " (" << vertices.size() / 3 << " Tris, "
              << vertices.size() << " Vertices) in GPU Memory." << std::endl;
    return mesh;
}

void D3D12Device::RenderScene(const void* scenePtr, const void* cameraPtr, float deltaTime) {
    if (!m_Initialized || !m_CommandList) return;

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

    float fov = ToRadians(65.0f);
    float aspect = (m_Height > 0) ? (static_cast<float>(m_Width) / static_cast<float>(m_Height)) : (16.0f / 9.0f);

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
    memcpy(objMappedBase + (floorObjIdx * sizeof(D3D12ObjectConstants)), &floorObj, sizeof(D3D12ObjectConstants));

    // 5. Setup Scene Entities Object Constants (Slots 1..N)
    std::vector<std::pair<uint32_t, const EntityRecord*>> entitiesToRender;
    uint32_t nextObjIdx = 1;

    if (scenePtr) {
        const auto* scene = static_cast<const Scene*>(scenePtr);
        for (const auto& entity : scene->GetEntities()) {
            if (!entity.Tag.Active || !entity.HasMesh) continue;
            if (nextObjIdx >= MAX_D3D12_OBJECTS) break;

            D3D12ObjectConstants obj = {};
            obj.World = entity.Transform.GetTransform();
            obj.Metallic = entity.Mesh.Metallic;
            obj.Roughness = entity.Mesh.Roughness;
            obj.Emissive = entity.Mesh.Emissive;

            switch (entity.Mesh.MaterialType) {
                case PBRMaterialType::FloorCobblestone:
                    obj.Albedo = Vec4(0.38f, 0.34f, 0.29f, 1.0f);
                    if (obj.Roughness == 0.5f) obj.Roughness = 0.85f;
                    obj.Metallic = 0.04f;
                    break;
                case PBRMaterialType::RelicCyberGold:
                    obj.Albedo = Vec4(1.0f, 0.84f, 0.32f, 1.0f);
                    obj.Metallic = 0.92f;
                    obj.Roughness = 0.20f;
                    obj.Emissive = 0.55f;
                    break;
                case PBRMaterialType::PillarMarble:
                    obj.Albedo = Vec4(0.50f, 0.44f, 0.36f, 1.0f);
                    if (obj.Roughness == 0.5f) obj.Roughness = 0.72f;
                    obj.Metallic = 0.02f;
                    break;
                case PBRMaterialType::TeakWood:
                    obj.Albedo = Vec4(0.48f, 0.30f, 0.18f, 1.0f);
                    if (obj.Roughness == 0.5f) obj.Roughness = 0.65f;
                    obj.Metallic = 0.0f;
                    break;
                default:
                    obj.Albedo = Vec4(0.72f, 0.74f, 0.78f, 1.0f);
                    if (obj.Roughness == 0.5f) obj.Roughness = 0.45f;
                    obj.Metallic = 0.1f;
                    break;
            }

            // Custom Crystalline glow for crystal obelisks
            if (entity.Mesh.ModelPath.find("crystal") != std::string::npos) {
                obj.Albedo = Vec4(0.25f, 0.80f, 1.0f, 1.0f);
                obj.Emissive = 1.25f + 0.35f * std::sin(s_TimeAccumulator * 2.5f);
                obj.Roughness = 0.12f;
                obj.Metallic = 0.08f;
            }

            memcpy(objMappedBase + (nextObjIdx * sizeof(D3D12ObjectConstants)), &obj, sizeof(D3D12ObjectConstants));
            entitiesToRender.emplace_back(nextObjIdx, &entity);
            nextObjIdx++;
        }
    }

    // =========================================================================
    // HERO CHARACTER & ARCANE GREATSWORD (3rd-Person Dynamic Locomotion & Combat)
    // =========================================================================
    uint32_t heroObjIdx = 0xFFFFFFFF;
    uint32_t swordObjIdx = 0xFFFFFFFF;

    if (camera && camera->IsThirdPerson() && !camera->IsFlyMode()) {
        Vec3 playerPos = camera->GetPlayerPosition();
        Vec3 playerFront = camera->GetFront();
        Vec3 flatFront = Vec3(playerFront.x, 0.0f, playerFront.z).Normalized();
        if (flatFront.Length() < 0.001f) flatFront = Vec3(0.0f, 0.0f, -1.0f);
        Vec3 flatRight = Vec3::Cross(flatFront, Vec3(0.0f, 1.0f, 0.0f)).Normalized();

        float lookYawDeg = std::atan2(-flatFront.x, -flatFront.z) * (180.0f / 3.14159265f);

        // Update Hero Animation Timers
        if (m_HeroAttackTimer > 0.0f) {
            m_HeroAttackTimer = std::max(0.0f, m_HeroAttackTimer - deltaTime);
        }
        if (m_ComboResetTimer > 0.0f) {
            m_ComboResetTimer = std::max(0.0f, m_ComboResetTimer - deltaTime);
            if (m_ComboResetTimer <= 0.0f && m_HeroAttackTimer <= 0.0f) {
                m_HeroComboStep = 0;
            }
        }

        bool isMoving = camera->IsMoving();
        bool isSprinting = camera->IsSprinting();
        if (isMoving) {
            m_HeroStrideTimer += deltaTime * (isSprinting ? 13.5f : 8.5f);
        } else {
            m_HeroStrideTimer = 0.0f;
        }

        // --- 1. Hero Mannequin Body Matrix ---
        float bobY = 0.0f;
        float pitchLean = 0.0f;
        float bodyTwistYaw = 0.0f;

        if (m_HeroAttackTimer > 0.0f) {
            float attackProgress = 1.0f - (m_HeroAttackTimer / m_HeroAttackDuration);
            if (m_HeroComboStep == 1) {
                bodyTwistYaw = -25.0f + 50.0f * attackProgress;
                pitchLean = 6.0f;
            } else if (m_HeroComboStep == 2) {
                bodyTwistYaw = 25.0f - 50.0f * attackProgress;
                pitchLean = 6.0f;
            } else {
                bodyTwistYaw = 0.0f;
                pitchLean = 18.0f * std::sin(attackProgress * 3.14159f);
                bobY = 0.15f * std::sin(attackProgress * 3.14159f);
            }
        } else if (isMoving) {
            bobY = std::abs(std::sin(m_HeroStrideTimer)) * (isSprinting ? 0.055f : 0.030f);
            pitchLean = isSprinting ? 12.0f : 5.0f;
        } else {
            bobY = std::sin(s_TimeAccumulator * 2.2f) * 0.015f;
        }

        Vec3 heroPos = playerPos + Vec3(0.0f, bobY, 0.0f);
        TransformComponent heroTransform(heroPos, Vec3(pitchLean, lookYawDeg + bodyTwistYaw, 0.0f), Vec3(1.0f, 1.0f, 1.0f));

        D3D12ObjectConstants heroObj;
        heroObj.World = heroTransform.GetTransform();
        heroObj.Albedo = Vec4(0.34f, 0.47f, 0.55f, 1.0f);
        heroObj.Roughness = 0.58f;
        heroObj.Metallic = 0.38f;
        heroObj.Emissive = (m_HeroAttackTimer > 0.0f) ? 0.45f : 0.015f;

        heroObjIdx = nextObjIdx++;
        memcpy(objMappedBase + (heroObjIdx * sizeof(D3D12ObjectConstants)), &heroObj, sizeof(D3D12ObjectConstants));

        // --- 2. Arcane Greatsword Matrix ---
        Vec3 swordPos;
        float swordYaw = 0.0f;
        float swordPitch = 0.0f;
        float swordRoll = 0.0f;
        Vec3 swordScale = {0.85f, 0.85f, 0.85f};
        float swordEmissive = 1.5f;

        if (m_HeroAttackTimer > 0.0f) {
            float t = 1.0f - (m_HeroAttackTimer / m_HeroAttackDuration);
            swordEmissive = 3.6f;

            if (m_HeroComboStep == 1) {
                // Combo 1: Wide Right-to-Left Horizontal Cleave
                float swingAngle = 65.0f - 130.0f * t;
                swordPos = heroPos + flatFront * (0.85f + 0.3f * std::sin(t * 3.14159f)) +
                           flatRight * (std::cos((swingAngle + 90.0f) * 0.01745f) * 0.9f) +
                           Vec3(0.0f, 0.95f, 0.0f);
                swordYaw = lookYawDeg + swingAngle;
                swordPitch = -15.0f;
                swordRoll = 85.0f;
            } else if (m_HeroComboStep == 2) {
                // Combo 2: Left-to-Right Rising Diagonal Slash
                float swingAngle = -70.0f + 140.0f * t;
                swordPos = heroPos + flatFront * (0.80f + 0.25f * std::sin(t * 3.14159f)) +
                           flatRight * (std::cos((swingAngle + 90.0f) * 0.01745f) * 0.85f) +
                           Vec3(0.0f, 0.65f + 0.85f * t, 0.0f);
                swordYaw = lookYawDeg + swingAngle;
                swordPitch = 35.0f;
                swordRoll = -45.0f;
            } else {
                // Combo 3: 2-Handed Jumping Overhead Heavy Cleave
                float chopProgress = std::sin(t * 1.57079f);
                swordPos = heroPos + flatFront * (0.65f + 0.55f * t) +
                           Vec3(0.0f, 1.85f - 1.25f * chopProgress, 0.0f);
                swordYaw = lookYawDeg;
                swordPitch = 75.0f - 110.0f * chopProgress;
                swordRoll = 0.0f;
                swordScale = {1.05f, 1.05f, 1.05f};
                swordEmissive = 4.8f;
            }
        } else {
            // Holstered on the Hero's Back
            Vec3 backOffset = flatRight * 0.22f - flatFront * 0.16f + Vec3(0.0f, 1.20f + bobY, 0.0f);
            swordPos = playerPos + backOffset;
            swordYaw = lookYawDeg + 25.0f;
            swordPitch = -38.0f;
            swordRoll = 15.0f;
            swordEmissive = 1.2f + 0.35f * std::sin(s_TimeAccumulator * 3.0f);
        }

        TransformComponent swordTransform(swordPos, Vec3(swordPitch, swordYaw, swordRoll), swordScale);
        D3D12ObjectConstants swordObj;
        swordObj.World = swordTransform.GetTransform();
        swordObj.Albedo = Vec4(0.92f, 0.95f, 1.0f, 1.0f);
        swordObj.Roughness = 0.12f;
        swordObj.Metallic = 0.95f;
        swordObj.Emissive = swordEmissive;
        swordObj.Albedo = Vec4(0.92f, 0.95f, 1.0f, 1.0f);
        swordObj.Roughness = 0.12f;
        swordObj.Metallic = 0.95f;
        swordObj.Emissive = swordEmissive;

        swordObjIdx = nextObjIdx++;
        memcpy(objMappedBase + (swordObjIdx * sizeof(D3D12ObjectConstants)), &swordObj, sizeof(D3D12ObjectConstants));
    }

    // -------------------------------------------------------------------------
    // 5. Weapon Slash Ribbon Trail Dynamic Geometry (DirectX 12)
    // -------------------------------------------------------------------------
    for (auto it = m_RibbonTrail.begin(); it != m_RibbonTrail.end(); ) {
        it->Alpha -= deltaTime * 4.2f;
        if (it->Alpha <= 0.0f) {
            it = m_RibbonTrail.erase(it);
        } else {
            ++it;
        }
    }

    if (m_HeroAttackTimer > 0.0f && camera) {
        Vec3 playerBase = camera->GetPlayerPosition();
        Vec3 heroPos = playerBase + Vec3(0.0f, -0.05f, 0.0f);
        Vec3 camFront = camera->GetFront();
        Vec3 flatFront = Vec3(camFront.x, 0.0f, camFront.z).Normalized();
        if (flatFront.Length() < 0.001f) flatFront = Vec3(0.0f, 0.0f, -1.0f);
        Vec3 flatRight = Vec3::Cross(flatFront, Vec3(0.0f, 1.0f, 0.0f)).Normalized();
        float lookYawDeg = ToDegrees(std::atan2(flatFront.x, flatFront.z));

        float t = 1.0f - (m_HeroAttackTimer / m_HeroAttackDuration);
        Vec3 curSwordPos = heroPos;
        float curSwordYaw = lookYawDeg;
        float curSwordPitch = 0.0f;

        if (m_HeroComboStep == 1) {
            float swingAngle = 65.0f - 130.0f * t;
            curSwordPos = heroPos + flatFront * (0.85f + 0.3f * std::sin(t * 3.14159f)) +
                          flatRight * (std::cos((swingAngle + 90.0f) * 0.01745f) * 0.9f) +
                          Vec3(0.0f, 0.95f, 0.0f);
            curSwordYaw = lookYawDeg + swingAngle;
            curSwordPitch = -15.0f;
        } else if (m_HeroComboStep == 2) {
            float swingAngle = -70.0f + 140.0f * t;
            curSwordPos = heroPos + flatFront * (0.80f + 0.25f * std::sin(t * 3.14159f)) +
                          flatRight * (std::cos((swingAngle + 90.0f) * 0.01745f) * 0.85f) +
                          Vec3(0.0f, 0.65f + 0.85f * t, 0.0f);
            curSwordYaw = lookYawDeg + swingAngle;
            curSwordPitch = 35.0f;
        } else {
            float chopProgress = std::sin(t * 1.57079f);
            curSwordPos = heroPos + flatFront * (0.65f + 0.55f * t) +
                          Vec3(0.0f, 1.85f - 1.25f * chopProgress, 0.0f);
            curSwordYaw = lookYawDeg;
            curSwordPitch = 75.0f - 110.0f * chopProgress;
        }

        float sYawRad = ToRadians(curSwordYaw);
        float sPitchRad = ToRadians(curSwordPitch);
        Vec3 swordDir = Vec3(
            -std::sin(sYawRad) * std::cos(sPitchRad),
            std::sin(sPitchRad),
            -std::cos(sYawRad) * std::cos(sPitchRad)
        ).Normalized();

        Vec3 tipPos = curSwordPos + swordDir * 1.45f;
        Vec3 hiltPos = curSwordPos;

        D3D12RibbonPoint pt;
        pt.Tip = tipPos;
        pt.Hilt = hiltPos;
        pt.Alpha = 1.0f;
        pt.Color = (m_HeroComboStep == 3) ? Vec4(1.0f, 0.85f, 0.25f, 1.0f) : Vec4(0.2f, 0.90f, 1.0f, 1.0f);
        m_RibbonTrail.push_back(pt);
        if (m_RibbonTrail.size() > MAX_RIBBON_POINTS) {
            m_RibbonTrail.erase(m_RibbonTrail.begin());
        }
    }

    uint32_t ribbonVertCount = 0;
    uint32_t ribbonObjIdx = 0xFFFFFFFF;
    if (m_RibbonTrail.size() >= 2 && m_RibbonVertexBufferMapped[m_FrameIndex]) {
        std::vector<Vertex3D> ribbonVerts;
        ribbonVerts.reserve(m_RibbonTrail.size() * 12);

        for (size_t i = 0; i + 1 < m_RibbonTrail.size(); ++i) {
            const auto& p0 = m_RibbonTrail[i];
            const auto& p1 = m_RibbonTrail[i + 1];

            float u0 = static_cast<float>(i) / static_cast<float>(m_RibbonTrail.size());
            float u1 = static_cast<float>(i + 1) / static_cast<float>(m_RibbonTrail.size());

            Vec3 n = Vec3(0, 1, 0);

            // Front-facing quad
            ribbonVerts.push_back({ p0.Tip.x, p0.Tip.y, p0.Tip.z, n.x, n.y, n.z, u0, 1.0f });
            ribbonVerts.push_back({ p0.Hilt.x, p0.Hilt.y, p0.Hilt.z, n.x, n.y, n.z, u0, 0.0f });
            ribbonVerts.push_back({ p1.Hilt.x, p1.Hilt.y, p1.Hilt.z, n.x, n.y, n.z, u1, 0.0f });

            ribbonVerts.push_back({ p0.Tip.x, p0.Tip.y, p0.Tip.z, n.x, n.y, n.z, u0, 1.0f });
            ribbonVerts.push_back({ p1.Hilt.x, p1.Hilt.y, p1.Hilt.z, n.x, n.y, n.z, u1, 0.0f });
            ribbonVerts.push_back({ p1.Tip.x, p1.Tip.y, p1.Tip.z, n.x, n.y, n.z, u1, 1.0f });

            // Back-facing quad (double-sided visibility)
            ribbonVerts.push_back({ p0.Tip.x, p0.Tip.y, p0.Tip.z, -n.x, -n.y, -n.z, u0, 1.0f });
            ribbonVerts.push_back({ p1.Hilt.x, p1.Hilt.y, p1.Hilt.z, -n.x, -n.y, -n.z, u1, 0.0f });
            ribbonVerts.push_back({ p0.Hilt.x, p0.Hilt.y, p0.Hilt.z, -n.x, -n.y, -n.z, u0, 0.0f });

            ribbonVerts.push_back({ p0.Tip.x, p0.Tip.y, p0.Tip.z, -n.x, -n.y, -n.z, u0, 1.0f });
            ribbonVerts.push_back({ p1.Tip.x, p1.Tip.y, p1.Tip.z, -n.x, -n.y, -n.z, u1, 1.0f });
            ribbonVerts.push_back({ p1.Hilt.x, p1.Hilt.y, p1.Hilt.z, -n.x, -n.y, -n.z, u1, 0.0f });

            if (ribbonVerts.size() + 12 >= MAX_RIBBON_VERTS) break;
        }

        ribbonVertCount = static_cast<uint32_t>(ribbonVerts.size());
        if (ribbonVertCount > 0) {
            memcpy(m_RibbonVertexBufferMapped[m_FrameIndex], ribbonVerts.data(), ribbonVertCount * sizeof(Vertex3D));

            if (nextObjIdx < MAX_D3D12_OBJECTS) {
                D3D12ObjectConstants ribbonObj = {};
                ribbonObj.World = Mat4::Identity();
                ribbonObj.Albedo = (m_HeroComboStep == 3) ? Vec4(1.0f, 0.88f, 0.35f, 1.0f) : Vec4(0.25f, 0.92f, 1.0f, 1.0f);
                ribbonObj.Emissive = 8.5f; // Radiant glowing arcane ribbon
                ribbonObj.Roughness = 0.05f;
                ribbonObj.Metallic = 0.0f;

                ribbonObjIdx = nextObjIdx++;
                memcpy(objMappedBase + (ribbonObjIdx * sizeof(D3D12ObjectConstants)), &ribbonObj, sizeof(D3D12ObjectConstants));
            }
        }
    }

    // -------------------------------------------------------------------------
    // 6. GPU Hit Sparks Physics Update & Constants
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

        for (const auto& item : entitiesToRender) {
            uint32_t objIdx = item.first;
            const auto* entity = item.second;
            if (!entity->Mesh.CastsShadow) continue;

            m_CommandList->SetGraphicsRootConstantBufferView(1, m_ObjectConstantBuffer[m_FrameIndex]->GetGPUVirtualAddress() + (objIdx * sizeof(D3D12ObjectConstants)));

            if (entity->Mesh.Shape == MeshShape::CustomModel && !entity->Mesh.ModelPath.empty()) {
                D3D12MeshBuffer mesh = GetOrCreateCustomMesh(entity->Mesh.ModelPath);
                if (mesh.VertexCount > 0) {
                    m_CommandList->IASetVertexBuffers(0, 1, &mesh.VertexBufferView);
                    m_CommandList->DrawInstanced(mesh.VertexCount, 1, 0, 0);
                }
            } else if (entity->Mesh.Shape == MeshShape::Cylinder && m_CylinderMesh.VertexCount > 0) {
                m_CommandList->IASetVertexBuffers(0, 1, &m_CylinderMesh.VertexBufferView);
                m_CommandList->DrawInstanced(m_CylinderMesh.VertexCount, 1, 0, 0);
            } else {
                m_CommandList->IASetVertexBuffers(0, 1, &m_CubeMesh.VertexBufferView);
                m_CommandList->DrawInstanced(m_CubeMesh.VertexCount, 1, 0, 0);
            }
        }

        // Draw Hero Character & Arcane Greatsword in Shadow Depth Pass
        if (heroObjIdx != 0xFFFFFFFF) {
            D3D12MeshBuffer heroMesh = GetOrCreateCustomMesh("assets/models/mannequin.obj");
            if (heroMesh.VertexCount > 0) {
                m_CommandList->SetGraphicsRootConstantBufferView(1, m_ObjectConstantBuffer[m_FrameIndex]->GetGPUVirtualAddress() + (heroObjIdx * sizeof(D3D12ObjectConstants)));
                m_CommandList->IASetVertexBuffers(0, 1, &heroMesh.VertexBufferView);
                m_CommandList->DrawInstanced(heroMesh.VertexCount, 1, 0, 0);
            }
        }
        if (swordObjIdx != 0xFFFFFFFF) {
            D3D12MeshBuffer swordMesh = GetOrCreateCustomMesh("assets/models/arcane_blade.obj");
            if (swordMesh.VertexCount > 0) {
                m_CommandList->SetGraphicsRootConstantBufferView(1, m_ObjectConstantBuffer[m_FrameIndex]->GetGPUVirtualAddress() + (swordObjIdx * sizeof(D3D12ObjectConstants)));
                m_CommandList->IASetVertexBuffers(0, 1, &swordMesh.VertexBufferView);
                m_CommandList->DrawInstanced(swordMesh.VertexCount, 1, 0, 0);
            }
        }

        // Transition Shadow Map back to PIXEL_SHADER_RESOURCE
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_DEPTH_WRITE;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        m_CommandList->ResourceBarrier(1, &barrier);
    }

    // =========================================================================
    // PASS 2: Main SwapChain BackBuffer Pass (Skybox + PBR Geometry + Shadows)
    // =========================================================================
    D3D12_VIEWPORT vp = { 0.0f, 0.0f, static_cast<float>(m_Width), static_cast<float>(m_Height), 0.0f, 1.0f };
    D3D12_RECT scissor = { 0, 0, static_cast<LONG>(m_Width), static_cast<LONG>(m_Height) };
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

        // Draw Courtyard Ground Floor
        if (m_FloorMesh.VertexCount > 0) {
            m_CommandList->SetGraphicsRootConstantBufferView(1, m_ObjectConstantBuffer[m_FrameIndex]->GetGPUVirtualAddress() + (floorObjIdx * sizeof(D3D12ObjectConstants)));
            m_CommandList->IASetVertexBuffers(0, 1, &m_FloorMesh.VertexBufferView);
            m_CommandList->DrawInstanced(m_FloorMesh.VertexCount, 1, 0, 0);
        }

        // Draw Scene Entities
        for (const auto& item : entitiesToRender) {
            uint32_t objIdx = item.first;
            const auto* entity = item.second;

            m_CommandList->SetGraphicsRootConstantBufferView(1, m_ObjectConstantBuffer[m_FrameIndex]->GetGPUVirtualAddress() + (objIdx * sizeof(D3D12ObjectConstants)));

            if (entity->Mesh.Shape == MeshShape::CustomModel && !entity->Mesh.ModelPath.empty()) {
                D3D12MeshBuffer mesh = GetOrCreateCustomMesh(entity->Mesh.ModelPath);
                if (mesh.VertexCount > 0) {
                    m_CommandList->IASetVertexBuffers(0, 1, &mesh.VertexBufferView);
                    m_CommandList->DrawInstanced(mesh.VertexCount, 1, 0, 0);
                }
            } else if (entity->Mesh.Shape == MeshShape::Cylinder && m_CylinderMesh.VertexCount > 0) {
                m_CommandList->IASetVertexBuffers(0, 1, &m_CylinderMesh.VertexBufferView);
                m_CommandList->DrawInstanced(m_CylinderMesh.VertexCount, 1, 0, 0);
            } else {
                m_CommandList->IASetVertexBuffers(0, 1, &m_CubeMesh.VertexBufferView);
                m_CommandList->DrawInstanced(m_CubeMesh.VertexCount, 1, 0, 0);
            }
        }

        // Draw Hero Character & Arcane Greatsword in Main PBR Graphics Pass
        if (heroObjIdx != 0xFFFFFFFF) {
            D3D12MeshBuffer heroMesh = GetOrCreateCustomMesh("assets/models/mannequin.obj");
            if (heroMesh.VertexCount > 0) {
                m_CommandList->SetGraphicsRootConstantBufferView(1, m_ObjectConstantBuffer[m_FrameIndex]->GetGPUVirtualAddress() + (heroObjIdx * sizeof(D3D12ObjectConstants)));
                m_CommandList->IASetVertexBuffers(0, 1, &heroMesh.VertexBufferView);
                m_CommandList->DrawInstanced(heroMesh.VertexCount, 1, 0, 0);
            }
        }
        if (swordObjIdx != 0xFFFFFFFF) {
            D3D12MeshBuffer swordMesh = GetOrCreateCustomMesh("assets/models/arcane_blade.obj");
            if (swordMesh.VertexCount > 0) {
                m_CommandList->SetGraphicsRootConstantBufferView(1, m_ObjectConstantBuffer[m_FrameIndex]->GetGPUVirtualAddress() + (swordObjIdx * sizeof(D3D12ObjectConstants)));
                m_CommandList->IASetVertexBuffers(0, 1, &swordMesh.VertexBufferView);
                m_CommandList->DrawInstanced(swordMesh.VertexCount, 1, 0, 0);
            }
        }

        // Draw Dynamic Weapon Slash Ribbon Trail
        if (ribbonObjIdx != 0xFFFFFFFF && ribbonVertCount > 0) {
            m_CommandList->SetGraphicsRootConstantBufferView(1, m_ObjectConstantBuffer[m_FrameIndex]->GetGPUVirtualAddress() + (ribbonObjIdx * sizeof(D3D12ObjectConstants)));
            D3D12_VERTEX_BUFFER_VIEW rView = {};
            rView.BufferLocation = m_RibbonVertexBuffer[m_FrameIndex]->GetGPUVirtualAddress();
            rView.SizeInBytes = ribbonVertCount * sizeof(Vertex3D);
            rView.StrideInBytes = sizeof(Vertex3D);
            m_CommandList->IASetVertexBuffers(0, 1, &rView);
            m_CommandList->DrawInstanced(ribbonVertCount, 1, 0, 0);
        }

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

void D3D12Device::TriggerHeroAttack() {
    if (m_HeroAttackTimer > 0.08f) return;

    if (m_ComboResetTimer > 0.0f && m_HeroComboStep < 3) {
        m_HeroComboStep++;
    } else {
        m_HeroComboStep = 1;
    }

    m_HeroAttackDuration = (m_HeroComboStep == 3) ? 0.48f : 0.35f;
    m_HeroAttackTimer = m_HeroAttackDuration;
    m_ComboResetTimer = 0.90f;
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
