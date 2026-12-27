#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Hela {

struct TextureCookStats {
    size_t Cooked = 0;
    size_t Skipped = 0;
    size_t Failed = 0;
    uint64_t SourceBytes = 0;
    uint64_t Ktx2Bytes = 0;
};

/**
 * Encodes standard LDR images (PNG/JPG/TGA/BMP) into Zstd-supercompressed UASTC 4x4 KTX2 files
 * directly compatible with Texture2D::LoadFromKTX2Memory (BC7/BC4 GPU upload).
 */
class TextureCooker {
public:
    /// Initializes encoder tables (thread-safe via std::call_once).
    static void InitializeEncoder();

    /// Returns true if a filename heuristically represents a color/albedo/emissive texture needing sRGB transfer.
    [[nodiscard]] static bool InferSRGBFromPath(const std::string& path);

    /// Encodes tightly packed RGBA8 pixels into a KTX2 UASTC + Zstd container in memory.
    [[nodiscard]] static bool CookRGBA8ToKTX2Memory(
        const uint8_t* rgbaData,
        int width,
        int height,
        bool sRGB,
        bool generateMipmaps,
        std::vector<uint8_t>& outKtx2,
        std::string* outError = nullptr);

    /// Reads an image file (PNG/JPG/TGA/BMP) from disk and writes a compressed .ktx2 output file.
    [[nodiscard]] static bool CookFileToKTX2(
        const std::string& srcImagePath,
        const std::string& dstKtx2Path,
        bool sRGB,
        bool generateMipmaps = true,
        std::string* outError = nullptr);

    /// Recursively cooks supported texture images under rootDir into .ktx2 companions.
    static TextureCookStats CookDirectoryToKTX2(
        const std::string& rootDir,
        bool skipExisting = true,
        bool generateMipmaps = true);
};

} // namespace Hela
