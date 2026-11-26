#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace Hela {

// Binary Cooked Asset Cache helpers (.hmesh & .hela_pak virtual archive)
class PakArchive {
public:
    struct Entry {
        std::string Path;
        uint64_t Offset = 0;
        uint64_t Size = 0;
    };

    PakArchive() = default;
    ~PakArchive() = default;

    // Pack all files under sourceDir into a standalone binary .hela_pak archive.
    static bool BuildFromDirectory(const std::string& sourceDir,
                                   const std::string& outPakPath,
                                   const std::string& mountPrefix = "assets/",
                                   size_t* outFileCount = nullptr);

    // Pack an explicit list of (virtualPath, diskPath) pairs into .hela_pak.
    static bool BuildFromFiles(const std::vector<std::pair<std::string, std::string>>& entries,
                               const std::string& outPakPath);

    bool Mount(const std::string& pakPath);
    void Unmount();

    [[nodiscard]] bool IsMounted() const noexcept { return !m_PakPath.empty() && !m_Entries.empty(); }
    [[nodiscard]] bool Contains(const std::string& virtualPath) const;
    [[nodiscard]] bool ReadFileBytes(const std::string& virtualPath, std::vector<uint8_t>& outBytes) const;
    [[nodiscard]] bool ReadFileText(const std::string& virtualPath, std::string& outText) const;
    [[nodiscard]] size_t GetEntryCount() const noexcept { return m_Entries.size(); }

    // Global runtime archive (auto-mounted at Engine startup if game.hela_pak exists)
    static PakArchive& GetGlobal();
    static std::string NormalizeVirtualPath(const std::string& path);

private:
    std::string m_PakPath;
    std::unordered_map<std::string, Entry> m_Entries;
};

} // namespace Hela
