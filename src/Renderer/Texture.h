#pragma once

#include <cstdint>
#include <memory>
#include <string>

namespace Hela {

class Texture2D {
private:
    unsigned int m_RendererID = 0;
    uintptr_t m_ImGuiTextureHandle = 0;
    int m_Width = 0;
    int m_Height = 0;

public:
    Texture2D() = default;
    ~Texture2D();

    Texture2D(const Texture2D&) = delete;
    Texture2D& operator=(const Texture2D&) = delete;

    Texture2D(Texture2D&& other) noexcept;
    Texture2D& operator=(Texture2D&& other) noexcept;

    bool LoadFromMemory(int width, int height, const uint8_t* rgbaData, bool sRGB = false);
    bool LoadFromFile(const std::string& filepath, bool sRGB = false);
    bool LoadFromMemoryEncoded(const uint8_t* encodedData, size_t length, bool flipVertically = false, bool sRGB = false);
    static std::shared_ptr<Texture2D> GetOrLoad(const std::string& filepath, bool sRGB = false);
    static std::shared_ptr<Texture2D> GetOrLoadPackedORM(const std::string& aoPath, const std::string& roughPath, const std::string& metalPath);
    static std::shared_ptr<Texture2D> GetDefaultWhite();
    static std::shared_ptr<Texture2D> GetDefaultFlatNormal();
    static void ReleaseGLResources();
    void Bind(unsigned int slot = 0) const;
    void Unbind() const;

    [[nodiscard]] unsigned int GetRendererID() const { return m_RendererID; }
    [[nodiscard]] uintptr_t GetImGuiTextureHandle() const noexcept;
    [[nodiscard]] int GetWidth() const { return m_Width; }
    [[nodiscard]] int GetHeight() const { return m_Height; }

    static std::unique_ptr<Texture2D> CreateFromHeightmapToNormal(int width, int height, const float* heightmap, float strength = 3.5f);
    static std::unique_ptr<Texture2D> CreateNormalAndRoughness(int width, int height, const float* heightmap, const float* roughnessMap, float strength = 3.5f);
};

// AAA Physically Based Rendering Material
struct PBRMaterial {
    std::unique_ptr<Texture2D> AlbedoMap;
    std::unique_ptr<Texture2D> NormalMap;
    float Metallic = 0.0f;
    float Roughness = 0.5f;
    float AO = 1.0f;

    static std::unique_ptr<PBRMaterial> CreateStoneFloor(int size = 1024);
    static std::unique_ptr<PBRMaterial> CreateGoldRelic(int size = 1024);
    static std::unique_ptr<PBRMaterial> CreateMarblePillar(int size = 1024);
    static std::unique_ptr<PBRMaterial> CreateWoodPlank(int size = 1024);
};

} // namespace Hela
