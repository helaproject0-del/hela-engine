#pragma once

#include <vector>
#include <cstdint>
#include <cmath>
#include <algorithm>
#include <string>
#include "../Math/HelaMath.h"

namespace Hela {

struct ModelVertex;

struct LODGenerationConfig {
    float Ratios[3] = { 0.50f, 0.25f, 0.10f }; // LOD 1 = 50%, LOD 2 = 25%, LOD 3 = 10%
    float MaxErrors[3] = { 0.025f, 0.08f, 0.25f }; // Maximum allowed geometric error
    size_t MinTrianglesForLOD = 800; // Meshes with fewer triangles don't need LODs
    bool PreserveBorders = true;
};

struct MeshletCluster {
    uint32_t VertexOffset = 0;
    uint32_t TriangleOffset = 0;
    uint32_t VertexCount = 0;
    uint32_t TriangleCount = 0;
    Vec3 BoundsCenter = {0.0f, 0.0f, 0.0f};
    float BoundsRadius = 0.0f;
    Vec3 ConeAxis = {0.0f, 1.0f, 0.0f};
    float ConeCutoff = 1.0f;
};

struct MeshletBuildResult {
    std::vector<MeshletCluster> Clusters;
    std::vector<uint32_t> MeshletVertices;
    std::vector<uint8_t> MeshletTriangles;
};

// =============================================================================
// HELA Next-Gen Quadric Error Metric (QEM) Mesh Optimizer & Auto-LOD Engine
// =============================================================================
// Automatically optimizes any imported 3D mesh (OBJ, FBX, GLTF) by generating
// a seamless 4-level LOD hierarchy using half-edge collapse simplification.
// Preserves existing vertex layouts, UV coordinates, and skeletal skinning.
class MeshOptimizer {
public:
    // Simplifies an indexed triangle mesh down to targetRatio (e.g. 0.50 for 50%).
    // Returns a newly optimized index buffer referencing the original vertex buffer.
    static std::vector<uint32_t> SimplifyMesh(
        const std::vector<ModelVertex>& vertices,
        const std::vector<uint32_t>& indices,
        float targetRatio,
        float maxError = 0.08f,
        bool preserveBorders = true
    );

    // Component-preserving foliage/needle decimator: groups triangles by connected
    // vertex islands (Union-Find) so individual leaves/needles stay 100% intact with
    // zero UV warping, while large solid components (trunks/branches > 256 tris) are
    // preserved. Optionally compensates leaf scale around each island centroid on LOD0 cap.
    static std::vector<uint32_t> ThinFoliageComponents(
        std::vector<ModelVertex>& vertices,
        const std::vector<uint32_t>& indices,
        float targetRatio,
        bool compensateLeafScale = false
    );

    // Automatically generates LOD 1, LOD 2, and LOD 3 index buffers from base indices (LOD 0).
    static void GenerateLODLevels(
        const std::vector<ModelVertex>& vertices,
        const std::vector<uint32_t>& baseIndices,
        std::vector<std::vector<uint32_t>>& outLODIndices,
        const LODGenerationConfig& config = LODGenerationConfig()
    );

    // Calculates the optimal LOD level (0 to 3) based on camera distance and object size.
    static int CalculateOptimalLOD(
        float distanceToCamera,
        float boundingRadius,
        bool isShadowPass = false,
        int maxLODAvailable = 3
    );

    // Smooth IGN-dithered LOD crossfade descriptor: when inside a transition band,
    // SecondaryLOD = PrimaryLOD + 1 and CrossfadeFactor in (0, 1) drives complementary
    // screen-space IGN dithering so meshes never hard-pop between LODs.
    struct LODSelection {
        int PrimaryLOD = 0;
        int SecondaryLOD = -1;
        float CrossfadeFactor = 0.0f;
    };
    static LODSelection CalculateLODWithCrossfade(
        float distanceToCamera,
        float boundingRadius,
        int maxLODAvailable = 3,
        float transitionBandFraction = 0.14f
    );

    // Optimizes an index buffer in-place for GPU vertex cache & pixel overdraw (zeux/meshoptimizer)
    static void OptimizeVertexCacheAndOverdraw(
        const std::vector<ModelVertex>& vertices,
        std::vector<uint32_t>& indices,
        float overdrawThreshold = 1.05f
    );

    // Optimizes static vertex + index buffers together for linear GPU vertex fetch
    static void OptimizeStaticMeshFetch(
        std::vector<ModelVertex>& vertices,
        std::vector<uint32_t>& indices
    );

    // Partitions geometry into GPU meshlets (max 64 verts / 124 tris) with bounds + normal cones
    [[nodiscard]] static MeshletBuildResult BuildMeshlets(
        const std::vector<ModelVertex>& vertices,
        const std::vector<uint32_t>& indices,
        size_t maxVertices = 64,
        size_t maxTriangles = 124
    );
};

} // namespace Hela
