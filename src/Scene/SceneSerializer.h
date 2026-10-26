#pragma once

#include <string>
#include <vector>
#include <memory>
#include "Scene.h"

namespace Hela {

class SceneSerializer {
public:
    // Serializes the given scene into a .hela scene file
    static bool Save(const std::string& filepath, const Scene& scene);

    // Deserializes a .hela scene file into the given scene (clears existing entities)
    static bool Load(const std::string& filepath, Scene& scene);

    // Returns a list of all .hela scene files found in assets/scenes/
    static std::vector<std::string> GetAvailableScenes(const std::string& directory = "assets/scenes");
};

} // namespace Hela
