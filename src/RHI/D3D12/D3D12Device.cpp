#include "D3D12Device.h"
#include "../../Scene/Scene.h"
#include "../../Renderer/Camera.h"
#include <backends/imgui_impl_dx12.h>
#include <iostream>
#include <vector>
#include <cmath>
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
        m_RenderTargets[i].Reset();
        m_CommandAllocators[i].Reset();
    }

    m_CubeMesh.VertexBuffer.Reset();
    m_CubeMesh.IndexBuffer.Reset();
    m_FloorMesh.VertexBuffer.Reset();
    m_FloorMesh.IndexBuffer.Reset();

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

    // 2. Depth Stencil View (DSV)
    D3D12_DESCRIPTOR_HEAP_DESC dsvHeapDesc = {};
    dsvHeapDesc.NumDescriptors = 1;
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
    // 1. Root Parameters: b0 SceneConstants (Root CBV), b1 ObjectConstants (Root CBV)
    D3D12_ROOT_PARAMETER rootParams[2] = {};
    rootParams[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    rootParams[0].Descriptor.ShaderRegister = 0;
    rootParams[0].Descriptor.RegisterSpace = 0;
    rootParams[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    rootParams[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
    rootParams[1].Descriptor.ShaderRegister = 1;
    rootParams[1].Descriptor.RegisterSpace = 0;
    rootParams[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

    D3D12_ROOT_SIGNATURE_DESC rootSigDesc = {};
    rootSigDesc.NumParameters = 2;
    rootSigDesc.pParameters = rootParams;
    rootSigDesc.NumStaticSamplers = 0;
    rootSigDesc.pStaticSamplers = nullptr;
    rootSigDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

    Microsoft::WRL::ComPtr<ID3DBlob> serializedRootSig;
    Microsoft::WRL::ComPtr<ID3DBlob> errorBlob;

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

    HRESULT hr = E_FAIL;
    if (s_SerializeRootSigFn) {
        hr = s_SerializeRootSigFn(&rootSigDesc, D3D_ROOT_SIGNATURE_VERSION_1, &serializedRootSig, &errorBlob);
    } else {
        hr = D3D12SerializeRootSignature(&rootSigDesc, D3D_ROOT_SIGNATURE_VERSION_1, &serializedRootSig, &errorBlob);
    }

    if (FAILED(hr)) {
        if (errorBlob) {
            std::cerr << "[D3D12 ERROR] Root Signature Serialization failed: " << (char*)errorBlob->GetBufferPointer() << std::endl;
        }
        return false;
    }

    hr = m_Device->CreateRootSignature(0, serializedRootSig->GetBufferPointer(), serializedRootSig->GetBufferSize(), IID_PPV_ARGS(&m_RootSignature));
    if (FAILED(hr)) {
        std::cerr << "[D3D12 ERROR] Failed to create Root Signature! HRESULT: " << hr << std::endl;
        return false;
    }

    // 2. Compile Embedded HLSL Shaders
    static const char* s_PbrShaderHLSL = R"hlsl(
cbuffer SceneConstants : register(b0) {
    float4x4 g_ViewProj;
    float3 g_CameraPos;
    float g_Time;
    float3 g_SunDir;
    float g_SunIntensity;
    float3 g_SunColor;
    float g_Pad0;
    float3 g_AmbientColor;
    float g_Pad1;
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

struct PS_INPUT {
    float4 PositionH : SV_POSITION;
    float3 WorldPos  : POSITION;
    float3 Normal    : NORMAL;
    float2 TexCoord  : TEXCOORD;
};

PS_INPUT VSMain(VS_INPUT input) {
    PS_INPUT output;
    float4 worldPos = mul(g_World, float4(input.Position, 1.0f));
    output.WorldPos = worldPos.xyz;
    output.PositionH = mul(g_ViewProj, worldPos);
    output.Normal = normalize(mul((float3x3)g_World, input.Normal));
    output.TexCoord = input.TexCoord;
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
    float3 Lo = (kD * albedo / PI + specular) * radiance * NdotL;

    float3 ambient = g_AmbientColor * albedo;
    float3 color = ambient + Lo + (albedo * g_Emissive);

    color = ACESFilm(color);
    color = pow(color, float3(1.0f / 2.2f, 1.0f / 2.2f, 1.0f / 2.2f));

    return float4(color, g_Albedo.a);
}
)hlsl";

    UINT compileFlags = D3DCOMPILE_OPTIMIZATION_LEVEL3;
    Microsoft::WRL::ComPtr<ID3DBlob> vsBlob;
    Microsoft::WRL::ComPtr<ID3DBlob> psBlob;
    Microsoft::WRL::ComPtr<ID3DBlob> shaderErrors;

    hr = D3DCompile(
        s_PbrShaderHLSL,
        strlen(s_PbrShaderHLSL),
        "PbrShader.hlsl",
        nullptr,
        nullptr,
        "VSMain",
        "vs_5_0",
        compileFlags,
        0,
        &vsBlob,
        &shaderErrors
    );

    if (FAILED(hr)) {
        if (shaderErrors) {
            std::cerr << "[D3D12 ERROR] HLSL Vertex Shader Compilation Failed:\n"
                      << (char*)shaderErrors->GetBufferPointer() << std::endl;
        }
        return false;
    }

    hr = D3DCompile(
        s_PbrShaderHLSL,
        strlen(s_PbrShaderHLSL),
        "PbrShader.hlsl",
        nullptr,
        nullptr,
        "PSMain",
        "ps_5_0",
        compileFlags,
        0,
        &psBlob,
        &shaderErrors
    );

    if (FAILED(hr)) {
        if (shaderErrors) {
            std::cerr << "[D3D12 ERROR] HLSL Pixel Shader Compilation Failed:\n"
                      << (char*)shaderErrors->GetBufferPointer() << std::endl;
        }
        return false;
    }

    // 3. Define Input Layout & Pipeline State Object (PSO)
    D3D12_INPUT_ELEMENT_DESC inputElementDescs[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
    };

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

    // Blend State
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

    // Depth Stencil State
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

    std::cout << "[D3D12 SUCCESS] Native PBR Graphics Pipeline State compiled and active!" << std::endl;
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
    struct Vertex3D {
        float px, py, pz;
        float nx, ny, nz;
        float u, v;
    };

    static_assert(sizeof(Vertex3D) == 32, "Vertex3D stride must be 32 bytes");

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

void D3D12Device::RenderScene(const void* scenePtr, const void* cameraPtr, float deltaTime) {
    if (!m_Initialized || !m_CommandList || !m_PbrPSO || !m_RootSignature) return;

    m_CommandList->SetGraphicsRootSignature(m_RootSignature.Get());
    m_CommandList->SetPipelineState(m_PbrPSO.Get());
    m_CommandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    // Compute View and Projection Matrices
    Mat4 view = Mat4::Identity();
    Vec3 camPos = {0.0f, 2.7f, 9.0f};

    if (cameraPtr) {
        const auto* camera = static_cast<const Camera3D*>(cameraPtr);
        view = camera->GetViewMatrix();
        camPos = camera->GetPosition();
    }

    float fov = ToRadians(65.0f);
    float aspect = (m_Height > 0) ? (static_cast<float>(m_Width) / static_cast<float>(m_Height)) : (16.0f / 9.0f);

    // Direct3D 12 Native Perspective Projection (Z in [0, 1])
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

    // Update Scene Constants (b0)
    static float s_TimeAccumulator = 0.0f;
    s_TimeAccumulator += deltaTime;

    D3D12SceneConstants sceneConsts = {};
    sceneConsts.ViewProj = viewProj;
    sceneConsts.CameraPos = camPos;
    sceneConsts.Time = s_TimeAccumulator;
    sceneConsts.SunDir = Vec3(0.45f, 0.85f, 0.35f).Normalized();
    sceneConsts.SunIntensity = 3.6f;
    sceneConsts.SunColor = {1.0f, 0.96f, 0.88f};
    sceneConsts.AmbientColor = {0.14f, 0.16f, 0.22f};

    if (m_SceneConstantBufferMapped[m_FrameIndex]) {
        memcpy(m_SceneConstantBufferMapped[m_FrameIndex], &sceneConsts, sizeof(D3D12SceneConstants));
    }
    m_CommandList->SetGraphicsRootConstantBufferView(0, m_SceneConstantBuffer[m_FrameIndex]->GetGPUVirtualAddress());

    uint32_t objectIndex = 0;
    uint8_t* objMappedBase = static_cast<uint8_t*>(m_ObjectConstantBufferMapped[m_FrameIndex]);

    // 1. Draw Ground Floor Plane
    if (m_FloorMesh.VertexCount > 0 && objMappedBase) {
        D3D12ObjectConstants floorObj = {};
        floorObj.World = Mat4::Identity();
        floorObj.Albedo = Vec4(0.28f, 0.30f, 0.34f, 1.0f); // Sleek obsidian stone floor
        floorObj.Metallic = 0.05f;
        floorObj.Roughness = 0.70f;
        floorObj.Emissive = 0.0f;

        memcpy(objMappedBase + (objectIndex * sizeof(D3D12ObjectConstants)), &floorObj, sizeof(D3D12ObjectConstants));
        m_CommandList->SetGraphicsRootConstantBufferView(1, m_ObjectConstantBuffer[m_FrameIndex]->GetGPUVirtualAddress() + (objectIndex * sizeof(D3D12ObjectConstants)));
        objectIndex++;

        m_CommandList->IASetVertexBuffers(0, 1, &m_FloorMesh.VertexBufferView);
        m_CommandList->DrawInstanced(m_FloorMesh.VertexCount, 1, 0, 0);
    }

    // 2. Draw Scene Entities
    if (scenePtr && m_CubeMesh.VertexCount > 0 && objMappedBase) {
        const auto* scene = static_cast<const Scene*>(scenePtr);
        m_CommandList->IASetVertexBuffers(0, 1, &m_CubeMesh.VertexBufferView);

        for (const auto& entity : scene->GetEntities()) {
            if (!entity.Tag.Active) continue;
            if (objectIndex >= MAX_D3D12_OBJECTS) break;

            D3D12ObjectConstants obj = {};
            obj.World = entity.Transform.GetTransform();

            if (entity.HasMesh) {
                obj.Metallic = entity.Mesh.Metallic;
                obj.Roughness = entity.Mesh.Roughness;
                obj.Emissive = entity.Mesh.Emissive;

                switch (entity.Mesh.MaterialType) {
                    case PBRMaterialType::FloorCobblestone:
                        obj.Albedo = Vec4(0.48f, 0.46f, 0.44f, 1.0f);
                        break;
                    case PBRMaterialType::RelicCyberGold:
                        obj.Albedo = Vec4(1.0f, 0.82f, 0.30f, 1.0f);
                        obj.Emissive = 0.65f;
                        break;
                    case PBRMaterialType::PillarMarble:
                        obj.Albedo = Vec4(0.88f, 0.89f, 0.92f, 1.0f);
                        break;
                    case PBRMaterialType::TeakWood:
                        obj.Albedo = Vec4(0.45f, 0.28f, 0.16f, 1.0f);
                        break;
                    default:
                        obj.Albedo = Vec4(0.70f, 0.72f, 0.75f, 1.0f);
                        break;
                }
            } else {
                obj.Albedo = Vec4(0.60f, 0.62f, 0.65f, 1.0f);
                obj.Metallic = 0.1f;
                obj.Roughness = 0.5f;
            }

            memcpy(objMappedBase + (objectIndex * sizeof(D3D12ObjectConstants)), &obj, sizeof(D3D12ObjectConstants));
            m_CommandList->SetGraphicsRootConstantBufferView(1, m_ObjectConstantBuffer[m_FrameIndex]->GetGPUVirtualAddress() + (objectIndex * sizeof(D3D12ObjectConstants)));
            objectIndex++;

            if (entity.HasMesh && entity.Mesh.Shape == MeshShape::Cylinder && m_CylinderMesh.VertexCount > 0) {
                m_CommandList->IASetVertexBuffers(0, 1, &m_CylinderMesh.VertexBufferView);
                m_CommandList->DrawInstanced(m_CylinderMesh.VertexCount, 1, 0, 0);
            } else {
                m_CommandList->IASetVertexBuffers(0, 1, &m_CubeMesh.VertexBufferView);
                m_CommandList->DrawInstanced(m_CubeMesh.VertexCount, 1, 0, 0);
            }
        }
    }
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
