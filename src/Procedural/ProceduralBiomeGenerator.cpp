#include "ProceduralBiomeGenerator.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <random>
#include "../Scene/Scene.h"
#include "../Renderer/Renderer.h"
#include "../Renderer/Terrain.h"
#include "../Renderer/Foliage.h"
#include "../Renderer/Water.h"
#include "../Renderer/PostProcessing.h"
#include "../RHI/RHIManager.h"

namespace Hela {

namespace {

inline float Hash2D(int ix, int iz, int seed) noexcept {
    uint32_t h = static_cast<uint32_t>(ix) * 374761393u +
                 static_cast<uint32_t>(iz) * 668265263u +
                 static_cast<uint32_t>(seed) * 1442695041u;
    h = (h ^ (h >> 13u)) * 1274126177u;
    h ^= (h >> 16u);
    return static_cast<float>(h & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

inline float SmoothFade(float t) noexcept {
    return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}

inline float ValueNoise2D(float x, float z, int seed) noexcept {
    const int ix = static_cast<int>(std::floor(x));
    const int iz = static_cast<int>(std::floor(z));
    const float fx = x - static_cast<float>(ix);
    const float fz = z - static_cast<float>(iz);
    const float u = SmoothFade(fx);
    const float v = SmoothFade(fz);

    const float a = Hash2D(ix,     iz,     seed);
    const float b = Hash2D(ix + 1, iz,     seed);
    const float c = Hash2D(ix,     iz + 1, seed);
    const float d = Hash2D(ix + 1, iz + 1, seed);
    const float ab = a + (b - a) * u;
    const float cd = c + (d - c) * u;
    return ab + (cd - ab) * v; // [0, 1]
}

inline float Fbm2D(float x, float z, int seed, int octaves = 5, float persistence = 0.5f, float lacunarity = 2.04f) noexcept {
    float sum = 0.0f;
    float amp = 1.0f;
    float freq = 1.0f;
    float norm = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += ValueNoise2D(x * freq, z * freq, seed + i * 1013) * amp;
        norm += amp;
        amp *= persistence;
        freq *= lacunarity;
    }
    return (norm > 1e-5f) ? (sum / norm) : 0.5f;
}

inline float RidgedFbm2D(float x, float z, int seed, int octaves = 4) noexcept {
    float sum = 0.0f;
    float amp = 1.0f;
    float freq = 1.0f;
    float norm = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        const float n = ValueNoise2D(x * freq, z * freq, seed + i * 2027) * 2.0f - 1.0f;
        float ridge = 1.0f - std::abs(n);
        ridge *= ridge;
        sum += ridge * amp;
        norm += amp;
        amp *= 0.5f;
        freq *= 2.12f;
    }
    return (norm > 1e-5f) ? (sum / norm) : 0.5f;
}

inline float EvalRawHeight(float wx, float wz, const BiomeGenConfig& cfg, float& outElevNorm, float& outMoist, float& outTemp) noexcept {
    const float worldHalf = std::max(cfg.WorldSize * 0.5f, 16.0f);
    const float nx = wx / worldHalf;
    const float nz = wz / worldHalf;
    const float radial = std::sqrt(nx * nx + nz * nz);

    const float baseFreq = 1.85f / std::max(cfg.WorldSize * 0.025f, 1.0f);
    const float sx = wx * baseFreq * 0.045f;
    const float sz = wz * baseFreq * 0.045f;

    const float fbm = Fbm2D(sx, sz, cfg.Seed, 5, 0.52f, 2.05f);
    const float ridged = RidgedFbm2D(sx * 0.85f + 7.3f, sz * 0.85f - 4.1f, cfg.Seed + 4099, 4);
    const float detail = Fbm2D(sx * 3.8f, sz * 3.8f, cfg.Seed + 8191, 3, 0.45f, 2.1f);

    outMoist = std::clamp(Fbm2D(sx * 0.7f + 21.0f, sz * 0.7f - 13.0f, cfg.Seed + 12289, 4, 0.55f, 2.0f), 0.0f, 1.0f);
    outTemp  = std::clamp(Fbm2D(sx * 0.55f - 19.0f, sz * 0.55f + 17.0f, cfg.Seed + 16381, 3, 0.5f, 2.0f), 0.0f, 1.0f);

    float elev = 0.0f;
    float height = 0.0f;

    switch (cfg.Preset) {
        case BiomeWorldPreset::SriLankanUpcountry: {
            // Sweeping central highland ridges surrounding a misty playable valley + gentle terraces
            const float valleyBowl = std::clamp((radial - 0.25f) * 0.75f, 0.0f, 1.0f);
            elev = fbm * 0.52f + ridged * 0.36f + detail * 0.12f;
            elev = std::clamp(elev * (0.62f + 0.58f * valleyBowl), 0.0f, 1.0f);
            // Subtle tea-country terracing on mid-hills
            const float terrace = std::floor(elev * 10.0f) / 10.0f;
            elev = elev * 0.84f + terrace * 0.16f;
            height = (elev - 0.22f) * cfg.HeightScale;
            outMoist = std::clamp(outMoist * 0.65f + 0.35f, 0.0f, 1.0f);
            outTemp  = std::clamp(0.62f - elev * 0.42f + (outTemp - 0.5f) * 0.25f, 0.0f, 1.0f);
            break;
        }
        case BiomeWorldPreset::TropicalIsland: {
            // Circular island falloff into turquoise sea with sandy beaches and lush volcanic center
            const float islandMask = std::clamp(1.12f - std::pow(radial, 1.65f), 0.0f, 1.0f);
            elev = (fbm * 0.60f + ridged * 0.28f + detail * 0.12f) * islandMask;
            height = (elev - 0.26f) * cfg.HeightScale;
            outMoist = std::clamp(outMoist * 0.6f + 0.38f, 0.0f, 1.0f);
            outTemp  = std::clamp(0.75f - elev * 0.22f + (outTemp - 0.5f) * 0.18f, 0.0f, 1.0f);
            break;
        }
        case BiomeWorldPreset::AlpineValley: {
            // Winding river channel down the valley flanked by dramatic alpine ridges
            const float riverCurve = std::sin(nz * 2.6f + static_cast<float>(cfg.Seed % 17) * 0.3f) * 0.26f;
            const float distRiver = std::abs(nx - riverCurve);
            const float valleyMask = std::clamp((distRiver - 0.08f) * 1.45f, 0.0f, 1.0f);
            elev = (fbm * 0.35f + ridged * 0.55f + detail * 0.10f) * (0.18f + 0.92f * valleyMask);
            height = (elev - 0.16f) * cfg.HeightScale;
            outTemp = std::clamp(0.45f - elev * 0.55f + (outTemp - 0.5f) * 0.2f, 0.0f, 1.0f);
            break;
        }
        case BiomeWorldPreset::DrySavanna: {
            // Broad sunlit plains with stepped rocky mesas
            elev = fbm * 0.65f + detail * 0.15f + std::max(0.0f, ridged - 0.58f) * 1.15f;
            elev = std::clamp(elev, 0.0f, 1.0f);
            height = (elev - 0.20f) * (cfg.HeightScale * 0.72f);
            outMoist = std::clamp(outMoist * 0.45f, 0.0f, 1.0f);
            outTemp  = std::clamp(0.70f + (outTemp - 0.3f) * 0.28f, 0.0f, 1.0f);
            break;
        }
        case BiomeWorldPreset::QuarantineValley:
        default: {
            // Damp overgrown basin with gently rolling hills and sunken flood zone
            const float rim = std::clamp((radial - 0.32f) * 0.9f, 0.0f, 1.0f);
            elev = (fbm * 0.58f + ridged * 0.27f + detail * 0.15f) * (0.45f + 0.65f * rim);
            height = (elev - 0.24f) * (cfg.HeightScale * 0.85f);
            outMoist = std::clamp(outMoist * 0.55f + 0.40f, 0.0f, 1.0f);
            outTemp  = std::clamp(0.50f - elev * 0.20f + (outTemp - 0.5f) * 0.2f, 0.0f, 1.0f);
            break;
        }
    }

    outElevNorm = std::clamp(elev, 0.0f, 1.0f);

    if (cfg.FlattenPad && cfg.FlattenRadius > 0.5f) {
        const float dx = wx - cfg.FlattenCenter.x;
        const float dz = wz - cfg.FlattenCenter.y;
        const float dist = std::sqrt(dx * dx + dz * dz);
        const float innerR = cfg.FlattenRadius;
        const float outerR = cfg.FlattenRadius * 1.55f;
        if (dist < outerR) {
            float targetY = cfg.FlattenTargetHeight;
            if (targetY <= -900.0f) {
                targetY = std::max(cfg.WaterLevel + 1.4f, 0.5f);
            }
            if (dist <= innerR) {
                height = targetY;
            } else {
                const float t = (dist - innerR) / std::max(outerR - innerR, 0.001f);
                const float blend = SmoothFade(t);
                height = targetY * (1.0f - blend) + height * blend;
            }
        }
    }

    return height;
}

inline BiomeType ClassifyBiome(float height, float elevNorm, float moisture, float temp, float slope, const BiomeGenConfig& cfg) noexcept {
    if (cfg.EnableWater && height < cfg.WaterLevel - 0.15f) {
        return BiomeType::DeepWater;
    }
    if (slope > 0.38f) {
        return BiomeType::SteepCliff;
    }
    if (cfg.EnableWater && height < cfg.WaterLevel + 0.85f) {
        return BiomeType::CoastalBeach;
    }
    if (cfg.Preset == BiomeWorldPreset::AlpineValley && (elevNorm > 0.62f || temp < 0.22f)) {
        return BiomeType::AlpinePeaks;
    }
    if (elevNorm > 0.78f && temp < 0.30f) {
        return BiomeType::AlpinePeaks;
    }
    if (cfg.Preset == BiomeWorldPreset::DrySavanna || (moisture < 0.36f && temp > 0.52f)) {
        return BiomeType::DrySavanna;
    }
    if (cfg.Preset == BiomeWorldPreset::SriLankanUpcountry || (elevNorm > 0.38f && moisture >= 0.45f)) {
        return BiomeType::MistyUpcountry;
    }
    if (moisture >= 0.48f) {
        return BiomeType::TropicalRainforest;
    }
    return BiomeType::DrySavanna;
}

inline Vec4 ComputeBiomeSplat(BiomeType biome, float slope, float elevNorm, float height, const BiomeGenConfig& cfg) noexcept {
    // x = Grass/Lush, y = Trail/Sand/Dirt, z = CliffRock, w = Snow/HighlandMoss
    float w0 = 0.0f, w1 = 0.0f, w2 = 0.0f, w3 = 0.0f;

    switch (biome) {
        case BiomeType::DeepWater:
        case BiomeType::CoastalBeach:
            w1 = 0.90f; w2 = 0.10f;
            break;
        case BiomeType::TropicalRainforest:
            w0 = 0.78f; w1 = 0.14f; w3 = 0.08f;
            break;
        case BiomeType::MistyUpcountry:
            w0 = 0.68f; w1 = 0.10f; w2 = 0.08f; w3 = 0.14f;
            break;
        case BiomeType::DrySavanna:
            w1 = 0.74f; w0 = 0.18f; w2 = 0.08f;
            break;
        case BiomeType::AlpinePeaks:
            w3 = 0.82f; w2 = 0.18f;
            break;
        case BiomeType::SteepCliff:
        default:
            w2 = 0.92f; w1 = 0.08f;
            break;
    }

    // Smooth slope-to-rock blending
    const float rockFactor = std::clamp((slope - 0.24f) / 0.22f, 0.0f, 1.0f);
    w2 = std::max(w2, rockFactor);
    if (cfg.Preset == BiomeWorldPreset::AlpineValley && elevNorm > 0.56f) {
        const float snowFactor = std::clamp((elevNorm - 0.56f) / 0.20f, 0.0f, 1.0f) * (1.0f - rockFactor * 0.7f);
        w3 = std::max(w3, snowFactor);
    }
    if (cfg.EnableWater && height < cfg.WaterLevel + 1.15f) {
        const float sandFactor = std::clamp(1.0f - (height - cfg.WaterLevel) / 1.15f, 0.0f, 1.0f);
        w1 = std::max(w1, sandFactor);
    }

    const float sum = w0 + w1 + w2 + w3;
    if (sum > 1e-4f) {
        return Vec4(w0 / sum, w1 / sum, w2 / sum, w3 / sum);
    }
    return Vec4(1.0f, 0.0f, 0.0f, 0.0f);
}

inline std::string ToLowerStr(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

} // namespace

BiomeSample ProceduralBiomeGenerator::EvaluatePoint(float worldX, float worldZ, const BiomeGenConfig& cfg) noexcept {
    BiomeSample s{};
    const float hC = EvalRawHeight(worldX, worldZ, cfg, s.ElevationNorm, s.Moisture, s.Temperature);
    const float eps = std::max(cfg.WorldSize / static_cast<float>(std::max(cfg.Resolution - 1, 1)), 0.75f);
    float dummyE = 0.0f, dummyM = 0.0f, dummyT = 0.0f;
    const float hL = EvalRawHeight(worldX - eps, worldZ, cfg, dummyE, dummyM, dummyT);
    const float hR = EvalRawHeight(worldX + eps, worldZ, cfg, dummyE, dummyM, dummyT);
    const float hD = EvalRawHeight(worldX, worldZ - eps, cfg, dummyE, dummyM, dummyT);
    const float hU = EvalRawHeight(worldX, worldZ + eps, cfg, dummyE, dummyM, dummyT);

    const Vec3 norm = Vec3(hL - hR, eps * 2.0f, hD - hU).Normalized();
    s.WorldHeight = hC;
    s.Slope = std::clamp(1.0f - norm.y, 0.0f, 1.0f);
    s.Biome = ClassifyBiome(s.WorldHeight, s.ElevationNorm, s.Moisture, s.Temperature, s.Slope, cfg);
    s.SplatWeights = ComputeBiomeSplat(s.Biome, s.Slope, s.ElevationNorm, s.WorldHeight, cfg);
    return s;
}

std::vector<BiomeType> ProceduralBiomeGenerator::BuildPreviewGrid(const BiomeGenConfig& cfg, int previewRes) {
    previewRes = std::clamp(previewRes, 16, 128);
    std::vector<BiomeType> grid(static_cast<size_t>(previewRes) * previewRes, BiomeType::MistyUpcountry);
    const float halfW = cfg.WorldSize * 0.5f;
    const float step = cfg.WorldSize / static_cast<float>(previewRes - 1);
    for (int z = 0; z < previewRes; ++z) {
        const float wz = -halfW + static_cast<float>(z) * step;
        for (int x = 0; x < previewRes; ++x) {
            const float wx = -halfW + static_cast<float>(x) * step;
            grid[static_cast<size_t>(z) * previewRes + x] = EvaluatePoint(wx, wz, cfg).Biome;
        }
    }
    return grid;
}

std::vector<BiomeBuildSite> ProceduralBiomeGenerator::FindFlatBuildSites(const BiomeGenConfig& cfg,
                                                                         float desiredRadius,
                                                                         int maxSites) {
    std::vector<BiomeBuildSite> candidates;
    const float margin = std::max(desiredRadius + 6.0f, cfg.WorldSize * 0.14f);
    const float maxCoord = std::max(cfg.WorldSize * 0.5f - margin, 4.0f);
    const int steps = 7;

    BiomeGenConfig probeCfg = cfg;
    probeCfg.FlattenPad = false;

    for (int iz = 0; iz < steps; ++iz) {
        const float tz = (steps > 1) ? (static_cast<float>(iz) / static_cast<float>(steps - 1)) : 0.5f;
        const float cz = -maxCoord + tz * (2.0f * maxCoord);
        for (int ix = 0; ix < steps; ++ix) {
            const float tx = (steps > 1) ? (static_cast<float>(ix) / static_cast<float>(steps - 1)) : 0.5f;
            const float cx = -maxCoord + tx * (2.0f * maxCoord);

            const BiomeSample centerSample = EvaluatePoint(cx, cz, probeCfg);
            if (cfg.EnableWater && centerSample.WorldHeight < cfg.WaterLevel + 0.75f) {
                continue;
            }

            float minH = centerSample.WorldHeight;
            float maxH = centerSample.WorldHeight;
            float sumH = centerSample.WorldHeight;
            int samples = 1;
            bool submerged = false;

            const float ringR = desiredRadius * 0.75f;
            for (int k = 0; k < 8; ++k) {
                const float ang = static_cast<float>(k) * (3.14159265f * 0.25f);
                const float sx = cx + std::cos(ang) * ringR;
                const float sz = cz + std::sin(ang) * ringR;
                const BiomeSample rs = EvaluatePoint(sx, sz, probeCfg);
                if (cfg.EnableWater && rs.WorldHeight < cfg.WaterLevel + 0.25f) {
                    submerged = true;
                    break;
                }
                minH = std::min(minH, rs.WorldHeight);
                maxH = std::max(maxH, rs.WorldHeight);
                sumH += rs.WorldHeight;
                ++samples;
            }
            if (submerged) continue;

            const float span = maxH - minH;
            const float avgH = sumH / static_cast<float>(samples);
            const float distFromCenterPenalty = std::sqrt(cx * cx + cz * cz) / std::max(cfg.WorldSize * 0.5f, 1.0f);
            const float flatness = std::clamp(1.0f / (1.0f + span * 0.35f) - distFromCenterPenalty * 0.12f, 0.0f, 1.0f);

            BiomeBuildSite site{};
            site.Center = Vec3(cx, avgH, cz);
            site.Radius = desiredRadius;
            site.FlatnessScore = flatness;
            site.DominantBiome = centerSample.Biome;
            candidates.push_back(site);
        }
    }

    if (candidates.empty()) {
        BiomeBuildSite fallback{};
        const float h = std::max(EvaluatePoint(0.0f, 0.0f, probeCfg).WorldHeight, cfg.WaterLevel + 1.2f);
        fallback.Center = Vec3(0.0f, h, 0.0f);
        fallback.Radius = desiredRadius;
        fallback.FlatnessScore = 0.5f;
        fallback.DominantBiome = BiomeType::MistyUpcountry;
        candidates.push_back(fallback);
        return candidates;
    }

    std::sort(candidates.begin(), candidates.end(), [](const BiomeBuildSite& a, const BiomeBuildSite& b) {
        return a.FlatnessScore > b.FlatnessScore;
    });

    std::vector<BiomeBuildSite> selected;
    const float minDistSq = (desiredRadius * 1.4f) * (desiredRadius * 1.4f);
    for (const auto& c : candidates) {
        bool tooClose = false;
        for (const auto& s : selected) {
            const float dx = c.Center.x - s.Center.x;
            const float dz = c.Center.z - s.Center.z;
            if (dx * dx + dz * dz < minDistSq) {
                tooClose = true;
                break;
            }
        }
        if (!tooClose) {
            selected.push_back(c);
            if (static_cast<int>(selected.size()) >= std::max(maxSites, 1)) break;
        }
    }
    return selected;
}

int ProceduralBiomeGenerator::ClearBiomeEntities(Scene& scene) {
    std::vector<uint32_t> toDelete;
    for (const auto& ent : scene.GetEntities()) {
        if (ent.Tag.Tag.rfind("[Biome]", 0) == 0) {
            toDelete.push_back(ent.ID);
        }
    }
    for (uint32_t id : toDelete) {
        scene.DestroyEntity(scene.GetEntity(id));
    }
    return static_cast<int>(toDelete.size());
}

BiomeGenResult ProceduralBiomeGenerator::Generate(const BiomeGenConfig& cfgIn, Scene& scene, Renderer3D* renderer) {
    BiomeGenResult result{};
    BiomeGenConfig cfg = cfgIn;
    cfg.Resolution = std::clamp(cfg.Resolution, 32, 256);
    cfg.WorldSize = std::clamp(cfg.WorldSize, 40.0f, 320.0f);
    cfg.HeightScale = std::clamp(cfg.HeightScale, 4.0f, 48.0f);
    cfg.FoliageDensity = std::clamp(cfg.FoliageDensity, 0.0f, 2.5f);

    // Compute natural flatten target elevation if FlattenPad is active with auto target
    if (cfg.FlattenPad && cfg.FlattenTargetHeight <= -900.0f) {
        BiomeGenConfig unflat = cfg;
        unflat.FlattenPad = false;
        const float centerH = EvaluatePoint(cfg.FlattenCenter.x, cfg.FlattenCenter.y, unflat).WorldHeight;
        cfg.FlattenTargetHeight = std::max(centerH, cfg.WaterLevel + 1.45f);
    }

    ClearBiomeEntities(scene);

    const int res = cfg.Resolution;
    const size_t totalVerts = static_cast<size_t>(res) * static_cast<size_t>(res);
    result.Resolution = res;
    result.Heights.resize(totalVerts);
    result.BiomeGrid.resize(totalVerts);

    std::vector<Vec4> splatWeights(totalVerts, Vec4(1.0f, 0.0f, 0.0f, 0.0f));
    std::vector<float> splatCoverage(totalVerts, 1.0f);

    const float halfW = cfg.WorldSize * 0.5f;
    const float step = cfg.WorldSize / static_cast<float>(res - 1);

    for (int z = 0; z < res; ++z) {
        const float wz = -halfW + static_cast<float>(z) * step;
        for (int x = 0; x < res; ++x) {
            const float wx = -halfW + static_cast<float>(x) * step;
            const size_t idx = static_cast<size_t>(z) * res + x;
            const BiomeSample s = EvaluatePoint(wx, wz, cfg);
            result.Heights[idx] = s.WorldHeight;
            result.BiomeGrid[idx] = s.Biome;
            splatWeights[idx] = s.SplatWeights;
        }
    }

    result.BuildSites = FindFlatBuildSites(cfg, std::max(cfg.FlattenRadius, 16.0f), 4);

    // Choose realistic PBR terrain texture layers & tints per preset
    std::string layerAlb[4] = {
        "assets/textures/realistic_terrain/grass_lush_albedo.jpg",
        "assets/textures/realistic_terrain/trail_albedo.jpg",
        "assets/textures/realistic_terrain/cliff_albedo.jpg",
        "assets/textures/realistic_terrain/snow_albedo.jpg"
    };
    std::string layerNor[4] = {
        "assets/textures/realistic_terrain/grass_normal.jpg",
        "assets/textures/realistic_terrain/trail_normal.jpg",
        "assets/textures/realistic_terrain/cliff_normal.jpg",
        "assets/textures/realistic_terrain/snow_normal.jpg"
    };
    Vec3 layerTint[4] = {
        {0.92f, 0.96f, 0.88f},
        {0.94f, 0.88f, 0.78f},
        {0.82f, 0.82f, 0.80f},
        {0.95f, 0.97f, 1.00f}
    };
    Vec3 waterShallow = {0.14f, 0.58f, 0.62f};
    Vec3 waterDeep    = {0.03f, 0.14f, 0.28f};

    switch (cfg.Preset) {
        case BiomeWorldPreset::SriLankanUpcountry:
            layerAlb[3] = "assets/textures/realistic_terrain/grass_albedo.jpg";
            layerNor[3] = "assets/textures/realistic_terrain/grass_normal.jpg";
            layerTint[0] = {0.74f, 0.94f, 0.66f}; // Emerald tea-country green
            layerTint[1] = {0.72f, 0.58f, 0.44f}; // Reddish upcountry laterite soil
            layerTint[2] = {0.66f, 0.68f, 0.64f}; // Mossy gneiss cliff rock
            layerTint[3] = {0.58f, 0.78f, 0.54f}; // Cloud-forest highland moss
            waterShallow = {0.12f, 0.46f, 0.44f};
            waterDeep    = {0.03f, 0.14f, 0.20f};
            break;
        case BiomeWorldPreset::TropicalIsland:
            layerAlb[3] = "assets/textures/realistic_terrain/grass_lush_albedo.jpg";
            layerTint[0] = {0.78f, 0.98f, 0.68f};
            layerTint[1] = {1.00f, 0.92f, 0.74f}; // Warm tropical beach sand
            layerTint[2] = {0.72f, 0.70f, 0.66f};
            layerTint[3] = {0.62f, 0.86f, 0.56f};
            waterShallow = {0.14f, 0.76f, 0.80f}; // Turquoise lagoon
            waterDeep    = {0.02f, 0.18f, 0.42f};
            break;
        case BiomeWorldPreset::AlpineValley:
            layerTint[0] = {0.78f, 0.90f, 0.72f};
            layerTint[1] = {0.76f, 0.68f, 0.58f};
            layerTint[2] = {0.72f, 0.74f, 0.78f};
            layerTint[3] = {0.96f, 0.98f, 1.00f}; // Crisp alpine snow
            waterShallow = {0.16f, 0.54f, 0.68f};
            waterDeep    = {0.03f, 0.14f, 0.30f};
            break;
        case BiomeWorldPreset::DrySavanna:
            layerAlb[0] = "assets/textures/realistic_terrain/grass_albedo.jpg";
            layerAlb[3] = "assets/textures/realistic_terrain/cliff_albedo.jpg";
            layerTint[0] = {0.95f, 0.86f, 0.56f}; // Golden savanna grass
            layerTint[1] = {0.92f, 0.74f, 0.50f}; // Sun-baked ochre earth
            layerTint[2] = {0.82f, 0.64f, 0.48f}; // Sandstone mesa rock
            layerTint[3] = {0.88f, 0.76f, 0.56f};
            waterShallow = {0.26f, 0.52f, 0.44f};
            waterDeep    = {0.08f, 0.20f, 0.22f};
            break;
        case BiomeWorldPreset::QuarantineValley:
            layerAlb[3] = "assets/textures/realistic_terrain/grass_albedo.jpg";
            layerTint[0] = {0.66f, 0.76f, 0.56f};
            layerTint[1] = {0.62f, 0.58f, 0.50f};
            layerTint[2] = {0.62f, 0.64f, 0.62f};
            layerTint[3] = {0.56f, 0.68f, 0.52f};
            waterShallow = {0.16f, 0.36f, 0.34f};
            waterDeep    = {0.04f, 0.10f, 0.14f};
            break;
    }

    // Apply heightmap & painted biome splat weights to live Terrain + Scene TerrainSnapshot
    TerrainSnapshot snap = scene.GetTerrainSnapshot();
    snap.HasData = true;
    snap.Resolution = res;
    snap.WorldSize = cfg.WorldSize;
    snap.HeightScale = cfg.HeightScale;
    snap.Heights = result.Heights;
    snap.PaintedWeights = splatWeights;
    snap.PaintCoverage = splatCoverage;
    snap.UseDevGrid = false;
    for (int i = 0; i < 4; ++i) {
        snap.LayerAlbedo[i] = layerAlb[i];
        snap.LayerNormal[i] = layerNor[i];
        snap.LayerTiling[i] = (i == 2) ? 10.0f : 14.0f;
        snap.LayerRoughness[i] = (i == 3 && cfg.Preset == BiomeWorldPreset::AlpineValley) ? 0.62f : 0.86f;
        snap.LayerTint[i] = layerTint[i];
    }
    snap.WaterEnabled = cfg.EnableWater;
    snap.WaterCenter = Vec3(0.0f, cfg.WaterLevel, 0.0f);
    snap.WaterSize = Vec2(cfg.WorldSize * 0.98f, cfg.WorldSize * 0.98f);
    snap.WaterShallowColor = waterShallow;
    snap.WaterDeepColor = waterDeep;

    Terrain* liveTerrain = (renderer && renderer->GetTerrain()) ? renderer->GetTerrain() : scene.GetTerrain();
    if (liveTerrain) {
        liveTerrain->SetHeightSamples(result.Heights, res, cfg.WorldSize, cfg.HeightScale);
        liveTerrain->SetPaintedWeights(splatWeights, splatCoverage);
        liveTerrain->SetUseDevGrid(false);
        for (int i = 0; i < 4; ++i) {
            if (std::filesystem::exists(layerAlb[i])) {
                liveTerrain->SetLayerTexture(i, layerAlb[i], std::filesystem::exists(layerNor[i]) ? layerNor[i] : "");
            }
            liveTerrain->GetLayer(i).TintColor = layerTint[i];
            liveTerrain->GetLayer(i).Tiling = snap.LayerTiling[i];
            liveTerrain->GetLayer(i).Roughness = snap.LayerRoughness[i];
        }
    }

    // Generate deterministic biome-aware foliage instances (respecting water, cliffs & flattened WFC pad)
    std::mt19937 rng(static_cast<uint32_t>(cfg.Seed) ^ 0x9E3779B9u);
    std::uniform_real_distribution<float> dist01(0.0f, 1.0f);

    std::vector<FoliageInstance> foliageInstances;
    const int baseAttempts = static_cast<int>(std::round(950.0f * cfg.FoliageDensity * (cfg.WorldSize / 140.0f)));
    foliageInstances.reserve(static_cast<size_t>(std::max(baseAttempts, 64)));

    const float spawnHalf = cfg.WorldSize * 0.46f;
    const float padClearR = cfg.FlattenPad ? (cfg.FlattenRadius + 1.8f) : 0.0f;

    for (int i = 0; i < baseAttempts; ++i) {
        const float wx = (dist01(rng) * 2.0f - 1.0f) * spawnHalf;
        const float wz = (dist01(rng) * 2.0f - 1.0f) * spawnHalf;

        if (cfg.FlattenPad) {
            const float dx = wx - cfg.FlattenCenter.x;
            const float dz = wz - cfg.FlattenCenter.y;
            if (dx * dx + dz * dz < padClearR * padClearR) continue;
        }

        const BiomeSample s = EvaluatePoint(wx, wz, cfg);
        if (s.Biome == BiomeType::DeepWater || s.Biome == BiomeType::SteepCliff) continue;
        if (cfg.EnableWater && s.WorldHeight < cfg.WaterLevel + 0.35f) continue;
        if (s.Slope > 0.32f) continue;

        FoliageInstance inst{};
        const float y = liveTerrain ? liveTerrain->GetHeightAt(wx, wz) : s.WorldHeight;
        inst.Position = Vec3(wx, y - 0.04f, wz);
        inst.Rotation = dist01(rng) * 6.2831853f;

        const float r = dist01(rng);
        switch (s.Biome) {
            case BiomeType::CoastalBeach:
                if (r > 0.28f) continue;
                inst.Type = (r < 0.20f) ? 0 : 1; // Coastal grass / low fern
                inst.Scale = 0.70f + dist01(rng) * 0.45f;
                inst.Color = Vec3(0.42f, 0.56f, 0.26f);
                break;
            case BiomeType::TropicalRainforest:
                if (r < 0.36f) { inst.Type = 0; inst.Scale = 0.9f + dist01(rng) * 0.6f; inst.Color = Vec3(0.20f, 0.56f, 0.16f); }
                else if (r < 0.60f) { inst.Type = 1; inst.Scale = 0.9f + dist01(rng) * 0.7f; inst.Color = Vec3(0.18f, 0.52f, 0.18f); }
                else if (r < 0.70f) { inst.Type = 2; inst.Scale = 0.85f + dist01(rng) * 0.45f; inst.Color = Vec3(0.86f, 0.72f, 0.24f); }
                else if (r < 0.82f) { inst.Type = 4; inst.Scale = 1.0f + dist01(rng) * 0.65f; inst.Color = Vec3(0.18f, 0.50f, 0.16f); }
                else { inst.Type = 5; inst.Scale = 1.00f + dist01(rng) * 0.65f; inst.Color = Vec3(0.15f, 0.46f, 0.15f); } // Lush tall forest tree
                break;
            case BiomeType::MistyUpcountry:
                if (r < 0.36f) { inst.Type = 0; inst.Scale = 0.85f + dist01(rng) * 0.55f; inst.Color = Vec3(0.22f, 0.54f, 0.18f); }
                else if (r < 0.56f) { inst.Type = 1; inst.Scale = 0.90f + dist01(rng) * 0.55f; inst.Color = Vec3(0.18f, 0.48f, 0.19f); }
                else if (r < 0.70f) { inst.Type = 4; inst.Scale = 0.95f + dist01(rng) * 0.55f; inst.Color = Vec3(0.18f, 0.44f, 0.20f); }
                else { inst.Type = 5; inst.Scale = 1.05f + dist01(rng) * 0.75f; inst.Color = Vec3(0.15f, 0.40f, 0.18f); } // Tall highland pine
                break;
            case BiomeType::DrySavanna:
                if (r > 0.44f) continue;
                if (r < 0.36f) { inst.Type = 0; inst.Scale = 0.80f + dist01(rng) * 0.65f; inst.Color = Vec3(0.68f, 0.58f, 0.24f); }
                else { inst.Type = 4; inst.Scale = 0.90f + dist01(rng) * 0.50f; inst.Color = Vec3(0.46f, 0.50f, 0.20f); }
                break;
            case BiomeType::AlpinePeaks:
                if (s.ElevationNorm > 0.72f || r > 0.38f) continue;
                inst.Type = (r < 0.24f) ? 5 : 4;
                inst.Scale = 0.95f + dist01(rng) * 0.70f;
                inst.Color = Vec3(0.16f, 0.36f, 0.20f);
                break;
            default:
                continue;
        }
        foliageInstances.push_back(inst);
    }

    snap.InitialFoliage = foliageInstances;
    scene.SetTerrainSnapshot(snap);

    FoliageSystem* liveFoliage = (renderer && renderer->GetFoliageSystem()) ? renderer->GetFoliageSystem() : scene.GetFoliage();
    if (liveFoliage) {
        liveFoliage->SetInstances(foliageInstances);
    }
    result.FoliageCount = static_cast<int>(foliageInstances.size());

    // Scatter real scanned Poly Haven boulders, mossy rocks & shrubs for rich photoreal silhouette detail
    if (cfg.SpawnRockProps) {
        const std::string boulderPath   = "assets/models/polyhaven/boulder_01/boulder_01_1k.gltf";
        const std::string mossRockPath  = "assets/models/polyhaven/rock_moss_set_01/rock_moss_set_01_1k.gltf";
        const std::string fernPath      = "assets/models/polyhaven/fern_02/fern_02_1k.gltf";
        const std::string shrubPath     = "assets/models/polyhaven/shrub_02/shrub_02_1k.gltf";

        const bool hasBoulder  = std::filesystem::exists(boulderPath);
        const bool hasMossRock = std::filesystem::exists(mossRockPath);
        const bool hasFern     = std::filesystem::exists(fernPath);
        const bool hasShrub    = std::filesystem::exists(shrubPath);

        const int propBudget = static_cast<int>(std::round(28.0f * std::clamp(cfg.FoliageDensity, 0.25f, 1.5f)));
        int spawnedProps = 0;

        for (int attempt = 0; attempt < propBudget * 3 && spawnedProps < propBudget; ++attempt) {
            const float wx = (dist01(rng) * 2.0f - 1.0f) * (cfg.WorldSize * 0.42f);
            const float wz = (dist01(rng) * 2.0f - 1.0f) * (cfg.WorldSize * 0.42f);

            if (cfg.FlattenPad) {
                const float dx = wx - cfg.FlattenCenter.x;
                const float dz = wz - cfg.FlattenCenter.y;
                if (dx * dx + dz * dz < (padClearR + 2.5f) * (padClearR + 2.5f)) continue;
            }

            const BiomeSample s = EvaluatePoint(wx, wz, cfg);
            if (cfg.EnableWater && s.WorldHeight < cfg.WaterLevel + 0.35f) continue;

            const float y = liveTerrain ? liveTerrain->GetHeightAt(wx, wz) : s.WorldHeight;
            const float pick = dist01(rng);
            std::string chosenModel;
            float scale = 1.0f;
            bool addCollider = false;
            std::string label = "Rock";

            if (pick < 0.38f && hasMossRock && (s.Biome == BiomeType::MistyUpcountry || s.Biome == BiomeType::TropicalRainforest)) {
                chosenModel = mossRockPath;
                scale = 0.85f + dist01(rng) * 1.15f;
                addCollider = true;
                label = "MossRock";
            } else if (pick < 0.64f && hasBoulder) {
                chosenModel = boulderPath;
                scale = 0.70f + dist01(rng) * 1.25f;
                addCollider = true;
                label = "Boulder";
            } else if (pick < 0.84f && hasShrub && s.Slope < 0.30f && s.Biome != BiomeType::AlpinePeaks) {
                chosenModel = shrubPath;
                scale = 0.85f + dist01(rng) * 0.75f;
                label = "Shrub";
            } else if (hasFern && s.Slope < 0.30f && (s.Biome == BiomeType::MistyUpcountry || s.Biome == BiomeType::TropicalRainforest)) {
                chosenModel = fernPath;
                scale = 0.90f + dist01(rng) * 0.80f;
                label = "Fern";
            } else {
                continue;
            }

            Entity e = scene.CreateEntity("[Biome] " + label + "_" + std::to_string(spawnedProps + 1));
            e.GetTransform().Position = Vec3(wx, y - (addCollider ? 0.18f : 0.02f), wz);
            e.GetTransform().Rotation = Vec3(0.0f, dist01(rng) * 360.0f, 0.0f);
            e.GetTransform().Scale = Vec3(scale, scale, scale);
            MeshComponent mc(chosenModel, PBRMaterialType::FloorCobblestone);
            mc.CastsShadow = true;
            e.AddMesh(mc);
            if (addCollider) {
                e.AddCollider(ColliderComponent(ColliderType::Box, Vec3(1.1f * scale, 0.9f * scale, 1.1f * scale),
                                                Vec3(0.0f, 0.45f * scale, 0.0f), false));
            }
            ++spawnedProps;
        }
        result.RockPropCount = spawnedProps;
    }

    // Apply live water, atmosphere mood, and Jolt physics heightfield sync
    if (renderer) {
        if (WaterSystem* water = renderer->GetWaterSystem()) {
            water->SetEnabled(cfg.EnableWater);
            water->SetPosition(snap.WaterCenter);
            water->SetSize(snap.WaterSize);
            water->SetTint(waterShallow, waterDeep);
        }
        renderer->SetAllowTerrainWater(cfg.EnableWater);

        if (cfg.ApplyAtmosphereMood) {
            float tod = 10.2f;
            float sunMult = 1.25f;
            float fogDens = 0.42f;
            float godRays = 0.065f;
            float wetness = 0.18f;
            Vec3 fogTint = {0.66f, 0.78f, 0.88f};
            bool useCustomFog = true;

            switch (cfg.Preset) {
                case BiomeWorldPreset::SriLankanUpcountry:
                    tod = 8.4f; sunMult = 1.18f; fogDens = 0.58f; godRays = 0.095f; wetness = 0.25f;
                    fogTint = {0.62f, 0.74f, 0.84f};
                    break;
                case BiomeWorldPreset::TropicalIsland:
                    tod = 11.5f; sunMult = 1.32f; fogDens = 0.22f; godRays = 0.055f; wetness = 0.06f;
                    fogTint = {0.66f, 0.84f, 0.96f};
                    break;
                case BiomeWorldPreset::AlpineValley:
                    tod = 10.0f; sunMult = 1.28f; fogDens = 0.32f; godRays = 0.065f; wetness = 0.10f;
                    fogTint = {0.72f, 0.82f, 0.94f};
                    break;
                case BiomeWorldPreset::DrySavanna:
                    tod = 17.3f; sunMult = 1.35f; fogDens = 0.36f; godRays = 0.11f; wetness = 0.0f;
                    fogTint = {0.92f, 0.68f, 0.46f};
                    break;
                case BiomeWorldPreset::QuarantineValley:
                    tod = 15.0f; sunMult = 0.86f; fogDens = 0.72f; godRays = 0.06f; wetness = 0.52f;
                    fogTint = {0.44f, 0.50f, 0.52f};
                    break;
            }

            renderer->SetTimeOfDay(tod);
            renderer->SetSunIntensityMultiplier(sunMult);
            renderer->SetAtmosphericFogDensity(fogDens);
            renderer->SetVolumetricRayIntensity(godRays);
            renderer->SetWetness(wetness);
            renderer->SetUseCustomFogTint(useCustomFog);
            renderer->SetFogCustomTint(fogTint);

            auto& rhi = Hela::RHI::RHIManager::Get();
            rhi.SetTimeOfDay(tod);
            rhi.SetSunIntensityMultiplier(sunMult);
            rhi.SetFogDensity(fogDens);
            rhi.SetFogColor(fogTint);

            scene.SetTimeOfDay(tod);
            scene.SetSunIntensity(sunMult);
            scene.SetFogDensity(fogDens);
        }

        renderer->SyncPhysicsEnvironment();
    }

    result.Success = true;
    result.Summary = std::string("Generated ") + GetPresetName(cfg.Preset) +
                     " biome world (seed " + std::to_string(cfg.Seed) + ", " +
                     std::to_string(static_cast<int>(cfg.WorldSize)) + "m, " +
                     std::to_string(result.FoliageCount) + " foliage, " +
                     std::to_string(result.RockPropCount) + " scanned props).";
    return result;
}

const char* ProceduralBiomeGenerator::GetPresetName(BiomeWorldPreset preset) noexcept {
    switch (preset) {
        case BiomeWorldPreset::SriLankanUpcountry: return "Sri Lankan Upcountry (Misty Hills)";
        case BiomeWorldPreset::TropicalIsland:     return "Tropical Island (Lagoon & Jungle)";
        case BiomeWorldPreset::AlpineValley:       return "Alpine Valley (Peaks & River)";
        case BiomeWorldPreset::DrySavanna:         return "Dry Savanna (Plains & Mesas)";
        case BiomeWorldPreset::QuarantineValley:   return "Quarantine Valley (Overcast Basin)";
        default:                                   return "Sri Lankan Upcountry";
    }
}

const char* ProceduralBiomeGenerator::GetBiomeName(BiomeType biome) noexcept {
    switch (biome) {
        case BiomeType::DeepWater:          return "Water";
        case BiomeType::CoastalBeach:       return "Coastal Beach";
        case BiomeType::TropicalRainforest: return "Tropical Rainforest";
        case BiomeType::MistyUpcountry:     return "Misty Upcountry";
        case BiomeType::DrySavanna:         return "Dry Savanna";
        case BiomeType::AlpinePeaks:        return "Alpine Peaks";
        case BiomeType::SteepCliff:         return "Steep Cliff";
        default:                            return "Unknown";
    }
}

Vec3 ProceduralBiomeGenerator::GetBiomePreviewColor(BiomeType biome) noexcept {
    switch (biome) {
        case BiomeType::DeepWater:          return {0.10f, 0.36f, 0.64f};
        case BiomeType::CoastalBeach:       return {0.86f, 0.78f, 0.52f};
        case BiomeType::TropicalRainforest: return {0.14f, 0.56f, 0.24f};
        case BiomeType::MistyUpcountry:     return {0.26f, 0.66f, 0.42f};
        case BiomeType::DrySavanna:         return {0.78f, 0.64f, 0.32f};
        case BiomeType::AlpinePeaks:        return {0.88f, 0.92f, 0.96f};
        case BiomeType::SteepCliff:         return {0.46f, 0.45f, 0.44f};
        default:                            return {0.50f, 0.50f, 0.50f};
    }
}

BiomeWorldPreset ProceduralBiomeGenerator::ParsePresetName(const std::string& name) noexcept {
    const std::string s = ToLowerStr(name);
    if (s.find("island") != std::string::npos || s.find("tropical") != std::string::npos || s.find("beach") != std::string::npos) {
        return BiomeWorldPreset::TropicalIsland;
    }
    if (s.find("alpine") != std::string::npos || s.find("snow") != std::string::npos || s.find("mountain") != std::string::npos) {
        return BiomeWorldPreset::AlpineValley;
    }
    if (s.find("savanna") != std::string::npos || s.find("dry") != std::string::npos || s.find("desert") != std::string::npos) {
        return BiomeWorldPreset::DrySavanna;
    }
    if (s.find("quarantine") != std::string::npos || s.find("overcast") != std::string::npos || s.find("ruin") != std::string::npos) {
        return BiomeWorldPreset::QuarantineValley;
    }
    return BiomeWorldPreset::SriLankanUpcountry;
}

} // namespace Hela
