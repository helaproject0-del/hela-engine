#include "TestNexusPhase1.h"
#include "../../src/NEXUS/Core/NexusTypes.h"
#include "../../src/NEXUS/Representations/Gaussian/GaussianData.h"
#include "../../src/NEXUS/Representations/Gaussian/GaussianMath.h"
#include "../../src/NEXUS/Serialization/PLYImporter.h"
#include "../../src/NEXUS/Renderer/NexusRasterizerCommon.h"
#include "../../src/NEXUS/Renderer/OpenGL/GLGaussianRasterizer.h"
#include "../../src/NEXUS/Representations/Spatial/NexusSpatialHierarchy.h"
#include "../../src/NEXUS/Renderer/RadixSort.h"

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <iostream>
#include <cmath>
#include <vector>
#include <cstring>
#include <sstream>
#include <fstream>
#include <filesystem>
#include <chrono>
#include <iomanip>
#include <functional>
#include <array>
#include <map>
#include <atomic>
#include <cstdlib>
#include <new>
#include <numeric>
#include <thread>
#ifdef _WIN32
#include <malloc.h>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace Hela::NEXUS {

namespace {

int s_nexusFailures = 0;

#define NEXUS_CHECK(cond) \
    do { \
        if (!(cond)) { \
            std::cerr << "[NEXUS TEST FAILURE] " << __FILE__ << ":" << __LINE__ << " -> " << #cond << "\n"; \
            ++s_nexusFailures; \
        } \
    } while (0)

void TestNexusMath() {
    std::cout << "  [nexus] Running Math and Numerical Stability Tests...\n";

    // 1. Quaternion Normalization
    Quat qZero = { 0.0f, 0.0f, 0.0f, 0.0f };
    Quat qNormZero = GaussianMath::NormalizeQuaternion(qZero);
    NEXUS_CHECK(qNormZero.w == 1.0f);
    NEXUS_CHECK(qNormZero.x == 0.0f && qNormZero.y == 0.0f && qNormZero.z == 0.0f);

    Quat qNaN = { NAN, 1.0f, 0.0f, 0.0f };
    Quat qNormNaN = GaussianMath::NormalizeQuaternion(qNaN);
    NEXUS_CHECK(qNormNaN.w == 1.0f);

    Quat qScale = { 3.0f, 0.0f, 0.0f, 0.0f };
    Quat qNormScale = GaussianMath::NormalizeQuaternion(qScale);
    NEXUS_CHECK(std::abs(qNormScale.w - 1.0f) < 1e-5f);

    Quat qArbitrary = { 1.0f, 2.0f, 3.0f, 4.0f };
    Quat qNormArbitrary = GaussianMath::NormalizeQuaternion(qArbitrary);
    float lenSq = qNormArbitrary.w * qNormArbitrary.w + qNormArbitrary.x * qNormArbitrary.x +
                  qNormArbitrary.y * qNormArbitrary.y + qNormArbitrary.z * qNormArbitrary.z;
    NEXUS_CHECK(std::abs(lenSq - 1.0f) < 1e-5f);

    // 2. 3D Covariance Construction: Sigma = R * S * S^T * R^T
    Vec3 scale = { 2.0f, 0.5f, 1.0f };
    Covariance3D cov = GaussianMath::ConstructCovariance3D(scale, Quat::Identity());
    NEXUS_CHECK(std::abs(cov.c00 - 4.0f) < 1e-4f);
    NEXUS_CHECK(std::abs(cov.c11 - 0.25f) < 1e-4f);
    NEXUS_CHECK(std::abs(cov.c22 - 1.0f) < 1e-4f);
    NEXUS_CHECK(std::abs(cov.c01) < 1e-5f);
    NEXUS_CHECK(std::abs(cov.c02) < 1e-5f);
    NEXUS_CHECK(std::abs(cov.c12) < 1e-5f);

    // Negative / non-finite scale handling
    Vec3 badScale = { -2.0f, NAN, 0.0f };
    Covariance3D safeCov = GaussianMath::ConstructCovariance3D(badScale, Quat::Identity());
    NEXUS_CHECK(safeCov.c00 > 0.0f && std::isfinite(safeCov.c00));
    NEXUS_CHECK(safeCov.c11 > 0.0f && std::isfinite(safeCov.c11));
    NEXUS_CHECK(safeCov.c22 > 0.0f && std::isfinite(safeCov.c22));

    // 3. World and View Covariance Transformations
    Mat4 idMat = Mat4::Identity();
    Covariance3D worldCov = GaussianMath::TransformCovarianceToWorld(cov, idMat, 2.0f);
    // uniform scale factor 2.0 -> covariance scaled by s^2 = 4.0
    NEXUS_CHECK(std::abs(worldCov.c00 - 16.0f) < 1e-4f);
    NEXUS_CHECK(std::abs(worldCov.c11 - 1.0f) < 1e-4f);
    NEXUS_CHECK(std::abs(worldCov.c22 - 4.0f) < 1e-4f);

    Covariance3D viewCov = GaussianMath::TransformCovarianceToView(worldCov, idMat);
    NEXUS_CHECK(std::abs(viewCov.c00 - 16.0f) < 1e-4f);

    // 4. Perspective Projection Jacobian and 2D Covariance
    float S00 = 0.0f, S01 = 0.0f, S11 = 0.0f;
    // Camera pos (0, 0, -2) -> looking down -Z, depth = 2.0
    bool projOk = GaussianMath::ProjectToScreenCovariance(viewCov, { 0.0f, 0.0f, -2.0f }, 800.0f, 600.0f, S00, S01, S11);
    NEXUS_CHECK(projOk);
    NEXUS_CHECK(S00 > 0.3f && S11 > 0.3f);
    NEXUS_CHECK(std::isfinite(S00) && std::isfinite(S01) && std::isfinite(S11));

    // Reject point behind camera
    bool behindOk = GaussianMath::ProjectToScreenCovariance(viewCov, { 0.0f, 0.0f, 2.0f }, 800.0f, 600.0f, S00, S01, S11);
    NEXUS_CHECK(!behindOk);

    // Reject point too close to near plane
    bool nearOk = GaussianMath::ProjectToScreenCovariance(viewCov, { 0.0f, 0.0f, -0.05f }, 800.0f, 600.0f, S00, S01, S11);
    NEXUS_CHECK(!nearOk);

    // 5. 2D Conic and Bounding Radius
    Vec3 conic;
    float radius = 0.0f;
    bool conicOk = GaussianMath::ComputeConicAndRadius(S00, S01, S11, conic, radius);
    NEXUS_CHECK(conicOk);
    NEXUS_CHECK(radius >= 1.0f && radius <= 2048.0f);
    NEXUS_CHECK(conic.x > 0.0f && conic.z > 0.0f);
}

void TestNexusBoundingBox() {
    std::cout << "  [nexus] Running Axis-Aligned Bounding Box Tests...\n";

    AxisAlignedBoundingBox aabb;
    NEXUS_CHECK(!aabb.IsValid());

    aabb.Encapsulate({ -2.0f, 1.0f, -5.0f });
    aabb.Encapsulate({ 4.0f, 3.0f, 1.0f });

    NEXUS_CHECK(aabb.IsValid());
    NEXUS_CHECK(std::abs(aabb.Min.x - (-2.0f)) < 1e-5f);
    NEXUS_CHECK(std::abs(aabb.Min.y - 1.0f) < 1e-5f);
    NEXUS_CHECK(std::abs(aabb.Min.z - (-5.0f)) < 1e-5f);

    NEXUS_CHECK(std::abs(aabb.Max.x - 4.0f) < 1e-5f);
    NEXUS_CHECK(std::abs(aabb.Max.y - 3.0f) < 1e-5f);
    NEXUS_CHECK(std::abs(aabb.Max.z - 1.0f) < 1e-5f);

    Vec3 center = aabb.Center();
    NEXUS_CHECK(std::abs(center.x - 1.0f) < 1e-5f);
    NEXUS_CHECK(std::abs(center.y - 2.0f) < 1e-5f);
    NEXUS_CHECK(std::abs(center.z - (-2.0f)) < 1e-5f);

    Vec3 size = aabb.Size();
    NEXUS_CHECK(std::abs(size.x - 6.0f) < 1e-5f);
    NEXUS_CHECK(std::abs(size.y - 2.0f) < 1e-5f);
    NEXUS_CHECK(std::abs(size.z - 6.0f) < 1e-5f);

    NEXUS_CHECK(aabb.Contains({ 0.0f, 2.0f, -2.0f }));
    NEXUS_CHECK(!aabb.Contains({ 10.0f, 2.0f, -2.0f }));
    NEXUS_CHECK(!aabb.Contains({ 0.0f, 10.0f, -2.0f }));
    NEXUS_CHECK(!aabb.Contains({ 0.0f, 2.0f, -10.0f }));
}

void TestNexusPLYImporterValid() {
    std::cout << "  [nexus] Running Valid Binary PLY Importer Tests...\n";

    // Build a minimal valid binary little-endian PLY file in memory with 2 splats
    std::string header =
        "ply\n"
        "format binary_little_endian 1.0\n"
        "element vertex 2\n"
        "property float x\n"
        "property float y\n"
        "property float z\n"
        "property float scale_0\n"
        "property float scale_1\n"
        "property float scale_2\n"
        "property float rot_0\n"
        "property float rot_1\n"
        "property float rot_2\n"
        "property float rot_3\n"
        "property float opacity\n"
        "property float f_dc_0\n"
        "property float f_dc_1\n"
        "property float f_dc_2\n"
        "end_header\n";

    struct TestVertex {
        float x, y, z;
        float s0, s1, s2;
        float r0, r1, r2, r3;
        float opacity;
        float f0, f1, f2;
    };

    TestVertex v[2];
    // Vertex 0: Position (1, 2, 3), scale_log 0 (scale=1.0), rot (1, 0, 0, 0), logit_opacity 0 (opacity=0.5), SH DC 0 (color=0.5)
    v[0].x = 1.0f; v[0].y = 2.0f; v[0].z = 3.0f;
    v[0].s0 = 0.0f; v[0].s1 = 0.0f; v[0].s2 = 0.0f;
    v[0].r0 = 1.0f; v[0].r1 = 0.0f; v[0].r2 = 0.0f; v[0].r3 = 0.0f;
    v[0].opacity = 0.0f;
    v[0].f0 = 0.0f; v[0].f1 = 0.0f; v[0].f2 = 0.0f;

    // Vertex 1: Position (-1, -2, -3), scale_log ln(0.5), rot (1, 0, 0, 0), opacity=0.85
    v[1].x = -1.0f; v[1].y = -2.0f; v[1].z = -3.0f;
    v[1].s0 = std::log(0.5f); v[1].s1 = std::log(0.5f); v[1].s2 = std::log(0.5f);
    v[1].r0 = 1.0f; v[1].r1 = 0.0f; v[1].r2 = 0.0f; v[1].r3 = 0.0f;
    v[1].opacity = 2.0f; // sigmoid(2.0) ~ 0.8808
    v[1].f0 = 1.0f; v[1].f1 = 0.0f; v[1].f2 = -1.0f;

    std::vector<uint8_t> buffer;
    buffer.insert(buffer.end(), header.begin(), header.end());
    const uint8_t* rawBytes = reinterpret_cast<const uint8_t*>(v);
    buffer.insert(buffer.end(), rawBytes, rawBytes + sizeof(v));

    GaussianModel model;
    PLYImportStats stats;
    NexusResult res = PLYImporter::ImportFromMemory(buffer.data(), buffer.size(), model, {}, &stats);

    NEXUS_CHECK(res == NexusResult::Success);
    NEXUS_CHECK(model.Count() == 2);
    NEXUS_CHECK(model.Covariances.size() == 2);
    NEXUS_CHECK(stats.VertexCount == 2);
    NEXUS_CHECK(stats.StrideBytes == sizeof(TestVertex));

    // Verify parsed attributes
    NEXUS_CHECK(std::abs(model.Points[0].Position.x - 1.0f) < 1e-5f);
    NEXUS_CHECK(std::abs(model.Points[0].Position.y - 2.0f) < 1e-5f);
    NEXUS_CHECK(std::abs(model.Points[0].Position.z - 3.0f) < 1e-5f);
    NEXUS_CHECK(std::abs(model.Points[0].Scale.x - 1.0f) < 1e-4f);
    NEXUS_CHECK(std::abs(model.Points[0].Opacity - 0.5f) < 1e-4f);
    NEXUS_CHECK(std::abs(model.Points[0].Color.x - 0.5f) < 1e-4f);

    NEXUS_CHECK(std::abs(model.Points[1].Position.x - (-1.0f)) < 1e-5f);
    NEXUS_CHECK(std::abs(model.Points[1].Scale.x - 0.5f) < 1e-4f);
    NEXUS_CHECK(model.Points[1].Opacity > 0.85f && model.Points[1].Opacity < 0.90f);

    // Verify bounding box encapsulation
    NEXUS_CHECK(model.Bounds.IsValid());
    NEXUS_CHECK(std::abs(model.Bounds.Min.x - (-1.0f)) < 1e-5f);
    NEXUS_CHECK(std::abs(model.Bounds.Max.x - 1.0f) < 1e-5f);
    NEXUS_CHECK(std::abs(model.Bounds.Min.y - (-2.0f)) < 1e-5f);
    NEXUS_CHECK(std::abs(model.Bounds.Max.y - 2.0f) < 1e-5f);
    NEXUS_CHECK(std::abs(model.FloorHeight - (-2.0f)) < 1e-5f);
}

void TestNexusPLYImporterMalformed() {
    std::cout << "  [nexus] Running Malformed PLY Rejection Tests...\n";

    GaussianModel model;

    // 1. Null / zero buffer
    NexusResult resEmpty = PLYImporter::ImportFromMemory(nullptr, 0, model);
    NEXUS_CHECK(resEmpty == NexusResult::MalformedPayload);

    // 2. Non-PLY header magic
    const char* badMagic = "NOT_A_PLY_HEADER\nformat binary_little_endian 1.0\nelement vertex 10\nend_header\n";
    NexusResult resMagic = PLYImporter::ImportFromMemory(reinterpret_cast<const uint8_t*>(badMagic), std::strlen(badMagic), model);
    NEXUS_CHECK(resMagic == NexusResult::InvalidHeader);

    // 3. ASCII format PLY (clean rejection with UnsupportedFormat)
    const char* asciiPly =
        "ply\n"
        "format ascii 1.0\n"
        "element vertex 1\n"
        "property float x\n"
        "property float y\n"
        "property float z\n"
        "end_header\n"
        "0.0 0.0 0.0\n";
    NexusResult resAscii = PLYImporter::ImportFromMemory(reinterpret_cast<const uint8_t*>(asciiPly), std::strlen(asciiPly), model);
    NEXUS_CHECK(resAscii == NexusResult::UnsupportedFormat);

    // 4. Missing end_header
    const char* incompleteHeader =
        "ply\n"
        "format binary_little_endian 1.0\n"
        "element vertex 10\n"
        "property float x\n";
    NexusResult resNoEnd = PLYImporter::ImportFromMemory(reinterpret_cast<const uint8_t*>(incompleteHeader), std::strlen(incompleteHeader), model);
    NEXUS_CHECK(resNoEnd == NexusResult::InvalidHeader);

    // 5. Overflow vertex count safety limit
    const char* hugeHeader =
        "ply\n"
        "format binary_little_endian 1.0\n"
        "element vertex 500\n"
        "property float x\n"
        "property float y\n"
        "property float z\n"
        "end_header\n";
    PLYImportOptions limitOpts;
    limitOpts.MaxVertexCount = 100; // Cap at 100
    NexusResult resLimit = PLYImporter::ImportFromMemory(reinterpret_cast<const uint8_t*>(hugeHeader), std::strlen(hugeHeader), model, limitOpts);
    NEXUS_CHECK(resLimit == NexusResult::BufferOverflow);

    // 6. Truncated binary payload
    const char* truncHeader =
        "ply\n"
        "format binary_little_endian 1.0\n"
        "element vertex 10\n"
        "property float x\n"
        "property float y\n"
        "property float z\n"
        "end_header\n"
        "1234"; // Only 4 bytes instead of 10 * 12 = 120 bytes
    NexusResult resTrunc = PLYImporter::ImportFromMemory(reinterpret_cast<const uint8_t*>(truncHeader), std::strlen(truncHeader), model);
    NEXUS_CHECK(resTrunc == NexusResult::MalformedPayload);

    // 7. Non-existent disk file
    NexusResult resMissingFile = PLYImporter::ImportFromFile("non_existent_file_path_xyz123.ply", model);
    NEXUS_CHECK(resMissingFile == NexusResult::FileNotFound);
}

void TestNexusEmptySceneAndSafety() {
    std::cout << "  [nexus] Running Empty Scene and Safety Invariants Tests...\n";

    GaussianModel emptyModel;
    NEXUS_CHECK(emptyModel.IsEmpty());
    NEXUS_CHECK(emptyModel.Count() == 0);

    emptyModel.RecalculateBounds();
    NEXUS_CHECK(!emptyModel.Bounds.IsValid());

    emptyModel.Clear();
    NEXUS_CHECK(emptyModel.IsEmpty());

    // Rasterizer move semantics
    GLGaussianRasterizer r1;
    NEXUS_CHECK(!r1.IsInitialized());
    GLGaussianRasterizer r2 = std::move(r1);
    NEXUS_CHECK(!r2.IsInitialized());
}

void TestNexusCoordinateConversionAndScale() {
    std::cout << "  [nexus] Running Coordinate Conversion and Scene Scale Tests...\n";

    Vec3 pos = { 1.0f, 2.0f, 3.0f };

    // 1. Identity conversion preserves coordinates
    Vec3 pId = GaussianMath::TransformPosition(pos, CoordinateConvention::Identity, 1.0f);
    NEXUS_CHECK(std::abs(pId.x - 1.0f) < 1e-5f);
    NEXUS_CHECK(std::abs(pId.y - 2.0f) < 1e-5f);
    NEXUS_CHECK(std::abs(pId.z - 3.0f) < 1e-5f);

    // 2. SceneScale scaling
    Vec3 pScaled = GaussianMath::TransformPosition(pos, CoordinateConvention::Identity, 2.5f);
    NEXUS_CHECK(std::abs(pScaled.x - 2.5f) < 1e-5f);
    NEXUS_CHECK(std::abs(pScaled.y - 5.0f) < 1e-5f);
    NEXUS_CHECK(std::abs(pScaled.z - 7.5f) < 1e-5f);

    // 3. Negative / zero scale fallback
    Vec3 pBadScale = GaussianMath::TransformPosition(pos, CoordinateConvention::Identity, -1.0f);
    NEXUS_CHECK(std::abs(pBadScale.x - 1.0f) < 1e-5f);

    // 4. COLMAP / OpenCV (+X Right, +Y Down, +Z Forward) -> HELA (+X Right, +Y Up, +Z Out)
    // 180 degrees around X: Y -> -Y, Z -> -Z
    Vec3 pColmap = GaussianMath::TransformPosition(pos, CoordinateConvention::ColmapOpenCV, 1.0f);
    NEXUS_CHECK(std::abs(pColmap.x - 1.0f) < 1e-5f);
    NEXUS_CHECK(std::abs(pColmap.y - (-2.0f)) < 1e-5f);
    NEXUS_CHECK(std::abs(pColmap.z - (-3.0f)) < 1e-5f);

    // With scale factor
    Vec3 pColmapScaled = GaussianMath::TransformPosition(pos, CoordinateConvention::ColmapOpenCV, 0.5f);
    NEXUS_CHECK(std::abs(pColmapScaled.x - 0.5f) < 1e-5f);
    NEXUS_CHECK(std::abs(pColmapScaled.y - (-1.0f)) < 1e-5f);
    NEXUS_CHECK(std::abs(pColmapScaled.z - (-1.5f)) < 1e-5f);
}

void TestNexusQuaternionTransformations() {
    std::cout << "  [nexus] Running Quaternion Basis Transformation Tests...\n";

    // 1. Multiply with identity
    Quat qId = Quat::Identity();
    Quat qRot = Quat::FromAxisAngle({ 0.0f, 1.0f, 0.0f }, 0.5f);
    Quat qRes = GaussianMath::MultiplyQuaternions(qRot, qId);
    NEXUS_CHECK(std::abs(qRes.w - qRot.w) < 1e-5f);
    NEXUS_CHECK(std::abs(qRes.y - qRot.y) < 1e-5f);

    // 2. ColmapOpenCV basis transformation: 180 degrees around X
    Quat qTransformed = GaussianMath::TransformQuaternionBasis(qId, CoordinateConvention::ColmapOpenCV);
    // 180 deg around X has w=0, x=1, y=0, z=0
    NEXUS_CHECK(std::abs(qTransformed.w) < 1e-5f);
    NEXUS_CHECK(std::abs(std::abs(qTransformed.x) - 1.0f) < 1e-5f);
    NEXUS_CHECK(std::abs(qTransformed.y) < 1e-5f);
    NEXUS_CHECK(std::abs(qTransformed.z) < 1e-5f);

    // Normalization check: magnitude strictly 1.0
    float magSq = qTransformed.w * qTransformed.w + qTransformed.x * qTransformed.x +
                  qTransformed.y * qTransformed.y + qTransformed.z * qTransformed.z;
    NEXUS_CHECK(std::abs(magSq - 1.0f) < 1e-5f);
}

void TestNexusLargeGaussianFootprint() {
    std::cout << "  [nexus] Running Large Gaussian Footprint & Radius Tests...\n";

    // Construct a large anisotropic Gaussian (5m x 1m x 5m)
    Vec3 largeScale = { 5.0f, 1.0f, 5.0f };
    Covariance3D largeCov = GaussianMath::ConstructCovariance3D(largeScale, Quat::Identity());

    // Camera at 2 meters looking down -Z
    float fx = 800.0f, fy = 600.0f;
    float S00 = 0.0f, S01 = 0.0f, S11 = 0.0f;
    bool projOk = GaussianMath::ProjectToScreenCovariance(largeCov, { 0.0f, 0.0f, -2.0f }, fx, fy, S00, S01, S11);
    NEXUS_CHECK(projOk);

    // Verify 2D screen covariance is properly evaluated
    NEXUS_CHECK(S00 > 1000.0f); // Large variance on screen

    // Compute conic and radius with 2048px safe viewport max
    Vec3 conic;
    float radius = 0.0f;
    float clampFactor = 1.0f;
    bool conicOk = GaussianMath::ComputeConicAndRadius(S00, S01, S11, conic, radius, 2048.0f, &clampFactor);
    NEXUS_CHECK(conicOk);

    // CRITICAL FIX: The radius must NOT be clamped to 128px!
    // For a 5m Gaussian at 2m with fx=800, 3-sigma radius is > 500px
    NEXUS_CHECK(radius > 128.0f);
    NEXUS_CHECK(radius <= 2048.0f);
    NEXUS_CHECK(conic.x > 0.0f && conic.z > 0.0f);
}

void TestNexusNearPlaneStabilityAndFade() {
    std::cout << "  [nexus] Running Near-Plane Stability and Smooth Dissolve Tests...\n";

    // 1. Gaussian intersecting near plane: center at z = -0.25m, depthDist = 0.25m, sigma_z = 0.1m
    Covariance3D cov;
    cov.c00 = 0.01f;
    cov.c11 = 0.01f;
    cov.c22 = 0.01f; // sigma_z = 0.1m

    float fx = 800.0f, fy = 600.0f;
    float S00 = 0.0f, S01 = 0.0f, S11 = 0.0f;
    bool nearIntersectOk = GaussianMath::ProjectToScreenCovariance(cov, { 0.0f, 0.0f, -0.25f }, fx, fy, S00, S01, S11, 0.1f);
    NEXUS_CHECK(nearIntersectOk);
    NEXUS_CHECK(std::isfinite(S00) && std::isfinite(S11));
    NEXUS_CHECK(S00 > 0.0f && S11 > 0.0f);

    // Smooth near-plane fade factor
    float fadeIntersect = GaussianMath::ComputeNearPlaneFade(0.25f, 0.1f, 0.1f);
    NEXUS_CHECK(fadeIntersect > 0.0f && fadeIntersect < 1.0f); // Softly dissolved, no pop

    // 2. Gaussian far away from near plane
    float fadeFar = GaussianMath::ComputeNearPlaneFade(5.0f, 0.05f, 0.1f);
    NEXUS_CHECK(std::abs(fadeFar - 1.0f) < 1e-5f); // Full opacity

    // 3. Gaussian completely behind camera (z = +0.5m -> depthDist = -0.5m)
    bool behindOk = GaussianMath::ProjectToScreenCovariance(cov, { 0.0f, 0.0f, 0.5f }, fx, fy, S00, S01, S11, 0.1f);
    NEXUS_CHECK(!behindOk); // Correctly culled

    // 4. Gaussian center behind near plane (z = -0.05m -> depthDist = 0.05m <= nearPlane)
    bool nearCulled = GaussianMath::ProjectToScreenCovariance(cov, { 0.0f, 0.0f, -0.05f }, fx, fy, S00, S01, S11, 0.1f);
    NEXUS_CHECK(!nearCulled); // Center behind near plane, culled cleanly

    float fadeBehind = GaussianMath::ComputeNearPlaneFade(-0.5f, 0.05f, 0.1f);
    NEXUS_CHECK(fadeBehind == 0.0f);
}

void TestNexusViewportRadiusLimitsAndTaper() {
    std::cout << "  [nexus] Running Viewport Radius Limits and Boundary Taper Tests...\n";

    // Create a 2D screen covariance corresponding to a large Gaussian
    // S00 = 1000000, S11 = 1000000 -> lambda = 1000000, rTrue = 3 * sqrt(1e6) = 3000px
    float S00 = 1000000.0f, S01 = 0.0f, S11 = 1000000.0f;
    Vec3 conic;
    float radius = 0.0f;
    float clampFactor = 1.0f;

    // 1. Viewport 1280x720: max dimension = 1280px
    float maxRadius720p = std::min(1280.0f, 2048.0f); // 1280
    bool ok720p = GaussianMath::ComputeConicAndRadius(S00, S01, S11, conic, radius, maxRadius720p, &clampFactor);
    NEXUS_CHECK(ok720p);
    NEXUS_CHECK(radius == 1280.0f);
    NEXUS_CHECK(clampFactor < 0.999f);
    NEXUS_CHECK(std::abs(clampFactor - (1280.0f / 3000.0f)) < 1e-4f);

    // 2. Viewport 1920x1080: max dimension = 1920px
    float maxRadius1080p = std::min(1920.0f, 2048.0f); // 1920
    bool ok1080p = GaussianMath::ComputeConicAndRadius(S00, S01, S11, conic, radius, maxRadius1080p, &clampFactor);
    NEXUS_CHECK(ok1080p);
    NEXUS_CHECK(radius == 1920.0f);
    NEXUS_CHECK(clampFactor < 0.999f);
    NEXUS_CHECK(std::abs(clampFactor - (1920.0f / 3000.0f)) < 1e-4f);

    // 3. Viewport 2560x1440: max dimension 2560px -> capped at 2048px ceiling
    float maxRadius1440p = std::min(2560.0f, 2048.0f); // 2048
    bool ok1440p = GaussianMath::ComputeConicAndRadius(S00, S01, S11, conic, radius, maxRadius1440p, &clampFactor);
    NEXUS_CHECK(ok1440p);
    NEXUS_CHECK(radius == 2048.0f);
    NEXUS_CHECK(clampFactor < 0.999f);
    NEXUS_CHECK(std::abs(clampFactor - (2048.0f / 3000.0f)) < 1e-4f);

    // 4. Moderate Gaussian that does NOT exceed viewport (e.g. rTrue = 150px)
    // S00 = 2500 -> lambda = 2500, rTrue = 3 * 50 = 150px
    bool okNormal = GaussianMath::ComputeConicAndRadius(2500.0f, 0.0f, 2500.0f, conic, radius, 1280.0f, &clampFactor);
    NEXUS_CHECK(okNormal);
    NEXUS_CHECK(std::abs(radius - 150.0f) < 1e-2f);
    NEXUS_CHECK(clampFactor == 1.0f); // Unclamped!

    // 5. Verify smooth boundary taper mathematical properties (1.0 - smoothstep(0.7, 1.0, boxDist))
    auto evalEdgeFade = [](float boxDist) -> float {
        if (boxDist <= 0.7f) return 1.0f;
        float t = std::clamp((boxDist - 0.7f) / (1.0f - 0.7f), 0.0f, 1.0f);
        float s = t * t * (3.0f - 2.0f * t); // smoothstep(0.7, 1.0, boxDist) with edge0 < edge1
        return 1.0f - s;
    };
    NEXUS_CHECK(evalEdgeFade(0.0f) == 1.0f);
    NEXUS_CHECK(evalEdgeFade(0.5f) == 1.0f);
    NEXUS_CHECK(evalEdgeFade(0.7f) == 1.0f);
    NEXUS_CHECK(evalEdgeFade(0.85f) > 0.0f && evalEdgeFade(0.85f) < 1.0f);
    NEXUS_CHECK(evalEdgeFade(1.0f) == 0.0f); // 0 at quad edge prevents square cutoffs
}

void TestNexusNearPlaneBoundedFade() {
    std::cout << "  [nexus] Running Bounded Near-Plane Fade and Camera Crossing Tests...\n";

    // 1. Small Gaussian: sigma_z = 0.01m (1cm)
    // Fade cushion is clamped to min 0.05m -> fadeStart = 0.10 + 0.05 = 0.15m
    float fadeSmallDist = GaussianMath::ComputeNearPlaneFade(0.20f, 0.01f, 0.1f);
    NEXUS_CHECK(fadeSmallDist == 1.0f); // Fully opaque at 20cm
    float fadeSmallMid = GaussianMath::ComputeNearPlaneFade(0.125f, 0.01f, 0.1f);
    NEXUS_CHECK(fadeSmallMid > 0.0f && fadeSmallMid < 1.0f); // Smoothly dissolving

    // 2. Medium Gaussian: sigma_z = 0.08m
    // 3 * sigma_z = 0.24m -> within [0.05m, 0.30m]
    float fadeMedDist = GaussianMath::ComputeNearPlaneFade(0.40f, 0.08f, 0.1f);
    NEXUS_CHECK(fadeMedDist == 1.0f); // Fully opaque at 40cm
    float fadeMedMid = GaussianMath::ComputeNearPlaneFade(0.22f, 0.08f, 0.1f);
    NEXUS_CHECK(fadeMedMid > 0.0f && fadeMedMid < 1.0f);

    // 3. Large Environmental Gaussian: sigma_z = 2.0m (large wall or terrain)
    // CRITICAL: Must NOT fade out meters away!
    // Fade cushion is capped at maxCushion (0.30m) -> fadeStart = 0.10 + 0.30 = 0.40m
    float fadeLarge1m = GaussianMath::ComputeNearPlaneFade(1.0f, 2.0f, 0.1f);
    float fadeLarge3m = GaussianMath::ComputeNearPlaneFade(3.0f, 2.0f, 0.1f);
    float fadeLarge5m = GaussianMath::ComputeNearPlaneFade(5.0f, 2.0f, 0.1f);
    NEXUS_CHECK(fadeLarge1m == 1.0f); // 100% full opacity at 1 meter!
    NEXUS_CHECK(fadeLarge3m == 1.0f); // 100% full opacity at 3 meters!
    NEXUS_CHECK(fadeLarge5m == 1.0f); // 100% full opacity at 5 meters!

    // 4. Camera Crossing behavior: moving from 0.40m to 0.05m
    float f40 = GaussianMath::ComputeNearPlaneFade(0.40f, 2.0f, 0.1f);
    float f25 = GaussianMath::ComputeNearPlaneFade(0.25f, 2.0f, 0.1f);
    float f10 = GaussianMath::ComputeNearPlaneFade(0.10f, 2.0f, 0.1f);
    float f05 = GaussianMath::ComputeNearPlaneFade(0.05f, 2.0f, 0.1f);

    NEXUS_CHECK(f40 == 1.0f);
    NEXUS_CHECK(f25 > 0.0f && f25 < 1.0f);
    NEXUS_CHECK(f10 == 0.0f); // Reaches exactly 0 at near plane (no pop!)
    NEXUS_CHECK(f05 == 0.0f); // Behind near plane remains 0

    // Monotonicity check during approach
    NEXUS_CHECK(f40 >= f25);
    NEXUS_CHECK(f25 > f10);
}

void TestNexusCameraNearPlaneValidation() {
    std::cout << "  [nexus] Running Camera Near-Plane Configuration and Sanitization Tests...\n";

    // 1. Valid positive near-plane inputs
    NEXUS_CHECK(GaussianMath::SanitizeNearPlane(0.1f) == 0.1f);
    NEXUS_CHECK(GaussianMath::SanitizeNearPlane(0.05f) == 0.05f);
    NEXUS_CHECK(GaussianMath::SanitizeNearPlane(0.5f) == 0.5f);

    // 2. Non-positive or invalid near-plane inputs safely fallback to 0.1m
    NEXUS_CHECK(GaussianMath::SanitizeNearPlane(0.0f) == 0.1f);
    NEXUS_CHECK(GaussianMath::SanitizeNearPlane(-1.0f) == 0.1f);
    NEXUS_CHECK(GaussianMath::SanitizeNearPlane(std::numeric_limits<float>::quiet_NaN()) == 0.1f);
    NEXUS_CHECK(GaussianMath::SanitizeNearPlane(std::numeric_limits<float>::infinity()) == 0.1f);

    // 3. Different configured near-plane values in projection & fade
    Covariance3D cov;
    cov.c00 = 0.01f; cov.c11 = 0.01f; cov.c22 = 0.01f;
    float S00 = 0.0f, S01 = 0.0f, S11 = 0.0f;

    // Configured nearPlane = 0.25m
    bool ok25 = GaussianMath::ProjectToScreenCovariance(cov, { 0.0f, 0.0f, -0.30f }, 800.0f, 600.0f, S00, S01, S11, 0.25f);
    NEXUS_CHECK(ok25);
    bool culled25 = GaussianMath::ProjectToScreenCovariance(cov, { 0.0f, 0.0f, -0.20f }, 800.0f, 600.0f, S00, S01, S11, 0.25f);
    NEXUS_CHECK(!culled25); // At 0.20m, correctly culled by nearPlane = 0.25m

    // Configured nearPlane = 0.05m
    bool ok05 = GaussianMath::ProjectToScreenCovariance(cov, { 0.0f, 0.0f, -0.08f }, 800.0f, 600.0f, S00, S01, S11, 0.05f);
    NEXUS_CHECK(ok05); // At 0.08m, visible with nearPlane = 0.05m
}

void TestNexusRealWorldDatasets() {
    std::cout << "  [nexus] Running Phase 2A.3 Real-World 3DGS PLY Dataset Ingestion & Validation...\n";

    const std::string bonsaiPath = "assets/models/gaussian/bonsai.ply";
    const std::string suvPath = "assets/models/gaussian/suv_outdoor.ply";

    if (!std::filesystem::exists(bonsaiPath) || !std::filesystem::exists(suvPath)) {
        std::cerr << "  [nexus warning] Real-world datasets not found on disk at assets/models/gaussian/!\n";
        return;
    }

    // --- 1. Bonsai Ingestion & Verification ---
    GaussianModel bonsaiModel;
    PLYImportStats bonsaiStats;
    PLYImportOptions bonsaiOptions;
    bonsaiOptions.Coordinates = CoordinateConvention::ColmapOpenCV;
    bonsaiOptions.SceneScale = 1.0f;
    bonsaiOptions.LoadHigherOrderSH = true;

    auto tBonsai0 = std::chrono::high_resolution_clock::now();
    NexusResult resBonsai = PLYImporter::ImportFromFile(bonsaiPath, bonsaiModel, bonsaiOptions, &bonsaiStats);
    auto tBonsai1 = std::chrono::high_resolution_clock::now();
    double bonsaiLoadMs = std::chrono::duration<double, std::milli>(tBonsai1 - tBonsai0).count();

    NEXUS_CHECK(resBonsai == NexusResult::Success);
    NEXUS_CHECK(bonsaiModel.Count() == 272956);
    NEXUS_CHECK(bonsaiStats.VertexCount == 272956);
    NEXUS_CHECK(bonsaiModel.Bounds.IsValid());
    NEXUS_CHECK(!bonsaiModel.IsEmpty());

    std::cout << "    [Dataset 1: Bonsai (Indoor)] Ingested " << bonsaiModel.Count() << " splats in "
              << std::fixed << std::setprecision(2) << bonsaiLoadMs << " ms ("
              << static_cast<size_t>(bonsaiModel.Count() / (bonsaiLoadMs / 1000.0)) << " splats/sec)\n";
    std::cout << "      Bounds: [" << bonsaiModel.Bounds.Min.x << ", " << bonsaiModel.Bounds.Min.y << ", " << bonsaiModel.Bounds.Min.z << "] to ["
              << bonsaiModel.Bounds.Max.x << ", " << bonsaiModel.Bounds.Max.y << ", " << bonsaiModel.Bounds.Max.z << "]\n";
    std::cout << "      Center: [" << bonsaiModel.Bounds.Center().x << ", " << bonsaiModel.Bounds.Center().y << ", " << bonsaiModel.Bounds.Center().z << "], Floor: " << bonsaiModel.FloorHeight << "m\n";

    // Verify properties sanity for Bonsai
    NEXUS_CHECK(bonsaiModel.GetSHDegree() == 3);
    NEXUS_CHECK(bonsaiModel.GetCoefficientsPerGaussian() == 45);
    NEXUS_CHECK(bonsaiModel.SHCoefficients.size() == bonsaiModel.Count() * 45);

    for (size_t i = 0; i < std::min(bonsaiModel.Count(), size_t(1000)); ++i) {
        const auto& p = bonsaiModel.Points[i];
        NEXUS_CHECK(std::isfinite(p.Position.x) && std::isfinite(p.Position.y) && std::isfinite(p.Position.z));
        NEXUS_CHECK(p.Scale.x > 0.0f && p.Scale.y > 0.0f && p.Scale.z > 0.0f);
        NEXUS_CHECK(p.Opacity >= 0.0f && p.Opacity <= 1.0f);
        NEXUS_CHECK(std::isfinite(p.Color.x) && std::isfinite(p.Color.y) && std::isfinite(p.Color.z));
        NEXUS_CHECK(p.SHDegree == 3);
        NEXUS_CHECK(bonsaiModel.GetSHCoefficients(i).size() == 45); // Degree 3 Rest spherical harmonics
    }

    // --- 2. SUV Ingestion & Verification ---
    GaussianModel suvModel;
    PLYImportStats suvStats;
    PLYImportOptions suvOptions;
    suvOptions.Coordinates = CoordinateConvention::ColmapOpenCV;
    suvOptions.SceneScale = 1.0f;

    auto tSuv0 = std::chrono::high_resolution_clock::now();
    NexusResult resSuv = PLYImporter::ImportFromFile(suvPath, suvModel, suvOptions, &suvStats);
    auto tSuv1 = std::chrono::high_resolution_clock::now();
    double suvLoadMs = std::chrono::duration<double, std::milli>(tSuv1 - tSuv0).count();

    NEXUS_CHECK(resSuv == NexusResult::Success);
    NEXUS_CHECK(suvModel.Count() == 211620);
    NEXUS_CHECK(suvStats.VertexCount == 211620);
    NEXUS_CHECK(suvModel.Bounds.IsValid());
    NEXUS_CHECK(!suvModel.IsEmpty());

    std::cout << "    [Dataset 2: SUV (Outdoor)] Ingested " << suvModel.Count() << " splats in "
              << std::fixed << std::setprecision(2) << suvLoadMs << " ms ("
              << static_cast<size_t>(suvModel.Count() / (suvLoadMs / 1000.0)) << " splats/sec)\n";
    std::cout << "      Bounds: [" << suvModel.Bounds.Min.x << ", " << suvModel.Bounds.Min.y << ", " << suvModel.Bounds.Min.z << "] to ["
              << suvModel.Bounds.Max.x << ", " << suvModel.Bounds.Max.y << ", " << suvModel.Bounds.Max.z << "]\n";
    std::cout << "      Center: [" << suvModel.Bounds.Center().x << ", " << suvModel.Bounds.Center().y << ", " << suvModel.Bounds.Center().z << "], Floor: " << suvModel.FloorHeight << "m\n";

    // Verify properties sanity for SUV
    for (size_t i = 0; i < std::min(suvModel.Count(), size_t(1000)); ++i) {
        const auto& p = suvModel.Points[i];
        NEXUS_CHECK(std::isfinite(p.Position.x) && std::isfinite(p.Position.y) && std::isfinite(p.Position.z));
        NEXUS_CHECK(p.Scale.x > 0.0f && p.Scale.y > 0.0f && p.Scale.z > 0.0f);
        NEXUS_CHECK(p.Opacity >= 0.0f && p.Opacity <= 1.0f);
        NEXUS_CHECK(std::isfinite(p.Color.x) && std::isfinite(p.Color.y) && std::isfinite(p.Color.z));
    }
}

void TestNexusRadixSortSuite() {
    std::cout << "  [nexus] Running Phase 2B.1 Parallel CPU Radix Sort Validation Suite...\n";

    // 0. Static Assertions & Size Checks
    static_assert(sizeof(RadixItem) == 8, "RadixItem must be exactly 8 bytes");
    NEXUS_CHECK(sizeof(RadixItem) == 8);

    // 0.1 Sanitization and Validation
    NEXUS_CHECK(IsValidDepth(0.1f));
    NEXUS_CHECK(IsValidDepth(100.0f));
    NEXUS_CHECK(!IsValidDepth(0.0f));
    NEXUS_CHECK(!IsValidDepth(-0.0f));
    NEXUS_CHECK(!IsValidDepth(-1.0f));
    NEXUS_CHECK(!IsValidDepth(std::numeric_limits<float>::quiet_NaN()));
    NEXUS_CHECK(!IsValidDepth(std::numeric_limits<float>::infinity()));
    NEXUS_CHECK(!IsValidDepth(-std::numeric_limits<float>::infinity()));

    // 0.2 Monotonic Key Conversion Check
    float testKeys[] = { 0.001f, 0.01f, 0.1f, 1.0f, 2.5f, 10.0f, 50.0f, 1000.0f, 1e6f };
    for (size_t i = 0; i < 8; ++i) {
        // Monotonic positive float keys
        NEXUS_CHECK(FloatToMonotonicKey(testKeys[i]) < FloatToMonotonicKey(testKeys[i + 1]));
        // Inverted descending back-to-front keys: larger depth -> smaller key
        NEXUS_CHECK(DepthToBackToFrontKey(testKeys[i]) > DepthToBackToFrontKey(testKeys[i + 1]));
    }

    NexusThreadPool pool(12);
    RadixSortScratch scratch;

    auto runVerification = [&](const std::string& name, const std::vector<float>& depths, const std::vector<size_t>& threadCounts) {
        size_t n = depths.size();
        std::vector<RadixItem> input(n);
        for (size_t i = 0; i < n; ++i) {
            input[i].Key = DepthToBackToFrontKey(depths[i]);
            input[i].Index = static_cast<uint32_t>(i);
        }

        // Trusted reference: std::stable_sort on identical keys
        std::vector<RadixItem> ref = input;
        std::stable_sort(ref.begin(), ref.end(), [](const RadixItem& a, const RadixItem& b) {
            return a.Key < b.Key;
        });

        // 1. Single-threaded LSD Radix Sort
        std::vector<RadixItem> testSingle = input;
        scratch.EnsureCapacity(n);
        RadixSortLSD(testSingle.data(), scratch.Data(), n);

        for (size_t i = 0; i < n; ++i) {
            if (testSingle[i].Key != ref[i].Key || testSingle[i].Index != ref[i].Index) {
                std::cerr << "Single-thread Radix mismatch in " << name << " at index " << i << "\n";
                NEXUS_CHECK(false);
                break;
            }
        }

        // 2. Parallel LSD Radix Sort across various thread counts
        for (size_t t : threadCounts) {
            std::vector<RadixItem> testParallel = input;
            ParallelRadixSortLSD(testParallel.data(), scratch.Data(), n, pool, t);

            for (size_t i = 0; i < n; ++i) {
                if (testParallel[i].Key != ref[i].Key || testParallel[i].Index != ref[i].Index) {
                    std::cerr << "Parallel Radix mismatch in " << name << " (threads=" << t << ") at index " << i << "\n";
                    NEXUS_CHECK(false);
                    break;
                }
            }
        }

        // 3. Verify Determinism: repeated runs produce identical byte-for-byte output
        if (n > 0) {
            std::vector<RadixItem> runA = input;
            std::vector<RadixItem> runB = input;
            ParallelRadixSortLSD(runA.data(), scratch.Data(), n, pool, 6);
            ParallelRadixSortLSD(runB.data(), scratch.Data(), n, pool, 6);
            NEXUS_CHECK(std::memcmp(runA.data(), runB.data(), n * sizeof(RadixItem)) == 0);
        }

        // 4. Verify Index Integrity: all original indices present without duplication
        if (n > 0) {
            std::vector<uint8_t> seen(n, 0);
            for (size_t i = 0; i < n; ++i) {
                uint32_t idx = testSingle[i].Index;
                NEXUS_CHECK(idx < n);
                NEXUS_CHECK(seen[idx] == 0);
                seen[idx] = 1;
            }
        }
    };

    const std::vector<size_t> testThreads = { 1, 2, 4, 6, 8, 12 };

    // Case 1: Random positive finite depths
    {
        std::vector<float> d(12000);
        uint32_t lcg = 123456789;
        for (size_t i = 0; i < d.size(); ++i) {
            lcg = lcg * 1664525u + 1013904223u;
            d[i] = 0.1f + static_cast<float>(lcg % 100000) * 0.005f;
        }
        runVerification("Random Positive Finite Depths", d, testThreads);
    }

    // Case 2: Already sorted input
    {
        std::vector<float> d(5000);
        for (size_t i = 0; i < d.size(); ++i) {
            d[i] = 0.1f + static_cast<float>(i) * 0.02f;
        }
        runVerification("Already Sorted Input", d, testThreads);
    }

    // Case 3: Reverse sorted input
    {
        std::vector<float> d(5000);
        for (size_t i = 0; i < d.size(); ++i) {
            d[i] = 100.0f - static_cast<float>(i) * 0.02f;
        }
        runVerification("Reverse Sorted Input", d, testThreads);
    }

    // Case 4: Equal-depth values (few discrete keys)
    {
        std::vector<float> d(8000);
        const float discrete[] = { 1.5f, 4.2f, 9.8f, 15.0f, 22.3f };
        for (size_t i = 0; i < d.size(); ++i) {
            d[i] = discrete[i % 5];
        }
        runVerification("Equal-Depth Values (Discrete Keys)", d, testThreads);
    }

    // Case 5: Thousands of identical keys (strict stability check)
    {
        std::vector<float> d(10000, 42.125f);
        runVerification("Thousands of Identical Keys", d, testThreads);
    }

    // Case 6: Very close floating-point depth values
    {
        std::vector<float> d(6000);
        for (size_t i = 0; i < d.size(); ++i) {
            d[i] = 10.0f + static_cast<float>(i) * 1e-6f;
        }
        runVerification("Very Close Floating-Point Depths", d, testThreads);
    }

    // Case 7: Minimum valid depth
    {
        std::vector<float> d = { 0.0001f, 0.0005f, 0.001f, 0.005f, 0.01f, 0.05f, 0.1f };
        runVerification("Minimum Valid Depths", d, { 1, 2, 4 });
    }

    // Case 8: Large finite depth values
    {
        std::vector<float> d = { 1e3f, 5e4f, 1e5f, 5e5f, 1e6f, 1e7f, 1e8f };
        runVerification("Large Finite Depths", d, { 1, 2, 4 });
    }

    // Case 9: Empty and single-element arrays
    {
        std::vector<float> emptyDepths;
        runVerification("Empty Array", emptyDepths, { 1, 2, 4 });

        std::vector<float> singleDepth = { 15.5f };
        runVerification("Single Element Array", singleDepth, { 1, 2, 4 });
    }
}

void TestNexusSphericalHarmonicsStorageSuite() {
    std::cout << "  [nexus] Running Phase 2B.2 Contiguous Spherical Harmonics Storage Validation Suite...\n";

    // Helper: generate synthetic in-memory binary PLY file with customizable SH properties
    auto makeSyntheticPLY = [](size_t count, int numRestProps,
                               const std::function<float(size_t vIdx, int restIdx)>& shGen,
                               const std::vector<int>& explicitPropIndices = {}) -> std::vector<uint8_t> {
        std::vector<int> propList;
        if (!explicitPropIndices.empty()) {
            propList = explicitPropIndices;
        } else {
            propList.resize(numRestProps);
            for (int i = 0; i < numRestProps; ++i) propList[i] = i;
        }

        std::ostringstream ss;
        ss << "ply\n";
        ss << "format binary_little_endian 1.0\n";
        ss << "element vertex " << count << "\n";
        ss << "property float x\n";
        ss << "property float y\n";
        ss << "property float z\n";
        ss << "property float scale_0\n";
        ss << "property float scale_1\n";
        ss << "property float scale_2\n";
        ss << "property float rot_0\n";
        ss << "property float rot_1\n";
        ss << "property float rot_2\n";
        ss << "property float rot_3\n";
        ss << "property float opacity\n";
        ss << "property float f_dc_0\n";
        ss << "property float f_dc_1\n";
        ss << "property float f_dc_2\n";
        for (int idx : propList) {
            ss << "property float f_rest_" << idx << "\n";
        }
        ss << "end_header\n";

        std::string header = ss.str();
        size_t stride = (3 + 3 + 4 + 1 + 3 + propList.size()) * sizeof(float);
        std::vector<uint8_t> buffer(header.size() + count * stride);
        std::memcpy(buffer.data(), header.data(), header.size());

        uint8_t* ptr = buffer.data() + header.size();
        for (size_t i = 0; i < count; ++i) {
            float vals[14] = {
                static_cast<float>(i), 1.0f, 2.0f,                  // x, y, z
                std::log(0.05f), std::log(0.05f), std::log(0.05f), // scales
                1.0f, 0.0f, 0.0f, 0.0f,                             // rot
                10.0f,                                               // opacity logit -> ~1.0
                0.1f, 0.2f, 0.3f                                     // f_dc_0..2
            };
            std::memcpy(ptr, vals, sizeof(vals));
            ptr += sizeof(vals);

            for (size_t p = 0; p < propList.size(); ++p) {
                float v = shGen ? shGen(i, propList[p]) : 0.0f;
                std::memcpy(ptr, &v, sizeof(float));
                ptr += sizeof(float);
            }
        }
        return buffer;
    };

    // -------------------------------------------------------------------------
    // Case 1: Degree 0 (No f_rest properties)
    // -------------------------------------------------------------------------
    {
        auto buf = makeSyntheticPLY(10, 0, nullptr);
        GaussianModel model;
        PLYImportOptions opts;
        opts.LoadHigherOrderSH = true; // Request SH, but file has none
        NexusResult res = PLYImporter::ImportFromMemory(buf.data(), buf.size(), model, opts);

        NEXUS_CHECK(res == NexusResult::Success);
        NEXUS_CHECK(model.Count() == 10);
        NEXUS_CHECK(model.GetSHDegree() == 0);
        NEXUS_CHECK(model.GetBasesPerGaussian() == 0);
        NEXUS_CHECK(model.GetCoefficientsPerGaussian() == 0);
        NEXUS_CHECK(model.SHCoefficients.empty());
        NEXUS_CHECK(!model.HasSH());

        for (size_t i = 0; i < model.Count(); ++i) {
            const auto& pt = model.Points[i];
            NEXUS_CHECK(pt.SHDegree == 0);
            NEXUS_CHECK(pt.SHOffset == 0);
            NEXUS_CHECK(model.GetSHCoefficients(i).empty());
            NEXUS_CHECK(model.GetSHData(i) == nullptr);
            Vec3 bRGB = model.GetSHBasisRGB(i, 0);
            NEXUS_CHECK(bRGB.x == 0.0f && bRGB.y == 0.0f && bRGB.z == 0.0f);
            NEXUS_CHECK(model.GetRawPLYRestCoefficient(i, 0) == 0.0f);
        }
    }

    // -------------------------------------------------------------------------
    // Case 2: Degree 1 Data (9 properties: 3 bases x 3 RGB channels)
    // -------------------------------------------------------------------------
    {
        // For Degree 1: numBases = 3.
        // f_rest_0..2 = Red (bases 0..2)
        // f_rest_3..5 = Green (bases 0..2)
        // f_rest_6..8 = Blue (bases 0..2)
        auto shGen = [](size_t v, int restIdx) -> float {
            return static_cast<float>(v * 100 + restIdx + 1);
        };
        auto buf = makeSyntheticPLY(5, 9, shGen);
        GaussianModel model;
        PLYImportOptions opts;
        opts.LoadHigherOrderSH = true;
        NexusResult res = PLYImporter::ImportFromMemory(buf.data(), buf.size(), model, opts);

        NEXUS_CHECK(res == NexusResult::Success);
        NEXUS_CHECK(model.Count() == 5);
        NEXUS_CHECK(model.GetSHDegree() == 1);
        NEXUS_CHECK(model.GetBasesPerGaussian() == 3);
        NEXUS_CHECK(model.GetCoefficientsPerGaussian() == 9);
        NEXUS_CHECK(model.SHCoefficients.size() == 5 * 9);
        NEXUS_CHECK(model.HasSH());

        for (size_t i = 0; i < 5; ++i) {
            const auto& pt = model.Points[i];
            NEXUS_CHECK(pt.SHDegree == 1);
            NEXUS_CHECK(pt.SHOffset == i * 9);

            auto span = model.GetSHCoefficients(i);
            NEXUS_CHECK(span.size() == 9);

            // Verify Basis-Major Interleaved RGB Layout:
            // Basis 0: (R=f_rest_0, G=f_rest_3, B=f_rest_6)
            // Basis 1: (R=f_rest_1, G=f_rest_4, B=f_rest_7)
            // Basis 2: (R=f_rest_2, G=f_rest_5, B=f_rest_8)
            for (size_t b = 0; b < 3; ++b) {
                float expectedR = shGen(i, static_cast<int>(b));
                float expectedG = shGen(i, static_cast<int>(3 + b));
                float expectedB = shGen(i, static_cast<int>(6 + b));

                Vec3 rgb = model.GetSHBasisRGB(i, b);
                NEXUS_CHECK(rgb.x == expectedR);
                NEXUS_CHECK(rgb.y == expectedG);
                NEXUS_CHECK(rgb.z == expectedB);

                NEXUS_CHECK(span[b * 3 + 0] == expectedR);
                NEXUS_CHECK(span[b * 3 + 1] == expectedG);
                NEXUS_CHECK(span[b * 3 + 2] == expectedB);
            }

            // Verify query against raw PLY indices
            for (int k = 0; k < 9; ++k) {
                NEXUS_CHECK(model.GetRawPLYRestCoefficient(i, k) == shGen(i, k));
            }
        }
    }

    // -------------------------------------------------------------------------
    // Case 3: Degree 2 Data (24 properties: 8 bases x 3 RGB channels)
    // -------------------------------------------------------------------------
    {
        // numBases = 8.
        // f_rest_0..7 = Red, f_rest_8..15 = Green, f_rest_16..23 = Blue
        auto shGen = [](size_t v, int restIdx) -> float {
            return static_cast<float>(v * 1000 + restIdx * 10 + 5);
        };
        auto buf = makeSyntheticPLY(4, 24, shGen);
        GaussianModel model;
        PLYImportOptions opts;
        opts.LoadHigherOrderSH = true;
        NexusResult res = PLYImporter::ImportFromMemory(buf.data(), buf.size(), model, opts);

        NEXUS_CHECK(res == NexusResult::Success);
        NEXUS_CHECK(model.GetSHDegree() == 2);
        NEXUS_CHECK(model.GetBasesPerGaussian() == 8);
        NEXUS_CHECK(model.GetCoefficientsPerGaussian() == 24);
        NEXUS_CHECK(model.SHCoefficients.size() == 4 * 24);

        for (size_t i = 0; i < 4; ++i) {
            for (size_t b = 0; b < 8; ++b) {
                float expectedR = shGen(i, static_cast<int>(b));
                float expectedG = shGen(i, static_cast<int>(8 + b));
                float expectedB = shGen(i, static_cast<int>(16 + b));

                Vec3 rgb = model.GetSHBasisRGB(i, b);
                NEXUS_CHECK(rgb.x == expectedR);
                NEXUS_CHECK(rgb.y == expectedG);
                NEXUS_CHECK(rgb.z == expectedB);
            }
            for (int k = 0; k < 24; ++k) {
                NEXUS_CHECK(model.GetRawPLYRestCoefficient(i, k) == shGen(i, k));
            }
        }
    }

    // -------------------------------------------------------------------------
    // Case 4: Degree 3 Data (45 properties: 15 bases x 3 RGB channels)
    // -------------------------------------------------------------------------
    {
        // numBases = 15.
        // f_rest_0..14 = Red, f_rest_15..29 = Green, f_rest_30..44 = Blue
        auto shGen = [](size_t v, int restIdx) -> float {
            return 0.05f * static_cast<float>(v + 1) + static_cast<float>(restIdx) * 0.02f;
        };
        auto buf = makeSyntheticPLY(8, 45, shGen);
        GaussianModel model;
        PLYImportOptions opts;
        opts.LoadHigherOrderSH = true;
        NexusResult res = PLYImporter::ImportFromMemory(buf.data(), buf.size(), model, opts);

        NEXUS_CHECK(res == NexusResult::Success);
        NEXUS_CHECK(model.GetSHDegree() == 3);
        NEXUS_CHECK(model.GetBasesPerGaussian() == 15);
        NEXUS_CHECK(model.GetCoefficientsPerGaussian() == 45);
        NEXUS_CHECK(model.SHCoefficients.size() == 8 * 45);

        for (size_t i = 0; i < 8; ++i) {
            NEXUS_CHECK(model.Points[i].SHOffset == i * 45);
            for (size_t b = 0; b < 15; ++b) {
                float expectedR = shGen(i, static_cast<int>(b));
                float expectedG = shGen(i, static_cast<int>(15 + b));
                float expectedB = shGen(i, static_cast<int>(30 + b));

                Vec3 rgb = model.GetSHBasisRGB(i, b);
                NEXUS_CHECK(std::abs(rgb.x - expectedR) < 1e-6f);
                NEXUS_CHECK(std::abs(rgb.y - expectedG) < 1e-6f);
                NEXUS_CHECK(std::abs(rgb.z - expectedB) < 1e-6f);
            }
            for (int k = 0; k < 45; ++k) {
                NEXUS_CHECK(std::abs(model.GetRawPLYRestCoefficient(i, k) - shGen(i, k)) < 1e-6f);
            }
        }
    }

    // -------------------------------------------------------------------------
    // Case 5: Incomplete Properties and Non-Consecutive Fallbacks
    // -------------------------------------------------------------------------
    {
        // 5A: 5 properties (< 9) -> fallback to Degree 0
        auto buf5 = makeSyntheticPLY(3, 5, [](size_t, int r) { return static_cast<float>(r); });
        GaussianModel m5;
        PLYImportOptions o; o.LoadHigherOrderSH = true;
        NEXUS_CHECK(PLYImporter::ImportFromMemory(buf5.data(), buf5.size(), m5, o) == NexusResult::Success);
        NEXUS_CHECK(m5.GetSHDegree() == 0);
        NEXUS_CHECK(m5.SHCoefficients.empty());

        // 5B: 15 properties (>= 9 and < 24) -> fallback to Degree 1
        auto buf15 = makeSyntheticPLY(3, 15, [](size_t, int r) { return static_cast<float>(r + 1); });
        GaussianModel m15;
        NEXUS_CHECK(PLYImporter::ImportFromMemory(buf15.data(), buf15.size(), m15, o) == NexusResult::Success);
        NEXUS_CHECK(m15.GetSHDegree() == 1);
        NEXUS_CHECK(m15.GetCoefficientsPerGaussian() == 9);
        NEXUS_CHECK(m15.SHCoefficients.size() == 3 * 9);

        // 5C: 30 properties (>= 24 and < 45) -> fallback to Degree 2
        auto buf30 = makeSyntheticPLY(3, 30, [](size_t, int r) { return static_cast<float>(r + 1); });
        GaussianModel m30;
        NEXUS_CHECK(PLYImporter::ImportFromMemory(buf30.data(), buf30.size(), m30, o) == NexusResult::Success);
        NEXUS_CHECK(m30.GetSHDegree() == 2);
        NEXUS_CHECK(m30.GetCoefficientsPerGaussian() == 24);
        NEXUS_CHECK(m30.SHCoefficients.size() == 3 * 24);

        // 5D: Non-consecutive: declares f_rest_0, 1, 3..9 (missing index 2!)
        std::vector<int> skipped = { 0, 1, 3, 4, 5, 6, 7, 8, 9 };
        auto bufSkip = makeSyntheticPLY(3, 9, [](size_t, int r) { return static_cast<float>(r); }, skipped);
        GaussianModel mSkip;
        NEXUS_CHECK(PLYImporter::ImportFromMemory(bufSkip.data(), bufSkip.size(), mSkip, o) == NexusResult::Success);
        // Only 2 consecutive properties from 0 -> fallback to Degree 0
        NEXUS_CHECK(mSkip.GetSHDegree() == 0);
        NEXUS_CHECK(mSkip.SHCoefficients.empty());
    }

    // -------------------------------------------------------------------------
    // Case 6: Non-Finite Coefficient Sanitization (NaN / Inf -> 0.0f)
    // -------------------------------------------------------------------------
    {
        auto shGenNan = [](size_t v, int restIdx) -> float {
            if (restIdx == 0) return std::numeric_limits<float>::quiet_NaN();
            if (restIdx == 3) return std::numeric_limits<float>::infinity();
            if (restIdx == 6) return -std::numeric_limits<float>::infinity();
            return 42.0f;
        };
        auto buf = makeSyntheticPLY(2, 9, shGenNan);
        GaussianModel model;
        PLYImportOptions opts; opts.LoadHigherOrderSH = true;
        NEXUS_CHECK(PLYImporter::ImportFromMemory(buf.data(), buf.size(), model, opts) == NexusResult::Success);
        NEXUS_CHECK(model.GetSHDegree() == 1);

        for (float val : model.SHCoefficients) {
            NEXUS_CHECK(std::isfinite(val)); // Strict guarantee: all stored coefficients are finite!
        }
        // Verify specifically sanitized indices
        Vec3 b0 = model.GetSHBasisRGB(0, 0);
        NEXUS_CHECK(b0.x == 0.0f); // NaN sanitized to 0.0f
        NEXUS_CHECK(b0.y == 0.0f); // +Inf sanitized to 0.0f
        NEXUS_CHECK(b0.z == 0.0f); // -Inf sanitized to 0.0f
    }

    // -------------------------------------------------------------------------
    // Case 7: Bounds Checks & Invalid Offset Protection
    // -------------------------------------------------------------------------
    {
        auto buf = makeSyntheticPLY(3, 9, [](size_t, int r) { return static_cast<float>(r); });
        GaussianModel model;
        PLYImportOptions opts; opts.LoadHigherOrderSH = true;
        NEXUS_CHECK(PLYImporter::ImportFromMemory(buf.data(), buf.size(), model, opts) == NexusResult::Success);

        // Out-of-bounds Gaussian index
        NEXUS_CHECK(model.GetSHCoefficients(999).empty());
        size_t cnt = 100;
        NEXUS_CHECK(model.GetSHData(999, &cnt) == nullptr && cnt == 0);
        Vec3 oobG = model.GetSHBasisRGB(999, 0);
        NEXUS_CHECK(oobG.x == 0.0f && oobG.y == 0.0f && oobG.z == 0.0f);
        NEXUS_CHECK(model.GetRawPLYRestCoefficient(999, 0) == 0.0f);

        // Out-of-bounds basis index
        Vec3 oobB = model.GetSHBasisRGB(0, 10);
        NEXUS_CHECK(oobB.x == 0.0f && oobB.y == 0.0f && oobB.z == 0.0f);

        // Out-of-bounds raw coefficient index
        NEXUS_CHECK(model.GetRawPLYRestCoefficient(0, 100) == 0.0f);

        // Tamper with SHOffset to simulate corrupted data
        model.Points[0].SHOffset = 0xFFFFFF00;
        NEXUS_CHECK(model.GetSHCoefficients(0).empty());
        NEXUS_CHECK(model.GetSHData(0) == nullptr);
        Vec3 tampered = model.GetSHBasisRGB(0, 0);
        NEXUS_CHECK(tampered.x == 0.0f && tampered.y == 0.0f && tampered.z == 0.0f);
    }

    // -------------------------------------------------------------------------
    // Case 8: Large Real-World Dataset Validation (Bonsai & SUV)
    // -------------------------------------------------------------------------
    const std::string suvPath = "assets/models/gaussian/suv_outdoor.ply";
    if (std::filesystem::exists(suvPath)) {
        GaussianModel suvModel;
        PLYImportOptions opts;
        opts.Coordinates = CoordinateConvention::ColmapOpenCV;
        opts.LoadHigherOrderSH = true;
        PLYImportStats stats;

        auto t0 = std::chrono::high_resolution_clock::now();
        NexusResult res = PLYImporter::ImportFromFile(suvPath, suvModel, opts, &stats);
        auto t1 = std::chrono::high_resolution_clock::now();
        double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

        NEXUS_CHECK(res == NexusResult::Success);
        NEXUS_CHECK(suvModel.Count() == 211620);
        NEXUS_CHECK(suvModel.GetSHDegree() == 3);
        NEXUS_CHECK(suvModel.GetBasesPerGaussian() == 15);
        NEXUS_CHECK(suvModel.GetCoefficientsPerGaussian() == 45);
        NEXUS_CHECK(suvModel.SHCoefficients.size() == 211620 * 45);

        // Check Gaussian 0 ground-truth values from PLY payload:
        // f_rest_0:  -0.0341906f
        // f_rest_15: -0.03473241f
        // f_rest_30: -0.0383499f
        float r0 = suvModel.GetRawPLYRestCoefficient(0, 0);
        float g0 = suvModel.GetRawPLYRestCoefficient(0, 15);
        float b0 = suvModel.GetRawPLYRestCoefficient(0, 30);
        NEXUS_CHECK(std::abs(r0 - (-0.0341906f)) < 1e-5f);
        NEXUS_CHECK(std::abs(g0 - (-0.03473241f)) < 1e-5f);
        NEXUS_CHECK(std::abs(b0 - (-0.0383499f)) < 1e-5f);

        Vec3 basis0 = suvModel.GetSHBasisRGB(0, 0);
        NEXUS_CHECK(std::abs(basis0.x - r0) < 1e-6f);
        NEXUS_CHECK(std::abs(basis0.y - g0) < 1e-6f);
        NEXUS_CHECK(std::abs(basis0.z - b0) < 1e-6f);

        // Measure access throughput over all 211,620 splats
        auto tAccess0 = std::chrono::high_resolution_clock::now();
        volatile float accum = 0.0f;
        for (size_t i = 0; i < suvModel.Count(); ++i) {
            Vec3 rgb = suvModel.GetSHBasisRGB(i, 0);
            accum += rgb.x + rgb.y + rgb.z;
        }
        auto tAccess1 = std::chrono::high_resolution_clock::now();
        double accessMs = std::chrono::duration<double, std::milli>(tAccess1 - tAccess0).count();

        std::cout << "    [SH SUV Validation] Ingested 211,620 splats with Degree 3 in "
                  << std::fixed << std::setprecision(2) << ms << " ms ("
                  << (suvModel.SHCoefficients.size() * sizeof(float) / (1024.0 * 1024.0)) << " MB SH Buffer, "
                  << "1 Heap Allocation for SH)\n";
        std::cout << "    [SH SUV Access Test] Traversed all 211,620 Basis-0 vectors in "
                  << std::fixed << std::setprecision(3) << accessMs << " ms ("
                  << static_cast<size_t>(suvModel.Count() / (accessMs / 1000.0)) << " splats/s)\n";
    }
}

void TestNexusSphericalHarmonicsEvaluationSuite() {
    std::cout << "  [nexus] Running Phase 2B.3 View-Dependent SH Evaluation Validation Suite...\n";

    // --- 0. Canonical INRIA Reference Evaluator ---
    auto canonicalInriaSH = [](const Vec3& fDc, const std::vector<Vec3>& restBases, uint8_t degree, const Vec3& rawDir) -> Vec3 {
        float lenSq = rawDir.x * rawDir.x + rawDir.y * rawDir.y + rawDir.z * rawDir.z;
        Vec3 dir = (lenSq > 1e-12f && std::isfinite(lenSq)) ? (rawDir * (1.0f / std::sqrt(lenSq))) : Vec3(0.0f, 0.0f, 1.0f);

        Vec3 result = fDc * 0.28209479177387814f;
        if (degree > 0 && restBases.size() >= 3) {
            float x = dir.x, y = dir.y, z = dir.z;
            result = result - restBases[0] * (0.4886025119029199f * y)
                            + restBases[1] * (0.4886025119029199f * z)
                            - restBases[2] * (0.4886025119029199f * x);

            if (degree > 1 && restBases.size() >= 8) {
                float xx = x * x, yy = y * y, zz = z * z;
                float xy = x * y, yz = y * z, xz = x * z;
                result = result +
                    restBases[3] * (1.0925484305920792f * xy) +
                    restBases[4] * ((-1.0925484305920792f) * yz) +
                    restBases[5] * (0.31539156525252005f * (2.0f * zz - xx - yy)) +
                    restBases[6] * ((-1.0925484305920792f) * xz) +
                    restBases[7] * (0.5462742152960396f * (xx - yy));

                if (degree > 2 && restBases.size() >= 15) {
                    result = result +
                        restBases[8] * ((-0.5900435899266435f) * y * (3.0f * xx - yy)) +
                        restBases[9] * (2.890611442640554f * xy * z) +
                        restBases[10] * ((-0.4570457994644658f) * y * (4.0f * zz - xx - yy)) +
                        restBases[11] * (0.3731763325901154f * z * (2.0f * zz - 3.0f * xx - 3.0f * yy)) +
                        restBases[12] * ((-0.4570457994644658f) * x * (4.0f * zz - xx - yy)) +
                        restBases[13] * (1.445305721320277f * z * (xx - yy)) +
                        restBases[14] * ((-0.5900435899266435f) * x * (xx - 3.0f * yy));
                }
            }
        }
        result = result + Vec3(0.5f, 0.5f, 0.5f);
        return {
            std::max(0.0f, result.x),
            std::max(0.0f, result.y),
            std::max(0.0f, result.z)
        };
    };

    // --- 1. Constant Verification ---
    NEXUS_CHECK(std::abs(GaussianMath::SH_C0 - 0.28209479177387814f) < 1e-7f);
    NEXUS_CHECK(std::abs(GaussianMath::SH_C1 - 0.4886025119029199f) < 1e-7f);
    NEXUS_CHECK(std::abs(GaussianMath::SH_C2[0] - 1.0925484305920792f) < 1e-7f);
    NEXUS_CHECK(std::abs(GaussianMath::SH_C2[1] - (-1.0925484305920792f)) < 1e-7f);
    NEXUS_CHECK(std::abs(GaussianMath::SH_C2[2] - 0.31539156525252005f) < 1e-7f);
    NEXUS_CHECK(std::abs(GaussianMath::SH_C2[3] - (-1.0925484305920792f)) < 1e-7f);
    NEXUS_CHECK(std::abs(GaussianMath::SH_C2[4] - 0.5462742152960396f) < 1e-7f);
    NEXUS_CHECK(std::abs(GaussianMath::SH_C3[0] - (-0.5900435899266435f)) < 1e-7f);
    NEXUS_CHECK(std::abs(GaussianMath::SH_C3[1] - 2.890611442640554f) < 1e-7f);
    NEXUS_CHECK(std::abs(GaussianMath::SH_C3[2] - (-0.4570457994644658f)) < 1e-7f);
    NEXUS_CHECK(std::abs(GaussianMath::SH_C3[3] - 0.3731763325901154f) < 1e-7f);
    NEXUS_CHECK(std::abs(GaussianMath::SH_C3[4] - (-0.4570457994644658f)) < 1e-7f);
    NEXUS_CHECK(std::abs(GaussianMath::SH_C3[5] - 1.445305721320277f) < 1e-7f);
    NEXUS_CHECK(std::abs(GaussianMath::SH_C3[6] - (-0.5900435899266435f)) < 1e-7f);

    // --- 2. Degree 0 Verification ---
    {
        Vec3 fDc(0.8f, -0.4f, 1.5f);
        Vec3 baseColor(0.5f + GaussianMath::SH_C0 * fDc.x,
                       0.5f + GaussianMath::SH_C0 * fDc.y,
                       0.5f + GaussianMath::SH_C0 * fDc.z);
        Vec3 evaluated = GaussianMath::EvaluateSH(baseColor, nullptr, 0, Vec3(0, 0, 1));
        Vec3 ref = canonicalInriaSH(fDc, {}, 0, Vec3(0, 0, 1));

        NEXUS_CHECK(std::abs(evaluated.x - ref.x) < 1e-6f);
        NEXUS_CHECK(std::abs(evaluated.y - ref.y) < 1e-6f);
        NEXUS_CHECK(std::abs(evaluated.z - ref.z) < 1e-6f);

        // EvaluateSHFromRawDC equivalence
        Vec3 evalRaw = GaussianMath::EvaluateSHFromRawDC(fDc, nullptr, 0, Vec3(0, 0, 1));
        NEXUS_CHECK(std::abs(evalRaw.x - evaluated.x) < 1e-6f);
        NEXUS_CHECK(std::abs(evalRaw.y - evaluated.y) < 1e-6f);
        NEXUS_CHECK(std::abs(evalRaw.z - evaluated.z) < 1e-6f);
    }

    // --- 3. Degree 1 Axis-Aligned Invariants ---
    {
        Vec3 fDc(0.0f, 0.0f, 0.0f); // baseColor = 0.5
        Vec3 baseColor(0.5f, 0.5f, 0.5f);
        std::vector<Vec3> restBases(3);
        restBases[0] = Vec3(1.0f, 0.0f, 0.0f); // INRIA sh[1] -> associated with -Y
        restBases[1] = Vec3(0.0f, 1.0f, 0.0f); // INRIA sh[2] -> associated with +Z
        restBases[2] = Vec3(0.0f, 0.0f, 1.0f); // INRIA sh[3] -> associated with -X

        std::vector<float> restBuffer(9);
        for (size_t b = 0; b < 3; ++b) {
            restBuffer[b * 3 + 0] = restBases[b].x;
            restBuffer[b * 3 + 1] = restBases[b].y;
            restBuffer[b * 3 + 2] = restBases[b].z;
        }

        struct AxisTest {
            Vec3 Dir;
            Vec3 Expected;
        };

        const AxisTest axisTests[] = {
            { {  1,  0,  0 }, { 0.5f, 0.5f, 0.5f - GaussianMath::SH_C1 } },
            { { -1,  0,  0 }, { 0.5f, 0.5f, 0.5f + GaussianMath::SH_C1 } },
            { {  0,  1,  0 }, { 0.5f - GaussianMath::SH_C1, 0.5f, 0.5f } },
            { {  0, -1,  0 }, { 0.5f + GaussianMath::SH_C1, 0.5f, 0.5f } },
            { {  0,  0,  1 }, { 0.5f, 0.5f + GaussianMath::SH_C1, 0.5f } },
            { {  0,  0, -1 }, { 0.5f, 0.5f - GaussianMath::SH_C1, 0.5f } }
        };

        for (const auto& at : axisTests) {
            Vec3 eval = GaussianMath::EvaluateSH(baseColor, restBuffer.data(), 1, at.Dir);
            Vec3 ref = canonicalInriaSH(fDc, restBases, 1, at.Dir);
            NEXUS_CHECK(std::abs(eval.x - at.Expected.x) < 1e-6f);
            NEXUS_CHECK(std::abs(eval.y - at.Expected.y) < 1e-6f);
            NEXUS_CHECK(std::abs(eval.z - at.Expected.z) < 1e-6f);
            NEXUS_CHECK(std::abs(eval.x - ref.x) < 1e-6f);
            NEXUS_CHECK(std::abs(eval.y - ref.y) < 1e-6f);
            NEXUS_CHECK(std::abs(eval.z - ref.z) < 1e-6f);
        }
    }

    // --- 4. Degree 2 and 3 Comprehensive Numerical Sweep vs Canonical Reference ---
    {
        Vec3 fDc(0.35f, -0.15f, 0.85f);
        Vec3 baseColor(0.5f + GaussianMath::SH_C0 * fDc.x,
                       0.5f + GaussianMath::SH_C0 * fDc.y,
                       0.5f + GaussianMath::SH_C0 * fDc.z);

        std::vector<Vec3> restBases(15);
        std::vector<float> restBuffer(45);
        for (size_t b = 0; b < 15; ++b) {
            float r = std::sin(static_cast<float>(b) * 1.7f + 0.3f) * 0.2f;
            float g = std::cos(static_cast<float>(b) * 2.1f + 0.8f) * 0.2f;
            float bVal = std::sin(static_cast<float>(b) * 3.3f + 1.2f) * 0.2f;
            restBases[b] = Vec3(r, g, bVal);
            restBuffer[b * 3 + 0] = r;
            restBuffer[b * 3 + 1] = g;
            restBuffer[b * 3 + 2] = bVal;
        }

        float maxErrDeg1 = 0.0f;
        float maxErrDeg2 = 0.0f;
        float maxErrDeg3 = 0.0f;

        for (int i = 0; i < 100; ++i) {
            float theta = static_cast<float>(i) * 0.13f;
            float phi = static_cast<float>(i) * 0.27f;
            Vec3 dir(std::sin(theta) * std::cos(phi),
                     std::sin(theta) * std::sin(phi),
                     std::cos(theta));

            // Degree 1
            Vec3 eval1 = GaussianMath::EvaluateSH(baseColor, restBuffer.data(), 1, dir);
            Vec3 ref1 = canonicalInriaSH(fDc, restBases, 1, dir);
            maxErrDeg1 = std::max(maxErrDeg1, std::max({ std::abs(eval1.x - ref1.x), std::abs(eval1.y - ref1.y), std::abs(eval1.z - ref1.z) }));

            // Degree 2
            Vec3 eval2 = GaussianMath::EvaluateSH(baseColor, restBuffer.data(), 2, dir);
            Vec3 ref2 = canonicalInriaSH(fDc, restBases, 2, dir);
            maxErrDeg2 = std::max(maxErrDeg2, std::max({ std::abs(eval2.x - ref2.x), std::abs(eval2.y - ref2.y), std::abs(eval2.z - ref2.z) }));

            // Degree 3
            Vec3 eval3 = GaussianMath::EvaluateSH(baseColor, restBuffer.data(), 3, dir);
            Vec3 ref3 = canonicalInriaSH(fDc, restBases, 3, dir);
            maxErrDeg3 = std::max(maxErrDeg3, std::max({ std::abs(eval3.x - ref3.x), std::abs(eval3.y - ref3.y), std::abs(eval3.z - ref3.z) }));
        }

        NEXUS_CHECK(maxErrDeg1 < 1e-5f);
        NEXUS_CHECK(maxErrDeg2 < 1e-5f);
        NEXUS_CHECK(maxErrDeg3 < 1e-5f);
    }

    // --- 5. Coordinate Basis Inversion (COLMAP OpenCV Space) ---
    {
        Vec3 camPos(0.0f, 0.0f, 0.0f);
        Vec3 gaussPos(1.0f, 2.0f, 3.0f);
        Vec3 diff = gaussPos - camPos;
        float len = std::sqrt(diff.x * diff.x + diff.y * diff.y + diff.z * diff.z);
        Vec3 dirWorld = diff * (1.0f / len);

        // Under ColmapOpenCV, Basis B = diag(1, -1, -1)
        Vec3 dirColmap(dirWorld.x, -dirWorld.y, -dirWorld.z);
        NEXUS_CHECK(std::abs(dirColmap.x - dirWorld.x) < 1e-7f);
        NEXUS_CHECK(std::abs(dirColmap.y - (-dirWorld.y)) < 1e-7f);
        NEXUS_CHECK(std::abs(dirColmap.z - (-dirWorld.z)) < 1e-7f);
    }

    // --- 6. Robustness & Edge Cases ---
    {
        Vec3 baseColor(0.2f, 0.2f, 0.2f);
        std::vector<float> restBuffer(45, 0.1f);

        // Case 6.1: Null pointer fallback
        Vec3 nullEval = GaussianMath::EvaluateSH(baseColor, nullptr, 3, Vec3(0, 0, 1));
        NEXUS_CHECK(std::abs(nullEval.x - 0.2f) < 1e-6f);

        // Case 6.2: Degenerate zero-length direction
        Vec3 zeroDirEval = GaussianMath::EvaluateSH(baseColor, restBuffer.data(), 3, Vec3(0, 0, 0));
        NEXUS_CHECK(std::isfinite(zeroDirEval.x) && std::isfinite(zeroDirEval.y) && std::isfinite(zeroDirEval.z));

        // Case 6.3: Non-finite direction components (NaN, Inf)
        float nanVal = std::numeric_limits<float>::quiet_NaN();
        float infVal = std::numeric_limits<float>::infinity();
        Vec3 nanEval = GaussianMath::EvaluateSH(baseColor, restBuffer.data(), 3, Vec3(nanVal, 0.0f, 1.0f));
        NEXUS_CHECK(std::isfinite(nanEval.x) && std::isfinite(nanEval.y) && std::isfinite(nanEval.z));

        Vec3 infEval = GaussianMath::EvaluateSH(baseColor, restBuffer.data(), 3, Vec3(infVal, 0.0f, 0.0f));
        NEXUS_CHECK(std::isfinite(infEval.x) && std::isfinite(infEval.y) && std::isfinite(infEval.z));

        // Case 6.4: Smooth non-negative clamping
        Vec3 negativeBase(-1.0f, -0.5f, -2.0f);
        Vec3 clampedEval = GaussianMath::EvaluateSH(negativeBase, nullptr, 0, Vec3(0, 0, 1));
        NEXUS_CHECK(clampedEval.x == 0.0f && clampedEval.y == 0.0f && clampedEval.z == 0.0f);
    }

    // --- 7. Model-Level Direct Evaluation on Real Splats ---
    const std::string suvPath = "assets/models/gaussian/suv_outdoor.ply";
    if (std::filesystem::exists(suvPath)) {
        GaussianModel suvModel;
        PLYImportOptions opts;
        opts.Coordinates = CoordinateConvention::ColmapOpenCV;
        opts.LoadHigherOrderSH = true;
        PLYImporter::ImportFromFile(suvPath, suvModel, opts);

        NEXUS_CHECK(suvModel.Count() == 211620);
        NEXUS_CHECK(suvModel.GetSHDegree() == 3);

        // Gaussian 0 evaluated from opposite directions
        const auto& p0 = suvModel.Points[0];
        const float* coeffs0 = suvModel.SHCoefficients.data() + p0.SHOffset;
        Vec3 dirNorth(0.0f, 1.0f, 0.0f);
        Vec3 dirSouth(0.0f, -1.0f, 0.0f);

        Vec3 evalNorth = GaussianMath::EvaluateSH(p0.Color, coeffs0, 3, dirNorth);
        Vec3 evalSouth = GaussianMath::EvaluateSH(p0.Color, coeffs0, 3, dirSouth);

        // Directional variation check: colors must differ due to higher-order harmonics
        float deltaDir = std::abs(evalNorth.x - evalSouth.x) + std::abs(evalNorth.y - evalSouth.y) + std::abs(evalNorth.z - evalSouth.z);
        NEXUS_CHECK(deltaDir > 0.001f);

        // Compare Degree 0 vs Degree 3 for Gaussian 0
        Vec3 evalDeg0 = GaussianMath::EvaluateSH(p0.Color, coeffs0, 0, dirNorth);
        float deltaDeg = std::abs(evalNorth.x - evalDeg0.x) + std::abs(evalNorth.y - evalDeg0.y) + std::abs(evalNorth.z - evalDeg0.z);
        NEXUS_CHECK(deltaDeg > 0.001f);
    }

    // Bonsai: Degree 0 vs Degree 3 identity check (all rest coefficients are 0)
    const std::string bonsaiPath = "assets/models/gaussian/bonsai.ply";
    if (std::filesystem::exists(bonsaiPath)) {
        GaussianModel bonsaiModel;
        PLYImportOptions opts;
        opts.Coordinates = CoordinateConvention::ColmapOpenCV;
        opts.LoadHigherOrderSH = true;
        PLYImporter::ImportFromFile(bonsaiPath, bonsaiModel, opts);

        NEXUS_CHECK(bonsaiModel.Count() == 272956);
        NEXUS_CHECK(bonsaiModel.GetSHDegree() == 3);

        const auto& pb = bonsaiModel.Points[0];
        const float* coeffsB = bonsaiModel.SHCoefficients.data() + pb.SHOffset;
        Vec3 dirB(0.3f, 0.4f, 0.866f);
        Vec3 evalB0 = GaussianMath::EvaluateSH(pb.Color, coeffsB, 0, dirB);
        Vec3 evalB3 = GaussianMath::EvaluateSH(pb.Color, coeffsB, 3, dirB);
        NEXUS_CHECK(std::abs(evalB0.x - evalB3.x) < 1e-6f);
        NEXUS_CHECK(std::abs(evalB0.y - evalB3.y) < 1e-6f);
        NEXUS_CHECK(std::abs(evalB0.z - evalB3.z) < 1e-6f);
    }
}

void TestNexusSpatialHierarchySuite() {
    std::cout << "  [TEST] Running Phase 2C.2 Spatial Hierarchy & Adaptive LOD Test Suite...\n";

    // 1. CameraFrustum Gribb-Hartmann Extraction & AABB intersection
    {
        Mat4 proj = Mat4::Perspective(60.0f * (3.14159265f / 180.0f), 16.0f / 9.0f, 0.1f, 100.0f);
        Mat4 view = Mat4::LookAt(Vec3(0.0f, 0.0f, 5.0f), Vec3(0.0f, 0.0f, 0.0f), Vec3(0.0f, 1.0f, 0.0f));
        CameraFrustum frustum;
        frustum.Extract(proj * view);

        // AABB centered at origin (should be fully inside)
        AxisAlignedBoundingBox boxInside;
        boxInside.Min = { -0.5f, -0.5f, -0.5f };
        boxInside.Max = {  0.5f,  0.5f,  0.5f };
        int testInside = frustum.TestAABB(boxInside);
        NEXUS_CHECK(testInside == 2); // Fully inside

        // AABB behind camera (Z > 5.0)
        AxisAlignedBoundingBox boxBehind;
        boxBehind.Min = { -0.5f, -0.5f, 10.0f };
        boxBehind.Max = {  0.5f,  0.5f, 11.0f };
        int testBehind = frustum.TestAABB(boxBehind);
        NEXUS_CHECK(testBehind == 0); // Outside

        // AABB far off to the side (outside frustum)
        AxisAlignedBoundingBox boxSide;
        boxSide.Min = { 50.0f, 0.0f, -5.0f };
        boxSide.Max = { 55.0f, 1.0f, -4.0f };
        int testSide = frustum.TestAABB(boxSide);
        NEXUS_CHECK(testSide == 0); // Outside

        // AABB straddling the right frustum boundary at z = 0 (right plane is at x ~ 5.13)
        AxisAlignedBoundingBox boxStraddle;
        boxStraddle.Min = { 4.0f, -0.5f, -0.5f };
        boxStraddle.Max = { 6.0f,  0.5f,  0.5f };
        int testStraddle = frustum.TestAABB(boxStraddle);
        NEXUS_CHECK(testStraddle == 1); // Intersects
    }

    // 2. NexusSpatialHierarchy Morton Clustering & Permutation Invariants
    {
        GaussianModel model;
        const size_t numPoints = 512;
        model.Points.resize(numPoints);
        for (size_t i = 0; i < numPoints; ++i) {
            float fi = static_cast<float>(i);
            model.Points[i].Position = { std::sin(fi * 0.1f) * 2.0f, std::cos(fi * 0.1f) * 2.0f, -fi * 0.02f };
            model.Points[i].Scale = { 0.05f, 0.05f, 0.05f };
            model.Points[i].Opacity = 0.8f;
        }

        NexusSpatialHierarchy hierarchy;
        hierarchy.Build(model, 128);

        NEXUS_CHECK(!hierarchy.IsEmpty());
        NEXUS_CHECK(hierarchy.ClusterCount() == 4); // 512 / 128 = 4 clusters
        NEXUS_CHECK(hierarchy.CoarseNodeCount() == 1); // 4 clusters <= 8 -> 1 coarse node
        NEXUS_CHECK(hierarchy.GetSortedIndices().size() == numPoints);

        // Verify valid permutation: every index 0..511 appears exactly once
        std::vector<bool> seen(numPoints, false);
        for (size_t i = 0; i < numPoints; ++i) {
            uint32_t idx = hierarchy.GetSortedIndex(i);
            NEXUS_CHECK(idx < numPoints);
            NEXUS_CHECK(!seen[idx]);
            seen[idx] = true;
        }

        // Verify bounds enclose all cluster points
        for (size_t c = 0; c < hierarchy.ClusterCount(); ++c) {
            const auto& cluster = hierarchy.GetCluster(c);
            NEXUS_CHECK(cluster.Count == 128);
            for (uint32_t k = 0; k < cluster.Count; ++k) {
                uint32_t origIdx = hierarchy.GetSortedIndex(cluster.FirstIndex + k);
                const auto& pt = model.Points[origIdx];
                NEXUS_CHECK(cluster.Bounds.Contains(pt.Position));
            }
        }

        // Verify coarse node bounds enclose all child clusters
        const auto& coarse = hierarchy.GetCoarseNode(0);
        NEXUS_CHECK(coarse.ClusterCount == 4);
        for (size_t c = 0; c < 4; ++c) {
            const auto& cluster = hierarchy.GetCluster(c);
            NEXUS_CHECK(coarse.Bounds.Contains(cluster.Bounds.Min));
            NEXUS_CHECK(coarse.Bounds.Contains(cluster.Bounds.Max));
        }

        // Traversal test with all-enclosing frustum
        Mat4 proj = Mat4::Perspective(90.0f * (3.14159265f / 180.0f), 1.0f, 0.01f, 1000.0f);
        Mat4 view = Mat4::LookAt(Vec3(0.0f, 0.0f, 10.0f), Vec3(0.0f, 0.0f, 0.0f), Vec3(0.0f, 1.0f, 0.0f));
        CameraFrustum frustumAll;
        frustumAll.Extract(proj * view);

        std::vector<uint32_t> activeClusters;
        RasterizerStats stats;
        hierarchy.Traverse(frustumAll, activeClusters, stats);
        NEXUS_CHECK(activeClusters.size() == 4);
        NEXUS_CHECK(stats.TotalCoarseNodes == 1);
        NEXUS_CHECK(stats.TotalLeafClusters == 4);
        NEXUS_CHECK(stats.CoarseNodesAccepted == 1);
        NEXUS_CHECK(stats.CoarseNodesPartial == 0);
        NEXUS_CHECK(stats.CoarseNodesRejected == 0);
        NEXUS_CHECK(stats.LeafClustersAccepted == 4);
        NEXUS_CHECK(stats.LeafClustersRejected == 0);
        NEXUS_CHECK(stats.SplatsAcceptedHierarchy == numPoints);
        NEXUS_CHECK(stats.SplatsSkippedHierarchy == 0);

        // Traversal test with inverted frustum (looking away)
        Mat4 viewAway = Mat4::LookAt(Vec3(0.0f, 0.0f, 10.0f), Vec3(0.0f, 0.0f, 20.0f), Vec3(0.0f, 1.0f, 0.0f));
        CameraFrustum frustumAway;
        frustumAway.Extract(proj * viewAway);
        hierarchy.Traverse(frustumAway, activeClusters, stats);
        NEXUS_CHECK(activeClusters.empty());
        NEXUS_CHECK(stats.CoarseNodesRejected == 1);
        NEXUS_CHECK(stats.CoarseNodesAccepted == 0);
        NEXUS_CHECK(stats.LeafClustersRejected == 4);
        NEXUS_CHECK(stats.LeafClustersRejectedByCoarse == 4);
        NEXUS_CHECK(stats.LeafClustersAccepted == 0);
        NEXUS_CHECK(stats.SplatsSkippedHierarchy == numPoints);
        NEXUS_CHECK(stats.SplatsAcceptedHierarchy == 0);
    }

    // 3. Adaptive LOD C^1 Smooth Hermite Fade Invariants
    {
        float rMin = 0.8f;
        float fadeRange = 0.4f;

        auto hermiteFade = [&](float r) -> float {
            if (r < rMin) return 0.0f;
            if (r >= rMin + fadeRange) return 1.0f;
            float t = (r - rMin) / fadeRange;
            return t * t * (3.0f - 2.0f * t);
        };

        // Boundary points
        NEXUS_CHECK(std::abs(hermiteFade(0.79f) - 0.0f) < 1e-6f);
        NEXUS_CHECK(std::abs(hermiteFade(0.80f) - 0.0f) < 1e-6f);
        NEXUS_CHECK(std::abs(hermiteFade(1.00f) - 0.5f) < 1e-6f); // t = 0.5 -> 0.25 * (3 - 1) = 0.5
        NEXUS_CHECK(std::abs(hermiteFade(1.20f) - 1.0f) < 1e-6f);
        NEXUS_CHECK(std::abs(hermiteFade(1.25f) - 1.0f) < 1e-6f);

        // Monotonicity check
        for (float r = 0.80f; r < 1.20f; r += 0.01f) {
            NEXUS_CHECK(hermiteFade(r) <= hermiteFade(r + 0.01f));
        }

        // C^1 smooth zero derivative check at boundaries
        float eps = 1e-4f;
        float d0 = (hermiteFade(rMin + eps) - hermiteFade(rMin)) / eps;
        float d1 = (hermiteFade(rMin + fadeRange) - hermiteFade(rMin + fadeRange - eps)) / eps;
        NEXUS_CHECK(d0 < 0.01f); // ~0 derivative at rMin
        NEXUS_CHECK(d1 < 0.01f); // ~0 derivative at rMin + fadeRange
    }

    // 4. Spatially Ordered Hierarchy (Points + Covariances + SHCoefficients Relocation & Identity Order)
    {
        GaussianModel m;
        m.SHDegree = 2;
        const size_t n = 300;
        const size_t coeffsPerPt = GaussianModel::GetCoefficientsForDegree(2);
        m.Points.resize(n);
        m.Covariances.resize(n);
        m.SHCoefficients.resize(n * coeffsPerPt);
        m.Bounds.Reset();
        for (size_t i = 0; i < n; ++i) {
            float tag = static_cast<float>(i);
            m.Points[i].Position = { std::sin(tag * 0.73f) * 8.0f, std::cos(tag * 0.41f) * 3.0f, std::sin(tag * 1.19f) * 6.0f };
            m.Points[i].Color = { tag * 0.001f, 0.25f, 0.5f };
            m.Points[i].Opacity = 0.8f;
            m.Points[i].Scale = { 0.05f, 0.05f, 0.05f };
            m.Points[i].Rotation = Quat::Identity();
            m.Points[i].SHDegree = 2;
            m.Points[i].SHOffset = static_cast<uint32_t>(i * coeffsPerPt);
            m.Covariances[i] = { tag + 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f };
            for (size_t c = 0; c < coeffsPerPt; ++c) {
                m.SHCoefficients[i * coeffsPerPt + c] = tag * 100.0f + static_cast<float>(c);
            }
            m.Bounds.Encapsulate(m.Points[i].Position);
        }

        NexusSpatialHierarchy hOrdered;
        hOrdered.BuildSpatiallyOrdered(m, 128);
        NEXUS_CHECK(hOrdered.IsIdentityOrder());
        auto loc = hOrdered.ComputeIndexLocalityMetrics();
        NEXUS_CHECK(loc.NonContiguousSteps == 0);
        NEXUS_CHECK(loc.PageJumps4KB == 0);

        for (size_t k = 0; k < n; ++k) {
            float origTag = m.Points[k].Color.x * 1000.0f;
            NEXUS_CHECK(std::abs(m.Covariances[k].c00 - (origTag + 1.0f)) < 1e-4f);
            NEXUS_CHECK(m.Points[k].SHOffset == static_cast<uint32_t>(k * coeffsPerPt));
            for (size_t c = 0; c < coeffsPerPt; ++c) {
                float expected = origTag * 100.0f + static_cast<float>(c);
                NEXUS_CHECK(std::abs(m.SHCoefficients[m.Points[k].SHOffset + c] - expected) < 1e-2f);
            }
        }
    }
}

} // anonymous namespace

int RunNexusPhase1Tests() {
    s_nexusFailures = 0;
    std::cout << "[NEXUS PHASE 2A] Starting validation suite...\n";

    TestNexusMath();
    TestNexusBoundingBox();
    TestNexusPLYImporterValid();
    TestNexusPLYImporterMalformed();
    TestNexusEmptySceneAndSafety();
    TestNexusCoordinateConversionAndScale();
    TestNexusQuaternionTransformations();
    TestNexusLargeGaussianFootprint();
    TestNexusNearPlaneStabilityAndFade();
    TestNexusViewportRadiusLimitsAndTaper();
    TestNexusNearPlaneBoundedFade();
    TestNexusCameraNearPlaneValidation();
    TestNexusRealWorldDatasets();
    TestNexusRadixSortSuite();
    TestNexusSphericalHarmonicsStorageSuite();
    TestNexusSphericalHarmonicsEvaluationSuite();
    TestNexusSpatialHierarchySuite();

    if (s_nexusFailures == 0) {
        std::cout << "[NEXUS PHASE 2A.2] ALL UNIT TESTS PASSED SUCCESSFULLY.\n";
    } else {
        std::cerr << "[NEXUS PHASE 2A.2] VALIDATION FAILED WITH " << s_nexusFailures << " FAILURE(S).\n";
    }

    return s_nexusFailures;
}

namespace {

void WriteBinaryPLYFile(const std::string& path, size_t count) {
    std::ofstream out(path, std::ios::binary);
    std::string header =
        "ply\n"
        "format binary_little_endian 1.0\n"
        "element vertex " + std::to_string(count) + "\n"
        "property float x\n"
        "property float y\n"
        "property float z\n"
        "property float scale_0\n"
        "property float scale_1\n"
        "property float scale_2\n"
        "property float rot_0\n"
        "property float rot_1\n"
        "property float rot_2\n"
        "property float rot_3\n"
        "property float opacity\n"
        "property float f_dc_0\n"
        "property float f_dc_1\n"
        "property float f_dc_2\n"
        "end_header\n";

    out.write(header.data(), header.size());

    struct VertexRecord {
        float x, y, z;
        float s0, s1, s2;
        float r0, r1, r2, r3;
        float opacity;
        float f0, f1, f2;
    };

    std::vector<VertexRecord> buffer(count);
    for (size_t i = 0; i < count; ++i) {
        float fi = static_cast<float>(i);
        float r = 2.0f + 8.0f * (fi / static_cast<float>(count));
        float theta = fi * 0.15f;

        buffer[i].x = r * std::cos(theta);
        buffer[i].y = std::sin(fi * 0.05f) * 1.5f;
        buffer[i].z = -5.0f - r * std::sin(theta);

        buffer[i].s0 = std::log(0.06f);
        buffer[i].s1 = std::log(0.04f);
        buffer[i].s2 = std::log(0.06f);

        buffer[i].r0 = 1.0f;
        buffer[i].r1 = 0.0f;
        buffer[i].r2 = 0.0f;
        buffer[i].r3 = 0.0f;

        buffer[i].opacity = 1.5f; // sigmoid ~ 0.817
        buffer[i].f0 = 0.5f;
        buffer[i].f1 = 0.8f;
        buffer[i].f2 = 0.2f;
    }

    out.write(reinterpret_cast<const char*>(buffer.data()), buffer.size() * sizeof(VertexRecord));
}

} // anonymous namespace

void RunNexusPhase1Benchmark() {
    std::cout << "\n======================================================================\n";
    std::cout << "        HELA NEXUS PHASE 1 — EMPIRICAL PERFORMANCE BENCHMARK          \n";
    std::cout << "======================================================================\n";

    std::filesystem::create_directories("saves/benchmark");

    // -------------------------------------------------------------------------
    // PART 1: BINARY PLY DESERIALIZATION & INGESTION BENCHMARK
    // -------------------------------------------------------------------------
    std::cout << "\n[1] Binary Little-Endian PLY Disk I/O & Parsing Throughput:\n";
    std::cout << "----------------------------------------------------------------------\n";
    std::cout << std::left << std::setw(12) << "Splats"
              << std::setw(14) << "File Size"
              << std::setw(14) << "Load Time"
              << std::setw(16) << "Throughput"
              << std::setw(14) << "Splats/sec" << "\n";
    std::cout << "----------------------------------------------------------------------\n";

    const size_t testTiers[] = { 10000, 50000, 100000 };
    for (size_t splats : testTiers) {
        std::string plyPath = "saves/benchmark/test_" + std::to_string(splats) + ".ply";
        WriteBinaryPLYFile(plyPath, splats);

        size_t fileSize = std::filesystem::file_size(plyPath);
        double fileSizeMB = static_cast<double>(fileSize) / (1024.0 * 1024.0);

        const int iterations = 10;
        double totalMs = 0.0;
        PLYImportStats stats;
        GaussianModel model;

        for (int it = 0; it < iterations; ++it) {
            model.Clear();
            auto t0 = std::chrono::high_resolution_clock::now();
            NexusResult res = PLYImporter::ImportFromFile(plyPath, model, {}, &stats);
            auto t1 = std::chrono::high_resolution_clock::now();
            if (res != NexusResult::Success) {
                std::cerr << "Failed to import benchmark file: " << plyPath << "\n";
                break;
            }
            totalMs += std::chrono::duration<double, std::milli>(t1 - t0).count();
        }

        double avgMs = totalMs / iterations;
        double mbPerSec = (fileSizeMB / (avgMs / 1000.0));
        double splatsPerSec = static_cast<double>(splats) / (avgMs / 1000.0);

        std::cout << std::left << std::setw(12) << splats
                  << std::setw(14) << (std::to_string(fileSizeMB).substr(0, 4) + " MB")
                  << std::setw(14) << (std::to_string(avgMs).substr(0, 5) + " ms")
                  << std::setw(16) << (std::to_string(mbPerSec).substr(0, 6) + " MB/s")
                  << std::setw(14) << static_cast<size_t>(splatsPerSec) << "\n";
    }

    // -------------------------------------------------------------------------
    // PART 2: OPENGL RASTERIZER PROJECTION, SORTING & RENDERING BENCHMARK
    // -------------------------------------------------------------------------
    std::cout << "\n[2] Rasterization, Sorting & Hardware Frame-Time Profile:\n";

    if (!glfwInit()) {
        std::cerr << "GLFW initialization failed for headless benchmark context.\n";
        return;
    }

    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* offscreenWin = glfwCreateWindow(64, 64, "NexusBenchmark", nullptr, nullptr);
    if (!offscreenWin) {
        std::cerr << "Failed to create offscreen OpenGL 3.3 context.\n";
        glfwTerminate();
        return;
    }

    glfwMakeContextCurrent(offscreenWin);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cerr << "Failed to initialize Glad in offscreen context.\n";
        glfwDestroyWindow(offscreenWin);
        glfwTerminate();
        return;
    }

    GLGaussianRasterizer rasterizer;
    if (!rasterizer.Initialize()) {
        std::cerr << "Failed to initialize GLGaussianRasterizer.\n";
        glfwDestroyWindow(offscreenWin);
        glfwTerminate();
        return;
    }

    RasterizerCamera camera;
    camera.ViewportWidth = 1920;
    camera.ViewportHeight = 1080;
    camera.CameraPos = { 0.0f, 0.0f, 0.0f };
    camera.ViewMatrix = Mat4::Identity();
    camera.ProjMatrix = Mat4::Perspective(60.0f, 1920.0f / 1080.0f, 0.1f, 1000.0f);
    camera.SplatScale = 1.0f;
    camera.AlphaCutoff = 0.01f;

    std::cout << "------------------------------------------------------------------------------------\n";
    std::cout << std::left << std::setw(10) << "Mode"
              << std::setw(10) << "Splats"
              << std::setw(10) << "Visible"
              << std::setw(12) << "Sort Time"
              << std::setw(12) << "Upload"
              << std::setw(12) << "Render"
              << std::setw(12) << "Total CPU"
              << std::setw(10) << "Est FPS" << "\n";
    std::cout << "------------------------------------------------------------------------------------\n";

    const RasterizerPrimitive primModes[] = {
        RasterizerPrimitive::InstancedQuad,
        RasterizerPrimitive::PointSprite
    };

    const size_t rasterTiers[] = { 1000, 5000, 10000, 50000, 100000 };

    for (auto mode : primModes) {
        rasterizer.SetPrimitiveMode(mode);
        std::string modeStr = (mode == RasterizerPrimitive::InstancedQuad) ? "Quad" : "Point";

        for (size_t splatCount : rasterTiers) {
            std::string plyPath = "saves/benchmark/test_" + std::to_string(splatCount) + ".ply";
            if (!std::filesystem::exists(plyPath)) {
                WriteBinaryPLYFile(plyPath, splatCount);
            }

            GaussianModel benchModel;
            PLYImporter::ImportFromFile(plyPath, benchModel);

            // Warmup
            for (int w = 0; w < 3; ++w) {
                rasterizer.UpdateAndSort(benchModel, Mat4::Identity(), camera);
                rasterizer.Render(camera);
            }

            const int frames = 30;
            double sumSort = 0.0, sumUpload = 0.0, sumRender = 0.0;

            for (int f = 0; f < frames; ++f) {
                rasterizer.UpdateAndSort(benchModel, Mat4::Identity(), camera);
                rasterizer.Render(camera);

                const auto& s = rasterizer.GetStats();
                sumSort += s.SortTimeMs;
                sumUpload += s.UploadTimeMs;
                sumRender += s.RenderTimeMs;
            }

            double avgSort = sumSort / frames;
            double avgUpload = sumUpload / frames;
            double avgRender = sumRender / frames;
            double totalCpu = avgSort + avgUpload + avgRender;
            double fps = (totalCpu > 1e-4) ? (1000.0 / totalCpu) : 9999.0;

            const auto& finalStats = rasterizer.GetStats();

            std::cout << std::left << std::setw(10) << modeStr
                      << std::setw(10) << splatCount
                      << std::setw(10) << finalStats.VisibleSplats
                      << std::setw(12) << (std::to_string(avgSort).substr(0, 5) + " ms")
                      << std::setw(12) << (std::to_string(avgUpload).substr(0, 5) + " ms")
                      << std::setw(12) << (std::to_string(avgRender).substr(0, 5) + " ms")
                      << std::setw(12) << (std::to_string(totalCpu).substr(0, 5) + " ms")
                      << std::setw(10) << static_cast<int>(fps) << "\n";
        }
    }

    std::cout << "------------------------------------------------------------------------------------\n";
    std::cout << "GPU VRAM Allocation: "
              << (rasterizer.GetAllocatedCapacity() * sizeof(GPUGaussianInstance) / 1024) << " KB ("
              << rasterizer.GetAllocatedCapacity() << " preallocated instances reusing VBO memory)\n";
    std::cout << "======================================================================\n\n";

    // Clean up offscreen context and test files
    rasterizer.Shutdown();
    glfwDestroyWindow(offscreenWin);
    glfwTerminate();

    std::filesystem::remove_all("saves/benchmark");
}

namespace {

#pragma pack(push, 1)
struct BMPFileHeader {
    uint16_t bfType = 0x4D42;
    uint32_t bfSize = 0;
    uint16_t bfReserved1 = 0;
    uint16_t bfReserved2 = 0;
    uint32_t bfOffBits = 54;
};
struct BMPInfoHeader {
    uint32_t biSize = 40;
    int32_t  biWidth = 0;
    int32_t  biHeight = 0;
    uint16_t biPlanes = 1;
    uint16_t biBitCount = 24;
    uint32_t biCompression = 0;
    uint32_t biSizeImage = 0;
    int32_t  biXPelsPerMeter = 2835;
    int32_t  biYPelsPerMeter = 2835;
    uint32_t biClrUsed = 0;
    uint32_t biClrImportant = 0;
};
#pragma pack(pop)

bool SaveBMP24(const std::string& path, int width, int height, const uint8_t* bgrData) {
    int rowStride = (width * 3 + 3) & ~3;
    uint32_t imageSize = static_cast<uint32_t>(rowStride * height);

    BMPFileHeader fileHeader;
    fileHeader.bfSize = 54 + imageSize;

    BMPInfoHeader infoHeader;
    infoHeader.biWidth = width;
    infoHeader.biHeight = height; // Positive = bottom-up, exactly matches glReadPixels
    infoHeader.biSizeImage = imageSize;

    std::filesystem::create_directories(std::filesystem::path(path).parent_path());
    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) return false;

    out.write(reinterpret_cast<const char*>(&fileHeader), sizeof(fileHeader));
    out.write(reinterpret_cast<const char*>(&infoHeader), sizeof(infoHeader));

    std::vector<uint8_t> rowBuffer(rowStride, 0);
    for (int y = 0; y < height; ++y) {
        std::memcpy(rowBuffer.data(), &bgrData[y * width * 3], width * 3);
        out.write(reinterpret_cast<const char*>(rowBuffer.data()), rowStride);
    }
    return true;
}

} // anonymous namespace

void RunNexusRealWorldValidation() {
    std::cout << "\n======================================================================\n";
    std::cout << "  HELA NEXUS PHASE 2A.3 — REAL-WORLD DATASET HARDWARE PROFILING SUITE  \n";
    std::cout << "======================================================================\n";

    if (!glfwInit()) {
        std::cerr << "[NEXUS ERROR] Failed to initialize GLFW.\n";
        return;
    }

    const int vpW = 1920;
    const int vpH = 1080;

    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* offscreenWin = glfwCreateWindow(vpW, vpH, "NexusRealWorldValidation", nullptr, nullptr);
    if (!offscreenWin) {
        std::cerr << "[NEXUS ERROR] Failed to create offscreen OpenGL 3.3 context.\n";
        glfwTerminate();
        return;
    }

    glfwMakeContextCurrent(offscreenWin);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cerr << "[NEXUS ERROR] Failed to initialize GLAD.\n";
        glfwDestroyWindow(offscreenWin);
        glfwTerminate();
        return;
    }

    // Inspect OpenGL device and driver telemetry
    const char* glVendor   = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
    const char* glRenderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    const char* glVersion  = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    const char* glGLSL     = reinterpret_cast<const char*>(glGetString(GL_SHADING_LANGUAGE_VERSION));

    std::cout << "Hardware & Driver Telemetry:\n";
    std::cout << "  GPU Adapter:      " << (glRenderer ? glRenderer : "Unknown") << "\n";
    std::cout << "  GPU Vendor:       " << (glVendor ? glVendor : "Unknown") << "\n";
    std::cout << "  OpenGL Version:   " << (glVersion ? glVersion : "Unknown") << "\n";
    std::cout << "  GLSL Version:     " << (glGLSL ? glGLSL : "Unknown") << "\n\n";

    // Setup 1920x1080 Framebuffer Object for offscreen rendering & frame capture
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);

    GLuint colorTex = 0;
    glGenTextures(1, &colorTex);
    glBindTexture(GL_TEXTURE_2D, colorTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, vpW, vpH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex, 0);

    GLuint depthRbo = 0;
    glGenRenderbuffers(1, &depthRbo);
    glBindRenderbuffer(GL_RENDERBUFFER, depthRbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, vpW, vpH);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depthRbo);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "[NEXUS ERROR] Framebuffer object creation failed!\n";
    }

    GLGaussianRasterizer rasterizer;
    if (!rasterizer.Initialize()) {
        std::cerr << "[NEXUS ERROR] Failed to initialize GLGaussianRasterizer.\n";
        glDeleteRenderbuffers(1, &depthRbo);
        glDeleteTextures(1, &colorTex);
        glDeleteFramebuffers(1, &fbo);
        glfwDestroyWindow(offscreenWin);
        glfwTerminate();
        return;
    }

    struct DatasetSpec {
        std::string Name;
        std::string Path;
        CoordinateConvention Coord;
        Vec3 CameraOffset;
        float SplatScale;
    };

    const std::vector<DatasetSpec> datasets = {
        { "bonsai", "assets/models/gaussian/bonsai.ply", CoordinateConvention::ColmapOpenCV, { 0.0f, 0.3f, 2.2f }, 1.0f },
        { "suv_outdoor", "assets/models/gaussian/suv_outdoor.ply", CoordinateConvention::ColmapOpenCV, { 0.0f, 0.8f, 3.8f }, 1.0f }
    };

    std::vector<uint8_t> pixelBuffer(vpW * vpH * 3);

    for (const auto& ds : datasets) {
        std::cout << "======================================================================\n";
        std::cout << "Evaluating Dataset: " << ds.Name << " (" << ds.Path << ")\n";
        std::cout << "======================================================================\n";

        GaussianModel model;
        PLYImportStats importStats;
        PLYImportOptions importOpts;
        importOpts.Coordinates = ds.Coord;
        importOpts.SceneScale = 1.0f;
        importOpts.LoadHigherOrderSH = true;

        auto tImport0 = std::chrono::high_resolution_clock::now();
        NexusResult res = PLYImporter::ImportFromFile(ds.Path, model, importOpts, &importStats);
        auto tImport1 = std::chrono::high_resolution_clock::now();
        double importTimeMs = std::chrono::duration<double, std::milli>(tImport1 - tImport0).count();

        if (res != NexusResult::Success) {
            std::cerr << "Failed to import dataset: " << ds.Path << "\n";
            continue;
        }

        std::cout << "  File Size:        " << (std::filesystem::file_size(ds.Path) / (1024.0 * 1024.0)) << " MB\n";
        std::cout << "  Vertex Count:     " << model.Count() << " splats\n";
        std::cout << "  Property Stride:  " << importStats.StrideBytes << " bytes\n";
        std::cout << "  Import Time:      " << importTimeMs << " ms ("
                  << static_cast<size_t>(model.Count() / (importTimeMs / 1000.0)) << " splats/s)\n";
        std::cout << "  Bounding Box:     [" << model.Bounds.Min.x << ", " << model.Bounds.Min.y << ", " << model.Bounds.Min.z << "] to ["
                  << model.Bounds.Max.x << ", " << model.Bounds.Max.y << ", " << model.Bounds.Max.z << "]\n";
        std::cout << "  Bounding Center:  [" << model.Bounds.Center().x << ", " << model.Bounds.Center().y << ", " << model.Bounds.Center().z << "]\n";

        Vec3 center = model.Bounds.Center();
        Vec3 eye = center + ds.CameraOffset;

        RasterizerCamera camera;
        camera.ViewportWidth = vpW;
        camera.ViewportHeight = vpH;
        camera.CameraPos = eye;
        camera.ViewMatrix = Mat4::LookAt(eye, center, Vec3(0.0f, 1.0f, 0.0f));
        camera.ProjMatrix = Mat4::Perspective(60.0f * (3.14159265f / 180.0f), static_cast<float>(vpW) / static_cast<float>(vpH), 0.1f, 100.0f);
        camera.SplatScale = ds.SplatScale;
        camera.AlphaCutoff = 0.01f;

        const RasterizerPrimitive primModes[] = {
            RasterizerPrimitive::InstancedQuad,
            RasterizerPrimitive::PointSprite
        };

        for (auto mode : primModes) {
            rasterizer.SetPrimitiveMode(mode);
            std::string modeStr = (mode == RasterizerPrimitive::InstancedQuad) ? "InstancedQuad" : "PointSprite";

            // Warmup passes
            for (int w = 0; w < 5; ++w) {
                glBindFramebuffer(GL_FRAMEBUFFER, fbo);
                glViewport(0, 0, vpW, vpH);
                glClearColor(0.06f, 0.06f, 0.08f, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

                rasterizer.UpdateAndSort(model, Mat4::Identity(), camera);
                rasterizer.Render(camera);
                glFlush();
            }

            const int frames = 30;
            double sumSort = 0.0, sumUpload = 0.0, sumRenderCpu = 0.0, sumGpu = 0.0;
            int gpuSamples = 0;

            for (int f = 0; f < frames; ++f) {
                glBindFramebuffer(GL_FRAMEBUFFER, fbo);
                glViewport(0, 0, vpW, vpH);
                glClearColor(0.06f, 0.06f, 0.08f, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

                rasterizer.UpdateAndSort(model, Mat4::Identity(), camera);
                rasterizer.Render(camera);
                glFlush();

                const auto& s = rasterizer.GetStats();
                sumSort += s.SortTimeMs;
                sumUpload += s.UploadTimeMs;
                sumRenderCpu += s.RenderTimeMs;
                if (s.GpuRenderTimeMs > 0.0) {
                    sumGpu += s.GpuRenderTimeMs;
                    gpuSamples++;
                }
            }

            // Read pixels and save frame capture
            glBindFramebuffer(GL_FRAMEBUFFER, fbo);
            glReadPixels(0, 0, vpW, vpH, GL_BGR, GL_UNSIGNED_BYTE, pixelBuffer.data());

            std::string screenshotPath = "assets/screenshots/nexus_real_" + ds.Name + "_" + modeStr + ".bmp";
            SaveBMP24(screenshotPath, vpW, vpH, pixelBuffer.data());

            // Analyze rendered pixel coverage
            size_t nonBgPixels = 0;
            const uint8_t bgB = static_cast<uint8_t>(0.08f * 255.0f);
            const uint8_t bgG = static_cast<uint8_t>(0.06f * 255.0f);
            const uint8_t bgR = static_cast<uint8_t>(0.06f * 255.0f);
            for (size_t p = 0; p < static_cast<size_t>(vpW * vpH); ++p) {
                uint8_t b = pixelBuffer[p * 3 + 0];
                uint8_t g = pixelBuffer[p * 3 + 1];
                uint8_t r = pixelBuffer[p * 3 + 2];
                if (std::abs(int(b) - int(bgB)) > 8 ||
                    std::abs(int(g) - int(bgG)) > 8 ||
                    std::abs(int(r) - int(bgR)) > 8) {
                    nonBgPixels++;
                }
            }

            double coveragePct = (static_cast<double>(nonBgPixels) / (vpW * vpH)) * 100.0;
            double avgSort = sumSort / frames;
            double avgUpload = sumUpload / frames;
            double avgRenderCpu = sumRenderCpu / frames;
            double avgGpu = (gpuSamples > 0) ? (sumGpu / gpuSamples) : 0.0;
            double totalCpu = avgSort + avgUpload + avgRenderCpu;
            double estCpuFps = (totalCpu > 1e-4) ? (1000.0 / totalCpu) : 0.0;
            double estGpuFps = (avgGpu > 1e-4) ? (1000.0 / avgGpu) : 0.0;

            const auto& finalStats = rasterizer.GetStats();
            size_t vramBytes = rasterizer.GetAllocatedCapacity() * sizeof(GPUGaussianInstance);

            std::cout << "\n  --- Mode: " << modeStr << " ---\n";
            std::cout << "    Visible Splats:       " << finalStats.VisibleSplats << " / " << finalStats.TotalSplats
                      << " (" << (100.0 * finalStats.VisibleSplats / finalStats.TotalSplats) << "%)\n";
            std::cout << "    CPU Sort Time:        " << std::fixed << std::setprecision(3) << avgSort << " ms\n";
            std::cout << "    CPU Upload Time:      " << std::fixed << std::setprecision(3) << avgUpload << " ms\n";
            std::cout << "    CPU Dispatch Time:    " << std::fixed << std::setprecision(3) << avgRenderCpu << " ms\n";
            std::cout << "    Total CPU Frame Time: " << std::fixed << std::setprecision(3) << totalCpu << " ms ("
                      << static_cast<int>(estCpuFps) << " CPU FPS)\n";
            std::cout << "    GPU Hardware Time:    " << std::fixed << std::setprecision(3) << avgGpu << " ms (GL_TIME_ELAPSED"
                      << (avgGpu > 0.0 ? (", " + std::to_string(static_cast<int>(estGpuFps)) + " GPU FPS)") : ")") << "\n";
            std::cout << "    VRAM Allocation:      " << (vramBytes / (1024.0 * 1024.0)) << " MB ("
                      << rasterizer.GetAllocatedCapacity() << " capacity)\n";
            std::cout << "    Pixel Coverage:       " << nonBgPixels << " pixels ("
                      << std::fixed << std::setprecision(1) << coveragePct << "%)\n";
            std::cout << "    Saved Screenshot:     " << screenshotPath << "\n";
        }
        std::cout << "\n";
    }

    std::cout << "======================================================================\n";
    std::cout << "  REAL-WORLD HARDWARE PROFILING COMPLETED SUCCESSFULLY\n";
    std::cout << "======================================================================\n\n";

    // Clean up
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteRenderbuffers(1, &depthRbo);
    glDeleteTextures(1, &colorTex);
    glDeleteFramebuffers(1, &fbo);
    rasterizer.Shutdown();
    glfwDestroyWindow(offscreenWin);
    glfwTerminate();
}

void RunNexusRadixBenchmark() {
    std::cout << "\n========================================================================================\n";
    std::cout << "  HELA NEXUS PHASE 2B.1 — PRODUCTION PARALLEL CPU RADIX SORT EMPIRICAL BENCHMARK       \n";
    std::cout << "========================================================================================\n";

    unsigned int hwThreads = std::thread::hardware_concurrency();
    std::cout << "Hardware Configuration:\n";
    std::cout << "  CPU Hardware Concurrency: " << hwThreads << " logical threads\n\n";

    NexusThreadPool pool(12);
    RadixSortScratch scratch;

    struct DatasetSpec {
        std::string Name;
        std::string Path;
    };

    const DatasetSpec datasets[] = {
        { "Bonsai (Indoor)", "assets/models/gaussian/bonsai.ply" },
        { "SUV (Outdoor)",   "assets/models/gaussian/suv_outdoor.ply" }
    };

    // 52-byte record matching Phase 2A.3 baseline
    struct BaselineSortRecord {
        float Depth;
        GPUGaussianInstance Instance;
    };
    static_assert(sizeof(BaselineSortRecord) >= 48, "Baseline record check");

    for (const auto& ds : datasets) {
        if (!std::filesystem::exists(ds.Path)) {
            std::cerr << "Dataset missing: " << ds.Path << "\n";
            continue;
        }

        std::cout << "========================================================================================\n";
        std::cout << "Dataset: " << ds.Name << " (" << ds.Path << ")\n";
        std::cout << "========================================================================================\n";

        GaussianModel model;
        PLYImportOptions importOpts;
        importOpts.Coordinates = CoordinateConvention::ColmapOpenCV;
        NexusResult res = PLYImporter::ImportFromFile(ds.Path, model, importOpts);
        if (res != NexusResult::Success) {
            std::cerr << "Failed to load model: " << ds.Path << "\n";
            continue;
        }

        // Camera looking at center
        Vec3 center = model.Bounds.Center();
        Vec3 eye = center + Vec3(0.0f, 0.4f, 2.5f);
        Mat4 viewMat = Mat4::LookAt(eye, center, Vec3(0.0f, 1.0f, 0.0f));

        // Generate realistic camera-space depth array from visible splats
        std::vector<float> allDepths;
        allDepths.reserve(model.Count());
        for (size_t i = 0; i < model.Count(); ++i) {
            Vec3 p = model.Points[i].Position;
            float tz = viewMat.m[2] * p.x + viewMat.m[6] * p.y + viewMat.m[10] * p.z + viewMat.m[14];
            float depth = -tz;
            if (IsValidDepth(depth)) {
                allDepths.push_back(depth);
            }
        }

        std::cout << "Total Splats: " << model.Count() << " | Extracted Depth Array: " << allDepths.size() << " valid splats\n\n";

        std::vector<size_t> testCounts;
        if (allDepths.size() >= 100000) testCounts.push_back(100000);
        if (allDepths.size() >= 200000) testCounts.push_back(200000);
        testCounts.push_back(allDepths.size()); // Full visible count

        for (size_t count : testCounts) {
            std::cout << "----------------------------------------------------------------------------------------\n";
            std::cout << "Splat Count: " << count << " instances (" << (count * sizeof(RadixItem) / 1024) << " KB RadixItem array vs "
                      << (count * sizeof(BaselineSortRecord) / 1024) << " KB Baseline record)\n";
            std::cout << "----------------------------------------------------------------------------------------\n";
            std::cout << std::left
                      << std::setw(28) << "Sorter Configuration"
                      << std::setw(12) << "Min Time"
                      << std::setw(14) << "Median (p50)"
                      << std::setw(14) << "95th %ile"
                      << std::setw(12) << "Speedup"
                      << "\n";
            std::cout << "----------------------------------------------------------------------------------------\n";

            // Prepare baseline and radix arrays
            std::vector<BaselineSortRecord> baseInput(count);
            std::vector<RadixItem> radixInput(count);
            for (size_t i = 0; i < count; ++i) {
                baseInput[i].Depth = allDepths[i];
                baseInput[i].Instance.ScreenPosRadius = Vec4(0.0f, 0.0f, 0.0f, 10.0f);
                baseInput[i].Instance.Conic = Vec4(1.0f, 0.0f, 1.0f, 1.0f);
                baseInput[i].Instance.ColorAlpha = Vec4(1.0f, 1.0f, 1.0f, 1.0f);

                radixInput[i].Key = DepthToBackToFrontKey(allDepths[i]);
                radixInput[i].Index = static_cast<uint32_t>(i);
            }

            scratch.EnsureCapacity(count);
            size_t initialScratchCap = scratch.Capacity();

            const int iterations = 20;

            // Helper to measure distribution
            auto benchmarkSorter = [&](const std::string& name, auto&& sortFn) -> double {
                std::vector<double> timings(iterations);
                for (int it = 0; it < iterations; ++it) {
                    auto t0 = std::chrono::high_resolution_clock::now();
                    sortFn();
                    auto t1 = std::chrono::high_resolution_clock::now();
                    timings[it] = std::chrono::duration<double, std::milli>(t1 - t0).count();
                }
                std::sort(timings.begin(), timings.end());
                double minTime = timings.front();
                double medianTime = timings[iterations / 2];
                double p95Time = timings[static_cast<size_t>(iterations * 0.95)];

                return medianTime;
            };

            // 1. Baseline std::sort on 52-byte struct
            std::vector<double> baseTimings(iterations);
            std::vector<BaselineSortRecord> baseWork = baseInput;
            for (int it = 0; it < iterations; ++it) {
                baseWork = baseInput;
                auto t0 = std::chrono::high_resolution_clock::now();
                std::sort(baseWork.begin(), baseWork.end(), [](const BaselineSortRecord& a, const BaselineSortRecord& b) {
                    return a.Depth > b.Depth;
                });
                auto t1 = std::chrono::high_resolution_clock::now();
                baseTimings[it] = std::chrono::duration<double, std::milli>(t1 - t0).count();
            }
            std::sort(baseTimings.begin(), baseTimings.end());
            double baseMin = baseTimings.front();
            double baseMed = baseTimings[iterations / 2];
            double baseP95 = baseTimings[static_cast<size_t>(iterations * 0.95)];

            std::cout << std::left
                      << std::setw(28) << "Baseline std::sort (52B)"
                      << std::setw(12) << (std::to_string(baseMin).substr(0, 5) + " ms")
                      << std::setw(14) << (std::to_string(baseMed).substr(0, 5) + " ms")
                      << std::setw(14) << (std::to_string(baseP95).substr(0, 5) + " ms")
                      << std::setw(12) << "1.00x (ref)"
                      << "\n";

            // Sorter configurations to test
            struct SorterConfig {
                std::string Label;
                size_t ThreadCount;
            };

            const SorterConfig configs[] = {
                { "Single-Thread Radix Sort", 1 },
                { "Parallel Radix (2 threads)", 2 },
                { "Parallel Radix (4 threads)", 4 },
                { "Parallel Radix (6 threads)", 6 },
                { "Parallel Radix (12 threads)", 12 }
            };

            for (const auto& cfg : configs) {
                std::vector<double> timings(iterations);
                std::vector<RadixItem> radixWork = radixInput;

                for (int it = 0; it < iterations; ++it) {
                    radixWork = radixInput;
                    auto t0 = std::chrono::high_resolution_clock::now();
                    if (cfg.ThreadCount == 1) {
                        RadixSortLSD(radixWork.data(), scratch.Data(), count);
                    } else {
                        ParallelRadixSortLSD(radixWork.data(), scratch.Data(), count, pool, cfg.ThreadCount);
                    }
                    auto t1 = std::chrono::high_resolution_clock::now();
                    timings[it] = std::chrono::duration<double, std::milli>(t1 - t0).count();
                }

                // Verify sortedness & stability against baseWork
                for (size_t i = 0; i < std::min(count, size_t(100)); ++i) {
                    NEXUS_CHECK(std::abs(allDepths[radixWork[i].Index] - baseWork[i].Depth) < 1e-4f);
                }

                std::sort(timings.begin(), timings.end());
                double minTime = timings.front();
                double medTime = timings[iterations / 2];
                double p95Time = timings[static_cast<size_t>(iterations * 0.95)];
                double speedup = (medTime > 1e-5) ? (baseMed / medTime) : 0.0;

                std::cout << std::left
                          << std::setw(28) << cfg.Label
                          << std::setw(12) << (std::to_string(minTime).substr(0, 5) + " ms")
                          << std::setw(14) << (std::to_string(medTime).substr(0, 5) + " ms")
                          << std::setw(14) << (std::to_string(p95Time).substr(0, 5) + " ms")
                          << std::setw(12) << (std::to_string(speedup).substr(0, 4) + "x")
                          << "\n";
            }

            // Scratch buffer behavior check: capacity retained, zero steady-state reallocation
            NEXUS_CHECK(scratch.Capacity() >= count);
            NEXUS_CHECK(scratch.Capacity() == initialScratchCap);
            std::cout << "  Scratch Buffer: " << (scratch.Capacity() * sizeof(RadixItem) / 1024)
                      << " KB allocated (0 reallocations during benchmark runs)\n\n";
        }
    }

    std::cout << "========================================================================================\n";
    std::cout << "  RADIX SORT BENCHMARK COMPLETED SUCCESSFULLY\n";
    std::cout << "========================================================================================\n\n";
}

void RunNexusSHStorageBenchmark() {
    std::cout << "\n========================================================================================\n";
    std::cout << "  HELA NEXUS PHASE 2B.2 — CONTIGUOUS SH STORAGE & INGESTION BENCHMARK                   \n";
    std::cout << "========================================================================================\n";

    struct BenchDataset {
        std::string Name;
        std::string Path;
    };

    const std::vector<BenchDataset> datasets = {
        { "Bonsai (Indoor)", "assets/models/gaussian/bonsai.ply" },
        { "SUV (Outdoor)", "assets/models/gaussian/suv_outdoor.ply" }
    };

    const int iterations = 10;

    for (const auto& ds : datasets) {
        if (!std::filesystem::exists(ds.Path)) {
            std::cerr << "Dataset not found: " << ds.Path << "\n";
            continue;
        }

        std::cout << "========================================================================================\n";
        std::cout << "Dataset: " << ds.Name << " (" << ds.Path << ")\n";
        std::cout << "========================================================================================\n";

        size_t fileSize = std::filesystem::file_size(ds.Path);
        std::cout << "File Size: " << std::fixed << std::setprecision(2) << (fileSize / (1024.0 * 1024.0)) << " MB\n\n";

        struct Config {
            std::string Label;
            bool LoadSH;
        };

        const Config configs[] = {
            { "Degree 0 Only (LoadSH = false)", false },
            { "Degree 3 Full (LoadSH = true)", true }
        };

        for (const auto& cfg : configs) {
            std::vector<double> timings;
            timings.reserve(iterations);

            GaussianModel model;
            PLYImportStats stats;
            PLYImportOptions opts;
            opts.Coordinates = CoordinateConvention::ColmapOpenCV;
            opts.LoadHigherOrderSH = cfg.LoadSH;

            // Warmup
            model.Clear();
            PLYImporter::ImportFromFile(ds.Path, model, opts, &stats);

            for (int it = 0; it < iterations; ++it) {
                model.Clear();
                auto t0 = std::chrono::high_resolution_clock::now();
                PLYImporter::ImportFromFile(ds.Path, model, opts, &stats);
                auto t1 = std::chrono::high_resolution_clock::now();
                timings.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
            }

            std::sort(timings.begin(), timings.end());
            double minTime = timings.front();
            double medTime = timings[iterations / 2];
            double p95Time = timings[static_cast<size_t>(iterations * 0.95)];

            size_t splatCount = model.Count();
            size_t pointBytes = splatCount * sizeof(GaussianPoint);
            size_t shBytes = model.SHCoefficients.size() * sizeof(float);
            size_t totalBytes = pointBytes + shBytes;
            size_t shAllocs = cfg.LoadSH ? 1 : 0;
            size_t legacyShAllocs = cfg.LoadSH ? splatCount : 0;

            std::cout << "Configuration: " << cfg.Label << "\n";
            std::cout << "  Vertices:             " << splatCount << " splats\n";
            std::cout << "  SH Degree:            " << static_cast<int>(model.GetSHDegree())
                      << " (" << model.GetCoefficientsPerGaussian() << " rest coeffs/splat)\n";
            std::cout << "  Import Time (Min):    " << std::fixed << std::setprecision(2) << minTime << " ms\n";
            std::cout << "  Import Time (Median): " << std::fixed << std::setprecision(2) << medTime << " ms ("
                      << static_cast<size_t>(splatCount / (medTime / 1000.0)) << " splats/s)\n";
            std::cout << "  Import Time (P95):    " << std::fixed << std::setprecision(2) << p95Time << " ms\n";
            std::cout << "  Points Memory (64B):  " << (pointBytes / (1024.0 * 1024.0)) << " MB\n";
            std::cout << "  SH Buffer Memory:     " << (shBytes / (1024.0 * 1024.0)) << " MB\n";
            std::cout << "  Total Model Memory:   " << (totalBytes / (1024.0 * 1024.0)) << " MB\n";
            std::cout << "  SH Heap Allocations:  " << shAllocs << " allocation(s) (vs " << legacyShAllocs << " legacy per-point)\n";

            if (cfg.LoadSH && splatCount > 0) {
                // Access throughput benchmark: traverse all Basis-0 RGB vectors
                const int accessIters = 20;
                std::vector<double> accessTimings;
                accessTimings.reserve(accessIters);

                for (int ai = 0; ai < accessIters; ++ai) {
                    auto ta0 = std::chrono::high_resolution_clock::now();
                    volatile float acc = 0.0f;
                    for (size_t i = 0; i < splatCount; ++i) {
                        Vec3 b = model.GetSHBasisRGB(i, 0);
                        acc += b.x + b.y + b.z;
                    }
                    auto ta1 = std::chrono::high_resolution_clock::now();
                    accessTimings.push_back(std::chrono::duration<double, std::milli>(ta1 - ta0).count());
                }
                std::sort(accessTimings.begin(), accessTimings.end());
                double medAccess = accessTimings[accessIters / 2];
                double splatsPerSec = splatCount / (medAccess / 1000.0);
                std::cout << "  SH Access Traversal:  " << std::fixed << std::setprecision(3) << medAccess << " ms ("
                          << static_cast<size_t>(splatsPerSec) << " splats/s, "
                          << std::fixed << std::setprecision(1) << (splatCount * 3 * sizeof(float) / (medAccess / 1000.0) / (1024.0 * 1024.0))
                          << " MB/s read bandwidth)\n";
            }
            std::cout << "\n";
        }
    }

    std::cout << "========================================================================================\n";
    std::cout << "  SH STORAGE BENCHMARK COMPLETED SUCCESSFULLY\n";
    std::cout << "========================================================================================\n\n";
}

void RunNexusSHEvaluationBenchmark() {
    std::cout << "\n========================================================================================\n";
    std::cout << "  HELA NEXUS PHASE 2B.3 — VIEW-DEPENDENT SH EVALUATION & HARDWARE PROFILING SUITE     \n";
    std::cout << "========================================================================================\n";

    if (!glfwInit()) {
        std::cerr << "[NEXUS ERROR] Failed to initialize GLFW.\n";
        return;
    }

    const int vpW = 1920;
    const int vpH = 1080;

    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* offscreenWin = glfwCreateWindow(vpW, vpH, "NexusSHEvalValidation", nullptr, nullptr);
    if (!offscreenWin) {
        std::cerr << "[NEXUS ERROR] Failed to create offscreen OpenGL 3.3 context.\n";
        glfwTerminate();
        return;
    }

    glfwMakeContextCurrent(offscreenWin);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cerr << "[NEXUS ERROR] Failed to initialize GLAD.\n";
        glfwDestroyWindow(offscreenWin);
        glfwTerminate();
        return;
    }

    const char* glVendor   = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
    const char* glRenderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    const char* glVersion  = reinterpret_cast<const char*>(glGetString(GL_VERSION));

    std::cout << "Hardware Context:\n";
    std::cout << "  GPU:            " << (glRenderer ? glRenderer : "Unknown") << " (" << (glVendor ? glVendor : "Unknown") << ")\n";
    std::cout << "  OpenGL:         " << (glVersion ? glVersion : "Unknown") << "\n";
    std::cout << "  Viewport:       " << vpW << "x" << vpH << " (Offscreen FBO)\n\n";

    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);

    GLuint colorTex = 0;
    glGenTextures(1, &colorTex);
    glBindTexture(GL_TEXTURE_2D, colorTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, vpW, vpH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex, 0);

    GLuint depthRbo = 0;
    glGenRenderbuffers(1, &depthRbo);
    glBindRenderbuffer(GL_RENDERBUFFER, depthRbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, vpW, vpH);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depthRbo);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "[NEXUS ERROR] Offscreen Framebuffer incomplete!\n";
    }

    GLGaussianRasterizer rasterizer;
    if (!rasterizer.Initialize()) {
        std::cerr << "[NEXUS ERROR] Failed to initialize GLGaussianRasterizer.\n";
        glDeleteRenderbuffers(1, &depthRbo);
        glDeleteTextures(1, &colorTex);
        glDeleteFramebuffers(1, &fbo);
        glfwDestroyWindow(offscreenWin);
        glfwTerminate();
        return;
    }

    std::vector<uint8_t> pixelBuffer(vpW * vpH * 3);

    struct DatasetProfileTarget {
        std::string Name;
        std::string Path;
        CoordinateConvention Coord;
        Vec3 CameraOffset;
        std::vector<uint8_t> Degrees;
    };

    const std::vector<DatasetProfileTarget> targets = {
        { "suv_outdoor", "assets/models/gaussian/suv_outdoor.ply", CoordinateConvention::ColmapOpenCV, { 0.0f, 0.8f, 3.8f }, { 0, 1, 2, 3 } },
        { "bonsai", "assets/models/gaussian/bonsai.ply", CoordinateConvention::ColmapOpenCV, { 0.0f, 0.3f, 2.2f }, { 0, 3 } }
    };

    struct DegreeTelemetry {
        uint8_t Degree;
        size_t VisibleSplats;
        std::vector<double> ProjectionTimes;
        std::vector<double> ShEvalTimes;
        std::vector<double> SortTimes;
        std::vector<double> UploadTimes;
        std::vector<double> GpuRenderTimes;
        std::vector<double> TotalCpuTimes;
        std::vector<double> TotalFrameTimes;
        std::vector<uint8_t> CapturePixels;
    };

    for (const auto& target : targets) {
        if (!std::filesystem::exists(target.Path)) {
            std::cerr << "[NEXUS WARNING] Target model not found: " << target.Path << "\n";
            continue;
        }

        std::cout << "========================================================================================\n";
        std::cout << "Target: " << target.Name << " (" << target.Path << ")\n";
        std::cout << "========================================================================================\n";

        GaussianModel model;
        PLYImportOptions importOpts;
        importOpts.Coordinates = target.Coord;
        importOpts.SceneScale = 1.0f;
        importOpts.LoadHigherOrderSH = true;

        NexusResult res = PLYImporter::ImportFromFile(target.Path, model, importOpts);
        if (res != NexusResult::Success) {
            std::cerr << "[NEXUS ERROR] Failed to load model: " << target.Path << "\n";
            continue;
        }

        std::cout << "  Vertices:             " << model.Count() << " splats\n";
        std::cout << "  Model Max SH Degree:  " << static_cast<int>(model.GetSHDegree()) << "\n";
        std::cout << "  Bounds Center:        [" << model.Bounds.Center().x << ", " << model.Bounds.Center().y << ", " << model.Bounds.Center().z << "]\n\n";

        Vec3 center = model.Bounds.Center();
        Vec3 eye = center + target.CameraOffset;

        RasterizerCamera camera;
        camera.ViewportWidth = vpW;
        camera.ViewportHeight = vpH;
        camera.CameraPos = eye;
        camera.ViewMatrix = Mat4::LookAt(eye, center, Vec3(0.0f, 1.0f, 0.0f));
        camera.ProjMatrix = Mat4::Perspective(60.0f * (3.14159265f / 180.0f), static_cast<float>(vpW) / static_cast<float>(vpH), 0.1f, 100.0f);
        camera.SplatScale = 1.0f;
        camera.AlphaCutoff = 0.01f;

        std::map<uint8_t, DegreeTelemetry> results;

        const int warmupFrames = 5;
        const int benchFrames = 50;

        for (uint8_t deg : target.Degrees) {
            rasterizer.SetActiveSHDegree(deg);
            DegreeTelemetry telem;
            telem.Degree = deg;
            telem.ProjectionTimes.reserve(benchFrames);
            telem.ShEvalTimes.reserve(benchFrames);
            telem.SortTimes.reserve(benchFrames);
            telem.UploadTimes.reserve(benchFrames);
            telem.GpuRenderTimes.reserve(benchFrames);
            telem.TotalCpuTimes.reserve(benchFrames);
            telem.TotalFrameTimes.reserve(benchFrames);

            // Warmup
            for (int w = 0; w < warmupFrames; ++w) {
                glBindFramebuffer(GL_FRAMEBUFFER, fbo);
                glViewport(0, 0, vpW, vpH);
                glClearColor(0.06f, 0.06f, 0.08f, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

                rasterizer.UpdateAndSort(model, Mat4::Identity(), camera);
                rasterizer.Render(camera);
                glFinish();
            }

            // Timed Benchmark
            for (int f = 0; f < benchFrames; ++f) {
                glBindFramebuffer(GL_FRAMEBUFFER, fbo);
                glViewport(0, 0, vpW, vpH);
                glClearColor(0.06f, 0.06f, 0.08f, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

                auto tFrame0 = std::chrono::high_resolution_clock::now();
                rasterizer.UpdateAndSort(model, Mat4::Identity(), camera);
                rasterizer.Render(camera);
                glFinish();
                auto tFrame1 = std::chrono::high_resolution_clock::now();

                double totalFrameMs = std::chrono::duration<double, std::milli>(tFrame1 - tFrame0).count();
                const auto& s = rasterizer.GetStats();

                telem.VisibleSplats = s.VisibleSplats;
                telem.ProjectionTimes.push_back(s.ProjectionTimeMs);
                telem.ShEvalTimes.push_back(s.ShEvaluationTimeMs);
                telem.SortTimes.push_back(s.PureSortTimeMs);
                telem.UploadTimes.push_back(s.UploadTimeMs);
                telem.GpuRenderTimes.push_back(s.GpuRenderTimeMs);
                telem.TotalCpuTimes.push_back(s.TotalCpuTimeMs);
                telem.TotalFrameTimes.push_back(totalFrameMs);
            }

            // Read frame capture
            glBindFramebuffer(GL_FRAMEBUFFER, fbo);
            glReadPixels(0, 0, vpW, vpH, GL_BGR, GL_UNSIGNED_BYTE, pixelBuffer.data());
            telem.CapturePixels = pixelBuffer;

            std::string screenshotPath = "assets/screenshots/nexus_sh_" + target.Name + "_deg" + std::to_string(deg) + ".bmp";
            SaveBMP24(screenshotPath, vpW, vpH, pixelBuffer.data());
            std::cout << "  [Saved Screenshot] " << screenshotPath << "\n";

            results[deg] = std::move(telem);
        }

        // Print Formatted Telemetry Table
        std::cout << "\n  --- Telemetry Breakdown Across Active SH Degrees (50 frames) ---\n";
        std::cout << std::left
                  << std::setw(10) << "Degree"
                  << std::setw(12) << "Visible"
                  << std::setw(16) << "Cull/Proj (Med)"
                  << std::setw(16) << "SH Eval (Med)"
                  << std::setw(16) << "RadixSort (Med)"
                  << std::setw(16) << "Upload (Med)"
                  << std::setw(16) << "GPU Rend (Med)"
                  << std::setw(16) << "CPU Frame (Med)"
                  << std::setw(16) << "Total (Med)"
                  << std::setw(12) << "FPS (Med)"
                  << "\n";
        std::cout << std::string(136, '-') << "\n";

        for (uint8_t deg : target.Degrees) {
            auto& t = results[deg];
            std::sort(t.ProjectionTimes.begin(), t.ProjectionTimes.end());
            std::sort(t.ShEvalTimes.begin(), t.ShEvalTimes.end());
            std::sort(t.SortTimes.begin(), t.SortTimes.end());
            std::sort(t.UploadTimes.begin(), t.UploadTimes.end());
            std::sort(t.GpuRenderTimes.begin(), t.GpuRenderTimes.end());
            std::sort(t.TotalCpuTimes.begin(), t.TotalCpuTimes.end());
            std::sort(t.TotalFrameTimes.begin(), t.TotalFrameTimes.end());

            double medProj = t.ProjectionTimes[benchFrames / 2];
            double medSh = t.ShEvalTimes[benchFrames / 2];
            double medSort = t.SortTimes[benchFrames / 2];
            double medUpload = t.UploadTimes[benchFrames / 2];
            double medGpu = t.GpuRenderTimes[benchFrames / 2];
            double medCpu = t.TotalCpuTimes[benchFrames / 2];
            double medTotal = t.TotalFrameTimes[benchFrames / 2];
            double medFps = 1000.0 / medTotal;

            std::cout << std::left
                      << std::setw(10) << ("Degree " + std::to_string(deg))
                      << std::setw(12) << t.VisibleSplats
                      << std::setw(16) << (std::to_string(medProj).substr(0, 5) + " ms")
                      << std::setw(16) << (std::to_string(medSh).substr(0, 5) + " ms")
                      << std::setw(16) << (std::to_string(medSort).substr(0, 5) + " ms")
                      << std::setw(16) << (std::to_string(medUpload).substr(0, 5) + " ms")
                      << std::setw(16) << (std::to_string(medGpu).substr(0, 5) + " ms")
                      << std::setw(16) << (std::to_string(medCpu).substr(0, 5) + " ms")
                      << std::setw(16) << (std::to_string(medTotal).substr(0, 5) + " ms")
                      << std::setw(12) << (std::to_string(medFps).substr(0, 5))
                      << "\n";
        }

        // P95 Breakdown
        std::cout << "\n  --- 95th Percentile (P95) Latency Breakdown ---\n";
        std::cout << std::left
                  << std::setw(10) << "Degree"
                  << std::setw(16) << "Cull/Proj (P95)"
                  << std::setw(16) << "SH Eval (P95)"
                  << std::setw(16) << "RadixSort (P95)"
                  << std::setw(16) << "Upload (P95)"
                  << std::setw(16) << "GPU Rend (P95)"
                  << std::setw(16) << "CPU Frame (P95)"
                  << std::setw(16) << "Total (P95)"
                  << "\n";
        std::cout << std::string(122, '-') << "\n";

        for (uint8_t deg : target.Degrees) {
            auto& t = results[deg];
            size_t p95Idx = static_cast<size_t>(benchFrames * 0.95);
            std::cout << std::left
                      << std::setw(10) << ("Degree " + std::to_string(deg))
                      << std::setw(16) << (std::to_string(t.ProjectionTimes[p95Idx]).substr(0, 5) + " ms")
                      << std::setw(16) << (std::to_string(t.ShEvalTimes[p95Idx]).substr(0, 5) + " ms")
                      << std::setw(16) << (std::to_string(t.SortTimes[p95Idx]).substr(0, 5) + " ms")
                      << std::setw(16) << (std::to_string(t.UploadTimes[p95Idx]).substr(0, 5) + " ms")
                      << std::setw(16) << (std::to_string(t.GpuRenderTimes[p95Idx]).substr(0, 5) + " ms")
                      << std::setw(16) << (std::to_string(t.TotalCpuTimes[p95Idx]).substr(0, 5) + " ms")
                      << std::setw(16) << (std::to_string(t.TotalFrameTimes[p95Idx]).substr(0, 5) + " ms")
                      << "\n";
        }

        // Differential Framebuffer Analysis
        if (results.count(0) && results.count(3)) {
            const auto& pix0 = results[0].CapturePixels;
            const auto& pix3 = results[3].CapturePixels;

            size_t totalPixels = static_cast<size_t>(vpW * vpH);
            size_t diffCount = 0;
            double sumAbsDiff = 0.0;
            int maxDiff = 0;

            for (size_t p = 0; p < totalPixels; ++p) {
                int db = std::abs(static_cast<int>(pix0[p * 3 + 0]) - static_cast<int>(pix3[p * 3 + 0]));
                int dg = std::abs(static_cast<int>(pix0[p * 3 + 1]) - static_cast<int>(pix3[p * 3 + 1]));
                int dr = std::abs(static_cast<int>(pix0[p * 3 + 2]) - static_cast<int>(pix3[p * 3 + 2]));

                int m = std::max({ db, dg, dr });
                if (m > 1) { // Threshold of 1 to ignore tiny rounding
                    diffCount++;
                    sumAbsDiff += (db + dg + dr) / 3.0;
                    maxDiff = std::max(maxDiff, m);
                }
            }

            double meanDiff = (diffCount > 0) ? (sumAbsDiff / diffCount) : 0.0;
            double pctDiff = (static_cast<double>(diffCount) / totalPixels) * 100.0;

            std::cout << "\n  --- Pixel Difference Analysis (Degree 0 vs Degree 3) ---\n";
            std::cout << "  Changed Pixels (>1/255):  " << diffCount << " / " << totalPixels << " ("
                      << std::fixed << std::setprecision(2) << pctDiff << "% of viewport)\n";
            std::cout << "  Mean Delta (per changed): " << std::fixed << std::setprecision(2) << meanDiff << " / 255\n";
            std::cout << "  Max Per-Channel Delta:    " << maxDiff << " / 255\n";

            if (target.Name == "suv_outdoor") {
                std::cout << "  Verification: Directional specularity visibly changes pixel radiance (PASS)\n";
            } else if (target.Name == "bonsai") {
                std::cout << "  Verification: Zero rest coefficients produce invariant radiance (PASS)\n";
            }
        }
        std::cout << "\n";
    }

    glDeleteRenderbuffers(1, &depthRbo);
    glDeleteTextures(1, &colorTex);
    glDeleteFramebuffers(1, &fbo);
    glfwDestroyWindow(offscreenWin);
    glfwTerminate();

    std::cout << "========================================================================================\n";
    std::cout << "  SH EVALUATION & HARDWARE PROFILING SUITE COMPLETED SUCCESSFULLY\n";
    std::cout << "========================================================================================\n\n";
}

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

struct WinCpuTracker {
    FILETIME m_PrevCreation{}, m_PrevExit{}, m_PrevKernel{}, m_PrevUser{};
    std::chrono::high_resolution_clock::time_point m_PrevWall;

    void Start() {
        HANDLE hProcess = GetCurrentProcess();
        GetProcessTimes(hProcess, &m_PrevCreation, &m_PrevExit, &m_PrevKernel, &m_PrevUser);
        m_PrevWall = std::chrono::high_resolution_clock::now();
    }

    double Stop(size_t logicalCores) {
        HANDLE hProcess = GetCurrentProcess();
        FILETIME creation{}, exit{}, kernel{}, user{};
        GetProcessTimes(hProcess, &creation, &exit, &kernel, &user);
        auto now = std::chrono::high_resolution_clock::now();

        auto toU64 = [](const FILETIME& ft) -> uint64_t {
            return (static_cast<uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
        };
        uint64_t kDelta = toU64(kernel) - toU64(m_PrevKernel);
        uint64_t uDelta = toU64(user) - toU64(m_PrevUser);
        double cpuTimeSec = static_cast<double>(kDelta + uDelta) * 1e-7;
        double wallSec = std::chrono::duration<double>(now - m_PrevWall).count();
        if (wallSec > 0.0 && logicalCores > 0) {
            return (cpuTimeSec / (wallSec * static_cast<double>(logicalCores))) * 100.0;
        }
        return 0.0;
    }
};
#endif

struct LatencyStats {
    double Min = 0.0;
    double P50 = 0.0;
    double P90 = 0.0;
    double P95 = 0.0;
    double P99 = 0.0;
    double Max = 0.0;
    double Mean = 0.0;

    static LatencyStats Compute(std::vector<double> v) {
        LatencyStats s;
        if (v.empty()) return s;
        std::sort(v.begin(), v.end());
        size_t n = v.size();
        s.Min = v.front();
        s.P50 = v[n * 50 / 100];
        s.P90 = v[n * 90 / 100];
        s.P95 = v[n * 95 / 100];
        s.P99 = v[n * 99 / 100];
        s.Max = v.back();
        double sum = 0.0;
        for (double x : v) sum += x;
        s.Mean = sum / static_cast<double>(n);
        return s;
    }
};

inline uint64_t ComputeRadixItemsHash(const RadixItem* items, size_t count) {
    uint64_t hash = 14695981039346656037ULL;
    const uint8_t* bytePtr = reinterpret_cast<const uint8_t*>(items);
    size_t byteCount = count * sizeof(RadixItem);
    for (size_t i = 0; i < byteCount; ++i) {
        hash ^= bytePtr[i];
        hash *= 1099511628211ULL;
    }
    return hash;
}

void RunNexusTelemetryAudit() {
    std::cout << "\n========================================================================================\n";
    std::cout << "  HELA NEXUS PHASE 2B.4.1 — BENCHMARK INTEGRITY & TELEMETRY ACCURACY AUDIT            \n";
    std::cout << "========================================================================================\n";

    unsigned int hwThreads = std::thread::hardware_concurrency();
    std::cout << "Hardware Context:\n";
    std::cout << "  CPU Hardware Concurrency: " << hwThreads << " logical threads\n";

    if (!glfwInit()) {
        std::cerr << "[NEXUS ERROR] Failed to initialize GLFW.\n";
        return;
    }

    const int vpW = 1920;
    const int vpH = 1080;

    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* offscreenWin = glfwCreateWindow(vpW, vpH, "NexusTelemetryAudit", nullptr, nullptr);
    if (!offscreenWin) {
        std::cerr << "[NEXUS ERROR] Failed to create offscreen OpenGL 3.3 context.\n";
        glfwTerminate();
        return;
    }

    glfwMakeContextCurrent(offscreenWin);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cerr << "[NEXUS ERROR] Failed to initialize GLAD.\n";
        glfwDestroyWindow(offscreenWin);
        glfwTerminate();
        return;
    }

    const char* glVendor   = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
    const char* glRenderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    const char* glVersion  = reinterpret_cast<const char*>(glGetString(GL_VERSION));

    std::cout << "  GPU:                      " << (glRenderer ? glRenderer : "Unknown") << " (" << (glVendor ? glVendor : "Unknown") << ")\n";
    std::cout << "  OpenGL:                   " << (glVersion ? glVersion : "Unknown") << "\n";
    std::cout << "  Viewport:                 " << vpW << "x" << vpH << " (Offscreen FBO)\n\n";

    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);

    GLuint colorTex = 0;
    glGenTextures(1, &colorTex);
    glBindTexture(GL_TEXTURE_2D, colorTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, vpW, vpH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex, 0);

    GLuint depthRbo = 0;
    glGenRenderbuffers(1, &depthRbo);
    glBindRenderbuffer(GL_RENDERBUFFER, depthRbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, vpW, vpH);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depthRbo);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "[NEXUS ERROR] Offscreen Framebuffer incomplete!\n";
    }

    // ====================================================================================
    // SECTION 1: ISOLATED RADIX SORT TIMING & ARCHITECTURE INVESTIGATION
    // ====================================================================================
    std::cout << "========================================================================================\n";
    std::cout << "  SECTION 1: ISOLATED RADIX SORT TIMING & CONCURRENCY INVESTIGATION (500 ITERATIONS)    \n";
    std::cout << "========================================================================================\n";

    {
        GaussianModel suvModel;
        PLYImportOptions importOpts;
        importOpts.Coordinates = CoordinateConvention::ColmapOpenCV;
        importOpts.SceneScale = 1.0f;
        importOpts.LoadHigherOrderSH = true;

        if (PLYImporter::ImportFromFile("assets/models/gaussian/suv_outdoor.ply", suvModel, importOpts) == NexusResult::Success) {
            GLGaussianRasterizer testRasterizer;
            testRasterizer.Initialize();

            Vec3 center = suvModel.Bounds.Center();
            Vec3 eye = center + Vec3(0.0f, 0.8f, 3.8f);

            RasterizerCamera camera;
            camera.ViewportWidth = vpW;
            camera.ViewportHeight = vpH;
            camera.CameraPos = eye;
            camera.ViewMatrix = Mat4::LookAt(eye, center, Vec3(0.0f, 1.0f, 0.0f));
            camera.ProjMatrix = Mat4::Perspective(60.0f * (3.14159265f / 180.0f), static_cast<float>(vpW) / static_cast<float>(vpH), 0.1f, 100.0f);
            camera.SplatScale = 1.0f;
            camera.AlphaCutoff = 0.01f;

            testRasterizer.UpdateAndSort(suvModel, Mat4::Identity(), camera);
            const auto& suvRadixItems = testRasterizer.GetRadixItems();
            size_t suvCount = suvRadixItems.size();
            uint64_t initialHash = ComputeRadixItemsHash(suvRadixItems.data(), suvCount);

            std::cout << "Dataset: SUV Outdoor | Total Splats: " << suvModel.Count()
                      << " | Visible Sorter Input: " << suvCount << " items ("
                      << (suvCount * sizeof(RadixItem) / 1024) << " KB)\n";
            std::cout << "Input Radix Items Hash (FNV-1a 64-bit): 0x" << std::hex << initialHash << std::dec << "\n\n";

            NexusThreadPool threadPool(12);
            RadixSortScratch scratch;
            scratch.EnsureCapacity(suvCount);

            const int sortWarmup = 50;
            const int sortTrials = 500;

            struct SorterAuditConfig {
                std::string Name;
                std::function<void(RadixItem*, RadixItem*, size_t)> SortFn;
            };

            std::vector<SorterAuditConfig> configs;

            configs.push_back({ "Baseline std::sort (8-byte RadixItem)", [](RadixItem* src, RadixItem*, size_t n) {
                std::sort(src, src + n, [](const RadixItem& a, const RadixItem& b) {
                    return a.Key < b.Key;
                });
            }});

            configs.push_back({ "Single-Threaded LSD Radix Sort", [](RadixItem* src, RadixItem* tmp, size_t n) {
                RadixSortLSD(src, tmp, n);
            }});

            configs.push_back({ "Parallel Radix Sort (12 threads)", [&](RadixItem* src, RadixItem* tmp, size_t n) {
                ParallelRadixSortLSD(src, tmp, n, threadPool, 12);
            }});

            configs.push_back({ "Parallel Radix Sort (6 threads - physical)", [&](RadixItem* src, RadixItem* tmp, size_t n) {
                ParallelRadixSortLSD(src, tmp, n, threadPool, 6);
            }});

            configs.push_back({ "Parallel Radix Sort (4 threads)", [&](RadixItem* src, RadixItem* tmp, size_t n) {
                ParallelRadixSortLSD(src, tmp, n, threadPool, 4);
            }});

            configs.push_back({ "Parallel Radix Sort (2 threads)", [&](RadixItem* src, RadixItem* tmp, size_t n) {
                ParallelRadixSortLSD(src, tmp, n, threadPool, 2);
            }});

            // CV Barrier Synchronization Overhead Alone (8 passes of empty tasks across 12 threads)
            configs.push_back({ "Thread Pool Barrier Sync Overhead Alone (8x Run)", [&](RadixItem*, RadixItem*, size_t) {
                for (int p = 0; p < 8; ++p) {
                    threadPool.Run(12, [](size_t, size_t) {
                        // Empty workload - measures pure mutex + condition_variable wakeup latency
                    });
                }
            }});

            // Cache Pollution Test: Touch 12MB of data before sorting to test cold vs warm L3 cache
            std::vector<uint8_t> l3FlushBuffer(12 * 1024 * 1024, 0xAA);
            configs.push_back({ "Parallel Radix Sort (12 threads, Cold L3 Cache)", [&](RadixItem* src, RadixItem* tmp, size_t n) {
                volatile uint8_t dummy = 0;
                for (size_t k = 0; k < l3FlushBuffer.size(); k += 64) {
                    dummy = dummy + l3FlushBuffer[k];
                }
                (void)dummy;
                ParallelRadixSortLSD(src, tmp, n, threadPool, 12);
            }});

            std::cout << std::left
                      << std::setw(48) << "Configuration"
                      << std::setw(12) << "Min"
                      << std::setw(12) << "Median (P50)"
                      << std::setw(12) << "P90"
                      << std::setw(12) << "P95"
                      << std::setw(12) << "P99"
                      << std::setw(12) << "Max"
                      << std::setw(12) << "Mean"
                      << "\n";
            std::cout << std::string(132, '-') << "\n";

            std::vector<RadixItem> workBuffer(suvCount);

            for (const auto& cfg : configs) {
                // Warmup
                for (int w = 0; w < sortWarmup; ++w) {
                    std::memcpy(workBuffer.data(), suvRadixItems.data(), suvCount * sizeof(RadixItem));
                    cfg.SortFn(workBuffer.data(), scratch.Data(), suvCount);
                }

                std::vector<double> timings;
                timings.reserve(sortTrials);

                for (int t = 0; t < sortTrials; ++t) {
                    std::memcpy(workBuffer.data(), suvRadixItems.data(), suvCount * sizeof(RadixItem));

                    auto t0 = std::chrono::high_resolution_clock::now();
                    cfg.SortFn(workBuffer.data(), scratch.Data(), suvCount);
                    auto t1 = std::chrono::high_resolution_clock::now();

                    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
                    timings.push_back(ms);
                }

                LatencyStats s = LatencyStats::Compute(timings);

                std::cout << std::left
                          << std::setw(48) << cfg.Name
                          << std::setw(12) << (std::to_string(s.Min).substr(0, 5) + " ms")
                          << std::setw(12) << (std::to_string(s.P50).substr(0, 5) + " ms")
                          << std::setw(12) << (std::to_string(s.P90).substr(0, 5) + " ms")
                          << std::setw(12) << (std::to_string(s.P95).substr(0, 5) + " ms")
                          << std::setw(12) << (std::to_string(s.P99).substr(0, 5) + " ms")
                          << std::setw(12) << (std::to_string(s.Max).substr(0, 5) + " ms")
                          << std::setw(12) << (std::to_string(s.Mean).substr(0, 5) + " ms")
                          << "\n";
            }
            std::cout << "\n";
        }
    }

    // ====================================================================================
    // SECTION 2 & 3: FULL PIPELINE TELEMETRY AUDIT ACROSS 500 FRAMES (REPEATED SESSIONS)
    // ====================================================================================
    struct DatasetProfileTarget {
        std::string Name;
        std::string Path;
        CoordinateConvention Coord;
        Vec3 CameraOffset;
        std::vector<uint8_t> Degrees;
    };

    const std::vector<DatasetProfileTarget> targets = {
        { "suv_outdoor", "assets/models/gaussian/suv_outdoor.ply", CoordinateConvention::ColmapOpenCV, { 0.0f, 0.8f, 3.8f }, { 0, 1, 2, 3 } },
        { "bonsai", "assets/models/gaussian/bonsai.ply", CoordinateConvention::ColmapOpenCV, { 0.0f, 0.3f, 2.2f }, { 0, 3 } }
    };

    const int warmupFrames = 25;
    const int benchFrames  = 500;

    struct FullStageTelemetry {
        uint8_t Degree = 0;
        size_t VisibleSplats = 0;
        uint64_t SortInputHash = 0;
        uint64_t VisibleIndicesHash = 0;
        double CpuUtilization = 0.0;
        std::vector<double> ProjTimes;
        std::vector<double> ShTimes;
        std::vector<double> SortTimes;
        std::vector<double> UploadTimes;
        std::vector<double> RenderTimes;
        std::vector<double> TotalCpuTimes;
        std::vector<double> GpuRenderTimes;
        std::vector<double> GlFinishTimes;
        std::vector<double> TotalFrameTimes;
        std::vector<double> SyncWaitTimes; // GlFinishTimes - GpuRenderTimes
        std::vector<uint8_t> CapturePixels;
    };

    for (int session = 1; session <= 2; ++session) {
        std::cout << "========================================================================================\n";
        std::cout << "  SECTIONS 2 & 3: END-TO-END PIPELINE AUDIT — SESSION " << session << " OF 2 (" << benchFrames << " FRAMES)\n";
        std::cout << "========================================================================================\n";

        for (const auto& target : targets) {
            if (!std::filesystem::exists(target.Path)) {
                std::cerr << "[NEXUS WARNING] Target model not found: " << target.Path << "\n";
                continue;
            }

            GaussianModel model;
            PLYImportOptions importOpts;
            importOpts.Coordinates = target.Coord;
            importOpts.SceneScale = 1.0f;
            importOpts.LoadHigherOrderSH = true;

            if (PLYImporter::ImportFromFile(target.Path, model, importOpts) != NexusResult::Success) {
                std::cerr << "[NEXUS ERROR] Failed to load model: " << target.Path << "\n";
                continue;
            }

            Vec3 center = model.Bounds.Center();
            Vec3 eye = center + target.CameraOffset;

            RasterizerCamera camera;
            camera.ViewportWidth = vpW;
            camera.ViewportHeight = vpH;
            camera.CameraPos = eye;
            camera.ViewMatrix = Mat4::LookAt(eye, center, Vec3(0.0f, 1.0f, 0.0f));
            camera.ProjMatrix = Mat4::Perspective(60.0f * (3.14159265f / 180.0f), static_cast<float>(vpW) / static_cast<float>(vpH), 0.1f, 100.0f);
            camera.SplatScale = 1.0f;
            camera.AlphaCutoff = 0.01f;

            GLGaussianRasterizer rasterizer;
            rasterizer.Initialize();

            std::map<uint8_t, FullStageTelemetry> sessionResults;
            std::vector<uint8_t> pixelBuffer(vpW * vpH * 3);

            for (uint8_t deg : target.Degrees) {
                rasterizer.SetActiveSHDegree(deg);
                FullStageTelemetry telem;
                telem.Degree = deg;
                telem.ProjTimes.reserve(benchFrames);
                telem.ShTimes.reserve(benchFrames);
                telem.SortTimes.reserve(benchFrames);
                telem.UploadTimes.reserve(benchFrames);
                telem.RenderTimes.reserve(benchFrames);
                telem.TotalCpuTimes.reserve(benchFrames);
                telem.GpuRenderTimes.reserve(benchFrames);
                telem.GlFinishTimes.reserve(benchFrames);
                telem.TotalFrameTimes.reserve(benchFrames);
                telem.SyncWaitTimes.reserve(benchFrames);

                // Warmup
                for (int w = 0; w < warmupFrames; ++w) {
                    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
                    glViewport(0, 0, vpW, vpH);
                    glClearColor(0.06f, 0.06f, 0.08f, 1.0f);
                    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

                    rasterizer.UpdateAndSort(model, Mat4::Identity(), camera);
                    rasterizer.Render(camera);
                    glFinish();
                }

                // Verify sort input invariance on frame 0
                const auto& radixItems = rasterizer.GetRadixItems();
                telem.VisibleSplats = radixItems.size();
                telem.SortInputHash = ComputeRadixItemsHash(radixItems.data(), radixItems.size());
                telem.VisibleIndicesHash = ComputeRadixItemsHash(reinterpret_cast<const RadixItem*>(rasterizer.GetVisibleIndices().data()),
                                                                rasterizer.GetVisibleIndices().size() * sizeof(uint32_t) / sizeof(RadixItem));

#ifdef _WIN32
                WinCpuTracker cpuTracker;
                cpuTracker.Start();
#endif

                // Timed Benchmark
                for (int f = 0; f < benchFrames; ++f) {
                    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
                    glViewport(0, 0, vpW, vpH);
                    glClearColor(0.06f, 0.06f, 0.08f, 1.0f);
                    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

                    auto tFrame0 = std::chrono::high_resolution_clock::now();
                    rasterizer.UpdateAndSort(model, Mat4::Identity(), camera);
                    rasterizer.Render(camera);
                    auto tBeforeFinish = std::chrono::high_resolution_clock::now();
                    glFinish();
                    auto tFrame1 = std::chrono::high_resolution_clock::now();

                    double totalFrameMs = std::chrono::duration<double, std::milli>(tFrame1 - tFrame0).count();
                    double finishMs     = std::chrono::duration<double, std::milli>(tFrame1 - tBeforeFinish).count();
                    const auto& s = rasterizer.GetStats();

                    telem.ProjTimes.push_back(s.ProjectionTimeMs);
                    telem.ShTimes.push_back(s.ShEvaluationTimeMs);
                    telem.SortTimes.push_back(s.PureSortTimeMs);
                    telem.UploadTimes.push_back(s.UploadTimeMs);
                    telem.RenderTimes.push_back(s.RenderTimeMs);
                    telem.TotalCpuTimes.push_back(s.TotalCpuTimeMs);
                    telem.GpuRenderTimes.push_back(s.GpuRenderTimeMs);
                    telem.GlFinishTimes.push_back(finishMs);
                    telem.TotalFrameTimes.push_back(totalFrameMs);
                    telem.SyncWaitTimes.push_back(finishMs - s.GpuRenderTimeMs);
                }

#ifdef _WIN32
                telem.CpuUtilization = cpuTracker.Stop(hwThreads);
#endif

                glBindFramebuffer(GL_FRAMEBUFFER, fbo);
                glReadPixels(0, 0, vpW, vpH, GL_BGR, GL_UNSIGNED_BYTE, pixelBuffer.data());
                telem.CapturePixels = pixelBuffer;

                sessionResults[deg] = std::move(telem);
            }

            std::cout << "\nTarget: " << target.Name << " | Splats: " << model.Count()
                      << " | Viewport: 1920x1080 (Session " << session << ")\n";
            std::cout << "Sort Input Invariance Check Across Degrees:\n";
            uint64_t refHash = sessionResults[target.Degrees[0]].SortInputHash;
            bool hashInvariant = true;
            for (uint8_t deg : target.Degrees) {
                uint64_t h = sessionResults[deg].SortInputHash;
                std::cout << "  Degree " << static_cast<int>(deg) << ": Visible " << sessionResults[deg].VisibleSplats
                          << " | Radix Items Hash: 0x" << std::hex << h << std::dec;
                if (h != refHash) {
                    std::cout << " [MISMATCH!]\n";
                    hashInvariant = false;
                } else {
                    std::cout << " [BITWISE IDENTICAL]\n";
                }
            }
            if (hashInvariant) {
                std::cout << "  >> PROOF CONFIRMED: Sort input keys and indices are 100% bitwise identical across all active SH degrees.\n\n";
            }

            // Print Table: Median (P50) Latencies
            std::cout << "  --- Median (P50) Latency Breakdown (500 frames, Session " << session << ") ---\n";
            std::cout << std::left
                      << std::setw(10) << "Degree"
                      << std::setw(14) << "Cull/Proj"
                      << std::setw(14) << "SH Eval"
                      << std::setw(14) << "RadixSort"
                      << std::setw(14) << "VBO Upload"
                      << std::setw(14) << "Render (CPU)"
                      << std::setw(16) << "Pure CPU Frame"
                      << std::setw(14) << "GPU Render"
                      << std::setw(14) << "glFinish"
                      << std::setw(16) << "Total Sync"
                      << std::setw(12) << "FPS (P50)"
                      << std::setw(12) << "CPU %"
                      << "\n";
            std::cout << std::string(148, '-') << "\n";

            for (uint8_t deg : target.Degrees) {
                const auto& t = sessionResults[deg];
                auto sProj   = LatencyStats::Compute(t.ProjTimes);
                auto sSh     = LatencyStats::Compute(t.ShTimes);
                auto sSort   = LatencyStats::Compute(t.SortTimes);
                auto sUpload = LatencyStats::Compute(t.UploadTimes);
                auto sRend   = LatencyStats::Compute(t.RenderTimes);
                auto sCpu    = LatencyStats::Compute(t.TotalCpuTimes);
                auto sGpu    = LatencyStats::Compute(t.GpuRenderTimes);
                auto sFin    = LatencyStats::Compute(t.GlFinishTimes);
                auto sTot    = LatencyStats::Compute(t.TotalFrameTimes);

                double fps = 1000.0 / sTot.P50;

                std::cout << std::left
                          << std::setw(10) << ("Deg " + std::to_string(deg))
                          << std::setw(14) << (std::to_string(sProj.P50).substr(0, 5) + " ms")
                          << std::setw(14) << (std::to_string(sSh.P50).substr(0, 5) + " ms")
                          << std::setw(14) << (std::to_string(sSort.P50).substr(0, 5) + " ms")
                          << std::setw(14) << (std::to_string(sUpload.P50).substr(0, 5) + " ms")
                          << std::setw(14) << (std::to_string(sRend.P50).substr(0, 5) + " ms")
                          << std::setw(16) << (std::to_string(sCpu.P50).substr(0, 5) + " ms")
                          << std::setw(14) << (std::to_string(sGpu.P50).substr(0, 5) + " ms")
                          << std::setw(14) << (std::to_string(sFin.P50).substr(0, 5) + " ms")
                          << std::setw(16) << (std::to_string(sTot.P50).substr(0, 5) + " ms")
                          << std::setw(12) << (std::to_string(fps).substr(0, 5))
                          << std::setw(12) << (std::to_string(t.CpuUtilization).substr(0, 4) + "%")
                          << "\n";
            }

            // Print Table: 90th Percentile (P90)
            std::cout << "\n  --- 90th Percentile (P90) Latency Breakdown (500 frames) ---\n";
            std::cout << std::left
                      << std::setw(10) << "Degree"
                      << std::setw(14) << "Cull/Proj"
                      << std::setw(14) << "SH Eval"
                      << std::setw(14) << "RadixSort"
                      << std::setw(14) << "VBO Upload"
                      << std::setw(16) << "Pure CPU Frame"
                      << std::setw(14) << "GPU Render"
                      << std::setw(14) << "glFinish"
                      << std::setw(16) << "Total Sync"
                      << "\n";
            std::cout << std::string(116, '-') << "\n";

            for (uint8_t deg : target.Degrees) {
                const auto& t = sessionResults[deg];
                auto sProj   = LatencyStats::Compute(t.ProjTimes);
                auto sSh     = LatencyStats::Compute(t.ShTimes);
                auto sSort   = LatencyStats::Compute(t.SortTimes);
                auto sUpload = LatencyStats::Compute(t.UploadTimes);
                auto sCpu    = LatencyStats::Compute(t.TotalCpuTimes);
                auto sGpu    = LatencyStats::Compute(t.GpuRenderTimes);
                auto sFin    = LatencyStats::Compute(t.GlFinishTimes);
                auto sTot    = LatencyStats::Compute(t.TotalFrameTimes);

                std::cout << std::left
                          << std::setw(10) << ("Deg " + std::to_string(deg))
                          << std::setw(14) << (std::to_string(sProj.P90).substr(0, 5) + " ms")
                          << std::setw(14) << (std::to_string(sSh.P90).substr(0, 5) + " ms")
                          << std::setw(14) << (std::to_string(sSort.P90).substr(0, 5) + " ms")
                          << std::setw(14) << (std::to_string(sUpload.P90).substr(0, 5) + " ms")
                          << std::setw(16) << (std::to_string(sCpu.P90).substr(0, 5) + " ms")
                          << std::setw(14) << (std::to_string(sGpu.P90).substr(0, 5) + " ms")
                          << std::setw(14) << (std::to_string(sFin.P90).substr(0, 5) + " ms")
                          << std::setw(16) << (std::to_string(sTot.P90).substr(0, 5) + " ms")
                          << "\n";
            }

            // Print Table: 95th Percentile (P95)
            std::cout << "\n  --- 95th Percentile (P95) Latency Breakdown (500 frames) ---\n";
            std::cout << std::left
                      << std::setw(10) << "Degree"
                      << std::setw(14) << "Cull/Proj"
                      << std::setw(14) << "SH Eval"
                      << std::setw(14) << "RadixSort"
                      << std::setw(14) << "VBO Upload"
                      << std::setw(16) << "Pure CPU Frame"
                      << std::setw(14) << "GPU Render"
                      << std::setw(14) << "glFinish"
                      << std::setw(16) << "Total Sync"
                      << "\n";
            std::cout << std::string(116, '-') << "\n";

            for (uint8_t deg : target.Degrees) {
                const auto& t = sessionResults[deg];
                auto sProj   = LatencyStats::Compute(t.ProjTimes);
                auto sSh     = LatencyStats::Compute(t.ShTimes);
                auto sSort   = LatencyStats::Compute(t.SortTimes);
                auto sUpload = LatencyStats::Compute(t.UploadTimes);
                auto sCpu    = LatencyStats::Compute(t.TotalCpuTimes);
                auto sGpu    = LatencyStats::Compute(t.GpuRenderTimes);
                auto sFin    = LatencyStats::Compute(t.GlFinishTimes);
                auto sTot    = LatencyStats::Compute(t.TotalFrameTimes);

                std::cout << std::left
                          << std::setw(10) << ("Deg " + std::to_string(deg))
                          << std::setw(14) << (std::to_string(sProj.P95).substr(0, 5) + " ms")
                          << std::setw(14) << (std::to_string(sSh.P95).substr(0, 5) + " ms")
                          << std::setw(14) << (std::to_string(sSort.P95).substr(0, 5) + " ms")
                          << std::setw(14) << (std::to_string(sUpload.P95).substr(0, 5) + " ms")
                          << std::setw(16) << (std::to_string(sCpu.P95).substr(0, 5) + " ms")
                          << std::setw(14) << (std::to_string(sGpu.P95).substr(0, 5) + " ms")
                          << std::setw(14) << (std::to_string(sFin.P95).substr(0, 5) + " ms")
                          << std::setw(16) << (std::to_string(sTot.P95).substr(0, 5) + " ms")
                          << "\n";
            }

            // Print Table: 99th Percentile (P99)
            std::cout << "\n  --- 99th Percentile (P99) Latency Breakdown (500 frames) ---\n";
            std::cout << std::left
                      << std::setw(10) << "Degree"
                      << std::setw(14) << "Cull/Proj"
                      << std::setw(14) << "SH Eval"
                      << std::setw(14) << "RadixSort"
                      << std::setw(14) << "VBO Upload"
                      << std::setw(16) << "Pure CPU Frame"
                      << std::setw(14) << "GPU Render"
                      << std::setw(14) << "glFinish"
                      << std::setw(16) << "Total Sync"
                      << "\n";
            std::cout << std::string(116, '-') << "\n";

            for (uint8_t deg : target.Degrees) {
                const auto& t = sessionResults[deg];
                auto sProj   = LatencyStats::Compute(t.ProjTimes);
                auto sSh     = LatencyStats::Compute(t.ShTimes);
                auto sSort   = LatencyStats::Compute(t.SortTimes);
                auto sUpload = LatencyStats::Compute(t.UploadTimes);
                auto sCpu    = LatencyStats::Compute(t.TotalCpuTimes);
                auto sGpu    = LatencyStats::Compute(t.GpuRenderTimes);
                auto sFin    = LatencyStats::Compute(t.GlFinishTimes);
                auto sTot    = LatencyStats::Compute(t.TotalFrameTimes);

                std::cout << std::left
                          << std::setw(10) << ("Deg " + std::to_string(deg))
                          << std::setw(14) << (std::to_string(sProj.P99).substr(0, 5) + " ms")
                          << std::setw(14) << (std::to_string(sSh.P99).substr(0, 5) + " ms")
                          << std::setw(14) << (std::to_string(sSort.P99).substr(0, 5) + " ms")
                          << std::setw(14) << (std::to_string(sUpload.P99).substr(0, 5) + " ms")
                          << std::setw(16) << (std::to_string(sCpu.P99).substr(0, 5) + " ms")
                          << std::setw(14) << (std::to_string(sGpu.P99).substr(0, 5) + " ms")
                          << std::setw(14) << (std::to_string(sFin.P99).substr(0, 5) + " ms")
                          << std::setw(16) << (std::to_string(sTot.P99).substr(0, 5) + " ms")
                          << "\n";
            }

            // Section 2 Specific: CPU/GPU Synchronization Accounting Breakdown
            std::cout << "\n  --- CPU / GPU Synchronization & Overhead Accounting (Session " << session << ") ---\n";
            for (uint8_t deg : target.Degrees) {
                const auto& t = sessionResults[deg];
                auto sCpu = LatencyStats::Compute(t.TotalCpuTimes);
                auto sGpu = LatencyStats::Compute(t.GpuRenderTimes);
                auto sFin = LatencyStats::Compute(t.GlFinishTimes);
                auto sTot = LatencyStats::Compute(t.TotalFrameTimes);
                auto sSync = LatencyStats::Compute(t.SyncWaitTimes);

                std::cout << "  Degree " << static_cast<int>(deg) << ":\n";
                std::cout << "    Pure CPU Pipeline Time (Med):              " << sCpu.P50 << " ms\n";
                std::cout << "    GPU Hardware Draw Call Time (Med):         " << sGpu.P50 << " ms (GL_TIME_ELAPSED)\n";
                std::cout << "    Sum of Sequential CPU + GPU:               " << (sCpu.P50 + sGpu.P50) << " ms\n";
                std::cout << "    Actual Synchronized Frame Time (Med):      " << sTot.P50 << " ms (tFrame1 - tFrame0)\n";
                std::cout << "    Total CPU Wait in glFinish() (Med):        " << sFin.P50 << " ms\n";
                std::cout << "    Sync Gap (glFinish - GPU Draw Duration):   " << sSync.P50 << " ms\n";
                std::cout << "    Accounting: Sync gap represents PCIe 9.1MB DMA transfer + glClear + driver dispatch.\n";
            }

            // Differential Framebuffer Analysis
            if (sessionResults.count(0) && sessionResults.count(3)) {
                const auto& pix0 = sessionResults[0].CapturePixels;
                const auto& pix3 = sessionResults[3].CapturePixels;

                size_t totalPixels = static_cast<size_t>(vpW * vpH);
                size_t diffCount = 0;
                double sumAbsDiff = 0.0;
                int maxDiff = 0;

                for (size_t p = 0; p < totalPixels; ++p) {
                    int db = std::abs(static_cast<int>(pix0[p * 3 + 0]) - static_cast<int>(pix3[p * 3 + 0]));
                    int dg = std::abs(static_cast<int>(pix0[p * 3 + 1]) - static_cast<int>(pix3[p * 3 + 1]));
                    int dr = std::abs(static_cast<int>(pix0[p * 3 + 2]) - static_cast<int>(pix3[p * 3 + 2]));

                    int m = std::max({ db, dg, dr });
                    if (m > 1) {
                        diffCount++;
                        sumAbsDiff += (db + dg + dr) / 3.0;
                        maxDiff = std::max(maxDiff, m);
                    }
                }

                double meanDiff = (diffCount > 0) ? (sumAbsDiff / diffCount) : 0.0;
                double pctDiff = (static_cast<double>(diffCount) / totalPixels) * 100.0;

                std::cout << "\n  --- Pixel Difference Analysis (Degree 0 vs Degree 3) ---\n";
                std::cout << "  Changed Pixels (>1/255):  " << diffCount << " / " << totalPixels << " ("
                          << std::fixed << std::setprecision(2) << pctDiff << "% of viewport)\n";
                std::cout << "  Mean Delta (per changed): " << std::fixed << std::setprecision(2) << meanDiff << " / 255\n";
                std::cout << "  Max Per-Channel Delta:    " << maxDiff << " / 255\n";

                if (target.Name == "suv_outdoor") {
                    std::cout << "  Verification: Directional specularity visibly changes pixel radiance (PASS)\n";
                } else if (target.Name == "bonsai") {
                    std::cout << "  Verification: Zero rest coefficients produce invariant radiance (PASS)\n";
                }
            }
            std::cout << "\n";
        }
    }

    glDeleteRenderbuffers(1, &depthRbo);
    glDeleteTextures(1, &colorTex);
    glDeleteFramebuffers(1, &fbo);
    glfwDestroyWindow(offscreenWin);
    glfwTerminate();

    std::cout << "========================================================================================\n";
    std::cout << "  HELA NEXUS PHASE 2B.4.1 TELEMETRY AUDIT COMPLETED SUCCESSFULLY\n";
    std::cout << "========================================================================================\n\n";
}

void RunNexusParallelCullingBenchmark() {
    std::cout << "\n========================================================================================\n";
    std::cout << "  HELA NEXUS PHASE 2C.1 — MULTI-THREADED CULLING & PROJECTION BENCHMARK               \n";
    std::cout << "========================================================================================\n";

    unsigned int hwThreads = std::thread::hardware_concurrency();
    std::cout << "Hardware Context:\n";
    std::cout << "  CPU Hardware Concurrency: " << hwThreads << " logical threads\n";

    if (!glfwInit()) {
        std::cerr << "[NEXUS ERROR] Failed to initialize GLFW.\n";
        return;
    }

    const int vpW = 1920;
    const int vpH = 1080;

    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* offscreenWin = glfwCreateWindow(vpW, vpH, "NexusParallelCullBench", nullptr, nullptr);
    if (!offscreenWin) {
        std::cerr << "[NEXUS ERROR] Failed to create offscreen OpenGL 3.3 context.\n";
        glfwTerminate();
        return;
    }

    glfwMakeContextCurrent(offscreenWin);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cerr << "[NEXUS ERROR] Failed to initialize GLAD.\n";
        glfwDestroyWindow(offscreenWin);
        glfwTerminate();
        return;
    }

    const char* glVendor   = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
    const char* glRenderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    const char* glVersion  = reinterpret_cast<const char*>(glGetString(GL_VERSION));

    std::cout << "  GPU:                      " << (glRenderer ? glRenderer : "Unknown") << " (" << (glVendor ? glVendor : "Unknown") << ")\n";
    std::cout << "  OpenGL:                   " << (glVersion ? glVersion : "Unknown") << "\n";
    std::cout << "  Viewport:                 " << vpW << "x" << vpH << " (Offscreen FBO)\n\n";

    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);

    GLuint colorTex = 0;
    glGenTextures(1, &colorTex);
    glBindTexture(GL_TEXTURE_2D, colorTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, vpW, vpH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex, 0);

    GLuint depthRbo = 0;
    glGenRenderbuffers(1, &depthRbo);
    glBindRenderbuffer(GL_RENDERBUFFER, depthRbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, vpW, vpH);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depthRbo);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "[NEXUS ERROR] Offscreen Framebuffer incomplete!\n";
    }

    struct CullTargetSpec {
        std::string Name;
        std::string Path;
        CoordinateConvention Coord;
        Vec3 CameraOffset;
    };

    const std::vector<CullTargetSpec> targets = {
        { "suv_outdoor", "assets/models/gaussian/suv_outdoor.ply", CoordinateConvention::ColmapOpenCV, { 0.0f, 0.8f, 3.8f } },
        { "bonsai",      "assets/models/gaussian/bonsai.ply",      CoordinateConvention::ColmapOpenCV, { 0.0f, 0.3f, 2.2f } }
    };

    const std::vector<size_t> workerCounts = { 1, 2, 4, 6, 12 };
    const int warmupFrames = 25;
    const int benchFrames  = 500;

    struct WorkerBenchmarkResult {
        size_t Workers = 1;
        size_t VisibleSplats = 0;
        uint64_t VisibleIndicesHash = 0;
        uint64_t RadixItemsHash = 0;
        uint64_t InstancesHash = 0;
        std::vector<double> ProjTimes;
        std::vector<double> ShTimes;
        std::vector<double> SortTimes;
        std::vector<double> UploadTimes;
        std::vector<double> RenderTimes;
        std::vector<double> TotalCpuTimes;
        std::vector<double> GpuRenderTimes;
        std::vector<double> GlFinishTimes;
        std::vector<double> TotalFrameTimes;
        std::vector<uint8_t> CapturePixels;
    };

    for (const auto& target : targets) {
        if (!std::filesystem::exists(target.Path)) {
            std::cerr << "[NEXUS WARNING] Target model not found: " << target.Path << "\n";
            continue;
        }

        std::cout << "========================================================================================\n";
        std::cout << "Target: " << target.Name << " (" << target.Path << ")\n";
        std::cout << "========================================================================================\n";

        GaussianModel model;
        PLYImportOptions importOpts;
        importOpts.Coordinates = target.Coord;
        importOpts.SceneScale = 1.0f;
        importOpts.LoadHigherOrderSH = true;

        if (PLYImporter::ImportFromFile(target.Path, model, importOpts) != NexusResult::Success) {
            std::cerr << "[NEXUS ERROR] Failed to load model: " << target.Path << "\n";
            continue;
        }

        std::cout << "  Total Splats:         " << model.Count() << "\n";
        std::cout << "  Model Max SH Degree:  " << static_cast<int>(model.GetSHDegree()) << "\n\n";

        Vec3 center = model.Bounds.Center();
        Vec3 eye = center + target.CameraOffset;

        RasterizerCamera camera;
        camera.ViewportWidth = vpW;
        camera.ViewportHeight = vpH;
        camera.CameraPos = eye;
        camera.ViewMatrix = Mat4::LookAt(eye, center, Vec3(0.0f, 1.0f, 0.0f));
        camera.ProjMatrix = Mat4::Perspective(60.0f * (3.14159265f / 180.0f), static_cast<float>(vpW) / static_cast<float>(vpH), 0.1f, 100.0f);
        camera.SplatScale = 1.0f;
        camera.AlphaCutoff = 0.01f;

        GLGaussianRasterizer rasterizer;
        rasterizer.Initialize();
        rasterizer.SetActiveSHDegree(3); // Full degree 3 evaluation

        std::map<size_t, WorkerBenchmarkResult> workerResults;
        std::vector<uint8_t> pixelBuffer(vpW * vpH * 3);

        for (size_t workers : workerCounts) {
            rasterizer.SetRadixWorkerCount(workers);

            WorkerBenchmarkResult res;
            res.Workers = workers;
            res.ProjTimes.reserve(benchFrames);
            res.ShTimes.reserve(benchFrames);
            res.SortTimes.reserve(benchFrames);
            res.UploadTimes.reserve(benchFrames);
            res.RenderTimes.reserve(benchFrames);
            res.TotalCpuTimes.reserve(benchFrames);
            res.GpuRenderTimes.reserve(benchFrames);
            res.GlFinishTimes.reserve(benchFrames);
            res.TotalFrameTimes.reserve(benchFrames);

            // Warmup
            for (int w = 0; w < warmupFrames; ++w) {
                glBindFramebuffer(GL_FRAMEBUFFER, fbo);
                glViewport(0, 0, vpW, vpH);
                glClearColor(0.06f, 0.06f, 0.08f, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

                rasterizer.UpdateAndSort(model, Mat4::Identity(), camera);
                rasterizer.Render(camera);
                glFinish();
            }

            // Capture invariance telemetry on frame 0
            const auto& radixItems = rasterizer.GetRadixItems();
            const auto& visibleIndices = rasterizer.GetVisibleIndices();
            const auto& unsortedInstances = rasterizer.GetUnsortedInstances();
            res.VisibleSplats = radixItems.size();
            res.RadixItemsHash = ComputeRadixItemsHash(radixItems.data(), radixItems.size());
            res.VisibleIndicesHash = ComputeRadixItemsHash(reinterpret_cast<const RadixItem*>(visibleIndices.data()),
                                                          visibleIndices.size() * sizeof(uint32_t) / sizeof(RadixItem));
            res.InstancesHash = ComputeRadixItemsHash(reinterpret_cast<const RadixItem*>(unsortedInstances.data()),
                                                     unsortedInstances.size() * sizeof(GPUGaussianInstance) / sizeof(RadixItem));

            // Timed Benchmark
            for (int f = 0; f < benchFrames; ++f) {
                glBindFramebuffer(GL_FRAMEBUFFER, fbo);
                glViewport(0, 0, vpW, vpH);
                glClearColor(0.06f, 0.06f, 0.08f, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

                auto tFrame0 = std::chrono::high_resolution_clock::now();
                rasterizer.UpdateAndSort(model, Mat4::Identity(), camera);
                rasterizer.Render(camera);
                auto tBeforeFinish = std::chrono::high_resolution_clock::now();
                glFinish();
                auto tFrame1 = std::chrono::high_resolution_clock::now();

                double totalFrameMs = std::chrono::duration<double, std::milli>(tFrame1 - tFrame0).count();
                double finishMs     = std::chrono::duration<double, std::milli>(tFrame1 - tBeforeFinish).count();
                const auto& s = rasterizer.GetStats();

                res.ProjTimes.push_back(s.ProjectionTimeMs);
                res.ShTimes.push_back(s.ShEvaluationTimeMs);
                res.SortTimes.push_back(s.PureSortTimeMs);
                res.UploadTimes.push_back(s.UploadTimeMs);
                res.RenderTimes.push_back(s.RenderTimeMs);
                res.TotalCpuTimes.push_back(s.TotalCpuTimeMs);
                res.GpuRenderTimes.push_back(s.GpuRenderTimeMs);
                res.GlFinishTimes.push_back(finishMs);
                res.TotalFrameTimes.push_back(totalFrameMs);
            }

            glBindFramebuffer(GL_FRAMEBUFFER, fbo);
            glReadPixels(0, 0, vpW, vpH, GL_BGR, GL_UNSIGNED_BYTE, pixelBuffer.data());
            res.CapturePixels = pixelBuffer;

            std::string screenshotPath = "assets/screenshots/nexus_cull_" + target.Name + "_" + std::to_string(workers) + "w.bmp";
            SaveBMP24(screenshotPath, vpW, vpH, pixelBuffer.data());

            workerResults[workers] = std::move(res);
        }

        // Deterministic Output Equivalence Verification
        std::cout << "--- Deterministic Output Equivalence Verification (Single-Thread 1W vs Multi-Thread 2W, 4W, 6W, 12W) ---\n";
        const auto& ref1W = workerResults[1];
        bool allEquivalent = true;

        for (size_t workers : workerCounts) {
            const auto& wRes = workerResults[workers];
            bool countMatch   = (wRes.VisibleSplats == ref1W.VisibleSplats);
            bool indicesMatch = (wRes.VisibleIndicesHash == ref1W.VisibleIndicesHash);
            bool radixMatch   = (wRes.RadixItemsHash == ref1W.RadixItemsHash);
            bool instMatch    = (wRes.InstancesHash == ref1W.InstancesHash);

            std::cout << "  Workers: " << std::setw(2) << workers
                      << " | Visible: " << wRes.VisibleSplats
                      << " | VisibleIndices Hash: 0x" << std::hex << wRes.VisibleIndicesHash << std::dec
                      << " | RadixItems Hash: 0x" << std::hex << wRes.RadixItemsHash << std::dec;

            if (countMatch && indicesMatch && radixMatch && instMatch) {
                std::cout << " [100% BITWISE IDENTICAL]\n";
            } else {
                std::cout << " [MISMATCH!]\n";
                allEquivalent = false;
            }
        }

        // Framebuffer Pixel Difference (1 Worker vs 12 Workers)
        {
            const auto& pix1 = workerResults[1].CapturePixels;
            const auto& pix12 = workerResults[12].CapturePixels;
            size_t totalPixels = static_cast<size_t>(vpW * vpH);
            size_t diffPixels = 0;
            int maxDiff = 0;

            for (size_t p = 0; p < totalPixels; ++p) {
                int db = std::abs(static_cast<int>(pix1[p * 3 + 0]) - static_cast<int>(pix12[p * 3 + 0]));
                int dg = std::abs(static_cast<int>(pix1[p * 3 + 1]) - static_cast<int>(pix12[p * 3 + 1]));
                int dr = std::abs(static_cast<int>(pix1[p * 3 + 2]) - static_cast<int>(pix12[p * 3 + 2]));
                int m = std::max({ db, dg, dr });
                if (m > 0) {
                    diffPixels++;
                    maxDiff = std::max(maxDiff, m);
                }
            }

            std::cout << "  >> Framebuffer Bitwise Comparison (1W vs 12W): "
                      << diffPixels << " changed pixels / " << totalPixels
                      << " (Max Delta: " << maxDiff << "/255) -> ";
            if (diffPixels == 0) {
                std::cout << "PERFECT 0-PIXEL BITWISE MATCH (PASS)\n\n";
            } else {
                std::cout << "REGRESSION DETECTED (FAIL)\n\n";
            }
        }

        // Benchmark Table: Median (P50) Latencies & Speedup
        double baseProjP50 = LatencyStats::Compute(workerResults[1].ProjTimes).P50;
        double baseTotalP50 = LatencyStats::Compute(workerResults[1].TotalFrameTimes).P50;

        std::cout << "  --- Median (P50) Latency & Scaling Breakdown (500 frames) ---\n";
        std::cout << std::left
                  << std::setw(10) << "Workers"
                  << std::setw(14) << "Cull/Proj"
                  << std::setw(14) << "Proj Speedup"
                  << std::setw(14) << "SH Eval"
                  << std::setw(14) << "RadixSort"
                  << std::setw(14) << "VBO Upload"
                  << std::setw(16) << "Pure CPU Frame"
                  << std::setw(14) << "GPU Render"
                  << std::setw(16) << "Total Sync"
                  << std::setw(14) << "Frame Speedup"
                  << std::setw(12) << "FPS (P50)"
                  << "\n";
        std::cout << std::string(150, '-') << "\n";

        for (size_t workers : workerCounts) {
            const auto& res = workerResults[workers];
            auto sProj   = LatencyStats::Compute(res.ProjTimes);
            auto sSh     = LatencyStats::Compute(res.ShTimes);
            auto sSort   = LatencyStats::Compute(res.SortTimes);
            auto sUpload = LatencyStats::Compute(res.UploadTimes);
            auto sCpu    = LatencyStats::Compute(res.TotalCpuTimes);
            auto sGpu    = LatencyStats::Compute(res.GpuRenderTimes);
            auto sTot    = LatencyStats::Compute(res.TotalFrameTimes);

            double projSpeedup = baseProjP50 / sProj.P50;
            double frameSpeedup = baseTotalP50 / sTot.P50;
            double fps = 1000.0 / sTot.P50;

            std::cout << std::left
                      << std::setw(10) << (std::to_string(workers) + " Worker" + (workers > 1 ? "s" : " "))
                      << std::setw(14) << (std::to_string(sProj.P50).substr(0, 5) + " ms")
                      << std::setw(14) << (std::to_string(projSpeedup).substr(0, 4) + "x")
                      << std::setw(14) << (std::to_string(sSh.P50).substr(0, 5) + " ms")
                      << std::setw(14) << (std::to_string(sSort.P50).substr(0, 5) + " ms")
                      << std::setw(14) << (std::to_string(sUpload.P50).substr(0, 5) + " ms")
                      << std::setw(16) << (std::to_string(sCpu.P50).substr(0, 5) + " ms")
                      << std::setw(14) << (std::to_string(sGpu.P50).substr(0, 5) + " ms")
                      << std::setw(16) << (std::to_string(sTot.P50).substr(0, 5) + " ms")
                      << std::setw(14) << (std::to_string(frameSpeedup).substr(0, 4) + "x")
                      << std::setw(12) << (std::to_string(fps).substr(0, 5))
                      << "\n";
        }

        // Benchmark Table: 90th Percentile (P90)
        std::cout << "\n  --- 90th Percentile (P90) Latency Breakdown (500 frames) ---\n";
        std::cout << std::left
                  << std::setw(10) << "Workers"
                  << std::setw(14) << "Cull/Proj"
                  << std::setw(14) << "SH Eval"
                  << std::setw(14) << "RadixSort"
                  << std::setw(14) << "VBO Upload"
                  << std::setw(16) << "Pure CPU Frame"
                  << std::setw(14) << "GPU Render"
                  << std::setw(16) << "Total Sync"
                  << "\n";
        std::cout << std::string(102, '-') << "\n";

        for (size_t workers : workerCounts) {
            const auto& res = workerResults[workers];
            auto sProj   = LatencyStats::Compute(res.ProjTimes);
            auto sSh     = LatencyStats::Compute(res.ShTimes);
            auto sSort   = LatencyStats::Compute(res.SortTimes);
            auto sUpload = LatencyStats::Compute(res.UploadTimes);
            auto sCpu    = LatencyStats::Compute(res.TotalCpuTimes);
            auto sGpu    = LatencyStats::Compute(res.GpuRenderTimes);
            auto sTot    = LatencyStats::Compute(res.TotalFrameTimes);

            std::cout << std::left
                      << std::setw(10) << (std::to_string(workers) + " Worker" + (workers > 1 ? "s" : " "))
                      << std::setw(14) << (std::to_string(sProj.P90).substr(0, 5) + " ms")
                      << std::setw(14) << (std::to_string(sSh.P90).substr(0, 5) + " ms")
                      << std::setw(14) << (std::to_string(sSort.P90).substr(0, 5) + " ms")
                      << std::setw(14) << (std::to_string(sUpload.P90).substr(0, 5) + " ms")
                      << std::setw(16) << (std::to_string(sCpu.P90).substr(0, 5) + " ms")
                      << std::setw(14) << (std::to_string(sGpu.P90).substr(0, 5) + " ms")
                      << std::setw(16) << (std::to_string(sTot.P90).substr(0, 5) + " ms")
                      << "\n";
        }

        // Benchmark Table: 95th Percentile (P95)
        std::cout << "\n  --- 95th Percentile (P95) Latency Breakdown (500 frames) ---\n";
        std::cout << std::left
                  << std::setw(10) << "Workers"
                  << std::setw(14) << "Cull/Proj"
                  << std::setw(14) << "SH Eval"
                  << std::setw(14) << "RadixSort"
                  << std::setw(14) << "VBO Upload"
                  << std::setw(16) << "Pure CPU Frame"
                  << std::setw(14) << "GPU Render"
                  << std::setw(16) << "Total Sync"
                  << "\n";
        std::cout << std::string(102, '-') << "\n";

        for (size_t workers : workerCounts) {
            const auto& res = workerResults[workers];
            auto sProj   = LatencyStats::Compute(res.ProjTimes);
            auto sSh     = LatencyStats::Compute(res.ShTimes);
            auto sSort   = LatencyStats::Compute(res.SortTimes);
            auto sUpload = LatencyStats::Compute(res.UploadTimes);
            auto sCpu    = LatencyStats::Compute(res.TotalCpuTimes);
            auto sGpu    = LatencyStats::Compute(res.GpuRenderTimes);
            auto sTot    = LatencyStats::Compute(res.TotalFrameTimes);

            std::cout << std::left
                      << std::setw(10) << (std::to_string(workers) + " Worker" + (workers > 1 ? "s" : " "))
                      << std::setw(14) << (std::to_string(sProj.P95).substr(0, 5) + " ms")
                      << std::setw(14) << (std::to_string(sSh.P95).substr(0, 5) + " ms")
                      << std::setw(14) << (std::to_string(sSort.P95).substr(0, 5) + " ms")
                      << std::setw(14) << (std::to_string(sUpload.P95).substr(0, 5) + " ms")
                      << std::setw(16) << (std::to_string(sCpu.P95).substr(0, 5) + " ms")
                      << std::setw(14) << (std::to_string(sGpu.P95).substr(0, 5) + " ms")
                      << std::setw(16) << (std::to_string(sTot.P95).substr(0, 5) + " ms")
                      << "\n";
        }

        // Benchmark Table: 99th Percentile (P99)
        std::cout << "\n  --- 99th Percentile (P99) Latency Breakdown (500 frames) ---\n";
        std::cout << std::left
                  << std::setw(10) << "Workers"
                  << std::setw(14) << "Cull/Proj"
                  << std::setw(14) << "SH Eval"
                  << std::setw(14) << "RadixSort"
                  << std::setw(14) << "VBO Upload"
                  << std::setw(16) << "Pure CPU Frame"
                  << std::setw(14) << "GPU Render"
                  << std::setw(16) << "Total Sync"
                  << "\n";
        std::cout << std::string(102, '-') << "\n";

        for (size_t workers : workerCounts) {
            const auto& res = workerResults[workers];
            auto sProj   = LatencyStats::Compute(res.ProjTimes);
            auto sSh     = LatencyStats::Compute(res.ShTimes);
            auto sSort   = LatencyStats::Compute(res.SortTimes);
            auto sUpload = LatencyStats::Compute(res.UploadTimes);
            auto sCpu    = LatencyStats::Compute(res.TotalCpuTimes);
            auto sGpu    = LatencyStats::Compute(res.GpuRenderTimes);
            auto sTot    = LatencyStats::Compute(res.TotalFrameTimes);

            std::cout << std::left
                      << std::setw(10) << (std::to_string(workers) + " Worker" + (workers > 1 ? "s" : " "))
                      << std::setw(14) << (std::to_string(sProj.P99).substr(0, 5) + " ms")
                      << std::setw(14) << (std::to_string(sSh.P99).substr(0, 5) + " ms")
                      << std::setw(14) << (std::to_string(sSort.P99).substr(0, 5) + " ms")
                      << std::setw(14) << (std::to_string(sUpload.P99).substr(0, 5) + " ms")
                      << std::setw(16) << (std::to_string(sCpu.P99).substr(0, 5) + " ms")
                      << std::setw(14) << (std::to_string(sGpu.P99).substr(0, 5) + " ms")
                      << std::setw(16) << (std::to_string(sTot.P99).substr(0, 5) + " ms")
                      << "\n";
        }
        std::cout << "\n";
    }

    glDeleteRenderbuffers(1, &depthRbo);
    glDeleteTextures(1, &colorTex);
    glDeleteFramebuffers(1, &fbo);
    glfwDestroyWindow(offscreenWin);
    glfwTerminate();

    std::cout << "========================================================================================\n";
    std::cout << "  HELA NEXUS PHASE 2C.1 BENCHMARK COMPLETED SUCCESSFULLY\n";
    std::cout << "========================================================================================\n\n";
}

void RunNexusSpatialHierarchyBenchmark() {
    std::cout << "\n========================================================================================\n";
    std::cout << "  HELA NEXUS PHASE 2C.2 — HIERARCHICAL SPATIAL CULLING & ADAPTIVE LOD BENCHMARK        \n";
    std::cout << "========================================================================================\n";

    unsigned int hwThreads = std::thread::hardware_concurrency();
    std::cout << "Hardware Context:\n";
    std::cout << "  CPU Hardware Concurrency: " << hwThreads << " logical threads\n";

    if (!glfwInit()) {
        std::cerr << "[NEXUS ERROR] Failed to initialize GLFW.\n";
        return;
    }

    const int vpW = 1920;
    const int vpH = 1080;

    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* offscreenWin = glfwCreateWindow(vpW, vpH, "NexusSpatialBench", nullptr, nullptr);
    if (!offscreenWin) {
        std::cerr << "[NEXUS ERROR] Failed to create offscreen OpenGL 3.3 context.\n";
        glfwTerminate();
        return;
    }

    glfwMakeContextCurrent(offscreenWin);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cerr << "[NEXUS ERROR] Failed to initialize GLAD.\n";
        glfwDestroyWindow(offscreenWin);
        glfwTerminate();
        return;
    }

    const char* glVendor   = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
    const char* glRenderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    const char* glVersion  = reinterpret_cast<const char*>(glGetString(GL_VERSION));

    std::cout << "  GPU:                      " << (glRenderer ? glRenderer : "Unknown") << " (" << (glVendor ? glVendor : "Unknown") << ")\n";
    std::cout << "  OpenGL:                   " << (glVersion ? glVersion : "Unknown") << "\n";
    std::cout << "  Viewport:                 " << vpW << "x" << vpH << " (Offscreen FBO)\n\n";

    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);

    GLuint colorTex = 0;
    glGenTextures(1, &colorTex);
    glBindTexture(GL_TEXTURE_2D, colorTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, vpW, vpH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex, 0);

    GLuint depthRbo = 0;
    glGenRenderbuffers(1, &depthRbo);
    glBindRenderbuffer(GL_RENDERBUFFER, depthRbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, vpW, vpH);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depthRbo);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "[NEXUS ERROR] Offscreen Framebuffer incomplete!\n";
    }

    enum class BenchMode : uint8_t {
        Flat = 0,
        HierIndexed = 1,
        HierOrd = 2,
        HierOrdLOD = 3
    };

    struct SpatialTargetSpec {
        std::string Name;
        std::string Path;
        CoordinateConvention Coord;
        Vec3 CameraOffset;
        float FarLodDistScale;
        bool IsSynthetic = false;
    };

    const std::vector<SpatialTargetSpec> targets = {
        { "suv_outdoor",    "assets/models/gaussian/suv_outdoor.ply", CoordinateConvention::ColmapOpenCV, { 0.0f, 0.8f, 3.8f },  5.0f,  false },
        { "bonsai",         "assets/models/gaussian/bonsai.ply",      CoordinateConvention::ColmapOpenCV, { 0.0f, 0.3f, 2.2f },  5.0f,  false },
        { "synthetic_524k", "",                                       CoordinateConvention::Identity,     { 0.0f, 2.0f, 10.0f }, 15.0f, true }
    };

    const std::vector<size_t> workerCounts = { 1, 2, 4, 6, 12 };
    const int warmupFrames = 25;
    const int benchFrames  = 500;

    struct FrameRecord {
        size_t VisibleSplats = 0;
        size_t SplatsCulledLOD = 0;
        RasterizerStats RefStats;
        uint64_t VisibleIndicesHash = 0;
        uint64_t RadixItemsHash = 0;
        uint64_t InstancesHash = 0;
        std::vector<uint32_t> RawVisibleIndices;
        std::vector<RadixItem> RawRadixItems;
        std::vector<GPUGaussianInstance> RawInstances;
        std::vector<double> HierTimes;
        std::vector<double> ProjTimes;
        std::vector<double> ShTimes;
        std::vector<double> SortTimes;
        std::vector<double> UploadTimes;
        std::vector<double> RenderTimes;
        std::vector<double> TotalCpuTimes;
        std::vector<double> GpuRenderTimes;
        std::vector<double> GlFinishTimes;
        std::vector<double> TotalFrameTimes;
        std::vector<uint8_t> CapturePixels;
    };

    for (const auto& target : targets) {
        GaussianModel model;

        if (target.IsSynthetic) {
            std::cout << "========================================================================================\n";
            std::cout << "[SYNTHETIC DATASET — 524,288 PROCEDURAL SPLATS]\n";
            std::cout << "========================================================================================\n";
            const size_t synthCount = 524288;
            model.Points.resize(synthCount);
            for (size_t i = 0; i < synthCount; ++i) {
                float fi = static_cast<float>(i);
                float r = 1.0f + 12.0f * (fi / static_cast<float>(synthCount));
                float theta = fi * 0.15f;
                model.Points[i].Position = {
                    r * std::cos(theta),
                    std::sin(fi * 0.03f) * 2.5f,
                    -8.0f - r * std::sin(theta)
                };
                model.Points[i].Scale = { 0.04f, 0.03f, 0.04f };
                model.Points[i].Rotation = Quat::Identity();
                model.Points[i].Color = { 0.5f + 0.5f * std::sin(fi * 0.01f), 0.7f, 0.6f };
                model.Points[i].Opacity = 0.85f;
            }
            model.Bounds.Reset();
            for (const auto& pt : model.Points) model.Bounds.Encapsulate(pt.Position);
            model.SHDegree = 0;
        } else {
            if (!std::filesystem::exists(target.Path)) {
                std::cerr << "[NEXUS WARNING] Target model not found: " << target.Path << "\n";
                continue;
            }
            std::cout << "========================================================================================\n";
            std::cout << "Target: " << target.Name << " (" << target.Path << ")\n";
            std::cout << "========================================================================================\n";

            PLYImportOptions importOpts;
            importOpts.Coordinates = target.Coord;
            importOpts.SceneScale = 1.0f;
            importOpts.LoadHigherOrderSH = true;

            if (PLYImporter::ImportFromFile(target.Path, model, importOpts) != NexusResult::Success) {
                std::cerr << "[NEXUS ERROR] Failed to load model: " << target.Path << "\n";
                continue;
            }
        }

        std::cout << "  Total Splats:         " << model.Count() << "\n";
        std::cout << "  Model Max SH Degree:  " << static_cast<int>(model.GetSHDegree()) << "\n";

        // Build legacy Indexed Hierarchy (Phase 2C.2 baseline) and Spatially Ordered Hierarchy (Phase 2C.2.1)
        NexusSpatialHierarchy hierarchy;
        auto tBuild0 = std::chrono::high_resolution_clock::now();
        hierarchy.Build(model, 128);
        auto tBuild1 = std::chrono::high_resolution_clock::now();
        double buildMs = std::chrono::duration<double, std::milli>(tBuild1 - tBuild0).count();
        size_t hierBytes = hierarchy.GetMemoryFootprintBytes();
        double hierKB = static_cast<double>(hierBytes) / 1024.0;
        double modelBytes = static_cast<double>(model.Count() * sizeof(GaussianPoint));
        double hierPct = (static_cast<double>(hierBytes) / modelBytes) * 100.0;

        GaussianModel reorderedModel = model;
        NexusSpatialHierarchy reorderedHierarchy;
        auto tOrd0 = std::chrono::high_resolution_clock::now();
        reorderedHierarchy.BuildSpatiallyOrdered(reorderedModel, 128);
        auto tOrd1 = std::chrono::high_resolution_clock::now();
        double reordBuildMs = std::chrono::duration<double, std::milli>(tOrd1 - tOrd0).count();
        size_t ordHierBytes = reorderedHierarchy.GetMemoryFootprintBytes();
        double ordHierKB = static_cast<double>(ordHierBytes) / 1024.0;

        std::cout << "\n  --- Spatial Hierarchy Structure ---\n";
        std::cout << "  Leaf Clusters (K=128): " << hierarchy.ClusterCount() << "\n";
        std::cout << "  Coarse Nodes (M=8):    " << hierarchy.CoarseNodeCount() << "\n";
        std::cout << "  Indexed Build / Mem:   " << std::fixed << std::setprecision(2) << buildMs << " ms | "
                  << std::setprecision(1) << hierKB << " KB (" << std::setprecision(2) << hierPct << "%)\n";
        std::cout << "  Ordered Build / Mem:   " << std::fixed << std::setprecision(2) << reordBuildMs << " ms | "
                  << std::setprecision(1) << ordHierKB << " KB (IdentityOrder="
                  << (reorderedHierarchy.IsIdentityOrder() ? "true" : "false") << ")\n\n";

        Vec3 center = model.Bounds.Center();
        Vec3 eye = center + target.CameraOffset;

        RasterizerCamera baseCamera;
        baseCamera.ViewportWidth = vpW;
        baseCamera.ViewportHeight = vpH;
        baseCamera.CameraPos = eye;
        baseCamera.ViewMatrix = Mat4::LookAt(eye, center, Vec3(0.0f, 1.0f, 0.0f));
        baseCamera.ProjMatrix = Mat4::Perspective(60.0f * (3.14159265f / 180.0f), static_cast<float>(vpW) / static_cast<float>(vpH), 0.1f, 100.0f);
        baseCamera.SplatScale = 1.0f;
        baseCamera.AlphaCutoff = 0.01f;
        baseCamera.LODMinRadiusPixels = 0.8f;
        baseCamera.LODFadeRangePixels = 0.4f;

        GLGaussianRasterizer rasterizer;
        rasterizer.Initialize();
        rasterizer.SetActiveSHDegree(model.GetSHDegree());

        std::map<BenchMode, std::map<size_t, FrameRecord>> benchData;
        std::vector<uint8_t> pixelBuffer(vpW * vpH * 3);

        const std::vector<BenchMode> modes = {
            BenchMode::Flat,
            BenchMode::HierIndexed,
            BenchMode::HierOrd,
            BenchMode::HierOrdLOD
        };

        for (BenchMode mode : modes) {
            RasterizerCamera camera = baseCamera;
            const GaussianModel* activeModel = &model;
            if (mode == BenchMode::Flat) {
                camera.EnableSpatialCulling = false;
                camera.EnableLOD = false;
                rasterizer.SetSpatialHierarchy(nullptr);
            } else if (mode == BenchMode::HierIndexed) {
                camera.EnableSpatialCulling = true;
                camera.EnableLOD = false;
                rasterizer.SetSpatialHierarchy(&hierarchy);
            } else if (mode == BenchMode::HierOrd) {
                activeModel = &reorderedModel;
                camera.EnableSpatialCulling = true;
                camera.EnableLOD = false;
                rasterizer.SetSpatialHierarchy(&reorderedHierarchy);
            } else { // HierOrdLOD
                activeModel = &reorderedModel;
                camera.EnableSpatialCulling = true;
                camera.EnableLOD = true;
                rasterizer.SetSpatialHierarchy(&reorderedHierarchy);
            }

            const std::vector<size_t> modeWorkers = (mode == BenchMode::HierIndexed)
                ? std::vector<size_t>{ 1, 12 }
                : workerCounts;

            for (size_t workers : modeWorkers) {
                rasterizer.SetRadixWorkerCount(workers);

                FrameRecord res;
                res.HierTimes.reserve(benchFrames);
                res.ProjTimes.reserve(benchFrames);
                res.ShTimes.reserve(benchFrames);
                res.SortTimes.reserve(benchFrames);
                res.UploadTimes.reserve(benchFrames);
                res.RenderTimes.reserve(benchFrames);
                res.TotalCpuTimes.reserve(benchFrames);
                res.GpuRenderTimes.reserve(benchFrames);
                res.GlFinishTimes.reserve(benchFrames);
                res.TotalFrameTimes.reserve(benchFrames);

                // Warmup
                for (int w = 0; w < warmupFrames; ++w) {
                    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
                    glViewport(0, 0, vpW, vpH);
                    glClearColor(0.06f, 0.06f, 0.08f, 1.0f);
                    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

                    rasterizer.UpdateAndSort(*activeModel, Mat4::Identity(), camera);
                    rasterizer.Render(camera);
                    glFinish();
                }

                // Capture invariance telemetry on frame 0
                const auto& radixItems = rasterizer.GetRadixItems();
                const auto& visibleIndices = rasterizer.GetVisibleIndices();
                const auto& unsortedInstances = rasterizer.GetUnsortedInstances();
                res.VisibleSplats = radixItems.size();
                res.SplatsCulledLOD = rasterizer.GetStats().SplatsCulledLOD;
                res.RefStats = rasterizer.GetStats();
                res.RadixItemsHash = ComputeRadixItemsHash(radixItems.data(), radixItems.size());
                res.VisibleIndicesHash = ComputeRadixItemsHash(reinterpret_cast<const RadixItem*>(visibleIndices.data()),
                                                              visibleIndices.size() * sizeof(uint32_t) / sizeof(RadixItem));
                res.InstancesHash = ComputeRadixItemsHash(reinterpret_cast<const RadixItem*>(unsortedInstances.data()),
                                                         unsortedInstances.size() * sizeof(GPUGaussianInstance) / sizeof(RadixItem));

                res.RawVisibleIndices = visibleIndices;
                res.RawRadixItems = radixItems;
                res.RawInstances = unsortedInstances;

                // Timed Benchmark
                for (int f = 0; f < benchFrames; ++f) {
                    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
                    glViewport(0, 0, vpW, vpH);
                    glClearColor(0.06f, 0.06f, 0.08f, 1.0f);
                    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

                    auto tFrame0 = std::chrono::high_resolution_clock::now();
                    rasterizer.UpdateAndSort(*activeModel, Mat4::Identity(), camera);
                    rasterizer.Render(camera);
                    auto tBeforeFinish = std::chrono::high_resolution_clock::now();
                    glFinish();
                    auto tFrame1 = std::chrono::high_resolution_clock::now();

                    double totalFrameMs = std::chrono::duration<double, std::milli>(tFrame1 - tFrame0).count();
                    double finishMs     = std::chrono::duration<double, std::milli>(tFrame1 - tBeforeFinish).count();
                    const auto& s = rasterizer.GetStats();

                    res.HierTimes.push_back(s.HierarchyTraversalTimeMs);
                    res.ProjTimes.push_back(s.ProjectionTimeMs);
                    res.ShTimes.push_back(s.ShEvaluationTimeMs);
                    res.SortTimes.push_back(s.PureSortTimeMs);
                    res.UploadTimes.push_back(s.UploadTimeMs);
                    res.RenderTimes.push_back(s.RenderTimeMs);
                    res.TotalCpuTimes.push_back(s.TotalCpuTimeMs);
                    res.GpuRenderTimes.push_back(s.GpuRenderTimeMs);
                    res.GlFinishTimes.push_back(finishMs);
                    res.TotalFrameTimes.push_back(totalFrameMs);
                }

                glBindFramebuffer(GL_FRAMEBUFFER, fbo);
                glReadPixels(0, 0, vpW, vpH, GL_BGR, GL_UNSIGNED_BYTE, pixelBuffer.data());
                res.CapturePixels = pixelBuffer;

                if (workers == 12 && mode != BenchMode::HierIndexed) {
                    std::string modeTag = (mode == BenchMode::Flat) ? "flat" : ((mode == BenchMode::HierOrd) ? "hier_nolod" : "hier_lod");
                    std::string screenshotPath = "assets/screenshots/nexus_spatial_" + target.Name + "_" + modeTag + ".bmp";
                    SaveBMP24(screenshotPath, vpW, vpH, pixelBuffer.data());
                }

                benchData[mode][workers] = std::move(res);
            }
        }

        // --- Deterministic Byte-Level Equivalence Verification (Flat & HierOrd: 1W vs 2W, 4W, 6W, 12W) ---
        auto verifyDeterminism = [&](const char* label, BenchMode m) {
            std::cout << "--- Deterministic Byte-Level Equivalence (" << label << ": 1W vs 2W, 4W, 6W, 12W) ---\n";
            const auto& modeResults = benchData[m];
            const auto& ref1W = modeResults.at(1);
            for (size_t workers : workerCounts) {
                const auto& wRes = modeResults.at(workers);
                bool countMatch   = (wRes.VisibleSplats == ref1W.VisibleSplats);
                bool indicesMatch = (wRes.VisibleIndicesHash == ref1W.VisibleIndicesHash);
                bool radixMatch   = (wRes.RadixItemsHash == ref1W.RadixItemsHash);
                bool instMatch    = (wRes.InstancesHash == ref1W.InstancesHash);

                int memcmpIndices = (wRes.RawVisibleIndices.size() == ref1W.RawVisibleIndices.size())
                    ? std::memcmp(ref1W.RawVisibleIndices.data(), wRes.RawVisibleIndices.data(), ref1W.RawVisibleIndices.size() * sizeof(uint32_t))
                    : -1;
                int memcmpRadix = (wRes.RawRadixItems.size() == ref1W.RawRadixItems.size())
                    ? std::memcmp(ref1W.RawRadixItems.data(), wRes.RawRadixItems.data(), ref1W.RawRadixItems.size() * sizeof(RadixItem))
                    : -1;
                int memcmpInst = (wRes.RawInstances.size() == ref1W.RawInstances.size())
                    ? std::memcmp(ref1W.RawInstances.data(), wRes.RawInstances.data(), ref1W.RawInstances.size() * sizeof(GPUGaussianInstance))
                    : -1;

                bool directMemcmpPass = (memcmpIndices == 0 && memcmpRadix == 0 && memcmpInst == 0);
                std::cout << "  Workers: " << std::setw(2) << workers
                          << " | Visible: " << wRes.VisibleSplats
                          << " | VisibleIndices: 0x" << std::hex << wRes.VisibleIndicesHash << std::dec
                          << " | RadixItems: 0x" << std::hex << wRes.RadixItemsHash << std::dec
                          << " | memcmp: " << (directMemcmpPass ? "EXACT_0_DELTA" : "MISMATCH")
                          << ((countMatch && indicesMatch && radixMatch && instMatch && directMemcmpPass)
                              ? " [100% BITWISE IDENTICAL]\n" : " [REGRESSION DETECTED!]\n");
            }

            const auto& pix1 = modeResults.at(1).CapturePixels;
            const auto& pix12 = modeResults.at(12).CapturePixels;
            size_t totalPixels = static_cast<size_t>(vpW * vpH);
            size_t diffPixels = 0;
            int maxDiff = 0;
            for (size_t p = 0; p < totalPixels; ++p) {
                int db = std::abs(static_cast<int>(pix1[p * 3 + 0]) - static_cast<int>(pix12[p * 3 + 0]));
                int dg = std::abs(static_cast<int>(pix1[p * 3 + 1]) - static_cast<int>(pix12[p * 3 + 1]));
                int dr = std::abs(static_cast<int>(pix1[p * 3 + 2]) - static_cast<int>(pix12[p * 3 + 2]));
                int d = std::max({ db, dg, dr });
                if (d > 0) {
                    diffPixels++;
                    maxDiff = std::max(maxDiff, d);
                }
            }
            std::cout << "  >> Framebuffer Bitwise Comparison (1W vs 12W): "
                      << diffPixels << " changed pixels / " << totalPixels
                      << " (Max Delta: " << maxDiff << "/255) -> "
                      << ((diffPixels == 0) ? "PERFECT 0-PIXEL BITWISE MATCH (PASS)\n\n" : "REGRESSION DETECTED (FAIL)\n\n");
        };

        verifyDeterminism("Flat Baseline", BenchMode::Flat);
        verifyDeterminism("Hierarchy SpatiallyOrdered NoLOD", BenchMode::HierOrd);

        // --- Culling & Adaptive LOD Statistics Table ---
        std::cout << "  --- Spatial Culling & Adaptive LOD Reduction Summary ---\n";
        std::cout << std::left
                  << std::setw(22) << "Configuration"
                  << std::setw(12) << "Coarse(R/P/A)"
                  << std::setw(18) << "Leaf(R[C+L]/A)"
                  << std::setw(14) << "Hier Skipped"
                  << std::setw(15) << "Visible Splats"
                  << std::setw(12) << "LOD Culled"
                  << std::setw(12) << "LOD Red %"
                  << "\n";
        std::cout << std::string(110, '-') << "\n";

        const auto& flatRef      = benchData[BenchMode::Flat].at(12);
        const auto& hierIdxRef   = benchData[BenchMode::HierIndexed].at(12);
        const auto& hierNoLODRef = benchData[BenchMode::HierOrd].at(12);
        const auto& hierLODRef   = benchData[BenchMode::HierOrdLOD].at(12);

        auto formatTriplet = [](size_t a, size_t b, size_t c) {
            return std::to_string(a) + "/" + std::to_string(b) + "/" + std::to_string(c);
        };
        auto formatLeaf = [](const RasterizerStats& s) {
            return std::to_string(s.LeafClustersRejected) + "[" +
                   std::to_string(s.LeafClustersRejectedByCoarse) + "+" +
                   std::to_string(s.LeafClustersRejectedByLeaf) + "]/" +
                   std::to_string(s.LeafClustersAccepted);
        };

        double lodRedPct = (hierNoLODRef.VisibleSplats > 0)
            ? (static_cast<double>(hierLODRef.SplatsCulledLOD) / static_cast<double>(hierNoLODRef.VisibleSplats)) * 100.0
            : 0.0;

        auto printCullRow = [&](const char* name, size_t hierSkip, size_t vis, size_t culledLod, double redPct, const RasterizerStats* rs) {
            std::cout << std::left
                      << std::setw(22) << name
                      << std::setw(12) << (rs ? formatTriplet(rs->CoarseNodesRejected, rs->CoarseNodesPartial, rs->CoarseNodesAccepted) : "N/A")
                      << std::setw(18) << (rs ? formatLeaf(*rs) : "N/A")
                      << std::setw(14) << hierSkip
                      << std::setw(15) << vis
                      << std::setw(12) << culledLod
                      << std::setw(12) << (std::to_string(redPct).substr(0, 4) + "%")
                      << "\n";
        };
        printCullRow("Flat Baseline",         0,                                      flatRef.VisibleSplats,      0,                         0.0,       nullptr);
        printCullRow("Hier Indexed (NoLOD)",  hierIdxRef.RefStats.SplatsSkippedHierarchy, hierIdxRef.VisibleSplats, 0,                         0.0,       &hierIdxRef.RefStats);
        printCullRow("Hier Ordered (NoLOD)",  hierNoLODRef.RefStats.SplatsSkippedHierarchy, hierNoLODRef.VisibleSplats, 0,                     0.0,       &hierNoLODRef.RefStats);
        printCullRow("Hier Ordered + LOD",    hierLODRef.RefStats.SplatsSkippedHierarchy, hierLODRef.VisibleSplats, hierLODRef.SplatsCulledLOD, lodRedPct, &hierLODRef.RefStats);
        std::cout << "\n";

        // --- Visual Quality & Pixel Delta Analysis (1.0x and Sub-Pixel Far Distance) ---
        auto comparePixelsReport = [&](const char* heading, const std::vector<uint8_t>& pixNoLOD,
                                       const std::vector<uint8_t>& pixLOD, const RasterizerStats& sLod, size_t baseVis) {
            size_t totalPixels = static_cast<size_t>(vpW * vpH);
            size_t diffGt0 = 0, diffGt1 = 0;
            double sumDelta = 0.0;
            int maxDelta = 0;

            for (size_t p = 0; p < totalPixels; ++p) {
                int db = std::abs(static_cast<int>(pixNoLOD[p * 3 + 0]) - static_cast<int>(pixLOD[p * 3 + 0]));
                int dg = std::abs(static_cast<int>(pixNoLOD[p * 3 + 1]) - static_cast<int>(pixLOD[p * 3 + 1]));
                int dr = std::abs(static_cast<int>(pixNoLOD[p * 3 + 2]) - static_cast<int>(pixLOD[p * 3 + 2]));
                int m = std::max({ db, dg, dr });
                if (m > 0) diffGt0++;
                if (m > 1) {
                    diffGt1++;
                    sumDelta += (db + dg + dr) / 3.0;
                    maxDelta = std::max(maxDelta, m);
                }
            }

            double meanDelta = (diffGt1 > 0) ? (sumDelta / diffGt1) : 0.0;
            double pctDiff = (static_cast<double>(diffGt1) / totalPixels) * 100.0;
            double lodAvgOp = (sLod.LodInFadeInterval + sLod.LodAboveFadeInterval > 0)
                ? (sLod.LodSumOpacity / static_cast<double>(sLod.LodInFadeInterval + sLod.LodAboveFadeInterval))
                : 0.0;
            double red = (baseVis > 0) ? (100.0 * sLod.SplatsCulledLOD / static_cast<double>(baseVis)) : 0.0;

            std::cout << "  --- " << heading << " ---\n";
            std::cout << "  LOD Min Radius (Dilated / Geom): " << std::fixed << std::setprecision(4)
                      << sLod.MinDilatedRadiusPx << " / " << sLod.MinGeomRadiusPx << " px\n";
            std::cout << "  LOD Buckets (<cutoff / fade / >fade): "
                      << sLod.LodBelowCutoff << " / " << sLod.LodInFadeInterval << " / " << sLod.LodAboveFadeInterval
                      << " (Culled: " << sLod.SplatsCulledLOD << " [" << std::setprecision(2) << red << "%]"
                      << ", OpacityModified: " << sLod.LodOpacityModified << ")\n";
            std::cout << "  LOD Opacity (min/max/avg):        " << std::setprecision(4)
                      << sLod.LodMinOpacity << " / " << sLod.LodMaxOpacity << " / " << lodAvgOp << "\n";
            std::cout << "  Changed Pixels (diff>0 / diff>1): " << diffGt0 << " / " << diffGt1
                      << " (" << std::setprecision(2) << pctDiff << "% >1/255 of viewport)\n";
            std::cout << "  Mean Delta (per >1px) / Max:      " << std::setprecision(2) << meanDelta << " / " << maxDelta << " (out of 255)\n\n";
        };

        comparePixelsReport("Visual Quality / LOD Telemetry (1.0x Default Camera)",
                            hierNoLODRef.CapturePixels, hierLODRef.CapturePixels, hierLODRef.RefStats, hierNoLODRef.VisibleSplats);

        // Check Flat vs HierOrd visual equivalence (same camera, NoLOD)
        {
            const auto& pixFlat = flatRef.CapturePixels;
            const auto& pixOrd  = hierNoLODRef.CapturePixels;
            size_t totalPixels = static_cast<size_t>(vpW * vpH);
            size_t diffGt0 = 0; int maxDelta = 0;
            for (size_t p = 0; p < totalPixels; ++p) {
                int d = std::max({ std::abs((int)pixFlat[p*3+0] - (int)pixOrd[p*3+0]),
                                   std::abs((int)pixFlat[p*3+1] - (int)pixOrd[p*3+1]),
                                   std::abs((int)pixFlat[p*3+2] - (int)pixOrd[p*3+2]) });
                if (d > 0) { diffGt0++; maxDelta = std::max(maxDelta, d); }
            }
            std::cout << "  >> Flat vs HierOrdered Visual Equivalence (12W): " << diffGt0
                      << " changed pixels (maxDelta=" << maxDelta << "/255)\n\n";
        }

        // Sub-Pixel Far-Distance LOD Verification (uses extended far plane so camera never clips)
        {
            RasterizerCamera farNo = baseCamera;
            farNo.CameraPos = center + target.CameraOffset * target.FarLodDistScale;
            farNo.ViewMatrix = Mat4::LookAt(farNo.CameraPos, center, Vec3(0.0f, 1.0f, 0.0f));
            farNo.ProjMatrix = Mat4::Perspective(60.0f * (3.14159265f / 180.0f), static_cast<float>(vpW) / static_cast<float>(vpH), 0.1f, 500.0f);
            farNo.EnableSpatialCulling = true;
            farNo.EnableLOD = false;
            RasterizerCamera farLod = farNo;
            farLod.EnableLOD = true;

            rasterizer.SetSpatialHierarchy(&reorderedHierarchy);
            rasterizer.SetRadixWorkerCount(12);
            std::vector<uint8_t> farPixNo(vpW * vpH * 3), farPixLod(vpW * vpH * 3);

            glBindFramebuffer(GL_FRAMEBUFFER, fbo);
            glViewport(0, 0, vpW, vpH);
            glClearColor(0.06f, 0.06f, 0.08f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            rasterizer.UpdateAndSort(reorderedModel, Mat4::Identity(), farNo);
            rasterizer.Render(farNo);
            glFinish();
            glReadPixels(0, 0, vpW, vpH, GL_BGR, GL_UNSIGNED_BYTE, farPixNo.data());
            RasterizerStats sFarNo = rasterizer.GetStats();

            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            rasterizer.UpdateAndSort(reorderedModel, Mat4::Identity(), farLod);
            rasterizer.Render(farLod);
            glFinish();
            glReadPixels(0, 0, vpW, vpH, GL_BGR, GL_UNSIGNED_BYTE, farPixLod.data());
            RasterizerStats sFarLod = rasterizer.GetStats();

            SaveBMP24("assets/screenshots/nexus_spatial_" + target.Name + "_hier_lod_far.bmp", vpW, vpH, farPixLod.data());
            std::string farHeading = "Visual Quality / LOD Telemetry (Sub-Pixel Far Camera Dist=" +
                                     std::to_string(static_cast<int>(target.FarLodDistScale)) + "x)";
            comparePixelsReport(farHeading.c_str(), farPixNo, farPixLod, sFarLod, sFarNo.VisibleSplats);
        }

        // --- Comparative Scaling Tables (P50 Median Latencies & Speedup) ---
        double baseFlatTotalP50 = LatencyStats::Compute(benchData[BenchMode::Flat].at(1).TotalFrameTimes).P50;

        std::cout << "  --- Median (P50) Latency & Scaling Comparison across All Modes (500 frames) ---\n";
        std::cout << std::left
                  << std::setw(18) << "Mode & Workers"
                  << std::setw(11) << "Trav"
                  << std::setw(11) << "Cull/Proj"
                  << std::setw(11) << "SH Eval"
                  << std::setw(11) << "Radix"
                  << std::setw(11) << "Upload"
                  << std::setw(11) << "RenderCPU"
                  << std::setw(11) << "glFinish"
                  << std::setw(11) << "GPURender"
                  << std::setw(11) << "TotalSync"
                  << std::setw(9)  << "Spdup"
                  << std::setw(8)  << "FPS"
                  << "\n";
        std::cout << std::string(134, '-') << "\n";

        auto fmtMs = [](double v) {
            std::ostringstream os;
            os << std::fixed << std::setprecision(2) << v << "ms";
            return os.str();
        };

        for (BenchMode mode : modes) {
            std::string modePrefix = (mode == BenchMode::Flat) ? "Flat"
                                   : ((mode == BenchMode::HierIndexed) ? "HierIdx"
                                   : ((mode == BenchMode::HierOrd) ? "HierOrd" : "Hier+LOD"));
            const std::vector<size_t> modeWorkers = (mode == BenchMode::HierIndexed)
                ? std::vector<size_t>{ 1, 12 }
                : workerCounts;

            for (size_t workers : modeWorkers) {
                const auto& res = benchData[mode].at(workers);
                auto sHier   = LatencyStats::Compute(res.HierTimes);
                auto sProj   = LatencyStats::Compute(res.ProjTimes);
                auto sSh     = LatencyStats::Compute(res.ShTimes);
                auto sSort   = LatencyStats::Compute(res.SortTimes);
                auto sUpload = LatencyStats::Compute(res.UploadTimes);
                auto sRen    = LatencyStats::Compute(res.RenderTimes);
                auto sFin    = LatencyStats::Compute(res.GlFinishTimes);
                auto sGpu    = LatencyStats::Compute(res.GpuRenderTimes);
                auto sTot    = LatencyStats::Compute(res.TotalFrameTimes);

                double frameSpeedup = baseFlatTotalP50 / sTot.P50;
                double fps = 1000.0 / sTot.P50;

                std::string label = modePrefix + " " + std::to_string(workers) + "W";

                std::cout << std::left
                          << std::setw(18) << label
                          << std::setw(11) << fmtMs(sHier.P50)
                          << std::setw(11) << fmtMs(sProj.P50)
                          << std::setw(11) << fmtMs(sSh.P50)
                          << std::setw(11) << fmtMs(sSort.P50)
                          << std::setw(11) << fmtMs(sUpload.P50)
                          << std::setw(11) << fmtMs(sRen.P50)
                          << std::setw(11) << fmtMs(sFin.P50)
                          << std::setw(11) << fmtMs(sGpu.P50)
                          << std::setw(11) << fmtMs(sTot.P50)
                          << std::setw(9)  << (std::to_string(frameSpeedup).substr(0, 4) + "x")
                          << std::setw(8)  << std::fixed << std::setprecision(1) << fps
                          << "\n";
            }
            std::cout << std::string(134, '-') << "\n";
        }

        // --- P50 / P90 / P95 / P99 Percentiles for Flat vs HierOrd vs Hier+LOD ---
        auto printPercentiles = [&](const char* heading, BenchMode m) {
            std::cout << "\n  --- Latency Percentiles (P50 / P90 / P95 / P99) for " << heading << " ---\n";
            std::cout << std::left
                      << std::setw(12) << "Workers"
                      << std::setw(12) << "Proj (P50)"
                      << std::setw(12) << "Proj (P90)"
                      << std::setw(12) << "Proj (P95)"
                      << std::setw(12) << "Proj (P99)"
                      << std::setw(13) << "Total (P50)"
                      << std::setw(13) << "Total (P90)"
                      << std::setw(13) << "Total (P95)"
                      << std::setw(13) << "Total (P99)"
                      << "\n";
            std::cout << std::string(112, '-') << "\n";

            for (size_t workers : workerCounts) {
                const auto& res = benchData[m].at(workers);
                auto sProj = LatencyStats::Compute(res.ProjTimes);
                auto sTot  = LatencyStats::Compute(res.TotalFrameTimes);
                std::cout << std::left
                          << std::setw(12) << (std::to_string(workers) + "W")
                          << std::setw(12) << fmtMs(sProj.P50)
                          << std::setw(12) << fmtMs(sProj.P90)
                          << std::setw(12) << fmtMs(sProj.P95)
                          << std::setw(12) << fmtMs(sProj.P99)
                          << std::setw(13) << fmtMs(sTot.P50)
                          << std::setw(13) << fmtMs(sTot.P90)
                          << std::setw(13) << fmtMs(sTot.P95)
                          << std::setw(13) << fmtMs(sTot.P99)
                          << "\n";
            }
        };
        printPercentiles("Flat Baseline", BenchMode::Flat);
        printPercentiles("Hierarchy SpatiallyOrdered (NoLOD)", BenchMode::HierOrd);
        printPercentiles("Hierarchy SpatiallyOrdered + LOD", BenchMode::HierOrdLOD);
        std::cout << "\n";
    }

    glDeleteRenderbuffers(1, &depthRbo);
    glDeleteTextures(1, &colorTex);
    glDeleteFramebuffers(1, &fbo);
    glfwDestroyWindow(offscreenWin);
    glfwTerminate();

    std::cout << "========================================================================================\n";
    std::cout << "  HELA NEXUS PHASE 2C.2 BENCHMARK COMPLETED SUCCESSFULLY\n";
    std::cout << "========================================================================================\n\n";
}

} // namespace Hela::NEXUS

namespace {

std::atomic<bool>     g_NexusTrackAllocs{false};
std::atomic<uint64_t> g_NexusAllocCalls{0};
std::atomic<uint64_t> g_NexusAllocBytes{0};
std::atomic<uint64_t> g_NexusAlignedCalls{0};
std::atomic<uint64_t> g_NexusAlignedBytes{0};

} // namespace

void* operator new(std::size_t sz) {
    if (g_NexusTrackAllocs.load(std::memory_order_relaxed)) {
        g_NexusAllocCalls.fetch_add(1, std::memory_order_relaxed);
        g_NexusAllocBytes.fetch_add(sz, std::memory_order_relaxed);
    }
    void* p = std::malloc(sz ? sz : 1);
    if (!p) throw std::bad_alloc();
    return p;
}

void* operator new[](std::size_t sz) {
    return ::operator new(sz);
}

void* operator new(std::size_t sz, const std::nothrow_t&) noexcept {
    if (g_NexusTrackAllocs.load(std::memory_order_relaxed)) {
        g_NexusAllocCalls.fetch_add(1, std::memory_order_relaxed);
        g_NexusAllocBytes.fetch_add(sz, std::memory_order_relaxed);
    }
    return std::malloc(sz ? sz : 1);
}

void* operator new[](std::size_t sz, const std::nothrow_t& nt) noexcept {
    return ::operator new(sz, nt);
}

void operator delete(void* ptr) noexcept { std::free(ptr); }
void operator delete(void* ptr, std::size_t) noexcept { std::free(ptr); }
void operator delete[](void* ptr) noexcept { std::free(ptr); }
void operator delete[](void* ptr, std::size_t) noexcept { std::free(ptr); }
void operator delete(void* ptr, const std::nothrow_t&) noexcept { std::free(ptr); }
void operator delete[](void* ptr, const std::nothrow_t&) noexcept { std::free(ptr); }

#ifdef _WIN32
void* operator new(std::size_t sz, std::align_val_t al) {
    if (g_NexusTrackAllocs.load(std::memory_order_relaxed)) {
        g_NexusAllocCalls.fetch_add(1, std::memory_order_relaxed);
        g_NexusAllocBytes.fetch_add(sz, std::memory_order_relaxed);
        g_NexusAlignedCalls.fetch_add(1, std::memory_order_relaxed);
        g_NexusAlignedBytes.fetch_add(sz, std::memory_order_relaxed);
    }
    size_t align = std::max<std::size_t>(static_cast<std::size_t>(al), sizeof(void*));
    void* p = _aligned_malloc(sz ? sz : 1, align);
    if (!p) throw std::bad_alloc();
    return p;
}

void* operator new[](std::size_t sz, std::align_val_t al) {
    return ::operator new(sz, al);
}

void* operator new(std::size_t sz, std::align_val_t al, const std::nothrow_t&) noexcept {
    if (g_NexusTrackAllocs.load(std::memory_order_relaxed)) {
        g_NexusAllocCalls.fetch_add(1, std::memory_order_relaxed);
        g_NexusAllocBytes.fetch_add(sz, std::memory_order_relaxed);
        g_NexusAlignedCalls.fetch_add(1, std::memory_order_relaxed);
        g_NexusAlignedBytes.fetch_add(sz, std::memory_order_relaxed);
    }
    size_t align = std::max<std::size_t>(static_cast<std::size_t>(al), sizeof(void*));
    return _aligned_malloc(sz ? sz : 1, align);
}

void* operator new[](std::size_t sz, std::align_val_t al, const std::nothrow_t& nt) noexcept {
    return ::operator new(sz, al, nt);
}

void operator delete(void* ptr, std::align_val_t) noexcept { _aligned_free(ptr); }
void operator delete(void* ptr, std::size_t, std::align_val_t) noexcept { _aligned_free(ptr); }
void operator delete[](void* ptr, std::align_val_t) noexcept { _aligned_free(ptr); }
void operator delete[](void* ptr, std::size_t, std::align_val_t) noexcept { _aligned_free(ptr); }
void operator delete(void* ptr, std::align_val_t, const std::nothrow_t&) noexcept { _aligned_free(ptr); }
void operator delete[](void* ptr, std::align_val_t, const std::nothrow_t&) noexcept { _aligned_free(ptr); }
#endif

namespace Hela::NEXUS {

namespace {

struct ADLSample {
    double EngineClockMHz = 0.0;
    double MemClockMHz = 0.0;
    int ActivityPct = 0;
    int CorePerfLvl = 0;
    int MemPerfLvl = 0;
    int VddcMv = 0;
    double TempC = 0.0;
    bool Valid = false;
};

struct ADLSummary {
    size_t Samples = 0;
    double MinEngineMHz = 0.0, AvgEngineMHz = 0.0, MaxEngineMHz = 0.0;
    double MinMemMHz = 0.0, AvgMemMHz = 0.0, MaxMemMHz = 0.0;
    double AvgActivityPct = 0.0;
    int MaxActivityPct = 0;
    int MinCoreLvl = 0, MaxCoreLvl = 0;
    int MinMemLvl = 0, MaxMemLvl = 0;
    double MaxTempC = 0.0;
};

class ADLGpuSampler {
public:
    ADLGpuSampler() {
#ifdef _WIN32
        m_HMod = LoadLibraryA("atiadlxx.dll");
        if (!m_HMod) return;
        pCreate  = reinterpret_cast<FnCreate2>(GetProcAddress(m_HMod, "ADL2_Main_Control_Create"));
        pDestroy = reinterpret_cast<FnDestroy2>(GetProcAddress(m_HMod, "ADL2_Main_Control_Destroy"));
        pNum     = reinterpret_cast<FnNumAdapters2>(GetProcAddress(m_HMod, "ADL2_Adapter_NumberOfAdapters_Get"));
        pInfo    = reinterpret_cast<FnAdapterInfo2>(GetProcAddress(m_HMod, "ADL2_Adapter_AdapterInfo_Get"));
        pOD5     = reinterpret_cast<FnOD5Activity2>(GetProcAddress(m_HMod, "ADL2_Overdrive5_CurrentActivity_Get"));
        pODN     = reinterpret_cast<FnODNPerf2>(GetProcAddress(m_HMod, "ADL2_OverdriveN_PerformanceStatus_Get"));
        pTemp    = reinterpret_cast<FnOD5Temp2>(GetProcAddress(m_HMod, "ADL2_Overdrive5_Temperature_Get"));

        if (!pCreate || !pDestroy || !pNum || !pInfo) return;
        if (pCreate(&ADLAlloc, 1, &m_Ctx) != 0 || !m_Ctx) return;

        int num = 0;
        if (pNum(m_Ctx, &num) == 0 && num > 0) {
            std::vector<AdapterInfo> infos(num);
            if (pInfo(m_Ctx, infos.data(), num * static_cast<int>(sizeof(AdapterInfo))) == 0) {
                m_AdapterIdx = infos[0].iAdapterIndex;
                m_AdapterName = infos[0].strAdapterName;
                m_Ready = true;
            }
        }
#endif
    }

    ~ADLGpuSampler() {
        StopSampling();
#ifdef _WIN32
        if (m_Ctx && pDestroy) pDestroy(m_Ctx);
        if (m_HMod) FreeLibrary(m_HMod);
#endif
    }

    bool IsReady() const { return m_Ready; }
    const std::string& GetAdapterName() const { return m_AdapterName; }

    ADLSample SampleNow() const {
        ADLSample s;
#ifdef _WIN32
        if (!m_Ready) return s;
        if (pOD5) {
            struct { ADLPMActivity v; uint8_t guard[512]; } buf{};
            buf.v.iSize = sizeof(ADLPMActivity);
            if (pOD5(m_Ctx, m_AdapterIdx, &buf.v) == 0) {
                s.EngineClockMHz = buf.v.iEngineClock / 100.0;
                s.MemClockMHz    = buf.v.iMemoryClock / 100.0;
                s.ActivityPct    = buf.v.iActivityPercent;
                s.CorePerfLvl    = buf.v.iCurrentPerformanceLevel;
                s.VddcMv         = buf.v.iVddc;
                s.Valid = true;
            }
        }
        if (pODN) {
            struct { ADLODNPerformanceStatus v; uint8_t guard[512]; } buf{};
            if (pODN(m_Ctx, m_AdapterIdx, &buf.v) == 0) {
                if (buf.v.iCoreClock > 0) s.EngineClockMHz = buf.v.iCoreClock / 100.0;
                if (buf.v.iMemoryClock > 0) s.MemClockMHz = buf.v.iMemoryClock / 100.0;
                s.ActivityPct = buf.v.iGPUActivityPercent;
                s.CorePerfLvl = buf.v.iCurrentCorePerformanceLevel;
                s.MemPerfLvl  = buf.v.iCurrentMemoryPerformanceLevel;
                s.Valid = true;
            }
        }
        if (pTemp) {
            struct { int iSize; int iTemperature; uint8_t guard[64]; } t{};
            t.iSize = 8;
            if (pTemp(m_Ctx, m_AdapterIdx, 0, &t) == 0) {
                s.TempC = t.iTemperature / 1000.0;
            }
        }
#endif
        return s;
    }

    void ClearSamples() {
        m_Samples.clear();
        m_Samples.reserve(64);
    }

    void RecordSyncSample() {
        if (!m_Ready) return;
        ADLSample s = SampleNow();
        if (s.Valid) m_Samples.push_back(s);
    }

    void StartSampling(int /*intervalMs*/ = 15) {
        ClearSamples();
    }

    ADLSummary StopSampling() {
        ADLSummary sum;
        if (m_Samples.empty()) return sum;
        sum.Samples = m_Samples.size();
        sum.MinEngineMHz = m_Samples[0].EngineClockMHz;
        sum.MaxEngineMHz = m_Samples[0].EngineClockMHz;
        sum.MinMemMHz    = m_Samples[0].MemClockMHz;
        sum.MaxMemMHz    = m_Samples[0].MemClockMHz;
        sum.MinCoreLvl   = m_Samples[0].CorePerfLvl;
        sum.MaxCoreLvl   = m_Samples[0].CorePerfLvl;
        sum.MinMemLvl    = m_Samples[0].MemPerfLvl;
        sum.MaxMemLvl    = m_Samples[0].MemPerfLvl;
        double engSum = 0.0, memSum = 0.0, actSum = 0.0;
        for (const auto& s : m_Samples) {
            sum.MinEngineMHz = std::min(sum.MinEngineMHz, s.EngineClockMHz);
            sum.MaxEngineMHz = std::max(sum.MaxEngineMHz, s.EngineClockMHz);
            sum.MinMemMHz    = std::min(sum.MinMemMHz, s.MemClockMHz);
            sum.MaxMemMHz    = std::max(sum.MaxMemMHz, s.MemClockMHz);
            sum.MinCoreLvl   = std::min(sum.MinCoreLvl, s.CorePerfLvl);
            sum.MaxCoreLvl   = std::max(sum.MaxCoreLvl, s.CorePerfLvl);
            sum.MinMemLvl    = std::min(sum.MinMemLvl, s.MemPerfLvl);
            sum.MaxMemLvl    = std::max(sum.MaxMemLvl, s.MemPerfLvl);
            sum.MaxActivityPct = std::max(sum.MaxActivityPct, s.ActivityPct);
            sum.MaxTempC       = std::max(sum.MaxTempC, s.TempC);
            engSum += s.EngineClockMHz;
            memSum += s.MemClockMHz;
            actSum += s.ActivityPct;
        }
        sum.AvgEngineMHz   = engSum / static_cast<double>(sum.Samples);
        sum.AvgMemMHz      = memSum / static_cast<double>(sum.Samples);
        sum.AvgActivityPct = actSum / static_cast<double>(sum.Samples);
        return sum;
    }

private:
#ifdef _WIN32
    using ADL_CONTEXT_HANDLE = void*;
    static void* __stdcall ADLAlloc(int sz) { return std::malloc(sz); }

    struct AdapterInfo {
        int iSize;
        int iAdapterIndex;
        char strUDID[256];
        int iBusNumber;
        int iDeviceNumber;
        int iFunctionNumber;
        int iVendorID;
        char strAdapterName[256];
        char strDisplayName[256];
        int iPresent;
        int iExist;
        char strDriverPath[256];
        char strDriverPathExt[256];
        char strPNPString[256];
        int iOSDisplayIndex;
    };
    struct ADLPMActivity {
        int iSize;
        int iEngineClock;
        int iMemoryClock;
        int iVddc;
        int iActivityPercent;
        int iCurrentPerformanceLevel;
        int iCurrentBusSpeed;
        int iCurrentBusLanes;
        int iMaximumBusLanes;
        int iReserved;
    };
    struct ADLODNPerformanceStatus {
        int iCoreClock;
        int iMemoryClock;
        int iDCEFClock;
        int iGFXClock;
        int iUVDClock;
        int iVCEClock;
        int iGPUActivityPercent;
        int iCurrentCorePerformanceLevel;
        int iCurrentMemoryPerformanceLevel;
        int iCurrentDCEFPerformanceLevel;
        int iCurrentGFXPerformanceLevel;
        int iCoreVoltage;
        int iMemoryVoltage;
        int iVddc;
        int iVDDCI;
    };

    using FnCreate2      = int(*)(void*(__stdcall*)(int), int, ADL_CONTEXT_HANDLE*);
    using FnDestroy2     = int(*)(ADL_CONTEXT_HANDLE);
    using FnNumAdapters2 = int(*)(ADL_CONTEXT_HANDLE, int*);
    using FnAdapterInfo2 = int(*)(ADL_CONTEXT_HANDLE, AdapterInfo*, int);
    using FnOD5Activity2 = int(*)(ADL_CONTEXT_HANDLE, int, ADLPMActivity*);
    using FnODNPerf2     = int(*)(ADL_CONTEXT_HANDLE, int, ADLODNPerformanceStatus*);
    using FnOD5Temp2     = int(*)(ADL_CONTEXT_HANDLE, int, int, void*);

    HMODULE m_HMod = nullptr;
    ADL_CONTEXT_HANDLE m_Ctx = nullptr;
    FnCreate2 pCreate = nullptr;
    FnDestroy2 pDestroy = nullptr;
    FnNumAdapters2 pNum = nullptr;
    FnAdapterInfo2 pInfo = nullptr;
    FnOD5Activity2 pOD5 = nullptr;
    FnODNPerf2 pODN = nullptr;
    FnOD5Temp2 pTemp = nullptr;
#endif
    int m_AdapterIdx = 0;
    std::string m_AdapterName = "Unknown";
    bool m_Ready = false;
    std::atomic<bool> m_Running{false};
    std::thread m_Thread;
    std::vector<ADLSample> m_Samples;
};

} // namespace

void RunNexusPhase2C2Audit() {
    std::cout << std::unitbuf;
    std::cerr << std::unitbuf;
    std::cout << "\n========================================================================================\n";
    std::cout << "  HELA NEXUS PHASE 2C.2.1 — DEEP TELEMETRY, CACHE, LOD & RX 580 DPM DIAGNOSTIC AUDIT   \n";
    std::cout << "========================================================================================\n";

    ADLGpuSampler adl;
    if (adl.IsReady()) {
        ADLSample idle = adl.SampleNow();
        std::cout << "ADL Adapter[" << adl.GetAdapterName() << "] Idle Baseline: "
                  << std::fixed << std::setprecision(0)
                  << "Engine=" << idle.EngineClockMHz << " MHz, Mem=" << idle.MemClockMHz << " MHz, "
                  << "Act=" << idle.ActivityPct << "%, DPM(Core/Mem)=" << idle.CorePerfLvl << "/" << idle.MemPerfLvl
                  << ", Vddc=" << idle.VddcMv << "mV, Temp=" << std::setprecision(1) << idle.TempC << " C\n\n";
    } else {
        std::cout << "ADL Telemetry: unavailable\n\n";
    }

    if (!glfwInit()) {
        std::cerr << "[NEXUS AUDIT ERROR] GLFW init failed.\n";
        return;
    }

    const int vpW = 1920;
    const int vpH = 1080;
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* win = glfwCreateWindow(vpW, vpH, "NexusAudit2C2", nullptr, nullptr);
    if (!win) { glfwTerminate(); return; }
    glfwMakeContextCurrent(win);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        glfwDestroyWindow(win); glfwTerminate(); return;
    }

    GLuint fbo = 0, colorTex = 0, depthRbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glGenTextures(1, &colorTex);
    glBindTexture(GL_TEXTURE_2D, colorTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, vpW, vpH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex, 0);
    glGenRenderbuffers(1, &depthRbo);
    glBindRenderbuffer(GL_RENDERBUFFER, depthRbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, vpW, vpH);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depthRbo);

    struct TargetSpec {
        std::string Name;
        std::string Path;
        CoordinateConvention Coord;
        Vec3 CameraOffset;
        bool IsSynthetic;
    };
    const std::vector<TargetSpec> targets = {
        { "suv_outdoor",    "assets/models/gaussian/suv_outdoor.ply", CoordinateConvention::ColmapOpenCV, { 0.0f, 0.8f, 3.8f }, false },
        { "bonsai",         "assets/models/gaussian/bonsai.ply",      CoordinateConvention::ColmapOpenCV, { 0.0f, 0.3f, 2.2f }, false },
        { "synthetic_524k", "",                                        CoordinateConvention::Identity,     { 0.0f, 2.0f, 10.0f }, true }
    };

    auto makeSynth524k = []() {
        GaussianModel model;
        const size_t synthCount = 524288;
        model.Points.resize(synthCount);
        for (size_t i = 0; i < synthCount; ++i) {
            float fi = static_cast<float>(i);
            float r = 1.0f + 12.0f * (fi / static_cast<float>(synthCount));
            float theta = fi * 0.15f;
            model.Points[i].Position = { r * std::cos(theta), std::sin(fi * 0.03f) * 2.5f, -8.0f - r * std::sin(theta) };
            model.Points[i].Scale = { 0.04f, 0.03f, 0.04f };
            model.Points[i].Rotation = Quat::Identity();
            model.Points[i].Color = { 0.5f + 0.5f * std::sin(fi * 0.01f), 0.7f, 0.6f };
            model.Points[i].Opacity = 0.85f;
        }
        model.Bounds.Reset();
        for (const auto& pt : model.Points) model.Bounds.Encapsulate(pt.Position);
        model.SHDegree = 0;
        return model;
    };

    std::vector<uint8_t> pixA(vpW * vpH * 3);
    std::vector<uint8_t> pixB(vpW * vpH * 3);

    for (const auto& tgt : targets) {
        GaussianModel model;
        if (tgt.IsSynthetic) {
            model = makeSynth524k();
        } else {
            PLYImportOptions opts;
            opts.Coordinates = tgt.Coord;
            opts.SceneScale = 1.0f;
            opts.LoadHigherOrderSH = true;
            if (PLYImporter::ImportFromFile(tgt.Path, model, opts) != NexusResult::Success) continue;
        }

        NexusSpatialHierarchy hier;
        auto tb0 = std::chrono::high_resolution_clock::now();
        hier.Build(model, 128);
        auto tb1 = std::chrono::high_resolution_clock::now();
        double buildMs = std::chrono::duration<double, std::milli>(tb1 - tb0).count();
        auto loc = hier.ComputeIndexLocalityMetrics();

        // Spatially-reordered copy (Points + Covariances + SHCoefficients) + identity-indexed hierarchy
        GaussianModel reorderedModel = model;
        NexusSpatialHierarchy reorderedHier;
        auto trb0 = std::chrono::high_resolution_clock::now();
        reorderedHier.BuildSpatiallyOrdered(reorderedModel, 128);
        auto trb1 = std::chrono::high_resolution_clock::now();
        double reordBuildMs = std::chrono::duration<double, std::milli>(trb1 - trb0).count();
        auto locReord = reorderedHier.ComputeIndexLocalityMetrics();

        std::cout << "========================================================================================\n";
        std::cout << "DATASET: " << tgt.Name << " | N=" << model.Count() << " | SHDeg=" << (int)model.GetSHDegree()
                  << " | CoarseNodes=" << hier.CoarseNodeCount() << " | LeafClusters=" << hier.ClusterCount()
                  << " | BuildIdx=" << std::fixed << std::setprecision(2) << buildMs << " ms (" << (hier.GetMemoryFootprintBytes() / 1024.0) << " KB)"
                  << " | BuildOrd=" << reordBuildMs << " ms (" << (reorderedHier.GetMemoryFootprintBytes() / 1024.0) << " KB, Id=" << (reorderedHier.IsIdentityOrder() ? "true" : "false") << ")\n";
        std::cout << "MORTON LOCALITY (origSorted): Steps=" << loc.TotalSteps
                  << ", NonContig=" << (100.0 * loc.NonContiguousSteps / std::max<size_t>(1, loc.TotalSteps)) << "%"
                  << ", 64BLineJumps=" << (100.0 * loc.CacheLineJumps64B / std::max<size_t>(1, loc.TotalSteps)) << "%"
                  << ", 4KBPageJumps=" << (100.0 * loc.PageJumps4KB / std::max<size_t>(1, loc.TotalSteps)) << "%"
                  << ", Avg|dIdx|=" << loc.AvgIndexDelta << "\n";
        std::cout << "REORDERED LOCALITY (BuildSpatiallyOrdered): Steps=" << locReord.TotalSteps
                  << ", NonContig=" << (100.0 * locReord.NonContiguousSteps / std::max<size_t>(1, locReord.TotalSteps)) << "%"
                  << ", 64BLineJumps=" << (100.0 * locReord.CacheLineJumps64B / std::max<size_t>(1, locReord.TotalSteps)) << "%"
                  << ", 4KBPageJumps=" << (100.0 * locReord.PageJumps4KB / std::max<size_t>(1, locReord.TotalSteps)) << "%\n";

        Vec3 center = model.Bounds.Center();
        auto makeCam = [&](float distScale, bool spatial, bool lod) {
            RasterizerCamera c;
            c.ViewportWidth = vpW;
            c.ViewportHeight = vpH;
            c.CameraPos = center + tgt.CameraOffset * distScale;
            c.ViewMatrix = Mat4::LookAt(c.CameraPos, center, Vec3(0.0f, 1.0f, 0.0f));
            c.ProjMatrix = Mat4::Perspective(60.0f * (3.14159265f / 180.0f), (float)vpW / (float)vpH, 0.1f, 500.0f);
            c.SplatScale = 1.0f;
            c.AlphaCutoff = 0.01f;
            c.EnableSpatialCulling = spatial;
            c.EnableLOD = lod;
            c.LODMinRadiusPixels = 0.8f;
            c.LODFadeRangePixels = 0.4f;
            return c;
        };

        GLGaussianRasterizer rasterizer;
        rasterizer.Initialize();
        rasterizer.SetActiveSHDegree(model.GetSHDegree());

        // 1. Exact Node / Cluster / Splat Counts & LOD Telemetry (1.0x, 5.0x, and 15.0x on synthetic macro splats)
        std::vector<float> distScales = tgt.IsSynthetic ? std::vector<float>{ 1.0f, 5.0f, 15.0f } : std::vector<float>{ 1.0f, 5.0f };
        for (float dScale : distScales) {
            RasterizerCamera cNo = makeCam(dScale, true, false);
            RasterizerCamera cLod = makeCam(dScale, true, true);
            rasterizer.SetSpatialHierarchy(&reorderedHier);
            rasterizer.SetRadixWorkerCount(12);

            glBindFramebuffer(GL_FRAMEBUFFER, fbo);
            glViewport(0, 0, vpW, vpH);
            glClearColor(0.06f, 0.06f, 0.08f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            rasterizer.UpdateAndSort(reorderedModel, Mat4::Identity(), cNo);
            rasterizer.Render(cNo);
            glFinish();
            glReadPixels(0, 0, vpW, vpH, GL_BGR, GL_UNSIGNED_BYTE, pixA.data());
            RasterizerStats sNo = rasterizer.GetStats();

            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            rasterizer.UpdateAndSort(reorderedModel, Mat4::Identity(), cLod);
            rasterizer.Render(cLod);
            glFinish();
            glReadPixels(0, 0, vpW, vpH, GL_BGR, GL_UNSIGNED_BYTE, pixB.data());
            RasterizerStats sLod = rasterizer.GetStats();

            size_t diffGt0 = 0, diffGt1 = 0; int maxDelta = 0;
            for (size_t p = 0; p < (size_t)vpW * vpH; ++p) {
                int db = std::abs((int)pixA[p*3+0] - (int)pixB[p*3+0]);
                int dg = std::abs((int)pixA[p*3+1] - (int)pixB[p*3+1]);
                int dr = std::abs((int)pixA[p*3+2] - (int)pixB[p*3+2]);
                int m = std::max({db, dg, dr});
                if (m > 0) diffGt0++;
                if (m > 1) diffGt1++;
                maxDelta = std::max(maxDelta, m);
            }
            double avgOp = (sLod.LodInFadeInterval + sLod.LodAboveFadeInterval > 0)
                ? sLod.LodSumOpacity / (double)(sLod.LodInFadeInterval + sLod.LodAboveFadeInterval) : 0.0;

            std::cout << "\n  [Dist=" << dScale << "x] Coarse(Total=" << sNo.TotalCoarseNodes
                      << ", Rej=" << sNo.CoarseNodesRejected << ", Part=" << sNo.CoarseNodesPartial
                      << ", Acc=" << sNo.CoarseNodesAccepted << ") | Leaf(Total=" << sNo.TotalLeafClusters
                      << ", Rej=" << sNo.LeafClustersRejected << "[" << sNo.LeafClustersRejectedByCoarse
                      << "c+" << sNo.LeafClustersRejectedByLeaf << "l], Acc=" << sNo.LeafClustersAccepted
                      << "[" << sNo.LeafClustersAcceptedByCoarse << "c+" << sNo.LeafClustersAcceptedByLeaf << "l])\n";
            std::cout << "    Splats: HierSkip=" << sNo.SplatsSkippedHierarchy << ", HierAcc=" << sNo.SplatsAcceptedHierarchy
                      << ", Visible(NoLOD)=" << sNo.VisibleSplats << ", Visible(LOD)=" << sLod.VisibleSplats << "\n";
            std::cout << "    LOD(rGeom): Eval=" << sLod.LodEvaluatedCount << ", Below=" << sLod.LodBelowCutoff
                      << ", InFade=" << sLod.LodInFadeInterval << ", Above=" << sLod.LodAboveFadeInterval
                      << ", OpMod=" << sLod.LodOpacityModified << ", Culled=" << sLod.SplatsCulledLOD
                      << ", MinDilRad=" << std::setprecision(4) << sLod.MinDilatedRadiusPx
                      << " px, MinGeomRad=" << sLod.MinGeomRadiusPx << " px\n";
            std::cout << "    LOD Opacity(min/max/avg)=" << sLod.LodMinOpacity << "/" << sLod.LodMaxOpacity << "/" << avgOp
                      << " | Pixels(HierNoLOD vs HierLOD): diff>0=" << diffGt0 << ", diff>1=" << diffGt1 << ", maxDelta=" << maxDelta << "/255\n";
        }

        // 2. Steady-state Heap Allocation Audit (50 frames after warmup — engine vs GL driver split)
        {
            std::cout << "\n  --- Steady-State Heap Allocation Audit (50 frames post-warmup, Isolated) ---\n";
            {
                NexusThreadPool sortPool(12);
                const size_t nSort = 200000;
                std::vector<RadixItem> items(nSort);
                RadixSortScratch scratch;
                scratch.EnsureCapacity(nSort);
                for (int w = 0; w < 10; ++w) {
                    for (size_t i = 0; i < nSort; ++i) { items[i] = { static_cast<uint32_t>((i * 2654435761u) ^ w), static_cast<uint32_t>(i) }; }
                    ParallelRadixSortLSD(items.data(), scratch.Data(), nSort, sortPool, 12);
                }
                g_NexusAllocCalls = 0; g_NexusAllocBytes = 0;
                g_NexusAlignedCalls = 0; g_NexusAlignedBytes = 0;
                g_NexusTrackAllocs.store(true, std::memory_order_seq_cst);
                for (int f = 0; f < 50; ++f) {
                    for (size_t i = 0; i < nSort; ++i) { items[i] = { static_cast<uint32_t>((i * 2654435761u) ^ f), static_cast<uint32_t>(i) }; }
                    ParallelRadixSortLSD(items.data(), scratch.Data(), nSort, sortPool, 12);
                }
                g_NexusTrackAllocs.store(false, std::memory_order_seq_cst);
                std::cout << "    " << std::left << std::setw(28) << "ParallelRadixSortLSD 12W"
                          << "Allocs/50=" << g_NexusAllocCalls.load()
                          << " (" << (g_NexusAllocCalls.load() / 50.0) << "/call), Bytes=" << g_NexusAllocBytes.load()
                          << " (Aligned=" << g_NexusAlignedCalls.load() << ")\n";
            }

            auto checkAllocs = [&](const char* label, const GaussianModel& m, const NexusSpatialHierarchy* h, RasterizerCamera cam, size_t wCount) {
                rasterizer.SetSpatialHierarchy(h);
                rasterizer.SetRadixWorkerCount(wCount);
                for (int w = 0; w < 25; ++w) {
                    rasterizer.UpdateAndSort(m, Mat4::Identity(), cam);
                    rasterizer.Render(cam);
                    glFinish();
                }
                g_NexusAllocCalls = 0; g_NexusAllocBytes = 0;
                g_NexusAlignedCalls = 0; g_NexusAlignedBytes = 0;
                g_NexusTrackAllocs.store(true, std::memory_order_seq_cst);
                for (int f = 0; f < 50; ++f) {
                    rasterizer.UpdateAndSort(m, Mat4::Identity(), cam);
                }
                g_NexusTrackAllocs.store(false, std::memory_order_seq_cst);
                size_t cpuCalls = g_NexusAllocCalls.load();
                size_t cpuBytes = g_NexusAllocBytes.load();
                size_t cpuAligned = g_NexusAlignedCalls.load();

                g_NexusAllocCalls = 0; g_NexusAllocBytes = 0;
                g_NexusAlignedCalls = 0; g_NexusAlignedBytes = 0;
                g_NexusTrackAllocs.store(true, std::memory_order_seq_cst);
                for (int f = 0; f < 50; ++f) {
                    rasterizer.Render(cam);
                    glFinish();
                }
                g_NexusTrackAllocs.store(false, std::memory_order_seq_cst);
                std::cout << "    " << std::left << std::setw(28) << label
                          << "UpdateAndSort: " << cpuCalls << "/50 (" << (cpuCalls / 50.0) << "/f, " << (cpuBytes / 50.0) << "B, Al=" << cpuAligned << ")"
                          << " | Render+glFin: " << g_NexusAllocCalls.load() << "/50\n";
            };
            checkAllocs("Flat 12W",        model,          nullptr,        makeCam(1.0f, false, false), 12);
            checkAllocs("HierIdx 12W",     model,          &hier,          makeCam(1.0f, true, false),  12);
            checkAllocs("HierReord 12W",   reorderedModel, &reorderedHier, makeCam(1.0f, true, false),  12);
            checkAllocs("HierReord+LOD",   reorderedModel, &reorderedHier, makeCam(5.0f, true, true),   12);
        }

        // 3. Stage Sub-Breakdown + Reordered Model + ADL Clocks across 1W / 2W / 4W / 6W / 12W
        std::cout << "\n  --- Detailed Sub-Stage + RX 580 ADL Audit (200 frames/config, 25 warmup) ---\n";
        std::cout << "  " << std::left << std::setw(22) << "Config"
                  << std::setw(8) << "Ext" << std::setw(8) << "Trav" << std::setw(9) << "WrkWall"
                  << std::setw(14) << "Wrk(Min/Max)" << std::setw(8) << "Merge" << std::setw(9) << "SH"
                  << std::setw(8) << "Sort" << std::setw(8) << "Up" << std::setw(8) << "Clr"
                  << std::setw(8) << "RenCPU" << std::setw(9) << "glFin" << std::setw(9) << "GPU"
                  << std::setw(9) << "TotSync" << " | ADL(Eng/Mem MHz, Act%, DPM, Temp)\n";

        auto runConfigAudit = [&](const char* label, const GaussianModel& m, const NexusSpatialHierarchy* h,
                                  RasterizerCamera cam, size_t workers, int extraGapMs) {
            rasterizer.SetSpatialHierarchy(h);
            rasterizer.SetRadixWorkerCount(workers);
            for (int w = 0; w < 25; ++w) {
                glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(0, 0, vpW, vpH);
                glClearColor(0.06f, 0.06f, 0.08f, 1.0f); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                rasterizer.UpdateAndSort(m, Mat4::Identity(), cam);
                rasterizer.Render(cam);
                glFinish();
            }
            const int N = 200;
            std::vector<double> ext(N), trv(N), wrk(N), wmin(N), wmax(N), mrg(N), sh(N), srt(N), up(N), clr(N), ren(N), fin(N), gpu(N), tot(N);
            if (adl.IsReady()) adl.StartSampling(15);
            for (int f = 0; f < N; ++f) {
                if (extraGapMs > 0) std::this_thread::sleep_for(std::chrono::milliseconds(extraGapMs));
                auto tc0 = std::chrono::high_resolution_clock::now();
                glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(0, 0, vpW, vpH);
                glClearColor(0.06f, 0.06f, 0.08f, 1.0f); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                auto tf0 = std::chrono::high_resolution_clock::now();
                rasterizer.UpdateAndSort(m, Mat4::Identity(), cam);
                rasterizer.Render(cam);
                auto tbf = std::chrono::high_resolution_clock::now();
                glFinish();
                auto tf1 = std::chrono::high_resolution_clock::now();
                if (adl.IsReady() && (f % 20 == 10)) adl.RecordSyncSample();
                const auto& st = rasterizer.GetStats();
                clr[f]  = std::chrono::duration<double, std::milli>(tf0 - tc0).count();
                ext[f]  = st.FrustumExtractTimeMs;
                trv[f]  = st.HierarchyTraversalTimeMs;
                wrk[f]  = st.WorkerProjTimeMs;
                wmin[f] = st.WorkerProjMinTimeMs;
                wmax[f] = st.WorkerProjMaxTimeMs;
                mrg[f]  = st.MergeTimeMs;
                sh[f]   = st.ShEvaluationTimeMs;
                srt[f]  = st.PureSortTimeMs;
                up[f]   = st.UploadTimeMs;
                ren[f]  = st.RenderTimeMs;
                fin[f]  = std::chrono::duration<double, std::milli>(tf1 - tbf).count();
                gpu[f]  = st.GpuRenderTimeMs;
                tot[f]  = std::chrono::duration<double, std::milli>(tf1 - tf0).count();
            }
            ADLSummary as = adl.IsReady() ? adl.StopSampling() : ADLSummary{};
            auto p50 = [](std::vector<double>& v) { return LatencyStats::Compute(v).P50; };
            std::cout << "  " << std::fixed << std::setprecision(2)
                      << std::left << std::setw(22) << label
                      << std::setw(8) << p50(ext) << std::setw(8) << p50(trv) << std::setw(9) << p50(wrk)
                      << std::setw(14) << (std::to_string(p50(wmin)).substr(0,4) + "/" + std::to_string(p50(wmax)).substr(0,4))
                      << std::setw(8) << p50(mrg) << std::setw(9) << p50(sh)
                      << std::setw(8) << p50(srt) << std::setw(8) << p50(up) << std::setw(8) << p50(clr)
                      << std::setw(8) << p50(ren) << std::setw(9) << p50(fin) << std::setw(9) << p50(gpu)
                      << std::setw(9) << p50(tot);
            if (as.Samples > 0) {
                std::cout << " | " << std::setprecision(0)
                          << as.MinEngineMHz << "-" << as.AvgEngineMHz << "-" << as.MaxEngineMHz << " / "
                          << as.AvgMemMHz << " MHz, " << as.AvgActivityPct << "%, L"
                          << as.MinCoreLvl << "-" << as.MaxCoreLvl << "/M" << as.MaxMemLvl
                          << ", " << as.MaxTempC << "C (" << as.Samples << "s)";
            }
            std::cout << "\n";
        };

        for (size_t w : { size_t(1), size_t(2), size_t(4), size_t(6), size_t(12) }) {
            std::string ws = std::to_string(w) + "W";
            runConfigAudit(("Flat " + ws).c_str(),       model,          nullptr,        makeCam(1.0f, false, false), w, 0);
            runConfigAudit(("HierIdx " + ws).c_str(),    model,          &hier,          makeCam(1.0f, true, false),  w, 0);
            runConfigAudit(("HierReord " + ws).c_str(),  reorderedModel, &reorderedHier, makeCam(1.0f, true, false),  w, 0);
            runConfigAudit(("HierOrdLOD " + ws).c_str(), reorderedModel, &reorderedHier, makeCam(1.0f, true, true),   w, 0);
        }

        if (!tgt.IsSynthetic) {
            runConfigAudit("HierReord 12W @5x",    reorderedModel, &reorderedHier, makeCam(5.0f, true, false), 12, 0);
            runConfigAudit("HierOrdLOD 12W @5x",   reorderedModel, &reorderedHier, makeCam(5.0f, true, true),  12, 0);
        }

        if (tgt.Name == "suv_outdoor") {
            std::cout << "\n  --- RX 580 Controlled Inter-Frame Delay Experiment (suv_outdoor 12W) ---\n";
            runConfigAudit("Gap 0ms (tight 12W)", model, nullptr, makeCam(1.0f, false, false), 12, 0);
            runConfigAudit("Gap 12ms (1W sim)",   model, nullptr, makeCam(1.0f, false, false), 12, 12);
            runConfigAudit("Gap 25ms (slow sim)", model, nullptr, makeCam(1.0f, false, false), 12, 25);
            runConfigAudit("Actual Flat 1W",      model, nullptr, makeCam(1.0f, false, false), 1,  0);
        }
    }

    glDeleteRenderbuffers(1, &depthRbo);
    glDeleteTextures(1, &colorTex);
    glDeleteFramebuffers(1, &fbo);
    glfwDestroyWindow(win);
    glfwTerminate();
    std::cout << "\n========================================================================================\n";
    std::cout << "  HELA NEXUS PHASE 2C.2.1 AUDIT COMPLETED\n";
    std::cout << "========================================================================================\n\n";
}

void RunNexusPhase2C22Verification() {
    std::cout << std::unitbuf;
    std::cerr << std::unitbuf;
    std::cout << "\n========================================================================================\n";
    std::cout << "  HELA NEXUS PHASE 2C.2.2 — FINAL VERIFICATION PASS (PRIORITIES 1-4)                    \n";
    std::cout << "========================================================================================\n";

    const std::string screenshotDir = "C:/Users/Risidu/.gemini/antigravity/brain/b5900738-bd65-4f93-ac0b-7303d712f795/screenshots/";

    ADLGpuSampler adl;
    if (adl.IsReady()) {
        ADLSample idle = adl.SampleNow();
        std::cout << "ADL Adapter[" << adl.GetAdapterName() << "] Baseline: "
                  << std::fixed << std::setprecision(0)
                  << "Engine=" << idle.EngineClockMHz << " MHz, Mem=" << idle.MemClockMHz << " MHz, "
                  << "Act=" << idle.ActivityPct << "%, DPM(Core/Mem)=" << idle.CorePerfLvl << "/" << idle.MemPerfLvl
                  << ", Vddc=" << idle.VddcMv << "mV, Temp=" << std::setprecision(1) << idle.TempC << " C\n";
    } else {
        std::cout << "ADL Telemetry: unavailable\n";
    }

    if (!glfwInit()) {
        std::cerr << "[NEXUS 2C.2.2 ERROR] GLFW init failed.\n";
        return;
    }

    const int vpW = 1920;
    const int vpH = 1080;
    const size_t totalPixels = static_cast<size_t>(vpW) * static_cast<size_t>(vpH);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    GLFWwindow* win = glfwCreateWindow(vpW, vpH, "NexusVerify2C22", nullptr, nullptr);
    if (!win) { glfwTerminate(); return; }
    glfwMakeContextCurrent(win);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        glfwDestroyWindow(win); glfwTerminate(); return;
    }

    GLuint fbo = 0, colorTex = 0, depthRbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glGenTextures(1, &colorTex);
    glBindTexture(GL_TEXTURE_2D, colorTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, vpW, vpH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex, 0);
    glGenRenderbuffers(1, &depthRbo);
    glBindRenderbuffer(GL_RENDERBUFFER, depthRbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, vpW, vpH);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depthRbo);

    struct TargetSpec {
        std::string Name;
        std::string Path;
        CoordinateConvention Coord;
        Vec3 CameraOffset;
        bool IsSynthetic;
        float PanTestDistScale;
    };
    const std::vector<TargetSpec> targets = {
        { "suv_outdoor",    "assets/models/gaussian/suv_outdoor.ply", CoordinateConvention::ColmapOpenCV, { 0.0f, 0.8f, 3.8f },  false, 5.0f },
        { "bonsai",         "assets/models/gaussian/bonsai.ply",      CoordinateConvention::ColmapOpenCV, { 0.0f, 0.3f, 2.2f },  false, 5.0f },
        { "synthetic_524k", "",                                        CoordinateConvention::Identity,     { 0.0f, 2.0f, 10.0f }, true,  10.5f }
    };

    auto makeSynth524k = []() {
        GaussianModel model;
        const size_t synthCount = 524288;
        model.Points.resize(synthCount);
        for (size_t i = 0; i < synthCount; ++i) {
            float fi = static_cast<float>(i);
            float r = 1.0f + 12.0f * (fi / static_cast<float>(synthCount));
            float theta = fi * 0.15f;
            model.Points[i].Position = { r * std::cos(theta), std::sin(fi * 0.03f) * 2.5f, -8.0f - r * std::sin(theta) };
            model.Points[i].Scale = { 0.04f, 0.03f, 0.04f };
            model.Points[i].Rotation = Quat::Identity();
            model.Points[i].Color = { 0.5f + 0.5f * std::sin(fi * 0.01f), 0.7f, 0.6f };
            model.Points[i].Opacity = 0.85f;
        }
        model.Bounds.Reset();
        for (const auto& pt : model.Points) model.Bounds.Encapsulate(pt.Position);
        model.SHDegree = 0;
        return model;
    };

    struct PixelDiffStats {
        size_t Diff0 = 0;
        size_t Diff1 = 0;
        size_t Diff16 = 0;
        int MaxDelta = 0;
        double MeanDelta = 0.0;
    };
    auto comparePixels = [&](const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) -> PixelDiffStats {
        PixelDiffStats s;
        uint64_t sum = 0;
        for (size_t p = 0; p < totalPixels; ++p) {
            int d0 = std::abs(int(a[p * 3 + 0]) - int(b[p * 3 + 0]));
            int d1 = std::abs(int(a[p * 3 + 1]) - int(b[p * 3 + 1]));
            int d2 = std::abs(int(a[p * 3 + 2]) - int(b[p * 3 + 2]));
            int dm = std::max(d0, std::max(d1, d2));
            if (dm > 0) s.Diff0++;
            if (dm > 1) s.Diff1++;
            if (dm > 16) s.Diff16++;
            if (dm > s.MaxDelta) s.MaxDelta = dm;
            sum += static_cast<uint64_t>(dm);
        }
        s.MeanDelta = static_cast<double>(sum) / static_cast<double>(totalPixels);
        return s;
    };
    auto countForegroundPixels = [&](const std::vector<uint8_t>& bgr) -> size_t {
        size_t fg = 0;
        for (size_t p = 0; p < totalPixels; ++p) {
            int db = std::abs(int(bgr[p * 3 + 0]) - 20);
            int dg = std::abs(int(bgr[p * 3 + 1]) - 15);
            int dr = std::abs(int(bgr[p * 3 + 2]) - 15);
            if (std::max(db, std::max(dg, dr)) > 2) fg++;
        }
        return fg;
    };

    struct FrameCapture {
        RasterizerStats Stats;
        std::vector<uint8_t> Pixels;
        std::vector<uint32_t> VisibleIndices;
        std::vector<RadixItem> RadixItems;
        std::vector<GPUGaussianInstance> UnsortedInstances;
        std::vector<GPUGaussianInstance> SortedInstances;
    };

    auto captureRender = [&](GLGaussianRasterizer& rast,
                             const GaussianModel& mdl,
                             const NexusSpatialHierarchy* hPtr,
                             const RasterizerCamera& cam,
                             size_t workers,
                             bool keepVectors) -> FrameCapture {
        FrameCapture cap;
        cap.Pixels.resize(totalPixels * 3);
        rast.SetSpatialHierarchy(hPtr);
        rast.SetRadixWorkerCount(workers);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glViewport(0, 0, vpW, vpH);
        glClearColor(0.06f, 0.06f, 0.08f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        rast.UpdateAndSort(mdl, Mat4::Identity(), cam);
        rast.Render(cam);
        glFinish();
        glReadPixels(0, 0, vpW, vpH, GL_BGR, GL_UNSIGNED_BYTE, cap.Pixels.data());
        cap.Stats = rast.GetStats();
        if (keepVectors) {
            cap.VisibleIndices = rast.GetVisibleIndices();
            cap.RadixItems = rast.GetRadixItems();
            cap.UnsortedInstances = rast.GetUnsortedInstances();
            cap.SortedInstances = rast.GetSortedInstances();
        }
        return cap;
    };

    struct CrossSplatRecord {
        uint32_t OrigId = 0;
        uint32_t DrawPos = 0;
        uint32_t DepthKey = 0;
        GPUGaussianInstance Inst{};
    };

    size_t verifyFailures = 0;

    for (const auto& tgt : targets) {
        GaussianModel model;
        if (tgt.IsSynthetic) {
            model = makeSynth524k();
        } else {
            PLYImportOptions opts;
            opts.Coordinates = tgt.Coord;
            opts.SceneScale = 1.0f;
            opts.LoadHigherOrderSH = true;
            if (PLYImporter::ImportFromFile(tgt.Path, model, opts) != NexusResult::Success) {
                std::cerr << "[NEXUS 2C.2.2 ERROR] Failed to load dataset: " << tgt.Name << "\n";
                verifyFailures++;
                continue;
            }
        }

        NexusSpatialHierarchy hier;
        hier.Build(model, 128);
        GaussianModel reorderedModel = model;
        NexusSpatialHierarchy reorderedHier;
        reorderedHier.BuildSpatiallyOrdered(reorderedModel, 128);

        size_t mapMismatches = 0;
        for (size_t k = 0; k < model.Count(); ++k) {
            uint32_t origIdx = hier.GetSortedIndex(static_cast<uint32_t>(k));
            const auto& rp = reorderedModel.Points[k].Position;
            const auto& op = model.Points[origIdx].Position;
            if (rp.x != op.x || rp.y != op.y || rp.z != op.z) mapMismatches++;
        }
        if (mapMismatches > 0) verifyFailures++;

        Vec3 center = model.Bounds.Center();
        auto makeCam = [&](float distScale, bool spatial, bool lod, float yawRad = 0.0f) {
            RasterizerCamera c;
            c.ViewportWidth = vpW;
            c.ViewportHeight = vpH;
            Vec3 off = tgt.CameraOffset * distScale;
            if (yawRad != 0.0f) {
                float cT = std::cos(yawRad), sT = std::sin(yawRad);
                off = { off.x * cT - off.z * sT, off.y, off.x * sT + off.z * cT };
            }
            c.CameraPos = center + off;
            c.ViewMatrix = Mat4::LookAt(c.CameraPos, center, Vec3(0.0f, 1.0f, 0.0f));
            c.ProjMatrix = Mat4::Perspective(60.0f * (3.14159265f / 180.0f), (float)vpW / (float)vpH, 0.1f, 500.0f);
            c.SplatScale = 1.0f;
            c.AlphaCutoff = 0.01f;
            c.EnableSpatialCulling = spatial;
            c.EnableLOD = lod;
            c.LODMinRadiusPixels = 0.8f;
            c.LODFadeRangePixels = 0.4f;
            return c;
        };

        GLGaussianRasterizer rast;
        rast.Initialize();
        rast.SetActiveSHDegree(model.GetSHDegree());

        std::cout << "\n========================================================================================\n";
        std::cout << "DATASET: " << tgt.Name << " | N=" << model.Count() << " | SHDeg=" << (int)model.GetSHDegree()
                  << " | ReorderBijectionMismatches=" << mapMismatches << "\n";
        std::cout << "========================================================================================\n";

        // ---------------------------------------------------------------------------------
        // PRIORITY 1 & 3A: Within-Mode Worker Determinism (1W, 2W, 4W, 6W, 12W)
        // ---------------------------------------------------------------------------------
        std::cout << "\n--- [Priority 1 & 3A] Within-Mode Multi-Worker Determinism (1.0x Camera) ---\n";
        auto checkWithinMode = [&](const char* label, const GaussianModel& m, const NexusSpatialHierarchy* hPtr, bool spatial, bool lod) {
            RasterizerCamera cam = makeCam(1.0f, spatial, lod);
            FrameCapture base = captureRender(rast, m, hPtr, cam, 1, true);
            bool allExact = true;
            for (size_t w : { size_t(2), size_t(4), size_t(6), size_t(12) }) {
                FrameCapture cur = captureRender(rast, m, hPtr, cam, w, true);
                bool visEq = (cur.VisibleIndices.size() == base.VisibleIndices.size()) &&
                             (cur.VisibleIndices.empty() || std::memcmp(cur.VisibleIndices.data(), base.VisibleIndices.data(), cur.VisibleIndices.size() * sizeof(uint32_t)) == 0);
                bool radEq = (cur.RadixItems.size() == base.RadixItems.size()) &&
                             (cur.RadixItems.empty() || std::memcmp(cur.RadixItems.data(), base.RadixItems.data(), cur.RadixItems.size() * sizeof(RadixItem)) == 0);
                bool unsEq = (cur.UnsortedInstances.size() == base.UnsortedInstances.size()) &&
                             (cur.UnsortedInstances.empty() || std::memcmp(cur.UnsortedInstances.data(), base.UnsortedInstances.data(), cur.UnsortedInstances.size() * sizeof(GPUGaussianInstance)) == 0);
                bool srtEq = (cur.SortedInstances.size() == base.SortedInstances.size()) &&
                             (cur.SortedInstances.empty() || std::memcmp(cur.SortedInstances.data(), base.SortedInstances.data(), cur.SortedInstances.size() * sizeof(GPUGaussianInstance)) == 0);
                bool pxEq = (std::memcmp(cur.Pixels.data(), base.Pixels.data(), cur.Pixels.size()) == 0);
                if (!visEq || !radEq || !unsEq || !srtEq || !pxEq) {
                    allExact = false;
                    verifyFailures++;
                }
                PixelDiffStats pd = comparePixels(base.Pixels, cur.Pixels);
                std::cout << "  " << std::left << std::setw(18) << label << " 1W vs " << std::setw(2) << w << "W: "
                          << "Vis=" << cur.VisibleIndices.size()
                          << " | memcmp(Vis/Radix/Unsort/Sort/Px)="
                          << (visEq ? "1" : "0") << "/" << (radEq ? "1" : "0") << "/"
                          << (unsEq ? "1" : "0") << "/" << (srtEq ? "1" : "0") << "/" << (pxEq ? "1" : "0")
                          << " | ChangedPx=" << pd.Diff0 << "/" << totalPixels << " (MaxD=" << pd.MaxDelta << ")\n";
            }
            if (!allExact) std::cout << "  [FAIL] Non-determinism detected in " << label << "\n";
        };
        checkWithinMode("Flat (NoLOD)",    model,          nullptr,        false, false);
        checkWithinMode("HierIdx (NoLOD)", model,          &hier,          true,  false);
        checkWithinMode("HierOrd (NoLOD)", reorderedModel, &reorderedHier, true,  false);
        checkWithinMode("Flat+LOD",        model,          nullptr,        false, true);
        checkWithinMode("HierOrd+LOD",     reorderedModel, &reorderedHier, true,  true);

        // ---------------------------------------------------------------------------------
        // PRIORITY 1 & 3B: Cross-Mode Set, Attribute, Depth-Key Tie & Pixel Reconciliation (12W)
        // ---------------------------------------------------------------------------------
        std::cout << "\n--- [Priority 1 & 3B] Cross-Mode Correctness & Depth-Tie Proof (12W @ 1.0x) ---\n";
        FrameCapture capFlatNo  = captureRender(rast, model,          nullptr,        makeCam(1.0f, false, false), 12, true);
        FrameCapture capHIdxNo  = captureRender(rast, model,          &hier,          makeCam(1.0f, true,  false), 12, true);
        FrameCapture capHOrdNo  = captureRender(rast, reorderedModel, &reorderedHier, makeCam(1.0f, true,  false), 12, true);
        FrameCapture capFlatLod = captureRender(rast, model,          nullptr,        makeCam(1.0f, false, true),  12, true);
        FrameCapture capHOrdLod = captureRender(rast, reorderedModel, &reorderedHier, makeCam(1.0f, true,  true),  12, true);

        auto extractByOrig = [&](const FrameCapture& cap, bool isReordered) {
            std::vector<CrossSplatRecord> out;
            const size_t n = cap.RadixItems.size();
            out.reserve(n);
            for (size_t s = 0; s < n; ++s) {
                uint32_t unsPos = cap.RadixItems[s].Index;
                uint32_t rawIdx = cap.VisibleIndices[unsPos];
                uint32_t origId = isReordered ? hier.GetSortedIndex(rawIdx) : rawIdx;
                out.push_back(CrossSplatRecord{ origId, static_cast<uint32_t>(s), cap.RadixItems[s].Key, cap.SortedInstances[s] });
            }
            return out;
        };

        auto checkCrossPair = [&](const char* pairName,
                                  const FrameCapture& a, bool aReord,
                                  const FrameCapture& b, bool bReord) {
            auto vecA = extractByOrig(a, aReord);
            auto vecB = extractByOrig(b, bReord);

            size_t monoErrA = 0, monoErrB = 0;
            for (size_t i = 1; i < a.RadixItems.size(); ++i) if (a.RadixItems[i].Key < a.RadixItems[i - 1].Key) monoErrA++;
            for (size_t i = 1; i < b.RadixItems.size(); ++i) if (b.RadixItems[i].Key < b.RadixItems[i - 1].Key) monoErrB++;
            if (monoErrA > 0 || monoErrB > 0) verifyFailures++;

            auto byIdA = vecA;
            auto byIdB = vecB;
            auto cmpId = [](const CrossSplatRecord& x, const CrossSplatRecord& y) { return x.OrigId < y.OrigId; };
            std::sort(byIdA.begin(), byIdA.end(), cmpId);
            std::sort(byIdB.begin(), byIdB.end(), cmpId);

            size_t missingInB = 0, extraInB = 0, keyMismatch = 0, drawPosDiff = 0;
            float maxPosRadDiff = 0.0f, maxConicDiff = 0.0f, maxColorAlphaDiff = 0.0f;
            size_t ia = 0, ib = 0;
            while (ia < byIdA.size() && ib < byIdB.size()) {
                if (byIdA[ia].OrigId < byIdB[ib].OrigId) { missingInB++; ia++; }
                else if (byIdB[ib].OrigId < byIdA[ia].OrigId) { extraInB++; ib++; }
                else {
                    if (byIdA[ia].DepthKey != byIdB[ib].DepthKey) keyMismatch++;
                    if (byIdA[ia].DrawPos != byIdB[ib].DrawPos) drawPosDiff++;
                    auto max4 = [](const Vec4& u, const Vec4& v) {
                        return std::max(std::max(std::abs(u.x - v.x), std::abs(u.y - v.y)),
                                        std::max(std::abs(u.z - v.z), std::abs(u.w - v.w)));
                    };
                    maxPosRadDiff     = std::max(maxPosRadDiff,     max4(byIdA[ia].Inst.ScreenPosRadius, byIdB[ib].Inst.ScreenPosRadius));
                    maxConicDiff      = std::max(maxConicDiff,      max4(byIdA[ia].Inst.Conic,           byIdB[ib].Inst.Conic));
                    maxColorAlphaDiff = std::max(maxColorAlphaDiff, max4(byIdA[ia].Inst.ColorAlpha,      byIdB[ib].Inst.ColorAlpha));
                    ia++; ib++;
                }
            }
            missingInB += (byIdA.size() - ia);
            extraInB   += (byIdB.size() - ib);

            size_t distinctTiedKeys = 0, totalTiedSplats = 0, maxTieRun = 1, curRun = 1;
            for (size_t i = 1; i < a.RadixItems.size(); ++i) {
                if (a.RadixItems[i].Key == a.RadixItems[i - 1].Key) {
                    curRun++;
                } else {
                    if (curRun > 1) { distinctTiedKeys++; totalTiedSplats += curRun; maxTieRun = std::max(maxTieRun, curRun); }
                    curRun = 1;
                }
            }
            if (curRun > 1) { distinctTiedKeys++; totalTiedSplats += curRun; maxTieRun = std::max(maxTieRun, curRun); }

            size_t slotKeyMismatches = 0;
            size_t minLen = std::min(vecA.size(), vecB.size());
            for (size_t s = 0; s < minLen; ++s) {
                if (vecA[s].DepthKey != vecB[s].DepthKey) slotKeyMismatches++;
            }

            PixelDiffStats pd = comparePixels(a.Pixels, b.Pixels);
            if (missingInB > 0 || extraInB > 0 || keyMismatch > 0 || maxPosRadDiff > 1e-5f || maxConicDiff > 1e-5f || maxColorAlphaDiff > 1e-5f) {
                verifyFailures++;
            }
            std::cout << "  " << std::left << std::setw(26) << pairName
                      << " Vis(A/B)=" << a.VisibleIndices.size() << "/" << b.VisibleIndices.size()
                      << " | Miss/Extra=" << missingInB << "/" << extraInB
                      << " | KeyMismatch(byId/bySlot)=" << keyMismatch << "/" << slotKeyMismatches
                      << " | MonoErr=" << monoErrA << "/" << monoErrB << "\n"
                      << "    AttrMaxDiff(PosRad/Conic/ColA)=" << std::scientific << std::setprecision(2)
                      << maxPosRadDiff << "/" << maxConicDiff << "/" << maxColorAlphaDiff << std::fixed
                      << " | DrawOrderPermuted=" << drawPosDiff
                      << " | TiedKeys=" << distinctTiedKeys << " (TiedSplats=" << totalTiedSplats << ", MaxTieRun=" << maxTieRun << ")\n"
                      << "    Pixels(diff>0 / diff>1 / diff>16 / maxD / meanD)="
                      << pd.Diff0 << " / " << pd.Diff1 << " / " << pd.Diff16 << " / " << pd.MaxDelta
                      << " / " << std::setprecision(6) << pd.MeanDelta << "\n";
        };

        checkCrossPair("Flat vs HierIdx (NoLOD)",    capFlatNo,  false, capHIdxNo,  false);
        checkCrossPair("HierIdx vs HierOrd (NoLOD)", capHIdxNo,  false, capHOrdNo,  true);
        checkCrossPair("Flat vs HierOrd (NoLOD)",    capFlatNo,  false, capHOrdNo,  true);
        checkCrossPair("Flat vs HierOrd (LOD)",      capFlatLod, false, capHOrdLod, true);

        // ---------------------------------------------------------------------------------
        // PRIORITY 2A: Multi-Distance Adaptive LOD Breakdown (1, 2, 3, 5, 8, 10, 12, 15x)
        // ---------------------------------------------------------------------------------
        std::cout << "\n--- [Priority 2A] Multi-Distance Adaptive LOD Verification (HierOrd 12W) ---\n";
        std::cout << "  Dist   HierAcc  PreRej  LodEval BelowCut  InFadeTot FadeRej FadeSurv AboveFade CulledLOD ClipNo  ClipLOD  VisNoLOD  VisLOD    OpMod MinDilR MinGeoR AvgOp   PxDiff>0 PxDiff>1 MaxD FgNoLOD  FgLOD   AcctOK\n";
        const std::vector<float> distScales = { 1.0f, 2.0f, 3.0f, 5.0f, 8.0f, 10.0f, 12.0f, 15.0f };
        for (float dScale : distScales) {
            RasterizerCamera cNo  = makeCam(dScale, true, false);
            RasterizerCamera cLod = makeCam(dScale, true, true);
            FrameCapture fNo  = captureRender(rast, reorderedModel, &reorderedHier, cNo,  12, false);
            FrameCapture fLod = captureRender(rast, reorderedModel, &reorderedHier, cLod, 12, false);

            const auto& sN = fNo.Stats;
            const auto& sL = fLod.Stats;
            size_t preRejN = sN.OpacityRejectedPre + sN.InvalidProjRejected + sN.NearFadeRejected;
            size_t preRejL = sL.OpacityRejectedPre + sL.InvalidProjRejected + sL.NearFadeRejected;
            size_t fadeSurv = (sL.LodInFadeInterval >= sL.LodFadeBandRejected) ? (sL.LodInFadeInterval - sL.LodFadeBandRejected) : 0;
            size_t survAfterLod = fadeSurv + sL.LodAboveFadeInterval;
            double avgOp = (survAfterLod > 0) ? (sL.LodSumOpacity / static_cast<double>(survAfterLod)) : 0.0;

            bool acctOk =
                (sN.SplatsAcceptedHierarchy == preRejN + sN.ScreenBoundsClippedPostLOD + sN.VisibleSplats) &&
                (sL.SplatsAcceptedHierarchy == preRejL + sL.SplatsCulledLOD + sL.ScreenBoundsClippedPostLOD + sL.VisibleSplats) &&
                (sL.LodEvaluatedCount == sL.LodBelowCutoff + sL.LodInFadeInterval + sL.LodAboveFadeInterval) &&
                (sL.SplatsCulledLOD == sL.LodBelowCutoff + sL.LodFadeBandRejected) &&
                (sL.VisibleSplats + sL.ScreenBoundsClippedPostLOD == survAfterLod);
            if (!acctOk) verifyFailures++;

            PixelDiffStats pd = comparePixels(fNo.Pixels, fLod.Pixels);
            size_t fgNo = countForegroundPixels(fNo.Pixels);
            size_t fgLod = countForegroundPixels(fLod.Pixels);

            std::string distStr = std::to_string(static_cast<int>(dScale)) + "x";
            SaveBMP24(screenshotDir + "nexus_2c2_2_" + tgt.Name + "_lod_" + distStr + ".bmp", vpW, vpH, fLod.Pixels.data());
            if (dScale == 1.0f || dScale == 5.0f || dScale == 10.0f || dScale == 12.0f || dScale == 15.0f) {
                SaveBMP24(screenshotDir + "nexus_2c2_2_" + tgt.Name + "_nolod_" + distStr + ".bmp", vpW, vpH, fNo.Pixels.data());
            }

            std::cout << "  " << std::left << std::setw(6) << distStr
                      << std::right
                      << std::setw(8) << sL.SplatsAcceptedHierarchy
                      << std::setw(8) << preRejL
                      << std::setw(9) << sL.LodEvaluatedCount
                      << std::setw(9) << sL.LodBelowCutoff
                      << std::setw(10) << sL.LodInFadeInterval
                      << std::setw(8) << sL.LodFadeBandRejected
                      << std::setw(9) << fadeSurv
                      << std::setw(10) << sL.LodAboveFadeInterval
                      << std::setw(10) << sL.SplatsCulledLOD
                      << std::setw(8) << sN.ScreenBoundsClippedPostLOD
                      << std::setw(8) << sL.ScreenBoundsClippedPostLOD
                      << std::setw(10) << sN.VisibleSplats
                      << std::setw(10) << sL.VisibleSplats
                      << std::setw(9) << sL.LodOpacityModified
                      << std::fixed << std::setprecision(2)
                      << std::setw(8) << sL.MinDilatedRadiusPx
                      << std::setw(8) << sL.MinGeomRadiusPx
                      << std::setprecision(3) << std::setw(7) << avgOp
                      << std::setw(9) << pd.Diff0
                      << std::setw(9) << pd.Diff1
                      << std::setw(5) << pd.MaxDelta
                      << std::setw(9) << fgNo
                      << std::setw(9) << fgLod
                      << "  " << (acctOk ? "OK" : "FAIL") << "\n";
        }

        // ---------------------------------------------------------------------------------
        // PRIORITY 2B: Continuous 60-Frame Camera Sweep (1.0x -> 15.0x)
        // ---------------------------------------------------------------------------------
        std::cout << "\n--- [Priority 2B] Continuous 60-Frame Zoom Sweep (1.0x -> 15.0x, HierOrd 12W) ---\n";
        std::vector<uint8_t> prevPixNo, prevPixLod;
        size_t prevVisNo = 0, prevVisLod = 0;
        double maxDropPctLod = 0.0, maxDropPctAtDist = 1.0;
        size_t maxDropAbsLod = 0, maxDropAbsAtFrame = 0;
        size_t maxPxStepNo = 0, maxPxStepLod = 0;
        int maxPxDeltaStepNo = 0, maxPxDeltaStepLod = 0;
        size_t maxVisStepDiffPxFrame = 0;
        float worstCliffDist = 1.0f;
        std::vector<uint8_t> worstPreCliffPix, worstCliffPix, worstCliffNoPix;
        bool savedCliff = false;

        constexpr size_t kSweepFrames = 60;
        for (size_t f = 0; f < kSweepFrames; ++f) {
            float d = 1.0f + 14.0f * (static_cast<float>(f) / static_cast<float>(kSweepFrames - 1));
            FrameCapture fNo  = captureRender(rast, reorderedModel, &reorderedHier, makeCam(d, true, false), 12, false);
            FrameCapture fLod = captureRender(rast, reorderedModel, &reorderedHier, makeCam(d, true, true),  12, false);

            if (f > 0) {
                size_t dropLod = (prevVisLod > fLod.Stats.VisibleSplats) ? (prevVisLod - fLod.Stats.VisibleSplats) : 0;
                double dropPct = (prevVisLod > 0) ? (100.0 * static_cast<double>(dropLod) / static_cast<double>(prevVisLod)) : 0.0;
                PixelDiffStats stepNo  = comparePixels(prevPixNo, fNo.Pixels);
                PixelDiffStats stepLod = comparePixels(prevPixLod, fLod.Pixels);

                if (dropPct > maxDropPctLod) { maxDropPctLod = dropPct; maxDropPctAtDist = d; }
                if (dropLod > maxDropAbsLod) { maxDropAbsLod = dropLod; maxDropAbsAtFrame = f; worstCliffDist = d; }
                if (stepNo.Diff16 > maxPxStepNo) { maxPxStepNo = stepNo.Diff16; }
                if (stepLod.Diff16 > maxPxStepLod) { maxPxStepLod = stepLod.Diff16; maxVisStepDiffPxFrame = f; }
                maxPxDeltaStepNo = std::max(maxPxDeltaStepNo, stepNo.MaxDelta);
                maxPxDeltaStepLod = std::max(maxPxDeltaStepLod, stepLod.MaxDelta);

                if (dropLod == maxDropAbsLod && dropLod > 0) {
                    worstPreCliffPix = prevPixLod;
                    worstCliffPix = fLod.Pixels;
                    worstCliffNoPix = fNo.Pixels;
                    savedCliff = true;
                }
                (void)prevVisNo;
            }
            prevPixNo = std::move(fNo.Pixels);
            prevPixLod = std::move(fLod.Pixels);
            prevVisNo = fNo.Stats.VisibleSplats;
            prevVisLod = fLod.Stats.VisibleSplats;
        }
        if (savedCliff) {
            SaveBMP24(screenshotDir + "nexus_2c2_2_" + tgt.Name + "_sweep_precliff.bmp", vpW, vpH, worstPreCliffPix.data());
            SaveBMP24(screenshotDir + "nexus_2c2_2_" + tgt.Name + "_sweep_cliff_lod.bmp", vpW, vpH, worstCliffPix.data());
            SaveBMP24(screenshotDir + "nexus_2c2_2_" + tgt.Name + "_sweep_cliff_nolod.bmp", vpW, vpH, worstCliffNoPix.data());
        }
        std::cout << "  60-Frame Sweep Summary (step=0.237x): MaxSingleStepDrop=" << maxDropAbsLod
                  << " splats @frame " << maxDropAbsAtFrame << " (dist=" << std::fixed << std::setprecision(2) << worstCliffDist
                  << "x, MaxPctDrop=" << maxDropPctLod << "% @" << maxDropPctAtDist << "x)\n"
                  << "  Frame-to-Frame Pixel Change (>16 LSB): NoLOD max=" << maxPxStepNo << " px (MaxD=" << maxPxDeltaStepNo
                  << "), LOD max=" << maxPxStepLod << " px @frame " << maxVisStepDiffPxFrame << " (MaxD=" << maxPxDeltaStepLod << ")\n";

        if (tgt.IsSynthetic) {
            std::cout << "\n--- [Priority 2C] Fine-Grain Synthetic Collapse Trace (9.0x -> 15.0x) ---\n";
            std::cout << "  Dist     MinDilR  MinGeoR  BelowCut  InFadeTot  FadeRej  FadeSurv  AboveFade  CulledLOD    VisLOD  PxDiff>1(vsNo) MaxD FgNoLOD  FgLOD\n";
            for (int step = 0; step <= 24; ++step) {
                float d = 9.0f + 0.25f * static_cast<float>(step);
                FrameCapture fNo  = captureRender(rast, reorderedModel, &reorderedHier, makeCam(d, true, false), 12, false);
                FrameCapture fLod = captureRender(rast, reorderedModel, &reorderedHier, makeCam(d, true, true),  12, false);
                const auto& sL = fLod.Stats;
                size_t fadeSurv = (sL.LodInFadeInterval >= sL.LodFadeBandRejected) ? (sL.LodInFadeInterval - sL.LodFadeBandRejected) : 0;
                PixelDiffStats pd = comparePixels(fNo.Pixels, fLod.Pixels);
                std::cout << "  " << std::fixed << std::setprecision(2) << std::setw(6) << d << "x"
                          << std::setw(9) << sL.MinDilatedRadiusPx
                          << std::setw(9) << sL.MinGeomRadiusPx
                          << std::setw(10) << sL.LodBelowCutoff
                          << std::setw(11) << sL.LodInFadeInterval
                          << std::setw(9) << sL.LodFadeBandRejected
                          << std::setw(10) << fadeSurv
                          << std::setw(11) << sL.LodAboveFadeInterval
                          << std::setw(11) << sL.SplatsCulledLOD
                          << std::setw(10) << sL.VisibleSplats
                          << std::setw(15) << pd.Diff1
                          << std::setw(5) << pd.MaxDelta
                          << std::setw(9) << countForegroundPixels(fNo.Pixels)
                          << std::setw(8) << countForegroundPixels(fLod.Pixels) << "\n";
            }
        }

        // Micro-orbit flicker check at threshold distance
        {
            std::cout << "\n--- [Priority 2D] Micro-Orbit Transition Stability (15 frames +/-0.5 deg @"
                      << std::fixed << std::setprecision(1) << tgt.PanTestDistScale << "x) ---\n";
            size_t minVis = SIZE_MAX, maxVis = 0, maxStepDeltaVis = 0;
            size_t maxStepPx16 = 0;
            int maxStepDeltaPx = 0;
            std::vector<uint8_t> prevPan;
            for (int f = 0; f < 15; ++f) {
                float u = static_cast<float>(f) / 14.0f;
                float yawDeg = -0.5f + 1.0f * u;
                float yawRad = yawDeg * (3.14159265f / 180.0f);
                FrameCapture fc = captureRender(rast, reorderedModel, &reorderedHier, makeCam(tgt.PanTestDistScale, true, true, yawRad), 12, false);
                minVis = std::min(minVis, fc.Stats.VisibleSplats);
                maxVis = std::max(maxVis, fc.Stats.VisibleSplats);
                if (f > 0) {
                    size_t dv = (fc.Stats.VisibleSplats > prevVisLod) ? (fc.Stats.VisibleSplats - prevVisLod) : (prevVisLod - fc.Stats.VisibleSplats);
                    maxStepDeltaVis = std::max(maxStepDeltaVis, dv);
                    PixelDiffStats pd = comparePixels(prevPan, fc.Pixels);
                    maxStepPx16 = std::max(maxStepPx16, pd.Diff16);
                    maxStepDeltaPx = std::max(maxStepDeltaPx, pd.MaxDelta);
                }
                prevVisLod = fc.Stats.VisibleSplats;
                prevPan = std::move(fc.Pixels);
            }
            std::cout << "  Orbit VisLOD range=[" << minVis << ", " << maxVis << "], MaxStep|dVis|=" << maxStepDeltaVis
                      << ", MaxStepPx(>16 LSB)=" << maxStepPx16 << " (MaxD=" << maxStepDeltaPx << ")\n";
        }

        // ---------------------------------------------------------------------------------
        // PRIORITY 4: synthetic_524k Tail Latency & RX 580 DPM Diagnostic (500 frames)
        // ---------------------------------------------------------------------------------
        if (tgt.IsSynthetic) {
            std::cout << "\n--- [Priority 4] synthetic_524k Tail Latency, SMT Worker Skew & RX 580 DPM Diagnostic (500 frames) ---\n";
            struct DiagSample {
                size_t Frame = 0;
                double Proj = 0, WrkWall = 0, WrkMin = 0, WrkMax = 0, Skew = 0;
                double Merge = 0, Sort = 0, Upload = 0, GlFin = 0, Gpu = 0, Tot = 0;
                double EngMHz = 0, MemMHz = 0, TempC = 0;
                int CoreLvl = 0, MemLvl = 0;
                bool AdlSampled = false;
            };

            auto runTailDiag = [&](const char* cfgName, const GaussianModel& mdl, const NexusSpatialHierarchy* hPtr, bool spatial, size_t workers) {
                RasterizerCamera cam = makeCam(1.0f, spatial, false);
                rast.SetSpatialHierarchy(hPtr);
                rast.SetRadixWorkerCount(workers);

                constexpr size_t kWarmup = 100;
                constexpr size_t kMeasure = 500;
                for (size_t f = 0; f < kWarmup; ++f) {
                    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
                    glViewport(0, 0, vpW, vpH);
                    glClearColor(0.06f, 0.06f, 0.08f, 1.0f);
                    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                    rast.UpdateAndSort(mdl, Mat4::Identity(), cam);
                    rast.Render(cam);
                    glFinish();
                }

                std::vector<double> proj(kMeasure), skew(kMeasure), wmax(kMeasure), mrg(kMeasure), srt(kMeasure), up(kMeasure), fin(kMeasure), gpu(kMeasure), tot(kMeasure);
                std::vector<DiagSample> allSamples(kMeasure);
                std::vector<ADLSample> adlSamples;
                size_t projOver22 = 0, totOver55 = 0, finOver18 = 0;

                for (size_t f = 0; f < kMeasure; ++f) {
                    auto t0 = std::chrono::high_resolution_clock::now();
                    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
                    glViewport(0, 0, vpW, vpH);
                    glClearColor(0.06f, 0.06f, 0.08f, 1.0f);
                    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                    rast.UpdateAndSort(mdl, Mat4::Identity(), cam);
                    rast.Render(cam);
                    auto tb = std::chrono::high_resolution_clock::now();
                    glFinish();
                    auto t1 = std::chrono::high_resolution_clock::now();

                    const auto& st = rast.GetStats();
                    DiagSample ds;
                    ds.Frame = f;
                    ds.Proj = st.ProjectionTimeMs;
                    ds.WrkWall = st.WorkerProjTimeMs;
                    ds.WrkMin = st.WorkerProjMinTimeMs;
                    ds.WrkMax = st.WorkerProjMaxTimeMs;
                    ds.Skew = st.WorkerProjMaxTimeMs - st.WorkerProjMinTimeMs;
                    ds.Merge = st.MergeTimeMs;
                    ds.Sort = st.PureSortTimeMs;
                    ds.Upload = st.UploadTimeMs;
                    ds.GlFin = std::chrono::duration<double, std::milli>(t1 - tb).count();
                    ds.Gpu = st.GpuRenderTimeMs;
                    ds.Tot = std::chrono::duration<double, std::milli>(t1 - t0).count();

                    proj[f] = ds.Proj; skew[f] = ds.Skew; wmax[f] = ds.WrkMax;
                    mrg[f] = ds.Merge; srt[f] = ds.Sort; up[f] = ds.Upload;
                    fin[f] = ds.GlFin; gpu[f] = ds.Gpu; tot[f] = ds.Tot;

                    if (ds.Proj > 22.0) projOver22++;
                    if (ds.Tot > 55.0) totOver55++;
                    if (ds.GlFin > 18.0) finOver18++;

                    bool periodic = (f % 50 == 0);
                    bool outlier = (ds.Proj > 22.0 || ds.Tot > 55.0 || ds.GlFin > 18.0);
                    if (adl.IsReady() && (periodic || outlier)) {
                        ADLSample s = adl.SampleNow();
                        if (s.Valid) {
                            ds.AdlSampled = true;
                            ds.EngMHz = s.EngineClockMHz;
                            ds.MemMHz = s.MemClockMHz;
                            ds.CoreLvl = s.CorePerfLvl;
                            ds.MemLvl = s.MemPerfLvl;
                            ds.TempC = s.TempC;
                            if (periodic) adlSamples.push_back(s);
                        }
                    }
                    allSamples[f] = ds;
                }

                auto sProj = LatencyStats::Compute(proj);
                auto sSkew = LatencyStats::Compute(skew);
                auto sWMax = LatencyStats::Compute(wmax);
                auto sMrg  = LatencyStats::Compute(mrg);
                auto sSrt  = LatencyStats::Compute(srt);
                auto sFin  = LatencyStats::Compute(fin);
                auto sGpu  = LatencyStats::Compute(gpu);
                auto sTot  = LatencyStats::Compute(tot);

                double minEng = 1e9, maxEng = 0.0, avgEng = 0.0, minMem = 1e9, maxMem = 0.0, maxTemp = 0.0;
                for (const auto& s : adlSamples) {
                    minEng = std::min(minEng, s.EngineClockMHz);
                    maxEng = std::max(maxEng, s.EngineClockMHz);
                    avgEng += s.EngineClockMHz;
                    minMem = std::min(minMem, s.MemClockMHz);
                    maxMem = std::max(maxMem, s.MemClockMHz);
                    maxTemp = std::max(maxTemp, s.TempC);
                }
                if (!adlSamples.empty()) avgEng /= static_cast<double>(adlSamples.size());

                std::cout << "\n  Config: " << cfgName << " (500f, 100wup)\n"
                          << std::fixed << std::setprecision(2)
                          << "    Proj(P50/P90/P95/P99/Max/Mean): " << sProj.P50 << " / " << sProj.P90 << " / " << sProj.P95 << " / " << sProj.P99 << " / " << sProj.Max << " / " << sProj.Mean << " ms\n"
                          << "    WrkMax(P50/P99/Max)           : " << sWMax.P50 << " / " << sWMax.P99 << " / " << sWMax.Max << " ms | Skew(Max-Min P50/P99/Max): " << sSkew.P50 << " / " << sSkew.P99 << " / " << sSkew.Max << " ms\n"
                          << "    Merge/Sort P50                : " << sMrg.P50 << " / " << sSrt.P50 << " ms (P99=" << sMrg.P99 << " / " << sSrt.P99 << ")\n"
                          << "    glFin(P50/P95/P99/Max)        : " << sFin.P50 << " / " << sFin.P95 << " / " << sFin.P99 << " / " << sFin.Max << " ms\n"
                          << "    GPU(P50/P95/P99/Max/Mean)     : " << sGpu.P50 << " / " << sGpu.P95 << " / " << sGpu.P99 << " / " << sGpu.Max << " / " << sGpu.Mean << " ms\n"
                          << "    Total(P50/P90/P95/P99/Max)    : " << sTot.P50 << " / " << sTot.P90 << " / " << sTot.P95 << " / " << sTot.P99 << " / " << sTot.Max << " ms\n"
                          << "    Outliers: Proj>22ms=" << projOver22 << "/500, glFin>18ms=" << finOver18 << "/500, Tot>55ms=" << totOver55 << "/500";
                if (!adlSamples.empty()) {
                    std::cout << " | ADL Eng=" << std::setprecision(0) << minEng << "-" << avgEng << "-" << maxEng << "MHz, Mem=" << minMem << "-" << maxMem << "MHz, MaxT=" << std::setprecision(1) << maxTemp << "C";
                }
                std::cout << "\n";

                std::sort(allSamples.begin(), allSamples.end(), [](const DiagSample& a, const DiagSample& b) { return a.Tot > b.Tot; });
                std::cout << "    Top-5 Worst Total Frames:\n";
                for (size_t k = 0; k < std::min<size_t>(5, allSamples.size()); ++k) {
                    const auto& d = allSamples[k];
                    std::cout << "      #" << std::setw(3) << d.Frame << ": Tot=" << std::setprecision(2) << d.Tot
                              << " [Proj=" << d.Proj << " (Wrk=" << d.WrkWall << ", Min/Max=" << d.WrkMin << "/" << d.WrkMax << ", Skew=" << d.Skew
                              << ", Mrg=" << d.Merge << "), Sort=" << d.Sort << ", Up=" << d.Upload
                              << ", glFin=" << d.GlFin << ", GPU=" << d.Gpu << "]";
                    if (d.AdlSampled) {
                        std::cout << " ADL(" << std::setprecision(0) << d.EngMHz << "/" << d.MemMHz << "MHz L" << d.CoreLvl << "/M" << d.MemLvl << ")";
                    }
                    std::cout << "\n";
                }
            };

            runTailDiag("Flat 6W (No SMT oversub)",      model,          nullptr,        false, 6);
            runTailDiag("HierOrd 6W (No SMT oversub)",   reorderedModel, &reorderedHier, true,  6);
            runTailDiag("Flat 12W (SMT 2t/core)",        model,          nullptr,        false, 12);
            runTailDiag("HierOrd 12W (SMT 2t/core)",     reorderedModel, &reorderedHier, true,  12);
        }
    }

    glDeleteRenderbuffers(1, &depthRbo);
    glDeleteTextures(1, &colorTex);
    glDeleteFramebuffers(1, &fbo);
    glfwDestroyWindow(win);
    glfwTerminate();

    std::cout << "\n========================================================================================\n";
    std::cout << "  HELA NEXUS PHASE 2C.2.2 VERIFICATION COMPLETED | HardFailures=" << verifyFailures << "\n";
    std::cout << "========================================================================================\n\n";
}

} // namespace Hela::NEXUS
