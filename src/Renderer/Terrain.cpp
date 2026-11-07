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

    // Load realistic multi-layer PBR textures by default so layer painting works immediately
    ApplyWildernessPreset();

    BuildShaders();

    // Default: Generate Alpine Highlands Landscape
    GenerateAlpineHighlands(1337);

    m_Initialized = true;
    std::cout << "[HELA TERRAIN] Next-Gen 3D Heightmap Terrain System Initialized ("
              << m_GridResolution << "x" << m_GridResolution << " vertices, "
              << m_IndexCount / 3 << " triangles, " << m_WorldWidth << "x" << m_WorldDepth << "m)!" << std::endl;
    return true;
}

void Terrain::SetHeightSamples(std::vector<float> heights, int resolution, float worldSize, float heightScale) {
    if (heights.empty()) return;
    m_GridResolution = std::clamp(resolution, 32, 512);
    const size_t expected = static_cast<size_t>(m_GridResolution) * static_cast<size_t>(m_GridResolution);
    if (heights.size() != expected) {
        std::cerr << "[HELA TERRAIN WARN] Height sample count " << heights.size()
                  << " does not match " << m_GridResolution << "x" << m_GridResolution << "; padding." << std::endl;
        heights.resize(expected, -0.45f);
    }
    m_WorldWidth = worldSize;
    m_WorldDepth = worldSize;
    m_HeightScale = heightScale;
    m_Heights = std::move(heights);
    BuildMesh();
    std::cout << "[HELA TERRAIN] Restored heightmap from scene ("
              << m_GridResolution << "x" << m_GridResolution
              << ", height scale " << m_HeightScale << "m)." << std::endl;
    return;
}

void Terrain::SetHeightScale(float scale) noexcept {
    if (scale <= 0.05f) return;
    if (m_HeightScale > 1e-4f && std::abs(scale - m_HeightScale) > 1e-4f && !m_Heights.empty()) {
        float ratio = scale / m_HeightScale;
        for (float& h : m_Heights) {
            h *= ratio;
        }
    }
    m_HeightScale = scale;
    BuildMesh();
}

void Terrain::Flatten(float height) {
    if (m_Heights.empty() && m_GridResolution > 0) {
        m_Heights.resize(m_GridResolution * m_GridResolution, height);
    } else {
        std::fill(m_Heights.begin(), m_Heights.end(), height);
    }
    BuildMesh();
}

float Terrain::SampleAlpineElevationAt(float worldX, float worldZ, float heightScale) noexcept {
    float distFromCenter = std::sqrt(worldX * worldX + worldZ * worldZ);
    if (distFromCenter < 12.0f) {
        return -0.45f;
    }
    float valleyBlend = std::clamp((distFromCenter - 14.0f) / 45.0f, 0.0f, 1.0f);

    auto fbm = [](float x, float z, int octaves, float persistence, float lacunarity) noexcept -> float {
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
        return (total / maxVal) * 0.5f + 0.5f;
    };

    float baseMountains  = fbm(worldX * 0.015f, worldZ * 0.015f, 5, 0.5f, 2.0f);
    float ridgeDetails   = fbm(worldX * 0.045f, worldZ * 0.045f, 4, 0.45f, 2.1f);
    float microRoughness = fbm(worldX * 0.120f, worldZ * 0.120f, 3, 0.35f, 2.2f);

    float mountainProfile = std::pow(baseMountains, 1.7f);
    float finalElevation = (mountainProfile * 0.85f + ridgeDetails * 0.15f + microRoughness * 0.05f) * valleyBlend;
    return finalElevation * heightScale - 0.45f;
}

void Terrain::GenerateAlpineHighlands(int seed) {
    (void)seed;
    m_Heights.resize(m_GridResolution * m_GridResolution);

    float stepX = m_WorldWidth / static_cast<float>(m_GridResolution - 1);
    float stepZ = m_WorldDepth / static_cast<float>(m_GridResolution - 1);

    for (int z = 0; z < m_GridResolution; ++z) {
        for (int x = 0; x < m_GridResolution; ++x) {
            float worldX = (static_cast<float>(x) - static_cast<float>(m_GridResolution - 1) * 0.5f) * stepX;
            float worldZ = (static_cast<float>(z) - static_cast<float>(m_GridResolution - 1) * 0.5f) * stepZ;
            m_Heights[z * m_GridResolution + x] = SampleAlpineElevationAt(worldX, worldZ, m_HeightScale);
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
void Terrain::SetWorldPosition(const Vec3& position) noexcept {
    if (position.x == m_WorldPosition.x && position.y == m_WorldPosition.y &&
        position.z == m_WorldPosition.z) return;
    m_WorldPosition = position;
    if (!m_Heights.empty()) BuildMesh();
}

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
            v.Position = Vec3(worldX + m_WorldPosition.x, height + m_WorldPosition.y,
                              worldZ + m_WorldPosition.z);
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
    ++m_MeshRevision;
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
    ++m_MeshRevision;
}

bool Terrain::SculptHeightAt(float worldX, float worldZ, int tool, float radius, float strength,
                             float deltaTime, float targetHeight, bool invert) {
    if (m_Heights.empty() || m_Vertices.empty() ||
        !std::isfinite(radius) || radius <= 0.0f || !std::isfinite(strength) ||
        !std::isfinite(deltaTime) || deltaTime <= 0.0f) return false;

    const float halfW = m_WorldWidth * 0.5f;
    const float halfD = m_WorldDepth * 0.5f;
    if (worldX < -halfW || worldX > halfW || worldZ < -halfD || worldZ > halfD) return false;

    const float stepX = m_WorldWidth / static_cast<float>(m_GridResolution - 1);
    const float stepZ = m_WorldDepth / static_cast<float>(m_GridResolution - 1);
    const int minX = std::max(0, static_cast<int>(std::floor((worldX - radius + halfW) / stepX)));
    const int maxX = std::min(m_GridResolution - 1, static_cast<int>(std::ceil((worldX + radius + halfW) / stepX)));
    const int minZ = std::max(0, static_cast<int>(std::floor((worldZ - radius + halfD) / stepZ)));
    const int maxZ = std::min(m_GridResolution - 1, static_cast<int>(std::ceil((worldZ + radius + halfD) / stepZ)));

    bool changed = false;
    const float dt = std::clamp(deltaTime, 0.001f, 0.05f);

    for (int z = minZ; z <= maxZ; ++z) {
        for (int x = minX; x <= maxX; ++x) {
            const float px = static_cast<float>(x) * stepX - halfW;
            const float pz = static_cast<float>(z) * stepZ - halfD;
            const float dist = std::sqrt((px - worldX) * (px - worldX) + (pz - worldZ) * (pz - worldZ));
            if (dist >= radius) continue;

            const float normalized = dist / radius;
            // Smooth cubic hermite falloff curve (smoothstep)
            const float falloff = (1.0f - normalized) * (1.0f - normalized) * (3.0f - 2.0f * (1.0f - normalized));
            const float amount = strength * dt * falloff;
            const size_t index = static_cast<size_t>(z * m_GridResolution + x);

            if (tool == 0) { // Sculpt (Raise / Lower)
                const float speed = 7.5f;
                if (invert) {
                    m_Heights[index] -= amount * speed;
                } else {
                    m_Heights[index] += amount * speed;
                }
                m_Heights[index] = std::clamp(m_Heights[index], -20.0f, m_HeightScale * 3.0f);
                m_Vertices[index].Position.y = m_Heights[index];
                changed = true;
            } else if (tool == 1) { // Smooth
                int leftIdx  = z * m_GridResolution + std::max(0, x - 1);
                int rightIdx = z * m_GridResolution + std::min(m_GridResolution - 1, x + 1);
                int downIdx  = std::max(0, z - 1) * m_GridResolution + x;
                int upIdx    = std::min(m_GridResolution - 1, z + 1) * m_GridResolution + x;
                float avg = (m_Heights[leftIdx] + m_Heights[rightIdx] + m_Heights[downIdx] + m_Heights[upIdx]) * 0.25f;
                float blend = std::clamp(amount * 4.0f, 0.0f, 1.0f);
                m_Heights[index] = (1.0f - blend) * m_Heights[index] + blend * avg;
                m_Vertices[index].Position.y = m_Heights[index];
                changed = true;
            } else if (tool == 2) { // Flatten
                float blend = std::clamp(amount * 4.0f, 0.0f, 1.0f);
                m_Heights[index] = (1.0f - blend) * m_Heights[index] + blend * targetHeight;
                m_Vertices[index].Position.y = m_Heights[index];
                changed = true;
            }
        }
    }

    if (changed) {
        // Expand recompute bounds by 1 vertex to compute valid gradient normals
        const int normMinX = std::max(0, minX - 1);
        const int normMaxX = std::min(m_GridResolution - 1, maxX + 1);
        const int normMinZ = std::max(0, minZ - 1);
        const int normMaxZ = std::min(m_GridResolution - 1, maxZ + 1);

        for (int z = normMinZ; z <= normMaxZ; ++z) {
            for (int x = normMinX; x <= normMaxX; ++x) {
                const int idx = z * m_GridResolution + x;
                TerrainVertex& v = m_Vertices[idx];

                const int leftIdx  = z * m_GridResolution + std::max(0, x - 1);
                const int rightIdx = z * m_GridResolution + std::min(m_GridResolution - 1, x + 1);
                const int downIdx  = std::max(0, z - 1) * m_GridResolution + x;
                const int upIdx    = std::min(m_GridResolution - 1, z + 1) * m_GridResolution + x;

                const float hL = m_Heights[leftIdx];
                const float hR = m_Heights[rightIdx];
                const float hD = m_Heights[downIdx];
                const float hU = m_Heights[upIdx];

                const Vec3 norm = Vec3(hL - hR, stepX * 2.0f, hD - hU).Normalized();
                v.Normal = norm;
                v.Tangent = Vec3(stepX * 2.0f, hR - hL, 0.0f).Normalized();

                // Recalculate automatic splat weights based on updated slope and height
                const float slope = 1.0f - norm.y;
                const float elevation = v.Position.y;

                float wGrass = 0.0f;
                float wDirt  = 0.0f;
                float wRock  = 0.0f;
                float wSnow  = 0.0f;

                if (slope > 0.42f) {
                    wRock = std::clamp((slope - 0.42f) / 0.25f, 0.0f, 1.0f);
                }
                if (elevation > m_HeightScale * 0.65f) {
                    wSnow = std::clamp((elevation - m_HeightScale * 0.65f) / (m_HeightScale * 0.25f), 0.0f, 1.0f);
                }
                if (elevation < 0.8f && slope < 0.25f) {
                    wDirt = std::clamp(1.0f - elevation / 1.5f, 0.0f, 0.6f);
                }
                wGrass = std::clamp(1.0f - (wRock + wSnow + wDirt), 0.0f, 1.0f);
                const float sum = wGrass + wDirt + wRock + wSnow;
                if (sum > 1e-4f) {
                    wGrass /= sum; wDirt /= sum; wRock /= sum; wSnow /= sum;
                } else {
                    wGrass = 1.0f;
                }

                if (m_AutomaticLayerWeights.size() == m_Vertices.size()) {
                    m_AutomaticLayerWeights[idx] = Vec4(wGrass, wDirt, wRock, wSnow);
                }

                if (m_PaintedLayerWeights.size() == m_Vertices.size() && m_PaintCoverage.size() == m_Vertices.size()) {
                    const float coverage = std::clamp(m_PaintCoverage[idx], 0.0f, 1.0f);
                    const Vec4 automatic = Vec4(wGrass, wDirt, wRock, wSnow);
                    const Vec4 painted = m_PaintedLayerWeights[idx];
                    v.SplatWeights = Vec4(automatic.x * (1.0f - coverage) + painted.x * coverage,
                                          automatic.y * (1.0f - coverage) + painted.y * coverage,
                                          automatic.z * (1.0f - coverage) + painted.z * coverage,
                                          automatic.w * (1.0f - coverage) + painted.w * coverage);
                } else {
                    v.SplatWeights = Vec4(wGrass, wDirt, wRock, wSnow);
                }
            }
        }

        // Sub-buffer streaming to GPU
        if (m_VBO) {
            glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
            for (int z = normMinZ; z <= normMaxZ; ++z) {
                const size_t first = static_cast<size_t>(z * m_GridResolution + normMinX);
                const size_t count = static_cast<size_t>(normMaxX - normMinX + 1);
                glBufferSubData(GL_ARRAY_BUFFER, static_cast<GLintptr>(first * sizeof(TerrainVertex)),
                                static_cast<GLsizeiptr>(count * sizeof(TerrainVertex)), m_Vertices.data() + first);
            }
            glBindBuffer(GL_ARRAY_BUFFER, 0);
        }
        ++m_MeshRevision;
    }
    return changed;
}

bool Terrain::PaintMaterialAt(float worldX, float worldZ, int layer, float radius, float strength,
                              float deltaTime, bool erase) {
    if (m_Heights.empty() || m_Vertices.empty() || layer < 0 || layer > 3 ||
        !std::isfinite(radius) || radius <= 0.0f || !std::isfinite(strength) ||
        !std::isfinite(deltaTime) || deltaTime <= 0.0f) return false;

    const float halfW = m_WorldWidth * 0.5f;
    const float halfD = m_WorldDepth * 0.5f;
    if (worldX < -halfW || worldX > halfW || worldZ < -halfD || worldZ > halfD) return false;

    if (m_UseDevGrid) {
        m_UseDevGrid = false;
    }
    if (!m_Layers[0].HasCustomTexture) {
        ApplyWildernessPreset();
    }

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

void Terrain::SetPaintedWeights(std::vector<Vec4> weights, std::vector<float> coverage) {
    m_PaintedLayerWeights = std::move(weights);
    m_PaintCoverage = std::move(coverage);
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
    if (m_Heights.empty()) return -0.45f + m_WorldPosition.y;

    worldX -= m_WorldPosition.x;
    worldZ -= m_WorldPosition.z;

    float halfW = m_WorldWidth * 0.5f;
    float halfD = m_WorldDepth * 0.5f;

    // Check if outside terrain bounds
    if (worldX < -halfW || worldX > halfW || worldZ < -halfD || worldZ > halfD) {
        return -0.45f + m_WorldPosition.y; // Flat default ground level outside bounds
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
    return h0 + fz * (h1 - h0) + m_WorldPosition.y;
}

Vec3 Terrain::GetNormalAt(float worldX, float worldZ) const noexcept {
    constexpr float eps = 0.25f;
    float hL = GetHeightAt(worldX - eps, worldZ);
    float hR = GetHeightAt(worldX + eps, worldZ);
    float hD = GetHeightAt(worldX, worldZ - eps);
    float hU = GetHeightAt(worldX, worldZ + eps);

    return Vec3(hL - hR, eps * 2.0f, hD - hU).Normalized();
}

// =============================================================================
// Unreal Engine 5 Dev Grid & Layer Presets
// =============================================================================
void Terrain::SetLayerTexture(int layer, const std::string& albedoPath, const std::string& normalPath) {
    if (layer < 0 || layer >= 4) return;
    TerrainLayer& l = m_Layers[layer];
    if (!albedoPath.empty()) {
        l.AlbedoPath = albedoPath;
        l.AlbedoTex = Texture2D::GetOrLoad(albedoPath, true);
        l.HasCustomTexture = (l.AlbedoTex != nullptr);
    }
    if (!normalPath.empty()) {
        l.NormalPath = normalPath;
        l.NormalTex = Texture2D::GetOrLoad(normalPath, false);
    }
}

void Terrain::ApplyDefaultGridPreset() {
    m_UseDevGrid = true;
    m_Layers[0].Name = "Dev Grid Primary";
    m_Layers[0].TintColor = Vec3(0.68f, 0.70f, 0.73f);
    m_Layers[0].Tiling = 16.0f;
    m_Layers[0].Roughness = 0.60f;
    m_Layers[0].HasCustomTexture = false;
    m_Layers[0].AlbedoTex = nullptr;
    m_Layers[0].NormalTex = nullptr;

    m_Layers[1].Name = "Dev Grid Dark Slate";
    m_Layers[1].TintColor = Vec3(0.20f, 0.21f, 0.23f);
    m_Layers[1].Tiling = 16.0f;
    m_Layers[1].Roughness = 0.60f;
    m_Layers[1].HasCustomTexture = false;
    m_Layers[1].AlbedoTex = nullptr;
    m_Layers[1].NormalTex = nullptr;

    m_Layers[2].Name = "Accent Amber";
    m_Layers[2].TintColor = Vec3(0.95f, 0.48f, 0.12f);
    m_Layers[2].Tiling = 16.0f;
    m_Layers[2].Roughness = 0.50f;
    m_Layers[2].HasCustomTexture = false;
    m_Layers[2].AlbedoTex = nullptr;
    m_Layers[2].NormalTex = nullptr;

    m_Layers[3].Name = "Accent Cyan";
    m_Layers[3].TintColor = Vec3(0.12f, 0.65f, 0.95f);
    m_Layers[3].Tiling = 16.0f;
    m_Layers[3].Roughness = 0.50f;
    m_Layers[3].HasCustomTexture = false;
    m_Layers[3].AlbedoTex = nullptr;
    m_Layers[3].NormalTex = nullptr;
}

void Terrain::ApplyOvergrownQuarantinePreset() {
    m_UseDevGrid = false;
    m_Layers[0].Name = "Overgrown Pavers";
    m_Layers[0].TintColor = Vec3(1.0f, 1.0f, 1.0f);
    m_Layers[0].Tiling = 14.0f;
    m_Layers[0].Roughness = 0.85f;
    SetLayerTexture(0, "assets/textures/polyhaven/overgrown_concrete_pavers/overgrown_concrete_pavers_diff.jpg",
                       "assets/textures/polyhaven/overgrown_concrete_pavers/overgrown_concrete_pavers_nor.jpg");

    m_Layers[1].Name = "Forest Mud & Leaves";
    m_Layers[1].TintColor = Vec3(1.0f, 1.0f, 1.0f);
    m_Layers[1].Tiling = 12.0f;
    m_Layers[1].Roughness = 0.92f;
    SetLayerTexture(1, "assets/textures/polyhaven/brown_mud_leaves_01/brown_mud_leaves_01_diff.jpg",
                       "assets/textures/polyhaven/brown_mud_leaves_01/brown_mud_leaves_01_nor.jpg");

    m_Layers[2].Name = "Worn Asphalt";
    m_Layers[2].TintColor = Vec3(1.0f, 1.0f, 1.0f);
    m_Layers[2].Tiling = 10.0f;
    m_Layers[2].Roughness = 0.75f;
    SetLayerTexture(2, "assets/textures/polyhaven/worn_asphalt/worn_asphalt_diff.jpg",
                       "assets/textures/polyhaven/worn_asphalt/worn_asphalt_nor.jpg");

    m_Layers[3].Name = "Concrete Moss";
    m_Layers[3].TintColor = Vec3(1.0f, 1.0f, 1.0f);
    m_Layers[3].Tiling = 16.0f;
    m_Layers[3].Roughness = 0.88f;
    SetLayerTexture(3, "assets/textures/polyhaven/concrete_moss/concrete_moss_diff.jpg",
                       "assets/textures/polyhaven/concrete_moss/concrete_moss_nor.jpg");
}

void Terrain::ApplyWildernessPreset() {
    m_UseDevGrid = false;
    m_Layers[0].Name = "Forest Ground";
    m_Layers[0].TintColor = Vec3(1.0f, 1.0f, 1.0f);
    m_Layers[0].Tiling = 14.0f;
    m_Layers[0].Roughness = 0.90f;
    SetLayerTexture(0, "assets/textures/polyhaven/forest_ground_04/forest_ground_04_diff.jpg",
                       "assets/textures/polyhaven/forest_ground_04/forest_ground_04_nor.jpg");

    m_Layers[1].Name = "Brown Mud";
    m_Layers[1].TintColor = Vec3(1.0f, 1.0f, 1.0f);
    m_Layers[1].Tiling = 12.0f;
    m_Layers[1].Roughness = 0.92f;
    SetLayerTexture(1, "assets/textures/polyhaven/brown_mud_leaves_01/brown_mud_leaves_01_diff.jpg",
                       "assets/textures/polyhaven/brown_mud_leaves_01/brown_mud_leaves_01_nor.jpg");

    m_Layers[2].Name = "Cracked Concrete";
    m_Layers[2].TintColor = Vec3(1.0f, 1.0f, 1.0f);
    m_Layers[2].Tiling = 10.0f;
    m_Layers[2].Roughness = 0.80f;
    SetLayerTexture(2, "assets/textures/polyhaven/cracked_concrete/cracked_concrete_diff.jpg",
                       "assets/textures/polyhaven/cracked_concrete/cracked_concrete_nor.jpg");

    m_Layers[3].Name = "Overgrown Pavers";
    m_Layers[3].TintColor = Vec3(1.0f, 1.0f, 1.0f);
    m_Layers[3].Tiling = 16.0f;
    m_Layers[3].Roughness = 0.85f;
    SetLayerTexture(3, "assets/textures/polyhaven/overgrown_concrete_pavers/overgrown_concrete_pavers_diff.jpg",
                       "assets/textures/polyhaven/overgrown_concrete_pavers/overgrown_concrete_pavers_nor.jpg");
}

bool Terrain::Raycast(const Ray& ray, float maxDist, Vec3& outHitPoint, Vec3& outNormal) const noexcept {
    if (m_Heights.empty() || m_GridResolution <= 1) return false;

    const float halfW = m_WorldWidth * 0.5f;
    const float halfD = m_WorldDepth * 0.5f;
    const float boxMinX = m_WorldPosition.x - halfW;
    const float boxMaxX = m_WorldPosition.x + halfW;
    const float boxMinZ = m_WorldPosition.z - halfD;
    const float boxMaxZ = m_WorldPosition.z + halfD;
    const float boxMinY = m_WorldPosition.y - 10.0f;
    const float boxMaxY = m_WorldPosition.y + m_HeightScale + 10.0f;

    // Fast Ray-AABB slab intersection test
    float tMin = 0.0f;
    float tMax = maxDist;

    // X slab
    if (std::abs(ray.Direction.x) > 1e-6f) {
        float invD = 1.0f / ray.Direction.x;
        float t0 = (boxMinX - ray.Origin.x) * invD;
        float t1 = (boxMaxX - ray.Origin.x) * invD;
        if (t0 > t1) std::swap(t0, t1);
        tMin = std::max(tMin, t0);
        tMax = std::min(tMax, t1);
        if (tMin > tMax) return false;
    } else if (ray.Origin.x < boxMinX || ray.Origin.x > boxMaxX) {
        return false;
    }

    // Y slab
    if (std::abs(ray.Direction.y) > 1e-6f) {
        float invD = 1.0f / ray.Direction.y;
        float t0 = (boxMinY - ray.Origin.y) * invD;
        float t1 = (boxMaxY - ray.Origin.y) * invD;
        if (t0 > t1) std::swap(t0, t1);
        tMin = std::max(tMin, t0);
        tMax = std::min(tMax, t1);
        if (tMin > tMax) return false;
    } else if (ray.Origin.y < boxMinY || ray.Origin.y > boxMaxY) {
        return false;
    }

    // Z slab
    if (std::abs(ray.Direction.z) > 1e-6f) {
        float invD = 1.0f / ray.Direction.z;
        float t0 = (boxMinZ - ray.Origin.z) * invD;
        float t1 = (boxMaxZ - ray.Origin.z) * invD;
        if (t0 > t1) std::swap(t0, t1);
        tMin = std::max(tMin, t0);
        tMax = std::min(tMax, t1);
        if (tMin > tMax) return false;
    } else if (ray.Origin.z < boxMinZ || ray.Origin.z > boxMaxZ) {
        return false;
    }

    float t = std::max(tMin, 0.05f);
    const float step = std::clamp((m_WorldWidth / static_cast<float>(m_GridResolution)) * 0.45f, 0.25f, 1.0f);

    while (t <= tMax) {
        Vec3 p = ray.Origin + ray.Direction * t;
        float h = GetHeightAt(p.x, p.z);
        if (p.y <= h) {
            // Binary search refinement for sub-millimeter precision
            float t0 = std::max(t - step, tMin);
            float t1 = t;
            for (int b = 0; b < 7; ++b) {
                float tm = (t0 + t1) * 0.5f;
                Vec3 pm = ray.Origin + ray.Direction * tm;
                if (pm.y <= GetHeightAt(pm.x, pm.z)) t1 = tm;
                else t0 = tm;
            }
            outHitPoint = ray.Origin + ray.Direction * t1;
            // Verify hit point is truly inside bounds
            if (outHitPoint.x >= boxMinX && outHitPoint.x <= boxMaxX &&
                outHitPoint.z >= boxMinZ && outHitPoint.z <= boxMaxZ) {
                outNormal = GetNormalAt(outHitPoint.x, outHitPoint.z);
                return true;
            }
            return false;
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

        layout (location = 0) out vec4 FragColor;
        layout (location = 1) out vec4 FragNormal;

        uniform vec3 u_ViewPos;
        uniform vec3 u_LightDir;
        uniform vec3 u_LightColor;
        uniform vec3 u_AmbientColor;

        uniform sampler2D u_ShadowMapNear;
        uniform sampler2D u_ShadowMapMid;
        uniform sampler2D u_ShadowMapFar;

        // Unreal Dev Grid Mode (1 = UE5 Gray/White Checkers with 1m & 10m lines, 0 = PBR Blended Layers)
        uniform int u_UseDevGrid;

        // 4 Multi-Texture PBR Material Layers
        uniform sampler2D u_Layer0_Albedo;
        uniform sampler2D u_Layer1_Albedo;
        uniform sampler2D u_Layer2_Albedo;
        uniform sampler2D u_Layer3_Albedo;

        uniform sampler2D u_Layer0_Normal;
        uniform sampler2D u_Layer1_Normal;
        uniform sampler2D u_Layer2_Normal;
        uniform sampler2D u_Layer3_Normal;

        uniform int   u_HasLayerTex[4];
        uniform float u_LayerTiling[4];
        uniform float u_LayerRoughness[4];
        uniform vec3  u_LayerTint[4];

        uniform float u_AtmosphericFogDensity;
        uniform float u_FogHeightFalloff;
        uniform float u_FogBaseHeight;
        uniform vec3  u_FogCustomTint;
        uniform float u_UseCustomFogTint;

        float CalculateShadow(vec4 fragPosLightSpace, sampler2D shadowMap, vec3 normal, vec3 lightDir) {
            vec3 projCoords = fragPosLightSpace.xyz / fragPosLightSpace.w;
            projCoords = projCoords * 0.5 + 0.5;
            if (projCoords.z > 1.0 || projCoords.x < 0.0 || projCoords.x > 1.0 || projCoords.y < 0.0 || projCoords.y > 1.0) return 0.0;

            float currentDepth = projCoords.z;
            float bias = max(0.0018 * (1.0 - dot(normal, lightDir)), 0.00035);

            float shadow = 0.0;
            vec2 texelSize = 1.0 / vec2(textureSize(shadowMap, 0));
            for (int x = -1; x <= 1; ++x) {
                for (int y = -1; y <= 1; ++y) {
                    float pcfDepth = texture(shadowMap, projCoords.xy + vec2(x, y) * texelSize).r;
                    float depthDiff = (currentDepth - bias) - pcfDepth;
                    shadow += clamp(depthDiff * 3000.0, 0.0, 1.0);
                }
            }
            return shadow / 9.0;
        }

        void main() {
            vec3 N = normalize(vNormal);
            vec3 L = normalize(u_LightDir);
            vec3 V = normalize(u_ViewPos - vFragPos);

            vec3 albedo = vec3(0.5);
            float roughness = 0.85;

            if (u_UseDevGrid == 1) {
                // =========================================================================
                // UNREAL ENGINE 5 DEV GRID (WorldGridMaterial)
                // Alternating Slate-Gray & Cool-White 1m Checkers with Anti-Aliased Lines
                // =========================================================================
                vec2 worldUV = vFragPos.xz;
                vec2 checkCoord = floor(worldUV);
                float check = mod(checkCoord.x + checkCoord.y, 2.0);
                vec3 darkSlate  = vec3(0.20, 0.21, 0.23); // UE5 Dev Grid Dark Slate
                vec3 lightSlate = vec3(0.68, 0.70, 0.73); // UE5 Dev Grid Cool Gray/White
                vec3 baseCheck = mix(darkSlate, lightSlate, check);

                // Sub-pixel anti-aliased grid lines at 1-meter and 10-meter boundaries
                vec2 dUV = max(fwidth(worldUV), vec2(0.002));
                vec2 grid1 = abs(fract(worldUV - 0.5) - 0.5) / dUV;
                float line1 = 1.0 - clamp(min(grid1.x, grid1.y), 0.0, 1.0);

                vec2 grid10 = abs(fract(worldUV * 0.1 - 0.5) - 0.5) / (dUV * 0.1);
                float line10 = 1.0 - clamp(min(grid10.x, grid10.y), 0.0, 1.0);

                // Composite checker with grid lines
                vec3 devAlbedo = mix(baseCheck, vec3(0.12, 0.13, 0.14), line1 * 0.45);
                devAlbedo = mix(devAlbedo, vec3(0.06, 0.07, 0.08), line10 * 0.85);

                albedo = devAlbedo;
                roughness = 0.60;
            } else {
                // =========================================================================
                // MULTI-LAYER PBR TEXTURED TERRAIN WITH USER TEXTURES & SPLAT BLENDING
                // =========================================================================
                vec4 weights = vSplatWeights;
                float totalWeight = weights.x + weights.y + weights.z + weights.w;
                if (totalWeight > 1e-4) {
                    weights /= totalWeight;
                } else {
                    weights = vec4(1.0, 0.0, 0.0, 0.0);
                }

                // Layer 0
                vec2 uv0 = vFragPos.xz * (u_LayerTiling[0] * 0.0625);
                vec3 col0 = (u_HasLayerTex[0] == 1) ? texture(u_Layer0_Albedo, uv0).rgb * u_LayerTint[0] : u_LayerTint[0];
                float rough0 = u_LayerRoughness[0];

                // Layer 1
                vec2 uv1 = vFragPos.xz * (u_LayerTiling[1] * 0.0625);
                vec3 col1 = (u_HasLayerTex[1] == 1) ? texture(u_Layer1_Albedo, uv1).rgb * u_LayerTint[1] : u_LayerTint[1];
                float rough1 = u_LayerRoughness[1];

                // Layer 2
                vec2 uv2 = vFragPos.xz * (u_LayerTiling[2] * 0.0625);
                vec3 col2 = (u_HasLayerTex[2] == 1) ? texture(u_Layer2_Albedo, uv2).rgb * u_LayerTint[2] : u_LayerTint[2];
                float rough2 = u_LayerRoughness[2];

                // Layer 3
                vec2 uv3 = vFragPos.xz * (u_LayerTiling[3] * 0.0625);
                vec3 col3 = (u_HasLayerTex[3] == 1) ? texture(u_Layer3_Albedo, uv3).rgb * u_LayerTint[3] : u_LayerTint[3];
                float rough3 = u_LayerRoughness[3];

                // Subtle micro-surface harmonic detail noise
                float micro = sin(vFragPos.x * 12.0) * cos(vFragPos.z * 12.0) * 0.015;

                albedo = col0 * weights.x + col1 * weights.y + col2 * weights.z + col3 * weights.w + vec3(micro);
                roughness = rough0 * weights.x + rough1 * weights.y + rough2 * weights.z + rough3 * weights.w;
            }

            // CSM 3 Cascades Selection
            float dist = length(u_ViewPos - vFragPos);
            float shadow = 0.0;
            if (dist < 11.0) {
                shadow = CalculateShadow(vFragPosLightSpaceNear, u_ShadowMapNear, N, L);
            } else if (dist < 32.0) {
                shadow = CalculateShadow(vFragPosLightSpaceMid, u_ShadowMapMid, N, L);
            } else {
                shadow = CalculateShadow(vFragPosLightSpaceFar, u_ShadowMapFar, N, L);
            }

            // Direct Lighting (Half-Lambert for organic ground lighting)
            float NdotL = max(dot(N, L), 0.0);
            float halfLambert = pow(NdotL * 0.65 + 0.35, 1.35);
            vec3 directDiff = albedo * u_LightColor * halfLambert * (1.0 - shadow * 0.78);

            // Subtle specular highlight on rocks/surfaces
            vec3 H = normalize(L + V);
            float NdotH = max(dot(N, H), 0.0);
            float spec = pow(NdotH, (1.0 - roughness) * 48.0 + 4.0) * (1.0 - roughness) * 0.18;
            vec3 directSpec = u_LightColor * spec * (1.0 - shadow);

            // Ambient & Sky Hemisphere Bounce Lighting
            vec3 ambient = albedo * (u_AmbientColor * 1.45 + vec3(0.05, 0.07, 0.09));

            vec3 finalColor = directDiff + directSpec + ambient;

            // Unreal Engine 5 Exponential Atmospheric Height Fog & Solar Forward Scattering
            float heightDensity = exp(-max(vFragPos.y - u_FogBaseHeight, 0.0) * u_FogHeightFalloff);
            float fogDensity = 0.014 * heightDensity * u_AtmosphericFogDensity;
            float maxFog = clamp(0.35 + u_AtmosphericFogDensity * 0.35, 0.0, 0.95);
            float fogFactor = clamp(1.0 - exp(-max(dist - 5.0, 0.0) * fogDensity), 0.0, maxFog);

            float cosSunView = max(dot(-V, L), 0.0);
            float mieLobe = pow(cosSunView, 8.0) * 0.65;
            float rayleighLobe = pow(cosSunView, 2.0) * 0.25;
            float sunScattering = mieLobe + rayleighLobe;

            vec3 fogSunTone = mix(u_LightColor * 1.15, vec3(1.0, 0.88, 0.68), 0.40);
            vec3 fogSkyTone = mix(u_AmbientColor * 1.30, vec3(0.55, 0.68, 0.82), 0.35);
            vec3 naturalFog = mix(fogSkyTone, fogSunTone, sunScattering);
            vec3 finalFog = mix(naturalFog, u_FogCustomTint, clamp(u_UseCustomFogTint, 0.0, 1.0));
            finalColor = mix(finalColor, finalFog, fogFactor);

            FragColor = vec4(finalColor, 1.0);
            FragNormal = vec4(N * 0.5 + 0.5, roughness);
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

    m_LocUseDevGrid         = glGetUniformLocation(m_ShaderProgram, "u_UseDevGrid");
    m_LocLayerAlbedo[0]     = glGetUniformLocation(m_ShaderProgram, "u_Layer0_Albedo");
    m_LocLayerAlbedo[1]     = glGetUniformLocation(m_ShaderProgram, "u_Layer1_Albedo");
    m_LocLayerAlbedo[2]     = glGetUniformLocation(m_ShaderProgram, "u_Layer2_Albedo");
    m_LocLayerAlbedo[3]     = glGetUniformLocation(m_ShaderProgram, "u_Layer3_Albedo");
    m_LocLayerNormal[0]     = glGetUniformLocation(m_ShaderProgram, "u_Layer0_Normal");
    m_LocLayerNormal[1]     = glGetUniformLocation(m_ShaderProgram, "u_Layer1_Normal");
    m_LocLayerNormal[2]     = glGetUniformLocation(m_ShaderProgram, "u_Layer2_Normal");
    m_LocLayerNormal[3]     = glGetUniformLocation(m_ShaderProgram, "u_Layer3_Normal");

    m_LocHasLayerTex[0]     = glGetUniformLocation(m_ShaderProgram, "u_HasLayerTex[0]");
    m_LocHasLayerTex[1]     = glGetUniformLocation(m_ShaderProgram, "u_HasLayerTex[1]");
    m_LocHasLayerTex[2]     = glGetUniformLocation(m_ShaderProgram, "u_HasLayerTex[2]");
    m_LocHasLayerTex[3]     = glGetUniformLocation(m_ShaderProgram, "u_HasLayerTex[3]");

    m_LocLayerTiling[0]     = glGetUniformLocation(m_ShaderProgram, "u_LayerTiling[0]");
    m_LocLayerTiling[1]     = glGetUniformLocation(m_ShaderProgram, "u_LayerTiling[1]");
    m_LocLayerTiling[2]     = glGetUniformLocation(m_ShaderProgram, "u_LayerTiling[2]");
    m_LocLayerTiling[3]     = glGetUniformLocation(m_ShaderProgram, "u_LayerTiling[3]");

    m_LocLayerRoughness[0]  = glGetUniformLocation(m_ShaderProgram, "u_LayerRoughness[0]");
    m_LocLayerRoughness[1]  = glGetUniformLocation(m_ShaderProgram, "u_LayerRoughness[1]");
    m_LocLayerRoughness[2]  = glGetUniformLocation(m_ShaderProgram, "u_LayerRoughness[2]");
    m_LocLayerRoughness[3]  = glGetUniformLocation(m_ShaderProgram, "u_LayerRoughness[3]");

    m_LocLayerTint[0]       = glGetUniformLocation(m_ShaderProgram, "u_LayerTint[0]");
    m_LocLayerTint[1]       = glGetUniformLocation(m_ShaderProgram, "u_LayerTint[1]");
    m_LocLayerTint[2]       = glGetUniformLocation(m_ShaderProgram, "u_LayerTint[2]");
    m_LocLayerTint[3]       = glGetUniformLocation(m_ShaderProgram, "u_LayerTint[3]");

    m_LocFogDensity         = glGetUniformLocation(m_ShaderProgram, "u_AtmosphericFogDensity");
    m_LocFogHeightFalloff   = glGetUniformLocation(m_ShaderProgram, "u_FogHeightFalloff");
    m_LocFogBaseHeight      = glGetUniformLocation(m_ShaderProgram, "u_FogBaseHeight");
    m_LocFogCustomTint      = glGetUniformLocation(m_ShaderProgram, "u_FogCustomTint");
    m_LocUseCustomFogTint   = glGetUniformLocation(m_ShaderProgram, "u_UseCustomFogTint");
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

    // Bind CSM Shadow Maps on Texture Units 2, 3, 4
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, shadowNear);
    glUniform1i(m_LocShadowMapNear, 2);

    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, shadowMid);
    glUniform1i(m_LocShadowMapMid, 3);

    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, shadowFar);
    glUniform1i(m_LocShadowMapFar, 4);

    // Upload Dev Grid Toggle
    glUniform1i(m_LocUseDevGrid, m_UseDevGrid ? 1 : 0);

    // Upload Atmosphere & Volumetric Exponential Fog
    glUniform1f(m_LocFogDensity, m_AtmosphericFogDensity);
    glUniform1f(m_LocFogHeightFalloff, m_FogHeightFalloff);
    glUniform1f(m_LocFogBaseHeight, m_FogBaseHeight);
    glUniform3f(m_LocFogCustomTint, m_FogCustomTint.x, m_FogCustomTint.y, m_FogCustomTint.z);
    glUniform1f(m_LocUseCustomFogTint, m_UseCustomFogTint ? 1.0f : 0.0f);

    // Bind Layer 0..3 Albedo Textures (Units 5..8) and Normal Textures (Units 9..12)
    auto defaultWhite = Texture2D::GetDefaultWhite();
    auto defaultNormal = Texture2D::GetDefaultFlatNormal();
    unsigned int defWhiteId = defaultWhite ? defaultWhite->GetRendererID() : 0;
    unsigned int defNormalId = defaultNormal ? defaultNormal->GetRendererID() : 0;

    for (int i = 0; i < 4; ++i) {
        // Albedo
        glActiveTexture(GL_TEXTURE5 + i);
        unsigned int albId = (m_Layers[i].AlbedoTex && m_Layers[i].AlbedoTex->GetRendererID() != 0) 
                             ? m_Layers[i].AlbedoTex->GetRendererID() : defWhiteId;
        glBindTexture(GL_TEXTURE_2D, albId);
        glUniform1i(m_LocLayerAlbedo[i], 5 + i);

        // Normal
        glActiveTexture(GL_TEXTURE9 + i);
        unsigned int norId = (m_Layers[i].NormalTex && m_Layers[i].NormalTex->GetRendererID() != 0)
                             ? m_Layers[i].NormalTex->GetRendererID() : defNormalId;
        glBindTexture(GL_TEXTURE_2D, norId);
        glUniform1i(m_LocLayerNormal[i], 9 + i);

        // Uniform properties
        int hasTex = (m_Layers[i].HasCustomTexture && m_Layers[i].AlbedoTex) ? 1 : 0;
        glUniform1i(m_LocHasLayerTex[i], hasTex);
        glUniform1f(m_LocLayerTiling[i], std::max(m_Layers[i].Tiling, 0.1f));
        glUniform1f(m_LocLayerRoughness[i], std::clamp(m_Layers[i].Roughness, 0.05f, 1.0f));
        glUniform3f(m_LocLayerTint[i], m_Layers[i].TintColor.x, m_Layers[i].TintColor.y, m_Layers[i].TintColor.z);
    }

    glBindVertexArray(m_VAO);
    glDrawElements(GL_TRIANGLES, m_IndexCount, GL_UNSIGNED_INT, 0);
    glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE0);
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
