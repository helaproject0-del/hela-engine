#pragma once

#include <string>
#include <memory>
#include <unordered_map>
#include <filesystem>
#include "../Math/HelaMath.h"
#include "../Renderer/Texture.h"

namespace Hela {

enum class ShadingModel : uint8_t {
    PBR = 0,
    AnimeCel = 6,
    AnimeFoliage = 7
};

// =============================================================================
// MaterialAsset (.hela_mat)
// Dynamic PBR Material Instance with textures, ORM parameters, and triplanar controls
// =============================================================================
class MaterialAsset {
public:
    std::string Name = "NewMaterial";
    std::string FilePath = "";

    // Shading Model & Anime MToon Parameters
    ShadingModel Shading = ShadingModel::PBR;
    uint8_t AlphaMode = 0;            // 0 = Opaque, 1 = Mask, 2 = Blend
    float AlphaCutoff = 0.5f;
    Vec3 ShadeColor = {0.85f, 0.78f, 0.82f};
    float ShadingShift = -0.1f;
    float ShadingToony = 0.9f;
    Vec3 RimColor = {0.0f, 0.0f, 0.0f};
    float RimPower = 3.0f;
    float RimLift = 0.1f;
    uint8_t OutlineWidthMode = 1;     // 0 = None, 1 = WorldCoordinates, 2 = ScreenCoordinates
    float OutlineWidth = 0.0f;
    Vec3 OutlineColor = {0.05f, 0.04f, 0.06f};
    float OutlineLightingMix = 1.0f;
    float GiEqualization = 0.9f;
    Vec3 MatcapFactor = {1.0f, 1.0f, 1.0f};

    // PBR Surface Properties
    Vec3 BaseColor = {1.0f, 1.0f, 1.0f};
    float Metallic = 0.0f;
    float Roughness = 0.5f;
    float AO = 1.0f;
    float Emissive = 0.0f;
    Vec3 EmissiveColor = {1.0f, 1.0f, 1.0f};

    // O3DE Atom Advanced Material Parameters
    float ClearCoat = 0.0f;           // 0.0 = off, 1.0 = full top specular lacquer/coat
    float ClearCoatRoughness = 0.1f;  // Top coat roughness (smooth lacquer ~0.04-0.15)
    float Anisotropy = 0.0f;          // -1.0 to 1.0 (0.0 = isotropic GGX, stretched highlights)
    float SSSStrength = 0.0f;         // 0.0 = off, 1.0 = skin / subsurface scattering

    // UV & Triplanar Mapping Controls
    Vec2 UVScale = {1.0f, 1.0f};
    Vec2 UVOffset = {0.0f, 0.0f};
    bool UseTriplanar = false;
    float TriplanarScale = 1.0f;
    bool DoubleSided = false;

    // Texture Map Relative Paths
    std::string AlbedoMapPath = "";
    std::string NormalMapPath = "";
    std::string MetallicRoughnessMapPath = ""; // Packed ORM (R: AO, G: Roughness, B: Metallic)
    std::string AOMapPath = "";
    std::string EmissiveMapPath = "";
    std::string ShadeTexturePath = "";
    std::string MatcapTexturePath = "";

    // Runtime Cached Texture Handles
    std::shared_ptr<Texture2D> AlbedoTexture = nullptr;
    std::shared_ptr<Texture2D> NormalTexture = nullptr;
    std::shared_ptr<Texture2D> MetallicRoughnessTexture = nullptr;
    std::shared_ptr<Texture2D> AOTexture = nullptr;
    std::shared_ptr<Texture2D> EmissiveTexture = nullptr;
    std::shared_ptr<Texture2D> ShadeTexture = nullptr;
    std::shared_ptr<Texture2D> MatcapTexture = nullptr;

    MaterialAsset() = default;
    explicit MaterialAsset(const std::string& name) : Name(name) {}

    // Texture Loading & Binding
    void LoadTextures();
    void BindTextures(unsigned int albedoSlot = 0, unsigned int normalSlot = 1, unsigned int ormSlot = 2, unsigned int emissiveSlot = 3) const;

    // Disk Serialization (.hela_mat)
    bool Save(const std::string& path);
    bool Load(const std::string& path);

    // Helpers
    [[nodiscard]] bool HasAlbedoMap() const noexcept { return !AlbedoMapPath.empty() && AlbedoTexture != nullptr; }
    [[nodiscard]] bool HasNormalMap() const noexcept { return !NormalMapPath.empty() && NormalTexture != nullptr; }
    [[nodiscard]] bool HasORMMap() const noexcept { return !MetallicRoughnessMapPath.empty() && MetallicRoughnessTexture != nullptr; }
    [[nodiscard]] bool HasEmissiveMap() const noexcept { return !EmissiveMapPath.empty() && EmissiveTexture != nullptr; }
};

// =============================================================================
// MaterialManager
// Global cache, hot-reloading, and asset registry for .hela_mat files
// =============================================================================
class MaterialManager {
public:
    static std::shared_ptr<MaterialAsset> GetOrLoad(const std::string& path);
    static std::shared_ptr<MaterialAsset> CreateMaterial(const std::string& name, const std::string& savePath = "");
    static void Reload(const std::string& path);
    static void Clear();
    // Drops cached materials that are no longer referenced outside the cache.
    // Returns the number of purged cache entries.
    static size_t PurgeUnused();
    [[nodiscard]] static size_t GetCacheSize() noexcept;
    static const std::unordered_map<std::string, std::shared_ptr<MaterialAsset>>& GetAllLoadedMaterials() noexcept { return s_Materials; }

private:
    static inline std::unordered_map<std::string, std::shared_ptr<MaterialAsset>> s_Materials;
};

} // namespace Hela
