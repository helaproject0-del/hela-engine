#include "Texture.h"
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include "../RHI/RHIManager.h"
#include <vector>
#include <cmath>
#include <algorithm>
#include <unordered_map>
#include <iostream>

#define STB_IMAGE_IMPLEMENTATION
#include "../Vendor/stb_image.h"

namespace Hela {

static std::unordered_map<std::string, std::shared_ptr<Texture2D>> s_TextureCache;
static std::shared_ptr<Texture2D> s_DefaultWhite;
static std::shared_ptr<Texture2D> s_DefaultFlatNormal;

static uintptr_t CreateImGuiTexture(int width, int height, const uint8_t* rgbaPixels, bool sRGB) {
    if (Hela::RHI::RHIManager::Get().GetActiveAPI() == Hela::RHI::GraphicsAPI::DirectX12) {
        return Hela::RHI::RHIManager::Get().CreateUITexture(width, height, rgbaPixels, sRGB);
    }
    return 0;
}

uintptr_t Texture2D::GetImGuiTextureHandle() const noexcept {
    if (Hela::RHI::RHIManager::Get().GetActiveAPI() == Hela::RHI::GraphicsAPI::DirectX12) {
        if (m_ImGuiTextureHandle != 0) return m_ImGuiTextureHandle;
    }
    return static_cast<uintptr_t>(m_RendererID);
}

bool Texture2D::LoadFromFile(const std::string& filepath, bool sRGB) {
    int w, h, channels;
    stbi_set_flip_vertically_on_load(0);
    unsigned char* data = stbi_load(filepath.c_str(), &w, &h, &channels, 4);
    if (!data) {
        return false;
    }

    bool success = LoadFromMemory(w, h, data, sRGB);
    if (success) m_ImGuiTextureHandle = CreateImGuiTexture(w, h, data, sRGB);
    stbi_image_free(data);
    return success;
}

bool Texture2D::LoadFromMemoryEncoded(const uint8_t* encodedData, size_t length, bool flipVertically, bool sRGB) {
    if (!encodedData || length == 0) return false;
    int w, h, channels;
    stbi_set_flip_vertically_on_load(flipVertically ? 1 : 0);
    unsigned char* data = stbi_load_from_memory(encodedData, static_cast<int>(length), &w, &h, &channels, 4);
    if (!data) return false;

    bool success = LoadFromMemory(w, h, data, sRGB);
    if (success) m_ImGuiTextureHandle = CreateImGuiTexture(w, h, data, sRGB);
    stbi_image_free(data);
    return success;
}

std::shared_ptr<Texture2D> Texture2D::GetOrLoad(const std::string& filepath, bool sRGB) {
    if (filepath.empty()) return nullptr;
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
    const bool aoMatch = aoData && wA == w && hA == h;
    const bool roughMatch = roughData && wR == w && hR == h;
    const bool metalMatch = metalData && wM == w && hM == h;

    for (size_t i = 0; i < pixelCount; ++i) {
        rgba[i * 4 + 0] = aoMatch ? aoData[i] : 255;
        rgba[i * 4 + 1] = roughMatch ? roughData[i] : 140;
        rgba[i * 4 + 2] = metalMatch ? metalData[i] : 0;
        rgba[i * 4 + 3] = 255;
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
        if (!texture || texture->m_RendererID == 0) return;
        if (glDeleteTextures != nullptr && glfwGetCurrentContext() != nullptr) {
            glDeleteTextures(1, &texture->m_RendererID);
        }
        texture->m_RendererID = 0;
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

std::shared_ptr<Texture2D> Texture2D::GetDefaultFlatNormal() {
    if (!s_DefaultFlatNormal) {
        s_DefaultFlatNormal = std::make_shared<Texture2D>();
        uint8_t flatNormal[4] = {128, 128, 255, 255};
        s_DefaultFlatNormal->LoadFromMemory(1, 1, flatNormal);
    }
    return s_DefaultFlatNormal;
}

Texture2D::~Texture2D() {
    if (m_RendererID != 0) {
        if (glDeleteTextures != nullptr && glfwGetCurrentContext() != nullptr) {
            glDeleteTextures(1, &m_RendererID);
        }
        m_RendererID = 0;
    }
}

Texture2D::Texture2D(Texture2D&& other) noexcept
    : m_RendererID(other.m_RendererID), m_ImGuiTextureHandle(other.m_ImGuiTextureHandle),
      m_Width(other.m_Width), m_Height(other.m_Height) {
    other.m_RendererID = 0;
    other.m_ImGuiTextureHandle = 0;
    other.m_Width = 0;
    other.m_Height = 0;
}

Texture2D& Texture2D::operator=(Texture2D&& other) noexcept {
    if (this != &other) {
        if (m_RendererID != 0) {
            if (glDeleteTextures != nullptr && glfwGetCurrentContext() != nullptr) {
                glDeleteTextures(1, &m_RendererID);
            }
        }
        m_RendererID = other.m_RendererID;
        m_ImGuiTextureHandle = other.m_ImGuiTextureHandle;
        m_Width = other.m_Width;
        m_Height = other.m_Height;

        other.m_RendererID = 0;
        other.m_ImGuiTextureHandle = 0;
        other.m_Width = 0;
        other.m_Height = 0;
    }
    return *this;
}

bool Texture2D::LoadFromMemory(int width, int height, const uint8_t* rgbaData, bool sRGB) {
    m_ImGuiTextureHandle = 0;
    if (m_RendererID != 0) {
        if (glDeleteTextures != nullptr && glfwGetCurrentContext() != nullptr) {
            glDeleteTextures(1, &m_RendererID);
        }
        m_RendererID = 0;
    }

    m_Width = width;
    m_Height = height;

    if (glGenTextures == nullptr) {
        m_RendererID = 1;
        return true;
    }

    glGenTextures(1, &m_RendererID);
    glBindTexture(GL_TEXTURE_2D, m_RendererID);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    // Negative LOD bias keeps textures pin-sharp at distance without blurry early mip transitions!
    glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_LOD_BIAS, -0.65f);

    GLenum internalFormat = sRGB ? GL_SRGB8_ALPHA8 : GL_RGBA8;
    glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, m_Width, m_Height, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgbaData);
    glGenerateMipmap(GL_TEXTURE_2D);

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif
#ifndef GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif
    float maxAniso = 0.0f;
    glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maxAniso);
    if (maxAniso > 0.0f) {
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, std::min(maxAniso, 16.0f));
    }

    glBindTexture(GL_TEXTURE_2D, 0);
    return true;
}

void Texture2D::Bind(unsigned int slot) const {
    if (glBindTexture == nullptr || glActiveTexture == nullptr) return;
    glActiveTexture(GL_TEXTURE0 + slot);
    glBindTexture(GL_TEXTURE_2D, m_RendererID);
}

void Texture2D::Unbind() const {
    if (glBindTexture == nullptr) return;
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
