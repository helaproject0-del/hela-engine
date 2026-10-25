#include "Texture.h"
#include <glad/glad.h>
#include <vector>
#include <cmath>
#include <algorithm>
#include <random>

namespace Hela {

Texture2D::~Texture2D() {
    if (m_RendererID != 0) {
        glDeleteTextures(1, &m_RendererID);
        m_RendererID = 0;
    }
}

Texture2D::Texture2D(Texture2D&& other) noexcept
    : m_RendererID(other.m_RendererID), m_Width(other.m_Width), m_Height(other.m_Height) {
    other.m_RendererID = 0;
    other.m_Width = 0;
    other.m_Height = 0;
}

Texture2D& Texture2D::operator=(Texture2D&& other) noexcept {
    if (this != &other) {
        if (m_RendererID != 0) {
            glDeleteTextures(1, &m_RendererID);
        }
        m_RendererID = other.m_RendererID;
        m_Width = other.m_Width;
        m_Height = other.m_Height;

        other.m_RendererID = 0;
        other.m_Width = 0;
        other.m_Height = 0;
    }
    return *this;
}

bool Texture2D::LoadFromMemory(int width, int height, const uint8_t* rgbaData) {
    if (m_RendererID != 0) {
        glDeleteTextures(1, &m_RendererID);
        m_RendererID = 0;
    }

    m_Width = width;
    m_Height = height;

    glGenTextures(1, &m_RendererID);
    glBindTexture(GL_TEXTURE_2D, m_RendererID);

    // Texture Parameters for photorealistic sampling
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m_Width, m_Height, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgbaData);
    glGenerateMipmap(GL_TEXTURE_2D);

    glBindTexture(GL_TEXTURE_2D, 0);
    return true;
}

void Texture2D::Bind(unsigned int slot) const {
    glActiveTexture(GL_TEXTURE0 + slot);
    glBindTexture(GL_TEXTURE_2D, m_RendererID);
}

void Texture2D::Unbind() const {
    glBindTexture(GL_TEXTURE_2D, 0);
}

// Simple pseudo-random hash for procedural noise (using uint32_t to guarantee well-defined wrapping)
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

    // Smoothstep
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

// 1. Procedural Stone Cobblestone / Flagstone Floor
std::unique_ptr<Texture2D> Texture2D::CreateStoneFloor(int size) {
    std::vector<uint8_t> buffer(size * size * 4);

    const int numCols = 8;
    const int numRows = 8;
    const float tileW = static_cast<float>(size) / numCols;
    const float tileH = static_cast<float>(size) / numRows;

    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            int row = static_cast<int>(y / tileH);
            float xOffset = (row % 2 == 1) ? (tileW * 0.5f) : 0.0f;
            float adjX = std::fmod(x + xOffset, static_cast<float>(size));
            int col = static_cast<int>(adjX / tileW);

            float localX = std::fmod(adjX, tileW);
            float localY = std::fmod(static_cast<float>(y), tileH);

            // Mortar seam calculation
            float distToEdgeX = std::min(localX, tileW - localX);
            float distToEdgeY = std::min(localY, tileH - localY);
            float distToEdge = std::min(distToEdgeX, distToEdgeY);

            // Stone base color variation per slab
            float slabSeed = PseudoNoise(col, row);
            float stoneBase = 0.55f + slabSeed * 0.15f; // grey slate variation

            // Micro-noise for rough rock grain
            float grain = SmoothNoise(x * 0.2f, y * 0.2f) * 0.12f;
            float fineGrain = PseudoNoise(x, y) * 0.06f;

            float r = (stoneBase + grain + fineGrain) * 0.95f;
            float g = (stoneBase + grain + fineGrain) * 0.92f;
            float b = (stoneBase + grain + fineGrain) * 0.88f;

            // Bevel and Mortar
            float mortarWidth = 3.5f;
            if (distToEdge < mortarWidth) {
                float t = distToEdge / mortarWidth;
                float mortarDarkness = 0.22f + PseudoNoise(x * 2, y * 2) * 0.05f;
                r = r * t + mortarDarkness * (1.0f - t);
                g = g * t + (mortarDarkness * 0.95f) * (1.0f - t);
                b = b * t + (mortarDarkness * 0.90f) * (1.0f - t);
            } else if (distToEdge < mortarWidth + 4.0f) {
                // Stone edge bevel highlight
                float bevel = (distToEdge - mortarWidth) / 4.0f;
                r *= (0.85f + 0.15f * bevel);
                g *= (0.85f + 0.15f * bevel);
                b *= (0.85f + 0.15f * bevel);
            }

            int index = (y * size + x) * 4;
            buffer[index + 0] = static_cast<uint8_t>(std::clamp(r * 255.0f, 0.0f, 255.0f));
            buffer[index + 1] = static_cast<uint8_t>(std::clamp(g * 255.0f, 0.0f, 255.0f));
            buffer[index + 2] = static_cast<uint8_t>(std::clamp(b * 255.0f, 0.0f, 255.0f));
            buffer[index + 3] = 255;
        }
    }

    auto tex = std::make_unique<Texture2D>();
    tex->LoadFromMemory(size, size, buffer.data());
    return tex;
}

// 2. Procedural Ancient Gold Relic (With Cyber/Runic Engravings)
std::unique_ptr<Texture2D> Texture2D::CreateGoldRelic(int size) {
    std::vector<uint8_t> buffer(size * size * 4);

    float cx = size * 0.5f;
    float cy = size * 0.5f;

    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            float dx = x - cx;
            float dy = y - cy;
            float dist = std::sqrt(dx * dx + dy * dy);

            // Rich Gold Base Material
            float metallicGrain = SmoothNoise(x * 0.08f, y * 0.08f) * 0.08f;
            float goldR = 0.95f + metallicGrain;
            float goldG = 0.78f + metallicGrain * 0.8f;
            float goldB = 0.22f + metallicGrain * 0.4f;

            // Border Trim
            int border = 18;
            bool isBorder = (x < border || x >= size - border || y < border || y >= size - border);
            bool isInnerBorder = (x == border || x == size - border - 1 || y == border || y == size - border - 1);

            // Relic concentric runic rings
            float ring1 = std::abs(dist - size * 0.35f);
            float ring2 = std::abs(dist - size * 0.22f);
            float ring3 = std::abs(dist - size * 0.10f);

            // Cyber diagonal circuit traces
            int diag1 = std::abs((x - y) % (size / 4));
            int diag2 = std::abs((x + y) % (size / 4));
            bool isCircuit = (diag1 < 4 || diag2 < 4) && (dist > size * 0.15f && dist < size * 0.42f);

            bool isRuneRing = (ring1 < 3.0f || ring2 < 2.5f || ring3 < 2.0f);

            // Relic Center Diamond Core
            float diamondDist = std::abs(dx) + std::abs(dy);
            bool isDiamondCore = (diamondDist < size * 0.08f);

            if (isDiamondCore) {
                // Glowing Cyber Emerald / Cyan Core
                goldR = 0.1f;
                goldG = 0.95f;
                goldB = 0.85f;
            } else if (isRuneRing || isCircuit) {
                // Glowing Cyber Energy Carvings
                goldR = 0.05f;
                goldG = 0.88f;
                goldB = 0.92f;
            } else if (isBorder) {
                // Dark Bronze/Dark Gold Chiseled Border
                goldR = 0.65f + metallicGrain * 0.5f;
                goldG = 0.48f + metallicGrain * 0.4f;
                goldB = 0.15f + metallicGrain * 0.2f;
                if (isInnerBorder) {
                    goldR *= 0.4f;
                    goldG *= 0.4f;
                    goldB *= 0.4f;
                }
            }

            int index = (y * size + x) * 4;
            buffer[index + 0] = static_cast<uint8_t>(std::clamp(goldR * 255.0f, 0.0f, 255.0f));
            buffer[index + 1] = static_cast<uint8_t>(std::clamp(goldG * 255.0f, 0.0f, 255.0f));
            buffer[index + 2] = static_cast<uint8_t>(std::clamp(goldB * 255.0f, 0.0f, 255.0f));
            buffer[index + 3] = 255;
        }
    }

    auto tex = std::make_unique<Texture2D>();
    tex->LoadFromMemory(size, size, buffer.data());
    return tex;
}

// 3. Procedural Marble & Dark Granite Pillar
std::unique_ptr<Texture2D> Texture2D::CreateMarblePillar(int size) {
    std::vector<uint8_t> buffer(size * size * 4);

    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            // Turbulence-based marble veining equation:
            // v = sin(x * freq + turbulence * mult)
            float fx = static_cast<float>(x) / size;
            float fy = static_cast<float>(y) / size;

            float turb = Turbulence(fx * 4.0f, fy * 4.0f, 5);
            float vein = std::sin(fx * 12.0f + turb * 8.0f);
            vein = (vein + 1.0f) * 0.5f; // Normalize 0 to 1

            // Sharpen the veins like real polished stone
            vein = std::pow(vein, 1.8f);

            // Pillar vertical fluting shadow
            float flute = std::sin(fx * 3.14159f * 16.0f);
            float fluteShading = 0.90f + 0.10f * flute;

            // Base Dark Slate / Obsidian Granite with white/cyan veins
            float baseR = 0.20f + 0.55f * vein;
            float baseG = 0.22f + 0.58f * vein;
            float baseB = 0.28f + 0.65f * vein;

            float r = baseR * fluteShading;
            float g = baseG * fluteShading;
            float b = baseB * fluteShading;

            int index = (y * size + x) * 4;
            buffer[index + 0] = static_cast<uint8_t>(std::clamp(r * 255.0f, 0.0f, 255.0f));
            buffer[index + 1] = static_cast<uint8_t>(std::clamp(g * 255.0f, 0.0f, 255.0f));
            buffer[index + 2] = static_cast<uint8_t>(std::clamp(b * 255.0f, 0.0f, 255.0f));
            buffer[index + 3] = 255;
        }
    }

    auto tex = std::make_unique<Texture2D>();
    tex->LoadFromMemory(size, size, buffer.data());
    return tex;
}

// 4. Procedural Wood Plank Material
std::unique_ptr<Texture2D> Texture2D::CreateWoodPlank(int size) {
    std::vector<uint8_t> buffer(size * size * 4);

    const int numPlanks = 6;
    const float plankHeight = static_cast<float>(size) / numPlanks;

    for (int y = 0; y < size; ++y) {
        int plankIdx = static_cast<int>(y / plankHeight);
        float localY = std::fmod(static_cast<float>(y), plankHeight);
        float distToSeam = std::min(localY, plankHeight - localY);

        // Wood grain rings
        float plankVariation = PseudoNoise(plankIdx, 12);
        for (int x = 0; x < size; ++x) {
            float fx = static_cast<float>(x);
            float fy = static_cast<float>(y);

            float grain = std::sin((fy * 0.15f) + std::sin(fx * 0.015f) * 12.0f + SmoothNoise(fx * 0.05f, fy * 0.05f) * 4.0f);
            grain = (grain + 1.0f) * 0.5f;

            // Rich Teak/Mahogany Wood tone
            float baseR = 0.55f + plankVariation * 0.08f + grain * 0.12f;
            float baseG = 0.28f + plankVariation * 0.05f + grain * 0.08f;
            float baseB = 0.12f + plankVariation * 0.02f + grain * 0.04f;

            // Dark seam between planks
            if (distToSeam < 2.0f) {
                float t = distToSeam / 2.0f;
                baseR *= (0.3f + 0.7f * t);
                baseG *= (0.3f + 0.7f * t);
                baseB *= (0.3f + 0.7f * t);
            }

            int index = (y * size + x) * 4;
            buffer[index + 0] = static_cast<uint8_t>(std::clamp(baseR * 255.0f, 0.0f, 255.0f));
            buffer[index + 1] = static_cast<uint8_t>(std::clamp(baseG * 255.0f, 0.0f, 255.0f));
            buffer[index + 2] = static_cast<uint8_t>(std::clamp(baseB * 255.0f, 0.0f, 255.0f));
            buffer[index + 3] = 255;
        }
    }

    auto tex = std::make_unique<Texture2D>();
    tex->LoadFromMemory(size, size, buffer.data());
    return tex;
}

} // namespace Hela
