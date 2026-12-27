#pragma once

#include "RealityTypes.h"
#include "../NEXUS/Representations/Gaussian/GaussianData.h"
#include <vector>
#include <string>
#include <memory>
#include <atomic>
#include <functional>

namespace Hela::RealityForge {

class SurfelFusion {
public:
    // Fuses aligned depth keyframes into a denoised, view-sharpened 3D surfel cloud
    static bool FuseKeyframes(std::vector<RealityKeyframe>& keyframes,
                              const RealityCaptureConfig& config,
                              std::vector<RealitySurfel>& outSurfels,
                              const std::atomic<bool>* cancelFlag = nullptr,
                              const std::function<void(float fraction, size_t surfels)>& onProgress = nullptr);

    // Converts fused surfels into HELA NEXUS GaussianModel + exports standard binary little-endian 3DGS .ply
    static bool BuildGaussianModelAndExportPLY(const std::vector<RealitySurfel>& surfels,
                                               const std::string& outputPlyPath,
                                               std::shared_ptr<NEXUS::GaussianModel>& outModel);

    // Extracts simplified 3D floor + stair/table + wall AABBs in HELA coordinate space (+Y Up)
    static std::vector<AABB> ExtractCollisionAABBs(const std::vector<RealitySurfel>& surfels,
                                                     float cellSizeMeters = 0.35f);

    // Saves & loads .hcol collision sidecar files associated with reconstructed .ply scenes
    static bool SaveCollisionMeta(const std::string& hcolPath, const std::vector<AABB>& boxes);
    static bool LoadCollisionMeta(const std::string& hcolPath, std::vector<AABB>& outBoxes);
};

} // namespace Hela::RealityForge
