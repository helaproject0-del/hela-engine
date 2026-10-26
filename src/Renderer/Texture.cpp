#include "Texture.h"
#include <glad/glad.h>
#include <vector>
#include <cmath>
#include <algorithm>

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
// 1. AAA Stone Flagstone Cobblestone with Rainwater Puddles & Screen-Space Reflections
// -----------------------------------------------------------------------------
std::unique_ptr<PBRMaterial> PBRMaterial::CreateStoneFloor(int size) {
    std::vector<uint8_t> albedoBuffer(size * size * 4);
    std::vector<float> heightBuffer(size * size);
    std::vector<float> roughnessBuffer(size * size);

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

            float distToEdgeX = std::min(localX, tileW - localX);
            float distToEdgeY = std::min(localY, tileH - localY);
            float distToEdge = std::min(distToEdgeX, distToEdgeY);

            float slabSeed = PseudoNoise(col, row);
            float stoneBase = 0.52f + slabSeed * 0.14f;

            float grain = SmoothNoise(x * 0.18f, y * 0.18f) * 0.12f;
            float fineGrain = PseudoNoise(x, y) * 0.05f;

            float r = (stoneBase + grain + fineGrain) * 0.94f;
            float g = (stoneBase + grain + fineGrain) * 0.92f;
            float b = (stoneBase + grain + fineGrain) * 0.88f;

            float height = 0.75f + grain * 0.5f;
            float rough = 0.76f; // Dry weathered stone
            float cavityAO = 1.0f;

            float mortarWidth = 4.0f;
            if (distToEdge < mortarWidth) {
                float t = distToEdge / mortarWidth;
                height = t * 0.35f; // Deep recessed mortar channel
                float mortarDark = 0.16f;
                r = r * t + mortarDark * (1.0f - t);
                g = g * t + mortarDark * (1.0f - t);
                b = b * t + mortarDark * (1.0f - t);
                rough = 0.85f;
                cavityAO = 0.20f + 0.80f * t;
            } else if (distToEdge < mortarWidth + 5.0f) {
                // Stone edge bevel
                float bevel = (distToEdge - mortarWidth) / 5.0f;
                height = 0.35f + bevel * 0.40f;
                r *= (0.80f + 0.20f * bevel);
                g *= (0.80f + 0.20f * bevel);
                b *= (0.80f + 0.20f * bevel);
                cavityAO = 0.80f + 0.20f * bevel;
            }

            // Photorealistic Rainwater Puddle Simulation (Wet reflections for SSR!)
            float puddleNoise = SmoothNoise(x * 0.010f, y * 0.010f) + SmoothNoise(x * 0.030f, y * 0.030f) * 0.35f;
            if (puddleNoise < 0.42f) {
                float puddle = std::clamp((0.42f - puddleNoise) * 5.0f, 0.0f, 1.0f);
                // Water darkens porous stone (wet saturation)
                r *= (1.0f - puddle * 0.48f);
                g *= (1.0f - puddle * 0.48f);
                b *= (1.0f - puddle * 0.42f);

                // Water flattens the surface into a mirror-like plane
                height = height * (1.0f - puddle) + 0.40f * puddle;

                // Wet liquid puddle roughness drops to 0.05 (mirror reflection!)
                rough = rough * (1.0f - puddle) + 0.05f * puddle;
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
    mat->NormalMap = Texture2D::CreateNormalAndRoughness(size, size, heightBuffer.data(), roughnessBuffer.data(), 4.2f);
    mat->Metallic = 0.0f;
    mat->Roughness = 0.74f;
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
