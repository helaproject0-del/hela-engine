#pragma once

#include <string>
#include <vector>
#include <memory>

struct GLFWwindow;

namespace Hela {

class Camera3D;
class Renderer3D;
class AudioEngine;
class Scene;
class EditorLayer;
class ScriptEngine;

class Window {
private:
    GLFWwindow* m_Window = nullptr;
    GLFWwindow* m_LegacyGLContext = nullptr;
    int m_Width = 1280;
    int m_Height = 720;
    std::string m_Title;
    Camera3D* m_ActiveCamera = nullptr;

public:
    Window(int width, int height, const std::string& title);
    ~Window();

    bool Initialize(bool startMaximized = true);
    bool ShouldClose() const;
    void PollEvents();
    void GetSize(int& width, int& height);
    void SwapBuffers();

    [[nodiscard]] GLFWwindow* GetNativeWindow() const noexcept { return m_Window; }
    [[nodiscard]] GLFWwindow* GetLegacyGLContext() const noexcept { return m_LegacyGLContext; }
    [[nodiscard]] void* GetWin32Handle() const noexcept;

    void ReleaseLegacyGLContext() const;
    void RestoreLegacyGLContext() const;
    void SetTitle(const std::string& title);
    void ToggleFullscreen(EditorLayer* editor = nullptr);
    void SetBorderlessSplashMode(bool active, int width = 960, int height = 540);

    bool IsFocused() const;
    bool IsMinimized() const;

    void SetCamera(Camera3D* camera);
    Camera3D* GetCamera() const { return m_ActiveCamera; }

    bool IsCursorCaptured() const;
    void SetCursorCaptured(bool captured);
    bool IsRightMouseDown() const;
    void ResetFirstMouse();

    std::vector<std::string> ConsumeDroppedFiles();

    void ProcessInput(float deltaTime, Renderer3D* renderer, AudioEngine* audio = nullptr,
                      Scene* scene = nullptr, EditorLayer* editor = nullptr, ScriptEngine* scripts = nullptr);
};

} // namespace Hela
