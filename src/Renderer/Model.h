#pragma once

#include <vector>
#include <string>
#include <memory>
#include <unordered_map>
#include <glad/glad.h>
#include "../Math/HelaMath.h"
#include "Camera.h" // For AABB

namespace Hela {

struct ModelVertex {
    Vec3 Position;
    Vec3 Normal;
    Vec3 Color;
    Vec2 TexCoord;
    Vec3 Tangent;
};

struct Submesh {
    unsigned int VAO = 0;
    unsigned int VBO = 0;
    unsigned int EBO = 0;
    size_t IndexCount = 0;
    size_t VertexCount = 0;
    bool HasIndices = false;
    AABB Bounds;
};

class Model {
private:
    std::string m_FilePath;
    std::string m_Name;
    std::vector<Submesh> m_Submeshes;
    size_t m_TotalVertices = 0;
    size_t m_TotalTriangles = 0;
    AABB m_BoundingBox;
    bool m_Loaded = false;

public:
    Model() = default;
    ~Model();

    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;

    bool LoadFromOBJ(const std::string& filepath);
    bool LoadFromGLTF(const std::string& filepath);
    void Draw() const;

    [[nodiscard]] bool IsLoaded() const noexcept { return m_Loaded; }
    [[nodiscard]] const std::string& GetFilePath() const noexcept { return m_FilePath; }
    [[nodiscard]] const std::string& GetName() const noexcept { return m_Name; }
    [[nodiscard]] size_t GetVertexCount() const noexcept { return m_TotalVertices; }
    [[nodiscard]] size_t GetTriangleCount() const noexcept { return m_TotalTriangles; }
    [[nodiscard]] const AABB& GetBounds() const noexcept { return m_BoundingBox; }
};

class ModelManager {
private:
    static inline std::unordered_map<std::string, std::shared_ptr<Model>> s_ModelCache;

public:
    static std::shared_ptr<Model> GetOrLoadModel(const std::string& filepath);
    static void PreloadBuiltinModels();
    static const std::unordered_map<std::string, std::shared_ptr<Model>>& GetLoadedModels() { return s_ModelCache; }
    static void Clear();
};

} // namespace Hela
