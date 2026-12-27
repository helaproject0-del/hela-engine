#pragma once

#include <unordered_map>

#include <glad/glad.h>
#include <memory>
#include <string>
#include <vector>
#include "../Math/HelaMath.h"
#include "../Core/MemoryArena.h"
#include "Camera.h"
#include "Texture.h"
#include "Skybox.h"
#include "ParticleSystem.h"
#include "Foliage.h"
#include "Character.h"
#include "SpellSystem.h"
#include "Model.h"
#include "PostProcessing.h"
#include "Water.h"
#include "Terrain.h"
#include "../Physics/PhysicsEngine.h"
#include "../Animation/AnimationSystem.h"
#include "../Animation/MotionMatching.h"
#include "../AI/Navigation.h"
#include "../VR/VRSystem.h"
#include "FSRSystem.h"
#include "GaussianSplatting.h"
#include "SurfelSystem.h"
#include "../NEXUS/Representations/Gaussian/GaussianMath.h"
#include "../NEXUS/Representations/Spatial/NexusSpatialHierarchy.h"
#include "../NEXUS/Renderer/OpenGL/GLGaussianRasterizer.h"
#include "../NEXUS/Serialization/PLYImporter.h"

namespace Hela {

class Scene;
struct EntityRecord;
class GameplayManager;
class CombatSystem;
class RogueGuardian;
class BattleRoyaleSystem;
class SurvivalSystem;
using TheLastOfUsSystem = SurvivalSystem;

struct Vertex3D {
    Vec3 Position;
    Vec3 Normal;
    Vec3 Color;
    Vec2 TexCoord;
    Vec3 Tangent;
};

struct PointLight {
    Vec3 Position;
    Vec3 Color;
    float Intensity = 1.0f;
    float Radius = 15.0f;
    Vec3 Direction = {0.0f, -1.0f, 0.0f};
    float InnerCos = 1.0f;
    float OuterCos = -1.0f;
    float IsSpot = 0.0f;
};

enum class ViewportViewMode : int {
    Lit = 0,
    Unlit = 1,
    Wireframe = 2,
    DetailLighting = 3,
    PlayerCollision = 4
};

enum class InteractionTarget {
    None = 0,
    BrazierNW,
    BrazierNE,
    BrazierSW,
    BrazierSE,
    CyberRelic,
    SceneEntity
};

enum class WeatherType {
    Clear = 0,
    Overcast = 1,
    Rain = 2,
    Storm = 3,
    Snow = 4
};

struct InteractionInfo {
    bool CanInteract = false;
    InteractionTarget Target = InteractionTarget::None;
    int TargetIndex = -1; // 0..3 for braziers
    uint32_t EntityID = 0; // Active SceneEntity ID
    std::string ActionPrompt;
    std::string TargetName;
};

class Renderer3D {
private:
    // Mesh Buffers
    unsigned int m_CubeVAO = 0;
    unsigned int m_CubeVBO = 0;

    unsigned int m_CylinderVAO = 0;
    unsigned int m_CylinderVBO = 0;
    int m_CylinderVertexCount = 0;

    unsigned int m_InstanceVBO = 0;
    static constexpr size_t MAX_INSTANCES_PER_BATCH = 2048;

    unsigned int m_ShaderProgram = 0;
    int m_LocUseInstancing = -1;

    // Uniform Locations
    int m_LocModel = -1;
    int m_LocView = -1;
    int m_LocProjection = -1;
    int m_LocLightSpaceMatrix = -1;
    int m_LocLightDir = -1;
    int m_LocLightColor = -1;
    int m_LocAmbientColor = -1;
    int m_LocViewPos = -1;
    int m_LocUVScale = -1;
    int m_LocResolution = -1;
    int m_LocUseTriplanar = -1;
    int m_LocTriplanarScale = -1;

    // AAA PBR Material Uniforms
    int m_LocBaseColor = -1;
    int m_LocEmissiveColor = -1;
    int m_LocMetallic = -1;
    int m_LocRoughness = -1;
    int m_LocWetness = -1;
    int m_LocAO = -1;
    int m_LocEmissive = -1;
    int m_LocAlbedoMap = -1;
    int m_LocNormalMap = -1;
    int m_LocMetallicRoughnessMap = -1;
    int m_LocUseMetallicRoughnessMap = -1;
    int m_LocShadowMap = -1;

    // Point Light Uniforms (Up to 8 Local Dynamic Lights: Relic, 4 Braziers, 3 Spell/Impact Lights)
    // Filament-style light data: one std140 uniform block carries every
    // practical light, so the cap is not tied to per-light glUniform calls.
    static constexpr int MAX_POINT_LIGHTS = 64;
    struct GpuPointLight {
        float PositionRadius[4];   // xyz position, w radius
        float ColorIntensity[4];   // rgb colour, w intensity
        float DirectionInner[4];   // xyz spot direction, w inner cosine
        float SpotOuter[4];        // x spot flag, y outer cosine
    };
    static_assert(sizeof(GpuPointLight) == 64, "std140 light stride must be 64 bytes");
    GpuPointLight m_GpuLights[MAX_POINT_LIGHTS]{};
    unsigned int m_LightUBO = 0;

    // Real-Time Cascaded Shadow Mapping Subsystem (CSM) - 3 Cascades (Ultra 4096x4096 VSM-Grade Precision)
    static constexpr unsigned int SHADOW_WIDTH = 4096;
    static constexpr unsigned int SHADOW_HEIGHT = 4096;

    unsigned int m_ShadowFBONear = 0;
    unsigned int m_ShadowMapNear = 0; // Cascade 0: Near sub-centimeter contact shadows (5.5m)
    unsigned int m_ShadowFBOMid = 0;
    unsigned int m_ShadowMapMid = 0;  // Cascade 1: Mid Courtyard coverage (16.0m)
    unsigned int m_ShadowFBOFar = 0;
    unsigned int m_ShadowMapFar = 0;  // Cascade 2: Far sanctuary-wide coverage (42.0m)

    unsigned int m_ShadowShader = 0;
    int m_LocShadowLightSpaceMatrix = -1;
    int m_LocShadowModel = -1;
    int m_LocShadowUseInstancing = -1;

    // Early-Z Hardware Depth Pre-Pass Shader (empty fragment shader -> double-speed Z-only rasterization)
    unsigned int m_DepthPrePassShader = 0;
    int m_LocDepthPrePassView = -1;
    int m_LocDepthPrePassProjection = -1;
    int m_LocDepthPrePassModel = -1;
    int m_LocDepthPrePassUseInstancing = -1;

    // CSM Shader Uniform Locations
    int m_LocLightSpaceMatrixNear = -1;
    int m_LocLightSpaceMatrixMid = -1;
    int m_LocLightSpaceMatrixFar = -1;
    int m_LocShadowMapNear = -1;
    int m_LocShadowMapMid = -1;
    int m_LocShadowMapFar = -1;

    // Far Cascade & Point Shadow Smart Frame Throttling / Caching State
    uint64_t m_RenderFrameIndex = 0;
    Vec3 m_LastFarCascadeCamPos = {1e9f, 1e9f, 1e9f};
    Vec3 m_LastFarCascadeLightDir = {0.0f, 0.0f, 0.0f};
    size_t m_LastFarCascadeEntityCount = 0;
    bool m_FarCascadeValid = false;

    // Double-buffered GPU frame timing (GL_TIME_ELAPSED). The query opens at the
    // start of the OpenGL submit and its result is harvested on the next frame, so
    // the Stats panel can separate CPU from GPU cost without stalling the pipeline.
    unsigned int m_GpuTimerQueries[2] = {0, 0};
    int m_GpuTimerActive = -1;
    int m_GpuTimerPending = -1;
    int m_GpuTimerLastSlot = -1;
    float m_GpuFrameTimeMs = 0.0f;
    bool m_GpuFrameTimeValid = false;
    bool m_GpuTimerSupported = true;

    // Local Spot / Key Light Dynamic Shadow Mapping (1024x1024)
    static constexpr unsigned int SPOT_SHADOW_RES = 1024;
    unsigned int m_SpotShadowFBO = 0;
    unsigned int m_SpotShadowMap = 0;
    int m_LocSpotLightSpaceMatrix = -1;
    int m_LocSpotShadowMap = -1;
    int m_LocHasSpotShadow = -1;
    int m_LocSpotShadowBias = -1;
    int m_LocSpotShadowLightIdx = -1;

    // Real-Time Omnidirectional Point Light Dynamic Shadows (Wicked Engine Style)
public:
    static constexpr unsigned int POINT_SHADOW_RES = 1024;
    static constexpr unsigned int MAX_SHADOWED_POINT_LIGHTS = 4;
private:
    unsigned int m_PointShadowFBO[MAX_SHADOWED_POINT_LIGHTS] = {};
    unsigned int m_PointShadowCubeMap[MAX_SHADOWED_POINT_LIGHTS] = {};
    unsigned int m_PointShadowShader = 0;
    int m_LocPointShadowLightSpaceMatrix = -1;
    int m_LocPointShadowModel = -1;
    int m_LocPointShadowUseInstancing = -1;
    int m_LocPointShadowLightPos = -1;
    int m_LocPointShadowFarPlane = -1;

    int m_LocPointShadowCube[MAX_SHADOWED_POINT_LIGHTS] = {};
    int m_LocPointShadowLightIdx[MAX_SHADOWED_POINT_LIGHTS] = {};
    int m_LocPointShadowFarPlanePbr[MAX_SHADOWED_POINT_LIGHTS] = {};
    int m_LocNumPointShadows = -1;
    bool m_PointShadowInitialized[MAX_SHADOWED_POINT_LIGHTS] = {};

    // 3D Projected Decal Actor Pass
    unsigned int m_DecalShader = 0;
    unsigned int m_DecalVAO = 0;
    unsigned int m_DecalVBO = 0;
    int m_LocDecalModel = -1;
    int m_LocDecalViewProj = -1;
    int m_LocDecalInvViewProj = -1;
    int m_LocDecalInvModel = -1;
    int m_LocDecalTexture = -1;
    int m_LocDecalSceneDepth = -1;
    int m_LocDecalSceneNormal = -1;
    int m_LocDecalColor = -1;
    int m_LocDecalOpacity = -1;
    int m_LocDecalEmissive = -1;
    int m_LocDecalProjectForward = -1;
    int m_LocDecalAxis = -1;
    int m_LocDecalAngleFade = -1;
    int m_LocDecalLightDir = -1;
    int m_LocDecalLightColor = -1;
    int m_LocDecalAmbientColor = -1;

    // HDRI Equirectangular IBL & 3D Sheltered LightProbeVolume
    std::shared_ptr<Texture2D> m_ActiveHDRITex;
    std::string m_ActiveHDRIPath;
    unsigned int m_LightProbeTex3D = 0;
    size_t m_LightProbeSceneHash = 0;
    uint32_t m_LightProbeUploadedBakeCount = 0;
    int m_LocHDRIMap = -1;
    int m_LocHasHDRI = -1;
    int m_LocHDRIIntensity = -1;
    int m_LocHDRIRotation = -1;
    int m_LocLightProbeTex = -1;
    int m_LocHasLightProbes = -1;
    int m_LocProbeBoundsMin = -1;
    int m_LocProbeBoundsMax = -1;
    int m_LocProbeIntensity = -1;
    int m_LocIsFoliage = -1;
    int m_LocSSSStrength = -1;
    int m_LocAlphaCutoff = -1;

    // Lumen Dynamic Indirect Lighting Uniforms
    int m_LocLumenBounceIntensity = -1;
    int m_LocLumenGroundBounce = -1;
    int m_LocLumenWallBleed = -1;
    int m_LocShadowSoftness = -1;
    int m_LocVolumetricRayIntensity = -1;
    int m_LocAtmosphericFogDensity = -1;
    int m_LocFogHeightFalloff = -1;
    int m_LocFogBaseHeight = -1;
    int m_LocGodRayMieG = -1;
    int m_LocGodRayMaxDistance = -1;
    int m_LocFogCustomTint = -1;
    int m_LocUseCustomFogTint = -1;

    float m_LumenBounceIntensity = 1.05f;
    float m_LumenGroundBounce = 0.78f;
    float m_LumenWallBleed = 0.62f;
    float m_ShadowSoftness = 1.0f;
    float m_SunIntensityMultiplier = 1.48f;
    float m_VolumetricRayIntensity = 0.035f;
    float m_AtmosphericFogDensity = 0.035f;
    float m_FogHeightFalloff = 0.18f;
    float m_FogBaseHeight = -0.5f;
    float m_GodRayMieG = 0.76f;
    float m_GodRayMaxDistance = 38.0f;
    Vec3 m_FogCustomTint = {0.68f, 0.74f, 0.85f};
    bool m_UseCustomFogTint = false;

    ViewportViewMode m_ViewMode = ViewportViewMode::Lit;

    // Active Camera Position for high-performance frustum & distance culling
    Vec3 m_CameraPos = {0.0f, 0.0f, 0.0f};

    // Unreal-style Live Camera Actor Picture-in-Picture (PiP) Preview FBO
    unsigned int m_CameraPreviewFBO = 0;
    unsigned int m_CameraPreviewColorTex = 0;
    unsigned int m_CameraPreviewDepthRBO = 0;
    static constexpr int CAM_PREVIEW_WIDTH = 384;
    static constexpr int CAM_PREVIEW_HEIGHT = 216;
    uint32_t m_PreviewCameraEntityID = 0;
    uint32_t m_PilotedCameraEntityID = 0;
    uint32_t m_SelectedCameraEntityID = 0;
    bool m_RenderingCameraPreview = false;
    bool m_IsEditFlyMode = true;

    float m_GlobalRotation = 0.0f;
    float m_FlameFlickerTimer = 0.0f;

    // Celestial Day-Night Atmosphere (UE5 AAA Crisp Golden-Afternoon Default)
    float m_TimeOfDay = 15.4f; // Crisp late-afternoon directional sun with rich sky-to-shadow contrast
    bool m_CycleTime = false;
    float m_TimeSpeed = 0.35f;

    // Dynamic Weather State
    WeatherType m_Weather = WeatherType::Clear;
    float m_WeatherIntensity = 1.0f;
    float m_Wetness = 0.0f;
    float m_LightningTimer = 0.0f;
    float m_LightningFlash = 0.0f;
    float m_WindSpeed = 1.0f;

    std::unique_ptr<Skybox> m_Skybox;
    std::unique_ptr<ParticleSystem> m_ParticleSystem;
    std::unique_ptr<GaussianSplatSystem> m_GaussianSplatSystem;
    std::unique_ptr<SurfelSystem> m_SurfelSystem;
    std::unique_ptr<NEXUS::GLGaussianRasterizer> m_NexusRasterizer;
    std::unordered_map<std::string, std::shared_ptr<NEXUS::GaussianModel>> m_NexusModelCache;
    std::unordered_map<std::string, std::shared_ptr<NEXUS::NexusSpatialHierarchy>> m_NexusHierarchyCache;
    bool m_UseNexusBackend = true;
    LinearArena* m_FrameArena = nullptr;
    std::unique_ptr<FoliageSystem> m_Foliage;
    std::unique_ptr<WaterSystem> m_Water;
    bool m_AllowTerrainWater = false;
    std::unique_ptr<CharacterModel> m_Character;
    std::unique_ptr<SpellSystem> m_SpellSystem;
    // Decoupled Gameplay Renderables (Managed by GameplayManager)
    CombatSystem* m_CombatSystem = nullptr;
    RogueGuardian* m_RogueGuardian = nullptr;
    BattleRoyaleSystem* m_BattleRoyale = nullptr;
    SurvivalSystem* m_SurvivalSystem = nullptr;
    std::unique_ptr<GameplayManager> m_DefaultGameplay;
    std::unique_ptr<PostProcessing> m_PostProcessing;
    std::unique_ptr<FSRSystem> m_FSRSystem;
    std::unique_ptr<VRSystem> m_VRSystem;
    std::unique_ptr<Terrain> m_Terrain;
    // One runtime Terrain per scene entity that owns a TerrainComponent (the first one aliases
    // m_Terrain so the editor, physics and camera keep their primary ground).
    std::unordered_map<uint32_t, std::unique_ptr<Terrain>> m_SceneTerrains;
    std::unordered_map<uint32_t, uint64_t> m_TerrainSyncedRevisions;
    bool m_SceneHasTerrain = false;
    bool m_LastTLOUScene = false;  // tracks whether Survival preset was active last frame
    bool m_MSAAEnabled = true;     // 4x MSAA (glEnable(GL_MULTISAMPLE)); off on low/medium presets
    bool m_SimulationSteppedThisFrame = false;
    std::string m_QualityPreset = "ultra";
    std::unique_ptr<PhysicsEngine> m_PhysicsEngine;
    std::unique_ptr<AnimationController> m_AnimationController;
    std::unique_ptr<MotionMatchingController> m_MotionMatching;
    NavGrid m_NavGrid{120, 120, 1.0f, Vec3(-60.0f, 0.0f, -60.0f)};

    // AAA Physically Based Materials with Tangent-Space Normal Maps
    std::unique_ptr<PBRMaterial> m_FloorMaterial;
    std::unique_ptr<PBRMaterial> m_RelicMaterial;
    std::unique_ptr<PBRMaterial> m_PillarMaterial;
    std::unique_ptr<PBRMaterial> m_WoodMaterial;

    // Active ECS Scene
    std::shared_ptr<Scene> m_Scene = nullptr;

    // Interactive Gameplay State (Braziers & Levitating Relic)
    bool m_BrazierLit[4] = {true, true, true, true};
    bool m_RelicCarried = false;
    Vec3 m_RelicCurrentPos = {0.0f, 1.4f, 0.0f};
    float m_RelicOrbitAngle = 0.0f;

    // Realistic Weapon & Ballistic State
    float m_HitmarkerTimer = 0.0f;
    int m_EquippedWeapon = 0; // 0: AR-7, 1: SG-12, 2: M9 Pistol, 3: 7.62 Sniper

    struct RenderPassCullParams {
        bool IsDepthPrePass = false;
        float MaxShadowDistance = 115.0f;
        bool UseCustomCullCenter = false;
        Vec3 CustomCullCenter = {0.0f, 0.0f, 0.0f};
        float CustomCullRadius = 115.0f;
    };

    void RenderSceneGeometry(unsigned int shaderProgram, bool isShadowPass, const Mat4* viewProj = nullptr,
                             bool viewmodelPass = false, const RenderPassCullParams* cullParams = nullptr);

public:
    struct UserGraphicsOverrides {
        bool Enabled = false;
        bool EnableSSAO = true;
        float SSAOIntensity = 1.30f;
        bool EnableSSR = true;
        float SSRIntensity = 0.42f;
        bool EnableBloom = true;
        float BloomIntensity = 0.55f;
        float Exposure = 1.25f;
        float Gamma = 2.20f;
        float Contrast = 1.12f;
        float Saturation = 0.90f;
        bool EnableFilmGrain = false;
        float FilmGrainIntensity = 0.012f;
        bool EnableChromaticAberration = true;
        float ChromaticAberration = 0.0014f;
        bool EnablePointShadows = true;
        int QualityPreset = 2; // 0=Low, 1=Med, 2=High, 3=Ultra
    };
    UserGraphicsOverrides m_UserGraphics;
    [[nodiscard]] UserGraphicsOverrides& GetUserGraphicsOverrides() noexcept { return m_UserGraphics; }
    [[nodiscard]] const UserGraphicsOverrides& GetUserGraphicsOverrides() const noexcept { return m_UserGraphics; }
    static bool IsViewmodelEntity(const EntityRecord& ent) noexcept;
    // Graphics quality preset: "low" | "medium" | "high" (default). Read from HELA_QUALITY env var
    // or --quality <preset> on the command line. Applied to the post-process pipeline + MSAA.
    void ApplyQualityPreset(const std::string& name);

    static inline const Vec3 BRAZIER_POSITIONS[4] = {
        {-3.6f, 0.45f, -3.6f}, // NW
        { 3.6f, 0.45f, -3.6f}, // NE
        {-3.6f, 0.45f,  3.6f}, // SW
        { 3.6f, 0.45f,  3.6f}  // SE
    };

    Renderer3D();
    ~Renderer3D();

    using InitProgressCallback = std::function<void(float progress, const char* moduleName, const char* detail, int stageIdx, int stageTotal)>;
    bool Initialize(LinearArena& frameArena, InitProgressCallback progressCb = nullptr);
    // Advances physics, gameplay systems, character kinematics, motion matching, and simulation timers
    // independently of the active rendering backend (OpenGL or DirectX 12).
    void StepSimulation(Camera3D& camera, float deltaTime, AudioEngine* audio = nullptr);
    void DrawScene(Camera3D& camera, float deltaTime, int windowWidth, int windowHeight, AudioEngine* audio = nullptr,
                   float vpX = 0.0f, float vpY = 0.0f, float vpW = -1.0f, float vpH = -1.0f);

    // Live Shader Pipeline & Hot-Reload
    bool ReloadShaders();
    void SetupShaderUniformLocations();

    // Combat & Arcane Spells
    void CastSpell(Camera3D& camera, AudioEngine* audio = nullptr);
    void SetGameplaySystems(CombatSystem* combat, RogueGuardian* guardian, BattleRoyaleSystem* br, SurvivalSystem* survival) noexcept {
        m_CombatSystem = combat;
        m_RogueGuardian = guardian;
        m_BattleRoyale = br;
        m_SurvivalSystem = survival;
    }
    [[nodiscard]] SpellSystem* GetSpellSystem() const noexcept { return m_SpellSystem.get(); }
    [[nodiscard]] CombatSystem* GetCombatSystem() const noexcept { return m_CombatSystem; }
    [[nodiscard]] RogueGuardian* GetRogueGuardian() const noexcept { return m_RogueGuardian; }
    [[nodiscard]] BattleRoyaleSystem* GetBattleRoyale() const noexcept { return m_BattleRoyale; }
    [[nodiscard]] SurvivalSystem* GetSurvivalSystem() const noexcept { return m_SurvivalSystem; }
    [[nodiscard]] CharacterModel* GetCharacter() const noexcept { return m_Character.get(); }
    [[nodiscard]] PostProcessing* GetPostProcessing() const noexcept { return m_PostProcessing.get(); }
    [[nodiscard]] FSRSystem* GetFSRSystem() const noexcept { return m_FSRSystem.get(); }
    [[nodiscard]] ParticleSystem* GetParticleSystem() const noexcept { return m_ParticleSystem.get(); }
    [[nodiscard]] GaussianSplatSystem* GetGaussianSplatSystem() const noexcept { return m_GaussianSplatSystem.get(); }
    [[nodiscard]] SurfelSystem* GetSurfelSystem() const noexcept { return m_SurfelSystem.get(); }
    [[nodiscard]] NEXUS::GLGaussianRasterizer* GetNexusRasterizer() const noexcept { return m_NexusRasterizer.get(); }
    [[nodiscard]] bool IsUsingNexusBackend() const noexcept { return m_UseNexusBackend; }
    void SetUseNexusBackend(bool enabled) noexcept { m_UseNexusBackend = enabled; }
    std::shared_ptr<NEXUS::GaussianModel> GetOrLoadNexusModel(const std::string& path);
    const NEXUS::NexusSpatialHierarchy* GetNexusSpatialHierarchy(const std::string& path) const;
    void SyncNexusFloorCollider(uint32_t entityID, const Vec3& minB, const Vec3& maxB,
                                float groundHeight, const Mat4& worldTransform, float heightOffset);
    void InvalidateGaussianModelCache(const std::string& path = "");
    [[nodiscard]] FoliageSystem* GetFoliageSystem() const noexcept { return m_Foliage.get(); }
    [[nodiscard]] WaterSystem* GetWaterSystem() const noexcept { return m_Water.get(); }
    void SetAllowTerrainWater(bool allow) noexcept { m_AllowTerrainWater = allow; }
    void SyncSceneTerrains(Scene& scene);
    void SyncPhysicsEnvironment();
    Vec3 PreparePlayPhysicsAndSpawn(const Scene* scene = nullptr);
    [[nodiscard]] bool IsSceneTerrainActive() const noexcept { return m_SceneHasTerrain; }

    [[nodiscard]] Terrain* GetTerrain() const noexcept { return m_Terrain.get(); }
    [[nodiscard]] PhysicsEngine* GetPhysicsEngine() const noexcept { return m_PhysicsEngine.get(); }
    [[nodiscard]] AnimationController* GetAnimationController() const noexcept { return m_AnimationController.get(); }
    [[nodiscard]] MotionMatchingController* GetMotionMatching() const noexcept { return m_MotionMatching.get(); }
    [[nodiscard]] NavGrid* GetNavGrid() noexcept { return &m_NavGrid; }
    [[nodiscard]] unsigned int GetShadowMapNear() const noexcept { return m_ShadowMapNear; }
    [[nodiscard]] unsigned int GetShadowMapMid() const noexcept { return m_ShadowMapMid; }
    [[nodiscard]] unsigned int GetShadowMapFar() const noexcept { return m_ShadowMapFar; }
    [[nodiscard]] unsigned int GetPointShadowCubeMap(uint32_t idx) const noexcept {
        return (idx < MAX_SHADOWED_POINT_LIGHTS) ? m_PointShadowCubeMap[idx] : 0;
    }

    [[nodiscard]] float GetLumenBounceIntensity() const noexcept { return m_LumenBounceIntensity; }
    void SetLumenBounceIntensity(float v) noexcept { m_LumenBounceIntensity = v; }

    [[nodiscard]] float GetLumenGroundBounce() const noexcept { return m_LumenGroundBounce; }
    void SetLumenGroundBounce(float v) noexcept { m_LumenGroundBounce = v; }

    [[nodiscard]] float GetLumenWallBleed() const noexcept { return m_LumenWallBleed; }
    void SetLumenWallBleed(float v) noexcept { m_LumenWallBleed = v; }

    [[nodiscard]] float GetShadowSoftness() const noexcept { return m_ShadowSoftness; }
    void SetShadowSoftness(float v) noexcept { m_ShadowSoftness = v; }

    [[nodiscard]] float GetSunIntensityMultiplier() const noexcept { return m_SunIntensityMultiplier; }
    void SetSunIntensityMultiplier(float v) noexcept { m_SunIntensityMultiplier = v; }

    [[nodiscard]] float GetVolumetricRayIntensity() const noexcept { return m_VolumetricRayIntensity; }
    void SetVolumetricRayIntensity(float v) noexcept { m_VolumetricRayIntensity = v; }

    [[nodiscard]] float GetAtmosphericFogDensity() const noexcept { return m_AtmosphericFogDensity; }
    void SetAtmosphericFogDensity(float v) noexcept { m_AtmosphericFogDensity = v; }

    [[nodiscard]] float GetFogHeightFalloff() const noexcept { return m_FogHeightFalloff; }
    void SetFogHeightFalloff(float v) noexcept { m_FogHeightFalloff = v; }

    [[nodiscard]] float GetFogBaseHeight() const noexcept { return m_FogBaseHeight; }
    void SetFogBaseHeight(float v) noexcept { m_FogBaseHeight = v; }

    [[nodiscard]] float GetGodRayMieG() const noexcept { return m_GodRayMieG; }
    void SetGodRayMieG(float v) noexcept { m_GodRayMieG = v; }

    [[nodiscard]] float GetGodRayMaxDistance() const noexcept { return m_GodRayMaxDistance; }
    void SetGodRayMaxDistance(float v) noexcept { m_GodRayMaxDistance = v; }

    [[nodiscard]] Vec3 GetFogCustomTint() const noexcept { return m_FogCustomTint; }
    void SetFogCustomTint(const Vec3& tint) noexcept { m_FogCustomTint = tint; }

    [[nodiscard]] bool GetUseCustomFogTint() const noexcept { return m_UseCustomFogTint; }
    void SetUseCustomFogTint(bool use) noexcept { m_UseCustomFogTint = use; }

    [[nodiscard]] ViewportViewMode GetViewMode() const noexcept { return m_ViewMode; }
    void SetViewMode(ViewportViewMode mode) noexcept { m_ViewMode = mode; }

    // Scene & ECS Management
    void SetScene(std::shared_ptr<Scene> scene) noexcept;
    [[nodiscard]] Scene* GetScene() const noexcept { return m_Scene.get(); }
    // Drops CPU/GPU caches that are no longer referenced by the active scene.
    void PurgeUnusedSceneAssets() noexcept;

    // Interactive Gameplay Queries & Commands
    [[nodiscard]] InteractionInfo CheckPlayerInteraction(const Vec3& playerPos, const Vec3& playerFront) const;
    void TriggerPlayerInteraction(const InteractionInfo& info, Camera3D* camera = nullptr);

    [[nodiscard]] bool IsBrazierLit(int index) const noexcept {
        return (index >= 0 && index < 4) ? m_BrazierLit[index] : false;
    }
    void SetBrazierLit(int index, bool lit) noexcept {
        if (index >= 0 && index < 4) m_BrazierLit[index] = lit;
    }
    const bool* GetBrazierLitArray() const noexcept { return m_BrazierLit; }

    [[nodiscard]] bool IsRelicCarried() const noexcept { return m_RelicCarried; }
    void SetRelicCarried(bool carried) noexcept { m_RelicCarried = carried; }
    [[nodiscard]] Vec3 GetRelicPosition() const noexcept { return m_RelicCurrentPos; }

    void ToggleTimeProgression() { m_CycleTime = !m_CycleTime; }
    void AdjustTime(float deltaHours) {
        m_TimeOfDay += deltaHours;
        if (m_TimeOfDay >= 24.0f) m_TimeOfDay -= 24.0f;
        if (m_TimeOfDay < 0.0f)   m_TimeOfDay += 24.0f;
    }
    void SetTimeOfDay(float tod) noexcept {
        m_TimeOfDay = tod;
        if (m_TimeOfDay >= 24.0f) m_TimeOfDay -= 24.0f;
        if (m_TimeOfDay < 0.0f)   m_TimeOfDay += 24.0f;
    }
    [[nodiscard]] float GetTimeOfDay() const { return m_TimeOfDay; }
    [[nodiscard]] bool IsTimePaused() const { return !m_CycleTime; }
    [[nodiscard]] std::string GetTimeString() const;

    // Dynamic Weather Accessors
    [[nodiscard]] WeatherType GetWeather() const noexcept { return m_Weather; }
    void SetWeather(WeatherType type, float intensity = 1.0f) noexcept {
        m_Weather = type;
        m_WeatherIntensity = intensity;
        if (type == WeatherType::Storm) m_LightningTimer = 3.0f;
    }
    void TriggerLightning(float intensity = 1.0f) noexcept {
        m_LightningFlash = std::max(m_LightningFlash, std::clamp(intensity, 0.2f, 2.5f));
        m_LightningTimer = 6.0f;
    }
    [[nodiscard]] float GetWeatherIntensity() const noexcept { return m_WeatherIntensity; }
    void SetWeatherIntensity(float val) noexcept { m_WeatherIntensity = std::clamp(val, 0.0f, 1.0f); }
    [[nodiscard]] float GetWetness() const noexcept { return m_Wetness; }
    void SetWetness(float val) noexcept { m_Wetness = std::clamp(val, 0.0f, 1.0f); }
    [[nodiscard]] float GetWindSpeed() const noexcept { return m_WindSpeed; }
    void SetWindSpeed(float val) noexcept { m_WindSpeed = val; }
    [[nodiscard]] bool IsTimeCycling() const noexcept { return m_CycleTime; }
    void SetTimeCycle(bool enabled) noexcept { m_CycleTime = enabled; }
    [[nodiscard]] float GetTimeSpeed() const noexcept { return m_TimeSpeed; }
    void SetTimeSpeed(float speed) noexcept { m_TimeSpeed = speed; }

    // Realistic Weapon & Hitmarker Accessors
    [[nodiscard]] float GetHitmarkerTimer() const noexcept { return m_HitmarkerTimer; }
    void TriggerHitmarker() noexcept { m_HitmarkerTimer = 0.18f; }
    void UpdateHitmarker(float dt) noexcept { if (m_HitmarkerTimer > 0.0f) m_HitmarkerTimer -= dt; }
    [[nodiscard]] int GetEquippedWeapon() const noexcept { return m_EquippedWeapon; }
    void SetEquippedWeapon(int index) noexcept;

    // VR / XR Stereoscopic Subsystem
    [[nodiscard]] VRSystem* GetVRSystem() const noexcept { return m_VRSystem.get(); }

    // Camera Actor Live Picture-in-Picture (PiP) Preview & 3D Cinema Rig Accessors
    void SetPreviewCameraEntityID(uint32_t entityID) noexcept { m_PreviewCameraEntityID = entityID; }
    [[nodiscard]] uint32_t GetPreviewCameraEntityID() const noexcept { return m_PreviewCameraEntityID; }
    void SetPilotedCameraEntityID(uint32_t entityID) noexcept { m_PilotedCameraEntityID = entityID; }
    [[nodiscard]] uint32_t GetPilotedCameraEntityID() const noexcept { return m_PilotedCameraEntityID; }
    void SetSelectedCameraEntityID(uint32_t entityID) noexcept { m_SelectedCameraEntityID = entityID; }
    [[nodiscard]] uint32_t GetSelectedCameraEntityID() const noexcept { return m_SelectedCameraEntityID; }
    [[nodiscard]] bool IsEditFlyMode() const noexcept { return m_IsEditFlyMode; }
    [[nodiscard]] unsigned int GetCameraPreviewTexture() const noexcept { return m_CameraPreviewColorTex; }

    // Generates the multi-part Unreal Engine-style 3D Cinema Camera Rig in world space (Editor visualization)
    static void CollectCameraActorRenderParts(const Mat4& camWorld, bool isSelected, std::vector<CharacterRenderPart>& outParts);

    // Render Pipeline Metrics & Statistics
    [[nodiscard]] size_t GetDrawCallCount() const noexcept { return m_DrawCallCount; }
    [[nodiscard]] size_t GetCulledEntityCount() const noexcept { return m_CulledEntityCount; }
    [[nodiscard]] size_t GetDrawnEntityCount() const noexcept { return m_DrawnEntityCount; }
    [[nodiscard]] size_t GetRenderedTriangles() const noexcept { return m_RenderedTriangles; }

    // GPU frame timer (OpenGL path). Begin/End bracket one full frame submit at
    // swap level; GetGpuFrameTimeMs returns the last completed hardware sample.
    void BeginGpuFrameTimer() noexcept;
    void EndGpuFrameTimer() noexcept;
    [[nodiscard]] bool HasGpuFrameTime() const noexcept { return m_GpuFrameTimeValid; }
    [[nodiscard]] float GetGpuFrameTimeMs() const noexcept { return m_GpuFrameTimeMs; }
    [[nodiscard]] size_t GetSavedLODTriangles() const noexcept { return m_SavedLODTriangles; }
    [[nodiscard]] int GetForcedLODLevel() const noexcept { return m_ForcedLODLevel; }
    void SetForcedLODLevel(int lod) noexcept { m_ForcedLODLevel = lod; }

private:
    size_t m_DrawCallCount = 0;
    size_t m_CulledEntityCount = 0;
    size_t m_DrawnEntityCount = 0;
    size_t m_RenderedTriangles = 0;
    size_t m_SavedLODTriangles = 0;
    int m_ForcedLODLevel = -1; // -1 = Dynamic Nanite/LOD auto-selection, 0..3 = forced LOD
};

} // namespace Hela
