#include "SurfelFusion.h"
#include "../NEXUS/Representations/Gaussian/GaussianMath.h"

#include <unordered_map>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace Hela::RealityForge {

namespace fs = std::filesystem;

namespace {

constexpr float SH_C0 = 0.28209479177387814f;

struct VoxelKey {
    int32_t x = 0;
    int32_t y = 0;
    int32_t z = 0;
    bool operator==(const VoxelKey& o) const noexcept { return x == o.x && y == o.y && z == o.z; }
};

struct VoxelKeyHash {
    size_t operator()(const VoxelKey& k) const noexcept {
        uint64_t h = static_cast<uint32_t>(k.x) * 73856093u;
        h ^= static_cast<uint32_t>(k.y) * 19349663u;
        h ^= static_cast<uint32_t>(k.z) * 83492791u;
        h ^= (h >> 33);
        h *= 0xff51afd7ed558ccdULL;
        h ^= (h >> 33);
        return static_cast<size_t>(h);
    }
};

inline VoxelKey QuantizeVoxel(const Vec3& p, float invVoxel) noexcept {
    return {
        static_cast<int32_t>(std::floor(p.x * invVoxel)),
        static_cast<int32_t>(std::floor(p.y * invVoxel)),
        static_cast<int32_t>(std::floor(p.z * invVoxel))
    };
}

// Construct quaternion rotating +Z axis (0,0,1) onto unit target normal
Quat QuatFromZToNormal(const Vec3& targetIn) noexcept {
    Vec3 t = targetIn.Normalized();
    if (t.LengthSquared() < 1e-6f) return Quat::Identity();
    float d = t.z; // dot((0,0,1), t)
    if (d > 0.9999f) return Quat::Identity();
    if (d < -0.9999f) return Quat(0.0f, 1.0f, 0.0f, 0.0f); // 180 deg around X
    Vec3 axis = Vec3::Cross({0.0f, 0.0f, 1.0f}, t);
    float s = std::sqrt((1.0f + d) * 2.0f);
    float invS = 1.0f / s;
    return Quat(s * 0.5f, axis.x * invS, axis.y * invS, axis.z * invS).Normalized();
}

bool Solve6x6ICP(double H[6][6], double b[6], double outX[6]) {
    double M[6][7];
    for (int i = 0; i < 6; ++i) {
        for (int j = 0; j < 6; ++j) M[i][j] = H[i][j];
        M[i][6] = b[i];
    }
    for (int col = 0; col < 6; ++col) {
        int piv = col;
        double maxV = std::abs(M[col][col]);
        for (int r = col + 1; r < 6; ++r) {
            if (std::abs(M[r][col]) > maxV) { maxV = std::abs(M[r][col]); piv = r; }
        }
        if (maxV < 1e-10) return false;
        if (piv != col) {
            for (int c = col; c < 7; ++c) std::swap(M[col][c], M[piv][c]);
        }
        double invDiag = 1.0 / M[col][col];
        for (int r = col + 1; r < 6; ++r) {
            double f = M[r][col] * invDiag;
            for (int c = col; c < 7; ++c) M[r][c] -= f * M[col][c];
        }
    }
    for (int r = 5; r >= 0; --r) {
        double sum = M[r][6];
        for (int c = r + 1; c < 6; ++c) sum -= M[r][c] * outX[c];
        outX[r] = sum / M[r][r];
    }
    return true;
}

// Fast Point-to-Plane ICP aligning incoming keyframe surfels onto the accumulated voxel map
void AlignKeyframeICP(RealityKeyframe& kf,
                      const std::unordered_map<VoxelKey, RealitySurfel, VoxelKeyHash>& map,
                      float voxelSize) {
    if (map.size() < 200 || !kf.HasValidDepth || !kf.HasValidPose) return;

    const int w = kf.WorkRGB.Width;
    const int h = kf.WorkRGB.Height;
    const CameraIntrinsics& K = kf.Intrinsics;
    const float invVoxel = 1.0f / voxelSize;
    const float maxDistSq = (voxelSize * 3.5f) * (voxelSize * 3.5f);

    // Subsample confident frame points
    std::vector<Vec3> localPts;
    localPts.reserve(600);
    const int step = std::max(4, std::min(w, h) / 28);
    for (int y = step / 2; y < h; y += step) {
        for (int x = step / 2; x < w; x += step) {
            size_t idx = static_cast<size_t>(y) * w + x;
            if (kf.ConfidenceMap[idx] < 0.35f) continue;
            float z = kf.DepthMap[idx];
            if (z < 0.3f || z > 18.0f) continue;
            localPts.push_back(K.Unproject(static_cast<float>(x), static_cast<float>(y), z));
        }
    }
    if (localPts.size() < 40) return;

    CameraPose curPose = kf.Pose;
    for (int iter = 0; iter < 4; ++iter) {
        double H[6][6]{};
        double b[6]{};
        for (int i = 0; i < 6; ++i) H[i][i] = 0.05; // Light damping keeps rotations stable

        int matches = 0;
        for (const Vec3& pCam : localPts) {
            Vec3 pWorld = curPose.CamToWorldPoint(pCam);
            VoxelKey vk = QuantizeVoxel(pWorld, invVoxel);

            const RealitySurfel* bestSurfel = nullptr;
            float bestD2 = maxDistSq;

            for (int dz = -1; dz <= 1; ++dz) {
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        auto it = map.find({vk.x + dx, vk.y + dy, vk.z + dz});
                        if (it == map.end()) continue;
                        Vec3 diff = pWorld - it->second.Position;
                        float d2 = diff.LengthSquared();
                        if (d2 < bestD2) {
                            bestD2 = d2;
                            bestSurfel = &it->second;
                        }
                    }
                }
            }
            if (!bestSurfel) continue;

            Vec3 n = bestSurfel->Normal;
            float residual = Vec3::Dot(bestSurfel->Position - pWorld, n);
            if (std::abs(residual) > voxelSize * 4.0f) continue;

            // Huber robust weight
            float delta = voxelSize * 1.5f;
            float wHuber = (std::abs(residual) <= delta) ? 1.0f : (delta / std::abs(residual));

            // Left perturbation delta_pWorld = delta_theta x pWorld + delta_t
            // J = [ (pWorld x n)^T, n^T ]
            Vec3 pCrossN = Vec3::Cross(pWorld, n);
            double J[6] = {pCrossN.x, pCrossN.y, pCrossN.z, n.x, n.y, n.z};
            for (int r = 0; r < 6; ++r) {
                b[r] += wHuber * J[r] * residual;
                for (int c = r; c < 6; ++c) {
                    H[r][c] += wHuber * J[r] * J[c];
                }
            }
            ++matches;
        }
        if (matches < 25) break;

        for (int r = 0; r < 6; ++r)
            for (int c = 0; c < r; ++c)
                H[r][c] = H[c][r];

        double dx[6]{};
        if (!Solve6x6ICP(H, b, dx)) break;

        Vec3 dRot(static_cast<float>(dx[0]), static_cast<float>(dx[1]), static_cast<float>(dx[2]));
        Vec3 dTrans(static_cast<float>(dx[3]), static_cast<float>(dx[4]), static_cast<float>(dx[5]));
        if (dRot.Length() > 0.06f) dRot = dRot.Normalized() * 0.06f;
        if (dTrans.Length() > 0.15f) dTrans = dTrans.Normalized() * 0.15f;

        Quat dq = QuatFromRotVec(dRot);
        curPose.Rotation = (dq * curPose.Rotation).Normalized();
        curPose.Position = dq.Rotate(curPose.Position) + dTrans;

        if (dRot.LengthSquared() + dTrans.LengthSquared() < 1e-7f) break;
    }

    // Commit only reasonable bounded adjustments
    if ((curPose.Position - kf.Pose.Position).Length() < 0.45f) {
        kf.Pose = curPose;
    }
}

void CarveFreeSpaceNoise(std::unordered_map<VoxelKey, RealitySurfel, VoxelKeyHash>& map,
                         const std::vector<RealityKeyframe>& keyframes,
                         float voxelSize) {
    if (keyframes.size() < 3 || map.empty()) return;

    // Sample up to 16 evenly spaced keyframes for fast O(N) visibility carving
    std::vector<const RealityKeyframe*> probeFrames;
    const size_t step = std::max<size_t>(1, keyframes.size() / 16);
    for (size_t i = 0; i < keyframes.size(); i += step) {
        if (keyframes[i].HasValidDepth && keyframes[i].HasValidPose) {
            probeFrames.push_back(&keyframes[i]);
        }
    }
    if (probeFrames.size() < 2) return;

    std::vector<VoxelKey> toErase;
    toErase.reserve(map.size() / 10);

    for (const auto& [key, surfel] : map) {
        int violations = 0;
        int confirmations = 0;
        for (const auto* kf : probeFrames) {
            Vec3 pCam = kf->Pose.WorldToCamPoint(surfel.Position);
            if (pCam.z < 0.25f || pCam.z > 30.0f) continue;

            Vec2 uv = kf->Intrinsics.Project(pCam);
            int px = static_cast<int>(std::round(uv.x));
            int py = static_cast<int>(std::round(uv.y));
            if (px < 1 || px >= kf->WorkRGB.Width - 1 || py < 1 || py >= kf->WorkRGB.Height - 1) continue;

            size_t idx = static_cast<size_t>(py) * kf->WorkRGB.Width + px;
            if (kf->ConfidenceMap[idx] < 0.25f) continue;

            float frameDepth = kf->DepthMap[idx];
            float diff = frameDepth - pCam.z; // positive => surfel floats in front of background
            float tol = std::max(voxelSize * 4.5f, frameDepth * 0.14f);

            if (diff > tol) {
                ++violations;
            } else if (std::abs(diff) <= tol) {
                ++confirmations;
            }
        }
        // Carve only if strongly contradicted by multiple empty sightlines and weakly supported
        if (violations >= 2 && violations > confirmations) {
            toErase.push_back(key);
        }
    }

    for (const auto& k : toErase) {
        map.erase(k);
    }
}

} // namespace

bool SurfelFusion::FuseKeyframes(std::vector<RealityKeyframe>& keyframes,
                                 const RealityCaptureConfig& config,
                                 std::vector<RealitySurfel>& outSurfels,
                                 const std::atomic<bool>* cancelFlag,
                                 const std::function<void(float, size_t)>& onProgress) {
    outSurfels.clear();
    if (keyframes.empty()) return false;

    const float voxelSize = std::clamp(config.VoxelSizeMeters, 0.004f, 0.15f);
    const float invVoxel = 1.0f / voxelSize;

    std::unordered_map<VoxelKey, RealitySurfel, VoxelKeyHash> voxelMap;
    voxelMap.reserve(250000);

    // 1. Fuse each keyframe incrementally into spatial voxel hash
    for (size_t k = 0; k < keyframes.size(); ++k) {
        if (cancelFlag && cancelFlag->load()) return false;

        auto& kf = keyframes[k];
        if (!kf.HasValidDepth || !kf.HasValidPose) continue;

        if (config.EnableICPAlignment && k > 0 && !voxelMap.empty()) {
            AlignKeyframeICP(kf, voxelMap, voxelSize);
        }

        const int w = kf.WorkRGB.Width;
        const int h = kf.WorkRGB.Height;
        const CameraIntrinsics& K = kf.Intrinsics;
        const bool hasHR = kf.HighResRGB.IsValid();
        const float hrScaleX = hasHR ? (static_cast<float>(kf.HighResRGB.Width) / static_cast<float>(w)) : 1.0f;
        const float hrScaleY = hasHR ? (static_cast<float>(kf.HighResRGB.Height) / static_cast<float>(h)) : 1.0f;

        // Stride 1 for Ultra/Balanced, stride 2 for huge resolution or fast mode
        const int pxStep = (config.Quality == RealityQualityPreset::FastPreview) ? 2 : 1;

        for (int y = 1; y < h - 1; y += pxStep) {
            for (int x = 1; x < w - 1; x += pxStep) {
                size_t idx = static_cast<size_t>(y) * w + x;
                float conf = kf.ConfidenceMap[idx];
                if (conf < 0.18f) continue;

                float depth = kf.DepthMap[idx];
                if (!std::isfinite(depth) || depth < 0.25f || depth > 30.0f) continue;

                Vec3 pCam = K.Unproject(static_cast<float>(x), static_cast<float>(y), depth);
                Vec3 nCam = kf.NormalMap[idx];
                float cosTheta = std::clamp(-nCam.z, 0.08f, 1.0f); // Straight-on angle confidence

                Vec3 pWorld = kf.Pose.CamToWorldPoint(pCam);
                Vec3 nWorld = kf.Pose.CamToWorldDir(nCam).Normalized();

                // Sample highest-res crisp RGB color
                Vec3 rgb = hasHR
                    ? kf.HighResRGB.SampleBilinear(x * hrScaleX, y * hrScaleY)
                    : kf.WorkRGB.SampleBilinear(static_cast<float>(x), static_cast<float>(y));

                // Adaptive splat radius covers pixel spacing seamlessly without pinholes
                float pixelWorldSpan = (depth * static_cast<float>(pxStep)) / K.fx;
                float radius = std::clamp(std::max(voxelSize * 0.90f, pixelWorldSpan * 0.92f / std::max(0.4f, cosTheta)),
                                          0.004f, 0.22f);

                float obsWeight = conf * cosTheta / std::max(0.25f, depth * 0.5f);
                float viewScore = (conf * cosTheta * cosTheta) / std::max(0.15f, depth * depth);

                VoxelKey vk = QuantizeVoxel(pWorld, invVoxel);
                auto it = voxelMap.find(vk);
                if (it == voxelMap.end()) {
                    RealitySurfel s;
                    s.Position = pWorld * obsWeight;
                    s.Normal = nWorld * obsWeight;
                    s.ColorSum = rgb * obsWeight;
                    s.BestViewColor = rgb;
                    s.BestViewScore = viewScore;
                    s.Radius = radius;
                    s.WeightSum = obsWeight;
                    s.ObservationCount = 1;
                    voxelMap.emplace(vk, s);
                } else {
                    RealitySurfel& s = it->second;
                    Vec3 curNorm = s.Normal.Normalized();
                    if (Vec3::Dot(curNorm, nWorld) > 0.35f) {
                        s.Position += pWorld * obsWeight;
                        s.Normal += nWorld * obsWeight;
                        s.ColorSum += rgb * obsWeight;
                        s.Radius = std::min(s.Radius, radius); // Finer close-up view shrinks oversized coarse radius
                        s.WeightSum += obsWeight;
                        s.ObservationCount += 1;
                        if (viewScore > s.BestViewScore) {
                            s.BestViewScore = viewScore;
                            s.BestViewColor = rgb;
                        }
                    } else if (viewScore > s.BestViewScore * 1.8f) {
                        // Replace weaker discordant normal if new observation is far closer & straighter
                        s.Position = pWorld * obsWeight;
                        s.Normal = nWorld * obsWeight;
                        s.ColorSum = rgb * obsWeight;
                        s.BestViewColor = rgb;
                        s.BestViewScore = viewScore;
                        s.Radius = radius;
                        s.WeightSum = obsWeight;
                    }
                }
            }
        }

        if (onProgress) {
            onProgress(0.65f * static_cast<float>(k + 1) / static_cast<float>(keyframes.size()), voxelMap.size());
        }
    }

    // Normalize weighted sums before carving & pruning
    for (auto& [key, s] : voxelMap) {
        float invW = 1.0f / std::max(1e-6f, s.WeightSum);
        s.Position = s.Position * invW;
        s.Normal = s.Normal.Normalized();
        s.ColorSum = s.ColorSum * invW; // Now stores weighted average RGB
    }

    if (onProgress) onProgress(0.75f, voxelMap.size());

    // 2. Space carving & outlier pruning
    if (config.EnableSpaceCarving && keyframes.size() >= 3) {
        CarveFreeSpaceNoise(voxelMap, keyframes, voxelSize);
    }

    if (onProgress) onProgress(0.88f, voxelMap.size());

    const uint32_t minObs = (keyframes.size() >= 4) ? static_cast<uint32_t>(std::max(1, config.MinObservationsPerSurfel)) : 1u;

    outSurfels.reserve(voxelMap.size());
    for (const auto& [key, s] : voxelMap) {
        if (s.ObservationCount < minObs) continue;
        RealitySurfel out = s;
        if (config.EnableColorPolish) {
            // Blend 75% crispest straight-on close-up texture with 25% multi-frame denoised mean
            out.ColorSum = Vec3::Lerp(s.ColorSum, s.BestViewColor, 0.75f);
        }
        outSurfels.push_back(out);
    }

    // Fallback safety: if aggressive minObs filtered almost everything (e.g. tiny clip), relax to 1 observation
    if (outSurfels.size() < 64 && voxelMap.size() >= 64) {
        outSurfels.clear();
        for (const auto& [key, s] : voxelMap) {
            RealitySurfel out = s;
            if (config.EnableColorPolish) {
                out.ColorSum = Vec3::Lerp(s.ColorSum, s.BestViewColor, 0.75f);
            }
            outSurfels.push_back(out);
        }
    }

    if (onProgress) onProgress(1.0f, outSurfels.size());
    return !outSurfels.empty();
}

bool SurfelFusion::BuildGaussianModelAndExportPLY(const std::vector<RealitySurfel>& surfels,
                                                  const std::string& outputPlyPath,
                                                  std::shared_ptr<NEXUS::GaussianModel>& outModel) {
    if (surfels.empty()) return false;

    outModel = std::make_shared<NEXUS::GaussianModel>();
    outModel->SourcePath = outputPlyPath;
    outModel->Coordinates = NEXUS::CoordinateConvention::ColmapOpenCV;
    outModel->Points.resize(surfels.size());
    outModel->Covariances.resize(surfels.size());
    outModel->Bounds.Reset();
    outModel->SHDegree = 0;

    // Prepare binary little-endian 3DGS PLY export compatible 1:1 with NEXUS::PLYImporter & standard viewers
    std::error_code ec;
    fs::path outP(outputPlyPath);
    if (outP.has_parent_path()) {
        fs::create_directories(outP.parent_path(), ec);
    }

    std::ofstream ply(outputPlyPath, std::ios::binary);
    if (!ply.is_open()) return false;

    std::ostringstream hdr;
    hdr << "ply\n"
        << "format binary_little_endian 1.0\n"
        << "element vertex " << surfels.size() << "\n"
        << "property float x\n"
        << "property float y\n"
        << "property float z\n"
        << "property float f_dc_0\n"
        << "property float f_dc_1\n"
        << "property float f_dc_2\n"
        << "property float opacity\n"
        << "property float scale_0\n"
        << "property float scale_1\n"
        << "property float scale_2\n"
        << "property float rot_0\n"
        << "property float rot_1\n"
        << "property float rot_2\n"
        << "property float rot_3\n"
        << "end_header\n";
    const std::string hdrStr = hdr.str();
    ply.write(hdrStr.data(), static_cast<std::streamsize>(hdrStr.size()));

    struct PLYSplatRecord {
        float x, y, z;
        float dc0, dc1, dc2;
        float opacityLogit;
        float scale0, scale1, scale2;
        float rot0, rot1, rot2, rot3;
    };
    static_assert(sizeof(PLYSplatRecord) == 56);

    float minY = 1e9f;
    for (size_t i = 0; i < surfels.size(); ++i) {
        const auto& s = surfels[i];

        Vec3 col = {
            std::clamp(s.ColorSum.x, 0.0f, 1.0f),
            std::clamp(s.ColorSum.y, 0.0f, 1.0f),
            std::clamp(s.ColorSum.z, 0.0f, 1.0f)
        };
        float rTang = std::clamp(s.Radius, 0.003f, 0.25f);
        float rNorm = std::max(0.0012f, rTang * 0.20f); // Flattened disk hugs surface without spikes
        Quat qOpenCV = QuatFromZToNormal(s.Normal);
        float alpha = (s.ObservationCount >= 2) ? 0.96f : 0.88f;

        // 1. Write OpenCV-space record into .ply
        PLYSplatRecord rec;
        rec.x = s.Position.x;
        rec.y = s.Position.y;
        rec.z = s.Position.z;
        rec.dc0 = (col.x - 0.5f) / SH_C0;
        rec.dc1 = (col.y - 0.5f) / SH_C0;
        rec.dc2 = (col.z - 0.5f) / SH_C0;
        rec.opacityLogit = std::log(alpha / (1.0f - alpha));
        rec.scale0 = std::log(rTang);
        rec.scale1 = std::log(rTang);
        rec.scale2 = std::log(rNorm);
        rec.rot0 = qOpenCV.w;
        rec.rot1 = qOpenCV.x;
        rec.rot2 = qOpenCV.y;
        rec.rot3 = qOpenCV.z;
        ply.write(reinterpret_cast<const char*>(&rec), sizeof(rec));

        // 2. Populate in-memory NEXUS GaussianModel in HELA native (+Y Up) coordinates
        NEXUS::GaussianPoint& pt = outModel->Points[i];
        pt.Position = NEXUS::GaussianMath::TransformPosition(s.Position, NEXUS::CoordinateConvention::ColmapOpenCV, 1.0f);
        pt.Scale = {rTang, rTang, rNorm};
        pt.Rotation = NEXUS::GaussianMath::TransformQuaternionBasis(qOpenCV, NEXUS::CoordinateConvention::ColmapOpenCV);
        pt.Color = col;
        pt.Opacity = alpha;
        pt.SHDegree = 0;
        pt.SHOffset = 0;

        outModel->Covariances[i] = NEXUS::GaussianMath::ConstructCovariance3D(pt.Scale, pt.Rotation);
        outModel->Bounds.Encapsulate(pt.Position);
        minY = std::min(minY, pt.Position.y);
    }

    outModel->FloorHeight = (minY < 1e8f) ? minY : 0.0f;
    ply.close();
    return ply.good();
}

std::vector<AABB> SurfelFusion::ExtractCollisionAABBs(const std::vector<RealitySurfel>& surfels,
                                                      float cellSizeMeters) {
    std::vector<AABB> boxes;
    if (surfels.empty()) return boxes;

    const float cell = std::clamp(cellSizeMeters, 0.15f, 1.0f);
    const float invCell = 1.0f / cell;

    struct ColKey {
        int32_t x, z;
        bool operator==(const ColKey& o) const noexcept { return x == o.x && z == o.z; }
    };
    struct ColHash {
        size_t operator()(const ColKey& k) const noexcept {
            return static_cast<size_t>(static_cast<uint32_t>(k.x) * 73856093u ^ static_cast<uint32_t>(k.z) * 19349663u);
        }
    };
    struct ColumnStats {
        float floorY = 1e9f;
        float wallMinY = 1e9f;
        float wallMaxY = -1e9f;
        int floorCount = 0;
        int wallCount = 0;
    };

    std::unordered_map<ColKey, ColumnStats, ColHash> columns;
    columns.reserve(4096);

    float globalFloor = 1e9f;
    for (const auto& s : surfels) {
        // Transform OpenCV (+Y Down, +Z Fwd) -> HELA (+Y Up, -Z Fwd)
        Vec3 pHela = {s.Position.x, -s.Position.y, -s.Position.z};
        Vec3 nHela = {s.Normal.x, -s.Normal.y, -s.Normal.z};

        ColKey ck{
            static_cast<int32_t>(std::floor(pHela.x * invCell)),
            static_cast<int32_t>(std::floor(pHela.z * invCell))
        };
        auto& col = columns[ck];
        if (nHela.y > 0.55f) {
            // Walkable floor / stair / table top
            col.floorY = std::min(col.floorY, pHela.y);
            col.floorCount++;
            globalFloor = std::min(globalFloor, pHela.y);
        } else if (std::abs(nHela.y) < 0.45f) {
            // Vertical wall / pillar obstacle
            col.wallMinY = std::min(col.wallMinY, pHela.y);
            col.wallMaxY = std::max(col.wallMaxY, pHela.y);
            col.wallCount++;
        }
    }

    if (globalFloor > 1e8f) return boxes;

    // Emit merged column AABBs for solid floors and obstacles/walls (capped cleanly for fast Jolt insertion)
    for (const auto& [ck, col] : columns) {
        float x0 = ck.x * cell;
        float z0 = ck.z * cell;

        if (col.floorCount >= 2) {
            float fy = col.floorY;
            boxes.push_back({{x0, fy - 0.15f, z0}, {x0 + cell, fy + 0.02f, z0 + cell}});
        }
        if (col.wallCount >= 4 && (col.wallMaxY - col.wallMinY) > 0.35f) {
            float base = std::max(col.wallMinY, globalFloor);
            float top = std::min(col.wallMaxY, base + 2.8f);
            if (top - base > 0.30f) {
                boxes.push_back({{x0, base, z0}, {x0 + cell, top, z0 + cell}});
            }
        }
    }

    // Greedy 1D merge along X when Y bounds closely match (reduces AABB count by ~3x-5x)
    std::sort(boxes.begin(), boxes.end(), [](const AABB& a, const AABB& b) {
        if (std::abs(a.min.z - b.min.z) > 1e-3f) return a.min.z < b.min.z;
        if (std::abs(a.min.y - b.min.y) > 0.08f) return a.min.y < b.min.y;
        return a.min.x < b.min.x;
    });

    std::vector<AABB> merged;
    merged.reserve(boxes.size());
    for (const auto& b : boxes) {
        if (!merged.empty()) {
            AABB& prev = merged.back();
            bool sameZ = std::abs(prev.min.z - b.min.z) < 0.02f && std::abs(prev.max.z - b.max.z) < 0.02f;
            bool sameY = std::abs(prev.min.y - b.min.y) < 0.08f && std::abs(prev.max.y - b.max.y) < 0.08f;
            bool touchX = std::abs(prev.max.x - b.min.x) < 0.02f;
            if (sameZ && sameY && touchX) {
                prev.max.x = b.max.x;
                prev.min.y = std::min(prev.min.y, b.min.y);
                prev.max.y = std::max(prev.max.y, b.max.y);
                continue;
            }
        }
        merged.push_back(b);
    }

    if (merged.size() > 600) {
        merged.resize(600);
    }
    return merged;
}

bool SurfelFusion::SaveCollisionMeta(const std::string& hcolPath, const std::vector<AABB>& boxes) {
    std::ofstream out(hcolPath, std::ios::trunc);
    if (!out.is_open()) return false;
    out << "HELA_HCOL_V1 " << boxes.size() << "\n";
    for (const auto& b : boxes) {
        out << b.min.x << " " << b.min.y << " " << b.min.z << " "
            << b.max.x << " " << b.max.y << " " << b.max.z << "\n";
    }
    return out.good();
}

bool SurfelFusion::LoadCollisionMeta(const std::string& hcolPath, std::vector<AABB>& outBoxes) {
    outBoxes.clear();
    std::ifstream in(hcolPath);
    if (!in.is_open()) return false;
    std::string magic;
    size_t count = 0;
    in >> magic >> count;
    if (magic != "HELA_HCOL_V1" || count > 10000) return false;
    outBoxes.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        AABB b;
        if (!(in >> b.min.x >> b.min.y >> b.min.z >> b.max.x >> b.max.y >> b.max.z)) break;
        outBoxes.push_back(b);
    }
    return !outBoxes.empty();
}

} // namespace Hela::RealityForge
