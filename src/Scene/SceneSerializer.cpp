#include "SceneSerializer.h"
#include "../Renderer/Terrain.h"
#include "../Renderer/Model.h"
#include "../Renderer/Texture.h"
#include "../Asset/MaterialAsset.h"
#include "../Asset/AssetRegistry.h"
#include <fstream>
#include <sstream>
#include <iostream>
#include <filesystem>
#include <iomanip>

namespace Hela {

static std::string RestOfLine(std::stringstream& s) {
    std::string v; std::getline(s, v);
    size_t b = v.find_first_not_of(" \t"); if (b == std::string::npos) return std::string();
    size_t e = v.find_last_not_of(" \t\r\n"); return v.substr(b, e - b + 1);
}

static void SerializeEntityRecord(std::ostream& file, const EntityRecord& entity) {
    file << "ENTITY_START\n";
    file << "  ENTITY_ID " << entity.ID << "\n";
    if (entity.ParentID != 0) {
        file << "  PARENT_ID " << entity.ParentID << "\n";
    }
    file << "  TAG " << (entity.Tag.Tag.empty() ? "Empty Actor" : entity.Tag.Tag) << "\n";
    for (const auto& t : entity.Tag.Tags) {
        if (!t.empty()) file << "  GAMEPLAY_TAG " << t << "\n";
    }
    file << "  ACTIVE " << (entity.Tag.Active ? 1 : 0) << "\n";
    file << "  IS_PLAYER " << (entity.IsPlayer ? 1 : 0) << "\n";
    
    file << std::fixed << std::setprecision(4);
    file << "  HEALTH " << entity.Health << " " << entity.MaxHealth << "\n";
    file << "  TRANSFORM_POS " << entity.Transform.Position.x << " " << entity.Transform.Position.y << " " << entity.Transform.Position.z << "\n";
    file << "  TRANSFORM_ROT " << entity.Transform.Rotation.x << " " << entity.Transform.Rotation.y << " " << entity.Transform.Rotation.z << "\n";
    file << "  TRANSFORM_SCALE " << entity.Transform.Scale.x << " " << entity.Transform.Scale.y << " " << entity.Transform.Scale.z << "\n";

    // Mesh Component
    file << "  HAS_MESH " << (entity.HasMesh ? 1 : 0) << "\n";
    if (entity.HasMesh) {
        file << "  MESH_SHAPE " << static_cast<int>(entity.Mesh.Shape) << "\n";
        file << "  MESH_MAT " << static_cast<int>(entity.Mesh.MaterialType) << "\n";
        if (!entity.Mesh.MaterialAssetPath.empty()) {
            file << "  MESH_MAT_ASSET " << entity.Mesh.MaterialAssetPath << "\n";
            UUID matUUID = AssetRegistry::Get().RegisterAsset(entity.Mesh.MaterialAssetPath, AssetType::Material);
            if (matUUID.IsValid()) {
                file << "  MESH_MAT_UUID " << matUUID.Get() << "\n";
            }
        } else if (entity.Mesh.Shape != MeshShape::CustomModel) {
            file << "  MESH_MAT_ASSET " << entity.Mesh.GetEffectiveMaterialPath() << "\n";
        }
        file << "  MESH_EMISSIVE " << entity.Mesh.Emissive << "\n";
        file << "  MESH_TRIPLANAR " << (entity.Mesh.UseTriplanar ? 1 : 0) << "\n";
        file << "  MESH_TRIPLANAR_SCALE " << entity.Mesh.TriplanarScale << "\n";
        file << "  MESH_MODEL_PATH " << (entity.Mesh.ModelPath.empty() ? "none" : entity.Mesh.ModelPath) << "\n";
        if (!entity.Mesh.ModelPath.empty() && entity.Mesh.ModelPath != "none") {
            UUID modelUUID = AssetRegistry::Get().RegisterAsset(entity.Mesh.ModelPath, AssetType::Mesh);
            if (modelUUID.IsValid()) {
                file << "  MESH_MODEL_UUID " << modelUUID.Get() << "\n";
            }
        }
        if (!entity.Mesh.AlbedoTexturePath.empty()) {
            file << "  MESH_ALBEDO_TEX " << entity.Mesh.AlbedoTexturePath << "\n";
        }
        if (!entity.Mesh.NormalTexturePath.empty()) {
            file << "  MESH_NORMAL_TEX " << entity.Mesh.NormalTexturePath << "\n";
        }
        if (!entity.Mesh.RoughnessTexturePath.empty()) {
            file << "  MESH_ROUGHNESS_TEX " << entity.Mesh.RoughnessTexturePath << "\n";
        }
        file << "  MESH_METALLIC " << entity.Mesh.Metallic << "\n";
        file << "  MESH_ROUGHNESS " << entity.Mesh.Roughness << "\n";
        file << "  MESH_AO " << entity.Mesh.AO << "\n";
        file << "  MESH_BASE_COLOR " << entity.Mesh.BaseColor.x << " " << entity.Mesh.BaseColor.y << " " << entity.Mesh.BaseColor.z << "\n";
        file << "  MESH_UV_SCALE " << entity.Mesh.UVScale.x << " " << entity.Mesh.UVScale.y << "\n";
        file << "  MESH_CLEAR_COAT " << entity.Mesh.ClearCoat << "\n";
        file << "  MESH_CLEAR_COAT_ROUGHNESS " << entity.Mesh.ClearCoatRoughness << "\n";
        file << "  MESH_ANISOTROPY " << entity.Mesh.Anisotropy << "\n";
        file << "  MESH_SSS_STRENGTH " << entity.Mesh.SSSStrength << "\n";
        if (entity.Mesh.ShadingModel != 0 || entity.Mesh.OutlineWidth > 0.0f) {
            file << "  MESH_SHADING_MODEL " << static_cast<int>(entity.Mesh.ShadingModel) << "\n";
            file << "  MESH_SHADE_COLOR " << entity.Mesh.ShadeColor.x << " " << entity.Mesh.ShadeColor.y << " " << entity.Mesh.ShadeColor.z << "\n";
            file << "  MESH_SHADING_SHIFT " << entity.Mesh.ShadingShift << "\n";
            file << "  MESH_SHADING_TOONY " << entity.Mesh.ShadingToony << "\n";
            file << "  MESH_RIM_COLOR " << entity.Mesh.RimColor.x << " " << entity.Mesh.RimColor.y << " " << entity.Mesh.RimColor.z << "\n";
            file << "  MESH_RIM_POWER " << entity.Mesh.RimPower << "\n";
            file << "  MESH_RIM_LIFT " << entity.Mesh.RimLift << "\n";
            file << "  MESH_OUTLINE_WIDTH " << entity.Mesh.OutlineWidth << "\n";
            file << "  MESH_OUTLINE_COLOR " << entity.Mesh.OutlineColor.x << " " << entity.Mesh.OutlineColor.y << " " << entity.Mesh.OutlineColor.z << "\n";
        }
    }

    // Skeletal Mesh Component
    file << "  HAS_SKELETAL_MESH " << (entity.HasSkeletalMesh ? 1 : 0) << "\n";
    if (entity.HasSkeletalMesh) {
        file << "  SKEL_MODEL_PATH " << (entity.SkeletalMesh.ModelPath.empty() ? "none" : entity.SkeletalMesh.ModelPath) << "\n";
        if (!entity.SkeletalMesh.ModelPath.empty() && entity.SkeletalMesh.ModelPath != "none") {
            UUID skelUUID = AssetRegistry::Get().RegisterAsset(entity.SkeletalMesh.ModelPath, AssetType::Mesh);
            if (skelUUID.IsValid()) {
                file << "  SKEL_MODEL_UUID " << skelUUID.Get() << "\n";
            }
        }
        file << "  SKEL_CLIP_IDX " << entity.SkeletalMesh.ActiveClipIndex << "\n";
        file << "  SKEL_SPEED " << entity.SkeletalMesh.PlaybackSpeed << "\n";
        file << "  SKEL_LOOP " << (entity.SkeletalMesh.Loop ? 1 : 0) << "\n";
        file << "  SKEL_PLAYING " << (entity.SkeletalMesh.IsPlaying ? 1 : 0) << "\n";
        if (!entity.SkeletalMesh.AlbedoTexturePath.empty()) {
            file << "  SKEL_ALBEDO_TEX " << entity.SkeletalMesh.AlbedoTexturePath << "\n";
        }
        file << "  SKEL_PBR " << entity.SkeletalMesh.Metallic << " " << entity.SkeletalMesh.Roughness << "\n";
        if (!entity.SkeletalMesh.SocketBoneName.empty()) {
            file << "  SKEL_SOCKET_BONE " << entity.SkeletalMesh.SocketBoneName << "\n";
            file << "  SKEL_SOCKET_CHILD " << entity.SkeletalMesh.AttachedChildID << "\n";
            file << "  SKEL_SOCKET_POS " << entity.SkeletalMesh.SocketOffsetPos.x << " " << entity.SkeletalMesh.SocketOffsetPos.y << " " << entity.SkeletalMesh.SocketOffsetPos.z << "\n";
            file << "  SKEL_SOCKET_ROT " << entity.SkeletalMesh.SocketOffsetRot.x << " " << entity.SkeletalMesh.SocketOffsetRot.y << " " << entity.SkeletalMesh.SocketOffsetRot.z << "\n";
            file << "  SKEL_SOCKET_SCALE " << entity.SkeletalMesh.SocketOffsetScale.x << " " << entity.SkeletalMesh.SocketOffsetScale.y << " " << entity.SkeletalMesh.SocketOffsetScale.z << "\n";
        }
        for (const auto& ex : entity.SkeletalMesh.ExtraSockets) {
            if (!ex.BoneName.empty() && ex.ChildID != 0) {
                file << "  SKEL_EXTRA_SOCKET " << ex.BoneName << " " << ex.ChildID << " "
                     << ex.OffsetPos.x << " " << ex.OffsetPos.y << " " << ex.OffsetPos.z << " "
                     << ex.OffsetRot.x << " " << ex.OffsetRot.y << " " << ex.OffsetRot.z << " "
                     << ex.OffsetScale.x << " " << ex.OffsetScale.y << " " << ex.OffsetScale.z << "\n";
            }
        }
    }

    // Point Light Component
    file << "  HAS_LIGHT " << (entity.HasPointLight ? 1 : 0) << "\n";
    if (entity.HasPointLight) {
        file << "  LIGHT_COLOR " << entity.PointLight.Color.x << " " << entity.PointLight.Color.y << " " << entity.PointLight.Color.z << "\n";
        file << "  LIGHT_INTENSITY " << entity.PointLight.Intensity << "\n";
        file << "  LIGHT_RADIUS " << entity.PointLight.Radius << "\n";
        file << "  LIGHT_FLICKERS " << (entity.PointLight.Flickers ? 1 : 0) << "\n";
        file << "  LIGHT_SPOT " << (entity.PointLight.IsSpotLight ? 1 : 0) << "\n";
        file << "  LIGHT_INNER_CONE " << entity.PointLight.InnerConeAngle << "\n";
        file << "  LIGHT_OUTER_CONE " << entity.PointLight.OuterConeAngle << "\n";
        file << "  LIGHT_CAST_SHADOWS " << (entity.PointLight.CastShadows ? 1 : 0) << "\n";
    }

    // Interactive Component
    file << "  HAS_INTERACTIVE " << (entity.HasInteractive ? 1 : 0) << "\n";
    if (entity.HasInteractive) {
        file << "  INTERACTIVE_TYPE " << static_cast<int>(entity.Interactive.Type) << "\n";
        file << "  INTERACTIVE_INDEX " << entity.Interactive.Index << "\n";
        file << "  INTERACTIVE_LIT " << (entity.Interactive.IsLit ? 1 : 0) << "\n";
        file << "  INTERACTIVE_HEALTH " << entity.Interactive.Health << " " << entity.Interactive.MaxHealth << "\n";
        if (!entity.Interactive.PromptText.empty()) {
            file << "  INTERACTIVE_PROMPT " << entity.Interactive.PromptText << "\n";
        }
        if (!entity.Interactive.CustomTag.empty()) {
            file << "  INTERACTIVE_CUSTOM_TAG " << entity.Interactive.CustomTag << "\n";
        }
        if (entity.Interactive.Type == InteractiveType::Ladder) {
            file << "  INTERACTIVE_TARGET_OFFSET " << entity.Interactive.TargetOffset.x << " " << entity.Interactive.TargetOffset.y << " " << entity.Interactive.TargetOffset.z << "\n";
        }
        if (!entity.Interactive.NoteTitle.empty()) {
            file << "  INTERACTIVE_NOTE_TITLE " << entity.Interactive.NoteTitle << "\n";
        }
        if (!entity.Interactive.NoteBody.empty()) {
            file << "  INTERACTIVE_NOTE_BODY " << entity.Interactive.NoteBody << "\n";
        }
    }

    // Collider Component
    file << "  HAS_COLLIDER " << (entity.HasCollider ? 1 : 0) << "\n";
    if (entity.HasCollider) {
        file << "  COLLIDER_ENABLED " << (entity.Collider.Enabled ? 1 : 0) << "\n";
        file << "  COLLIDER_TYPE " << static_cast<int>(entity.Collider.Type) << "\n";
        file << "  COLLIDER_CENTER " << entity.Collider.CenterOffset.x << " " << entity.Collider.CenterOffset.y << " " << entity.Collider.CenterOffset.z << "\n";
        file << "  COLLIDER_SIZE " << entity.Collider.BoxSize.x << " " << entity.Collider.BoxSize.y << " " << entity.Collider.BoxSize.z << "\n";
        file << "  COLLIDER_RADIUS " << entity.Collider.SphereRadius << "\n";
        file << "  COLLIDER_WALKABLE " << (entity.Collider.IsWalkable ? 1 : 0) << "\n";
        file << "  COLLIDER_TRIGGER " << (entity.Collider.IsTrigger ? 1 : 0) << "\n";
    }

    // Rigid Body Component
    file << "  HAS_RIGIDBODY " << (entity.HasRigidBody ? 1 : 0) << "\n";
    if (entity.HasRigidBody) {
        const auto& rb = entity.RigidBody;
        file << "  RB_DYNAMIC " << (rb.IsDynamic ? 1 : 0) << "\n";
        file << "  RB_COLLIDER " << static_cast<int>(rb.Collider) << "\n";
        file << "  RB_MASS " << rb.Mass << "\n";
        file << "  RB_RESTITUTION " << rb.Restitution << "\n";
        file << "  RB_FRICTION " << rb.Friction << "\n";
        file << "  RB_GRAVITY_SCALE " << rb.GravityScale << "\n";
        file << "  RB_BOX_EXTENTS " << rb.BoxExtents.x << " " << rb.BoxExtents.y << " " << rb.BoxExtents.z << "\n";
        file << "  RB_SPHERE_RADIUS " << rb.SphereRadius << "\n";
        if (rb.BuoyancyEnabled) {
            file << "  RB_BUOYANCY " << rb.Buoyancy << " " << rb.LinearDragInWater << " " << rb.AngularDragInWater << "\n";
        }
    }

    // Vehicle Component (Phase 4 Jolt Vehicle / Motorcycle)
    if (entity.HasVehicle) {
        const auto& v = entity.Vehicle;
        file << "  HAS_VEHICLE 1\n";
        file << "  VEH_MOTO " << (v.IsMotorcycle ? 1 : 0) << "\n";
        file << "  VEH_MASS " << v.Mass << "\n";
        file << "  VEH_TORQUE " << v.MaxEngineTorque << "\n";
        file << "  VEH_CHASSIS " << v.ChassisHalfExtents.x << " " << v.ChassisHalfExtents.y << " " << v.ChassisHalfExtents.z << "\n";
    }

    // SoftBody Cloth Component (Phase 4 Jolt XPBD Cloth)
    if (entity.HasSoftBody) {
        const auto& sb = entity.SoftBody;
        file << "  HAS_SOFTBODY 1\n";
        file << "  SB_GRID " << sb.GridWidth << " " << sb.GridHeight << " " << sb.Size.x << " " << sb.Size.y << " " << (sb.PinTopEdge ? 1 : 0) << "\n";
        file << "  SB_WIND " << sb.WindVelocity.x << " " << sb.WindVelocity.y << " " << sb.WindVelocity.z << "\n";
    }

    // Trigger Volume Component
    file << "  HAS_TRIGGER " << (entity.HasTriggerVolume ? 1 : 0) << "\n";
    if (entity.HasTriggerVolume) {
        const auto& tv = entity.TriggerVolume;
        file << "  TRIGGER_ACTION " << static_cast<int>(tv.Action) << "\n";
        file << "  TRIGGER_CENTER " << tv.Center.x << " " << tv.Center.y << " " << tv.Center.z << "\n";
        file << "  TRIGGER_EXTENTS " << tv.Extents.x << " " << tv.Extents.y << " " << tv.Extents.z << "\n";
        file << "  TRIGGER_ONCE " << (tv.TriggerOnce ? 1 : 0) << "\n";
        file << "  TRIGGER_COOLDOWN " << tv.Cooldown << "\n";
        file << "  TRIGGER_MESSAGE " << tv.EventMessage << "\n";
        if (!tv.TargetLevel.empty()) {
            file << "  TRIGGER_TARGET_LEVEL " << tv.TargetLevel << "\n";
        }
        if (!tv.ScriptEvent.empty()) {
            file << "  TRIGGER_SCRIPT_EVENT " << tv.ScriptEvent << "\n";
        }
    }

    // Script Component
    file << "  HAS_SCRIPT " << (entity.HasScript ? 1 : 0) << "\n";
    if (entity.HasScript) {
        file << "  SCRIPT_ENABLED " << (entity.Script.Enabled ? 1 : 0) << "\n";
        file << "  SCRIPT_PATH " << entity.Script.Path << "\n";
    }

    // Visual Flow Component (Blueprint Lite No-Code Blocks)
    file << "  HAS_VISUAL_FLOW " << (entity.HasVisualFlow ? 1 : 0) << "\n";
    if (entity.HasVisualFlow) {
        const auto& vf = entity.VisualFlow;
        file << "  VF_ENABLED " << (vf.Enabled ? 1 : 0) << "\n";
        file << "  VF_RULE_COUNT " << vf.Rules.size() << "\n";
        for (const auto& r : vf.Rules) {
            file << "  VF_RULE_BEGIN\n";
            file << "  VF_RULE_NAME " << (r.Name.empty() ? "Rule" : r.Name) << "\n";
            file << "  VF_CANVAS_POS " << r.CanvasPos.x << " " << r.CanvasPos.y << "\n";
            file << "  VF_RULE_ENABLED " << (r.Enabled ? 1 : 0) << "\n";
            file << "  VF_RULE_ONCE " << (r.TriggerOnce ? 1 : 0) << "\n";
            file << "  VF_EVENT_TYPE " << static_cast<int>(r.EventType) << "\n";
            file << "  VF_TRIGGER_DIST " << r.TriggerDistance << "\n";
            file << "  VF_KEY_CODE " << (r.KeyCode.empty() ? "E" : r.KeyCode) << "\n";
            file << "  VF_TIMER_INTERVAL " << r.TimerInterval << "\n";
            file << "  VF_COND_TYPE " << static_cast<int>(r.ConditionType) << "\n";
            file << "  VF_COND_VAR " << (r.ConditionVar.empty() ? "none" : r.ConditionVar) << "\n";
            file << "  VF_COND_VAL " << r.ConditionValue << "\n";
            file << "  VF_ACTION_COUNT " << r.Actions.size() << "\n";
            for (const auto& a : r.Actions) {
                file << "  VF_ACTION_BEGIN\n";
                file << "  VF_ACT_TYPE " << static_cast<int>(a.Type) << "\n";
                file << "  VF_ACT_STR " << (a.StringParam.empty() ? "none" : a.StringParam) << "\n";
                file << "  VF_ACT_SUBSTR " << (a.SubStringParam.empty() ? "none" : a.SubStringParam) << "\n";
                file << "  VF_ACT_VEC " << a.VecParam.x << " " << a.VecParam.y << " " << a.VecParam.z << "\n";
                file << "  VF_ACT_FLOAT " << a.FloatParam << "\n";
                file << "  VF_ACT_BOOL " << (a.BoolParam ? 1 : 0) << "\n";
                file << "  VF_ACTION_END\n";
            }
            file << "  VF_RULE_END\n";
        }
    }

    // Terrain Component (per-entity heightmap layer)
    file << "  HAS_TERRAIN_COMP " << (entity.HasTerrainComponent ? 1 : 0) << "\n";
    if (entity.HasTerrainComponent) {
        const auto& tc = entity.TerrainData;
        file << "  TC_ENABLED " << (tc.Enabled ? 1 : 0) << "\n";
        file << "  TC_RES " << tc.Resolution << "\n";
        file << "  TC_SIZE " << tc.WorldSize << "\n";
        file << "  TC_HEIGHTSCALE " << tc.HeightScale << "\n";
        if (!tc.HeightmapPath.empty()) file << "  TC_HEIGHTMAP " << tc.HeightmapPath << "\n";
        if (!tc.Heights.empty()) {
            file << "  TC_HEIGHTS " << tc.Heights.size();
            for (float sample : tc.Heights) file << ' ' << sample;
            file << "\n";
        }
    }

    // Audio Source Component
    file << "  HAS_AUDIO_SOURCE " << (entity.HasAudioSource ? 1 : 0) << "\n";
    if (entity.HasAudioSource) {
        const auto& a = entity.AudioSource;
        file << "  AUDIO_CLIP " << (a.ClipPath.empty() ? "none" : a.ClipPath) << "\n";
        file << "  AUDIO_VOLUME " << a.Volume << "\n";
        file << "  AUDIO_PITCH " << a.Pitch << "\n";
        file << "  AUDIO_SPATIAL " << (a.Spatial3D ? 1 : 0) << "\n";
        file << "  AUDIO_MIN_DIST " << a.MinDistance << "\n";
        file << "  AUDIO_MAX_DIST " << a.MaxDistance << "\n";
        file << "  AUDIO_LOOP " << (a.Loop ? 1 : 0) << "\n";
        file << "  AUDIO_PLAY_ON_START " << (a.PlayOnStart ? 1 : 0) << "\n";
    }

    // Camera Component
    file << "  HAS_CAMERA " << (entity.HasCamera ? 1 : 0) << "\n";
    if (entity.HasCamera) {
        const auto& cam = entity.Camera;
        file << "  CAM_FOV " << cam.FOV << "\n";
        file << "  CAM_NEAR " << cam.NearPlane << "\n";
        file << "  CAM_FAR " << cam.FarPlane << "\n";
        file << "  CAM_PRIMARY " << (cam.IsPrimary ? 1 : 0) << "\n";
        file << "  CAM_ORTHO " << (cam.IsOrthographic ? 1 : 0) << "\n";
        file << "  CAM_ORTHO_SIZE " << cam.OrthoSize << "\n";
    }

    // UICanvas Component
    file << "  HAS_UI_CANVAS " << (entity.HasUICanvas ? 1 : 0) << "\n";
    if (entity.HasUICanvas) {
        const auto& ui = entity.UICanvasComp;
        file << "  UI_CANVAS_ENABLED " << (ui.Enabled ? 1 : 0) << "\n";
        file << "  UI_CANVAS_PATH " << (ui.CanvasAssetPath.empty() ? "none" : ui.CanvasAssetPath) << "\n";
        file << "  UI_CANVAS_NAME " << ui.Canvas.Name << "\n";
    }

    // AI Controller Component
    file << "  HAS_AI_CONTROLLER " << (entity.HasAIController ? 1 : 0) << "\n";
    if (entity.HasAIController) {
        const auto& ai = entity.AIController;
        file << "  AI_ENABLED " << (ai.Enabled ? 1 : 0) << "\n";
        file << "  AI_STATE " << static_cast<int>(ai.State) << "\n";
        file << "  AI_PATROL_SPEED " << ai.PatrolSpeed << "\n";
        file << "  AI_CHASE_SPEED " << ai.ChaseSpeed << "\n";
        file << "  AI_ATTACK_RANGE " << ai.AttackRange << "\n";
        file << "  AI_ATTACK_COOLDOWN " << ai.AttackCooldown << "\n";
        file << "  AI_BT_NAME " << (ai.BehaviorTreeName.empty() ? "none" : ai.BehaviorTreeName) << "\n";
    }

    // Post Process Volume Component
    file << "  HAS_POST_PROCESS_VOLUME " << (entity.HasPostProcessVolume ? 1 : 0) << "\n";
    if (entity.HasPostProcessVolume) {
        const auto& pp = entity.PostProcessVolume;
        file << "  PP_ENABLED " << (pp.Enabled ? 1 : 0) << "\n";
        file << "  PP_UNBOUND " << (pp.IsUnbound ? 1 : 0) << "\n";
        file << "  PP_EXTENTS " << pp.Extents.x << " " << pp.Extents.y << " " << pp.Extents.z << "\n";
        file << "  PP_PRIORITY " << pp.Priority << "\n";
        file << "  PP_EXPOSURE " << pp.Exposure << "\n";
        file << "  PP_CONTRAST " << pp.Contrast << "\n";
        file << "  PP_SATURATION " << pp.Saturation << "\n";
        file << "  PP_BLOOM " << (pp.EnableBloom ? 1 : 0) << " " << pp.BloomIntensity << " " << pp.BloomThreshold << "\n";
        file << "  PP_VIGNETTE " << (pp.EnableVignette ? 1 : 0) << " " << pp.Vignette << "\n";
        file << "  PP_CHROM_AB " << (pp.EnableChromaticAberration ? 1 : 0) << " " << pp.ChromaticAberration << "\n";
        file << "  PP_GRAIN " << (pp.EnableFilmGrain ? 1 : 0) << " " << pp.FilmGrainIntensity << "\n";
        if (pp.AnimeGrading) {
            file << "  PP_ANIME_GRADING 1\n";
        }
        if (pp.RX580Headroom) {
            file << "  PP_RX580_HEADROOM 1\n";
        }
    }

    // Particle Emitter Component
    file << "  HAS_PARTICLE_EMITTER " << (entity.HasParticleEmitter ? 1 : 0) << "\n";
    if (entity.HasParticleEmitter) {
        const auto& pe = entity.ParticleEmitter;
        file << "  PE_ENABLED " << (pe.Enabled ? 1 : 0) << "\n";
        file << "  PE_TYPE " << static_cast<int>(pe.Type) << "\n";
        file << "  PE_RATE " << pe.SpawnRate << "\n";
        file << "  PE_TINT " << pe.TintColor.x << " " << pe.TintColor.y << " " << pe.TintColor.z << "\n";
        file << "  PE_SIZE " << pe.ParticleSize << "\n";
        file << "  PE_LIFETIME " << pe.Lifetime << "\n";
        file << "  PE_SPEED " << pe.Speed << "\n";
        file << "  PE_RADIUS " << pe.SpawnRadius << "\n";
    }

    // Gaussian Splat Component
    file << "  HAS_GAUSSIAN_SPLAT " << (entity.HasGaussianSplat ? 1 : 0) << "\n";
    if (entity.HasGaussianSplat) {
        const auto& gs = entity.GaussianSplat;
        file << "  GS_ENABLED " << (gs.Enabled ? 1 : 0) << "\n";
        file << "  GS_PATH " << (gs.SplatPath.empty() ? "demo" : gs.SplatPath) << "\n";
        file << "  GS_SCALE " << gs.SplatScale << "\n";
        file << "  GS_ALPHA_CUTOFF " << gs.AlphaCutoff << "\n";
        file << "  GS_FLOOR_COLLIDER " << (gs.GenerateFloorCollider ? 1 : 0) << "\n";
        file << "  GS_FLOOR_OFFSET " << gs.FloorHeightOffset << "\n";
        file << "  GS_CROP_ENABLED " << (gs.EnableBoundingCrop ? 1 : 0) << "\n";
        file << "  GS_CROP_CENTER " << gs.CropCenter.x << " " << gs.CropCenter.y << " " << gs.CropCenter.z << "\n";
        file << "  GS_CROP_EXTENTS " << gs.CropHalfExtents.x << " " << gs.CropHalfExtents.y << " " << gs.CropHalfExtents.z << "\n";
        file << "  GS_FLOATER_MAX_SCALE " << gs.MaxLocalSplatScale << "\n";
        file << "  GS_FLOATER_MIN_OPACITY " << gs.MinFloaterOpacity << "\n";
    }

    // HELA 2D PBR Surfel Model Component (.hsurf)
    file << "  HAS_SURFEL_MODEL " << (entity.HasSurfelModel ? 1 : 0) << "\n";
    if (entity.HasSurfelModel) {
        const auto& sm = entity.SurfelModel;
        file << "  SURFEL_ENABLED " << (sm.Enabled ? 1 : 0) << "\n";
        file << "  SURFEL_PATH " << (sm.SurfelPath.empty() ? "demo" : sm.SurfelPath) << "\n";
        file << "  SURFEL_SCALE " << sm.SurfelScale << "\n";
        file << "  SURFEL_RADIUS_MUL " << sm.RadiusMultiplier << "\n";
        file << "  SURFEL_COLLIDER " << (sm.GenerateCollider ? 1 : 0) << "\n";
        file << "  SURFEL_FLOOR_OFFSET " << sm.FloorHeightOffset << "\n";
    }

    // Decal Component (3D Projected Decal Actor)
    file << "  HAS_DECAL " << (entity.HasDecal ? 1 : 0) << "\n";
    if (entity.HasDecal) {
        const auto& d = entity.Decal;
        file << "  DEC_TEXTURE " << (d.TexturePath.empty() ? "assets/textures/rune_circle.png" : d.TexturePath) << "\n";
        file << "  DEC_COLOR " << d.Color.x << " " << d.Color.y << " " << d.Color.z << "\n";
        file << "  DEC_OPACITY " << d.Opacity << "\n";
        file << "  DEC_EMISSIVE " << d.Emissive << "\n";
        file << "  DEC_SIZE " << d.Size.x << " " << d.Size.y << " " << d.Size.z << "\n";
        file << "  DEC_PROJECT_FORWARD " << (d.ProjectForward ? 1 : 0) << "\n";
        file << "  DEC_ANGLE_FADE " << d.AngleFade << "\n";
    }

    // Destructible Component
    file << "  HAS_DESTRUCTIBLE " << (entity.HasDestructible ? 1 : 0) << "\n";
    if (entity.HasDestructible) {
        const auto& d = entity.Destructible;
        file << "  DESTRUCT_HEALTH " << d.Health << " " << d.MaxHealth << "\n";
        file << "  DESTRUCT_PIECES " << d.FracturePieces << "\n";
        file << "  DESTRUCT_IMPULSE " << d.ExplosionImpulse << "\n";
        file << "  DESTRUCT_LIFETIME " << d.DebrisLifetime << "\n";
    }

    // LipSync Component
    file << "  HAS_LIP_SYNC " << (entity.HasLipSync ? 1 : 0) << "\n";
    if (entity.HasLipSync) {
        file << "  LIP_SYNC_INTENSITY " << entity.LipSync.MasterIntensity << "\n";
        file << "  LIP_SYNC_BLINK " << entity.LipSync.BlinkDuration << "\n";
    }

    // RibbonTrail Component
    file << "  HAS_RIBBON_TRAIL " << (entity.HasRibbonTrail ? 1 : 0) << "\n";
    if (entity.HasRibbonTrail) {
        const auto& r = entity.RibbonTrail;
        file << "  RIBBON_LIFETIME " << r.Lifetime << "\n";
        file << "  RIBBON_WIDTH " << r.StartWidth << " " << r.EndWidth << "\n";
        file << "  RIBBON_BONE " << (r.AttachBoneName.empty() ? "Weapon_R" : r.AttachBoneName) << "\n";
    }

    file << "ENTITY_END\n\n";
}

static void ParseEntityField(const std::string& token,
                             std::stringstream& ss,
                             Entity& currentEntity,
                             Scene& scene,
                             std::unordered_map<uint32_t, uint32_t>* fileIdToRuntimeId,
                             std::vector<std::pair<uint32_t, uint32_t>>* pendingParents) {
    auto rec = [&]() -> EntityRecord* {
        return currentEntity.IsValid() ? scene.FindRecord(currentEntity.GetID()) : nullptr;
    };

    if (token == "ENTITY_ID") {
        uint32_t fileId = 0;
        ss >> fileId;
        if (fileId != 0 && fileIdToRuntimeId) (*fileIdToRuntimeId)[fileId] = currentEntity.GetID();
    } else if (token == "PARENT_ID") {
        uint32_t fileParentId = 0;
        ss >> fileParentId;
        if (fileParentId != 0 && pendingParents) pendingParents->emplace_back(currentEntity.GetID(), fileParentId);
    } else if (token == "TAG") {
        currentEntity.GetTag().Tag = RestOfLine(ss);
        if (auto* r = rec(); r && (r->Tag.Tag == "ThirdPersonPlayer" || r->Tag.Tag == "Player Character")) {
            r->IsPlayer = true; // legacy scene files without an IS_PLAYER line
        }
    } else if (token == "GAMEPLAY_TAG") {
        std::string gTag = RestOfLine(ss);
        if (!gTag.empty()) currentEntity.GetTag().Tags.push_back(gTag);
    } else if (token == "IS_PLAYER") {
        int isPlayer = 0;
        ss >> isPlayer;
        if (auto* r = rec()) r->IsPlayer = (isPlayer != 0);
    } else if (token == "ACTIVE") {
        int active = 1;
        ss >> active;
        currentEntity.GetTag().Active = (active != 0);
    } else if (token == "HEALTH") {
        float hp = 100.0f, maxHp = 100.0f;
        ss >> hp >> maxHp;
        if (auto* r = rec()) { r->Health = hp; r->MaxHealth = maxHp; }
    } else if (token == "TRANSFORM_POS") {
        float x = 0.0f, y = 0.0f, z = 0.0f;
        ss >> x >> y >> z;
        currentEntity.GetTransform().Position = {x, y, z};
    } else if (token == "TRANSFORM_ROT") {
        float x = 0.0f, y = 0.0f, z = 0.0f;
        ss >> x >> y >> z;
        currentEntity.GetTransform().Rotation = {x, y, z};
    } else if (token == "TRANSFORM_SCALE") {
        float x = 1.0f, y = 1.0f, z = 1.0f;
        ss >> x >> y >> z;
        currentEntity.GetTransform().Scale = {x, y, z};
    } else if (token == "HAS_MESH") {
        int hasMesh = 0;
        ss >> hasMesh;
        if (hasMesh != 0) {
            currentEntity.AddMesh(MeshComponent());
        }
    } else if (token == "MESH_SHAPE") {
        int shape = 0;
        ss >> shape;
        if (currentEntity.HasMesh()) currentEntity.GetMesh().Shape = static_cast<MeshShape>(shape);
    } else if (token == "MESH_MAT") {
        int mat = 0;
        ss >> mat;
        if (currentEntity.HasMesh()) {
            currentEntity.GetMesh().MaterialType = static_cast<PBRMaterialType>(mat);
            if (currentEntity.GetMesh().Shape != MeshShape::CustomModel && currentEntity.GetMesh().MaterialAssetPath.empty()) {
                currentEntity.GetMesh().MaterialAssetPath = currentEntity.GetMesh().GetEffectiveMaterialPath();
            }
        }
    } else if (token == "MESH_EMISSIVE") {
        float em = 0.0f;
        ss >> em;
        if (currentEntity.HasMesh()) currentEntity.GetMesh().Emissive = em;
    } else if (token == "MESH_TRIPLANAR") {
        int tri = 1;
        ss >> tri;
        if (currentEntity.HasMesh()) currentEntity.GetMesh().UseTriplanar = (tri != 0);
    } else if (token == "MESH_TRIPLANAR_SCALE") {
        float scale = 1.0f;
        ss >> scale;
        if (currentEntity.HasMesh()) currentEntity.GetMesh().TriplanarScale = scale;
    } else if (token == "MESH_MODEL_PATH") {
        std::string path = RestOfLine(ss);
        if (currentEntity.HasMesh()) {
            currentEntity.GetMesh().ModelPath = (path == "none" ? "" : path);
            if (!currentEntity.GetMesh().ModelPath.empty()) {
                currentEntity.GetMesh().Shape = MeshShape::CustomModel;
                const auto& matPath = currentEntity.GetMesh().MaterialAssetPath;
                if (matPath == "assets/materials/cobblestone.hela_mat" ||
                    matPath == "assets/materials/marble.hela_mat" ||
                    matPath == "assets/materials/teak_wood.hela_mat" ||
                    matPath == "assets/materials/cyber_gold.hela_mat") {
                    currentEntity.GetMesh().MaterialAssetPath = "";
                }
            }
        }
    } else if (token == "MESH_MODEL_UUID") {
        uint64_t uuidVal = 0;
        ss >> uuidVal;
        if (uuidVal != 0 && currentEntity.HasMesh()) {
            const auto* meta = AssetRegistry::Get().GetMetadata(UUID(uuidVal));
            if (meta && !meta->FilePath.empty() && std::filesystem::exists(meta->FilePath)) {
                currentEntity.GetMesh().ModelPath = meta->FilePath;
            }
        }
    } else if (token == "MESH_ALBEDO_TEX") {
        std::string texPath = RestOfLine(ss);
        if (currentEntity.HasMesh()) {
            currentEntity.GetMesh().AlbedoTexturePath = (texPath == "none" ? "" : texPath);
            if (!currentEntity.GetMesh().AlbedoTexturePath.empty()) {
                // Explicit scene albedo texture overrides auto-populated default material presets
                const auto& matPath = currentEntity.GetMesh().MaterialAssetPath;
                if (matPath == "assets/materials/cobblestone.hela_mat" ||
                    matPath == "assets/materials/marble.hela_mat" ||
                    matPath == "assets/materials/teak_wood.hela_mat" ||
                    matPath == "assets/materials/cyber_gold.hela_mat") {
                    currentEntity.GetMesh().MaterialAssetPath = "";
                }
            }
        }
    } else if (token == "MESH_NORMAL_TEX") {
        std::string texPath = RestOfLine(ss);
        if (currentEntity.HasMesh()) currentEntity.GetMesh().NormalTexturePath = (texPath == "none" ? "" : texPath);
    } else if (token == "MESH_ROUGHNESS_TEX") {
        std::string texPath = RestOfLine(ss);
        if (currentEntity.HasMesh()) currentEntity.GetMesh().RoughnessTexturePath = (texPath == "none" ? "" : texPath);
    } else if (token == "MESH_MAT_ASSET") {
        std::string matPath = RestOfLine(ss);
        if (currentEntity.HasMesh()) {
            if (currentEntity.GetMesh().Shape == MeshShape::CustomModel) {
                const bool isDefaultPreset = (matPath == "assets/materials/cobblestone.hela_mat" ||
                                              matPath == "assets/materials/marble.hela_mat" ||
                                              matPath == "assets/materials/teak_wood.hela_mat" ||
                                              matPath == "assets/materials/cyber_gold.hela_mat");
                if (isDefaultPreset) {
                    currentEntity.GetMesh().MaterialAssetPath = "";
                } else {
                    currentEntity.GetMesh().MaterialAssetPath = (matPath == "none" ? "" : matPath);
                }
            } else {
                currentEntity.GetMesh().MaterialAssetPath = (matPath == "none" ? "" : matPath);
            }
        }
    } else if (token == "MESH_MAT_UUID") {
        uint64_t uuidVal = 0;
        ss >> uuidVal;
        if (uuidVal != 0 && currentEntity.HasMesh()) {
            const auto* meta = AssetRegistry::Get().GetMetadata(UUID(uuidVal));
            if (meta && !meta->FilePath.empty() && std::filesystem::exists(meta->FilePath)) {
                currentEntity.GetMesh().MaterialAssetPath = meta->FilePath;
            }
        }
    } else if (token == "MESH_METALLIC") {
        float v = 0.0f; ss >> v; if (currentEntity.HasMesh()) currentEntity.GetMesh().Metallic = v;
    } else if (token == "MESH_ROUGHNESS") {
        float v = 0.5f; ss >> v; if (currentEntity.HasMesh()) currentEntity.GetMesh().Roughness = v;
    } else if (token == "MESH_AO") {
        float v = 1.0f; ss >> v; if (currentEntity.HasMesh()) currentEntity.GetMesh().AO = v;
    } else if (token == "MESH_BASE_COLOR") {
        float r = 1, g = 1, b = 1; ss >> r >> g >> b; if (currentEntity.HasMesh()) currentEntity.GetMesh().BaseColor = {r, g, b};
    } else if (token == "MESH_UV_SCALE") {
        float u = 1, v = 1; ss >> u >> v; if (currentEntity.HasMesh()) currentEntity.GetMesh().UVScale = {u, v};
    } else if (token == "MESH_CLEAR_COAT") {
        float v = 0.0f; ss >> v; if (currentEntity.HasMesh()) currentEntity.GetMesh().ClearCoat = v;
    } else if (token == "MESH_CLEAR_COAT_ROUGHNESS") {
        float v = 0.1f; ss >> v; if (currentEntity.HasMesh()) currentEntity.GetMesh().ClearCoatRoughness = v;
    } else if (token == "MESH_ANISOTROPY") {
        float v = 0.0f; ss >> v; if (currentEntity.HasMesh()) currentEntity.GetMesh().Anisotropy = v;
    } else if (token == "MESH_SSS_STRENGTH") {
        float v = 0.0f; ss >> v; if (currentEntity.HasMesh()) currentEntity.GetMesh().SSSStrength = v;
    } else if (token == "MESH_SHADING_MODEL") {
        int sm = 0; ss >> sm; if (currentEntity.HasMesh()) currentEntity.GetMesh().ShadingModel = static_cast<uint8_t>(std::clamp(sm, 0, 255));
    } else if (token == "MESH_SHADE_COLOR") {
        float r = 0.85f, g = 0.78f, b = 0.82f; ss >> r >> g >> b;
        if (currentEntity.HasMesh()) currentEntity.GetMesh().ShadeColor = {r, g, b};
    } else if (token == "MESH_SHADING_SHIFT") {
        float v = -0.1f; ss >> v; if (currentEntity.HasMesh()) currentEntity.GetMesh().ShadingShift = v;
    } else if (token == "MESH_SHADING_TOONY") {
        float v = 0.9f; ss >> v; if (currentEntity.HasMesh()) currentEntity.GetMesh().ShadingToony = v;
    } else if (token == "MESH_RIM_COLOR") {
        float r = 0.0f, g = 0.0f, b = 0.0f; ss >> r >> g >> b;
        if (currentEntity.HasMesh()) currentEntity.GetMesh().RimColor = {r, g, b};
    } else if (token == "MESH_RIM_POWER") {
        float v = 3.0f; ss >> v; if (currentEntity.HasMesh()) currentEntity.GetMesh().RimPower = v;
    } else if (token == "MESH_RIM_LIFT") {
        float v = 0.1f; ss >> v; if (currentEntity.HasMesh()) currentEntity.GetMesh().RimLift = v;
    } else if (token == "MESH_OUTLINE_WIDTH") {
        float v = 0.0f; ss >> v; if (currentEntity.HasMesh()) currentEntity.GetMesh().OutlineWidth = v;
    } else if (token == "MESH_OUTLINE_COLOR") {
        float r = 0.05f, g = 0.04f, b = 0.06f; ss >> r >> g >> b;
        if (currentEntity.HasMesh()) currentEntity.GetMesh().OutlineColor = {r, g, b};
    } else if (token == "HAS_SKELETAL_MESH") {
        int hasSkel = 0;
        ss >> hasSkel;
        if (hasSkel != 0) {
            currentEntity.AddSkeletalMesh(SkeletalMeshComponent());
        }
    } else if (token == "SKEL_MODEL_PATH") {
        std::string path = RestOfLine(ss);
        if (currentEntity.HasSkeletalMesh()) {
            currentEntity.GetSkeletalMesh().ModelPath = (path == "none" ? "" : path);
        }
    } else if (token == "SKEL_MODEL_UUID") {
        uint64_t uuidVal = 0;
        ss >> uuidVal;
        if (uuidVal != 0 && currentEntity.HasSkeletalMesh()) {
            const auto* meta = AssetRegistry::Get().GetMetadata(UUID(uuidVal));
            if (meta && !meta->FilePath.empty() && std::filesystem::exists(meta->FilePath)) {
                currentEntity.GetSkeletalMesh().ModelPath = meta->FilePath;
            }
        }
    } else if (token == "SKEL_CLIP_IDX") {
        int idx = 0;
        ss >> idx;
        if (currentEntity.HasSkeletalMesh()) currentEntity.GetSkeletalMesh().ActiveClipIndex = idx;
    } else if (token == "SKEL_SPEED") {
        float spd = 1.0f;
        ss >> spd;
        if (currentEntity.HasSkeletalMesh()) currentEntity.GetSkeletalMesh().PlaybackSpeed = spd;
    } else if (token == "SKEL_LOOP") {
        int loop = 1;
        ss >> loop;
        if (currentEntity.HasSkeletalMesh()) currentEntity.GetSkeletalMesh().Loop = (loop != 0);
    } else if (token == "SKEL_PLAYING") {
        int playing = 1;
        ss >> playing;
        if (currentEntity.HasSkeletalMesh()) currentEntity.GetSkeletalMesh().IsPlaying = (playing != 0);
    } else if (token == "SKEL_ALBEDO_TEX") {
        std::string tex = RestOfLine(ss);
        if (currentEntity.HasSkeletalMesh()) currentEntity.GetSkeletalMesh().AlbedoTexturePath = (tex == "none" ? "" : tex);
    } else if (token == "SKEL_PBR") {
        float met = 0.15f, rgh = 0.50f;
        ss >> met >> rgh;
        if (currentEntity.HasSkeletalMesh()) {
            currentEntity.GetSkeletalMesh().Metallic = met;
            currentEntity.GetSkeletalMesh().Roughness = rgh;
        }
    } else if (token == "SKEL_EXTRA_SOCKET") {
        BoneSocketAttachment ex;
        ss >> ex.BoneName >> ex.ChildID
           >> ex.OffsetPos.x >> ex.OffsetPos.y >> ex.OffsetPos.z
           >> ex.OffsetRot.x >> ex.OffsetRot.y >> ex.OffsetRot.z
           >> ex.OffsetScale.x >> ex.OffsetScale.y >> ex.OffsetScale.z;
        if (currentEntity.HasSkeletalMesh() && !ex.BoneName.empty() && ex.ChildID != 0) {
            currentEntity.GetSkeletalMesh().ExtraSockets.push_back(std::move(ex));
        }
    } else if (token == "SKEL_SOCKET_BONE") {
        std::string bname = RestOfLine(ss);
        if (currentEntity.HasSkeletalMesh()) currentEntity.GetSkeletalMesh().SocketBoneName = bname;
    } else if (token == "SKEL_SOCKET_CHILD") {
        uint32_t cid = 0;
        ss >> cid;
        if (currentEntity.HasSkeletalMesh()) currentEntity.GetSkeletalMesh().AttachedChildID = cid;
    } else if (token == "SKEL_SOCKET_POS") {
        float x = 0.0f, y = 0.0f, z = 0.0f;
        ss >> x >> y >> z;
        if (currentEntity.HasSkeletalMesh()) currentEntity.GetSkeletalMesh().SocketOffsetPos = {x, y, z};
    } else if (token == "SKEL_SOCKET_ROT") {
        float x = 0.0f, y = 0.0f, z = 0.0f;
        ss >> x >> y >> z;
        if (currentEntity.HasSkeletalMesh()) currentEntity.GetSkeletalMesh().SocketOffsetRot = {x, y, z};
    } else if (token == "SKEL_SOCKET_SCALE") {
        float x = 1.0f, y = 1.0f, z = 1.0f;
        ss >> x >> y >> z;
        if (currentEntity.HasSkeletalMesh()) currentEntity.GetSkeletalMesh().SocketOffsetScale = {x, y, z};
    } else if (token == "HAS_LIGHT") {
        int hasLight = 0;
        ss >> hasLight;
        if (hasLight != 0) {
            currentEntity.AddPointLight(PointLightComponent());
        }
    } else if (token == "LIGHT_COLOR") {
        float r = 1.0f, g = 1.0f, b = 1.0f;
        ss >> r >> g >> b;
        if (currentEntity.HasPointLight()) currentEntity.GetPointLight().Color = {r, g, b};
    } else if (token == "LIGHT_INTENSITY") {
        float intensity = 1.0f;
        ss >> intensity;
        if (currentEntity.HasPointLight()) currentEntity.GetPointLight().Intensity = intensity;
    } else if (token == "LIGHT_RADIUS") {
        float radius = 10.0f;
        ss >> radius;
        if (currentEntity.HasPointLight()) currentEntity.GetPointLight().Radius = radius;
    } else if (token == "LIGHT_FLICKERS") {
        int flickers = 0;
        ss >> flickers;
        if (currentEntity.HasPointLight()) currentEntity.GetPointLight().Flickers = (flickers != 0);
    } else if (token == "LIGHT_SPOT") {
        int isSpot = 0;
        ss >> isSpot;
        if (currentEntity.HasPointLight()) currentEntity.GetPointLight().IsSpotLight = (isSpot != 0);
    } else if (token == "LIGHT_INNER_CONE") {
        float innerDeg = 22.0f;
        ss >> innerDeg;
        if (currentEntity.HasPointLight()) currentEntity.GetPointLight().InnerConeAngle = innerDeg;
    } else if (token == "LIGHT_OUTER_CONE") {
        float outerDeg = 38.0f;
        ss >> outerDeg;
        if (currentEntity.HasPointLight()) currentEntity.GetPointLight().OuterConeAngle = outerDeg;
    } else if (token == "LIGHT_CAST_SHADOWS") {
        int cast = 0;
        ss >> cast;
        if (currentEntity.HasPointLight()) currentEntity.GetPointLight().CastShadows = (cast != 0);
    } else if (token == "HAS_INTERACTIVE") {
        int hasInter = 0;
        ss >> hasInter;
        if (hasInter != 0) {
            currentEntity.AddInteractive(InteractiveComponent());
        }
    } else if (token == "INTERACTIVE_TYPE") {
        int type = 0;
        ss >> type;
        if (currentEntity.HasInteractive()) currentEntity.GetInteractive().Type = static_cast<InteractiveType>(type);
    } else if (token == "INTERACTIVE_INDEX") {
        int idx = 0;
        ss >> idx;
        if (currentEntity.HasInteractive()) currentEntity.GetInteractive().Index = idx;
    } else if (token == "INTERACTIVE_LIT") {
        int lit = 1;
        ss >> lit;
        if (currentEntity.HasInteractive()) currentEntity.GetInteractive().IsLit = (lit != 0);
    } else if (token == "INTERACTIVE_HEALTH") {
        float hp = 100.0f, maxHp = 100.0f;
        ss >> hp >> maxHp;
        if (currentEntity.HasInteractive()) {
            currentEntity.GetInteractive().Health = hp;
            currentEntity.GetInteractive().MaxHealth = maxHp;
        }
        if (auto* r = rec()) { r->Health = hp; r->MaxHealth = maxHp; }
    } else if (token == "INTERACTIVE_PROMPT") {
        std::string pr = RestOfLine(ss);
        if (currentEntity.HasInteractive()) currentEntity.GetInteractive().PromptText = pr;
    } else if (token == "INTERACTIVE_CUSTOM_TAG") {
        std::string ctag = RestOfLine(ss);
        if (currentEntity.HasInteractive()) currentEntity.GetInteractive().CustomTag = ctag;
    } else if (token == "INTERACTIVE_TARGET_OFFSET") {
        float ox = 0.0f, oy = 4.0f, oz = 0.0f;
        ss >> ox >> oy >> oz;
        if (currentEntity.HasInteractive()) currentEntity.GetInteractive().TargetOffset = {ox, oy, oz};
    } else if (token == "INTERACTIVE_NOTE_TITLE") {
        std::string nt = RestOfLine(ss);
        if (currentEntity.HasInteractive()) currentEntity.GetInteractive().NoteTitle = nt;
    } else if (token == "INTERACTIVE_NOTE_BODY") {
        std::string nb = RestOfLine(ss);
        if (currentEntity.HasInteractive()) currentEntity.GetInteractive().NoteBody = nb;
    } else if (token == "HAS_COLLIDER") {
        int hasCol = 0;
        ss >> hasCol;
        if (hasCol != 0) {
            currentEntity.AddCollider(ColliderComponent());
        }
    } else if (token == "COLLIDER_ENABLED") {
        int en = 1;
        ss >> en;
        if (currentEntity.HasCollider()) currentEntity.GetCollider().Enabled = (en != 0);
    } else if (token == "COLLIDER_TYPE") {
        int type = 0;
        ss >> type;
        if (currentEntity.HasCollider()) currentEntity.GetCollider().Type = static_cast<ColliderType>(type);
    } else if (token == "COLLIDER_CENTER") {
        float x = 0.0f, y = 0.0f, z = 0.0f;
        ss >> x >> y >> z;
        if (currentEntity.HasCollider()) currentEntity.GetCollider().CenterOffset = {x, y, z};
    } else if (token == "COLLIDER_SIZE") {
        float x = 1.0f, y = 1.0f, z = 1.0f;
        ss >> x >> y >> z;
        if (currentEntity.HasCollider()) currentEntity.GetCollider().BoxSize = {x, y, z};
    } else if (token == "COLLIDER_RADIUS") {
        float r = 0.5f;
        ss >> r;
        if (currentEntity.HasCollider()) currentEntity.GetCollider().SphereRadius = r;
    } else if (token == "COLLIDER_WALKABLE") {
        int w = 1;
        ss >> w;
        if (currentEntity.HasCollider()) currentEntity.GetCollider().IsWalkable = (w != 0);
    } else if (token == "COLLIDER_TRIGGER") {
        int t = 0;
        ss >> t;
        if (currentEntity.HasCollider()) currentEntity.GetCollider().IsTrigger = (t != 0);
    } else if (token == "HAS_RIGIDBODY") {
        int v = 0; ss >> v;
        if (v != 0) if (auto* r = rec()) { r->HasRigidBody = true; r->RigidBody = RigidBodyComponent(); }
    } else if (token == "RB_DYNAMIC") {
        int v = 1; ss >> v; if (auto* r = rec()) r->RigidBody.IsDynamic = (v != 0);
    } else if (token == "RB_COLLIDER") {
        int v = 0; ss >> v; if (auto* r = rec()) r->RigidBody.Collider = static_cast<PhysicsColliderType>(v);
    } else if (token == "RB_MASS") {
        float v = 1.0f; ss >> v; if (auto* r = rec()) r->RigidBody.Mass = v;
    } else if (token == "RB_RESTITUTION") {
        float v = 0.35f; ss >> v; if (auto* r = rec()) r->RigidBody.Restitution = v;
    } else if (token == "RB_FRICTION") {
        float v = 0.55f; ss >> v; if (auto* r = rec()) r->RigidBody.Friction = v;
    } else if (token == "RB_GRAVITY_SCALE") {
        float v = 1.0f; ss >> v; if (auto* r = rec()) r->RigidBody.GravityScale = v;
    } else if (token == "RB_BOX_EXTENTS") {
        float x = 0.5f, y = 0.5f, z = 0.5f; ss >> x >> y >> z; if (auto* r = rec()) r->RigidBody.BoxExtents = {x, y, z};
    } else if (token == "RB_SPHERE_RADIUS") {
        float v = 0.5f; ss >> v; if (auto* r = rec()) r->RigidBody.SphereRadius = v;
    } else if (token == "RB_BUOYANCY") {
        float buo = 1.45f, ld = 1.25f, ad = 1.0f; ss >> buo >> ld >> ad;
        if (auto* r = rec()) {
            r->RigidBody.BuoyancyEnabled = true;
            r->RigidBody.Buoyancy = buo;
            r->RigidBody.LinearDragInWater = ld;
            r->RigidBody.AngularDragInWater = ad;
        }
    } else if (token == "HAS_VEHICLE") {
        int v = 0; ss >> v;
        if (v != 0) if (auto* r = rec()) { r->HasVehicle = true; r->Vehicle = VehicleComponent(); }
    } else if (token == "VEH_MOTO") {
        int v = 0; ss >> v; if (auto* r = rec()) r->Vehicle.IsMotorcycle = (v != 0);
    } else if (token == "VEH_MASS") {
        float v = 1400.0f; ss >> v; if (auto* r = rec()) r->Vehicle.Mass = v;
    } else if (token == "VEH_TORQUE") {
        float v = 650.0f; ss >> v; if (auto* r = rec()) r->Vehicle.MaxEngineTorque = v;
    } else if (token == "VEH_CHASSIS") {
        float x = 0.95f, y = 0.38f, z = 2.05f; ss >> x >> y >> z;
        if (auto* r = rec()) r->Vehicle.ChassisHalfExtents = {x, y, z};
    } else if (token == "HAS_SOFTBODY") {
        int v = 0; ss >> v;
        if (v != 0) if (auto* r = rec()) { r->HasSoftBody = true; r->SoftBody = SoftBodyComponent(); }
    } else if (token == "SB_GRID") {
        int gw = 8, gh = 8, pin = 1; float sx = 2.0f, sy = 1.5f; ss >> gw >> gh >> sx >> sy >> pin;
        if (auto* r = rec()) {
            r->SoftBody.GridWidth = gw; r->SoftBody.GridHeight = gh;
            r->SoftBody.Size = {sx, sy}; r->SoftBody.PinTopEdge = (pin != 0);
        }
    } else if (token == "SB_WIND") {
        float x = 0.0f, y = 0.0f, z = 0.0f; ss >> x >> y >> z;
        if (auto* r = rec()) r->SoftBody.WindVelocity = {x, y, z};
    } else if (token == "HAS_SCRIPT") {
        int v = 0; ss >> v;
        if (v != 0) if (auto* r = rec()) { r->HasScript = true; r->Script = ScriptComponent(); }
    } else if (token == "SCRIPT_ENABLED") {
        int v = 1; ss >> v; if (auto* r = rec()) r->Script.Enabled = (v != 0);
    } else if (token == "SCRIPT_PATH") {
        std::string pth = RestOfLine(ss); if (auto* r = rec()) r->Script.Path = pth;
    } else if (token == "HAS_VISUAL_FLOW") {
        int v = 0; ss >> v;
        if (v != 0) if (auto* r = rec()) { r->HasVisualFlow = true; r->VisualFlow = VisualFlowComponent(); }
    } else if (token == "VF_ENABLED") {
        int v = 1; ss >> v; if (auto* r = rec()) r->VisualFlow.Enabled = (v != 0);
    } else if (token == "VF_RULE_BEGIN") {
        if (auto* r = rec()) r->VisualFlow.Rules.emplace_back();
    } else if (token == "VF_RULE_NAME") {
        std::string n = RestOfLine(ss); if (auto* r = rec()) if (!r->VisualFlow.Rules.empty()) r->VisualFlow.Rules.back().Name = n;
    } else if (token == "VF_CANVAS_POS") {
        float x = 80, y = 100; ss >> x >> y; if (auto* r = rec()) if (!r->VisualFlow.Rules.empty()) r->VisualFlow.Rules.back().CanvasPos = {x, y};
    } else if (token == "VF_RULE_ENABLED") {
        int v = 1; ss >> v; if (auto* r = rec()) if (!r->VisualFlow.Rules.empty()) r->VisualFlow.Rules.back().Enabled = (v != 0);
    } else if (token == "VF_RULE_ONCE") {
        int v = 0; ss >> v; if (auto* r = rec()) if (!r->VisualFlow.Rules.empty()) r->VisualFlow.Rules.back().TriggerOnce = (v != 0);
    } else if (token == "VF_EVENT_TYPE") {
        int v = 0; ss >> v; if (auto* r = rec()) if (!r->VisualFlow.Rules.empty()) r->VisualFlow.Rules.back().EventType = static_cast<FlowEventType>(v);
    } else if (token == "VF_TRIGGER_DIST") {
        float v = 2.5f; ss >> v; if (auto* r = rec()) if (!r->VisualFlow.Rules.empty()) r->VisualFlow.Rules.back().TriggerDistance = v;
    } else if (token == "VF_KEY_CODE") {
        std::string k = RestOfLine(ss); if (auto* r = rec()) if (!r->VisualFlow.Rules.empty()) r->VisualFlow.Rules.back().KeyCode = k;
    } else if (token == "VF_TIMER_INTERVAL") {
        float v = 1.0f; ss >> v; if (auto* r = rec()) if (!r->VisualFlow.Rules.empty()) r->VisualFlow.Rules.back().TimerInterval = v;
    } else if (token == "VF_COND_TYPE") {
        int v = 0; ss >> v; if (auto* r = rec()) if (!r->VisualFlow.Rules.empty()) r->VisualFlow.Rules.back().ConditionType = static_cast<FlowConditionType>(v);
    } else if (token == "VF_COND_VAR") {
        std::string cv = RestOfLine(ss); if (auto* r = rec()) if (!r->VisualFlow.Rules.empty()) r->VisualFlow.Rules.back().ConditionVar = (cv == "none" ? "" : cv);
    } else if (token == "VF_COND_VAL") {
        float v = 0.0f; ss >> v; if (auto* r = rec()) if (!r->VisualFlow.Rules.empty()) r->VisualFlow.Rules.back().ConditionValue = v;
    } else if (token == "VF_ACTION_BEGIN") {
        if (auto* r = rec()) if (!r->VisualFlow.Rules.empty()) r->VisualFlow.Rules.back().Actions.emplace_back();
    } else if (token == "VF_ACT_TYPE") {
        int v = 0; ss >> v; if (auto* r = rec()) if (!r->VisualFlow.Rules.empty() && !r->VisualFlow.Rules.back().Actions.empty()) r->VisualFlow.Rules.back().Actions.back().Type = static_cast<FlowActionType>(v);
    } else if (token == "VF_ACT_STR") {
        std::string s = RestOfLine(ss); if (auto* r = rec()) if (!r->VisualFlow.Rules.empty() && !r->VisualFlow.Rules.back().Actions.empty()) r->VisualFlow.Rules.back().Actions.back().StringParam = (s == "none" ? "" : s);
    } else if (token == "VF_ACT_SUBSTR") {
        std::string s = RestOfLine(ss); if (auto* r = rec()) if (!r->VisualFlow.Rules.empty() && !r->VisualFlow.Rules.back().Actions.empty()) r->VisualFlow.Rules.back().Actions.back().SubStringParam = (s == "none" ? "" : s);
    } else if (token == "VF_ACT_VEC") {
        float x = 0, y = 0, z = 0; ss >> x >> y >> z; if (auto* r = rec()) if (!r->VisualFlow.Rules.empty() && !r->VisualFlow.Rules.back().Actions.empty()) r->VisualFlow.Rules.back().Actions.back().VecParam = {x, y, z};
    } else if (token == "VF_ACT_FLOAT") {
        float v = 1.0f; ss >> v; if (auto* r = rec()) if (!r->VisualFlow.Rules.empty() && !r->VisualFlow.Rules.back().Actions.empty()) r->VisualFlow.Rules.back().Actions.back().FloatParam = v;
    } else if (token == "VF_ACT_BOOL") {
        int v = 1; ss >> v; if (auto* r = rec()) if (!r->VisualFlow.Rules.empty() && !r->VisualFlow.Rules.back().Actions.empty()) r->VisualFlow.Rules.back().Actions.back().BoolParam = (v != 0);
    } else if (token == "HAS_TRIGGER") {
        int v = 0; ss >> v;
        if (v != 0) if (auto* r = rec()) { r->HasTriggerVolume = true; r->TriggerVolume = TriggerVolumeComponent(); }
    } else if (token == "TRIGGER_ACTION") {
        int v = 0; ss >> v; if (auto* r = rec()) r->TriggerVolume.Action = static_cast<TriggerAction>(v);
    } else if (token == "TRIGGER_CENTER") {
        float x = 0, y = 0, z = 0; ss >> x >> y >> z; if (auto* r = rec()) r->TriggerVolume.Center = {x, y, z};
    } else if (token == "TRIGGER_EXTENTS") {
        float x = 2, y = 2, z = 2; ss >> x >> y >> z; if (auto* r = rec()) r->TriggerVolume.Extents = {x, y, z};
    } else if (token == "TRIGGER_ONCE") {
        int v = 1; ss >> v; if (auto* r = rec()) r->TriggerVolume.TriggerOnce = (v != 0);
    } else if (token == "TRIGGER_COOLDOWN") {
        float v = 0; ss >> v; if (auto* r = rec()) r->TriggerVolume.Cooldown = v;
    } else if (token == "TRIGGER_MESSAGE") {
        std::string m = RestOfLine(ss); if (auto* r = rec()) r->TriggerVolume.EventMessage = m;
    } else if (token == "TRIGGER_TARGET_LEVEL") {
        std::string lvl = RestOfLine(ss); if (auto* r = rec()) r->TriggerVolume.TargetLevel = lvl;
    } else if (token == "TRIGGER_SCRIPT_EVENT") {
        std::string evt = RestOfLine(ss); if (auto* r = rec()) r->TriggerVolume.ScriptEvent = evt;
    } else if (token == "HAS_TERRAIN_COMP") {
        int v = 0; ss >> v;
        if (auto* r = rec()) {
            r->HasTerrainComponent = (v != 0);
            if (r->HasTerrainComponent) r->TerrainData = TerrainComponent();
        }
    } else if (token == "TC_ENABLED") {
        int v = 1; ss >> v;
        if (auto* r = rec()) r->TerrainData.Enabled = (v != 0);
    } else if (token == "TC_RES") {
        if (auto* r = rec()) ss >> r->TerrainData.Resolution;
    } else if (token == "TC_SIZE") {
        if (auto* r = rec()) ss >> r->TerrainData.WorldSize;
    } else if (token == "TC_HEIGHTSCALE") {
        if (auto* r = rec()) ss >> r->TerrainData.HeightScale;
    } else if (token == "TC_HEIGHTMAP") {
        std::string pth = RestOfLine(ss);
        if (auto* r = rec()) r->TerrainData.HeightmapPath = pth;
    } else if (token == "TC_HEIGHTS") {
        size_t sampleCount = 0;
        ss >> sampleCount;
        if (auto* r = rec()) {
            if (sampleCount > 0 && sampleCount <= 4u * 1024u * 1024u) {
                auto& samples = r->TerrainData.Heights;
                samples.assign(sampleCount, 0.0f);
                bool ok = true;
                for (size_t i = 0; i < sampleCount; ++i) {
                    if (!(ss >> samples[i])) { ok = false; break; }
                }
                if (ok) {
                    r->TerrainData.PendingRestore = true;
                } else {
                    samples.clear();
                }
            }
        }
    } else if (token == "HAS_AUDIO_SOURCE") {
        int v = 0; ss >> v;
        if (v != 0) if (auto* r = rec()) { r->HasAudioSource = true; r->AudioSource = AudioSourceComponent(); }
    } else if (token == "AUDIO_CLIP") {
        std::string p = RestOfLine(ss); if (auto* r = rec()) r->AudioSource.ClipPath = (p == "none" ? "" : p);
    } else if (token == "AUDIO_VOLUME") {
        float v = 1.0f; ss >> v; if (auto* r = rec()) r->AudioSource.Volume = v;
    } else if (token == "AUDIO_PITCH") {
        float v = 1.0f; ss >> v; if (auto* r = rec()) r->AudioSource.Pitch = v;
    } else if (token == "AUDIO_SPATIAL") {
        int v = 1; ss >> v; if (auto* r = rec()) r->AudioSource.Spatial3D = (v != 0);
    } else if (token == "AUDIO_MIN_DIST") {
        float v = 1.0f; ss >> v; if (auto* r = rec()) r->AudioSource.MinDistance = v;
    } else if (token == "AUDIO_MAX_DIST") {
        float v = 30.0f; ss >> v; if (auto* r = rec()) r->AudioSource.MaxDistance = v;
    } else if (token == "AUDIO_LOOP") {
        int v = 0; ss >> v; if (auto* r = rec()) r->AudioSource.Loop = (v != 0);
    } else if (token == "AUDIO_PLAY_ON_START") {
        int v = 0; ss >> v; if (auto* r = rec()) r->AudioSource.PlayOnStart = (v != 0);
    } else if (token == "HAS_CAMERA") {
        int v = 0; ss >> v;
        if (v != 0) if (auto* r = rec()) { r->HasCamera = true; r->Camera = CameraComponent(); }
    } else if (token == "CAM_FOV") {
        float v = 60.0f; ss >> v; if (auto* r = rec()) r->Camera.FOV = v;
    } else if (token == "CAM_NEAR") {
        float v = 0.1f; ss >> v; if (auto* r = rec()) r->Camera.NearPlane = v;
    } else if (token == "CAM_FAR") {
        float v = 500.0f; ss >> v; if (auto* r = rec()) r->Camera.FarPlane = v;
    } else if (token == "CAM_PRIMARY") {
        int v = 1; ss >> v; if (auto* r = rec()) r->Camera.IsPrimary = (v != 0);
    } else if (token == "CAM_ORTHO") {
        int v = 0; ss >> v; if (auto* r = rec()) r->Camera.IsOrthographic = (v != 0);
    } else if (token == "CAM_ORTHO_SIZE") {
        float v = 10.0f; ss >> v; if (auto* r = rec()) r->Camera.OrthoSize = v;
    } else if (token == "HAS_UI_CANVAS") {
        int v = 0; ss >> v;
        if (v != 0) if (auto* r = rec()) { r->HasUICanvas = true; r->UICanvasComp = UICanvasComponent(); }
    } else if (token == "UI_CANVAS_ENABLED") {
        int v = 1; ss >> v; if (auto* r = rec()) r->UICanvasComp.Enabled = (v != 0);
    } else if (token == "UI_CANVAS_PATH") {
        std::string path = RestOfLine(ss);
        if (auto* r = rec()) {
            r->UICanvasComp.CanvasAssetPath = (path == "none" ? "" : path);
            if (!r->UICanvasComp.CanvasAssetPath.empty()) {
                r->UICanvasComp.Canvas.Load(r->UICanvasComp.CanvasAssetPath);
            }
        }
    } else if (token == "UI_CANVAS_NAME") {
        std::string name; ss >> name; if (auto* r = rec()) r->UICanvasComp.Canvas.Name = name;
    } else if (token == "HAS_AI_CONTROLLER") {
        int v = 0; ss >> v;
        if (v != 0) if (auto* r = rec()) { r->HasAIController = true; r->AIController = AIControllerComponent(); }
    } else if (token == "AI_ENABLED") {
        int v = 1; ss >> v; if (auto* r = rec()) r->AIController.Enabled = (v != 0);
    } else if (token == "AI_STATE") {
        int v = 1; ss >> v; if (auto* r = rec()) r->AIController.State = static_cast<AIState>(v);
    } else if (token == "AI_PATROL_SPEED") {
        float v = 2.0f; ss >> v; if (auto* r = rec()) r->AIController.PatrolSpeed = v;
    } else if (token == "AI_CHASE_SPEED") {
        float v = 4.5f; ss >> v; if (auto* r = rec()) r->AIController.ChaseSpeed = v;
    } else if (token == "AI_ATTACK_RANGE") {
        float v = 1.8f; ss >> v; if (auto* r = rec()) r->AIController.AttackRange = v;
    } else if (token == "AI_ATTACK_COOLDOWN") {
        float v = 1.2f; ss >> v; if (auto* r = rec()) r->AIController.AttackCooldown = v;
    } else if (token == "AI_BT_NAME") {
        std::string name; ss >> name;
        if (auto* r = rec()) {
            r->AIController.BehaviorTreeName = (name == "none" ? "" : name);
            if (name.find("Ally") != std::string::npos || name.find("Friendly") != std::string::npos) {
                r->AIController.SquadTeam = 0;
            }
        }
    } else if (token == "HAS_POST_PROCESS_VOLUME") {
        int v = 0; ss >> v;
        if (v != 0) if (auto* r = rec()) { r->HasPostProcessVolume = true; r->PostProcessVolume = PostProcessVolumeComponent(); }
    } else if (token == "PP_ENABLED") {
        int v = 1; ss >> v; if (auto* r = rec()) r->PostProcessVolume.Enabled = (v != 0);
    } else if (token == "PP_UNBOUND") {
        int v = 0; ss >> v; if (auto* r = rec()) r->PostProcessVolume.IsUnbound = (v != 0);
    } else if (token == "PP_EXTENTS") {
        float x = 6, y = 4, z = 6; ss >> x >> y >> z; if (auto* r = rec()) r->PostProcessVolume.Extents = {x, y, z};
    } else if (token == "PP_PRIORITY") {
        float v = 1.0f; ss >> v; if (auto* r = rec()) r->PostProcessVolume.Priority = v;
    } else if (token == "PP_EXPOSURE") {
        float v = 1.0f; ss >> v; if (auto* r = rec()) r->PostProcessVolume.Exposure = v;
    } else if (token == "PP_CONTRAST") {
        float v = 1.0f; ss >> v; if (auto* r = rec()) r->PostProcessVolume.Contrast = v;
    } else if (token == "PP_SATURATION") {
        float v = 1.0f; ss >> v; if (auto* r = rec()) r->PostProcessVolume.Saturation = v;
    } else if (token == "PP_BLOOM") {
        int en = 1; float inten = 0.85f, thresh = 1.10f; ss >> en >> inten >> thresh;
        if (auto* r = rec()) { r->PostProcessVolume.EnableBloom = (en != 0); r->PostProcessVolume.BloomIntensity = inten; r->PostProcessVolume.BloomThreshold = thresh; }
    } else if (token == "PP_VIGNETTE") {
        int en = 1; float vig = 0.35f; ss >> en >> vig;
        if (auto* r = rec()) { r->PostProcessVolume.EnableVignette = (en != 0); r->PostProcessVolume.Vignette = vig; }
    } else if (token == "PP_CHROM_AB") {
        int en = 0; float ca = 0.005f; ss >> en >> ca;
        if (auto* r = rec()) { r->PostProcessVolume.EnableChromaticAberration = (en != 0); r->PostProcessVolume.ChromaticAberration = ca; }
    } else if (token == "PP_GRAIN") {
        int en = 0; float grain = 0.04f; ss >> en >> grain;
        if (auto* r = rec()) { r->PostProcessVolume.EnableFilmGrain = (en != 0); r->PostProcessVolume.FilmGrainIntensity = grain; }
    } else if (token == "PP_ANIME_GRADING") {
        int en = 0; ss >> en;
        if (auto* r = rec()) { r->PostProcessVolume.AnimeGrading = (en != 0); }
    } else if (token == "PP_RX580_HEADROOM") {
        int en = 0; ss >> en;
        if (auto* r = rec()) { r->PostProcessVolume.RX580Headroom = (en != 0); }
    } else if (token == "HAS_PARTICLE_EMITTER") {
        int v = 0; ss >> v;
        if (v != 0) if (auto* r = rec()) { r->HasParticleEmitter = true; r->ParticleEmitter = ParticleEmitterComponent(); }
    } else if (token == "PE_ENABLED") {
        int v = 1; ss >> v; if (auto* r = rec()) r->ParticleEmitter.Enabled = (v != 0);
    } else if (token == "PE_TYPE") {
        int t = 0; ss >> t; if (auto* r = rec()) r->ParticleEmitter.Type = static_cast<EmitterEffectType>(t);
    } else if (token == "PE_RATE") {
        float v = 35.0f; ss >> v; if (auto* r = rec()) r->ParticleEmitter.SpawnRate = v;
    } else if (token == "PE_TINT") {
        float rCol = 1, gCol = 1, bCol = 1; ss >> rCol >> gCol >> bCol; if (auto* r = rec()) r->ParticleEmitter.TintColor = {rCol, gCol, bCol};
    } else if (token == "PE_SIZE") {
        float v = 0.20f; ss >> v; if (auto* r = rec()) r->ParticleEmitter.ParticleSize = v;
    } else if (token == "PE_LIFETIME") {
        float v = 1.2f; ss >> v; if (auto* r = rec()) r->ParticleEmitter.Lifetime = v;
    } else if (token == "PE_SPEED") {
        float v = 1.4f; ss >> v; if (auto* r = rec()) r->ParticleEmitter.Speed = v;
    } else if (token == "PE_RADIUS") {
        float v = 0.40f; ss >> v; if (auto* r = rec()) r->ParticleEmitter.SpawnRadius = v;
    } else if (token == "HAS_GAUSSIAN_SPLAT") {
        int v = 0; ss >> v;
        if (v != 0) if (auto* r = rec()) { r->HasGaussianSplat = true; r->GaussianSplat = GaussianSplatComponent(); }
    } else if (token == "GS_ENABLED") {
        int v = 1; ss >> v; if (auto* r = rec()) r->GaussianSplat.Enabled = (v != 0);
    } else if (token == "GS_PATH") {
        std::string path = RestOfLine(ss); if (auto* r = rec()) r->GaussianSplat.SplatPath = path;
    } else if (token == "GS_SCALE") {
        float v = 1.0f; ss >> v; if (auto* r = rec()) r->GaussianSplat.SplatScale = v;
    } else if (token == "GS_ALPHA_CUTOFF") {
        float v = 0.005f; ss >> v; if (auto* r = rec()) r->GaussianSplat.AlphaCutoff = v;
    } else if (token == "GS_FLOOR_COLLIDER") {
        int v = 1; ss >> v; if (auto* r = rec()) r->GaussianSplat.GenerateFloorCollider = (v != 0);
    } else if (token == "GS_FLOOR_OFFSET") {
        float v = 0.0f; ss >> v; if (auto* r = rec()) r->GaussianSplat.FloorHeightOffset = v;
    } else if (token == "GS_CROP_ENABLED") {
        int v = 0; ss >> v; if (auto* r = rec()) r->GaussianSplat.EnableBoundingCrop = (v != 0);
    } else if (token == "GS_CROP_CENTER") {
        float x = 0, y = 0, z = 0; ss >> x >> y >> z; if (auto* r = rec()) r->GaussianSplat.CropCenter = {x, y, z};
    } else if (token == "GS_CROP_EXTENTS") {
        float x = 10, y = 10, z = 10; ss >> x >> y >> z; if (auto* r = rec()) r->GaussianSplat.CropHalfExtents = {x, y, z};
    } else if (token == "GS_FLOATER_MAX_SCALE") {
        float v = 0.0f; ss >> v; if (auto* r = rec()) r->GaussianSplat.MaxLocalSplatScale = v;
    } else if (token == "GS_FLOATER_MIN_OPACITY") {
        float v = 0.0f; ss >> v; if (auto* r = rec()) r->GaussianSplat.MinFloaterOpacity = v;
    } else if (token == "HAS_SURFEL_MODEL") {
        int v = 0; ss >> v;
        if (v != 0) if (auto* r = rec()) { r->HasSurfelModel = true; r->SurfelModel = SurfelComponent(); }
    } else if (token == "SURFEL_ENABLED") {
        int v = 1; ss >> v; if (auto* r = rec()) r->SurfelModel.Enabled = (v != 0);
    } else if (token == "SURFEL_PATH") {
        std::string path = RestOfLine(ss); if (auto* r = rec()) r->SurfelModel.SurfelPath = path;
    } else if (token == "SURFEL_SCALE") {
        float v = 1.0f; ss >> v; if (auto* r = rec()) r->SurfelModel.SurfelScale = v;
    } else if (token == "SURFEL_RADIUS_MUL") {
        float v = 1.0f; ss >> v; if (auto* r = rec()) r->SurfelModel.RadiusMultiplier = v;
    } else if (token == "SURFEL_COLLIDER") {
        int v = 1; ss >> v; if (auto* r = rec()) r->SurfelModel.GenerateCollider = (v != 0);
    } else if (token == "SURFEL_FLOOR_OFFSET") {
        float v = 0.0f; ss >> v; if (auto* r = rec()) r->SurfelModel.FloorHeightOffset = v;
    } else if (token == "HAS_DECAL") {
        int v = 0; ss >> v;
        if (v != 0) if (auto* r = rec()) { r->HasDecal = true; r->Decal = DecalComponent(); }
    } else if (token == "DEC_TEXTURE") {
        std::string path; ss >> path; if (auto* r = rec()) r->Decal.TexturePath = path;
    } else if (token == "DEC_COLOR") {
        float rCol = 1, gCol = 1, bCol = 1; ss >> rCol >> gCol >> bCol; if (auto* r = rec()) r->Decal.Color = {rCol, gCol, bCol};
    } else if (token == "DEC_OPACITY") {
        float v = 1.0f; ss >> v; if (auto* r = rec()) r->Decal.Opacity = v;
    } else if (token == "DEC_EMISSIVE") {
        float v = 0.0f; ss >> v; if (auto* r = rec()) r->Decal.Emissive = v;
    } else if (token == "DEC_SIZE") {
        float sx = 2.5f, sy = 2.0f, sz = 2.5f; ss >> sx >> sy >> sz; if (auto* r = rec()) r->Decal.Size = {sx, sy, sz};
    } else if (token == "DEC_PROJECT_FORWARD") {
        int v = 0; ss >> v; if (auto* r = rec()) r->Decal.ProjectForward = (v != 0);
    } else if (token == "DEC_ANGLE_FADE") {
        float v = 0.2f; ss >> v; if (auto* r = rec()) r->Decal.AngleFade = v;
    } else if (token == "HAS_DESTRUCTIBLE") {
        int v = 0; ss >> v; if (auto* r = rec()) r->HasDestructible = (v != 0);
    } else if (token == "DESTRUCT_HEALTH") {
        float hp = 50.0f, maxHp = 50.0f; ss >> hp >> maxHp;
        if (auto* r = rec()) { r->Destructible.Health = hp; r->Destructible.MaxHealth = maxHp; }
    } else if (token == "DESTRUCT_PIECES") {
        int v = 10; ss >> v; if (auto* r = rec()) r->Destructible.FracturePieces = v;
    } else if (token == "DESTRUCT_IMPULSE") {
        float v = 8.0f; ss >> v; if (auto* r = rec()) r->Destructible.ExplosionImpulse = v;
    } else if (token == "DESTRUCT_LIFETIME") {
        float v = 6.0f; ss >> v; if (auto* r = rec()) r->Destructible.DebrisLifetime = v;
    } else if (token == "HAS_LIP_SYNC") {
        int v = 0; ss >> v; if (auto* r = rec()) r->HasLipSync = (v != 0);
    } else if (token == "LIP_SYNC_INTENSITY") {
        float v = 1.0f; ss >> v; if (auto* r = rec()) r->LipSync.MasterIntensity = v;
    } else if (token == "LIP_SYNC_BLINK") {
        float v = 0.16f; ss >> v; if (auto* r = rec()) r->LipSync.BlinkDuration = v;
    } else if (token == "HAS_RIBBON_TRAIL") {
        int v = 0; ss >> v; if (auto* r = rec()) r->HasRibbonTrail = (v != 0);
    } else if (token == "RIBBON_LIFETIME") {
        float v = 0.35f; ss >> v; if (auto* r = rec()) r->RibbonTrail.Lifetime = v;
    } else if (token == "RIBBON_WIDTH") {
        float sw = 1.0f, ew = 0.0f; ss >> sw >> ew;
        if (auto* r = rec()) { r->RibbonTrail.StartWidth = sw; r->RibbonTrail.EndWidth = ew; }
    } else if (token == "RIBBON_BONE") {
        std::string bone; ss >> bone; if (auto* r = rec()) r->RibbonTrail.AttachBoneName = bone;
    }
}

bool SceneSerializer::Save(const std::string& filepath, const Scene& scene) {
    // Ensure parent directories exist
    try {
        std::filesystem::path p(filepath);
        if (p.has_parent_path()) {
            std::filesystem::create_directories(p.parent_path());
        }
    } catch (...) {}

    // Write to a temporary file first; only replace the real file once the write fully succeeded.
    const std::string tmpPath = filepath + ".tmp";
    std::ofstream file(tmpPath);
    if (!file.is_open()) {
        std::cerr << "[HELA ERROR] Failed to open scene file for writing: " << filepath << std::endl;
        return false;
    }

    file << "# HELA Engine Scene File v2.0\n";
    file << "# Generated by HELA Studio // Directed by RISINDU SANUTHAKA\n";
    file << "SCENE_VERSION 2\n";
    file << "SCENE_TITLE " << scene.GetSettings().Title << "\n";
    file << "CHARACTER_PROFILE " << scene.GetSettings().CharacterProfilePath << "\n";
    file << "WEAPONS_ENABLED " << (scene.AreWeaponsEnabled() ? 1 : 0) << "\n";
    file << "FIRST_PERSON " << (scene.IsFirstPerson() ? 1 : 0) << "\n";
    file << "DEFAULT_SHOWCASE_CONTROLS " << (scene.UseDefaultShowcaseControls() ? 1 : 0) << "\n";
    file << "GAMEPLAY_MODE " << static_cast<int>(scene.GetGameplayMode()) << "\n";
    file << std::fixed << std::setprecision(4);
    file << "TIME_OF_DAY " << scene.GetTimeOfDay() << "\n";
    file << "FOG_DENSITY " << scene.GetFogDensity() << "\n";
    file << "SUN_INTENSITY " << scene.GetSunIntensity() << "\n";
    if (std::fabs(scene.GetSunAzimuth()) > 0.001f) {
        file << "SUN_AZIMUTH " << scene.GetSunAzimuth() << "\n";
    }
    file << "HDRI_PATH " << (scene.GetHDRIPath().empty() ? "NONE" : scene.GetHDRIPath()) << "\n";
    file << "HDRI_INTENSITY " << scene.GetHDRIIntensity() << "\n";
    file << "HDRI_ROTATION " << scene.GetHDRIRotation() << "\n";
    // Heightmap terrain data (owned by the renderer, snapshotted per level)
    TerrainSnapshot terrainSnap = scene.GetTerrainSnapshot();
    const Terrain* terrain = scene.GetTerrain();
    if (terrain && terrain->IsInitialized() && !terrain->GetHeightSamples().empty() && (terrainSnap.HasData || scene.HasAnyTerrain())) {
        terrainSnap.HasData = true;
        terrainSnap.Resolution = terrain->GetResolution();
        terrainSnap.WorldSize = terrain->GetWorldWidth();
        terrainSnap.HeightScale = terrain->GetHeightScale();
        terrainSnap.Heights = terrain->GetHeightSamples();
        terrainSnap.UseDevGrid = terrain->GetUseDevGrid();
        for (int l = 0; l < 4; ++l) {
            const auto& lay = terrain->GetLayer(l);
            terrainSnap.LayerAlbedo[l] = lay.AlbedoPath;
            terrainSnap.LayerNormal[l] = lay.NormalPath;
            terrainSnap.LayerTiling[l] = lay.Tiling;
            terrainSnap.LayerRoughness[l] = lay.Roughness;
            terrainSnap.LayerTint[l] = lay.TintColor;
        }
    }
    file << "HAS_TERRAIN " << (terrainSnap.HasData ? 1 : 0) << "\n";
    if (terrainSnap.HasData) {
        file << "TERRAIN_RES " << terrainSnap.Resolution << "\n";
        file << "TERRAIN_SIZE " << terrainSnap.WorldSize << "\n";
        file << "TERRAIN_HEIGHTSCALE " << terrainSnap.HeightScale << "\n";
        file << "TERRAIN_DEVGRID " << (terrainSnap.UseDevGrid ? 1 : 0) << "\n";
        for (int l = 0; l < 4; ++l) {
            file << "TERRAIN_L" << l << " "
                 << (terrainSnap.LayerAlbedo[l].empty() ? "NONE" : terrainSnap.LayerAlbedo[l]) << " "
                 << (terrainSnap.LayerNormal[l].empty() ? "NONE" : terrainSnap.LayerNormal[l]) << " "
                 << terrainSnap.LayerTiling[l] << " "
                 << terrainSnap.LayerRoughness[l] << " "
                 << terrainSnap.LayerTint[l].x << " "
                 << terrainSnap.LayerTint[l].y << " "
                 << terrainSnap.LayerTint[l].z << "\n";
        }
        file << std::setprecision(4)
             << "TERRAIN_WATER " << (terrainSnap.WaterEnabled ? 1 : 0) << " "
             << terrainSnap.WaterCenter.x << " " << terrainSnap.WaterCenter.y << " " << terrainSnap.WaterCenter.z << " "
             << terrainSnap.WaterSize.x << " " << terrainSnap.WaterSize.y << " "
             << terrainSnap.WaterShallowColor.x << " " << terrainSnap.WaterShallowColor.y << " " << terrainSnap.WaterShallowColor.z << " "
             << terrainSnap.WaterDeepColor.x << " " << terrainSnap.WaterDeepColor.y << " " << terrainSnap.WaterDeepColor.z << "\n";
        file << std::setprecision(2);
        file << "TERRAIN_HEIGHTS " << terrainSnap.Heights.size();
        for (float h : terrainSnap.Heights) file << ' ' << h;
        file << "\n";
        file << std::fixed << std::setprecision(4);
    }

    file << "NUM_ENTITIES " << scene.GetEntities().size() << "\n\n";

    for (const auto& entity : scene.GetEntities()) {
        SerializeEntityRecord(file, entity);
    }

    file.flush();
    const bool writeOk = file.good();
    file.close();
    if (!writeOk) {
        std::cerr << "[HELA ERROR] Failed while writing scene file: " << tmpPath << std::endl;
        std::error_code rmEc; std::filesystem::remove(tmpPath, rmEc);
        return false;
    }
    {
        std::error_code ec;
        std::filesystem::rename(tmpPath, filepath, ec);
        if (ec) { // rename cannot overwrite on some platforms: remove then retry
            std::filesystem::remove(filepath, ec);
            std::filesystem::rename(tmpPath, filepath, ec);
            if (ec) {
                std::cerr << "[HELA ERROR] Failed to finalize scene file: " << filepath << std::endl;
                return false;
            }
        }
    }
    // Save sidecar terrain material paint splatmap (.paint) and procedural foliage (.foliage)
    if (terrain && terrain->IsInitialized() && !terrain->GetPaintCoverage().empty()) {
        terrain->SaveMaterialPaint(filepath + ".paint");
    }
    if (const FoliageSystem* fol = scene.GetFoliage()) {
        fol->SaveFoliage(filepath + ".foliage");
    }
    // Save sidecar Viewport UI Canvas (.ui) when widgets are authored on the Scene Canvas
    {
        const std::string uiSidecar = filepath + ".ui";
        if (!scene.GetHUDCanvas().GetElements().empty() || !scene.IsHUDCanvasEnabled()) {
            UICanvas copyCanvas = scene.GetHUDCanvas();
            copyCanvas.Enabled = scene.IsHUDCanvasEnabled();
            copyCanvas.Save(uiSidecar);
        } else if (std::filesystem::exists(uiSidecar)) {
            std::error_code rmUiEc;
            std::filesystem::remove(uiSidecar, rmUiEc);
        }
    }

    std::cout << "[HELA SCENE] Successfully saved scene with " << scene.GetEntities().size()
              << " actors to: " << filepath << std::endl;
    return true;
}

bool SceneSerializer::Load(const std::string& filepath, Scene& scene,
                           std::function<void(size_t current, size_t total, const std::string& entityName)> onEntity) {
    std::ifstream file(filepath);
    if (!file.is_open()) {
        std::cerr << "[HELA ERROR] Failed to open scene file for loading: " << filepath << std::endl;
        return false;
    }

    // Back up the current scene so a malformed file can never destroy it.
    const std::vector<EntityRecord> backupEntities = scene.GetEntities();
    scene.Clear();
    auto restoreBackup = [&]() { scene.GetEntities() = backupEntities; };

    std::string line;
    Entity currentEntity;
    bool inEntity = false;
    int fileVersion = 1;
    size_t declaredEntities = 0;
    bool declaredCount = false;
    size_t parsedEntities = 0;
    TerrainSnapshot terrainSnap;
    std::unordered_map<uint32_t, uint32_t> fileIdToRuntimeId;
    std::vector<std::pair<uint32_t, uint32_t>> pendingParents; // (runtimeChildID, fileParentID)

    while (std::getline(file, line)) {
        // Strip whitespace
        size_t first = line.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) continue;
        if (line[first] == '#') continue; // Skip comments

        std::string trimmed = line.substr(first);
        std::stringstream ss(trimmed);
        std::string token;
        ss >> token;

        if (token == "SCENE_VERSION") {
            ss >> fileVersion;
            if (fileVersion < 1 || fileVersion > 2) {
                std::cerr << "[HELA ERROR] Unsupported scene version " << fileVersion << " in " << filepath << std::endl;
                restoreBackup();
                return false;
            }
        } else if (token == "SCENE_TITLE") {
            std::string title;
            std::getline(ss, title);
            if (!title.empty() && title.front() == ' ') title.erase(0, 1);
            scene.GetSettings().Title = title;
        } else if (token == "CHARACTER_PROFILE") {
            std::string prof;
            ss >> prof;
            scene.GetSettings().CharacterProfilePath = prof;
        } else if (token == "WEAPONS_ENABLED") {
            int wep = 1;
            ss >> wep;
            scene.SetWeaponsEnabled(wep != 0);
        } else if (token == "FIRST_PERSON") {
            int fp = 0;
            ss >> fp;
            scene.SetFirstPerson(fp != 0);
        } else if (token == "DEFAULT_SHOWCASE_CONTROLS") {
            int sc = 1;
            ss >> sc;
            scene.SetUseDefaultShowcaseControls(sc != 0);
        } else if (token == "GAMEPLAY_MODE") {
            int gm = 0;
            ss >> gm;
            scene.SetGameplayMode(static_cast<GameplayMode>(gm));
        } else if (token == "TIME_OF_DAY") {
            float tod = 17.2f;
            ss >> tod;
            scene.SetTimeOfDay(tod);
        } else if (token == "FOG_DENSITY") {
            float fog = 0.85f;
            ss >> fog;
            scene.SetFogDensity(fog);
        } else if (token == "SUN_INTENSITY") {
            float sun = 1.0f;
            ss >> sun;
            scene.SetSunIntensity(sun);
        } else if (token == "SUN_AZIMUTH") {
            float sunAz = 0.0f;
            if (ss >> sunAz) scene.SetSunAzimuth(sunAz);
        } else if (token == "HDRI_PATH") {
            std::string hdri = RestOfLine(ss);
            if (hdri.size() >= 2 && hdri.front() == '"' && hdri.back() == '"') {
                hdri = hdri.substr(1, hdri.size() - 2);
            }
            if (hdri == "NONE" || hdri == "none") hdri.clear();
            scene.SetHDRIPath(hdri);
        } else if (token == "HDRI_INTENSITY") {
            float hdriInten = 1.0f;
            if (ss >> hdriInten) scene.SetHDRIIntensity(hdriInten);
        } else if (token == "HDRI_ROTATION") {
            float hdriRot = 0.0f;
            if (ss >> hdriRot) scene.SetHDRIRotation(hdriRot);
        } else if (token == "NUM_ENTITIES") {
            ss >> declaredEntities;
            declaredCount = !ss.fail();
        } else if (token == "HAS_TERRAIN") {
            int hasTerrain = 0;
            ss >> hasTerrain;
            terrainSnap.HasData = (hasTerrain != 0);
        } else if (token == "TERRAIN_RES") {
            ss >> terrainSnap.Resolution;
        } else if (token == "TERRAIN_SIZE") {
            ss >> terrainSnap.WorldSize;
        } else if (token == "TERRAIN_HEIGHTSCALE") {
            ss >> terrainSnap.HeightScale;
        } else if (token == "TERRAIN_DEVGRID") {
            int dg = 1;
            ss >> dg;
            terrainSnap.UseDevGrid = (dg != 0);
        } else if (token == "TERRAIN_L0" || token == "TERRAIN_L1" || token == "TERRAIN_L2" || token == "TERRAIN_L3") {
            int l = token[9] - '0';
            std::string alb, nrm;
            float til = 12.0f, rough = 0.85f, tr = 1.0f, tg = 1.0f, tb = 1.0f;
            ss >> alb >> nrm >> til >> rough >> tr >> tg >> tb;
            terrainSnap.LayerAlbedo[l] = (alb == "NONE" ? "" : alb);
            terrainSnap.LayerNormal[l] = (nrm == "NONE" ? "" : nrm);
            terrainSnap.LayerTiling[l] = til;
            terrainSnap.LayerRoughness[l] = rough;
            terrainSnap.LayerTint[l] = Vec3(tr, tg, tb);
        } else if (token == "TERRAIN_WATER") {
            int we = 0;
            ss >> we
               >> terrainSnap.WaterCenter.x >> terrainSnap.WaterCenter.y >> terrainSnap.WaterCenter.z
               >> terrainSnap.WaterSize.x >> terrainSnap.WaterSize.y
               >> terrainSnap.WaterShallowColor.x >> terrainSnap.WaterShallowColor.y >> terrainSnap.WaterShallowColor.z
               >> terrainSnap.WaterDeepColor.x >> terrainSnap.WaterDeepColor.y >> terrainSnap.WaterDeepColor.z;
            terrainSnap.WaterEnabled = (we != 0);
        } else if (token == "TERRAIN_HEIGHTS") {
            size_t sampleCount = 0;
            ss >> sampleCount;
            if (sampleCount > 0 && sampleCount <= 512u * 512u) {
                terrainSnap.Heights.resize(sampleCount);
                for (size_t i = 0; i < sampleCount; ++i) {
                    if (!(ss >> terrainSnap.Heights[i])) break;
                }
            }
        } else if (token == "ENTITY_START") {
            if (inEntity) {
                std::cerr << "[HELA ERROR] Malformed scene (nested ENTITY_START): " << filepath << std::endl;
                restoreBackup();
                return false;
            }
            ++parsedEntities;
            inEntity = true;
            currentEntity = scene.CreateEntity("New Entity");
        } else if (token == "ENTITY_END") {
            if (inEntity && onEntity) {
                onEntity(parsedEntities, declaredCount ? declaredEntities : parsedEntities, currentEntity.GetTag().Tag);
            }
            inEntity = false;
        } else if (inEntity && currentEntity.IsValid()) {
            ParseEntityField(token, ss, currentEntity, scene, &fileIdToRuntimeId, &pendingParents);
        }
    }

    file.close();

    if (inEntity) {
        std::cerr << "[HELA ERROR] Malformed scene (unterminated entity): " << filepath << std::endl;
        restoreBackup();
        return false;
    }
    if (parsedEntities == 0 && !declaredCount) {
        std::cerr << "[HELA ERROR] Not a valid HELA scene file: " << filepath << std::endl;
        restoreBackup();
        return false;
    }
    if (declaredCount && declaredEntities != parsedEntities) {
        std::cerr << "[HELA ERROR] Scene entity count mismatch (declared " << declaredEntities
                  << ", found " << parsedEntities << "): " << filepath << std::endl;
        restoreBackup();
        return false;
    }
    for (const auto& [childRuntimeId, fileParentId] : pendingParents) {
        auto it = fileIdToRuntimeId.find(fileParentId);
        uint32_t resolvedParent = (it != fileIdToRuntimeId.end()) ? it->second : fileParentId;
        if (resolvedParent != childRuntimeId && scene.FindRecord(resolvedParent) != nullptr) {
            if (EntityRecord* childRec = scene.FindRecord(childRuntimeId)) {
                childRec->ParentID = resolvedParent;
            }
        }
    }
    // Remap SkeletalMesh bone socket AttachedChildID + ExtraSockets through fileIdToRuntimeId
    for (auto& rec : scene.GetEntities()) {
        if (!rec.HasSkeletalMesh) continue;
        if (rec.SkeletalMesh.AttachedChildID != 0) {
            auto it = fileIdToRuntimeId.find(rec.SkeletalMesh.AttachedChildID);
            if (it != fileIdToRuntimeId.end()) {
                rec.SkeletalMesh.AttachedChildID = it->second;
            }
        }
        for (auto& ex : rec.SkeletalMesh.ExtraSockets) {
            if (ex.ChildID != 0) {
                auto it = fileIdToRuntimeId.find(ex.ChildID);
                if (it != fileIdToRuntimeId.end()) {
                    ex.ChildID = it->second;
                }
            }
        }
    }
    // The new file parsed successfully. Drop assets that were owned only by the outgoing
    // scene before restoring the incoming terrain and loading any new textures.
    if (Terrain* boundTerrain = scene.GetTerrain()) {
        boundTerrain->ClearAllLayerTextures();
    }
    ModelManager::PurgeUnused();
    MaterialManager::PurgeUnused();
    Texture2D::PurgeUnused();

    if (terrainSnap.HasData) {
        const size_t expected = static_cast<size_t>(terrainSnap.Resolution) * static_cast<size_t>(terrainSnap.Resolution);
        if (terrainSnap.Heights.size() == expected) {
            scene.SetTerrainSnapshot(terrainSnap);
            if (Terrain* terrain = scene.GetTerrain()) {
                terrain->SetHeightSamples(terrainSnap.Heights, terrainSnap.Resolution,
                                          terrainSnap.WorldSize, terrainSnap.HeightScale);
                terrain->SetUseDevGrid(terrainSnap.UseDevGrid);
                for (int l = 0; l < 4; ++l) {
                    // Empty paths clear the layer so textures from the previous scene never linger.
                    terrain->SetLayerTexture(l, terrainSnap.LayerAlbedo[l], terrainSnap.LayerNormal[l]);
                    auto& lay = terrain->GetLayer(l);
                    lay.Tiling = terrainSnap.LayerTiling[l];
                    lay.Roughness = terrainSnap.LayerRoughness[l];
                    lay.TintColor = terrainSnap.LayerTint[l];
                }
                if (std::filesystem::exists(filepath + ".paint")) {
                    terrain->LoadMaterialPaint(filepath + ".paint");
                    terrain->SetUseDevGrid(false);
                } else {
                    terrain->ClearMaterialPaint();
                }
            }
        } else {
            std::cerr << "[HELA WARN] Terrain heightmap in " << filepath
                      << " has an unexpected sample count; ignoring it." << std::endl;
            scene.SetTerrainSnapshot(TerrainSnapshot{});
            if (Terrain* terrain = scene.GetTerrain()) {
                terrain->Flatten(-0.45f);
                terrain->ClearMaterialPaint();
                terrain->ClearAllLayerTextures();
            }
        }
    } else if (terrainSnap.WaterEnabled) {
        // A scene can carry an authored water body without a heightmap terrain.
        // Preserve the water snapshot so the renderer can activate the water pass.
        scene.SetTerrainSnapshot(terrainSnap);
        if (Terrain* terrain = scene.GetTerrain()) {
            terrain->ClearAllLayerTextures();
        }
    } else {
        scene.SetTerrainSnapshot(TerrainSnapshot{});
        if (Terrain* terrain = scene.GetTerrain()) {
            terrain->Flatten(-0.45f);
            terrain->ClearMaterialPaint();
            terrain->ClearAllLayerTextures();
        }
    }

    if (FoliageSystem* fol = scene.GetFoliage()) {
        if (std::filesystem::exists(filepath + ".foliage") && fol->LoadFoliage(filepath + ".foliage")) {
            // Sidecar foliage loaded for this scene.
        } else {
            fol->ClearAllFoliage();
        }
    }

    if (scene.GetGameplayMode() == GameplayMode::Standard) {
        if (filepath.find("battle_royale") != std::string::npos) {
            scene.SetGameplayMode(GameplayMode::BattleRoyale);
        } else if (filepath.find("tlou") != std::string::npos || filepath.find("the_last_of_us") != std::string::npos) {
            scene.SetGameplayMode(GameplayMode::Survival);
        } else if (scene.IsFirstPerson() || filepath.find("first_person") != std::string::npos || filepath.find("dungeon_horror") != std::string::npos) {
            scene.SetGameplayMode(GameplayMode::FirstPerson);
        }
    }

    // Load optional sidecar Viewport UI Canvas (.ui)
    {
        const std::string uiSidecar = filepath + ".ui";
        if (std::filesystem::exists(uiSidecar)) {
            if (scene.GetHUDCanvas().Load(uiSidecar)) {
                scene.SetHUDCanvasEnabled(scene.GetHUDCanvas().Enabled);
            }
        }
    }

    std::cout << "[HELA SCENE] Successfully loaded scene with " << scene.GetEntities().size()
              << " actors from: " << filepath << std::endl;
    return true;
}

bool SceneSerializer::SavePrefab(const std::string& filepath, const Entity& entity, const Scene& scene) {
    if (!entity.IsValid()) return false;
    const EntityRecord* rec = scene.FindRecord(entity.GetID());
    if (!rec) return false;

    try {
        std::filesystem::path p(filepath);
        if (p.has_parent_path()) {
            std::filesystem::create_directories(p.parent_path());
        }
    } catch (...) {}

    std::ofstream file(filepath);
    if (!file.is_open()) {
        std::cerr << "[HELA ERROR] Failed to open prefab file for writing: " << filepath << std::endl;
        return false;
    }

    file << "# HELA Engine Prefab File v1.0\n";
    file << "# Generated by HELA Studio // Directed by RISINDU SANUTHAKA\n";
    file << "PREFAB_VERSION 1\n";
    file << "PREFAB_NAME " << (rec->Tag.Tag.empty() ? "Prefab" : rec->Tag.Tag) << "\n\n";

    SerializeEntityRecord(file, *rec);

    file.flush();
    const bool ok = file.good();
    file.close();
    if (ok) {
        AssetRegistry::Get().RegisterAsset(filepath, AssetType::Prefab);
        std::cout << "[HELA PREFAB] Successfully saved prefab: " << filepath << std::endl;
    }
    return ok;
}

Entity SceneSerializer::InstantiatePrefab(const std::string& filepath, Scene& scene,
                                         const Vec3& position, const Vec3& rotation, const Vec3& scale) {
    if (!std::filesystem::exists(filepath)) {
        std::cerr << "[HELA PREFAB] Cannot find prefab file: " << filepath << std::endl;
        return Entity();
    }

    std::ifstream file(filepath);
    if (!file.is_open()) {
        std::cerr << "[HELA PREFAB] Failed to open prefab file: " << filepath << std::endl;
        return Entity();
    }

    Entity createdEntity;
    bool inEntity = false;
    std::string line;

    while (std::getline(file, line)) {
        size_t first = line.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) continue;
        if (line[first] == '#') continue;

        std::string trimmed = line.substr(first);
        std::stringstream ss(trimmed);
        std::string token;
        ss >> token;

        if (token == "ENTITY_START") {
            inEntity = true;
            createdEntity = scene.CreateEntity("Prefab Actor");
        } else if (token == "ENTITY_END") {
            inEntity = false;
            break;
        } else if (inEntity && createdEntity.IsValid()) {
            ParseEntityField(token, ss, createdEntity, scene, nullptr, nullptr);
        }
    }

    if (createdEntity.IsValid()) {
        auto& tf = createdEntity.GetTransform();
        tf.Position = position;
        if (rotation.x != 0.0f || rotation.y != 0.0f || rotation.z != 0.0f) {
            tf.Rotation = rotation;
        }
        if (scale.x != 1.0f || scale.y != 1.0f || scale.z != 1.0f) {
            tf.Scale = scale;
        }
    }

    return createdEntity;
}

std::vector<std::string> SceneSerializer::GetAvailableScenes(const std::string& directory) {
    std::vector<std::string> scenes;
    try {
        if (std::filesystem::exists(directory) && std::filesystem::is_directory(directory)) {
            for (const auto& entry : std::filesystem::directory_iterator(directory)) {
                if (entry.is_regular_file() && entry.path().extension() == ".hela") {
                    scenes.push_back(entry.path().string());
                }
            }
        }
    } catch (...) {}
    return scenes;
}

} // namespace Hela
