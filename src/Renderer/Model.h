#pragma once

#include <vector>
#include <string>
#include <memory>
#include <unordered_map>
#include <limits>
#include <glad/glad.h>
#include "../Math/HelaMath.h"
#include "Camera.h" // For AABB
#include "Texture.h"

struct ufbx_scene;
struct ufbx_anim;

namespace Hela {

struct ModelVertex {
    Vec3 Position;
    Vec3 Normal;
    Vec3 Color;
    Vec2 TexCoord;
    Vec3 Tangent;
};

struct SkinInfluence {
    uint32_t JointIndices[4] = {};
    float Weights[4] = {};
};

// Local-space skeletal pose: 10 floats per scene node (tx,ty,tz, qx,qy,qz,qw, sx,sy,sz).
// Poses are sampled per clip, blended in local bone space, then applied once per frame.
struct AnimPose {
    std::vector<float> Data;
    [[nodiscard]] bool Valid() const noexcept { return !Data.empty(); }
    [[nodiscard]] size_t NodeCount() const noexcept { return Data.size() / 10; }
};

struct SubmeshLOD {
    unsigned int VAO = 0;
    unsigned int EBO = 0;
    size_t IndexCount = 0;
    float TargetRatio = 1.0f;
};

struct Submesh {
    unsigned int VAO = 0;
    unsigned int VBO = 0;
    unsigned int EBO = 0;
    size_t IndexCount = 0;
    size_t VertexCount = 0;
    bool HasIndices = false;
    AABB Bounds;
    size_t FBXMeshIndex = std::numeric_limits<size_t>::max();
    unsigned int SkinInfluenceVBO = 0;
    unsigned int SkinMatrixTexture = 0;
    size_t SkinClusterCount = 0;
    std::vector<float> SkinMatrixData;
    std::vector<float> PrevSkinMatrixData;
    int MaterialIndex = 0;
    std::shared_ptr<Texture2D> AlbedoMap;
    std::shared_ptr<Texture2D> NormalMap;
    std::shared_ptr<Texture2D> ORMMap;

    // Multi-LOD Support (LOD 1, LOD 2, LOD 3)
    std::vector<SubmeshLOD> LODs;
};

class Model {
private:
    struct FBXAnimationSource {
        ufbx_scene* Scene = nullptr;
        std::string Name;
        float Height = 1.0f;
        std::vector<uint32_t> TargetToSourceNode; // target node index -> source node index (UINT32_MAX = none)
        bool HasDirectMapping = false;
        bool Flip180 = false;
        int TargetHipsNode = -1;
        int SourceHipsNode = -1;
        double HipsScaleRatio = 1.0;
        Vec3 SourceBindHipsWorldPos = {0.0f, 0.0f, 0.0f};
        std::vector<Quat> SourceBindWorldRot; // per source node (with Flip180 applied)
        std::vector<Quat> TargetBindWorldRot; // per target node
        AnimPose TargetBindPose;              // per target node local bind transform (from skin bind_to_world)
    };

    // Resolves a global clip index into (scene, anim, retarget source). Returns false if invalid.
    bool ResolveAnimation(size_t index, ufbx_anim*& outAnim, const FBXAnimationSource*& outSource) const;

    std::string m_FilePath;
    std::string m_Name;
    std::vector<Submesh> m_Submeshes;
    size_t m_TotalVertices = 0;
    size_t m_TotalTriangles = 0;
    AABB m_BoundingBox;
    bool m_Loaded = false;

    std::shared_ptr<Texture2D> m_AlbedoMap;
    std::shared_ptr<Texture2D> m_NormalMap;
    std::shared_ptr<Texture2D> m_RoughnessMap;
    bool m_HasCustomTextures = false;
    bool m_TexturesSearched = false;
    ufbx_scene* m_FBXScene = nullptr;
    bool m_HasFBXSkinning = false;
    bool m_IsEMMModel = false;
    bool m_FacesPositiveZ = false;
    std::vector<std::string> m_EMMBoneNames;
    std::vector<FBXAnimationSource> m_FBXAnimationSources;

    std::unordered_map<std::string, Mat4> m_EvaluatedNodeTransforms;
    std::vector<float> m_LastAppliedPoseData;

public:
    Model() = default;
    ~Model();

    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;

    bool LoadFromOBJ(const std::string& filepath);
    bool LoadFromGLTF(const std::string& filepath);
    bool LoadFromFBX(const std::string& filepath);
    bool LoadFromEMM(const std::string& filepath);
    bool UploadSkinningPalette(const std::vector<Mat4>& palette, const std::unordered_map<std::string, Mat4>* boneGlobals = nullptr);
    [[nodiscard]] bool IsEMMModel() const noexcept { return m_IsEMMModel; }
    bool AddFBXAnimationSource(const std::string& filepath);
    [[nodiscard]] size_t GetAnimationCount() const noexcept;
    [[nodiscard]] std::string GetAnimationName(size_t index) const;
    [[nodiscard]] bool HasSkeletalAnimation() const noexcept;
    void SnapshotPose();
    // Production animation pipeline (local-space sampling + blending)
    [[nodiscard]] double GetAnimationDuration(size_t index) const;
    bool SampleAnimationPose(size_t index, double timeSeconds, bool loop, AnimPose& out) const;
    static void BlendPoses(const AnimPose& a, const AnimPose& b, float weight, AnimPose& out);
    bool ApplyAnimationPose(const AnimPose& pose);
    // Cheap CPU-only forward kinematics: world-space node matrices for a local-space pose
    // (no scene evaluation or GPU upload; used by motion matching feature extraction).
    bool ComputeGlobalNodeTransforms(const AnimPose& pose, std::vector<Mat4>& outGlobals) const;
    bool UpdateAnimation(double timeSeconds, size_t animationIndex = 0, float blendWeight = 1.0f);
    void AutoDetectTextures();
    void BindCustomTextures() const;
    void Draw(unsigned int shaderProgram = 0, int lodLevel = -1) const;
    void DrawLOD(unsigned int shaderProgram, float distanceToCamera, float boundingRadius, bool isShadowPass = false) const;
    [[nodiscard]] int CalculateLOD(float distanceToCamera, float boundingRadius, bool isShadowPass = false) const;
    [[nodiscard]] size_t GetLODTriangleCount(int lodLevel) const;
    [[nodiscard]] int GetMaxLODLevel() const noexcept;
    void GenerateLODChain();

    void SetTextures(std::shared_ptr<Texture2D> albedo, std::shared_ptr<Texture2D> normal = nullptr, std::shared_ptr<Texture2D> roughness = nullptr) {
        m_AlbedoMap = albedo;
        m_NormalMap = normal;
        m_RoughnessMap = roughness;
        m_HasCustomTextures = (m_AlbedoMap != nullptr);
    }

    [[nodiscard]] bool HasCustomTextures() const noexcept {
        if (m_HasCustomTextures || m_AlbedoMap != nullptr) return true;
        for (const auto& sub : m_Submeshes) {
            if (sub.AlbedoMap != nullptr) return true;
        }
        return false;
    }
    [[nodiscard]] Texture2D* GetAlbedoMap() const noexcept {
        if (m_AlbedoMap) return m_AlbedoMap.get();
        for (const auto& sub : m_Submeshes) {
            if (sub.AlbedoMap) return sub.AlbedoMap.get();
        }
        return nullptr;
    }
    [[nodiscard]] Texture2D* GetNormalMap() const noexcept {
        if (m_NormalMap) return m_NormalMap.get();
        for (const auto& sub : m_Submeshes) {
            if (sub.NormalMap) return sub.NormalMap.get();
        }
        return nullptr;
    }
    [[nodiscard]] Texture2D* GetRoughnessMap() const noexcept {
        if (m_RoughnessMap) return m_RoughnessMap.get();
        for (const auto& sub : m_Submeshes) {
            if (sub.ORMMap) return sub.ORMMap.get();
        }
        return nullptr;
    }

    [[nodiscard]] bool IsLoaded() const noexcept { return m_Loaded; }
    [[nodiscard]] bool FacesPositiveZ() const noexcept { return m_FacesPositiveZ; }
    [[nodiscard]] const std::string& GetFilePath() const noexcept { return m_FilePath; }
    [[nodiscard]] const std::string& GetName() const noexcept { return m_Name; }
    [[nodiscard]] size_t GetVertexCount() const noexcept { return m_TotalVertices; }
    [[nodiscard]] size_t GetTriangleCount() const noexcept { return m_TotalTriangles; }
    [[nodiscard]] const AABB& GetBounds() const noexcept { return m_BoundingBox; }
    [[nodiscard]] const std::vector<Submesh>& GetSubmeshes() const noexcept { return m_Submeshes; }
    [[nodiscard]] bool GetBoneTransform(const std::string& name, Mat4& outTransform) const;
    [[nodiscard]] int FindNodeIndex(const std::string& name) const;
    [[nodiscard]] std::vector<std::string> GetBoneNames() const;
    static bool SetPoseNodeRotation(AnimPose& pose, int nodeIndex, const Quat& rot);
};

class ModelManager {
private:
    static inline std::unordered_map<std::string, std::shared_ptr<Model>> s_ModelCache;

public:
    static std::shared_ptr<Model> LoadStandaloneModel(const std::string& filepath);
    static std::shared_ptr<Model> GetOrLoadModel(const std::string& filepath);
    static void PreloadBuiltinModels();
    static const std::unordered_map<std::string, std::shared_ptr<Model>>& GetLoadedModels() { return s_ModelCache; }
    static void UnloadModel(const std::string& filepath) { s_ModelCache.erase(filepath); }
    static void Clear();
};

} // namespace Hela
