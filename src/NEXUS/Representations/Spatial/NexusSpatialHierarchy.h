#pragma once

#include <vector>
#include <cstdint>
#include <cstddef>
#include <algorithm>
#include <cmath>
#include "../../Core/NexusTypes.h"
#include "../Gaussian/GaussianData.h"
#include "../../Renderer/NexusRasterizerCommon.h"

namespace Hela::NEXUS {

// Plane in Hessian normal form: Normal . X + Distance = 0
// Inside/halfspace is Normal . X + Distance >= 0
struct FrustumPlane {
    Vec3 Normal = { 0.0f, 0.0f, 0.0f };
    float Distance = 0.0f;
};

// 6-Plane Viewing Frustum for Hierarchical Frustum Culling
struct CameraFrustum {
    FrustumPlane Planes[6]; // 0: Left, 1: Right, 2: Bottom, 3: Top, 4: Near, 5: Far

    // Extracts frustum planes from a combined transformation matrix (e.g. Proj * View * World)
    // using the Gribb-Hartmann algorithm. Planes are in the local coordinate space of the matrix input.
    void Extract(const Mat4& m, bool zeroToOneDepth = false) noexcept {
        // Mat4 is column-major: m.m[col * 4 + row]
        // Left: row 3 + row 0
        Planes[0].Normal = { m.m[3] + m.m[0], m.m[7] + m.m[4], m.m[11] + m.m[8] };
        Planes[0].Distance = m.m[15] + m.m[12];

        // Right: row 3 - row 0
        Planes[1].Normal = { m.m[3] - m.m[0], m.m[7] - m.m[4], m.m[11] - m.m[8] };
        Planes[1].Distance = m.m[15] - m.m[12];

        // Bottom: row 3 + row 1
        Planes[2].Normal = { m.m[3] + m.m[1], m.m[7] + m.m[5], m.m[11] + m.m[9] };
        Planes[2].Distance = m.m[15] + m.m[13];

        // Top: row 3 - row 1
        Planes[3].Normal = { m.m[3] - m.m[1], m.m[7] - m.m[5], m.m[11] - m.m[9] };
        Planes[3].Distance = m.m[15] - m.m[13];

        // Near: row 2 for Vulkan/D3D12 [0, w]; row 3 + row 2 for OpenGL [-w, w]
        if (zeroToOneDepth) {
            Planes[4].Normal = { m.m[2], m.m[6], m.m[10] };
            Planes[4].Distance = m.m[14];
        } else {
            Planes[4].Normal = { m.m[3] + m.m[2], m.m[7] + m.m[6], m.m[11] + m.m[10] };
            Planes[4].Distance = m.m[15] + m.m[14];
        }

        // Far: row 3 - row 2
        Planes[5].Normal = { m.m[3] - m.m[2], m.m[7] - m.m[6], m.m[11] - m.m[10] };
        Planes[5].Distance = m.m[15] - m.m[14];

        // Normalize plane equations
        for (int i = 0; i < 6; ++i) {
            float lenSq = Planes[i].Normal.LengthSquared();
            if (lenSq > 1e-12f) {
                float invLen = 1.0f / std::sqrt(lenSq);
                Planes[i].Normal.x *= invLen;
                Planes[i].Normal.y *= invLen;
                Planes[i].Normal.z *= invLen;
                Planes[i].Distance *= invLen;
            }
        }
    }

    // Fast Axis-Aligned Bounding Box test against all 6 planes
    // Returns:
    //   0 = Outside (culled)
    //   1 = Intersects frustum (partially visible)
    //   2 = Fully inside frustum (unconditionally accepted)
    [[nodiscard]] int TestAABB(const AxisAlignedBoundingBox& aabb) const noexcept {
        bool fullyInside = true;
        for (int i = 0; i < 6; ++i) {
            const auto& pl = Planes[i];

            // p-vertex: farthest point along the plane normal
            Vec3 p {
                (pl.Normal.x >= 0.0f) ? aabb.Max.x : aabb.Min.x,
                (pl.Normal.y >= 0.0f) ? aabb.Max.y : aabb.Min.y,
                (pl.Normal.z >= 0.0f) ? aabb.Max.z : aabb.Min.z
            };

            if (pl.Normal.x * p.x + pl.Normal.y * p.y + pl.Normal.z * p.z + pl.Distance < 0.0f) {
                return 0; // Outside this plane -> completely culled
            }

            // n-vertex: closest point along the plane normal
            Vec3 n {
                (pl.Normal.x >= 0.0f) ? aabb.Min.x : aabb.Max.x,
                (pl.Normal.y >= 0.0f) ? aabb.Min.y : aabb.Max.y,
                (pl.Normal.z >= 0.0f) ? aabb.Min.z : aabb.Max.z
            };

            if (pl.Normal.x * n.x + pl.Normal.y * n.y + pl.Normal.z * n.z + pl.Distance < 0.0f) {
                fullyInside = false; // Intersects this plane
            }
        }
        return fullyInside ? 2 : 1;
    }
};

// Leaf cluster holding a spatially coherent block of Gaussians (default K = 128)
struct SpatialCluster {
    AxisAlignedBoundingBox Bounds;
    uint32_t FirstIndex = 0;  // Offset into m_SortedIndices
    uint32_t Count = 0;       // Number of Gaussians in this leaf cluster
    float MaxRadius = 0.0f;   // Maximum 3D extent of Gaussians in this cluster
};

// Coarse bounding node grouping multiple leaf clusters (default M = 8 clusters = 1024 Gaussians)
struct CoarseNode {
    AxisAlignedBoundingBox Bounds;
    uint32_t FirstCluster = 0; // Index into m_Clusters
    uint32_t ClusterCount = 0; // Number of clusters in this coarse node
};

// Hierarchical Morton-coded spatial data structure for high-performance Gaussian culling.
// Builds a 2-level bounding volume hierarchy (Coarse Nodes -> Leaf Clusters -> Gaussian Points)
// preserving spatial cache locality and original model indexing.
class NexusSpatialHierarchy {
public:
    NexusSpatialHierarchy() = default;
    ~NexusSpatialHierarchy() = default;

    // Constructs the spatial hierarchy from a Gaussian model.
    // Preserves the original model.Points array by sorting only internal index mappings.
    void Build(const GaussianModel& model, size_t clusterSize = 128) {
        m_Clusters.clear();
        m_CoarseNodes.clear();
        m_SortedIndices.clear();
        m_IdentityOrder = false;

        const size_t totalCount = model.Count();
        if (totalCount == 0) return;

        m_SortedIndices.resize(totalCount);

        struct MortonEntry {
            uint32_t Code;
            uint32_t OriginalIndex;
        };
        std::vector<MortonEntry> entries(totalCount);

        AxisAlignedBoundingBox box = model.Bounds;
        if (!box.IsValid()) {
            box.Reset();
            for (const auto& pt : model.Points) {
                box.Encapsulate(pt.Position);
            }
        }
        // Expand slightly to guarantee (pos - min) / size in [0, 1)
        box.Min -= Vec3(0.01f, 0.01f, 0.01f);
        box.Max += Vec3(0.01f, 0.01f, 0.01f);

        for (size_t i = 0; i < totalCount; ++i) {
            entries[i].Code = ComputeMorton3D(model.Points[i].Position.x,
                                              model.Points[i].Position.y,
                                              model.Points[i].Position.z, box);
            entries[i].OriginalIndex = static_cast<uint32_t>(i);
        }

        // Deterministic sort: Morton code ascending with original index tie-breaker
        std::sort(entries.begin(), entries.end(), [](const MortonEntry& a, const MortonEntry& b) noexcept {
            if (a.Code != b.Code) return a.Code < b.Code;
            return a.OriginalIndex < b.OriginalIndex;
        });

        bool naturallyIdentity = true;
        for (size_t i = 0; i < totalCount; ++i) {
            uint32_t orig = entries[i].OriginalIndex;
            m_SortedIndices[i] = orig;
            if (orig != static_cast<uint32_t>(i)) {
                naturallyIdentity = false;
            }
        }
        m_IdentityOrder = naturallyIdentity;

        // Build leaf clusters
        size_t numClusters = (totalCount + clusterSize - 1) / clusterSize;
        m_Clusters.resize(numClusters);

        for (size_t c = 0; c < numClusters; ++c) {
            size_t start = c * clusterSize;
            size_t end = std::min(start + clusterSize, totalCount);

            auto& cluster = m_Clusters[c];
            cluster.Bounds.Reset();
            cluster.FirstIndex = static_cast<uint32_t>(start);
            cluster.Count = static_cast<uint32_t>(end - start);
            cluster.MaxRadius = 0.0f;

            for (size_t j = start; j < end; ++j) {
                uint32_t origIdx = m_SortedIndices[j];
                const auto& pt = model.Points[origIdx];
                // 3-sigma bounding extent in meters
                float r3D = 3.0f * std::max({ pt.Scale.x, pt.Scale.y, pt.Scale.z });
                cluster.MaxRadius = std::max(cluster.MaxRadius, r3D);

                cluster.Bounds.Encapsulate(pt.Position + Vec3(r3D, r3D, r3D));
                cluster.Bounds.Encapsulate(pt.Position - Vec3(r3D, r3D, r3D));
            }
        }

        // Build coarse nodes (8 clusters per coarse node = 1024 Gaussians)
        const size_t coarseGroupSize = 8;
        size_t numCoarse = (numClusters + coarseGroupSize - 1) / coarseGroupSize;
        m_CoarseNodes.resize(numCoarse);

        for (size_t n = 0; n < numCoarse; ++n) {
            size_t cStart = n * coarseGroupSize;
            size_t cEnd = std::min(cStart + coarseGroupSize, numClusters);

            auto& node = m_CoarseNodes[n];
            node.Bounds.Reset();
            node.FirstCluster = static_cast<uint32_t>(cStart);
            node.ClusterCount = static_cast<uint32_t>(cEnd - cStart);

            for (size_t c = cStart; c < cEnd; ++c) {
                node.Bounds.Encapsulate(m_Clusters[c].Bounds);
            }
        }
    }

    // Builds the spatial hierarchy AND reorders `model` in place into Morton-cluster order,
    // eliminating per-splat index indirection and L3/TLB thrashing during cluster traversal and SH evaluation.
    void BuildSpatiallyOrdered(GaussianModel& model, size_t clusterSize = 128) {
        Build(model, clusterSize);
        if (!m_IdentityOrder && !m_SortedIndices.empty()) {
            model.ReorderByPermutation(m_SortedIndices);
            std::vector<uint32_t>().swap(m_SortedIndices);
            m_IdentityOrder = true;
        }
    }

    [[nodiscard]] bool IsIdentityOrder() const noexcept {
        return m_IdentityOrder;
    }

    // Traverses the 2-level hierarchy against the frustum, collecting visible leaf cluster indices
    void Traverse(const CameraFrustum& frustum,
                  std::vector<uint32_t>& activeClusters,
                  RasterizerStats& stats) const {
        activeClusters.clear();
        stats.TotalCoarseNodes = m_CoarseNodes.size();
        stats.TotalLeafClusters = m_Clusters.size();
        stats.CoarseNodesRejected = 0;
        stats.CoarseNodesPartial = 0;
        stats.CoarseNodesAccepted = 0;
        stats.LeafClustersRejected = 0;
        stats.LeafClustersRejectedByCoarse = 0;
        stats.LeafClustersRejectedByLeaf = 0;
        stats.LeafClustersAccepted = 0;
        stats.LeafClustersAcceptedByCoarse = 0;
        stats.LeafClustersAcceptedByLeaf = 0;
        stats.SplatsSkippedHierarchy = 0;
        stats.SplatsAcceptedHierarchy = 0;

        for (const auto& coarse : m_CoarseNodes) {
            int coarseTest = frustum.TestAABB(coarse.Bounds);
            if (coarseTest == 0) {
                // Completely outside frustum -> reject entire group of clusters
                stats.CoarseNodesRejected++;
                stats.LeafClustersRejectedByCoarse += coarse.ClusterCount;
                for (uint32_t c = 0; c < coarse.ClusterCount; ++c) {
                    stats.SplatsSkippedHierarchy += m_Clusters[coarse.FirstCluster + c].Count;
                }
                continue;
            }

            if (coarseTest == 2) {
                // Completely inside frustum -> accept all child clusters without per-cluster tests
                stats.CoarseNodesAccepted++;
                stats.LeafClustersAcceptedByCoarse += coarse.ClusterCount;
                for (uint32_t c = 0; c < coarse.ClusterCount; ++c) {
                    uint32_t clusterIdx = coarse.FirstCluster + c;
                    stats.SplatsAcceptedHierarchy += m_Clusters[clusterIdx].Count;
                    activeClusters.push_back(clusterIdx);
                }
                continue;
            }

            // Partially intersecting frustum -> test individual leaf clusters
            stats.CoarseNodesPartial++;
            for (uint32_t c = 0; c < coarse.ClusterCount; ++c) {
                uint32_t clusterIdx = coarse.FirstCluster + c;
                int leafTest = frustum.TestAABB(m_Clusters[clusterIdx].Bounds);
                if (leafTest == 0) {
                    stats.LeafClustersRejectedByLeaf++;
                    stats.SplatsSkippedHierarchy += m_Clusters[clusterIdx].Count;
                } else {
                    stats.LeafClustersAcceptedByLeaf++;
                    stats.SplatsAcceptedHierarchy += m_Clusters[clusterIdx].Count;
                    activeClusters.push_back(clusterIdx);
                }
            }
        }

        stats.LeafClustersRejected = stats.LeafClustersRejectedByCoarse + stats.LeafClustersRejectedByLeaf;
        stats.LeafClustersAccepted = stats.LeafClustersAcceptedByCoarse + stats.LeafClustersAcceptedByLeaf;
    }

    struct IndexLocalityMetrics {
        size_t TotalSteps = 0;
        size_t NonContiguousSteps = 0;      // nextIdx != prevIdx + 1
        size_t CacheLineJumps64B = 0;       // Different 64B GaussianPoint line than prev
        size_t PageJumps4KB = 0;            // |deltaIdx| * 64 >= 4096
        double AvgIndexDelta = 0.0;         // Average |idx[k] - idx[k-1]|
    };

    IndexLocalityMetrics ComputeIndexLocalityMetrics() const {
        IndexLocalityMetrics m;
        if (m_IdentityOrder) {
            size_t total = 0;
            for (const auto& c : m_Clusters) total += c.Count;
            if (total < 2) return m;
            m.TotalSteps = total - 1;
            m.NonContiguousSteps = 0;
            m.CacheLineJumps64B = m.TotalSteps;
            m.PageJumps4KB = 0;
            m.AvgIndexDelta = 1.0;
            return m;
        }
        if (m_SortedIndices.size() < 2) return m;
        m.TotalSteps = m_SortedIndices.size() - 1;
        uint64_t sumDelta = 0;
        for (size_t k = 1; k < m_SortedIndices.size(); ++k) {
            uint32_t prev = m_SortedIndices[k - 1];
            uint32_t curr = m_SortedIndices[k];
            uint64_t delta = (curr > prev) ? (curr - prev) : (prev - curr);
            sumDelta += delta;
            if (curr != prev + 1) m.NonContiguousSteps++;
            if (prev != curr) m.CacheLineJumps64B++; // Each GaussianPoint is sizeof==64B
            if (delta * 64 >= 4096) m.PageJumps4KB++;
        }
        m.AvgIndexDelta = static_cast<double>(sumDelta) / static_cast<double>(m.TotalSteps);
        return m;
    }

    [[nodiscard]] bool IsEmpty() const noexcept {
        return m_Clusters.empty();
    }

    [[nodiscard]] size_t ClusterCount() const noexcept {
        return m_Clusters.size();
    }

    [[nodiscard]] size_t CoarseNodeCount() const noexcept {
        return m_CoarseNodes.size();
    }

    [[nodiscard]] const SpatialCluster& GetCluster(size_t index) const noexcept {
        return m_Clusters[index];
    }

    [[nodiscard]] const CoarseNode& GetCoarseNode(size_t index) const noexcept {
        return m_CoarseNodes[index];
    }

    [[nodiscard]] uint32_t GetSortedIndex(size_t index) const noexcept {
        return m_IdentityOrder ? static_cast<uint32_t>(index) : m_SortedIndices[index];
    }

    [[nodiscard]] const std::vector<uint32_t>& GetSortedIndices() const noexcept {
        return m_SortedIndices;
    }

    [[nodiscard]] size_t GetMemoryFootprintBytes() const noexcept {
        return m_SortedIndices.size() * sizeof(uint32_t) +
               m_Clusters.size() * sizeof(SpatialCluster) +
               m_CoarseNodes.size() * sizeof(CoarseNode) +
               sizeof(NexusSpatialHierarchy);
    }

private:
    // Dilation for 10-bit integer to 30-bit Morton code
    static inline uint32_t ExpandBits10(uint32_t v) noexcept {
        v = (v | (v << 16)) & 0x030000FFu;
        v = (v | (v <<  8)) & 0x0300F00Fu;
        v = (v | (v <<  4)) & 0x030C30C3u;
        v = (v | (v <<  2)) & 0x09249249u;
        return v;
    }

    // Computes a 30-bit Morton code for a 3D point inside a bounding box
    static inline uint32_t ComputeMorton3D(float x, float y, float z, const AxisAlignedBoundingBox& box) noexcept {
        float dx = box.Max.x - box.Min.x;
        float dy = box.Max.y - box.Min.y;
        float dz = box.Max.z - box.Min.z;

        float nx = (dx > 1e-6f) ? std::clamp((x - box.Min.x) / dx, 0.0f, 1.0f) : 0.5f;
        float ny = (dy > 1e-6f) ? std::clamp((y - box.Min.y) / dy, 0.0f, 1.0f) : 0.5f;
        float nz = (dz > 1e-6f) ? std::clamp((z - box.Min.z) / dz, 0.0f, 1.0f) : 0.5f;

        uint32_t ix = static_cast<uint32_t>(nx * 1023.0f);
        uint32_t iy = static_cast<uint32_t>(ny * 1023.0f);
        uint32_t iz = static_cast<uint32_t>(nz * 1023.0f);

        return (ExpandBits10(ix)) | (ExpandBits10(iy) << 1) | (ExpandBits10(iz) << 2);
    }

private:
    std::vector<uint32_t> m_SortedIndices;  // Original Gaussian indices sorted by Morton code (empty if m_IdentityOrder)
    std::vector<SpatialCluster> m_Clusters; // Leaf clusters (size K = 128)
    std::vector<CoarseNode> m_CoarseNodes;  // Coarse nodes (size M = 8 clusters)
    bool m_IdentityOrder = false;           // True when model Points/Covs/SH are laid out sequentially in cluster order
};

} // namespace Hela::NEXUS
