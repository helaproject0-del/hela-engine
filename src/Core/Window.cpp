#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define GLFW_EXPOSE_NATIVE_WIN32
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include <imgui.h>
#include <imgui_internal.h>

#include "Window.h"
#include "Log.h"
#include "Input.h"
#include "KeyBindings.h"
#include "Renderer/Camera.h"
#include "Renderer/Renderer.h"
#include "Renderer/Character.h"
#include "Renderer/ParticleSystem.h"
#include "Animation/TraversalController.h"
#include "Audio/AudioEngine.h"
#include "Scene/Scene.h"
#include "Editor/EditorLayer.h"
#include "Scripting/ScriptEngine.h"
#include "Scripting/VisualFlow.h"
#include "RHI/RHIManager.h"
#include "RHI/RenderDocCapture.h"
#include "Combat/CombatSystem.h"
#include "Combat/RogueGuardian.h"
#include "Combat/BattleRoyaleSystem.h"
#include "Combat/SurvivalSystem.h"
#include "Renderer/CinematicSequencer.h"
#include "Vendor/stb_image.h"

#include <iostream>
#include <fstream>
#include <mutex>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace Hela {

    static Camera3D* s_ActiveCamera = nullptr;
    static float s_LastX = 640.0f;
    static float s_LastY = 360.0f;
    static bool s_FirstMouse = true;
    static bool s_CursorCaptured = false;
    static bool s_RightMouseDown = false;
    static bool s_LeftMouseDown = false;
    static bool s_MiddleMouseDown = false;

    static std::vector<std::string> s_DroppedFiles;
    static std::mutex s_DropMutex;

    static void MouseCallback(GLFWwindow* /*window*/, double xposIn, double yposIn) {
        float xpos = static_cast<float>(xposIn);
        float ypos = static_cast<float>(yposIn);

        if (s_FirstMouse) {
            s_LastX = xpos;
            s_LastY = ypos;
            s_FirstMouse = false;
        }

        float xoffset = xpos - s_LastX;
        float yoffset = s_LastY - ypos; // Reversed since Y goes bottom to top

        s_LastX = xpos;
        s_LastY = ypos;

        if (!s_ActiveCamera) return;

        // 1. Play Mode (Cursor Captured): Standard First/Third-person mouse look
        if (s_CursorCaptured) {
            if (!s_ActiveCamera->IsInputFrozen() && !s_ActiveCamera->IsCutsceneCameraActive()) {
                s_ActiveCamera->ProcessMouseMovement(xoffset, yoffset);
            }
            return;
        }

        // 2. Edit Mode (RMB Held): UE5 Free-flight Mouse Look
        if (s_RightMouseDown) {
            s_ActiveCamera->ProcessMouseMovement(xoffset, yoffset);
            return;
        }

        // 3. Edit Mode (LMB Drag inside Viewport): Walk & Turn
        if (s_LeftMouseDown) {
            s_ActiveCamera->ProcessMouseMovement(xoffset * 0.75f, 0.0f);
            s_ActiveCamera->Update(yoffset * 0.04f, 0.0f, false, false, false, 0.016f);
            return;
        }

        // 4. Edit Mode (MMB Drag inside Viewport): Pan Camera
        if (s_MiddleMouseDown) {
            Vec3 panOffset = s_ActiveCamera->GetRight() * (-xoffset * 0.015f) + Vec3(0.0f, 1.0f, 0.0f) * (yoffset * 0.015f);
            s_ActiveCamera->SetPosition(s_ActiveCamera->GetPosition() + panOffset);
            return;
        }
    }

    static void DropCallback(GLFWwindow* /*window*/, int count, const char** paths) {
        if (!paths || count <= 0) return;
        std::lock_guard<std::mutex> lock(s_DropMutex);
        for (int i = 0; i < count; ++i) {
            if (paths[i]) s_DroppedFiles.emplace_back(paths[i]);
        }
    }

    Window::Window(int width, int height, const std::string& title)
        : m_Width(width), m_Height(height), m_Title(title) {}

    Window::~Window() {
        if (m_LegacyGLContext && m_LegacyGLContext != m_Window) {
            if (glfwGetCurrentContext() == m_LegacyGLContext) glfwMakeContextCurrent(nullptr);
            glfwDestroyWindow(m_LegacyGLContext);
            m_LegacyGLContext = nullptr;
        }
        if (m_Window) {
            if (glfwGetCurrentContext() == m_Window) glfwMakeContextCurrent(nullptr);
            glfwDestroyWindow(m_Window);
            m_Window = nullptr;
            m_LegacyGLContext = nullptr;
        }
        glfwTerminate();
        Logger::Log(LogLevel::Info, "Window destroyed & GLFW terminated.");
    }

    void Window::SetCamera(Camera3D* camera) {
        m_ActiveCamera = camera;
        s_ActiveCamera = camera;
    }

    bool Window::IsCursorCaptured() const {
        return s_CursorCaptured;
    }

    void Window::SetCursorCaptured(bool captured) {
        s_CursorCaptured = captured;
        if (m_Window) {
            glfwSetInputMode(m_Window, GLFW_CURSOR, captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
        }
        s_FirstMouse = true;
    }

    bool Window::IsRightMouseDown() const {
        return s_RightMouseDown;
    }

    void Window::ResetFirstMouse() {
        s_FirstMouse = true;
    }

    std::vector<std::string> Window::ConsumeDroppedFiles() {
        std::lock_guard<std::mutex> lock(s_DropMutex);
        std::vector<std::string> result = std::move(s_DroppedFiles);
        s_DroppedFiles.clear();
        return result;
    }

    bool Window::Initialize(bool startMaximized) {
        if (!glfwInit()) {
            Logger::Log(LogLevel::Error, "Failed to initialize GLFW!");
            return false;
        }

        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        glfwWindowHint(GLFW_SAMPLES, 8); // 8x Hardware MSAA

        GLFWmonitor* primaryMon = glfwGetPrimaryMonitor();
        int posX = 100, posY = 100;
        if (primaryMon) {
            int workX = 0, workY = 0, workW = 0, workH = 0;
            glfwGetMonitorWorkarea(primaryMon, &workX, &workY, &workW, &workH);
            if (workW > 0 && workH > 0) {
                if (startMaximized) {
                    m_Width = std::max(1280, (int)(workW * 0.92f));
                    m_Height = std::max(720, (int)(workH * 0.90f));
                } else {
                    m_Width = std::min(1240, workW - 40);
                    m_Height = std::min(740, workH - 40);
                    posX = workX + (workW - m_Width) / 2;
                    posY = workY + (workH - m_Height) / 2;
                }
            }
        }

        m_Window = glfwCreateWindow(m_Width, m_Height, m_Title.c_str(), nullptr, nullptr);
        if (!m_Window) {
            glfwWindowHint(GLFW_SAMPLES, 4);
            m_Window = glfwCreateWindow(m_Width, m_Height, m_Title.c_str(), nullptr, nullptr);
        }
        if (!m_Window) {
            glfwWindowHint(GLFW_SAMPLES, 0);
            m_Window = glfwCreateWindow(m_Width, m_Height, m_Title.c_str(), nullptr, nullptr);
        }
        if (!m_Window) {
            glfwDefaultWindowHints();
            m_Window = glfwCreateWindow(m_Width, m_Height, m_Title.c_str(), nullptr, nullptr);
        }
        if (!m_Window) {
            Logger::Log(LogLevel::Error, "Failed to create GLFW Window!");
            glfwTerminate();
            return false;
        }

        // Keep the window large enough for the editor layout to stay readable.
        glfwSetWindowSizeLimits(m_Window, 960, 560, GLFW_DONT_CARE, GLFW_DONT_CARE);

        if (startMaximized) {
            glfwMaximizeWindow(m_Window);
        } else {
            glfwSetWindowPos(m_Window, posX, posY);
        }

        glfwMakeContextCurrent(m_Window);
        glfwSwapInterval(1);
        m_LegacyGLContext = m_Window;

        glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        glfwSetCursorPosCallback(m_Window, MouseCallback);
        glfwSetScrollCallback(m_Window, [](GLFWwindow*, double xoffset, double yoffset) {
            Input::OnScrollCallback(xoffset, yoffset);
        });
        glfwSetDropCallback(m_Window, DropCallback);

        // Lion Logo Icon
        int iconW = 0, iconH = 0, iconChannels = 0;
        unsigned char* iconPixels = stbi_load("assets/branding/hela_icon_64.png", &iconW, &iconH, &iconChannels, 4);
        if (iconPixels) {
            GLFWimage iconImage;
            iconImage.width = iconW;
            iconImage.height = iconH;
            iconImage.pixels = iconPixels;
            glfwSetWindowIcon(m_Window, 1, &iconImage);
            stbi_image_free(iconPixels);
        }

        if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
            Logger::Log(LogLevel::Error, "Failed to initialize GLAD OpenGL loader!");
            return false;
        }

        HWND hwnd = glfwGetWin32Window(m_Window);
        std::string preferredAPI = "Vulkan";
        if (const char* forceApiEnv = std::getenv("HELA_FORCE_API")) {
            preferredAPI = forceApiEnv;
        } else if (const char* forceDx12Env = std::getenv("HELA_FORCE_DX12")) {
            std::string val(forceDx12Env);
            if (val == "1" || val == "true" || val == "TRUE" || val == "yes") {
                preferredAPI = "DirectX12";
            } else if (val == "0" || val == "false" || val == "FALSE" || val == "no") {
                preferredAPI = "OpenGL";
            }
        } else {
            std::ifstream settingsIn("hela_settings.ini");
            std::string line;
            while (std::getline(settingsIn, line)) {
                if (line.rfind("GraphicsAPI=", 0) == 0) {
                    std::string apiStr = line.substr(12);
                    while (!apiStr.empty() && (apiStr.back() == '\r' || apiStr.back() == ' ' || apiStr.back() == '\n')) apiStr.pop_back();
                    if (apiStr == "Vulkan" || apiStr == "DirectX12" || apiStr == "OpenGL") {
                        preferredAPI = apiStr;
                    }
                    break;
                }
            }
        }

        bool rhiInitSuccess = false;
        if (hwnd && preferredAPI == "Vulkan") {
            rhiInitSuccess = Hela::RHI::RHIManager::Get().Initialize(Hela::RHI::GraphicsAPI::Vulkan, hwnd, m_Width, m_Height);
            if (rhiInitSuccess && Hela::RHI::RHIManager::Get().GetActiveAPI() == Hela::RHI::GraphicsAPI::Vulkan) {
                const auto& rhiCaps = Hela::RHI::RHIManager::Get().GetCaps();
                Logger::Log(LogLevel::Success, "RHI Pipeline Active: Next-Gen Vulkan 1.3 (The Forge Volk)");
                Logger::Log(LogLevel::Success, std::string("GPU: ") + rhiCaps.DeviceName + " | Vulkan 1.3 (" + std::to_string(rhiCaps.DedicatedVideoMemory / (1024 * 1024)) + " MB VRAM)");
                Logger::Log(LogLevel::Success, "Vulkan 1.3 High-Performance Photorealistic Pipeline initialized successfully!");
            }
        } else if (hwnd && preferredAPI == "DirectX12") {
            rhiInitSuccess = Hela::RHI::RHIManager::Get().Initialize(Hela::RHI::GraphicsAPI::DirectX12, hwnd, m_Width, m_Height);
            if (rhiInitSuccess && Hela::RHI::RHIManager::Get().GetActiveAPI() == Hela::RHI::GraphicsAPI::DirectX12) {
                const auto& rhiCaps = Hela::RHI::RHIManager::Get().GetCaps();
                Logger::Log(LogLevel::Success, "RHI Pipeline Active: Next-Gen Native Microsoft DirectX 12 (D3D12 Feature Level 12_1 / 11_0)");
                Logger::Log(LogLevel::Success, std::string("GPU: ") + rhiCaps.DeviceName + " | DirectX 12 (" + std::to_string(rhiCaps.DedicatedVideoMemory / (1024 * 1024)) + " MB VRAM)");
                Logger::Log(LogLevel::Success, "DirectX 12 High-Fidelity Photorealistic Pipeline initialized successfully!");
            }
        }

        if (Hela::RHI::RHIManager::Get().GetActiveAPI() != Hela::RHI::GraphicsAPI::Vulkan &&
            Hela::RHI::RHIManager::Get().GetActiveAPI() != Hela::RHI::GraphicsAPI::DirectX12) {
            Hela::RHI::RHIManager::Get().Initialize(Hela::RHI::GraphicsAPI::OpenGL, nullptr, m_Width, m_Height);
            const char* glRenderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
            const char* glVersion  = reinterpret_cast<const char*>(glGetString(GL_VERSION));
            Logger::Log(LogLevel::Info, std::string("OpenGL Context: Requested 3.3 Core Profile | Runtime: ") + (glVersion ? glVersion : "Unknown"));
            Logger::Log(LogLevel::Success, std::string("GPU: ") + (glRenderer ? glRenderer : "Unknown") + " | Driver: " + (glVersion ? glVersion : "?"));
            Logger::Log(LogLevel::Success, "OpenGL 3.3 Photorealistic Pipeline active.");
        }

        glfwSetFramebufferSizeCallback(m_Window, [](GLFWwindow*, int width, int height) {
            if (width > 0 && height > 0) {
                Hela::RHI::RHIManager::Get().Resize(static_cast<uint32_t>(width), static_cast<uint32_t>(height));
            }
        });
        Logger::Log(LogLevel::Success, "Window created: '" + m_Title + "' (" + std::to_string(m_Width) + "x" + std::to_string(m_Height) + ")");
        return true;
    }

    bool Window::ShouldClose() const {
        return m_Window && glfwWindowShouldClose(m_Window);
    }

    void Window::PollEvents() {
        glfwPollEvents();
    }

    void Window::GetSize(int& width, int& height) {
        if (m_Window) glfwGetFramebufferSize(m_Window, &width, &height);
        else { width = m_Width; height = m_Height; }
    }

    void Window::SwapBuffers() {
        if (m_Window) glfwSwapBuffers(m_Window);
    }

    void Window::ReleaseLegacyGLContext() const {
        if (glfwGetCurrentContext() == m_LegacyGLContext) glfwMakeContextCurrent(nullptr);
    }

    void Window::RestoreLegacyGLContext() const {
        if (m_LegacyGLContext && glfwGetCurrentContext() != m_LegacyGLContext) {
            glfwMakeContextCurrent(m_LegacyGLContext);
        }
    }

    void* Window::GetWin32Handle() const noexcept {
        return m_Window ? static_cast<void*>(glfwGetWin32Window(m_Window)) : nullptr;
    }

    void Window::SetTitle(const std::string& title) {
        m_Title = title;
        if (m_Window) {
            glfwSetWindowTitle(m_Window, title.c_str());
        }
    }

    void Window::ToggleFullscreen(EditorLayer* editor) {
        if (editor) {
            editor->ToggleFullscreen();
            return;
        }
        if (!m_Window) return;
        GLFWmonitor* curMon = glfwGetWindowMonitor(m_Window);
        static int s_SavedX = 50, s_SavedY = 50, s_SavedW = 1280, s_SavedH = 720;
        static bool s_SavedMaximized = true;
        if (curMon != nullptr) {
            glfwSetWindowMonitor(m_Window, nullptr, s_SavedX, s_SavedY, s_SavedW, s_SavedH, 0);
            if (s_SavedMaximized) glfwMaximizeWindow(m_Window);
        } else {
            s_SavedMaximized = (glfwGetWindowAttrib(m_Window, GLFW_MAXIMIZED) == GLFW_TRUE);
            glfwGetWindowPos(m_Window, &s_SavedX, &s_SavedY);
            glfwGetWindowSize(m_Window, &s_SavedW, &s_SavedH);
            GLFWmonitor* mon = glfwGetPrimaryMonitor();
            if (mon) {
                const GLFWvidmode* mode = glfwGetVideoMode(mon);
                if (mode) glfwSetWindowMonitor(m_Window, mon, 0, 0, mode->width, mode->height, mode->refreshRate);
            }
        }
    }

    void Window::SetBorderlessSplashMode(bool active, int width, int height) {
        if (!m_Window) return;
        GLFWmonitor* mon = glfwGetPrimaryMonitor();
        int workX = 0, workY = 0, workW = 1920, workH = 1080;
        if (mon) {
            glfwGetMonitorWorkarea(mon, &workX, &workY, &workW, &workH);
        }
        if (active) {
            glfwRestoreWindow(m_Window);
            glfwSetWindowAttrib(m_Window, GLFW_DECORATED, GLFW_FALSE);
            glfwSetWindowAttrib(m_Window, GLFW_RESIZABLE, GLFW_FALSE);
            glfwSetWindowAttrib(m_Window, GLFW_FLOATING, GLFW_TRUE);
            int posX = (workW > width) ? (workX + (workW - width) / 2) : workX;
            int posY = (workH > height) ? (workY + (workH - height) / 2) : workY;
            glfwSetWindowSize(m_Window, width, height);
            glfwSetWindowPos(m_Window, posX, posY);
        } else {
            glfwSetWindowAttrib(m_Window, GLFW_FLOATING, GLFW_FALSE);
            glfwSetWindowAttrib(m_Window, GLFW_DECORATED, GLFW_TRUE);
            glfwSetWindowAttrib(m_Window, GLFW_RESIZABLE, GLFW_TRUE);
            glfwSetWindowSizeLimits(m_Window, 960, 560, GLFW_DONT_CARE, GLFW_DONT_CARE);
            glfwMaximizeWindow(m_Window);
        }
    }

    bool Window::IsFocused() const {
        return m_Window ? (glfwGetWindowAttrib(m_Window, GLFW_FOCUSED) == GLFW_TRUE) : true;
    }

    bool Window::IsMinimized() const {
        return m_Window ? (glfwGetWindowAttrib(m_Window, GLFW_ICONIFIED) == GLFW_TRUE) : false;
    }

    static void ProcessGameplayCombatInput(GLFWwindow* window, float deltaTime, Renderer3D* renderer, AudioEngine* audio, Scene* scene, Camera3D& camera) {
        if (!window || !scene) return;
        static int s_ActiveWeapon = 0;
        static float s_WeaponFireCooldown = 0.0f;
        static bool s_Key1Pressed = false, s_Key2Pressed = false, s_Key3Pressed = false, s_Key4Pressed = false;
        static bool attackMouseWasPressed = false;

        s_WeaponFireCooldown = std::max(0.0f, s_WeaponFireCooldown - deltaTime);

        GLFWgamepadstate gamepad;
        const bool hasGamepad = (glfwJoystickIsGamepad(GLFW_JOYSTICK_1) && glfwGetGamepadState(GLFW_JOYSTICK_1, &gamepad));
        bool lmb = (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS) ||
                   (hasGamepad && gamepad.axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER] > 0.3f);
        bool rmb = (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS) ||
                   (hasGamepad && gamepad.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER] > 0.3f);

        if (!scene->AreWeaponsEnabled()) {
            camera.SetAiming(false);
            return;
        }

        SurvivalSystem* survival = (renderer && renderer->GetSurvivalSystem() && renderer->GetSurvivalSystem()->IsEnabled())
            ? renderer->GetSurvivalSystem() : nullptr;
        const bool backpackOpen = (survival && survival->IsBackpackOpen());

        if (!backpackOpen) {
            if (glfwGetKey(window, GLFW_KEY_1) == GLFW_PRESS) {
                if (!s_Key1Pressed && s_ActiveWeapon != 0) {
                    s_ActiveWeapon = 0;
                    if (renderer) renderer->SetEquippedWeapon(0);
                    if (audio) audio->PlayWeaponSwitch();
                }
                s_Key1Pressed = true;
            } else { s_Key1Pressed = false; }

            if (glfwGetKey(window, GLFW_KEY_2) == GLFW_PRESS) {
                if (!s_Key2Pressed && s_ActiveWeapon != 1) {
                    s_ActiveWeapon = 1;
                    if (renderer) renderer->SetEquippedWeapon(1);
                    if (audio) audio->PlayWeaponSwitch();
                }
                s_Key2Pressed = true;
            } else { s_Key2Pressed = false; }

            if (glfwGetKey(window, GLFW_KEY_3) == GLFW_PRESS) {
                if (!s_Key3Pressed && s_ActiveWeapon != 2) {
                    s_ActiveWeapon = 2;
                    if (renderer) renderer->SetEquippedWeapon(2);
                    if (audio) audio->PlayWeaponSwitch();
                }
                s_Key3Pressed = true;
            } else { s_Key3Pressed = false; }

            if (glfwGetKey(window, GLFW_KEY_4) == GLFW_PRESS) {
                if (!s_Key4Pressed && s_ActiveWeapon != 3) {
                    s_ActiveWeapon = 3;
                    if (renderer) renderer->SetEquippedWeapon(3);
                    if (audio) audio->PlayWeaponSwitch();
                }
                s_Key4Pressed = true;
            } else { s_Key4Pressed = false; }
        }

        // In Survival mode Q toggles hard cover rather than firing weapon
        bool qKey = (!survival && glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS);

        bool wantsToFire = false;
        if (s_ActiveWeapon == 0) {
            wantsToFire = !backpackOpen && (lmb || qKey);
        } else {
            wantsToFire = !backpackOpen && (lmb || qKey) && !attackMouseWasPressed;
        }

        if (wantsToFire && s_WeaponFireCooldown <= 0.0f) {
            bool hasSurvivalAmmo = true;
            if (survival) {
                auto& inv = survival->GetInventoryMutable();
                int* ammoPtr = &inv.RevolverAmmo;
                if (s_ActiveWeapon == 1) ammoPtr = &inv.ShotgunAmmo;
                else if (s_ActiveWeapon == 3) ammoPtr = &inv.HuntingRifleAmmo;
                if (*ammoPtr <= 0) {
                    hasSurvivalAmmo = false;
                    s_WeaponFireCooldown = 0.25f;
                    if (audio) audio->PlayDryFire();
                } else {
                    (*ammoPtr)--;
                }
            }
            if (!hasSurvivalAmmo) {
                attackMouseWasPressed = true;
            } else {
            attackMouseWasPressed = true;

            float fireInterval = 0.095f;
            float cameraTrauma = 0.16f;
            float pitchKick = 0.85f;
            float yawJitter = 0.35f;
            int pelletCount = 1;
            float baseSpread = 0.010f;
            float baseDamage = 48.0f;
            float knockbackImpulse = 20.0f;
            float flashScale = 1.0f;

            if (s_ActiveWeapon == 1) {
                fireInterval = 0.72f;
                cameraTrauma = 0.44f;
                pitchKick = 3.2f;
                yawJitter = 0.90f;
                pelletCount = 8;
                baseSpread = 0.065f;
                baseDamage = 28.0f;
                knockbackImpulse = 45.0f;
                flashScale = 1.7f;
            } else if (s_ActiveWeapon == 2) {
                fireInterval = 0.18f;
                cameraTrauma = 0.20f;
                pitchKick = 1.35f;
                yawJitter = 0.25f;
                pelletCount = 1;
                baseSpread = 0.016f;
                baseDamage = 72.0f;
                knockbackImpulse = 16.0f;
                flashScale = 0.9f;
            } else if (s_ActiveWeapon == 3) {
                fireInterval = 0.85f;
                cameraTrauma = 0.55f;
                pitchKick = 4.2f;
                yawJitter = 0.45f;
                pelletCount = 1;
                baseSpread = 0.002f;
                baseDamage = 220.0f;
                knockbackImpulse = 80.0f;
                flashScale = 2.2f;
            }

            s_WeaponFireCooldown = fireInterval;

            if (renderer && renderer->GetCharacter()) {
                renderer->GetCharacter()->TriggerAttack();
                renderer->GetCharacter()->TriggerGunFire(0.42f);
            }

            if (audio) {
                audio->PlayGunshot(s_ActiveWeapon, camera.GetPosition());
            }

            if (renderer && renderer->GetParticleSystem()) {
                Vec3 muzzlePos = camera.GetPlayerPosition() + camera.GetFront() * 0.9f + camera.GetRight() * 0.28f + Vec3(0.0f, 0.22f, 0.0f);
                if (renderer->GetCharacter()) {
                    muzzlePos = renderer->GetCharacter()->GetMuzzlePosition();
                }
                renderer->GetParticleSystem()->SpawnMuzzleFlash(muzzlePos, camera.GetFront(), flashScale);
            }

            camera.AddTrauma(cameraTrauma);
            float randomYawKick = ((static_cast<float>(rand()) / static_cast<float>(RAND_MAX)) * 2.0f - 1.0f) * yawJitter;
            camera.ApplyRecoilKick(pitchKick, randomYawKick);

            CombatSystem* combat = renderer ? renderer->GetCombatSystem() : nullptr;
            Vec3 rayOrigin = camera.GetPosition();

            for (int p = 0; p < pelletCount; ++p) {
                float spreadX = ((static_cast<float>(rand()) / static_cast<float>(RAND_MAX)) * 2.0f - 1.0f) * baseSpread;
                float spreadY = ((static_cast<float>(rand()) / static_cast<float>(RAND_MAX)) * 2.0f - 1.0f) * baseSpread;
                Vec3 rayDir = (camera.GetFront() + camera.GetRight() * spreadX + camera.GetUp() * spreadY).Normalized();

                float closestDist = 200.0f;
                Vec3 hitPoint = rayOrigin + rayDir * 200.0f;
                Vec3 hitNormal = rayDir * -1.0f;
                bool hitSomething = false;
                bool hitEntityOrBoss = false;

                if (scene) {
                    for (auto& entity : scene->GetEntities()) {
                        if (!entity.Tag.Active) continue;

                        if ((entity.HasMesh || entity.HasSkeletalMesh) && entity.HasCollider) {
                            Vec3 entPos = scene->GetWorldPosition(entity.ID);
                            Vec3 minBound = entPos - entity.Transform.Scale * 0.5f;
                            Vec3 maxBound = entPos + entity.Transform.Scale * 0.5f;
                            if (entity.HasSkeletalMesh) {
                                minBound = {entPos.x - 0.45f, entPos.y, entPos.z - 0.45f};
                                maxBound = {entPos.x + 0.45f, entPos.y + 1.88f, entPos.z + 0.45f};
                            }

                            float tMin = 0.0f;
                            float tMax = closestDist;
                            for (int a = 0; a < 3; ++a) {
                                float o = (&rayOrigin.x)[a];
                                float d = (&rayDir.x)[a];
                                float minVal = (&minBound.x)[a];
                                float maxVal = (&maxBound.x)[a];

                                if (std::abs(d) < 1e-6f) {
                                    if (o < minVal || o > maxVal) { tMin = 1e9f; break; }
                                } else {
                                    float invD = 1.0f / d;
                                    float t0 = (minVal - o) * invD;
                                    float t1 = (maxVal - o) * invD;
                                    if (invD < 0.0f) std::swap(t0, t1);
                                    tMin = std::max(tMin, t0);
                                    tMax = std::min(tMax, t1);
                                    if (tMax < tMin) { tMin = 1e9f; break; }
                                }
                            }

                            if (tMin > 0.05f && tMin < closestDist) {
                                closestDist = tMin;
                                hitPoint = rayOrigin + rayDir * tMin;
                                hitSomething = true;
                                hitEntityOrBoss = true;

                                if (entity.HasSkeletalMesh && entity.HasAIController) {
                                    bool isHeadshot = (hitPoint.y - entPos.y) > 1.45f;
                                    float finalDmg = baseDamage * (isHeadshot ? 2.2f : 1.0f);
                                    entity.Health = std::max(0.0f, entity.Health - finalDmg);
                                    entity.AIController.HitFlinchTimer = 0.35f;
                                    if (combat) {
                                        combat->SpawnDamageNumber(hitPoint, static_cast<int>(finalDmg), isHeadshot,
                                                                  isHeadshot ? SpellElement::SolarGold : SpellElement::CyberArcane);
                                    }
                                    if (audio) audio->PlayDummyHit(hitPoint, isHeadshot);
                                } else if (entity.HasInteractive && entity.Interactive.Type == InteractiveType::TargetDummy) {
                                    if (combat) combat->OnEntityHit(entity, hitPoint, -rayDir, rayDir, SpellElement::CyberArcane, renderer ? renderer->GetParticleSystem() : nullptr, audio, &camera);
                                    if (audio) audio->PlayDummyHit(hitPoint, true);
                                } else if (entity.HasInteractive && entity.Interactive.Type == InteractiveType::DestructibleUrn) {
                                    if (combat) combat->SpawnUrnShatter(hitPoint, rayDir, PBRMaterialType::RelicCyberGold, renderer ? renderer->GetParticleSystem() : nullptr, audio, &camera);
                                } else {
                                    if (combat) combat->SpawnDamageNumber(hitPoint, static_cast<int>(baseDamage), false, SpellElement::CyberArcane);
                                }
                            }
                        }
                    }
                }

                if (renderer && renderer->GetBattleRoyale() && renderer->GetBattleRoyale()->IsEnabled()) {
                    if (renderer->GetBattleRoyale()->CheckBulletHit(rayOrigin, rayDir, closestDist, baseDamage, s_ActiveWeapon, hitPoint, hitNormal, combat, renderer->GetParticleSystem(), audio, &camera)) {
                        closestDist = (hitPoint - rayOrigin).Length();
                        hitSomething = true;
                        hitEntityOrBoss = true;
                    }
                }

                if (!hitEntityOrBoss && survival) {
                    if (survival->CheckBulletHit(rayOrigin, rayDir, closestDist, baseDamage, s_ActiveWeapon, hitPoint, hitNormal, combat, renderer->GetParticleSystem(), audio, &camera)) {
                        closestDist = (hitPoint - rayOrigin).Length();
                        hitSomething = true;
                        hitEntityOrBoss = true;
                    }
                }

                if (!hitEntityOrBoss && renderer && renderer->GetRogueGuardian() && renderer->GetRogueGuardian()->IsEnabled() && combat) {
                    RogueGuardian* guardian = renderer->GetRogueGuardian();
                    if (guardian->GetState() != GuardianAIState::Dead) {
                        Vec3 bossPos = guardian->GetPosition() + Vec3(0.0f, 1.6f, 0.0f);
                        Vec3 toBoss = bossPos - rayOrigin;
                        float projDist = Vec3::Dot(toBoss, rayDir);
                        if (projDist > 0.5f && projDist < closestDist) {
                            Vec3 closestRayPt = rayOrigin + rayDir * projDist;
                            float radialDist = (closestRayPt - bossPos).Length();
                            if (radialDist < 1.35f) {
                                closestDist = projDist;
                                hitPoint = closestRayPt;
                                hitSomething = true;
                                hitEntityOrBoss = true;
                                bool isCrit = (closestRayPt.y > (bossPos.y + 0.85f));
                                float dmg = baseDamage * (isCrit ? 1.85f : 1.0f);
                                guardian->TakeDamage(dmg, isCrit, SpellElement::SolarGold, hitPoint, rayDir, combat, renderer ? renderer->GetParticleSystem() : nullptr, audio, &camera);
                            }
                        }
                    }
                }

                if (closestDist > 190.0f) {
                    float tGround = (-0.5f - rayOrigin.y) / rayDir.y;
                    if (tGround > 0.0f && tGround < 150.0f) {
                        closestDist = tGround;
                        hitPoint = rayOrigin + rayDir * tGround;
                        hitNormal = Vec3(0.0f, 1.0f, 0.0f);
                        hitSomething = true;
                    }
                }

                if (hitSomething) {
                    if (renderer && renderer->GetParticleSystem()) {
                        renderer->GetParticleSystem()->SpawnBulletImpact(hitPoint, hitNormal, true);
                    }

                    if (hitEntityOrBoss) {
                        if (audio) audio->PlayHitmarker();
                        if (renderer) renderer->TriggerHitmarker();
                    } else {
                        if (audio && p == 0) audio->PlayWeaponRicochet(hitPoint);
                    }
                }
            }
            }
        } else if (!lmb && !qKey) {
            attackMouseWasPressed = false;
        }

        const bool weaponAim = scene && scene->AreWeaponsEnabled();
        camera.SetAiming(weaponAim && rmb);
    }

    void Window::ProcessInput(float deltaTime, Renderer3D* renderer, AudioEngine* audio, Scene* scene, EditorLayer* editor, ScriptEngine* scripts) {
        if (!m_Window || !m_ActiveCamera) return;
        Camera3D& camera = *m_ActiveCamera;

        // While the Project Browser or Splash Screen is active, let ImGui own 100% of mouse and keyboard input
        if (editor && (editor->IsProjectManagerOpen() || editor->IsSplashScreenActive())) {
            if (s_RightMouseDown) {
                s_RightMouseDown = false;
                glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            }
            if (s_CursorCaptured) {
                SetCursorCaptured(false);
            }
            return;
        }

        static bool s_TpConfigLoaded = false;
        if (!s_TpConfigLoaded) {
            camera.LoadConfig();
            s_TpConfigLoaded = true;
        }
        camera.PollConfigReload(deltaTime);

        const bool isStandalone = (editor && editor->IsStandaloneMode());
        const bool scriptOwnsEsc = (scene && scene->IsPlaying() && scene->ShouldCaptureEscInPlay());
        static bool escKeyWasPressed = false;
        if (!scriptOwnsEsc && glfwGetKey(m_Window, GLFW_KEY_ESCAPE) == GLFW_PRESS) {
            if (!escKeyWasPressed) {
                if (renderer && renderer->GetSurvivalSystem() && renderer->GetSurvivalSystem()->IsStoryNoteOpen()) {
                    renderer->GetSurvivalSystem()->CloseStoryNote();
                    escKeyWasPressed = true;
                } else {
                const bool playing = scene && (scene->IsPlaying() || scene->GetState() == SceneState::Pause);
                if (editor && editor->IsMainMenuOpen()) {
                    // Standalone Main Menu is active, do nothing on ESC
                } else if (!isStandalone && playing && scene) {
                    scene->SetState(SceneState::Edit);
                    scene->RestorePlaySnapshot();
                    camera.SetFlyMode(true);
                    camera.SetThirdPerson(false);
                    SetCursorCaptured(false);
                    if (editor) {
                        editor->SetPauseMenu(false);
                        editor->SetVisible(true);
                        editor->SetEditorMode(0); // Selection Mode
                        editor->ShowStatusMessage("Stopped Play -> Selection Mode (ESC)");
                        editor->AddLog("INFO", "Exited Play Mode to Selection Mode (ESC)", ImVec4(0.35f, 0.85f, 1.0f, 1.0f));
                    }
                } else if (!isStandalone && editor && !editor->IsVisible()) {
                    editor->SetPauseMenu(false);
                    editor->SetVisible(true);
                    editor->SetEditorMode(0); // Selection Mode
                    SetCursorCaptured(false);
                    camera.SetFlyMode(true);
                    camera.SetThirdPerson(false);
                    editor->ShowStatusMessage("Returned to Selection Mode (ESC)");
                } else if (editor && (playing || !editor->IsVisible())) {
                    editor->TogglePauseMenu();
                    if (editor->IsPauseMenuOpen()) {
                        SetCursorCaptured(false);
                    } else {
                        SetCursorCaptured(true);
                    }
                } else if (editor && editor->IsVisible()) {
                    ImGui::ClearActiveID();
                    ImGui::SetWindowFocus(nullptr);
                    if (editor->IsProjectPreferencesOpen()) {
                        editor->CloseProjectPreferences();
                    } else if (editor->GetSelectedEntityID() != 0) {
                        editor->SetSelectedEntityID(0);
                        editor->ShowStatusMessage("Deselected Actor (ESC)");
                    }
                }
                }
                escKeyWasPressed = true;
            }
        } else {
            escKeyWasPressed = false;
        }
        static bool f10WasPressed = false;
        if (!isStandalone && glfwGetKey(m_Window, GLFW_KEY_F10) == GLFW_PRESS) {
            if (!f10WasPressed && editor) {
                editor->ToggleVisibility();
                if (editor->IsVisible()) {
                    editor->SetPauseMenu(false);
                    SetCursorCaptured(false);
                    if (scene) scene->SetState(SceneState::Edit);
                    camera.SetFlyMode(true);
                    camera.SetThirdPerson(false);
                }
                f10WasPressed = true;
            }
        } else {
            f10WasPressed = false;
        }

        static bool f8WasPressed = false;
        const bool shiftHeldForF8 = (glfwGetKey(m_Window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
                                     glfwGetKey(m_Window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS);
        if (glfwGetKey(m_Window, GLFW_KEY_F8) == GLFW_PRESS && shiftHeldForF8) {
            if (!f8WasPressed && editor) {
                editor->ToggleProjectPreferences();
                if (editor->IsProjectPreferencesOpen()) {
                    SetCursorCaptured(false);
                }
                f8WasPressed = true;
            }
        } else {
            f8WasPressed = false;
        }

        bool altPressed = (glfwGetKey(m_Window, GLFW_KEY_LEFT_ALT) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_RIGHT_ALT) == GLFW_PRESS);
        static bool playKeyWasPressed = false;
        if (!isStandalone && ((altPressed && glfwGetKey(m_Window, GLFW_KEY_P) == GLFW_PRESS) || glfwGetKey(m_Window, GLFW_KEY_F5) == GLFW_PRESS)) {
            if (!playKeyWasPressed && scene) {
                if (scene->IsPlaying()) {
                    scene->SetState(SceneState::Edit);
                    scene->RestorePlaySnapshot();
                    camera.SetFlyMode(true);
                    camera.SetThirdPerson(false);
                    SetCursorCaptured(false);
                    if (editor) {
                        editor->SetPauseMenu(false);
                        editor->SetVisible(true);
                        editor->SetEditorMode(0);
                        editor->ShowStatusMessage("Stopped Gameplay -> Selection Mode");
                        editor->AddLog("INFO", "Stopped Gameplay Test (Scene Restored to Selection Mode)", ImVec4(0.95f, 0.85f, 0.35f, 1.0f));
                    }
                } else {
                    if (!scene->HasPlaySnapshot()) scene->SavePlaySnapshot();
                    scene->SetState(SceneState::Play);
                    VisualFlowSystem::OnStart(*scene);
                    camera.SetFlyMode(false);
                    const bool isFP = scene && (scene->IsFirstPerson() || scene->GetGameplayMode() == GameplayMode::FirstPerson);
                    camera.SetThirdPerson(!isFP);
                    const Vec3 spawnFeet = renderer ? renderer->PreparePlayPhysicsAndSpawn(scene) : Vec3{0.0f, 0.0f, 0.0f};
                    camera.SetPlayerFeetPosition(spawnFeet);
                    SetCursorCaptured(true);
                    if (editor) {
                        editor->ShowStatusMessage("Play Mode Active (WASD/Arrows to Move, Space: Jump, Tab/Esc: Stop)");
                        editor->AddLog("INFO", "Started Gameplay Test (PIE Session Active)", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                    }
                }
                playKeyWasPressed = true;
            }
        } else {
            playKeyWasPressed = false;
        }

        static bool f11WasPressed = false;
        if (glfwGetKey(m_Window, GLFW_KEY_F11) == GLFW_PRESS) {
            if (!f11WasPressed) {
                if (editor) {
                    editor->ToggleFullscreen();
                } else {
                    ToggleFullscreen();
                }
                f11WasPressed = true;
            }
        } else {
            f11WasPressed = false;
        }

        static bool f12WasPressed = false;
        if (glfwGetKey(m_Window, GLFW_KEY_F12) == GLFW_PRESS) {
            if (!f12WasPressed) {
                if (Hela::RHI::RenderDocCapture::Get().TriggerCapture()) {
                    if (editor) {
                        editor->ShowStatusMessage("RenderDoc GPU Frame Capture Queued (F12)");
                        editor->AddLog("OK", "Triggered RenderDoc GPU Frame Capture (F12)", ImVec4(0.35f, 0.95f, 0.55f, 1.0f));
                    }
                } else if (editor) {
                    editor->ShowStatusMessage("RenderDoc not attached (launch under RenderDoc to capture GPU frames)");
                }
                f12WasPressed = true;
            }
        } else {
            f12WasPressed = false;
        }

        static bool shiftF1WasPressed = false;
        bool shiftHeld = (glfwGetKey(m_Window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS);
        if (!isStandalone && scene && scene->IsPlaying() && shiftHeld && glfwGetKey(m_Window, GLFW_KEY_F1) == GLFW_PRESS) {
            if (!shiftF1WasPressed) {
                SetCursorCaptured(false);
                if (editor) editor->ShowStatusMessage("Cursor Unlocked (Shift+F1) - Click Viewport to Resume Game Control");
                shiftF1WasPressed = true;
            }
        } else {
            shiftF1WasPressed = false;
        }

        static bool toggleEditorWasPressed = false;
        const bool tabCapturedByGame = (scene && scene->IsPlaying() && scene->ShouldCaptureTabInPlay());
        if (!isStandalone && !shiftHeld &&
            ((!tabCapturedByGame && glfwGetKey(m_Window, GLFW_KEY_TAB) == GLFW_PRESS) ||
             glfwGetKey(m_Window, GLFW_KEY_F1) == GLFW_PRESS)) {
            if (!toggleEditorWasPressed) {
                if (editor && scene) {
                    if (scene->IsPlaying()) {
                        scene->SetState(SceneState::Edit);
                        scene->RestorePlaySnapshot();
                        camera.SetFlyMode(true);
                        camera.SetThirdPerson(false);
                        SetCursorCaptured(false);
                        editor->SetPauseMenu(false);
                        editor->SetVisible(true);
                        editor->SetEditorMode(0);
                        editor->ShowStatusMessage("Switched to Selection Mode (Tab or F5 to Play, Hold RMB+WASD or Arrows to Fly)");
                    } else {
                        if (!scene->HasPlaySnapshot()) scene->SavePlaySnapshot();
                        scene->SetState(SceneState::Play);
                        VisualFlowSystem::OnStart(*scene);
                        camera.SetFlyMode(false);
                        const bool isFP = scene && (scene->IsFirstPerson() || scene->GetGameplayMode() == GameplayMode::FirstPerson);
                        camera.SetThirdPerson(!isFP);
                        const Vec3 spawnFeet = renderer ? renderer->PreparePlayPhysicsAndSpawn(scene) : Vec3{0.0f, 0.0f, 0.0f};
                        camera.SetPlayerFeetPosition(spawnFeet);
                        SetCursorCaptured(true);
                        editor->SetVisible(true);
                        editor->ShowStatusMessage("Play Mode Active (WASD/Arrows: Move, Space: Jump, Tab/Esc: Stop)");
                    }
                }
                toggleEditorWasPressed = true;
            }
        } else {
            toggleEditorWasPressed = false;
        }

        if (scene && scene->GetState() == SceneState::Edit) {
            ImGuiIO& io = ImGui::GetIO();
            bool rmbPressed = (glfwGetMouseButton(m_Window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS);
            bool lmbPressed = (glfwGetMouseButton(m_Window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS);
            bool mmbPressed = (glfwGetMouseButton(m_Window, GLFW_MOUSE_BUTTON_MIDDLE) == GLFW_PRESS);

            // Never intercept clicks or clear ImGui focus if the user is interacting with an ImGui window or widget
            bool isOverImGui = io.WantCaptureMouse || ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow) || ImGui::IsAnyItemHovered() || ImGui::IsAnyItemActive();
            bool inViewport = (editor ? editor->IsViewportHovered() : true) && !isOverImGui;

            if (!isOverImGui && (rmbPressed || (inViewport && (lmbPressed || mmbPressed)))) {
                ImGui::ClearActiveID();
                ImGui::SetWindowFocus(nullptr);
            }

            if (rmbPressed && !isOverImGui) {
                if (!s_RightMouseDown) {
                    s_RightMouseDown = true;
                    glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                    s_FirstMouse = true;
                    ImGui::ClearActiveID();
                    ImGui::SetWindowFocus(nullptr);
                }
            } else if (!rmbPressed && s_RightMouseDown) {
                s_RightMouseDown = false;
                glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                s_FirstMouse = true;
            }

            s_LeftMouseDown = false;

            if (mmbPressed && inViewport) {
                s_MiddleMouseDown = true;
            } else if (!mmbPressed) {
                s_MiddleMouseDown = false;
            }

            if ((inViewport || s_RightMouseDown) && io.MouseWheel != 0.0f) {
                if (s_RightMouseDown) {
                    if (editor) {
                        editor->AdjustCameraFlySpeedScroll(io.MouseWheel);
                    }
                } else if (!io.WantCaptureMouse) {
                    float flySpeed = editor ? editor->GetCameraFlySpeed() : 1.0f;
                    camera.SetPosition(camera.GetPosition() + camera.GetFront() * (io.MouseWheel * 1.5f * flySpeed));
                }
            }

            if (s_RightMouseDown) {
                float flySpeed = editor ? editor->GetCameraFlySpeed() : 1.0f;
                float vertDelta = 8.0f * flySpeed * deltaTime;
                if (glfwGetKey(m_Window, GLFW_KEY_E) == GLFW_PRESS) {
                    camera.SetPosition(camera.GetPosition() + Vec3(0.0f, vertDelta, 0.0f));
                }
                if (glfwGetKey(m_Window, GLFW_KEY_Q) == GLFW_PRESS) {
                    camera.SetPosition(camera.GetPosition() - Vec3(0.0f, vertDelta, 0.0f));
                }
            }

            if (s_RightMouseDown && editor) {
                if (glfwGetKey(m_Window, GLFW_KEY_1) == GLFW_PRESS) editor->SetCameraSpeedPreset(1);
                else if (glfwGetKey(m_Window, GLFW_KEY_2) == GLFW_PRESS) editor->SetCameraSpeedPreset(2);
                else if (glfwGetKey(m_Window, GLFW_KEY_3) == GLFW_PRESS) editor->SetCameraSpeedPreset(3);
                else if (glfwGetKey(m_Window, GLFW_KEY_4) == GLFW_PRESS) editor->SetCameraSpeedPreset(4);
                else if (glfwGetKey(m_Window, GLFW_KEY_5) == GLFW_PRESS) editor->SetCameraSpeedPreset(5);
                else if (glfwGetKey(m_Window, GLFW_KEY_6) == GLFW_PRESS) editor->SetCameraSpeedPreset(6);
                else if (glfwGetKey(m_Window, GLFW_KEY_7) == GLFW_PRESS) editor->SetCameraSpeedPreset(7);
                else if (glfwGetKey(m_Window, GLFW_KEY_8) == GLFW_PRESS) editor->SetCameraSpeedPreset(8);
            }
        }

        ImGuiIO& io = ImGui::GetIO();

        static SceneState s_LastSceneState = SceneState::Edit;
        SceneState curSceneState = scene ? scene->GetState() : SceneState::Edit;
        if (curSceneState != s_LastSceneState) {
            if (curSceneState == SceneState::Play) {
                camera.SetFlyMode(false);
                const bool isFP = scene && (scene->IsFirstPerson() || scene->GetGameplayMode() == GameplayMode::FirstPerson);
                camera.SetThirdPerson(!isFP);

                const Vec3 spawnFeet = renderer ? renderer->PreparePlayPhysicsAndSpawn(scene) : Vec3{0.0f, 0.0f, 0.0f};
                camera.SetPlayerFeetPosition(spawnFeet);

                if (renderer && renderer->GetPhysicsEngine()) {
                    if (!renderer->GetPhysicsEngine()->HasCharacterVirtual()) {
                        renderer->GetPhysicsEngine()->InitCharacterVirtual(spawnFeet);
                    } else {
                        renderer->GetPhysicsEngine()->SetCharacterVirtualFeetPosition(spawnFeet);
                    }
                }
                if (renderer && renderer->GetMotionMatching()) {
                    renderer->GetMotionMatching()->SetEnabled(true);
                    renderer->GetMotionMatching()->TeleportMotorica(spawnFeet);
                }

                SetCursorCaptured(true);
                ImGui::ClearActiveID();
                ImGui::SetWindowFocus(nullptr);
            } else {
                camera.SetFlyMode(true);
                camera.SetThirdPerson(false);
                SetCursorCaptured(false);
                ImGui::ClearActiveID();
                ImGui::SetWindowFocus(nullptr);
            }
            s_LastSceneState = curSceneState;
        }

        if (scene && !scene->IsPlaying() && s_CursorCaptured && !s_RightMouseDown) {
            SetCursorCaptured(false);
        }

        static bool s_PrevScriptCursorVis = false;
        const bool curScriptCursorVis = (scene && scene->IsPlaying() && scene->IsCursorVisible());
        if (curScriptCursorVis && s_CursorCaptured) {
            SetCursorCaptured(false);
        } else if (s_PrevScriptCursorVis && !curScriptCursorVis && scene && scene->IsPlaying() &&
                   (!editor || (!editor->IsPauseMenuOpen() && !editor->IsMainMenuOpen() && !editor->IsOptionsMenuOpen() && !editor->IsProjectPreferencesOpen()))) {
            SetCursorCaptured(true);
            ResetFirstMouse();
            ImGui::ClearActiveID();
            ImGui::SetWindowFocus(nullptr);
        }
        s_PrevScriptCursorVis = curScriptCursorVis;

        if (editor && (editor->IsPauseMenuOpen() || editor->IsMainMenuOpen() || editor->IsOptionsMenuOpen() || editor->IsProjectPreferencesOpen())) {
            return;
        }

        bool isOverAnyUi = io.WantCaptureMouse || ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow) || ImGui::IsAnyItemHovered() || ImGui::IsAnyItemActive();
        bool inViewport = (editor ? editor->IsViewportHovered() : true) && !isOverAnyUi;
        bool isTypingInField = (!scene || !scene->IsPlaying()) && !s_RightMouseDown && !s_CursorCaptured &&
                               !inViewport && (editor && editor->IsVisible() && io.WantTextInput);

        if (scene && scene->IsPlaying() && !scene->IsCursorVisible() && (!editor || (!editor->IsPauseMenuOpen() && !editor->IsMainMenuOpen() && !editor->IsOptionsMenuOpen() && !editor->IsProjectPreferencesOpen())) && !s_CursorCaptured) {
            bool overViewport = (editor ? editor->IsViewportHovered() : true) && !isOverAnyUi;
            bool lmb = (glfwGetMouseButton(m_Window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS);
            bool rmb = (glfwGetMouseButton(m_Window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS);
            bool mmb = (glfwGetMouseButton(m_Window, GLFW_MOUSE_BUTTON_MIDDLE) == GLFW_PRESS);
            bool moveKeyPressed = (glfwGetKey(m_Window, GLFW_KEY_W) == GLFW_PRESS ||
                                   glfwGetKey(m_Window, GLFW_KEY_A) == GLFW_PRESS ||
                                   glfwGetKey(m_Window, GLFW_KEY_S) == GLFW_PRESS ||
                                   glfwGetKey(m_Window, GLFW_KEY_D) == GLFW_PRESS ||
                                   glfwGetKey(m_Window, GLFW_KEY_UP) == GLFW_PRESS ||
                                   glfwGetKey(m_Window, GLFW_KEY_DOWN) == GLFW_PRESS ||
                                   glfwGetKey(m_Window, GLFW_KEY_LEFT) == GLFW_PRESS ||
                                   glfwGetKey(m_Window, GLFW_KEY_RIGHT) == GLFW_PRESS);
            if (!isOverAnyUi && overViewport && (lmb || rmb || mmb || moveKeyPressed)) {
                SetCursorCaptured(true);
                ImGui::ClearActiveID();
                ImGui::SetWindowFocus(nullptr);
            }
        }

        const bool showcaseControls = (!scene || scene->UseDefaultShowcaseControls());

        const bool cutsceneActive = (editor && editor->GetCinematicSequencer() && editor->GetCinematicSequencer()->IsActive());
        SurvivalSystem* activeSurvival = (renderer && renderer->GetSurvivalSystem() && renderer->GetSurvivalSystem()->IsEnabled())
            ? renderer->GetSurvivalSystem() : nullptr;

        if (s_CursorCaptured && scene && scene->IsPlaying() && showcaseControls && !cutsceneActive) {
            ProcessGameplayCombatInput(m_Window, deltaTime, renderer, audio, scene, camera);
        } else if (cutsceneActive) {
            camera.SetAiming(false);
        }

        if (scene && scene->IsPlaying() && showcaseControls && !cutsceneActive) {
            static bool f3KeyWasPressed = false;
            if (glfwGetKey(m_Window, GLFW_KEY_F3) == GLFW_PRESS) {
                if (!f3KeyWasPressed) {
                    camera.ToggleFlyMode();
                    f3KeyWasPressed = true;
                }
            } else {
                f3KeyWasPressed = false;
            }
        }

        const bool inputFrozen = camera.IsInputFrozen() || camera.IsCutsceneCameraActive();
        if (scene && scene->IsPlaying() && !cutsceneActive && !camera.IsFlyMode() && !inputFrozen) {
            // Survival Mode (TLOU) dedicated tactical stealth, crafting, throwables & takedowns
            if (activeSurvival) {
                CombatSystem* combatSys = renderer ? renderer->GetCombatSystem() : nullptr;
                ParticleSystem* particles = renderer ? renderer->GetParticleSystem() : nullptr;
                static bool survR = false;
                if (combatSys && combatSys->IsPlayerDead()) {
                    bool rNow = (glfwGetKey(m_Window, GLFW_KEY_R) == GLFW_PRESS);
                    if (rNow && !survR) {
                        ScriptEngine::LoadCheckpoint(scene, nullptr, nullptr, activeSurvival);
                        combatSys->HealPlayer(100.0f);
                    }
                    survR = rNow;
                } else {
                    survR = false;
                }

                static bool survC = false, survQ = false, survL = false, survX = false, survB = false;
                static bool survH = false, survV = false, survF = false, survG = false, survAlt = false;
                static bool survCraft1 = false, survCraft2 = false, survCraft3 = false, survCraft4 = false, survCraft5 = false;

                auto edgePress = [&](int key, bool& prev) {
                    bool cur = (glfwGetKey(m_Window, key) == GLFW_PRESS);
                    bool trig = cur && !prev;
                    prev = cur;
                    return trig;
                };

                if (edgePress(GLFW_KEY_C, survC)) activeSurvival->ToggleCrouch(camera);
                if (edgePress(GLFW_KEY_Q, survQ)) activeSurvival->ToggleCover(camera);
                if (edgePress(GLFW_KEY_L, survL)) activeSurvival->ToggleFlashlight();
                if (edgePress(GLFW_KEY_X, survX)) activeSurvival->ToggleListenMode(!activeSurvival->IsListenModeActive());
                if (edgePress(GLFW_KEY_B, survB)) activeSurvival->ToggleBackpack();
                if (edgePress(GLFW_KEY_H, survH)) activeSurvival->UseHealthKit(combatSys, audio);
                if (edgePress(GLFW_KEY_V, survV)) activeSurvival->TriggerMeleeAttack(camera, combatSys, particles, audio);
                if (edgePress(GLFW_KEY_F, survF)) {
                    if (activeSurvival->IsGrappledByStalker()) activeSurvival->TriggerCounterShiv(combatSys, particles, audio);
                }
                if (edgePress(GLFW_KEY_LEFT_ALT, survAlt)) activeSurvival->TriggerDodge(camera);

                if (edgePress(GLFW_KEY_G, survG)) {
                    bool shiftDown = (glfwGetKey(m_Window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
                                      glfwGetKey(m_Window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS);
                    if ((shiftDown || activeSurvival->GetInventory().Molotovs == 0) && activeSurvival->GetInventory().NailBombs > 0) {
                        activeSurvival->ThrowNailBomb(camera.GetPlayerPosition(), camera.GetFront(), audio);
                    } else {
                        activeSurvival->StartAimingThrow();
                        activeSurvival->ReleaseThrow(camera, audio);
                    }
                }

                if (activeSurvival->IsBackpackOpen()) {
                    if (edgePress(GLFW_KEY_1, survCraft1)) activeSurvival->Craft(CraftableItem::HealthKit, audio);
                    if (edgePress(GLFW_KEY_2, survCraft2)) activeSurvival->Craft(CraftableItem::Shiv, audio);
                    if (edgePress(GLFW_KEY_3, survCraft3)) activeSurvival->Craft(CraftableItem::Molotov, audio);
                    if (edgePress(GLFW_KEY_4, survCraft4)) activeSurvival->Craft(CraftableItem::NailBomb, audio);
                    if (edgePress(GLFW_KEY_5, survCraft5)) activeSurvival->Craft(CraftableItem::UpgradedMelee, audio);
                } else {
                    survCraft1 = survCraft2 = survCraft3 = survCraft4 = survCraft5 = false;
                }
            }

            static bool interactKeyWasPressed = false;
            if (PlayerKeyBindings::IsCodePressed(m_Window, g_PlayerKeys.Interact)) {
                if (!interactKeyWasPressed) {
                    interactKeyWasPressed = true;
                    if (activeSurvival && activeSurvival->IsStoryNoteOpen()) {
                        activeSurvival->CloseStoryNote();
                    } else if (activeSurvival && activeSurvival->IsGrappledByStalker()) {
                        activeSurvival->TriggerCounterShiv(renderer ? renderer->GetCombatSystem() : nullptr,
                                                           renderer ? renderer->GetParticleSystem() : nullptr, audio);
                    } else {
                        bool handledTakedown = false;
                        if (activeSurvival) {
                            int beforeAlive = activeSurvival->GetAliveInfectedCount();
                            activeSurvival->TriggerStealthTakedown(camera, renderer ? renderer->GetCombatSystem() : nullptr,
                                                                   renderer ? renderer->GetParticleSystem() : nullptr, audio);
                            handledTakedown = (activeSurvival->GetAliveInfectedCount() < beforeAlive);
                        }
                        if (!handledTakedown && renderer) {
                            auto info = renderer->CheckPlayerInteraction(camera.GetPlayerPosition(), camera.GetFront());
                            if (info.CanInteract) {
                                renderer->TriggerPlayerInteraction(info, &camera);
                                if (info.EntityID != 0) {
                                    if (scripts) scripts->InvokeInteract(info.EntityID, &camera);
                                    VisualFlowSystem::OnInteract(*scene, info.EntityID, camera, audio, renderer ? renderer->GetParticleSystem() : nullptr);
                                }
                            }
                        }
                    }
                }
            } else {
                interactKeyWasPressed = false;
            }
        }

        float forwardInput = 0.0f;
        float rightInput = 0.0f;
        bool isSprinting = (PlayerKeyBindings::IsCodePressed(m_Window, g_PlayerKeys.Sprint) || glfwGetKey(m_Window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS);
        bool isSlowDown = (PlayerKeyBindings::IsCodePressed(m_Window, g_PlayerKeys.Crouch) || glfwGetKey(m_Window, GLFW_KEY_RIGHT_CONTROL) == GLFW_PRESS);
        bool flyUp = false;
        bool flyDown = false;

        // Poll Gamepad (Xbox, PlayStation, Generic GLFW Gamepad)
        GLFWgamepadstate gamepad;
        const bool hasGamepad = (glfwJoystickIsGamepad(GLFW_JOYSTICK_1) && glfwGetGamepadState(GLFW_JOYSTICK_1, &gamepad));
        if (hasGamepad && scene && scene->IsPlaying()) {
            float lx = gamepad.axes[GLFW_GAMEPAD_AXIS_LEFT_X];
            float ly = gamepad.axes[GLFW_GAMEPAD_AXIS_LEFT_Y];
            if (std::abs(lx) > 0.18f) rightInput += lx;
            if (std::abs(ly) > 0.18f) forwardInput -= ly;

            float rx = gamepad.axes[GLFW_GAMEPAD_AXIS_RIGHT_X];
            float ry = gamepad.axes[GLFW_GAMEPAD_AXIS_RIGHT_Y];
            if (std::abs(rx) > 0.18f || std::abs(ry) > 0.18f) {
                float stickSens = 650.0f * deltaTime;
                camera.ProcessMouseMovement(rx * stickSens, -ry * stickSens);
            }

            if (gamepad.buttons[GLFW_GAMEPAD_BUTTON_LEFT_THUMB] == GLFW_PRESS) isSprinting = true;
            if (gamepad.buttons[GLFW_GAMEPAD_BUTTON_B] == GLFW_PRESS) isSlowDown = true;
            if (gamepad.buttons[GLFW_GAMEPAD_BUTTON_RIGHT_BUMPER] == GLFW_PRESS) {
                static bool rbWasPressed = false;
                if (!rbWasPressed) {
                    if (renderer && renderer->GetCharacter()) renderer->GetCharacter()->CycleWeapon(1);
                    rbWasPressed = true;
                }
            } else {
                static bool rbWasPressed = false;
                rbWasPressed = false;
            }
        }

        if (scene && scene->IsPlaying() && !cutsceneActive) {
            if (!inputFrozen) {
                if (PlayerKeyBindings::IsCodePressed(m_Window, g_PlayerKeys.MoveForward) || glfwGetKey(m_Window, GLFW_KEY_UP) == GLFW_PRESS) forwardInput += 1.0f;
                if (PlayerKeyBindings::IsCodePressed(m_Window, g_PlayerKeys.MoveBackward) || glfwGetKey(m_Window, GLFW_KEY_DOWN) == GLFW_PRESS) forwardInput -= 1.0f;
                if (PlayerKeyBindings::IsCodePressed(m_Window, g_PlayerKeys.MoveRight) || glfwGetKey(m_Window, GLFW_KEY_RIGHT) == GLFW_PRESS) rightInput += 1.0f;
                if (PlayerKeyBindings::IsCodePressed(m_Window, g_PlayerKeys.MoveLeft) || glfwGetKey(m_Window, GLFW_KEY_LEFT) == GLFW_PRESS) rightInput -= 1.0f;

                // Stealth Crouch: supports custom Crouch keybind (including mouse side buttons!) + [C] toggle / [Ctrl] hold
                if (!activeSurvival && !camera.IsFlyMode()) {
                    static bool fpToggleWasPressed = false;
                    static bool fpCtrlWasHeld = false;
                    const bool customIsCtrl = (g_PlayerKeys.Crouch == GLFW_KEY_LEFT_CONTROL || g_PlayerKeys.Crouch == GLFW_KEY_RIGHT_CONTROL);
                    bool toggleNow = customIsCtrl
                        ? (glfwGetKey(m_Window, GLFW_KEY_C) == GLFW_PRESS)
                        : PlayerKeyBindings::IsCodePressed(m_Window, g_PlayerKeys.Crouch);
                    bool ctrlHold = customIsCtrl
                        ? (glfwGetKey(m_Window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_RIGHT_CONTROL) == GLFW_PRESS)
                        : false;
                    if (toggleNow && !fpToggleWasPressed) {
                        camera.SetCrouching(!camera.IsCrouching());
                    }
                    fpToggleWasPressed = toggleNow;
                    if (ctrlHold) {
                        camera.SetCrouching(true);
                    } else if (fpCtrlWasHeld) {
                        camera.SetCrouching(false);
                    }
                    fpCtrlWasHeld = ctrlHold;
                    if (isSprinting && camera.IsCrouching()) {
                        camera.SetCrouching(false);
                    }
                    if (camera.IsCrouching()) {
                        isSlowDown = true;
                        isSprinting = false;
                    }
                }
            } else {
                forwardInput = 0.0f;
                rightInput = 0.0f;
                isSprinting = false;
                isSlowDown = false;
            }

            if (activeSurvival) {
                if (activeSurvival->IsCrouching() || activeSurvival->IsInCover()) {
                    isSlowDown = true;
                    isSprinting = false;
                }
                if (std::abs(forwardInput) > 0.05f || std::abs(rightInput) > 0.05f) {
                    activeSurvival->RegisterPlayerMovementNoise(camera.GetPlayerPosition(), isSprinting ? 1.45f : (isSlowDown ? 0.25f : 0.75f));
                }
            }

            bool jumpTriggered = false;
            bool jumpHeld = false;
            static bool spaceWasPressed = false;
            static float s_JumpBufferTimer = 0.0f;
            const bool rawJumpDown = !inputFrozen && (
                PlayerKeyBindings::IsCodePressed(m_Window, g_PlayerKeys.Jump) ||
                glfwGetKey(m_Window, GLFW_KEY_KP_0) == GLFW_PRESS ||
                (hasGamepad && gamepad.buttons[GLFW_GAMEPAD_BUTTON_A] == GLFW_PRESS));
            jumpHeld = rawJumpDown && !camera.IsFlyMode();
            if (rawJumpDown) {
                if (!spaceWasPressed && !camera.IsFlyMode()) {
                    jumpTriggered = true;
                    s_JumpBufferTimer = std::max(0.02f, camera.GetConfig().JumpBufferTime);
                    camera.Jump();
                    if (renderer && renderer->GetCharacter()) {
                        renderer->GetCharacter()->TriggerJump();
                    }
                    spaceWasPressed = true;
                }
            } else {
                spaceWasPressed = false;
            }
            if (camera.IsFlyMode()) {
                s_JumpBufferTimer = 0.0f;
            } else if (!jumpTriggered && s_JumpBufferTimer > 0.0f) {
                s_JumpBufferTimer = std::max(0.0f, s_JumpBufferTimer - deltaTime);
            }

            // Combat roll and melee attack actions removed per locomotion-only configuration (Walk, Run, Jump only)

            if (showcaseControls) {
                static bool vKeyWasPressed = false;
                if (glfwGetKey(m_Window, GLFW_KEY_V) == GLFW_PRESS) {
                    if (!vKeyWasPressed) {
                        camera.ToggleViewMode();
                        if (editor) {
                            editor->ShowStatusMessage(camera.IsThirdPerson() ? "Switched to Third-Person Spring-Arm View (Manny Model)" : "Switched to First-Person Immersive View (Manny Arms/Shadows)");
                        }
                        vKeyWasPressed = true;
                    }
                } else {
                    vKeyWasPressed = false;
                }

                if (renderer && renderer->GetMotionMatching()) {
                    auto* mmCtrl = renderer->GetMotionMatching();
                    if (isSlowDown) {
                        if (forwardInput != 0.0f || rightInput != 0.0f) {
                            if (rightInput < -0.1f && forwardInput == 0.0f) mmCtrl->PlayMannyAction("crouched sneaking left", true);
                            else if (rightInput > 0.1f && forwardInput == 0.0f) mmCtrl->PlayMannyAction("crouched sneaking right", true);
                            else mmCtrl->PlayMannyAction("Crouch_Fwd_Loop", true);
                        } else {
                            mmCtrl->PlayMannyAction("Crouch_Idle_Loop", true);
                        }
                    } else if (mmCtrl->IsPlayingMannyAction()) {
                        const std::string& a = mmCtrl->GetActiveMannyAction();
                        if (a == "crouched sneaking left" || a == "crouched sneaking right" ||
                            a == "Crouch_Fwd_Loop" || a == "Crouch_Idle_Loop") {
                            mmCtrl->StopMannyAction(0.18f);
                        }
                    }
                }
            }

            if (const char* autoEnv = std::getenv("HELA_AUTOPLAY")) {
                if (autoEnv[0] != '\0' && autoEnv[0] != '0') {
                    static auto s_AutoStart = std::chrono::steady_clock::now();
                    static bool s_AutoJumpFired = false;
                    static int s_AutoPhase = -1;
                    const float t = std::chrono::duration<float>(
                        std::chrono::steady_clock::now() - s_AutoStart).count();

                    forwardInput = 0.0f;
                    rightInput = 0.0f;
                    isSprinting = false;
                    isSlowDown = false;
                    int phase = 0;
                    if (t < 1.0f) {
                        phase = 0;
                    } else if (t < 3.0f) {
                        phase = 1; forwardInput = 1.0f;
                    } else if (t < 5.0f) {
                        phase = 2; forwardInput = 1.0f; isSprinting = true;
                    } else if (t < 7.6f) {
                        phase = 3; forwardInput = 1.0f; isSprinting = true;
                        if (t >= 5.0f && !s_AutoJumpFired) {
                            jumpTriggered = true;
                            camera.Jump();
                            s_AutoJumpFired = true;
                        }
                    } else if (t < 9.0f) {
                        phase = 4;
                    } else if (t < 10.5f) {
                        phase = 5; forwardInput = 1.0f;
                    } else if (t < 12.0f) {
                        phase = 6;
                    } else if (t < 14.0f) {
                        phase = 7; forwardInput = 1.0f;
                    } else {
                        phase = 8;
                    }

                    if (phase != s_AutoPhase) {
                        s_AutoPhase = phase;
                        std::ostringstream autoLog;
                        autoLog << "AUTOPLAY phase=" << phase << " t=" << t
                                << " fwd=" << forwardInput << " sprint=" << (isSprinting ? 1 : 0)
                                << " jump=" << (jumpTriggered ? 1 : 0);
                        Logger::Log(LogLevel::Info, autoLog.str());
                    }
                }
            }

            if (scene) {
                camera.SetSceneColliders(scene->GetActiveColliders(true, true));
            }

            auto* physics = renderer ? renderer->GetPhysicsEngine() : nullptr;
            camera.SetSpringArmSweepCallback(
                physics ? +[](const Vec3& origin, const Vec3& dir, float maxDist, void* ud) -> float {
                    auto* phys = static_cast<PhysicsEngine*>(ud);
                    PhysicsRaycastHit hit;
                    if (phys && phys->SphereCastSolid(origin, dir, 0.14f, maxDist, hit, true)) {
                        return std::clamp(hit.Distance, 0.0f, maxDist);
                    }
                    return maxDist;
                } : nullptr,
                physics);
            auto* mm = renderer ? renderer->GetMotionMatching() : nullptr;
            const bool useMotorica = (mm && mm->IsEnabled() && mm->HasMotorica());
            if (physics && !camera.IsFlyMode()) {
                if (!physics->HasCharacterVirtual()) {
                    physics->InitCharacterVirtual(camera.GetPlayerPosition());
                    (void)camera.ConsumeTeleportPending();
                    if (useMotorica) mm->TeleportMotorica(camera.GetPlayerPosition());
                } else if (camera.ConsumeTeleportPending()) {
                    physics->SetCharacterVirtualFeetPosition(camera.GetPlayerPosition());
                    if (useMotorica) mm->TeleportMotorica(camera.GetPlayerPosition());
                }
                Vec3 pendingImp = camera.ConsumePendingImpulse();
                if (pendingImp.LengthSquared() > 1e-6f) {
                    physics->ApplyCharacterVirtualImpulse(pendingImp);
                }

                Vec3 flatFront = {camera.GetFront().x, 0.0f, camera.GetFront().z};
                if (flatFront.LengthSquared() > 0.001f) flatFront = flatFront.Normalized();
                Vec3 flatRight = {camera.GetRight().x, 0.0f, camera.GetRight().z};
                if (flatRight.LengthSquared() > 0.001f) flatRight = flatRight.Normalized();

                Vec3 moveDir = flatFront * forwardInput + flatRight * rightInput;
                if (moveDir.LengthSquared() > 0.001f) moveDir = moveDir.Normalized();
                const bool hasMoveInput = (forwardInput != 0.0f || rightInput != 0.0f) && moveDir.LengthSquared() > 0.001f;

                const ThirdPersonConfig& tpCfg = camera.GetConfig();
                PhysicsEngine::CharacterJumpSettings jumpCfg;
                jumpCfg.JumpVelocity        = tpCfg.JumpForce;
                jumpCfg.BaseGravityY        = tpCfg.Gravity;
                jumpCfg.FallingGravityScale = tpCfg.FallingGravityScale;
                jumpCfg.JumpCutGravityScale = tpCfg.JumpCutGravityScale;
                jumpCfg.ApexGravityScale    = tpCfg.ApexGravityScale;
                jumpCfg.CoyoteTime          = tpCfg.CoyoteTime;
                jumpCfg.JumpHeld            = jumpHeld;
                physics->SetCharacterJumpSettings(jumpCfg);

                const bool wantJumpOrBuffered = jumpTriggered || (s_JumpBufferTimer > 0.0f);

                TraversalConfig travCfg;
                travCfg.AutoAvoidObstacles = tpCfg.AutoAvoidObstacles;
                travCfg.AutoClimbLedges    = tpCfg.AutoClimbLedges;
                travCfg.EnableWallBrace    = tpCfg.EnableWallBrace;
                travCfg.AvoidanceLookAhead = tpCfg.AvoidanceLookAhead;
                travCfg.MaxClimbHeight     = tpCfg.MaxClimbHeight;
                travCfg.MaxVaultDepth      = tpCfg.MaxVaultDepth;

                // UE5 UCharacterMovementComponent Ballistic Air Control helper
                auto computeBallisticAirVel = [&](const Vec3& curPhysVel, float maxGaitSpeed) -> Vec3 {
                    Vec3 curHoriz{curPhysVel.x, 0.0f, curPhysVel.z};
                    // Gentle aerodynamic drag preserves Newtonian launch arc (no mid-air jelly braking!)
                    curHoriz = curHoriz * std::exp(-0.32f * deltaTime);
                    if (hasMoveInput && tpCfg.AirControl > 0.001f) {
                        const float curSpd = curHoriz.Length();
                        const float maxAirSpd = std::max(curSpd, maxGaitSpeed);
                        const float align = (curSpd > 0.10f) ? (Vec3::Dot(curHoriz, moveDir) / curSpd) : 1.0f;
                        const float baseAccel = (align < -0.10f) ? 18.5f : 12.5f;
                        const float airAccel = baseAccel * std::clamp(tpCfg.AirControl / 0.36f, 0.0f, 2.5f);
                        curHoriz = curHoriz + moveDir * (airAccel * deltaTime);
                        const float newSpd = curHoriz.Length();
                        if (newSpd > maxAirSpd && newSpd > 1e-4f) {
                            curHoriz = curHoriz * (maxAirSpd / newSpd);
                        }
                    }
                    return curHoriz;
                };

                if (useMotorica) {
                    mm->SetTraversalConfig(travCfg);

                    const float modelScale = (renderer && renderer->GetCharacter())
                        ? renderer->GetCharacter()->GetPlayerStrideScale(mm->GetMotoricaLegLength())
                        : 1.0f;
                    mm->SetMotoricaStrideScale(modelScale);

                    // UE5 GASP Standard Gait Controls:
                    // - Default WASD: Athletic Run / Jog (4.0 m/s)
                    // - Left Shift + WASD: Full Sprint (6.0 m/s)
                    // - Ctrl / C (isSlowDown), Alt, or RMB Aim: Composed Tactical Walk (1.3 m/s)
                    const bool isAltWalk = (glfwGetKey(m_Window, GLFW_KEY_LEFT_ALT) == GLFW_PRESS ||
                                            glfwGetKey(m_Window, GLFW_KEY_RIGHT_ALT) == GLFW_PRESS);
                    const bool wantsTacticalWalk = isSlowDown || isAltWalk || (camera.IsAiming() && !isSprinting);
                    const bool isFastSprint = isSprinting && !isSlowDown && !isAltWalk;
                    const float speed = wantsTacticalWalk
                        ? mm->GetMotoricaWalkSpeed()
                        : (isFastSprint ? mm->GetMotoricaSprintSpeed() : mm->GetMotoricaRunSpeed());

                    float desiredYaw = mm->GetMotoricaDesiredYaw();
                    const float camYaw = (flatFront.LengthSquared() > 0.001f)
                        ? std::atan2(-flatFront.x, -flatFront.z)
                        : desiredYaw;
                    if (camera.IsAiming() && flatFront.LengthSquared() > 0.001f) {
                        desiredYaw = camYaw;
                    } else if (hasMoveInput) {
                        desiredYaw = std::atan2(-moveDir.x, -moveDir.z);
                    }

                    Vec3 travFeet = physics->GetCharacterVirtualFeetPosition();
                    Vec3 travVel  = {0.0f, 0.0f, 0.0f};
                    TraversalRenderState travState;
                    if (mm->TryStartOrStepTraversal(deltaTime, hasMoveInput ? moveDir : Vec3{0.0f, 0.0f, 0.0f},
                                                    hasMoveInput ? speed : 0.0f, wantJumpOrBuffered, physics,
                                                    travFeet, travVel, travState)) {
                        s_JumpBufferTimer = 0.0f;
                        if (audio) {
                            if (travState.TriggerHandPlantSFX) {
                                SurfaceMaterial matL = camera.GetSurfaceMaterial(travState.LeftHandWorld.x, travState.LeftHandWorld.z, travState.LeftHandWorld.y);
                                SurfaceMaterial matR = camera.GetSurfaceMaterial(travState.RightHandWorld.x, travState.RightHandWorld.z, travState.RightHandWorld.y);
                                audio->PlayFootstep(travState.LeftHandWorld, matL, false, true);
                                audio->PlayFootstep(travState.RightHandWorld, matR, false, false);
                            }
                            if (travState.TriggerStepOutSFX) {
                                SurfaceMaterial matTop = camera.GetSurfaceMaterial(travFeet.x, travFeet.z, travFeet.y);
                                audio->PlayLanding(travFeet, matTop, 0.55f);
                            }
                        }
                        mm->SetMotoricaLookYaw(mm->GetMotoricaMatcher().yaw);
                        mm->FinalizeMotoricaStep(deltaTime, travFeet, true, travVel.y,
                                                 hasMoveInput ? moveDir : Vec3{0.0f, 0.0f, 0.0f},
                                                 0.0f, physics, modelScale);
                        camera.UpdateThirdPersonFromPhysics(travFeet, travVel, true, isSprinting || isFastSprint, deltaTime);
                    } else {
                        static float s_LandStrideCompressTimer = 0.0f;
                        static float s_LandStrideImpact01 = 0.0f;
                        const bool wasGrounded = physics->IsCharacterVirtualOnGround();
                        Vec3 capsuleHorizVel;
                        Vec3 effectiveInputDir = hasMoveInput ? moveDir : Vec3{0.0f, 0.0f, 0.0f};
                        float effectiveSpeed = hasMoveInput ? speed : 0.0f;

                        if (wasGrounded) {
                            const SteeringResult steer = mm->EvaluateObstacleAvoidanceAndBrace(
                                deltaTime, effectiveInputDir, effectiveSpeed, desiredYaw, physics);
                            if (steer.AvoidActive || steer.WallBraceActive) {
                                effectiveInputDir = steer.SteeredDir;
                                effectiveSpeed    = steer.SteeredSpeed;
                                if (!camera.IsAiming() || flatFront.LengthSquared() <= 0.001f) {
                                    desiredYaw = steer.SteeredYawRad;
                                }
                            }
                            mm->SetMotoricaLookYaw(hasMoveInput ? steer.LookYawRad : camYaw);

                            const Vec3 desiredVel = effectiveInputDir * effectiveSpeed;
                            capsuleHorizVel = mm->StepMotoricaGrounded(deltaTime, desiredVel, desiredYaw);

                            // Subtle UE5 GASP landing shock-absorption dip on moving landings (never halts stride)
                            if (s_LandStrideCompressTimer > 0.0f) {
                                s_LandStrideCompressTimer = std::max(0.0f, s_LandStrideCompressTimer - deltaTime);
                                if (hasMoveInput) {
                                    const float u = 1.0f - (s_LandStrideCompressTimer / 0.14f);
                                    const float dip = 1.0f - 0.14f * std::sin(u * PI) * s_LandStrideImpact01;
                                    capsuleHorizVel = capsuleHorizVel * dip;
                                }
                            }

                            // Crisp athletic horizontal launch: blend root travel with intended movement velocity
                            // so running/sprinting jumps carry full forward momentum without foot-slide.
                            if (wantJumpOrBuffered && hasMoveInput && effectiveSpeed > 0.35f) {
                                const float rootSpeed = capsuleHorizVel.Length();
                                const float targetLaunchSpd = std::max(rootSpeed, effectiveSpeed * 0.86f);
                                Vec3 launchDir = (rootSpeed > 0.25f)
                                    ? (capsuleHorizVel * (0.65f / rootSpeed) + effectiveInputDir * 0.35f)
                                    : effectiveInputDir;
                                if (launchDir.LengthSquared() > 1e-4f) launchDir = launchDir.Normalized();
                                capsuleHorizVel = launchDir * targetLaunchSpd;
                            }
                        } else {
                            // TLOU2 / UE5 Anticipatory Look-At continues tracking gaze mid-air
                            mm->SetMotoricaLookYaw(hasMoveInput ? desiredYaw : camYaw);
                            capsuleHorizVel = computeBallisticAirVel(physics->GetCharacterVirtualLinearVelocity(), speed);
                            mm->SteerMotoricaAirborne(deltaTime, desiredYaw, hasMoveInput || camera.IsAiming());
                        }

                        physics->UpdateCharacterVirtual(capsuleHorizVel, wantJumpOrBuffered, deltaTime);
                        Vec3 newFeet = physics->GetCharacterVirtualFeetPosition();
                        Vec3 physVel = physics->GetCharacterVirtualLinearVelocity();
                        bool onGround = physics->IsCharacterVirtualOnGround();

                        if (physics->DidCharacterJustJump()) {
                            s_JumpBufferTimer = 0.0f;
                            s_LandStrideCompressTimer = 0.0f;
                            if (renderer && renderer->GetCharacter()) {
                                renderer->GetCharacter()->TriggerJump();
                            }
                            if (audio) {
                                SurfaceMaterial matTakeoff = camera.GetSurfaceMaterial(newFeet.x, newFeet.z, newFeet.y);
                                audio->PlayFootstep(newFeet, matTakeoff, isFastSprint || hasMoveInput, true);
                            }
                        }

                        float motoricaVelY = physVel.y;
                        if (!wasGrounded && onGround) {
                            const float impactSpeed = std::max(physics->GetLastLandingImpactSpeed(), std::abs(camera.GetVelocityY()));
                            motoricaVelY = -impactSpeed;
                            camera.TriggerLandingDip(impactSpeed);
                            s_LandStrideCompressTimer = 0.14f;
                            s_LandStrideImpact01 = std::clamp((impactSpeed - 3.0f) / 8.5f, 0.15f, 1.0f);
                            if (!hasMoveInput) {
                                physics->StopCharacterVirtualHorizontalVelocity();
                                physVel = physics->GetCharacterVirtualLinearVelocity();
                            }
                        }

                        mm->FinalizeMotoricaStep(deltaTime, newFeet, onGround, motoricaVelY,
                                                 effectiveInputDir, effectiveSpeed, physics, modelScale);

                        camera.UpdateThirdPersonFromPhysics(newFeet, physVel, onGround, isSprinting || isFastSprint, deltaTime);
                    }
                } else {
                    static TraversalController s_FallbackTraversal;
                    s_FallbackTraversal.UpdateCooldown(deltaTime);
                    if (wantJumpOrBuffered) s_FallbackTraversal.NotifyJumpPressed();

                    float speed = isSprinting ? tpCfg.SprintSpeed : (isSlowDown ? (tpCfg.WalkSpeed * tpCfg.CrouchFactor) : tpCfg.WalkSpeed);
                    Vec3 feetNow = physics->GetCharacterVirtualFeetPosition();
                    const bool wasGrounded = physics->IsCharacterVirtualOnGround();
                    const float curYawRad = (hasMoveInput)
                        ? std::atan2(-moveDir.x, -moveDir.z)
                        : std::atan2(-flatFront.x, -flatFront.z);

                    bool handledTraversal = false;
                    if (!s_FallbackTraversal.IsTraversing()) {
                        const bool triggerAllowed = wantJumpOrBuffered || travCfg.AutoClimbLedges;
                        if (triggerAllowed) {
                            handledTraversal = s_FallbackTraversal.TryStartTraversal(
                                feetNow, curYawRad, hasMoveInput ? moveDir : Vec3{0.0f, 0.0f, 0.0f},
                                hasMoveInput ? speed : 0.0f, wasGrounded, wantJumpOrBuffered, travCfg, physics);
                            if (handledTraversal) s_JumpBufferTimer = 0.0f;
                        }
                    } else {
                        handledTraversal = true;
                    }

                    if (handledTraversal) {
                        Vec3 travFeet = feetNow, travVel = {0.0f, 0.0f, 0.0f};
                        float travYaw = curYawRad;
                        TraversalRenderState travState;
                        s_FallbackTraversal.StepActiveTraversal(deltaTime, physics, travFeet, travVel, travYaw, travState);
                        camera.UpdateThirdPersonFromPhysics(travFeet, travVel, true, isSprinting, deltaTime);
                    } else {
                        Vec3 desiredVel;
                        if (wasGrounded) {
                            desiredVel = moveDir * (speed * (hasMoveInput ? 1.0f : 0.0f));
                            if (hasMoveInput) {
                                const SteeringResult steer = s_FallbackTraversal.EvaluateAvoidanceAndBrace(
                                    deltaTime, feetNow, curYawRad, moveDir, speed, curYawRad, travCfg, physics);
                                if (steer.AvoidActive || steer.WallBraceActive) {
                                    desiredVel = steer.SteeredDir * steer.SteeredSpeed;
                                }
                            }
                        } else {
                            desiredVel = computeBallisticAirVel(physics->GetCharacterVirtualLinearVelocity(), speed);
                        }
                        physics->UpdateCharacterVirtual(desiredVel, wantJumpOrBuffered, deltaTime);
                        Vec3 newFeet = physics->GetCharacterVirtualFeetPosition();
                        Vec3 physVel = physics->GetCharacterVirtualLinearVelocity();
                        bool onGround = physics->IsCharacterVirtualOnGround();

                        if (physics->DidCharacterJustJump()) {
                            s_JumpBufferTimer = 0.0f;
                            if (renderer && renderer->GetCharacter()) {
                                renderer->GetCharacter()->TriggerJump();
                            }
                            if (audio) {
                                SurfaceMaterial matTakeoff = camera.GetSurfaceMaterial(newFeet.x, newFeet.z, newFeet.y);
                                audio->PlayFootstep(newFeet, matTakeoff, isSprinting || hasMoveInput, true);
                            }
                        }
                        if (!wasGrounded && onGround) {
                            const float impactSpeed = std::max(physics->GetLastLandingImpactSpeed(), std::abs(camera.GetVelocityY()));
                            camera.TriggerLandingDip(impactSpeed);
                            if (!hasMoveInput) {
                                physics->StopCharacterVirtualHorizontalVelocity();
                                physVel = physics->GetCharacterVirtualLinearVelocity();
                            }
                        }

                        camera.UpdateThirdPersonFromPhysics(newFeet, physVel, onGround, isSprinting, deltaTime);
                    }
                }
            } else {
                camera.Update(forwardInput, rightInput, isSprinting, false, false, deltaTime, isSlowDown);
            }
        } else {
            if (!camera.IsFlyMode() || camera.IsThirdPerson()) {
                camera.SetFlyMode(true);
                camera.SetThirdPerson(false);
            }

            bool canFly = s_RightMouseDown || (inViewport && !isTypingInField);
            if (canFly) {
                bool actorSelected = (editor && editor->GetSelectedEntityID() != 0);
                bool allowWasdFly = s_RightMouseDown || !actorSelected;

                if (allowWasdFly) {
                    if (glfwGetKey(m_Window, GLFW_KEY_W) == GLFW_PRESS || ImGui::IsKeyDown(ImGuiKey_W)) forwardInput += 1.0f;
                    if (glfwGetKey(m_Window, GLFW_KEY_S) == GLFW_PRESS || ImGui::IsKeyDown(ImGuiKey_S)) forwardInput -= 1.0f;
                    if (glfwGetKey(m_Window, GLFW_KEY_D) == GLFW_PRESS || ImGui::IsKeyDown(ImGuiKey_D)) rightInput += 1.0f;
                    if (glfwGetKey(m_Window, GLFW_KEY_A) == GLFW_PRESS || ImGui::IsKeyDown(ImGuiKey_A)) rightInput -= 1.0f;
                }
                if (s_RightMouseDown || !actorSelected) {
                    if (glfwGetKey(m_Window, GLFW_KEY_E) == GLFW_PRESS || ImGui::IsKeyDown(ImGuiKey_E)) flyUp = true;
                    if (glfwGetKey(m_Window, GLFW_KEY_Q) == GLFW_PRESS || ImGui::IsKeyDown(ImGuiKey_Q)) flyDown = true;
                }

                if (glfwGetKey(m_Window, GLFW_KEY_UP) == GLFW_PRESS || ImGui::IsKeyDown(ImGuiKey_UpArrow)) forwardInput += 1.0f;
                if (glfwGetKey(m_Window, GLFW_KEY_DOWN) == GLFW_PRESS || ImGui::IsKeyDown(ImGuiKey_DownArrow)) forwardInput -= 1.0f;
                if (glfwGetKey(m_Window, GLFW_KEY_RIGHT) == GLFW_PRESS || ImGui::IsKeyDown(ImGuiKey_RightArrow)) rightInput += 1.0f;
                if (glfwGetKey(m_Window, GLFW_KEY_LEFT) == GLFW_PRESS || ImGui::IsKeyDown(ImGuiKey_LeftArrow)) rightInput -= 1.0f;
                if (glfwGetKey(m_Window, GLFW_KEY_PAGE_UP) == GLFW_PRESS || (s_RightMouseDown && (glfwGetKey(m_Window, GLFW_KEY_SPACE) == GLFW_PRESS || ImGui::IsKeyDown(ImGuiKey_Space)))) flyUp = true;
                if (glfwGetKey(m_Window, GLFW_KEY_PAGE_DOWN) == GLFW_PRESS || (s_RightMouseDown && (glfwGetKey(m_Window, GLFW_KEY_C) == GLFW_PRESS || ImGui::IsKeyDown(ImGuiKey_C)))) flyDown = true;

                float flySpeed = editor ? editor->GetCameraFlySpeed() : 1.0f;
                camera.Update(forwardInput, rightInput, isSprinting, flyUp, flyDown, deltaTime * flySpeed, isSlowDown);
            }
        }

        if (renderer) {
            static bool tKeyWasPressed = false;
            if (glfwGetKey(m_Window, GLFW_KEY_T) == GLFW_PRESS) {
                if (!tKeyWasPressed) {
                    renderer->ToggleTimeProgression();
                    tKeyWasPressed = true;
                }
            } else {
                tKeyWasPressed = false;
            }

            if (glfwGetKey(m_Window, GLFW_KEY_RIGHT_BRACKET) == GLFW_PRESS) {
                renderer->AdjustTime(deltaTime * 4.0f);
            }
            if (glfwGetKey(m_Window, GLFW_KEY_LEFT_BRACKET) == GLFW_PRESS) {
                renderer->AdjustTime(-deltaTime * 4.0f);
            }
        }
    }

} // namespace Hela
