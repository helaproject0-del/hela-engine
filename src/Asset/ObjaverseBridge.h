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

enum class ObjaverseCategory {
    All = 0,
    Vehicles,
    Architecture,
    Weapons,
    Characters,
    Props,
    Creatures
};

struct ObjaverseAsset {
    std::string UID;              // Objaverse unique hash / ID (e.g. "obj_titan_mech", "obj_dragon_statue")
    std::string Name;             // Display name (e.g. "Titan Heavy Siege Mech")
    std::string Author = "AI2 Objaverse";
    std::string License = "CC-BY 4.0"; // "CC-BY 4.0", "CC0"
    ObjaverseCategory Category = ObjaverseCategory::Props;
    std::string CategoryStr = "props";
    int VertexCount = 0;
    int FaceCount = 0;
    std::string Format = "GLB";
    std::string Icon = "🌐";

    // Preview Thumbnail
    std::string RemoteThumbUrl;
    std::string LocalThumbPath;
    std::shared_ptr<Texture2D> ThumbnailTexture;
    bool IsThumbnailLoading = false;
    bool LocalThumbChecked = false;

    // Download & Local Path
    std::string RemoteGlbUrl;
    std::string LocalGlbPath;
    std::string FallbackModelPath;
    bool IsDownloaded = false;
    bool IsDownloading = false;
    Vec3 DefaultScale = {1.0f, 1.0f, 1.0f};
    PBRMaterialType DefaultMaterial = PBRMaterialType::FloorCobblestone;
};

class ObjaverseBridge {
private:
    std::vector<ObjaverseAsset> m_Catalog;
    bool m_IsSearching = false;
    bool m_IsOnlineConnected = true;
    std::string m_StatusMessage;
    int m_SelectedCategory = 0;
    char m_SearchFilter[64] = "";
    int m_TotalOnlineCount = 800000; // 800K+ assets in Objaverse dataset

public:
    ObjaverseBridge();
    ~ObjaverseBridge() = default;

    void Initialize();
    void PopulateCuratedCatalog();
    void SearchLiveApi(const std::string& query = "");

    [[nodiscard]] const std::vector<ObjaverseAsset>& GetCatalog() const noexcept { return m_Catalog; }
    [[nodiscard]] std::vector<ObjaverseAsset>& GetCatalog() noexcept { return m_Catalog; }
    [[nodiscard]] bool IsSearching() const noexcept { return m_IsSearching; }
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

    [[nodiscard]] const ObjaverseAsset* FindAsset(const std::string& query) const;
    [[nodiscard]] std::string ResolveModelPath(const ObjaverseAsset& asset) const;

    Entity InstantiateInScene(const ObjaverseAsset& asset, Scene& scene, const Vec3& spawnPosition);
    void DownloadAndInstantiateAsset(ObjaverseAsset& asset, Scene& scene, const Vec3& spawnPosition,
                                     std::function<void(bool success, Entity spawned)> onComplete = nullptr);
    void LoadThumbnailAsync(ObjaverseAsset& asset);
};

} // namespace Hela
