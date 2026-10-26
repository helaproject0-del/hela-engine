#pragma once

#include <string>
#include <vector>
#include <functional>
#include <memory>
#include "../Math/HelaMath.h"
#include "../Scene/Scene.h"
#include "../Renderer/Camera.h"

namespace Hela {

enum class PolyHavenCategory {
    All = 0,
    Architecture,
    Statues,
    Props,
    Furniture,
    Weapons
};

struct PolyHavenAsset {
    std::string ID;
    std::string Name;
    PolyHavenCategory Category;
    std::string CategoryStr;
    int PolyCount = 0;
    std::string License = "CC0 Public Domain";
    std::string Icon = "📦";
    std::string ModelPath;
    PBRMaterialType DefaultMaterial = PBRMaterialType::PillarMarble;
    Vec3 DefaultScale = {1.0f, 1.0f, 1.0f};
    bool IsDownloaded = false;
    bool IsCustomMesh = false;
    MeshShape FallbackShape = MeshShape::Cube;
    std::string RemoteGltfUrl;
};

class PolyHavenBridge {
private:
    std::vector<PolyHavenAsset> m_Catalog;
    bool m_IsFetching = false;
    bool m_IsOnlineConnected = false;
    std::string m_StatusMessage;
    int m_SelectedCategory = 0;
    char m_SearchFilter[64] = "";

    void PopulateCuratedCatalog();

public:
    PolyHavenBridge();
    ~PolyHavenBridge() = default;

    void Initialize();
    void RefreshFromApi();

    [[nodiscard]] const std::vector<PolyHavenAsset>& GetCatalog() const noexcept { return m_Catalog; }
    [[nodiscard]] bool IsFetching() const noexcept { return m_IsFetching; }
    [[nodiscard]] bool IsConnected() const noexcept { return m_IsOnlineConnected; }
    [[nodiscard]] const std::string& GetStatus() const noexcept { return m_StatusMessage; }

    int& GetSelectedCategory() noexcept { return m_SelectedCategory; }
    char* GetSearchFilter() noexcept { return m_SearchFilter; }

    Entity InstantiateInScene(const PolyHavenAsset& asset, Scene& scene, const Vec3& spawnPosition);
    void DownloadAsset(PolyHavenAsset& asset, std::function<void(bool success)> onComplete);
};

} // namespace Hela
