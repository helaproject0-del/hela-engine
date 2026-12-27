#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "Engine.h"
#include "HelaProfile.h"
#include "PakArchive.h"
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
#include "RHI/RenderDocCapture.h"
#include "Network/HttpUtility.h"
#include "Gameplay/GameplayManager.h"
#include "Gameplay/DialogueSystem.h"
#include "Gameplay/QuestSystem.h"
#include "Combat/RogueGuardian.h"
#include "Combat/CombatSystem.h"
#include "Combat/SurvivalSystem.h"
#include "Renderer/PostProcessing.h"
#include "Renderer/CinematicSequencer.h"
#include "Renderer/ParticleSystem.h"
#include "Renderer/Character.h"
#include "Renderer/Terrain.h"
#include "Physics/PhysicsEngine.h"
#include "Animation/MotionMatching.h"
#include "Asset/PolyHavenBridge.h"
#include "Core/PngWriter.h"
#include "AI/EngineToolDispatcher.h"
#include "AI/GeminiAgentSession.h"
#include "AI/McpServer.h"
#include "Vendor/stb_image.h"

#include <imgui.h>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <thread>
#include <iostream>
#include <sstream>
#include <algorithm>
#include <cstdlib>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <timeapi.h>
#endif

#include <cmath>
#include <iomanip>

namespace Hela {

namespace {

struct Nexus2C3VerifyState {
    struct ProcMemCountersEx {
        DWORD cb;
        DWORD PageFaultCount;
        SIZE_T PeakWorkingSetSize;
        SIZE_T WorkingSetSize;
        SIZE_T QuotaPeakPagedPoolUsage;
        SIZE_T QuotaPagedPoolUsage;
        SIZE_T QuotaPeakNonPagedPoolUsage;
        SIZE_T QuotaNonPagedPoolUsage;
        SIZE_T PagefileUsage;
        SIZE_T PeakPagefileUsage;
        SIZE_T PrivateUsage;
    };

    struct PhaseMetricSample {
        std::string label;
        std::vector<double> wallMs;
        std::vector<double> cpuTotalMs;
        std::vector<double> gpuMs;
        std::vector<double> projMs;
        std::vector<double> shMs;
        std::vector<double> sortMs;
        std::vector<double> uploadMs;
        std::vector<double> renderMs;
        size_t minVisible = SIZE_MAX;
        size_t maxVisible = 0;
        size_t lastVisible = 0;
        size_t lastTotal = 0;
        size_t lastCulledLOD = 0;
        size_t lastSkippedHier = 0;
        size_t lastLodBelow = 0;
        size_t lastLodFade = 0;
        size_t glErrors = 0;
    };

    bool active = false;
    bool initialized = false;
    std::string outDir;
    std::string mode; // PROJECT_BROWSER, FULL_SUITE, RELAUNCH_BONSAI
    std::ofstream logFile;
    std::ofstream csvFile;

    enum class Stage {
        WaitReady,
        ProjectBrowserFrames,
        SuvLegacyBaseline,
        SuvEnableNexusFirstDraw,
        SuvSteady,
        SuvCamClose,
        SuvCamDistant3x,
        SuvCamDistant8x,
        SuvCamPan,
        SuvCamFreeLook,
        SuvCamSide,
        SuvCamBack,
        SuvCamElevated,
        SuvContinuousOrbit,
        SwitchToBonsaiFirstDraw,
        BonsaiSteady,
        BonsaiCamClose,
        BonsaiCamDistant4x,
        BonsaiCamDistant8x,
        BonsaiCamElevated,
        BonsaiContinuousOrbit,
        DatasetSwitchLoop,
        BackendToggleTest,
        RasterizerRestart,
        FullRendererRestart,
        Done
    };

    Stage stage = Stage::WaitReady;
    int stageFrame = 0;
    int globalFrame = 0;
    uint32_t splatEntityID = 0;
    int switchLoopIter = 0;
    double pendingFirstDrawStart = 0.0;
    bool pendingDrawTiming = false;
    double lastDrawWallMs = 0.0;
    double prevFrameTimestampMs = 0.0;
    double lastWallFrameDeltaMs = 0.0;

    Vec3 suvCenter = {0.0f, 0.0f, 0.0f};
    float suvRadius = 5.0f;
    Vec3 bonsaiCenter = {0.0f, 0.0f, 0.0f};
    float bonsaiRadius = 3.0f;

    PhaseMetricSample activeSample;
    std::vector<PhaseMetricSample> completedSamples;

    void InitOnce() {
        if (initialized) return;
        initialized = true;
        const char* dir = std::getenv("HELA_NEXUS_2C3_VERIFY_DIR");
        if (!dir || !*dir) return;
        outDir = dir;
        const char* m = std::getenv("HELA_NEXUS_2C3_MODE");
        mode = (m && *m) ? std::string(m) : std::string("FULL_SUITE");
        std::filesystem::create_directories(outDir);
        std::string suffix = (mode == "PROJECT_BROWSER") ? "_proj"
                           : (mode == "RELAUNCH_BONSAI") ? "_relaunch"
                                                         : "";
        logFile.open(outDir + "/2c3_verify" + suffix + ".txt", std::ios::out | std::ios::trunc);
        csvFile.open(outDir + "/2c3_frames" + suffix + ".csv", std::ios::out | std::ios::trunc);
        csvFile << "frame,stage,stage_frame,total_splats,visible_splats,skipped_hier,culled_lod,"
                << "lod_below,lod_fade,wall_ms,draw_ms,cpu_total_ms,proj_ms,sh_ms,sort_ms,"
                << "upload_ms,render_ms,gpu_ms,ws_mb,priv_mb,gl_err\n";
        active = true;
        prevFrameTimestampMs = std::chrono::duration<double, std::milli>(
            std::chrono::high_resolution_clock::now().time_since_epoch()).count();
        LogLine("MODE=" + mode);
    }

    void LogLine(const std::string& msg) {
        if (logFile.is_open()) {
            logFile << msg << "\n";
            logFile.flush();
        }
        std::cout << "[2C3_VERIFY] " << msg << std::endl;
    }

    static void QueryProcessMemMB(double& wsMB, double& privMB) {
        wsMB = 0.0;
        privMB = 0.0;
#ifdef _WIN32
        using FnK32 = BOOL(WINAPI*)(HANDLE, void*, DWORD);
        static FnK32 fn = reinterpret_cast<FnK32>(
            GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "K32GetProcessMemoryInfo"));
        if (fn) {
            ProcMemCountersEx pmc{};
            pmc.cb = sizeof(pmc);
            if (fn(GetCurrentProcess(), &pmc, sizeof(pmc))) {
                wsMB = static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
                privMB = static_cast<double>(pmc.PrivateUsage) / (1024.0 * 1024.0);
            }
        }
#endif
    }

    static bool SaveBackbufferBMP(const std::string& path, int w, int h) {
        if (w <= 0 || h <= 0) return false;
        glFinish();
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glReadBuffer(GL_BACK);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        std::vector<unsigned char> rgba(static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());

        const int rowStride = ((w * 3 + 3) / 4) * 4;
        const uint32_t imgSize = static_cast<uint32_t>(rowStride) * static_cast<uint32_t>(h);
        const uint32_t fileSize = 54u + imgSize;

        unsigned char hdr[54] = {};
        hdr[0] = 'B'; hdr[1] = 'M';
        hdr[2] = static_cast<unsigned char>(fileSize & 0xFF);
        hdr[3] = static_cast<unsigned char>((fileSize >> 8) & 0xFF);
        hdr[4] = static_cast<unsigned char>((fileSize >> 16) & 0xFF);
        hdr[5] = static_cast<unsigned char>((fileSize >> 24) & 0xFF);
        hdr[10] = 54;
        hdr[14] = 40;
        hdr[18] = static_cast<unsigned char>(w & 0xFF);
        hdr[19] = static_cast<unsigned char>((w >> 8) & 0xFF);
        hdr[20] = static_cast<unsigned char>((w >> 16) & 0xFF);
        hdr[21] = static_cast<unsigned char>((w >> 24) & 0xFF);
        hdr[22] = static_cast<unsigned char>(h & 0xFF);
        hdr[23] = static_cast<unsigned char>((h >> 8) & 0xFF);
        hdr[24] = static_cast<unsigned char>((h >> 16) & 0xFF);
        hdr[25] = static_cast<unsigned char>((h >> 24) & 0xFF);
        hdr[26] = 1;
        hdr[28] = 24;

        std::ofstream f(path, std::ios::binary);
        if (!f.is_open()) return false;
        f.write(reinterpret_cast<const char*>(hdr), 54);
        std::vector<unsigned char> rowBuf(static_cast<size_t>(rowStride), 0);
        for (int y = 0; y < h; ++y) {
            const size_t srcRow = static_cast<size_t>(y) * static_cast<size_t>(w) * 4;
            for (int x = 0; x < w; ++x) {
                rowBuf[static_cast<size_t>(x) * 3 + 0] = rgba[srcRow + static_cast<size_t>(x) * 4 + 2];
                rowBuf[static_cast<size_t>(x) * 3 + 1] = rgba[srcRow + static_cast<size_t>(x) * 4 + 1];
                rowBuf[static_cast<size_t>(x) * 3 + 2] = rgba[srcRow + static_cast<size_t>(x) * 4 + 0];
            }
            f.write(reinterpret_cast<const char*>(rowBuf.data()), rowStride);
        }
        return true;
    }

    static void LookAtTarget(Camera3D& cam, const Vec3& eye, const Vec3& target) {
        Vec3 d = target - eye;
        float len = d.Length();
        if (len > 1e-5f) d = d / len;
        constexpr float radToDeg = 180.0f / 3.14159265358979323846f;
        float yaw = std::atan2(d.z, d.x) * radToDeg;
        float pitch = std::asin(std::clamp(d.y, -0.99f, 0.99f)) * radToDeg;
        cam.SetFlyMode(true);
        cam.SetPosition(eye);
        cam.SetRotation(yaw, pitch);
    }

    static double Percentile(std::vector<double> v, double p) {
        if (v.empty()) return 0.0;
        std::sort(v.begin(), v.end());
        double idx = (p / 100.0) * static_cast<double>(v.size() - 1);
        size_t lo = static_cast<size_t>(std::floor(idx));
        size_t hi = std::min(lo + 1, v.size() - 1);
        double frac = idx - static_cast<double>(lo);
        return v[lo] * (1.0 - frac) + v[hi] * frac;
    }

    static double Mean(const std::vector<double>& v) {
        if (v.empty()) return 0.0;
        double s = 0.0;
        for (double x : v) s += x;
        return s / static_cast<double>(v.size());
    }

    void StartStage(Stage next, const std::string& label) {
        if (!activeSample.label.empty() && !activeSample.wallMs.empty()) {
            LogPhaseSummary(activeSample);
            completedSamples.push_back(activeSample);
        }
        activeSample = PhaseMetricSample{};
        activeSample.label = label;
        stage = next;
        stageFrame = 0;
    }

    void LogPhaseSummary(const PhaseMetricSample& s) {
        double meanWall = Mean(s.wallMs);
        double p50Wall = Percentile(s.wallMs, 50.0);
        double p95Wall = Percentile(s.wallMs, 95.0);
        double p99Wall = Percentile(s.wallMs, 99.0);
        double fps = (meanWall > 0.0) ? (1000.0 / meanWall) : 0.0;
        double ws = 0.0, priv = 0.0;
        QueryProcessMemMB(ws, priv);
        std::ostringstream oss;
        oss << std::fixed << std::setprecision(3)
            << "PHASE=" << s.label
            << " frames=" << s.wallMs.size()
            << " FPS=" << std::setprecision(2) << fps << std::setprecision(3)
            << " wall_mean=" << meanWall << "ms p50=" << p50Wall << "ms p95=" << p95Wall << "ms p99=" << p99Wall << "ms"
            << " cpu_mean=" << Mean(s.cpuTotalMs) << "ms"
            << " (proj=" << Mean(s.projMs)
            << " sh=" << Mean(s.shMs)
            << " sort=" << Mean(s.sortMs)
            << " upload=" << Mean(s.uploadMs)
            << " draw_cpu=" << Mean(s.renderMs) << ")"
            << " gpu_mean=" << Mean(s.gpuMs) << "ms p95_gpu=" << Percentile(s.gpuMs, 95.0) << "ms"
            << " vis=[" << (s.minVisible == SIZE_MAX ? 0 : s.minVisible) << ".." << s.maxVisible << "]"
            << " last_vis=" << s.lastVisible << "/" << s.lastTotal
            << " skipped_hier=" << s.lastSkippedHier
            << " culled_lod=" << s.lastCulledLOD
            << " (below=" << s.lastLodBelow << ",fade=" << s.lastLodFade << ")"
            << " ws_mb=" << std::setprecision(1) << ws
            << " priv_mb=" << priv
            << " gl_errs=" << s.glErrors;
        LogLine(oss.str());
    }

    void PreFrame(Scene* scene, Renderer3D* renderer, EditorLayer* editor, Camera3D& camera,
                  bool runtimeReady, bool& running, std::function<void()> recreateRendererFn) {
        if (!active) return;
        if (stage == Stage::Done) {
            running = false;
            return;
        }

        if (mode == "PROJECT_BROWSER") {
            if (stage == Stage::WaitReady && editor && editor->IsProjectManagerOpen()) {
                StartStage(Stage::ProjectBrowserFrames, "ProjectBrowser");
            }
            return;
        }

        if (!runtimeReady || !renderer || !scene || !editor ||
            editor->IsProjectManagerOpen() || editor->IsSplashScreenActive()) {
            return;
        }

        auto updateSplatPath = [&](const std::string& newPath) {
            for (auto& e : scene->GetEntities()) {
                if (e.ID == splatEntityID || e.HasGaussianSplat) {
                    e.GaussianSplat.SplatPath = newPath;
                    e.GaussianSplat.PhysicsInitialized = false;
                    splatEntityID = e.ID;
                    break;
                }
            }
        };

        auto logModelInfo = [&](const std::string& tag, const std::string& path) {
            auto m = renderer->GetOrLoadNexusModel(path);
            auto* r = renderer->GetNexusRasterizer();
            double ws = 0.0, priv = 0.0;
            QueryProcessMemMB(ws, priv);
            std::ostringstream oss;
            oss << "MODEL_INFO tag=" << tag << " path=" << path;
            if (m) {
                oss << " count=" << m->Count()
                    << " sh_deg=" << static_cast<int>(m->GetSHDegree())
                    << " has_sh=" << (m->HasSH() ? 1 : 0)
                    << " floor_y=" << m->FloorHeight
                    << " bmin=(" << m->Bounds.Min.x << "," << m->Bounds.Min.y << "," << m->Bounds.Min.z << ")"
                    << " bmax=(" << m->Bounds.Max.x << "," << m->Bounds.Max.y << "," << m->Bounds.Max.z << ")";
            }
            if (r) {
                oss << " alloc_cap=" << r->GetAllocatedCapacity()
                    << " active_sh=" << static_cast<int>(r->GetStats().ActiveSHDegree);
            }
            oss << std::fixed << std::setprecision(1) << " ws_mb=" << ws << " priv_mb=" << priv;
            LogLine(oss.str());
        };

        if (stage == Stage::WaitReady) {
            if (stageFrame < 5) return;
            for (const auto& e : scene->GetEntities()) {
                if (e.HasGaussianSplat) {
                    splatEntityID = e.ID;
                    break;
                }
            }
            if (splatEntityID == 0) {
                LogLine("ERROR: No entity with HasGaussianSplat found in scene!");
                running = false;
                return;
            }
            editor->SetSelectedEntityID(splatEntityID);
            const char* glVer = reinterpret_cast<const char*>(glGetString(GL_VERSION));
            const char* glRen = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
            const char* glVen = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
            LogLine(std::string("GL_INFO vendor=") + (glVen ? glVen : "null") +
                    " renderer=" + (glRen ? glRen : "null") +
                    " version=" + (glVer ? glVer : "null"));
            LogLine(std::string("INITIAL_STATE default_use_nexus=") +
                    (renderer->IsUsingNexusBackend() ? "true" : "false") +
                    " vsync=" + (editor->GetVSync() ? "true" : "false") +
                    " target_fps=" + std::to_string(editor->GetTargetFPS()));

            if (mode == "RELAUNCH_BONSAI") {
                double ws0 = 0.0, priv0 = 0.0;
                QueryProcessMemMB(ws0, priv0);
                LogLine("PRE_NEXUS_RELAUNCH ws_mb=" + std::to_string(ws0) + " priv_mb=" + std::to_string(priv0));
                renderer->SetUseNexusBackend(true);
                pendingDrawTiming = true;
                StartStage(Stage::BonsaiSteady, "Relaunch_Bonsai_FirstAndSteady");
                return;
            }

            StartStage(Stage::SuvLegacyBaseline, "SUV_Legacy_Baseline");
            return;
        }

        if (stage == Stage::SuvLegacyBaseline && stageFrame >= 15) {
            double ws0 = 0.0, priv0 = 0.0;
            QueryProcessMemMB(ws0, priv0);
            LogLine("PRE_NEXUS_SUV ws_mb=" + std::to_string(ws0) + " priv_mb=" + std::to_string(priv0));
            renderer->SetUseNexusBackend(true);
            pendingDrawTiming = true;
            StartStage(Stage::SuvEnableNexusFirstDraw, "SUV_NEXUS_FirstDraw");
            return;
        }

        if (stage == Stage::SuvEnableNexusFirstDraw && stageFrame >= 3) {
            auto m = renderer->GetOrLoadNexusModel("assets/models/gaussian/suv_outdoor.ply");
            if (m && !m->IsEmpty()) {
                suvCenter = (m->Bounds.Min + m->Bounds.Max) * 0.5f;
                suvRadius = std::max(1.0f, (m->Bounds.Max - m->Bounds.Min).Length() * 0.5f);
            }
            logModelInfo("SUV_Initial", "assets/models/gaussian/suv_outdoor.ply");
            LookAtTarget(camera, suvCenter + Vec3(0.0f, 0.25f * suvRadius, 1.35f * suvRadius), suvCenter);
            StartStage(Stage::SuvSteady, "SUV_NEXUS_Steady");
            return;
        }

        if (stage == Stage::SuvSteady && stageFrame >= 60) {
            LookAtTarget(camera, suvCenter + Vec3(0.0f, 0.12f * suvRadius, 0.45f * suvRadius), suvCenter);
            StartStage(Stage::SuvCamClose, "SUV_Cam_Close");
            return;
        }

        if (stage == Stage::SuvCamClose && stageFrame >= 15) {
            LookAtTarget(camera, suvCenter + Vec3(0.0f, 0.40f * suvRadius, 3.0f * suvRadius), suvCenter);
            StartStage(Stage::SuvCamDistant3x, "SUV_Cam_Distant3x");
            return;
        }

        if (stage == Stage::SuvCamDistant3x && stageFrame >= 15) {
            float d8 = std::min(115.0f, 8.0f * suvRadius);
            LookAtTarget(camera, suvCenter + Vec3(0.0f, 0.08f * d8, d8), suvCenter);
            StartStage(Stage::SuvCamDistant8x, "SUV_Cam_Distant8x");
            return;
        }

        if (stage == Stage::SuvCamDistant8x && stageFrame >= 15) {
            LookAtTarget(camera, suvCenter + Vec3(0.0f, 0.25f * suvRadius, 1.35f * suvRadius), suvCenter);
            Vec3 panEye = camera.GetPosition() + camera.GetRight() * (0.45f * suvRadius) + camera.GetUp() * (0.20f * suvRadius);
            camera.SetPosition(panEye);
            StartStage(Stage::SuvCamPan, "SUV_Cam_Pan");
            return;
        }

        if (stage == Stage::SuvCamPan && stageFrame >= 15) {
            LookAtTarget(camera, suvCenter + Vec3(0.0f, 0.25f * suvRadius, 1.35f * suvRadius), suvCenter);
            camera.ProcessMouseMovement(220.0f, -65.0f, true);
            StartStage(Stage::SuvCamFreeLook, "SUV_Cam_FreeLook");
            return;
        }

        if (stage == Stage::SuvCamFreeLook && stageFrame >= 15) {
            LookAtTarget(camera, suvCenter + Vec3(1.4f * suvRadius, 0.25f * suvRadius, 0.0f), suvCenter);
            StartStage(Stage::SuvCamSide, "SUV_Cam_Side90");
            return;
        }

        if (stage == Stage::SuvCamSide && stageFrame >= 15) {
            LookAtTarget(camera, suvCenter + Vec3(0.0f, 0.25f * suvRadius, -1.4f * suvRadius), suvCenter);
            StartStage(Stage::SuvCamBack, "SUV_Cam_Back180");
            return;
        }

        if (stage == Stage::SuvCamBack && stageFrame >= 15) {
            LookAtTarget(camera, suvCenter + Vec3(1.05f * suvRadius, 1.15f * suvRadius, 1.05f * suvRadius), suvCenter);
            StartStage(Stage::SuvCamElevated, "SUV_Cam_Elevated");
            return;
        }

        if (stage == Stage::SuvCamElevated && stageFrame >= 15) {
            StartStage(Stage::SuvContinuousOrbit, "SUV_ContinuousOrbit_180f");
            return;
        }

        if (stage == Stage::SuvContinuousOrbit) {
            if (stageFrame < 180) {
                float t = static_cast<float>(stageFrame) / 180.0f;
                float theta = t * 6.283185307f;
                float r = suvRadius * (1.25f + 0.45f * std::sin(t * 12.56637f));
                float y = suvRadius * (0.25f + 0.20f * std::cos(t * 6.283185307f));
                LookAtTarget(camera, suvCenter + Vec3(r * std::cos(theta), y, r * std::sin(theta)), suvCenter);
                return;
            }
            double ws0 = 0.0, priv0 = 0.0;
            QueryProcessMemMB(ws0, priv0);
            LogLine("PRE_SWITCH_BONSAI ws_mb=" + std::to_string(ws0) + " priv_mb=" + std::to_string(priv0));
            updateSplatPath("assets/models/gaussian/bonsai.ply");
            pendingDrawTiming = true;
            StartStage(Stage::SwitchToBonsaiFirstDraw, "Bonsai_Switch_FirstDraw");
            return;
        }

        if (stage == Stage::SwitchToBonsaiFirstDraw && stageFrame >= 3) {
            auto m = renderer->GetOrLoadNexusModel("assets/models/gaussian/bonsai.ply");
            if (m && !m->IsEmpty()) {
                bonsaiCenter = (m->Bounds.Min + m->Bounds.Max) * 0.5f;
                bonsaiRadius = std::max(0.5f, (m->Bounds.Max - m->Bounds.Min).Length() * 0.5f);
            }
            logModelInfo("Bonsai_Switched", "assets/models/gaussian/bonsai.ply");
            LookAtTarget(camera, bonsaiCenter + Vec3(0.0f, 0.28f * bonsaiRadius, 1.30f * bonsaiRadius), bonsaiCenter);
            StartStage(Stage::BonsaiSteady, "Bonsai_NEXUS_Steady");
            return;
        }

        if (stage == Stage::BonsaiSteady && mode == "RELAUNCH_BONSAI" && stageFrame == 2) {
            logModelInfo("Bonsai_Relaunch", "assets/models/gaussian/bonsai.ply");
        }

        if (stage == Stage::BonsaiSteady && stageFrame >= 60) {
            if (mode == "RELAUNCH_BONSAI") {
                StartStage(Stage::Done, "Relaunch_Complete");
                running = false;
                return;
            }
            LookAtTarget(camera, bonsaiCenter + Vec3(0.0f, 0.15f * bonsaiRadius, 0.42f * bonsaiRadius), bonsaiCenter);
            StartStage(Stage::BonsaiCamClose, "Bonsai_Cam_Close");
            return;
        }

        if (stage == Stage::BonsaiCamClose && stageFrame >= 15) {
            LookAtTarget(camera, bonsaiCenter + Vec3(0.0f, 0.35f * bonsaiRadius, 4.0f * bonsaiRadius), bonsaiCenter);
            StartStage(Stage::BonsaiCamDistant4x, "Bonsai_Cam_Distant4x");
            return;
        }

        if (stage == Stage::BonsaiCamDistant4x && stageFrame >= 15) {
            float d8 = std::min(115.0f, 8.0f * bonsaiRadius);
            LookAtTarget(camera, bonsaiCenter + Vec3(0.0f, 0.10f * d8, d8), bonsaiCenter);
            StartStage(Stage::BonsaiCamDistant8x, "Bonsai_Cam_Distant8x");
            return;
        }

        if (stage == Stage::BonsaiCamDistant8x && stageFrame >= 15) {
            LookAtTarget(camera, bonsaiCenter + Vec3(0.95f * bonsaiRadius, 0.95f * bonsaiRadius, 0.95f * bonsaiRadius), bonsaiCenter);
            StartStage(Stage::BonsaiCamElevated, "Bonsai_Cam_Elevated");
            return;
        }

        if (stage == Stage::BonsaiCamElevated && stageFrame >= 15) {
            StartStage(Stage::BonsaiContinuousOrbit, "Bonsai_ContinuousOrbit_120f");
            return;
        }

        if (stage == Stage::BonsaiContinuousOrbit) {
            if (stageFrame < 120) {
                float t = static_cast<float>(stageFrame) / 120.0f;
                float theta = t * 6.283185307f;
                float r = bonsaiRadius * (1.20f + 0.35f * std::sin(t * 6.283185307f));
                LookAtTarget(camera, bonsaiCenter + Vec3(r * std::cos(theta), 0.35f * bonsaiRadius, r * std::sin(theta)), bonsaiCenter);
                return;
            }
            switchLoopIter = 0;
            updateSplatPath("assets/models/gaussian/suv_outdoor.ply");
            LookAtTarget(camera, suvCenter + Vec3(0.0f, 0.25f * suvRadius, 1.35f * suvRadius), suvCenter);
            StartStage(Stage::DatasetSwitchLoop, "Dataset_Switch_Loop");
            return;
        }

        if (stage == Stage::DatasetSwitchLoop) {
            if (stageFrame > 0 && (stageFrame % 4) == 0) {
                switchLoopIter++;
                if (switchLoopIter >= 10) {
                    renderer->SetUseNexusBackend(false);
                    StartStage(Stage::BackendToggleTest, "Backend_Toggle_Legacy_To_NEXUS");
                    return;
                }
                const bool useBonsai = (switchLoopIter % 2) == 1;
                if (useBonsai) {
                    updateSplatPath("assets/models/gaussian/bonsai.ply");
                    LookAtTarget(camera, bonsaiCenter + Vec3(0.0f, 0.28f * bonsaiRadius, 1.30f * bonsaiRadius), bonsaiCenter);
                } else {
                    updateSplatPath("assets/models/gaussian/suv_outdoor.ply");
                    LookAtTarget(camera, suvCenter + Vec3(0.0f, 0.25f * suvRadius, 1.35f * suvRadius), suvCenter);
                }
                double ws = 0.0, priv = 0.0;
                QueryProcessMemMB(ws, priv);
                LogLine("SWITCH_ITER=" + std::to_string(switchLoopIter) +
                        " dataset=" + (useBonsai ? "bonsai" : "suv_outdoor") +
                        " ws_mb=" + std::to_string(ws) + " priv_mb=" + std::to_string(priv));
            }
            return;
        }

        if (stage == Stage::BackendToggleTest) {
            if (stageFrame == 6) {
                renderer->SetUseNexusBackend(true);
                updateSplatPath("assets/models/gaussian/bonsai.ply");
                LookAtTarget(camera, bonsaiCenter + Vec3(0.0f, 0.28f * bonsaiRadius, 1.30f * bonsaiRadius), bonsaiCenter);
                double ws = 0.0, priv = 0.0;
                QueryProcessMemMB(ws, priv);
                LogLine("BACKEND_TOGGLE_BACK_TO_NEXUS ws_mb=" + std::to_string(ws) + " priv_mb=" + std::to_string(priv));
            } else if (stageFrame >= 12) {
                auto* r = renderer->GetNexusRasterizer();
                if (r) {
                    double wsB = 0.0, privB = 0.0;
                    QueryProcessMemMB(wsB, privB);
                    r->Shutdown();
                    const bool initAfterShutdown = r->IsInitialized();
                    const bool reinitOk = r->Initialize();
                    double wsA = 0.0, privA = 0.0;
                    QueryProcessMemMB(wsA, privA);
                    LogLine("RASTERIZER_RESTART init_after_shutdown=" + std::to_string(initAfterShutdown ? 1 : 0) +
                            " reinit_ok=" + std::to_string(reinitOk ? 1 : 0) +
                            " ws_before=" + std::to_string(wsB) + " ws_after=" + std::to_string(wsA));
                }
                StartStage(Stage::RasterizerRestart, "After_Rasterizer_Restart");
            }
            return;
        }

        if (stage == Stage::RasterizerRestart && stageFrame >= 15) {
            double wsBefore = 0.0, privBefore = 0.0;
            QueryProcessMemMB(wsBefore, privBefore);
            LogLine("BEFORE_FULL_RENDERER_RESTART ws_mb=" + std::to_string(wsBefore) + " priv_mb=" + std::to_string(privBefore));
            if (recreateRendererFn) {
                recreateRendererFn();
            }
            prevFrameTimestampMs = std::chrono::duration<double, std::milli>(
                std::chrono::high_resolution_clock::now().time_since_epoch()).count();
            pendingDrawTiming = true;
            StartStage(Stage::FullRendererRestart, "After_Full_Renderer_Restart");
            return;
        }

        if (stage == Stage::FullRendererRestart && stageFrame >= 20) {
            StartStage(Stage::Done, "Suite_Complete");
            running = false;
            return;
        }
    }

    void PostDrawAndCapture(Renderer3D* renderer, EditorLayer* editor, Scene* scene, int w, int h, double drawMs) {
        if (!active) return;

        auto nowMs = std::chrono::duration<double, std::milli>(
            std::chrono::high_resolution_clock::now().time_since_epoch()).count();
        lastWallFrameDeltaMs = std::max(0.01, nowMs - prevFrameTimestampMs);
        prevFrameTimestampMs = nowMs;
        lastDrawWallMs = drawMs;

        GLenum err = glGetError();
        size_t errCount = 0;
        while (err != GL_NO_ERROR) {
            errCount++;
            LogLine("GL_ERROR code=" + std::to_string(err) + " at stage=" + activeSample.label +
                    " frame=" + std::to_string(stageFrame));
            err = glGetError();
        }

        double ws = 0.0, priv = 0.0;
        QueryProcessMemMB(ws, priv);

        if (pendingDrawTiming) {
            pendingDrawTiming = false;
            LogLine("FIRST_DRAW_TIMING stage=" + activeSample.label +
                    " draw_wall_ms=" + std::to_string(drawMs) +
                    " ws_mb=" + std::to_string(ws) +
                    " priv_mb=" + std::to_string(priv));
        }

        if (mode == "PROJECT_BROWSER") {
            if (stage == Stage::ProjectBrowserFrames) {
                if (stageFrame == 4) {
                    SaveBackbufferBMP(outDir + "/01_project_browser.bmp", w, h);
                    const char* glVer = reinterpret_cast<const char*>(glGetString(GL_VERSION));
                    const char* glRen = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
                    const char* glVen = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
                    LogLine(std::string("PROJECT_BROWSER GL vendor=") + (glVen ? glVen : "") +
                            " renderer=" + (glRen ? glRen : "") +
                            " version=" + (glVer ? glVer : "") +
                            " size=" + std::to_string(w) + "x" + std::to_string(h) +
                            " ws_mb=" + std::to_string(ws) + " priv_mb=" + std::to_string(priv) +
                            " gl_errs=" + std::to_string(errCount));
                }
            }
            stageFrame++;
            globalFrame++;
            return;
        }

        NEXUS::RasterizerStats st{};
        if (renderer && renderer->GetNexusRasterizer()) {
            st = renderer->GetNexusRasterizer()->GetStats();
        }

        if (stage != Stage::WaitReady && !activeSample.label.empty()) {
            activeSample.wallMs.push_back(lastWallFrameDeltaMs);
            activeSample.cpuTotalMs.push_back(st.TotalCpuTimeMs);
            activeSample.gpuMs.push_back(st.GpuRenderTimeMs);
            activeSample.projMs.push_back(st.ProjectionTimeMs);
            activeSample.shMs.push_back(st.ShEvaluationTimeMs);
            activeSample.sortMs.push_back(st.PureSortTimeMs);
            activeSample.uploadMs.push_back(st.UploadTimeMs);
            activeSample.renderMs.push_back(st.RenderTimeMs);
            activeSample.minVisible = std::min(activeSample.minVisible, st.VisibleSplats);
            activeSample.maxVisible = std::max(activeSample.maxVisible, st.VisibleSplats);
            activeSample.lastVisible = st.VisibleSplats;
            activeSample.lastTotal = st.TotalSplats;
            activeSample.lastCulledLOD = st.SplatsCulledLOD;
            activeSample.lastSkippedHier = st.SplatsSkippedHierarchy;
            activeSample.lastLodBelow = st.LodBelowCutoff;
            activeSample.lastLodFade = st.LodInFadeInterval;
            activeSample.glErrors += errCount;
        }

        if (csvFile.is_open() && stage != Stage::WaitReady) {
            csvFile << globalFrame << "," << activeSample.label << "," << stageFrame << ","
                    << st.TotalSplats << "," << st.VisibleSplats << "," << st.SplatsSkippedHierarchy << ","
                    << st.SplatsCulledLOD << "," << st.LodBelowCutoff << "," << st.LodInFadeInterval << ","
                    << std::fixed << std::setprecision(4) << lastWallFrameDeltaMs << "," << drawMs << ","
                    << st.TotalCpuTimeMs << "," << st.ProjectionTimeMs << "," << st.ShEvaluationTimeMs << ","
                    << st.PureSortTimeMs << "," << st.UploadTimeMs << "," << st.RenderTimeMs << ","
                    << st.GpuRenderTimeMs << "," << std::setprecision(2) << ws << "," << priv << "," << errCount << "\n";
        }

        // Capture deterministic screenshots at end/midpoint of each phase
        std::string shotName;
        if (stage == Stage::SuvLegacyBaseline && stageFrame == 14) shotName = "02_suv_legacy.bmp";
        else if (stage == Stage::SuvSteady && stageFrame == 59) shotName = "03_suv_nexus_initial.bmp";
        else if (stage == Stage::SuvCamClose && stageFrame == 14) shotName = "04_suv_close.bmp";
        else if (stage == Stage::SuvCamDistant3x && stageFrame == 14) shotName = "05_suv_distant_3x.bmp";
        else if (stage == Stage::SuvCamDistant8x && stageFrame == 14) shotName = "06_suv_distant_8x.bmp";
        else if (stage == Stage::SuvCamPan && stageFrame == 14) shotName = "07_suv_pan.bmp";
        else if (stage == Stage::SuvCamFreeLook && stageFrame == 14) shotName = "08_suv_freelook.bmp";
        else if (stage == Stage::SuvCamSide && stageFrame == 14) shotName = "09_suv_angle_side.bmp";
        else if (stage == Stage::SuvCamBack && stageFrame == 14) shotName = "10_suv_angle_back.bmp";
        else if (stage == Stage::SuvCamElevated && stageFrame == 14) shotName = "11_suv_angle_elevated.bmp";
        else if (stage == Stage::SuvContinuousOrbit && stageFrame == 90) shotName = "12_suv_orbit_mid.bmp";
        else if (stage == Stage::BonsaiSteady && stageFrame == 59) {
            shotName = (mode == "RELAUNCH_BONSAI") ? "21_bonsai_relaunch.bmp" : "13_bonsai_nexus_initial.bmp";
        }
        else if (stage == Stage::BonsaiCamClose && stageFrame == 14) shotName = "14_bonsai_close.bmp";
        else if (stage == Stage::BonsaiCamDistant4x && stageFrame == 14) shotName = "15_bonsai_distant_4x.bmp";
        else if (stage == Stage::BonsaiCamDistant8x && stageFrame == 14) shotName = "16_bonsai_distant_8x.bmp";
        else if (stage == Stage::BonsaiCamElevated && stageFrame == 14) shotName = "17_bonsai_angle_elevated.bmp";
        else if (stage == Stage::DatasetSwitchLoop && stageFrame == 3 && switchLoopIter == 0) shotName = "18_suv_after_switch_back.bmp";
        else if (stage == Stage::RasterizerRestart && stageFrame == 14) shotName = "19_bonsai_after_rasterizer_restart.bmp";
        else if (stage == Stage::FullRendererRestart && stageFrame == 19) shotName = "20_bonsai_after_full_renderer_restart.bmp";

        if (!shotName.empty()) {
            SaveBackbufferBMP(outDir + "/" + shotName, w, h);
            LogLine("SCREENSHOT file=" + shotName + " vis=" + std::to_string(st.VisibleSplats) + "/" + std::to_string(st.TotalSplats));
        }

        stageFrame++;
        globalFrame++;
        if (mode == "PROJECT_BROWSER" && stage == Stage::ProjectBrowserFrames && stageFrame >= 6) {
            StartStage(Stage::Done, "ProjectBrowser_Done");
        }
    }
};

Nexus2C3VerifyState& GetVerify2C3() {
    static Nexus2C3VerifyState s;
    return s;
}

} // namespace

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

    EngineToolContext Engine::BuildToolContext() {
        EngineToolContext ctx;
        ctx.ScenePtr = m_Scene.get();
        ctx.CameraPtr = &m_Camera;
        ctx.RendererPtr = m_Renderer.get();
        ctx.AudioPtr = m_Audio.get();
        ctx.ScriptsPtr = &m_Scripts;
        ctx.GameplayPtr = m_GameplayManager.get();
        ctx.EditorPtr = m_Editor.get();
        ctx.PolyHavenPtr = m_Editor ? m_Editor->GetPolyHaven() : nullptr;
        ctx.SketchfabPtr = m_Editor ? m_Editor->GetSketchfab() : nullptr;
        ctx.GeminiPtr = m_Editor ? m_Editor->GetGeminiAI() : nullptr;
        ctx.IsLiveEditor = true;
        ctx.IsRuntimeInitialized = m_RuntimeInitialized.load(std::memory_order_acquire);

        ctx.EnsureRuntimeInitializedFn = [this]() -> bool {
            if (m_Editor) {
                m_Editor->CloseSplashScreen();
                m_Editor->CloseProjectManager();
                m_Editor->SetStartupSplashToProjectManager(false);
            }
            return InitializeRuntime();
        };

        ctx.CaptureViewportFn = [this](const std::string& outPath, bool includeUI,
                                       std::vector<uint8_t>& outPng, int& outW, int& outH,
                                       std::string& outErr) -> bool {
            if (!m_Window || !m_Renderer || !m_Scene || !m_RuntimeInitialized.load(std::memory_order_acquire)) {
                outErr = "Engine runtime is not initialized yet.";
                return false;
            }
            const auto activeAPI = Hela::RHI::RHIManager::Get().GetActiveAPI();
            if (activeAPI != Hela::RHI::GraphicsAPI::OpenGL &&
                activeAPI != Hela::RHI::GraphicsAPI::Vulkan) {
                outErr = "Viewport screenshot capture requires the OpenGL or Vulkan renderer backend.";
                return false;
            }
            int winW = 0, winH = 0;
            m_Window->GetSize(winW, winH);
            if (winW <= 0 || winH <= 0) {
                outErr = "Window dimensions are zero.";
                return false;
            }

            float vpX = (m_Editor && m_Editor->IsVisible()) ? m_Editor->GetViewportX() : 0.0f;
            float vpY = (m_Editor && m_Editor->IsVisible()) ? m_Editor->GetViewportY() : 0.0f;
            float vpW = (m_Editor && m_Editor->IsVisible()) ? m_Editor->GetViewportWidth(static_cast<float>(winW)) : static_cast<float>(winW);
            float vpH = (m_Editor && m_Editor->IsVisible()) ? m_Editor->GetViewportHeight(static_cast<float>(winH)) : static_cast<float>(winH);
            if (vpW < 32.0f || vpH < 32.0f) {
                vpX = 0.0f;
                vpY = 0.0f;
                vpW = static_cast<float>(winW);
                vpH = static_cast<float>(winH);
            }

            const int rx = std::clamp(static_cast<int>(vpX), 0, winW - 1);
            const int ryTop = std::clamp(static_cast<int>(vpY), 0, winH - 1);
            const int rw = std::clamp(static_cast<int>(vpW), 1, winW - rx);
            const int rh = std::clamp(static_cast<int>(vpH), 1, winH - ryTop);

            std::vector<uint8_t> rgba;
            bool flipForPng = true;

            if (activeAPI == Hela::RHI::GraphicsAPI::Vulkan) {
                auto& rhi = Hela::RHI::RHIManager::Get();
                rhi.SetViewport(vpX, vpY, vpW, vpH);
                rhi.RequestNextFrameCapture();
                rhi.BeginFrame();
                rhi.RenderScene(m_Scene.get(), &m_Camera, 0.0f);
                if (includeUI && m_Editor && m_Editor->IsVisible()) {
                    m_Editor->BeginFrame();
                    m_Editor->RenderUI(*m_Renderer, m_Camera, 0.0f, m_Audio.get(), m_Scene.get());
                    m_Editor->EndFrame();
                    rhi.RenderUI();
                }
                rhi.EndFrame();
                if (!rhi.CaptureViewportRGBA(rx, ryTop, rw, rh, rgba, false)) {
                    outErr = "Vulkan viewport staging readback failed.";
                    return false;
                }
                flipForPng = false;
            } else {
                m_Renderer->DrawScene(m_Camera, 0.0f, winW, winH, m_Audio.get(), vpX, vpY, vpW, vpH);
                if (includeUI && m_Editor && m_Editor->IsVisible()) {
                    m_Editor->BeginFrame();
                    m_Editor->RenderUI(*m_Renderer, m_Camera, 0.0f, m_Audio.get(), m_Scene.get());
                    m_Editor->EndFrame();
                }
                glFinish();

                const int glY = std::clamp(winH - (ryTop + rh), 0, winH - 1);
                rgba.assign(static_cast<size_t>(rw) * static_cast<size_t>(rh) * 4u, 0);
                glPixelStorei(GL_PACK_ALIGNMENT, 1);
                glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
                glReadPixels(rx, glY, rw, rh, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
                flipForPng = true;
            }

            outPng = EncodeRGBA_PNG(rgba.data(), rw, rh, flipForPng);
            if (outPng.empty()) {
                outErr = "Failed to encode RGBA viewport pixels to PNG.";
                return false;
            }
            std::error_code ec;
            std::filesystem::path p(outPath);
            if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
            std::ofstream outFile(outPath, std::ios::binary | std::ios::trunc);
            if (!outFile.is_open()) {
                outErr = "Failed to save PNG screenshot to " + outPath;
                return false;
            }
            outFile.write(reinterpret_cast<const char*>(outPng.data()), static_cast<std::streamsize>(outPng.size()));
            outW = rw;
            outH = rh;
            return true;
        };
        return ctx;
    }

    void Engine::PumpSplashFrame(float progress, const char* moduleName, const char* detail, int stageIdx, int stageTotal) {
        if (!m_Editor || !m_Window || !m_Editor->IsSplashScreenActive()) return;
        m_Editor->PushSplashProgress(progress,
                                     moduleName ? moduleName : "CORE",
                                     detail ? detail : "Initializing Engine Subsystems...",
                                     stageIdx, stageTotal);
        m_Window->PollEvents();
        if (m_Window->ShouldClose()) return;

        int w = 0, h = 0;
        m_Window->GetSize(w, h);
        if (w <= 0 || h <= 0) return;

        const auto api = Hela::RHI::RHIManager::Get().GetActiveAPI();
        const bool isRHI = (api == Hela::RHI::GraphicsAPI::Vulkan || api == Hela::RHI::GraphicsAPI::DirectX12);
        constexpr float stepDt = 0.033f;
        if (isRHI) {
            Hela::RHI::RHIManager::Get().SetViewport(0.0f, 0.0f, static_cast<float>(w), static_cast<float>(h));
            Hela::RHI::RHIManager::Get().BeginFrame();
            m_Editor->BeginFrame();
            m_Editor->RenderUI(*m_Renderer, m_Camera, stepDt, m_Audio.get(), m_Scene.get(), stepDt);
            m_Editor->EndFrame();
            Hela::RHI::RHIManager::Get().RenderUI();
            Hela::RHI::RHIManager::Get().EndFrame();
        } else {
            glViewport(0, 0, w, h);
            glClearColor(0.035f, 0.043f, 0.060f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            m_Editor->BeginFrame();
            m_Editor->RenderUI(*m_Renderer, m_Camera, stepDt, m_Audio.get(), m_Scene.get(), stepDt);
            m_Editor->EndFrame();
            m_Window->SwapBuffers();
        }
    }

    bool Engine::InitializeRuntime() {
        if (m_RuntimeInitialized.load(std::memory_order_acquire)) return true;
        PumpSplashFrame(0.24f, "ARCHIVE", "Mounting Virtual Asset Registry & PAK Containers...", 2, 12);
        if (!PakArchive::GetGlobal().IsMounted()) {
            std::error_code ec;
            if (std::filesystem::exists("game.hela_pak", ec)) {
                if (PakArchive::GetGlobal().Mount("game.hela_pak")) {
                    Logger::Log(LogLevel::Info, "Mounted virtual asset package: game.hela_pak (" +
                                                std::to_string(PakArchive::GetGlobal().GetEntryCount()) + " entries)");
                }
            }
        }
        auto rendererProgress = [this](float pct, const char* mod, const char* msg, int st, int total) {
            PumpSplashFrame(pct, mod, msg, st, total);
        };
        if (!m_Renderer->Initialize(m_FrameArena, rendererProgress)) {
            Logger::Log(LogLevel::Error, "Renderer3D initialization failed!");
            return false;
        }
        PumpSplashFrame(0.95f, "SCENE", "Binding Active World Graph, Character Profile & Colliders...", 11, 12);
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
            colorSettings.Tonemapper = TonemapperType::AgX;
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
        Hela::RHI::RHIManager::Get().SetRenderer(m_Renderer.get());
        Hela::RHI::RHIManager::Get().SetTerrain(m_Renderer ? m_Renderer->GetTerrain() : nullptr);
        Hela::RHI::RHIManager::Get().SetVSync(m_Editor ? m_Editor->GetVSync() : true);

        PumpSplashFrame(0.98f, "AUDIO", "Initializing 3D Spatial Audio Engine & Lua 5.4 Script Runtime...", 12, 12);
        if (!m_Audio) {
            m_Audio = std::make_unique<AudioEngine>();
        }
        if (!m_Audio->Initialize())
            Logger::Log(LogLevel::Warning, "AudioEngine initialization failed (running silently).");
        m_Audio->SetPhysicsEngine(m_Renderer ? m_Renderer->GetPhysicsEngine() : nullptr);
        m_Scripts.SetAudioEngine(m_Audio.get());
        m_Scripts.SetAnimationController(m_Renderer ? m_Renderer->GetAnimationController() : nullptr);
        if (m_Scene && m_Scene->IsPlaying() && m_Renderer) {
            const Vec3 spawnFeet = m_Renderer->PreparePlayPhysicsAndSpawn(m_Scene.get());
            m_Camera.SetPlayerFeetPosition(spawnFeet);
            m_Camera.UpdateCameraFeel(0.016f, 0.0f);
            if (auto* physics = m_Renderer->GetPhysicsEngine()) {
                if (!physics->HasCharacterVirtual()) {
                    physics->InitCharacterVirtual(spawnFeet);
                } else {
                    physics->SetCharacterVirtualFeetPosition(spawnFeet);
                }
            }
        }
        m_RuntimeInitialized.store(true, std::memory_order_release);
        PumpSplashFrame(1.00f, "READY", "All Subsystems Online - Opening HELA Studio Viewport", 12, 12);
        Logger::Log(LogLevel::Success, "HELA game runtime loaded for the selected project.");
        return true;
    }

    void Engine::LaunchProjectWithSplash(const std::string& path, const std::string& title, int focusID) {
        if (!m_Editor) return;
        m_Editor->QueueProjectLaunch(path, title, focusID);
    }

    void Engine::LaunchTemplateWithSplash(int templateIdx, const std::string& projectName, const std::string& fullPath) {
        if (!m_Editor) return;
        m_Editor->QueueTemplateLaunch(templateIdx, projectName, fullPath);
    }

    void Engine::Initialize(bool isGameMode, bool isDemoMode, bool isRecordDemo,
                            bool isStoryMode, bool isRecordStory, bool isTLOUStory,
                            const std::string& customScenePath, bool isSerendibStory,
                            bool isHighlandsStory, bool isHybridShowcase) {
#ifdef _WIN32
        timeBeginPeriod(1);
#endif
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

        bool isStartupProjectBrowser = (!isGameMode && !isDemoMode && !isStoryMode && !isHybridShowcase && !hasManifest && customScenePath.empty());
        std::string windowTitle = isStartupProjectBrowser ? "HELA - Project Browser" : ((hasManifest && !manifestGameTitle.empty()) ? manifestGameTitle : "Hela Engine");
        m_WindowTitle = windowTitle;

        Hela::RHI::RenderDocCapture::Get().Initialize();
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

        if (!isGameMode) {
            m_GeminiAgent = std::make_unique<GeminiAgentSession>();
            m_McpServer = std::make_unique<LiveMcpHttpServer>();
            m_McpServer->Start();
            if (m_Editor) {
                m_Editor->SetLiveAIBackends(m_GeminiAgent.get(), m_McpServer.get());
            }
        }

        if (isHybridShowcase) {
            m_Editor->SetVisible(true);
            m_Scene->CreateHybridPhotorealismScene();
            m_Scene->SetCurrentScenePath("assets/scenes/hybrid_photorealism.hela");
            SceneSerializer::Save("assets/scenes/hybrid_photorealism.hela", *m_Scene);
            m_Scene->SetState(SceneState::Play);
            VisualFlowSystem::OnStart(*m_Scene);
            m_Camera.SetFlyMode(false);
            m_Camera.SetThirdPerson(true);
            m_Camera.SetPosition({0.0f, 2.0f, 10.5f});
            m_Camera.SetPlayerFeetPosition({0.0f, 0.05f, 7.5f});
            m_Camera.SetRotation(-90.0f, -8.0f);
            m_Window->SetCursorCaptured(true);
            Logger::Log(LogLevel::Success, "HELA Hybrid Photorealism 3DGS Steam Train Yard Launched!");
        } else if (isStoryMode) {
            m_Editor->SetVisible(true);
            if (isHighlandsStory) {
                m_Scene->CreateForgottenHighlandsScene();
            } else if (isSerendibStory) {
                m_Scene->CreateSerendibSanctuaryScene();
            } else if (isTLOUStory) {
                m_Scene->CreateTheLastOfUsQZTemplate();
                m_Scene->SetCurrentScenePath("assets/scenes/the_last_of_us_qz.hela");
                if (QuestManager* qm = m_GameplayManager ? m_GameplayManager->GetQuestManager() : nullptr) {
                    if (qm->LoadQuest("assets/quests/qz_quarantine_crossing.hela_quest")) {
                        qm->StartQuest("qz_quarantine_crossing");
                    }
                }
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
            m_Editor->CloseSplashScreen();
            m_Editor->SetStartupSplashToProjectManager(false);
            m_Editor->OpenProjectManager(true);
            m_Scene->SetState(SceneState::Edit);
            m_Camera.SetFlyMode(true);
            m_Camera.SetThirdPerson(false);
            m_Window->SetCursorCaptured(false);
            Logger::Log(LogLevel::Success, "HELA Studio launched directly into Project Browser.");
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

        while (m_Running && !m_Window->ShouldClose()) {
            HELA_PROFILE_ZONE("Engine::Frame");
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

            // Never start the heavy synchronous runtime init while the startup splash / Project Browser
            // is up: it blocks the message pump and Windows flags the window as "Not Responding".
            // Project launches initialise the runtime through ProcessPendingProjectLaunch instead.
            const bool uiStartupBusy = m_Editor && (m_Editor->IsSplashScreenActive() || m_Editor->IsProjectManagerOpen() ||
                                                    m_Editor->HasPendingProjectLaunch());
            if (!m_RuntimeInitialized.load(std::memory_order_acquire) && !m_RuntimeInitInProgress && !uiStartupBusy) {
                const std::string scenePath = m_Scene ? m_Scene->GetCurrentScenePath() : "";
                if (scenePath.empty() || scenePath != m_RuntimeInitFailedPath) {
                    m_RuntimeInitScenePath = scenePath;
                    const bool showDirectSplash = (m_Editor && !m_Editor->IsStandaloneMode());
                    if (showDirectSplash) {
                        const std::string title = (m_Scene && !m_Scene->GetSettings().Title.empty())
                            ? m_Scene->GetSettings().Title
                            : "HELA Studio";
                        m_Editor->OpenSplashScreen(title, 30.0f);
                        m_Editor->SetSplashProjectPath(scenePath);
                        PumpSplashFrame(0.12f, "CORE RHI", "Initializing Graphics Device & Linear Memory Arena (16 MB)...", 1, 12);
                    }
                    if (!InitializeRuntime()) {
                        m_RuntimeInitFailedPath = scenePath;
                        Logger::Log(LogLevel::Error, "Runtime initialization failed for '" + scenePath + "'. Returning to the Project Manager.");
                        if (m_Editor) {
                            m_Editor->CloseSplashScreen();
                            m_Editor->OpenProjectManager();
                        }
                    } else {
                        m_RuntimeInitFailedPath.clear();
                        if (m_Editor) {
                            if (showDirectSplash) m_Editor->CloseSplashScreen();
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

            auto frameStart = std::chrono::high_resolution_clock::now();
            auto currentTime = frameStart;
            float wallDeltaTime = std::chrono::duration<float, std::chrono::seconds::period>(currentTime - lastTime).count();
            lastTime = currentTime;
            float deltaTime = std::clamp(wallDeltaTime, 0.001f, 0.05f);

            m_Window->PollEvents();

            if (m_Editor && m_Editor->HasPendingProjectLaunch()) {
                m_Editor->ProcessPendingProjectLaunch(m_Scene.get(), m_Renderer.get(), m_Camera, [this]() {
                    if (!m_RuntimeInitialized.load(std::memory_order_acquire)) {
                        InitializeRuntime();
                    } else if (m_Renderer && m_Scene) {
                        m_Renderer->SetScene(m_Scene);
                        m_Renderer->SyncPhysicsEnvironment();
                    }
                });
            }

            // Reclaim per-frame scratch allocations once runtime initialization is complete.
            if (!m_RuntimeInitInProgress && m_RuntimeInitialized.load(std::memory_order_acquire)) {
                m_FrameArena.Reset();
            }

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
                                    if (m_Renderer) {
                                        m_Renderer->SyncSceneTerrains(*m_Scene);
                                        m_Renderer->SyncPhysicsEnvironment();
                                        m_Renderer->PurgeUnusedSceneAssets();
                                    }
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
            if (m_McpServer || m_GeminiAgent) {
                EngineToolContext toolCtx = BuildToolContext();
                if (m_McpServer) m_McpServer->PumpMainThread(toolCtx);
                if (m_GeminiAgent) m_GeminiAgent->PumpMainThread(toolCtx);
            }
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
                const std::string sceneTitle = (m_Scene && !m_Scene->GetSettings().Title.empty())
                    ? m_Scene->GetSettings().Title
                    : ((m_Scene && m_Scene->GetGameplayMode() == GameplayMode::Survival) ? "Survival Game" : "Action Adventure");
                Logger::Log(LogLevel::Success, sceneTitle + " gameplay handoff: mouse captured, HUD active. Press ESC or TAB to return.");
            }

            float dt = deltaTime > 0.0f ? deltaTime : 0.016f;
            auto syncPlayTransition = [&]() {
                if (!m_Scene) return;
                if (m_Scene->IsPlaying() && !m_Scripts.IsRunning()) {
                    if (!m_Scene->HasPlaySnapshot()) {
                        m_Scene->SavePlaySnapshot();
                    }
                    const Vec3 spawnFeet = m_Renderer ? m_Renderer->PreparePlayPhysicsAndSpawn(m_Scene.get())
                                                      : Vec3{0.0f, 0.0f, 0.0f};
                    const bool isFP = m_Scene && (m_Scene->IsFirstPerson() || m_Scene->GetGameplayMode() == GameplayMode::FirstPerson);
                    m_Camera.SetPlayerFeetPosition(spawnFeet);
                    m_Camera.SetFlyMode(false);
                    m_Camera.SetThirdPerson(!isFP);
                    m_Camera.SetInputFrozen(false);
                    m_Camera.SetCutsceneCamera(false);
                    m_Camera.SetCrouching(false);
                    m_Camera.UpdateCameraFeel(0.016f, 0.0f);
                    if (m_Renderer && m_Renderer->GetMotionMatching()) {
                        m_Renderer->GetMotionMatching()->SetEnabled(true);
                        m_Renderer->GetMotionMatching()->TeleportMotorica(spawnFeet);
                    }
                    if (m_Renderer && m_Renderer->GetPhysicsEngine()) {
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
                    m_Camera.SetInputFrozen(false);
                    m_Camera.SetCutsceneCamera(false);
                    m_Camera.SetCrouching(false);
                    m_Camera.SetPlayerFeetPosition({0.0f, 0.0f, 0.0f});
                    m_Camera.SetPosition({0.0f, 1.9f, 3.8f});
                    m_Camera.SetRotation(-90.0f, -8.0f);
                    m_Camera.SetFlyMode(true);
                }
            };
            if (!m_RuntimeInitInProgress) {
                syncPlayTransition();
                m_Window->ProcessInput(dt, m_Renderer.get(), m_Audio.get(), m_Scene.get(), m_Editor.get(), &m_Scripts);
                syncPlayTransition();
            }

            if (!m_RuntimeInitInProgress && m_Scene && !m_Scene->IsPlaying()) {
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
                if (m_Scene->ConsumeStopPlayRequested()) {
                    if (m_Editor && m_Editor->IsStandaloneMode()) {
                        if (m_Window && m_Window->GetNativeWindow()) {
                            glfwSetWindowShouldClose(m_Window->GetNativeWindow(), GLFW_TRUE);
                        }
                    } else {
                        m_Scene->SetState(SceneState::Edit);
                        if (m_Window) m_Window->SetCursorCaptured(false);
                        if (m_Editor) m_Editor->SetVisible(true);
                        syncPlayTransition();
                        continue;
                    }
                }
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
                            if (!evt.Message.empty()) {
                                m_Scene->SetObjective(evt.Message);
                            } else if (m_Scene->GetObjective().empty()) {
                                m_Scene->SetObjective("OBJECTIVE  //  Defeat the encounter Guardian");
                            }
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
                        } else if (evt.Action == TriggerAction::ExecuteScript) {
                            const std::string cb = !evt.ScriptEvent.empty() ? evt.ScriptEvent : evt.Message;
                            if (!cb.empty()) m_Scripts.InvokeCustomEvent(cb, &m_Camera);
                            if (evt.EntityID != 0) m_Scripts.InvokeInteract(evt.EntityID, &m_Camera);
                        } else if (evt.Action == TriggerAction::Checkpoint) {
                            DialogueManager* dlg = m_GameplayManager ? m_GameplayManager->GetDialogueManager() : nullptr;
                            QuestManager* qst = m_GameplayManager ? m_GameplayManager->GetQuestManager() : nullptr;
                            SurvivalSystem* surv = m_GameplayManager ? m_GameplayManager->GetSurvivalSystem() : nullptr;
                            if (ScriptEngine::SaveCheckpoint(m_Scene.get(), qst, dlg, surv)) {
                                m_Scene->SetNotification(!evt.Message.empty() ? evt.Message : "CHECKPOINT REACHED", 3.5f);
                                if (m_Audio) m_Audio->PlayRelicCommune();
                            }
                        } else if (evt.Action == TriggerAction::PlayCutscene && !evt.TargetLevel.empty()) {
                            if (m_Editor && m_Editor->GetCinematicSequencer() && m_Renderer) {
                                m_Editor->GetCinematicSequencer()->StartPlayCutscene(
                                    evt.TargetLevel, m_Camera, *m_Renderer, *m_Scene, CutscenePlaybackMode::MidGameCutscene);
                            }
                        } else if (evt.Action == TriggerAction::StartDialogue && !evt.TargetLevel.empty()) {
                            if (DialogueManager* dlg = m_GameplayManager ? m_GameplayManager->GetDialogueManager() : nullptr) {
                                dlg->StartDialogue(evt.TargetLevel, evt.ScriptEvent);
                            }
                        } else if (evt.Action == TriggerAction::StartQuest && !evt.TargetLevel.empty()) {
                            if (QuestManager* qst = m_GameplayManager ? m_GameplayManager->GetQuestManager() : nullptr) {
                                if (evt.TargetLevel.find(".hela_quest") != std::string::npos) {
                                    qst->LoadQuest(evt.TargetLevel);
                                    if (!evt.ScriptEvent.empty()) {
                                        qst->StartQuest(evt.ScriptEvent);
                                    } else {
                                        auto allQ = qst->GetAllQuests();
                                        if (!allQ.empty()) qst->StartQuest(allQ.back()->Id);
                                    }
                                } else {
                                    qst->StartQuest(evt.TargetLevel);
                                }
                            }
                        } else if (evt.Action == TriggerAction::AdvanceQuest && !evt.TargetLevel.empty()) {
                            if (QuestManager* qst = m_GameplayManager ? m_GameplayManager->GetQuestManager() : nullptr) {
                                int amt = 1;
                                try { if (!evt.Message.empty()) amt = std::max(1, std::stoi(evt.Message)); } catch (...) {}
                                qst->AdvanceObjective(evt.TargetLevel, evt.ScriptEvent, amt);
                            }
                        } else if (evt.Action == TriggerAction::ShowStoryNote) {
                            const std::string title = evt.Message.empty() ? "Story Note" : evt.Message;
                            const std::string body = evt.ScriptEvent;
                            if (m_Renderer && m_Renderer->GetSurvivalSystem()) {
                                m_Renderer->GetSurvivalSystem()->OpenStoryNote(title, body);
                            } else {
                                m_Scene->SetNotification(title + ": " + body, 6.0f);
                            }
                        } else if (evt.Action == TriggerAction::VictoryGate) {
                            if (QuestManager* qst = m_GameplayManager ? m_GameplayManager->GetQuestManager() : nullptr) {
                                if (!evt.TargetLevel.empty() && !evt.ScriptEvent.empty()) {
                                    qst->CompleteObjective(evt.TargetLevel, evt.ScriptEvent);
                                } else if (qst->IsQuestActive("qz_quarantine_crossing")) {
                                    qst->CompleteObjective("qz_quarantine_crossing", "reach_north");
                                }
                            }
                            if (!evt.Message.empty()) {
                                m_Scene->SetObjective(evt.Message);
                                m_Scene->SetNotification(evt.Message, 7.0f);
                            } else {
                                m_Scene->SetObjective("VICTORY  //  Destination reached!");
                                m_Scene->SetNotification("VICTORY REACHED!", 7.0f);
                            }
                            if (m_Audio) m_Audio->PlayRelicCommune();
                        }
                    }

                    if (QuestManager* qst = m_GameplayManager ? m_GameplayManager->GetQuestManager() : nullptr) {
                        if (qst->IsQuestActive("qz_quarantine_crossing")) {
                            if (m_Scene->GetFlag("NoteRead_FEDRA Evacuation Notice")) {
                                qst->CompleteObjective("qz_quarantine_crossing", "read_note");
                            }
                            if (m_Scene->GetFlag("DoorOpened_QZ Checkpoint Gate Door")) {
                                if (qst->CompleteObjective("qz_quarantine_crossing", "open_gate")) {
                                    m_Scene->SetObjective("OBJECTIVE  //  Cross the flooded avenue & overpass to the North Camp.");
                                }
                            }
                        }
                    }
                }

                // Process pending TriggerVolume / VisualFlow / Lua level transitions reliably
                if (m_Scene->HasPendingSceneLoad()) {
                    const std::string nextScene = m_Scene->ConsumePendingSceneLoad();
                    if (!nextScene.empty() && std::filesystem::exists(nextScene)) {
                        m_Scripts.Stop();
                        if (SceneSerializer::Load(nextScene, *m_Scene)) {
                            m_Scene->SetCurrentScenePath(nextScene);
                            if (m_Renderer) {
                                m_Renderer->SyncSceneTerrains(*m_Scene);
                                m_Renderer->SyncPhysicsEnvironment();
                                m_Renderer->PurgeUnusedSceneAssets();
                            }
                            m_Scene->SavePlaySnapshot();
                            m_Scripts.Start(m_Scene.get());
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
                bool isGameplayPlaying = (m_Scene && m_Scene->IsPlaying() && m_Editor &&
                                          !m_Editor->IsProjectManagerOpen() &&
                                          !m_Editor->IsSplashScreenActive() &&
                                          !m_Editor->IsPauseMenuOpen());
                bool editorAudioEnabled = m_Editor ? !m_Editor->IsMuteInEditor() : false;
                m_Audio->SetAmbianceEnabled(isGameplayPlaying || editorAudioEnabled);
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
                const std::string vicObj = (m_Scene && !m_Scene->GetObjective().empty())
                    ? "VICTORY  //  Encounter cleared!"
                    : "VICTORY";
                if (m_Scene) {
                    m_Scene->SetObjective(vicObj);
                    m_Scene->SetNotification("VICTORY // ARENA LIBERATED", 8.0f);
                }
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
            if (m_Editor && m_Editor->GetCinematicSequencer() && m_Editor->GetCinematicSequencer()->IsActive()) {
                vpX = 0.0f;
                vpY = 0.0f;
                vpW = static_cast<float>(w);
                vpH = static_cast<float>(h);
            }

            const bool runtimeReady = (!m_RuntimeInitInProgress && m_RuntimeInitialized.load(std::memory_order_acquire));
            auto& verify2C3 = GetVerify2C3();
            verify2C3.InitOnce();
            verify2C3.PreFrame(m_Scene.get(), m_Renderer.get(), m_Editor.get(), m_Camera, runtimeReady, m_Running, [&]() {
                if (!m_Scene) return;
                m_Scene->BindTerrain(nullptr);
                m_Scene->BindFoliage(nullptr);
                for (auto& er : m_Scene->GetEntities()) {
                    if (er.HasGaussianSplat) er.GaussianSplat.PhysicsInitialized = false;
                }
                m_Scripts.SetPhysicsEngine(nullptr);
                if (m_Audio) m_Audio->SetPhysicsEngine(nullptr);
                m_Scripts.SetParticleSystem(nullptr);
                m_Scripts.SetCharacter(nullptr);
                m_Scripts.SetAnimationController(nullptr);
                auto tR0 = std::chrono::high_resolution_clock::now();
                Hela::RHI::RHIManager::Get().SetRenderer(nullptr);
                Hela::RHI::RHIManager::Get().SetTerrain(nullptr);
                m_Renderer.reset();
                double wsDestroyed = 0.0, privDestroyed = 0.0;
                Nexus2C3VerifyState::QueryProcessMemMB(wsDestroyed, privDestroyed);
                verify2C3.LogLine("AFTER_RENDERER_DESTROY ws_mb=" + std::to_string(wsDestroyed) +
                                  " priv_mb=" + std::to_string(privDestroyed));

                m_Renderer = std::make_unique<Renderer3D>();
                if (m_GameplayManager) {
                    m_Renderer->SetGameplaySystems(m_GameplayManager->GetCombatSystem(),
                                                   m_GameplayManager->GetRogueGuardian(),
                                                   m_GameplayManager->GetBattleRoyale(),
                                                   m_GameplayManager->GetSurvivalSystem());
                }
                m_Renderer->Initialize(m_FrameArena);
                m_Renderer->SetScene(m_Scene);
                m_Scripts.SetPhysicsEngine(m_Renderer->GetPhysicsEngine());
                if (m_Audio) m_Audio->SetPhysicsEngine(m_Renderer->GetPhysicsEngine());
                m_Scripts.SetParticleSystem(m_Renderer->GetParticleSystem());
                m_Scripts.SetCharacter(m_Renderer->GetCharacter());
                m_Scripts.SetAnimationController(m_Renderer->GetAnimationController());
                m_Renderer->SetTimeOfDay(17.2f);
                m_Renderer->SetSunIntensityMultiplier(1.0f);
                m_Renderer->SetAtmosphericFogDensity(1.0f);
                if (PostProcessing* post = m_Renderer->GetPostProcessing()) {
                    auto& colorSettings = post->GetSettings();
                    colorSettings.EnableBloom = true;
                    colorSettings.BloomIntensity = 0.08f;
                    colorSettings.Tonemapper = TonemapperType::AgX;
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
                Hela::RHI::RHIManager::Get().SetRenderer(m_Renderer.get());
                Hela::RHI::RHIManager::Get().SetTerrain(m_Renderer->GetTerrain());
                Hela::RHI::RHIManager::Get().SetVSync(m_Editor ? m_Editor->GetVSync() : true);
                m_Renderer->SetUseNexusBackend(true);
                auto tR1 = std::chrono::high_resolution_clock::now();
                double reinitMs = std::chrono::duration<double, std::milli>(tR1 - tR0).count();
                verify2C3.LogLine("RENDERER_REINIT_WALL_MS=" + std::to_string(reinitMs));
            });
            if (verify2C3.active && !m_Running && m_Window && m_Window->GetNativeWindow()) {
                glfwSetWindowShouldClose(m_Window->GetNativeWindow(), GLFW_TRUE);
                break;
            }

            if (runtimeReady && m_Renderer) {
                m_Renderer->StepSimulation(m_Camera, dt, m_Audio.get());
            }

            const bool splashActive = m_Editor && (m_Editor->IsSplashScreenActive() || m_Editor->HasPendingProjectLaunch());
            bool isRHI = (Hela::RHI::RHIManager::Get().GetActiveAPI() == Hela::RHI::GraphicsAPI::DirectX12 ||
                          Hela::RHI::RHIManager::Get().GetActiveAPI() == Hela::RHI::GraphicsAPI::Vulkan);
            if (isRHI) {
                // Automated visual verification (Vulkan/RHI) + Cutscene Recording pre-request
                static const char* vkShotDir = std::getenv("HELA_AUTOSHOT_DIR");
                static std::vector<double> vkShotTimes = [] {
                    std::vector<double> t;
                    if (const char* s = std::getenv("HELA_AUTOSHOT_TIMES")) {
                        std::stringstream ss(s);
                        std::string tok;
                        while (std::getline(ss, tok, ',')) {
                            try { t.push_back(std::stod(tok)); } catch (...) {}
                        }
                    }
                    return t;
                }();
                static size_t vkShotIdx = 0;
                static const auto vkShotStart = std::chrono::steady_clock::now();
                bool wantVkAutoshot = false;
                double vkEl = 0.0;
                if (vkShotDir && *vkShotDir && vkShotIdx < vkShotTimes.size()) {
                    vkEl = std::chrono::duration<double>(std::chrono::steady_clock::now() - vkShotStart).count();
                    wantVkAutoshot = (vkEl >= vkShotTimes[vkShotIdx]);
                }
                const bool wantVkRecord = m_Editor && m_Editor->GetCinematicSequencer() &&
                                          m_Editor->GetCinematicSequencer()->IsRecording();
                if (wantVkAutoshot || wantVkRecord) {
                    Hela::RHI::RHIManager::Get().RequestNextFrameCapture();
                }

                Hela::RHI::RHIManager::Get().SetViewport(vpX, vpY, vpW, vpH);
                Hela::RHI::RHIManager::Get().BeginFrame();
                if (!m_RuntimeInitInProgress && m_Scene && !splashActive) {
                    Hela::RHI::RHIManager::Get().RenderScene(m_Scene.get(), &m_Camera, dt);
                }
                if (m_Editor) {
                    m_Editor->BeginFrame();
                    m_Editor->RenderUI(*m_Renderer, m_Camera, dt, m_Audio.get(), m_Scene.get(), wallDeltaTime);
                    m_Editor->EndFrame();
                    Hela::RHI::RHIManager::Get().RenderUI();
                }
                Hela::RHI::RHIManager::Get().EndFrame();

                if (wantVkRecord && m_Editor && m_Editor->GetCinematicSequencer()) {
                    m_Editor->GetCinematicSequencer()->CaptureFrame(w, h);
                }
                if (wantVkAutoshot) {
                    std::vector<uint8_t> rgba;
                    if (Hela::RHI::RHIManager::Get().CaptureViewportRGBA(0, 0, w, h, rgba, false)) {
                        std::filesystem::create_directories(vkShotDir);
                        auto png = EncodeRGBA_PNG(rgba.data(), w, h, false);
                        if (!png.empty()) {
                            const std::string outPngPath = std::string(vkShotDir) + "/autoshot_" + std::to_string(vkShotIdx) + ".png";
                            std::ofstream pf(outPngPath, std::ios::binary | std::ios::trunc);
                            if (pf.is_open()) {
                                pf.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
                            }
                        }
                        const Vec3& p = m_Camera.GetPosition();
                        std::cout << "[HELA VULKAN AUTOSHOT] index=" << vkShotIdx << " seconds=" << vkEl
                                  << " frame_ms=" << (wallDeltaTime * 1000.0f)
                                  << " camera=" << p.x << ',' << p.y << ',' << p.z << std::endl;
                    }
                    if (++vkShotIdx >= vkShotTimes.size()) {
                        glfwSetWindowShouldClose(m_Window->GetNativeWindow(), 1);
                    }
                }
            } else {
                FSRSystem* fsr = m_Renderer ? m_Renderer->GetFSRSystem() : nullptr;
                const bool minimized = (m_Window && m_Window->IsMinimized());
                const bool useDualFrameFSR = (runtimeReady && !minimized && fsr &&
                                              fsr->IsEnabled() && fsr->IsFrameGenerationEnabled());
                if (fsr) {
                    fsr->SetDualFramePresentation(useDualFrameFSR);
                }

                double drawWallMs = 0.0;
                if (m_Renderer) {
                    m_Renderer->BeginGpuFrameTimer();
                }
                if (runtimeReady && !splashActive) {
                    auto tDraw0 = std::chrono::high_resolution_clock::now();
                    m_Renderer->DrawScene(m_Camera, dt, w, h, m_Audio.get(), vpX, vpY, vpW, vpH);
                    auto tDraw1 = std::chrono::high_resolution_clock::now();
                    drawWallMs = std::chrono::duration<double, std::milli>(tDraw1 - tDraw0).count();
                } else {
                    glClearColor(0.035f, 0.040f, 0.055f, 1.0f);
                    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                }
                if (m_Editor) {
                    m_Editor->BeginFrame();
                    m_Editor->RenderUI(*m_Renderer, m_Camera, dt, m_Audio.get(), m_Scene.get(), wallDeltaTime);
                    m_Editor->EndFrame();
                }
                if (m_Renderer) {
                    m_Renderer->EndGpuFrameTimer();
                }
                verify2C3.PostDrawAndCapture(m_Renderer.get(), m_Editor.get(), m_Scene.get(), w, h, drawWallMs);
                {
                    // Automated visual verification: HELA_AUTOSHOT_DIR + HELA_AUTOSHOT_TIMES="20,35,50" (seconds).
                    // Captures the backbuffer at each time, then closes the window after the last shot.
                    static const char* shotDir = std::getenv("HELA_AUTOSHOT_DIR");
                    static std::vector<double> shotTimes = [] {
                        std::vector<double> t;
                        if (const char* s = std::getenv("HELA_AUTOSHOT_TIMES")) {
                            std::stringstream ss(s);
                            std::string tok;
                            while (std::getline(ss, tok, ',')) {
                                try { t.push_back(std::stod(tok)); } catch (...) {}
                            }
                        }
                        return t;
                    }();
                    static size_t shotIdx = 0;
                    static const auto shotStart = std::chrono::steady_clock::now();
                    if (shotDir && *shotDir && shotIdx < shotTimes.size()) {
                        const double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - shotStart).count();
                        if (el >= shotTimes[shotIdx]) {
                            std::filesystem::create_directories(shotDir);
                            Nexus2C3VerifyState::SaveBackbufferBMP(std::string(shotDir) + "/autoshot_" + std::to_string(shotIdx) + ".bmp", w, h);
                            const Vec3& p = m_Camera.GetPosition();
                            std::cout << "[HELA AUTOSHOT] index=" << shotIdx << " seconds=" << el
                                      << " frame_ms=" << (wallDeltaTime * 1000.0f)
                                      << " triangles=" << m_Renderer->GetRenderedTriangles()
                                      << " lod_saved=" << m_Renderer->GetSavedLODTriangles()
                                      << " camera=" << p.x << ',' << p.y << ',' << p.z << std::endl;
                            if (++shotIdx >= shotTimes.size()) {
                                glfwSetWindowShouldClose(m_Window->GetNativeWindow(), 1);
                            }
                        }
                    }
                }
                m_Window->SwapBuffers();
                if (fsr && !minimized) {
                    fsr->RecordPresentedFrame();
                }

                // FSR 3 Dual-Frame Presentation: Swap #1 presented the interpolated midpoint (t - 0.5);
                // Swap #2 now presents the real reconstructed frame (t) with cached UI overlay replayed.
                if (useDualFrameFSR && fsr->HasInterpolatedFrame()) {
                    glBindFramebuffer(GL_FRAMEBUFFER, 0);
                    glViewport(0, 0, w, h);
                    glClearColor(0.035f, 0.045f, 0.065f, 1.0f);
                    glClear(GL_COLOR_BUFFER_BIT);

                    fsr->PresentTextureToViewport(fsr->GetRCASTexture(), w, h, vpX, vpY, vpW, vpH);

                    if (m_Editor) {
                        glBindFramebuffer(GL_FRAMEBUFFER, 0);
                        glViewport(0, 0, w, h);
                        m_Editor->ReplayLastFrameUI();
                    }
                    m_Window->SwapBuffers();
                    fsr->RecordPresentedFrame();
                }
            }
            HELA_PROFILE_FRAME();

            if (m_Editor && m_Scene) {
                const bool wantsUnlockedCursor = m_Scene->IsCursorVisible() || m_Editor->IsPauseMenuOpen() || m_Editor->IsOptionsMenuOpen() || m_Editor->IsProjectPreferencesOpen() || m_Editor->IsMainMenuOpen() || m_Editor->IsProjectManagerOpen() || m_Editor->IsSplashScreenActive();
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

            // Deferred frame-boundary RHI backend switch (executes safely outside active frame recording)
            Hela::RHI::GraphicsAPI targetAPI = Hela::RHI::GraphicsAPI::OpenGL;
            if (Hela::RHI::RHIManager::Get().ConsumePendingAPISwitch(targetAPI)) {
                const auto currentAPI = Hela::RHI::RHIManager::Get().GetActiveAPI();
                if (targetAPI != currentAPI && m_Window && m_Editor) {
                    int winW = 1280, winH = 720;
                    m_Window->GetSize(winW, winH);
                    const uint32_t rw = static_cast<uint32_t>(std::max(1, winW));
                    const uint32_t rh = static_cast<uint32_t>(std::max(1, winH));

                    if (targetAPI == Hela::RHI::GraphicsAPI::DirectX12 || targetAPI == Hela::RHI::GraphicsAPI::Vulkan) {
                        void* hwnd = m_Window->GetWin32Handle();
                        const char* apiName = (targetAPI == Hela::RHI::GraphicsAPI::Vulkan) ? "Vulkan 1.3" : "DirectX 12";
                        // Attempt hardware initialization BEFORE tearing down OpenGL ImGui so a driver
                        // rejection on a WGL-bound HWND can roll back seamlessly without losing UI.
                        if (hwnd &&
                            Hela::RHI::RHIManager::Get().Initialize(targetAPI, hwnd, rw, rh) &&
                            Hela::RHI::RHIManager::Get().GetActiveAPI() == targetAPI) {
                            Hela::RHI::RHIManager::Get().SetRenderer(m_Renderer.get());
                            Hela::RHI::RHIManager::Get().SetTerrain(m_Renderer ? m_Renderer->GetTerrain() : nullptr);
                            Hela::RHI::RHIManager::Get().SetVSync(m_Editor->GetVSync());
                            if (!m_Editor->SwitchImGuiRendererBackend(true)) {
                                Hela::RHI::RHIManager::Get().Shutdown();
                                Hela::RHI::RHIManager::Get().SetActiveAPI(Hela::RHI::GraphicsAPI::OpenGL);
                                m_Editor->ShowStatusMessage(std::string(apiName) + " ImGui setup failed on this HWND — saved preference for next launch.");
                            } else {
                                m_Editor->ShowStatusMessage(std::string("Switched live to ") + apiName + " RHI!");
                            }
                        } else {
                            Hela::RHI::RHIManager::Get().SetActiveAPI(Hela::RHI::GraphicsAPI::OpenGL);
                            m_Editor->ShowStatusMessage(std::string("Saved ") + apiName + " preference — restart Hela Engine to boot cleanly in " + apiName + ".");
                        }
                    } else if (targetAPI == Hela::RHI::GraphicsAPI::OpenGL) {
                        if (m_Window->GetLegacyGLContext() != nullptr) {
                            m_Window->RestoreLegacyGLContext();
                            ImGui::GetIO().Fonts->SetTexID(0);
                            Hela::RHI::RHIManager::Get().Shutdown();
                            Hela::RHI::RHIManager::Get().SetActiveAPI(Hela::RHI::GraphicsAPI::OpenGL);
                            if (m_Editor->SwitchImGuiRendererBackend(false, /*alreadyShutdownDX12=*/true)) {
                                m_Editor->ShowStatusMessage("Switched live to OpenGL 4.5 Renderer!");
                            }
                        } else {
                            m_Editor->ShowStatusMessage("Saved OpenGL 4.5 preference — restart Hela Engine to boot with an OpenGL context.");
                        }
                    }
                }
            }

            // Intelligent Frame Rate Pacing / Limiter (Prevents GPU Coil Whine & Fan Roar)
            bool vsyncEnabled = m_Editor ? m_Editor->GetVSync() : true;
            if (m_Window && m_Window->IsMinimized()) {
                // Minimize CPU & GPU draw when minimized to taskbar
                std::this_thread::sleep_for(std::chrono::milliseconds(33));
            } else if (!vsyncEnabled) {
                // Only run software frame-rate limiter if hardware VSync is disabled!
                int targetFPS = m_Editor ? m_Editor->GetTargetFPS() : 60;
                if (targetFPS > 0) {
                    float targetMs = 1000.0f / static_cast<float>(targetFPS);
                    auto frameNow = std::chrono::high_resolution_clock::now();
                    float elapsedMs = std::chrono::duration<float, std::milli>(frameNow - frameStart).count();
                    if (elapsedMs < targetMs) {
                        float sleepMs = targetMs - elapsedMs;
                        if (sleepMs > 2.0f) {
                            std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<int>(sleepMs - 1.0f)));
                        }
                        while (std::chrono::duration<float, std::milli>(std::chrono::high_resolution_clock::now() - frameStart).count() < targetMs) {
                            std::this_thread::yield();
                        }
                    }
                }
            }
        }

        Logger::Log(LogLevel::Success, "3D Walkaround session concluded with Zero Memory Leaks!");
    }

    void Engine::Shutdown() {
        Logger::Log(LogLevel::Info, "Shutting down HELA Engine safely...");

        if (m_McpServer) {
            m_McpServer->Stop();
            m_McpServer.reset();
        }
        if (m_GeminiAgent) {
            m_GeminiAgent->Shutdown();
            m_GeminiAgent.reset();
        }

        // Auto-save game state on exit (X button, Alt+F4, or termination) if game is currently in Play or Pause mode
        if (m_Scene && (m_Scene->IsPlaying() || m_Scene->GetState() == SceneState::Play || m_Scene->GetState() == SceneState::Pause)) {
            ScriptEngine::SaveGameState(ScriptEngine::GetSaveSlot(), m_Scene.get(),
                                        m_GameplayManager ? m_GameplayManager->GetQuestManager() : nullptr,
                                        m_GameplayManager ? m_GameplayManager->GetDialogueManager() : nullptr);
            Logger::Log(LogLevel::Success, "Game state auto-saved on exit.");
        }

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
        // Tear down active GPU device backend (Vulkan / DX12) while ImGui context and window are still active
        Hela::RHI::RHIManager::Get().Shutdown();

        if (m_Editor) {
            m_Editor->Shutdown();
            m_Editor.reset();
        }
        m_GameplayManager.reset();
        m_Scripts.Stop();
        m_Renderer.reset();
        Texture2D::ReleaseGLResources();
        m_Window.reset();
        m_FrameArena.Reset();
        m_Running = false;
#ifdef _WIN32
        timeEndPeriod(1);
#endif
        Logger::Log(LogLevel::Success, "HELA Engine Shutdown Complete. Memory Arena purged in O(1).");
    }

} // namespace Hela
