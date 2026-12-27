#include "AssetRegistry.h"
#include <algorithm>
#include <fstream>
#include <iostream>

namespace Hela {

    AssetRegistry& AssetRegistry::Get() {
        static AssetRegistry s_Instance;
        return s_Instance;
    }

    AssetType AssetRegistry::DeduceAssetType(const std::string& extension) {
        std::string ext = extension;
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

        if (ext == ".hela") return AssetType::Scene;
        if (ext == ".obj" || ext == ".fbx" || ext == ".gltf" || ext == ".glb" || ext == ".emm") return AssetType::Mesh;
        if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".tga" || ext == ".bmp" || ext == ".hdr") return AssetType::Texture;
        if (ext == ".hela_mat") return AssetType::Material;
        if (ext == ".wav" || ext == ".mp3" || ext == ".ogg" || ext == ".flac") return AssetType::Audio;
        if (ext == ".lua") return AssetType::Script;
        if (ext == ".prefab" || ext == ".hela_prefab") return AssetType::Prefab;

        return AssetType::Unknown;
    }

    UUID AssetRegistry::RegisterAsset(const std::string& path, AssetType type) {
        // Normalize slashes
        std::string normPath = path;
        std::replace(normPath.begin(), normPath.end(), '\\', '/');

        auto it = m_PathToUUID.find(normPath);
        if (it != m_PathToUUID.end()) {
            return it->second;
        }

        // Check if a .meta sidecar file exists with a persistent UUID
        std::string metaPath = normPath + ".meta";
        UUID assetUUID;
        bool loadedMeta = false;

        if (std::filesystem::exists(metaPath)) {
            std::ifstream meta(metaPath);
            if (meta.is_open()) {
                std::string line;
                while (std::getline(meta, line)) {
                    if (line.rfind("uuid:", 0) == 0) {
                        std::string hex = line.substr(5);
                        hex.erase(0, hex.find_first_not_of(" \t\r\n"));
                        hex.erase(hex.find_last_not_of(" \t\r\n") + 1);
                        assetUUID = UUID::FromString(hex);
                        if (assetUUID.IsValid()) {
                            loadedMeta = true;
                            break;
                        }
                    }
                }
                meta.close();
            }
        }

        if (!loadedMeta) {
            assetUUID = UUID(); // Generate fresh unique UUID
            // Persist to .meta sidecar file
            std::ofstream meta(metaPath);
            if (meta.is_open()) {
                meta << "uuid: " << assetUUID.ToString() << "\n";
                meta.close();
            }
        }

        if (type == AssetType::Unknown) {
            std::filesystem::path p(normPath);
            type = DeduceAssetType(p.extension().string());
        }

        AssetMetadata meta;
        meta.ID = assetUUID;
        meta.Type = type;
        meta.FilePath = normPath;

        try {
            if (std::filesystem::exists(normPath)) {
                meta.FileSize = std::filesystem::file_size(normPath);
            }
        } catch (...) {}

        m_Assets[assetUUID] = meta;
        m_PathToUUID[normPath] = assetUUID;

        return assetUUID;
    }

    void AssetRegistry::ScanDirectory(const std::string& rootDir) {
        if (!std::filesystem::exists(rootDir) || !std::filesystem::is_directory(rootDir)) {
            return;
        }

        try {
            for (const auto& entry : std::filesystem::recursive_directory_iterator(rootDir)) {
                if (entry.is_regular_file()) {
                    std::string ext = entry.path().extension().string();
                    if (ext == ".meta") continue; // Ignore sidecar files

                    std::string path = entry.path().string();
                    std::replace(path.begin(), path.end(), '\\', '/');
                    RegisterAsset(path);
                }
            }
        } catch (...) {}
    }

    bool AssetRegistry::HasAsset(UUID id) const {
        return m_Assets.find(id) != m_Assets.end();
    }

    bool AssetRegistry::HasAsset(const std::string& path) const {
        std::string normPath = path;
        std::replace(normPath.begin(), normPath.end(), '\\', '/');
        return m_PathToUUID.find(normPath) != m_PathToUUID.end();
    }

    const AssetMetadata* AssetRegistry::GetMetadata(UUID id) const {
        auto it = m_Assets.find(id);
        return it != m_Assets.end() ? &it->second : nullptr;
    }

    const AssetMetadata* AssetRegistry::GetMetadata(const std::string& path) const {
        std::string normPath = path;
        std::replace(normPath.begin(), normPath.end(), '\\', '/');
        auto it = m_PathToUUID.find(normPath);
        if (it != m_PathToUUID.end()) {
            return GetMetadata(it->second);
        }
        return nullptr;
    }

    UUID AssetRegistry::GetUUID(const std::string& path) const {
        std::string normPath = path;
        std::replace(normPath.begin(), normPath.end(), '\\', '/');
        auto it = m_PathToUUID.find(normPath);
        return it != m_PathToUUID.end() ? it->second : UUID(0);
    }

    std::string AssetRegistry::GetPath(UUID id) const {
        auto it = m_Assets.find(id);
        return it != m_Assets.end() ? it->second.FilePath : "";
    }

} // namespace Hela
