#include "PngWriter.h"
#include <algorithm>
#include <filesystem>
#include <fstream>

namespace Hela {

namespace {

void WriteBE32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    out.push_back(static_cast<uint8_t>(v & 0xFF));
}

uint32_t UpdateCRC32(uint32_t crc, const uint8_t* data, size_t len) {
    static const auto table = [] {
        std::vector<uint32_t> t(256);
        for (uint32_t n = 0; n < 256; ++n) {
            uint32_t c = n;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            }
            t[n] = c;
        }
        return t;
    }();
    uint32_t c = crc;
    for (size_t i = 0; i < len; ++i) {
        c = table[(c ^ data[i]) & 0xFFu] ^ (c >> 8);
    }
    return c;
}

uint32_t ComputeCRC32(const uint8_t* data, size_t len) {
    return UpdateCRC32(0xFFFFFFFFu, data, len) ^ 0xFFFFFFFFu;
}

void AppendChunk(std::vector<uint8_t>& out, const char type[4], const uint8_t* payload, size_t len) {
    WriteBE32(out, static_cast<uint32_t>(len));
    const size_t typeStart = out.size();
    out.insert(out.end(), type, type + 4);
    if (len > 0 && payload) {
        out.insert(out.end(), payload, payload + len);
    }
    const uint32_t crc = ComputeCRC32(out.data() + typeStart, 4 + len);
    WriteBE32(out, crc);
}

uint32_t ComputeAdler32(const uint8_t* data, size_t len) {
    constexpr uint32_t kMod = 65521u;
    uint32_t a = 1u;
    uint32_t b = 0u;
    for (size_t i = 0; i < len; ++i) {
        a = (a + data[i]) % kMod;
        b = (b + a) % kMod;
    }
    return (b << 16) | a;
}

} // namespace

std::vector<uint8_t> EncodeRGBA_PNG(const uint8_t* rgba, int width, int height, bool flipVertical) {
    if (!rgba || width <= 0 || height <= 0) return {};

    const size_t rowBytes = static_cast<size_t>(width) * 4u;
    const size_t filteredSize = static_cast<size_t>(height) * (1u + rowBytes);
    std::vector<uint8_t> raw;
    raw.resize(filteredSize);

    for (int y = 0; y < height; ++y) {
        const int srcY = flipVertical ? (height - 1 - y) : y;
        const uint8_t* srcRow = rgba + static_cast<size_t>(srcY) * rowBytes;
        uint8_t* dstRow = raw.data() + static_cast<size_t>(y) * (1u + rowBytes);
        dstRow[0] = 0; // Filter type 0 (None)
        std::copy(srcRow, srcRow + rowBytes, dstRow + 1);
    }

    // Wrap raw filtered scanlines into a zlib stored-DEFLATE stream.
    std::vector<uint8_t> zlibStream;
    zlibStream.reserve(filteredSize + 64 + (filteredSize / 65535u) * 5u);
    zlibStream.push_back(0x78); // CMF: DEFLATE, 32K window
    zlibStream.push_back(0x01); // FLG: fastest, no dict, FCHECK valid (0x7801 % 31 == 0)

    size_t offset = 0;
    while (offset < raw.size()) {
        const size_t chunk = std::min<size_t>(65535u, raw.size() - offset);
        const bool isLast = (offset + chunk >= raw.size());
        const uint16_t len = static_cast<uint16_t>(chunk);
        const uint16_t nlen = static_cast<uint16_t>(~len);

        zlibStream.push_back(isLast ? 0x01 : 0x00);
        zlibStream.push_back(static_cast<uint8_t>(len & 0xFF));
        zlibStream.push_back(static_cast<uint8_t>((len >> 8) & 0xFF));
        zlibStream.push_back(static_cast<uint8_t>(nlen & 0xFF));
        zlibStream.push_back(static_cast<uint8_t>((nlen >> 8) & 0xFF));
        zlibStream.insert(zlibStream.end(), raw.data() + offset, raw.data() + offset + chunk);
        offset += chunk;
    }

    const uint32_t adler = ComputeAdler32(raw.data(), raw.size());
    WriteBE32(zlibStream, adler);

    std::vector<uint8_t> png;
    png.reserve(8 + 25 + zlibStream.size() + 24);
    static constexpr uint8_t kSig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    png.insert(png.end(), kSig, kSig + 8);

    std::vector<uint8_t> ihdr;
    ihdr.reserve(13);
    WriteBE32(ihdr, static_cast<uint32_t>(width));
    WriteBE32(ihdr, static_cast<uint32_t>(height));
    ihdr.push_back(8); // bit depth
    ihdr.push_back(6); // color type RGBA
    ihdr.push_back(0); // compression
    ihdr.push_back(0); // filter
    ihdr.push_back(0); // interlace
    AppendChunk(png, "IHDR", ihdr.data(), ihdr.size());
    AppendChunk(png, "IDAT", zlibStream.data(), zlibStream.size());
    AppendChunk(png, "IEND", nullptr, 0);
    return png;
}

bool SaveRGBA_PNG(const std::string& path, const uint8_t* rgba, int width, int height, bool flipVertical) {
    std::vector<uint8_t> png = EncodeRGBA_PNG(rgba, width, height, flipVertical);
    if (png.empty()) return false;
    std::error_code ec;
    const std::filesystem::path p(path);
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path(), ec);
    }
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) return false;
    out.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    return out.good();
}

} // namespace Hela
