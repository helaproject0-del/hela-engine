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
    void RenderScene(const void* scene, const void* camera, float deltaTime);
    void RenderUI();

    void TriggerHeroAttack() {
        if (m_ActiveDevice) m_ActiveDevice->TriggerHeroAttack();
    }

    void SpawnHitSparks(const Vec3& pos, const Vec3& normal, const Vec4& color = Vec4(0.2f, 0.85f, 1.0f, 1.0f), int count = 25) {
        if (m_ActiveDevice) m_ActiveDevice->SpawnHitSparks(pos, normal, color, count);
    }

    [[nodiscard]] RHIDevice* GetDevice() const noexcept { return m_ActiveDevice.get(); }
    [[nodiscard]] GraphicsAPI GetActiveAPI() const noexcept { return m_ActiveAPI; }
    void SetActiveAPI(GraphicsAPI api) noexcept { m_ActiveAPI = api; }
    [[nodiscard]] const RHIDeviceCaps& GetCaps() const noexcept;
    [[nodiscard]] bool HasHardwareD3D12() const noexcept { return m_HasHardwareD3D12; }
    [[nodiscard]] bool HasVulkanRuntime() const noexcept { return m_HasVulkanRuntime; }

private:
    RHIManager();
    ~RHIManager();

    void DetectSystemCapabilities();

    GraphicsAPI m_ActiveAPI = GraphicsAPI::OpenGL;
    std::unique_ptr<RHIDevice> m_ActiveDevice;
    bool m_HasHardwareD3D12 = false;
    bool m_HasVulkanRuntime = false;
    RHIDeviceCaps m_FallbackCaps;
};

} // namespace Hela::RHI
