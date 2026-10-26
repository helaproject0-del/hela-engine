#include "D3D12Device.h"
#include <iostream>
#include <vector>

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
        m_RenderTargets[i].Reset();
        m_CommandAllocators[i].Reset();
    }

    if (m_FenceEvent) {
        CloseHandle(m_FenceEvent);
        m_FenceEvent = nullptr;
    }

    m_Fence.Reset();
    m_CommandList.Reset();
    m_RtvHeap.Reset();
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

    // Clear Render Target to Studio Dark Charcoal (#13161C)
    D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = m_RtvHeap->GetCPUDescriptorHandleForHeapStart();
    rtvHandle.ptr += m_FrameIndex * m_RtvDescriptorSize;
    m_CommandList->OMSetRenderTargets(1, &rtvHandle, FALSE, nullptr);

    const float clearColor[4] = { 0.075f, 0.086f, 0.110f, 1.0f };
    m_CommandList->ClearRenderTargetView(rtvHandle, clearColor, 0, nullptr);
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

    std::cout << "[D3D12] SwapChain resized to " << width << "x" << height << "." << std::endl;
}

} // namespace Hela::RHI::D3D12
