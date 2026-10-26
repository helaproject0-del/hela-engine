#pragma once

#include <vector>
#include <string>
#include <memory>
#include <unordered_map>
#include <glad/glad.h>
#include "../Math/HelaMath.h"
#include "Camera.h" // For AABB
#include "Texture.h"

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

    std::shared_ptr<Texture2D> m_AlbedoMap;
    std::shared_ptr<Texture2D> m_NormalMap;
    std::shared_ptr<Texture2D> m_RoughnessMap;
    bool m_HasCustomTextures = false;
    bool m_TexturesSearched = false;

public:
    Model() = default;
    ~Model();

    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;

    bool LoadFromOBJ(const std::string& filepath);
    bool LoadFromGLTF(const std::string& filepath);
    bool LoadFromFBX(const std::string& filepath);
    void AutoDetectTextures();
    void BindCustomTextures() const;
    void Draw() const;

    void SetTextures(std::shared_ptr<Texture2D> albedo, std::shared_ptr<Texture2D> normal = nullptr, std::shared_ptr<Texture2D> roughness = nullptr) {
        m_AlbedoMap = albedo;
        m_NormalMap = normal;
        m_RoughnessMap = roughness;
        m_HasCustomTextures = (m_AlbedoMap != nullptr);
    }

    [[nodiscard]] bool HasCustomTextures() const noexcept { return m_HasCustomTextures; }
    [[nodiscard]] Texture2D* GetAlbedoMap() const noexcept { return m_AlbedoMap.get(); }
    [[nodiscard]] Texture2D* GetNormalMap() const noexcept { return m_NormalMap.get(); }
    [[nodiscard]] Texture2D* GetRoughnessMap() const noexcept { return m_RoughnessMap.get(); }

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
    static void UnloadModel(const std::string& filepath) { s_ModelCache.erase(filepath); }
    static void Clear();
};

} // namespace Hela
