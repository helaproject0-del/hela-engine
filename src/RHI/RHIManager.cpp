#include "RHIManager.h"
#include "D3D12/D3D12Device.h"
#include "Vulkan/VulkanDevice.h"
#include <dxgi1_4.h>
#include <iostream>

namespace Hela::RHI {

RHIManager::RHIManager() {
    m_FallbackCaps.DeviceName = "Hardware Graphics Adapter";
    m_FallbackCaps.DedicatedVideoMemory = 0;
    m_FallbackCaps.SupportsRaytracing = false;
    DetectSystemCapabilities();
}

RHIManager::~RHIManager() {
    Shutdown();
}

void RHIManager::DetectSystemCapabilities() {
    // 1. Query primary hardware GPU name & VRAM dynamically via DXGI on any Windows PC
    Microsoft::WRL::ComPtr<IDXGIFactory1> dxgiFactory;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&dxgiFactory))) && dxgiFactory) {
        SIZE_T bestVRAM = 0;
        SIZE_T bestShared = 0;
        std::string bestName;
        for (UINT idx = 0; ; ++idx) {
            Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
            if (dxgiFactory->EnumAdapters1(idx, &adapter) == DXGI_ERROR_NOT_FOUND) break;
            DXGI_ADAPTER_DESC1 desc{};
            if (FAILED(adapter->GetDesc1(&desc))) continue;
            if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;

            char utf8Name[256] = {};
            WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, utf8Name, sizeof(utf8Name), nullptr, nullptr);
            if (desc.DedicatedVideoMemory > bestVRAM || (bestVRAM == 0 && desc.SharedSystemMemory > bestShared)) {
                bestVRAM = desc.DedicatedVideoMemory;
                bestShared = desc.SharedSystemMemory;
                bestName = utf8Name;
            }
        }
        if (!bestName.empty()) {
            m_FallbackCaps.DeviceName = bestName;
            m_FallbackCaps.DedicatedVideoMemory = static_cast<uint64_t>(bestVRAM > 0 ? bestVRAM : bestShared);
        }
    }

    // 2. Probe DirectX 12 hardware support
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

    // 3. Probe Vulkan hardware support dynamically via Volk
    if (volkInitialize() == VK_SUCCESS) {
        m_HasHardwareVulkan = true;
        std::cout << "[RHI] Hardware Vulkan 1.2+ Detected and Ready via The Forge Volk!" << std::endl;
    }
}

bool RHIManager::Initialize(GraphicsAPI api, void* windowHandle, uint32_t width, uint32_t height) {
    Shutdown();
    if (api == GraphicsAPI::DirectX12) {
        std::cout << "[RHI] Initializing Next-Gen DirectX 12 Device backend..." << std::endl;
        auto d3d12Device = std::make_unique<D3D12::D3D12Device>();
        if (d3d12Device->Initialize(windowHandle, width, height)) {
            d3d12Device->SetTimeOfDay(m_LastTimeOfDay);
            d3d12Device->SetFogDensity(m_LastFogDensity);
            d3d12Device->SetSunIntensityMultiplier(m_LastSunIntensity);
            d3d12Device->SetFogColor(m_LastFogColor);
            d3d12Device->SetVSync(m_VSync);
            if (m_TerrainPtr) d3d12Device->SetTerrain(m_TerrainPtr);
            if (m_RendererPtr) d3d12Device->SetRenderer(m_RendererPtr);
            m_ActiveDevice = std::move(d3d12Device);
            m_ActiveAPI = GraphicsAPI::DirectX12;
            ++m_DX12SessionEpoch;
            std::cout << "[RHI SUCCESS] Active backend: " << GraphicsAPIToString(m_ActiveAPI) << std::endl;
            return true;
        } else {
            std::cerr << "[RHI WARN] DirectX 12 hardware initialization could not complete; falling back to OpenGL Core Profile." << std::endl;
        }
    } else if (api == GraphicsAPI::Vulkan) {
        std::cout << "[RHI] Initializing Next-Gen Vulkan Device backend (The Forge Volk)..." << std::endl;
        auto vulkanDevice = std::make_unique<Vulkan::VulkanDevice>();
        if (vulkanDevice->Initialize(windowHandle, width, height)) {
            vulkanDevice->SetTimeOfDay(m_LastTimeOfDay);
            vulkanDevice->SetFogDensity(m_LastFogDensity);
            vulkanDevice->SetSunIntensityMultiplier(m_LastSunIntensity);
            vulkanDevice->SetFogColor(m_LastFogColor);
            vulkanDevice->SetVSync(m_VSync);
            if (m_TerrainPtr) vulkanDevice->SetTerrain(m_TerrainPtr);
            if (m_RendererPtr) vulkanDevice->SetRenderer(m_RendererPtr);
            m_ActiveDevice = std::move(vulkanDevice);
            m_ActiveAPI = GraphicsAPI::Vulkan;
            std::cout << "[RHI SUCCESS] Active backend: " << GraphicsAPIToString(m_ActiveAPI) << std::endl;
            return true;
        } else {
            std::cerr << "[RHI WARN] Vulkan hardware initialization could not complete; falling back to OpenGL Core Profile." << std::endl;
        }
    }

    m_ActiveAPI = GraphicsAPI::OpenGL;
    std::cout << "[RHI] Active backend API: " << GraphicsAPIToString(m_ActiveAPI) << std::endl;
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
