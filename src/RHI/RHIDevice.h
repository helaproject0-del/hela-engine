#pragma once

#include "RHITypes.h"
#include "../Math/HelaMath.h"
#include <memory>

namespace Hela::RHI {

class RHIDevice {
public:
    virtual ~RHIDevice() = default;

    virtual bool Initialize(void* windowHandle, uint32_t width, uint32_t height) = 0;
    virtual void Shutdown() = 0;

    virtual void BeginFrame() = 0;
    virtual void EndFrame() = 0;
    virtual void Resize(uint32_t width, uint32_t height) = 0;
    virtual void RenderScene(const void* scene, const void* camera, float deltaTime) = 0;
    virtual void RenderUI() {}

    virtual void TriggerHeroAttack() {}
    [[nodiscard]] virtual bool IsHeroAttacking() const noexcept { return false; }
    [[nodiscard]] virtual int GetHeroComboStep() const noexcept { return 0; }
    virtual void SpawnHitSparks(const Vec3& pos, const Vec3& normal, const Vec4& color, int count) {}

    [[nodiscard]] virtual GraphicsAPI GetAPI() const noexcept = 0;
    [[nodiscard]] virtual const RHIDeviceCaps& GetCaps() const noexcept = 0;
    [[nodiscard]] virtual bool IsInitialized() const noexcept = 0;
};

} // namespace Hela::RHI
