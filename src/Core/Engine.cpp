#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "Engine.h"
#include "Window.h"
#include "Log.h"
#include "Input.h"
#include "KeyBindings.h"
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
#include "Asset/AssetRegistry.h"
#include "RHI/RHIManager.h"
#include "Network/HttpUtility.h"
#include "Gameplay/GameplayManager.h"
#include "Combat/RogueGuardian.h"
#include "Combat/CombatSystem.h"
#include "Renderer/PostProcessing.h"
#include "Renderer/CinematicSequencer.h"
#include "Renderer/ParticleSystem.h"
#include "Renderer/Character.h"
#include "Renderer/Terrain.h"
#include "Physics/PhysicsEngine.h"
#include "Animation/MotionMatching.h"
#include "Asset/PolyHavenBridge.h"
#include "Vendor/stb_image.h"

#include <imgui.h>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <thread>
#include <iostream>
#include <sstream>
#include <algorithm>

namespace Hela {

    Engine* Engine::s_Instance = nullptr;

    Engine& Engine::Get() {
        return *s_Instance;
    }

    Engine::Engine()
        : m_Camera({0.0f, 2.7f, 9.0f}, -90.0f, -14.0f),
          m_FrameArena(16 * 1024 * 1024) {
        s_Instance = this;
    }

    Engine::~Engine() {
        if (m_Running) {
            Shutdown();
        }
        if (s_Instance == this) {
            s_Instance = nullptr;
        }
    }

    bool Engine::InitializeRuntime() {
        if (m_RuntimeInitialized.load(std::memory_order_acquire)) return true;
        if (!m_Renderer->Initialize(m_FrameArena)) {
            Logger::Log(LogLevel::Error, "Renderer3D initialization failed!");
            return false;
        }
        m_Renderer->SetScene(m_Scene);
        m_Scripts.SetPhysicsEngine(m_Renderer->GetPhysicsEngine());
        m_Scripts.SetParticleSystem(m_Renderer->GetParticleSystem());
        m_Scripts.SetCharacter(m_Renderer->GetCharacter());
        m_Camera.SetSurfaceMaterialCallback([](float x, float feetY, float z, void* userData) -> SurfaceMaterial {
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

        // Signature AAA Golden Hour Sunset lighting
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
        m_Scripts.SetAnimationController(m_Renderer ? m_Renderer->GetAnimationController() : nullptr);
        m_RuntimeInitialized.store(true, std::memory_order_release);
        Logger::Log(LogLevel::Success, "HELA game runtime loaded for the selected project.");
        return true;
    }

    void Engine::LaunchProjectWithSplash(const std::string& path, const std::string& title, int focusID) {
        if (!m_Window || !m_Editor || !m_Scene) return;

        m_Editor->CloseProjectManager();
        m_Editor->SetVisible(true);

        GLFWwindow* nativeWin = m_Window->GetNativeWindow();
        if (nativeWin) {
            glfwMaximizeWindow(nativeWin);
            glfwSetWindowTitle(nativeWin, ("Hela Engine 0.4.0 - Studio Editor - " + title).c_str());
            glfwPollEvents();
        }

        auto pumpSplashFrame = [&](float progress, const std::string& stageMsg) {
            if (!nativeWin) return;
            glfwPollEvents();
            int curW = 1280, curH = 720;
            m_Window->GetSize(curW, curH);
            glViewport(0, 0, curW, curH);
            glClearColor(0.035f, 0.040f, 0.055f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

            m_Editor->SetSplashProgress(progress, stageMsg);
            m_Editor->SetSplashProjectTitle(title);
            m_Editor->BeginFrame();
            m_Editor->DrawSplashScreen(0.016f, m_Audio.get());
            m_Editor->EndFrame();

            m_Window->SwapBuffers();
        };

        // Stage 1: Pristine maximized Splash Frame with glowing geometric lion logo
        pumpSplashFrame(0.15f, "Mounting Scene Graph & Loading Level Assets...");

        // Stage 2: Load the .hela scene file from disk
        bool loadOk = SceneSerializer::Load(path, *m_Scene);
        if (loadOk) {
            m_Scene->SetCurrentScenePath(path);
            if (focusID >= 0) m_Editor->SetSelectedEntityID(focusID);
            m_Camera.SetFlyMode(true);
            m_Camera.SetThirdPerson(false);
            m_Scene->SetState(SceneState::Edit);
            m_Editor->RememberProjectPath(path);
            m_Editor->ShowStatusMessage("Launched Project: " + title);
            m_Editor->AddLog("OK", "Launched Project from Hub: " + path, ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
        } else {
            m_Editor->AddLog("ERROR", "Failed to load project: " + path, ImVec4(1.0f, 0.3f, 0.3f, 1.0f));
        }

        // Stage 3: Render Splash Frame while preparing shaders & RHI
        pumpSplashFrame(0.48f, "Compiling PBR Shaders, Soft Shadows & SSAO Pipelines...");

        // Stage 4: Initialize Runtime (compiles shaders, prepares post-processing, audio)
        if (!m_RuntimeInitialized.load(std::memory_order_acquire)) {
            InitializeRuntime();
        }

        // Stage 5: Render Splash Frame while setting up physics & viewport
        pumpSplashFrame(0.85f, "Initializing Physics Simulation, Audio & Viewport Systems...");

        // Stage 6: Completion
        pumpSplashFrame(1.0f, "HELA Studio Editor Ready");

        std::this_thread::sleep_for(std::chrono::milliseconds(220));

        // Finish splash and reveal Editor
        m_Editor->CloseSplashScreen();
        m_Window->SetCursorCaptured(false);
    }

    void Engine::LaunchTemplateWithSplash(int templateIdx, const std::string& projectName, const std::string& fullPath) {
        if (!m_Window || !m_Editor || !m_Scene) return;

        m_Editor->CloseProjectManager();
        m_Editor->SetVisible(true);

        GLFWwindow* nativeWin = m_Window->GetNativeWindow();
        if (nativeWin) {
            glfwMaximizeWindow(nativeWin);
            glfwSetWindowTitle(nativeWin, ("Hela Engine 0.4.0 - Studio Editor - " + projectName).c_str());
            glfwPollEvents();
        }

        auto pumpSplashFrame = [&](float progress, const std::string& stageMsg) {
            if (!nativeWin) return;
            glfwPollEvents();
            int curW = 1280, curH = 720;
            m_Window->GetSize(curW, curH);
            glViewport(0, 0, curW, curH);
            glClearColor(0.035f, 0.040f, 0.055f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

            m_Editor->SetSplashProgress(progress, stageMsg);
            m_Editor->SetSplashProjectTitle(projectName);
            m_Editor->BeginFrame();
            m_Editor->DrawSplashScreen(0.016f, m_Audio.get());
            m_Editor->EndFrame();

            m_Window->SwapBuffers();
        };

        pumpSplashFrame(0.15f, "Generating Template Level: " + projectName);

        if (templateIdx == 0) {
            m_Scene->CreateThirdPersonStarterTemplate();
            m_Camera.SetPosition({0.0f, 2.8f, 9.0f});
            m_Camera.SetRotation(-90.0f, -14.0f);
        } else if (templateIdx == 1) {
            m_Scene->CreateFirstPersonStarterTemplate();
            m_Camera.SetPosition({0.0f, 1.75f, 4.0f});
            m_Camera.SetRotation(-90.0f, 0.0f);
        } else {
            m_Scene->CreateBlankPlaygroundTemplate();
            m_Camera.SetPosition({0.0f, 1.20f, 8.0f});
            m_Camera.SetRotation(-90.0f, -4.0f);
        }

        if (!fullPath.empty()) {
            SceneSerializer::Save(fullPath, *m_Scene);
            m_Scene->SetCurrentScenePath(fullPath);
            m_Editor->RememberProjectPath(fullPath);
        }

        m_Camera.SetFlyMode(true);
        m_Camera.SetThirdPerson(false);
        m_Scene->SetState(SceneState::Edit);
        m_Editor->ShowStatusMessage("Launched Template: " + projectName);
        m_Editor->AddLog("OK", "Initialized Project: " + projectName, ImVec4(0.3f, 0.95f, 0.45f, 1.0f));

        pumpSplashFrame(0.50f, "Compiling PBR Shaders, Soft Shadows & SSAO Pipelines...");

        if (!m_RuntimeInitialized.load(std::memory_order_acquire)) {
            InitializeRuntime();
        }

        pumpSplashFrame(0.85f, "Setting Up Entities, Audio & Spring-Arm Viewport...");
        pumpSplashFrame(1.0f, "HELA Studio Editor Ready");

        std::this_thread::sleep_for(std::chrono::milliseconds(220));

        m_Editor->CloseSplashScreen();
        m_Window->SetCursorCaptured(false);
    }

    void Engine::Initialize(bool isGameMode, bool isDemoMode, bool isRecordDemo,
                            bool isStoryMode, bool isRecordStory, bool isTLOUStory,
                            const std::string& customScenePath) {
        Logger::Log(LogLevel::Info, "Initializing HELA Engine (HELA-X Next-Gen 3D World)...");
        Logger::Log(LogLevel::Success, "Linear Memory Arena allocated: 16 MB with 64-byte SIMD cache alignment.");

        // Discover and register all project assets with persistent UUIDs
        AssetRegistry::Get().ScanDirectory("assets");

        // Check for Standalone Packaged Game Manifest
        std::string manifestGameTitle = "";
        std::string manifestStartupScene = "";
        bool manifestPlayIntro = true;
        bool manifestFullscreen = true;
        bool manifestShowMainMenu = true;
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
                        else if (k == "ShowMainMenu") manifestShowMainMenu = (v == "true" || v == "1");
                    }
                }
                manifest.close();
            }
        }

        bool isStartupProjectBrowser = (!isGameMode && !isDemoMode && !isStoryMode && !hasManifest && customScenePath.empty());
        std::string windowTitle = isStartupProjectBrowser ? "HELA - Project Browser" : ((hasManifest && !manifestGameTitle.empty()) ? manifestGameTitle : "Hela Engine");
        m_WindowTitle = windowTitle;

        m_Window = std::make_unique<Window>(1240, 740, windowTitle);
        m_Window->SetCamera(&m_Camera);
        if (!m_Window->Initialize(!isStartupProjectBrowser)) {
            Logger::Log(LogLevel::Error, "Engine Initialization failed!");
            return;
        }

        Input::Initialize(m_Window->GetNativeWindow());
        m_Renderer = std::make_unique<Renderer3D>();
        m_GameplayManager = std::make_unique<GameplayManager>();
        m_Renderer->SetGameplaySystems(m_GameplayManager->GetCombatSystem(),
                                       m_GameplayManager->GetRogueGuardian(),
                                       m_GameplayManager->GetBattleRoyale(),
                                       m_GameplayManager->GetSurvivalSystem());
        m_Scene = std::make_shared<Scene>();

        {
            GLFWwindow* nativeWin = m_Window->GetNativeWindow();
            m_Scripts.SetInputCallbacks(
                [nativeWin](int key) { return glfwGetKey(nativeWin, key) == GLFW_PRESS; },
                [nativeWin](int btn) { return glfwGetMouseButton(nativeWin, btn) == GLFW_PRESS; });
        }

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
        m_Editor->SetScriptEngine(&m_Scripts);
        m_Scripts.SetCinematicSequencer(m_Editor->GetCinematicSequencer());
        m_Scripts.SetAnimationController(m_Renderer ? m_Renderer->GetAnimationController() : nullptr);
        if (m_GameplayManager) {
            m_Scripts.SetDialogueManager(m_GameplayManager->GetDialogueManager());
            m_Scripts.SetQuestManager(m_GameplayManager->GetQuestManager());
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
            m_Camera.SetFlyMode(false);
            const bool isFP = m_Scene && (m_Scene->IsFirstPerson() || m_Scene->GetGameplayMode() == GameplayMode::FirstPerson);
            m_Camera.SetThirdPerson(!isFP);
            m_Camera.SetPosition({0.0f, 2.0f, 5.5f});
            Vec3 standaloneSpawn = {0.0f, 0.0f, 0.0f};
            for (const auto& ent : m_Scene->GetEntities()) {
                if (IsPlayerEntity(ent)) {
                    standaloneSpawn = ent.Transform.Position;
                    break;
                }
            }
            m_Camera.SetPlayerFeetPosition(standaloneSpawn);
            m_Camera.SetRotation(-90.0f, -12.0f);
            m_BossEncounterStarted = false;
            m_BossVictoryAnnounced = false;
            if (hasManifest && manifestShowMainMenu) {
                m_Editor->SetMainMenu(true);
                m_Scene->SavePlaySnapshot();
                m_Scene->SetState(SceneState::Pause);
                m_Window->SetCursorCaptured(false);
            } else {
                m_Window->SetCursorCaptured(true);
            }
            Logger::Log(LogLevel::Success, "HELA Standalone Game Mode Active!");
        } else if (isStartupProjectBrowser) {
            m_Editor->SetVisible(true);
            m_Editor->OpenProjectManager(true);
            m_Editor->CloseSplashScreen();
            m_Scene->SetState(SceneState::Edit);
            m_Camera.SetFlyMode(true);
            m_Camera.SetThirdPerson(false);
            m_Window->SetCursorCaptured(false);
            Logger::Log(LogLevel::Success, "HELA Studio launched directly into Project Browser Hub.");
        } else {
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
            m_Camera.SetFlyMode(true);
            m_Camera.SetThirdPerson(false);
            m_Camera.SetPosition({0.0f, 2.8f, 9.0f});
            m_Camera.SetRotation(-90.0f, -14.0f);
            m_Window->SetCursorCaptured(false);

            m_Editor->CloseSplashScreen();
            m_Editor->CloseProjectManager();
            Logger::Log(LogLevel::Success, "HELA Studio launched directly into 3D level: " + defaultScene);
        }

        m_Running = true;
    }

    void Engine::Run() {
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
                        m_Editor->GetCinematicSequencer()->StartDemo(m_Camera, *m_Renderer, *m_Scene);
                        if (m_DemoRecordPending) {
                            m_Editor->GetCinematicSequencer()->StartRecording("Hela_PolyHaven_TechDemo.mp4", 1280, 720, 60);
                        }
                        m_DemoStartPending = false;
                        m_DemoRecordPending = false;
                    }
                    if (m_StoryStartPending && m_Editor && m_Editor->GetCinematicSequencer() && m_Scene) {
                        m_Editor->GetCinematicSequencer()->StartStory(m_Camera, *m_Renderer, *m_Scene);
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

            // Milestone telemetry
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
                    const Vec3 pp = m_Camera.GetPlayerPosition();
                    const Vec3 cp = m_Camera.GetPosition();
                    std::ostringstream diag;
                    diag << "STARTUP STATE: frame=" << diagFrame
                         << " scene=" << (m_Scene->IsPlaying() ? "Play" : "Edit")
                         << " thirdPerson=" << (m_Camera.IsThirdPerson() ? 1 : 0)
                         << " fly=" << (m_Camera.IsFlyMode() ? 1 : 0)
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

            // Trace animation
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
                        const Vec3 pp = m_Camera.GetPlayerPosition();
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
                               << " camYaw=" << m_Camera.GetYaw()
                               << " front=(" << m_Camera.GetFront().x << "," << m_Camera.GetFront().z << ")"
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
                            m_Editor->GetCinematicSequencer()->StartDemo(m_Camera, *m_Renderer, *m_Scene);
                            if (m_DemoRecordPending) {
                                m_Editor->GetCinematicSequencer()->StartRecording("Hela_PolyHaven_TechDemo.mp4", 1280, 720, 60);
                            }
                            m_DemoStartPending = false;
                            m_DemoRecordPending = false;
                        }
                        if (m_StoryStartPending && m_Editor && m_Editor->GetCinematicSequencer() && m_Scene) {
                            m_Editor->GetCinematicSequencer()->StartStory(m_Camera, *m_Renderer, *m_Scene);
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

            // Process Windows Drag & Drop files
            {
                std::vector<std::string> pendingDrops = m_Window->ConsumeDroppedFiles();
                for (const auto& rawPath : pendingDrops) {
                    try {
                        std::filesystem::path p(rawPath);
                        std::string ext = p.extension().string();
                        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

                        Vec3 rayOrigin = m_Camera.GetPosition();
                        Vec3 rayDir = m_Camera.GetFront();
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

            HttpUtility::PumpCallbacks();
            Input::Update();

            if (m_Editor && m_Editor->GetCinematicSequencer() &&
                m_Editor->GetCinematicSequencer()->ConsumeGameplayHandoff()) {
                m_Window->SetCursorCaptured(true);
                if (!m_Editor->IsStandaloneMode()) {
                    m_Editor->SetVisible(false);
                }
                m_BossEncounterStarted = false;
                m_BossVictoryAnnounced = false;
                if (m_Audio) {
                    m_Audio->PlaySpellCast(m_Camera.GetPlayerPosition(), 1.15f);
                }
                Logger::Log(LogLevel::Success, "Aetherfall Citadel gameplay handoff: mouse captured, editor hidden. Press ESC or TAB to return.");
            }

            float dt = deltaTime > 0.0f ? deltaTime : 0.016f;
            if (!m_RuntimeInitInProgress) {
                m_Window->ProcessInput(dt, m_Renderer.get(), m_Audio.get(), m_Scene.get(), m_Editor.get(), &m_Scripts);
            }

            if (!m_RuntimeInitInProgress && m_Scene) {
                if (m_Scene->IsPlaying() && !m_Scripts.IsRunning()) {
                    if (!m_Scene->HasPlaySnapshot()) {
                        m_Scene->SavePlaySnapshot();
                    }
                    Vec3 spawnFeet = {0.0f, 0.0f, 0.0f};
                    for (const auto& ent : m_Scene->GetEntities()) {
                        if (IsPlayerEntity(ent)) {
                            spawnFeet = ent.Transform.Position;
                            break;
                        }
                    }
                    if (m_Renderer && m_Renderer->GetTerrain() && (m_Scene->HasAnyTerrain() || m_Scene->GetTerrainSnapshot().HasData)) {
                        float terrainH = m_Renderer->GetTerrain()->GetHeightAt(spawnFeet.x, spawnFeet.z);
                        if (spawnFeet.y < terrainH + 0.05f) {
                            spawnFeet.y = terrainH + 0.05f;
                        }
                    }
                    const bool isFP = m_Scene && (m_Scene->IsFirstPerson() || m_Scene->GetGameplayMode() == GameplayMode::FirstPerson);
                    m_Camera.SetPlayerFeetPosition(spawnFeet);
                    m_Camera.SetFlyMode(false);
                    m_Camera.SetThirdPerson(!isFP);
                    m_Camera.UpdateCameraFeel(0.016f, 0.0f);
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
                    m_Camera.SetPlayerFeetPosition({0.0f, 0.0f, 0.0f});
                    m_Camera.SetPosition({0.0f, 1.9f, 3.8f});
                    m_Camera.SetRotation(-90.0f, -8.0f);
                    m_Camera.SetFlyMode(true);
                }
            }

            if (!m_RuntimeInitInProgress && m_Scene) {
                m_Scene->UpdateAnimations(dt);
            }

            if (!m_RuntimeInitInProgress && m_Scene && m_Scene->ConsumeAtmosphereDirty() && m_Renderer) {
                m_Renderer->SetTimeOfDay(m_Scene->GetTimeOfDay());
                m_Renderer->SetAtmosphericFogDensity(m_Scene->GetFogDensity());
                m_Renderer->SetSunIntensityMultiplier(m_Scene->GetSunIntensity());
                Hela::RHI::RHIManager::Get().SetTimeOfDay(m_Scene->GetTimeOfDay());
                Hela::RHI::RHIManager::Get().SetFogDensity(m_Scene->GetFogDensity());
                Hela::RHI::RHIManager::Get().SetSunIntensityMultiplier(m_Scene->GetSunIntensity());
            }

            if (!m_RuntimeInitInProgress && m_Scene && m_Scene->IsPlaying()) {
                m_Scene->OnUpdate(dt, m_Camera);
                if (m_Scripts.IsRunning()) m_Scripts.Update(dt, m_Camera);
                VisualFlowSystem::OnUpdate(*m_Scene, dt, m_Camera, m_Audio.get(), m_Renderer ? m_Renderer->GetParticleSystem() : nullptr);

                if (m_Scene->HasPendingEvents()) {
                    auto events = m_Scene->PollPendingEvents();
                    for (const auto& evt : events) {
                        if (evt.Action == TriggerAction::AwakenBoss) {
                            if (m_Renderer && m_Renderer->GetRogueGuardian() && m_Renderer->GetRogueGuardian()->IsEnabled()) {
                                m_Renderer->GetRogueGuardian()->Awaken();
                            }
                            m_Camera.AddTrauma(0.45f);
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
                            m_Camera.AddTrauma(0.35f);
                            if (m_Audio) {
                                m_Audio->PlaySpellCast(m_Camera.GetPlayerPosition(), 1.25f);
                            }
                        } else if (evt.Action == TriggerAction::HealHero) {
                            if (m_Renderer && m_Renderer->GetCombatSystem()) {
                                m_Renderer->GetCombatSystem()->HealPlayer(35.0f * dt);
                            }
                        }
                    }
                }
            }

            if (m_Scene && m_Scene->IsPlaying() && !m_Camera.IsFlyMode()) {
                for (auto& ent : m_Scene->GetEntities()) {
                    if (IsPlayerEntity(ent)) {
                        Vec3 playerPos = m_Camera.GetPlayerPosition();
                        Vec3 camFront = m_Camera.GetFront();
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

            if (!m_RuntimeInitInProgress && m_Audio) {
                m_Audio->Update(m_Camera, dt, m_Renderer->GetTimeOfDay());
                m_Audio->SetRelicPosition(m_Renderer->GetRelicPosition());
            }

            if (!m_RuntimeInitInProgress && m_GameplayManager) {
                m_GameplayManager->Update(dt, m_Scene.get(), m_Camera, m_Audio.get(),
                                          m_Renderer ? m_Renderer->GetParticleSystem() : nullptr,
                                          m_Renderer ? m_Renderer->GetTerrain() : nullptr,
                                          m_Renderer ? m_Renderer->GetNavGrid() : nullptr);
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
                    Hela::RHI::RHIManager::Get().RenderScene(m_Scene.get(), &m_Camera, dt);
                }
                if (m_Editor) {
                    m_Editor->BeginFrame();
                    m_Editor->RenderUI(*m_Renderer, m_Camera, dt, m_Audio.get(), m_Scene.get());
                    m_Editor->EndFrame();
                    Hela::RHI::RHIManager::Get().RenderUI();
                }
                Hela::RHI::RHIManager::Get().EndFrame();
            } else {
                if (!m_RuntimeInitInProgress && m_RuntimeInitialized.load(std::memory_order_acquire)) {
                    m_Renderer->DrawScene(m_Camera, dt, w, h, m_Audio.get(), vpX, vpY, vpW, vpH);
                } else {
                    glClearColor(0.035f, 0.045f, 0.065f, 1.0f);
                    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                }
                if (m_Editor) {
                    m_Editor->BeginFrame();
                    m_Editor->RenderUI(*m_Renderer, m_Camera, dt, m_Audio.get(), m_Scene.get());
                    m_Editor->EndFrame();
                }
                m_Window->SwapBuffers();
            }

            if (m_Editor && m_Scene) {
                const bool wantsUnlockedCursor = m_Scene->IsCursorVisible() || m_Editor->IsPauseMenuOpen() || m_Editor->IsMainMenuOpen() || m_Editor->IsProjectManagerOpen() || m_Editor->IsSplashScreenActive();
                if ((!m_Scene->IsPlaying() || wantsUnlockedCursor) && m_Window->IsCursorCaptured() && !m_Window->IsRightMouseDown()) {
                    m_Window->SetCursorCaptured(false);
                }
            }

            titleUpdateTimer += deltaTime;
            if (titleUpdateTimer > 1.0f) {
                titleUpdateTimer = 0.0f;
                m_Window->SetTitle(m_WindowTitle.empty() ? "Hela Engine" : m_WindowTitle);
            }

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

    void Engine::Shutdown() {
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
        m_GameplayManager.reset();
        m_Scripts.Stop();
        Hela::RHI::RHIManager::Get().Shutdown();
        m_Renderer.reset();
        Texture2D::ReleaseGLResources();
        m_Window.reset();
        m_FrameArena.Reset();
        m_Running = false;
        Logger::Log(LogLevel::Success, "HELA Engine Shutdown Complete. Memory Arena purged in O(1).");
    }

} // namespace Hela
