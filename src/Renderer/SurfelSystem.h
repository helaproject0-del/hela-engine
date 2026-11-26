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

// Binary magic identifier for .hsurf files: "HSURF01\0" (8 bytes)
constexpr uint64_t kHSurfMagic = 0x00314652555348ULL; // 'H','S','U','R','F','0','1','\0' in little endian

// High-density 2D Surface Element (Surfel) - oriented flat micro-disc with surface normal & PBR attributes
struct Surfel {
    Vec3 Position{0.0f, 0.0f, 0.0f};  // Local 3D position [12 bytes]
    Vec3 Normal{0.0f, 1.0f, 0.0f};    // Surface orientation normal vector [12 bytes]
    float Radius = 0.035f;            // Disc radius in meters [4 bytes]
    uint32_t Color = 0xFFFFFFFF;      // Packed Albedo RGBA8 [4 bytes]
    uint8_t Roughness = 180;          // PBR surface microfacet roughness (0..255) [1 byte]
    uint8_t Metallic = 0;             // PBR metallic response (0..255) [1 byte]
    uint8_t AO = 255;                 // Baked ambient occlusion (0..255) [1 byte]
    uint8_t Flags = 0;                // Reserved / semantic flags [1 byte]
};
static_assert(sizeof(Surfel) == 36, "Surfel struct must be exactly 36 bytes for cache-line alignment");

// Per-instance GPU payload streamed to instanced disc shader
struct SurfelInstanceData {
    Vec4 WorldPosRadius;  // x, y, z = World Position, w = Radius
    Vec4 NormalRough;     // x, y, z = World Normal, w = Roughness (0.0..1.0)
    Vec4 ColorMetalAO;    // x, y, z = Albedo RGB (Linear), w = Metallic (0.0..1.0)
};

class SurfelModel {
public:
    std::string FilePath;
    std::vector<Surfel> Surfels;

    Vec3 BoundingBoxMin{ 1e9f,  1e9f,  1e9f};
    Vec3 BoundingBoxMax{-1e9f, -1e9f, -1e9f};
    Vec3 Center{0.0f, 0.0f, 0.0f};
    float GroundHeight = 0.0f;
    bool Loaded = false;

    [[nodiscard]] size_t Count() const noexcept { return Surfels.size(); }
    [[nodiscard]] bool IsEmpty() const noexcept { return Surfels.empty(); }

    bool LoadFromHSurf(const std::string& path);
    bool SaveToHSurf(const std::string& path) const;
    void GenerateProceduralRock(size_t count = 6000);
    void ComputeBounds();
};

class SurfelSystem {
public:
    SurfelSystem() = default;
    ~SurfelSystem();

    bool Initialize();
    void Shutdown();

    // Cache and retrieve surfel models
    std::shared_ptr<SurfelModel> GetOrLoadModel(const std::string& path);
    void InvalidateCache(const std::string& path = "");

    // Culling, scale & instance streaming
    void UpdateInstances(const std::shared_ptr<SurfelModel>& model,
                         const Mat4& worldTransform,
                         const Mat4& viewMatrix,
                         const Mat4& projMatrix,
                         float scale = 1.0f,
                         float radiusMultiplier = 1.0f);

    // Draw instanced micro-discs into G-Buffer / scene with direct Depth write
    void Render(int viewportW, int viewportH,
                const Mat4& viewMatrix,
                const Mat4& projMatrix,
                const Vec3& camPos,
                const Vec3& sunDir,
                const Vec3& sunColor);

    // Synchronize or create Jolt physics collision hull under the surfel object
    void SyncPhysicsCollider(PhysicsEngine* physics, uint32_t entityID,
                             const std::shared_ptr<SurfelModel>& model,
                             const Mat4& worldTransform, float heightOffset = 0.0f);

    [[nodiscard]] size_t GetVisibleSurfelCount() const noexcept { return m_VisibleCount; }
    [[nodiscard]] size_t GetTotalSurfelCount() const noexcept { return m_TotalSurfels; }
    [[nodiscard]] const std::vector<SurfelInstanceData>& GetInstances() const noexcept { return m_InstanceBuffer; }

private:
    void InitGLBuffers();
    bool CompileShaders();

    std::unordered_map<std::string, std::shared_ptr<SurfelModel>> m_ModelCache;

    unsigned int m_QuadVAO = 0;
    unsigned int m_QuadVBO = 0;
    unsigned int m_InstanceVBO = 0;
    unsigned int m_Program = 0;

    int m_LocView = -1;
    int m_LocProj = -1;
    int m_LocCamPos = -1;
    int m_LocSunDir = -1;
    int m_LocSunCol = -1;

    std::vector<SurfelInstanceData> m_InstanceBuffer;
    size_t m_VisibleCount = 0;
    size_t m_TotalSurfels = 0;
    bool m_Initialized = false;
};

} // namespace Hela
