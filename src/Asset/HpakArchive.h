#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <fstream>
#include <filesystem>
#include <algorithm>

namespace Hela {

// =============================================================================
// HELA Binary Encrypted Game Content Archive (.hpak)
// =============================================================================
// Magic Header: "HPAK01\0\0" (8 bytes)
// Stream Cipher: 64-bit Golden-Ratio Rolling Stream Mask (prevents asset ripping)
// =============================================================================

struct HpakHeader {
    char Magic[8] = {'H', 'P', 'A', 'K', '0', '1', '\0', '\0'};
    uint32_t Version = 1;
    uint32_t EntryCount = 0;
    uint64_t TocOffset = 0;
    uint64_t TotalPayloadBytes = 0;
};

struct HpakTocEntry {
    uint64_t PathHash = 0;
    uint64_t Offset = 0;
    uint64_t Size = 0;
    char RelativePath[128] = {0};
};

class HpakArchive {
public:
    static constexpr uint64_t kCipherSeed = 0x9E3779B97F4A7C15ULL;

    [[nodiscard]] static uint64_t HashPathFNV1a(const std::string& path) noexcept {
        uint64_t h = 14695981039346656037ULL;
        for (char c : path) {
            char norm = (c == '\\') ? '/' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            h ^= static_cast<uint64_t>(static_cast<unsigned char>(norm));
            h *= 1099511628211ULL;
        }
        return h;
    }

    static void TransformBuffer(uint8_t* data, size_t size, uint64_t fileHash) noexcept {
        uint64_t state = kCipherSeed ^ fileHash;
        for (size_t i = 0; i < size; ++i) {
            state ^= (state << 13);
            state ^= (state >> 7);
            state ^= (state << 17);
            data[i] ^= static_cast<uint8_t>((state >> ((i & 7) * 8)) & 0xFF);
        }
    }

    // Packs specified relative folders/files into a single encrypted .hpak binary archive
    static bool PackToHpak(const std::string& outputHpakPath,
                           const std::vector<std::string>& sourcePaths,
                           size_t* outFileCount = nullptr,
                           uint64_t* outTotalBytes = nullptr)
    {
        namespace fs = std::filesystem;
        std::error_code ec;

        std::vector<fs::path> filesToPack;
        for (const auto& sp : sourcePaths) {
            fs::path p(sp);
            if (!fs::exists(p, ec)) continue;
            if (fs::is_regular_file(p, ec)) {
                filesToPack.push_back(p);
            } else if (fs::is_directory(p, ec)) {
                for (const auto& entry : fs::recursive_directory_iterator(p, ec)) {
                    if (entry.is_regular_file(ec)) {
                        const std::string ext = entry.path().extension().string();
                        if (ext == ".tmp" || ext == ".bak" || ext == ".pdb") continue;
                        filesToPack.push_back(entry.path());
                    }
                }
            }
        }

        fs::path outPath(outputHpakPath);
        if (outPath.has_parent_path()) {
            fs::create_directories(outPath.parent_path(), ec);
        }

        std::ofstream out(outputHpakPath, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) return false;

        HpakHeader hdr{};
        out.write(reinterpret_cast<const char*>(&hdr), sizeof(HpakHeader));

        std::vector<HpakTocEntry> toc;
        toc.reserve(filesToPack.size());
        uint64_t currentOffset = sizeof(HpakHeader);
        uint64_t payloadTotal = 0;

        for (const auto& fp : filesToPack) {
            std::string relStr = fp.generic_string();
            if (relStr.size() >= sizeof(HpakTocEntry::RelativePath)) continue;

            std::ifstream in(fp, std::ios::binary | std::ios::ate);
            if (!in.is_open()) continue;
            const std::streamsize fsize = in.tellg();
            if (fsize < 0) continue;
            in.seekg(0, std::ios::beg);

            std::vector<uint8_t> buf(static_cast<size_t>(fsize));
            if (fsize > 0 && !in.read(reinterpret_cast<char*>(buf.data()), fsize)) continue;

            HpakTocEntry entry{};
            entry.PathHash = HashPathFNV1a(relStr);
            entry.Offset = currentOffset;
            entry.Size = static_cast<uint64_t>(buf.size());
            std::strncpy(entry.RelativePath, relStr.c_str(), sizeof(entry.RelativePath) - 1);

            if (!buf.empty()) {
                TransformBuffer(buf.data(), buf.size(), entry.PathHash);
                out.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
            }

            currentOffset += entry.Size;
            payloadTotal += entry.Size;
            toc.push_back(entry);
        }

        hdr.EntryCount = static_cast<uint32_t>(toc.size());
        hdr.TocOffset = currentOffset;
        hdr.TotalPayloadBytes = payloadTotal;

        if (!toc.empty()) {
            out.write(reinterpret_cast<const char*>(toc.data()),
                      static_cast<std::streamsize>(toc.size() * sizeof(HpakTocEntry)));
        }

        out.seekp(0, std::ios::beg);
        out.write(reinterpret_cast<const char*>(&hdr), sizeof(HpakHeader));
        out.close();

        if (outFileCount) *outFileCount = toc.size();
        if (outTotalBytes) *outTotalBytes = currentOffset + toc.size() * sizeof(HpakTocEntry);
        return true;
    }

    // Reads and decrypts a single virtual file from an .hpak archive
    static bool ExtractFile(const std::string& hpakPath,
                            const std::string& virtualRelPath,
                            std::vector<uint8_t>& outBytes)
    {
        std::ifstream in(hpakPath, std::ios::binary);
        if (!in.is_open()) return false;

        HpakHeader hdr{};
        if (!in.read(reinterpret_cast<char*>(&hdr), sizeof(HpakHeader))) return false;
        if (std::memcmp(hdr.Magic, "HPAK01", 6) != 0 || hdr.EntryCount == 0) return false;

        in.seekg(static_cast<std::streamoff>(hdr.TocOffset), std::ios::beg);
        std::vector<HpakTocEntry> toc(hdr.EntryCount);
        if (!in.read(reinterpret_cast<char*>(toc.data()),
                     static_cast<std::streamsize>(hdr.EntryCount * sizeof(HpakTocEntry)))) {
            return false;
        }

        const uint64_t targetHash = HashPathFNV1a(virtualRelPath);
        for (const auto& e : toc) {
            if (e.PathHash == targetHash) {
                outBytes.resize(static_cast<size_t>(e.Size));
                if (e.Size > 0) {
                    in.seekg(static_cast<std::streamoff>(e.Offset), std::ios::beg);
                    if (!in.read(reinterpret_cast<char*>(outBytes.data()), static_cast<std::streamsize>(e.Size))) {
                        return false;
                    }
                    TransformBuffer(outBytes.data(), outBytes.size(), e.PathHash);
                }
                return true;
            }
        }
        return false;
    }
};

} // namespace Hela
