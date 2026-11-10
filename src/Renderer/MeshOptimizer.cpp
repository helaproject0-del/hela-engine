#include "MeshOptimizer.h"
#include "Model.h"
#include <unordered_map>
#include <unordered_set>
#include <cmath>
#include <iostream>

namespace Hela {

namespace {

// Symmetric 4x4 Quadric Matrix (10 unique entries)
struct SymmetricMatrix {
    double m[10];

    SymmetricMatrix() {
        for (int i = 0; i < 10; ++i) m[i] = 0.0;
    }

    SymmetricMatrix(double a, double b, double c, double d) {
        m[0] = a * a;  m[1] = a * b;  m[2] = a * c;  m[3] = a * d;
                       m[4] = b * b;  m[5] = b * c;  m[6] = b * d;
                                      m[7] = c * c;  m[8] = c * d;
                                                     m[9] = d * d;
    }

    SymmetricMatrix operator+(const SymmetricMatrix& n) const {
        SymmetricMatrix res;
        for (int i = 0; i < 10; ++i) res.m[i] = m[i] + n.m[i];
        return res;
    }

    SymmetricMatrix& operator+=(const SymmetricMatrix& n) {
        for (int i = 0; i < 10; ++i) m[i] += n.m[i];
        return *this;
    }

    SymmetricMatrix operator*(double s) const {
        SymmetricMatrix res;
        for (int i = 0; i < 10; ++i) res.m[i] = m[i] * s;
        return res;
    }

    [[nodiscard]] double Evaluate(double x, double y, double z) const noexcept {
        return m[0] * x * x + 2.0 * m[1] * x * y + 2.0 * m[2] * x * z + 2.0 * m[3] * x
                            +       m[4] * y * y + 2.0 * m[5] * y * z + 2.0 * m[6] * y
                                                 +       m[7] * z * z + 2.0 * m[8] * z
                                                                      +       m[9];
    }
};

struct EdgeKey {
    uint32_t u;
    uint32_t v;

    bool operator==(const EdgeKey& other) const noexcept {
        return u == other.u && v == other.v;
    }
};

struct EdgeKeyHash {
    size_t operator()(const EdgeKey& k) const noexcept {
        return (static_cast<size_t>(k.u) * 2654435761ULL) ^ (static_cast<size_t>(k.v) * 2246822519ULL);
    }
};

struct SimplificationTriangle {
    uint32_t v[3] = {0, 0, 0};
    double err[3] = {0.0, 0.0, 0.0};
    bool deleted = false;
    Vec3 normal = {0.0f, 1.0f, 0.0f};
};

} // namespace

std::vector<uint32_t> MeshOptimizer::SimplifyMesh(
    const std::vector<ModelVertex>& vertices,
    const std::vector<uint32_t>& indices,
    float targetRatio,
    float maxError,
    bool preserveBorders) {

    if (indices.size() < 12 || targetRatio >= 0.999f || vertices.empty()) {
        return indices;
    }

    const size_t numVerts = vertices.size();
    const size_t numTris = indices.size() / 3;
    const size_t targetTris = std::max<size_t>(4, static_cast<size_t>(std::round(numTris * std::clamp(targetRatio, 0.01f, 1.0f))));

    if (numTris <= targetTris) {
        return indices;
    }

    std::vector<SimplificationTriangle> triangles(numTris);
    std::vector<SymmetricMatrix> quadrics(numVerts);
    std::vector<std::vector<uint32_t>> vertexTriangles(numVerts);

    // Track edge occurrence frequency to identify mesh boundary edges
    std::unordered_map<EdgeKey, int, EdgeKeyHash> edgeFrequency;
    edgeFrequency.reserve(indices.size());

    auto makeEdgeKey = [](uint32_t a, uint32_t b) -> EdgeKey {
        return a < b ? EdgeKey{a, b} : EdgeKey{b, a};
    };

    // 1. Compute initial triangle normals and plane quadrics
    for (size_t t = 0; t < numTris; ++t) {
        auto& tri = triangles[t];
        tri.v[0] = indices[t * 3 + 0];
        tri.v[1] = indices[t * 3 + 1];
        tri.v[2] = indices[t * 3 + 2];

        if (tri.v[0] >= numVerts || tri.v[1] >= numVerts || tri.v[2] >= numVerts) {
            tri.deleted = true;
            continue;
        }

        const Vec3& p0 = vertices[tri.v[0]].Position;
        const Vec3& p1 = vertices[tri.v[1]].Position;
        const Vec3& p2 = vertices[tri.v[2]].Position;

        Vec3 e1 = p1 - p0;
        Vec3 e2 = p2 - p0;
        Vec3 norm = Vec3::Cross(e1, e2);
        float len = norm.Length();

        if (len <= 1e-12f) {
            tri.deleted = true;
            continue;
        }

        tri.normal = norm * (1.0f / len);
        double d = -static_cast<double>(Vec3::Dot(tri.normal, p0));
        double area = len * 0.5;

        SymmetricMatrix K(tri.normal.x, tri.normal.y, tri.normal.z, d);
        K = K * area; // Area-weighted quadric for superior surface preservation

        quadrics[tri.v[0]] += K;
        quadrics[tri.v[1]] += K;
        quadrics[tri.v[2]] += K;

        vertexTriangles[tri.v[0]].push_back(static_cast<uint32_t>(t));
        vertexTriangles[tri.v[1]].push_back(static_cast<uint32_t>(t));
        vertexTriangles[tri.v[2]].push_back(static_cast<uint32_t>(t));

        if (preserveBorders) {
            edgeFrequency[makeEdgeKey(tri.v[0], tri.v[1])]++;
            edgeFrequency[makeEdgeKey(tri.v[1], tri.v[2])]++;
            edgeFrequency[makeEdgeKey(tri.v[2], tri.v[0])]++;
        }
    }

    // Heavy penalty for vertices lying on boundary/silhouette edges
    std::vector<bool> isBoundary(numVerts, false);
    if (preserveBorders) {
        for (const auto& [edge, freq] : edgeFrequency) {
            if (freq == 1) {
                isBoundary[edge.u] = true;
                isBoundary[edge.v] = true;
            }
        }
    }

    size_t activeTriangles = 0;
    for (const auto& tri : triangles) {
        if (!tri.deleted) activeTriangles++;
    }

    // 2. Multi-Pass Edge Collapse Iteration
    const int maxIterations = 16;
    for (int iter = 0; iter < maxIterations; ++iter) {
        if (activeTriangles <= targetTris) break;

        // Progressive error threshold scaling
        double threshold = maxError * std::pow(static_cast<double>(iter + 1) / maxIterations, 2.5);

        // Pre-calculate edge collapse costs for all active triangles
        for (size_t t = 0; t < numTris; ++t) {
            auto& tri = triangles[t];
            if (tri.deleted) continue;

            for (int e = 0; e < 3; ++e) {
                uint32_t u = tri.v[e];
                uint32_t v = tri.v[(e + 1) % 3];

                SymmetricMatrix Q = quadrics[u] + quadrics[v];
                const Vec3& pu = vertices[u].Position;
                const Vec3& pv = vertices[v].Position;

                double errU = Q.Evaluate(pu.x, pu.y, pu.z);
                double errV = Q.Evaluate(pv.x, pv.y, pv.z);

                if (isBoundary[u] && !isBoundary[v]) errU += 100.0;
                if (isBoundary[v] && !isBoundary[u]) errV += 100.0;
                if (isBoundary[u] && isBoundary[v]) {
                    errU += 10.0;
                    errV += 10.0;
                }

                tri.err[e] = std::min(errU, errV);
            }
        }

        // Try collapsing edges below current threshold
        for (size_t t = 0; t < numTris; ++t) {
            if (activeTriangles <= targetTris) break;
            auto& tri = triangles[t];
            if (tri.deleted) continue;

            for (int e = 0; e < 3; ++e) {
                if (tri.err[e] > threshold) continue;

                uint32_t u = tri.v[e];
                uint32_t v = tri.v[(e + 1) % 3];

                if (u == v) continue;

                // Determine best collapse direction (half-edge collapse)
                SymmetricMatrix Q = quadrics[u] + quadrics[v];
                const Vec3& pu = vertices[u].Position;
                const Vec3& pv = vertices[v].Position;
                double errU = Q.Evaluate(pu.x, pu.y, pu.z);
                double errV = Q.Evaluate(pv.x, pv.y, pv.z);

                // Let u be collapsed into v (u -> v)
                uint32_t src = (errV <= errU) ? u : v;
                uint32_t dst = (errV <= errU) ? v : u;

                if (preserveBorders && isBoundary[src] && !isBoundary[dst]) {
                    continue; // Do not collapse boundary into interior
                }

                const Vec3& pDst = vertices[dst].Position;

                // Check for normal flipping in all neighboring triangles
                bool normalFlipped = false;
                for (uint32_t neighborIdx : vertexTriangles[src]) {
                    const auto& neighbor = triangles[neighborIdx];
                    if (neighbor.deleted) continue;
                    if (neighbor.v[0] == dst || neighbor.v[1] == dst || neighbor.v[2] == dst) {
                        continue; // This triangle will be deleted, no need to check
                    }

                    // Find non-collapsed vertices
                    uint32_t vOther1 = 0, vOther2 = 0;
                    if (neighbor.v[0] == src)      { vOther1 = neighbor.v[1]; vOther2 = neighbor.v[2]; }
                    else if (neighbor.v[1] == src) { vOther1 = neighbor.v[2]; vOther2 = neighbor.v[0]; }
                    else                           { vOther1 = neighbor.v[0]; vOther2 = neighbor.v[1]; }

                    Vec3 oldN = neighbor.normal;
                    Vec3 eA = vertices[vOther1].Position - pDst;
                    Vec3 eB = vertices[vOther2].Position - pDst;
                    Vec3 newN = Vec3::Cross(eA, eB);
                    float newLen = newN.Length();

                    if (newLen <= 1e-12f || Vec3::Dot(oldN, newN * (1.0f / newLen)) < 0.25f) {
                        normalFlipped = true;
                        break;
                    }
                }

                if (normalFlipped) continue;

                // Perform Edge Collapse: collapse src -> dst
                for (uint32_t neighborIdx : vertexTriangles[src]) {
                    auto& neighbor = triangles[neighborIdx];
                    if (neighbor.deleted) continue;

                    if (neighbor.v[0] == dst || neighbor.v[1] == dst || neighbor.v[2] == dst) {
                        neighbor.deleted = true;
                        activeTriangles--;
                    } else {
                        if (neighbor.v[0] == src) neighbor.v[0] = dst;
                        if (neighbor.v[1] == src) neighbor.v[1] = dst;
                        if (neighbor.v[2] == src) neighbor.v[2] = dst;

                        Vec3 eA = vertices[neighbor.v[1]].Position - vertices[neighbor.v[0]].Position;
                        Vec3 eB = vertices[neighbor.v[2]].Position - vertices[neighbor.v[0]].Position;
                        Vec3 norm = Vec3::Cross(eA, eB);
                        float len = norm.Length();
                        if (len > 1e-12f) neighbor.normal = norm * (1.0f / len);

                        vertexTriangles[dst].push_back(neighborIdx);
                    }
                }

                quadrics[dst] += quadrics[src];
                vertexTriangles[src].clear();
                break; // Move to next triangle
            }
        }
    }

    // 3. Compact remaining active triangles into final index buffer
    std::vector<uint32_t> outIndices;
    outIndices.reserve(activeTriangles * 3);

    for (const auto& tri : triangles) {
        if (!tri.deleted && tri.v[0] != tri.v[1] && tri.v[1] != tri.v[2] && tri.v[2] != tri.v[0]) {
            outIndices.push_back(tri.v[0]);
            outIndices.push_back(tri.v[1]);
            outIndices.push_back(tri.v[2]);
        }
    }

    return outIndices;
}

void MeshOptimizer::GenerateLODLevels(
    const std::vector<ModelVertex>& vertices,
    const std::vector<uint32_t>& baseIndices,
    std::vector<std::vector<uint32_t>>& outLODIndices,
    const LODGenerationConfig& config) {

    outLODIndices.clear();
    const size_t baseTriangles = baseIndices.size() / 3;

    // Small meshes don't benefit from LOD simplification
    if (baseTriangles < config.MinTrianglesForLOD) {
        return;
    }

    outLODIndices.resize(3); // LOD 1, LOD 2, LOD 3

    // Successive hierarchical decimation (LOD 1 -> LOD 2 -> LOD 3)
    const std::vector<uint32_t>* prevIndices = &baseIndices;
    for (int lod = 0; lod < 3; ++lod) {
        float stepRatio = (lod == 0) ? config.Ratios[0] : (config.Ratios[lod] / config.Ratios[lod - 1]);
        outLODIndices[lod] = SimplifyMesh(
            vertices,
            *prevIndices,
            stepRatio,
            config.MaxErrors[lod],
            config.PreserveBorders
        );

        // If simplification didn't produce enough reduction or failed, fall back
        if (outLODIndices[lod].size() >= prevIndices->size()) {
            outLODIndices[lod] = *prevIndices;
        }
        prevIndices = &outLODIndices[lod];
    }
}

int MeshOptimizer::CalculateOptimalLOD(
    float distanceToCamera,
    float boundingRadius,
    bool isShadowPass,
    int maxLODAvailable) {

    if (maxLODAvailable <= 0) return 0;

    // Screen-space metric: ratio of distance to apparent size
    const float effectiveRadius = std::max(0.40f, boundingRadius);
    float metric = distanceToCamera / effectiveRadius;

    // In shadow passes, distant cascades bias to higher LODs since only silhouettes matter
    if (isShadowPass) {
        metric *= 1.85f;
    }

    int lod = 0;
    if (metric < 16.0f) {
        lod = 0; // High-detail / close-up
    } else if (metric < 40.0f) {
        lod = 1; // 50% polygons
    } else if (metric < 85.0f) {
        lod = 2; // 25% polygons
    } else {
        lod = 3; // 10% polygons
    }

    return std::clamp(lod, 0, maxLODAvailable);
}

} // namespace Hela
