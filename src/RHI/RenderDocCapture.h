#pragma once

#include <cstdint>
#include <string>

namespace Hela::RHI {

/**
 * Lightweight runtime wrapper over the RenderDoc In-Application API (1.4.0).
 * Automatically attaches if renderdoc.dll is already loaded in the process; zero overhead otherwise.
 */
class RenderDocCapture {
public:
    static RenderDocCapture& Get();

    /// Initializes the RenderDoc API pointer if renderdoc.dll is present in the process.
    bool Initialize();

    /// Returns true when running inside RenderDoc or when the in-app API is loaded.
    [[nodiscard]] bool IsAvailable() const noexcept { return m_Api != nullptr; }

    /// Triggers capture for the next presented frame. Returns false if RenderDoc is not attached.
    bool TriggerCapture();

    /// Begins an explicit capture bracket for an optional native device handle and window handle.
    bool StartFrameCapture(void* deviceHandle = nullptr, void* windowHandle = nullptr);

    /// Ends an active explicit capture bracket.
    bool EndFrameCapture(void* deviceHandle = nullptr, void* windowHandle = nullptr);

    /// Returns the number of captures recorded during this run.
    [[nodiscard]] uint32_t GetCaptureCount() const;

    /// Returns the filesystem path of the most recent capture (if any).
    [[nodiscard]] std::string GetLatestCapturePath() const;

    /// Launches or connects the RenderDoc replay UI for recorded captures.
    bool LaunchReplayUI();

private:
    RenderDocCapture() = default;

    void* m_Api = nullptr;
    bool m_Initialized = false;
};

} // namespace Hela::RHI
