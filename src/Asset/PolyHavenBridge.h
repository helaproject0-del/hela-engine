#pragma once

#include <string>
#include <vector>
#include <functional>
#include <memory>
#include <unordered_map>
#include "../Math/HelaMath.h"
#include "../Scene/Scene.h"
#include "../Renderer/Camera.h"
#include "../Renderer/Texture.h"

namespace Hela {

enum class PolyHavenCategory {
    All = 0,
    Furniture,
    Props,
    Lighting,
    Industrial,
    Containers,
    Nature
};

struct PolyHavenAsset {
    std::string ID;             // Real Poly Haven ID: e.g. "Barrel_01", "Lantern_01", "ArmChair_01"
    std::string Name;           // Real Display Name: e.g. "Barrel 01", "Lantern 01", "Arm Chair 01"
    PolyHavenCategory Category = PolyHavenCategory::Props;
    std::string CategoryStr = "props";
    std::vector<std::string> Tags;
    int PolyCount = 0;
    std::string License = "CC0";
    std::string Icon = "📦";
    std::string LocalGltfPath;  // Local path when downloaded
    std::string RemoteGltfUrl;  // Direct dl.polyhaven.org URL
    std::string RemoteBinUrl;   // Direct .bin URL
    bool IsDownloaded = false;
    bool IsDownloading = false;
    PBRMaterialType DefaultMaterial = PBRMaterialType::FloorCobblestone;
    Vec3 DefaultScale = {1.0f, 1.0f, 1.0f};

    // 3D Model Thumbnail Image Preview
    std::shared_ptr<Texture2D> ThumbnailTexture;
    std::string ThumbnailUrl;
    bool IsThumbnailLoading = false;
    bool LocalThumbChecked = false;
    bool LocalThumbExists = false;
};

class PolyHavenBridge {
private:
    std::vector<PolyHavenAsset> m_Catalog;
    bool m_IsFetching = false;
    bool m_IsOnlineConnected = false;
    std::string m_StatusMessage;
    int m_SelectedCategory = 0;
    char m_SearchFilter[64] = "";
    int m_TotalOnlineCount = 0;

    void ParseLiveModelsJson(const std::string& json);

public:
    PolyHavenBridge();
    ~PolyHavenBridge() = default;

    void Initialize();
    void RefreshFromApi();
    void PopulateRealCuratedCatalog();

    [[nodiscard]] const std::vector<PolyHavenAsset>& GetCatalog() const noexcept { return m_Catalog; }
    [[nodiscard]] bool IsFetching() const noexcept { return m_IsFetching; }
    [[nodiscard]] bool IsConnected() const noexcept { return m_IsOnlineConnected; }
    [[nodiscard]] const std::string& GetStatus() const noexcept { return m_StatusMessage; }
    [[nodiscard]] int GetTotalOnlineCount() const noexcept { return m_TotalOnlineCount; }

    int& GetSelectedCategory() noexcept { return m_SelectedCategory; }
    char* GetSearchFilter() noexcept { return m_SearchFilter; }

    [[nodiscard]] int GetLocalCount() const noexcept {
        int count = 0;
        for (const auto& a : m_Catalog) {
            if (a.IsDownloaded) count++;
        }
        return count;
    }

    [[nodiscard]] const PolyHavenAsset* FindAsset(const std::string& query) const;
    [[nodiscard]] PolyHavenAsset* FindAssetMutable(const std::string& query);

    Entity InstantiateInScene(const PolyHavenAsset& asset, Scene& scene, const Vec3& spawnPosition);
    void DownloadAndInstantiateAsset(PolyHavenAsset& asset, Scene& scene, const Vec3& spawnPosition,
                                    std::function<void(bool success, Entity spawned)> onComplete = nullptr);
    void LoadThumbnailAsync(PolyHavenAsset& asset);
    Entity ImportCustomModel(const std::string& sourceFilePath, Scene& scene, const Vec3& spawnPosition);

    static void AutoDetectTexturesForModel(const std::string& modelPath, std::string& outDiff, std::string& outNor, std::string& outArm);
};

} // namespace Hela
