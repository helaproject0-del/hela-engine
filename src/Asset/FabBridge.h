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

enum class FabCategory {
    All = 0,
    MegascansRocks,
    MegascansRuins,
    MegascansNature,
    Characters,
    Vehicles,
    Weapons,
    Props
};

struct FabAsset {
    std::string UID;              // Fab asset ID (e.g. "fab_cliff_01", "megascan_boulder_01")
    std::string Name;             // Display name (e.g. "Megascans Nordic Coastal Cliff")
    std::string Publisher = "Epic Games"; // "Epic Games", "Quixel Megascans", "Fab Community"
    std::string License = "Fab Standard"; // "Fab Standard", "CC0", "CC-BY"
    FabCategory Category = FabCategory::Props;
    std::string CategoryStr = "props";
    int TriangleCount = 0;        // Polygon / triangle count
    int Resolution = 4;           // 2K / 4K PBR resolution
    std::string Format = "glTF";  // "glTF", "FBX", "OBJ"
    std::string Icon = "💎";

    // Preview Thumbnail
    std::string RemoteThumbUrl;
    std::string LocalThumbPath;
    std::shared_ptr<Texture2D> ThumbnailTexture;
    bool IsThumbnailLoading = false;
    bool LocalThumbChecked = false;

    // Download & Local Path
    std::string RemoteDownloadUrl;
    std::string LocalModelPath;
    std::string FallbackModelPath;
    bool IsDownloaded = false;
    bool IsDownloading = false;
    Vec3 DefaultScale = {1.0f, 1.0f, 1.0f};
    PBRMaterialType DefaultMaterial = PBRMaterialType::FloorCobblestone;
};

class FabBridge {
private:
    std::vector<FabAsset> m_Catalog;
    std::string m_ApiToken;
    bool m_IsSearching = false;
    bool m_IsOnlineConnected = false;
    std::string m_StatusMessage;
    int m_SelectedCategory = 0;
    char m_SearchFilter[64] = "";
    int m_TotalOnlineCount = 0;

    void ParseLiveSearchJson(const std::string& json);

public:
    FabBridge();
    ~FabBridge() = default;

    void Initialize();
    void PopulateCuratedCatalog();
    void SearchLiveApi(const std::string& query = "");

    [[nodiscard]] const std::vector<FabAsset>& GetCatalog() const noexcept { return m_Catalog; }
    [[nodiscard]] std::vector<FabAsset>& GetCatalog() noexcept { return m_Catalog; }
    [[nodiscard]] bool IsSearching() const noexcept { return m_IsSearching; }
    [[nodiscard]] bool IsConnected() const noexcept { return m_IsOnlineConnected; }
    [[nodiscard]] const std::string& GetStatus() const noexcept { return m_StatusMessage; }
    [[nodiscard]] int GetTotalOnlineCount() const noexcept { return m_TotalOnlineCount; }

    int& GetSelectedCategory() noexcept { return m_SelectedCategory; }
    char* GetSearchFilter() noexcept { return m_SearchFilter; }

    [[nodiscard]] const std::string& GetApiToken() const noexcept { return m_ApiToken; }
    void SetApiToken(const std::string& token) { m_ApiToken = token; }
    [[nodiscard]] bool HasApiToken() const noexcept { return !m_ApiToken.empty(); }

    [[nodiscard]] int GetLocalCount() const noexcept {
        int count = 0;
        for (const auto& a : m_Catalog) {
            if (a.IsDownloaded) count++;
        }
        return count;
    }

    [[nodiscard]] const FabAsset* FindAsset(const std::string& query) const;
    [[nodiscard]] std::string ResolveModelPath(const FabAsset& asset) const;

    Entity InstantiateInScene(const FabAsset& asset, Scene& scene, const Vec3& spawnPosition);
    void DownloadAndInstantiateAsset(FabAsset& asset, Scene& scene, const Vec3& spawnPosition,
                                     std::function<void(bool success, Entity spawned)> onComplete = nullptr);
    void LoadThumbnailAsync(FabAsset& asset);

    static void AutoDetectTexturesForModel(const std::string& modelPath,
                                          std::string& outDiff, std::string& outNor, std::string& outArm);
};

} // namespace Hela
