#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include "../Math/HelaMath.h"

namespace Hela {

class Scene;
class Renderer3D;

// =============================================================================
// Procedural Biome Classification & World Presets
// =============================================================================
enum class BiomeType : uint8_t {
    DeepWater = 0,
    CoastalBeach = 1,
    TropicalRainforest = 2,
    MistyUpcountry = 3,
    DrySavanna = 4,
    AlpinePeaks = 5,
    SteepCliff = 6
};

enum class BiomeWorldPreset : uint8_t {
    SriLankanUpcountry = 0, // Misty hill country: lush valleys, terraced ridges, pine & broadleaf, cool mist
    TropicalIsland = 1,     // Coastal sand beaches, turquoise water, dense emerald rainforest interior
    AlpineValley = 2,       // Ridged snowy peaks, winding valley river/lake, tall pines
    DrySavanna = 3,         // Golden ochre plains, rocky mesas, warm sunset lighting
    QuarantineValley = 4    // Overcast mossy post-apocalyptic valley with moody damp atmosphere
};

struct BiomeGenConfig {
    int Seed = 1889;
    BiomeWorldPreset Preset = BiomeWorldPreset::SriLankanUpcountry;
    int Resolution = 128;          // 32..256 grid vertices per side
    float WorldSize = 140.0f;      // 40..320 meters
    float HeightScale = 18.0f;     // 4..48 meters peak relief
    float WaterLevel = -0.35f;     // World Y elevation of water surface
    bool EnableWater = true;
    float FoliageDensity = 1.0f;   // 0.0..2.5 multiplier
    bool SpawnRockProps = true;    // Scatter Poly Haven boulders, mossy rocks, ferns & shrubs
    bool ApplyAtmosphereMood = true;

    // Optional smooth flattened pad (e.g. for Wave Function Collapse settlements)
    bool FlattenPad = false;
    Vec2 FlattenCenter = {0.0f, 0.0f};
    float FlattenRadius = 20.0f;
    float FlattenTargetHeight = 0.0f; // Auto-derived from pad average if <= -900
};

struct BiomeSample {
    float ElevationNorm = 0.0f; // 0..1 normalized noise height
    float WorldHeight = 0.0f;   // Final world Y height (meters)
    float Moisture = 0.5f;      // 0..1
    float Temperature = 0.5f;   // 0..1
    float Slope = 0.0f;         // 0=flat, 1=vertical
    BiomeType Biome = BiomeType::MistyUpcountry;
    Vec4 SplatWeights = {1.0f, 0.0f, 0.0f, 0.0f}; // x=Grass, y=Dirt/Sand, z=CliffRock, w=Moss/Snow
};

struct BiomeBuildSite {
    Vec3 Center = {0.0f, 0.0f, 0.0f};
    float Radius = 16.0f;
    float FlatnessScore = 1.0f; // Higher = flatter (0..1)
    BiomeType DominantBiome = BiomeType::MistyUpcountry;
};

struct BiomeGenResult {
    bool Success = false;
    int Resolution = 0;
    std::vector<BiomeType> BiomeGrid;
    std::vector<float> Heights;
    std::vector<BiomeBuildSite> BuildSites;
    int FoliageCount = 0;
    int RockPropCount = 0;
    std::string Summary;
};

class ProceduralBiomeGenerator {
public:
    // Pure deterministic evaluation of a single world (x, z) point
    [[nodiscard]] static BiomeSample EvaluatePoint(float worldX, float worldZ, const BiomeGenConfig& cfg) noexcept;

    // Fast low-res 2D classification grid for instant live Editor mini-map previews
    [[nodiscard]] static std::vector<BiomeType> BuildPreviewGrid(const BiomeGenConfig& cfg, int previewRes = 64);

    // Locate the flattest above-water locations suitable for WFC villages / forts / outposts
    [[nodiscard]] static std::vector<BiomeBuildSite> FindFlatBuildSites(const BiomeGenConfig& cfg,
                                                                        float desiredRadius = 18.0f,
                                                                        int maxSites = 4);

    // Full end-to-end generation: heightmap + 4-layer splat weights + water + biome foliage + rock props + mood
    static BiomeGenResult Generate(const BiomeGenConfig& cfg, Scene& scene, Renderer3D* renderer = nullptr);

    // Removes all entities tagged with the "[Biome]" prefix without disturbing other scene actors
    static int ClearBiomeEntities(Scene& scene);

    // Helpers for Editor UI, MCP tools, and Lua scripting
    [[nodiscard]] static const char* GetPresetName(BiomeWorldPreset preset) noexcept;
    [[nodiscard]] static const char* GetBiomeName(BiomeType biome) noexcept;
    [[nodiscard]] static Vec3 GetBiomePreviewColor(BiomeType biome) noexcept;
    [[nodiscard]] static BiomeWorldPreset ParsePresetName(const std::string& name) noexcept;
};

} // namespace Hela
