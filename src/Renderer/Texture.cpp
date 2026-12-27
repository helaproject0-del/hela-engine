#include "Texture.h"
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include "../RHI/RHIManager.h"
#include "../Core/PakArchive.h"
#include <basisu_transcoder.h>
#include <vector>
#include <cmath>
#include <algorithm>
#include <unordered_map>
#include <iostream>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <cstring>
#include <cstdlib>
#include <atomic>
#include <limits>
#include <cctype>

#define STB_IMAGE_IMPLEMENTATION
#include "../Vendor/stb_image.h"

namespace Hela {

static std::unordered_map<std::string, std::shared_ptr<Texture2D>> s_TextureCache;
static std::shared_ptr<Texture2D> s_DefaultWhite;
static std::shared_ptr<Texture2D> s_DefaultFlatNormal;
static std::atomic<int> s_ConfiguredMaxGLTexDim{0};

namespace {

bool IsGLContextReadyFor2D() noexcept {
    return Hela::RHI::RHIManager::Get().GetActiveAPI() == Hela::RHI::GraphicsAPI::OpenGL &&
           glfwGetCurrentContext() != nullptr &&
           glGenTextures != nullptr &&
           glBindTexture != nullptr &&
           glTexImage2D != nullptr &&
           glTexParameteri != nullptr;
}

void DeleteOwnedGLTexture(unsigned int& rendererID, bool& ownsGL) noexcept {
    if (ownsGL && rendererID != 0 && glDeleteTextures != nullptr && glfwGetCurrentContext() != nullptr) {
        glDeleteTextures(1, &rendererID);
    }
    rendererID = 0;
    ownsGL = false;
}

std::string ToLowerExt(const std::string& filepath) {
    std::string ext = std::filesystem::path(filepath).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return ext;
}

std::vector<uint8_t> ToneMapHDRToRGBA8(int width, int height, int channels, const std::vector<float>& hdrData) {
    const size_t pxCount = static_cast<size_t>(width) * static_cast<size_t>(height);
    std::vector<uint8_t> out(pxCount * 4u, 255u);
    if (channels < 3 || hdrData.size() < pxCount * static_cast<size_t>(channels)) {
        return out;
    }
    constexpr float kInvGamma = 1.0f / 2.2f;
    for (size_t i = 0; i < pxCount; ++i) {
        const size_t src = i * static_cast<size_t>(channels);
        for (int c = 0; c < 3; ++c) {
            const float v = std::max(0.0f, hdrData[src + c]);
            const float mapped = v / (1.0f + v);
            const float srgb = std::pow(mapped, kInvGamma);
            out[i * 4u + c] = static_cast<uint8_t>(std::clamp(srgb * 255.0f, 0.0f, 255.0f));
        }
        out[i * 4u + 3] = 255u;
    }
    return out;
}

// Packs a companion displacement/height map (*_disp, *_height, *_bump) into a normal map's
// unused alpha channel remapped to [2..250] (0.008..0.980). Shaders treat a < 0.99 as a real
// displacement map for Parallax Occlusion Mapping (POM), and a >= 0.99 as no companion heightmap.
bool TryPackCompanionDisplacementAlpha(const std::string& filepath, unsigned char* rgbaData, int w, int h) {
    if (!rgbaData || w <= 0 || h <= 0 || filepath.empty()) return false;
    std::string lowerPath = filepath;
    std::transform(lowerPath.begin(), lowerPath.end(), lowerPath.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    size_t tagPos = lowerPath.rfind("_nor_gl");
    size_t tagLen = 7;
    if (tagPos == std::string::npos) { tagPos = lowerPath.rfind("_nor_dx"); tagLen = 7; }
    if (tagPos == std::string::npos) { tagPos = lowerPath.rfind("_normal"); tagLen = 7; }
    if (tagPos == std::string::npos) { tagPos = lowerPath.rfind("_nrm");    tagLen = 4; }
    if (tagPos == std::string::npos) { tagPos = lowerPath.rfind("_nor");    tagLen = 4; }
    if (tagPos == std::string::npos) return false;

    const std::string prefix = filepath.substr(0, tagPos);
    const std::string suffix = filepath.substr(tagPos + tagLen);
    const std::filesystem::path dir = std::filesystem::path(filepath).parent_path();
    const std::string stem = std::filesystem::path(filepath).stem().string();
    std::string lowerStem = stem;
    std::transform(lowerStem.begin(), lowerStem.end(), lowerStem.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    size_t stemTagPos = lowerStem.rfind("_nor_gl");
    size_t stemTagLen = 7;
    if (stemTagPos == std::string::npos) { stemTagPos = lowerStem.rfind("_nor_dx"); stemTagLen = 7; }
    if (stemTagPos == std::string::npos) { stemTagPos = lowerStem.rfind("_normal"); stemTagLen = 7; }
    if (stemTagPos == std::string::npos) { stemTagPos = lowerStem.rfind("_nrm");    stemTagLen = 4; }
    if (stemTagPos == std::string::npos) { stemTagPos = lowerStem.rfind("_nor");    stemTagLen = 4; }

    std::vector<std::string> candidates = {
        prefix + "_disp" + suffix,
        prefix + "_height" + suffix,
        prefix + "_bump" + suffix
    };
    if (stemTagPos != std::string::npos) {
        const std::string sp = stem.substr(0, stemTagPos);
        const std::string ss = stem.substr(stemTagPos + stemTagLen);
        for (const char* kind : {"_disp", "_height", "_bump"}) {
            candidates.push_back((dir / (sp + kind + ss + ".jpg")).string());
            candidates.push_back((dir / (sp + kind + ss + ".png")).string());
            candidates.push_back((dir / (sp + kind + ".jpg")).string());
            candidates.push_back((dir / (sp + kind + ".png")).string());
            candidates.push_back((dir / (sp + kind + "_1k.jpg")).string());
            candidates.push_back((dir / (sp + kind + "_1k.png")).string());
        }
    }

    std::string dispPath;
    std::error_code ec;
    for (const auto& cand : candidates) {
        if (std::filesystem::exists(cand, ec) && std::filesystem::file_size(cand, ec) > 256) {
            dispPath = cand;
            break;
        }
    }
    if (dispPath.empty()) return false;

    int dw = 0, dh = 0, dch = 0;
    unsigned char* dispData = stbi_load(dispPath.c_str(), &dw, &dh, &dch, 1);
    if (!dispData || dw <= 0 || dh <= 0) {
        if (dispData) stbi_image_free(dispData);
        return false;
    }

    for (int y = 0; y < h; ++y) {
        const size_t dy = static_cast<size_t>(std::clamp((static_cast<int64_t>(y) * dh) / h, int64_t(0), static_cast<int64_t>(dh - 1)));
        for (int x = 0; x < w; ++x) {
            const size_t dx = static_cast<size_t>(std::clamp((static_cast<int64_t>(x) * dw) / w, int64_t(0), static_cast<int64_t>(dw - 1)));
            const uint8_t hVal = dispData[dy * static_cast<size_t>(dw) + dx];
            const uint8_t packed = static_cast<uint8_t>(2 + (static_cast<int>(hVal) * 248) / 255);
            rgbaData[(static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4u + 3u] = packed;
        }
    }
    stbi_image_free(dispData);
    return true;
}

} // namespace

static uintptr_t CreateImGuiTexture(int width, int height, const uint8_t* rgbaPixels, bool sRGB) {
    auto api = Hela::RHI::RHIManager::Get().GetActiveAPI();
    if (api == Hela::RHI::GraphicsAPI::DirectX12 || api == Hela::RHI::GraphicsAPI::Vulkan) {
        return Hela::RHI::RHIManager::Get().CreateUITexture(width, height, rgbaPixels, sRGB);
    }
    return 0;
}

uintptr_t Texture2D::GetImGuiTextureHandle() const noexcept {
    auto api = Hela::RHI::RHIManager::Get().GetActiveAPI();
    if (api == Hela::RHI::GraphicsAPI::DirectX12) {
        const uint32_t epoch = Hela::RHI::RHIManager::Get().GetDX12SessionEpoch();
        if (m_ImGuiTextureHandle != 0 && m_ImGuiTextureEpoch == epoch) {
            return m_ImGuiTextureHandle;
        }
        return 0;
    }
    if (api == Hela::RHI::GraphicsAPI::Vulkan) {
        if (m_ImGuiTextureHandle != 0 && m_ImGuiTextureEpoch == 0x564B) {
            return m_ImGuiTextureHandle;
        }
        return 0;
    }
    return static_cast<uintptr_t>(m_RendererID);
}

uintptr_t Texture2D::GetOrCreateImGuiTextureHandle() {
    auto api = Hela::RHI::RHIManager::Get().GetActiveAPI();
    if (api == Hela::RHI::GraphicsAPI::DirectX12) {
        return GetOrCreateDX12Handle();
    }
    if (api == Hela::RHI::GraphicsAPI::Vulkan) {
        return GetOrCreateVulkanHandle();
    }
    return static_cast<uintptr_t>(m_RendererID);
}

bool Texture2D::LoadFromFile(const std::string& filepath, bool sRGB) {
    m_FilePath = filepath;
    m_LastSRGB = sRGB;

    // Fast path for .ktx2 and float .hdr (route .hdr BEFORE companion .ktx2 check so HDR radiance is never downgraded)
    {
        const std::string lowerExt = ToLowerExt(filepath);
        std::vector<uint8_t> ktxBytes;
        if (lowerExt == ".ktx2") {
            std::ifstream kf(filepath, std::ios::binary | std::ios::ate);
            if (kf.is_open()) {
                const auto sz = kf.tellg();
                if (sz > 12) {
                    ktxBytes.resize(static_cast<size_t>(sz));
                    kf.seekg(0);
                    kf.read(reinterpret_cast<char*>(ktxBytes.data()), sz);
                }
            }
            if (ktxBytes.empty()) {
                (void)PakArchive::GetGlobal().ReadFileBytes(filepath, ktxBytes);
            }
            if (!ktxBytes.empty() && IsKTX2Memory(ktxBytes.data(), ktxBytes.size())) {
                return LoadFromKTX2Memory(ktxBytes.data(), ktxBytes.size(), sRGB);
            }
            return false;
        }
        if (lowerExt == ".hdr" || stbi_is_hdr(filepath.c_str()) != 0) {
            return LoadFromHDRFile(filepath, false);
        }
        // Check if companion .ktx2 exists alongside raw PNG/JPG or header matches KTX2
        std::error_code ec;
        std::string ktxCompanion = std::filesystem::path(filepath).replace_extension(".ktx2").string();
        if (std::filesystem::exists(ktxCompanion, ec)) {
            std::ifstream kf(ktxCompanion, std::ios::binary | std::ios::ate);
            if (kf.is_open()) {
                const auto sz = kf.tellg();
                if (sz > 12) {
                    ktxBytes.resize(static_cast<size_t>(sz));
                    kf.seekg(0);
                    kf.read(reinterpret_cast<char*>(ktxBytes.data()), sz);
                }
            }
            if (!ktxBytes.empty() && IsKTX2Memory(ktxBytes.data(), ktxBytes.size())) {
                return LoadFromKTX2Memory(ktxBytes.data(), ktxBytes.size(), sRGB);
            }
        } else if (PakArchive::GetGlobal().ReadFileBytes(ktxCompanion, ktxBytes) &&
                   IsKTX2Memory(ktxBytes.data(), ktxBytes.size())) {
            return LoadFromKTX2Memory(ktxBytes.data(), ktxBytes.size(), sRGB);
        }
    }

    int w = 0, h = 0, channels = 0;
    stbi_set_flip_vertically_on_load(0);
    unsigned char* data = stbi_load(filepath.c_str(), &w, &h, &channels, 4);
    if (!data) {
        std::vector<uint8_t> pakBytes;
        if (PakArchive::GetGlobal().ReadFileBytes(filepath, pakBytes) && !pakBytes.empty()) {
            data = stbi_load_from_memory(pakBytes.data(), static_cast<int>(pakBytes.size()), &w, &h, &channels, 4);
        }
    }
    if (!data) {
        return false;
    }

    // Check for Poly Haven / glTF companion separate alpha or opacity mask (_alpha / _opacity)
    // when the base diffuse image was saved as a 3-channel RGB JPEG or lacks embedded alpha.
    if (w > 0 && h > 0) {
        std::string lowerPath = filepath;
        std::transform(lowerPath.begin(), lowerPath.end(), lowerPath.begin(), ::tolower);

        std::string companionAlphaPath;
        const size_t diffPos = lowerPath.rfind("_diff");
        if (diffPos != std::string::npos) {
            const std::string prefix = filepath.substr(0, diffPos);
            const std::string suffix = filepath.substr(diffPos + 5); // e.g. "_1k.jpg"
            std::filesystem::path dir = std::filesystem::path(filepath).parent_path();
            std::string stem = std::filesystem::path(filepath).stem().string();
            std::string lowerStem = stem;
            std::transform(lowerStem.begin(), lowerStem.end(), lowerStem.begin(), ::tolower);
            const size_t stemDiffPos = lowerStem.rfind("_diff");

            std::vector<std::string> candidates = {
                prefix + "_alpha" + suffix,
                prefix + "_opacity" + suffix
            };
            if (stemDiffPos != std::string::npos) {
                std::string stemPrefix = stem.substr(0, stemDiffPos);
                std::string stemSuffix = stem.substr(stemDiffPos + 5);
                candidates.push_back((dir / (stemPrefix + "_alpha" + stemSuffix + ".jpg")).string());
                candidates.push_back((dir / (stemPrefix + "_alpha" + stemSuffix + ".png")).string());
                candidates.push_back((dir / (stemPrefix + "_opacity" + stemSuffix + ".jpg")).string());
                candidates.push_back((dir / (stemPrefix + "_opacity" + stemSuffix + ".png")).string());
                candidates.push_back((dir / (stemPrefix + "_alpha_1k.jpg")).string());
                candidates.push_back((dir / (stemPrefix + "_opacity_1k.jpg")).string());
            }
            // Also check asset root alpha (e.g. wild_rooibos_bush_alpha_1k.jpg for wild_rooibos_bush_leaves_diff_1k.jpg)
            std::string folderName = dir.filename().string();
            if (folderName == "textures" || folderName == "Textures") {
                folderName = dir.parent_path().filename().string();
            }
            if (!folderName.empty()) {
                candidates.push_back((dir / (folderName + "_alpha_1k.jpg")).string());
                candidates.push_back((dir / (folderName + "_opacity_1k.jpg")).string());
                candidates.push_back((dir / (folderName + "_leaves_alpha_1k.jpg")).string());
                candidates.push_back((dir / (folderName + "_twig_alpha_1k.jpg")).string());
                candidates.push_back((dir / (folderName + "_twigs_alpha_1k.jpg")).string());
            }

            std::error_code ec;
            for (const auto& cand : candidates) {
                if (std::filesystem::exists(cand, ec) && std::filesystem::file_size(cand, ec) > 256) {
                    companionAlphaPath = cand;
                    break;
                }
            }
        }

        if (!companionAlphaPath.empty()) {
            int aw = 0, ah = 0, ach = 0;
            unsigned char* alphaData = stbi_load(companionAlphaPath.c_str(), &aw, &ah, &ach, 1);
            if (alphaData && aw > 0 && ah > 0) {
                for (int y = 0; y < h; ++y) {
                    const int ay = std::clamp((y * ah) / h, 0, ah - 1);
                    for (int x = 0; x < w; ++x) {
                        const int ax = std::clamp((x * aw) / w, 0, aw - 1);
                        data[(static_cast<size_t>(y) * w + x) * 4 + 3] = alphaData[static_cast<size_t>(ay) * aw + ax];
                    }
                }
                stbi_image_free(alphaData);
            }
        } else if (channels == 3 &&
                   (lowerPath.find("leaves") != std::string::npos || lowerPath.find("leaf") != std::string::npos ||
                    lowerPath.find("twig") != std::string::npos || lowerPath.find("foliage") != std::string::npos ||
                    lowerPath.find("fern") != std::string::npos || lowerPath.find("shrub") != std::string::npos)) {
            // Fallback for 3-channel RGB leaf cards with pure black background
            const auto isCornerBlack = [&](int cx, int cy) {
                const size_t idx = (static_cast<size_t>(cy) * w + cx) * 4;
                return data[idx + 0] < 10 && data[idx + 1] < 10 && data[idx + 2] < 10;
            };
            if (isCornerBlack(0, 0) && isCornerBlack(w - 1, 0) && isCornerBlack(0, h - 1)) {
                const size_t totalPx = static_cast<size_t>(w) * h;
                for (size_t i = 0; i < totalPx; ++i) {
                    const uint8_t maxC = std::max({data[i * 4 + 0], data[i * 4 + 1], data[i * 4 + 2]});
                    if (maxC <= 8) {
                        data[i * 4 + 3] = 0;
                    } else if (maxC < 28) {
                        data[i * 4 + 3] = static_cast<uint8_t>(((maxC - 8) * 255) / 20);
                    } else {
                        data[i * 4 + 3] = 255;
                    }
                }
            }
        }
    }

    // Pack companion displacement/height map into normal map alpha channel for Parallax Occlusion Mapping
    bool packedDisp = false;
    if (!sRGB && w > 0 && h > 0) {
        packedDisp = TryPackCompanionDisplacementAlpha(filepath, data, w, h);
    }

    bool success = LoadFromMemory(w, h, data, sRGB);
    if (success) {
        m_HasCompanionDisplacement = packedDisp;
    }
    stbi_image_free(data);
    return success;
}

uintptr_t Texture2D::GetOrCreateDX12Handle() {
    auto& rhi = Hela::RHI::RHIManager::Get();
    if (rhi.GetActiveAPI() != Hela::RHI::GraphicsAPI::DirectX12) {
        return 0;
    }
    const uint32_t epoch = rhi.GetDX12SessionEpoch();
    if (m_ImGuiTextureHandle != 0 && m_ImGuiTextureEpoch == epoch) {
        return m_ImGuiTextureHandle;
    }
    m_ImGuiTextureHandle = 0;

    if (!m_DeferredRGBA.empty() && m_Width > 0 && m_Height > 0) {
        m_ImGuiTextureHandle = CreateImGuiTexture(m_Width, m_Height, m_DeferredRGBA.data(), m_LastSRGB);
        if (m_ImGuiTextureHandle != 0) {
            m_ImGuiTextureEpoch = epoch;
            m_DeferredRGBA.clear();
            m_DeferredRGBA.shrink_to_fit();
        }
        return m_ImGuiTextureHandle;
    }

    if (m_IsHDR && !m_HDRData.empty() && m_Width > 0 && m_Height > 0) {
        std::vector<uint8_t> toneMapped = ToneMapHDRToRGBA8(m_Width, m_Height, m_Channels, m_HDRData);
        m_ImGuiTextureHandle = CreateImGuiTexture(m_Width, m_Height, toneMapped.data(), true);
        if (m_ImGuiTextureHandle != 0) m_ImGuiTextureEpoch = epoch;
        return m_ImGuiTextureHandle;
    }

    if (!m_FilePath.empty()) {
        int w = 0, h = 0, channels = 0;
        stbi_set_flip_vertically_on_load(0);
        unsigned char* data = stbi_load(m_FilePath.c_str(), &w, &h, &channels, 4);
        if (data) {
            if (!m_LastSRGB && TryPackCompanionDisplacementAlpha(m_FilePath, data, w, h)) {
                m_HasCompanionDisplacement = true;
            }
            m_ImGuiTextureHandle = CreateImGuiTexture(w, h, data, m_LastSRGB);
            if (m_ImGuiTextureHandle != 0) m_ImGuiTextureEpoch = epoch;
            stbi_image_free(data);
        }
    } else if (m_OwnsGLTexture && m_RendererID != 0 && m_Width > 0 && m_Height > 0 &&
               glBindTexture != nullptr && glGetTexImage != nullptr && glfwGetCurrentContext() != nullptr) {
        std::vector<uint8_t> pixels(static_cast<size_t>(m_Width) * m_Height * 4);
        glBindTexture(GL_TEXTURE_2D, m_RendererID);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        glBindTexture(GL_TEXTURE_2D, 0);
        m_ImGuiTextureHandle = CreateImGuiTexture(m_Width, m_Height, pixels.data(), m_LastSRGB);
        if (m_ImGuiTextureHandle != 0) m_ImGuiTextureEpoch = epoch;
    }
    return m_ImGuiTextureHandle;
}

uintptr_t Texture2D::GetOrCreateVulkanHandle() {
    auto& rhi = Hela::RHI::RHIManager::Get();
    if (rhi.GetActiveAPI() != Hela::RHI::GraphicsAPI::Vulkan) {
        return 0;
    }
    if (m_ImGuiTextureEpoch != 0x564B) {
        m_ImGuiTextureHandle = 0;
        m_ImGuiTextureEpoch = 0x564B;
    }
    if (m_ImGuiTextureHandle != 0) {
        return m_ImGuiTextureHandle;
    }

    if (IsCompressed()) {
        std::vector<Hela::RHI::RHICompressedMip> viewMips;
        viewMips.reserve(m_CompressedMips.size());
        for (const auto& mip : m_CompressedMips) {
            if (!mip.Data.empty()) {
                viewMips.push_back({ mip.Width, mip.Height, mip.Data.data(), mip.Data.size() });
            }
        }
        if (!viewMips.empty()) {
            m_ImGuiTextureHandle = Hela::RHI::RHIManager::Get().CreateCompressedTexture(
                m_CompressedFormat, viewMips.data(), static_cast<uint32_t>(viewMips.size()));
            if (m_ImGuiTextureHandle != 0) {
                m_ImGuiTextureEpoch = 0x564Bu;
                return m_ImGuiTextureHandle;
            }
        }
    }

    if (!m_DeferredRGBA.empty() && m_Width > 0 && m_Height > 0) {
        m_ImGuiTextureHandle = CreateImGuiTexture(m_Width, m_Height, m_DeferredRGBA.data(), m_LastSRGB);
        if (m_ImGuiTextureHandle != 0) {
            m_ImGuiTextureEpoch = 0x564B;
            m_DeferredRGBA.clear();
            m_DeferredRGBA.shrink_to_fit();
        }
        return m_ImGuiTextureHandle;
    }

    if (m_IsHDR && !m_HDRData.empty() && m_Width > 0 && m_Height > 0) {
        std::vector<uint8_t> toneMapped = ToneMapHDRToRGBA8(m_Width, m_Height, m_Channels, m_HDRData);
        m_ImGuiTextureHandle = CreateImGuiTexture(m_Width, m_Height, toneMapped.data(), true);
        if (m_ImGuiTextureHandle != 0) m_ImGuiTextureEpoch = 0x564B;
        return m_ImGuiTextureHandle;
    }

    if (!m_FilePath.empty()) {
        int w = 0, h = 0, channels = 0;
        stbi_set_flip_vertically_on_load(0);
        unsigned char* data = stbi_load(m_FilePath.c_str(), &w, &h, &channels, 4);
        if (data) {
            if (!m_LastSRGB && TryPackCompanionDisplacementAlpha(m_FilePath, data, w, h)) {
                m_HasCompanionDisplacement = true;
            }
            m_ImGuiTextureHandle = CreateImGuiTexture(w, h, data, m_LastSRGB);
            if (m_ImGuiTextureHandle != 0) m_ImGuiTextureEpoch = 0x564B;
            stbi_image_free(data);
        }
    } else if (m_OwnsGLTexture && m_RendererID != 0 && m_Width > 0 && m_Height > 0 &&
               glBindTexture != nullptr && glGetTexImage != nullptr && glfwGetCurrentContext() != nullptr) {
        std::vector<uint8_t> pixels(static_cast<size_t>(m_Width) * m_Height * 4);
        glBindTexture(GL_TEXTURE_2D, m_RendererID);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        glBindTexture(GL_TEXTURE_2D, 0);
        m_ImGuiTextureHandle = CreateImGuiTexture(m_Width, m_Height, pixels.data(), m_LastSRGB);
        if (m_ImGuiTextureHandle != 0) m_ImGuiTextureEpoch = 0x564B;
    }
    return m_ImGuiTextureHandle;
}

bool Texture2D::IsKTX2Memory(const uint8_t* data, size_t length) noexcept {
    static constexpr uint8_t kKtx2Magic[12] = {
        0xAB, 0x4B, 0x54, 0x58, 0x20, 0x32, 0x30, 0xBB, 0x0D, 0x0A, 0x1A, 0x0A
    };
    return data != nullptr && length >= sizeof(kKtx2Magic) &&
           std::memcmp(data, kKtx2Magic, sizeof(kKtx2Magic)) == 0;
}

bool Texture2D::LoadFromKTX2Memory(const uint8_t* ktx2Data, size_t length, bool sRGB) {
    if (!IsKTX2Memory(ktx2Data, length) || length > 0x7FFFFFFFu) return false;

    static std::once_flag s_BasisInitOnce;
    std::call_once(s_BasisInitOnce, [] { basist::basisu_transcoder_init(); });

    basist::ktx2_transcoder transcoder;
    if (!transcoder.init(ktx2Data, static_cast<uint32_t>(length))) return false;
    if (!transcoder.start_transcoding()) return false;

    const uint32_t baseW = transcoder.get_width();
    const uint32_t baseH = transcoder.get_height();
    const uint32_t levels = std::max<uint32_t>(1u, transcoder.get_levels());
    if (baseW == 0 || baseH == 0) return false;

    // Single-level KTX2 textures (levels == 1, no prebaked mipmaps) suffer severe subpixel aliasing /
    // shimmering noise if uploaded directly as 1-mip BC7, and also require automatic channel fixups for
    // 2-channel RG/BC5 normal maps (B == 0 -> reconstruct unit +Z) and zero-AO packed specular/MR maps
    // (R == 0 -> fill full AO = 255). Transcode mip 0 to RGBA32, apply channel fixups, cap huge 2K/4K
    // maps cleanly to 1024px max via 2x2 box filter, and route through LoadFromMemory so Vulkan/GL
    // generates a full trilinear + 16x anisotropic mipmap chain on GPU!
    if (levels <= 1u && (std::max(baseW, baseH) > 64u || !sRGB)) {
        std::vector<uint8_t> rgba(static_cast<size_t>(baseW) * static_cast<size_t>(baseH) * 4u);
        if (transcoder.transcode_image_level(0, 0, 0, rgba.data(), baseW * baseH,
                                             basist::transcoder_texture_format::cTFRGBA32)) {
            bool isReconstructedNormal = false;
            if (!sRGB) {
                uint8_t maxR = 0, maxG = 0, maxB = 0;
                const size_t totalPx = static_cast<size_t>(baseW) * static_cast<size_t>(baseH);
                const size_t sampleStep = std::max<size_t>(1u, totalPx / 4096u);
                for (size_t i = 0; i < totalPx; i += sampleStep) {
                    maxR = std::max(maxR, rgba[i * 4u + 0u]);
                    maxG = std::max(maxG, rgba[i * 4u + 1u]);
                    maxB = std::max(maxB, rgba[i * 4u + 2u]);
                }
                std::string pathLower = m_FilePath;
                std::transform(pathLower.begin(), pathLower.end(), pathLower.begin(), [](unsigned char c) {
                    return static_cast<char>(std::tolower(c));
                });
                const bool looksNormalName = (pathLower.find("normal") != std::string::npos ||
                                              pathLower.find("_nor") != std::string::npos ||
                                              pathLower.find("_nrm") != std::string::npos);
                const bool looksOrmName = (pathLower.find("specular") != std::string::npos ||
                                           pathLower.find("rough") != std::string::npos ||
                                           pathLower.find("metal") != std::string::npos ||
                                           pathLower.find("_orm") != std::string::npos ||
                                           pathLower.find("_arm") != std::string::npos);
                if (maxB <= 6u && maxR > 16u && maxG > 16u && !looksOrmName) {
                    // 2-channel RG/BC5 normal map (e.g. NVIDIA ORCA / Lumberyard Bistro): reconstruct tangent-space +Z!
                    isReconstructedNormal = true;
                    for (size_t i = 0; i < totalPx; ++i) {
                        const float nx = (static_cast<float>(rgba[i * 4u + 0u]) / 255.0f) * 2.0f - 1.0f;
                        const float ny = (static_cast<float>(rgba[i * 4u + 1u]) / 255.0f) * 2.0f - 1.0f;
                        const float nz = std::sqrt(std::max(0.0f, 1.0f - nx * nx - ny * ny));
                        rgba[i * 4u + 2u] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround((nz * 0.5f + 0.5f) * 255.0f)), 128, 255));
                    }
                } else if (maxR <= 6u && (looksOrmName || !looksNormalName)) {
                    // Packed MR/Specular map with unused R=0 channel: fill R=255 (full AO = 1.0) so ao *= arm.r never crushes lighting!
                    for (size_t i = 0; i < totalPx; ++i) {
                        rgba[i * 4u + 0u] = 255u;
                    }
                }
            }

            uint32_t curW = baseW;
            uint32_t curH = baseH;
            constexpr uint32_t kMaxSingleMipDim = 1024u;
            while (std::max(curW, curH) > kMaxSingleMipDim && curW >= 2u && curH >= 2u) {
                const uint32_t nextW = std::max(1u, curW >> 1u);
                const uint32_t nextH = std::max(1u, curH >> 1u);
                std::vector<uint8_t> nextRgba(static_cast<size_t>(nextW) * static_cast<size_t>(nextH) * 4u);
                for (uint32_t y = 0; y < nextH; ++y) {
                    const uint32_t sy0 = y * 2u;
                    const uint32_t sy1 = std::min(sy0 + 1u, curH - 1u);
                    for (uint32_t x = 0; x < nextW; ++x) {
                        const uint32_t sx0 = x * 2u;
                        const uint32_t sx1 = std::min(sx0 + 1u, curW - 1u);
                        const size_t i00 = (static_cast<size_t>(sy0) * curW + sx0) * 4u;
                        const size_t i10 = (static_cast<size_t>(sy0) * curW + sx1) * 4u;
                        const size_t i01 = (static_cast<size_t>(sy1) * curW + sx0) * 4u;
                        const size_t i11 = (static_cast<size_t>(sy1) * curW + sx1) * 4u;
                        const size_t dst = (static_cast<size_t>(y) * nextW + x) * 4u;
                        for (size_t c = 0; c < 4u; ++c) {
                            const uint32_t sum = uint32_t(rgba[i00 + c]) + uint32_t(rgba[i10 + c]) +
                                                 uint32_t(rgba[i01 + c]) + uint32_t(rgba[i11 + c]) + 2u;
                            nextRgba[dst + c] = static_cast<uint8_t>(sum >> 2u);
                        }
                        if (isReconstructedNormal) {
                            const float nx = (static_cast<float>(nextRgba[dst + 0u]) / 255.0f) * 2.0f - 1.0f;
                            const float ny = (static_cast<float>(nextRgba[dst + 1u]) / 255.0f) * 2.0f - 1.0f;
                            const float nz = (static_cast<float>(nextRgba[dst + 2u]) / 255.0f) * 2.0f - 1.0f;
                            const float len = std::sqrt(nx * nx + ny * ny + nz * nz);
                            if (len > 1e-4f) {
                                nextRgba[dst + 0u] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(((nx / len) * 0.5f + 0.5f) * 255.0f)), 0, 255));
                                nextRgba[dst + 1u] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(((ny / len) * 0.5f + 0.5f) * 255.0f)), 0, 255));
                                nextRgba[dst + 2u] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(((nz / len) * 0.5f + 0.5f) * 255.0f)), 128, 255));
                            }
                        }
                    }
                }
                rgba.swap(nextRgba);
                curW = nextW;
                curH = nextH;
            }
            bool hasRealAlphaCutout = false;
            const size_t pxCount = static_cast<size_t>(curW) * static_cast<size_t>(curH);
            const size_t step = std::max<size_t>(1u, pxCount / 4096u);
            for (size_t i = 0; i < pxCount; i += step) {
                if (rgba[i * 4u + 3u] < 245u) {
                    hasRealAlphaCutout = true;
                    break;
                }
            }
            const bool ok = LoadFromMemory(static_cast<int>(curW), static_cast<int>(curH), rgba.data(), sRGB);
            if (ok) {
                m_HasAlphaCutout = hasRealAlphaCutout;
            }
            return ok;
        }
    }

    std::vector<CompressedMipStorage> bc7Mips;
    bc7Mips.reserve(levels);
    for (uint32_t lvl = 0; lvl < levels; ++lvl) {
        basist::ktx2_image_level_info info{};
        if (!transcoder.get_image_level_info(info, lvl, 0, 0)) {
            if (lvl == 0) return false;
            break;
        }
        const uint32_t blocks = std::max<uint32_t>(1u, info.m_total_blocks);
        CompressedMipStorage mip;
        mip.Width = std::max<uint32_t>(1u, info.m_orig_width);
        mip.Height = std::max<uint32_t>(1u, info.m_orig_height);
        mip.Data.resize(static_cast<size_t>(blocks) * 16u); // BC7: 16 bytes per 4x4 block
        if (!transcoder.transcode_image_level(
                lvl, 0, 0, mip.Data.data(), blocks,
                basist::transcoder_texture_format::cTFBC7_RGBA)) {
            if (lvl == 0) return false;
            break;
        }
        bc7Mips.push_back(std::move(mip));
    }
    if (bc7Mips.empty()) return false;

    m_ImGuiTextureHandle = 0;
    m_ImGuiTextureEpoch = 0;
    DeleteOwnedGLTexture(m_RendererID, m_OwnsGLTexture);

    m_IsHDR = false;
    m_Channels = 4;
    m_HDRData.clear();
    m_HDRData.shrink_to_fit();

    m_Width = static_cast<int>(baseW);
    m_Height = static_cast<int>(baseH);
    m_LastSRGB = sRGB;
    m_HasAlphaCutout = (transcoder.get_has_alpha() != 0);
    m_HasCompanionDisplacement = false;
    m_DeferredRGBA.clear();
    m_CompressedFormat = m_LastSRGB ? Hela::RHI::RHICompressedFormat::BC7_SRGB : Hela::RHI::RHICompressedFormat::BC7_UNORM;
    m_CompressedMips = std::move(bc7Mips);

    if (Hela::RHI::RHIManager::Get().GetActiveAPI() == Hela::RHI::GraphicsAPI::Vulkan) {
        std::vector<Hela::RHI::RHICompressedMip> views;
        views.reserve(m_CompressedMips.size());
        for (const auto& mip : m_CompressedMips) {
            views.push_back({ mip.Width, mip.Height, mip.Data.data(), mip.Data.size() });
        }
        m_ImGuiTextureHandle = Hela::RHI::RHIManager::Get().CreateCompressedTexture(
            m_CompressedFormat, views.data(), static_cast<uint32_t>(views.size()));
        if (m_ImGuiTextureHandle != 0) {
            m_ImGuiTextureEpoch = 0x564Bu;
        }
    }

    // OpenGL fallback (transcode mip0 RGBA for non-Vulkan paths only when OpenGL is active)
    if (IsGLContextReadyFor2D()) {
        std::vector<uint8_t> rgba(static_cast<size_t>(baseW) * baseH * 4u);
        if (transcoder.transcode_image_level(0, 0, 0, rgba.data(), baseW * baseH, basist::transcoder_texture_format::cTFRGBA32)) {
            glGenTextures(1, &m_RendererID);
            m_OwnsGLTexture = (m_RendererID != 0);
            glBindTexture(GL_TEXTURE_2D, m_RendererID);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, (glGenerateMipmap != nullptr) ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexImage2D(GL_TEXTURE_2D, 0, m_LastSRGB ? GL_SRGB8_ALPHA8 : GL_RGBA8, m_Width, m_Height, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
            if (glGenerateMipmap != nullptr) glGenerateMipmap(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, 0);
        }
    } else {
        m_RendererID = 1;
        m_OwnsGLTexture = false;
    }

    return true;
}

bool Texture2D::LoadFromMemoryEncoded(const uint8_t* encodedData, size_t length, bool flipVertically, bool sRGB) {
    if (!encodedData || length == 0) return false;
    if (IsKTX2Memory(encodedData, length)) {
        return LoadFromKTX2Memory(encodedData, length, sRGB);
    }
    if (length <= static_cast<size_t>(std::numeric_limits<int>::max()) &&
        stbi_is_hdr_from_memory(encodedData, static_cast<int>(length)) != 0) {
        int w = 0, h = 0, channels = 0;
        stbi_set_flip_vertically_on_load(flipVertically ? 1 : 0);
        float* fdata = stbi_loadf_from_memory(encodedData, static_cast<int>(length), &w, &h, &channels, 4);
        if (!fdata) return false;
        bool success = LoadFromHDRMemory(w, h, fdata, 4, true);
        stbi_image_free(fdata);
        return success;
    }
    int w = 0, h = 0, channels = 0;
    stbi_set_flip_vertically_on_load(flipVertically ? 1 : 0);
    unsigned char* data = stbi_load_from_memory(encodedData, static_cast<int>(length), &w, &h, &channels, 4);
    if (!data) return false;

    bool success = LoadFromMemory(w, h, data, sRGB);
    stbi_image_free(data);
    return success;
}

bool Texture2D::LoadFromHDRFile(const std::string& filepath, bool flipVertically) {
    m_FilePath = filepath;

    int w = 0, h = 0, fileCh = 0;
    stbi_set_flip_vertically_on_load(flipVertically ? 1 : 0);
    float* fdata = stbi_loadf(filepath.c_str(), &w, &h, &fileCh, 4);
    if (!fdata) {
        std::vector<uint8_t> pakBytes;
        if (PakArchive::GetGlobal().ReadFileBytes(filepath, pakBytes) &&
            !pakBytes.empty() &&
            pakBytes.size() <= static_cast<size_t>(std::numeric_limits<int>::max())) {
            fdata = stbi_loadf_from_memory(pakBytes.data(), static_cast<int>(pakBytes.size()), &w, &h, &fileCh, 4);
        }
    }
    if (!fdata) return false;

    const bool ok = LoadFromHDRMemory(w, h, fdata, 4, true);
    stbi_image_free(fdata);
    return ok;
}

bool Texture2D::LoadFromHDRMemory(int width, int height, const float* floatData, int channels, bool equirectangularWrap) {
    if (!floatData || width <= 0 || height <= 0 || (channels != 3 && channels != 4)) {
        return false;
    }

    m_ImGuiTextureHandle = 0;
    m_ImGuiTextureEpoch = 0;
    m_CompressedFormat = Hela::RHI::RHICompressedFormat::None;
    m_CompressedMips.clear();
    m_DeferredRGBA.clear();
    m_DeferredRGBA.shrink_to_fit();
    DeleteOwnedGLTexture(m_RendererID, m_OwnsGLTexture);

    const int maxDim = GetMaxGLTextureDimension();
    std::vector<float> downsampled;
    const float* srcPtr = floatData;
    int w = width;
    int h = height;
    if (w > maxDim || h > maxDim) {
        std::vector<float> cur(floatData, floatData + static_cast<size_t>(w) * h * channels);
        while (w > maxDim || h > maxDim) {
            const int nextW = std::max(1, w / 2);
            const int nextH = std::max(1, h / 2);
            std::vector<float> next(static_cast<size_t>(nextW) * nextH * channels);
            for (int y = 0; y < nextH; ++y) {
                const int sy0 = std::min(h - 1, y * 2);
                const int sy1 = std::min(h - 1, y * 2 + 1);
                for (int x = 0; x < nextW; ++x) {
                    const int sx0 = std::min(w - 1, x * 2);
                    const int sx1 = std::min(w - 1, x * 2 + 1);
                    const size_t i00 = (static_cast<size_t>(sy0) * w + sx0) * channels;
                    const size_t i10 = (static_cast<size_t>(sy0) * w + sx1) * channels;
                    const size_t i01 = (static_cast<size_t>(sy1) * w + sx0) * channels;
                    const size_t i11 = (static_cast<size_t>(sy1) * w + sx1) * channels;
                    const size_t dst = (static_cast<size_t>(y) * nextW + x) * channels;
                    for (int c = 0; c < channels; ++c) {
                        next[dst + c] = 0.25f * (cur[i00 + c] + cur[i10 + c] + cur[i01 + c] + cur[i11 + c]);
                    }
                }
            }
            cur.swap(next);
            w = nextW;
            h = nextH;
        }
        downsampled.swap(cur);
        srcPtr = downsampled.data();
    }

    m_IsHDR = true;
    m_Width = w;
    m_Height = h;
    m_Channels = channels;
    m_LastSRGB = false;
    m_HasAlphaCutout = false;
    m_HasCompanionDisplacement = false;
    m_HDRData.assign(srcPtr, srcPtr + static_cast<size_t>(w) * h * channels);

    if (!IsGLContextReadyFor2D()) {
        m_RendererID = 1;
        m_OwnsGLTexture = false;
        return true;
    }

    if (glBindBuffer != nullptr) glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    if (glPixelStorei != nullptr) {
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
        glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
    }

    glGenTextures(1, &m_RendererID);
    m_OwnsGLTexture = (m_RendererID != 0);
    glBindTexture(GL_TEXTURE_2D, m_RendererID);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, equirectangularWrap ? GL_CLAMP_TO_EDGE : GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, (glGenerateMipmap != nullptr) ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    const GLenum internalFormat = (channels == 3) ? GL_RGB16F : GL_RGBA16F;
    const GLenum pixelFormat = (channels == 3) ? GL_RGB : GL_RGBA;
    glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, m_Width, m_Height, 0, pixelFormat, GL_FLOAT, m_HDRData.data());
    if (glGenerateMipmap != nullptr) {
        glGenerateMipmap(GL_TEXTURE_2D);
    }

    glBindTexture(GL_TEXTURE_2D, 0);
    return true;
}

void Texture2D::SetMaxGLTextureDimension(int maxDim) noexcept {
    s_ConfiguredMaxGLTexDim.store(maxDim > 0 ? std::clamp(maxDim, 256, 8192) : 0, std::memory_order_relaxed);
}

int Texture2D::GetMaxGLTextureDimension() noexcept {
    int cap = 2048;
    if (const char* env4k = std::getenv("HELA_ALLOW_4K_TEXTURES"); env4k && env4k[0] != '\0' && env4k[0] != '0') {
        cap = 4096;
    }
    if (const char* envMax = std::getenv("HELA_MAX_GL_TEX_DIM"); envMax && envMax[0] != '\0') {
        char* endPtr = nullptr;
        const long parsed = std::strtol(envMax, &endPtr, 10);
        if (endPtr != envMax && parsed > 0) {
            cap = static_cast<int>(parsed);
        }
    }
    const int configured = s_ConfiguredMaxGLTexDim.load(std::memory_order_relaxed);
    if (configured > 0) {
        cap = configured;
    }
    cap = std::clamp(cap, 256, 8192);
    if (glfwGetCurrentContext() != nullptr && glGetIntegerv != nullptr) {
        GLint gpuMax = 0;
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &gpuMax);
        if (gpuMax >= 256) {
            cap = std::min(cap, static_cast<int>(gpuMax));
        }
    }
    return cap;
}

std::shared_ptr<Texture2D> Texture2D::GetOrLoad(const std::string& filepath, bool sRGB) {
    if (filepath.empty()) return nullptr;
    if (ToLowerExt(filepath) == ".hdr") {
        return GetOrLoadHDR(filepath, false);
    }
    std::string key = (sRGB ? "srgb:" : "linear:") + filepath;
    auto it = s_TextureCache.find(key);
    if (it != s_TextureCache.end()) return it->second;

    auto tex = std::make_shared<Texture2D>();
    if (tex->LoadFromFile(filepath, sRGB)) {
        s_TextureCache[key] = tex;
        return tex;
    }
    return nullptr;
}

std::shared_ptr<Texture2D> Texture2D::GetOrLoadHDR(const std::string& filepath, bool flipVertically) {
    if (filepath.empty()) return nullptr;
    const std::string key = std::string(flipVertically ? "hdr_flip:" : "hdr:") + filepath;
    auto it = s_TextureCache.find(key);
    if (it != s_TextureCache.end()) return it->second;

    auto tex = std::make_shared<Texture2D>();
    if (tex->LoadFromHDRFile(filepath, flipVertically)) {
        s_TextureCache[key] = tex;
        return tex;
    }
    return nullptr;
}

std::shared_ptr<Texture2D> Texture2D::GetOrLoadGLTFMetallicRoughnessORM(
    const std::string& mrPath, const uint8_t* mrEncodedBytes, size_t mrEncodedLen,
    const std::string& occlusionPath, const uint8_t* occEncodedBytes, size_t occEncodedLen,
    const std::string& cacheTag) {
    const std::string mrKey = !mrPath.empty() ? mrPath : cacheTag;
    const std::string occKey = !occlusionPath.empty() ? occlusionPath : ((occEncodedBytes && occEncodedLen > 0) ? ("occ:" + cacheTag) : "");
    const std::string key = !mrKey.empty() ? ("gltf_orm:" + mrKey + "|" + occKey) : "";
    if (!key.empty()) {
        auto it = s_TextureCache.find(key);
        if (it != s_TextureCache.end()) return it->second;
    }

    stbi_set_flip_vertically_on_load(0);
    int wMR = 0, hMR = 0, cMR = 0;
    unsigned char* mrData = nullptr;
    if (mrEncodedBytes && mrEncodedLen > 0 && mrEncodedLen <= static_cast<size_t>(std::numeric_limits<int>::max())) {
        mrData = stbi_load_from_memory(mrEncodedBytes, static_cast<int>(mrEncodedLen), &wMR, &hMR, &cMR, 4);
    } else if (!mrPath.empty()) {
        mrData = stbi_load(mrPath.c_str(), &wMR, &hMR, &cMR, 4);
        if (!mrData) {
            std::vector<uint8_t> pakBytes;
            if (PakArchive::GetGlobal().ReadFileBytes(mrPath, pakBytes) &&
                !pakBytes.empty() && pakBytes.size() <= static_cast<size_t>(std::numeric_limits<int>::max())) {
                mrData = stbi_load_from_memory(pakBytes.data(), static_cast<int>(pakBytes.size()), &wMR, &hMR, &cMR, 4);
            }
        }
    }
    if (!mrData || wMR <= 0 || hMR <= 0) {
        if (mrData) stbi_image_free(mrData);
        return nullptr;
    }

    int wO = 0, hO = 0, cO = 0;
    unsigned char* occData = nullptr;
    if (occEncodedBytes && occEncodedLen > 0 && occEncodedLen <= static_cast<size_t>(std::numeric_limits<int>::max())) {
        occData = stbi_load_from_memory(occEncodedBytes, static_cast<int>(occEncodedLen), &wO, &hO, &cO, 4);
    } else if (!occlusionPath.empty()) {
        occData = stbi_load(occlusionPath.c_str(), &wO, &hO, &cO, 4);
        if (!occData) {
            std::vector<uint8_t> pakBytes;
            if (PakArchive::GetGlobal().ReadFileBytes(occlusionPath, pakBytes) &&
                !pakBytes.empty() && pakBytes.size() <= static_cast<size_t>(std::numeric_limits<int>::max())) {
                occData = stbi_load_from_memory(pakBytes.data(), static_cast<int>(pakBytes.size()), &wO, &hO, &cO, 4);
            }
        }
    }

    const size_t pixelCount = static_cast<size_t>(wMR) * static_cast<size_t>(hMR);
    std::vector<uint8_t> rgba(mrData, mrData + pixelCount * 4u);
    stbi_image_free(mrData);

    if (occData && wO > 0 && hO > 0) {
        if (wO == wMR && hO == hMR) {
            for (size_t i = 0; i < pixelCount; ++i) {
                rgba[i * 4u + 0] = occData[i * 4u + 0];
            }
        } else {
            for (int y = 0; y < hMR; ++y) {
                const int oy = std::clamp((y * hO) / hMR, 0, hO - 1);
                for (int x = 0; x < wMR; ++x) {
                    const int ox = std::clamp((x * wO) / wMR, 0, wO - 1);
                    rgba[(static_cast<size_t>(y) * wMR + x) * 4u + 0] = occData[(static_cast<size_t>(oy) * wO + ox) * 4u + 0];
                }
            }
        }
    } else {
        uint8_t maxR = 0;
        const size_t step = std::max<size_t>(1, pixelCount / 16384);
        for (size_t i = 0; i < pixelCount; i += step) {
            maxR = std::max(maxR, rgba[i * 4u + 0]);
        }
        if (maxR <= 8) {
            for (size_t i = 0; i < pixelCount; ++i) {
                rgba[i * 4u + 0] = 255;
            }
        }
    }
    if (occData) stbi_image_free(occData);

    for (size_t i = 0; i < pixelCount; ++i) {
        rgba[i * 4u + 3] = 255;
    }

    auto tex = std::make_shared<Texture2D>();
    tex->m_FilePath = mrPath;
    if (tex->LoadFromMemory(wMR, hMR, rgba.data(), false)) {
        if (!key.empty()) s_TextureCache[key] = tex;
        return tex;
    }
    return nullptr;
}

std::shared_ptr<Texture2D> Texture2D::GetOrLoadPackedORM(const std::string& aoPath, const std::string& roughPath, const std::string& metalPath) {
    std::string key = "orm:" + aoPath + "|" + roughPath + "|" + metalPath;
    auto it = s_TextureCache.find(key);
    if (it != s_TextureCache.end()) return it->second;

    stbi_set_flip_vertically_on_load(0);
    int wA = 0, hA = 0, cA = 0;
    int wR = 0, hR = 0, cR = 0;
    int wM = 0, hM = 0, cM = 0;
    unsigned char* aoData = !aoPath.empty() ? stbi_load(aoPath.c_str(), &wA, &hA, &cA, 1) : nullptr;
    unsigned char* roughData = !roughPath.empty() ? stbi_load(roughPath.c_str(), &wR, &hR, &cR, 1) : nullptr;
    unsigned char* metalData = !metalPath.empty() ? stbi_load(metalPath.c_str(), &wM, &hM, &cM, 1) : nullptr;

    int w = wR > 0 ? wR : (wA > 0 ? wA : wM);
    int h = hR > 0 ? hR : (hA > 0 ? hA : hM);
    if (w <= 0 || h <= 0) {
        if (aoData) stbi_image_free(aoData);
        if (roughData) stbi_image_free(roughData);
        if (metalData) stbi_image_free(metalData);
        return nullptr;
    }

    const size_t pixelCount = static_cast<size_t>(w) * static_cast<size_t>(h);
    std::vector<uint8_t> rgba(pixelCount * 4);
    auto sampleChannel = [](const unsigned char* src, int sw, int sh, int x, int y, int wDst, int hDst, uint8_t fallback) -> uint8_t {
        if (!src || sw <= 0 || sh <= 0) return fallback;
        if (sw == wDst && sh == hDst) {
            return src[static_cast<size_t>(y) * static_cast<size_t>(sw) + static_cast<size_t>(x)];
        }
        const size_t sx = static_cast<size_t>(std::clamp((static_cast<int64_t>(x) * sw) / wDst, int64_t(0), static_cast<int64_t>(sw - 1)));
        const size_t sy = static_cast<size_t>(std::clamp((static_cast<int64_t>(y) * sh) / hDst, int64_t(0), static_cast<int64_t>(sh - 1)));
        return src[sy * static_cast<size_t>(sw) + sx];
    };

    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 4u;
            rgba[idx + 0] = sampleChannel(aoData,    wA, hA, x, y, w, h, 255);
            rgba[idx + 1] = sampleChannel(roughData, wR, hR, x, y, w, h, 140);
            rgba[idx + 2] = sampleChannel(metalData, wM, hM, x, y, w, h, 0);
            rgba[idx + 3] = 255;
        }
    }

    if (aoData) stbi_image_free(aoData);
    if (roughData) stbi_image_free(roughData);
    if (metalData) stbi_image_free(metalData);

    auto tex = std::make_shared<Texture2D>();
    if (tex->LoadFromMemory(w, h, rgba.data(), false)) {
        s_TextureCache[key] = tex;
        return tex;
    }
    return nullptr;
}

std::shared_ptr<Texture2D> Texture2D::GetDefaultWhite() {
    if (!s_DefaultWhite) {
        s_DefaultWhite = std::make_shared<Texture2D>();
        uint8_t white[4] = {255, 255, 255, 255};
        s_DefaultWhite->LoadFromMemory(1, 1, white);
    }
    return s_DefaultWhite;
}

void Texture2D::ReleaseGLResources() {
    auto release = [](Texture2D* texture) {
        if (!texture) return;
        DeleteOwnedGLTexture(texture->m_RendererID, texture->m_OwnsGLTexture);
    };
    for (auto& [key, texture] : s_TextureCache) {
        (void)key;
        release(texture.get());
    }
    release(s_DefaultWhite.get());
    release(s_DefaultFlatNormal.get());
    s_TextureCache.clear();
    s_DefaultWhite.reset();
    s_DefaultFlatNormal.reset();
}

size_t Texture2D::PurgeUnused() {
    const auto api = Hela::RHI::RHIManager::Get().GetActiveAPI();
    const bool rhiTexturesLackDestroy =
        (api == Hela::RHI::GraphicsAPI::DirectX12 || api == Hela::RHI::GraphicsAPI::Vulkan);
    std::vector<std::shared_ptr<Texture2D>> removed;
    for (auto it = s_TextureCache.begin(); it != s_TextureCache.end();) {
        const std::shared_ptr<Texture2D>& tex = it->second;
        const bool soleOwner = (!tex || tex.use_count() == 1);
        // DX12/Vulkan RHI textures have no per-texture destroy path yet. Keep their owners
        // cached so repeated scene loads cannot exhaust the RHI texture pools.
        const bool hasRhiTexture = tex && rhiTexturesLackDestroy && tex->m_ImGuiTextureHandle != 0;
        if (soleOwner && !hasRhiTexture) {
            if (tex) removed.push_back(tex);
            it = s_TextureCache.erase(it);
        } else {
            ++it;
        }
    }
    const size_t count = removed.size();
    removed.clear(); // GL deletion happens outside the cache loop (and only if a context is current)
    return count;
}

size_t Texture2D::GetCacheSize() noexcept {
    return s_TextureCache.size();
}

std::shared_ptr<Texture2D> Texture2D::GetDefaultFlatNormal() {
    if (!s_DefaultFlatNormal) {
        s_DefaultFlatNormal = std::make_shared<Texture2D>();
        uint8_t flatNormal[4] = {128, 128, 255, 255};
        s_DefaultFlatNormal->LoadFromMemory(1, 1, flatNormal);
    }
    return s_DefaultFlatNormal;
}

Texture2D::~Texture2D() {
    DeleteOwnedGLTexture(m_RendererID, m_OwnsGLTexture);
}

Texture2D::Texture2D(Texture2D&& other) noexcept
    : m_RendererID(other.m_RendererID), m_ImGuiTextureHandle(other.m_ImGuiTextureHandle),
      m_ImGuiTextureEpoch(other.m_ImGuiTextureEpoch),
      m_Width(other.m_Width), m_Height(other.m_Height),
      m_FilePath(std::move(other.m_FilePath)), m_LastSRGB(other.m_LastSRGB),
      m_HasAlphaCutout(other.m_HasAlphaCutout),
      m_HasCompanionDisplacement(other.m_HasCompanionDisplacement),
      m_OwnsGLTexture(other.m_OwnsGLTexture),
      m_IsHDR(other.m_IsHDR),
      m_Channels(other.m_Channels),
      m_DeferredRGBA(std::move(other.m_DeferredRGBA)),
      m_HDRData(std::move(other.m_HDRData)),
      m_CompressedFormat(other.m_CompressedFormat),
      m_CompressedMips(std::move(other.m_CompressedMips)) {
    other.m_RendererID = 0;
    other.m_ImGuiTextureHandle = 0;
    other.m_ImGuiTextureEpoch = 0;
    other.m_Width = 0;
    other.m_Height = 0;
    other.m_LastSRGB = false;
    other.m_HasAlphaCutout = false;
    other.m_HasCompanionDisplacement = false;
    other.m_OwnsGLTexture = false;
    other.m_IsHDR = false;
    other.m_Channels = 4;
    other.m_CompressedFormat = Hela::RHI::RHICompressedFormat::None;
}

Texture2D& Texture2D::operator=(Texture2D&& other) noexcept {
    if (this != &other) {
        DeleteOwnedGLTexture(m_RendererID, m_OwnsGLTexture);
        m_RendererID = other.m_RendererID;
        m_ImGuiTextureHandle = other.m_ImGuiTextureHandle;
        m_ImGuiTextureEpoch = other.m_ImGuiTextureEpoch;
        m_Width = other.m_Width;
        m_Height = other.m_Height;
        m_FilePath = std::move(other.m_FilePath);
        m_LastSRGB = other.m_LastSRGB;
        m_HasAlphaCutout = other.m_HasAlphaCutout;
        m_HasCompanionDisplacement = other.m_HasCompanionDisplacement;
        m_OwnsGLTexture = other.m_OwnsGLTexture;
        m_IsHDR = other.m_IsHDR;
        m_Channels = other.m_Channels;
        m_DeferredRGBA = std::move(other.m_DeferredRGBA);
        m_HDRData = std::move(other.m_HDRData);
        m_CompressedFormat = other.m_CompressedFormat;
        m_CompressedMips = std::move(other.m_CompressedMips);

        other.m_RendererID = 0;
        other.m_ImGuiTextureHandle = 0;
        other.m_ImGuiTextureEpoch = 0;
        other.m_Width = 0;
        other.m_Height = 0;
        other.m_LastSRGB = false;
        other.m_HasAlphaCutout = false;
        other.m_HasCompanionDisplacement = false;
        other.m_OwnsGLTexture = false;
        other.m_IsHDR = false;
        other.m_Channels = 4;
        other.m_CompressedFormat = Hela::RHI::RHICompressedFormat::None;
    }
    return *this;
}

bool Texture2D::LoadFromMemory(int width, int height, const uint8_t* rgbaData, bool sRGB) {
    m_ImGuiTextureHandle = 0;
    m_ImGuiTextureEpoch = 0;
    m_CompressedFormat = Hela::RHI::RHICompressedFormat::None;
    m_CompressedMips.clear();
    m_IsHDR = false;
    m_Channels = 4;
    m_HDRData.clear();
    m_HDRData.shrink_to_fit();
    DeleteOwnedGLTexture(m_RendererID, m_OwnsGLTexture);

    const int glCap = GetMaxGLTextureDimension();
    std::vector<uint8_t> cappedRGBA;
    if (rgbaData && width > 0 && height > 0) {
        const char* env4k = std::getenv("HELA_ALLOW_4K_TEXTURES");
        const bool allow4K = env4k && env4k[0] != '\0' && env4k[0] != '0';
        const int maxDim = std::max(allow4K ? 4096 : 2048, glCap);
        if (width > maxDim || height > maxDim) {
            std::vector<uint8_t> cur(rgbaData, rgbaData + static_cast<size_t>(width) * height * 4);
            int curW = width;
            int curH = height;
            while (curW > maxDim || curH > maxDim) {
                const int nextW = std::max(1, curW / 2);
                const int nextH = std::max(1, curH / 2);
                std::vector<uint8_t> next(static_cast<size_t>(nextW) * nextH * 4);
                for (int y = 0; y < nextH; ++y) {
                    const int sy0 = std::min(curH - 1, y * 2);
                    const int sy1 = std::min(curH - 1, y * 2 + 1);
                    for (int x = 0; x < nextW; ++x) {
                        const int sx0 = std::min(curW - 1, x * 2);
                        const int sx1 = std::min(curW - 1, x * 2 + 1);
                        const size_t i00 = (static_cast<size_t>(sy0) * curW + sx0) * 4;
                        const size_t i10 = (static_cast<size_t>(sy0) * curW + sx1) * 4;
                        const size_t i01 = (static_cast<size_t>(sy1) * curW + sx0) * 4;
                        const size_t i11 = (static_cast<size_t>(sy1) * curW + sx1) * 4;
                        const size_t dst = (static_cast<size_t>(y) * nextW + x) * 4;
                        for (int c = 0; c < 4; ++c) {
                            next[dst + c] = static_cast<uint8_t>((
                                static_cast<uint32_t>(cur[i00 + c]) + cur[i10 + c] +
                                cur[i01 + c] + cur[i11 + c] + 2u) >> 2);
                        }
                    }
                }
                cur.swap(next);
                curW = nextW;
                curH = nextH;
            }
            cappedRGBA.swap(cur);
            width = curW;
            height = curH;
            rgbaData = cappedRGBA.data();
        }
    }

    m_Width = width;
    m_Height = height;
    m_LastSRGB = sRGB;
    m_HasAlphaCutout = false;
    m_HasCompanionDisplacement = false;

    std::vector<uint8_t> dilatedRGBA;
    const uint8_t* uploadPtr = rgbaData;

    if (rgbaData && width > 0 && height > 0) {
        const size_t totalPx = static_cast<size_t>(width) * height;
        // Only detect foliage/cutout alpha and run alpha-weighted color dilation on sRGB albedo maps;
        // linear data maps (e.g. normal maps with displacement height packed in alpha) must keep exact RGB!
        if (sRGB) {
            if (totalPx >= 16) {
                size_t transparentCount = 0;
                size_t opaqueCount = 0;
                const size_t step = std::max<size_t>(1, totalPx / 16384);
                size_t sampled = 0;
                for (size_t i = 0; i < totalPx; i += step) {
                    const uint8_t a = rgbaData[i * 4 + 3];
                    if (a < 80) ++transparentCount;
                    else if (a > 180) ++opaqueCount;
                    ++sampled;
                }
                if (sampled > 0 && transparentCount * 50 >= sampled && opaqueCount * 100 >= sampled) {
                    m_HasAlphaCutout = true;
                }
            }

            // Alpha-Weighted Color Dilation: prevent black/background texels from bleeding into leaf cutout edges
            if (m_HasAlphaCutout) {
                dilatedRGBA.assign(rgbaData, rgbaData + totalPx * 4);
                std::vector<uint8_t> tempRGBA = dilatedRGBA;
                for (int pass = 0; pass < 2; ++pass) {
                    for (int y = 0; y < height; ++y) {
                        const int y0 = std::max(0, y - 1);
                        const int y1 = std::min(height - 1, y + 1);
                        for (int x = 0; x < width; ++x) {
                            const size_t idx = (static_cast<size_t>(y) * width + x) * 4;
                            if (dilatedRGBA[idx + 3] >= 96) continue;
                            uint32_t sumR = 0, sumG = 0, sumB = 0, weightSum = 0;
                            const int x0 = std::max(0, x - 1);
                            const int x1 = std::min(width - 1, x + 1);
                            for (int ny = y0; ny <= y1; ++ny) {
                                for (int nx = x0; nx <= x1; ++nx) {
                                    const size_t nIdx = (static_cast<size_t>(ny) * width + nx) * 4;
                                    const uint8_t na = dilatedRGBA[nIdx + 3];
                                    if (na >= 96) {
                                        sumR += static_cast<uint32_t>(dilatedRGBA[nIdx + 0]) * na;
                                        sumG += static_cast<uint32_t>(dilatedRGBA[nIdx + 1]) * na;
                                        sumB += static_cast<uint32_t>(dilatedRGBA[nIdx + 2]) * na;
                                        weightSum += na;
                                    }
                                }
                            }
                            if (weightSum > 0) {
                                tempRGBA[idx + 0] = static_cast<uint8_t>(sumR / weightSum);
                                tempRGBA[idx + 1] = static_cast<uint8_t>(sumG / weightSum);
                                tempRGBA[idx + 2] = static_cast<uint8_t>(sumB / weightSum);
                            }
                        }
                    }
                    dilatedRGBA.swap(tempRGBA);
                }
                uploadPtr = dilatedRGBA.data();
            }
        }

        // Upload (or defer RGBA bytes) for BOTH sRGB albedos and linear normal/ORM/roughness maps!
        m_ImGuiTextureHandle = CreateImGuiTexture(width, height, uploadPtr, sRGB);
        if (m_ImGuiTextureHandle != 0) {
            m_ImGuiTextureEpoch = (Hela::RHI::RHIManager::Get().GetActiveAPI() == Hela::RHI::GraphicsAPI::Vulkan)
                ? 0x564Bu
                : Hela::RHI::RHIManager::Get().GetDX12SessionEpoch();
            m_DeferredRGBA.clear();
        } else if (uploadPtr && width > 0 && height > 0) {
            const auto api = Hela::RHI::RHIManager::Get().GetActiveAPI();
            if (api == Hela::RHI::GraphicsAPI::Vulkan || api == Hela::RHI::GraphicsAPI::DirectX12) {
                m_DeferredRGBA.assign(uploadPtr, uploadPtr + totalPx * 4u);
            }
        }
    }

    if (!IsGLContextReadyFor2D()) {
        m_RendererID = 1;
        m_OwnsGLTexture = false;
        return true;
    }

    if (glBindBuffer != nullptr) glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    if (glPixelStorei != nullptr) {
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
        glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
    }

    glGenTextures(1, &m_RendererID);
    m_OwnsGLTexture = (m_RendererID != 0);
    glBindTexture(GL_TEXTURE_2D, m_RendererID);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                    (glGenerateMipmap != nullptr || (m_HasAlphaCutout && uploadPtr && m_Width > 1 && m_Height > 1))
                    ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    // A restrained negative bias preserves detail without introducing distant shimmer.
    if (glTexParameterf != nullptr) {
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_LOD_BIAS, m_HasAlphaCutout ? -0.45f : -0.25f);
    }

    // Cap OpenGL texture uploads to configurable 2K max dimension (default 2048) to balance
    // crisp PBR detail with host virtual commit memory.
    int uploadW = m_Width;
    int uploadH = m_Height;
    const uint8_t* glUploadPtr = uploadPtr;
    std::vector<uint8_t> downscaledRGBA;
    const int kMaxGLTexDim = glCap;
    if (glUploadPtr && (uploadW > kMaxGLTexDim || uploadH > kMaxGLTexDim)) {
        std::vector<uint8_t> curBuf(glUploadPtr, glUploadPtr + static_cast<size_t>(uploadW) * uploadH * 4);
        while (uploadW > kMaxGLTexDim || uploadH > kMaxGLTexDim) {
            const int nextW = std::max(1, uploadW / 2);
            const int nextH = std::max(1, uploadH / 2);
            std::vector<uint8_t> nextBuf(static_cast<size_t>(nextW) * nextH * 4);
            for (int y = 0; y < nextH; ++y) {
                const int sy0 = std::min(uploadH - 1, y * 2);
                const int sy1 = std::min(uploadH - 1, y * 2 + 1);
                for (int x = 0; x < nextW; ++x) {
                    const int sx0 = std::min(uploadW - 1, x * 2);
                    const int sx1 = std::min(uploadW - 1, x * 2 + 1);
                    const size_t i00 = (static_cast<size_t>(sy0) * uploadW + sx0) * 4;
                    const size_t i10 = (static_cast<size_t>(sy0) * uploadW + sx1) * 4;
                    const size_t i01 = (static_cast<size_t>(sy1) * uploadW + sx0) * 4;
                    const size_t i11 = (static_cast<size_t>(sy1) * uploadW + sx1) * 4;
                    const size_t dst = (static_cast<size_t>(y) * nextW + x) * 4;
                    for (int c = 0; c < 4; ++c) {
                        nextBuf[dst + c] = static_cast<uint8_t>(
                            (static_cast<uint32_t>(curBuf[i00 + c]) + curBuf[i10 + c] +
                             curBuf[i01 + c] + curBuf[i11 + c] + 2u) >> 2);
                    }
                }
            }
            curBuf.swap(nextBuf);
            uploadW = nextW;
            uploadH = nextH;
        }
        downscaledRGBA.swap(curBuf);
        glUploadPtr = downscaledRGBA.data();
    }

    // Use GPU hardware block compression for opaque sRGB albedos (>= 256px) to slash VRAM & driver RAM 4x;
    // keep linear normal/ORM maps & alpha-cutouts uncompressed at <= 1024px for crisp PBR gradients.
    GLenum internalFormat = sRGB ? GL_SRGB8_ALPHA8 : GL_RGBA8;
    if (sRGB && !m_HasAlphaCutout && uploadW >= 256 && uploadH >= 256) {
        internalFormat = GL_COMPRESSED_SRGB_ALPHA;
    }
    glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, uploadW, uploadH, 0, GL_RGBA, GL_UNSIGNED_BYTE, glUploadPtr);

    if (m_HasAlphaCutout && glUploadPtr && uploadW > 1 && uploadH > 1) {
        // Custom Alpha-Weighted + Coverage-Preserving Mipmap Chain (UE5 PreserveAlphaCoverage)
        // Prevents foliage leaves, pine needles, and twigs from thinning out or turning dark at distance.
        std::vector<uint8_t> prevMip(glUploadPtr, glUploadPtr + static_cast<size_t>(uploadW) * uploadH * 4);
        int prevW = uploadW;
        int prevH = uploadH;
        int level = 1;
        while (prevW > 1 || prevH > 1) {
            const int nextW = std::max(1, prevW / 2);
            const int nextH = std::max(1, prevH / 2);
            std::vector<uint8_t> nextMip(static_cast<size_t>(nextW) * nextH * 4);

            for (int y = 0; y < nextH; ++y) {
                const int sy0 = std::min(prevH - 1, y * 2);
                const int sy1 = std::min(prevH - 1, y * 2 + 1);
                for (int x = 0; x < nextW; ++x) {
                    const int sx0 = std::min(prevW - 1, x * 2);
                    const int sx1 = std::min(prevW - 1, x * 2 + 1);

                    const size_t i00 = (static_cast<size_t>(sy0) * prevW + sx0) * 4;
                    const size_t i10 = (static_cast<size_t>(sy0) * prevW + sx1) * 4;
                    const size_t i01 = (static_cast<size_t>(sy1) * prevW + sx0) * 4;
                    const size_t i11 = (static_cast<size_t>(sy1) * prevW + sx1) * 4;

                    const uint32_t a00 = prevMip[i00 + 3];
                    const uint32_t a10 = prevMip[i10 + 3];
                    const uint32_t a01 = prevMip[i01 + 3];
                    const uint32_t a11 = prevMip[i11 + 3];

                    const uint32_t w00 = std::max<uint32_t>(1u, a00);
                    const uint32_t w10 = std::max<uint32_t>(1u, a10);
                    const uint32_t w01 = std::max<uint32_t>(1u, a01);
                    const uint32_t w11 = std::max<uint32_t>(1u, a11);
                    const uint32_t wSum = w00 + w10 + w01 + w11;

                    const size_t dst = (static_cast<size_t>(y) * nextW + x) * 4;
                    nextMip[dst + 0] = static_cast<uint8_t>((prevMip[i00 + 0] * w00 + prevMip[i10 + 0] * w10 + prevMip[i01 + 0] * w01 + prevMip[i11 + 0] * w11) / wSum);
                    nextMip[dst + 1] = static_cast<uint8_t>((prevMip[i00 + 1] * w00 + prevMip[i10 + 1] * w10 + prevMip[i01 + 1] * w01 + prevMip[i11 + 1] * w11) / wSum);
                    nextMip[dst + 2] = static_cast<uint8_t>((prevMip[i00 + 2] * w00 + prevMip[i10 + 2] * w10 + prevMip[i01 + 2] * w01 + prevMip[i11 + 2] * w11) / wSum);

                    const uint32_t avgA = (a00 + a10 + a01 + a11) / 4;
                    const uint32_t maxA = std::max({a00, a10, a01, a11});
                    const uint32_t covA = std::min<uint32_t>(255u, (avgA * 56u + maxA * 44u) / 100u);
                    nextMip[dst + 3] = static_cast<uint8_t>(covA);
                }
            }

            glTexImage2D(GL_TEXTURE_2D, level, internalFormat, nextW, nextH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nextMip.data());
            prevMip.swap(nextMip);
            prevW = nextW;
            prevH = nextH;
            ++level;
        }
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, level - 1);
    } else if (glGenerateMipmap != nullptr) {
        glGenerateMipmap(GL_TEXTURE_2D);
    }

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif
#ifndef GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif
    if (glGetFloatv != nullptr && glTexParameterf != nullptr) {
        float maxAniso = 0.0f;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maxAniso);
        if (maxAniso > 0.0f) {
            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, std::min(maxAniso, 16.0f));
        }
    }

    glBindTexture(GL_TEXTURE_2D, 0);
    return true;
}

void Texture2D::Bind(unsigned int slot) const {
    if (glfwGetCurrentContext() == nullptr || glBindTexture == nullptr || glActiveTexture == nullptr) return;
    glActiveTexture(GL_TEXTURE0 + slot);
    glBindTexture(GL_TEXTURE_2D, m_OwnsGLTexture ? m_RendererID : 0);
}

void Texture2D::Unbind() const {
    if (glfwGetCurrentContext() == nullptr || glBindTexture == nullptr) return;
    glBindTexture(GL_TEXTURE_2D, 0);
}

// Convert grayscale heightmap into high-precision Tangent-Space Normal Map
std::unique_ptr<Texture2D> Texture2D::CreateFromHeightmapToNormal(int width, int height, const float* heightmap, float strength) {
    std::vector<uint8_t> normalData(width * height * 4);

    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            int xPrev = (x - 1 + width) % width;
            int xNext = (x + 1) % width;
            int yPrev = (y - 1 + height) % height;
            int yNext = (y + 1) % height;

            // Sobel Filter gradient for smooth, noise-free tangent normals
            float tl = heightmap[yPrev * width + xPrev];
            float l  = heightmap[y     * width + xPrev];
            float bl = heightmap[yNext * width + xPrev];
            float tr = heightmap[yPrev * width + xNext];
            float r  = heightmap[y     * width + xNext];
            float br = heightmap[yNext * width + xNext];
            float t  = heightmap[yPrev * width + x];
            float b  = heightmap[yNext * width + x];

            float dx = (tr + 2.0f * r + br) - (tl + 2.0f * l + bl);
            float dy = (bl + 2.0f * b + br) - (tl + 2.0f * t + tr);

            float nx = -dx * strength;
            float ny = -dy * strength;
            float nz = 1.0f;

            float len = std::sqrt(nx * nx + ny * ny + nz * nz);
            if (len > 0.0001f) {
                nx /= len;
                ny /= len;
                nz /= len;
            }

            int idx = (y * width + x) * 4;
            normalData[idx + 0] = static_cast<uint8_t>(std::clamp((nx * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f));
            normalData[idx + 1] = static_cast<uint8_t>(std::clamp((ny * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f));
            normalData[idx + 2] = static_cast<uint8_t>(std::clamp((nz * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f));
            // Store physical height in Alpha channel for Parallax Occlusion & Micro Self-Shadowing!
            normalData[idx + 3] = static_cast<uint8_t>(std::clamp(heightmap[y * width + x] * 255.0f, 0.0f, 255.0f));
        }
    }

    auto tex = std::make_unique<Texture2D>();
    tex->LoadFromMemory(width, height, normalData.data());
    return tex;
}

// Convert heightmap and physical roughness into packed Tangent-Space Normal + Roughness Map
std::unique_ptr<Texture2D> Texture2D::CreateNormalAndRoughness(int width, int height, const float* heightmap, const float* roughnessMap, float strength) {
    std::vector<uint8_t> normalData(width * height * 4);

    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            int xPrev = (x - 1 + width) % width;
            int xNext = (x + 1) % width;
            int yPrev = (y - 1 + height) % height;
            int yNext = (y + 1) % height;

            // Sobel Filter gradient for smooth, noise-free tangent normals
            float tl = heightmap[yPrev * width + xPrev];
            float l  = heightmap[y     * width + xPrev];
            float bl = heightmap[yNext * width + xPrev];
            float tr = heightmap[yPrev * width + xNext];
            float r  = heightmap[y     * width + xNext];
            float br = heightmap[yNext * width + xNext];
            float t  = heightmap[yPrev * width + x];
            float b  = heightmap[yNext * width + x];

            float dx = (tr + 2.0f * r + br) - (tl + 2.0f * l + bl);
            float dy = (bl + 2.0f * b + br) - (tl + 2.0f * t + tr);

            float nx = -dx * strength;
            float ny = -dy * strength;
            float nz = 1.0f;

            float len = std::sqrt(nx * nx + ny * ny + nz * nz);
            if (len > 0.0001f) {
                nx /= len;
                ny /= len;
                nz /= len;
            }

            int idx = (y * width + x) * 4;
            normalData[idx + 0] = static_cast<uint8_t>(std::clamp((nx * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f));
            normalData[idx + 1] = static_cast<uint8_t>(std::clamp((ny * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f));
            normalData[idx + 2] = static_cast<uint8_t>(std::clamp((nz * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f));
            // Store physical PBR roughness directly in Alpha channel for Screen-Space Reflections (SSR)!
            float rough = roughnessMap ? roughnessMap[y * width + x] : 0.5f;
            normalData[idx + 3] = static_cast<uint8_t>(std::clamp(rough * 255.0f, 0.0f, 255.0f));
        }
    }

    auto tex = std::make_unique<Texture2D>();
    tex->LoadFromMemory(width, height, normalData.data());
    return tex;
}

// Pseudo noise
static inline float PseudoNoise(int x, int y) {
    uint32_t ux = static_cast<uint32_t>(x);
    uint32_t uy = static_cast<uint32_t>(y);
    uint32_t n = ux + uy * 57u;
    n = (n << 13) ^ n;
    uint32_t nn = (n * (n * n * 15731u + 789221u) + 1376312589u) & 0x7fffffffu;
    return 1.0f - static_cast<float>(nn) / 1073741824.0f;
}

static inline float SmoothNoise(float x, float y) {
    int ix = static_cast<int>(std::floor(x));
    int iy = static_cast<int>(std::floor(y));
    float fx = x - static_cast<float>(ix);
    float fy = y - static_cast<float>(iy);

    float sx = fx * fx * (3.0f - 2.0f * fx);
    float sy = fy * fy * (3.0f - 2.0f * fy);

    float n00 = PseudoNoise(ix, iy);
    float n10 = PseudoNoise(ix + 1, iy);
    float n01 = PseudoNoise(ix, iy + 1);
    float n11 = PseudoNoise(ix + 1, iy + 1);

    float nx0 = n00 * (1.0f - sx) + n10 * sx;
    float nx1 = n01 * (1.0f - sx) + n11 * sx;

    return nx0 * (1.0f - sy) + nx1 * sy;
}

static inline float Turbulence(float x, float y, int octaves = 4) {
    float sum = 0.0f;
    float freq = 1.0f;
    float amp = 1.0f;
    float maxAmp = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += std::abs(SmoothNoise(x * freq, y * freq)) * amp;
        maxAmp += amp;
        freq *= 2.0f;
        amp *= 0.5f;
    }
    return sum / maxAmp;
}

// -----------------------------------------------------------------------------
// 1. AAA Roman Polygonal Flagstones (Opus Incertum / Basalt, Travertine & Sandstone PBR)
// -----------------------------------------------------------------------------
std::unique_ptr<PBRMaterial> PBRMaterial::CreateStoneFloor(int size) {
    std::vector<uint8_t> albedoBuffer(size * size * 4);
    std::vector<float> heightBuffer(size * size);
    std::vector<float> roughnessBuffer(size * size);

    const int numCells = 10; // 10x10 organic stone cells per tile (authentic ~35cm Roman paving slabs)

    // Precompute cell jitter seeds for periodic tiling
    struct CellPoint {
        float x, y; // 0..1 local inside cell
        float seed;
    };
    std::vector<CellPoint> cellPoints(numCells * numCells);
    for (int cy = 0; cy < numCells; ++cy) {
        for (int cx = 0; cx < numCells; ++cx) {
            float jx = PseudoNoise(cx * 17 + 5, cy * 31 + 11) * 0.28f + 0.50f;
            float jy = PseudoNoise(cx * 29 + 13, cy * 23 + 7) * 0.28f + 0.50f;
            float s  = (PseudoNoise(cx * 41, cy * 67) + 1.0f) * 0.5f;
            cellPoints[cy * numCells + cx] = { jx, jy, s };
        }
    }

    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            float fx = static_cast<float>(x) / size;
            float fy = static_cast<float>(y) / size;

            // 1. Domain-warping for chipped, organic, hand-chiselled stone edges
            float warpX = (SmoothNoise(fx * 28.0f, fy * 28.0f) - 0.5f) * 0.032f;
            float warpY = (SmoothNoise(fx * 28.0f + 13.7f, fy * 28.0f + 7.1f) - 0.5f) * 0.032f;

            float u = fx + warpX;
            float v = fy + warpY;
            u = u - std::floor(u);
            v = v - std::floor(v);

            float gridX = u * numCells;
            float gridY = v * numCells;
            int baseCellX = static_cast<int>(std::floor(gridX));
            int baseCellY = static_cast<int>(std::floor(gridY));
            float localX = gridX - baseCellX;
            float localY = gridY - baseCellY;

            // 2. Voronoi Cellular Search (Find closest and second closest stone centers)
            float minDistSq1 = 999.0f;
            float minDistSq2 = 999.0f;
            int bestCellX = 0, bestCellY = 0;

            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    int neighborX = (baseCellX + dx + numCells) % numCells;
                    int neighborY = (baseCellY + dy + numCells) % numCells;

                    const auto& cp = cellPoints[neighborY * numCells + neighborX];
                    float featureX = dx + cp.x;
                    float featureY = dy + cp.y;

                    float vx = featureX - localX;
                    float vy = featureY - localY;
                    float dSq = vx * vx + vy * vy;

                    if (dSq < minDistSq1) {
                        minDistSq2 = minDistSq1;
                        minDistSq1 = dSq;
                        bestCellX = neighborX;
                        bestCellY = neighborY;
                    } else if (dSq < minDistSq2) {
                        minDistSq2 = dSq;
                    }
                }
            }

            float d1 = std::sqrt(minDistSq1);
            float d2 = std::sqrt(minDistSq2);
            float edgeDist = (d2 - d1); // Distance to mortar joint

            // Stone-specific parameters based on the closest stone center
            const auto& stoneData = cellPoints[bestCellY * numCells + bestCellX];
            float stoneSeed = stoneData.seed;

            // 3. Classical Roman Courtyard Stone Palette (Travertine, Basalt, Sandstone, Terracotta)
            float rTravertine = 0.84f, gTravertine = 0.78f, bTravertine = 0.70f; // Warm limestone
            float rSandstone  = 0.76f, gSandstone  = 0.68f, bSandstone  = 0.58f; // Warm umber
            float rBasalt     = 0.62f, gBasalt     = 0.59f, bBasalt     = 0.54f; // Volcanic basalt
            float rOchre      = 0.78f, gOchre      = 0.64f, bOchre      = 0.50f; // Weathered terracotta

            float stoneType = stoneSeed * 3.0f;
            float rBase, gBase, bBase;
            if (stoneType < 1.0f) {
                float t = stoneType;
                rBase = rTravertine * (1.0f - t) + rSandstone * t;
                gBase = gTravertine * (1.0f - t) + gSandstone * t;
                bBase = bTravertine * (1.0f - t) + bSandstone * t;
            } else if (stoneType < 2.0f) {
                float t = stoneType - 1.0f;
                rBase = rSandstone * (1.0f - t) + rBasalt * t;
                gBase = gSandstone * (1.0f - t) + gBasalt * t;
                bBase = bSandstone * (1.0f - t) + bBasalt * t;
            } else {
                float t = stoneType - 2.0f;
                rBase = rBasalt * (1.0f - t) + rOchre * t;
                gBase = gBasalt * (1.0f - t) + gOchre * t;
                bBase = bBasalt * (1.0f - t) + gOchre * t;
            }

            // Micro-surface grain and chisel dressing on stone surface
            float stoneGrain = (SmoothNoise(x * 0.18f, y * 0.18f) + PseudoNoise(x, y) * 0.5f) * 0.045f;
            float stoneChisel = SmoothNoise(fx * 48.0f + fy * 12.0f, fy * 48.0f) * 0.025f;

            float r = rBase + stoneGrain;
            float g = gBase + stoneGrain * 0.92f;
            float b = bBase + stoneGrain * 0.85f;

            // 4. Stone Profile & Height (Subtle Crowning / Pillow Curvature)
            float stoneCrown = std::clamp(1.0f - d1 * 1.5f, 0.0f, 1.0f);
            float stoneTilt = (PseudoNoise(bestCellX * 3, bestCellY * 5) - 0.5f) * 0.04f;
            float height = 0.58f + stoneCrown * 0.16f + stoneTilt + stoneGrain * 0.5f + stoneChisel;
            float rough = 0.44f + (1.0f - stoneCrown) * 0.18f + std::abs(stoneChisel) * 2.0f;
            float cavityAO = 1.0f;

            // 5. Deep Recessed Mortar Channel & Edge Bevel
            float mortarWidth = 0.065f;
            float bevelWidth = 0.055f;

            if (edgeDist < mortarWidth) {
                // Mortar Joint: Recessed channel with sand, crushed lime and moss
                float t = edgeDist / mortarWidth;
                height = 0.22f + t * 0.16f + stoneGrain * 0.25f;

                // Dark weathered earth / gravel mortar
                float mortarR = 0.28f, mortarG = 0.25f, mortarB = 0.22f;
                // Moss accents in deep moist crevices
                float mossNoise = SmoothNoise(x * 0.08f, y * 0.08f);
                if (mossNoise > 0.55f) {
                    mortarR = 0.20f; mortarG = 0.29f; mortarB = 0.18f; // Velvet moss
                }

                r = r * t + mortarR * (1.0f - t);
                g = g * t + mortarG * (1.0f - t);
                b = b * t + mortarB * (1.0f - t);
                rough = 0.88f; // Crushed stone and dirt is completely matte
                cavityAO = 0.25f + 0.50f * t; // Deep crevice shadow
            } else if (edgeDist < mortarWidth + bevelWidth) {
                // Stone Edge Bevel: Chipped rounded stone perimeter
                float bevelT = (edgeDist - mortarWidth) / bevelWidth;
                float smoothBevel = bevelT * bevelT * (3.0f - 2.0f * bevelT); // Smoothstep curve
                height = (0.22f + 0.16f) * (1.0f - smoothBevel) + height * smoothBevel;
                r *= (0.78f + 0.22f * smoothBevel);
                g *= (0.78f + 0.22f * smoothBevel);
                b *= (0.78f + 0.22f * smoothBevel);
                rough = 0.65f * (1.0f - smoothBevel) + rough * smoothBevel;
                cavityAO = 0.75f + 0.25f * smoothBevel;
            }

            // 6. Natural Moisture Retention in Deep Mortar Crevices (Subtle Wet Specular Glint)
            if (edgeDist < mortarWidth * 0.75f && height < 0.28f) {
                r *= 0.75f;
                g *= 0.75f;
                b *= 0.75f;
                rough = 0.12f; // Wet puddle glint in deep cracks
            }

            int idx = y * size + x;
            heightBuffer[idx] = height;
            roughnessBuffer[idx] = rough;

            int rgbaIdx = idx * 4;
            albedoBuffer[rgbaIdx + 0] = static_cast<uint8_t>(std::clamp(r * 255.0f, 0.0f, 255.0f));
            albedoBuffer[rgbaIdx + 1] = static_cast<uint8_t>(std::clamp(g * 255.0f, 0.0f, 255.0f));
            albedoBuffer[rgbaIdx + 2] = static_cast<uint8_t>(std::clamp(b * 255.0f, 0.0f, 255.0f));
            albedoBuffer[rgbaIdx + 3] = static_cast<uint8_t>(std::clamp(cavityAO * 255.0f, 0.0f, 255.0f));
        }
    }

    auto mat = std::make_unique<PBRMaterial>();
    mat->AlbedoMap = std::make_unique<Texture2D>();
    mat->AlbedoMap->LoadFromMemory(size, size, albedoBuffer.data());
    mat->NormalMap = Texture2D::CreateNormalAndRoughness(size, size, heightBuffer.data(), roughnessBuffer.data(), 3.6f);
    mat->Metallic = 0.0f;
    mat->Roughness = 0.48f;
    mat->AO = 0.95f;
    return mat;
}

// -----------------------------------------------------------------------------
// 2. AAA Ancient Cyber Gold Relic (Albedo + Embossed Runic Bevel Normal & SSR Mirror Roughness)
// -----------------------------------------------------------------------------
std::unique_ptr<PBRMaterial> PBRMaterial::CreateGoldRelic(int size) {
    std::vector<uint8_t> albedoBuffer(size * size * 4);
    std::vector<float> heightBuffer(size * size);
    std::vector<float> roughnessBuffer(size * size);

    float cx = size * 0.5f;
    float cy = size * 0.5f;

    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            float dx = x - cx;
            float dy = y - cy;
            float dist = std::sqrt(dx * dx + dy * dy);

            float metallicGrain = SmoothNoise(x * 0.08f, y * 0.08f) * 0.08f;
            float goldR = 1.0f;
            float goldG = 0.78f + metallicGrain * 0.5f;
            float goldB = 0.18f + metallicGrain * 0.3f;

            float height = 0.60f;
            float rough = 0.10f; // Ultra-glossy mirror gold!
            float cavityAO = 1.0f;

            int border = 20;
            bool isBorder = (x < border || x >= size - border || y < border || y >= size - border);
            bool isInnerBorder = (x == border || x == size - border - 1 || y == border || y == size - border - 1);

            float ring1 = std::abs(dist - size * 0.35f);
            float ring2 = std::abs(dist - size * 0.22f);

            int diag1 = std::abs((x - y) % (size / 4));
            int diag2 = std::abs((x + y) % (size / 4));
            bool isCircuit = (diag1 < 5 || diag2 < 5) && (dist > size * 0.15f && dist < size * 0.42f);
            bool isRuneRing = (ring1 < 3.5f || ring2 < 3.0f);

            float diamondDist = std::abs(dx) + std::abs(dy);
            bool isDiamondCore = (diamondDist < size * 0.08f);

            if (isDiamondCore) {
                goldR = 0.08f; goldG = 0.98f; goldB = 0.88f; // Glowing Cyan Gemstone Core
                height = 0.95f;
                rough = 0.04f; // Flawless crystalline reflection!
            } else if (isRuneRing || isCircuit) {
                goldR = 0.05f; goldG = 0.92f; goldB = 0.96f; // Glowing Neon Inlay
                height = 0.35f;
                rough = 0.25f;
                cavityAO = 0.65f;
            } else if (isBorder) {
                goldR = 0.72f; goldG = 0.52f; goldB = 0.16f;
                height = 0.80f;
                rough = 0.14f;
                if (isInnerBorder) {
                    height = 0.40f;
                    cavityAO = 0.35f;
                }
            }

            int idx = y * size + x;
            heightBuffer[idx] = height;
            roughnessBuffer[idx] = rough;

            int rgbaIdx = idx * 4;
            albedoBuffer[rgbaIdx + 0] = static_cast<uint8_t>(std::clamp(goldR * 255.0f, 0.0f, 255.0f));
            albedoBuffer[rgbaIdx + 1] = static_cast<uint8_t>(std::clamp(goldG * 255.0f, 0.0f, 255.0f));
            albedoBuffer[rgbaIdx + 2] = static_cast<uint8_t>(std::clamp(goldB * 255.0f, 0.0f, 255.0f));
            albedoBuffer[rgbaIdx + 3] = static_cast<uint8_t>(std::clamp(cavityAO * 255.0f, 0.0f, 255.0f));
        }
    }

    auto mat = std::make_unique<PBRMaterial>();
    mat->AlbedoMap = std::make_unique<Texture2D>();
    mat->AlbedoMap->LoadFromMemory(size, size, albedoBuffer.data());
    mat->NormalMap = Texture2D::CreateNormalAndRoughness(size, size, heightBuffer.data(), roughnessBuffer.data(), 5.0f);
    mat->Metallic = 0.96f;
    mat->Roughness = 0.12f;
    mat->AO = 1.0f;
    return mat;
}

// -----------------------------------------------------------------------------
// 3. AAA Greek/Roman Pentelic & Carrara Imperial Marble (Warm Ivory Albedo + Micro-Crystalline PBR Normal)
// -----------------------------------------------------------------------------
std::unique_ptr<PBRMaterial> PBRMaterial::CreateMarblePillar(int size) {
    std::vector<uint8_t> albedoBuffer(size * size * 4);
    std::vector<float> heightBuffer(size * size);
    std::vector<float> roughnessBuffer(size * size);

    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            float fx = static_cast<float>(x) / size;
            float fy = static_cast<float>(y) / size;

            // 1. Domain-Warped Metamorphic Veining (Geological Calcite Fractures)
            float qx = SmoothNoise(fx * 3.5f, fy * 3.5f);
            float qy = SmoothNoise(fx * 3.5f + 5.2f, fy * 3.5f + 1.3f);
            float rx = SmoothNoise((fx + 3.0f * qx) * 3.0f, (fy + 3.0f * qy) * 3.0f);
            float ry = SmoothNoise((fx + 3.0f * qx) * 3.0f + 1.7f, (fy + 3.0f * qy) * 3.0f + 9.2f);

            // Primary sinuous vein trunk (runs diagonally through the stone)
            float pCoord = (fx * 0.75f + fy * 0.70f) * 7.5f + (rx * 0.70f + ry * 0.40f) * 4.2f;
            float primaryLine = std::abs(std::sin(pCoord));
            float primaryVein = std::pow(std::clamp(1.0f - primaryLine, 0.0f, 1.0f), 10.0f); // Delicate hairline crack

            // Secondary branching tributary fractures
            float bCoord = (fx * 1.35f - fy * 0.80f) * 12.0f + (ry * 0.60f - rx * 0.40f) * 4.5f;
            float branchLine = std::abs(std::sin(bCoord));
            float branchVein = std::pow(std::clamp(1.0f - branchLine, 0.0f, 1.0f), 12.0f) * 0.50f;

            // Soft diffused mineral cloud around veins (warm amber & golden mineral oxidation)
            float mineralCloud = std::pow(std::clamp(1.0f - std::abs(std::sin(pCoord * 0.5f)), 0.0f, 1.0f), 2.8f) * 0.38f;

            // Micro-crystalline calcite grain (subtle quartz flecks)
            float microGrain = (SmoothNoise(x * 0.15f, y * 0.15f) + PseudoNoise(x, y) * 0.5f) * 0.025f;

            // 2. Authentic Mediterranean Sun-Drenched Palette (Warm Ivory / Pentelic Marble)
            // Base Calcitic Ivory Stone: Warm, rich, light cream (Never cold bluish-grey!)
            float baseR = 0.91f + microGrain;
            float baseG = 0.88f + microGrain * 0.90f;
            float baseB = 0.82f + microGrain * 0.75f;

            // Warm Golden-Amber Mineral Vein Palette
            float amberR = 0.68f, amberG = 0.56f, amberB = 0.42f;
            // Graphite/Silvery Vein Core
            float coreR = 0.52f, coreG = 0.48f, coreB = 0.44f;
            // Cloud Patina Wash
            float cloudR = 0.84f, cloudG = 0.80f, cloudB = 0.72f;

            float totalVein = std::clamp(primaryVein + branchVein, 0.0f, 1.0f);

            // Blend mineral clouds and veins
            float r = baseR * (1.0f - mineralCloud) + cloudR * mineralCloud;
            float g = baseG * (1.0f - mineralCloud) + cloudG * mineralCloud;
            float b = baseB * (1.0f - mineralCloud) + cloudB * mineralCloud;

            float veinCoreFactor = primaryVein / std::max(totalVein, 0.0001f);
            float veinR = amberR * (1.0f - veinCoreFactor * 0.45f) + coreR * (veinCoreFactor * 0.45f);
            float veinG = amberG * (1.0f - veinCoreFactor * 0.45f) + coreG * (veinCoreFactor * 0.45f);
            float veinB = amberB * (1.0f - veinCoreFactor * 0.45f) + coreB * (veinCoreFactor * 0.45f);

            r = r * (1.0f - totalVein) + veinR * totalVein;
            g = g * (1.0f - totalVein) + veinG * totalVein;
            b = b * (1.0f - totalVein) + veinB * totalVein;

            // 3. Height Map (Micro-Chisel Strike Texture & Vein Erosion Recess - NO fake 16-wave sine fluting!)
            float chisel = SmoothNoise(fx * 36.0f + fy * 6.0f, fy * 36.0f) * 0.022f;
            float microFacet = SmoothNoise(x * 0.08f, y * 0.08f) * 0.035f + PseudoNoise(x, y) * 0.012f;
            float veinRecess = (primaryVein * 0.06f + branchVein * 0.03f);
            float height = 0.50f + microFacet + chisel - veinRecess;

            // 4. PBR Roughness (Smooth Satin Imperial Sheen)
            // Polished base marble: ~0.30 satin sheen; porous veins: ~0.48; chisel pits: ~0.55
            float rough = 0.30f + totalVein * 0.18f + std::abs(chisel) * 3.5f + microGrain * 1.5f;
            rough = std::clamp(rough, 0.26f, 0.65f);

            // 5. Cavity Ambient Occlusion (Alpha channel)
            float cavityAO = std::clamp(1.0f - totalVein * 0.28f - std::abs(chisel) * 1.5f, 0.70f, 1.0f);

            int idx = y * size + x;
            heightBuffer[idx] = height;
            roughnessBuffer[idx] = rough;

            int rgbaIdx = idx * 4;
            albedoBuffer[rgbaIdx + 0] = static_cast<uint8_t>(std::clamp(r * 255.0f, 0.0f, 255.0f));
            albedoBuffer[rgbaIdx + 1] = static_cast<uint8_t>(std::clamp(g * 255.0f, 0.0f, 255.0f));
            albedoBuffer[rgbaIdx + 2] = static_cast<uint8_t>(std::clamp(b * 255.0f, 0.0f, 255.0f));
            albedoBuffer[rgbaIdx + 3] = static_cast<uint8_t>(std::clamp(cavityAO * 255.0f, 0.0f, 255.0f));
        }
    }

    auto mat = std::make_unique<PBRMaterial>();
    mat->AlbedoMap = std::make_unique<Texture2D>();
    mat->AlbedoMap->LoadFromMemory(size, size, albedoBuffer.data());
    mat->NormalMap = Texture2D::CreateNormalAndRoughness(size, size, heightBuffer.data(), roughnessBuffer.data(), 2.4f);
    mat->Metallic = 0.0f; // Dielectric non-metal
    mat->Roughness = 0.34f;
    mat->AO = 0.95f;
    return mat;
}

// -----------------------------------------------------------------------------
// 4. AAA Teak Wood Plank (Albedo + Natural Grain Bumps Normal Map)
// -----------------------------------------------------------------------------
std::unique_ptr<PBRMaterial> PBRMaterial::CreateWoodPlank(int size) {
    std::vector<uint8_t> albedoBuffer(size * size * 4);
    std::vector<float> heightBuffer(size * size);
    std::vector<float> roughnessBuffer(size * size);

    const int numPlanks = 6;
    const float plankHeight = static_cast<float>(size) / numPlanks;

    for (int y = 0; y < size; ++y) {
        int plankIdx = static_cast<int>(y / plankHeight);
        float localY = std::fmod(static_cast<float>(y), plankHeight);
        float distToSeam = std::min(localY, plankHeight - localY);
        float plankVariation = PseudoNoise(plankIdx, 12);

        for (int x = 0; x < size; ++x) {
            float fx = static_cast<float>(x);
            float fy = static_cast<float>(y);

            float grain = std::sin((fy * 0.15f) + std::sin(fx * 0.015f) * 12.0f + SmoothNoise(fx * 0.05f, fy * 0.05f) * 4.0f);
            grain = (grain + 1.0f) * 0.5f;

            float height = 0.65f + grain * 0.25f;
            float rough = 0.42f; // Satin lacquer
            float cavityAO = 1.0f;

            float baseR = 0.52f + plankVariation * 0.08f + grain * 0.12f;
            float baseG = 0.26f + plankVariation * 0.05f + grain * 0.08f;
            float baseB = 0.11f + plankVariation * 0.02f + grain * 0.04f;

            if (distToSeam < 2.5f) {
                float t = distToSeam / 2.5f;
                height = t * 0.25f; // Recessed plank seam
                baseR *= (0.3f + 0.7f * t);
                baseG *= (0.3f + 0.7f * t);
                baseB *= (0.3f + 0.7f * t);
                rough = 0.82f;
                cavityAO = 0.30f + 0.70f * t;
            }

            int idx = y * size + x;
            heightBuffer[idx] = height;
            roughnessBuffer[idx] = rough;

            int rgbaIdx = idx * 4;
            albedoBuffer[rgbaIdx + 0] = static_cast<uint8_t>(std::clamp(baseR * 255.0f, 0.0f, 255.0f));
            albedoBuffer[rgbaIdx + 1] = static_cast<uint8_t>(std::clamp(baseG * 255.0f, 0.0f, 255.0f));
            albedoBuffer[rgbaIdx + 2] = static_cast<uint8_t>(std::clamp(baseB * 255.0f, 0.0f, 255.0f));
            albedoBuffer[rgbaIdx + 3] = static_cast<uint8_t>(std::clamp(cavityAO * 255.0f, 0.0f, 255.0f));
        }
    }

    auto mat = std::make_unique<PBRMaterial>();
    mat->AlbedoMap = std::make_unique<Texture2D>();
    mat->AlbedoMap->LoadFromMemory(size, size, albedoBuffer.data());
    mat->NormalMap = Texture2D::CreateNormalAndRoughness(size, size, heightBuffer.data(), roughnessBuffer.data(), 3.5f);
    mat->Metallic = 0.0f;
    mat->Roughness = 0.45f;
    mat->AO = 0.88f;
    return mat;
}

} // namespace Hela
