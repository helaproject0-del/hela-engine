#pragma once

#include <cstdint>
#include <memory>
#include <string>

namespace Hela {

enum class TextureType {
    StoneFloor,
    GoldRelic,
    MarblePillar,
    WoodPlank
};

class Texture2D {
private:
    unsigned int m_RendererID = 0;
    int m_Width = 0;
    int m_Height = 0;

public:
    Texture2D() = default;
    ~Texture2D();

    Texture2D(const Texture2D&) = delete;
    Texture2D& operator=(const Texture2D&) = delete;

    Texture2D(Texture2D&& other) noexcept;
    Texture2D& operator=(Texture2D&& other) noexcept;

    bool LoadFromMemory(int width, int height, const uint8_t* rgbaData);
    void Bind(unsigned int slot = 0) const;
    void Unbind() const;

    [[nodiscard]] unsigned int GetRendererID() const { return m_RendererID; }
    [[nodiscard]] int GetWidth() const { return m_Width; }
    [[nodiscard]] int GetHeight() const { return m_Height; }

    // Procedural Material Generators
    static std::unique_ptr<Texture2D> CreateStoneFloor(int size = 512);
    static std::unique_ptr<Texture2D> CreateGoldRelic(int size = 512);
    static std::unique_ptr<Texture2D> CreateMarblePillar(int size = 512);
    static std::unique_ptr<Texture2D> CreateWoodPlank(int size = 512);
};

} // namespace Hela
