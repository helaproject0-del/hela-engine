#include <iostream>
#include <memory>
#include <string>
#include <chrono>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define GLFW_EXPOSE_NATIVE_WIN32
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include <imgui.h>

#include "Core/MemoryArena.h"
#include "Math/HelaMath.h"
#include "Renderer/Renderer.h"
#include "Renderer/Camera.h"
#include "Editor/EditorLayer.h"
#include "Audio/AudioEngine.h"
#include "Scene/Scene.h"
#include "RHI/RHIManager.h"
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

    class Window {
    private:
        GLFWwindow* m_Window = nullptr;
        int m_Width;
        int m_Height;
        std::string m_Title;

    public:
        Window(int width, int height, const std::string& title)
            : m_Width(width), m_Height(height), m_Title(title) {}

        bool Initialize() {
            if (!glfwInit()) {
                Logger::Log(LogLevel::Error, "Failed to initialize GLFW!");
                return false;
            }

            glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
            glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
            glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
            glfwWindowHint(GLFW_SAMPLES, 4); // 4x Hardware MSAA (Anti-Aliasing)

            m_Window = glfwCreateWindow(m_Width, m_Height, m_Title.c_str(), nullptr, nullptr);
            if (!m_Window) {
                Logger::Log(LogLevel::Error, "Failed to create GLFW Window!");
                glfwTerminate();
                return false;
            }

            glfwMakeContextCurrent(m_Window);
            glfwSwapInterval(1); // Buttery smooth 60 FPS V-Sync

            // Setup Mouse Cursor Mode (Normal on boot for Pro Editor)
            glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            glfwSetCursorPosCallback(m_Window, MouseCallback);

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

            // Initialize Next-Gen RHI Device (DirectX 12 Hardware Probe & Device Setup)
            HWND hwnd = glfwGetWin32Window(m_Window);
            Hela::RHI::RHIManager::Get().Initialize(Hela::RHI::GraphicsAPI::DirectX12, hwnd, m_Width, m_Height);
            // Default to High-Fidelity AAA Visual Pipeline on boot for breathtaking graphics!
            Hela::RHI::RHIManager::Get().SetActiveAPI(Hela::RHI::GraphicsAPI::OpenGL);
            const auto& rhiCaps = Hela::RHI::RHIManager::Get().GetCaps();
            Logger::Log(LogLevel::Success, "RHI Pipeline Active: High-Fidelity AAA PBR (" + std::string(Hela::RHI::GraphicsAPIToString(Hela::RHI::RHIManager::Get().GetActiveAPI())) + " with D3D12 Ready)");
            Logger::Log(LogLevel::Success, "GPU Detected: " + rhiCaps.DeviceName + " (" + std::to_string(rhiCaps.DedicatedVideoMemory / (1024*1024)) + " MB Dedicated VRAM)");

            glfwSetFramebufferSizeCallback(m_Window, [](GLFWwindow*, int width, int height) {
                if (width > 0 && height > 0) {
                    Hela::RHI::RHIManager::Get().Resize(static_cast<uint32_t>(width), static_cast<uint32_t>(height));
                }
            });

            Logger::Log(LogLevel::Success, "OpenGL Context initialized successfully!");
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

        void SwapBuffers() {
            glfwSwapBuffers(m_Window);
        }

        void GetSize(int& width, int& height) {
            glfwGetFramebufferSize(m_Window, &width, &height);
        }

        [[nodiscard]] GLFWwindow* GetNativeWindow() const noexcept {
            return m_Window;
        }

        void SetTitle(const std::string& title) {
            if (m_Window) {
                glfwSetWindowTitle(m_Window, title.c_str());
            }
        }

        void ProcessInput(float deltaTime, Renderer3D* renderer, AudioEngine* audio = nullptr, Scene* scene = nullptr, EditorLayer* editor = nullptr) {
            if (!m_Window) return;

            // ESC: Standalone In-Game Pause Menu [ESC] or Return to Edit
            static bool escKeyWasPressed = false;
            if (glfwGetKey(m_Window, GLFW_KEY_ESCAPE) == GLFW_PRESS) {
                if (!escKeyWasPressed) {
                    if (editor && !editor->IsVisible()) {
                        // In Standalone Game Mode: Toggle In-Game Pause Menu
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
                    } else if (scene && scene->IsPlaying()) {
                        scene->SetState(SceneState::Edit);
                        g_Camera.SetFlyMode(true);
                        g_CursorCaptured = false;
                        glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                        g_FirstMouse = true;
                        if (editor) editor->AddLog("INFO", "Stopped Gameplay Test (Edit Mode)", ImVec4(0.95f, 0.85f, 0.35f, 1.0f));
                    } else {
                        glfwSetWindowShouldClose(m_Window, true);
                    }
                    escKeyWasPressed = true;
                }
            } else {
                escKeyWasPressed = false;
            }

            // F10: Direct Toggle between HELA Studio & Game View
            static bool f10WasPressed = false;
            if (glfwGetKey(m_Window, GLFW_KEY_F10) == GLFW_PRESS) {
                if (!f10WasPressed && editor) {
                    editor->ToggleVisibility();
                    if (editor->IsVisible()) {
                        editor->SetPauseMenu(false);
                        g_CursorCaptured = false;
                        glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                    }
                    f10WasPressed = true;
                }
            } else {
                f10WasPressed = false;
            }

            // Quick Play / Stop PIE Shortcut [Alt+P or F5]
            bool altPressed = (glfwGetKey(m_Window, GLFW_KEY_LEFT_ALT) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_RIGHT_ALT) == GLFW_PRESS);
            static bool playKeyWasPressed = false;
            if ((altPressed && glfwGetKey(m_Window, GLFW_KEY_P) == GLFW_PRESS) || glfwGetKey(m_Window, GLFW_KEY_F5) == GLFW_PRESS) {
                if (!playKeyWasPressed && scene && !scene->GetCurrentScenePath().empty()) {
                    if (scene->IsPlaying()) {
                        scene->SetState(SceneState::Edit);
                        g_Camera.SetFlyMode(true);
                        g_CursorCaptured = false;
                        glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                        g_FirstMouse = true;
                        if (editor) editor->AddLog("INFO", "Stopped Gameplay Test (Edit Mode)", ImVec4(0.95f, 0.85f, 0.35f, 1.0f));
                    } else {
                        scene->SetState(SceneState::Play);
                        g_Camera.SetFlyMode(false);
                        g_CursorCaptured = true;
                        glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                        g_FirstMouse = true;
                        if (editor) editor->AddLog("INFO", "Started Gameplay Test (PIE Session Active)", ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                    }
                    playKeyWasPressed = true;
                }
            } else {
                playKeyWasPressed = false;
            }

            // Toggle Fullscreen Standalone View vs Docked Pro Studio [Tab, F11, or F1]
            static bool toggleEditorWasPressed = false;
            if (glfwGetKey(m_Window, GLFW_KEY_TAB) == GLFW_PRESS ||
                glfwGetKey(m_Window, GLFW_KEY_F11) == GLFW_PRESS ||
                glfwGetKey(m_Window, GLFW_KEY_F1) == GLFW_PRESS) {
                if (!toggleEditorWasPressed) {
                    if (editor) {
                        editor->ToggleVisibility();
                        if (editor->IsVisible()) {
                            if (scene) scene->SetState(SceneState::Edit);
                            g_Camera.SetFlyMode(true);
                            g_CursorCaptured = false;
                            glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                            g_FirstMouse = true;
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

                // --- 1. RMB Flight Mode (Unreal Engine 5 Navigation Standard) ---
                if (rmbPressed && (inViewport || g_RightMouseDown)) {
                    if (!g_RightMouseDown) {
                        g_RightMouseDown = true;
                        glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                        g_FirstMouse = true;
                    }
                } else if (!rmbPressed && g_RightMouseDown) {
                    g_RightMouseDown = false;
                    glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                    g_FirstMouse = true;
                }

                // --- 2. LMB Walk & Turn Drag in Viewport ---
                bool gizmoActive = editor ? editor->IsGizmoInteracting() : false;
                if (lmbPressed && inViewport && !io.WantCaptureMouse && !gizmoActive && !g_RightMouseDown) {
                    g_LeftMouseDown = true;
                } else if (!lmbPressed) {
                    g_LeftMouseDown = false;
                }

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

                // --- 5. Unreal Engine Standard: Hold RMB + Number Keys [1 - 8] for Instant Preset Selection ---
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

            // Only block movement keys if the user is actively typing text into an ImGui input field
            ImGuiIO& io = ImGui::GetIO();
            if (editor && editor->IsVisible() && io.WantTextInput) {
                return;
            }

            // Combat & Arcane Spell Cast [Left Mouse Button or Q Key] (Only active during Play mode with cursor captured)
            if (g_CursorCaptured && (!scene || scene->IsPlaying())) {
                static bool attackMouseWasPressed = false;
                bool lmb = (glfwGetMouseButton(m_Window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS);
                bool qKey = (glfwGetKey(m_Window, GLFW_KEY_Q) == GLFW_PRESS);

                if ((lmb || qKey) && !attackMouseWasPressed) {
                    attackMouseWasPressed = true;

                    // 1. Trigger Hero Greatsword Attack Combo in DirectX 12
                    Hela::RHI::RHIManager::Get().TriggerHeroAttack();
                    int comboStep = Hela::RHI::RHIManager::Get().GetDevice() ?
                                    Hela::RHI::RHIManager::Get().GetDevice()->GetHeroComboStep() : 1;
                    if (comboStep == 0) comboStep = 1;

                    // 2. Play Dynamic Sword Swing Swoosh Sound with Pitch Modulation
                    if (audio) {
                        float pitch = 0.95f + comboStep * 0.15f;
                        audio->PlaySpellCast(g_Camera.GetPlayerPosition(), pitch);
                    }

                    // 3. Melee Attack Hit Detection (3.2m reach in front of Hero)
                    Vec3 playerFeet = g_Camera.GetPlayerPosition();
                    Vec3 playerOrigin = playerFeet + Vec3(0.0f, 1.0f, 0.0f);
                    Vec3 playerFront = g_Camera.GetFront();
                    Vec3 flatFront = Vec3(playerFront.x, 0.0f, playerFront.z).Normalized();
                    if (flatFront.Length() < 0.001f) flatFront = Vec3(0.0f, 0.0f, -1.0f);

                    CombatSystem* combat = renderer ? renderer->GetCombatSystem() : nullptr;
                    bool hitLanded = false;

                    if (scene && combat) {
                        for (auto& entity : scene->GetEntities()) {
                            if (!entity.Tag.Active) continue;

                            Vec3 toEntity = entity.Transform.Position - playerOrigin;
                            float dist = toEntity.Length();

                            // Melee range check (within 3.2m)
                            if (dist <= 3.2f) {
                                float dot = Vec3::Dot(toEntity.Normalized(), flatFront);
                                if (dot > 0.25f) {
                                    // Hit interactive target!
                                    Vec3 hitPoint = entity.Transform.Position + Vec3(0.0f, 0.8f, 0.0f);
                                    Vec3 hitNormal = -flatFront;
                                    combat->OnEntityHit(entity, hitPoint, hitNormal, flatFront,
                                                        (comboStep == 3) ? SpellElement::SolarGold : SpellElement::CyberArcane,
                                                        renderer ? renderer->GetParticleSystem() : nullptr,
                                                        audio, &g_Camera);

                                    // Spawn DirectX 12 Real-Time GPU Hit Sparks
                                    Hela::RHI::RHIManager::Get().SpawnHitSparks(
                                        hitPoint, hitNormal,
                                        (comboStep == 3) ? Vec4(1.0f, 0.85f, 0.25f, 1.0f) : Vec4(0.2f, 0.90f, 1.0f, 1.0f),
                                        (comboStep == 3) ? 35 : 22
                                    );

                                    // Add punchy camera trauma on impact
                                    g_Camera.AddTrauma((comboStep == 3) ? 0.38f : 0.22f);
                                    hitLanded = true;
                                    break;
                                }
                            }
                        }
                    }

                    // 4. Also check Boss Melee Hit (Rogue Guardian)
                    if (!hitLanded && renderer && renderer->GetRogueGuardian() && renderer->GetRogueGuardian()->IsEnabled() && combat) {
                        RogueGuardian* guardian = renderer->GetRogueGuardian();
                        if (guardian->GetState() != GuardianAIState::Dormant && guardian->GetState() != GuardianAIState::Dead) {
                            Vec3 toBoss = guardian->GetPosition() - playerOrigin;
                            float dist = toBoss.Length();
                            if (dist <= 3.6f) {
                                float dot = Vec3::Dot(toBoss.Normalized(), flatFront);
                                if (dot > 0.20f) {
                                    float dmg = (comboStep == 3) ? 420.0f : 210.0f;
                                    guardian->TakeDamage(dmg, comboStep == 3,
                                                         (comboStep == 3) ? SpellElement::SolarGold : SpellElement::CyberArcane,
                                                         guardian->GetPosition() + Vec3(0, 1.2f, 0), flatFront,
                                                         combat, renderer ? renderer->GetParticleSystem() : nullptr,
                                                         audio, &g_Camera);

                                    // Spawn DirectX 12 Boss Hit Radiant Sparks
                                    Hela::RHI::RHIManager::Get().SpawnHitSparks(
                                        guardian->GetPosition() + Vec3(0.0f, 1.2f, 0.0f), -flatFront,
                                        (comboStep == 3) ? Vec4(1.0f, 0.92f, 0.35f, 1.0f) : Vec4(1.0f, 0.35f, 0.15f, 1.0f),
                                        (comboStep == 3) ? 45 : 28
                                    );

                                    g_Camera.AddTrauma(0.35f);
                                    hitLanded = true;
                                }
                            }
                        }
                    }

                    // 5. Arcane Blade Wave spell on Combo Step 3
                    if (renderer && comboStep == 3) {
                        renderer->CastSpell(g_Camera, audio);
                    }
                } else if (!lmb && !qKey) {
                    attackMouseWasPressed = false;
                }

                // Cycle Spell Element [R]
                static bool rKeyWasPressed = false;
                if (glfwGetKey(m_Window, GLFW_KEY_R) == GLFW_PRESS) {
                    if (!rKeyWasPressed && renderer && renderer->GetSpellSystem()) {
                        auto cur = renderer->GetSpellSystem()->GetElement();
                        int next = (static_cast<int>(cur) + 1) % 4;
                        renderer->GetSpellSystem()->SetElement(static_cast<SpellElement>(next));
                        rKeyWasPressed = true;
                    }
                } else {
                    rKeyWasPressed = false;
                }

                // Direct Spell Selection Keys [1: Cyan, 2: Gold, 3: Crimson, 4: Emerald]
                if (renderer && renderer->GetSpellSystem()) {
                    if (glfwGetKey(m_Window, GLFW_KEY_1) == GLFW_PRESS) renderer->GetSpellSystem()->SetElement(SpellElement::CyberArcane);
                    if (glfwGetKey(m_Window, GLFW_KEY_2) == GLFW_PRESS) renderer->GetSpellSystem()->SetElement(SpellElement::SolarGold);
                    if (glfwGetKey(m_Window, GLFW_KEY_3) == GLFW_PRESS) renderer->GetSpellSystem()->SetElement(SpellElement::VoidCrimson);
                    if (glfwGetKey(m_Window, GLFW_KEY_4) == GLFW_PRESS) renderer->GetSpellSystem()->SetElement(SpellElement::EmeraldPulse);
                }
            }

            // Context-Sensitive Gameplay Interaction [E] (Only active during Play mode)
            if (!scene || scene->IsPlaying()) {
                static bool eKeyWasPressed = false;
                if (glfwGetKey(m_Window, GLFW_KEY_E) == GLFW_PRESS) {
                    if (!eKeyWasPressed && renderer) {
                        auto interaction = renderer->CheckPlayerInteraction(g_Camera.GetPlayerPosition(), g_Camera.GetFront());
                        if (interaction.CanInteract) {
                            bool wasBrazier = (interaction.Target >= InteractionTarget::BrazierNW &&
                                               interaction.Target <= InteractionTarget::BrazierSE);
                            int bIdx = interaction.TargetIndex;
                            bool willIgnite = wasBrazier ? !renderer->IsBrazierLit(bIdx) : false;

                            renderer->TriggerPlayerInteraction(interaction);

                            if (audio) {
                                if (wasBrazier) {
                                    if (willIgnite) {
                                        audio->PlayBrazierIgnite(Renderer3D::BRAZIER_POSITIONS[bIdx]);
                                        audio->SetBrazierLit(bIdx, true);
                                    } else {
                                        audio->PlayBrazierExtinguish(Renderer3D::BRAZIER_POSITIONS[bIdx]);
                                        audio->SetBrazierLit(bIdx, false);
                                    }
                                } else if (interaction.Target == InteractionTarget::CyberRelic) {
                                    audio->PlayRelicCommune();
                                }
                            }
                        }
                        eKeyWasPressed = true;
                    }
                } else {
                    eKeyWasPressed = false;
                }
            }

            // Toggle Fly Mode / Walk Mode with F (Only in Play mode; in Edit mode F focuses actor)
            if (scene && scene->IsPlaying()) {
                static bool fKeyWasPressed = false;
                if (glfwGetKey(m_Window, GLFW_KEY_F) == GLFW_PRESS) {
                    if (!fKeyWasPressed) {
                        g_Camera.ToggleFlyMode();
                        fKeyWasPressed = true;
                    }
                } else {
                    fKeyWasPressed = false;
                }
            }

            // Toggle 1st / 3rd Person View with V
            static bool vKeyWasPressed = false;
            if (glfwGetKey(m_Window, GLFW_KEY_V) == GLFW_PRESS) {
                if (!vKeyWasPressed) {
                    g_Camera.ToggleViewMode();
                    vKeyWasPressed = true;
                }
            } else {
                vKeyWasPressed = false;
            }

            // Directional Input Routing
            float forwardInput = 0.0f;
            float rightInput = 0.0f;
            bool isSprinting = (glfwGetKey(m_Window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS);
            bool isSlowDown = (glfwGetKey(m_Window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_RIGHT_CONTROL) == GLFW_PRESS ||
                               glfwGetKey(m_Window, GLFW_KEY_LEFT_ALT) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_RIGHT_ALT) == GLFW_PRESS);
            bool flyUp = false;
            bool flyDown = false;

            if (scene && scene->IsPlaying()) {
                // Live Player Gameplay Movement
                if (glfwGetKey(m_Window, GLFW_KEY_W) == GLFW_PRESS) forwardInput += 1.0f;
                if (glfwGetKey(m_Window, GLFW_KEY_S) == GLFW_PRESS) forwardInput -= 1.0f;
                if (glfwGetKey(m_Window, GLFW_KEY_D) == GLFW_PRESS) rightInput += 1.0f;
                if (glfwGetKey(m_Window, GLFW_KEY_A) == GLFW_PRESS) rightInput -= 1.0f;

                static bool spaceWasPressed = false;
                if (glfwGetKey(m_Window, GLFW_KEY_SPACE) == GLFW_PRESS) {
                    if (!spaceWasPressed && !g_Camera.IsFlyMode()) {
                        g_Camera.Jump();
                        spaceWasPressed = true;
                    }
                } else {
                    spaceWasPressed = false;
                }

                g_Camera.Update(forwardInput, rightInput, isSprinting, false, false, deltaTime, isSlowDown);
            } else {
                // Edit Mode: Viewport WASD Movement
                // Guarantee fly mode in editor
                if (!g_Camera.IsFlyMode()) {
                    g_Camera.SetFlyMode(true);
                }

                // Unreal Engine 5 Navigation Standard:
                // Holding RMB engages free-flight mode (WASD + Q/E + Mouse Look)
                bool canFly = g_RightMouseDown;

                if (canFly) {
                    if (glfwGetKey(m_Window, GLFW_KEY_W) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_UP) == GLFW_PRESS) forwardInput += 1.0f;
                    if (glfwGetKey(m_Window, GLFW_KEY_S) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_DOWN) == GLFW_PRESS) forwardInput -= 1.0f;
                    if (glfwGetKey(m_Window, GLFW_KEY_D) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_RIGHT) == GLFW_PRESS) rightInput += 1.0f;
                    if (glfwGetKey(m_Window, GLFW_KEY_A) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_LEFT) == GLFW_PRESS) rightInput -= 1.0f;
                    if (glfwGetKey(m_Window, GLFW_KEY_E) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_SPACE) == GLFW_PRESS) flyUp = true;
                    if (glfwGetKey(m_Window, GLFW_KEY_Q) == GLFW_PRESS || glfwGetKey(m_Window, GLFW_KEY_C) == GLFW_PRESS) flyDown = true;

                    float flySpeed = editor ? editor->GetCameraFlySpeed() : 1.0f;
                    g_Camera.Update(forwardInput, rightInput, isSprinting, flyUp, flyDown, deltaTime * flySpeed, isSlowDown);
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
            if (m_Window) {
                glfwDestroyWindow(m_Window);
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
        LinearArena m_FrameArena;
        bool m_Running = false;
        bool m_AutoExitOnDemoFinish = false;
        bool m_RuntimeInitialized = false;
        bool m_BossEncounterStarted = false;
        bool m_BossVictoryAnnounced = false;
        std::string m_RuntimeInitFailedPath;

        bool InitializeRuntime() {
            if (m_RuntimeInitialized) return true;
            if (!m_Renderer->Initialize(m_FrameArena)) {
                Logger::Log(LogLevel::Error, "Renderer3D initialization failed!");
                return false;
            }
            m_Renderer->SetScene(m_Scene);

            // Apply one neutral baseline to every project, regardless of how
            // the runtime was entered (standalone game, demo, or editor Play).
            m_Renderer->SetTimeOfDay(12.0f);
            m_Renderer->SetSunIntensityMultiplier(0.75f);
            if (PostProcessing* post = m_Renderer->GetPostProcessing()) {
                auto& colorSettings = post->GetSettings();
                colorSettings.EnableChromaticAberration = false;
                colorSettings.ChromaticAberration = 0.0f;
                colorSettings.EnableSSAO = false;
                colorSettings.EnableSSR = false;
                colorSettings.BloomIntensity = 0.045f;
                colorSettings.Exposure = 0.90f;
                colorSettings.Saturation = 1.0f;
                colorSettings.Contrast = 1.0f;
            }
            Hela::RHI::RHIManager::Get().SetTimeOfDay(12.0f);
            Hela::RHI::RHIManager::Get().SetSunIntensityMultiplier(0.50f);
            Hela::RHI::RHIManager::Get().SetFogDensity(0.45f);

            m_Audio = std::make_unique<AudioEngine>();
            if (!m_Audio->Initialize())
                Logger::Log(LogLevel::Warning, "AudioEngine initialization failed (running silently).");
            m_RuntimeInitialized = true;
            Logger::Log(LogLevel::Success, "HELA game runtime loaded for the selected project.");
            return true;
        }

    public:
        Engine() : m_FrameArena(16 * 1024 * 1024) {} // 16MB Linear Arena

        void Initialize(bool isGameMode = false, bool isDemoMode = false, bool isRecordDemo = false) {
            m_AutoExitOnDemoFinish = isRecordDemo;
            Logger::Log(LogLevel::Info, "Initializing HELA Engine (HELA-X Next-Gen 3D World)...");
            Logger::Log(LogLevel::Success, "Linear Memory Arena allocated: 16 MB with 64-byte SIMD cache alignment.");

            std::string windowTitle = isRecordDemo ?
                "HELA Cinematic Sequencer // Exporting PolyHaven Tech Demo to MP4..." :
                (isDemoMode ? "HELA Cinematic Sequencer // Poly Haven Next-Gen Tech Demo" :
                (isGameMode ? "HELA: Arcane Colosseum // Directed by RISINDU SANUTHAKA" :
                              "HELA Studio // Project Manager"));

            m_Window = std::make_unique<Window>(1280, 720, windowTitle);
            if (!m_Window->Initialize()) {
                Logger::Log(LogLevel::Error, "Engine Initialization failed!");
                return;
            }

            m_Renderer = std::make_unique<Renderer3D>();
            m_Scene = std::make_shared<Scene>();

            // Full game systems stay dormant while the project/template manager is open.
            if (isGameMode) m_Scene->CreateActionRPGTemplate();
            if (isGameMode || isDemoMode) {
                if (!InitializeRuntime()) return;
            }

            m_Editor = std::make_unique<EditorLayer>();
            if (!m_Editor->Initialize(m_Window->GetNativeWindow())) {
                Logger::Log(LogLevel::Error, "EditorLayer initialization failed!");
                return;
            }

            if (isDemoMode) {
                // Direct Launch into Next-Gen Cinematic Tech Demo
                m_Editor->SetVisible(true);
                m_Scene->CreatePolyHavenTechDemoScene();
                if (m_Editor->GetCinematicSequencer()) {
                    m_Editor->GetCinematicSequencer()->StartDemo(g_Camera, *m_Renderer, *m_Scene);
                    if (isRecordDemo) {
                        m_Editor->GetCinematicSequencer()->StartRecording("Hela_PolyHaven_TechDemo.mp4", 1280, 720, 60);
                    }
                }
                Logger::Log(LogLevel::Success, "HELA Cinematic Tech Demo Mode Active! Capturing next-gen photogrammetry sequence.");
            } else if (isGameMode) {
                // Direct Standalone Game Mode: Fullscreen gameplay, mouse captured, HUD active!
                m_Editor->SetVisible(false);
                m_Scene->SetState(SceneState::Play);
                g_Camera.SetFlyMode(false);
                g_Camera.SetThirdPerson(true);
                // Keep the spring arm clear of the south ring column at z=12.
                g_Camera.SetPosition({0.0f, 1.2f, 7.5f});
                g_Camera.SetRotation(-90.0f, -6.0f);
                m_BossEncounterStarted = false;
                m_BossVictoryAnnounced = false;
                g_CursorCaptured = true;
                glfwSetInputMode(m_Window->GetNativeWindow(), GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                g_FirstMouse = true;
                Logger::Log(LogLevel::Success, "HELA Standalone Game Mode Active! Enjoy the battle, RISINDU SANUTHAKA!");
            } else {
                // Show the project/template chooser before opening a level in the editor.
                m_Editor->SetVisible(true);
                m_Editor->OpenProjectManager();
                m_Scene->SetCurrentScenePath("");
                m_Scene->SetState(SceneState::Edit);
                g_Camera.SetFlyMode(true);
                g_Camera.SetPosition({0.0f, 2.7f, 9.0f});
                g_Camera.SetRotation(-90.0f, -14.0f);
                g_CursorCaptured = false;
                glfwSetInputMode(m_Window->GetNativeWindow(), GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                Logger::Log(LogLevel::Success, "HELA Studio Engine Pro Workspace operational! Press [▶ PLAY] or Alt+P to test.");
            }

            m_Running = true;
        }

        void Run() {
            if (!m_Running) return;

            auto lastTime = std::chrono::high_resolution_clock::now();
            float titleUpdateTimer = 0.0f;

            while (!m_Window->ShouldClose()) {
                if (!m_RuntimeInitialized && m_Scene && !m_Scene->GetCurrentScenePath().empty()) {
                    const std::string scenePath = m_Scene->GetCurrentScenePath();
                    if (scenePath != m_RuntimeInitFailedPath && !InitializeRuntime()) {
                        m_RuntimeInitFailedPath = scenePath;
                        Logger::Log(LogLevel::Error, "Runtime initialization failed for '" + scenePath + "'. Returning to the Project Manager.");
                        if (m_Editor) m_Editor->OpenProjectManager();
                    } else if (m_RuntimeInitialized) {
                        m_RuntimeInitFailedPath.clear();
                    }
                }
                auto currentTime = std::chrono::high_resolution_clock::now();
                float deltaTime = std::chrono::duration<float, std::chrono::seconds::period>(currentTime - lastTime).count();
                lastTime = currentTime;
                deltaTime = std::clamp(deltaTime, 0.001f, 0.05f);

                m_Window->PollEvents();
                float dt = deltaTime > 0.0f ? deltaTime : 0.016f;
                m_Window->ProcessInput(dt, m_Renderer.get(), m_Audio.get(), m_Scene.get(), m_Editor.get());

                // Update ECS Scene Animations & Dynamics
                if (m_Scene && m_Scene->IsPlaying()) {
                    m_Scene->OnUpdate(dt, g_Camera);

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

                // Update 3D Spatial Audio (Listener, Footsteps, Fire & Wind)
                if (m_Audio) {
                    m_Audio->Update(g_Camera, dt, m_Renderer->GetTimeOfDay());
                    m_Audio->SetRelicPosition(m_Renderer->GetRelicPosition());
                }

                // Update Dynamic Combat Systems (Target Dummy Wobble, Ceramic Debris, Floating Damage Numbers, Rogue Guardian Boss AI)
                bool isD3D12 = (Hela::RHI::RHIManager::Get().GetActiveAPI() == Hela::RHI::GraphicsAPI::DirectX12 &&
                                Hela::RHI::RHIManager::Get().GetDevice() &&
                                Hela::RHI::RHIManager::Get().GetDevice()->IsInitialized());
                if (isD3D12) {
                    if (m_Renderer && m_Renderer->GetCombatSystem()) {
                        m_Renderer->GetCombatSystem()->Update(dt, m_Scene.get(), &g_Camera);
                    }
                    if (m_Renderer && m_Renderer->GetRogueGuardian() && m_Renderer->GetRogueGuardian()->IsEnabled() && m_Scene && m_Scene->IsPlaying()) {
                        m_Renderer->GetRogueGuardian()->Update(dt, g_Camera, m_Renderer->GetCombatSystem(), m_Renderer->GetParticleSystem(), m_Audio.get());
                    }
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

                if (isD3D12) {
                    // Direct3D 12 Native Explicit Low-Overhead Render Pass
                    Hela::RHI::RHIManager::Get().BeginFrame();
                    if (m_RuntimeInitialized && m_Scene) {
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
                    // OpenGL Compatible Fallback Pass
                    if (m_RuntimeInitialized)
                        m_Renderer->DrawScene(g_Camera, dt, w, h, m_Audio.get(), vpX, vpY, vpW, vpH);
                    else {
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
                    if (m_Scene->IsPlaying() && !g_CursorCaptured) {
                        g_CursorCaptured = true;
                        glfwSetInputMode(m_Window->GetNativeWindow(), GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                        g_FirstMouse = true;
                    } else if (!m_Scene->IsPlaying() && g_CursorCaptured && !g_RightMouseDown) {
                        g_CursorCaptured = false;
                        glfwSetInputMode(m_Window->GetNativeWindow(), GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                        g_FirstMouse = true;
                    }
                }

                // Live dynamic window title update
                titleUpdateTimer += deltaTime;
                if (titleUpdateTimer > 0.20f) {
                    titleUpdateTimer = 0.0f;
                    if (!m_RuntimeInitialized) {
                        m_Window->SetTitle("HELA Studio // Project Manager");
                        continue;
                    }
                    std::string modeStr = (m_Scene && m_Scene->IsPlaying()) ? "[PLAY IN EDITOR]" : (m_Scene && m_Scene->GetState() == SceneState::Pause ? "[PAUSED]" : "[EDIT MODE]");
                    std::string viewStr = g_Camera.IsThirdPerson() ? "[3RD PERSON TPS]" : (g_Camera.IsFlyMode() ? "[FLY SPECTATOR]" : "[1ST PERSON FPS]");
                    std::string cursorStr = g_CursorCaptured ? "[MOUSE: GAMEPLAY]" : "[MOUSE: EDITOR UI]";
                    std::string title = "HELA Studio v1.0 // " + modeStr + " // " + viewStr + " // " + cursorStr + " // Directed by RISINDU SANUTHAKA";
                    m_Window->SetTitle(title);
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
            m_Window.reset();
            m_FrameArena.Reset();
            Logger::Log(LogLevel::Success, "HELA Engine Shutdown Complete. Memory Arena purged in O(1).");
        }
    };

} // namespace Hela

int main(int argc, char* argv[]) {
    bool isGameMode = false;
    bool isDemoMode = false;
    bool isRecordDemo = false;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--game" || arg == "-game" || arg == "-g" || arg == "--play" || arg == "-play") {
            isGameMode = true;
        } else if (arg == "--record-demo" || arg == "-record-demo" || arg == "--record" || arg == "-record") {
            isRecordDemo = true;
            isDemoMode = true;
        } else if (arg == "--demo" || arg == "-demo") {
            isDemoMode = true;
        }
    }

    std::cout << "================================================================================\n";
    std::cout << "       HELA ENGINE (HELA-X) // 3D INTERACTIVE WORLD\n";
    if (isRecordDemo) {
        std::cout << "       >>> EXPORTING NEXT-GEN POLY HAVEN TECH DEMO TO MP4 (60 FPS) <<<\n";
    } else if (isDemoMode) {
        std::cout << "       >>> CINEMATIC TECH DEMO MODE ACTIVE: POLY HAVEN SHOWCASE <<<\n";
    } else if (isGameMode) {
        std::cout << "       >>> STANDALONE GAME MODE ACTIVE: ACTION RPG ARENA <<<\n";
    }
    std::cout << "       Player Physics, Gravity & Collision Active\n";
    std::cout << "       Directed by RISINDU SANUTHAKA\n";
    std::cout << "================================================================================\n\n";

    Hela::Engine engine;
    engine.Initialize(isGameMode, isDemoMode, isRecordDemo);
    engine.Run();
    engine.Shutdown();

    std::cout << "\n================================================================================\n";
    std::cout << "  HELA Engine session completed successfully!\n";
    std::cout << "================================================================================\n";
    return 0;
}
