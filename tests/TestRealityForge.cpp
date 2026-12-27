#include "RealityForge/RealityForge.h"
#include "RealityForge/SurfelFusion.h"
#include "NEXUS/Serialization/PLYImporter.h"
#include "Scene/Scene.h"

#include <cstdio>
#include <filesystem>
#include <vector>

namespace fs = std::filesystem;

#define RF_CHECK(cond)                                                          \
    do {                                                                        \
        if (!(cond)) {                                                          \
            std::fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                         \
        }                                                                       \
    } while (0)

int RunRealityForgeTests() {
    using namespace Hela;
    using namespace Hela::RealityForge;

    int failures = 0;

    const fs::path tempDir = fs::temp_directory_path() / "hela_realityforge_test";
    const fs::path seqDir = tempDir / "seq";
    const fs::path outPly = tempDir / "reconstructed_courtyard.ply";
    const fs::path outHcol = tempDir / "reconstructed_courtyard.ply.hcol";

    std::error_code ec;
    fs::remove_all(tempDir, ec);
    fs::create_directories(seqDir, ec);

    // 1. Hardware & AI backend query must never fail or crash even without optional ONNX files
    const DepthBackendStatus status = RealityForgePipeline::QueryBackendStatus();
    RF_CHECK(!status.Description.empty());

    // 2. Generate deterministic multi-view synthetic courtyard sequence (floor, crate, arch wall)
    const bool genOk = RealityForgePipeline::GenerateSyntheticRoomSequence(seqDir.string(), 10, 256, 192);
    RF_CHECK(genOk);
    RF_CHECK(fs::exists(seqDir / "frame_000.bmp", ec));
    RF_CHECK(fs::exists(seqDir / "frame_009.bmp", ec));

    // 3. Configure pure C++ offline Plane-Sweep Stereo reconstruction for fast deterministic unit testing
    RealityCaptureConfig cfg;
    cfg.ApplyPreset(RealityQualityPreset::FastPreview);
    cfg.InputPath = seqDir.string();
    cfg.OutputPLYPath = outPly.string();
    cfg.TargetKeyframeCount = 10;
    cfg.TrackingWidth = 256;
    cfg.TrackingHeight = 192;
    cfg.HighResColorMaxWidth = 256;
    cfg.EstimatedHorizontalFovDeg = 68.0f;
    cfg.VoxelSizeMeters = 0.03f;
    cfg.MinObservationsPerSurfel = 1;
    cfg.EnableICPAlignment = true;
    cfg.EnableSpaceCarving = false;
    cfg.EnableColorPolish = true;
    cfg.GenerateCollisionMesh = true;
    cfg.UseAIDepthIfAvailable = false; // Force pure C++ multi-view Plane-Sweep path in automated offline tests

    RealityProgressTracker tracker;
    tracker.Reset();
    std::atomic<bool> cancelFlag{false};

    RealityReconstructionResult result = RealityForgePipeline::RunCaptureSync(cfg, &tracker, &cancelFlag);
    RF_CHECK(result.Success);
    RF_CHECK(result.ErrorMessage.empty());
    RF_CHECK(result.KeyframesUsed == 10);
    RF_CHECK(result.SparseLandmarks > 10);
    RF_CHECK(result.TotalSplats > 200);
    RF_CHECK(!result.CollisionBoxes.empty());
    RF_CHECK(tracker.GetSnapshot().IsCompleted);
    RF_CHECK(tracker.GetSnapshot().Success);
    RF_CHECK(fs::exists(outPly, ec));
    RF_CHECK(fs::exists(outHcol, ec));

    // 4. Verify standard binary little-endian 3DGS .ply loads cleanly into HELA NEXUS
    NEXUS::GaussianModel loadedModel;
    NEXUS::PLYImportOptions importOpts;
    importOpts.Coordinates = NEXUS::CoordinateConvention::ColmapOpenCV;
    NEXUS::NexusResult plyRes = NEXUS::PLYImporter::ImportFromFile(outPly.string(), loadedModel, importOpts);
    RF_CHECK(plyRes == NEXUS::NexusResult::Success);
    RF_CHECK(loadedModel.Count() == result.TotalSplats);
    RF_CHECK(loadedModel.Bounds.Max.x > loadedModel.Bounds.Min.x);
    RF_CHECK(loadedModel.Bounds.Max.y > loadedModel.Bounds.Min.y);

    {   // Diagnostic: quality metrics versus known synthetic geometry (floor y=0.9, back wall z=4.2, pillar)
        const auto& b = loadedModel.Bounds;
        std::printf("[rf-diag] bounds min(%.2f %.2f %.2f) max(%.2f %.2f %.2f)\n",
                    b.Min.x, b.Min.y, b.Min.z, b.Max.x, b.Max.y, b.Max.z);
        size_t n = loadedModel.Count(), nearFloor = 0, nearWall = 0, nearPillar = 0;
        std::vector<float> ys, zs;
        for (size_t i = 0; i < n; ++i) {
            const auto& p = loadedModel.Points[i].Position;
            ys.push_back(p.y); zs.push_back(p.z);
            if (std::abs(p.y - 0.9f) < 0.08f) ++nearFloor;
            if (std::abs(p.z - 4.2f) < 0.12f) ++nearWall;
            if (p.x > -0.45f && p.x < 0.45f && p.z > 2.0f && p.z < 2.8f && p.y < 0.95f) ++nearPillar;
        }
        std::sort(ys.begin(), ys.end()); std::sort(zs.begin(), zs.end());
        if (n) std::printf("[rf-diag] y p10/50/90 = %.2f %.2f %.2f | z p10/50/90 = %.2f %.2f %.2f\n",
                           ys[n/10], ys[n/2], ys[n*9/10], zs[n/10], zs[n/2], zs[n*9/10]);
        std::printf("[rf-diag] n=%zu nearFloor=%zu nearWall=%zu nearPillar=%zu\n", n, nearFloor, nearWall, nearPillar);

        // Similarity-invariant check: sequential RANSAC planes (scene = floor + back wall + pillar faces)
        std::vector<Vec3> pts;
        for (size_t i = 0; i < n; ++i) pts.push_back(loadedModel.Points[i].Position);
        const Vec3 ext = b.Max - b.Min;
        const float diag = std::sqrt(ext.x*ext.x + ext.y*ext.y + ext.z*ext.z);
        const float thr = 0.01f * diag;
        std::srand(7);
        for (int plane = 0; plane < 3 && pts.size() > 100; ++plane) {
            size_t best = 0; Vec3 bn{0,1,0}; float bd = 0;
            for (int it = 0; it < 400; ++it) {
                Vec3 a = pts[std::rand() % pts.size()], c = pts[std::rand() % pts.size()], d = pts[std::rand() % pts.size()];
                Vec3 nn = Vec3::Cross(c - a, d - a);
                float len = std::sqrt(nn.x*nn.x + nn.y*nn.y + nn.z*nn.z);
                if (len < 1e-8f) continue;
                nn = nn * (1.0f / len);
                float dd = -(nn.x*a.x + nn.y*a.y + nn.z*a.z);
                size_t cnt = 0;
                for (size_t i = 0; i < pts.size(); i += 4)
                    if (std::abs(nn.x*pts[i].x + nn.y*pts[i].y + nn.z*pts[i].z + dd) < thr) ++cnt;
                if (cnt > best) { best = cnt; bn = nn; bd = dd; }
            }
            std::vector<Vec3> rest;
            size_t inl = 0;
            for (auto& p : pts) {
                if (std::abs(bn.x*p.x + bn.y*p.y + bn.z*p.z + bd) < thr) ++inl; else rest.push_back(p);
            }
            std::printf("[rf-diag] plane %d: inliers=%.1f%% normal(%.2f %.2f %.2f) thr=%.3f diag=%.2f\n",
                        plane, 100.0 * inl / n, bn.x, bn.y, bn.z, thr, diag);
            pts.swap(rest);
        }
    }

    // 5. Verify .hcol 3D collision boxes serialize & integrate into Scene::GetActiveColliders()
    std::vector<AABB> loadedBoxes;
    RF_CHECK(SurfelFusion::LoadCollisionMeta(outHcol.string(), loadedBoxes));
    RF_CHECK(loadedBoxes.size() == result.CollisionBoxes.size());

    Scene::InvalidateSplatColliderCache(outPly.string());
    Scene scene;
    Entity scannedEnt = scene.CreateEntity("TestRealityScan");
    GaussianSplatComponent gs;
    gs.Enabled = true;
    gs.SplatPath = outPly.string();
    gs.GenerateFloorCollider = true;
    scannedEnt.AddGaussianSplat(gs);

    std::vector<AABB> sceneColliders = scene.GetActiveColliders();
    RF_CHECK(sceneColliders.size() >= loadedBoxes.size());

    // Cleanup test workspace
    Scene::InvalidateSplatColliderCache(outPly.string());
    fs::remove_all(tempDir, ec);

    std::printf("[test] realityforge: splats=%zu colliders=%zu landmarks=%d time=%.2fs\n",
                result.TotalSplats, result.CollisionBoxes.size(), result.SparseLandmarks, result.ProcessingTimeSec);
    return failures;
}
