#pragma once

#include "RHITypes.h"
#include "RHIDevice.h"
#include <memory>

namespace Hela::RHI {

class RHIManager {
public:
    static RHIManager& Get() noexcept {
        static RHIManager s_Instance;
        return s_Instance;
    }

    bool Initialize(GraphicsAPI api, void* windowHandle, uint32_t width, uint32_t height);
    void Shutdown();

    void BeginFrame();
    void EndFrame();
    void Resize(uint32_t width, uint32_t height);
    void SetViewport(float x, float y, float w, float h) {
        if (m_ActiveDevice) m_ActiveDevice->SetViewport(x, y, w, h);
    }
    void RenderScene(const void* scene, const void* camera, float deltaTime);
    void RenderUI();
    bool InitImGuiBackend() {
        return m_ActiveDevice ? m_ActiveDevice->InitImGuiBackend() : false;
    }
    void SetTerrain(void* terrain) {
        if (m_ActiveDevice) m_ActiveDevice->SetTerrain(terrain);
    }
    uintptr_t CreateUITexture(int width, int height, const uint8_t* rgbaPixels, bool sRGB = false) {
        return m_ActiveDevice ? m_ActiveDevice->CreateUITexture(width, height, rgbaPixels, sRGB) : 0;
    }

    void SpawnHitSparks(const Vec3& pos, const Vec3& normal, const Vec4& color = Vec4(0.2f, 0.85f, 1.0f, 1.0f), int count = 25) {
        if (m_ActiveDevice) m_ActiveDevice->SpawnHitSparks(pos, normal, color, count);
    }

    // Atmosphere & Volumetric Fog
    void SetTimeOfDay(float tod) {
        if (m_ActiveDevice) m_ActiveDevice->SetTimeOfDay(tod);
    }
    [[nodiscard]] float GetTimeOfDay() const noexcept {
        return m_ActiveDevice ? m_ActiveDevice->GetTimeOfDay() : 17.5f;
    }
    void SetFogDensity(float density) {
        if (m_ActiveDevice) m_ActiveDevice->SetFogDensity(density);
    }
    [[nodiscard]] float GetFogDensity() const noexcept {
        return m_ActiveDevice ? m_ActiveDevice->GetFogDensity() : 1.0f;
    }
    void SetSunIntensityMultiplier(float mult) {
        if (m_ActiveDevice) m_ActiveDevice->SetSunIntensityMultiplier(mult);
    }
    [[nodiscard]] float GetSunIntensityMultiplier() const noexcept {
        return m_ActiveDevice ? m_ActiveDevice->GetSunIntensityMultiplier() : 1.0f;
    }
    void SetFogColor(const Vec3& color) {
        if (m_ActiveDevice) m_ActiveDevice->SetFogColor(color);
    }
    [[nodiscard]] Vec3 GetFogColor() const noexcept {
        return m_ActiveDevice ? m_ActiveDevice->GetFogColor() : Vec3(0.68f, 0.74f, 0.85f);
    }

    [[nodiscard]] RHIDevice* GetDevice() const noexcept { return m_ActiveDevice.get(); }
    [[nodiscard]] GraphicsAPI GetActiveAPI() const noexcept { return m_ActiveAPI; }
    void SetActiveAPI(GraphicsAPI api) noexcept { m_ActiveAPI = api; }
    [[nodiscard]] const RHIDeviceCaps& GetCaps() const noexcept;
    [[nodiscard]] bool HasHardwareD3D12() const noexcept { return m_HasHardwareD3D12; }
    [[nodiscard]] bool HasVulkanRuntime() const noexcept { return false; }

private:
    RHIManager();
    ~RHIManager();

    void DetectSystemCapabilities();

    GraphicsAPI m_ActiveAPI = GraphicsAPI::OpenGL;
    std::unique_ptr<RHIDevice> m_ActiveDevice;
    bool m_HasHardwareD3D12 = false;
    RHIDeviceCaps m_FallbackCaps;
};

} // namespace Hela::RHI
