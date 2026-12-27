#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "../RHI/RHITypes.h"

namespace Hela {

struct CompressedMipStorage {
    uint32_t Width = 0;
    uint32_t Height = 0;
    std::vector<uint8_t> Data;
};

class Texture2D {
private:
    unsigned int m_RendererID = 0;
    mutable uintptr_t m_ImGuiTextureHandle = 0;
    mutable uint32_t m_ImGuiTextureEpoch = 0;
    int m_Width = 0;
    int m_Height = 0;
    std::string m_FilePath;
    bool m_LastSRGB = false;
    bool m_HasAlphaCutout = false;
    bool m_HasCompanionDisplacement = false;
    bool m_OwnsGLTexture = false;
    bool m_IsHDR = false;
    int m_Channels = 4;
    std::vector<uint8_t> m_DeferredRGBA;
    std::vector<float> m_HDRData;
    Hela::RHI::RHICompressedFormat m_CompressedFormat = Hela::RHI::RHICompressedFormat::None;
    std::vector<CompressedMipStorage> m_CompressedMips;

public:
    Texture2D() = default;
    ~Texture2D();

    Texture2D(const Texture2D&) = delete;
    Texture2D& operator=(const Texture2D&) = delete;

    Texture2D(Texture2D&& other) noexcept;
    Texture2D& operator=(Texture2D&& other) noexcept;

    bool LoadFromMemory(int width, int height, const uint8_t* rgbaData, bool sRGB = false);
    bool LoadFromFile(const std::string& filepath, bool sRGB = false);
    bool LoadFromHDRFile(const std::string& filepath, bool flipVertically = false);
    bool LoadFromHDRMemory(int width, int height, const float* floatData, int channels = 4, bool equirectangularWrap = true);
    bool LoadFromMemoryEncoded(const uint8_t* encodedData, size_t length, bool flipVertically = false, bool sRGB = false);
    bool LoadFromKTX2Memory(const uint8_t* ktx2Data, size_t length, bool sRGB = false);
    [[nodiscard]] static bool IsKTX2Memory(const uint8_t* data, size_t length) noexcept;
    static std::shared_ptr<Texture2D> GetOrLoad(const std::string& filepath, bool sRGB = false);
    static std::shared_ptr<Texture2D> GetOrLoadHDR(const std::string& filepath, bool flipVertically = false);
    static std::shared_ptr<Texture2D> GetOrLoadPackedORM(const std::string& aoPath, const std::string& roughPath, const std::string& metalPath);
    static std::shared_ptr<Texture2D> GetOrLoadGLTFMetallicRoughnessORM(
        const std::string& mrPath, const uint8_t* mrEncodedBytes, size_t mrEncodedLen,
        const std::string& occlusionPath, const uint8_t* occEncodedBytes, size_t occEncodedLen,
        const std::string& cacheTag = "");
    static void SetMaxGLTextureDimension(int maxDim) noexcept;
    [[nodiscard]] static int GetMaxGLTextureDimension() noexcept;
    static std::shared_ptr<Texture2D> GetDefaultWhite();
    static std::shared_ptr<Texture2D> GetDefaultFlatNormal();
    static void ReleaseGLResources();
    // Drops cached textures that are no longer referenced outside the cache.
    // Returns the number of purged cache entries.
    static size_t PurgeUnused();
    [[nodiscard]] static size_t GetCacheSize() noexcept;
    void Bind(unsigned int slot = 0) const;
    void Unbind() const;

    [[nodiscard]] unsigned int GetRendererID() const { return m_RendererID; }
    [[nodiscard]] uintptr_t GetImGuiTextureHandle() const noexcept;
    [[nodiscard]] uintptr_t GetOrCreateImGuiTextureHandle();
    [[nodiscard]] uintptr_t GetOrCreateDX12Handle();
    [[nodiscard]] uintptr_t GetOrCreateVulkanHandle();
    [[nodiscard]] const std::string& GetFilePath() const noexcept { return m_FilePath; }
    [[nodiscard]] bool IsSRGB() const noexcept { return m_LastSRGB; }
    [[nodiscard]] bool HasAlphaCutout() const noexcept { return m_HasAlphaCutout; }
    [[nodiscard]] bool HasCompanionDisplacement() const noexcept { return m_HasCompanionDisplacement; }
    [[nodiscard]] const std::vector<uint8_t>& GetDeferredRGBA() const noexcept { return m_DeferredRGBA; }
    [[nodiscard]] bool IsHDR() const noexcept { return m_IsHDR; }
    [[nodiscard]] int GetChannels() const noexcept { return m_Channels; }
    [[nodiscard]] const std::vector<float>& GetHDRData() const noexcept { return m_HDRData; }
    [[nodiscard]] bool IsCompressed() const noexcept {
        return m_CompressedFormat != Hela::RHI::RHICompressedFormat::None && !m_CompressedMips.empty();
    }
    [[nodiscard]] Hela::RHI::RHICompressedFormat GetCompressedFormat() const noexcept { return m_CompressedFormat; }
    [[nodiscard]] const std::vector<CompressedMipStorage>& GetCompressedMips() const noexcept { return m_CompressedMips; }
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
