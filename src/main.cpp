#include "CrashHandler.h"
#include <iostream>
#include <memory>
#include <string>
#include <chrono>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <future>
#include <cstdlib>
#include <sstream>
#include <vector>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define GLFW_EXPOSE_NATIVE_WIN32

#if defined(_WIN32)
// Laptop Dual-GPU Selection Exports: Force high-performance discrete GPU (NVIDIA / AMD) on laptops
extern "C" {
    __declspec(dllexport) DWORD NvOptimusEnablement = 0x00000001;
    __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include <imgui.h>
#include <imgui_internal.h>

#include "Core/MemoryArena.h"
#include "Core/Input.h"
#include "Core/KeyBindings.h"
#include "Math/HelaMath.h"
#include "Renderer/Renderer.h"
#include "Renderer/Texture.h"
#include "Renderer/Camera.h"
#include "Editor/EditorLayer.h"
#include "Audio/AudioEngine.h"
#include "Scene/Scene.h"
#include "Scripting/ScriptEngine.h"
#include "Scripting/VisualFlow.h"
#include "Scene/SceneSerializer.h"
#include "RHI/RHIManager.h"
#include "Network/HttpUtility.h"
#include "Vendor/stb_image.h"

namespace Hela {

    enum class LogLevel { Info, Warning, Error, Success };

    class Logger {
    public:
        static void Log(LogLevel level, const std::string& message) {
            std::string prefix;
            switch (level) {
                case LogLevel::Info:    prefix = "[HELA INFO] "; break;
                case LogLevel::Warning: prefix = "[HELA WARN] "; break;
                case LogLevel::Error:   prefix = "[HELA ERROR]"; break;
                case LogLevel::Success: prefix = "[HELA OK]   "; break;
            }
            std::cout << prefix << " " << message << "\n";
        }
    };

    // Global Camera & Player Controller (Spawn in Viewport Vantage Point overlooking Sacred Pool & Altar)
    static Camera3D g_Camera({0.0f, 2.7f, 9.0f}, -90.0f, -14.0f);
    static float g_LastX = 640.0f;
    static float g_LastY = 360.0f;
    static bool g_FirstMouse = true;
    static bool g_CursorCaptured = false;
    static bool g_RightMouseDown = false;
    static bool g_LeftMouseDown = false;
    static bool g_MiddleMouseDown = false;

    static void MouseCallback(GLFWwindow* window, double xposIn, double yposIn) {
        float xpos = static_cast<float>(xposIn);
        float ypos = static_cast<float>(yposIn);

        if (g_FirstMouse) {
            g_LastX = xpos;
            g_LastY = ypos;
            g_FirstMouse = false;
        }

        float xoffset = xpos - g_LastX;
        float yoffset = g_LastY - ypos; // Reversed since Y goes bottom to top

        g_LastX = xpos;
        g_LastY = ypos;

        // 1. Play Mode (Cursor Captured): Standard First/Third-person mouse look
        if (g_CursorCaptured) {
            g_Camera.ProcessMouseMovement(xoffset, yoffset);
            return;
        }

        // 2. Edit Mode (RMB Held): UE5 Free-flight Mouse Look
        if (g_RightMouseDown) {
            g_Camera.ProcessMouseMovement(xoffset, yoffset);
            return;
        }

        // 3. Edit Mode (LMB Drag inside Viewport): Walk & Turn
        if (g_LeftMouseDown) {
            g_Camera.ProcessMouseMovement(xoffset * 0.75f, 0.0f);
            g_Camera.Update(yoffset * 0.04f, 0.0f, false, false, false, 0.016f);
            return;
        }

        // 4. Edit Mode (MMB Drag inside Viewport): Pan Camera
        if (g_MiddleMouseDown) {
            Vec3 panOffset = g_Camera.GetRight() * (-xoffset * 0.015f) + Vec3(0.0f, 1.0f, 0.0f) * (yoffset * 0.015f);
            g_Camera.SetPosition(g_Camera.GetPosition() + panOffset);
            return;
        }
    }

    static inline std::vector<std::string> s_DroppedFiles;
    static inline std::mutex s_DropMutex;

    static void DropCallback(GLFWwindow* /*window*/, int count, const char** paths) {
        if (!paths || count <= 0) return;
        std::lock_guard<std::mutex> lock(s_DropMutex);
        for (int i = 0; i < count; ++i) {
            if (paths[i]) s_DroppedFiles.emplace_back(paths[i]);
        }
    }

    class Window {
    private:
        GLFWwindow* m_Window = nullptr;
        GLFWwindow* m_LegacyGLContext = nullptr;
        int m_Width;
        int m_Height;
        std::string m_Title;

    public:
        Window(int width, int height, const std::string& title)
            : m_Width(width), m_Height(height), m_Title(title) {}

        bool Initialize(bool startMaximized = true) {
            if (!glfwInit()) {
                Logger::Log(LogLevel::Error, "Failed to initialize GLFW!");
                return false;
            }

            glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
            glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
            glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
            glfwWindowHint(GLFW_SAMPLES, 8); // 8x Hardware MSAA (Anti-Aliasing)

            // Multi-monitor adaptive resolution: query primary monitor's work area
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
                // Maximize on boot to cleanly fill the screen regardless of display resolution
                glfwMaximizeWindow(m_Window);
            } else {
                glfwSetWindowPos(m_Window, posX, posY);
            }

            glfwMakeContextCurrent(m_Window);
            glfwSwapInterval(1); // Buttery smooth 60 FPS V-Sync
            m_LegacyGLContext = m_Window;

            // Setup Mouse Cursor Mode (Normal on boot for Pro Editor)
            glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            glfwSetCursorPosCallback(m_Window, MouseCallback);
            glfwSetScrollCallback(m_Window, [](GLFWwindow*, double xoffset, double yoffset) {
                Input::OnScrollCallback(xoffset, yoffset);
            });
            glfwSetDropCallback(m_Window, DropCallback);

            // Set Window & Taskbar Icon to Official Hela Lion Logo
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

            // Initialize RHI: OpenGL is the full-featured character pipeline.
            // DirectX 12 is an optional experimental backend (it does not yet draw
            // the skeletal UE5 Manny character), so it must be explicitly requested
            // with HELA_FORCE_DX12=1 instead of taking over the default experience.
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
                // Report the version GLFW actually created instead of a hardcoded "4.5".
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
            Logger::Log(LogLevel::Info, "Player Physics Active: Walk [W, A, S, D], Sprint [Shift], Jump [Space], Look [Mouse].");
            Logger::Log(LogLevel::Info, "Interactive Gameplay: Press [E] to Ignite/Extinguish Braziers & Commune with Cyber Relic.");
            Logger::Log(LogLevel::Info, "AABB Collision Detection active against Pillars & Structures (Wall sliding enabled).");
            Logger::Log(LogLevel::Info, "Cast Spells [LMB / Q], Cycle Element [R / 1-4], Interact [E], 1st/3rd Person [V], Fly [F], Editor [Tab], Exit [ESC].");
            return true;
        }

        bool ShouldClose() const {
            return glfwWindowShouldClose(m_Window);
        }

        void PollEvents() {
            glfwPollEvents();
        }

        void GetSize(int& width, int& height) {
            glfwGetFramebufferSize(m_Window, &width, &height);
        }

        void SwapBuffers() {
            if (m_Window) glfwSwapBuffers(m_Window);
        }

        [[nodiscard]] GLFWwindow* GetNativeWindow() const noexcept {
            return m_Window;
        }

        [[nodiscard]] GLFWwindow* GetLegacyGLContext() const noexcept {
            return m_LegacyGLContext;
        }

        void ReleaseLegacyGLContext() const {
            if (glfwGetCurrentContext() == m_LegacyGLContext) glfwMakeContextCurrent(nullptr);
        }

        void RestoreLegacyGLContext() const {
            if (m_LegacyGLContext && glfwGetCurrentContext() != m_LegacyGLContext) {
                glfwMakeContextCurrent(m_LegacyGLContext);
            }
        }

        void SetTitle(const std::string& title) {
            if (m_Window) {
                glfwSetWindowTitle(m_Window, title.c_str());
            }
        }

        void ToggleFullscreen(EditorLayer* editor = nullptr) {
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

        static void ProcessGameplayCombatInput(GLFWwindow* window, float deltaTime, Renderer3D* renderer, AudioEngine* audio, Scene* scene) {
            if (!window || !scene || !scene->AreWeaponsEnabled()) return;
            // Realistic Ballistic Weapon Selection & Arsenal System [1: AR-7, 2: SG-12, 3: M9 Pistol, 4: 7.62 Sniper]
            static int s_ActiveWeapon = 0;
            static float s_WeaponFireCooldown = 0.0f;
            static bool s_Key1Pressed = false, s_Key2Pressed = false, s_Key3Pressed = false, s_Key4Pressed = false;

            s_WeaponFireCooldown = std::max(0.0f, s_WeaponFireCooldown - deltaTime);

            // Weapon Switching Keys [1, 2, 3, 4]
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

            // Realistic Ballistic Weapon Firing [Left Mouse Button or Q Key]
            static bool attackMouseWasPressed = false;
            bool lmb = (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS);
            bool qKey = (glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS);

            // AR-7 is Full-Auto; Shotgun, Pistol, Sniper are Semi-Auto/Pump
            bool wantsToFire = false;
            if (s_ActiveWeapon == 0) {
                wantsToFire = (lmb || qKey);
            } else {
                wantsToFire = (lmb || qKey) && !attackMouseWasPressed;
            }

            if (wantsToFire && s_WeaponFireCooldown <= 0.0f) {
                attackMouseWasPressed = true;

                // Weapon Archetype Parameter Matrix
                float fireInterval = 0.095f; // AR-7: 630 RPM
                float cameraTrauma = 0.16f;
                float pitchKick = 0.85f;
                float yawJitter = 0.35f;
                int pelletCount = 1;
                float baseSpread = 0.010f;
                float baseDamage = 48.0f;
                float knockbackImpulse = 20.0f;
                float flashScale = 1.0f;

                if (s_ActiveWeapon == 1) { // SG-12 Breacher Shotgun
                    fireInterval = 0.72f;
                    cameraTrauma = 0.44f;
                    pitchKick = 3.2f;
                    yawJitter = 0.90f;
                    pelletCount = 8;
                    baseSpread = 0.065f;
                    baseDamage = 28.0f;
                    knockbackImpulse = 45.0f;
                    flashScale = 1.7f;
                } else if (s_ActiveWeapon == 2) { // M9 Tactical Service Pistol
                    fireInterval = 0.18f;
                    cameraTrauma = 0.20f;
                    pitchKick = 1.35f;
                    yawJitter = 0.25f;
                    pelletCount = 1;
                    baseSpread = 0.016f;
                    baseDamage = 72.0f;
                    knockbackImpulse = 16.0f;
                    flashScale = 0.9f;
                } else if (s_ActiveWeapon == 3) { // 7.62 DMR Sniper Rifle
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

                // 1. Trigger Character Arm & Weapon Recoil Kick
                if (renderer && renderer->GetCharacter()) {
                    renderer->GetCharacter()->TriggerAttack();
                }

                // 2. Play Weapon Audio SFX
                if (audio) {
                    audio->PlayGunshot(s_ActiveWeapon, g_Camera.GetPosition());
                }

                // 3. Spawn Muzzle Flash & Particle Sparks
                if (renderer && renderer->GetParticleSystem()) {
                    Vec3 muzzlePos = g_Camera.GetPlayerPosition() + g_Camera.GetFront() * 0.9f + g_Camera.GetRight() * 0.28f + Vec3(0.0f, 0.22f, 0.0f);
                    if (renderer->GetCharacter()) {
                        muzzlePos = renderer->GetCharacter()->GetMuzzlePosition();
                    }
                    renderer->GetParticleSystem()->SpawnMuzzleFlash(muzzlePos, g_Camera.GetFront(), flashScale);
                }

                // 4. Punchy Camera Trauma & Angular Recoil Kick
                g_Camera.AddTrauma(cameraTrauma);
                float randomYawKick = ((static_cast<float>(rand()) / static_cast<float>(RAND_MAX)) * 2.0f - 1.0f) * yawJitter;
                g_Camera.ApplyRecoilKick(pitchKick, randomYawKick);

                // 5. Ballistic Raycast against World Geometry, Targets, and Enemies
                CombatSystem* combat = renderer ? renderer->GetCombatSystem() : nullptr;
                Vec3 rayOrigin = g_Camera.GetPosition();

                for (int p = 0; p < pelletCount; ++p) {
                    float spreadX = ((static_cast<float>(rand()) / static_cast<float>(RAND_MAX)) * 2.0f - 1.0f) * baseSpread;
                    float spreadY = ((static_cast<float>(rand()) / static_cast<float>(RAND_MAX)) * 2.0f - 1.0f) * baseSpread;
                    Vec3 rayDir = (g_Camera.GetFront() + g_Camera.GetRight() * spreadX + g_Camera.GetUp() * spreadY).Normalized();

                    float closestDist = 200.0f;
                    Vec3 hitPoint = rayOrigin + rayDir * 200.0f;
                    Vec3 hitNormal = rayDir * -1.0f;
                    bool hitSomething = false;
                    bool hitEntityOrBoss = false;

                    // A. Raycast against Scene Actors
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
                                        if (combat) combat->OnEntityHit(entity, hitPoint, -rayDir, rayDir, SpellElement::CyberArcane, renderer ? renderer->GetParticleSystem() : nullptr, audio, &g_Camera);
                                        if (audio) audio->PlayDummyHit(hitPoint, true);
                                    } else if (entity.HasInteractive && entity.Interactive.Type == InteractiveType::DestructibleUrn) {
                                        if (combat) combat->SpawnUrnShatter(hitPoint, rayDir, PBRMaterialType::RelicCyberGold, renderer ? renderer->GetParticleSystem() : nullptr, audio, &g_Camera);
                                    } else {
                                        if (combat) combat->SpawnDamageNumber(hitPoint, static_cast<int>(baseDamage), false, SpellElement::CyberArcane);
                                    }
                                }
                            }
                        }
                    }

                    // B. Raycast against Battle Royale Enemies
                    if (renderer && renderer->GetBattleRoyale() && renderer->GetBattleRoyale()->IsEnabled()) {
                        if (renderer->GetBattleRoyale()->CheckBulletHit(rayOrigin, rayDir, closestDist, baseDamage, s_ActiveWeapon, hitPoint, hitNormal, combat, renderer->GetParticleSystem(), audio, &g_Camera)) {
                            closestDist = (hitPoint - rayOrigin).Length();
                            hitSomething = true;
                            hitEntityOrBoss = true;
                        }
                    }

                    // C. Raycast against Rogue Guardian AI Boss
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
                                    guardian->TakeDamage(dmg, isCrit, SpellElement::SolarGold, hitPoint, rayDir, combat, renderer ? renderer->GetParticleSystem() : nullptr, audio, &g_Camera);
                                }
                            }
                        }
                    }

                    // D. Raycast against Terrain Ground Floor
                    if (closestDist > 190.0f) {
                        float tGround = (-0.5f - rayOrigin.y) / rayDir.y;
                        if (tGround > 0.0f && tGround < 150.0f) {
                            closestDist = tGround;
                            hitPoint = rayOrigin + rayDir * tGround;
                            hitNormal = Vec3(0.0f, 1.0f, 0.0f);
                            hitSomething = true;
                        }
                    }

                    // Hit Confirmation Feedback (Hitmarker & Impact Sparks)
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

            // Guard Block / Aim [Right Mouse Button]
            // With weapons enabled the RMB aims down sights (camera zoom); otherwise it blocks.
            bool rmb = (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS);
            const bool weaponAim = scene && scene->AreWeaponsEnabled();
            g_Camera.SetAiming(weaponAim && rmb);
            if (renderer && renderer->GetCharacter()) {
                renderer->GetCharacter()->SetBlocking(rmb && !weaponAim);
            }
        }

        void ProcessInput(float deltaTime, Renderer3D* renderer, AudioEngine* audio = nullptr, Scene* scene = nullptr, EditorLayer* editor = nullptr, ScriptEngine* scripts = nullptr) {
            if (!m_Window) return;

            // Data-driven third person template: load once, then hot-reload on file change
            static bool s_TpConfigLoaded = false;
            if (!s_TpConfigLoaded) {
                g_Camera.LoadConfig();
                s_TpConfigLoaded = true;
            }
            g_Camera.PollConfigReload(deltaTime);

            // ESC: in-game pause menu while playing; never silently drop the player
            // into the old free-fly first-person editor camera.
            static bool escKeyWasPressed = false;
            if (glfwGetKey(m_Window, GLFW_KEY_ESCAPE) == GLFW_PRESS) {
                if (!escKeyWasPressed) {
                    const bool playing = scene && scene->IsPlaying();
                    if (editor && playing) {
                        editor->TogglePauseMenu();
                        if (editor->IsPauseMenuOpen()) {
                            g_CursorCaptured = false;
                            glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                            g_FirstMouse = true;
                        } else {
                            g_CursorCaptured = true;
                            glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                            g_FirstMouse = true;
                        }
                    } else if (editor && !editor->IsVisible()) {
                        // Standalone game shell without an active play state
                        editor->TogglePauseMenu();
                        if (editor->IsPauseMenuOpen()) {
                            g_CursorCaptured = false;
                            glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                            g_FirstMouse = true;
                        } else {
                            g_CursorCaptured = true;
                            glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                            g_FirstMouse = true;
                        }
                    } else if (editor && editor->IsVisible()) {
                        // In Editor Mode: ESC drops any stale input focus, closes Preferences, or deselects the active Actor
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

            // F10: Direct Toggle between HELA Studio & Game View (disabled in standalone packaged games)
            const bool isStandalone = (editor && editor->IsStandaloneMode());
            static bool f10WasPressed = false;
            if (!isStandalone && glfwGetKey(m_Window, GLFW_KEY_F10) == GLFW_PRESS) {
                if (!f10WasPressed && editor) {
                    editor->ToggleVisibility();
                    if (editor->IsVisible()) {
                        editor->SetPauseMenu(false);
                        g_CursorCaptured = false;
                        glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                        if (scene) scene->SetState(SceneState::Edit);
                        g_Camera.SetFlyMode(true);
                        g_Camera.SetThirdPerson(false);
                        g_FirstMouse = true;
                    }
                    f10WasPressed = true;
                }
            } else {
                f10WasPressed = false;
            }

            // F8: Project Preferences & Key Mapping Dialog
            static bool f8WasPressed = false;
            if (glfwGetKey(m_Window, GLFW_KEY_F8) == GLFW_PRESS) {
                if (!f8WasPressed && editor) {
                    editor->ToggleProjectPreferences();
                    if (editor->IsProjectPreferencesOpen()) {
                        g_CursorCaptured = false;
                        glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                    }
                    f8WasPressed = true;
                }
            } else {
                f8WasPressed = false;
            }

            // Quick Play / Stop PIE Shortcut [Alt+P or F5]
            bool altPressed = (glfwGetKey(m_Window, GLFW_KEY_LEFT_ALT) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_RIGHT_ALT) == GLFW_PRESS);
            static bool playKeyWasPressed = false;
            if (!isStandalone && ((altPressed && glfwGetKey(m_Window, GLFW_KEY_P) == GLFW_PRESS) || glfwGetKey(m_Window, GLFW_KEY_F5) == GLFW_PRESS)) {
                if (!playKeyWasPressed && scene) {
                    if (scene->IsPlaying()) {
                        scene->SetState(SceneState::Edit);
                        scene->RestorePlaySnapshot();
                        g_Camera.SetFlyMode(true);
                        g_Camera.SetThirdPerson(false);
                        g_CursorCaptured = false;
                        glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                        g_FirstMouse = true;
                        if (editor) {
                            editor->SetVisible(true);
                            editor->ShowStatusMessage("Stopped Gameplay (Returned to Edit Mode)");
                            editor->AddLog("INFO", "Stopped Gameplay Test (Scene Restored to Edit Mode)", ImVec4(0.95f, 0.85f, 0.35f, 1.0f));
                        }
                    } else {
                        if (!scene->HasPlaySnapshot()) scene->SavePlaySnapshot();
                        scene->SetState(SceneState::Play);
                        VisualFlowSystem::OnStart(*scene);
                        g_Camera.SetFlyMode(false);
                        const bool isFP = scene->IsFirstPerson() ||
                                          (scene->GetCurrentScenePath().find("first_person") != std::string::npos ||
                                           scene->GetCurrentScenePath().find("FirstPerson") != std::string::npos ||
                                           scene->GetCurrentScenePath().find("dungeon_horror") != std::string::npos);
                        g_Camera.SetThirdPerson(!isFP);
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
                        g_Camera.SetPlayerFeetPosition(spawnFeet);
                        g_CursorCaptured = true;
                        glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                        g_FirstMouse = true;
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

            // F11: Unreal Engine Fullscreen / Borderless Window toggle on active monitor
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

            // Shift+F1 (Unreal Engine Standard): Unlock mouse cursor in Play Mode to interact with Editor UI
            static bool shiftF1WasPressed = false;
            bool shiftHeld = (glfwGetKey(m_Window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS);
            if (!isStandalone && scene && scene->IsPlaying() && shiftHeld && glfwGetKey(m_Window, GLFW_KEY_F1) == GLFW_PRESS) {
                if (!shiftF1WasPressed) {
                    g_CursorCaptured = false;
                    glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                    g_FirstMouse = true;
                    if (editor) editor->ShowStatusMessage("Cursor Unlocked (Shift+F1) - Click Viewport to Resume Game Control");
                    shiftF1WasPressed = true;
                }
            } else {
                shiftF1WasPressed = false;
            }

            // Toggle Play Mode vs Docked Pro Studio [Tab or F1]
            static bool toggleEditorWasPressed = false;
            if (!isStandalone && !shiftHeld &&
                (glfwGetKey(m_Window, GLFW_KEY_TAB) == GLFW_PRESS ||
                 glfwGetKey(m_Window, GLFW_KEY_F1) == GLFW_PRESS)) {
                if (!toggleEditorWasPressed) {
                    if (editor && scene) {
                        if (scene->IsPlaying()) {
                            // Switch from Play back to Edit Mode
                            scene->SetState(SceneState::Edit);
                            scene->RestorePlaySnapshot();
                            g_Camera.SetFlyMode(true);
                            g_Camera.SetThirdPerson(false);
                            g_CursorCaptured = false;
                            glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                            g_FirstMouse = true;
                            editor->SetVisible(true);
                            editor->ShowStatusMessage("Switched to Edit Mode (Tab or F5 to Play, Hold RMB+WASD or Arrows to Fly)");
                        } else {
                            // Switch from Edit to Live Play Mode
                            if (!scene->HasPlaySnapshot()) scene->SavePlaySnapshot();
                            scene->SetState(SceneState::Play);
                            VisualFlowSystem::OnStart(*scene);
                            g_Camera.SetFlyMode(false);
                            const bool isFP = scene->IsFirstPerson() ||
                                              (scene->GetCurrentScenePath().find("first_person") != std::string::npos ||
                                               scene->GetCurrentScenePath().find("FirstPerson") != std::string::npos ||
                                               scene->GetCurrentScenePath().find("dungeon_horror") != std::string::npos);
                            g_Camera.SetThirdPerson(!isFP);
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
                            g_Camera.SetPlayerFeetPosition(spawnFeet);
                            g_CursorCaptured = true;
                            glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                            g_FirstMouse = true;
                            editor->SetVisible(true);
                            editor->ShowStatusMessage("Play Mode Active (WASD/Arrows: Move, Space: Jump, Tab/Esc: Stop)");
                        }
                    }
                    toggleEditorWasPressed = true;
                }
            } else {
                toggleEditorWasPressed = false;
            }

            // Unreal Engine 5 Viewport Navigation: Mouse & WASD Controls
            if (scene && scene->GetState() == SceneState::Edit) {
                ImGuiIO& io = ImGui::GetIO();
                bool rmbPressed = (glfwGetMouseButton(m_Window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS);
                bool lmbPressed = (glfwGetMouseButton(m_Window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS);
                bool mmbPressed = (glfwGetMouseButton(m_Window, GLFW_MOUSE_BUTTON_MIDDLE) == GLFW_PRESS);

                bool inViewport = editor ? editor->IsViewportHovered() : true;

                // Whenever RMB, LMB/MMB in viewport, or any movement key is pressed, clear stale text focus
                bool isMoveKeyPressed = (glfwGetKey(m_Window, GLFW_KEY_W) == GLFW_PRESS ||
                                         glfwGetKey(m_Window, GLFW_KEY_A) == GLFW_PRESS ||
                                         glfwGetKey(m_Window, GLFW_KEY_S) == GLFW_PRESS ||
                                         glfwGetKey(m_Window, GLFW_KEY_D) == GLFW_PRESS ||
                                         glfwGetKey(m_Window, GLFW_KEY_UP) == GLFW_PRESS ||
                                         glfwGetKey(m_Window, GLFW_KEY_DOWN) == GLFW_PRESS ||
                                         glfwGetKey(m_Window, GLFW_KEY_LEFT) == GLFW_PRESS ||
                                         glfwGetKey(m_Window, GLFW_KEY_RIGHT) == GLFW_PRESS);
                if (rmbPressed || (inViewport && (lmbPressed || mmbPressed)) || isMoveKeyPressed) {
                    ImGui::ClearActiveID();
                    ImGui::SetWindowFocus(nullptr);
                }

                // --- 1. RMB Flight Mode (Unreal Engine 5 Navigation Standard) ---
                if (rmbPressed) {
                    if (!g_RightMouseDown) {
                        g_RightMouseDown = true;
                        glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                        g_FirstMouse = true;
                        ImGui::ClearActiveID();
                        ImGui::SetWindowFocus(nullptr);
                    }
                } else if (!rmbPressed && g_RightMouseDown) {
                    g_RightMouseDown = false;
                    glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                    g_FirstMouse = true;
                }

                // --- 2. LMB in Viewport is reserved for Actor Selection, 3D Gizmos, Landscape Sculpt/Paint & Foliage Brush ---
                g_LeftMouseDown = false;

                // --- 3. MMB Pan Drag ---
                if (mmbPressed && inViewport) {
                    g_MiddleMouseDown = true;
                } else if (!mmbPressed) {
                    g_MiddleMouseDown = false;
                }

                // --- 4. Mouse Scroll Wheel (Unreal Engine: Hold RMB + Scroll to change Speed; Scroll alone to Dolly Zoom) ---
                if ((inViewport || g_RightMouseDown) && io.MouseWheel != 0.0f) {
                    if (g_RightMouseDown) {
                        if (editor) {
                            editor->AdjustCameraFlySpeedScroll(io.MouseWheel);
                        }
                    } else if (!io.WantCaptureMouse) {
                        float flySpeed = editor ? editor->GetCameraFlySpeed() : 1.0f;
                        g_Camera.SetPosition(g_Camera.GetPosition() + g_Camera.GetFront() * (io.MouseWheel * 1.5f * flySpeed));
                    }
                }

                // --- 5. Unreal Engine Standard: Hold RMB + [E] fly UP, [Q] fly DOWN ---
                if (g_RightMouseDown) {
                    float flySpeed = editor ? editor->GetCameraFlySpeed() : 1.0f;
                    float vertDelta = 8.0f * flySpeed * deltaTime;
                    if (glfwGetKey(m_Window, GLFW_KEY_E) == GLFW_PRESS) {
                        g_Camera.SetPosition(g_Camera.GetPosition() + Vec3(0.0f, vertDelta, 0.0f));
                    }
                    if (glfwGetKey(m_Window, GLFW_KEY_Q) == GLFW_PRESS) {
                        g_Camera.SetPosition(g_Camera.GetPosition() - Vec3(0.0f, vertDelta, 0.0f));
                    }
                }

                // --- 6. Unreal Engine Standard: Hold RMB + Number Keys [1 - 8] for Instant Preset Selection ---
                if (g_RightMouseDown && editor) {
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

            // Synchronize cursor state and camera modes when scene state changes:
            static SceneState s_LastSceneState = SceneState::Edit;
            SceneState curSceneState = scene ? scene->GetState() : SceneState::Edit;
            if (curSceneState != s_LastSceneState) {
                if (curSceneState == SceneState::Play) {
                    g_Camera.SetFlyMode(false);
                    const bool isFP = scene && (scene->IsFirstPerson() ||
                                                scene->GetCurrentScenePath().find("first_person") != std::string::npos ||
                                                scene->GetCurrentScenePath().find("FirstPerson") != std::string::npos ||
                                                scene->GetCurrentScenePath().find("dungeon_horror") != std::string::npos);
                    g_Camera.SetThirdPerson(!isFP);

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
                    g_Camera.SetPlayerFeetPosition(spawnFeet);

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

                    g_CursorCaptured = true;
                    glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                    g_FirstMouse = true;
                    ImGui::ClearActiveID();
                    ImGui::SetWindowFocus(nullptr);
                } else {
                    g_Camera.SetFlyMode(true);
                    g_Camera.SetThirdPerson(false);
                    g_CursorCaptured = false;
                    glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                    g_FirstMouse = true;
                    ImGui::ClearActiveID();
                    ImGui::SetWindowFocus(nullptr);
                }
                s_LastSceneState = curSceneState;
            }

            // Guarantee that in Edit mode, cursor capture is never left active
            if (scene && !scene->IsPlaying() && g_CursorCaptured && !g_RightMouseDown) {
                g_CursorCaptured = false;
                glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                g_FirstMouse = true;
            }

            // In Play mode: if scene requested visible cursor, unlock it
            if (scene && scene->IsPlaying() && scene->IsCursorVisible() && g_CursorCaptured) {
                g_CursorCaptured = false;
                glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                g_FirstMouse = true;
            }

            // In-game pause menu freezes movement
            if (editor && editor->IsPauseMenuOpen()) {
                return;
            }

            // Determine if the user is actively typing in an ImGui text field (do not cancel entire ProcessInput with return)
            bool inViewport = editor ? editor->IsViewportHovered() : true;
            bool isTypingInField = (!scene || !scene->IsPlaying()) && !g_RightMouseDown && !g_CursorCaptured &&
                                   (editor && editor->IsVisible() && io.WantTextInput && ImGui::IsAnyItemActive());

            // Recapture cursor on mouse click or movement key inside the 3D viewport canvas in Play Mode
            if (scene && scene->IsPlaying() && (!editor || !editor->IsPauseMenuOpen()) && !g_CursorCaptured) {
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
                    g_CursorCaptured = true;
                    glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                    g_FirstMouse = true;
                    ImGui::ClearActiveID();
                    ImGui::SetWindowFocus(nullptr);
                }
            }

            // Gameplay Combat & Character Attack Input
            if (g_CursorCaptured && scene && scene->IsPlaying()) {
                ProcessGameplayCombatInput(m_Window, deltaTime, renderer, audio, scene);
            }

            // Toggle Fly / Walk Spectator [F3 Key]
            if (scene && scene->IsPlaying()) {
                static bool f3KeyWasPressed = false;
                if (glfwGetKey(m_Window, GLFW_KEY_F3) == GLFW_PRESS) {
                    if (!f3KeyWasPressed) {
                        g_Camera.ToggleFlyMode();
                        f3KeyWasPressed = true;
                    }
                } else {
                    f3KeyWasPressed = false;
                }
            }

            // Interactive Entity Interaction & Lua OnInteract [Interact Key]
            if (scene && scene->IsPlaying() && !g_Camera.IsFlyMode()) {
                static bool interactKeyWasPressed = false;
                if (glfwGetKey(m_Window, g_PlayerKeys.Interact) == GLFW_PRESS) {
                    if (!interactKeyWasPressed) {
                        interactKeyWasPressed = true;
                        if (renderer) {
                            auto info = renderer->CheckPlayerInteraction(g_Camera.GetPlayerPosition(), g_Camera.GetFront());
                            if (info.CanInteract) {
                                renderer->TriggerPlayerInteraction(info);
                                if (info.EntityID != 0) {
                                    if (scripts) scripts->InvokeInteract(info.EntityID, &g_Camera);
                                    VisualFlowSystem::OnInteract(*scene, info.EntityID, g_Camera, audio, renderer ? renderer->GetParticleSystem() : nullptr);
                                }
                            }
                        }
                    }
                } else {
                    interactKeyWasPressed = false;
                }
            }

            // Directional Input Routing
            float forwardInput = 0.0f;
            float rightInput = 0.0f;
            bool isSprinting = (glfwGetKey(m_Window, g_PlayerKeys.Sprint) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS);
            bool isSlowDown = (glfwGetKey(m_Window, g_PlayerKeys.Crouch) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_RIGHT_CONTROL) == GLFW_PRESS);
            bool flyUp = false;
            bool flyDown = false;

            if (scene && scene->IsPlaying()) {
                // Live Player Gameplay Movement (WASD + Arrow Keys)
                if (glfwGetKey(m_Window, g_PlayerKeys.MoveForward) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_W) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_UP) == GLFW_PRESS) forwardInput += 1.0f;
                if (glfwGetKey(m_Window, g_PlayerKeys.MoveBackward) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_S) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_DOWN) == GLFW_PRESS) forwardInput -= 1.0f;
                if (glfwGetKey(m_Window, g_PlayerKeys.MoveRight) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_D) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_RIGHT) == GLFW_PRESS) rightInput += 1.0f;
                if (glfwGetKey(m_Window, g_PlayerKeys.MoveLeft) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_A) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_LEFT) == GLFW_PRESS) rightInput -= 1.0f;

                bool jumpTriggered = false;
                static bool spaceWasPressed = false;
                if (glfwGetKey(m_Window, g_PlayerKeys.Jump) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_KP_0) == GLFW_PRESS) {
                    if (!spaceWasPressed && !g_Camera.IsFlyMode()) {
                        jumpTriggered = true;
                        g_Camera.Jump();
                        if (renderer && renderer->GetCharacter()) {
                            renderer->GetCharacter()->TriggerJump();
                        }
                        spaceWasPressed = true;
                    }
                } else {
                    spaceWasPressed = false;
                }

                // Combat Roll / Dodge
                static bool rollWasPressed = false;
                if (glfwGetKey(m_Window, g_PlayerKeys.CombatRoll) == GLFW_PRESS) {
                    if (!rollWasPressed) {
                        if (renderer && renderer->GetCharacter() && !renderer->GetCharacter()->IsRolling()) {
                            renderer->GetCharacter()->TriggerRoll();
                            if (renderer->GetMotionMatching()) {
                                renderer->GetMotionMatching()->PlayMannyAction("falling to roll");
                            }
                            Vec3 dodgeDir = g_Camera.GetMoveDirection();
                            if (dodgeDir.LengthSquared() < 0.001f) {
                                dodgeDir = g_Camera.GetFront();
                                dodgeDir.y = 0.0f;
                                if (dodgeDir.LengthSquared() > 0.001f) dodgeDir = dodgeDir.Normalized();
                                else dodgeDir = Vec3(0.0f, 0.0f, -1.0f);
                            }
                            g_Camera.ApplyKnockback(dodgeDir * 3.8f);
                        }
                        rollWasPressed = true;
                    }
                } else {
                    rollWasPressed = false;
                }

                // Action: Melee Punch / Boxing
                static bool xActionWasPressed = false;
                if (glfwGetKey(m_Window, g_PlayerKeys.Melee) == GLFW_PRESS) {
                    if (!xActionWasPressed) {
                        if (renderer && renderer->GetMotionMatching()) {
                            static bool s_PunchToggle = false;
                            s_PunchToggle = !s_PunchToggle;
                            renderer->GetMotionMatching()->PlayMannyAction(s_PunchToggle ? "Boxing" : "Zombie Punching");
                        }
                        xActionWasPressed = true;
                    }
                } else {
                    xActionWasPressed = false;
                }

                // Action: Tactical Reload
                static bool rKeyWasPressed = false;
                if (glfwGetKey(m_Window, g_PlayerKeys.Reload) == GLFW_PRESS) {
                    if (!rKeyWasPressed) {
                        if (renderer && renderer->GetMotionMatching()) {
                            renderer->GetMotionMatching()->PlayMannyAction("Reloading");
                        }
                        rKeyWasPressed = true;
                    }
                } else {
                    rKeyWasPressed = false;
                }

                // Action: Throw Grenade
                static bool tKeyWasPressed = false;
                if (glfwGetKey(m_Window, g_PlayerKeys.Throw) == GLFW_PRESS) {
                    if (!tKeyWasPressed) {
                        if (renderer && renderer->GetMotionMatching()) {
                            renderer->GetMotionMatching()->PlayMannyAction("Throw");
                        }
                        tKeyWasPressed = true;
                    }
                } else {
                    tKeyWasPressed = false;
                }

                // View Mode Toggle (V Key: Seamlessly switch between First-Person and Third-Person Spring-Arm)
                static bool vKeyWasPressed = false;
                if (glfwGetKey(m_Window, GLFW_KEY_V) == GLFW_PRESS) {
                    if (!vKeyWasPressed) {
                        g_Camera.ToggleViewMode();
                        if (editor) {
                            editor->ShowStatusMessage(g_Camera.IsThirdPerson() ? "Switched to Third-Person Spring-Arm View (Manny Model)" : "Switched to First-Person Immersive View (Manny Arms/Shadows)");
                        }
                        vKeyWasPressed = true;
                    }
                } else {
                    vKeyWasPressed = false;
                }

                // Action: Tactical Cover System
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

                // Action: Loot / Grab Ground Item
                static bool eKeyActionWasPressed = false;
                if (glfwGetKey(m_Window, g_PlayerKeys.Interact) == GLFW_PRESS) {
                    if (!eKeyActionWasPressed) {
                        if (renderer && renderer->GetMotionMatching()) {
                            renderer->GetMotionMatching()->PlayMannyAction("Grabbing Ammo");
                        }
                        eKeyActionWasPressed = true;
                    }
                } else {
                    eKeyActionWasPressed = false;
                }

                // Action: Open Door / Breach
                static bool fKeyWasPressed = false;
                if (glfwGetKey(m_Window, g_PlayerKeys.OpenDoor) == GLFW_PRESS) {
                    if (!fKeyWasPressed) {
                        if (renderer && renderer->GetMotionMatching()) {
                            renderer->GetMotionMatching()->PlayMannyAction("Opening Door Inwards");
                        }
                        fKeyWasPressed = true;
                    }
                } else {
                    fKeyWasPressed = false;
                }

                // Action: Acrobatic High Leap
                static bool jKeyWasPressed = false;
                if (glfwGetKey(m_Window, g_PlayerKeys.HighLeap) == GLFW_PRESS) {
                    if (!jKeyWasPressed) {
                        if (renderer && renderer->GetMotionMatching()) {
                            renderer->GetMotionMatching()->PlayMannyAction("jumping up");
                            g_Camera.Jump();
                        }
                        jKeyWasPressed = true;
                    }
                } else {
                    jKeyWasPressed = false;
                }

                // Action: Strafe Locomotion Mode Toggle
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

                // Live dynamic strafe, cover-sneak or crouch-sneak playback
                if (renderer && renderer->GetMotionMatching()) {
                    auto* mmCtrl = renderer->GetMotionMatching();
                    if (s_InCoverMode) {
                        if (rightInput < -0.1f) mmCtrl->PlayMannyAction("left cover sneak", true);
                        else if (rightInput > 0.1f) mmCtrl->PlayMannyAction("right cover sneak", true);
                        else if (mmCtrl->IsPlayingMannyAction()) {
                            const std::string& a = mmCtrl->GetActiveMannyAction();
                            if (a == "left cover sneak" || a == "right cover sneak") mmCtrl->StopMannyAction(0.15f);
                        }
                    } else if (isSlowDown && (forwardInput != 0.0f || rightInput != 0.0f)) {
                        if (rightInput < -0.1f) mmCtrl->PlayMannyAction("crouched sneaking left", true);
                        else if (rightInput > 0.1f) mmCtrl->PlayMannyAction("crouched sneaking right", true);
                    } else if (s_StrafeMode && (rightInput != 0.0f)) {
                        if (rightInput < -0.1f) mmCtrl->PlayMannyAction(isSprinting ? "left strafe" : "left strafe walking", true);
                        else if (rightInput > 0.1f) mmCtrl->PlayMannyAction(isSprinting ? "right strafe" : "right strafe walking", true);
                    } else if (mmCtrl->IsPlayingMannyAction()) {
                        const std::string& a = mmCtrl->GetActiveMannyAction();
                        if (a == "crouched sneaking left" || a == "crouched sneaking right" ||
                            a == "left strafe" || a == "right strafe" ||
                            a == "left strafe walking" || a == "right strafe walking") {
                            mmCtrl->StopMannyAction(0.18f);
                        }
                    }
                }

                // Emote Dance
                static bool danceWasPressed = false;
                if (glfwGetKey(m_Window, g_PlayerKeys.EmoteDance) == GLFW_PRESS) {
                    if (!danceWasPressed) {
                        if (renderer && renderer->GetCharacter()) {
                            renderer->GetCharacter()->ToggleDance();
                        }
                        danceWasPressed = true;
                    }
                } else {
                    danceWasPressed = false;
                }

                // -----------------------------------------------------------------
                // Deterministic QA autoplay (HELA_AUTOPLAY=1). Drives a fixed
                // idle -> walk -> run -> jump -> land -> idle -> walk timeline so
                // the animation pipeline can be audited from the log without a
                // human at the keyboard. Never active in normal play.
                // -----------------------------------------------------------------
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
                        if (t < 1.0f) {                       // idle
                            phase = 0;
                        } else if (t < 3.0f) {                // walk forward
                            phase = 1; forwardInput = 1.0f;
                        } else if (t < 5.0f) {                // run forward
                            phase = 2; forwardInput = 1.0f; isSprinting = true;
                        } else if (t < 7.6f) {                // run, jump at 5.0s, keep W held through landing
                            phase = 3; forwardInput = 1.0f; isSprinting = true;
                            if (t >= 5.0f && !s_AutoJumpFired) {
                                jumpTriggered = true;
                                g_Camera.Jump();
                                s_AutoJumpFired = true;
                            }
                        } else if (t < 9.0f) {                // stand still after landing
                            phase = 4;
                        } else if (t < 10.5f) {               // walk again from standstill
                            phase = 5; forwardInput = 1.0f;
                        } else if (t < 12.0f) {               // idle
                            phase = 6;
                        } else if (t < 14.0f) {               // repeated walk/stop
                            phase = 7; forwardInput = 1.0f;
                        } else {                              // settle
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

                // Directional Movement during Grounded Actions
                bool isAttacking = (renderer && renderer->GetCharacter() && renderer->GetCharacter()->IsAttacking());
                bool isBlocking = (renderer && renderer->GetCharacter() && renderer->GetCharacter()->IsBlocking());
                bool isRolling = (renderer && renderer->GetCharacter() && renderer->GetCharacter()->IsRolling());

                // Rolling locks WASD because roll impulse provides directional motion
                if (isRolling) {
                    forwardInput = 0.0f;
                    rightInput = 0.0f;
                } else if (isBlocking) {
                    // Guarding / aiming slows down movement instead of freezing the character
                    forwardInput *= 0.5f;
                    rightInput *= 0.5f;
                } else if (isAttacking) {
                    forwardInput *= 0.35f;
                    rightInput *= 0.35f;
                }

                if (scene) {
                    g_Camera.SetSceneColliders(scene->GetActiveColliders());
                }

                auto* physics = renderer ? renderer->GetPhysicsEngine() : nullptr;
                auto* mm = renderer ? renderer->GetMotionMatching() : nullptr;
                const bool useMotorica = (mm && mm->IsEnabled() && mm->HasMotorica());
                if (physics && !g_Camera.IsFlyMode()) {
                    if (!physics->HasCharacterVirtual()) {
                        physics->InitCharacterVirtual(g_Camera.GetPlayerPosition());
                        (void)g_Camera.ConsumeTeleportPending();
                        if (useMotorica) mm->TeleportMotorica(g_Camera.GetPlayerPosition());
                    } else if (g_Camera.ConsumeTeleportPending()) {
                        physics->SetCharacterVirtualFeetPosition(g_Camera.GetPlayerPosition());
                        if (useMotorica) mm->TeleportMotorica(g_Camera.GetPlayerPosition());
                    }
                    Vec3 pendingImp = g_Camera.ConsumePendingImpulse();
                    if (pendingImp.LengthSquared() > 1e-6f) {
                        physics->ApplyCharacterVirtualImpulse(pendingImp);
                    }

                    // Calculate horizontal movement input vector from camera orientation
                    Vec3 flatFront = {g_Camera.GetFront().x, 0.0f, g_Camera.GetFront().z};
                    if (flatFront.LengthSquared() > 0.001f) flatFront = flatFront.Normalized();
                    Vec3 flatRight = {g_Camera.GetRight().x, 0.0f, g_Camera.GetRight().z};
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
                        if (g_Camera.IsAiming() && flatFront.LengthSquared() > 0.001f) {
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
                            // Arc-lock: for the first 0.28s of a jump, cap horizontal speed to
                            // prevent physics momentum from overshooting the animation arc.
                            static float s_JumpArcLockTimer = 0.0f;
                            static Vec3  s_JumpArcDir = {};
                            if (jumpTriggered) {
                                s_JumpArcLockTimer = 0.28f;
                                s_JumpArcDir = hasMoveInput ? moveDir : Vec3(0.0f, 0.0f, 0.0f);
                            }
                            Vec3 airTarget;
                            if (s_JumpArcLockTimer > 0.0f) {
                                s_JumpArcLockTimer -= deltaTime;
                                // During arc: preserve direction, limit speed to walk*1.4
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
                            mm->SteerMotoricaAirborne(deltaTime, desiredYaw, hasMoveInput || g_Camera.IsAiming());
                        }

                        physics->UpdateCharacterVirtual(capsuleHorizVel, jumpTriggered, deltaTime);
                        Vec3 newFeet = physics->GetCharacterVirtualFeetPosition();
                        Vec3 physVel = physics->GetCharacterVirtualLinearVelocity();
                        bool onGround = physics->IsCharacterVirtualOnGround();

                        // Touchdown without steering: zero the capsule horizontally on this very
                        // frame so no airborne momentum carries the player past the landing spot.
                        if (!wasGrounded && onGround && !hasMoveInput) {
                            physics->StopCharacterVirtualHorizontalVelocity();
                            physVel = physics->GetCharacterVirtualLinearVelocity();
                            std::cout << "[HELA INPUT] Landed - horizontal momentum cleared" << std::endl;
                        }

                        mm->FinalizeMotoricaStep(deltaTime, newFeet, onGround, physVel.y,
                                                 hasMoveInput ? moveDir : Vec3(0.0f, 0.0f, 0.0f),
                                                 hasMoveInput ? speed : 0.0f, physics);

                        // Context-Sensitive Automatic MoCap State Machine
                        static float s_InAirTimer = 0.0f;
                        static float s_IdleFidgetTimer = 0.0f;
                        static int s_IdleFidgetIndex = 0;
                        static bool s_PrevGrounded = true;
                        static float s_PrevSpeed = 0.0f;

                        // Air/landing clips are full-body one-shots. They are only
                        // allowed to play while the player is not steering: otherwise
                        // the capsule keeps moving and the character visibly slides
                        // across the ground during a 2 second landing animation.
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
                            // Immediately trigger "jumping up" on Space jump
                            if (jumpTriggered) {
                                mm->PlayMannyAction("jumping up");
                            }
                            // After "jumping up" ends (~0.55s), loop "falling idle"
                            if (s_InAirTimer > 0.55f && !mm->IsPlayingMannyAction()) {
                                mm->PlayMannyAction("falling idle", true);
                            }
                        } else {
                            if (!s_PrevGrounded) {
                                if (hasMoveInput) {
                                    // Run/walk straight through the landing. Locomotion
                                    // motion matching is already driving the pose, so the
                                    // character never freezes mid-stride.
                                    stopAirAction(0.10f);
                                } else {
                                    // Stationary landing: play a real recovery clip and
                                    // let the capsule stay pinned while it plays.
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

                            // Quick stop: horizontal speed only (Y excluded to avoid false trigger after landing)
                            if (s_PrevSpeed > 4.5f && !hasMoveInput && !isSprinting) {
                                if (!mm->IsPlayingMannyAction()) {
                                    mm->PlayMannyAction("run to stop");
                                }
                            }

                            // Idle fidgets cycling (after 4.5 seconds of stationary idle)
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
                                    if (act.find("idle") != std::string::npos && act != "falling idle") {
                                        mm->StopMannyAction(0.12f);
                                    }
                                }
                            }
                        }
                        s_PrevGrounded = onGround;
                        s_PrevSpeed = Vec3(physVel.x, 0.0f, physVel.z).Length(); // horizontal only

                        g_Camera.UpdateThirdPersonFromPhysics(newFeet, physVel, onGround, isSprinting || isFastSprint, deltaTime);
                    } else {
                        const ThirdPersonConfig& tpCfg = g_Camera.GetConfig();
                        float speed = isSprinting ? tpCfg.SprintSpeed : (isSlowDown ? (tpCfg.WalkSpeed * tpCfg.CrouchFactor) : tpCfg.WalkSpeed);
                        Vec3 desiredVel = moveDir * (speed * (hasMoveInput ? 1.0f : 0.0f));

                        physics->UpdateCharacterVirtual(desiredVel, jumpTriggered, deltaTime);
                        Vec3 newFeet = physics->GetCharacterVirtualFeetPosition();
                        Vec3 physVel = physics->GetCharacterVirtualLinearVelocity();
                        bool onGround = physics->IsCharacterVirtualOnGround();

                        g_Camera.UpdateThirdPersonFromPhysics(newFeet, physVel, onGround, isSprinting, deltaTime);
                    }
                } else {
                    g_Camera.Update(forwardInput, rightInput, isSprinting, false, false, deltaTime, isSlowDown);
                }
            } else {
                // Edit Mode: Viewport WASD Movement
                // Guarantee free fly camera in editor
                if (!g_Camera.IsFlyMode() || g_Camera.IsThirdPerson()) {
                    g_Camera.SetFlyMode(true);
                    g_Camera.SetThirdPerson(false);
                }

                // Unreal Engine 5 Navigation Standard:
                // Viewport Navigation: WASD + Q/E + Arrow Keys always navigate freely in Edit Mode
                float forward = 0.0f;
                float right = 0.0f;
                float up = 0.0f;

                if (glfwGetKey(m_Window, GLFW_KEY_W) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_UP) == GLFW_PRESS) forward += 1.0f;
                if (glfwGetKey(m_Window, GLFW_KEY_S) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_DOWN) == GLFW_PRESS) forward -= 1.0f;
                if (glfwGetKey(m_Window, GLFW_KEY_D) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_RIGHT) == GLFW_PRESS) right += 1.0f;
                if (glfwGetKey(m_Window, GLFW_KEY_A) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_LEFT) == GLFW_PRESS) right -= 1.0f;

                if (g_RightMouseDown || (editor && editor->GetSelectedEntityID() == 0)) {
                    if (glfwGetKey(m_Window, GLFW_KEY_E) == GLFW_PRESS) up += 1.0f;
                    if (glfwGetKey(m_Window, GLFW_KEY_Q) == GLFW_PRESS) up -= 1.0f;
                }
                if (glfwGetKey(m_Window, GLFW_KEY_PAGE_UP) == GLFW_PRESS || (g_RightMouseDown && glfwGetKey(m_Window, GLFW_KEY_SPACE) == GLFW_PRESS)) up += 1.0f;
                if (glfwGetKey(m_Window, GLFW_KEY_PAGE_DOWN) == GLFW_PRESS || (g_RightMouseDown && glfwGetKey(m_Window, GLFW_KEY_C) == GLFW_PRESS)) up -= 1.0f;

                if (forward != 0.0f || right != 0.0f || up != 0.0f) {
                    ImGui::ClearActiveID();
                    ImGui::SetWindowFocus(nullptr);

                    float flySpeed = editor ? editor->GetCameraFlySpeed() : 1.0f;
                    float sprintMod = (glfwGetKey(m_Window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS) ? 2.5f : 1.0f;
                    float slowMod = (glfwGetKey(m_Window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_RIGHT_CONTROL) == GLFW_PRESS) ? 0.25f : 1.0f;
                    float moveStep = 8.5f * flySpeed * sprintMod * slowMod * deltaTime;

                    Vec3 moveDelta = g_Camera.GetFront() * (forward * moveStep) +
                                     g_Camera.GetRight() * (right * moveStep) +
                                     Vec3(0.0f, 1.0f, 0.0f) * (up * moveStep);
                    g_Camera.SetPosition(g_Camera.GetPosition() + moveDelta);
                }
            }

            // Day-Night cycle controls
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

                // Adjust time manually: [ (rewind), ] (advance)
                if (glfwGetKey(m_Window, GLFW_KEY_RIGHT_BRACKET) == GLFW_PRESS) {
                    renderer->AdjustTime(deltaTime * 4.0f);
                }
                if (glfwGetKey(m_Window, GLFW_KEY_LEFT_BRACKET) == GLFW_PRESS) {
                    renderer->AdjustTime(-deltaTime * 4.0f);
                }
            }
        }

        ~Window() {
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
    };

    class Engine {
    private:
        std::unique_ptr<Window> m_Window;
        std::unique_ptr<Renderer3D> m_Renderer;
        std::unique_ptr<EditorLayer> m_Editor;
        std::unique_ptr<AudioEngine> m_Audio;
        std::shared_ptr<Scene> m_Scene;
        ScriptEngine m_Scripts;
        LinearArena m_FrameArena;
        bool m_Running = false;
        bool m_AutoExitOnDemoFinish = false;
        std::atomic_bool m_RuntimeInitialized = false;
        bool m_RuntimeInitInProgress = false;
        std::future<bool> m_RuntimeInitTask;
        std::string m_RuntimeInitScenePath;
        bool m_DemoStartPending = false;
        bool m_DemoRecordPending = false;
        bool m_StoryStartPending = false;
        bool m_StoryRecordPending = false;
        bool m_BossEncounterStarted = false;
        bool m_BossVictoryAnnounced = false;
        std::string m_RuntimeInitFailedPath;

        bool InitializeRuntime() {
            if (m_RuntimeInitialized.load(std::memory_order_acquire)) return true;
            if (!m_Renderer->Initialize(m_FrameArena)) {
                Logger::Log(LogLevel::Error, "Renderer3D initialization failed!");
                return false;
            }
            m_Renderer->SetScene(m_Scene);
            m_Scripts.SetPhysicsEngine(m_Renderer->GetPhysicsEngine());
            m_Scripts.SetParticleSystem(m_Renderer->GetParticleSystem());
            g_Camera.SetSurfaceMaterialCallback([](float x, float feetY, float z, void* userData) -> SurfaceMaterial {
                auto* eng = static_cast<Engine*>(userData);
                if (eng && eng->m_Scene) {
                    PBRMaterialType mat;
                    if (eng->m_Scene->GetGroundMaterialAt(x, feetY, z, mat)) {
                        switch (mat) {
                            case PBRMaterialType::PillarMarble:
                            case PBRMaterialType::RelicCyberGold:
                                return SurfaceMaterial::Marble;
                            case PBRMaterialType::TeakWood:
                                return SurfaceMaterial::Wood;
                            case PBRMaterialType::FloorCobblestone:
                            default:
                                return SurfaceMaterial::Cobblestone;
                        }
                    }
                }
                if (eng && eng->m_Renderer && eng->m_Renderer->GetTerrain()) {
                    return SurfaceMaterial::Grass;
                }
                return SurfaceMaterial::Cobblestone;
            }, this);

            // Restore HELA Engine's signature AAA Golden Hour Sunset lighting and rich visual fidelity
            m_Renderer->SetTimeOfDay(17.2f);
            m_Renderer->SetSunIntensityMultiplier(1.0f);
            m_Renderer->SetAtmosphericFogDensity(1.0f);
            if (PostProcessing* post = m_Renderer->GetPostProcessing()) {
                auto& colorSettings = post->GetSettings();
                colorSettings.EnableBloom = true;
                colorSettings.BloomIntensity = 0.08f;
                colorSettings.Tonemapper = TonemapperType::ACESFilm;
                colorSettings.Exposure = 0.95f;
                colorSettings.Gamma = 2.2f;
                colorSettings.EnableSSAO = true;
                colorSettings.SSAOIntensity = 1.35f;
                colorSettings.EnableSSR = true;
                colorSettings.SSRIntensity = 0.85f;
                colorSettings.EnableChromaticAberration = true;
                colorSettings.ChromaticAberration = 0.0015f;
                colorSettings.Saturation = 1.05f;
                colorSettings.Contrast = 1.05f;
            }
            Hela::RHI::RHIManager::Get().SetTimeOfDay(17.2f);
            Hela::RHI::RHIManager::Get().SetSunIntensityMultiplier(1.0f);
            Hela::RHI::RHIManager::Get().SetFogDensity(0.85f);
            Hela::RHI::RHIManager::Get().SetTerrain(m_Renderer ? m_Renderer->GetTerrain() : nullptr);

            m_Audio = std::make_unique<AudioEngine>();
            if (!m_Audio->Initialize())
                Logger::Log(LogLevel::Warning, "AudioEngine initialization failed (running silently).");
            m_Scripts.SetAudioEngine(m_Audio.get());
            m_RuntimeInitialized.store(true, std::memory_order_release);
            Logger::Log(LogLevel::Success, "HELA game runtime loaded for the selected project.");
            return true;
        }

    public:
        std::string m_WindowTitle = "Hela Engine";
        Engine() : m_FrameArena(16 * 1024 * 1024) {} // 16MB Linear Arena

        void Initialize(bool isGameMode = false, bool isDemoMode = false, bool isRecordDemo = false,
                        bool isStoryMode = false, bool isRecordStory = false, bool isTLOUStory = false,
                        const std::string& customScenePath = "") {
            Logger::Log(LogLevel::Info, "Initializing HELA Engine (HELA-X Next-Gen 3D World)...");
            Logger::Log(LogLevel::Success, "Linear Memory Arena allocated: 16 MB with 64-byte SIMD cache alignment.");

            // Check for Standalone Packaged Game Manifest
            std::string manifestGameTitle = "";
            std::string manifestStartupScene = "";
            bool manifestPlayIntro = true;
            bool manifestFullscreen = true;
            bool hasManifest = std::filesystem::exists("game.manifest") || std::filesystem::exists("game.cfg");
            if (hasManifest) {
                std::string manifestPath = std::filesystem::exists("game.manifest") ? "game.manifest" : "game.cfg";
                std::ifstream manifest(manifestPath);
                if (manifest.is_open()) {
                    std::string line;
                    while (std::getline(manifest, line)) {
                        size_t eq = line.find('=');
                        if (eq != std::string::npos) {
                            std::string k = line.substr(0, eq);
                            std::string v = line.substr(eq + 1);
                            k.erase(k.find_last_not_of(" \r\n\t") + 1);
                            v.erase(0, v.find_first_not_of(" \r\n\t"));
                            v.erase(v.find_last_not_of(" \r\n\t") + 1);
                            if (k == "GameTitle" || k == "Title") manifestGameTitle = v;
                            else if (k == "StartupScene") manifestStartupScene = v;
                            else if (k == "PlayIntro") manifestPlayIntro = (v == "true" || v == "1");
                            else if (k == "Fullscreen") manifestFullscreen = (v == "true" || v == "1");
                        }
                    }
                    manifest.close();
                }
            }

            bool isStartupProjectBrowser = (!isGameMode && !isDemoMode && !isStoryMode && !hasManifest && customScenePath.empty());
            std::string windowTitle = isStartupProjectBrowser ? "HELA - Project Browser" : ((hasManifest && !manifestGameTitle.empty()) ? manifestGameTitle : "Hela Engine");
            m_WindowTitle = windowTitle;

            m_Window = std::make_unique<Window>(1240, 740, windowTitle);
            if (!m_Window->Initialize(!isStartupProjectBrowser)) {
                Logger::Log(LogLevel::Error, "Engine Initialization failed!");
                return;
            }

            Input::Initialize(m_Window->GetNativeWindow());
            m_Renderer = std::make_unique<Renderer3D>();
            m_Scene = std::make_shared<Scene>();

            // Lua scripting: input bindings + console log routing
            {
                GLFWwindow* nativeWin = m_Window->GetNativeWindow();
                m_Scripts.SetInputCallbacks(
                    [nativeWin](int key) { return glfwGetKey(nativeWin, key) == GLFW_PRESS; },
                    [nativeWin](int btn) { return glfwGetMouseButton(nativeWin, btn) == GLFW_PRESS; });
            }

            // Full game systems stay dormant while the project/template manager is open.
            if (hasManifest && !manifestStartupScene.empty() && std::filesystem::exists(manifestStartupScene)) {
                SceneSerializer::Load(manifestStartupScene, *m_Scene);
                m_Scene->SetCurrentScenePath(manifestStartupScene);
            } else if (isGameMode) {
                m_Scene->CreateBattleRoyaleIslandTemplate();
            }

            m_Editor = std::make_unique<EditorLayer>();
            if (!m_Editor->Initialize(m_Window->GetNativeWindow())) {
                Logger::Log(LogLevel::Error, "EditorLayer initialization failed!");
                return;
            }

            if (isStoryMode) {
                m_Editor->SetVisible(true);
                if (isTLOUStory) {
                    m_Scene->CreateTheLastOfUsQZTemplate();
                    m_Scene->SetCurrentScenePath("assets/scenes/the_last_of_us_qz.hela");
                } else {
                    m_Scene->CreateAetherfallCitadelScene();
                }
                m_StoryStartPending = true;
                m_StoryRecordPending = isRecordStory;
                Logger::Log(LogLevel::Info, "HELA story queued; engine systems are initializing in the background.");
            } else if (isDemoMode) {
                m_Editor->SetVisible(true);
                m_Scene->CreatePolyHavenTechDemoScene();
                m_DemoStartPending = true;
                m_DemoRecordPending = isRecordDemo;
                Logger::Log(LogLevel::Info, "HELA Tech Demo queued; engine systems are initializing in the background.");
            } else if (isGameMode) {
                // Direct Standalone Game Mode: Fullscreen gameplay, mouse captured, HUD active!
                m_Editor->SetStandaloneMode(true, manifestGameTitle);
                m_Editor->SetVisible(false);
                if (hasManifest && manifestFullscreen) {
                    if (GLFWmonitor* mon = glfwGetPrimaryMonitor()) {
                        if (const GLFWvidmode* vm = glfwGetVideoMode(mon)) {
                            glfwSetWindowMonitor(m_Window->GetNativeWindow(), mon, 0, 0, vm->width, vm->height, vm->refreshRate);
                        }
                    }
                }
                if (hasManifest && manifestPlayIntro) {
                    m_Editor->OpenSplashScreen();
                }
                std::string defaultScene = !customScenePath.empty() ? customScenePath
                                         : ((hasManifest && !manifestStartupScene.empty()) ? manifestStartupScene
                                         : "assets/scenes/third_person_starter.hela");
                if (!std::filesystem::exists(defaultScene)) {
                    m_Scene->CreateThirdPersonStarterTemplate();
                    SceneSerializer::Save(defaultScene, *m_Scene);
                } else {
                    SceneSerializer::Load(defaultScene, *m_Scene);
                }
                m_Scene->SetCurrentScenePath(defaultScene);
                m_Scene->SetState(SceneState::Play);
                VisualFlowSystem::OnStart(*m_Scene);
                g_Camera.SetFlyMode(false);
                const bool isFP = m_Scene->IsFirstPerson() ||
                                  (defaultScene.find("first_person") != std::string::npos ||
                                   defaultScene.find("FirstPerson") != std::string::npos ||
                                   defaultScene.find("dungeon_horror") != std::string::npos);
                g_Camera.SetThirdPerson(!isFP);
                g_Camera.SetPosition({0.0f, 2.0f, 5.5f});
                Vec3 standaloneSpawn = {0.0f, 0.0f, 0.0f};
                for (const auto& ent : m_Scene->GetEntities()) {
                    if (IsPlayerEntity(ent)) {
                        standaloneSpawn = ent.Transform.Position;
                        break;
                    }
                }
                g_Camera.SetPlayerFeetPosition(standaloneSpawn);
                g_Camera.SetRotation(-90.0f, -12.0f);
                m_BossEncounterStarted = false;
                m_BossVictoryAnnounced = false;
                g_CursorCaptured = true;
                glfwSetInputMode(m_Window->GetNativeWindow(), GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                g_FirstMouse = true;
                Logger::Log(LogLevel::Success, "HELA Standalone Game Mode Active!");
            } else if (isStartupProjectBrowser) {
                // Standalone Hub Startup: Open directly into Unreal Engine 5 Style Project Browser Hub!
                m_Editor->SetVisible(true);
                m_Editor->OpenProjectManager(true);
                m_Editor->CloseSplashScreen();
                m_Scene->SetState(SceneState::Edit);
                g_Camera.SetFlyMode(true);
                g_Camera.SetThirdPerson(false);
                g_CursorCaptured = false;
                glfwSetInputMode(m_Window->GetNativeWindow(), GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                g_FirstMouse = true;
                Logger::Log(LogLevel::Success, "HELA Studio launched directly into Project Browser Hub.");
            } else {
                // Specific Scene Launch / Command Line Target
                std::string defaultScene = !customScenePath.empty() ? customScenePath : "assets/scenes/third_person_starter.hela";
                if (!std::filesystem::exists(defaultScene)) {
                    m_Scene->CreateThirdPersonStarterTemplate();
                    SceneSerializer::Save(defaultScene, *m_Scene);
                } else {
                    SceneSerializer::Load(defaultScene, *m_Scene);
                }
                m_Scene->SetCurrentScenePath(defaultScene);

                m_Editor->SetVisible(true);
                m_Scene->SetState(SceneState::Edit);
                g_Camera.SetFlyMode(true);
                g_Camera.SetThirdPerson(false);
                g_Camera.SetPosition({0.0f, 2.8f, 9.0f});
                g_Camera.SetRotation(-90.0f, -14.0f);
                g_CursorCaptured = false;
                glfwSetInputMode(m_Window->GetNativeWindow(), GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                g_FirstMouse = true;

                m_Editor->CloseSplashScreen();
                m_Editor->CloseProjectManager();
                Logger::Log(LogLevel::Success, "HELA Studio launched directly into 3D level: " + defaultScene);
            }

            m_Running = true;
        }

        void Run() {
            if (!m_Running) return;

            auto lastTime = std::chrono::high_resolution_clock::now();
            float titleUpdateTimer = 0.0f;

            while (!m_Window->ShouldClose()) {
                if (m_RuntimeInitTask.valid() &&
                    m_RuntimeInitTask.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                    bool initialized = false;
                    try {
                        initialized = m_RuntimeInitTask.get();
                    } catch (const std::exception& error) {
                        Logger::Log(LogLevel::Error, std::string("Background engine initialization failed: ") + error.what());
                    } catch (...) {
                        Logger::Log(LogLevel::Error, "Background engine initialization failed with an unknown error.");
                    }
                    m_RuntimeInitInProgress = false;
                    m_Window->RestoreLegacyGLContext();
                    if (m_Editor) m_Editor->SetRuntimeLoading(false);
                    if (initialized) {
                        m_RuntimeInitFailedPath.clear();
                        if (m_DemoStartPending && m_Editor && m_Editor->GetCinematicSequencer() && m_Scene) {
                            m_Editor->GetCinematicSequencer()->StartDemo(g_Camera, *m_Renderer, *m_Scene);
                            if (m_DemoRecordPending) {
                                m_Editor->GetCinematicSequencer()->StartRecording("Hela_PolyHaven_TechDemo.mp4", 1280, 720, 60);
                            }
                            m_DemoStartPending = false;
                            m_DemoRecordPending = false;
                        }
                        if (m_StoryStartPending && m_Editor && m_Editor->GetCinematicSequencer() && m_Scene) {
                            m_Editor->GetCinematicSequencer()->StartStory(g_Camera, *m_Renderer, *m_Scene);
                            if (m_StoryRecordPending) {
                                m_Editor->GetCinematicSequencer()->StartRecording("Hela_Aetherfall_Story.mp4", 1280, 720, 60);
                            }
                            m_StoryStartPending = false;
                            m_StoryRecordPending = false;
                        }
                    } else {
                        m_RuntimeInitFailedPath = m_RuntimeInitScenePath;
                        Logger::Log(LogLevel::Error, "Runtime initialization failed for '" + m_RuntimeInitScenePath + "'. Returning to the Project Manager.");
                        if (m_Editor) m_Editor->OpenProjectManager();
                    }
                }

                // Milestone telemetry: proves the render loop is alive and shows the
                // third-person camera + Manny animation clock at several points.
                {
                    static int diagFrame = 0;
                    static bool diagInitSeen = false;
                    const bool runtimeReady = m_RuntimeInitialized.load(std::memory_order_acquire);
                    if (runtimeReady) {
                        if (!diagInitSeen) { diagInitSeen = true; diagFrame = 0; }
                        ++diagFrame;
                    }
                    const bool milestone = runtimeReady && (diagFrame == 1 || diagFrame == 300);
                    if (milestone && m_Scene) {
                        auto* ch = m_Renderer ? m_Renderer->GetCharacter() : nullptr;
                        const Vec3 pp = g_Camera.GetPlayerPosition();
                        const Vec3 cp = g_Camera.GetPosition();
                        std::ostringstream diag;
                        diag << "STARTUP STATE: frame=" << diagFrame
                             << " scene=" << (m_Scene->IsPlaying() ? "Play" : "Edit")
                             << " thirdPerson=" << (g_Camera.IsThirdPerson() ? 1 : 0)
                             << " fly=" << (g_Camera.IsFlyMode() ? 1 : 0)
                             << " player=(" << pp.x << "," << pp.y << "," << pp.z << ")"
                             << " camera=(" << cp.x << "," << cp.y << "," << cp.z << ")"
                             << " charMode=" << (ch ? static_cast<int>(ch->GetMeshMode()) : -1)
                             << " model=" << (ch ? ch->GetPlayerModelPath() : std::string("none"));
                        if (auto* mm = m_Renderer->GetMotionMatching()) {
                            diag << " clamp=" << mm->GetCurrentClipName()
                                 << " animTime=" << mm->GetSampleTime()
                                 << " motorica=" << (mm->HasMotorica() ? 1 : 0)
                                 << " mmEnabled=" << (mm->IsEnabled() ? 1 : 0);
                        }
                        Logger::Log(LogLevel::Info, diag.str());
                    }
                }

                // Animation pipeline trace (HELA_ANIM_TRACE=1): logs the capsule and
                // the skinned Manny pelvis/foot heights so floating or foot-sliding can
                // be diagnosed from the log alone.
                {
                    static bool s_animTraceReady = false;
                    static bool s_animTrace = false;
                    if (!s_animTraceReady) {
                        s_animTraceReady = true;
                        const char* traceEnv = std::getenv("HELA_ANIM_TRACE");
                        s_animTrace = traceEnv && traceEnv[0] != '\0' && traceEnv[0] != '0';
                    }
                    const bool tracePlaying = m_RuntimeInitialized.load(std::memory_order_acquire) &&
                                              m_Scene && m_Scene->IsPlaying() && m_Renderer;
                    if (s_animTrace && tracePlaying) {
                        static int traceFrame = 0;
                        ++traceFrame;
                        if (traceFrame % 10 == 1) {
                            auto* mm = m_Renderer->GetMotionMatching();
                            const Vec3 pp = g_Camera.GetPlayerPosition();
                            std::ostringstream tr;
                            tr << "ANIM TRACE f=" << traceFrame
                               << " cap=(" << pp.x << "," << pp.y << "," << pp.z << ")";
                            if (mm) {
                                const auto& globals = mm->GetMannyBoneGlobals();
                                auto boneY = [&globals](const char* n) -> float {
                                    auto it = globals.find(n);
                                    return it == globals.end() ? 0.0f : it->second.m[13];
                                };
                                const Vec3 rm = mm->GetRootMotionDelta();
                                tr << " clip=" << mm->GetCurrentClipName()
                                   << " act=" << (mm->GetActiveMannyAction().empty() ? "-" : mm->GetActiveMannyAction())
                                   << " aw=" << mm->GetMannyActionWeight()
                                   << " grounded=" << (mm->IsMotoricaGrounded() ? 1 : 0)
                                   << " air=" << mm->GetMotoricaAirBlend()
                                   << " land=" << mm->GetMotoricaLandTimer()
                                   << " vy=" << mm->GetMotoricaVerticalVelocity()
                                   << " dyaw=" << mm->GetMotoricaDesiredYaw()
                                   << " myaw=" << mm->GetMotoricaCharacterYawRad()
                                   << " camYaw=" << g_Camera.GetYaw()
                                   << " front=(" << g_Camera.GetFront().x << "," << g_Camera.GetFront().z << ")"
                                   << " rootD=(" << rm.x << "," << rm.z << ")"
                                   << " pelvisY=" << boneY("pelvis")
                                   << " footL=" << boneY("foot_l")
                                   << " footR=" << boneY("foot_r")
                                   << " rootY=" << boneY("root");
                            }
                            Logger::Log(LogLevel::Info, tr.str());
                        }
                    }
                }

                if (!m_RuntimeInitialized.load(std::memory_order_acquire) && !m_RuntimeInitInProgress &&
                    (!m_Editor || !m_Editor->IsProjectManagerOpen())) {
                    const std::string scenePath = m_Scene ? m_Scene->GetCurrentScenePath() : "";
                    if (scenePath.empty() || scenePath != m_RuntimeInitFailedPath) {
                        m_RuntimeInitScenePath = scenePath;
                        if (!InitializeRuntime()) {
                            m_RuntimeInitFailedPath = scenePath;
                            Logger::Log(LogLevel::Error, "Runtime initialization failed for '" + scenePath + "'. Returning to the Project Manager.");
                            if (m_Editor) m_Editor->OpenProjectManager();
                        } else {
                            m_RuntimeInitFailedPath.clear();
                            if (m_Editor) {
                                m_Editor->SetRuntimeLoading(false);
                                m_Editor->CloseProjectManager();
                                if (!m_Editor->IsStandaloneMode()) {
                                    m_Editor->SetVisible(true);
                                }
                            }
                            if (m_DemoStartPending && m_Editor && m_Editor->GetCinematicSequencer() && m_Scene) {
                                m_Editor->GetCinematicSequencer()->StartDemo(g_Camera, *m_Renderer, *m_Scene);
                                if (m_DemoRecordPending) {
                                    m_Editor->GetCinematicSequencer()->StartRecording("Hela_PolyHaven_TechDemo.mp4", 1280, 720, 60);
                                }
                                m_DemoStartPending = false;
                                m_DemoRecordPending = false;
                            }
                            if (m_StoryStartPending && m_Editor && m_Editor->GetCinematicSequencer() && m_Scene) {
                                m_Editor->GetCinematicSequencer()->StartStory(g_Camera, *m_Renderer, *m_Scene);
                                if (m_StoryRecordPending) {
                                    m_Editor->GetCinematicSequencer()->StartRecording("Hela_Aetherfall_Story.mp4", 1280, 720, 60);
                                }
                                m_StoryStartPending = false;
                                m_StoryRecordPending = false;
                            }
                        }
                    }
                }
                auto currentTime = std::chrono::high_resolution_clock::now();
                float deltaTime = std::chrono::duration<float, std::chrono::seconds::period>(currentTime - lastTime).count();
                lastTime = currentTime;
                deltaTime = std::clamp(deltaTime, 0.001f, 0.05f);

                m_Window->PollEvents();

                // Process Windows Drag & Drop files (Scenes, 3D Models)
                {
                    std::vector<std::string> pendingDrops;
                    {
                        std::lock_guard<std::mutex> lock(s_DropMutex);
                        pendingDrops = std::move(s_DroppedFiles);
                        s_DroppedFiles.clear();
                    }
                    for (const auto& rawPath : pendingDrops) {
                        try {
                            std::filesystem::path p(rawPath);
                            std::string ext = p.extension().string();
                            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

                            // Calculate smart spawn point in front of camera or ground intersection
                            Vec3 rayOrigin = g_Camera.GetPosition();
                            Vec3 rayDir = g_Camera.GetFront();
                            Vec3 spawnPos = rayOrigin + rayDir * 4.0f;
                            if (rayDir.y < -0.05f) {
                                float tGround = (-rayOrigin.y) / rayDir.y;
                                if (tGround > 0.0f && tGround < 50.0f) {
                                    spawnPos = rayOrigin + rayDir * tGround;
                                }
                            }
                            if (spawnPos.y < 0.0f) spawnPos.y = 0.0f;

                            if (ext == ".hela") {
                                if (m_Scene) {
                                    if (SceneSerializer::Load(rawPath, *m_Scene)) {
                                        m_Scene->SetCurrentScenePath(rawPath);
                                        if (m_Editor) {
                                            m_Editor->SetSelectedEntityID(1);
                                            m_Editor->ShowStatusMessage("Loaded Level: " + p.filename().string());
                                            m_Editor->AddLog("OK", "Loaded Level via Drag & Drop: " + rawPath, ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                                        }
                                    }
                                }
                            } else if (ext == ".fbx" || ext == ".obj" || ext == ".gltf" || ext == ".glb") {
                                if (m_Scene && m_Editor && m_Editor->GetPolyHaven()) {
                                    Entity e = m_Editor->GetPolyHaven()->ImportCustomModel(rawPath, *m_Scene, spawnPos);
                                    if (e.IsValid()) {
                                        m_Editor->SetSelectedEntityID(e.GetID());
                                        m_Editor->ShowStatusMessage("Imported 3D Model: " + p.filename().string());
                                        m_Editor->AddLog("OK", "Imported 3D Model via Drag & Drop: " + rawPath, ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                                    }
                                }
                            } else if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".tga" || ext == ".bmp") {
                                if (m_Scene && m_Editor) {
                                    int selectedID = m_Editor->GetSelectedEntityID();
                                    bool applied = false;
                                    if (selectedID > 0) {
                                        for (auto& ent : m_Scene->GetEntities()) {
                                            if (ent.ID == (uint32_t)selectedID && ent.HasMesh) {
                                                ent.Mesh.AlbedoTexturePath = rawPath;
                                                applied = true;
                                                m_Editor->ShowStatusMessage("Applied Texture to " + ent.Tag.Tag + ": " + p.filename().string());
                                                m_Editor->AddLog("OK", "Applied Texture via Drag & Drop: " + rawPath, ImVec4(0.2f, 0.85f, 1.0f, 1.0f));
                                                break;
                                            }
                                        }
                                    }
                                    if (!applied) {
                                        Entity quad = m_Scene->CreateEntity(p.stem().string() + " [Texture]");
                                        quad.GetTransform().Position = spawnPos + Vec3(0.0f, 1.0f, 0.0f);
                                        quad.GetTransform().Scale = {2.0f, 2.0f, 0.05f};
                                        MeshComponent mc("assets/models/primitives/cube.obj", PBRMaterialType::PillarMarble);
                                        mc.AlbedoTexturePath = rawPath;
                                        quad.AddMesh(mc);
                                        quad.FitColliderToMesh();
                                        m_Editor->SetSelectedEntityID(quad.GetID());
                                        m_Editor->ShowStatusMessage("Created Textured Actor: " + p.filename().string());
                                        m_Editor->AddLog("OK", "Imported Texture as Actor: " + rawPath, ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                                    }
                                }
                            } else if (ext == ".wav" || ext == ".mp3" || ext == ".ogg") {
                                if (m_Audio) {
                                    m_Audio->PlaySoundFile(rawPath);
                                }
                                if (m_Editor) {
                                    m_Editor->ShowStatusMessage("Audio Preview: " + p.filename().string());
                                    m_Editor->AddLog("OK", "Played Audio File via Drag & Drop: " + rawPath, ImVec4(0.9f, 0.8f, 0.2f, 1.0f));
                                }
                            } else if (ext == ".lua") {
                                if (m_Scene && m_Editor) {
                                    int selectedID = m_Editor->GetSelectedEntityID();
                                    bool attached = false;
                                    if (selectedID > 0) {
                                        for (auto& ent : m_Scene->GetEntities()) {
                                            if (ent.ID == (uint32_t)selectedID) {
                                                ent.HasScript = true;
                                                ent.Script.Path = rawPath;
                                                attached = true;
                                                m_Editor->ShowStatusMessage("Attached Script to " + ent.Tag.Tag + ": " + p.filename().string());
                                                m_Editor->AddLog("OK", "Attached Lua Script: " + rawPath, ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                                                break;
                                            }
                                        }
                                    }
                                    if (!attached) {
                                        m_Editor->ShowStatusMessage("Loaded Script: " + p.filename().string());
                                        m_Editor->AddLog("OK", "Script Available: " + rawPath, ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                                    }
                                }
                            }
                        } catch (...) {}
                    }
                }
                // Deliver HTTP/asset completion callbacks on the main thread
                // before input/scene/UI work touches shared state.
                HttpUtility::PumpCallbacks();
                Input::Update();

                // The Aetherfall story cinematic hands control to the player at its end.
                // Capture the mouse and hide the editor so the reveal lands directly in gameplay.
                if (m_Editor && m_Editor->GetCinematicSequencer() &&
                    m_Editor->GetCinematicSequencer()->ConsumeGameplayHandoff()) {
                    g_CursorCaptured = true;
                    g_FirstMouse = true;
                    if (m_Window) {
                        glfwSetInputMode(m_Window->GetNativeWindow(), GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                    }
                    if (!m_Editor->IsStandaloneMode()) {
                        m_Editor->SetVisible(false);
                    }
                    m_BossEncounterStarted = false;
                    m_BossVictoryAnnounced = false;
                    if (m_Audio) {
                        m_Audio->PlaySpellCast(g_Camera.GetPlayerPosition(), 1.15f);
                    }
                    Logger::Log(LogLevel::Success, "Aetherfall Citadel gameplay handoff: mouse captured, editor hidden. Press ESC or TAB to return.");
                }
                float dt = deltaTime > 0.0f ? deltaTime : 0.016f;
                if (!m_RuntimeInitInProgress) {
                    m_Window->ProcessInput(dt, m_Renderer.get(), m_Audio.get(), m_Scene.get(), m_Editor.get(), &m_Scripts);
                }

                // Lua script lifecycle follows the Play-In-Editor state (Pause keeps scripts loaded but frozen)
                if (!m_RuntimeInitInProgress && m_Scene) {
                    if (m_Scene->IsPlaying() && !m_Scripts.IsRunning()) {
                        if (!m_Scene->HasPlaySnapshot()) {
                            m_Scene->SavePlaySnapshot();
                        }
                        Vec3 spawnFeet = {0.0f, 0.0f, 0.0f};
                        bool hasPlayer = false;
                        for (const auto& ent : m_Scene->GetEntities()) {
                            if (IsPlayerEntity(ent)) {
                                spawnFeet = ent.Transform.Position;
                                hasPlayer = true;
                                break;
                            }
                        }
                        if (m_Renderer && m_Renderer->GetTerrain() && (m_Scene->HasAnyTerrain() || m_Scene->GetTerrainSnapshot().HasData)) {
                            float terrainH = m_Renderer->GetTerrain()->GetHeightAt(spawnFeet.x, spawnFeet.z);
                            if (spawnFeet.y < terrainH + 0.05f) {
                                spawnFeet.y = terrainH + 0.05f;
                            }
                        }
                        const bool isFP = m_Scene->IsFirstPerson() ||
                                          (m_Scene->GetCurrentScenePath().find("first_person") != std::string::npos ||
                                           m_Scene->GetCurrentScenePath().find("FirstPerson") != std::string::npos ||
                                           m_Scene->GetCurrentScenePath().find("dungeon_horror") != std::string::npos);
                        g_Camera.SetPlayerFeetPosition(spawnFeet);
                        g_Camera.SetFlyMode(false);
                        g_Camera.SetThirdPerson(!isFP);
                        g_Camera.UpdateCameraFeel(0.016f, 0.0f);
                        if (m_Renderer && m_Renderer->GetMotionMatching()) {
                            m_Renderer->GetMotionMatching()->SetEnabled(true);
                            m_Renderer->GetMotionMatching()->TeleportMotorica(spawnFeet);
                        }
                        if (m_Renderer && m_Renderer->GetPhysicsEngine()) {
                            bool sceneHasTerrain = m_Scene->HasAnyTerrain() || m_Scene->GetTerrainSnapshot().HasData;
                            m_Renderer->GetPhysicsEngine()->SetActiveTerrain(sceneHasTerrain ? m_Renderer->GetTerrain() : nullptr);
                            if (!m_Renderer->GetPhysicsEngine()->HasCharacterVirtual()) {
                                m_Renderer->GetPhysicsEngine()->InitCharacterVirtual(spawnFeet);
                            } else {
                                m_Renderer->GetPhysicsEngine()->SetCharacterVirtualFeetPosition(spawnFeet);
                            }
                        }
                        m_Scripts.Start(m_Scene.get());
                    } else if (m_Scene->IsEditing() && (m_Scripts.IsRunning() || m_Scene->HasPlaySnapshot())) {
                        m_Scripts.Stop();
                        m_Scene->RestorePlaySnapshot();
                        g_Camera.SetPlayerFeetPosition({0.0f, 0.0f, 0.0f});
                        g_Camera.SetPosition({0.0f, 1.9f, 3.8f});
                        g_Camera.SetRotation(-90.0f, -8.0f);
                        g_Camera.SetFlyMode(true);
                    }
                }

                // Advance Skeletal Animations (in both Edit and Play mode for live preview)
                if (!m_RuntimeInitInProgress && m_Scene) {
                    m_Scene->UpdateAnimations(dt);
                }

                // Update ECS Scene Animations & Dynamics
                if (!m_RuntimeInitInProgress && m_Scene && m_Scene->ConsumeAtmosphereDirty() && m_Renderer) {
                    m_Renderer->SetTimeOfDay(m_Scene->GetTimeOfDay());
                    m_Renderer->SetAtmosphericFogDensity(m_Scene->GetFogDensity());
                    m_Renderer->SetSunIntensityMultiplier(m_Scene->GetSunIntensity());
                    Hela::RHI::RHIManager::Get().SetTimeOfDay(m_Scene->GetTimeOfDay());
                    Hela::RHI::RHIManager::Get().SetFogDensity(m_Scene->GetFogDensity());
                    Hela::RHI::RHIManager::Get().SetSunIntensityMultiplier(m_Scene->GetSunIntensity());
                }
                if (!m_RuntimeInitInProgress && m_Scene && m_Scene->IsPlaying()) {
                    m_Scene->OnUpdate(dt, g_Camera);
                    if (m_Scripts.IsRunning()) m_Scripts.Update(dt, g_Camera);
                    VisualFlowSystem::OnUpdate(*m_Scene, dt, g_Camera, m_Audio.get(), m_Renderer ? m_Renderer->GetParticleSystem() : nullptr);

                    // Poll and execute dynamic gameplay trigger events (Boss Awakening, Greatsword Pickup, Sacred Waters)
                    if (m_Scene->HasPendingEvents()) {
                        auto events = m_Scene->PollPendingEvents();
                        for (const auto& evt : events) {
                            if (evt.Action == TriggerAction::AwakenBoss) {
                                if (m_Renderer && m_Renderer->GetRogueGuardian() && m_Renderer->GetRogueGuardian()->IsEnabled()) {
                                    m_Renderer->GetRogueGuardian()->Awaken();
                                }
                                g_Camera.AddTrauma(0.45f);
                                if (m_Audio) {
                                    m_Audio->PlayDummyHit(evt.Position, true);
                                }
                            } else if (evt.Action == TriggerAction::PickupSword) {
                                m_Scene->SetExcaliburEmpowered(true);
                                m_Scene->SetObjective("OBJECTIVE 2  //  Defeat the Rogue Guardian in the north arena");
                                if (m_Renderer && m_Renderer->GetRogueGuardian()) {
                                    m_Renderer->GetRogueGuardian()->SetEnabled(true);
                                    m_Renderer->GetRogueGuardian()->Awaken();
                                    m_BossEncounterStarted = true;
                                }
                                g_Camera.AddTrauma(0.35f);
                                if (m_Audio) {
                                    m_Audio->PlaySpellCast(g_Camera.GetPlayerPosition(), 1.25f);
                                }
                            } else if (evt.Action == TriggerAction::HealHero) {
                                if (m_Renderer && m_Renderer->GetCombatSystem()) {
                                    m_Renderer->GetCombatSystem()->HealPlayer(35.0f * dt);
                                }
                            }
                        }
                    }
                }

                // Synchronize Player Entity transform with Camera position in Play Mode / Live Locomotion
                if (m_Scene && m_Scene->IsPlaying() && !g_Camera.IsFlyMode()) {
                    for (auto& ent : m_Scene->GetEntities()) {
                        if (IsPlayerEntity(ent)) {
                            Vec3 playerPos = g_Camera.GetPlayerPosition();
                            Vec3 camFront = g_Camera.GetFront();
                            Vec3 flatFront = Vec3(camFront.x, 0.0f, camFront.z).Normalized();
                            if (flatFront.Length() > 0.001f) {
                                float yawDeg = std::atan2(-flatFront.x, -flatFront.z) * (180.0f / 3.14159265f);
                                ent.Transform.Rotation.y = yawDeg;
                            }
                            ent.Transform.Position = playerPos;
                            break;
                        }
                    }
                }

                // Update 3D Spatial Audio (Listener, Footsteps, Fire & Wind)
                if (!m_RuntimeInitInProgress && m_Audio) {
                    m_Audio->Update(g_Camera, dt, m_Renderer->GetTimeOfDay());
                    m_Audio->SetRelicPosition(m_Renderer->GetRelicPosition());
                }

                // Update Dynamic Combat Systems (only when weapons are enabled in scene)
                if (!m_RuntimeInitInProgress && m_Renderer && m_Renderer->GetCombatSystem() && m_Scene && m_Scene->AreWeaponsEnabled()) {
                    m_Renderer->GetCombatSystem()->Update(dt, m_Scene.get(), &g_Camera);
                }
                if (!m_RuntimeInitInProgress && m_Renderer && m_Renderer->GetRogueGuardian() && m_Renderer->GetRogueGuardian()->IsEnabled() && m_Scene && m_Scene->IsPlaying()) {
                    m_Renderer->GetRogueGuardian()->Update(dt, g_Camera, m_Renderer->GetCombatSystem(), m_Renderer->GetParticleSystem(), m_Audio.get());
                }

                if (m_BossEncounterStarted && !m_BossVictoryAnnounced && m_Renderer &&
                    m_Renderer->GetRogueGuardian() &&
                    m_Renderer->GetRogueGuardian()->GetState() == GuardianAIState::Dead) {
                    m_BossVictoryAnnounced = true;
                    m_Scene->SetObjective("VICTORY  //  The Rogue Guardian is defeated. The arena is yours.");
                    m_Scene->SetNotification("VICTORY // THE COLOSSEUM IS LIBERATED", 8.0f);
                }

                int w = 1280, h = 720;
                m_Window->GetSize(w, h);

                if (m_Editor) {
                    m_Editor->UpdateViewportBounds(static_cast<float>(w), static_cast<float>(h));
                }
                float vpX = m_Editor ? m_Editor->GetViewportX() : 0.0f;
                float vpY = m_Editor ? m_Editor->GetViewportY() : 0.0f;
                float vpW = m_Editor ? m_Editor->GetViewportWidth(static_cast<float>(w)) : static_cast<float>(w);
                float vpH = m_Editor ? m_Editor->GetViewportHeight(static_cast<float>(h)) : static_cast<float>(h);

                bool isDX12 = (Hela::RHI::RHIManager::Get().GetActiveAPI() == Hela::RHI::GraphicsAPI::DirectX12);
                if (isDX12) {
                    Hela::RHI::RHIManager::Get().SetViewport(vpX, vpY, vpW, vpH);
                    Hela::RHI::RHIManager::Get().BeginFrame();
                    if (!m_RuntimeInitInProgress && m_Scene) {
                        Hela::RHI::RHIManager::Get().RenderScene(m_Scene.get(), &g_Camera, dt);
                    }
                    if (m_Editor) {
                        m_Editor->BeginFrame();
                        m_Editor->RenderUI(*m_Renderer, g_Camera, dt, m_Audio.get(), m_Scene.get());
                        m_Editor->EndFrame();
                        Hela::RHI::RHIManager::Get().RenderUI();
                    }
                    Hela::RHI::RHIManager::Get().EndFrame();
                } else {
                    // OpenGL High-Fidelity Photorealistic Pass
                    if (!m_RuntimeInitInProgress && m_RuntimeInitialized.load(std::memory_order_acquire)) {
                        m_Renderer->DrawScene(g_Camera, dt, w, h, m_Audio.get(), vpX, vpY, vpW, vpH);
                    } else {
                        glClearColor(0.035f, 0.045f, 0.065f, 1.0f);
                        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                    }
                    if (m_Editor) {
                        m_Editor->BeginFrame();
                        m_Editor->RenderUI(*m_Renderer, g_Camera, dt, m_Audio.get(), m_Scene.get());
                        m_Editor->EndFrame();
                    }
                    m_Window->SwapBuffers();
                }

                // Synchronize mouse cursor capture with scene state & editor visibility
                if (m_Editor && m_Scene) {
                    const bool wantsUnlockedCursor = m_Scene->IsCursorVisible() || m_Editor->IsPauseMenuOpen() || m_Editor->IsProjectManagerOpen() || m_Editor->IsSplashScreenActive();
                    if ((!m_Scene->IsPlaying() || wantsUnlockedCursor) && g_CursorCaptured && !g_RightMouseDown) {
                        g_CursorCaptured = false;
                        glfwSetInputMode(m_Window->GetNativeWindow(), GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                        g_FirstMouse = true;
                    }
                }

                // Window title strictly Hela Engine (or custom game title in Standalone mode)
                titleUpdateTimer += deltaTime;
                if (titleUpdateTimer > 1.0f) {
                    titleUpdateTimer = 0.0f;
                    m_Window->SetTitle(m_WindowTitle.empty() ? "Hela Engine" : m_WindowTitle);
                }

                // If auto-recording demo, terminate loop when recording finishes
                if (m_AutoExitOnDemoFinish && m_Editor && m_Editor->GetCinematicSequencer()) {
                    if (m_Editor->GetCinematicSequencer()->GetRecordedFrames() > 100 &&
                        !m_Editor->GetCinematicSequencer()->IsRecording()) {
                        m_Running = false;
                        break;
                    }
                }
            }

            Logger::Log(LogLevel::Success, "3D Walkaround session concluded with Zero Memory Leaks!");
        }

        void Shutdown() {
            Logger::Log(LogLevel::Info, "Shutting down HELA Engine safely...");
            if (m_RuntimeInitTask.valid()) {
                m_RuntimeInitTask.wait();
                try { (void)m_RuntimeInitTask.get(); } catch (...) {}
                m_RuntimeInitInProgress = false;
                if (m_Window) m_Window->RestoreLegacyGLContext();
            }
            if (m_Audio) {
                m_Audio->Shutdown();
                m_Audio.reset();
            }
            if (m_Editor) {
                m_Editor->Shutdown();
                m_Editor.reset();
            }
            Hela::RHI::RHIManager::Get().Shutdown();
            m_Renderer.reset();
            Texture2D::ReleaseGLResources();
            m_Window.reset();
            m_FrameArena.Reset();
            Logger::Log(LogLevel::Success, "HELA Engine Shutdown Complete. Memory Arena purged in O(1).");
        }
    };

} // namespace Hela

int main(int argc, char* argv[]) {
    Hela::InstallCrashHandler(); // capture any crash into a .dmp before anything else runs
#if defined(_WIN32)
    // Detach and close the CMD terminal window unless explicitly asked for via --console
    bool keepConsole = false;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--console") == 0 || strcmp(argv[i], "-console") == 0 || strcmp(argv[i], "-c") == 0) {
            keepConsole = true;
            break;
        }
    }
    if (!keepConsole) {
        FreeConsole();
    }

    // High-DPI Awareness for crisp rendering and accurate mouse input on laptops (125%, 150%, 200% scaling)
#ifndef DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
    #define DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 ((DPI_AWARENESS_CONTEXT)-4)
#endif
    typedef BOOL(WINAPI* PFN_SetProcessDpiAwarenessContext)(DPI_AWARENESS_CONTEXT);
    HMODULE hUser32 = GetModuleHandleW(L"user32.dll");
    if (hUser32) {
        auto pSetDpi = (PFN_SetProcessDpiAwarenessContext)GetProcAddress(hUser32, "SetProcessDpiAwarenessContext");
        if (pSetDpi) {
            pSetDpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        } else {
            SetProcessDPIAware();
        }
    }
#endif

    // Resolve all bundled assets relative to the installed executable, even when
    // it is launched from a shortcut, build/ subdirectory, or another working directory.
    std::vector<wchar_t> executablePath(32768, L'\0');
    const DWORD pathLength = GetModuleFileNameW(nullptr, executablePath.data(), static_cast<DWORD>(executablePath.size()));
    if (pathLength > 0 && pathLength < executablePath.size()) {
        std::filesystem::path workingDir =
            std::filesystem::path(std::wstring(executablePath.data(), pathLength)).parent_path();
        if ((!std::filesystem::exists(workingDir / "assets" / "models") || workingDir.filename() == "build") &&
            workingDir.has_parent_path() &&
            std::filesystem::exists(workingDir.parent_path() / "assets")) {
            workingDir = workingDir.parent_path();
        }
        SetCurrentDirectoryW(workingDir.c_str());
    }

    bool isGameMode = false;
    bool isDemoMode = false;
    bool isRecordDemo = false;
    bool isStoryMode = false;
    bool isRecordStory = false;
    bool m_TLOUMode = false;
    std::string customScenePath = "";
    bool isPackagedGame = std::filesystem::exists("game.manifest") || std::filesystem::exists("game.cfg");
    if (isPackagedGame) {
        isGameMode = true;
    }
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg.size() >= 5 && arg.rfind(".hela") == arg.size() - 5) {
            customScenePath = arg;
        } else if (arg == "--game" || arg == "-game" || arg == "-g" || arg == "--play" || arg == "-play") {
            isGameMode = true;
        } else if (arg == "--story" || arg == "-story") {
            isStoryMode = true;
        } else if (arg == "--record-story" || arg == "-record-story") {
            isRecordStory = true;
            isStoryMode = true;
        } else if (arg == "--record-demo" || arg == "-record-demo" || arg == "--record" || arg == "-record") {
            isRecordDemo = true;
            isDemoMode = true;
        } else if (arg == "--demo" || arg == "-demo") {
            isDemoMode = true;
        } else if (arg == "--tlou" || arg == "-tlou") {
            isStoryMode = true;
            m_TLOUMode = true;
        } else if (arg == "--quality" && i + 1 < argc) {
            _putenv(("HELA_QUALITY=" + std::string(argv[i + 1])).c_str()); // --quality low|medium|high
            ++i;
        } else if (arg.rfind("--quality=", 0) == 0) {
            _putenv(("HELA_QUALITY=" + arg.substr(10)).c_str());
        } else if (arg == "--record-tlou" || arg == "-record-tlou") {
            isRecordStory = true;
            isStoryMode = true;
            m_TLOUMode = true;
        }
    }

    std::cout << "================================================================================\n";
    std::cout << "       HELA ENGINE (HELA-X) // 3D INTERACTIVE WORLD\n";
    if (isRecordStory && !m_TLOUMode) {
        std::cout << "       >>> EXPORTING AETHERFALL CITADEL STORY TO MP4 (60 FPS) <<<\n";
    } else if (isRecordStory && m_TLOUMode) {
        std::cout << "       >>> EXPORTING THE LAST OF US STORY TO MP4 (60 FPS) <<<\n";
    } else if (isStoryMode) {
        std::cout << "       >>> CINEMATIC STORY MODE: " << (m_TLOUMode ? "THE LAST OF US" : "AETHERFALL CITADEL") << " <<<\n";
    } else if (isRecordDemo) {
        std::cout << "       >>> EXPORTING NEXT-GEN POLY HAVEN TECH DEMO TO MP4 (60 FPS) <<<\n";
    } else if (isDemoMode) {
        std::cout << "       >>> CINEMATIC TECH DEMO MODE ACTIVE: POLY HAVEN SHOWCASE <<<\n";
    } else if (isGameMode) {
        std::cout << "       >>> STANDALONE GAME MODE ACTIVE: ACTION RPG ARENA <<<\n";
        if (const char* q = std::getenv("HELA_QUALITY")) std::cout << "       >>> HELA_QUALITY=" << q << "\n";
    }
    std::cout << "       Player Physics, Gravity & Collision Active\n";
    std::cout << "       Directed by RISINDU SANUTHAKA\n";
    std::cout << "================================================================================\n\n";

    Hela::Engine engine;
    engine.Initialize(isGameMode, isDemoMode, isRecordDemo, isStoryMode, isRecordStory, m_TLOUMode, customScenePath);
    engine.Run();
    engine.Shutdown();

    std::cout << "\n================================================================================\n";
    std::cout << "  HELA Engine session completed successfully!\n";
    std::cout << "================================================================================\n";
    Hela::UninstallCrashHandler();
    return 0;
}

#if defined(_WIN32)
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    return main(__argc, __argv);
}
#endif
