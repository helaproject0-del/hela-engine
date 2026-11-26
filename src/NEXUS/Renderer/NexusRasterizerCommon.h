#pragma once

#include <cstdint>
#include <cstddef>
#include "../Core/NexusTypes.h"
#include "../Representations/Gaussian/GaussianData.h"

namespace Hela::NEXUS {

// Camera and Viewport configuration passed to NEXUS rasterizers
struct RasterizerCamera {
    Mat4 ViewMatrix;
    Mat4 ProjMatrix;
    Vec3 CameraPos = { 0.0f, 0.0f, 0.0f };
    int ViewportWidth = 1280;
    int ViewportHeight = 720;
    float NearPlane = 0.1f;             // Camera near clipping plane in meters (default 0.1m)
    float SplatScale = 1.0f;
    float AlphaCutoff = 0.01f;
    float MaxSplatRadius = 0.0f;        // User-override for max splat radius in pixels (0.0f = auto-bound by viewport)
    bool EnableSpatialCulling = false;  // Hierarchical Morton cluster frustum culling (Phase 2C.2)
    bool EnableLOD = false;             // Adaptive Gaussian screen-space LOD culling (Phase 2C.2)
    float LODMinRadiusPixels = 0.8f;    // Minimum screen-space projected radius threshold in pixels
    float LODFadeRangePixels = 0.4f;    // C1 smooth Hermite transition fade range in pixels
    float AutoSpatialMinSkipFraction = 0.0f; // Optional fallback threshold to Flat mode when hierarchy skips too little
    bool ZeroToOneDepth = false;        // False = OpenGL NDC Z [-1..1], True = Vulkan/D3D12 NDC Z [0..1]

    // 3DGS Floater Cleaner & Local-Space Bounding Crop Box
    bool EnableBoundingCrop = false;
    Vec3 CropCenter = { 0.0f, 0.0f, 0.0f };
    Vec3 CropHalfExtents = { 10.0f, 10.0f, 10.0f };
    float MaxLocalSplatScale = 0.0f;    // 0 = disabled; rejects stretched sky/background smear splats
    float MinFloaterOpacity = 0.0f;     // 0 = disabled; rejects ghostly air floater dots
};

// GPU Per-Instance data layout uploaded to VBO (matched with OpenGL 3.3 vertex shader)
struct GPUGaussianInstance {
    Vec4 ScreenPosRadius; // x: screenX, y: screenY, z: ndcDepth [-1..1], w: radius in pixels
    Vec4 Conic;           // x: A, y: B, z: C of conic inverse covariance, w: padding
    Vec4 ColorAlpha;      // x: R, y: G, z: B, w: Alpha
};

// Sorting backend algorithm
enum class SorterBackend : uint8_t {
    StdSort = 0,             // Baseline std::sort (for benchmarks & regression)
    SingleThreadedRadix = 1, // Single-threaded LSD Radix Sort
    ParallelRadix = 2        // Parallel multi-threaded LSD Radix Sort (Default)
};

// Performance telemetry and profiling statistics
struct RasterizerStats {
    size_t TotalSplats = 0;
    size_t VisibleSplats = 0;

    // Exact 2-level spatial hierarchy telemetry (Phase 2C.2.1)
    size_t TotalCoarseNodes = 0;
    size_t TotalLeafClusters = 0;
    size_t CoarseNodesRejected = 0;
    size_t CoarseNodesPartial = 0;
    size_t CoarseNodesAccepted = 0;
    size_t LeafClustersRejected = 0;
    size_t LeafClustersRejectedByCoarse = 0;
    size_t LeafClustersRejectedByLeaf = 0;
    size_t LeafClustersAccepted = 0;
    size_t LeafClustersAcceptedByCoarse = 0;
    size_t LeafClustersAcceptedByLeaf = 0;
    size_t SplatsSkippedHierarchy = 0;
    size_t SplatsAcceptedHierarchy = 0;

    // Adaptive LOD & rejection distribution telemetry (Phase 2C.2.1 / 2C.2.2)
    size_t OpacityRejectedPre = 0;         // pt.Opacity < AlphaCutoff
    size_t SplatsCulledFloater = 0;        // Culled by Bounding Crop Box, MaxLocalSplatScale, or MinFloaterOpacity
    size_t InvalidProjRejected = 0;        // Behind near plane or degenerate 2D cov/radius
    size_t NearFadeRejected = 0;           // pt.Opacity * nearFade < AlphaCutoff
    size_t SplatsCulledLOD = 0;            // Sub-pixel Gaussians culled by adaptive LOD (LodBelowCutoff + LodFadeBandRejected)
    size_t LodEvaluatedCount = 0;
    size_t LodBelowCutoff = 0;
    size_t LodInFadeInterval = 0;
    size_t LodFadeBandRejected = 0;        // Inside fade band but opacity * lodFade < AlphaCutoff
    size_t LodAboveFadeInterval = 0;
    size_t ScreenBoundsClippedPostLOD = 0; // Survived projection/LOD, clipped outside viewport
    size_t LodOpacityModified = 0;
    float LodMinOpacity = 1.0f;
    float LodMaxOpacity = 0.0f;
    double LodSumOpacity = 0.0;
    size_t LodGeomBelowCutoff = 0;   // Un-dilated geometric radius < LODMinRadiusPixels
    size_t LodGeomInFadeInterval = 0;
    float MinDilatedRadiusPx = 0.0f;
    float MinGeomRadiusPx = 0.0f;

    uint8_t ActiveSHDegree = 0;      // SH degree actively evaluated (0..3)
    double HierarchyTraversalTimeMs = 0.0; // Frustum hierarchy traversal time in milliseconds
    double FrustumExtractTimeMs = 0.0;     // MVP + frustum plane extraction time
    double WorkerProjTimeMs = 0.0;         // Parallel worker projection loop wall time
    double WorkerProjMinTimeMs = 0.0;      // Fastest worker wall time
    double WorkerProjMaxTimeMs = 0.0;      // Slowest worker wall time
    double MergeTimeMs = 0.0;              // Prefix-sum + deterministic worker buffer merge
    double ProjectionTimeMs = 0.0;         // Total Stage 5 CPU culling & projection time
    double ShEvaluationTimeMs = 0.0;       // CPU view-dependent SH directional radiance evaluation time
    double PureSortTimeMs = 0.0;           // Isolated sorting execution time
    double SortTimeMs = 0.0;               // Full culling + SH + sorting stage time (legacy aggregate)
    double UploadTimeMs = 0.0;             // VBO streaming time
    double RenderTimeMs = 0.0;             // CPU dispatch time for draw call
    double GpuRenderTimeMs = 0.0;          // Genuine hardware GPU execution time from GL_TIME_ELAPSED query
    double TotalCpuTimeMs = 0.0;           // Sum of all CPU pipeline stages (Projection + SH + Sort + Upload + Render)
    double TotalFrameTimeMs = 0.0;
};

} // namespace Hela::NEXUS
