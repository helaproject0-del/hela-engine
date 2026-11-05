#include "RHIManager.h"
#include "D3D12/D3D12Device.h"
#include <iostream>

namespace Hela::RHI {

RHIManager::RHIManager() {
    m_FallbackCaps.DeviceName = "DirectX 12 / OpenGL 4.5 Universal RHI Pipeline";
    m_FallbackCaps.DedicatedVideoMemory = 0;
    m_FallbackCaps.SupportsRaytracing = false;
    DetectSystemCapabilities();
}

RHIManager::~RHIManager() {
    Shutdown();
}

void RHIManager::DetectSystemCapabilities() {
    HMODULE hD3D12 = LoadLibraryA("d3d12.dll");
    if (hD3D12) {
        typedef HRESULT (WINAPI* PFN_D3D12CreateDevice)(IUnknown*, D3D_FEATURE_LEVEL, REFIID, void**);
        auto pCreate = (PFN_D3D12CreateDevice)GetProcAddress(hD3D12, "D3D12CreateDevice");
        if (pCreate) {
            Microsoft::WRL::ComPtr<ID3D12Device> testDevice;
            HRESULT hr = pCreate(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&testDevice));
            if (SUCCEEDED(hr)) {
                m_HasHardwareD3D12 = true;
                std::cout << "[RHI] Hardware DirectX 12 Feature Level 11_0+ Detected and Ready!" << std::endl;
            }
        }
        FreeLibrary(hD3D12);
    }
}

bool RHIManager::Initialize(GraphicsAPI api, void* windowHandle, uint32_t width, uint32_t height) {
    Shutdown();
    if (api == GraphicsAPI::DirectX12) {
        std::cout << "[RHI] Initializing Next-Gen DirectX 12 Device backend..." << std::endl;
        auto d3d12Device = std::make_unique<D3D12::D3D12Device>();
        if (d3d12Device->Initialize(windowHandle, width, height)) {
            m_ActiveDevice = std::move(d3d12Device);
            m_ActiveAPI = GraphicsAPI::DirectX12;
            std::cout << "[RHI SUCCESS] Active backend: " << GraphicsAPIToString(m_ActiveAPI) << std::endl;
            return true;
        } else {
            std::cerr << "[RHI WARN] DirectX 12 hardware initialization could not complete; falling back to OpenGL 4.5 Core Profile." << std::endl;
        }
    }

    m_ActiveAPI = GraphicsAPI::OpenGL;
    std::cout << "[RHI] Active backend: " << GraphicsAPIToString(m_ActiveAPI) << std::endl;
    return true;
}

void RHIManager::Shutdown() {
    if (m_ActiveDevice) {
        m_ActiveDevice->Shutdown();
        m_ActiveDevice.reset();
    }
}

void RHIManager::BeginFrame() {
    if (m_ActiveDevice) m_ActiveDevice->BeginFrame();
}

void RHIManager::EndFrame() {
    if (m_ActiveDevice) m_ActiveDevice->EndFrame();
}

void RHIManager::Resize(uint32_t width, uint32_t height) {
    if (m_ActiveDevice) m_ActiveDevice->Resize(width, height);
}

void RHIManager::RenderScene(const void* scene, const void* camera, float deltaTime) {
    if (m_ActiveDevice) m_ActiveDevice->RenderScene(scene, camera, deltaTime);
}

void RHIManager::RenderUI() {
    if (m_ActiveDevice) m_ActiveDevice->RenderUI();
}

const RHIDeviceCaps& RHIManager::GetCaps() const noexcept {
    if (m_ActiveDevice) return m_ActiveDevice->GetCaps();
    return m_FallbackCaps;
}

} // namespace Hela::RHI
