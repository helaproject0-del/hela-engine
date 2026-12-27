#pragma once

#include <string>
#include <vector>
#include <functional>
#include <memory>
#include "../Math/HelaMath.h"
#include "../Scene/Scene.h"
#include "../Renderer/Camera.h"
#include "../Renderer/Texture.h"

namespace Hela {

enum class SplatCategory {
    All = 0,
    OutdoorEnvironments,
    IndoorScans,
    MonumentsAndProps,
    SciFiAndCyberpunk
};

struct SplatSceneAsset {
    std::string ID;               // e.g. "train_yard", "sanctuary", "gothic_chair"
    std::string Name;             // Display name
    std::string Source = "RealityForge 3DGS";
    std::string License = "CC0 / Open Research";
    SplatCategory Category = SplatCategory::OutdoorEnvironments;
    std::string CategoryStr = "environments";
    size_t GaussianCount = 0;
    float FileSizeBytesMB = 0.0f;
    std::string SplatPath;        // Local .ply path
    std::string HcolPath;         // Local .hcol collision sidecar path
    std::string Icon = "✨";

    // Floater filter configuration (ensures clean empty air & sharp splats)
    bool EnableBoundingCrop = true;
    Vec3 CropCenter = {0.0f, 0.0f, 0.0f};
    Vec3 CropHalfExtents = {10.0f, 10.0f, 10.0f};
    float MaxLocalSplatScale = 0.35f;
    float MinFloaterOpacity = 0.05f;
    float SplatScale = 0.85f;
    float AlphaCutoff = 0.01f;

    // Optimal spawn & camera
    Vec3 RecommendedPlayerSpawn = {0.0f, 0.0f, 0.0f};
    Vec3 RecommendedPlayerRot = {0.0f, 0.0f, 0.0f};
    bool HasTightCollision = false;
    bool IsDownloaded = false;
    bool IsDownloading = false;

    // Thumbnail Preview
    std::string LocalThumbPath;
    std::shared_ptr<Texture2D> ThumbnailTexture;
    bool LocalThumbChecked = false;
};

class SplatsBridge {
private:
    std::vector<SplatSceneAsset> m_Catalog;
    std::string m_StatusMessage;
    int m_SelectedCategory = 0;
    char m_SearchFilter[64] = "";

public:
    SplatsBridge();
    ~SplatsBridge() = default;

    void Initialize();
    void PopulateCuratedCatalog();

    [[nodiscard]] const std::vector<SplatSceneAsset>& GetCatalog() const noexcept { return m_Catalog; }
    [[nodiscard]] std::vector<SplatSceneAsset>& GetCatalog() noexcept { return m_Catalog; }
    [[nodiscard]] const std::string& GetStatus() const noexcept { return m_StatusMessage; }

    int& GetSelectedCategory() noexcept { return m_SelectedCategory; }
    char* GetSearchFilter() noexcept { return m_SearchFilter; }

    [[nodiscard]] const SplatSceneAsset* FindAsset(const std::string& query) const;

    Entity InstantiateInScene(const SplatSceneAsset& asset, Scene& scene, bool setupLightingAndPlayer = true);
    void LoadThumbnailAsync(SplatSceneAsset& asset);
};

} // namespace Hela
