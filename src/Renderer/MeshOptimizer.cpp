#include "MeshOptimizer.h"
#include "Model.h"
#include <meshoptimizer.h>
#include <algorithm>
#include <cmath>

namespace Hela {

std::vector<uint32_t> MeshOptimizer::SimplifyMesh(
    const std::vector<ModelVertex>& vertices,
    const std::vector<uint32_t>& indices,
    float targetRatio,
    float maxError,
    bool preserveBorders) {

    if (indices.size() < 12 || targetRatio >= 0.999f || vertices.empty()) {
        return indices;
    }

    const size_t numTris = indices.size() / 3;
    const size_t targetTris = std::max<size_t>(
        4, static_cast<size_t>(std::round(numTris * std::clamp(targetRatio, 0.01f, 1.0f))));
    if (numTris <= targetTris) {
        return indices;
    }

    const size_t targetIndexCount = targetTris * 3;
    std::vector<uint32_t> simplified(indices.size());
    const unsigned int options = preserveBorders ? meshopt_SimplifyLockBorder : 0u;
    float resultError = 0.0f;

    size_t outCount = meshopt_simplify(
        simplified.data(),
        indices.data(),
        indices.size(),
        &vertices[0].Position.x,
        vertices.size(),
        sizeof(ModelVertex),
        targetIndexCount,
        std::clamp(maxError, 0.001f, 1.0f),
        options,
        &resultError
    );

    // Relax border lock if strict topological seams blocked simplification completely
    if ((outCount == 0 || outCount >= indices.size()) && preserveBorders) {
        outCount = meshopt_simplify(
            simplified.data(),
            indices.data(),
            indices.size(),
            &vertices[0].Position.x,
            vertices.size(),
            sizeof(ModelVertex),
            targetIndexCount,
            std::clamp(maxError * 1.5f, 0.01f, 1.0f),
            0u,
            &resultError
        );
    }

    if (outCount < 3) {
        return indices;
    }
    simplified.resize(outCount);

    // Always finish simplified LODs in post-transform vertex cache optimal order
    std::vector<uint32_t> cacheOpt(simplified.size());
    meshopt_optimizeVertexCache(cacheOpt.data(), simplified.data(), simplified.size(), vertices.size());
    return cacheOpt;
}

std::vector<uint32_t> MeshOptimizer::ThinFoliageComponents(
    std::vector<ModelVertex>& vertices,
    const std::vector<uint32_t>& indices,
    float targetRatio,
    bool compensateLeafScale) {

    if (indices.size() < 12 || targetRatio >= 0.999f || vertices.empty()) {
        return indices;
    }

    const size_t vCount = vertices.size();
    const size_t numTris = indices.size() / 3;
    const size_t targetTris = std::max<size_t>(
        4, static_cast<size_t>(std::round(numTris * std::clamp(targetRatio, 0.001f, 1.0f))));
    if (numTris <= targetTris) {
        return indices;
    }

    // Fast O(N) Disjoint Set Union (Union-Find) to isolate every disconnected leaf card / pine needle island
    std::vector<uint32_t> parent(vCount);
    for (size_t i = 0; i < vCount; ++i) {
        parent[i] = static_cast<uint32_t>(i);
    }

    auto findRoot = [&parent](uint32_t x) -> uint32_t {
        uint32_t r = x;
        while (parent[r] != r) {
            r = parent[r];
        }
        while (parent[x] != r) {
            uint32_t next = parent[x];
            parent[x] = r;
            x = next;
        }
        return r;
    };

    auto unite = [&parent, &findRoot](uint32_t a, uint32_t b) {
        uint32_t ra = findRoot(a);
        uint32_t rb = findRoot(b);
        if (ra != rb) {
            if (ra < rb) parent[rb] = ra;
            else parent[ra] = rb;
        }
    };

    for (size_t t = 0; t < numTris; ++t) {
        const uint32_t i0 = indices[t * 3 + 0];
        const uint32_t i1 = indices[t * 3 + 1];
        const uint32_t i2 = indices[t * 3 + 2];
        if (i0 < vCount && i1 < vCount && i2 < vCount) {
            unite(i0, i1);
            unite(i1, i2);
        }
    }

    std::vector<uint32_t> compTriCount(vCount, 0u);
    for (size_t t = 0; t < numTris; ++t) {
        const uint32_t i0 = indices[t * 3 + 0];
        if (i0 < vCount) {
            compTriCount[findRoot(i0)]++;
        }
    }

    // Separate large solid trunk/branch components from leaf/needle/bough islands.
    // Adaptively widen island size threshold (256 -> 2048 -> 16384) when film-grade trees
    // have large connected boughs/twigs (e.g. 500-4000 tri pine boughs) exceeding targetTris.
    uint32_t maxLeafIslandTris = 256u;
    size_t largeTris = 0;
    size_t smallTris = 0;
    const uint32_t candidates[3] = { 256u, 2048u, 16384u };
    for (uint32_t cand : candidates) {
        largeTris = 0;
        smallTris = 0;
        for (size_t i = 0; i < vCount; ++i) {
            const uint32_t c = compTriCount[i];
            if (c == 0) continue;
            if (c > cand) largeTris += c;
            else smallTris += c;
        }
        maxLeafIslandTris = cand;
        if (largeTris <= targetTris && smallTris >= (numTris / 4)) {
            break;
        }
    }

    // If the mesh is mostly one large welded structure rather than leaf/needle islands,
    // use standard QEM edge-collapse simplification instead.
    if (smallTris < (numTris / 4)) {
        return SimplifyMesh(vertices, indices, targetRatio, 0.045f, false);
    }

    const size_t desiredSmallTris = (targetTris > largeTris)
        ? (targetTris - largeTris)
        : std::max<size_t>(targetTris / 2, 128);
    const float smallKeepRatio = std::clamp(
        static_cast<float>(desiredSmallTris) / static_cast<float>(std::max<size_t>(1, smallTris)),
        0.002f, 1.0f
    );
    const uint32_t keepThreshold = static_cast<uint32_t>(std::round(smallKeepRatio * 65535.0f));

    auto hashRoot = [](uint32_t r) noexcept -> uint32_t {
        r = (r ^ 61u) ^ (r >> 16);
        r *= 9u;
        r = r ^ (r >> 4);
        r *= 0x27d4eb2du;
        r = r ^ (r >> 15);
        return r & 0xFFFFu;
    };

    std::vector<uint32_t> keptIndices;
    keptIndices.reserve(std::min(indices.size(), (targetTris + 512) * 3));

    std::vector<uint8_t> keptSmallComp;
    if (compensateLeafScale && smallKeepRatio < 0.75f) {
        keptSmallComp.assign(vCount, 0u);
    }

    for (size_t t = 0; t < numTris; ++t) {
        const uint32_t i0 = indices[t * 3 + 0];
        const uint32_t i1 = indices[t * 3 + 1];
        const uint32_t i2 = indices[t * 3 + 2];
        if (i0 >= vCount || i1 >= vCount || i2 >= vCount) continue;

        const uint32_t root = findRoot(i0);
        const bool isLarge = compTriCount[root] > maxLeafIslandTris;
        if (isLarge || hashRoot(root) <= keepThreshold) {
            keptIndices.push_back(i0);
            keptIndices.push_back(i1);
            keptIndices.push_back(i2);
            if (!isLarge && !keptSmallComp.empty()) {
                keptSmallComp[root] = 1u;
            }
        }
    }

    if (keptIndices.size() < 3) {
        return indices;
    }

    // Gently boost kept leaf/needle cluster scale around each cluster's centroid on LOD0 mega-cap
    // so canopies remain visually full and dense despite massive triangle reduction.
    if (compensateLeafScale && !keptSmallComp.empty()) {
        const float scaleBoost = std::clamp(std::pow(1.0f / std::max(0.004f, smallKeepRatio), 0.16f), 1.0f, 1.55f);
        if (scaleBoost > 1.02f) {
            std::vector<Vec3> centroidSum(vCount, Vec3{0.0f, 0.0f, 0.0f});
            std::vector<uint32_t> centroidCnt(vCount, 0u);
            for (size_t i = 0; i < vCount; ++i) {
                const uint32_t r = findRoot(static_cast<uint32_t>(i));
                if (keptSmallComp[r]) {
                    centroidSum[r] = centroidSum[r] + vertices[i].Position;
                    centroidCnt[r]++;
                }
            }
            for (size_t i = 0; i < vCount; ++i) {
                const uint32_t r = findRoot(static_cast<uint32_t>(i));
                if (keptSmallComp[r] && centroidCnt[r] > 0) {
                    const Vec3 c = centroidSum[r] * (1.0f / static_cast<float>(centroidCnt[r]));
                    vertices[i].Position = c + (vertices[i].Position - c) * scaleBoost;
                }
            }
        }
    }

    std::vector<uint32_t> cacheOpt(keptIndices.size());
    meshopt_optimizeVertexCache(cacheOpt.data(), keptIndices.data(), keptIndices.size(), vCount);
    return cacheOpt;
}

void MeshOptimizer::GenerateLODLevels(
    const std::vector<ModelVertex>& vertices,
    const std::vector<uint32_t>& baseIndices,
    std::vector<std::vector<uint32_t>>& outLODIndices,
    const LODGenerationConfig& config) {

    outLODIndices.clear();
    const size_t baseTriangles = baseIndices.size() / 3;

    if (baseTriangles < config.MinTrianglesForLOD) {
        return;
    }

    outLODIndices.resize(3); // LOD 1, LOD 2, LOD 3
    const std::vector<uint32_t>* prevIndices = &baseIndices;
    for (int lod = 0; lod < 3; ++lod) {
        const float stepRatio = (lod == 0) ? config.Ratios[0] : (config.Ratios[lod] / config.Ratios[lod - 1]);
        outLODIndices[lod] = SimplifyMesh(
            vertices,
            *prevIndices,
            stepRatio,
            config.MaxErrors[lod],
            config.PreserveBorders
        );

        if (outLODIndices[lod].empty() || outLODIndices[lod].size() >= prevIndices->size()) {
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

    const float effectiveRadius = std::max(0.40f, boundingRadius);
    float metric = distanceToCamera / effectiveRadius;

    if (isShadowPass) {
        metric *= 2.40f;
    }

    int lod = 0;
    if (metric < 10.0f) {
        lod = 0;
    } else if (metric < 32.0f) {
        lod = 1;
    } else if (metric < 70.0f) {
        lod = 2;
    } else {
        lod = 3;
    }

    if (isShadowPass && lod == 0 && metric >= 7.5f) {
        lod = 1;
    }

    return std::clamp(lod, 0, maxLODAvailable);
}

MeshOptimizer::LODSelection MeshOptimizer::CalculateLODWithCrossfade(
    float distanceToCamera,
    float boundingRadius,
    int maxLODAvailable,
    float transitionBandFraction) {

    LODSelection sel{};
    if (maxLODAvailable <= 0) return sel;

    const int maxLod = std::clamp(maxLODAvailable, 0, 3);
    const float effectiveRadius = std::max(0.40f, boundingRadius);
    const float metric = std::max(0.0f, distanceToCamera) / effectiveRadius;
    const float band = std::clamp(transitionBandFraction, 0.02f, 0.35f);

    static constexpr float kThresholds[3] = { 10.0f, 32.0f, 70.0f };

    // Check transition bands around each active LOD boundary
    for (int boundary = 0; boundary < maxLod; ++boundary) {
        const float tCenter = kThresholds[boundary];
        const float halfWidth = tCenter * band;
        const float lo = tCenter - halfWidth;
        const float hi = tCenter + halfWidth;
        if (metric >= lo && metric <= hi) {
            const float alpha = std::clamp((metric - lo) / std::max(hi - lo, 0.0001f), 0.0f, 1.0f);
            sel.PrimaryLOD = boundary;
            sel.SecondaryLOD = boundary + 1;
            sel.CrossfadeFactor = alpha;
            return sel;
        }
    }

    int lod = 0;
    if (metric < kThresholds[0]) lod = 0;
    else if (metric < kThresholds[1]) lod = 1;
    else if (metric < kThresholds[2]) lod = 2;
    else lod = 3;

    sel.PrimaryLOD = std::clamp(lod, 0, maxLod);
    sel.SecondaryLOD = -1;
    sel.CrossfadeFactor = 0.0f;
    return sel;
}

void MeshOptimizer::OptimizeVertexCacheAndOverdraw(
    const std::vector<ModelVertex>& vertices,
    std::vector<uint32_t>& indices,
    float overdrawThreshold) {

    if (vertices.empty() || indices.size() < 3 || (indices.size() % 3) != 0) return;
    std::vector<uint32_t> tmp(indices.size());
    meshopt_optimizeVertexCache(tmp.data(), indices.data(), indices.size(), vertices.size());
    meshopt_optimizeOverdraw(
        indices.data(),
        tmp.data(),
        tmp.size(),
        &vertices[0].Position.x,
        vertices.size(),
        sizeof(ModelVertex),
        std::clamp(overdrawThreshold, 1.0f, 3.0f)
    );
}

void MeshOptimizer::OptimizeStaticMeshFetch(
    std::vector<ModelVertex>& vertices,
    std::vector<uint32_t>& indices) {

    if (vertices.empty() || indices.size() < 3 || (indices.size() % 3) != 0) return;
    OptimizeVertexCacheAndOverdraw(vertices, indices, 1.05f);
    std::vector<ModelVertex> remapped(vertices.size());
    const size_t uniqueVerts = meshopt_optimizeVertexFetch(
        remapped.data(),
        indices.data(),
        indices.size(),
        vertices.data(),
        vertices.size(),
        sizeof(ModelVertex)
    );
    remapped.resize(uniqueVerts);
    vertices.swap(remapped);
}

MeshletBuildResult MeshOptimizer::BuildMeshlets(
    const std::vector<ModelVertex>& vertices,
    const std::vector<uint32_t>& indices,
    size_t maxVertices,
    size_t maxTriangles) {

    MeshletBuildResult res;
    if (vertices.empty() || indices.size() < 3 || (indices.size() % 3) != 0) return res;

    maxVertices = std::clamp<size_t>(maxVertices, 16u, 256u);
    maxTriangles = std::clamp<size_t>(maxTriangles & ~size_t(3), 4u, 512u);

    const size_t maxMeshlets = meshopt_buildMeshletsBound(indices.size(), maxVertices, maxTriangles);
    std::vector<meshopt_Meshlet> rawMeshlets(maxMeshlets);
    res.MeshletVertices.resize(maxMeshlets * maxVertices);
    res.MeshletTriangles.resize(maxMeshlets * maxTriangles * 3);

    const size_t count = meshopt_buildMeshlets(
        rawMeshlets.data(),
        res.MeshletVertices.data(),
        res.MeshletTriangles.data(),
        indices.data(),
        indices.size(),
        &vertices[0].Position.x,
        vertices.size(),
        sizeof(ModelVertex),
        maxVertices,
        maxTriangles,
        0.25f
    );
    if (count == 0) {
        res.MeshletVertices.clear();
        res.MeshletTriangles.clear();
        return res;
    }

    const meshopt_Meshlet& last = rawMeshlets[count - 1];
    res.MeshletVertices.resize(last.vertex_offset + last.vertex_count);
    res.MeshletTriangles.resize(last.triangle_offset + ((last.triangle_count * 3u + 3u) & ~3u));
    res.Clusters.reserve(count);

    for (size_t i = 0; i < count; ++i) {
        const meshopt_Meshlet& m = rawMeshlets[i];
        meshopt_optimizeMeshlet(
            &res.MeshletVertices[m.vertex_offset],
            &res.MeshletTriangles[m.triangle_offset],
            m.triangle_count,
            m.vertex_count
        );
        const meshopt_Bounds b = meshopt_computeMeshletBounds(
            &res.MeshletVertices[m.vertex_offset],
            &res.MeshletTriangles[m.triangle_offset],
            m.triangle_count,
            &vertices[0].Position.x,
            vertices.size(),
            sizeof(ModelVertex)
        );

        MeshletCluster c;
        c.VertexOffset = m.vertex_offset;
        c.TriangleOffset = m.triangle_offset;
        c.VertexCount = m.vertex_count;
        c.TriangleCount = m.triangle_count;
        c.BoundsCenter = { b.center[0], b.center[1], b.center[2] };
        c.BoundsRadius = b.radius;
        c.ConeAxis = { b.cone_axis[0], b.cone_axis[1], b.cone_axis[2] };
        c.ConeCutoff = b.cone_cutoff;
        res.Clusters.push_back(c);
    }

    return res;
}

} // namespace Hela
