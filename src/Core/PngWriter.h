#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Hela {

// Encodes an 8-bit RGBA image buffer into a valid PNG byte stream using
// stored DEFLATE blocks (zero external dependencies).
[[nodiscard]] std::vector<uint8_t> EncodeRGBA_PNG(const uint8_t* rgba, int width, int height, bool flipVertical = false);

// Encodes and writes an 8-bit RGBA buffer to a PNG file on disk.
[[nodiscard]] bool SaveRGBA_PNG(const std::string& path, const uint8_t* rgba, int width, int height, bool flipVertical = false);

} // namespace Hela
