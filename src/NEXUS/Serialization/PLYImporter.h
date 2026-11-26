#pragma once

#include <string>
#include <vector>
#include <memory>
#include "../Core/NexusTypes.h"
#include "../Representations/Gaussian/GaussianData.h"

namespace Hela::NEXUS {

struct PLYImportOptions {
    CoordinateConvention Coordinates = CoordinateConvention::Identity; // Coordinate conversion convention (Identity by default)
    float SceneScale = 1.0f;               // Positive uniform scale multiplier applied to positions and Gaussian scales
    bool LoadHigherOrderSH = false;        // Whether to allocate and store degree 1..3 spherical harmonics
    size_t MaxVertexCount = 25000000;       // Hard safety limit to protect against corrupt/malicious headers
    float MinOpacityCutoff = 0.0001f;       // Filter out totally invisible splats
};

struct PLYImportStats {
    size_t VertexCount = 0;
    size_t StrideBytes = 0;
    double ParseTimeMs = 0.0;
    std::string ErrorMessage;
};

class PLYImporter {
public:
    // Imports standard binary little-endian 3D Gaussian Splatting PLY file from disk
    static NexusResult ImportFromFile(const std::string& filepath,
                                     GaussianModel& outModel,
                                     const PLYImportOptions& options = {},
                                     PLYImportStats* outStats = nullptr);

    // Imports standard binary little-endian 3D Gaussian Splatting PLY file from in-memory buffer
    static NexusResult ImportFromMemory(const uint8_t* data,
                                       size_t sizeBytes,
                                       GaussianModel& outModel,
                                       const PLYImportOptions& options = {},
                                       PLYImportStats* outStats = nullptr);
};

} // namespace Hela::NEXUS
