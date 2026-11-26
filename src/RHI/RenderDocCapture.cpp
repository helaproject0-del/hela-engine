#include "RenderDocCapture.h"
#include "../Vendor/TheForge/Graphics/ThirdParty/OpenSource/renderdoc/renderdoc_app.h"

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <iostream>

namespace Hela::RHI {

RenderDocCapture& RenderDocCapture::Get() {
    static RenderDocCapture instance;
    return instance;
}

bool RenderDocCapture::Initialize() {
    if (m_Initialized) {
        return m_Api != nullptr;
    }
    m_Initialized = true;

#ifdef _WIN32
    HMODULE mod = GetModuleHandleA("renderdoc.dll");
    if (!mod) {
        return false;
    }

    auto getApiFn = reinterpret_cast<pRENDERDOC_GetAPI>(GetProcAddress(mod, "RENDERDOC_GetAPI"));
    if (!getApiFn) {
        return false;
    }

    RENDERDOC_API_1_4_0* api = nullptr;
    if (getApiFn(eRENDERDOC_API_Version_1_4_0, reinterpret_cast<void**>(&api)) != 1 || !api) {
        return false;
    }

    m_Api = api;
    api->SetCaptureFilePathTemplate("captures/HelaEngine");
    std::cout << "[RHI] RenderDoc In-Application API 1.4.0 attached." << std::endl;
    return true;
#else
    return false;
#endif
}

bool RenderDocCapture::TriggerCapture() {
    if (!m_Api && !Initialize()) {
        return false;
    }
    auto* api = static_cast<RENDERDOC_API_1_4_0*>(m_Api);
    if (!api || !api->TriggerCapture) {
        return false;
    }
    api->TriggerCapture();
    return true;
}

bool RenderDocCapture::StartFrameCapture(void* deviceHandle, void* windowHandle) {
    if (!m_Api && !Initialize()) {
        return false;
    }
    auto* api = static_cast<RENDERDOC_API_1_4_0*>(m_Api);
    if (!api || !api->StartFrameCapture) {
        return false;
    }
    api->StartFrameCapture(deviceHandle, windowHandle);
    return true;
}

bool RenderDocCapture::EndFrameCapture(void* deviceHandle, void* windowHandle) {
    auto* api = static_cast<RENDERDOC_API_1_4_0*>(m_Api);
    if (!api || !api->EndFrameCapture) {
        return false;
    }
    return api->EndFrameCapture(deviceHandle, windowHandle) != 0;
}

uint32_t RenderDocCapture::GetCaptureCount() const {
    auto* api = static_cast<const RENDERDOC_API_1_4_0*>(m_Api);
    if (!api || !api->GetNumCaptures) {
        return 0u;
    }
    return api->GetNumCaptures();
}

std::string RenderDocCapture::GetLatestCapturePath() const {
    auto* api = static_cast<const RENDERDOC_API_1_4_0*>(m_Api);
    if (!api || !api->GetNumCaptures || !api->GetCapture) {
        return {};
    }
    const uint32_t count = api->GetNumCaptures();
    if (count == 0u) {
        return {};
    }
    uint32_t pathLen = 0u;
    api->GetCapture(count - 1u, nullptr, &pathLen, nullptr);
    if (pathLen <= 1u) {
        return {};
    }
    std::string path(pathLen, '\0');
    if (api->GetCapture(count - 1u, path.data(), &pathLen, nullptr) == 0u) {
        return {};
    }
    if (!path.empty() && path.back() == '\0') {
        path.pop_back();
    }
    return path;
}

bool RenderDocCapture::LaunchReplayUI() {
    auto* api = static_cast<RENDERDOC_API_1_4_0*>(m_Api);
    if (!api || !api->LaunchReplayUI) {
        return false;
    }
    return api->LaunchReplayUI(1u, nullptr) != 0u;
}

} // namespace Hela::RHI
