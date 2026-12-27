#pragma once

#include <vector>
#include <cmath>
#include <algorithm>
#include "../Math/HelaMath.h"
#include "../Scene/Scene.h"

namespace Hela {

// 6-direction Ambient Cube / L1 Spherical Harmonics Irradiance Probe (+X, -X, +Y, -Y, +Z, -Z)
struct IrradianceProbe {
    Vec3 FaceRGB[6] = {
        {0.22f, 0.24f, 0.28f}, // +X
        {0.20f, 0.22f, 0.26f}, // -X
        {0.35f, 0.42f, 0.55f}, // +Y (Sky)
        {0.18f, 0.16f, 0.14f}, // -Y (Ground bounce)
        {0.22f, 0.24f, 0.28f}, // +Z
        {0.20f, 0.22f, 0.26f}  // -Z
    };
    float SkyVisibility = 1.0f;

    [[nodiscard]] Vec3 Evaluate(const Vec3& n) const noexcept {
        const float nx2 = n.x * n.x;
        const float ny2 = n.y * n.y;
        const float nz2 = n.z * n.z;
        const Vec3 cx = (n.x >= 0.0f) ? FaceRGB[0] : FaceRGB[1];
        const Vec3 cy = (n.y >= 0.0f) ? FaceRGB[2] : FaceRGB[3];
        const Vec3 cz = (n.z >= 0.0f) ? FaceRGB[4] : FaceRGB[5];
        return cx * nx2 + cy * ny2 + cz * nz2;
    }
};

class LightProbeVolume {
private:
    int m_ResX = 20;
    int m_ResY = 7;
    int m_ResZ = 20;
    Vec3 m_BoundsMin = {-42.0f, -1.0f, -42.0f};
    Vec3 m_BoundsMax = { 42.0f, 15.0f,  42.0f};
    bool m_Enabled = true;
    bool m_ShowDebugProbes = false;
    float m_Intensity = 1.25f;
    uint32_t m_BakeCount = 0;
    std::vector<IrradianceProbe> m_Probes;

    [[nodiscard]] size_t Index(int x, int y, int z) const noexcept {
        x = std::clamp(x, 0, m_ResX - 1);
        y = std::clamp(y, 0, m_ResY - 1);
        z = std::clamp(z, 0, m_ResZ - 1);
        return static_cast<size_t>((y * m_ResZ + z) * m_ResX + x);
    }

public:
    static LightProbeVolume& Get() noexcept {
        static LightProbeVolume s_Instance;
        return s_Instance;
    }

    LightProbeVolume() {
        m_Probes.resize(static_cast<size_t>(m_ResX * m_ResY * m_ResZ));
    }

    [[nodiscard]] bool IsEnabled() const noexcept { return m_Enabled; }
    void SetEnabled(bool enabled) noexcept { m_Enabled = enabled; }

    [[nodiscard]] bool ShowDebugProbes() const noexcept { return m_ShowDebugProbes; }
    void SetShowDebugProbes(bool show) noexcept { m_ShowDebugProbes = show; }

    [[nodiscard]] float GetIntensity() const noexcept { return m_Intensity; }
    void SetIntensity(float v) noexcept { m_Intensity = std::clamp(v, 0.0f, 4.0f); }

    [[nodiscard]] int GetResX() const noexcept { return m_ResX; }
    [[nodiscard]] int GetResY() const noexcept { return m_ResY; }
    [[nodiscard]] int GetResZ() const noexcept { return m_ResZ; }
    [[nodiscard]] int GetProbeCount() const noexcept { return m_ResX * m_ResY * m_ResZ; }
    [[nodiscard]] uint32_t GetBakeCount() const noexcept { return m_BakeCount; }
    [[nodiscard]] Vec3 GetBoundsMin() const noexcept { return m_BoundsMin; }
    [[nodiscard]] Vec3 GetBoundsMax() const noexcept { return m_BoundsMax; }
    void SetBounds(const Vec3& minB, const Vec3& maxB) noexcept {
        m_BoundsMin = minB;
        m_BoundsMax = maxB;
    }

    [[nodiscard]] Vec3 GetProbeWorldPos(int ix, int iy, int iz) const noexcept {
        const float tx = (m_ResX > 1) ? static_cast<float>(ix) / static_cast<float>(m_ResX - 1) : 0.5f;
        const float ty = (m_ResY > 1) ? static_cast<float>(iy) / static_cast<float>(m_ResY - 1) : 0.5f;
        const float tz = (m_ResZ > 1) ? static_cast<float>(iz) / static_cast<float>(m_ResZ - 1) : 0.5f;
        return {
            m_BoundsMin.x + tx * (m_BoundsMax.x - m_BoundsMin.x),
            m_BoundsMin.y + ty * (m_BoundsMax.y - m_BoundsMin.y),
            m_BoundsMin.z + tz * (m_BoundsMax.z - m_BoundsMin.z)
        };
    }

    // Bakes 3D multi-bounce irradiance across all probes from Scene lights, architecture & sky
    void BakeScene(const Scene* scene, float timeOfDay, float sunIntensity) {
        if (m_Probes.size() != static_cast<size_t>(m_ResX * m_ResY * m_ResZ)) {
            m_Probes.resize(static_cast<size_t>(m_ResX * m_ResY * m_ResZ));
        }

        const bool isDay = (timeOfDay >= 6.0f && timeOfDay <= 18.5f);
        const float dayFactor = isDay ? std::sin(((timeOfDay - 6.0f) / 12.5f) * 3.14159265f) : 0.08f;
        const float probeSunScale = std::clamp(sunIntensity * 0.24f, 0.08f, 1.15f);
        const Vec3 skyCol = Vec3(0.24f, 0.38f, 0.62f) * (0.22f + 0.78f * dayFactor) * probeSunScale;
        const Vec3 sunBounce = Vec3(0.85f, 0.68f, 0.46f) * (0.18f + 0.58f * dayFactor) * probeSunScale;
        const Vec3 groundCol = Vec3(0.18f, 0.16f, 0.13f) * (0.18f + 0.65f * dayFactor) * probeSunScale;

        static const Vec3 kDirs[6] = {
            { 1.0f,  0.0f,  0.0f},
            {-1.0f,  0.0f,  0.0f},
            { 0.0f,  1.0f,  0.0f},
            { 0.0f, -1.0f,  0.0f},
            { 0.0f,  0.0f,  1.0f},
            { 0.0f,  0.0f, -1.0f}
        };

        struct OccluderBox {
            AABB box;
            Vec3 baseColor;
        };
        std::vector<OccluderBox> occluders;
        if (scene) {
            occluders.reserve(scene->GetEntities().size());
            for (const auto& ent : scene->GetEntities()) {
                if (!ent.Tag.Active || !ent.HasMesh || ent.Mesh.Shape == MeshShape::None) continue;
                const Mat4 world = scene->GetWorldTransform(ent.ID);
                Vec3 localCenter = {0.0f, 0.0f, 0.0f};
                Vec3 localHalf = {0.5f, 0.5f, 0.5f};
                if (ent.HasCollider && ent.Collider.Enabled) {
                    localCenter = ent.Collider.CenterOffset;
                    if (ent.Collider.Type == ColliderType::Sphere) {
                        const float r = std::max(0.05f, std::fabs(ent.Collider.SphereRadius));
                        localHalf = {r, r, r};
                    } else {
                        localHalf = {
                            std::max(0.05f, std::fabs(ent.Collider.BoxSize.x) * 0.5f),
                            std::max(0.05f, std::fabs(ent.Collider.BoxSize.y) * 0.5f),
                            std::max(0.05f, std::fabs(ent.Collider.BoxSize.z) * 0.5f)
                        };
                    }
                    if (ent.Collider.AlignBottom) {
                        localCenter.y += localHalf.y;
                    }
                }
                const Vec3 wCenter = world.TransformPoint(localCenter);
                const Vec3 wHalf = {
                    std::max(0.25f, std::fabs(world.m[0]) * localHalf.x + std::fabs(world.m[4]) * localHalf.y + std::fabs(world.m[8])  * localHalf.z),
                    std::max(0.25f, std::fabs(world.m[1]) * localHalf.x + std::fabs(world.m[5]) * localHalf.y + std::fabs(world.m[9])  * localHalf.z),
                    std::max(0.25f, std::fabs(world.m[2]) * localHalf.x + std::fabs(world.m[6]) * localHalf.y + std::fabs(world.m[10]) * localHalf.z)
                };
                // Skip monolithic hollow exact-mesh worlds (e.g. Parisian Bistro street or Sponza open courtyard):
                // pushing their giant outer AABB as a solid box falsely treats open-air streets as an underground bunker!
                if (ent.Mesh.Shape == MeshShape::CustomModel &&
                    ent.HasCollider && ent.Collider.Type == ColliderType::MeshAABB &&
                    std::min(wHalf.x, wHalf.z) > 6.0f) {
                    continue;
                }
                occluders.push_back({{wCenter - wHalf, wCenter + wHalf}, ent.Mesh.BaseColor});
            }
        }

        for (int y = 0; y < m_ResY; ++y) {
            for (int z = 0; z < m_ResZ; ++z) {
                for (int x = 0; x < m_ResX; ++x) {
                    const Vec3 probePos = GetProbeWorldPos(x, y, z);
                    IrradianceProbe probe;

                    // Base sky & ground hemisphere
                    probe.FaceRGB[2] = skyCol;
                    probe.FaceRGB[3] = groundCol;
                    probe.FaceRGB[0] = (skyCol * 0.45f + sunBounce * 0.35f);
                    probe.FaceRGB[1] = (skyCol * 0.45f + groundCol * 0.30f);
                    probe.FaceRGB[4] = (skyCol * 0.45f + sunBounce * 0.30f);
                    probe.FaceRGB[5] = (skyCol * 0.45f + groundCol * 0.30f);

                    float roofOcclusion = 1.0f;
                    int wallHits = 0;

                    if (scene) {
                        for (const auto& ent : scene->GetEntities()) {
                            if (!ent.Tag.Active) continue;

                            // 1. Gather point/spot lights into probe faces (use world-space position for parented lights)
                            if (ent.HasPointLight) {
                                const Vec3 lightWorldPos = scene->GetWorldPosition(ent.ID);
                                const Vec3 toLight = lightWorldPos - probePos;
                                const float distSq = toLight.LengthSquared();
                                const float radius = std::max(1.0f, ent.PointLight.Radius);
                                if (distSq < radius * radius && distSq > 0.001f) {
                                    const float dist = std::sqrt(distSq);
                                    const Vec3 dir = toLight * (1.0f / dist);
                                    const float atten = std::pow(std::max(0.0f, 1.0f - dist / radius), 2.0f) * ent.PointLight.Intensity * 0.55f;
                                    for (int f = 0; f < 6; ++f) {
                                        const float ndotl = std::max(0.10f, Vec3::Dot(dir, kDirs[f]));
                                        probe.FaceRGB[f] = probe.FaceRGB[f] + ent.PointLight.Color * (atten * ndotl);
                                    }
                                }
                            }
                        }

                        // 2. Gather AABB roof/ceiling sky occlusion & surrounding wall bounce
                        for (const auto& occ : occluders) {
                            const AABB& b = occ.box;
                            // Overhead roof/ceiling cover test (XZ overlap with box above probe)
                            if (probePos.x >= b.min.x - 0.35f && probePos.x <= b.max.x + 0.35f &&
                                probePos.z >= b.min.z - 0.35f && probePos.z <= b.max.z + 0.35f &&
                                b.max.y > probePos.y + 0.25f && b.min.y < probePos.y + 9.0f) {
                                float spanXZ = std::min(b.max.x - b.min.x, b.max.z - b.min.z);
                                if (spanXZ >= 1.8f) {
                                    roofOcclusion = std::min(roofOcclusion, 0.05f);
                                } else {
                                    roofOcclusion = std::min(roofOcclusion, 0.38f);
                                }
                            }

                            // Lateral enclosure & bounce color bleed
                            Vec3 center = (b.min + b.max) * 0.5f;
                            Vec3 toMesh = center - probePos;
                            float distSq = toMesh.LengthSquared();
                            if (distSq < 49.0f && distSq > 0.04f) {
                                float dist = std::sqrt(distSq);
                                Vec3 dir = toMesh * (1.0f / dist);
                                float heightSpan = b.max.y - b.min.y;
                                if (heightSpan >= 2.0f && dist < 5.5f && std::abs(dir.y) < 0.55f) {
                                    wallHits++;
                                }
                                Vec3 bleedCol = occ.baseColor * (0.075f / (1.0f + dist * 0.50f));
                                for (int f = 0; f < 6; ++f) {
                                    float w = std::max(0.0f, -Vec3::Dot(dir, kDirs[f]));
                                    probe.FaceRGB[f] = probe.FaceRGB[f] + bleedCol * w;
                                }
                            }
                        }
                    }

                    if (roofOcclusion < 0.30f && wallHits >= 2) {
                        roofOcclusion = std::min(roofOcclusion, 0.02f);
                    } else if (wallHits >= 3) {
                        // Open-sky streets between buildings still see the sky dome directly overhead!
                        roofOcclusion = std::min(roofOcclusion, 0.78f);
                    }

                    // Attenuate outdoor sky bleed inside roofed rooms while preserving warm local point-light bounce!
                    probe.SkyVisibility = roofOcclusion;
                    const float indoorSkyDamp = 0.04f + 0.96f * roofOcclusion;
                    probe.FaceRGB[2] = probe.FaceRGB[2] * roofOcclusion;
                    probe.FaceRGB[3] = probe.FaceRGB[3] * (0.12f + 0.88f * roofOcclusion);
                    for (int f : {0, 1, 4, 5}) {
                        // Keep local point light contribution bright indoors while damping outdoor sky wash
                        Vec3 outdoorBase = (f == 0) ? (skyCol * 0.45f + sunBounce * 0.35f)
                                         : (f == 4) ? (skyCol * 0.45f + sunBounce * 0.30f)
                                                    : (skyCol * 0.45f + groundCol * 0.30f);
                        Vec3 localAdded = probe.FaceRGB[f] - outdoorBase;
                        localAdded = {std::max(0.0f, localAdded.x), std::max(0.0f, localAdded.y), std::max(0.0f, localAdded.z)};
                        probe.FaceRGB[f] = outdoorBase * indoorSkyDamp + localAdded;
                    }
                    m_Probes[Index(x, y, z)] = probe;
                }
            }
        }

        // 1-Bounce Edge-Preserving Spatial Diffusion Pass (prevents outdoor sky from leaking across walls into roofed interiors)
        std::vector<IrradianceProbe> diffused = m_Probes;
        for (int y = 0; y < m_ResY; ++y) {
            for (int z = 0; z < m_ResZ; ++z) {
                for (int x = 0; x < m_ResX; ++x) {
                    const IrradianceProbe& self = m_Probes[Index(x, y, z)];
                    IrradianceProbe& dst = diffused[Index(x, y, z)];
                    const IrradianceProbe* nbrs[4] = {
                        &m_Probes[Index(x + 1, y, z)],
                        &m_Probes[Index(x - 1, y, z)],
                        &m_Probes[Index(x, y, z + 1)],
                        &m_Probes[Index(x, y, z - 1)]
                    };
                    float wSum = 0.0f;
                    float skyAccum = 0.0f;
                    Vec3 faceAccum[6] = {};
                    for (const IrradianceProbe* nb : nbrs) {
                        const float skyDiff = std::abs(nb->SkyVisibility - self.SkyVisibility);
                        // Edge-stopping weight: indoor probes resist outdoor sky bleed across walls/roofs
                        const float edgeW = std::exp(-skyDiff * 5.5f);
                        wSum += edgeW;
                        skyAccum += nb->SkyVisibility * edgeW;
                        for (int f = 0; f < 6; ++f) {
                            faceAccum[f] = faceAccum[f] + nb->FaceRGB[f] * edgeW;
                        }
                    }
                    if (wSum > 0.001f) {
                        const float invW = 1.0f / wSum;
                        const float blend = std::min(0.24f, 0.24f * (wSum * 0.25f));
                        for (int f = 0; f < 6; ++f) {
                            dst.FaceRGB[f] = self.FaceRGB[f] * (1.0f - blend) + (faceAccum[f] * invW) * blend;
                        }
                        dst.SkyVisibility = self.SkyVisibility * (1.0f - blend * 0.85f) + (skyAccum * invW) * (blend * 0.85f);
                    }
                }
            }
        }
        m_Probes = std::move(diffused);
        ++m_BakeCount;
    }

    // Packs 3D volume into RGBA float buffer (RGB = isotropic bounce light, A = SkyVisibility) for GPU 3D volume
    void BuildGPUVolumeRGBA(std::vector<float>& outRGBA) const {
        const size_t total = static_cast<size_t>(m_ResX * m_ResY * m_ResZ);
        outRGBA.resize(total * 4);
        for (int z = 0; z < m_ResZ; ++z) {
            for (int y = 0; y < m_ResY; ++y) {
                for (int x = 0; x < m_ResX; ++x) {
                    const IrradianceProbe& p = m_Probes[Index(x, y, z)];
                    // Average non-sky indirect bounce (4 lateral faces + ground)
                    Vec3 bounce = (p.FaceRGB[0] + p.FaceRGB[1] + p.FaceRGB[3] + p.FaceRGB[4] + p.FaceRGB[5]) * 0.20f;
                    const size_t idx = (static_cast<size_t>(z) * static_cast<size_t>(m_ResY) * static_cast<size_t>(m_ResX) +
                                        static_cast<size_t>(y) * static_cast<size_t>(m_ResX) +
                                        static_cast<size_t>(x)) * 4;
                    outRGBA[idx + 0] = std::max(0.0f, bounce.x);
                    outRGBA[idx + 1] = std::max(0.0f, bounce.y);
                    outRGBA[idx + 2] = std::max(0.0f, bounce.z);
                    outRGBA[idx + 3] = std::clamp(p.SkyVisibility, 0.02f, 1.0f);
                }
            }
        }
    }

    // Trilinearly samples the 3D irradiance volume at worldPos along worldNormal
    [[nodiscard]] Vec3 SampleIrradiance(const Vec3& worldPos, const Vec3& worldNormal) const noexcept {
        if (!m_Enabled || m_Probes.empty()) return {0.25f, 0.28f, 0.32f};

        const float u = std::clamp((worldPos.x - m_BoundsMin.x) / (m_BoundsMax.x - m_BoundsMin.x), 0.0f, 1.0f) * (m_ResX - 1);
        const float v = std::clamp((worldPos.y - m_BoundsMin.y) / (m_BoundsMax.y - m_BoundsMin.y), 0.0f, 1.0f) * (m_ResY - 1);
        const float w = std::clamp((worldPos.z - m_BoundsMin.z) / (m_BoundsMax.z - m_BoundsMin.z), 0.0f, 1.0f) * (m_ResZ - 1);

        const int x0 = static_cast<int>(std::floor(u)), x1 = std::min(x0 + 1, m_ResX - 1);
        const int y0 = static_cast<int>(std::floor(v)), y1 = std::min(y0 + 1, m_ResY - 1);
        const int z0 = static_cast<int>(std::floor(w)), z1 = std::min(z0 + 1, m_ResZ - 1);

        const float fx = u - x0, fy = v - y0, fz = w - z0;

        const Vec3 c000 = m_Probes[Index(x0, y0, z0)].Evaluate(worldNormal);
        const Vec3 c100 = m_Probes[Index(x1, y0, z0)].Evaluate(worldNormal);
        const Vec3 c010 = m_Probes[Index(x0, y1, z0)].Evaluate(worldNormal);
        const Vec3 c110 = m_Probes[Index(x1, y1, z0)].Evaluate(worldNormal);
        const Vec3 c001 = m_Probes[Index(x0, y0, z1)].Evaluate(worldNormal);
        const Vec3 c101 = m_Probes[Index(x1, y0, z1)].Evaluate(worldNormal);
        const Vec3 c011 = m_Probes[Index(x0, y1, z1)].Evaluate(worldNormal);
        const Vec3 c111 = m_Probes[Index(x1, y1, z1)].Evaluate(worldNormal);

        const Vec3 c00 = c000 * (1.0f - fx) + c100 * fx;
        const Vec3 c10 = c010 * (1.0f - fx) + c110 * fx;
        const Vec3 c01 = c001 * (1.0f - fx) + c101 * fx;
        const Vec3 c11 = c011 * (1.0f - fx) + c111 * fx;

        const Vec3 c0 = c00 * (1.0f - fy) + c10 * fy;
        const Vec3 c1 = c01 * (1.0f - fy) + c11 * fy;

        return (c0 * (1.0f - fz) + c1 * fz) * m_Intensity;
    }
};

} // namespace Hela
