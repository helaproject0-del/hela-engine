#include "PakArchive.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace Hela {

namespace {
constexpr char kPakMagic[4] = { 'H', 'P', 'A', 'K' };
constexpr uint32_t kPakVersion = 1u;

template <typename T>
void WriteVal(std::ofstream& out, const T& v) {
    out.write(reinterpret_cast<const char*>(&v), sizeof(T));
}

template <typename T>
bool ReadVal(std::ifstream& in, T& v) {
    return static_cast<bool>(in.read(reinterpret_cast<char*>(&v), sizeof(T)));
}
} // namespace

std::string PakArchive::NormalizeVirtualPath(const std::string& path) {
    std::string s = path;
    std::replace(s.begin(), s.end(), '\\', '/');
    while (s.rfind("./", 0) == 0 || s.rfind("../", 0) == 0) {
        if (s.rfind("./", 0) == 0) s.erase(0, 2);
        else s.erase(0, 3);
    }
    while (!s.empty() && s.front() == '/') s.erase(0, 1);
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

bool PakArchive::BuildFromDirectory(const std::string& sourceDir,
                                      const std::string& outPakPath,
                                      const std::string& mountPrefix,
                                      size_t* outFileCount) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::exists(sourceDir, ec)) return false;

    std::string prefix = mountPrefix;
    std::replace(prefix.begin(), prefix.end(), '\\', '/');
    if (!prefix.empty() && prefix.back() != '/') prefix.push_back('/');

    std::vector<std::pair<std::string, std::string>> files;
    for (const auto& entry : fs::recursive_directory_iterator(sourceDir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        fs::path rel = fs::relative(entry.path(), sourceDir, ec);
        if (ec) continue;
        files.emplace_back(prefix + rel.generic_string(), entry.path().string());
    }
    if (!BuildFromFiles(files, outPakPath)) return false;
    if (outFileCount) *outFileCount = files.size();
    return true;
}

bool PakArchive::BuildFromFiles(const std::vector<std::pair<std::string, std::string>>& entries,
                                  const std::string& outPakPath) {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path outP(outPakPath);
    if (outP.has_parent_path()) fs::create_directories(outP.parent_path(), ec);

    std::ofstream out(outPakPath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) return false;

    const uint32_t count = static_cast<uint32_t>(entries.size());
    out.write(kPakMagic, 4);
    WriteVal(out, kPakVersion);
    WriteVal(out, count);
    const uint64_t tocPosPlaceholder = 0;
    const std::streamoff tocOffsetFieldPos = out.tellp();
    WriteVal(out, tocPosPlaceholder);

    struct PendingToc {
        std::string NormPath;
        uint64_t Offset = 0;
        uint64_t Size = 0;
    };
    std::vector<PendingToc> toc;
    toc.reserve(entries.size());

    std::vector<char> copyBuf(65536);
    for (const auto& [virt, disk] : entries) {
        std::ifstream in(disk, std::ios::binary | std::ios::ate);
        if (!in.is_open()) continue;
        const std::streamsize fsize = in.tellg();
        in.seekg(0, std::ios::beg);
        if (fsize < 0) continue;

        PendingToc item;
        item.NormPath = NormalizeVirtualPath(virt);
        item.Offset = static_cast<uint64_t>(out.tellp());
        item.Size = static_cast<uint64_t>(fsize);

        uint64_t rem = item.Size;
        while (rem > 0) {
            const size_t chunk = static_cast<size_t>(std::min<uint64_t>(rem, copyBuf.size()));
            in.read(copyBuf.data(), static_cast<std::streamsize>(chunk));
            const std::streamsize got = in.gcount();
            if (got <= 0) break;
            out.write(copyBuf.data(), got);
            rem -= static_cast<uint64_t>(got);
        }
        toc.push_back(std::move(item));
    }

    const uint64_t tocOffset = static_cast<uint64_t>(out.tellp());
    for (const auto& t : toc) {
        const uint32_t plen = static_cast<uint32_t>(t.NormPath.size());
        WriteVal(out, plen);
        if (plen > 0) out.write(t.NormPath.data(), plen);
        WriteVal(out, t.Offset);
        WriteVal(out, t.Size);
    }

    const uint32_t writtenCount = static_cast<uint32_t>(toc.size());
    out.seekp(static_cast<std::streamoff>(8));
    WriteVal(out, writtenCount);
    out.seekp(tocOffsetFieldPos);
    WriteVal(out, tocOffset);
    return out.good();
}

bool PakArchive::Mount(const std::string& pakPath) {
    Unmount();
    std::ifstream in(pakPath, std::ios::binary);
    if (!in.is_open()) return false;

    char magic[4]{};
    in.read(magic, 4);
    uint32_t version = 0;
    uint32_t count = 0;
    uint64_t tocOffset = 0;
    if (!in.good() || std::memcmp(magic, kPakMagic, 4) != 0 ||
        !ReadVal(in, version) || version != kPakVersion ||
        !ReadVal(in, count) || !ReadVal(in, tocOffset)) {
        return false;
    }

    in.seekg(static_cast<std::streamoff>(tocOffset), std::ios::beg);
    if (!in.good()) return false;

    for (uint32_t i = 0; i < count; ++i) {
        uint32_t plen = 0;
        if (!ReadVal(in, plen) || plen > 4096u) {
            Unmount();
            return false;
        }
        std::string vpath(plen, '\0');
        if (plen > 0 && !in.read(vpath.data(), plen)) {
            Unmount();
            return false;
        }
        Entry e;
        e.Path = NormalizeVirtualPath(vpath);
        if (!ReadVal(in, e.Offset) || !ReadVal(in, e.Size)) {
            Unmount();
            return false;
        }
        m_Entries[e.Path] = std::move(e);
    }
    m_PakPath = pakPath;
    return true;
}

void PakArchive::Unmount() {
    m_PakPath.clear();
    m_Entries.clear();
}

bool PakArchive::Contains(const std::string& virtualPath) const {
    if (m_PakPath.empty()) return false;
    return m_Entries.find(NormalizeVirtualPath(virtualPath)) != m_Entries.end();
}

bool PakArchive::ReadFileBytes(const std::string& virtualPath, std::vector<uint8_t>& outBytes) const {
    outBytes.clear();
    if (m_PakPath.empty()) return false;
    auto it = m_Entries.find(NormalizeVirtualPath(virtualPath));
    if (it == m_Entries.end()) return false;

    std::ifstream in(m_PakPath, std::ios::binary);
    if (!in.is_open()) return false;
    in.seekg(static_cast<std::streamoff>(it->second.Offset), std::ios::beg);
    outBytes.resize(static_cast<size_t>(it->second.Size));
    if (it->second.Size > 0) {
        in.read(reinterpret_cast<char*>(outBytes.data()), static_cast<std::streamsize>(it->second.Size));
        if (!in.good()) {
            outBytes.clear();
            return false;
        }
    }
    return true;
}

bool PakArchive::ReadFileText(const std::string& virtualPath, std::string& outText) const {
    std::vector<uint8_t> bytes;
    if (!ReadFileBytes(virtualPath, bytes)) return false;
    outText.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    return true;
}

PakArchive& PakArchive::GetGlobal() {
    static PakArchive s_Instance;
    return s_Instance;
}

} // namespace Hela
