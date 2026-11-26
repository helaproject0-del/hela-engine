#include "D3D12Device.h"
#include "RHI/RHIManager.h"
#include "Scene/Scene.h"
#include "Scene/Components.h"
#include "Renderer/Camera.h"
#include "Renderer/Renderer.h"
#include "Renderer/Model.h"
#include "Renderer/Texture.h"
#include "Renderer/Character.h"
#include "Renderer/Terrain.h"
#include "Renderer/Foliage.h"
#include "Renderer/Water.h"
#include "Renderer/ParticleSystem.h"
#include "Renderer/SpellSystem.h"
#include "Renderer/GaussianSplatting.h"
#include "Renderer/PostProcessing.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace Hela::RHI::D3D12 {

namespace {

constexpr float kPi = 3.14159265359f;

Mat4 BuildPerspectiveDX(float fovDegrees, float aspect, float zNear, float zFar) noexcept {
    Mat4 r;
    std::memset(r.m, 0, sizeof(r.m));
    const float rad = fovDegrees * (kPi / 180.0f);
    const float tanHalf = std::tan(rad * 0.5f);
    const float safeAspect = (aspect > 0.001f) ? aspect : 1.0f;
    const float invRange = 1.0f / std::max(zNear - zFar, -1e6f);

    r.m[0] = 1.0f / (safeAspect * tanHalf);
    r.m[5] = 1.0f / tanHalf;
    r.m[10] = zFar * invRange;
    r.m[11] = -1.0f;
    r.m[14] = (zNear * zFar) * invRange;
    return r;
}

Mat4 BuildOrthoDX(float left, float right, float bottom, float top, float zNear, float zFar) noexcept {
    Mat4 r = Mat4::Identity();
    r.m[0] = 2.0f / (right - left);
    r.m[5] = 2.0f / (top - bottom);
    r.m[10] = 1.0f / (zNear - zFar);
    r.m[12] = -(right + left) / (right - left);
    r.m[13] = -(top + bottom) / (top - bottom);
    r.m[14] = zNear / (zNear - zFar);
    return r;
}

Mat4 InvertMatrix4x4(const Mat4& mat) noexcept {
    const float* m = mat.m;
    float inv[16];

    inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] +
             m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
    inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] -
             m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
    inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] +
             m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] -
              m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];

    inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] -
             m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] +
             m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] -
             m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] +
              m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];

    inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] +
             m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
    inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] -
             m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
    inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] +
              m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
    inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] -
              m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];

    inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] -
             m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
    inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] +
             m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] -
              m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] +
              m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];

    float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    if (std::abs(det) < 1e-8f) {
        return Mat4::Identity();
    }
    const float invDet = 1.0f / det;
    Mat4 out;
    for (int i = 0; i < 16; ++i) {
        out.m[i] = inv[i] * invDet;
    }
    return out;
}

Vec3 TransformForwardFromEulerDegrees(const Vec3& rotDeg) noexcept {
    Mat4 rot = Mat4::RotateY(ToRadians(rotDeg.y)) *
               Mat4::RotateX(ToRadians(rotDeg.x)) *
               Mat4::RotateZ(ToRadians(rotDeg.z));
    return rot.TransformVector(Vec3(0.0f, 0.0f, -1.0f)).Normalized();
}

void ComputeAtmosphereFromTimeOfDay(
    float timeOfDay,
    float sunIntensityMult,
    Vec3& outSunDir,
    Vec3& outSunColor,
    float& outSunIntensity,
    Vec3& outAmbientColor,
    Vec3& outDefaultFogColor) noexcept {
    const float sunAngle = ((timeOfDay - 6.0f) / 12.0f) * kPi;
    outSunDir = Vec3(std::cos(sunAngle) * 0.65f, std::sin(sunAngle), -0.45f).Normalized();
    const float elevation = std::clamp(outSunDir.y, -0.25f, 1.0f);

    if (elevation > 0.25f) {
        outSunColor = { 1.0f, 0.96f, 0.88f };
        outSunIntensity = 3.2f * sunIntensityMult;
        outAmbientColor = { 0.22f, 0.26f, 0.36f };
        outDefaultFogColor = { 0.64f, 0.74f, 0.88f };
    } else if (elevation > -0.05f) {
        float t = std::clamp((elevation + 0.05f) / 0.30f, 0.0f, 1.0f);
        outSunColor = { 1.0f, 0.45f + 0.51f * t, 0.22f + 0.66f * t };
        outSunIntensity = (0.8f + 2.4f * t) * sunIntensityMult;
        outAmbientColor = { 0.14f + 0.08f * t, 0.12f + 0.14f * t, 0.22f + 0.14f * t };
        outDefaultFogColor = { 0.78f - 0.14f * t, 0.42f + 0.32f * t, 0.38f + 0.50f * t };
    } else {
        outSunDir = Vec3(0.35f, 0.48f, -0.55f).Normalized(); // Soft moonlight direction
        outSunColor = { 0.42f, 0.55f, 0.85f };
        outSunIntensity = 0.45f * sunIntensityMult;
        outAmbientColor = { 0.04f, 0.06f, 0.12f };
        outDefaultFogColor = { 0.04f, 0.06f, 0.11f };
    }
}

void AppendBillboardQuad(
    std::vector<D3D12BillboardVertex>& verts,
    const Vec3& center,
    const Vec3& right,
    const Vec3& up,
    float radius,
    const Vec4& color) {
    const Vec3 rx = right * radius;
    const Vec3 uy = up * radius;
    const Vec3 p0 = center - rx - uy;
    const Vec3 p1 = center + rx - uy;
    const Vec3 p2 = center + rx + uy;
    const Vec3 p3 = center - rx + uy;

    verts.push_back({ p0.x, p0.y, p0.z, 0.0f, 0.0f, color.x, color.y, color.z, color.w });
    verts.push_back({ p1.x, p1.y, p1.z, 1.0f, 0.0f, color.x, color.y, color.z, color.w });
    verts.push_back({ p2.x, p2.y, p2.z, 1.0f, 1.0f, color.x, color.y, color.z, color.w });

    verts.push_back({ p0.x, p0.y, p0.z, 0.0f, 0.0f, color.x, color.y, color.z, color.w });
    verts.push_back({ p2.x, p2.y, p2.z, 1.0f, 1.0f, color.x, color.y, color.z, color.w });
    verts.push_back({ p3.x, p3.y, p3.z, 0.0f, 1.0f, color.x, color.y, color.z, color.w });
}

struct RenderDrawItem {
    const D3D12MeshBuffer* Mesh = nullptr;
    D3D12ObjectConstants Constants = {};
    const float* BoneMatrixPtr = nullptr;
    uint32_t BoneCount = 0;
    bool CastsShadow = true;
    D3D12_GPU_DESCRIPTOR_HANDLE AlbedoSrv = {};
    D3D12_GPU_DESCRIPTOR_HANDLE NormalSrv = {};
    D3D12_GPU_DESCRIPTOR_HANDLE ArmSrv = {};
};

} // namespace

void D3D12Device::RetireMeshBuffer(D3D12MeshBuffer& mesh) {
    if (mesh.VertexBuffer || mesh.IndexBuffer) {
        m_RetiredTerrainMeshes.push_back({ std::move(mesh), m_LastSubmittedFenceValue });
        mesh = {};
    }
}

const std::vector<D3D12MeshBuffer>& D3D12Device::GetOrCreateModelSubmeshes(const ::Hela::Model* model) {
    static const std::vector<D3D12MeshBuffer> s_Empty;
    if (!model) return s_Empty;

    auto it = m_ModelSubmeshCache.find(model);
    if (it != m_ModelSubmeshCache.end()) {
        return it->second;
    }

    std::vector<D3D12MeshBuffer> created;
    const auto& submeshes = model->GetSubmeshes();
    created.reserve(submeshes.size());

    for (const auto& sub : submeshes) {
        if (sub.CPUBuffers_Vertices.empty()) {
            created.emplace_back();
            continue;
        }

        const bool isSkinned =
            (sub.CPUBuffers_SkinInfluences.size() == sub.CPUBuffers_Vertices.size()) &&
            (sub.SkinClusterCount > 0);

        D3D12MeshBuffer gpuBuf;
        if (isSkinned) {
            std::vector<D3D12SkinnedVertex> verts(sub.CPUBuffers_Vertices.size());
            for (size_t i = 0; i < sub.CPUBuffers_Vertices.size(); ++i) {
                const auto& src = sub.CPUBuffers_Vertices[i];
                const auto& inf = sub.CPUBuffers_SkinInfluences[i];
                D3D12SkinnedVertex& dst = verts[i];
                dst.x = src.Position.x; dst.y = src.Position.y; dst.z = src.Position.z;
                dst.nx = src.Normal.x; dst.ny = src.Normal.y; dst.nz = src.Normal.z;
                dst.u = src.TexCoord.u; dst.v = src.TexCoord.v;
                dst.r = 1.0f; dst.g = 1.0f; dst.b = 1.0f; dst.a = 0.0f;
                for (int b = 0; b < 4; ++b) {
                    dst.BoneIDs[b] = static_cast<int32_t>(inf.JointIndices[b]);
                    dst.BoneWeights[b] = inf.Weights[b];
                }
            }
            gpuBuf = CreateMeshBuffer(
                verts.data(),
                verts.size() * sizeof(D3D12SkinnedVertex),
                sizeof(D3D12SkinnedVertex),
                sub.CPUBuffers_Indices.empty() ? nullptr : sub.CPUBuffers_Indices.data(),
                static_cast<uint32_t>(sub.CPUBuffers_Indices.size()));
            gpuBuf.IsSkinned = true;
        } else {
            std::vector<D3D12Vertex> verts(sub.CPUBuffers_Vertices.size());
            for (size_t i = 0; i < sub.CPUBuffers_Vertices.size(); ++i) {
                const auto& src = sub.CPUBuffers_Vertices[i];
                D3D12Vertex& dst = verts[i];
                dst.x = src.Position.x; dst.y = src.Position.y; dst.z = src.Position.z;
                dst.nx = src.Normal.x; dst.ny = src.Normal.y; dst.nz = src.Normal.z;
                dst.u = src.TexCoord.u; dst.v = src.TexCoord.v;
                dst.r = 1.0f; dst.g = 1.0f; dst.b = 1.0f; dst.a = 0.0f;
            }
            gpuBuf = CreateMeshBuffer(
                verts.data(),
                verts.size() * sizeof(D3D12Vertex),
                sizeof(D3D12Vertex),
                sub.CPUBuffers_Indices.empty() ? nullptr : sub.CPUBuffers_Indices.data(),
                static_cast<uint32_t>(sub.CPUBuffers_Indices.size()));
            gpuBuf.IsSkinned = false;
        }

        gpuBuf.AlbedoSrv = m_DefaultWhiteSrvGpu;
        gpuBuf.NormalSrv = m_DefaultNormalSrvGpu;
        gpuBuf.ArmSrv = m_DefaultArmSrvGpu;

        if (sub.AlbedoMap) {
            if (uintptr_t h = sub.AlbedoMap->GetOrCreateDX12Handle()) {
                gpuBuf.AlbedoSrv.ptr = static_cast<UINT64>(h);
            }
        }
        if (sub.NormalMap) {
            if (uintptr_t h = sub.NormalMap->GetOrCreateDX12Handle()) {
                gpuBuf.NormalSrv.ptr = static_cast<UINT64>(h);
            }
        }
        if (sub.ORMMap) {
            if (uintptr_t h = sub.ORMMap->GetOrCreateDX12Handle()) {
                gpuBuf.ArmSrv.ptr = static_cast<UINT64>(h);
            }
        }

        created.push_back(std::move(gpuBuf));
    }

    auto [insertedIt, _] = m_ModelSubmeshCache.emplace(model, std::move(created));
    return insertedIt->second;
}

void D3D12Device::RenderScene(const void* scenePtr, const void* cameraPtr, float deltaTime) {
    if (!m_Initialized || !m_CommandList || !m_HdrTarget) return;

    // Garbage-collect retired GPU mesh buffers whose fence has completed
    const uint64_t completedFence = m_Fence ? m_Fence->GetCompletedValue() : 0;
    for (auto it = m_RetiredTerrainMeshes.begin(); it != m_RetiredTerrainMeshes.end();) {
        if (it->FenceValue <= completedFence) {
            it = m_RetiredTerrainMeshes.erase(it);
        } else {
            ++it;
        }
    }

    const auto* scene = static_cast<const ::Hela::Scene*>(scenePtr);
    const auto* camera = static_cast<const ::Hela::Camera3D*>(cameraPtr);
    auto* renderer = static_cast<::Hela::Renderer3D*>(m_RendererPtr);

    const float fullW = static_cast<float>(std::max(1u, m_Width));
    const float fullH = static_cast<float>(std::max(1u, m_Height));
    const float vpW = (m_ViewportWidth > 1.0f) ? m_ViewportWidth : fullW;
    const float vpH = (m_ViewportHeight > 1.0f) ? m_ViewportHeight : fullH;
    const float vpX = (m_ViewportWidth > 1.0f) ? m_ViewportX : 0.0f;
    const float vpY = (m_ViewportHeight > 1.0f) ? m_ViewportY : 0.0f;
    const float aspect = vpW / std::max(1.0f, vpH);

    // -------------------------------------------------------------------------
    // 1. Camera View & Projection (supports Editor Camera3D & Play Primary CameraComponent)
    // -------------------------------------------------------------------------
    Vec3 camPos = camera ? camera->GetPosition() : Vec3(0.0f, 3.0f, 10.0f);
    Mat4 viewMat = camera ? camera->GetViewMatrix() : Mat4::LookAt(camPos, Vec3(0.0f, 0.0f, 0.0f), Vec3(0.0f, 1.0f, 0.0f));
    float fovDeg = camera ? camera->GetFOV() : 50.0f;
    float nearPlane = 0.1f;
    float farPlane = 450.0f;

    if (scene && scene->IsPlaying()) {
        for (const auto& ent : scene->GetEntities()) {
            if (ent.Tag.Active && ent.HasCamera && ent.Camera.IsPrimary) {
                fovDeg = std::clamp(ent.Camera.FOV, 20.0f, 120.0f);
                nearPlane = std::max(0.05f, ent.Camera.NearPlane);
                farPlane = std::max(nearPlane + 10.0f, ent.Camera.FarPlane);
                Mat4 camWorld = scene->GetWorldTransform(ent.ID);
                camPos = { camWorld.m[12], camWorld.m[13], camWorld.m[14] };
                Vec3 fwd = camWorld.TransformVector(Vec3(0.0f, 0.0f, -1.0f)).Normalized();
                Vec3 up = camWorld.TransformVector(Vec3(0.0f, 1.0f, 0.0f)).Normalized();
                viewMat = Mat4::LookAt(camPos, camPos + fwd, up);
                break;
            }
        }
    }

    const Mat4 projMat = BuildPerspectiveDX(fovDeg, aspect, nearPlane, farPlane);
    const Mat4 viewProj = projMat * viewMat;
    const Mat4 invViewProj = InvertMatrix4x4(viewProj);

    const Vec3 camRight = { viewMat.m[0], viewMat.m[4], viewMat.m[8] };
    const Vec3 camUp = { viewMat.m[1], viewMat.m[5], viewMat.m[9] };

    // -------------------------------------------------------------------------
    // 2. Scene Constants, Atmosphere, Directional Shadow Matrix, Point & Spot Lights
    // -------------------------------------------------------------------------
    D3D12SceneConstants sceneCB = {};
    sceneCB.ViewProj = viewProj;
    sceneCB.InvViewProj = invViewProj;
    sceneCB.CameraPos = camPos;
    static float s_AccumTime = 0.0f;
    s_AccumTime += std::max(0.0f, deltaTime);
    sceneCB.Time = s_AccumTime;

    float tod = m_TimeOfDay;
    float sunMult = m_SunIntensityMultiplier;
    float fogDens = m_FogDensity;
    Vec3 customFog = m_FogColor;
    if (scene) {
        const auto& s = scene->GetSettings();
        tod = s.TimeOfDay;
        sunMult = s.SunIntensity;
        fogDens = s.FogDensity;
    }

    Vec3 sunDir, sunCol, ambientCol, defaultFog;
    float sunInt = 1.0f;
    ComputeAtmosphereFromTimeOfDay(tod, sunMult, sunDir, sunCol, sunInt, ambientCol, defaultFog);

    sceneCB.SunDir = sunDir;
    sceneCB.SunColor = sunCol;
    sceneCB.SunIntensity = sunInt;
    sceneCB.HasShadowMap = 1.0f;
    sceneCB.AmbientColor = ambientCol;
    sceneCB.FogDensity = fogDens;
    sceneCB.FogColor = (customFog.x + customFog.y + customFog.z > 0.01f) ? customFog : defaultFog;
    sceneCB.TimeOfDay = tod;
    sceneCB.ViewportSize = { vpW, vpH };
    sceneCB.InvViewportSize = { 1.0f / fullW, 1.0f / fullH };
    sceneCB.PlayerPos = camera ? camera->GetPlayerPosition() : camPos;
    sceneCB.WindStrength = 1.0f;
    sceneCB.LumenBounceIntensity = renderer ? renderer->GetLumenBounceIntensity() : 0.85f;
    sceneCB.LumenGroundBounce = renderer ? renderer->GetLumenGroundBounce() : 0.50f;

    // Texel-stabilized directional shadow matrix centered near focus
    Vec3 shadowFocus = camera ? camera->GetPlayerPosition() : Vec3(0.0f, 0.0f, 0.0f);
    shadowFocus.y = 0.5f;
    Vec3 lightUp = (std::abs(sunDir.y) > 0.95f) ? Vec3(0.0f, 0.0f, 1.0f) : Vec3(0.0f, 1.0f, 0.0f);
    constexpr float kShadowRadius = 28.0f;
    Mat4 lightView = Mat4::LookAt(shadowFocus + sunDir * 48.0f, shadowFocus, lightUp);
    const float worldUnitsPerTexel = (kShadowRadius * 2.0f) / static_cast<float>(SHADOW_MAP_SIZE);
    Vec3 shadowOrigin = lightView.TransformPoint(Vec3(0.0f, 0.0f, 0.0f));
    float subX = std::fmod(shadowOrigin.x, worldUnitsPerTexel);
    if (subX < 0.0f) subX += worldUnitsPerTexel;
    float subY = std::fmod(shadowOrigin.y, worldUnitsPerTexel);
    if (subY < 0.0f) subY += worldUnitsPerTexel;
    Mat4 lightProj = BuildOrthoDX(
        -kShadowRadius + subX, kShadowRadius + subX,
        -kShadowRadius + subY, kShadowRadius + subY,
        1.0f, 110.0f);
    sceneCB.LightSpaceMatrix = lightProj * lightView;

    // Collect closest 8 Point / Spot lights + active spell projectile lights
    struct LightCandidate {
        D3D12PointLight Data;
        float DistSq = 0.0f;
    };
    std::vector<LightCandidate> lightCandidates;
    if (scene) {
        for (const auto& ent : scene->GetEntities()) {
            if (!ent.Tag.Active || !ent.HasPointLight || ent.PointLight.Intensity <= 0.001f) continue;
            Vec3 pos = scene->GetWorldPosition(ent.ID);
            float flicker = ent.PointLight.Flickers
                ? (0.88f + 0.12f * std::sin(s_AccumTime * std::max(1.0f, ent.PointLight.FlickerSpeed)))
                : 1.0f;
            LightCandidate cand;
            cand.Data.Position = pos;
            cand.Data.Intensity = ent.PointLight.Intensity * flicker;
            cand.Data.Color = ent.PointLight.Color;
            cand.Data.Radius = ent.PointLight.Radius;
            if (ent.PointLight.IsSpotLight) {
                cand.Data.IsSpotLight = 1.0f;
                cand.Data.Direction = TransformForwardFromEulerDegrees(ent.Transform.Rotation);
                float innerRad = ToRadians(std::clamp(ent.PointLight.InnerConeAngle, 1.0f, 89.0f));
                float outerRad = ToRadians(std::clamp(ent.PointLight.OuterConeAngle, ent.PointLight.InnerConeAngle + 0.5f, 89.5f));
                cand.Data.InnerConeCos = std::cos(innerRad);
                cand.Data.OuterConeCos = std::cos(outerRad);
            }
            cand.DistSq = (pos - camPos).LengthSquared();
            lightCandidates.push_back(cand);
        }
    }
    if (renderer && renderer->GetSpellSystem()) {
        for (const auto& proj : renderer->GetSpellSystem()->GetProjectiles()) {
            if (!proj.Active) continue;
            LightCandidate cand;
            cand.Data.Position = proj.Position;
            cand.Data.Intensity = proj.LightIntensity;
            cand.Data.Color = { proj.Color.x, proj.Color.y, proj.Color.z };
            cand.Data.Radius = 9.0f;
            cand.DistSq = (proj.Position - camPos).LengthSquared();
            lightCandidates.push_back(cand);
        }
        for (const auto& flash : renderer->GetSpellSystem()->GetFlashes()) {
            if (!flash.Active) continue;
            float fade = 1.0f - std::clamp(flash.Life / std::max(0.01f, flash.MaxLife), 0.0f, 1.0f);
            LightCandidate cand;
            cand.Data.Position = flash.Position;
            cand.Data.Intensity = flash.Intensity * fade;
            cand.Data.Color = flash.Color;
            cand.Data.Radius = 11.0f;
            cand.DistSq = (flash.Position - camPos).LengthSquared();
            lightCandidates.push_back(cand);
        }
    }
    std::sort(lightCandidates.begin(), lightCandidates.end(), [](const LightCandidate& a, const LightCandidate& b) {
        return a.DistSq < b.DistSq;
    });
    const uint32_t activeLightCount = static_cast<uint32_t>(std::min<size_t>(lightCandidates.size(), 8));
    sceneCB.NumPointLights = static_cast<float>(activeLightCount);
    for (uint32_t i = 0; i < activeLightCount; ++i) {
        sceneCB.Lights[i] = lightCandidates[i].Data;
    }

    if (m_SceneConstantBufferMapped[m_FrameIndex]) {
        std::memcpy(m_SceneConstantBufferMapped[m_FrameIndex], &sceneCB, sizeof(D3D12SceneConstants));
    }

    // -------------------------------------------------------------------------
    // 3. Gather Scene Draw Items, Skinned Parts, Decals & 3D Gaussian Splats
    // -------------------------------------------------------------------------
    std::vector<RenderDrawItem> opaqueItems;
    std::vector<RenderDrawItem> skinnedItems;
    std::vector<RenderDrawItem> decalItems;
    std::vector<D3D12BillboardVertex> splatVertices;

    auto resolveTextureSrv = [&](const std::string& path, D3D12TextureRole role, D3D12_GPU_DESCRIPTOR_HANDLE fallback) {
        if (path.empty()) return fallback;
        D3D12_GPU_DESCRIPTOR_HANDLE h = GetOrCreateCustomTexture("", path, role);
        return (h.ptr != 0) ? h : fallback;
    };

    auto pushModelSubmeshes = [&](const Model* mdl,
                                  const D3D12ObjectConstants& baseCB,
                                  bool castsShadow,
                                  bool allowSkinning,
                                  D3D12_GPU_DESCRIPTOR_HANDLE ovAlbedo,
                                  D3D12_GPU_DESCRIPTOR_HANDLE ovNormal,
                                  D3D12_GPU_DESCRIPTOR_HANDLE ovArm) {
        if (!mdl) return;
        const auto& subs = GetOrCreateModelSubmeshes(mdl);
        const auto& modelSubs = mdl->GetSubmeshes();
        for (size_t si = 0; si < subs.size(); ++si) {
            if (subs[si].VertexCount == 0) continue;
            RenderDrawItem item;
            item.Mesh = &subs[si];
            item.Constants = baseCB;
            item.CastsShadow = castsShadow;
            item.AlbedoSrv = ovAlbedo.ptr ? ovAlbedo : subs[si].AlbedoSrv;
            item.NormalSrv = ovNormal.ptr ? ovNormal : subs[si].NormalSrv;
            item.ArmSrv = ovArm.ptr ? ovArm : subs[si].ArmSrv;
            if (allowSkinning && subs[si].IsSkinned && si < modelSubs.size() && !modelSubs[si].SkinMatrixData.empty()) {
                item.Constants.IsSkinned = 1.0f;
                item.BoneMatrixPtr = modelSubs[si].SkinMatrixData.data();
                item.BoneCount = static_cast<uint32_t>(std::min<size_t>(128, modelSubs[si].SkinMatrixData.size() / 16));
                skinnedItems.push_back(item);
            } else {
                opaqueItems.push_back(item);
            }
        }
    };

    const bool hasHeroCharacter = (renderer && renderer->GetCharacter() != nullptr && scene && !scene->IsFirstPerson());
    if (scene) {
        opaqueItems.reserve(scene->GetEntities().size() + 16);
        for (const auto& ent : scene->GetEntities()) {
            if (!ent.Tag.Active) continue;

            const Mat4 world = scene->GetWorldTransform(ent.ID);
            const Mat4 invWorld = InvertMatrix4x4(world);

            // Decal volumes
            if (ent.HasDecal && ent.Decal.Opacity > 0.005f) {
                const Mat4 decalWorld = world * Mat4::Scale(ent.Decal.Size);
                RenderDrawItem dec;
                dec.Mesh = &m_CubeMesh;
                dec.Constants.World = decalWorld;
                dec.Constants.InvWorld = InvertMatrix4x4(decalWorld);
                dec.Constants.Albedo = { ent.Decal.Color.x, ent.Decal.Color.y, ent.Decal.Color.z, 1.0f };
                dec.Constants.EmissiveColor = ent.Decal.Color;
                dec.Constants.EmissiveStrength = ent.Decal.Emissive;
                dec.Constants.UVScale = 1.0f;
                dec.Constants.Opacity = ent.Decal.Opacity;
                D3D12_GPU_DESCRIPTOR_HANDLE decSrv = {};
                if (ent.Decal.Texture) {
                    decSrv.ptr = static_cast<UINT64>(ent.Decal.Texture->GetOrCreateDX12Handle());
                }
                dec.AlbedoSrv = decSrv.ptr ? decSrv : resolveTextureSrv(ent.Decal.TexturePath, D3D12TextureRole::Albedo, m_DefaultWhiteSrvGpu);
                dec.NormalSrv = m_DefaultNormalSrvGpu;
                dec.ArmSrv = m_DefaultArmSrvGpu;
                dec.CastsShadow = false;
                decalItems.push_back(dec);
            }

            // 3D Gaussian Splat entities
            if (ent.HasGaussianSplat && ent.GaussianSplat.Enabled && !ent.GaussianSplat.SplatPath.empty()) {
                if (renderer && renderer->GetGaussianSplatSystem()) {
                    auto splatModel = renderer->GetGaussianSplatSystem()->GetOrLoadModel(ent.GaussianSplat.SplatPath);
                    if (splatModel && !splatModel->Gaussians.empty()) {
                        struct SplatSortItem { float DistSq; size_t Index; Vec3 WorldPos; };
                        std::vector<SplatSortItem> sorted;
                        sorted.reserve(std::min<size_t>(splatModel->Gaussians.size(), 1800));
                        const size_t step = std::max<size_t>(1, splatModel->Gaussians.size() / 1800);
                        for (size_t gi = 0; gi < splatModel->Gaussians.size(); gi += step) {
                            const auto& g = splatModel->Gaussians[gi];
                            if (g.Opacity < ent.GaussianSplat.AlphaCutoff) continue;
                            Vec3 wp = world.TransformPoint(g.Position);
                            sorted.push_back({ (wp - camPos).LengthSquared(), gi, wp });
                        }
                        std::sort(sorted.begin(), sorted.end(), [](const SplatSortItem& a, const SplatSortItem& b) {
                            return a.DistSq > b.DistSq;
                        });
                        for (const auto& sItem : sorted) {
                            const auto& g = splatModel->Gaussians[sItem.Index];
                            float rad = std::max(0.015f, ((g.Scale.x + g.Scale.y + g.Scale.z) / 3.0f) * ent.GaussianSplat.SplatScale * 1.8f);
                            AppendBillboardQuad(splatVertices, sItem.WorldPos, camRight, camUp, rad,
                                { g.Color.x, g.Color.y, g.Color.z, std::clamp(g.Opacity, 0.0f, 1.0f) });
                        }
                    }
                }
            }

            D3D12ObjectConstants objCB = {};
            objCB.World = world;
            objCB.InvWorld = invWorld;
            objCB.Albedo = { ent.Mesh.BaseColor.x, ent.Mesh.BaseColor.y, ent.Mesh.BaseColor.z, 1.0f };
            objCB.EmissiveColor = ent.Mesh.BaseColor;
            objCB.EmissiveStrength = ent.Mesh.Emissive;
            objCB.Metallic = ent.Mesh.Metallic;
            objCB.Roughness = ent.Mesh.Roughness;
            objCB.AO = ent.Mesh.AO;
            objCB.UVScale = (ent.Mesh.UVScale.x + ent.Mesh.UVScale.y) * 0.5f;
            objCB.UseTriplanar = ent.Mesh.UseTriplanar ? 1.0f : 0.0f;
            objCB.Opacity = 1.0f;

            // Skeletal NPC / Prop entities
            if (ent.HasSkeletalMesh && ent.SkeletalMesh.Enabled && !ent.SkeletalMesh.ModelPath.empty()) {
                if (auto skelModel = ModelManager::GetOrLoadModel(ent.SkeletalMesh.ModelPath)) {
                    if (!ent.SkeletalMesh.CachedPoseData.empty()) {
                        AnimPose npcPose;
                        npcPose.Data = ent.SkeletalMesh.CachedPoseData;
                        skelModel->ApplyAnimationPose(npcPose);
                    }
                    D3D12_GPU_DESCRIPTOR_HANDLE ovAlbedo = {};
                    if (!ent.SkeletalMesh.AlbedoTexturePath.empty()) {
                        ovAlbedo = resolveTextureSrv(ent.SkeletalMesh.AlbedoTexturePath, D3D12TextureRole::Albedo, {});
                    }
                    pushModelSubmeshes(skelModel.get(), objCB, ent.SkeletalMesh.CastsShadow, true, ovAlbedo, {}, {});
                    continue;
                }
            }

            // Skip placeholder player cube when CharacterModel renders hero meshes
            if (hasHeroCharacter && ent.IsPlayer && ent.Mesh.Shape != MeshShape::CustomModel) {
                continue;
            }

            // Unreal Engine-Style 3D Cinema Camera Rig (Editor Mode Only)
            const bool isCamActor = ent.HasCamera || (ent.Tag.Tag.find("Camera") != std::string::npos);
            if (isCamActor && camera && camera->IsFlyMode()) {
                const bool isPiloted = (renderer && renderer->GetPilotedCameraEntityID() == ent.ID) ||
                                       ((scene->GetWorldPosition(ent.ID) - camPos).LengthSquared() < 0.04f);
                if (!isPiloted) {
                    const bool isSelCam = (renderer && renderer->GetSelectedCameraEntityID() == ent.ID);
                    std::vector<CharacterRenderPart> camParts;
                    Renderer3D::CollectCameraActorRenderParts(world, isSelCam, camParts);
                    for (const auto& part : camParts) {
                        const D3D12MeshBuffer* partMesh = &m_CubeMesh;
                        if (part.Primitive == CharacterPartPrimitive::Sphere)        partMesh = &m_SphereMesh;
                        else if (part.Primitive == CharacterPartPrimitive::Cylinder) partMesh = &m_CylinderMesh;
                        if (partMesh && partMesh->VertexCount > 0) {
                            RenderDrawItem item;
                            item.Mesh = partMesh;
                            item.Constants.World = part.WorldTransform;
                            item.Constants.InvWorld = InvertMatrix4x4(part.WorldTransform);
                            item.Constants.Albedo = { part.BaseColor.x, part.BaseColor.y, part.BaseColor.z, 1.0f };
                            item.Constants.EmissiveColor = part.BaseColor;
                            item.Constants.EmissiveStrength = part.Emissive;
                            item.Constants.Metallic = part.Metallic;
                            item.Constants.Roughness = part.Roughness;
                            item.Constants.AO = part.AO;
                            item.Constants.UVScale = 1.0f;
                            item.Constants.UseTriplanar = 0.0f;
                            item.Constants.Opacity = 1.0f;
                            item.CastsShadow = false;
                            item.AlbedoSrv = m_DefaultWhiteSrvGpu;
                            item.NormalSrv = m_DefaultNormalSrvGpu;
                            item.ArmSrv = m_DefaultArmSrvGpu;
                            opaqueItems.push_back(item);
                        }
                    }
                }
            }

            if (!ent.HasMesh || ent.Mesh.Shape == MeshShape::None) continue;

            D3D12_GPU_DESCRIPTOR_HANDLE matAlbedo = resolveTextureSrv(ent.Mesh.AlbedoTexturePath, D3D12TextureRole::Albedo, m_DefaultWhiteSrvGpu);
            D3D12_GPU_DESCRIPTOR_HANDLE matNormal = resolveTextureSrv(ent.Mesh.NormalTexturePath, D3D12TextureRole::Normal, m_DefaultNormalSrvGpu);
            D3D12_GPU_DESCRIPTOR_HANDLE matArm = resolveTextureSrv(ent.Mesh.RoughnessTexturePath, D3D12TextureRole::ARM, m_DefaultArmSrvGpu);

            if (ent.Mesh.Shape == MeshShape::CustomModel && !ent.Mesh.ModelPath.empty()) {
                auto loadedModel = ModelManager::GetOrLoadModel(ent.Mesh.ModelPath);
                if (loadedModel && !loadedModel->GetSubmeshes().empty()) {
                    D3D12_GPU_DESCRIPTOR_HANDLE ovAlbedo = ent.Mesh.AlbedoTexturePath.empty() ? D3D12_GPU_DESCRIPTOR_HANDLE{} : matAlbedo;
                    D3D12_GPU_DESCRIPTOR_HANDLE ovNormal = ent.Mesh.NormalTexturePath.empty() ? D3D12_GPU_DESCRIPTOR_HANDLE{} : matNormal;
                    D3D12_GPU_DESCRIPTOR_HANDLE ovArm = ent.Mesh.RoughnessTexturePath.empty() ? D3D12_GPU_DESCRIPTOR_HANDLE{} : matArm;
                    pushModelSubmeshes(loadedModel.get(), objCB, ent.Mesh.CastsShadow, true, ovAlbedo, ovNormal, ovArm);
                    continue;
                }
            }

            const D3D12MeshBuffer* primMesh = &m_CubeMesh;
            switch (ent.Mesh.Shape) {
                case MeshShape::Cube: primMesh = &m_CubeMesh; break;
                case MeshShape::Sphere: primMesh = &m_SphereMesh; break;
                case MeshShape::Cylinder: primMesh = &m_CylinderMesh; break;
                case MeshShape::CustomModel:
                case MeshShape::None:
                    primMesh = &m_CubeMesh;
                    break;
            }
            if (primMesh && primMesh->VertexCount > 0) {
                RenderDrawItem item;
                item.Mesh = primMesh;
                item.Constants = objCB;
                item.CastsShadow = ent.Mesh.CastsShadow;
                item.AlbedoSrv = matAlbedo;
                item.NormalSrv = matNormal;
                item.ArmSrv = matArm;
                opaqueItems.push_back(item);
            }
        }
    }

    // Hero CharacterModel articulated mannequin + custom skinned hero + equipped weapons
    if (hasHeroCharacter && camera) {
        std::vector<CharacterRenderPart> parts;
        renderer->GetCharacter()->CollectD3D12RenderParts(*camera, false, parts);
        for (const auto& part : parts) {
            D3D12ObjectConstants partCB = {};
            partCB.World = part.WorldTransform;
            partCB.InvWorld = InvertMatrix4x4(part.WorldTransform);
            partCB.Albedo = { part.BaseColor.x, part.BaseColor.y, part.BaseColor.z, 1.0f };
            partCB.EmissiveColor = part.BaseColor;
            partCB.EmissiveStrength = part.Emissive;
            partCB.Metallic = part.Metallic;
            partCB.Roughness = part.Roughness;
            partCB.AO = part.AO;
            partCB.UVScale = 1.0f;
            partCB.Opacity = 1.0f;

            D3D12_GPU_DESCRIPTOR_HANDLE ovAlbedo = {};
            if (part.AlbedoTex) ovAlbedo.ptr = static_cast<UINT64>(part.AlbedoTex->GetOrCreateDX12Handle());
            D3D12_GPU_DESCRIPTOR_HANDLE ovNormal = {};
            if (part.NormalTex) ovNormal.ptr = static_cast<UINT64>(part.NormalTex->GetOrCreateDX12Handle());
            D3D12_GPU_DESCRIPTOR_HANDLE ovArm = {};
            if (part.ArmTex) ovArm.ptr = static_cast<UINT64>(part.ArmTex->GetOrCreateDX12Handle());

            if (part.Primitive == CharacterPartPrimitive::ModelAsset && part.MeshModel) {
                pushModelSubmeshes(part.MeshModel, partCB, true, part.UseSkinning, ovAlbedo, ovNormal, ovArm);
            } else {
                const D3D12MeshBuffer* shapeMesh = &m_CubeMesh;
                if (part.Primitive == CharacterPartPrimitive::Sphere) shapeMesh = &m_SphereMesh;
                else if (part.Primitive == CharacterPartPrimitive::Cylinder) shapeMesh = &m_CylinderMesh;
                RenderDrawItem item;
                item.Mesh = shapeMesh;
                item.Constants = partCB;
                item.CastsShadow = true;
                item.AlbedoSrv = ovAlbedo.ptr ? ovAlbedo : m_DefaultWhiteSrvGpu;
                item.NormalSrv = ovNormal.ptr ? ovNormal : m_DefaultNormalSrvGpu;
                item.ArmSrv = ovArm.ptr ? ovArm : m_DefaultArmSrvGpu;
                opaqueItems.push_back(item);
            }
        }
    }

    // -------------------------------------------------------------------------
    // 4. Sync Terrain, Foliage & Water GPU Buffers on Revision Change
    // -------------------------------------------------------------------------
    Terrain* terrain = m_Terrain ? m_Terrain : (renderer ? renderer->GetTerrain() : nullptr);
    const bool drawTerrain = (terrain && terrain->IsInitialized() && (!scene || scene->HasAnyTerrain()));
    if (drawTerrain && terrain->GetMeshRevision() != m_TerrainMeshRevision) {
        const auto& verts = terrain->GetMeshVertices();
        const auto& idx = terrain->GetMeshIndices();
        if (!verts.empty() && !idx.empty()) {
            RetireMeshBuffer(m_TerrainMesh);
            std::vector<D3D12Vertex> gpuVerts(verts.size());
            for (size_t i = 0; i < verts.size(); ++i) {
                gpuVerts[i].x = verts[i].Position.x;
                gpuVerts[i].y = verts[i].Position.y;
                gpuVerts[i].z = verts[i].Position.z;
                gpuVerts[i].nx = verts[i].Normal.x;
                gpuVerts[i].ny = verts[i].Normal.y;
                gpuVerts[i].nz = verts[i].Normal.z;
                gpuVerts[i].u = verts[i].TexCoord.u;
                gpuVerts[i].v = verts[i].TexCoord.v;
                // Blend dominant splat layer colors cleanly for Terrain PBR display
                const auto& sw = verts[i].SplatWeights;
                Vec3 c = terrain->GetLayer(0).TintColor * sw.x +
                         terrain->GetLayer(1).TintColor * sw.y +
                         terrain->GetLayer(2).TintColor * sw.z +
                         terrain->GetLayer(3).TintColor * sw.w;
                float sum = sw.x + sw.y + sw.z + sw.w;
                if (sum < 0.05f) c = { 0.42f, 0.48f, 0.36f };
                gpuVerts[i].r = c.x; gpuVerts[i].g = c.y; gpuVerts[i].b = c.z; gpuVerts[i].a = 1.0f;
            }
            m_TerrainMesh = CreateMeshBuffer(
                gpuVerts.data(),
                gpuVerts.size() * sizeof(D3D12Vertex),
                sizeof(D3D12Vertex),
                idx.data(),
                static_cast<uint32_t>(idx.size()));
            m_TerrainMeshRevision = terrain->GetMeshRevision();
        }
    }

    FoliageSystem* foliage = renderer ? renderer->GetFoliageSystem() : nullptr;
    if (foliage && !foliage->GetVertices().empty() && foliage->GetMeshVersion() != m_FoliageMeshVersion) {
        RetireMeshBuffer(m_FoliageMesh);
        const auto& srcVerts = foliage->GetVertices();
        std::vector<D3D12Vertex> gpuVerts(srcVerts.size());
        for (size_t i = 0; i < srcVerts.size(); ++i) {
            gpuVerts[i].x = srcVerts[i].Position.x;
            gpuVerts[i].y = srcVerts[i].Position.y;
            gpuVerts[i].z = srcVerts[i].Position.z;
            gpuVerts[i].nx = srcVerts[i].Normal.x;
            gpuVerts[i].ny = srcVerts[i].Normal.y;
            gpuVerts[i].nz = srcVerts[i].Normal.z;
            gpuVerts[i].u = srcVerts[i].TexCoord.x;
            gpuVerts[i].v = srcVerts[i].TexCoord.y;
            gpuVerts[i].r = srcVerts[i].Color.x;
            gpuVerts[i].g = srcVerts[i].Color.y;
            gpuVerts[i].b = srcVerts[i].Color.z;
            gpuVerts[i].a = srcVerts[i].TexCoord.z;
        }
        m_FoliageMesh = CreateMeshBuffer(gpuVerts.data(), gpuVerts.size() * sizeof(D3D12Vertex), sizeof(D3D12Vertex));
        m_FoliageMeshVersion = foliage->GetMeshVersion();
    }

    WaterSystem* water = renderer ? renderer->GetWaterSystem() : nullptr;
    const bool drawWater = (water && water->IsEnabled() && !water->GetVertices().empty() &&
                            scene && (scene->HasAnyTerrain() || scene->GetEntities().size() > 3));
    if (drawWater && m_WaterMeshVertCount != static_cast<uint32_t>(water->GetVertices().size())) {
        RetireMeshBuffer(m_WaterMesh);
        const auto& srcVerts = water->GetVertices();
        const auto& srcIdx = water->GetIndices();
        std::vector<D3D12Vertex> gpuVerts(srcVerts.size());
        for (size_t i = 0; i < srcVerts.size(); ++i) {
            gpuVerts[i].x = srcVerts[i].Position.x;
            gpuVerts[i].y = srcVerts[i].Position.y;
            gpuVerts[i].z = srcVerts[i].Position.z;
            gpuVerts[i].nx = srcVerts[i].Normal.x;
            gpuVerts[i].ny = srcVerts[i].Normal.y;
            gpuVerts[i].nz = srcVerts[i].Normal.z;
            gpuVerts[i].u = srcVerts[i].TexCoord.u;
            gpuVerts[i].v = srcVerts[i].TexCoord.v;
            gpuVerts[i].r = 1.0f; gpuVerts[i].g = 1.0f; gpuVerts[i].b = 1.0f; gpuVerts[i].a = 1.0f;
        }
        m_WaterMesh = CreateMeshBuffer(
            gpuVerts.data(),
            gpuVerts.size() * sizeof(D3D12Vertex),
            sizeof(D3D12Vertex),
            srcIdx.empty() ? nullptr : srcIdx.data(),
            static_cast<uint32_t>(srcIdx.size()));
        m_WaterMeshVertCount = static_cast<uint32_t>(srcVerts.size());
    }

    // -------------------------------------------------------------------------
    // 5. Shared Draw Emission Helpers (Object CBV & Bone CBV Ring Allocation)
    // -------------------------------------------------------------------------
    uint8_t* objMapped = static_cast<uint8_t*>(m_ObjectConstantBufferMapped[m_FrameIndex]);
    const D3D12_GPU_VIRTUAL_ADDRESS objBaseGpu = m_ObjectConstantBuffer[m_FrameIndex]->GetGPUVirtualAddress();
    uint32_t nextObjSlot = 0;

    uint8_t* boneMapped = static_cast<uint8_t*>(m_BoneConstantBufferMapped[m_FrameIndex]);
    const D3D12_GPU_VIRTUAL_ADDRESS boneBaseGpu = m_BoneConstantBuffer[m_FrameIndex]->GetGPUVirtualAddress();
    uint32_t nextBoneSlot = 0;

    const D3D12_GPU_VIRTUAL_ADDRESS sceneGpu = m_SceneConstantBuffer[m_FrameIndex]->GetGPUVirtualAddress();
    ID3D12DescriptorHeap* srvHeaps[] = { m_SrvHeap.Get() };

    auto uploadObjectCB = [&](const D3D12ObjectConstants& cb) -> D3D12_GPU_VIRTUAL_ADDRESS {
        if (!objMapped || nextObjSlot >= MAX_D3D12_OBJECTS) return 0;
        std::memcpy(objMapped + static_cast<size_t>(nextObjSlot) * 256, &cb, sizeof(D3D12ObjectConstants));
        return objBaseGpu + static_cast<UINT64>(nextObjSlot++) * 256;
    };

    auto uploadBoneCB = [&](const float* mats, uint32_t count) -> D3D12_GPU_VIRTUAL_ADDRESS {
        if (!boneMapped || nextBoneSlot >= MAX_SKINNED_DRAWS_PER_FRAME) return boneBaseGpu;
        D3D12BoneConstants bc = {};
        const uint32_t n = std::min<uint32_t>(count, 128);
        if (mats && n > 0) {
            std::memcpy(bc.BoneMatrices, mats, static_cast<size_t>(n) * 64);
        }
        std::memcpy(boneMapped + static_cast<size_t>(nextBoneSlot) * sizeof(D3D12BoneConstants), &bc, sizeof(D3D12BoneConstants));
        return boneBaseGpu + static_cast<UINT64>(nextBoneSlot++) * sizeof(D3D12BoneConstants);
    };

    auto drawMeshGeometry = [&](const D3D12MeshBuffer* mesh) {
        if (!mesh || mesh->VertexCount == 0 || !mesh->VertexBuffer) return;
        m_CommandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        m_CommandList->IASetVertexBuffers(0, 1, &mesh->VertexBufferView);
        if (mesh->IndexCount > 0 && mesh->IndexBuffer) {
            m_CommandList->IASetIndexBuffer(&mesh->IndexBufferView);
            m_CommandList->DrawIndexedInstanced(mesh->IndexCount, 1, 0, 0, 0);
        } else {
            m_CommandList->DrawInstanced(mesh->VertexCount, 1, 0, 0);
        }
    };

    // =========================================================================
    // PASS 1: DIRECTIONAL SHADOW DEPTH PASS
    // =========================================================================
    if (m_ShadowMap && m_ShadowRootSig && m_ShadowPSO) {
        D3D12_VIEWPORT shadowVp = { 0.0f, 0.0f, static_cast<float>(SHADOW_MAP_SIZE), static_cast<float>(SHADOW_MAP_SIZE), 0.0f, 1.0f };
        D3D12_RECT shadowRect = { 0, 0, static_cast<LONG>(SHADOW_MAP_SIZE), static_cast<LONG>(SHADOW_MAP_SIZE) };
        m_CommandList->RSSetViewports(1, &shadowVp);
        m_CommandList->RSSetScissorRects(1, &shadowRect);
        m_CommandList->OMSetRenderTargets(0, nullptr, FALSE, &m_ShadowDsvHandle);
        m_CommandList->ClearDepthStencilView(m_ShadowDsvHandle, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);

        m_CommandList->SetGraphicsRootSignature(m_ShadowRootSig.Get());
        m_CommandList->SetGraphicsRootConstantBufferView(0, sceneGpu);
        m_CommandList->SetGraphicsRootConstantBufferView(2, boneBaseGpu);

        m_CommandList->SetPipelineState(m_ShadowPSO.Get());
        for (const auto& item : opaqueItems) {
            if (!item.CastsShadow || !item.Mesh) continue;
            if (auto addr = uploadObjectCB(item.Constants)) {
                m_CommandList->SetGraphicsRootConstantBufferView(1, addr);
                drawMeshGeometry(item.Mesh);
            }
        }
        if (drawTerrain && m_TerrainMesh.VertexCount > 0) {
            D3D12ObjectConstants terrCB = {};
            Vec3 tp = terrain->GetWorldPosition();
            terrCB.World = Mat4::Translation(tp);
            terrCB.InvWorld = Mat4::Translation(-tp);
            if (auto addr = uploadObjectCB(terrCB)) {
                m_CommandList->SetGraphicsRootConstantBufferView(1, addr);
                drawMeshGeometry(&m_TerrainMesh);
            }
        }
        if (m_SkinnedShadowPSO && !skinnedItems.empty()) {
            m_CommandList->SetPipelineState(m_SkinnedShadowPSO.Get());
            for (const auto& item : skinnedItems) {
                if (!item.CastsShadow || !item.Mesh) continue;
                if (auto addr = uploadObjectCB(item.Constants)) {
                    m_CommandList->SetGraphicsRootConstantBufferView(1, addr);
                    m_CommandList->SetGraphicsRootConstantBufferView(2, uploadBoneCB(item.BoneMatrixPtr, item.BoneCount));
                    drawMeshGeometry(item.Mesh);
                }
            }
        }

        // Shadow Map -> SRV
        D3D12_RESOURCE_BARRIER shadowToSrv = {};
        shadowToSrv.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        shadowToSrv.Transition.pResource = m_ShadowMap.Get();
        shadowToSrv.Transition.StateBefore = D3D12_RESOURCE_STATE_DEPTH_WRITE;
        shadowToSrv.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        shadowToSrv.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        m_CommandList->ResourceBarrier(1, &shadowToSrv);
    }

    // =========================================================================
    // PASS 2: MAIN HDR SCENE RENDER TARGET (R16G16B16A16_FLOAT)
    // =========================================================================
    {
        D3D12_RESOURCE_BARRIER hdrToRT = {};
        hdrToRT.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        hdrToRT.Transition.pResource = m_HdrTarget.Get();
        hdrToRT.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        hdrToRT.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        hdrToRT.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        m_CommandList->ResourceBarrier(1, &hdrToRT);
    }

    const float hdrClear[4] = { 0.04f, 0.05f, 0.08f, 1.0f };
    D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = m_DsvHeap->GetCPUDescriptorHandleForHeapStart();
    m_CommandList->ClearRenderTargetView(m_HdrRtvHandle, hdrClear, 0, nullptr);
    m_CommandList->ClearDepthStencilView(dsvHandle, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);

    D3D12_VIEWPORT sceneVp = { vpX, vpY, vpW, vpH, 0.0f, 1.0f };
    D3D12_RECT sceneRect = {
        std::max<LONG>(0, static_cast<LONG>(vpX)),
        std::max<LONG>(0, static_cast<LONG>(vpY)),
        std::min<LONG>(static_cast<LONG>(fullW), static_cast<LONG>(vpX + vpW)),
        std::min<LONG>(static_cast<LONG>(fullH), static_cast<LONG>(vpY + vpH))
    };
    m_CommandList->RSSetViewports(1, &sceneVp);
    m_CommandList->RSSetScissorRects(1, &sceneRect);
    m_CommandList->OMSetRenderTargets(1, &m_HdrRtvHandle, FALSE, &dsvHandle);

    m_CommandList->SetDescriptorHeaps(1, srvHeaps);
    m_CommandList->SetGraphicsRootSignature(m_RootSignature.Get());
    m_CommandList->SetGraphicsRootConstantBufferView(0, sceneGpu);
    m_CommandList->SetGraphicsRootConstantBufferView(2, boneBaseGpu);
    m_CommandList->SetGraphicsRootDescriptorTable(3, m_ShadowSrvGpu);

    // 2A. Opaque Static PBR Objects
    m_CommandList->SetPipelineState(m_PbrPSO.Get());
    for (const auto& item : opaqueItems) {
        if (!item.Mesh) continue;
        if (auto addr = uploadObjectCB(item.Constants)) {
            m_CommandList->SetGraphicsRootConstantBufferView(1, addr);
            m_CommandList->SetGraphicsRootDescriptorTable(4, item.AlbedoSrv.ptr ? item.AlbedoSrv : m_DefaultWhiteSrvGpu);
            m_CommandList->SetGraphicsRootDescriptorTable(5, item.NormalSrv.ptr ? item.NormalSrv : m_DefaultNormalSrvGpu);
            m_CommandList->SetGraphicsRootDescriptorTable(6, item.ArmSrv.ptr ? item.ArmSrv : m_DefaultArmSrvGpu);
            drawMeshGeometry(item.Mesh);
        }
    }

    // 2B. Procedural Heightmap Terrain
    if (drawTerrain && m_TerrainMesh.VertexCount > 0) {
        D3D12ObjectConstants terrCB = {};
        Vec3 tp = terrain->GetWorldPosition();
        terrCB.World = Mat4::Translation(tp);
        terrCB.InvWorld = Mat4::Translation(-tp);
        terrCB.Albedo = { 1.0f, 1.0f, 1.0f, 1.0f };
        terrCB.Roughness = terrain->GetLayer(0).Roughness;
        terrCB.AO = 1.0f;
        terrCB.UVScale = 1.0f;
        terrCB.UseTriplanar = 0.0f;
        terrCB.Opacity = 1.0f;
        terrCB.HasVertexColors = 2.0f;

        D3D12_GPU_DESCRIPTOR_HANDLE terrAlbedo = m_DefaultWhiteSrvGpu;
        if (terrain->GetLayer(0).AlbedoTex) {
            if (uintptr_t h = terrain->GetLayer(0).AlbedoTex->GetOrCreateDX12Handle()) {
                terrAlbedo.ptr = static_cast<UINT64>(h);
            }
        }
        if (auto addr = uploadObjectCB(terrCB)) {
            m_CommandList->SetGraphicsRootConstantBufferView(1, addr);
            m_CommandList->SetGraphicsRootDescriptorTable(4, terrAlbedo);
            m_CommandList->SetGraphicsRootDescriptorTable(5, m_DefaultNormalSrvGpu);
            m_CommandList->SetGraphicsRootDescriptorTable(6, m_DefaultArmSrvGpu);
            drawMeshGeometry(&m_TerrainMesh);
        }
    }

    // 2C. Opaque Skinned Skeletal Meshes (Player Hero + NPCs)
    if (m_SkinnedPbrPSO && !skinnedItems.empty()) {
        m_CommandList->SetPipelineState(m_SkinnedPbrPSO.Get());
        for (const auto& item : skinnedItems) {
            if (!item.Mesh) continue;
            if (auto addr = uploadObjectCB(item.Constants)) {
                m_CommandList->SetGraphicsRootConstantBufferView(1, addr);
                m_CommandList->SetGraphicsRootConstantBufferView(2, uploadBoneCB(item.BoneMatrixPtr, item.BoneCount));
                m_CommandList->SetGraphicsRootDescriptorTable(4, item.AlbedoSrv.ptr ? item.AlbedoSrv : m_DefaultWhiteSrvGpu);
                m_CommandList->SetGraphicsRootDescriptorTable(5, item.NormalSrv.ptr ? item.NormalSrv : m_DefaultNormalSrvGpu);
                m_CommandList->SetGraphicsRootDescriptorTable(6, item.ArmSrv.ptr ? item.ArmSrv : m_DefaultArmSrvGpu);
                drawMeshGeometry(item.Mesh);
            }
        }
    }

    // 2D. Wind-Animated Foliage
    if (m_FoliagePSO && m_FoliageMesh.VertexCount > 0 && foliage && !foliage->GetVertices().empty()) {
        m_CommandList->SetPipelineState(m_FoliagePSO.Get());
        D3D12ObjectConstants folCB = {};
        folCB.World = Mat4::Identity();
        folCB.InvWorld = Mat4::Identity();
        folCB.Albedo = { 1.0f, 1.0f, 1.0f, 1.0f };
        folCB.AO = 1.0f;
        folCB.Opacity = 1.0f;
        if (auto addr = uploadObjectCB(folCB)) {
            m_CommandList->SetGraphicsRootConstantBufferView(1, addr);
            m_CommandList->SetGraphicsRootDescriptorTable(4, m_DefaultWhiteSrvGpu);
            m_CommandList->SetGraphicsRootDescriptorTable(5, m_DefaultNormalSrvGpu);
            m_CommandList->SetGraphicsRootDescriptorTable(6, m_DefaultArmSrvGpu);
            drawMeshGeometry(&m_FoliageMesh);
        }
    }

    // 2E. Atmospheric Procedural Skybox (fills unoccluded sky pixels at depth = 1.0)
    if (m_SkyboxRootSig && m_SkyboxPSO && m_SkyDomeMesh.VertexCount > 0) {
        m_CommandList->SetGraphicsRootSignature(m_SkyboxRootSig.Get());
        m_CommandList->SetGraphicsRootConstantBufferView(0, sceneGpu);
        m_CommandList->SetPipelineState(m_SkyboxPSO.Get());
        drawMeshGeometry(&m_SkyDomeMesh);

        // Restore Scene RootSignature for transparent / decal / VFX passes
        m_CommandList->SetGraphicsRootSignature(m_RootSignature.Get());
        m_CommandList->SetGraphicsRootConstantBufferView(0, sceneGpu);
        m_CommandList->SetGraphicsRootConstantBufferView(2, boneBaseGpu);
        m_CommandList->SetGraphicsRootDescriptorTable(3, m_ShadowSrvGpu);
    }

    // 2F. Projected Decals (copies depth buffer to SRV cleanly without barrier hazard)
    if (m_DecalPSO && !decalItems.empty() && m_SceneDepthSrvGpu.ptr != 0) {
        CopySceneDepthForDecals();
        m_CommandList->SetPipelineState(m_DecalPSO.Get());
        m_CommandList->SetGraphicsRootDescriptorTable(3, m_SceneDepthSrvGpu);
        for (const auto& dec : decalItems) {
            if (auto addr = uploadObjectCB(dec.Constants)) {
                m_CommandList->SetGraphicsRootConstantBufferView(1, addr);
                m_CommandList->SetGraphicsRootDescriptorTable(4, dec.AlbedoSrv.ptr ? dec.AlbedoSrv : m_DefaultWhiteSrvGpu);
                m_CommandList->SetGraphicsRootDescriptorTable(5, m_DefaultNormalSrvGpu);
                m_CommandList->SetGraphicsRootDescriptorTable(6, m_DefaultArmSrvGpu);
                drawMeshGeometry(dec.Mesh);
            }
        }
        m_CommandList->SetGraphicsRootDescriptorTable(3, m_ShadowSrvGpu);
    }

    // 2G. Animated Gerstner Water Surface
    if (drawWater && m_WaterPSO && m_WaterMesh.VertexCount > 0) {
        m_CommandList->SetPipelineState(m_WaterPSO.Get());
        D3D12ObjectConstants watCB = {};
        watCB.World = Mat4::Identity();
        watCB.InvWorld = Mat4::Identity();
        watCB.Albedo = { 0.14f, 0.56f, 0.68f, 1.0f };
        watCB.Opacity = 0.88f;
        D3D12_GPU_DESCRIPTOR_HANDLE waveNorm = m_WaterNormalSrvGpu.ptr ? m_WaterNormalSrvGpu : m_DefaultNormalSrvGpu;
        if (water->GetWaveNormalMap()) {
            if (uintptr_t h = water->GetWaveNormalMap()->GetOrCreateDX12Handle()) {
                waveNorm.ptr = static_cast<UINT64>(h);
            }
        }
        if (auto addr = uploadObjectCB(watCB)) {
            m_CommandList->SetGraphicsRootConstantBufferView(1, addr);
            m_CommandList->SetGraphicsRootDescriptorTable(4, m_DefaultWhiteSrvGpu);
            m_CommandList->SetGraphicsRootDescriptorTable(5, waveNorm);
            m_CommandList->SetGraphicsRootDescriptorTable(6, m_DefaultArmSrvGpu);
            drawMeshGeometry(&m_WaterMesh);
        }
    }

    // 2H. 3D Gaussian Splats (Alpha-blended sorted screen billboards)
    auto drawBillboardStream = [&](ID3D12PipelineState* pso, const std::vector<D3D12BillboardVertex>& verts, float emissiveBoost) {
        if (!pso || verts.empty() || !m_DynamicBillboardMapped[m_FrameIndex]) return;
        const uint32_t avail = (m_DynamicBillboardOffset < MAX_BILLBOARD_VERTS_PER_FRAME)
            ? (MAX_BILLBOARD_VERTS_PER_FRAME - m_DynamicBillboardOffset) : 0;
        const uint32_t count = std::min<uint32_t>(static_cast<uint32_t>(verts.size()), avail);
        if (count < 3) return;

        auto* dst = static_cast<D3D12BillboardVertex*>(m_DynamicBillboardMapped[m_FrameIndex]) + m_DynamicBillboardOffset;
        std::memcpy(dst, verts.data(), count * sizeof(D3D12BillboardVertex));

        D3D12ObjectConstants bbCB = {};
        bbCB.World = Mat4::Identity();
        bbCB.InvWorld = Mat4::Identity();
        bbCB.Albedo = { 1.0f, 1.0f, 1.0f, 1.0f };
        bbCB.EmissiveStrength = emissiveBoost;
        bbCB.Opacity = 1.0f;

        if (auto addr = uploadObjectCB(bbCB)) {
            m_CommandList->SetPipelineState(pso);
            m_CommandList->SetGraphicsRootConstantBufferView(1, addr);
            m_CommandList->SetGraphicsRootDescriptorTable(4, m_DefaultWhiteSrvGpu);
            D3D12_VERTEX_BUFFER_VIEW vbv = {};
            vbv.BufferLocation = m_DynamicBillboardVB[m_FrameIndex]->GetGPUVirtualAddress() +
                                 static_cast<UINT64>(m_DynamicBillboardOffset) * sizeof(D3D12BillboardVertex);
            vbv.StrideInBytes = sizeof(D3D12BillboardVertex);
            vbv.SizeInBytes = count * sizeof(D3D12BillboardVertex);
            m_CommandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            m_CommandList->IASetVertexBuffers(0, 1, &vbv);
            m_CommandList->DrawInstanced(count, 1, 0, 0);
            m_DynamicBillboardOffset += count;
        }
    };

    if (!splatVertices.empty()) {
        drawBillboardStream(m_AlphaSplatPSO.Get(), splatVertices, 0.0f);
    }

    // 2I. Particles, Spell Projectiles, Impact Flashes & Active Hit Sparks (Additive HDR Emissive)
    std::vector<D3D12BillboardVertex> particleVerts;
    if (renderer && renderer->GetParticleSystem()) {
        for (const auto& p : renderer->GetParticleSystem()->GetParticles()) {
            if (p.Life <= 0.0f) continue;
            float lifeAlpha = std::clamp(p.Life / std::max(0.01f, p.MaxLife), 0.0f, 1.0f);
            AppendBillboardQuad(particleVerts, p.Position, camRight, camUp, std::max(0.02f, p.Size),
                { p.Color.x, p.Color.y, p.Color.z, p.Color.w * lifeAlpha });
        }
    }
    if (renderer && renderer->GetSpellSystem()) {
        for (const auto& proj : renderer->GetSpellSystem()->GetProjectiles()) {
            if (!proj.Active) continue;
            AppendBillboardQuad(particleVerts, proj.Position, camRight, camUp, std::max(0.18f, proj.Radius * 2.1f), proj.Color);
        }
        for (const auto& flash : renderer->GetSpellSystem()->GetFlashes()) {
            if (!flash.Active) continue;
            float t = std::clamp(1.0f - flash.Life / std::max(0.01f, flash.MaxLife), 0.0f, 1.0f);
            AppendBillboardQuad(particleVerts, flash.Position, camRight, camUp, 0.85f * t + 0.15f,
                { flash.Color.x, flash.Color.y, flash.Color.z, t });
        }
    }
    for (auto& sp : m_Sparks) {
        if (!sp.Active) continue;
        sp.Life += deltaTime;
        sp.Position += sp.Velocity * deltaTime;
        sp.Velocity.y -= 9.8f * deltaTime;
        if (sp.Life >= sp.MaxLife) {
            sp.Active = false;
            continue;
        }
        float alpha = 1.0f - (sp.Life / std::max(0.01f, sp.MaxLife));
        AppendBillboardQuad(particleVerts, sp.Position, camRight, camUp, sp.Size,
            { sp.Color.x, sp.Color.y, sp.Color.z, sp.Color.w * alpha });
    }
    if (!particleVerts.empty()) {
        drawBillboardStream(m_ParticlePSO.Get(), particleVerts, 1.6f);
    }

    // Restore Shadow Map state to DEPTH_WRITE for next frame
    if (m_ShadowMap) {
        D3D12_RESOURCE_BARRIER shadowToWrite = {};
        shadowToWrite.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        shadowToWrite.Transition.pResource = m_ShadowMap.Get();
        shadowToWrite.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        shadowToWrite.Transition.StateAfter = D3D12_RESOURCE_STATE_DEPTH_WRITE;
        shadowToWrite.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        m_CommandList->ResourceBarrier(1, &shadowToWrite);
    }

    // =========================================================================
    // PASS 3: HDR BLOOM & TONEMAP COMPOSITE -> BACKBUFFER
    // =========================================================================
    ExecutePostProcessAndBlit(renderer ? static_cast<void*>(renderer->GetPostProcessing()) : nullptr);
}

} // namespace Hela::RHI::D3D12
