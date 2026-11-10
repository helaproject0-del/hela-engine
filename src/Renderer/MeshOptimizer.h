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
};

} // namespace Hela
