#include "Terrain.h"
#include <iostream>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <fstream>
#include <cstring>
#include <GLFW/glfw3.h>
#include "../Vendor/stb_image.h"

namespace Hela {

static bool HasActiveGLContext() noexcept {
    return glGenVertexArrays != nullptr && glCreateShader != nullptr && glfwGetCurrentContext() != nullptr;
}

Terrain::Terrain() {
}

Terrain::~Terrain() {
    Destroy();
}

void Terrain::Destroy() {
    const bool glReady = HasActiveGLContext();
    if (m_VAO) {
        if (glReady) glDeleteVertexArrays(1, &m_VAO);
        m_VAO = 0;
    }
    if (m_VBO) {
        if (glReady) glDeleteBuffers(1, &m_VBO);
        m_VBO = 0;
    }
    if (m_EBO) {
        if (glReady) glDeleteBuffers(1, &m_EBO);
        m_EBO = 0;
    }
    if (m_ShaderProgram) {
        if (glReady) glDeleteProgram(m_ShaderProgram);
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

    if (!HasActiveGLContext()) {
        ++m_MeshRevision;
        return;
    }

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
        if (m_VBO && HasActiveGLContext()) {
            const size_t first = static_cast<size_t>(z * m_GridResolution + minX);
            const size_t count = static_cast<size_t>(maxX - minX + 1);
            glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
            glBufferSubData(GL_ARRAY_BUFFER, static_cast<GLintptr>(first * sizeof(TerrainVertex)),
                            static_cast<GLsizeiptr>(count * sizeof(TerrainVertex)), m_Vertices.data() + first);
        }
    }
    if (m_VBO && HasActiveGLContext()) {
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }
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
// HELA Dev Grid & Layer Presets
// =============================================================================
void Terrain::SetLayerTexture(int layer, const std::string& albedoPath, const std::string& normalPath) {
    if (layer < 0 || layer >= 4) return;
    TerrainLayer& l = m_Layers[layer];
    if (!albedoPath.empty()) {
        l.AlbedoPath = albedoPath;
        l.AlbedoTex = Texture2D::GetOrLoad(albedoPath, true);
        l.HasCustomTexture = (l.AlbedoTex != nullptr);
    } else {
        l.AlbedoPath.clear();
        l.AlbedoTex.reset();
        l.HasCustomTexture = false;
    }
    if (!normalPath.empty()) {
        l.NormalPath = normalPath;
        l.NormalTex = Texture2D::GetOrLoad(normalPath, false);
    } else {
        l.NormalPath.clear();
        l.NormalTex.reset();
    }
}

void Terrain::ClearLayerTexture(int layer) {
    if (layer < 0 || layer >= 4) return;
    TerrainLayer& l = m_Layers[layer];
    l.AlbedoPath.clear();
    l.NormalPath.clear();
    l.AlbedoTex.reset();
    l.NormalTex.reset();
    l.HasCustomTexture = false;
}

void Terrain::ClearAllLayerTextures() {
    for (int i = 0; i < 4; ++i) ClearLayerTexture(i);
}

void Terrain::ApplyDefaultGridPreset() {
    m_UseDevGrid = true;
    ClearAllLayerTextures();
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
    if (!HasActiveGLContext()) {
        return;
    }
    const char* vertexShaderSource = R"(
        #version 330 core
        layout (location = 0) in vec3 aPos;
        layout (location = 1) in vec3 aNormal;
        layout (location = 2) in vec2 aTexCoord;
        layout (location = 3) in vec3 aTangent;
        layout (location = 4) in vec4 aSplatWeights;

        out vec3 vFragPos;
        out vec3 vNormal;
        out vec3 vTangent;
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
            mat3 normalMat = mat3(transpose(inverse(u_Model)));
            vNormal = normalize(normalMat * aNormal);
            vTangent = normalize(mat3(u_Model) * aTangent);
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
        in vec3 vTangent;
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

        // HELA Dev Grid Mode (1 = Gray/White Checkers with 1m & 10m lines, 0 = PBR Blended Layers)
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
        uniform float u_Wetness;
        uniform sampler2D u_HDRIMap;
        uniform int       u_HasHDRI;
        uniform float     u_HDRIIntensity;
        uniform float     u_HDRIRotation;
        uniform sampler3D u_LightProbeTex;
        uniform int       u_HasLightProbes;
        uniform vec3      u_ProbeBoundsMin;
        uniform vec3      u_ProbeBoundsMax;

        vec2 TerrainDirToEquirectUV(vec3 d, float rotRad) {
            float c = cos(rotRad);
            float s = sin(rotRad);
            vec3 rd = vec3(d.x * c - d.z * s, d.y, d.x * s + d.z * c);
            vec2 uv = vec2(atan(rd.z, rd.x) * 0.15915494 + 0.5,
                           asin(clamp(rd.y, -1.0, 1.0)) * 0.31830989 + 0.5);
            uv.y = 1.0 - uv.y;
            return uv;
        }

        struct TerrainLocalLight {
            vec3 position;
            vec3 color;
            float intensity;
            float radius;
            vec3 direction;
            float innerCos;
            float outerCos;
            float isSpot;
        };
        uniform TerrainLocalLight u_LocalLights[8];
        uniform int       u_LocalLightCount;
        uniform sampler2D u_SpotShadowMap;
        uniform mat4      u_SpotLightSpaceMatrix;
        uniform int       u_HasSpotShadow;
        uniform float     u_SpotShadowBias;
        uniform int       u_SpotShadowLightIdx;

        float CalculateSpotShadow(vec3 worldPos) {
            if (u_HasSpotShadow == 0) return 0.0;
            vec4 lsPos = u_SpotLightSpaceMatrix * vec4(worldPos, 1.0);
            if (lsPos.w <= 0.0) return 0.0;
            vec3 projCoords = lsPos.xyz / lsPos.w * 0.5 + 0.5;
            if (projCoords.z > 1.0 || projCoords.x < 0.0 || projCoords.x > 1.0 || projCoords.y < 0.0 || projCoords.y > 1.0) {
                return 0.0;
            }
            float currentDepth = projCoords.z;
            float bias = max(u_SpotShadowBias, 0.0006);
            vec2 texelSize = (1.65 / vec2(textureSize(u_SpotShadowMap, 0)));
            float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
            float angle = noise * 6.2831853;
            float s = sin(angle);
            float c = cos(angle);
            mat2 rot = mat2(c, -s, s, c);
            const vec2 poisson[12] = vec2[](
                vec2(-0.326, -0.406), vec2(-0.840, -0.074), vec2(-0.696,  0.457),
                vec2(-0.203,  0.621), vec2( 0.962, -0.195), vec2( 0.473, -0.480),
                vec2( 0.519,  0.767), vec2( 0.185, -0.893), vec2( 0.507,  0.064),
                vec2( 0.896,  0.412), vec2(-0.322, -0.933), vec2(-0.792, -0.598)
            );
            float shadow = 0.0;
            for (int i = 0; i < 12; ++i) {
                float pcfDepth = texture(u_SpotShadowMap, projCoords.xy + (rot * poisson[i]) * texelSize).r;
                shadow += (currentDepth - bias > pcfDepth) ? 1.0 : 0.0;
            }
            return shadow / 12.0;
        }

        float CalculateShadow(vec4 fragPosLightSpace, sampler2D shadowMap, vec3 normal, vec3 lightDir) {
            vec3 projCoords = fragPosLightSpace.xyz / fragPosLightSpace.w;
            projCoords = projCoords * 0.5 + 0.5;
            if (projCoords.z > 1.0 || projCoords.x < 0.0 || projCoords.x > 1.0 || projCoords.y < 0.0 || projCoords.y > 1.0) return 0.0;

            float currentDepth = projCoords.z;
            float bias = max(0.0016 * (1.0 - dot(normal, lightDir)), 0.00030);
            vec2 texelSize = (1.35 / vec2(textureSize(shadowMap, 0)));
            float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
            float angle = noise * 6.2831853;
            float s = sin(angle);
            float c = cos(angle);
            mat2 rot = mat2(c, -s, s, c);
            const vec2 poisson[12] = vec2[](
                vec2(-0.326, -0.406), vec2(-0.840, -0.074), vec2(-0.696,  0.457),
                vec2(-0.203,  0.621), vec2( 0.962, -0.195), vec2( 0.473, -0.480),
                vec2( 0.519,  0.767), vec2( 0.185, -0.893), vec2( 0.507,  0.064),
                vec2( 0.896,  0.412), vec2(-0.322, -0.933), vec2(-0.792, -0.598)
            );
            float shadow = 0.0;
            for (int i = 0; i < 12; ++i) {
                float pcfDepth = texture(shadowMap, projCoords.xy + (rot * poisson[i]) * texelSize).r;
                float depthDiff = (currentDepth - bias) - pcfDepth;
                shadow += clamp(depthDiff * 3000.0, 0.0, 1.0);
            }
            return shadow / 12.0;
        }

        void main() {
            vec3 geomN = normalize(vNormal);
            vec3 N = geomN;
            vec3 L = normalize(u_LightDir);
            vec3 V = normalize(u_ViewPos - vFragPos);
            float dist = length(u_ViewPos - vFragPos);

            vec3 albedo = vec3(0.5);
            float roughness = 0.85;

            if (u_UseDevGrid == 1) {
                // =========================================================================
                // HELA DEV GRID (WorldGridMaterial)
                // Alternating Slate-Gray & Cool-White 1m Checkers with Anti-Aliased Lines
                // =========================================================================
                vec2 worldUV = vFragPos.xz;
                vec2 checkCoord = floor(worldUV);
                float check = mod(checkCoord.x + checkCoord.y, 2.0);
                vec3 darkSlate  = vec3(0.20, 0.21, 0.23); // Dev Grid Dark Slate
                vec3 lightSlate = vec3(0.68, 0.70, 0.73); // Dev Grid Cool Gray/White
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
                // AAA PHOTOREAL MULTI-LAYER PBR TERRAIN (HEIGHT-CONTRAST + MICRO-DETAIL)
                // =========================================================================
                vec4 weights = vSplatWeights;
                float totalWeight = weights.x + weights.y + weights.z + weights.w;
                if (totalWeight > 1e-4) {
                    weights /= totalWeight;
                } else {
                    weights = vec4(1.0, 0.0, 0.0, 0.0);
                }

                // Rotated second-octave matrix avoids axis-aligned pattern repetition on distant hills
                const mat2 rot2 = mat2(0.80, -0.60, 0.60, 0.80);
                float microFade = 1.0 - smoothstep(4.0, 22.0, dist);

                // Layer 0 (dual-octave rotated anti-tiling breakup + close micro-detail)
                vec2 uv0 = vFragPos.xz * (u_LayerTiling[0] * 0.0625);
                vec2 uv0B = (rot2 * uv0) * 0.43 + vec2(0.37, 0.71);
                vec3 col0 = u_LayerTint[0];
                vec3 tanN0 = vec3(0.0, 0.0, 1.0);
                if (u_HasLayerTex[0] == 1) {
                    vec3 tex0A = texture(u_Layer0_Albedo, uv0).rgb;
                    vec3 tex0B = texture(u_Layer0_Albedo, uv0B).rgb;
                    col0 = mix(tex0A, tex0B, 0.42) * u_LayerTint[0];
                    vec3 n0A = texture(u_Layer0_Normal, uv0).rgb * 2.0 - 1.0;
                    vec3 n0B = texture(u_Layer0_Normal, uv0B).rgb * 2.0 - 1.0;
                    vec3 n0Micro = texture(u_Layer0_Normal, uv0 * 2.85 + vec2(0.17, 0.43)).rgb * 2.0 - 1.0;
                    tanN0 = normalize(mix(n0A, n0B, 0.42) + vec3(n0Micro.xy * 0.35 * microFade, 0.0));
                }
                float rough0 = u_LayerRoughness[0];

                // Layer 1 (dual-octave rotated anti-tiling breakup)
                vec2 uv1 = vFragPos.xz * (u_LayerTiling[1] * 0.0625);
                vec2 uv1B = (rot2 * uv1) * 0.44 + vec2(0.51, 0.19);
                vec3 col1 = u_LayerTint[1];
                vec3 tanN1 = vec3(0.0, 0.0, 1.0);
                if (u_HasLayerTex[1] == 1) {
                    col1 = mix(texture(u_Layer1_Albedo, uv1).rgb, texture(u_Layer1_Albedo, uv1B).rgb, 0.42) * u_LayerTint[1];
                    vec3 n1A = texture(u_Layer1_Normal, uv1).rgb * 2.0 - 1.0;
                    vec3 n1B = texture(u_Layer1_Normal, uv1B).rgb * 2.0 - 1.0;
                    vec3 n1Micro = texture(u_Layer1_Normal, uv1 * 2.75 + vec2(0.31, 0.61)).rgb * 2.0 - 1.0;
                    tanN1 = normalize(mix(n1A, n1B, 0.42) + vec3(n1Micro.xy * 0.32 * microFade, 0.0));
                }
                float rough1 = u_LayerRoughness[1];

                // Layer 2 (dual-octave rotated anti-tiling breakup)
                vec2 uv2 = vFragPos.xz * (u_LayerTiling[2] * 0.0625);
                vec2 uv2B = (rot2 * uv2) * 0.42 + vec2(0.23, 0.83);
                vec3 col2 = u_LayerTint[2];
                vec3 tanN2 = vec3(0.0, 0.0, 1.0);
                if (u_HasLayerTex[2] == 1) {
                    col2 = mix(texture(u_Layer2_Albedo, uv2).rgb, texture(u_Layer2_Albedo, uv2B).rgb, 0.42) * u_LayerTint[2];
                    vec3 n2A = texture(u_Layer2_Normal, uv2).rgb * 2.0 - 1.0;
                    vec3 n2B = texture(u_Layer2_Normal, uv2B).rgb * 2.0 - 1.0;
                    tanN2 = normalize(mix(n2A, n2B, 0.42));
                }
                float rough2 = u_LayerRoughness[2];

                // Layer 3 (dual-octave rotated anti-tiling + steep-slope triplanar projection on cliffs/embankments!)
                float tile3 = u_LayerTiling[3] * 0.0625;
                vec2 uv3 = vFragPos.xz * tile3;
                vec2 uv3B = (rot2 * uv3) * 0.41 + vec2(0.67, 0.29);
                vec3 col3 = u_LayerTint[3];
                vec3 tanN3 = vec3(0.0, 0.0, 1.0);
                if (u_HasLayerTex[3] == 1) {
                    vec3 tex3A = texture(u_Layer3_Albedo, uv3).rgb;
                    vec3 tex3B = texture(u_Layer3_Albedo, uv3B).rgb;
                    vec3 flatCol3 = mix(tex3A, tex3B, 0.42);
                    vec3 n3A = texture(u_Layer3_Normal, uv3).rgb * 2.0 - 1.0;
                    vec3 n3B = texture(u_Layer3_Normal, uv3B).rgb * 2.0 - 1.0;
                    vec3 flatN3 = normalize(mix(n3A, n3B, 0.42));

                    float slopeMask = smoothstep(0.84, 0.56, geomN.y);
                    if (slopeMask > 0.01) {
                        vec2 uv3X = vFragPos.zy * (tile3 * 1.15);
                        vec2 uv3Z = vFragPos.xy * (tile3 * 1.15);
                        float wx = abs(geomN.x);
                        float wz = abs(geomN.z);
                        float wSum = max(wx + wz, 0.001);
                        vec3 sideCol = (texture(u_Layer3_Albedo, uv3X).rgb * wx + texture(u_Layer3_Albedo, uv3Z).rgb * wz) / wSum;
                        vec3 sideN = normalize(((texture(u_Layer3_Normal, uv3X).rgb * 2.0 - 1.0) * wx +
                                                (texture(u_Layer3_Normal, uv3Z).rgb * 2.0 - 1.0) * wz) / wSum);
                        flatCol3 = mix(flatCol3, sideCol, slopeMask);
                        flatN3 = normalize(mix(flatN3, sideN, slopeMask));
                    }
                    col3 = flatCol3 * u_LayerTint[3];
                    tanN3 = flatN3;
                }
                float rough3 = u_LayerRoughness[3];

                // Height-Contrast Splat Blending (sharp organic transitions between leaves, soil, moss & stones)
                vec4 layerHeight = vec4(
                    dot(col0, vec3(0.299, 0.587, 0.114)),
                    dot(col1, vec3(0.299, 0.587, 0.114)),
                    dot(col2, vec3(0.299, 0.587, 0.114)),
                    dot(col3, vec3(0.299, 0.587, 0.114))
                );
                vec4 hb = weights + layerHeight * weights * 0.65;
                float maxH = max(max(hb.x, hb.y), max(hb.z, hb.w)) - 0.18;
                vec4 hWeights = max(hb - vec4(maxH), vec4(0.0));
                float hwSum = hWeights.x + hWeights.y + hWeights.z + hWeights.w;
                weights = (hwSum > 1e-4) ? (hWeights / hwSum) : weights;

                // Blend tangent normals with crisp relief strength and reconstruct orthonormal TBN
                vec3 blendedTanN = normalize(tanN0 * weights.x + tanN1 * weights.y + tanN2 * weights.z + tanN3 * weights.w);
                float normalFade = 1.0 - smoothstep(32.0, 110.0, dist);
                blendedTanN.xy *= 1.45 * normalFade;
                blendedTanN = normalize(blendedTanN);

                vec3 T = vTangent - dot(vTangent, geomN) * geomN;
                float tLen = length(T);
                T = (tLen > 1e-4) ? (T / tLen) : vec3(1.0, 0.0, 0.0);
                vec3 B = normalize(cross(T, geomN));
                mat3 TBN = mat3(T, B, geomN);
                N = normalize(TBN * blendedTanN);

                // Multi-frequency organic ground macro variation (eliminates flat tiling look!)
                float patchA = sin(vFragPos.x * 0.17 + vFragPos.z * 0.13 + sin(vFragPos.z * 0.07) * 1.4);
                float patchB = cos(vFragPos.x * 0.09 - vFragPos.z * 0.21 + 1.4);
                float patchC = sin(vFragPos.x * 0.47 - vFragPos.z * 0.39) * 0.5 + 0.5;
                float macroTone = 1.0 + (patchA * 0.55 + patchB * 0.45) * 0.16;
                vec3 soilShift = mix(vec3(0.92, 0.96, 0.88), vec3(1.06, 0.98, 0.90), patchC);

                albedo = (col0 * weights.x + col1 * weights.y + col2 * weights.z + col3 * weights.w) * macroTone * soilShift;
                roughness = rough0 * weights.x + rough1 * weights.y + rough2 * weights.z + rough3 * weights.w;

                // Micro-cavity & pebble roughness breakup from texture luminance
                float albedoLuma = dot(albedo, vec3(0.2126, 0.7152, 0.0722));
                float cavityVar = clamp(0.68 + albedoLuma * 0.72, 0.55, 1.0);
                roughness = clamp(roughness + (0.5 - albedoLuma) * 0.18 + (patchC - 0.5) * 0.12, 0.25, 0.96);

                // Sample Sheltered Sky Visibility & Indirect Probe Bounce
                float tSkyVis = 1.0;
                if (u_HasLightProbes != 0) {
                    vec3 bSpan = max(u_ProbeBoundsMax - u_ProbeBoundsMin, vec3(0.001));
                    vec3 pUVW = (vFragPos + vec3(0.0, 0.5, 0.0) - u_ProbeBoundsMin) / bSpan;
                    if (pUVW.x >= 0.0 && pUVW.x <= 1.0 && pUVW.y >= 0.0 && pUVW.y <= 1.0 && pUVW.z >= 0.0 && pUVW.z <= 1.0) {
                        tSkyVis = clamp(texture(u_LightProbeTex, pUVW).a, 0.12, 1.0);
                    }
                }

                // Weather-Driven Organic Rain-Dampened Soil & Basin Puddles (Respects u_Wetness + Sheltered Roofs!)
                float wetScale = clamp(max(u_Wetness, 0.18), 0.0, 1.0) * smoothstep(0.35, 0.78, tSkyVis);
                float puddleWave1 = sin(vFragPos.x * 0.37 + vFragPos.z * 0.31 + sin(vFragPos.z * 0.16) * 1.5);
                float puddleWave2 = cos(vFragPos.x * 0.23 - vFragPos.z * 0.41 + cos(vFragPos.x * 0.13) * 1.4);
                float puddleField = (puddleWave1 * 0.5 + puddleWave2 * 0.5) * 0.5 + 0.5;
                float flatGround = smoothstep(0.93, 0.994, geomN.y);
                float dampMask = flatGround * smoothstep(0.48, 0.74, puddleField) * wetScale;
                float puddleMask = flatGround * smoothstep(0.74, 0.89, puddleField) * (1.0 - smoothstep(18.0, 44.0, dist)) * clamp(u_Wetness, 0.08, 1.0) * smoothstep(0.45, 0.82, tSkyVis);

                albedo *= mix(1.0, 0.62, dampMask * 0.40 + puddleMask * 0.55);
                roughness = mix(roughness, 0.38, dampMask * 0.50);
                roughness = mix(roughness, 0.09, puddleMask * 0.85);
                N = normalize(mix(N, geomN, puddleMask * 0.80));
                albedo *= cavityVar;
            }

            // CSM 3 Cascades Selection with Smooth Blending (Extended 96m Far Coverage!)
            float shadow = 0.0;
            if (dist < 5.8) {
                shadow = CalculateShadow(vFragPosLightSpaceNear, u_ShadowMapNear, N, L);
            } else if (dist < 6.8) {
                float sN = CalculateShadow(vFragPosLightSpaceNear, u_ShadowMapNear, N, L);
                float sM = CalculateShadow(vFragPosLightSpaceMid,  u_ShadowMapMid,  N, L);
                shadow = mix(sN, sM, (dist - 5.8) / 1.0);
            } else if (dist < 20.5) {
                shadow = CalculateShadow(vFragPosLightSpaceMid, u_ShadowMapMid, N, L);
            } else if (dist < 23.0) {
                float sM = CalculateShadow(vFragPosLightSpaceMid, u_ShadowMapMid, N, L);
                float sF = CalculateShadow(vFragPosLightSpaceFar, u_ShadowMapFar, N, L);
                shadow = mix(sM, sF, (dist - 20.5) / 2.5);
            } else if (dist < 94.0) {
                shadow = CalculateShadow(vFragPosLightSpaceFar, u_ShadowMapFar, N, L) * (1.0 - smoothstep(82.0, 94.0, dist));
            }

            // Physically-Based Direct Cook-Torrance GGX + Disney Burley Diffuse (Zero Fake Half-Lambert Washout!)
            const float PI_T = 3.14159265359;
            vec3 H = normalize(L + V);
            float NoV = max(dot(N, V), 0.001);
            float NdotL = max(dot(N, L), 0.0);
            float NdotH = max(dot(N, H), 0.0);
            float LoH = max(dot(L, H), 0.0);

            // Horizon micro-shadowing on terrain relief bumps
            float geomNdotL = max(dot(geomN, L), 0.0);
            float microShadow = mix(0.22, 1.0, clamp((NdotL / (geomNdotL + 0.12)) * (geomNdotL * 3.2), 0.0, 1.0));
            float directVis = (1.0 - shadow * 0.96) * microShadow;

            // Smith-GGX Specular
            float a = roughness * roughness;
            float a2 = a * a;
            float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
            float NDF = a2 / max(PI_T * denom * denom, 0.0001);
            float ggxV = NdotL * sqrt(NoV * NoV * (1.0 - a2) + a2);
            float ggxL = NoV * sqrt(NdotL * NdotL * (1.0 - a2) + a2);
            float Vis = 0.5 / max(ggxV + ggxL, 0.001);
            float F0 = mix(0.035, 0.055, clamp((0.35 - roughness) * 2.5, 0.0, 1.0));
            float F = F0 + (1.0 - F0) * pow(clamp(1.0 - LoH, 0.0, 1.0), 5.0);
            vec3 directSpec = clamp(vec3(NDF * Vis * F) * NdotL, vec3(0.0), vec3(8.0)) * u_LightColor * directVis;

            // Disney Burley Diffuse
            float f90 = 0.5 + 2.0 * roughness * LoH * LoH;
            float burley = (1.0 + (f90 - 1.0) * pow(clamp(1.0 - NdotL, 0.0, 1.0), 5.0)) *
                           (1.0 + (f90 - 1.0) * pow(clamp(1.0 - NoV, 0.0, 1.0), 5.0)) / PI_T;
            float slopeAO = mix(1.0, 0.72, clamp((1.0 - geomN.y) * 1.45, 0.0, 1.0));
            vec3 directDiff = albedo * (1.0 - F) * burley * u_LightColor * NdotL * directVis;

            // Physical Sky / HDRI Hemisphere IBL + Sheltered LightProbe GI (Matches pbr_fragment.glsl 1:1!)
            float skyVis = 1.0;
            vec3 probeBounce = vec3(0.0);
            if (u_HasLightProbes != 0) {
                vec3 bSpan = max(u_ProbeBoundsMax - u_ProbeBoundsMin, vec3(0.001));
                vec3 pUVW = (vFragPos + vec3(0.0, 0.5, 0.0) - u_ProbeBoundsMin) / bSpan;
                if (pUVW.x >= 0.0 && pUVW.x <= 1.0 && pUVW.y >= 0.0 && pUVW.y <= 1.0 && pUVW.z >= 0.0 && pUVW.z <= 1.0) {
                    vec4 ps = texture(u_LightProbeTex, pUVW);
                    probeBounce = ps.rgb;
                    skyVis = clamp(ps.a, 0.12, 1.0);
                }
            }

            float dayMask = clamp(dot(u_AmbientColor, vec3(0.333)) * 8.0, 0.0, 1.0);
            float skyHem = clamp(N.y * 0.5 + 0.5, 0.0, 1.0);
            float gndHem = clamp(-N.y * 0.5 + 0.5, 0.0, 1.0);
            vec3 lumenSky = u_AmbientColor * mix(vec3(0.40, 0.52, 0.76), vec3(1.02, 1.05, 1.12), skyHem) * 1.12;
            if (u_HasHDRI != 0) {
                vec3 hdriIrr = min(textureLod(u_HDRIMap, TerrainDirToEquirectUV(N, u_HDRIRotation), 7.5).rgb * max(u_HDRIIntensity, 0.0), vec3(4.0));
                lumenSky = mix(lumenSky, max(hdriIrr * 0.82, u_AmbientColor * 0.88), 0.68);
            }
            lumenSky *= skyVis;
            vec3 lumenGround = min(u_LightColor, vec3(2.8)) * vec3(0.36, 0.28, 0.20) * gndHem * 0.16 * mix(1.0, 0.40, shadow) * mix(0.25, 1.0, skyVis);
            vec3 ambient = albedo * (lumenSky + lumenGround + probeBounce * 0.28) * slopeAO;

            // Sky / HDRI Specular Reflection strictly on damp soil & liquid puddles (Matches actual sky — zero fake blue glow!)
            vec3 refDir = reflect(-V, N);
            refDir.y = abs(refDir.y);
            float smoothness = clamp(1.0 - roughness, 0.0, 1.0);
            float fresnelIBL = F0 + (max(smoothness, F0) - F0) * pow(clamp(1.0 - NoV, 0.0, 1.0), 5.0);
            float goldenT = clamp(1.0 - abs(L.y - 0.10) * 4.2, 0.0, 1.0) * smoothstep(-0.10, 0.02, L.y);
            vec3 skyRefZenith = mix(u_AmbientColor * 1.1, vec3(0.09, 0.24, 0.58), dayMask);
            vec3 skyRefHoriz = mix(u_AmbientColor * 1.4, mix(vec3(0.50, 0.64, 0.82), vec3(0.95, 0.58, 0.28), goldenT * 0.72), dayMask);
            vec3 envRef = mix(skyRefHoriz, skyRefZenith, pow(clamp(max(refDir.y, 0.0), 0.0, 1.0), 0.55));
            if (u_HasHDRI != 0) {
                float mip = clamp(roughness * roughness * 7.0, 0.3, 7.0);
                envRef = min(textureLod(u_HDRIMap, TerrainDirToEquirectUV(refDir, u_HDRIRotation), mip).rgb * max(u_HDRIIntensity, 0.0), vec3(8.0));
            }
            ambient += envRef * fresnelIBL * pow(smoothness, 2.2) * slopeAO * mix(0.20, 1.0, skyVis) * mix(1.0, 0.65, shadow);

            // Local Dynamic Point & Conical Spot Lights (Flashlight + Diya/Brazier Flames) + Lumen GI Bounce + Volumetric Mist Halo
            float wetness = clamp((0.35 - roughness) * 2.5, 0.0, 1.0);
            vec3 localLights = vec3(0.0);
            vec3 localLumenBounce = vec3(0.0);
            vec3 localVolumetric = vec3(0.0);
            vec3 rayDir = (dist > 0.001) ? ((vFragPos - u_ViewPos) / dist) : vec3(0.0, 0.0, -1.0);
            float marchDist = min(dist, 12.0);
            float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
            for (int i = 0; i < 8; ++i) {
                if (i >= u_LocalLightCount) break;
                if (u_LocalLights[i].intensity <= 0.001) continue;
                vec3 pDir = u_LocalLights[i].position - vFragPos;
                float pDist = length(pDir);
                if (pDist < u_LocalLights[i].radius * 1.45 && pDist > 0.001) {
                    pDir /= pDist;
                    float dRatio = pDist / u_LocalLights[i].radius;
                    float smoothCutoff = clamp(1.0 - dRatio * dRatio * dRatio * dRatio, 0.0, 1.0);
                    float attenuation = (smoothCutoff * smoothCutoff) / (pDist * pDist + 1.0);
                    float spotFactor = 1.0;
                    if (u_LocalLights[i].isSpot > 0.5) {
                        float theta = dot(-pDir, normalize(u_LocalLights[i].direction));
                        float eps = max(u_LocalLights[i].innerCos - u_LocalLights[i].outerCos, 0.001);
                        spotFactor = clamp((theta - u_LocalLights[i].outerCos) / eps, 0.0, 1.0);
                        spotFactor = spotFactor * spotFactor * (3.0 - 2.0 * spotFactor);
                    }
                    vec3 radiance = u_LocalLights[i].color * u_LocalLights[i].intensity * attenuation * spotFactor * 3.0;
                    if (i == u_SpotShadowLightIdx && u_HasSpotShadow != 0) {
                        radiance *= (1.0 - CalculateSpotShadow(vFragPos));
                    }
                    float pNdotL = max(dot(N, pDir), 0.0);
                    vec3 pH = normalize(pDir + V);
                    float pNdotH = max(dot(N, pH), 0.0);
                    float pDenom = pNdotH * pNdotH * (a2 - 1.0) + 1.0;
                    float pNDF = a2 / max(PI_T * pDenom * pDenom, 0.0001);
                    float pSpec = clamp(pNDF * 0.25 * F0 * pNdotL, 0.0, 4.0) * (1.0 + wetness * 2.5);
                    localLights += (albedo * (pNdotL / PI_T) + vec3(pSpec)) * radiance;

                    // Subtle diffuse surface bounce across surrounding ground
                    float bounceAtten = 1.0 / (pDist * pDist + 1.5);
                    float shWrap = clamp(dot(N, pDir) * 0.5 + 0.5, 0.2, 1.0);
                    localLumenBounce += albedo * u_LocalLights[i].color * (u_LocalLights[i].intensity * bounceAtten * spotFactor * shWrap * 0.09);
                }

                // Analytical closest-approach volumetric mist halo for point lights & raymarched cone for spot light
                if (u_LocalLights[i].isSpot > 0.5) {
                    const int VSTEPS = 8;
                    float stepLen = marchDist / float(VSTEPS);
                    vec3 spotAccum = vec3(0.0);
                    vec3 sDir = normalize(u_LocalLights[i].direction);
                    float eps = max(u_LocalLights[i].innerCos - u_LocalLights[i].outerCos, 0.001);
                    for (int s = 0; s < VSTEPS; ++s) {
                        float t = (float(s) + ign) * stepLen;
                        vec3 samplePos = u_ViewPos + rayDir * t;
                        vec3 toSample = samplePos - u_LocalLights[i].position;
                        float sDist = length(toSample);
                        if (sDist > 0.35 && sDist < 11.5) {
                            float theta = dot(toSample / sDist, sDir);
                            if (theta > u_LocalLights[i].outerCos) {
                                float cone = clamp((theta - u_LocalLights[i].outerCos) / eps, 0.0, 1.0);
                                cone = pow(cone, 2.2);
                                float att = exp(-sDist * 0.34) / (1.0 + sDist * sDist * 0.25);
                                float vis = 1.0;
                                if (i == u_SpotShadowLightIdx && u_HasSpotShadow != 0) {
                                    vec4 ls = u_SpotLightSpaceMatrix * vec4(samplePos, 1.0);
                                    if (ls.w > 0.0) {
                                        vec3 pc = ls.xyz / ls.w * 0.5 + 0.5;
                                        if (pc.x >= 0.0 && pc.x <= 1.0 && pc.y >= 0.0 && pc.y <= 1.0 && pc.z <= 1.0) {
                                            float sd = texture(u_SpotShadowMap, pc.xy).r;
                                            vis = (pc.z - 0.0015 > sd) ? 0.05 : 1.0;
                                        }
                                    }
                                }
                                spotAccum += u_LocalLights[i].color * u_LocalLights[i].intensity * cone * att * vis * stepLen;
                            }
                        }
                    }
                    localVolumetric += spotAccum * 0.0042 * clamp(u_AtmosphericFogDensity, 0.25, 2.0);
                } else {
                    float tClosest = clamp(dot(u_LocalLights[i].position - u_ViewPos, rayDir), 0.0, min(dist, 24.0));
                    vec3 closestPt = u_ViewPos + rayDir * tClosest;
                    float cDist = length(closestPt - u_LocalLights[i].position);
                    float haloRad = min(u_LocalLights[i].radius * 0.32, 3.2);
                    if (cDist < haloRad) {
                        float cRatio = cDist / max(haloRad, 0.001);
                        float halo = pow(clamp(1.0 - cRatio, 0.0, 1.0), 3.0) / (1.0 + cDist * cDist * 2.8);
                        localVolumetric += u_LocalLights[i].color * u_LocalLights[i].intensity * halo * 0.012 * clamp(u_AtmosphericFogDensity, 0.25, 2.0);
                    }
                }
            }

            vec3 finalColor = directDiff + directSpec + ambient + localLights + localLumenBounce;

            // Exponential Atmospheric Height Fog & Aerial Perspective (Matches pbr_fragment.glsl 1:1)
            float heightDensity = exp(-max(vFragPos.y - u_FogBaseHeight, 0.0) * max(u_FogHeightFalloff, 0.08));
            float fogDensity = 0.0085 * heightDensity * u_AtmosphericFogDensity;
            float maxFog = clamp(0.28 + u_AtmosphericFogDensity * 0.32, 0.0, 0.90);
            float fogStart = 8.0;
            float fogFactor = clamp(1.0 - exp(-max(dist - fogStart, 0.0) * fogDensity), 0.0, maxFog);

            float cosSunView = max(dot(-V, L), 0.0);
            float mieLobe = pow(cosSunView, 8.0) * 0.65;
            float rayleighLobe = pow(cosSunView, 2.0) * 0.28;
            float sunScattering = clamp(mieLobe + rayleighLobe, 0.0, 1.0);

            vec3 fogSunTone = mix(min(u_LightColor, vec3(2.2)) * 0.62, vec3(0.95, 0.68, 0.40) * dayMask, 0.35);
            vec3 fogSkyTone = mix(u_AmbientColor * 1.45, vec3(0.32, 0.44, 0.62) * dayMask, 0.38);
            if (u_HasHDRI != 0) {
                vec3 horizDir = normalize(vec3(-V.x, 0.04, -V.z) + vec3(1e-5, 0.0, 0.0));
                vec3 hdriFog = min(textureLod(u_HDRIMap, TerrainDirToEquirectUV(horizDir, u_HDRIRotation), 5.5).rgb * max(u_HDRIIntensity, 0.0), vec3(2.5));
                fogSkyTone = mix(fogSkyTone, hdriFog * 0.72, 0.82);
            }
            vec3 naturalFog = mix(fogSkyTone, fogSunTone, sunScattering * (u_HasHDRI != 0 ? 0.45 : 1.0));
            vec3 finalFog = mix(naturalFog, u_FogCustomTint, clamp(u_UseCustomFogTint, 0.0, 1.0));
            finalColor = mix(finalColor, finalFog, fogFactor) + localVolumetric;
            finalColor = clamp(finalColor, vec3(0.0), vec3(40.0));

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
    m_LocWetness            = glGetUniformLocation(m_ShaderProgram, "u_Wetness");
    m_LocHDRIMap            = glGetUniformLocation(m_ShaderProgram, "u_HDRIMap");
    m_LocHasHDRI            = glGetUniformLocation(m_ShaderProgram, "u_HasHDRI");
    m_LocHDRIIntensity      = glGetUniformLocation(m_ShaderProgram, "u_HDRIIntensity");
    m_LocHDRIRotation       = glGetUniformLocation(m_ShaderProgram, "u_HDRIRotation");
    m_LocLightProbeTex      = glGetUniformLocation(m_ShaderProgram, "u_LightProbeTex");
    m_LocHasLightProbes     = glGetUniformLocation(m_ShaderProgram, "u_HasLightProbes");
    m_LocProbeBoundsMin     = glGetUniformLocation(m_ShaderProgram, "u_ProbeBoundsMin");
    m_LocProbeBoundsMax     = glGetUniformLocation(m_ShaderProgram, "u_ProbeBoundsMax");

    for (int i = 0; i < MAX_TERRAIN_LIGHTS; ++i) {
        std::string b = "u_LocalLights[" + std::to_string(i) + "].";
        m_LocLocalLightPos[i]    = glGetUniformLocation(m_ShaderProgram, (b + "position").c_str());
        m_LocLocalLightCol[i]    = glGetUniformLocation(m_ShaderProgram, (b + "color").c_str());
        m_LocLocalLightInt[i]    = glGetUniformLocation(m_ShaderProgram, (b + "intensity").c_str());
        m_LocLocalLightRad[i]    = glGetUniformLocation(m_ShaderProgram, (b + "radius").c_str());
        m_LocLocalLightDir[i]    = glGetUniformLocation(m_ShaderProgram, (b + "direction").c_str());
        m_LocLocalLightInner[i]  = glGetUniformLocation(m_ShaderProgram, (b + "innerCos").c_str());
        m_LocLocalLightOuter[i]  = glGetUniformLocation(m_ShaderProgram, (b + "outerCos").c_str());
        m_LocLocalLightIsSpot[i] = glGetUniformLocation(m_ShaderProgram, (b + "isSpot").c_str());
    }
    m_LocLocalLightCount       = glGetUniformLocation(m_ShaderProgram, "u_LocalLightCount");
    m_LocSpotShadowMap         = glGetUniformLocation(m_ShaderProgram, "u_SpotShadowMap");
    m_LocSpotLightSpaceMatrix  = glGetUniformLocation(m_ShaderProgram, "u_SpotLightSpaceMatrix");
    m_LocHasSpotShadow         = glGetUniformLocation(m_ShaderProgram, "u_HasSpotShadow");
    m_LocSpotShadowBias        = glGetUniformLocation(m_ShaderProgram, "u_SpotShadowBias");
    m_LocSpotShadowLightIdx    = glGetUniformLocation(m_ShaderProgram, "u_SpotShadowLightIdx");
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

    // Upload Atmosphere, Wetness, HDRI (Unit 14), & LightProbe 3D (Unit 15)
    glUniform1f(m_LocFogDensity, m_AtmosphericFogDensity);
    glUniform1f(m_LocFogHeightFalloff, m_FogHeightFalloff);
    glUniform1f(m_LocFogBaseHeight, m_FogBaseHeight);
    glUniform3f(m_LocFogCustomTint, m_FogCustomTint.x, m_FogCustomTint.y, m_FogCustomTint.z);
    glUniform1f(m_LocUseCustomFogTint, m_UseCustomFogTint ? 1.0f : 0.0f);
    if (m_LocWetness >= 0) glUniform1f(m_LocWetness, m_Wetness);

    if (m_LocHasHDRI >= 0) glUniform1i(m_LocHasHDRI, m_HDRITex != 0 ? 1 : 0);
    if (m_LocHDRIIntensity >= 0) glUniform1f(m_LocHDRIIntensity, m_HDRIIntensity);
    if (m_LocHDRIRotation >= 0) glUniform1f(m_LocHDRIRotation, ToRadians(m_HDRIRotationDeg));
    if (m_LocHDRIMap >= 0) {
        glActiveTexture(GL_TEXTURE14);
        glBindTexture(GL_TEXTURE_2D, m_HDRITex);
        glUniform1i(m_LocHDRIMap, 14);
    }
    if (m_LocHasLightProbes >= 0) glUniform1i(m_LocHasLightProbes, m_LightProbeTex3D != 0 ? 1 : 0);
    if (m_LocProbeBoundsMin >= 0) glUniform3f(m_LocProbeBoundsMin, m_ProbeBoundsMin.x, m_ProbeBoundsMin.y, m_ProbeBoundsMin.z);
    if (m_LocProbeBoundsMax >= 0) glUniform3f(m_LocProbeBoundsMax, m_ProbeBoundsMax.x, m_ProbeBoundsMax.y, m_ProbeBoundsMax.z);
    if (m_LocLightProbeTex >= 0) {
        glActiveTexture(GL_TEXTURE15);
        glBindTexture(GL_TEXTURE_3D, m_LightProbeTex3D);
        glUniform1i(m_LocLightProbeTex, 15);
    }

    // Upload Local Dynamic Point / Spot Lights & Spot Shadow Map on Unit 13
    glUniform1i(m_LocLocalLightCount, m_LocalLightCount);
    for (int i = 0; i < MAX_TERRAIN_LIGHTS; ++i) {
        glUniform3f(m_LocLocalLightPos[i],    m_LocalLights[i].Position.x, m_LocalLights[i].Position.y, m_LocalLights[i].Position.z);
        glUniform3f(m_LocLocalLightCol[i],    m_LocalLights[i].Color.x,    m_LocalLights[i].Color.y,    m_LocalLights[i].Color.z);
        glUniform1f(m_LocLocalLightInt[i],    m_LocalLights[i].Intensity);
        glUniform1f(m_LocLocalLightRad[i],    m_LocalLights[i].Radius);
        glUniform3f(m_LocLocalLightDir[i],    m_LocalLights[i].Direction.x, m_LocalLights[i].Direction.y, m_LocalLights[i].Direction.z);
        glUniform1f(m_LocLocalLightInner[i],  m_LocalLights[i].InnerCos);
        glUniform1f(m_LocLocalLightOuter[i],  m_LocalLights[i].OuterCos);
        glUniform1f(m_LocLocalLightIsSpot[i], m_LocalLights[i].IsSpot);
    }
    glActiveTexture(GL_TEXTURE13);
    glBindTexture(GL_TEXTURE_2D, m_HasSpotShadow ? m_SpotShadowMap : 0);
    glUniform1i(m_LocSpotShadowMap, 13);
    glUniform1i(m_LocHasSpotShadow, m_HasSpotShadow ? 1 : 0);
    glUniformMatrix4fv(m_LocSpotLightSpaceMatrix, 1, GL_FALSE, m_SpotLightMatrix.m);
    glUniform1f(m_LocSpotShadowBias, m_SpotShadowBias);
    glUniform1i(m_LocSpotShadowLightIdx, m_SpotShadowLightIdx);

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
