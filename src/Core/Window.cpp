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
#include "Audio/AudioEngine.h"
#include "Scene/Scene.h"
#include "Editor/EditorLayer.h"
#include "Scripting/ScriptEngine.h"
#include "Scripting/VisualFlow.h"
#include "RHI/RHIManager.h"
#include "Combat/CombatSystem.h"
#include "Combat/RogueGuardian.h"
#include "Combat/BattleRoyaleSystem.h"
#include "Vendor/stb_image.h"

#include <iostream>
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
            s_ActiveCamera->ProcessMouseMovement(xoffset, yoffset);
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
        bool d3d12Success = false;
        bool forceDX12 = false;
        if (const char* forceDx12Env = std::getenv("HELA_FORCE_DX12")) {
            forceDX12 = (std::string(forceDx12Env) == "1" || std::string(forceDx12Env) == "true" ||
                         std::string(forceDx12Env) == "TRUE" || std::string(forceDx12Env) == "yes");
        }
        if (forceDX12 && hwnd) {
            d3d12Success = Hela::RHI::RHIManager::Get().Initialize(Hela::RHI::GraphicsAPI::DirectX12, hwnd, m_Width, m_Height);
        }
        if (d3d12Success && Hela::RHI::RHIManager::Get().GetActiveAPI() == Hela::RHI::GraphicsAPI::DirectX12) {
            const auto& rhiCaps = Hela::RHI::RHIManager::Get().GetCaps();
            Logger::Log(LogLevel::Success, "RHI Pipeline Active: Next-Gen Native Microsoft DirectX 12 (D3D12 Feature Level 12_1 / 11_0)");
            Logger::Log(LogLevel::Success, std::string("GPU: ") + rhiCaps.DeviceName + " | DirectX 12 (" + std::to_string(rhiCaps.DedicatedVideoMemory / (1024 * 1024)) + " MB VRAM)");
            Logger::Log(LogLevel::Success, "DirectX 12 High-Fidelity Photorealistic Pipeline initialized successfully!");
        } else {
            Hela::RHI::RHIManager::Get().Initialize(Hela::RHI::GraphicsAPI::OpenGL, nullptr, m_Width, m_Height);
            const char* glRenderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
            const char* glVersion  = reinterpret_cast<const char*>(glGetString(GL_VERSION));
            Logger::Log(LogLevel::Success, std::string("RHI Pipeline Active: High-Fidelity Photorealistic PBR (OpenGL ")
                                                 + (glVersion ? glVersion : "Core Profile") + ")");
            Logger::Log(LogLevel::Success, std::string("GPU: ") + (glRenderer ? glRenderer : "Unknown") + " | OpenGL " + (glVersion ? glVersion : "?"));
            Logger::Log(LogLevel::Success, "OpenGL High-Fidelity Photorealistic Pipeline initialized successfully!");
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
            if (renderer && renderer->GetCharacter()) {
                renderer->GetCharacter()->SetBlocking(rmb);
            }
            if (renderer && renderer->GetMotionMatching()) {
                auto* mm = renderer->GetMotionMatching();
                if (rmb) {
                    mm->PlayMannyAction("Sword_Block", true);
                } else if (mm->GetActiveMannyAction() == "Sword_Block") {
                    mm->StopMannyAction(0.16f);
                }
            }
            if (lmb && !attackMouseWasPressed && s_WeaponFireCooldown <= 0.0f) {
                attackMouseWasPressed = true;
                s_WeaponFireCooldown = 0.40f;
                if (renderer && renderer->GetCharacter()) {
                    renderer->GetCharacter()->TriggerAttack();
                    if (renderer->GetMotionMatching()) {
                        int step = renderer->GetCharacter()->GetComboStep();
                        const char* comboClip = (step == 1) ? "Sword_Regular_A" : ((step == 2) ? "Sword_Regular_B" : "Sword_Regular_C");
                        renderer->GetMotionMatching()->PlayMannyAction(comboClip, false);
                    }
                }
            } else if (!lmb) {
                attackMouseWasPressed = false;
            }
            return;
        }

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

        bool qKey = (glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS);

        bool wantsToFire = false;
        if (s_ActiveWeapon == 0) {
            wantsToFire = (lmb || qKey);
        } else {
            wantsToFire = (lmb || qKey) && !attackMouseWasPressed;
        }

        if (wantsToFire && s_WeaponFireCooldown <= 0.0f) {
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

                        if (entity.HasMesh && entity.HasCollider) {
                            Vec3 entPos = scene->GetWorldPosition(entity.ID);
                            Vec3 minBound = entPos - entity.Transform.Scale * 0.5f;
                            Vec3 maxBound = entPos + entity.Transform.Scale * 0.5f;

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

                                if (entity.HasInteractive && entity.Interactive.Type == InteractiveType::TargetDummy) {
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
        } else if (!lmb && !qKey) {
            attackMouseWasPressed = false;
        }

        const bool weaponAim = scene && scene->AreWeaponsEnabled();
        camera.SetAiming(weaponAim && rmb);
        if (renderer && renderer->GetCharacter()) {
            renderer->GetCharacter()->SetBlocking(rmb && !weaponAim);
        }
    }

    void Window::ProcessInput(float deltaTime, Renderer3D* renderer, AudioEngine* audio, Scene* scene, EditorLayer* editor, ScriptEngine* scripts) {
        if (!m_Window || !m_ActiveCamera) return;
        Camera3D& camera = *m_ActiveCamera;

        static bool s_TpConfigLoaded = false;
        if (!s_TpConfigLoaded) {
            camera.LoadConfig();
            s_TpConfigLoaded = true;
        }
        camera.PollConfigReload(deltaTime);

        static bool escKeyWasPressed = false;
        if (glfwGetKey(m_Window, GLFW_KEY_ESCAPE) == GLFW_PRESS) {
            if (!escKeyWasPressed) {
                const bool playing = scene && scene->IsPlaying();
                if (editor && editor->IsMainMenuOpen()) {
                    // Standalone Main Menu is active, do nothing on ESC
                } else if (editor && playing) {
                    editor->TogglePauseMenu();
                    if (editor->IsPauseMenuOpen()) {
                        SetCursorCaptured(false);
                    } else {
                        SetCursorCaptured(true);
                    }
                } else if (editor && !editor->IsVisible()) {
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
                escKeyWasPressed = true;
            }
        } else {
            escKeyWasPressed = false;
        }

        const bool isStandalone = (editor && editor->IsStandaloneMode());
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
        if (glfwGetKey(m_Window, GLFW_KEY_F8) == GLFW_PRESS) {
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
                        editor->SetVisible(true);
                        editor->ShowStatusMessage("Stopped Gameplay (Returned to Edit Mode)");
                        editor->AddLog("INFO", "Stopped Gameplay Test (Scene Restored to Edit Mode)", ImVec4(0.95f, 0.85f, 0.35f, 1.0f));
                    }
                } else {
                    if (!scene->HasPlaySnapshot()) scene->SavePlaySnapshot();
                    scene->SetState(SceneState::Play);
                    VisualFlowSystem::OnStart(*scene);
                    camera.SetFlyMode(false);
                    const bool isFP = scene && (scene->IsFirstPerson() || scene->GetGameplayMode() == GameplayMode::FirstPerson);
                    camera.SetThirdPerson(!isFP);
                    Vec3 spawnFeet = {0.0f, 0.0f, 0.0f};
                    for (const auto& ent : scene->GetEntities()) {
                        if (IsPlayerEntity(ent)) {
                            spawnFeet = ent.Transform.Position;
                            break;
                        }
                    }
                    if (renderer && renderer->GetTerrain() && (scene->HasAnyTerrain() || scene->GetTerrainSnapshot().HasData)) {
                        float terrainH = renderer->GetTerrain()->GetHeightAt(spawnFeet.x, spawnFeet.z);
                        if (spawnFeet.y < terrainH + 0.05f) spawnFeet.y = terrainH + 0.05f;
                    }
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
        if (!isStandalone && !shiftHeld &&
            (glfwGetKey(m_Window, GLFW_KEY_TAB) == GLFW_PRESS ||
             glfwGetKey(m_Window, GLFW_KEY_F1) == GLFW_PRESS)) {
            if (!toggleEditorWasPressed) {
                if (editor && scene) {
                    if (scene->IsPlaying()) {
                        scene->SetState(SceneState::Edit);
                        scene->RestorePlaySnapshot();
                        camera.SetFlyMode(true);
                        camera.SetThirdPerson(false);
                        SetCursorCaptured(false);
                        editor->SetVisible(true);
                        editor->ShowStatusMessage("Switched to Edit Mode (Tab or F5 to Play, Hold RMB+WASD or Arrows to Fly)");
                    } else {
                        if (!scene->HasPlaySnapshot()) scene->SavePlaySnapshot();
                        scene->SetState(SceneState::Play);
                        VisualFlowSystem::OnStart(*scene);
                        camera.SetFlyMode(false);
                        const bool isFP = scene && (scene->IsFirstPerson() || scene->GetGameplayMode() == GameplayMode::FirstPerson);
                        camera.SetThirdPerson(!isFP);
                        Vec3 spawnFeet = {0.0f, 0.0f, 0.0f};
                        for (const auto& ent : scene->GetEntities()) {
                            if (IsPlayerEntity(ent)) {
                                spawnFeet = ent.Transform.Position;
                                break;
                            }
                        }
                        if (renderer && renderer->GetTerrain() && (scene->HasAnyTerrain() || scene->GetTerrainSnapshot().HasData)) {
                            float terrainH = renderer->GetTerrain()->GetHeightAt(spawnFeet.x, spawnFeet.z);
                            if (spawnFeet.y < terrainH + 0.05f) spawnFeet.y = terrainH + 0.05f;
                        }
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

            bool inViewport = editor ? editor->IsViewportHovered() : true;

            if (rmbPressed || (inViewport && (lmbPressed || mmbPressed))) {
                ImGui::ClearActiveID();
                ImGui::SetWindowFocus(nullptr);
            }

            if (rmbPressed) {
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

                Vec3 spawnFeet = {0.0f, 0.0f, 0.0f};
                if (scene) {
                    for (const auto& ent : scene->GetEntities()) {
                        if (IsPlayerEntity(ent)) {
                            spawnFeet = ent.Transform.Position;
                            break;
                        }
                    }
                    if (renderer && renderer->GetTerrain() && (scene->HasAnyTerrain() || scene->GetTerrainSnapshot().HasData)) {
                        float terrainH = renderer->GetTerrain()->GetHeightAt(spawnFeet.x, spawnFeet.z);
                        if (spawnFeet.y < terrainH + 0.05f) spawnFeet.y = terrainH + 0.05f;
                    }
                }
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

        if (scene && scene->IsPlaying() && scene->IsCursorVisible() && s_CursorCaptured) {
            SetCursorCaptured(false);
        }

        if (editor && (editor->IsPauseMenuOpen() || editor->IsMainMenuOpen())) {
            return;
        }

        bool inViewport = editor ? editor->IsViewportHovered() : true;
        bool isTypingInField = (!scene || !scene->IsPlaying()) && !s_RightMouseDown && !s_CursorCaptured &&
                               !inViewport && (editor && editor->IsVisible() && io.WantTextInput);

        if (scene && scene->IsPlaying() && (!editor || (!editor->IsPauseMenuOpen() && !editor->IsMainMenuOpen())) && !s_CursorCaptured) {
            bool overViewport = editor ? editor->IsViewportHovered() : true;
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
            if (overViewport && (lmb || rmb || mmb || moveKeyPressed)) {
                SetCursorCaptured(true);
                ImGui::ClearActiveID();
                ImGui::SetWindowFocus(nullptr);
            }
        }

        if (s_CursorCaptured && scene && scene->IsPlaying()) {
            ProcessGameplayCombatInput(m_Window, deltaTime, renderer, audio, scene, camera);
        }

        if (scene && scene->IsPlaying()) {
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

        if (scene && scene->IsPlaying() && !camera.IsFlyMode()) {
            static bool interactKeyWasPressed = false;
            if (glfwGetKey(m_Window, g_PlayerKeys.Interact) == GLFW_PRESS) {
                if (!interactKeyWasPressed) {
                    interactKeyWasPressed = true;
                    if (renderer) {
                        auto info = renderer->CheckPlayerInteraction(camera.GetPlayerPosition(), camera.GetFront());
                        if (info.CanInteract) {
                            renderer->TriggerPlayerInteraction(info);
                            if (info.EntityID != 0) {
                                if (scripts) scripts->InvokeInteract(info.EntityID, &camera);
                                VisualFlowSystem::OnInteract(*scene, info.EntityID, camera, audio, renderer ? renderer->GetParticleSystem() : nullptr);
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
        bool isSprinting = (glfwGetKey(m_Window, g_PlayerKeys.Sprint) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS);
        bool isSlowDown = (glfwGetKey(m_Window, g_PlayerKeys.Crouch) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_RIGHT_CONTROL) == GLFW_PRESS);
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

        if (scene && scene->IsPlaying()) {
            if (glfwGetKey(m_Window, g_PlayerKeys.MoveForward) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_W) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_UP) == GLFW_PRESS) forwardInput += 1.0f;
            if (glfwGetKey(m_Window, g_PlayerKeys.MoveBackward) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_S) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_DOWN) == GLFW_PRESS) forwardInput -= 1.0f;
            if (glfwGetKey(m_Window, g_PlayerKeys.MoveRight) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_D) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_RIGHT) == GLFW_PRESS) rightInput += 1.0f;
            if (glfwGetKey(m_Window, g_PlayerKeys.MoveLeft) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_A) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_LEFT) == GLFW_PRESS) rightInput -= 1.0f;

            bool jumpTriggered = false;
            static bool spaceWasPressed = false;
            if (glfwGetKey(m_Window, g_PlayerKeys.Jump) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_KP_0) == GLFW_PRESS ||
                (hasGamepad && gamepad.buttons[GLFW_GAMEPAD_BUTTON_A] == GLFW_PRESS)) {
                if (!spaceWasPressed && !camera.IsFlyMode()) {
                    jumpTriggered = true;
                    camera.Jump();
                    if (renderer && renderer->GetCharacter()) {
                        renderer->GetCharacter()->TriggerJump();
                    }
                    spaceWasPressed = true;
                }
            } else {
                spaceWasPressed = false;
            }

            static bool rollWasPressed = false;
            if (glfwGetKey(m_Window, g_PlayerKeys.CombatRoll) == GLFW_PRESS ||
                (hasGamepad && gamepad.buttons[GLFW_GAMEPAD_BUTTON_X] == GLFW_PRESS)) {
                if (!rollWasPressed) {
                    if (renderer && renderer->GetCharacter() && !renderer->GetCharacter()->IsRolling()) {
                        renderer->GetCharacter()->TriggerRoll();
                        if (renderer->GetMotionMatching()) {
                            if (!renderer->GetMotionMatching()->PlayMannyAction("Roll")) {
                                renderer->GetMotionMatching()->PlayMannyAction("falling to roll");
                            }
                        }
                        Vec3 dodgeDir = camera.GetMoveDirection();
                        if (dodgeDir.LengthSquared() < 0.001f) {
                            dodgeDir = camera.GetFront();
                            dodgeDir.y = 0.0f;
                            if (dodgeDir.LengthSquared() > 0.001f) dodgeDir = dodgeDir.Normalized();
                            else dodgeDir = Vec3(0.0f, 0.0f, -1.0f);
                        }
                        camera.ApplyKnockback(dodgeDir * 3.8f);
                    }
                    rollWasPressed = true;
                }
            } else {
                rollWasPressed = false;
            }

            static bool xActionWasPressed = false;
            if (glfwGetKey(m_Window, g_PlayerKeys.Melee) == GLFW_PRESS) {
                if (!xActionWasPressed) {
                    if (renderer && renderer->GetCharacter()) {
                        renderer->GetCharacter()->TriggerAttack();
                    }
                    if (renderer && renderer->GetMotionMatching()) {
                        static int s_MeleeComboIdx = 0;
                        static const char* kMeleeClips[] = {
                            "Sword_Regular_A", "Sword_Regular_B", "Sword_Regular_C", "Punch_Jab", "Punch_Cross"
                        };
                        const char* chosen = kMeleeClips[s_MeleeComboIdx % 5];
                        s_MeleeComboIdx++;
                        if (!renderer->GetMotionMatching()->PlayMannyAction(chosen)) {
                            renderer->GetMotionMatching()->PlayMannyAction("Boxing");
                        }
                    }
                    xActionWasPressed = true;
                }
            } else {
                xActionWasPressed = false;
            }

            static bool rKeyWasPressed = false;
            if (glfwGetKey(m_Window, g_PlayerKeys.Reload) == GLFW_PRESS) {
                if (!rKeyWasPressed) {
                    if (renderer && renderer->GetMotionMatching()) {
                        if (!renderer->GetMotionMatching()->PlayMannyAction("Pistol_Reload")) {
                            renderer->GetMotionMatching()->PlayMannyAction("Reloading");
                        }
                    }
                    rKeyWasPressed = true;
                }
            } else {
                rKeyWasPressed = false;
            }

            static bool tKeyWasPressed = false;
            if (glfwGetKey(m_Window, g_PlayerKeys.Throw) == GLFW_PRESS) {
                if (!tKeyWasPressed) {
                    if (renderer && renderer->GetMotionMatching()) {
                        if (!renderer->GetMotionMatching()->PlayMannyAction("OverhandThrow")) {
                            renderer->GetMotionMatching()->PlayMannyAction("Throw");
                        }
                    }
                    tKeyWasPressed = true;
                }
            } else {
                tKeyWasPressed = false;
            }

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

            static bool qKeyWasPressed = false;
            static bool s_InCoverMode = false;
            if (glfwGetKey(m_Window, g_PlayerKeys.Cover) == GLFW_PRESS) {
                if (!qKeyWasPressed) {
                    s_InCoverMode = !s_InCoverMode;
                    if (renderer && renderer->GetMotionMatching()) {
                        renderer->GetMotionMatching()->PlayMannyAction(s_InCoverMode ? "stand to cover" : "cover to stand");
                    }
                    qKeyWasPressed = true;
                }
            } else {
                qKeyWasPressed = false;
            }

            static bool eKeyActionWasPressed = false;
            if (glfwGetKey(m_Window, g_PlayerKeys.Interact) == GLFW_PRESS) {
                if (!eKeyActionWasPressed) {
                    if (renderer && renderer->GetMotionMatching()) {
                        if (!renderer->GetMotionMatching()->PlayMannyAction("Interact")) {
                            renderer->GetMotionMatching()->PlayMannyAction("Grabbing Ammo");
                        }
                    }
                    eKeyActionWasPressed = true;
                }
            } else {
                eKeyActionWasPressed = false;
            }

            static bool fKeyWasPressed = false;
            if (glfwGetKey(m_Window, g_PlayerKeys.OpenDoor) == GLFW_PRESS) {
                if (!fKeyWasPressed) {
                    if (renderer && renderer->GetMotionMatching()) {
                        if (!renderer->GetMotionMatching()->PlayMannyAction("PickUp_Table")) {
                            renderer->GetMotionMatching()->PlayMannyAction("Opening Door Inwards");
                        }
                    }
                    fKeyWasPressed = true;
                }
            } else {
                fKeyWasPressed = false;
            }

            static bool jKeyWasPressed = false;
            if (glfwGetKey(m_Window, g_PlayerKeys.HighLeap) == GLFW_PRESS) {
                if (!jKeyWasPressed) {
                    if (renderer && renderer->GetMotionMatching()) {
                        renderer->GetMotionMatching()->PlayMannyAction("jumping up");
                        camera.Jump();
                    }
                    jKeyWasPressed = true;
                }
            } else {
                jKeyWasPressed = false;
            }

            static bool zKeyWasPressed = false;
            static bool s_StrafeMode = false;
            if (glfwGetKey(m_Window, g_PlayerKeys.StrafeMode) == GLFW_PRESS) {
                if (!zKeyWasPressed) {
                    s_StrafeMode = !s_StrafeMode;
                    zKeyWasPressed = true;
                }
            } else {
                zKeyWasPressed = false;
            }

            if (renderer && renderer->GetMotionMatching()) {
                auto* mmCtrl = renderer->GetMotionMatching();
                if (s_InCoverMode) {
                    if (rightInput < -0.1f) mmCtrl->PlayMannyAction("left cover sneak", true);
                    else if (rightInput > 0.1f) mmCtrl->PlayMannyAction("right cover sneak", true);
                    else if (mmCtrl->IsPlayingMannyAction()) {
                        const std::string& a = mmCtrl->GetActiveMannyAction();
                        if (a == "left cover sneak" || a == "right cover sneak") mmCtrl->StopMannyAction(0.15f);
                    }
                } else if (isSlowDown) {
                    if (forwardInput != 0.0f || rightInput != 0.0f) {
                        if (rightInput < -0.1f && forwardInput == 0.0f) mmCtrl->PlayMannyAction("crouched sneaking left", true);
                        else if (rightInput > 0.1f && forwardInput == 0.0f) mmCtrl->PlayMannyAction("crouched sneaking right", true);
                        else mmCtrl->PlayMannyAction("Crouch_Fwd_Loop", true);
                    } else {
                        mmCtrl->PlayMannyAction("Crouch_Idle_Loop", true);
                    }
                } else if (s_StrafeMode && (rightInput != 0.0f)) {
                    if (rightInput < -0.1f) mmCtrl->PlayMannyAction(isSprinting ? "left strafe" : "left strafe walking", true);
                    else if (rightInput > 0.1f) mmCtrl->PlayMannyAction(isSprinting ? "right strafe" : "right strafe walking", true);
                } else if (mmCtrl->IsPlayingMannyAction()) {
                    const std::string& a = mmCtrl->GetActiveMannyAction();
                    if (a == "crouched sneaking left" || a == "crouched sneaking right" ||
                        a == "Crouch_Fwd_Loop" || a == "Crouch_Idle_Loop" ||
                        a == "left strafe" || a == "right strafe" ||
                        a == "left strafe walking" || a == "right strafe walking") {
                        mmCtrl->StopMannyAction(0.18f);
                    }
                }
            }

            static bool danceWasPressed = false;
            if (glfwGetKey(m_Window, g_PlayerKeys.EmoteDance) == GLFW_PRESS) {
                if (!danceWasPressed) {
                    if (renderer && renderer->GetCharacter()) {
                        renderer->GetCharacter()->ToggleDance();
                        if (renderer->GetMotionMatching()) {
                            if (renderer->GetCharacter()->GetCurrentState() == HeroAnimState::Dance ||
                                !renderer->GetMotionMatching()->IsPlayingMannyAction() ||
                                renderer->GetMotionMatching()->GetActiveMannyAction() != "Dance_Loop") {
                                renderer->GetMotionMatching()->PlayMannyAction("Dance_Loop", true);
                            } else {
                                renderer->GetMotionMatching()->StopMannyAction(0.20f);
                            }
                        }
                    }
                    danceWasPressed = true;
                }
            } else {
                danceWasPressed = false;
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

            bool isAttacking = (renderer && renderer->GetCharacter() && renderer->GetCharacter()->IsAttacking());
            bool isBlocking = (renderer && renderer->GetCharacter() && renderer->GetCharacter()->IsBlocking());
            bool isRolling = (renderer && renderer->GetCharacter() && renderer->GetCharacter()->IsRolling());

            if (isRolling) {
                forwardInput = 0.0f;
                rightInput = 0.0f;
            } else if (isBlocking) {
                forwardInput *= 0.5f;
                rightInput *= 0.5f;
            } else if (isAttacking) {
                forwardInput *= 0.35f;
                rightInput *= 0.35f;
            }

            if (scene) {
                camera.SetSceneColliders(scene->GetActiveColliders());
            }

            auto* physics = renderer ? renderer->GetPhysicsEngine() : nullptr;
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

                if (useMotorica) {
                    const bool isFastSprint = (isSprinting && (glfwGetKey(m_Window, GLFW_KEY_LEFT_ALT) == GLFW_PRESS ||
                                                               glfwGetKey(m_Window, GLFW_KEY_RIGHT_ALT) == GLFW_PRESS)) && !isSlowDown;
                    const bool isRun = isSprinting && !isSlowDown;
                    const float speed = isSlowDown
                        ? (mm->GetMotoricaWalkSpeed() * 0.7f)
                        : (isFastSprint ? mm->GetMotoricaSprintSpeed()
                                        : (isRun ? mm->GetMotoricaRunSpeed() : mm->GetMotoricaWalkSpeed()));
                    Vec3 desiredVel = hasMoveInput ? (moveDir * speed) : Vec3(0.0f, 0.0f, 0.0f);

                    float desiredYaw = mm->GetMotoricaDesiredYaw();
                    if (camera.IsAiming() && flatFront.LengthSquared() > 0.001f) {
                        desiredYaw = std::atan2(-flatFront.x, -flatFront.z);
                    } else if (hasMoveInput) {
                        desiredYaw = std::atan2(-moveDir.x, -moveDir.z);
                    }

                    const bool wasGrounded = physics->IsCharacterVirtualOnGround();
                    Vec3 capsuleHorizVel;
                    if (wasGrounded) {
                        capsuleHorizVel = mm->StepMotoricaGrounded(deltaTime, desiredVel, desiredYaw);
                        if (hasMoveInput && capsuleHorizVel.Length() < speed * 0.35f) {
                            capsuleHorizVel = moveDir * (speed * 0.85f);
                        }
                        if (jumpTriggered && hasMoveInput && capsuleHorizVel.Length() < speed * 0.85f) {
                            capsuleHorizVel = moveDir * (speed * 0.85f);
                        }
                    } else {
                        Vec3 curPhysVel = physics->GetCharacterVirtualLinearVelocity();
                        static float s_JumpArcLockTimer = 0.0f;
                        static Vec3  s_JumpArcDir = {};
                        if (jumpTriggered) {
                            s_JumpArcLockTimer = 0.28f;
                            s_JumpArcDir = hasMoveInput ? moveDir : Vec3(0.0f, 0.0f, 0.0f);
                        }
                        Vec3 airTarget;
                        if (s_JumpArcLockTimer > 0.0f) {
                            s_JumpArcLockTimer -= deltaTime;
                            float arcSpeed = std::min(Vec3(curPhysVel.x, 0.0f, curPhysVel.z).Length(),
                                                     speed * 1.1f);
                            if (s_JumpArcDir.LengthSquared() > 0.001f)
                                airTarget = s_JumpArcDir * arcSpeed;
                            else
                                airTarget = Vec3(curPhysVel.x, 0.0f, curPhysVel.z);
                        } else {
                            airTarget = hasMoveInput ? desiredVel
                                : Vec3(curPhysVel.x * 0.6f, 0.0f, curPhysVel.z * 0.6f);
                        }
                        float airLerp = std::clamp(deltaTime * 4.0f, 0.0f, 1.0f);
                        capsuleHorizVel = {
                            std::lerp(curPhysVel.x, airTarget.x, airLerp),
                            0.0f,
                            std::lerp(curPhysVel.z, airTarget.z, airLerp)
                        };
                        mm->SteerMotoricaAirborne(deltaTime, desiredYaw, hasMoveInput || camera.IsAiming());
                    }

                    physics->UpdateCharacterVirtual(capsuleHorizVel, jumpTriggered, deltaTime);
                    Vec3 newFeet = physics->GetCharacterVirtualFeetPosition();
                    Vec3 physVel = physics->GetCharacterVirtualLinearVelocity();
                    bool onGround = physics->IsCharacterVirtualOnGround();

                    if (!wasGrounded && onGround && !hasMoveInput) {
                        physics->StopCharacterVirtualHorizontalVelocity();
                        physVel = physics->GetCharacterVirtualLinearVelocity();
                        std::cout << "[HELA INPUT] Landed - horizontal momentum cleared" << std::endl;
                    }

                    mm->FinalizeMotoricaStep(deltaTime, newFeet, onGround, physVel.y,
                                             hasMoveInput ? moveDir : Vec3(0.0f, 0.0f, 0.0f),
                                             hasMoveInput ? speed : 0.0f, physics);

                    static float s_InAirTimer = 0.0f;
                    static float s_IdleFidgetTimer = 0.0f;
                    static int s_IdleFidgetIndex = 0;
                    static bool s_PrevGrounded = true;
                    static float s_PrevSpeed = 0.0f;

                    auto stopAirAction = [&](float fade) {
                        if (!mm->IsPlayingMannyAction()) return;
                        const std::string& a = mm->GetActiveMannyAction();
                        if (a == "falling idle" || a == "jumping up" ||
                            a == "hard landing" || a == "falling to roll") {
                            mm->StopMannyAction(fade);
                        }
                    };

                    if (!onGround) {
                        s_InAirTimer += deltaTime;
                        s_IdleFidgetTimer = 0.0f;
                        if (jumpTriggered) {
                            mm->PlayMannyAction("jumping up");
                        }
                        if (s_InAirTimer > 0.55f && !mm->IsPlayingMannyAction()) {
                            mm->PlayMannyAction("falling idle", true);
                        }
                    } else {
                        if (!s_PrevGrounded) {
                            if (hasMoveInput) {
                                stopAirAction(0.10f);
                            } else {
                                float horizSpeed = Vec3(physVel.x, 0.0f, physVel.z).Length();
                                if (s_InAirTimer > 0.9f) {
                                    mm->PlayMannyAction("hard landing");
                                } else if (horizSpeed > 3.5f && s_InAirTimer > 0.35f) {
                                    mm->PlayMannyAction("falling to roll");
                                } else {
                                    stopAirAction(0.12f);
                                }
                            }
                            s_InAirTimer = 0.0f;
                        }

                        if (s_PrevSpeed > 4.5f && !hasMoveInput && !isSprinting) {
                            if (!mm->IsPlayingMannyAction()) {
                                mm->PlayMannyAction("run to stop");
                            }
                        }

                        if (!hasMoveInput && !mm->IsPlayingMannyAction()) {
                            s_IdleFidgetTimer += deltaTime;
                            if (s_IdleFidgetTimer > 4.5f) {
                                static const char* kIdleFidgets[] = { "idle (2)", "idle (3)", "idle (4)", "idle (5)" };
                                mm->PlayMannyAction(kIdleFidgets[s_IdleFidgetIndex % 4]);
                                s_IdleFidgetIndex++;
                                s_IdleFidgetTimer = 0.0f;
                            }
                        } else if (hasMoveInput) {
                            s_IdleFidgetTimer = 0.0f;
                            stopAirAction(0.12f);
                            if (mm->IsPlayingMannyAction()) {
                                const std::string& act = mm->GetActiveMannyAction();
                                if ((act.find("idle") != std::string::npos && act != "falling idle") ||
                                    act == "Dance_Loop") {
                                    mm->StopMannyAction(0.12f);
                                }
                            }
                        }
                    }
                    s_PrevGrounded = onGround;
                    s_PrevSpeed = Vec3(physVel.x, 0.0f, physVel.z).Length();

                    camera.UpdateThirdPersonFromPhysics(newFeet, physVel, onGround, isSprinting || isFastSprint, deltaTime);
                } else {
                    const ThirdPersonConfig& tpCfg = camera.GetConfig();
                    float speed = isSprinting ? tpCfg.SprintSpeed : (isSlowDown ? (tpCfg.WalkSpeed * tpCfg.CrouchFactor) : tpCfg.WalkSpeed);
                    Vec3 desiredVel = moveDir * (speed * (hasMoveInput ? 1.0f : 0.0f));

                    physics->UpdateCharacterVirtual(desiredVel, jumpTriggered, deltaTime);
                    Vec3 newFeet = physics->GetCharacterVirtualFeetPosition();
                    Vec3 physVel = physics->GetCharacterVirtualLinearVelocity();
                    bool onGround = physics->IsCharacterVirtualOnGround();

                    camera.UpdateThirdPersonFromPhysics(newFeet, physVel, onGround, isSprinting, deltaTime);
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
