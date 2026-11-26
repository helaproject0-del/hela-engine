#pragma once

#include <vector>
#include <string>
#include <memory>
#include <unordered_map>
#include <glad/glad.h>
#include "../Math/HelaMath.h"
#include "Camera.h"

namespace Hela {

class PhysicsEngine;

struct RawGaussian {
    Vec3 Position;
    Vec3 Scale = {0.1f, 0.1f, 0.1f};
    Quat Rotation = Quat::Identity();
    float Opacity = 1.0f; // [0..1]
    Vec3 Color = {1.0f, 1.0f, 1.0f}; // RGB [0..1]
};

// 3D Covariance Matrix (symmetric 3x3: xx, xy, xz, yy, yz, zz)
struct Covariance3D {
    float c00 = 0.01f;
    float c01 = 0.0f;
    float c02 = 0.0f;
    float c11 = 0.01f;
    float c12 = 0.0f;
    float c22 = 0.01f;
};

// Per-instance GPU data sent to instanced quad shader
struct SplatInstanceData {
    Vec4 ScreenPosRadius; // x: screenX, y: screenY, z: ndcDepth [-1..1], w: radius in pixels
    Vec4 Conic;           // x: A, y: B, z: C of conic inverse matrix, w: unused/padding
    Vec4 ColorAlpha;      // x: R, y: G, z: B, w: Alpha
};

class GaussianSplatModel {
public:
    std::string FilePath;
    std::vector<RawGaussian> Gaussians;
    std::vector<Covariance3D> Covariances;

    Vec3 BoundingBoxMin = { 1e9f,  1e9f,  1e9f};
    Vec3 BoundingBoxMax = {-1e9f, -1e9f, -1e9f};
    float GroundHeight = 0.0f;

    bool LoadFromPLY(const std::string& path);
    void GenerateProceduralDemoScene(size_t count = 4000);
    void ComputeCovariances();
};

class GaussianSplatSystem {
public:
    GaussianSplatSystem() = default;
    ~GaussianSplatSystem();

    bool Initialize();
    void Shutdown();

    // Cache and retrieve splat models
    std::shared_ptr<GaussianSplatModel> GetOrLoadModel(const std::string& path);
    void InvalidateCache(const std::string& path = "");

    // Update, culling, EWA screen projection & depth sorting
    void UpdateAndSort(const std::shared_ptr<GaussianSplatModel>& model,
                      const Mat4& worldTransform,
                      const Mat4& viewMatrix,
                      const Mat4& projMatrix,
                      int viewportW, int viewportH,
                      float splatScale = 1.0f,
                      float alphaCutoff = 0.005f);

    // Render sorted splats with depth test (occlusion with character/meshes)
    void Render(int viewportW, int viewportH);

    // Synchronize or create invisible Jolt physics floor under the scanned world
    void SyncPhysicsFloor(PhysicsEngine* physics, uint32_t entityID,
                          const std::shared_ptr<GaussianSplatModel>& model,
                          const Mat4& worldTransform, float heightOffset = 0.0f);

    [[nodiscard]] size_t GetVisibleSplatCount() const noexcept { return m_VisibleCount; }
    [[nodiscard]] size_t GetTotalSplatCount() const noexcept { return m_TotalSplats; }
    [[nodiscard]] const std::vector<SplatInstanceData>& GetSortedInstances() const noexcept { return m_InstanceBuffer; }

private:
    void InitGLBuffers();
    bool CompileShaders();

    unsigned int m_VAO = 0;
    unsigned int m_QuadVBO = 0;
    unsigned int m_InstanceVBO = 0;
    unsigned int m_ShaderProgram = 0;

    int m_LocViewportSize = -1;

    size_t m_VisibleCount = 0;
    size_t m_TotalSplats = 0;

    std::vector<SplatInstanceData> m_InstanceBuffer;
    std::unordered_map<std::string, std::shared_ptr<GaussianSplatModel>> m_ModelCache;
};

} // namespace Hela
