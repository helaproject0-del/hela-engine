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

enum class SketchfabCategory {
    All = 0,
    Characters,
    Weapons,
    Monsters,
    Vehicles,
    SciFi,
    Architecture,
    Props
};

struct SketchfabModel {
    std::string UID;              // Sketchfab model UID (e.g. "bf840a1b...")
    std::string Name;             // Display name (e.g. "Cyberpunk Mercenary")
    std::string Author;           // Creator / Artist username
    std::string License = "CC-BY"; // "CC-BY", "CC0", "Standard"
    SketchfabCategory Category = SketchfabCategory::Props;
    std::string CategoryStr = "props";
    int VertexCount = 0;
    int FaceCount = 0;            // Polygon / triangle count
    int LikeCount = 0;
    int ViewCount = 0;
    std::string Icon = "📦";

    // Preview Thumbnail
    std::string RemoteThumbUrl;   // High-res preview thumbnail URL
    std::string LocalThumbPath;   // Local cached thumbnail image path
    std::shared_ptr<Texture2D> ThumbnailTexture;
    bool IsThumbnailLoading = false;
    bool LocalThumbChecked = false;

    // Download & Disk State
    std::string RemoteDownloadUrl;// Direct download URL or API download link
    std::string LocalGltfPath;    // Local path in assets/models/sketchfab/...
    std::string LocalModelPath;   // Verified direct 3D asset path (.gltf or .obj)
    std::string FallbackModelPath;// Real 3D model path (.obj or .gltf)
    bool IsDownloaded = false;
    bool IsDownloading = false;
    Vec3 DefaultScale = {1.0f, 1.0f, 1.0f};
    PBRMaterialType DefaultMaterial = PBRMaterialType::FloorCobblestone;
};

class SketchfabBridge {
private:
    std::vector<SketchfabModel> m_Catalog;
    std::string m_ApiToken;
    bool m_IsSearching = false;
    bool m_IsOnlineConnected = false;
    std::string m_StatusMessage;
    int m_SelectedCategory = 0;
    char m_SearchFilter[64] = "";
    int m_TotalOnlineCount = 0;

    void ParseLiveSearchJson(const std::string& json);

public:
    SketchfabBridge();
    ~SketchfabBridge() = default;

    void Initialize();
    void PopulateCuratedFreeModels();
    void SearchLiveApi(const std::string& query = "");

    [[nodiscard]] const std::vector<SketchfabModel>& GetCatalog() const noexcept { return m_Catalog; }
    [[nodiscard]] std::vector<SketchfabModel>& GetCatalog() noexcept { return m_Catalog; }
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
        for (const auto& m : m_Catalog) {
            if (m.IsDownloaded) count++;
        }
        return count;
    }

    [[nodiscard]] const SketchfabModel* FindModel(const std::string& query) const;
    [[nodiscard]] std::string ResolveModelPath(const SketchfabModel& model) const;

    Entity InstantiateInScene(const SketchfabModel& model, Scene& scene, const Vec3& spawnPosition);
    void DownloadAndInstantiateModel(SketchfabModel& model, Scene& scene, const Vec3& spawnPosition,
                                     std::function<void(bool success, Entity spawned)> onComplete = nullptr);
    void LoadThumbnailAsync(SketchfabModel& model);

    static void AutoDetectTexturesForModel(const std::string& modelPath,
                                          std::string& outDiff, std::string& outNor, std::string& outArm);
};

} // namespace Hela
