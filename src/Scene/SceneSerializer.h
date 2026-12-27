#pragma once

#include <string>
#include <vector>
#include <memory>
#include <functional>
#include "Scene.h"

namespace Hela {

class SceneSerializer {
public:
    // Serializes the given scene into a .hela scene file
    static bool Save(const std::string& filepath, const Scene& scene);

    // Deserializes a .hela scene file into the given scene (clears existing entities)
    static bool Load(const std::string& filepath, Scene& scene,
                     std::function<void(size_t current, size_t total, const std::string& entityName)> onEntity = nullptr);

    // Prefab template serialization & instantiation (.hela_prefab)
    static bool SavePrefab(const std::string& filepath, const Entity& entity, const Scene& scene);
    static Entity InstantiatePrefab(const std::string& filepath, Scene& scene,
                                    const Vec3& position = {0.0f, 0.0f, 0.0f},
                                    const Vec3& rotation = {0.0f, 0.0f, 0.0f},
                                    const Vec3& scale = {1.0f, 1.0f, 1.0f});

    // Returns a list of all .hela scene files found in assets/scenes/
    static std::vector<std::string> GetAvailableScenes(const std::string& directory = "assets/scenes");
};

} // namespace Hela
