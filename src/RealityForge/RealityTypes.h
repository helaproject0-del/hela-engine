#pragma once

#include "../Math/HelaMath.h"
#include <vector>
#include <string>
#include <memory>
#include <cstdint>
#include <atomic>
#include <mutex>
#include <algorithm>
#include <cmath>

namespace Hela::NEXUS {
class GaussianModel;
}

namespace Hela::RealityForge {

enum class RealityQualityPreset : int {
    FastPreview = 0,     // 3cm voxels, up to 32 frames (~10-20s)
    Balanced1cm = 1,     // 1.5cm voxels, up to 64 frames, ICP + Space Carving (~25-45s)
    UltraPhotoreal = 2   // 0.8cm voxels, up to 96 frames, full photometric polish (~45-90s)
};

struct RealityCaptureConfig {
    std::string InputPath;                                  // Video (.mp4/.mov/.avi/.wmv) or image folder
    std::string OutputPLYPath = "assets/models/gaussian/reality_scan.ply";

    RealityQualityPreset Quality = RealityQualityPreset::Balanced1cm;
    int TargetKeyframeCount = 56;
    int TrackingWidth = 512;                                // Fast processing grid width
    int TrackingHeight = 384;                               // Fast processing grid height
    int HighResColorMaxWidth = 1280;                        // Crisp full-res color sampling cap
    float EstimatedHorizontalFovDeg = 68.0f;                // Typical smartphone wide camera FOV

    float VoxelSizeMeters = 0.015f;                         // Adaptive spatial hash voxel resolution
    int MinObservationsPerSurfel = 2;                       // Prunes single-frame floating noise
    bool EnableICPAlignment = true;                         // Point-to-Plane ICP frame alignment
    bool EnableSpaceCarving = true;                         // Multi-view visibility pruning
    bool EnableColorPolish = true;                          // Front-facing sharp texture color sampling
    bool GenerateCollisionMesh = true;                      // Builds real 3D Jolt floor + wall AABBs
    bool UseAIDepthIfAvailable = true;                      // Uses DirectML ONNX Depth-Anything-V2 if found
    bool AutoSetupPhysicsForSpawnedActor = true;

    void ApplyPreset(RealityQualityPreset preset) {
        Quality = preset;
        switch (preset) {
            case RealityQualityPreset::FastPreview:
                TargetKeyframeCount = 30;
                TrackingWidth = 384;
                TrackingHeight = 288;
                HighResColorMaxWidth = 960;
                VoxelSizeMeters = 0.030f;
                MinObservationsPerSurfel = 1;
                EnableICPAlignment = true;
                EnableSpaceCarving = false;
                EnableColorPolish = true;
                break;
            case RealityQualityPreset::Balanced1cm:
                TargetKeyframeCount = 56;
                TrackingWidth = 512;
                TrackingHeight = 384;
                HighResColorMaxWidth = 1280;
                VoxelSizeMeters = 0.015f;
                MinObservationsPerSurfel = 2;
                EnableICPAlignment = true;
                EnableSpaceCarving = true;
                EnableColorPolish = true;
                break;
            case RealityQualityPreset::UltraPhotoreal:
                TargetKeyframeCount = 88;
                TrackingWidth = 640;
                TrackingHeight = 480;
                HighResColorMaxWidth = 1920;
                VoxelSizeMeters = 0.008f;
                MinObservationsPerSurfel = 2;
                EnableICPAlignment = true;
                EnableSpaceCarving = true;
                EnableColorPolish = true;
                break;
        }
    }
};

struct RealityImage {
    int Width = 0;
    int Height = 0;
    std::vector<uint8_t> RGB; // Tightly packed RGB8 (3 * Width * Height)

    bool IsValid() const noexcept {
        return Width > 0 && Height > 0 && RGB.size() == static_cast<size_t>(Width) * Height * 3;
    }

    // Bilinear color sample in normalized [0..Width-1, 0..Height-1] coordinates, returning [0..1] RGB
    Vec3 SampleBilinear(float x, float y) const noexcept {
        if (!IsValid()) return {1.0f, 1.0f, 1.0f};
        x = std::clamp(x, 0.0f, static_cast<float>(Width - 1));
        y = std::clamp(y, 0.0f, static_cast<float>(Height - 1));

        int x0 = static_cast<int>(std::floor(x));
        int y0 = static_cast<int>(std::floor(y));
        int x1 = std::min(x0 + 1, Width - 1);
        int y1 = std::min(y0 + 1, Height - 1);
        float fx = x - static_cast<float>(x0);
        float fy = y - static_cast<float>(y0);

        auto fetch = [&](int px, int py) -> Vec3 {
            size_t idx = (static_cast<size_t>(py) * Width + px) * 3;
            constexpr float inv255 = 1.0f / 255.0f;
            return {RGB[idx] * inv255, RGB[idx + 1] * inv255, RGB[idx + 2] * inv255};
        };

        Vec3 c00 = fetch(x0, y0);
        Vec3 c10 = fetch(x1, y0);
        Vec3 c01 = fetch(x0, y1);
        Vec3 c11 = fetch(x1, y1);

        Vec3 top = Vec3::Lerp(c00, c10, fx);
        Vec3 bot = Vec3::Lerp(c01, c11, fx);
        return Vec3::Lerp(top, bot, fy);
    }
};

struct CameraIntrinsics {
    float fx = 500.0f;
    float fy = 500.0f;
    float cx = 256.0f;
    float cy = 192.0f;
    int Width = 512;
    int Height = 384;

    static CameraIntrinsics FromFov(int width, int height, float horizontalFovDeg) noexcept {
        CameraIntrinsics k;
        k.Width = std::max(1, width);
        k.Height = std::max(1, height);
        k.cx = 0.5f * static_cast<float>(k.Width);
        k.cy = 0.5f * static_cast<float>(k.Height);
        float fovRad = ToRadians(std::clamp(horizontalFovDeg, 25.0f, 120.0f));
        k.fx = (0.5f * static_cast<float>(k.Width)) / std::tan(fovRad * 0.5f);
        k.fy = k.fx;
        return k;
    }

    // Scale intrinsics cleanly when projecting between tracking resolution and full-res RGB
    CameraIntrinsics ScaledTo(int targetW, int targetH) const noexcept {
        if (Width <= 0 || Height <= 0) return *this;
        float sx = static_cast<float>(targetW) / static_cast<float>(Width);
        float sy = static_cast<float>(targetH) / static_cast<float>(Height);
        return {fx * sx, fy * sy, cx * sx, cy * sy, targetW, targetH};
    }

    Vec2 Project(const Vec3& camPoint) const noexcept {
        float invZ = 1.0f / std::max(camPoint.z, 1e-4f);
        return {fx * camPoint.x * invZ + cx, fy * camPoint.y * invZ + cy};
    }

    Vec3 Unproject(float u, float v, float depth) const noexcept {
        return {(u - cx) * depth / fx, (v - cy) * depth / fy, depth};
    }
};

// Camera pose in OpenCV camera convention (+X Right, +Y Down, +Z Forward)
// CamToWorld maps camera-space point P_cam -> world point P_world = Rotation.Rotate(P_cam) + Position
struct CameraPose {
    Quat Rotation = Quat::Identity(); // Cam-to-World orientation
    Vec3 Position = {0.0f, 0.0f, 0.0f}; // Camera center in World space

    Vec3 CamToWorldPoint(const Vec3& pCam) const noexcept {
        return Rotation.Rotate(pCam) + Position;
    }

    Vec3 CamToWorldDir(const Vec3& dCam) const noexcept {
        return Rotation.Rotate(dCam);
    }

    Vec3 WorldToCamPoint(const Vec3& pWorld) const noexcept {
        return Rotation.Conjugate().Rotate(pWorld - Position);
    }

    Vec3 WorldToCamDir(const Vec3& dWorld) const noexcept {
        return Rotation.Conjugate().Rotate(dWorld);
    }
};

struct RealityKeyframe {
    int Index = 0;
    double TimestampSec = 0.0;
    float SharpnessScore = 0.0f;

    RealityImage HighResRGB;             // Sharp full/720p color image for final texture polish
    RealityImage WorkRGB;                // Tracking resolution RGB image
    std::vector<float> WorkGray;         // Tracking resolution [0..255] float luminance

    CameraPose Pose;                     // Estimated pose in OpenCV world space
    CameraIntrinsics Intrinsics;         // Tracking-res intrinsics

    std::vector<float> DepthMap;         // Metric depth Z in meters (TrackingWidth * TrackingHeight)
    std::vector<float> ConfidenceMap;    // Per-pixel confidence [0..1]
    std::vector<Vec3> NormalMap;         // Camera-space surface normals
    bool HasValidPose = false;
    bool HasValidDepth = false;
};

struct RealitySurfel {
    Vec3 Position = {0.0f, 0.0f, 0.0f};
    Vec3 Normal = {0.0f, 0.0f, -1.0f};
    Vec3 ColorSum = {0.0f, 0.0f, 0.0f};
    Vec3 BestViewColor = {1.0f, 1.0f, 1.0f};
    float BestViewScore = 0.0f;
    float Radius = 0.015f;
    float WeightSum = 0.0f;
    uint32_t ObservationCount = 0;
};

struct RealityProgressSnapshot {
    bool IsRunning = false;
    bool IsCompleted = false;
    bool Success = false;
    float Progress = 0.0f;               // [0..1]
    std::string StageTitle = "Idle";
    std::string StatusDetail = "Ready for video or image folder ingestion";
    std::string BackendInfo;

    int KeyframesExtracted = 0;
    int TrackedLandmarks = 0;
    size_t FusedSurfels = 0;
    double ElapsedSeconds = 0.0;

    // Optional latest preview image for live UI feedback (RGB8)
    int PreviewWidth = 0;
    int PreviewHeight = 0;
    std::vector<uint8_t> PreviewRGB;
    std::vector<uint8_t> PreviewDepthRGB;
    uint64_t PreviewRevision = 0;
};

struct RealityReconstructionResult {
    bool Success = false;
    std::string ErrorMessage;
    std::string OutputPLYPath;
    std::string OutputColliderPath;
    std::string BackendUsed;

    int KeyframesUsed = 0;
    int SparseLandmarks = 0;
    size_t TotalSplats = 0;
    double ProcessingTimeSec = 0.0;

    std::vector<AABB> CollisionBoxes; // Real 3D floors, stairs, obstacles in HELA coordinates
    std::shared_ptr<NEXUS::GaussianModel> PreviewModel;
};

class RealityProgressTracker {
public:
    void Reset() {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Snapshot = RealityProgressSnapshot{};
        m_Snapshot.IsRunning = true;
    }

    void Update(float progress, const std::string& stage, const std::string& detail,
                int keyframes = -1, int landmarks = -1, size_t surfels = 0, double elapsedSec = -1.0) {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Snapshot.Progress = std::clamp(progress, 0.0f, 1.0f);
        m_Snapshot.StageTitle = stage;
        m_Snapshot.StatusDetail = detail;
        if (keyframes >= 0) m_Snapshot.KeyframesExtracted = keyframes;
        if (landmarks >= 0) m_Snapshot.TrackedLandmarks = landmarks;
        if (surfels > 0) m_Snapshot.FusedSurfels = surfels;
        if (elapsedSec >= 0.0) m_Snapshot.ElapsedSeconds = elapsedSec;
    }

    void SetBackendInfo(const std::string& info) {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Snapshot.BackendInfo = info;
    }

    void SetPreviewImages(int w, int h, const std::vector<uint8_t>& rgb, const std::vector<uint8_t>& depthRgb) {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Snapshot.PreviewWidth = w;
        m_Snapshot.PreviewHeight = h;
        m_Snapshot.PreviewRGB = rgb;
        m_Snapshot.PreviewDepthRGB = depthRgb;
        m_Snapshot.PreviewRevision++;
    }

    void Finish(bool ok, const std::string& message, double elapsedSec) {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Snapshot.IsRunning = false;
        m_Snapshot.IsCompleted = true;
        m_Snapshot.Success = ok;
        m_Snapshot.Progress = ok ? 1.0f : m_Snapshot.Progress;
        m_Snapshot.StageTitle = ok ? "Completed" : "Failed";
        m_Snapshot.StatusDetail = message;
        m_Snapshot.ElapsedSeconds = elapsedSec;
    }

    RealityProgressSnapshot GetSnapshot() const {
        std::lock_guard<std::mutex> lock(m_Mutex);
        return m_Snapshot;
    }

private:
    mutable std::mutex m_Mutex;
    RealityProgressSnapshot m_Snapshot;
};

} // namespace Hela::RealityForge
