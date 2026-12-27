#pragma once

#include <vector>
#include <string>
#include <memory>
#include <span>
#include <algorithm>
#include <cstdint>
#include "../../Core/NexusTypes.h"

namespace Hela::NEXUS {

// Represents an individual 3D Gaussian Primitive (exactly 64 bytes - 1 CPU cache line)
struct GaussianPoint {
    Vec3 Position = { 0.0f, 0.0f, 0.0f };       // Semi-axes position in meters [12 bytes]
    Vec3 Scale = { 0.05f, 0.05f, 0.05f };       // Semi-axes (linear units, meters) [12 bytes]
    Quat Rotation = Quat::Identity();           // Normalized unit orientation quaternion [16 bytes]
    Vec3 Color = { 1.0f, 1.0f, 1.0f };          // Base diffuse/albedo (SH degree 0, RGB [0.0, 1.0]) [12 bytes]
    float Opacity = 1.0f;                       // Evaluated alpha transparency [0.0, 1.0] [4 bytes]
    uint32_t SHOffset = 0;                      // Float offset into GaussianModel::SHCoefficients [4 bytes]
    uint8_t SHDegree = 0;                       // Per-Gaussian spherical harmonics degree (0..3) [1 byte]
    uint8_t Reserved[3] = { 0, 0, 0 };          // Cache alignment padding [3 bytes]
};
static_assert(sizeof(GaussianPoint) == 64, "GaussianPoint must be exactly 64 bytes (1 cache line)");

// 3D Covariance Matrix (symmetric 3x3 upper triangle: c00, c01, c02, c11, c12, c22)
// [ c00, c01, c02 ]
// [ c01, c11, c12 ]
// [ c02, c12, c22 ]
struct Covariance3D {
    float c00 = 0.0025f;
    float c01 = 0.0f;
    float c02 = 0.0f;
    float c11 = 0.0025f;
    float c12 = 0.0f;
    float c22 = 0.0025f;
};

// An in-memory container holding a collection of 3D Gaussians, precomputed spatial metrics,
// and contiguous Spherical Harmonics coefficient storage.
class GaussianModel {
public:
    std::string SourcePath;
    CoordinateConvention Coordinates = CoordinateConvention::Identity;
    std::vector<GaussianPoint> Points;
    std::vector<Covariance3D> Covariances;
    AxisAlignedBoundingBox Bounds;
    float FloorHeight = 0.0f;

    // Contiguous model-wide Spherical Harmonics storage (Phase 2B.2)
    // Coeffs are stored in Basis-Major Interleaved RGB order: [R0, G0, B0, R1, G1, B1, ...]
    uint8_t SHDegree = 0;                     // Model-wide maximum SH degree (0..3)
    std::vector<float> SHCoefficients;        // Contiguous buffer holding all higher-order coefficients

    [[nodiscard]] size_t Count() const noexcept {
        return Points.size();
    }

    [[nodiscard]] bool IsEmpty() const noexcept {
        return Points.empty();
    }

    [[nodiscard]] uint8_t GetSHDegree() const noexcept {
        return SHDegree;
    }

    [[nodiscard]] bool HasSH() const noexcept {
        return SHDegree > 0 && !SHCoefficients.empty();
    }

    // Number of higher-order (rest) basis functions for a given SH degree
    // Degree 0: 0 bases
    // Degree 1: 3 bases (l=1, m=-1,0,1)
    // Degree 2: 8 bases (l=1..2, 3+5=8)
    // Degree 3: 15 bases (l=1..3, 3+5+7=15)
    static constexpr size_t GetBasesForDegree(uint8_t degree) noexcept {
        switch (degree) {
            case 1: return 3;
            case 2: return 8;
            case 3: return 15;
            default: return 0;
        }
    }

    // Number of higher-order (rest) float coefficients (3 channels * bases) for a given SH degree
    static constexpr size_t GetCoefficientsForDegree(uint8_t degree) noexcept {
        return GetBasesForDegree(degree) * 3;
    }

    [[nodiscard]] size_t GetBasesPerGaussian() const noexcept {
        return GetBasesForDegree(SHDegree);
    }

    [[nodiscard]] size_t GetCoefficientsPerGaussian() const noexcept {
        return GetCoefficientsForDegree(SHDegree);
    }

    // Safe bounds-checked span of SH coefficients for a specific Gaussian
    [[nodiscard]] std::span<const float> GetSHCoefficients(size_t gaussianIndex) const noexcept {
        if (gaussianIndex >= Points.size() || SHDegree == 0) {
            return {};
        }
        const auto& pt = Points[gaussianIndex];
        size_t count = GetCoefficientsForDegree(pt.SHDegree);
        if (count == 0 || pt.SHOffset + count > SHCoefficients.size()) {
            return {};
        }
        return std::span<const float>(SHCoefficients.data() + pt.SHOffset, count);
    }

    // Raw pointer accessor for C-style / SIMD operations
    [[nodiscard]] const float* GetSHData(size_t gaussianIndex, size_t* outCount = nullptr) const noexcept {
        if (gaussianIndex >= Points.size() || SHDegree == 0) {
            if (outCount) *outCount = 0;
            return nullptr;
        }
        const auto& pt = Points[gaussianIndex];
        size_t count = GetCoefficientsForDegree(pt.SHDegree);
        if (count == 0 || pt.SHOffset + count > SHCoefficients.size()) {
            if (outCount) *outCount = 0;
            return nullptr;
        }
        if (outCount) *outCount = count;
        return SHCoefficients.data() + pt.SHOffset;
    }

    // Direct RGB vector access for basis b (0-indexed: b in [0, BasesPerGaussian - 1])
    [[nodiscard]] Vec3 GetSHBasisRGB(size_t gaussianIndex, size_t basisIndex) const noexcept {
        if (gaussianIndex >= Points.size() || SHDegree == 0) {
            return { 0.0f, 0.0f, 0.0f };
        }
        const auto& pt = Points[gaussianIndex];
        size_t bases = GetBasesForDegree(pt.SHDegree);
        if (basisIndex >= bases) {
            return { 0.0f, 0.0f, 0.0f };
        }
        size_t offset = pt.SHOffset + (basisIndex * 3);
        if (offset + 3 > SHCoefficients.size()) {
            return { 0.0f, 0.0f, 0.0f };
        }
        return { SHCoefficients[offset + 0], SHCoefficients[offset + 1], SHCoefficients[offset + 2] };
    }

    // Query coefficient corresponding to raw PLY property f_rest_k (k in [0, 44])
    // Maps from PLY Channel-Major [R0..Rm, G0..Gm, B0..Bm] to Basis-Major [R0,G0,B0, R1,G1,B1...]
    [[nodiscard]] float GetRawPLYRestCoefficient(size_t gaussianIndex, size_t plyRestIndex) const noexcept {
        if (gaussianIndex >= Points.size() || SHDegree == 0) {
            return 0.0f;
        }
        const auto& pt = Points[gaussianIndex];
        size_t bases = GetBasesForDegree(pt.SHDegree);
        size_t totalCoeffs = bases * 3;
        if (plyRestIndex >= totalCoeffs) {
            return 0.0f;
        }
        size_t channel = plyRestIndex / bases;  // 0 = R, 1 = G, 2 = B
        size_t basis = plyRestIndex % bases;
        size_t bufferIdx = pt.SHOffset + (basis * 3) + channel;
        if (bufferIdx >= SHCoefficients.size()) {
            return 0.0f;
        }
        return SHCoefficients[bufferIdx];
    }

    void Clear() noexcept {
        SourcePath.clear();
        Coordinates = CoordinateConvention::Identity;
        Points.clear();
        Covariances.clear();
        Bounds.Reset();
        FloorHeight = 0.0f;
        SHDegree = 0;
        SHCoefficients.clear();
    }

    void RecalculateBounds() noexcept {
        Bounds.Reset();
        float minY = 1e9f;
        for (const auto& pt : Points) {
            Bounds.Encapsulate(pt.Position);
            minY = std::min(minY, pt.Position.y);
        }
        FloorHeight = (minY < 1e8f) ? minY : 0.0f;
    }

    // Reorders Points, Covariances, and SHCoefficients in place according to permutation `perm`
    // so spatially clustered Gaussians sit contiguously in RAM (zero duplicate persistent memory).
    void ReorderByPermutation(const std::vector<uint32_t>& perm) {
        const size_t n = Points.size();
        if (n == 0 || perm.size() != n) return;

        {
            std::vector<GaussianPoint> reorderedPoints(n);
            for (size_t k = 0; k < n; ++k) {
                reorderedPoints[k] = Points[perm[k]];
            }
            Points.swap(reorderedPoints);
        }

        if (Covariances.size() == n) {
            std::vector<Covariance3D> reorderedCovs(n);
            for (size_t k = 0; k < n; ++k) {
                reorderedCovs[k] = Covariances[perm[k]];
            }
            Covariances.swap(reorderedCovs);
        }

        if (!SHCoefficients.empty()) {
            std::vector<float> reorderedSH;
            reorderedSH.reserve(SHCoefficients.size());
            for (size_t k = 0; k < n; ++k) {
                auto& pt = Points[k];
                const size_t bases = GetBasesForDegree(pt.SHDegree);
                const size_t coeffCount = bases * 3;
                if (coeffCount > 0 && static_cast<size_t>(pt.SHOffset) + coeffCount <= SHCoefficients.size()) {
                    const uint32_t newOffset = static_cast<uint32_t>(reorderedSH.size());
                    const float* src = SHCoefficients.data() + pt.SHOffset;
                    reorderedSH.insert(reorderedSH.end(), src, src + coeffCount);
                    pt.SHOffset = newOffset;
                } else {
                    pt.SHOffset = 0;
                }
            }
            SHCoefficients.swap(reorderedSH);
        }
    }
};

} // namespace Hela::NEXUS
