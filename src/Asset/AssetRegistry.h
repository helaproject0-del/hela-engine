#pragma once

#include <string>
#include <unordered_map>
#include <vector>
#include <filesystem>
#include "../Core/UUID.h"

namespace Hela {

enum class AssetType : uint8_t {
    Unknown = 0,
    Scene,
    Mesh,
    Texture,
    Material,
    Audio,
    Script,
    Prefab
};

struct AssetMetadata {
    UUID ID = 0;
    AssetType Type = AssetType::Unknown;
    std::string FilePath;
    uint64_t FileSize = 0;
};

class AssetRegistry {
public:
    static AssetRegistry& Get();

    void ScanDirectory(const std::string& rootDir = "assets");
    UUID RegisterAsset(const std::string& path, AssetType type = AssetType::Unknown);

    [[nodiscard]] bool HasAsset(UUID id) const;
    [[nodiscard]] bool HasAsset(const std::string& path) const;

    [[nodiscard]] const AssetMetadata* GetMetadata(UUID id) const;
    [[nodiscard]] const AssetMetadata* GetMetadata(const std::string& path) const;

    [[nodiscard]] UUID GetUUID(const std::string& path) const;
    [[nodiscard]] std::string GetPath(UUID id) const;

    [[nodiscard]] const std::unordered_map<UUID, AssetMetadata>& GetAllAssets() const { return m_Assets; }

    static AssetType DeduceAssetType(const std::string& extension);

private:
    std::unordered_map<UUID, AssetMetadata> m_Assets;
    std::unordered_map<std::string, UUID> m_PathToUUID;
};

} // namespace Hela
