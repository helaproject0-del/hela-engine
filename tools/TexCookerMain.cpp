#include "../src/Asset/TextureCooker.h"

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cout << "HELA KTX2 (UASTC + Zstd -> BC7) Asset Texture Cooker\n"
                  << "Usage:\n"
                  << "  HelaTexCooker <file_or_dir> [--force] [--no-mips] [--srgb | --linear]\n";
        return 1;
    }

    std::string target = argv[1];
    bool force = false;
    bool genMips = true;
    int srgbOverride = -1; // -1 = auto

    for (int i = 2; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--force") force = true;
        else if (arg == "--no-mips") genMips = false;
        else if (arg == "--srgb") srgbOverride = 1;
        else if (arg == "--linear") srgbOverride = 0;
    }

    std::error_code ec;
    const std::filesystem::path p(target);
    if (!std::filesystem::exists(p, ec)) {
        std::cerr << "[HelaTexCooker ERROR] Path not found: " << target << std::endl;
        return 1;
    }

    if (std::filesystem::is_regular_file(p, ec)) {
        std::filesystem::path dst = p;
        dst.replace_extension(".ktx2");
        const bool srgb = (srgbOverride >= 0) ? (srgbOverride == 1) : Hela::TextureCooker::InferSRGBFromPath(p.string());
        std::string err;
        if (!Hela::TextureCooker::CookFileToKTX2(p.string(), dst.string(), srgb, genMips, &err)) {
            std::cerr << "[HelaTexCooker ERROR] " << err << std::endl;
            return 1;
        }
        const auto dstBytes = std::filesystem::file_size(dst, ec);
        std::cout << "[HelaTexCooker OK] " << p.string() << " -> " << dst.string()
                  << " (" << dstBytes << " bytes, sRGB=" << (srgb ? "true" : "false") << ")\n";
        return 0;
    }

    const Hela::TextureCookStats stats = Hela::TextureCooker::CookDirectoryToKTX2(target, !force, genMips);
    std::cout << "[HelaTexCooker SUMMARY] Cooked=" << stats.Cooked
              << " Skipped=" << stats.Skipped
              << " Failed=" << stats.Failed
              << " SourceMB=" << (static_cast<double>(stats.SourceBytes) / (1024.0 * 1024.0))
              << " Ktx2MB=" << (static_cast<double>(stats.Ktx2Bytes) / (1024.0 * 1024.0)) << "\n";
    return stats.Failed > 0 ? 1 : 0;
}
