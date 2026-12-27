#include "RealityForge.h"
#include "VideoDecoder.h"
#include "VisualOdometry.h"
#include "DepthEstimator.h"
#include "SurfelFusion.h"
#include "../Network/HttpUtility.h"
#include "../Core/Log.h"

#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <cmath>
#include <algorithm>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace Hela::RealityForge {

namespace fs = std::filesystem;

namespace {

bool SaveBMP(const std::string& path, const RealityImage& img) {
    if (!img.IsValid()) return false;
    const uint32_t w = static_cast<uint32_t>(img.Width);
    const uint32_t h = static_cast<uint32_t>(img.Height);
    const uint32_t rowStride = (w * 3 + 3) & ~3u;
    const uint32_t pixelBytes = rowStride * h;
    const uint32_t fileSize = 54 + pixelBytes;

    std::ofstream f(path, std::ios::binary);
    if (!f.is_open()) return false;

    uint8_t hdr[54]{};
    hdr[0] = 'B'; hdr[1] = 'M';
    std::memcpy(hdr + 2, &fileSize, 4);
    uint32_t dataOff = 54;
    std::memcpy(hdr + 10, &dataOff, 4);
    uint32_t dibSize = 40;
    std::memcpy(hdr + 14, &dibSize, 4);
    std::memcpy(hdr + 18, &w, 4);
    std::memcpy(hdr + 22, &h, 4);
    uint16_t planes = 1, bpp = 24;
    std::memcpy(hdr + 26, &planes, 2);
    std::memcpy(hdr + 28, &bpp, 2);
    std::memcpy(hdr + 34, &pixelBytes, 4);
    f.write(reinterpret_cast<const char*>(hdr), 54);

    std::vector<uint8_t> rowBuf(rowStride, 0);
    for (int y = img.Height - 1; y >= 0; --y) {
        const uint8_t* src = img.RGB.data() + static_cast<size_t>(y) * img.Width * 3;
        for (int x = 0; x < img.Width; ++x) {
            rowBuf[x * 3 + 0] = src[x * 3 + 2]; // B
            rowBuf[x * 3 + 1] = src[x * 3 + 1]; // G
            rowBuf[x * 3 + 2] = src[x * 3 + 0]; // R
        }
        f.write(reinterpret_cast<const char*>(rowBuf.data()), rowStride);
    }
    return f.good();
}

} // namespace

RealityForgePipeline::~RealityForgePipeline() {
    Cancel();
}

void RealityForgePipeline::JoinWorker() {
    if (m_Worker.joinable()) {
        m_Worker.join();
    }
}

void RealityForgePipeline::Cancel() {
    m_Cancel.store(true);
    JoinWorker();
    m_Busy.store(false);
}

DepthBackendStatus RealityForgePipeline::QueryBackendStatus() {
    return DepthEstimator::ProbeHardwareAndModels();
}

bool RealityForgePipeline::ConsumeResult(RealityReconstructionResult& outResult) {
    std::lock_guard<std::mutex> lock(m_ResultMutex);
    if (!m_HasResult) return false;
    outResult = std::move(m_LastResult);
    m_HasResult = false;
    return true;
}

RealityReconstructionResult RealityForgePipeline::RunCaptureSync(const RealityCaptureConfig& config,
                                                                 RealityProgressTracker* tracker,
                                                                 const std::atomic<bool>* cancelFlag) {
    using Clock = std::chrono::high_resolution_clock;
    auto tStart = Clock::now();
    auto elapsedSec = [&]() -> double {
        return std::chrono::duration<double>(Clock::now() - tStart).count();
    };

    RealityReconstructionResult result;
    result.OutputPLYPath = config.OutputPLYPath;

    // -------------------------------------------------------------------------
    // Stage 1: Frame Extraction & Blur Rejection (0.00 -> 0.20)
    // -------------------------------------------------------------------------
    if (tracker) tracker->Update(0.02f, "Stage 1/5: Decoding Video", "Extracting sharpest keyframes...", 0, 0, 0, elapsedSec());

    std::vector<RealityKeyframe> keyframes;
    std::string decodeErr;
    bool decodedOk = VideoDecoder::ExtractKeyframes(config, keyframes, decodeErr, cancelFlag,
        [&](float frac, int count, const RealityKeyframe& latest) {
            if (tracker) {
                tracker->Update(0.02f + 0.18f * frac, "Stage 1/5: Decoding Video",
                                "Selected crisp keyframe #" + std::to_string(count),
                                count, 0, 0, elapsedSec());
                if (count % 3 == 1 && latest.WorkRGB.IsValid()) {
                    tracker->SetPreviewImages(latest.WorkRGB.Width, latest.WorkRGB.Height, latest.WorkRGB.RGB, {});
                }
            }
        });

    if (!decodedOk || keyframes.size() < 2) {
        result.ErrorMessage = decodeErr.empty() ? "Video decoding failed." : decodeErr;
        if (tracker) tracker->Finish(false, result.ErrorMessage, elapsedSec());
        return result;
    }

    result.KeyframesUsed = static_cast<int>(keyframes.size());

    // -------------------------------------------------------------------------
    // Stage 2: Visual Odometry & Sparse Landmark Triangulation (0.20 -> 0.40)
    // -------------------------------------------------------------------------
    if (tracker) tracker->Update(0.22f, "Stage 2/5: Camera Tracking", "Tracking optical flow & solving 6-DOF poses...",
                                 result.KeyframesUsed, 0, 0, elapsedSec());

    VisualOdometryOutput vo;
    if (!VisualOdometry::EstimateTrajectory(keyframes, vo, cancelFlag,
            [&](float frac, int lmCount) {
                if (tracker) {
                    tracker->Update(0.20f + 0.20f * frac, "Stage 2/5: Camera Tracking",
                                    "Tracked " + std::to_string(lmCount) + " sparse 3D landmarks",
                                    result.KeyframesUsed, lmCount, 0, elapsedSec());
                }
            })) {
        result.ErrorMessage = (cancelFlag && cancelFlag->load()) ? "Cancelled by user." : "Camera pose tracking failed.";
        if (tracker) tracker->Finish(false, result.ErrorMessage, elapsedSec());
        return result;
    }

    result.SparseLandmarks = static_cast<int>(vo.Landmarks.size());

    // -------------------------------------------------------------------------
    // Stage 3: Depth Estimation & Metric Scale Calibration (0.40 -> 0.72)
    // -------------------------------------------------------------------------
    DepthEstimator depthEst;
    depthEst.Initialize(config.UseAIDepthIfAvailable);
    result.BackendUsed = depthEst.GetStatus().Description;

    if (tracker) {
        tracker->SetBackendInfo(result.BackendUsed);
        tracker->Update(0.42f, "Stage 3/5: 3D Depth Reconstruction", result.BackendUsed,
                        result.KeyframesUsed, result.SparseLandmarks, 0, elapsedSec());
    }

    if (!depthEst.EstimateKeyframesDepth(keyframes, vo, cancelFlag,
            [&](float frac, const RealityKeyframe& latest) {
                if (tracker) {
                    tracker->Update(0.40f + 0.32f * frac, "Stage 3/5: 3D Depth Reconstruction",
                                    "Calibrating depth & edges (" + std::to_string(latest.Index + 1) + "/" + std::to_string(keyframes.size()) + ")",
                                    result.KeyframesUsed, result.SparseLandmarks, 0, elapsedSec());
                    if ((latest.Index % 2 == 0 || latest.Index + 1 == static_cast<int>(keyframes.size())) && latest.WorkRGB.IsValid()) {
                        auto colorDepth = VideoDecoder::ColorizeDepthMap(latest.DepthMap, latest.WorkRGB.Width, latest.WorkRGB.Height);
                        tracker->SetPreviewImages(latest.WorkRGB.Width, latest.WorkRGB.Height, latest.WorkRGB.RGB, colorDepth);
                    }
                }
            })) {
        result.ErrorMessage = (cancelFlag && cancelFlag->load()) ? "Cancelled by user." : "Depth estimation failed.";
        if (tracker) tracker->Finish(false, result.ErrorMessage, elapsedSec());
        return result;
    }

    // -------------------------------------------------------------------------
    // Stage 4: ICP Alignment, Surfel Fusion & Space Carving (0.72 -> 0.90)
    // -------------------------------------------------------------------------
    if (tracker) tracker->Update(0.74f, "Stage 4/5: Surfel Fusion & Carving", "Aligning surfaces & removing ghost artifacts...",
                                 result.KeyframesUsed, result.SparseLandmarks, 0, elapsedSec());

    std::vector<RealitySurfel> surfels;
    if (!SurfelFusion::FuseKeyframes(keyframes, config, surfels, cancelFlag,
            [&](float frac, size_t count) {
                if (tracker) {
                    tracker->Update(0.72f + 0.18f * frac, "Stage 4/5: Surfel Fusion & Carving",
                                    "Fused " + std::to_string(count) + " photoreal surfels",
                                    result.KeyframesUsed, result.SparseLandmarks, count, elapsedSec());
                }
            })) {
        result.ErrorMessage = (cancelFlag && cancelFlag->load()) ? "Cancelled by user." : "Surfel fusion produced no geometry.";
        if (tracker) tracker->Finish(false, result.ErrorMessage, elapsedSec());
        return result;
    }

    // -------------------------------------------------------------------------
    // Stage 5: NEXUS PLY Export & Real 3D Jolt Collision Baking (0.90 -> 1.00)
    // -------------------------------------------------------------------------
    if (tracker) tracker->Update(0.92f, "Stage 5/5: Baking 3DGS PLY & Jolt Colliders",
                                 "Exporting oriented anisotropic Gaussians...",
                                 result.KeyframesUsed, result.SparseLandmarks, surfels.size(), elapsedSec());

    if (!SurfelFusion::BuildGaussianModelAndExportPLY(surfels, config.OutputPLYPath, result.PreviewModel)) {
        result.ErrorMessage = "Failed to export reconstructed .ply to: " + config.OutputPLYPath;
        if (tracker) tracker->Finish(false, result.ErrorMessage, elapsedSec());
        return result;
    }

    if (config.GenerateCollisionMesh) {
        result.CollisionBoxes = SurfelFusion::ExtractCollisionAABBs(surfels, 0.35f);
        if (!result.CollisionBoxes.empty()) {
            std::string hcolPath = config.OutputPLYPath + ".hcol";
            if (SurfelFusion::SaveCollisionMeta(hcolPath, result.CollisionBoxes)) {
                result.OutputColliderPath = hcolPath;
            }
        }
    }

    result.TotalSplats = surfels.size();
    result.ProcessingTimeSec = elapsedSec();
    result.Success = true;

    if (tracker) {
        tracker->Update(1.0f, "Completed", "Built " + std::to_string(result.TotalSplats) + " photoreal splats + " +
                        std::to_string(result.CollisionBoxes.size()) + " Jolt colliders!",
                        result.KeyframesUsed, result.SparseLandmarks, result.TotalSplats, result.ProcessingTimeSec);
        tracker->Finish(true, "3D World ready: " + config.OutputPLYPath, result.ProcessingTimeSec);
    }

    Logger::Log(LogLevel::Success, "[RealityForge] Reconstructed " + std::to_string(result.TotalSplats) +
                " splats (" + std::to_string(result.CollisionBoxes.size()) + " colliders) in " +
                std::to_string(result.ProcessingTimeSec) + "s -> " + config.OutputPLYPath);
    return result;
}

bool RealityForgePipeline::StartCaptureAsync(const RealityCaptureConfig& config) {
    if (m_Busy.load()) return false;
    JoinWorker();

    m_Cancel.store(false);
    m_Busy.store(true);
    m_Tracker.Reset();
    {
        std::lock_guard<std::mutex> lock(m_ResultMutex);
        m_HasResult = false;
    }

    m_Worker = std::thread([this, config]() {
        RealityReconstructionResult res = RunCaptureSync(config, &m_Tracker, &m_Cancel);
        {
            std::lock_guard<std::mutex> lock(m_ResultMutex);
            m_LastResult = std::move(res);
            m_HasResult = true;
        }
        m_Busy.store(false);
    });
    return true;
}

bool RealityForgePipeline::StartAIDepthPackSetupAsync() {
    if (m_Busy.load()) return false;
    JoinWorker();

    m_Cancel.store(false);
    m_Busy.store(true);
    m_Tracker.Reset();

    m_Worker = std::thread([this]() {
        auto tStart = std::chrono::high_resolution_clock::now();
        auto elapsedSec = [&]() -> double {
            return std::chrono::duration<double>(std::chrono::high_resolution_clock::now() - tStart).count();
        };

        std::error_code ec;
        fs::create_directories("assets/ai/depth_anything_v2_vits", ec);

        // Step 1: Download DirectML ONNX Runtime NuGet package (~15.8 MB) & extract win-x64 onnxruntime.dll
        if (!fs::exists("assets/ai/onnxruntime.dll", ec)) {
            m_Tracker.Update(0.10f, "AI Setup 1/3", "Downloading Microsoft.ML.OnnxRuntime.DirectML (15.8 MB)...",
                             -1, -1, 0, elapsedSec());
            const std::string nupkgPath = "assets/ai/dml_temp.nupkg";
            const std::string nupkgUrl = "https://api.nuget.org/v3-flatcontainer/microsoft.ml.onnxruntime.directml/1.20.1/microsoft.ml.onnxruntime.directml.1.20.1.nupkg";
            if (!HttpUtility::HttpDownloadFile(nupkgUrl, nupkgPath)) {
                m_Tracker.Finish(false, "Failed to download ONNX Runtime DirectML package from NuGet.", elapsedSec());
                m_Busy.store(false);
                return;
            }

            m_Tracker.Update(0.32f, "AI Setup 1/3", "Extracting DirectML onnxruntime.dll...",
                             -1, -1, 0, elapsedSec());
#ifdef _WIN32
            std::string cmd = "tar.exe -xf \"" + nupkgPath + "\" -C \"assets/ai\" runtimes/win-x64/native/onnxruntime.dll";
            STARTUPINFOA si{};
            si.cb = sizeof(si);
            si.dwFlags = STARTF_USESHOWWINDOW;
            si.wShowWindow = SW_HIDE;
            PROCESS_INFORMATION pi{};
            if (CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
                WaitForSingleObject(pi.hProcess, 60000);
                CloseHandle(pi.hProcess);
                CloseHandle(pi.hThread);
            }
            fs::path extracted = "assets/ai/runtimes/win-x64/native/onnxruntime.dll";
            if (fs::exists(extracted, ec)) {
                fs::rename(extracted, "assets/ai/onnxruntime.dll", ec);
                fs::remove_all("assets/ai/runtimes", ec);
            }
#endif
            fs::remove(nupkgPath, ec);
        }

        if (m_Cancel.load()) {
            m_Tracker.Finish(false, "Cancelled by user.", elapsedSec());
            m_Busy.store(false);
            return;
        }

        // Step 2: Download Depth-Anything-V2-Small model graph (127 KB)
        if (!fs::exists("assets/ai/depth_anything_v2_vits/model.onnx", ec)) {
            m_Tracker.Update(0.45f, "AI Setup 2/3", "Downloading Depth-Anything-V2-Small graph...",
                             -1, -1, 0, elapsedSec());
            const std::string graphUrl = "https://huggingface.co/onnx-community/depth-anything-v2-small-ONNX/resolve/main/onnx/model.onnx";
            if (!HttpUtility::HttpDownloadFile(graphUrl, "assets/ai/depth_anything_v2_vits/model.onnx")) {
                m_Tracker.Finish(false, "Failed to download Depth-Anything-V2 model.onnx.", elapsedSec());
                m_Busy.store(false);
                return;
            }
        }

        if (m_Cancel.load()) {
            m_Tracker.Finish(false, "Cancelled by user.", elapsedSec());
            m_Busy.store(false);
            return;
        }

        // Step 3: Download Depth-Anything-V2-Small weights (98.8 MB)
        if (!fs::exists("assets/ai/depth_anything_v2_vits/model.onnx_data", ec)) {
            m_Tracker.Update(0.60f, "AI Setup 3/3", "Downloading Depth-Anything-V2 neural weights (~98 MB)...",
                             -1, -1, 0, elapsedSec());
            const std::string dataUrl = "https://huggingface.co/onnx-community/depth-anything-v2-small-ONNX/resolve/main/onnx/model.onnx_data";
            if (!HttpUtility::HttpDownloadFile(dataUrl, "assets/ai/depth_anything_v2_vits/model.onnx_data")) {
                m_Tracker.Finish(false, "Failed to download Depth-Anything-V2 model.onnx_data.", elapsedSec());
                m_Busy.store(false);
                return;
            }
        }

        auto status = DepthEstimator::ProbeHardwareAndModels();
        m_Tracker.SetBackendInfo(status.Description);
        m_Tracker.Finish(status.OnnxDllFound && status.ModelFileFound,
                         status.DirectMLEnabled ? "DirectML RX 580 Neural AI Pack Ready!" : status.Description,
                         elapsedSec());
        m_Busy.store(false);
    });
    return true;
}

bool RealityForgePipeline::GenerateSyntheticRoomSequence(const std::string& outputDir,
                                                         int frameCount, int width, int height) {
    if (frameCount < 2 || width < 64 || height < 64) return false;
    std::error_code ec;
    fs::create_directories(outputDir, ec);

    const CameraIntrinsics K = CameraIntrinsics::FromFov(width, height, 68.0f);

    // Raycast a crisp multi-view synthetic courtyard: checkered stone floor (y=0.9), painted back wall (z=4.2),
    // side brick wall (x=-1.6), and textured hero pillar in center!
    for (int f = 0; f < frameCount; ++f) {
        float t = static_cast<float>(f) / static_cast<float>(frameCount - 1);
        // Smooth lateral dolly + slight yaw arc around center pillar
        CameraPose pose;
        pose.Position = {-0.65f + 1.30f * t, -0.05f, 0.25f * std::sin(t * 3.14159f)};
        float yaw = 0.22f * (0.5f - t);
        pose.Rotation = Quat::FromAxisAngle({0.0f, 1.0f, 0.0f}, yaw);

        RealityImage img;
        img.Width = width;
        img.Height = height;
        img.RGB.resize(static_cast<size_t>(width) * height * 3);

        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                Vec3 rayCam{(static_cast<float>(x) - K.cx) / K.fx, (static_cast<float>(y) - K.cy) / K.fy, 1.0f};
                Vec3 dir = pose.CamToWorldDir(rayCam).Normalized();
                Vec3 orig = pose.Position;

                float bestT = 1e9f;
                Vec3 col = {0.42f, 0.62f, 0.88f}; // Sky gradient default
                col.y = std::clamp(0.75f - 0.5f * (-dir.y), 0.35f, 0.88f);

                // 1. Floor plane in OpenCV (+Y is down -> floor at y = +0.90)
                if (dir.y > 0.01f) {
                    float tHit = (0.90f - orig.y) / dir.y;
                    if (tHit > 0.1f && tHit < bestT) {
                        bestT = tHit;
                        Vec3 p = orig + dir * tHit;
                        // High-frequency textured stone tiles (great for optical flow & stereo tracking!)
                        int checker = (static_cast<int>(std::floor(p.x * 3.5f)) + static_cast<int>(std::floor(p.z * 3.5f))) & 1;
                        float grain = 0.08f * std::sin(p.x * 23.0f) * std::cos(p.z * 21.0f);
                        col = checker
                            ? Vec3(0.74f + grain, 0.70f + grain, 0.62f + grain)
                            : Vec3(0.45f + grain, 0.44f + grain, 0.41f + grain);
                    }
                }

                // 2. Back wall at z = 4.20
                if (dir.z > 0.01f) {
                    float tHit = (4.20f - orig.z) / dir.z;
                    if (tHit > 0.1f && tHit < bestT) {
                        Vec3 p = orig + dir * tHit;
                        if (p.y < 0.90f && p.y > -2.4f && p.x > -3.2f && p.x < 3.2f) {
                            bestT = tHit;
                            int bx = static_cast<int>(std::floor(p.x * 4.0f + (static_cast<int>(std::floor(p.y * 5.0f)) & 1) * 0.5f));
                            int by = static_cast<int>(std::floor(p.y * 5.0f));
                            float mortar = (std::abs(p.y * 5.0f - by - 0.5f) > 0.44f) ? 0.45f : 1.0f;
                            float shade = 0.80f + 0.18f * std::sin(bx * 1.9f + by * 3.1f);
                            col = Vec3(0.68f * shade * mortar, 0.34f * shade * mortar, 0.24f * shade * mortar);
                        }
                    }
                }

                // 3. Textured center pillar AABB [-0.35..0.35, -0.8..0.9, 2.1..2.7]
                float outD = 0.0f;
                if (RayIntersectsAABB(Ray(orig, dir), {-0.35f, -0.80f, 2.10f}, {0.35f, 0.90f, 2.70f}, outD)) {
                    if (outD > 0.1f && outD < bestT) {
                        bestT = outD;
                        Vec3 p = orig + dir * outD;
                        float pattern = 0.65f + 0.35f * std::sin(p.x * 24.0f) * std::sin(p.y * 24.0f) + 0.15f * std::cos(p.z * 19.0f);
                        col = Vec3(0.85f * pattern, 0.72f * pattern, 0.32f * pattern);
                    }
                }

                size_t idx = (static_cast<size_t>(y) * width + x) * 3;
                img.RGB[idx + 0] = static_cast<uint8_t>(std::clamp(col.x * 255.0f, 0.0f, 255.0f));
                img.RGB[idx + 1] = static_cast<uint8_t>(std::clamp(col.y * 255.0f, 0.0f, 255.0f));
                img.RGB[idx + 2] = static_cast<uint8_t>(std::clamp(col.z * 255.0f, 0.0f, 255.0f));
            }
        }

        char fname[64];
        std::snprintf(fname, sizeof(fname), "frame_%03d.bmp", f);
        if (!SaveBMP((fs::path(outputDir) / fname).string(), img)) {
            return false;
        }
    }
    return true;
}

} // namespace Hela::RealityForge
