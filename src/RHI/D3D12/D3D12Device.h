#pragma once

#include "RHI/RHIDevice.h"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wrl/client.h>
#include <d3d12.h>
#include <dxgi1_6.h>

namespace Hela::RHI::D3D12 {

class D3D12Device final : public RHIDevice {
public:
    static constexpr uint32_t FRAME_COUNT = 2; // Modern Double-Buffering Swapchain

    D3D12Device();
    ~D3D12Device() override;

    bool Initialize(void* windowHandle, uint32_t width, uint32_t height) override;
    void Shutdown() override;

    void BeginFrame() override;
    void EndFrame() override;
    void Resize(uint32_t width, uint32_t height) override;

    [[nodiscard]] GraphicsAPI GetAPI() const noexcept override { return GraphicsAPI::DirectX12; }
    [[nodiscard]] const RHIDeviceCaps& GetCaps() const noexcept override { return m_Caps; }
    [[nodiscard]] bool IsInitialized() const noexcept override { return m_Initialized; }

    [[nodiscard]] ID3D12Device* GetD3D12Device() const noexcept { return m_Device.Get(); }
    [[nodiscard]] ID3D12GraphicsCommandList* GetCommandList() const noexcept { return m_CommandList.Get(); }
    [[nodiscard]] ID3D12CommandQueue* GetCommandQueue() const noexcept { return m_CommandQueue.Get(); }
    [[nodiscard]] IDXGISwapChain4* GetSwapChain() const noexcept { return m_SwapChain.Get(); }

private:
    bool CreateDeviceAndQueue();
    bool CreateSwapChain(HWND hwnd, uint32_t width, uint32_t height);
    bool CreateDescriptorHeaps();
    bool CreateRenderTargets();
    bool CreateCommandListAndSync();
    void WaitForPreviousFrame();

    bool m_Initialized = false;
    uint32_t m_Width = 0;
    uint32_t m_Height = 0;
    RHIDeviceCaps m_Caps;

    Microsoft::WRL::ComPtr<IDXGIFactory6> m_Factory;
    Microsoft::WRL::ComPtr<IDXGIAdapter1> m_Adapter;
    Microsoft::WRL::ComPtr<ID3D12Device> m_Device;
    Microsoft::WRL::ComPtr<ID3D12CommandQueue> m_CommandQueue;
    Microsoft::WRL::ComPtr<IDXGISwapChain4> m_SwapChain;

    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> m_RtvHeap;
    uint32_t m_RtvDescriptorSize = 0;
    Microsoft::WRL::ComPtr<ID3D12Resource> m_RenderTargets[FRAME_COUNT];

    Microsoft::WRL::ComPtr<ID3D12CommandAllocator> m_CommandAllocators[FRAME_COUNT];
    Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> m_CommandList;

    // Synchronization primitives
    uint32_t m_FrameIndex = 0;
    HANDLE m_FenceEvent = nullptr;
    Microsoft::WRL::ComPtr<ID3D12Fence> m_Fence;
    uint64_t m_FenceValues[FRAME_COUNT] = { 0, 0 };
};

} // namespace Hela::RHI::D3D12
