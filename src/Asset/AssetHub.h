#pragma once

#include <string>
#include <vector>
#include <memory>
#include <functional>
#include <unordered_map>
#include "../Math/HelaMath.h"
#include "../Scene/Scene.h"
#include "../Renderer/Camera.h"
#include "../Renderer/Texture.h"
#include "../Audio/AudioEngine.h"

namespace Hela {

// =============================================================================
// 1. AmbientCG PBR Material Definition (Photorealistic 2K/4K CC0 Textures)
// =============================================================================
struct AmbientCGMaterial {
    std::string ID;            // e.g. "Marble012", "Bricks001", "Tiles004"
    std::string Name;          // Display Name: e.g. "Imperial White Marble"
    std::string Category;      // "Stone", "Wood", "Metal", "Ground", "Architecture", "Fabric"
    std::string RemoteAlbedo;  // Direct ambientCG CDN URL
    std::string RemoteNormal;
    std::string RemoteRoughness;
    std::string LocalAlbedo;   // Local disk path in assets/textures/ambientcg/
    std::string LocalNormal;
    std::string LocalRoughness;
    float DefaultMetallic = 0.0f;
    float DefaultRoughness = 0.5f;
    float DefaultTriplanarScale = 1.0f;
    bool IsDownloaded = false;
    bool IsDownloading = false;
    std::shared_ptr<Texture2D> ThumbnailTexture;
};

// =============================================================================
// 2. Kenney Modular 3D Kit Asset (CC0 Modular Dungeons, Castles, Nature & Sci-Fi)
// =============================================================================
struct KenneyKitAsset {
    std::string ID;            // e.g. "dungeon_wall", "castle_tower", "nature_oak"
    std::string Name;          // Display Name: e.g. "Dungeon Stone Wall"
    std::string Kit;           // "Dungeon Kit", "Castle Kit", "Nature Kit", "Sci-Fi Kit", "Weapons"
    std::string SubCategory;   // "Structure", "Props", "Flora", "Items"
    MeshShape Shape = MeshShape::Cube;
    std::string ModelPath = "";// .obj or .gltf path
    PBRMaterialType Material = PBRMaterialType::FloorCobblestone;
    Vec3 DefaultScale = {1.0f, 1.0f, 1.0f};
    bool HasCollider = true;
    Vec3 ColliderSize = {1.0f, 1.0f, 1.0f};
    bool IsWalkable = true;
    bool CastsShadow = true;
    std::string Icon = "🏰";
    std::string ThumbnailPath = "";
    std::shared_ptr<Texture2D> ThumbnailTexture;
};

// =============================================================================
// 3. Freesound Game Audio FX Asset (CC0 / Public Domain SFX & Magic Audio)
// =============================================================================
struct FreesoundAsset {
    std::string ID;            // e.g. "sword_slash_01", "fireball_cast", "stone_footstep"
    std::string Name;          // Display Name: e.g. "Greatsword Steel Slash"
    std::string Category;      // "Locomotion", "Combat", "Magic", "Environment", "UI"
    std::string RemoteUrl;     // Online direct download URL
    std::string LocalPath;     // Local disk path in assets/audio/freesound/
    float DurationSec = 1.2f;
    float DefaultVolume = 1.0f;
    bool Spatial3D = true;
    bool IsDownloaded = false;
    bool IsDownloading = false;
    bool IsPlaying = false;
};

// =============================================================================
// HELA Unified Asset Hub & Multi-Provider Marketplace
// =============================================================================
class AssetHub {
public:
    enum class ActiveTab {
        PolyHaven = 0,
        AmbientCG = 1,
        Sketchfab = 2,
        Freesound = 3,
        Kenney = 4,
        Fab = 5,
        Objaverse = 6,
        GaussianSplats = 7
    };

private:
    std::vector<AmbientCGMaterial> m_AmbientCGMaterials;
    std::vector<KenneyKitAsset> m_KenneyAssets;
    std::vector<FreesoundAsset> m_FreesoundAssets;

    ActiveTab m_CurrentTab = ActiveTab::AmbientCG;
    char m_SearchFilter[64] = {0};
    int m_SelectedCategoryIndex = 0;

    std::string m_StatusMessage = "";
    float m_StatusTimer = 0.0f;

    std::string m_CurrentlyPlayingAudioID = "";

public:
    AssetHub();
    ~AssetHub() = default;

    void Initialize();
    void Update(float deltaTime);

    // Catalogs
    [[nodiscard]] const std::vector<AmbientCGMaterial>& GetAmbientCGMaterials() const noexcept { return m_AmbientCGMaterials; }
    [[nodiscard]] std::vector<AmbientCGMaterial>& GetAmbientCGMaterials() noexcept { return m_AmbientCGMaterials; }

    [[nodiscard]] const std::vector<KenneyKitAsset>& GetKenneyAssets() const noexcept { return m_KenneyAssets; }
    [[nodiscard]] std::vector<KenneyKitAsset>& GetKenneyAssets() noexcept { return m_KenneyAssets; }

    [[nodiscard]] const std::vector<FreesoundAsset>& GetFreesoundAssets() const noexcept { return m_FreesoundAssets; }
    [[nodiscard]] std::vector<FreesoundAsset>& GetFreesoundAssets() noexcept { return m_FreesoundAssets; }

    // Actions
    bool ApplyMaterialToEntity(const AmbientCGMaterial& mat, Entity& entity);
    bool ApplyMaterialToTerrain(const AmbientCGMaterial& mat, Scene& scene, int layerIndex);
    Entity SpawnKenneyPiece(const KenneyKitAsset& asset, Scene& scene, const Vec3& spawnPos);
    void AuditionAudio(const FreesoundAsset& asset, AudioEngine* audio);
    void StopAudition(AudioEngine* audio);

    void DownloadAmbientCGMaterialAsync(AmbientCGMaterial& mat, std::function<void(bool)> onComplete = nullptr);
    void DownloadFreesoundAssetAsync(FreesoundAsset& asset, std::function<void(bool)> onComplete = nullptr);

    // UI state
    [[nodiscard]] ActiveTab GetActiveTab() const noexcept { return m_CurrentTab; }
    void SetActiveTab(ActiveTab tab) noexcept { m_CurrentTab = tab; }

    char* GetSearchFilter() noexcept { return m_SearchFilter; }
    [[nodiscard]] const char* GetSearchFilter() const noexcept { return m_SearchFilter; }

    int& GetSelectedCategoryIndex() noexcept { return m_SelectedCategoryIndex; }
    [[nodiscard]] int GetSelectedCategoryIndex() const noexcept { return m_SelectedCategoryIndex; }

    [[nodiscard]] const std::string& GetStatusMessage() const noexcept { return m_StatusMessage; }
    void SetStatus(const std::string& msg, float time = 3.5f) { m_StatusMessage = msg; m_StatusTimer = time; }

    [[nodiscard]] const std::string& GetCurrentlyPlayingAudioID() const noexcept { return m_CurrentlyPlayingAudioID; }

private:
    void PopulateAmbientCGCatalog();
    void PopulateKenneyCatalog();
    void PopulateFreesoundCatalog();
    void VerifyLocalCaches();
};

} // namespace Hela
