#include "TextureCooker.h"

#ifdef HELA_TEX_COOKER_STANDALONE
#define STB_IMAGE_IMPLEMENTATION
#endif
#include "../Vendor/stb_image.h"

#include "../Vendor/basisu_encoder/basisu_comp.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <mutex>

namespace Hela {

namespace {

std::string ToLowerASCII(std::string s) {
    for (char& ch : s) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return s;
}

bool IsCookableExtension(const std::string& extLower) {
    return extLower == ".png" || extLower == ".jpg" || extLower == ".jpeg" ||
           extLower == ".tga" || extLower == ".bmp";
}

} // namespace

void TextureCooker::InitializeEncoder() {
    static std::once_flag s_InitOnce;
    std::call_once(s_InitOnce, [] {
        basisu::basisu_encoder_init(false, false);
    });
}

bool TextureCooker::InferSRGBFromPath(const std::string& path) {
    const std::string lower = ToLowerASCII(path);
    if (lower.find("normal") != std::string::npos ||
        lower.find("_nor") != std::string::npos ||
        lower.find("_nrm") != std::string::npos ||
        lower.find("rough") != std::string::npos ||
        lower.find("metal") != std::string::npos ||
        lower.find("orm") != std::string::npos ||
        lower.find("arm") != std::string::npos ||
        lower.find("_ao") != std::string::npos ||
        lower.find("ambient") != std::string::npos ||
        lower.find("height") != std::string::npos ||
        lower.find("disp") != std::string::npos) {
        return false;
    }
    return true;
}

bool TextureCooker::CookRGBA8ToKTX2Memory(
    const uint8_t* rgbaData,
    int width,
    int height,
    bool sRGB,
    bool generateMipmaps,
    std::vector<uint8_t>& outKtx2,
    std::string* outError) {
    outKtx2.clear();
    if (!rgbaData || width <= 0 || height <= 0) {
        if (outError) *outError = "Invalid input RGBA buffer or dimensions";
        return false;
    }

    InitializeEncoder();

    uint32_t flags = static_cast<uint32_t>(basisu::cPackUASTCLevelDefault) |
                     basisu::cFlagKTX2 |
                     basisu::cFlagKTX2UASTCSuperCompression |
                     basisu::cFlagThreaded;
    if (sRGB) {
        flags |= basisu::cFlagSRGB;
    }
    if (generateMipmaps && width >= 4 && height >= 4) {
        flags |= basisu::cFlagGenMipsWrap;
    }

    size_t ktx2Size = 0;
    void* compressedPtr = basisu::basis_compress(
        basist::basis_tex_format::cUASTC_LDR_4x4,
        rgbaData,
        static_cast<uint32_t>(width),
        static_cast<uint32_t>(height),
        static_cast<uint32_t>(width),
        flags,
        0.5f,
        &ktx2Size,
        nullptr);

    if (!compressedPtr || ktx2Size == 0) {
        if (compressedPtr) basisu::basis_free_data(compressedPtr);
        if (outError) *outError = "BasisU UASTC compression returned empty output";
        return false;
    }

    const auto* bytes = static_cast<const uint8_t*>(compressedPtr);
    outKtx2.assign(bytes, bytes + ktx2Size);
    basisu::basis_free_data(compressedPtr);
    return true;
}

bool TextureCooker::CookFileToKTX2(
    const std::string& srcImagePath,
    const std::string& dstKtx2Path,
    bool sRGB,
    bool generateMipmaps,
    std::string* outError) {
    int w = 0, h = 0, ch = 0;
    stbi_set_flip_vertically_on_load(0);
    unsigned char* pixels = stbi_load(srcImagePath.c_str(), &w, &h, &ch, 4);
    if (!pixels || w <= 0 || h <= 0) {
        if (pixels) stbi_image_free(pixels);
        if (outError) *outError = "Failed to decode source image via stb_image: " + srcImagePath;
        return false;
    }

    std::vector<uint8_t> ktx2Bytes;
    const bool ok = CookRGBA8ToKTX2Memory(pixels, w, h, sRGB, generateMipmaps, ktx2Bytes, outError);
    stbi_image_free(pixels);
    if (!ok) return false;

    std::error_code ec;
    const std::filesystem::path dstPath(dstKtx2Path);
    if (dstPath.has_parent_path()) {
        std::filesystem::create_directories(dstPath.parent_path(), ec);
    }

    std::ofstream out(dstPath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        if (outError) *outError = "Failed to open output KTX2 file: " + dstKtx2Path;
        return false;
    }
    out.write(reinterpret_cast<const char*>(ktx2Bytes.data()), static_cast<std::streamsize>(ktx2Bytes.size()));
    if (!out.good()) {
        if (outError) *outError = "Failed while writing KTX2 file: " + dstKtx2Path;
        return false;
    }
    return true;
}

TextureCookStats TextureCooker::CookDirectoryToKTX2(
    const std::string& rootDir,
    bool skipExisting,
    bool generateMipmaps) {
    TextureCookStats stats{};
    std::error_code ec;
    const std::filesystem::path rootPath(rootDir);
    if (!std::filesystem::exists(rootPath, ec)) {
        return stats;
    }

    std::vector<std::filesystem::path> candidateFiles;
    if (std::filesystem::is_regular_file(rootPath, ec)) {
        candidateFiles.push_back(rootPath);
    } else if (std::filesystem::is_directory(rootPath, ec)) {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(
                 rootPath, std::filesystem::directory_options::skip_permission_denied, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            const std::string extLower = ToLowerASCII(entry.path().extension().string());
            if (!IsCookableExtension(extLower)) continue;
            const std::string pathLower = ToLowerASCII(entry.path().generic_string());
            if (pathLower.find("/.cache/") != std::string::npos) continue;
            candidateFiles.push_back(entry.path());
        }
    }

    std::sort(candidateFiles.begin(), candidateFiles.end());

    for (const auto& src : candidateFiles) {
        std::filesystem::path dst = src;
        dst.replace_extension(".ktx2");

        if (skipExisting && std::filesystem::exists(dst, ec)) {
            const auto srcTime = std::filesystem::last_write_time(src, ec);
            const auto dstTime = std::filesystem::last_write_time(dst, ec);
            if (!ec && dstTime >= srcTime) {
                ++stats.Skipped;
                continue;
            }
        }

        const uint64_t srcSize = static_cast<uint64_t>(std::filesystem::file_size(src, ec));
        const bool srgb = InferSRGBFromPath(src.string());
        std::string err;
        if (CookFileToKTX2(src.string(), dst.string(), srgb, generateMipmaps, &err)) {
            const uint64_t dstSize = static_cast<uint64_t>(std::filesystem::file_size(dst, ec));
            ++stats.Cooked;
            stats.SourceBytes += srcSize;
            stats.Ktx2Bytes += dstSize;
        } else {
            ++stats.Failed;
        }
    }

    return stats;
}

} // namespace Hela
