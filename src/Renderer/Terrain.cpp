#include "Terrain.h"
#include <iostream>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <fstream>
#include <cstring>
#include "../Vendor/stb_image.h"

namespace Hela {

Terrain::Terrain() {
}

Terrain::~Terrain() {
    Destroy();
}

void Terrain::Destroy() {
    if (m_VAO) {
        glDeleteVertexArrays(1, &m_VAO);
        m_VAO = 0;
    }
    if (m_VBO) {
        glDeleteBuffers(1, &m_VBO);
        m_VBO = 0;
    }
    if (m_EBO) {
        glDeleteBuffers(1, &m_EBO);
        m_EBO = 0;
    }
    if (m_ShaderProgram) {
        glDeleteProgram(m_ShaderProgram);
        m_ShaderProgram = 0;
    }
    m_Initialized = false;
}

// =============================================================================
// Analytical Procedural Noise Generators (Cosine Hermite Octave FBM)
// =============================================================================
static float Hash2D(int x, int z, int seed) noexcept {
    // This classic integer hash relies on modulo-2^32 wraparound. Keep the
    // arithmetic unsigned so compilers with signed-overflow traps don't abort
    // while the terrain is generated during project launch.
    uint32_t n = static_cast<uint32_t>(x) + static_cast<uint32_t>(z) * 57u + static_cast<uint32_t>(seed) * 131u;
    n = (n << 13u) ^ n;
    const uint32_t hashed = n * (n * n * 15731u + 789221u) + 1376312589u;
    return 1.0f - static_cast<float>(hashed & 0x7fffffffu) / 1073741824.0f;
}

static float SmoothNoise2D(float x, float z, int seed) noexcept {
    int ix = static_cast<int>(std::floor(x));
    int iz = static_cast<int>(std::floor(z));
    float fx = x - static_cast<float>(ix);
    float fz = z - static_cast<float>(iz);

    // Smooth cubic Hermite interpolation curve
    float sx = fx * fx * (3.0f - 2.0f * fx);
    float sz = fz * fz * (3.0f - 2.0f * fz);

    float n00 = Hash2D(ix, iz, seed);
    float n10 = Hash2D(ix + 1, iz, seed);
    float n01 = Hash2D(ix, iz + 1, seed);
    float n11 = Hash2D(ix + 1, iz + 1, seed);

    float nx0 = n00 + sx * (n10 - n00);
    float nx1 = n01 + sx * (n11 - n01);

    return nx0 + sz * (nx1 - nx0);
}

float Terrain::PerlinFBM(float x, float z, int octaves, float persistence, float lacunarity) const noexcept {
    float total = 0.0f;
    float frequency = 1.0f;
    float amplitude = 1.0f;
    float maxVal = 0.0f;

    for (int i = 0; i < octaves; ++i) {
        total += SmoothNoise2D(x * frequency, z * frequency, 1000 + i * 37) * amplitude;
        maxVal += amplitude;
        amplitude *= persistence;
        frequency *= lacunarity;
    }

    return (total / maxVal) * 0.5f + 0.5f; // Normalized [0, 1]
}

// =============================================================================
// Terrain Mesh & Buffer Initialization
// =============================================================================
bool Terrain::Initialize(int resolution, float worldSize, float heightScale) {
    m_GridResolution = std::clamp(resolution, 32, 512);
    m_WorldWidth = worldSize;
    m_WorldDepth = worldSize;
    m_HeightScale = heightScale;

    BuildShaders();

    // Default: Generate Alpine Highlands Landscape
    GenerateAlpineHighlands(1337);

    m_Initialized = true;
    std::cout << "[HELA TERRAIN] Next-Gen 3D Heightmap Terrain System Initialized ("
              << m_GridResolution << "x" << m_GridResolution << " vertices, "
              << m_IndexCount / 3 << " triangles, " << m_WorldWidth << "x" << m_WorldDepth << "m)!" << std::endl;
    return true;
}

void Terrain::GenerateAlpineHighlands(int seed) {
    m_Heights.resize(m_GridResolution * m_GridResolution);

    float stepX = m_WorldWidth / static_cast<float>(m_GridResolution - 1);
    float stepZ = m_WorldDepth / static_cast<float>(m_GridResolution - 1);

    for (int z = 0; z < m_GridResolution; ++z) {
        for (int x = 0; x < m_GridResolution; ++x) {
            float worldX = (static_cast<float>(x) - static_cast<float>(m_GridResolution - 1) * 0.5f) * stepX;
            float worldZ = (static_cast<float>(z) - static_cast<float>(m_GridResolution - 1) * 0.5f) * stepZ;

            // Distance from center to create a natural central playable meadow valley
            float distFromCenter = std::sqrt(worldX * worldX + worldZ * worldZ);
            float valleyBlend = std::clamp((distFromCenter - 14.0f) / 45.0f, 0.0f, 1.0f);

            // Multi-frequency Fractal Mountain Ridge Elevation
            float baseMountains = PerlinFBM(worldX * 0.015f, worldZ * 0.015f, 5, 0.5f, 2.0f);
            float ridgeDetails  = PerlinFBM(worldX * 0.045f, worldZ * 0.045f, 4, 0.45f, 2.1f);
            float microRoughness= PerlinFBM(worldX * 0.120f, worldZ * 0.120f, 3, 0.35f, 2.2f);

            // Sharp mountain ridges: power curve
            float mountainProfile = std::pow(baseMountains, 1.7f);
            float finalElevation = (mountainProfile * 0.85f + ridgeDetails * 0.15f + microRoughness * 0.05f) * valleyBlend;

            // Flatten central building courtyard plateau
            if (distFromCenter < 12.0f) {
                finalElevation = 0.0f;
            }

            m_Heights[z * m_GridResolution + x] = finalElevation * m_HeightScale - 0.45f;
        }
    }

    BuildMesh();
}

void Terrain::GenerateRollingHills(int seed) {
    m_Heights.resize(m_GridResolution * m_GridResolution);

    float stepX = m_WorldWidth / static_cast<float>(m_GridResolution - 1);
    float stepZ = m_WorldDepth / static_cast<float>(m_GridResolution - 1);

    for (int z = 0; z < m_GridResolution; ++z) {
        for (int x = 0; x < m_GridResolution; ++x) {
            float worldX = (static_cast<float>(x) - static_cast<float>(m_GridResolution - 1) * 0.5f) * stepX;
            float worldZ = (static_cast<float>(z) - static_cast<float>(m_GridResolution - 1) * 0.5f) * stepZ;

            float hills = PerlinFBM(worldX * 0.025f, worldZ * 0.025f, 4, 0.5f, 2.0f);
            m_Heights[z * m_GridResolution + x] = (hills * 0.6f) * (m_HeightScale * 0.65f) - 0.45f;
        }
    }

    BuildMesh();
}

void Terrain::GenerateVolcanicValley(int seed) {
    m_Heights.resize(m_GridResolution * m_GridResolution);

    float stepX = m_WorldWidth / static_cast<float>(m_GridResolution - 1);
    float stepZ = m_WorldDepth / static_cast<float>(m_GridResolution - 1);

    for (int z = 0; z < m_GridResolution; ++z) {
        for (int x = 0; x < m_GridResolution; ++x) {
            float worldX = (static_cast<float>(x) - static_cast<float>(m_GridResolution - 1) * 0.5f) * stepX;
            float worldZ = (static_cast<float>(z) - static_cast<float>(m_GridResolution - 1) * 0.5f) * stepZ;

            float dist = std::sqrt(worldX * worldX + worldZ * worldZ);
            float rim = std::exp(-std::pow((dist - 35.0f) / 12.0f, 2.0f));
            float noise = PerlinFBM(worldX * 0.035f, worldZ * 0.035f, 4, 0.5f, 2.0f);

            m_Heights[z * m_GridResolution + x] = (rim * 1.2f + noise * 0.35f) * m_HeightScale - 0.45f;
        }
    }

    BuildMesh();
}

bool Terrain::LoadFromHeightmapImage(const std::string& imagePath, float heightScale) {
    int w, h, channels;
    unsigned char* data = stbi_load(imagePath.c_str(), &w, &h, &channels, 1);
    if (!data) {
        std::cerr << "[HELA TERRAIN ERROR] Failed to load heightmap image: " << imagePath << std::endl;
        return false;
    }

    m_Heights.resize(m_GridResolution * m_GridResolution);
    m_HeightScale = heightScale;

    for (int z = 0; z < m_GridResolution; ++z) {
        for (int x = 0; x < m_GridResolution; ++x) {
            int imgX = (x * (w - 1)) / (m_GridResolution - 1);
            int imgZ = (z * (h - 1)) / (m_GridResolution - 1);
            float val = static_cast<float>(data[imgZ * w + imgX]) / 255.0f;
            m_Heights[z * m_GridResolution + x] = val * m_HeightScale - 0.45f;
        }
    }

    stbi_image_free(data);
    BuildMesh();
    std::cout << "[HELA TERRAIN] Loaded custom heightmap: " << imagePath << std::endl;
    return true;
}

// =============================================================================
// Mesh Generation & GPU Upload
// =============================================================================
void Terrain::BuildMesh() {
    m_Vertices.clear();
    m_Indices.clear();

    m_Vertices.resize(m_GridResolution * m_GridResolution);

    float stepX = m_WorldWidth / static_cast<float>(m_GridResolution - 1);
    float stepZ = m_WorldDepth / static_cast<float>(m_GridResolution - 1);

    for (int z = 0; z < m_GridResolution; ++z) {
        for (int x = 0; x < m_GridResolution; ++x) {
            int idx = z * m_GridResolution + x;
            float worldX = (static_cast<float>(x) - static_cast<float>(m_GridResolution - 1) * 0.5f) * stepX;
            float worldZ = (static_cast<float>(z) - static_cast<float>(m_GridResolution - 1) * 0.5f) * stepZ;
            float height = m_Heights[idx];

            TerrainVertex& v = m_Vertices[idx];
            v.Position = Vec3(worldX, height, worldZ);
            v.TexCoord = Vec2(static_cast<float>(x) * 0.25f, static_cast<float>(z) * 0.25f);
        }
    }

    ComputeNormalsAndSplatWeights();

    // Generate Quads (2 Triangles per Grid Cell)
    for (int z = 0; z < m_GridResolution - 1; ++z) {
        for (int x = 0; x < m_GridResolution - 1; ++x) {
            unsigned int topLeft     = z * m_GridResolution + x;
            unsigned int topRight    = topLeft + 1;
            unsigned int bottomLeft  = (z + 1) * m_GridResolution + x;
            unsigned int bottomRight = bottomLeft + 1;

            // Triangle 1
            m_Indices.push_back(topLeft);
            m_Indices.push_back(bottomLeft);
            m_Indices.push_back(topRight);

            // Triangle 2
            m_Indices.push_back(topRight);
            m_Indices.push_back(bottomLeft);
            m_Indices.push_back(bottomRight);
        }
    }

    m_IndexCount = static_cast<unsigned int>(m_Indices.size());

    // GPU VAO / VBO Upload
    if (!m_VAO) glGenVertexArrays(1, &m_VAO);
    if (!m_VBO) glGenBuffers(1, &m_VBO);
    if (!m_EBO) glGenBuffers(1, &m_EBO);

    glBindVertexArray(m_VAO);

    glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
    glBufferData(GL_ARRAY_BUFFER, m_Vertices.size() * sizeof(TerrainVertex), m_Vertices.data(), GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_EBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, m_Indices.size() * sizeof(unsigned int), m_Indices.data(), GL_STATIC_DRAW);

    // Attribute 0: Position
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(TerrainVertex), (void*)offsetof(TerrainVertex, Position));

    // Attribute 1: Normal
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(TerrainVertex), (void*)offsetof(TerrainVertex, Normal));

    // Attribute 2: TexCoord
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(TerrainVertex), (void*)offsetof(TerrainVertex, TexCoord));

    // Attribute 3: Tangent
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(TerrainVertex), (void*)offsetof(TerrainVertex, Tangent));

    // Attribute 4: SplatWeights
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(TerrainVertex), (void*)offsetof(TerrainVertex, SplatWeights));

    glBindVertexArray(0);
}

void Terrain::ComputeNormalsAndSplatWeights() {
    m_AutomaticLayerWeights.resize(m_Vertices.size());
    float stepX = m_WorldWidth / static_cast<float>(m_GridResolution - 1);
    float stepZ = m_WorldDepth / static_cast<float>(m_GridResolution - 1);

    for (int z = 0; z < m_GridResolution; ++z) {
        for (int x = 0; x < m_GridResolution; ++x) {
            int idx = z * m_GridResolution + x;
            TerrainVertex& v = m_Vertices[idx];

            int leftIdx  = z * m_GridResolution + std::max(0, x - 1);
            int rightIdx = z * m_GridResolution + std::min(m_GridResolution - 1, x + 1);
            int downIdx  = std::max(0, z - 1) * m_GridResolution + x;
            int upIdx    = std::min(m_GridResolution - 1, z + 1) * m_GridResolution + x;

            float hL = m_Heights[leftIdx];
            float hR = m_Heights[rightIdx];
            float hD = m_Heights[downIdx];
            float hU = m_Heights[upIdx];

            // Finite difference analytical gradient
            Vec3 norm = Vec3(hL - hR, stepX * 2.0f, hD - hU).Normalized();
            v.Normal = norm;

            // Tangent along world X
            v.Tangent = Vec3(stepX * 2.0f, hR - hL, 0.0f).Normalized();

            // PBR Splat Weight Calculation based on Slope Angle & Elevation
            float slope = 1.0f - norm.y; // 0.0 = flat ground, 1.0 = 90-degree vertical wall
            float elevation = v.Position.y;

            float wGrass = 0.0f;
            float wDirt  = 0.0f;
            float wRock  = 0.0f;
            float wSnow  = 0.0f;

            if (slope > 0.42f) {
                // Steep cliffs & rock faces
                wRock = std::clamp((slope - 0.42f) / 0.25f, 0.0f, 1.0f);
            }

            if (elevation > m_HeightScale * 0.65f) {
                // High alpine snowy peaks
                wSnow = std::clamp((elevation - m_HeightScale * 0.65f) / (m_HeightScale * 0.25f), 0.0f, 1.0f);
            }

            if (elevation < 0.8f && slope < 0.25f) {
                // Low valley dirt paths
                wDirt = std::clamp(1.0f - elevation / 1.5f, 0.0f, 0.6f);
            }

            wGrass = std::clamp(1.0f - (wRock + wSnow + wDirt), 0.0f, 1.0f);

            // Normalize weights
            float sum = wGrass + wDirt + wRock + wSnow;
            if (sum > 1e-4f) {
                wGrass /= sum;
                wDirt  /= sum;
                wRock  /= sum;
                wSnow  /= sum;
            } else {
                wGrass = 1.0f;
            }

            v.SplatWeights = Vec4(wGrass, wDirt, wRock, wSnow);
            m_AutomaticLayerWeights[idx] = v.SplatWeights;
            if (m_PaintedLayerWeights.size() == m_Vertices.size() && m_PaintCoverage.size() == m_Vertices.size()) {
                const float coverage = std::clamp(m_PaintCoverage[idx], 0.0f, 1.0f);
                const Vec4 automatic = v.SplatWeights;
                const Vec4 painted = m_PaintedLayerWeights[idx];
                v.SplatWeights = Vec4(automatic.x * (1.0f - coverage) + painted.x * coverage,
                                      automatic.y * (1.0f - coverage) + painted.y * coverage,
                                      automatic.z * (1.0f - coverage) + painted.z * coverage,
                                      automatic.w * (1.0f - coverage) + painted.w * coverage);
            }
        }
    }
}

void Terrain::ApplyPaintedWeights(int minX, int maxX, int minZ, int maxZ) {
    if (m_Vertices.empty() || m_AutomaticLayerWeights.size() != m_Vertices.size()) return;
    minX = std::clamp(minX, 0, m_GridResolution - 1);
    maxX = std::clamp(maxX, 0, m_GridResolution - 1);
    minZ = std::clamp(minZ, 0, m_GridResolution - 1);
    maxZ = std::clamp(maxZ, 0, m_GridResolution - 1);
    for (int z = minZ; z <= maxZ; ++z) {
        for (int x = minX; x <= maxX; ++x) {
            const size_t index = static_cast<size_t>(z * m_GridResolution + x);
            const float coverage = m_PaintCoverage.size() == m_Vertices.size()
                ? std::clamp(m_PaintCoverage[index], 0.0f, 1.0f) : 0.0f;
            const Vec4 automatic = m_AutomaticLayerWeights[index];
            const Vec4 painted = m_PaintedLayerWeights.size() == m_Vertices.size()
                ? m_PaintedLayerWeights[index] : automatic;
            m_Vertices[index].SplatWeights = Vec4(automatic.x * (1.0f - coverage) + painted.x * coverage,
                                                  automatic.y * (1.0f - coverage) + painted.y * coverage,
                                                  automatic.z * (1.0f - coverage) + painted.z * coverage,
                                                  automatic.w * (1.0f - coverage) + painted.w * coverage);
        }
        if (m_VBO) {
            const size_t first = static_cast<size_t>(z * m_GridResolution + minX);
            const size_t count = static_cast<size_t>(maxX - minX + 1);
            glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
            glBufferSubData(GL_ARRAY_BUFFER, static_cast<GLintptr>(first * sizeof(TerrainVertex)),
                            static_cast<GLsizeiptr>(count * sizeof(TerrainVertex)), m_Vertices.data() + first);
        }
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

bool Terrain::PaintMaterialAt(float worldX, float worldZ, int layer, float radius, float strength,
                              float deltaTime, bool erase) {
    if (m_Heights.empty() || m_Vertices.empty() || layer < 0 || layer > 3 ||
        !std::isfinite(radius) || radius <= 0.0f || !std::isfinite(strength) ||
        !std::isfinite(deltaTime) || deltaTime <= 0.0f) return false;

    const float halfW = m_WorldWidth * 0.5f;
    const float halfD = m_WorldDepth * 0.5f;
    if (worldX < -halfW || worldX > halfW || worldZ < -halfD || worldZ > halfD) return false;

    if (m_PaintedLayerWeights.size() != m_Vertices.size()) {
        m_PaintedLayerWeights.assign(m_Vertices.size(), Vec4(0.0f, 0.0f, 0.0f, 0.0f));
        m_PaintCoverage.assign(m_Vertices.size(), 0.0f);
    }
    const float stepX = m_WorldWidth / static_cast<float>(m_GridResolution - 1);
    const float stepZ = m_WorldDepth / static_cast<float>(m_GridResolution - 1);
    const int minX = std::max(0, static_cast<int>(std::floor((worldX - radius + halfW) / stepX)));
    const int maxX = std::min(m_GridResolution - 1, static_cast<int>(std::ceil((worldX + radius + halfW) / stepX)));
    const int minZ = std::max(0, static_cast<int>(std::floor((worldZ - radius + halfD) / stepZ)));
    const int maxZ = std::min(m_GridResolution - 1, static_cast<int>(std::ceil((worldZ + radius + halfD) / stepZ)));
    bool changed = false;
    for (int z = minZ; z <= maxZ; ++z) {
        for (int x = minX; x <= maxX; ++x) {
            const float px = static_cast<float>(x) * stepX - halfW;
            const float pz = static_cast<float>(z) * stepZ - halfD;
            const float distance = std::sqrt((px - worldX) * (px - worldX) + (pz - worldZ) * (pz - worldZ));
            if (distance >= radius) continue;
            const float normalized = distance / radius;
            const float falloff = (1.0f - normalized) * (1.0f - normalized) * (3.0f - 2.0f * (1.0f - normalized));
            const float amount = std::clamp(strength * deltaTime * falloff, 0.0f, 1.0f);
            const size_t index = static_cast<size_t>(z * m_GridResolution + x);
            float& coverage = m_PaintCoverage[index];
            if (erase) {
                coverage *= 1.0f - amount;
            } else {
                const Vec4 automatic = m_AutomaticLayerWeights[index];
                if (coverage <= 1e-5f) {
                    m_PaintedLayerWeights[index] = automatic;
                    coverage = 1.0f;
                } else if (coverage < 1.0f) {
                    const Vec4 oldPaint = m_PaintedLayerWeights[index];
                    m_PaintedLayerWeights[index] = Vec4(automatic.x * (1.0f - coverage) + oldPaint.x * coverage,
                                                         automatic.y * (1.0f - coverage) + oldPaint.y * coverage,
                                                         automatic.z * (1.0f - coverage) + oldPaint.z * coverage,
                                                         automatic.w * (1.0f - coverage) + oldPaint.w * coverage);
                    coverage = 1.0f;
                }
                Vec4 target(0.0f, 0.0f, 0.0f, 0.0f);
                if (layer == 0) target.x = 1.0f;
                if (layer == 1) target.y = 1.0f;
                if (layer == 2) target.z = 1.0f;
                if (layer == 3) target.w = 1.0f;
                const Vec4 current = m_PaintedLayerWeights[index];
                m_PaintedLayerWeights[index] = Vec4(current.x * (1.0f - amount) + target.x * amount,
                                                     current.y * (1.0f - amount) + target.y * amount,
                                                     current.z * (1.0f - amount) + target.z * amount,
                                                     current.w * (1.0f - amount) + target.w * amount);
            }
            changed = true;
        }
    }
    if (changed) ApplyPaintedWeights(minX, maxX, minZ, maxZ);
    return changed;
}

void Terrain::ClearMaterialPaint() {
    m_PaintedLayerWeights.clear();
    m_PaintCoverage.clear();
    if (!m_Vertices.empty()) ApplyPaintedWeights(0, m_GridResolution - 1, 0, m_GridResolution - 1);
}

bool Terrain::SaveMaterialPaint(const std::string& path) const {
    if (path.empty() || m_Heights.empty()) return false;
    struct Header { char magic[8]; uint32_t resolution; float width; float depth; } header{{'H','E','L','A','P','A','I','N'},
        static_cast<uint32_t>(m_GridResolution), m_WorldWidth, m_WorldDepth};
    const size_t count = m_Heights.size();
    std::vector<Vec4> weights = m_PaintedLayerWeights;
    std::vector<float> coverage = m_PaintCoverage;
    if (weights.size() != count) weights.assign(count, Vec4(0, 0, 0, 0));
    if (coverage.size() != count) coverage.assign(count, 0.0f);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(reinterpret_cast<const char*>(&header), sizeof(header));
    out.write(reinterpret_cast<const char*>(weights.data()), static_cast<std::streamsize>(weights.size() * sizeof(Vec4)));
    out.write(reinterpret_cast<const char*>(coverage.data()), static_cast<std::streamsize>(coverage.size() * sizeof(float)));
    return static_cast<bool>(out);
}

bool Terrain::LoadMaterialPaint(const std::string& path) {
    if (path.empty() || m_Heights.empty()) return false;
    struct Header { char magic[8]; uint32_t resolution; float width; float depth; } header{};
    std::ifstream in(path, std::ios::binary);
    if (!in || !in.read(reinterpret_cast<char*>(&header), sizeof(header))) return false;
    if (std::memcmp(header.magic, "HELAPAIN", 8) != 0 || header.resolution != static_cast<uint32_t>(m_GridResolution) ||
        std::abs(header.width - m_WorldWidth) > 0.001f || std::abs(header.depth - m_WorldDepth) > 0.001f) return false;
    const size_t count = m_Heights.size();
    std::vector<Vec4> loadedWeights(count, Vec4(0, 0, 0, 0));
    std::vector<float> loadedCoverage(count, 0.0f);
    if (!in.read(reinterpret_cast<char*>(loadedWeights.data()), static_cast<std::streamsize>(count * sizeof(Vec4))) ||
        !in.read(reinterpret_cast<char*>(loadedCoverage.data()), static_cast<std::streamsize>(count * sizeof(float)))) return false;
    m_PaintedLayerWeights = std::move(loadedWeights);
    m_PaintCoverage = std::move(loadedCoverage);
    for (size_t i = 0; i < count; ++i) {
        m_PaintCoverage[i] = std::isfinite(m_PaintCoverage[i]) ? std::clamp(m_PaintCoverage[i], 0.0f, 1.0f) : 0.0f;
        Vec4& w = m_PaintedLayerWeights[i];
        w.x = std::isfinite(w.x) ? std::max(w.x, 0.0f) : 0.0f;
        w.y = std::isfinite(w.y) ? std::max(w.y, 0.0f) : 0.0f;
        w.z = std::isfinite(w.z) ? std::max(w.z, 0.0f) : 0.0f;
        w.w = std::isfinite(w.w) ? std::max(w.w, 0.0f) : 0.0f;
        const float sum = w.x + w.y + w.z + w.w;
        if (sum > 1e-6f) w = Vec4(w.x / sum, w.y / sum, w.z / sum, w.w / sum);
    }
    ApplyPaintedWeights(0, m_GridResolution - 1, 0, m_GridResolution - 1);
    return true;
}

// =============================================================================
// Continuous Elevation & Normal Queries (Bilinear Interpolation)
// =============================================================================
float Terrain::GetHeightAt(float worldX, float worldZ) const noexcept {
    if (m_Heights.empty()) return -0.45f;

    float halfW = m_WorldWidth * 0.5f;
    float halfD = m_WorldDepth * 0.5f;

    // Check if outside terrain bounds
    if (worldX < -halfW || worldX > halfW || worldZ < -halfD || worldZ > halfD) {
        return -0.45f; // Flat default ground level outside bounds
    }

    float normX = (worldX + halfW) / m_WorldWidth * static_cast<float>(m_GridResolution - 1);
    float normZ = (worldZ + halfD) / m_WorldDepth * static_cast<float>(m_GridResolution - 1);

    int ix = std::clamp(static_cast<int>(std::floor(normX)), 0, m_GridResolution - 2);
    int iz = std::clamp(static_cast<int>(std::floor(normZ)), 0, m_GridResolution - 2);

    float fx = normX - static_cast<float>(ix);
    float fz = normZ - static_cast<float>(iz);

    float h00 = m_Heights[iz * m_GridResolution + ix];
    float h10 = m_Heights[iz * m_GridResolution + (ix + 1)];
    float h01 = m_Heights[(iz + 1) * m_GridResolution + ix];
    float h11 = m_Heights[(iz + 1) * m_GridResolution + (ix + 1)];

    // Smooth Bilinear Quad Interpolation
    float h0 = h00 + fx * (h10 - h00);
    float h1 = h01 + fx * (h11 - h01);
    return h0 + fz * (h1 - h0);
}

Vec3 Terrain::GetNormalAt(float worldX, float worldZ) const noexcept {
    constexpr float eps = 0.25f;
    float hL = GetHeightAt(worldX - eps, worldZ);
    float hR = GetHeightAt(worldX + eps, worldZ);
    float hD = GetHeightAt(worldX, worldZ - eps);
    float hU = GetHeightAt(worldX, worldZ + eps);

    return Vec3(hL - hR, eps * 2.0f, hD - hU).Normalized();
}

bool Terrain::Raycast(const Ray& ray, float maxDist, Vec3& outHitPoint, Vec3& outNormal) const noexcept {
    float step = 0.25f;
    float t = 0.1f;

    while (t < maxDist) {
        Vec3 p = ray.Origin + ray.Direction * t;
        float h = GetHeightAt(p.x, p.z);
        if (p.y <= h) {
            // Binary search refinement
            float t0 = t - step;
            float t1 = t;
            for (int b = 0; b < 6; ++b) {
                float tm = (t0 + t1) * 0.5f;
                Vec3 pm = ray.Origin + ray.Direction * tm;
                if (pm.y <= GetHeightAt(pm.x, pm.z)) t1 = tm;
                else t0 = tm;
            }
            outHitPoint = ray.Origin + ray.Direction * t1;
            outNormal = GetNormalAt(outHitPoint.x, outHitPoint.z);
            return true;
        }
        t += step;
    }
    return false;
}

// =============================================================================
// Shaders & Rendering Pipeline
// =============================================================================
void Terrain::BuildShaders() {
    const char* vertexShaderSource = R"(
        #version 330 core
        layout (location = 0) in vec3 aPos;
        layout (location = 1) in vec3 aNormal;
        layout (location = 2) in vec2 aTexCoord;
        layout (location = 3) in vec3 aTangent;
        layout (location = 4) in vec4 aSplatWeights;

        out vec3 vFragPos;
        out vec3 vNormal;
        out vec2 vTexCoord;
        out vec4 vSplatWeights;
        out vec4 vFragPosLightSpaceNear;
        out vec4 vFragPosLightSpaceMid;
        out vec4 vFragPosLightSpaceFar;

        uniform mat4 u_Model;
        uniform mat4 u_View;
        uniform mat4 u_Projection;
        uniform mat4 u_LightSpaceMatrixNear;
        uniform mat4 u_LightSpaceMatrixMid;
        uniform mat4 u_LightSpaceMatrixFar;

        void main() {
            vec4 worldPos = u_Model * vec4(aPos, 1.0);
            vFragPos = worldPos.xyz;
            vNormal = mat3(transpose(inverse(u_Model))) * aNormal;
            vTexCoord = aTexCoord;
            vSplatWeights = aSplatWeights;

            vFragPosLightSpaceNear = u_LightSpaceMatrixNear * worldPos;
            vFragPosLightSpaceMid  = u_LightSpaceMatrixMid  * worldPos;
            vFragPosLightSpaceFar  = u_LightSpaceMatrixFar  * worldPos;

            gl_Position = u_Projection * u_View * worldPos;
        }
    )";

    const char* fragmentShaderSource = R"(
        #version 330 core
        in vec3 vFragPos;
        in vec3 vNormal;
        in vec2 vTexCoord;
        in vec4 vSplatWeights;
        in vec4 vFragPosLightSpaceNear;
        in vec4 vFragPosLightSpaceMid;
        in vec4 vFragPosLightSpaceFar;

        out vec4 FragColor;

        uniform vec3 u_ViewPos;
        uniform vec3 u_LightDir;
        uniform vec3 u_LightColor;
        uniform vec3 u_AmbientColor;

        uniform sampler2D u_ShadowMapNear;
        uniform sampler2D u_ShadowMapMid;
        uniform sampler2D u_ShadowMapFar;

        float CalculateShadow(vec4 fragPosLightSpace, sampler2D shadowMap, vec3 normal, vec3 lightDir) {
            vec3 projCoords = fragPosLightSpace.xyz / fragPosLightSpace.w;
            projCoords = projCoords * 0.5 + 0.5;
            if (projCoords.z > 1.0) return 0.0;

            float currentDepth = projCoords.z;
            float bias = max(0.003 * (1.0 - dot(normal, lightDir)), 0.0008);

            float shadow = 0.0;
            vec2 texelSize = 1.0 / vec2(textureSize(shadowMap, 0));
            for (int x = -1; x <= 1; ++x) {
                for (int y = -1; y <= 1; ++y) {
                    float pcfDepth = texture(shadowMap, projCoords.xy + vec2(x, y) * texelSize).r;
                    shadow += currentDepth - bias > pcfDepth ? 1.0 : 0.0;
                }
            }
            return shadow / 9.0;
        }

        void main() {
            vec3 N = normalize(vNormal);
            vec3 L = normalize(-u_LightDir);
            vec3 V = normalize(u_ViewPos - vFragPos);

            // Multi-Layer Procedural PBR Palettes
            vec3 colGrass = vec3(0.18, 0.42, 0.12); // Lush Highland Nordic Green
            vec3 colDirt  = vec3(0.36, 0.28, 0.20); // Earthy Peat & Path Dirt
            vec3 colRock  = vec3(0.32, 0.33, 0.35); // Weathered Granite Cliff
            vec3 colSnow  = vec3(0.92, 0.95, 0.98); // Alpine Glacial Snow

            // Micro-detail texture noise via UV harmonics
            float micro1 = sin(vTexCoord.x * 24.0) * cos(vTexCoord.y * 24.0) * 0.04;
            float micro2 = cos(vTexCoord.x * 48.0) * sin(vTexCoord.y * 48.0) * 0.03;
            colGrass += vec3(micro1, micro1 * 1.2, micro1 * 0.8);
            colRock  += vec3(micro2, micro2, micro2);

            vec3 albedo = colGrass * vSplatWeights.x +
                          colDirt  * vSplatWeights.y +
                          colRock  * vSplatWeights.z +
                          colSnow  * vSplatWeights.w;

            float roughness = 0.88 * vSplatWeights.x + 0.92 * vSplatWeights.y + 0.65 * vSplatWeights.z + 0.45 * vSplatWeights.w;

            // CSM 3 Cascades Selection
            float dist = length(u_ViewPos - vFragPos);
            float shadow = 0.0;
            if (dist < 14.0) {
                shadow = CalculateShadow(vFragPosLightSpaceNear, u_ShadowMapNear, N, L);
            } else if (dist < 38.0) {
                shadow = CalculateShadow(vFragPosLightSpaceMid, u_ShadowMapMid, N, L);
            } else {
                shadow = CalculateShadow(vFragPosLightSpaceFar, u_ShadowMapFar, N, L);
            }

            // Direct Lighting (Half-Lambert for organic ground lighting)
            float NdotL = max(dot(N, L), 0.0);
            float halfLambert = pow(NdotL * 0.65 + 0.35, 1.4);
            vec3 directDiff = albedo * u_LightColor * halfLambert * (1.0 - shadow * 0.85);

            // Specular highlight on rocks & snow
            vec3 H = normalize(L + V);
            float NdotH = max(dot(N, H), 0.0);
            float spec = pow(NdotH, (1.0 - roughness) * 64.0 + 4.0) * (1.0 - roughness) * 0.4;
            vec3 directSpec = u_LightColor * spec * (1.0 - shadow);

            // Ambient & Indirect Lighting
            vec3 ambient = albedo * u_AmbientColor * 1.15;

            vec3 finalColor = directDiff + directSpec + ambient;

            // Atmospheric Distance Fog
            float fogFactor = clamp((dist - 35.0) / 95.0, 0.0, 0.65);
            vec3 fogColor = vec3(0.55, 0.62, 0.72);
            finalColor = mix(finalColor, fogColor, fogFactor);

            FragColor = vec4(finalColor, 1.0);
        }
    )";

    unsigned int vs = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vs, 1, &vertexShaderSource, NULL);
    glCompileShader(vs);

    unsigned int fs = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fs, 1, &fragmentShaderSource, NULL);
    glCompileShader(fs);

    m_ShaderProgram = glCreateProgram();
    glAttachShader(m_ShaderProgram, vs);
    glAttachShader(m_ShaderProgram, fs);
    glLinkProgram(m_ShaderProgram);

    glDeleteShader(vs);
    glDeleteShader(fs);

    m_LocModel              = glGetUniformLocation(m_ShaderProgram, "u_Model");
    m_LocView               = glGetUniformLocation(m_ShaderProgram, "u_View");
    m_LocProjection         = glGetUniformLocation(m_ShaderProgram, "u_Projection");
    m_LocViewPos            = glGetUniformLocation(m_ShaderProgram, "u_ViewPos");
    m_LocLightDir           = glGetUniformLocation(m_ShaderProgram, "u_LightDir");
    m_LocLightColor         = glGetUniformLocation(m_ShaderProgram, "u_LightColor");
    m_LocAmbientColor       = glGetUniformLocation(m_ShaderProgram, "u_AmbientColor");
    m_LocShadowMapNear      = glGetUniformLocation(m_ShaderProgram, "u_ShadowMapNear");
    m_LocShadowMapMid       = glGetUniformLocation(m_ShaderProgram, "u_ShadowMapMid");
    m_LocShadowMapFar       = glGetUniformLocation(m_ShaderProgram, "u_ShadowMapFar");
    m_LocLightMatrixNear    = glGetUniformLocation(m_ShaderProgram, "u_LightSpaceMatrixNear");
    m_LocLightMatrixMid     = glGetUniformLocation(m_ShaderProgram, "u_LightSpaceMatrixMid");
    m_LocLightMatrixFar     = glGetUniformLocation(m_ShaderProgram, "u_LightSpaceMatrixFar");
}

void Terrain::Render(const Camera3D& camera, const Mat4& projection,
                     const Mat4& lightNear, const Mat4& lightMid, const Mat4& lightFar,
                     unsigned int shadowNear, unsigned int shadowMid, unsigned int shadowFar,
                     const Vec3& lightDir, const Vec3& lightColor, const Vec3& ambientColor) {
    if (!m_Initialized || !m_VAO || m_IndexCount == 0) return;

    glUseProgram(m_ShaderProgram);

    Mat4 model = Mat4::Identity();
    glUniformMatrix4fv(m_LocModel, 1, GL_FALSE, model.m);
    glUniformMatrix4fv(m_LocView, 1, GL_FALSE, camera.GetViewMatrix().m);
    glUniformMatrix4fv(m_LocProjection, 1, GL_FALSE, projection.m);

    Vec3 viewPos = camera.GetPosition();
    glUniform3f(m_LocViewPos, viewPos.x, viewPos.y, viewPos.z);
    glUniform3f(m_LocLightDir, lightDir.x, lightDir.y, lightDir.z);
    glUniform3f(m_LocLightColor, lightColor.x, lightColor.y, lightColor.z);
    glUniform3f(m_LocAmbientColor, ambientColor.x, ambientColor.y, ambientColor.z);

    glUniformMatrix4fv(m_LocLightMatrixNear, 1, GL_FALSE, lightNear.m);
    glUniformMatrix4fv(m_LocLightMatrixMid,  1, GL_FALSE, lightMid.m);
    glUniformMatrix4fv(m_LocLightMatrixFar,  1, GL_FALSE, lightFar.m);

    // Bind CSM Shadow Maps
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, shadowNear);
    glUniform1i(m_LocShadowMapNear, 3);

    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, shadowMid);
    glUniform1i(m_LocShadowMapMid, 4);

    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_2D, shadowFar);
    glUniform1i(m_LocShadowMapFar, 5);

    glBindVertexArray(m_VAO);
    glDrawElements(GL_TRIANGLES, m_IndexCount, GL_UNSIGNED_INT, 0);
    glBindVertexArray(0);
}

void Terrain::RenderShadowPass(unsigned int shadowShader, int locModel, const Camera3D& camera) {
    if (!m_Initialized || !m_VAO || m_IndexCount == 0) return;

    Mat4 model = Mat4::Identity();
    glUniformMatrix4fv(locModel, 1, GL_FALSE, model.m);

    glBindVertexArray(m_VAO);
    glDrawElements(GL_TRIANGLES, m_IndexCount, GL_UNSIGNED_INT, 0);
    glBindVertexArray(0);
}

} // namespace Hela
