#pragma once

#include <vector>
#include <string>
#include <memory>
#include <future>
#include <unordered_map>
#include <limits>
#include <cstddef>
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
    float TangentSign = 1.0f;
    Vec3 SmoothNormal = Vec3(0.0f, 1.0f, 0.0f);
};
static_assert(offsetof(ModelVertex, TangentSign) == offsetof(ModelVertex, Tangent) + 3 * sizeof(float),
              "ModelVertex::Tangent + TangentSign must be contiguous float[4]");
static_assert(sizeof(ModelVertex) == sizeof(float) * 18,
              "ModelVertex must match 18 packed floats for binary .hmesh serialization");

enum class MaterialAlphaMode : uint8_t {
    Opaque = 0,
    Mask = 1,
    Blend = 2
};

enum class SubmeshRole : uint8_t {
    Default = 0,
    Skin,
    Face,
    Eye,
    Hair,
    Clothing
};

enum class OutlineWidthMode : uint8_t {
    None = 0,
    WorldCoordinates = 1,
    ScreenCoordinates = 2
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
    std::vector<uint32_t> Indices;
    mutable unsigned int BoundInstanceVBO = 0;
};

// Sparse morph target (blendshape) delta for one submesh. Deltas are relative to MorphBaseVertices
// and already include the import node transform. NormalDeltas is empty when the target has no normals.
struct MorphTargetDelta {
    uint32_t TargetIndex = 0; // index into Model::GetMorphTargetNames()
    std::vector<Vec3> PositionDeltas;
    std::vector<Vec3> NormalDeltas;
};

struct Submesh {
    unsigned int VAO = 0;
    unsigned int VBO = 0;
    unsigned int EBO = 0;
    mutable unsigned int BoundInstanceVBO = 0;
    size_t IndexCount = 0;
    size_t VertexCount = 0;
    bool HasIndices = false;
    AABB Bounds;
    std::vector<Vec3> CollisionPositions;
    std::vector<uint32_t> CollisionIndices;
    size_t FBXMeshIndex = std::numeric_limits<size_t>::max();
    unsigned int SkinInfluenceVBO = 0;
    unsigned int SkinMatrixTexture = 0;
    size_t SkinClusterCount = 0;
    std::vector<float> SkinMatrixData;
    std::vector<float> PrevSkinMatrixData;
    int MaterialIndex = 0;
    bool DoubleSided = false;
    bool HasAlphaCutout = false;
    MaterialAlphaMode AlphaMode = MaterialAlphaMode::Opaque;
    float AlphaCutoff = 0.5f;
    Vec4 BaseColorFactor{1.0f, 1.0f, 1.0f, 1.0f};
    float MetallicFactor = 0.0f;
    float RoughnessFactor = 1.0f;
    Vec3 EmissiveFactor{0.0f, 0.0f, 0.0f};
    bool HasPackedORM = false;
    bool IsFoliage = false;
    float SSSStrength = 0.0f;
    float ClearCoat = 0.0f;
    float ClearCoatRoughness = 0.1f;
    std::shared_ptr<Texture2D> AlbedoMap;
    std::shared_ptr<Texture2D> NormalMap;
    std::shared_ptr<Texture2D> ORMMap;
    std::shared_ptr<Texture2D> OcclusionMap;
    std::shared_ptr<Texture2D> EmissiveMap;
    std::string CachedAlbedoPath;
    std::string CachedNormalPath;
    std::string CachedORMPath;
    std::string CachedOcclusionPath;
    std::string CachedEmissivePath;

    // VRM MToon & Anime Cel Shading Metadata
    SubmeshRole Role = SubmeshRole::Default;
    OutlineWidthMode OutlineMode = OutlineWidthMode::None;
    int RenderQueueOffset = 0;
    bool IsMToon = false;
    Vec3 ShadeColorFactor{1.0f, 1.0f, 1.0f};
    float ShadingShiftFactor = 0.0f;
    float ShadingToonyFactor = 0.9f;
    Vec3 RimColorFactor{0.0f, 0.0f, 0.0f};
    float RimFresnelPower = 1.0f;
    float RimLightingMixFactor = 1.0f;
    float RimLiftFactor = 0.0f;
    Vec3 MatcapFactor{0.0f, 0.0f, 0.0f};
    float GiEqualizationFactor = 0.9f;
    float OutlineWidthFactor = 0.0f;
    Vec3 OutlineColorFactor{0.0f, 0.0f, 0.0f};
    float OutlineLightingMixFactor = 1.0f;
    std::shared_ptr<Texture2D> ShadeMap;
    std::shared_ptr<Texture2D> MatcapMap;
    std::shared_ptr<Texture2D> OutlineWidthMap;
    std::string CachedShadePath;
    std::string CachedMatcapPath;
    std::string CachedOutlineWidthPath;

    // Multi-LOD Support (LOD 1, LOD 2, LOD 3)
    std::vector<SubmeshLOD> LODs;

    // CPU Geometry Mirrors shared cleanly with DirectX 12 RHI (positions, UVs, tangents, indices, skin weights)
    std::vector<ModelVertex> CPUBuffers_Vertices;
    std::vector<uint32_t> CPUBuffers_Indices;
    std::vector<SkinInfluence> CPUBuffers_SkinInfluences;

    // Morph targets: unmorphed base vertices plus per-target deltas. Empty when the submesh has no morphs.
    std::vector<ModelVertex> MorphBaseVertices;
    std::vector<MorphTargetDelta> MorphDeltas;
    uint32_t MorphVersion = 0; // bumped whenever CPUBuffers_Vertices is re-blended
};

struct VrmFootLockContext {
    Vec3  RootWorldPos{0.0f, 0.0f, 0.0f};
    float RootYawRad = 0.0f;
    float WorldScale = 1.0f;
    float BoundsMinY = 0.0f;
    float DeltaTime  = 0.016f;
    bool  IsGrounded = true;
    bool  LeftPlantedHint  = false;
    bool  RightPlantedHint = false;
    float LeftGroundY  = 0.0f;
    float RightGroundY = 0.0f;
    bool  Reset = false;
};

struct VrmFootLockState {
    Vec3  PinnedWorldPos{0.0f, 0.0f, 0.0f};
    Vec3  PrevFkWorldPos{0.0f, 0.0f, 0.0f};
    bool  HasPrev = false;
    bool  Locked = false;
    float LockWeight = 0.0f;
};

struct VrmSpringCollider {
    int   NodeIndex = -1;
    Vec3  Offset{0.0f, 0.0f, 0.0f};
    Vec3  TailOffset{0.0f, 0.0f, 0.0f};
    float Radius = 0.05f;
    bool  IsCapsule = false;
};

struct VrmSpringJoint {
    int   NodeIndex = -1;
    int   ChildNodeIndex = -1;
    float HitRadius = 0.015f;
    float Stiffness = 0.7f;
    float DragForce = 0.4f;
    float GravityPower = 0.2f;
    Vec3  GravityDir{0.0f, -1.0f, 0.0f};
    float BoneLength = 0.05f;
    Vec3  CurrTailWorld{0.0f, 0.0f, 0.0f};
    Vec3  PrevTailWorld{0.0f, 0.0f, 0.0f};
    bool  Initialized = false;
};

struct VrmSpringChain {
    std::string Name;
    enum class Kind : uint8_t { Generic = 0, Hair, Skirt, Tail, Bust } KindType = Kind::Generic;
    std::vector<VrmSpringJoint> Joints;
    std::vector<int> ColliderIndices;
    float MaxAngleRad = 0.65f;
    float WindScale = 0.03f;
    float PhaseOffset = 0.0f;
};

class Model {
    friend class ModelManager;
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
    std::vector<std::string> m_MorphTargetNames;
    std::vector<float> m_MorphWeights;
    bool m_MorphDirty = false;
    bool m_Loaded = false;

    std::shared_ptr<Texture2D> m_AlbedoMap;
    std::shared_ptr<Texture2D> m_NormalMap;
    std::shared_ptr<Texture2D> m_RoughnessMap;
    std::string m_CachedAlbedoPath;
    std::string m_CachedNormalPath;
    std::string m_CachedORMPath;
    bool m_HasCustomTextures = false;
    bool m_TexturesSearched = false;
    ufbx_scene* m_FBXScene = nullptr;
    bool m_HasFBXSkinning = false;
    bool m_IsEMMModel = false;
    bool m_IsVRMModel = false;
    bool m_FacesPositiveZ = false;
    std::vector<std::string> m_EMMBoneNames;
    std::vector<FBXAnimationSource> m_FBXAnimationSources;

    enum class VrmRetargetRole : uint8_t {
        Generic = 0,
        UpperLegL,
        UpperLegR,
        LowerLegL,
        LowerLegR,
        FootL,
        FootR,
        UpperArmL,
        UpperArmR,
        SkirtLeg,
        CoatSkirt
    };
    struct VrmSkeletonNode {
        std::string Name;
        int Parent = -1;
        Vec3 BindLocalPos{0.0f, 0.0f, 0.0f};
        Quat BindLocalRot = Quat::Identity();
        Vec3 BindLocalScale{1.0f, 1.0f, 1.0f};
        Vec3 BindWorldPos{0.0f, 0.0f, 0.0f};
        Quat BindWorldRot = Quat::Identity();
        Vec3 BindOffsetFromParent{0.0f, 0.0f, 0.0f};
        Quat BindRelRotFromParent = Quat::Identity();
        Vec3 BindOffsetFromHips{0.0f, 0.0f, 0.0f};
        Quat BindRelRotFromHips = Quat::Identity();
        std::string MappedMannyBone;
        Quat BindAlignFix = Quat::Identity();
        VrmRetargetRole Role = VrmRetargetRole::Generic;
        bool IsFingerProxOrMid = false;
        bool IsLeftFinger = false;
    };
    struct VrmSkinBinding {
        int MeshNodeIndex = -1;
        std::vector<int> JointNodeIndices;
        std::vector<Mat4> InverseBindMatrices;
    };
    std::vector<VrmSkeletonNode> m_VrmNodes;
    std::vector<int> m_VrmNodeOrder;
    std::vector<VrmSkinBinding> m_VrmSkins;
    std::vector<int> m_VrmSubmeshSkin;
    int m_VrmHipsNode = -1;
    int m_VrmLegHip[2]  = {-1, -1};
    int m_VrmLegKnee[2] = {-1, -1};
    int m_VrmLegFoot[2] = {-1, -1};
    int m_VrmLegToe[2]  = {-1, -1};
    int m_VrmArmUpper[2] = {-1, -1};
    int m_VrmArmLower[2] = {-1, -1};
    int m_VrmArmHand[2]  = {-1, -1};
    bool m_VrmHasBellSkirt = false;
    float m_VrmLegLength = 0.0f;
    VrmFootLockState m_VrmFootState[2]{};
    float m_VrmPelvisDropSmooth = 0.0f;
    std::vector<VrmSpringCollider> m_VrmSpringColliders;
    std::vector<VrmSpringChain> m_VrmSpringChains;
    float m_VrmSpringClock = 0.0f;
    Vec3  m_VrmPrevRootWorldPos{0.0f, 0.0f, 0.0f};
    bool  m_VrmHasPrevRoot = false;
    std::vector<std::string> m_VrmBoneNames;

    std::unordered_map<std::string, Mat4> m_EvaluatedNodeTransforms;
    std::vector<float> m_LastAppliedPoseData;

    bool RetargetVrmFromBoneGlobals(const std::unordered_map<std::string, Mat4>* boneGlobals,
                                    const std::unordered_map<std::string, Mat4>* refBoneGlobals,
                                    const VrmFootLockContext* footLockCtx = nullptr);

public:
    Model() = default;
    ~Model();

    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;

    bool LoadFromOBJ(const std::string& filepath);
    bool LoadFromGLTF(const std::string& filepath);
    bool LoadFromFBX(const std::string& filepath);
    bool LoadFromEMM(const std::string& filepath);
    bool SaveToHMesh(const std::string& hmeshPath, uint64_t srcSize = 0, int64_t srcMtime = 0) const;
    bool LoadFromHMesh(const std::string& hmeshPath, uint64_t expectedSrcSize = 0, int64_t expectedSrcMtime = 0, bool ignoreStamp = false);
    void FinalizeGLResources();
    bool UploadSkinningPalette(const std::vector<Mat4>& palette,
                               const std::unordered_map<std::string, Mat4>* boneGlobals = nullptr,
                               const std::unordered_map<std::string, Mat4>* refBoneGlobals = nullptr,
                               const VrmFootLockContext* footLockCtx = nullptr);
    [[nodiscard]] bool IsEMMModel() const noexcept { return m_IsEMMModel; }
    [[nodiscard]] bool IsVRMModel() const noexcept { return m_IsVRMModel; }
    // Bind-pose hips height (model space) of a VRM; 0 if unavailable. Used to match root-motion stride to leg length.
    [[nodiscard]] float GetVrmHipsBindHeight() const noexcept {
        return (m_IsVRMModel && m_VrmHipsNode >= 0 && static_cast<size_t>(m_VrmHipsNode) < m_VrmNodes.size())
            ? m_VrmNodes[m_VrmHipsNode].BindWorldPos.y : 0.0f;
    }
    // Bind-pose leg chain length (thigh + shin in raw VRM model space); 0 if unavailable.
    [[nodiscard]] float GetVrmLegLength() const noexcept { return m_VrmLegLength; }
    [[nodiscard]] size_t GetVrmSpringChainCount() const noexcept { return m_VrmSpringChains.size(); }
    [[nodiscard]] size_t GetVrmSpringColliderCount() const noexcept { return m_VrmSpringColliders.size(); }
    [[nodiscard]] bool SupportsMotoricaRetarget() const noexcept {
        return m_IsEMMModel || (m_IsVRMModel && m_VrmHipsNode >= 0 && !m_VrmSkins.empty());
    }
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
    void Draw(unsigned int shaderProgram = 0, int lodLevel = -1, bool preserveExternalTextures = false) const;
    size_t DrawInstanced(unsigned int shaderProgram, int lodLevel, bool preserveExternalTextures,
                         unsigned int instanceVBO, const std::vector<Mat4>& transforms,
                         size_t maxInstancesPerBatch = 2048) const;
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
    [[nodiscard]] bool HasAlphaCutout() const noexcept {
        if (m_AlbedoMap && m_AlbedoMap->HasAlphaCutout()) return true;
        for (const auto& sub : m_Submeshes) {
            if (sub.HasAlphaCutout || (sub.AlphaMode != MaterialAlphaMode::Blend && sub.AlbedoMap && sub.AlbedoMap->HasAlphaCutout())) return true;
        }
        return false;
    }
    [[nodiscard]] bool IsFoliage() const noexcept {
        for (const auto& sub : m_Submeshes) {
            if (sub.IsFoliage) return true;
        }
        return false;
    }
    [[nodiscard]] float GetSSSStrength() const noexcept {
        float maxSSS = 0.0f;
        for (const auto& sub : m_Submeshes) {
            if (sub.SSSStrength > maxSSS) maxSSS = sub.SSSStrength;
        }
        return maxSSS;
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
    [[nodiscard]] Texture2D* GetOcclusionMap() const noexcept {
        for (const auto& sub : m_Submeshes) {
            if (sub.OcclusionMap) return sub.OcclusionMap.get();
        }
        return nullptr;
    }
    [[nodiscard]] Texture2D* GetEmissiveMap() const noexcept {
        for (const auto& sub : m_Submeshes) {
            if (sub.EmissiveMap) return sub.EmissiveMap.get();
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
    [[nodiscard]] const std::vector<std::string>& GetMorphTargetNames() const noexcept { return m_MorphTargetNames; }
    [[nodiscard]] const std::vector<float>& GetMorphWeights() const noexcept { return m_MorphWeights; }
    [[nodiscard]] int FindMorphTarget(const std::string& name) const;
    // Sets a morph weight (unclamped, as glTF allows). Returns false for an unknown index or non-finite value.
    bool SetMorphWeight(size_t index, float weight);
    // Re-blends morphed submeshes after weight changes and re-uploads their GL vertex buffers.
    // Call after SetMorphWeight: the Vulkan path rebuilds morphed vertex buffers from CPU data
    // only when Submesh::MorphVersion changes, which happens here. Returns true when any submesh was updated.
    bool UpdateMorphTargets();
    [[nodiscard]] bool GetBoneTransform(const std::string& name, Mat4& outTransform) const;
    [[nodiscard]] bool GetRightHandWeaponMatrix(Mat4& outMatrix) const;
    [[nodiscard]] int FindNodeIndex(const std::string& name) const;
    [[nodiscard]] int GetNodeCount() const noexcept;
    [[nodiscard]] int GetNodeParentIndex(int nodeIndex) const noexcept;
    [[nodiscard]] const char* GetNodeName(int nodeIndex) const noexcept;
    [[nodiscard]] std::vector<std::string> GetBoneNames() const;
    static void ComputeSmoothNormals(std::vector<ModelVertex>& vertices, const std::vector<uint32_t>& indices);

    struct Vrm0xMaterialProps {
        bool IsMToon = false;
        int RenderQueue = 2000;
        int BlendMode = -1; // -1=unset, 0=Opaque, 1=Cutout, 2=Transparent, 3=TransparentWithZWrite
        int CullMode = -1;  // -1=unset, 0=Off, 1=Front, 2=Back
        Vec4 Color{1.0f, 1.0f, 1.0f, 1.0f};
        bool HasColor = false;
        Vec3 ShadeColor{1.0f, 1.0f, 1.0f};
        bool HasShadeColor = false;
        Vec3 RimColor{0.0f, 0.0f, 0.0f};
        bool HasRimColor = false;
        Vec3 OutlineColor{0.0f, 0.0f, 0.0f};
        bool HasOutlineColor = false;
        float Cutoff = -1.0f;
        float ShadingShiftFactor = 0.0f;
        float ShadingToonyFactor = 0.9f;
        float RimFresnelPower = 1.0f;
        float RimLightingMix = 1.0f;
        float RimLift = 0.0f;
        OutlineWidthMode OutlineMode = OutlineWidthMode::None;
        float OutlineWidthFactor = 0.0f;
        float OutlineLightingMix = 1.0f;
        float GiEqualizationFactor = 0.9f;
        int ShadeTextureIndex = -1;
        int MatcapTextureIndex = -1;
        int OutlineWidthTextureIndex = -1;
    };
    static bool ParseVrm0xMaterialPropertiesJson(const std::string& vrmJson, std::vector<Vrm0xMaterialProps>& outProps);
    static void ApplyVrm0xMaterialPropsToSubmesh(const Vrm0xMaterialProps& props, Submesh& sub);
    static SubmeshRole ClassifySubmeshRole(const std::string& matNameLower) noexcept;

    static bool SetPoseNodeRotation(AnimPose& pose, int nodeIndex, const Quat& rot);
    static bool SetPoseNodeTranslation(AnimPose& pose, int nodeIndex, const Vec3& pos);
    [[nodiscard]] static Quat GetPoseNodeRotation(const AnimPose& pose, int nodeIndex) noexcept;
    [[nodiscard]] static Vec3 GetPoseNodeTranslation(const AnimPose& pose, int nodeIndex) noexcept;
};

class ModelManager {
private:
    static inline std::unordered_map<std::string, std::shared_ptr<Model>> s_ModelCache;

public:
    static std::string GetCookedHMeshPath(const std::string& filepath);
    static std::shared_ptr<Model> LoadStandaloneModel(const std::string& filepath);
    static std::future<std::shared_ptr<Model>> RequestModelAsync(const std::string& filepath);
    static std::shared_ptr<Model> GetOrLoadModel(const std::string& filepath);
    static void PreloadBuiltinModels();
    static const std::unordered_map<std::string, std::shared_ptr<Model>>& GetLoadedModels() { return s_ModelCache; }
    static void UnloadModel(const std::string& filepath) { s_ModelCache.erase(filepath); }
    // Drops cached models that are no longer referenced outside the cache.
    // Returns the number of purged cache entries.
    static size_t PurgeUnused();
    [[nodiscard]] static size_t GetCacheSize();
    static void Clear();
};

} // namespace Hela
