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
    virtual void SetViewport(float x, float y, float w, float h) {}
    virtual void RenderScene(const void* scene, const void* camera, float deltaTime) = 0;
    virtual void RenderUI() {}
    virtual bool InitImGuiBackend() { return false; }
    virtual void SetTerrain(void* terrain) {}
    virtual uintptr_t CreateUITexture(int width, int height, const uint8_t* rgbaPixels, bool sRGB = false) { return 0; }
    virtual void SpawnHitSparks(const Vec3& pos, const Vec3& normal, const Vec4& color, int count) {}

    // Atmosphere & Volumetric Fog
    virtual void SetTimeOfDay(float tod) {}
    [[nodiscard]] virtual float GetTimeOfDay() const noexcept { return 17.5f; }
    virtual void SetFogDensity(float density) {}
    [[nodiscard]] virtual float GetFogDensity() const noexcept { return 1.0f; }
    virtual void SetSunIntensityMultiplier(float mult) {}
    [[nodiscard]] virtual float GetSunIntensityMultiplier() const noexcept { return 1.0f; }
    virtual void SetFogColor(const Vec3& color) {}
    [[nodiscard]] virtual Vec3 GetFogColor() const noexcept { return Vec3(0.68f, 0.74f, 0.85f); }

    [[nodiscard]] virtual GraphicsAPI GetAPI() const noexcept = 0;
    [[nodiscard]] virtual const RHIDeviceCaps& GetCaps() const noexcept = 0;
    [[nodiscard]] virtual bool IsInitialized() const noexcept = 0;
};

} // namespace Hela::RHI
