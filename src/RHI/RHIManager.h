#pragma once

#include "RHITypes.h"
#include "RHIDevice.h"
#include <cstdint>
#include <memory>
#include <vector>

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
    [[nodiscard]] bool IsImGuiBackendInitialized() const noexcept {
        return m_ActiveDevice ? m_ActiveDevice->IsImGuiBackendInitialized() : false;
    }
    void SetTerrain(void* terrain) {
        m_TerrainPtr = terrain;
        if (m_ActiveDevice) m_ActiveDevice->SetTerrain(terrain);
    }
    void SetRenderer(void* renderer) {
        m_RendererPtr = renderer;
        if (m_ActiveDevice) m_ActiveDevice->SetRenderer(renderer);
    }
    void SetVSync(bool enabled) {
        m_VSync = enabled;
        if (m_ActiveDevice) m_ActiveDevice->SetVSync(enabled);
    }
    [[nodiscard]] bool IsVSyncEnabled() const noexcept { return m_VSync; }
    uintptr_t CreateUITexture(int width, int height, const uint8_t* rgbaPixels, bool sRGB = false) {
        return m_ActiveDevice ? m_ActiveDevice->CreateUITexture(width, height, rgbaPixels, sRGB) : 0;
    }
    uintptr_t CreateCompressedTexture(RHICompressedFormat fmt, const RHICompressedMip* mips, uint32_t mipCount) {
        return m_ActiveDevice ? m_ActiveDevice->CreateCompressedTexture(fmt, mips, mipCount) : 0;
    }

    // Safe deferred API switch executed at frame boundaries in Engine::Run()
    void RequestAPISwitch(GraphicsAPI api) noexcept {
        m_PendingSwitchAPI = api;
        m_HasPendingSwitch = true;
    }
    [[nodiscard]] bool ConsumePendingAPISwitch(GraphicsAPI& outAPI) noexcept {
        if (!m_HasPendingSwitch) return false;
        outAPI = m_PendingSwitchAPI;
        m_HasPendingSwitch = false;
        return true;
    }

    void SpawnHitSparks(const Vec3& pos, const Vec3& normal, const Vec4& color = Vec4(0.2f, 0.85f, 1.0f, 1.0f), int count = 25) {
        if (m_ActiveDevice) m_ActiveDevice->SpawnHitSparks(pos, normal, color, count);
    }

    // Atmosphere & Volumetric Fog
    void SetTimeOfDay(float tod) {
        m_LastTimeOfDay = tod;
        if (m_ActiveDevice) m_ActiveDevice->SetTimeOfDay(tod);
    }
    [[nodiscard]] float GetTimeOfDay() const noexcept {
        return m_ActiveDevice ? m_ActiveDevice->GetTimeOfDay() : m_LastTimeOfDay;
    }
    void SetFogDensity(float density) {
        m_LastFogDensity = density;
        if (m_ActiveDevice) m_ActiveDevice->SetFogDensity(density);
    }
    [[nodiscard]] float GetFogDensity() const noexcept {
        return m_ActiveDevice ? m_ActiveDevice->GetFogDensity() : m_LastFogDensity;
    }
    void SetSunIntensityMultiplier(float mult) {
        m_LastSunIntensity = mult;
        if (m_ActiveDevice) m_ActiveDevice->SetSunIntensityMultiplier(mult);
    }
    [[nodiscard]] float GetSunIntensityMultiplier() const noexcept {
        return m_ActiveDevice ? m_ActiveDevice->GetSunIntensityMultiplier() : m_LastSunIntensity;
    }
    void SetFogColor(const Vec3& color) {
        m_LastFogColor = color;
        if (m_ActiveDevice) m_ActiveDevice->SetFogColor(color);
    }
    [[nodiscard]] Vec3 GetFogColor() const noexcept {
        return m_ActiveDevice ? m_ActiveDevice->GetFogColor() : m_LastFogColor;
    }

    void RequestNextFrameCapture() {
        if (m_ActiveDevice) m_ActiveDevice->RequestNextFrameCapture();
    }
    bool CaptureViewportRGBA(int x, int y, int width, int height,
                             std::vector<uint8_t>& outRGBA, bool flipY = false) {
        return m_ActiveDevice ? m_ActiveDevice->CaptureViewportRGBA(x, y, width, height, outRGBA, flipY) : false;
    }

    [[nodiscard]] RHIDevice* GetDevice() const noexcept { return m_ActiveDevice.get(); }
    [[nodiscard]] GraphicsAPI GetActiveAPI() const noexcept { return m_ActiveAPI; }
    void SetActiveAPI(GraphicsAPI api) noexcept { m_ActiveAPI = api; }
    [[nodiscard]] uint32_t GetDX12SessionEpoch() const noexcept { return m_DX12SessionEpoch; }
    [[nodiscard]] const RHIDeviceCaps& GetCaps() const noexcept;
    [[nodiscard]] bool HasHardwareD3D12() const noexcept { return m_HasHardwareD3D12; }
    [[nodiscard]] bool HasVulkanRuntime() const noexcept { return m_HasHardwareVulkan; }

private:
    RHIManager();
    ~RHIManager();

    void DetectSystemCapabilities();

    GraphicsAPI m_ActiveAPI = GraphicsAPI::OpenGL;
    std::unique_ptr<RHIDevice> m_ActiveDevice;
    bool m_HasHardwareD3D12 = false;
    bool m_HasHardwareVulkan = false;
    uint32_t m_DX12SessionEpoch = 1;
    RHIDeviceCaps m_FallbackCaps;
    void* m_TerrainPtr = nullptr;
    void* m_RendererPtr = nullptr;
    bool m_VSync = true;
    float m_LastTimeOfDay = 17.5f;
    float m_LastFogDensity = 1.0f;
    float m_LastSunIntensity = 1.0f;
    Vec3 m_LastFogColor = Vec3(0.68f, 0.74f, 0.85f);
    bool m_HasPendingSwitch = false;
    GraphicsAPI m_PendingSwitchAPI = GraphicsAPI::OpenGL;
};

} // namespace Hela::RHI
