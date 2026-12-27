#pragma once

#include <cmath>
#include <algorithm>
#include "GaussianData.h"

namespace Hela::NEXUS {

class GaussianMath {
public:
    // Safely normalizes a quaternion; returns Identity if magnitude is near zero or non-finite
    [[nodiscard]] static Quat NormalizeQuaternion(const Quat& q) noexcept {
        float lenSq = q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z;
        if (!std::isfinite(lenSq) || lenSq < 1e-8f) {
            return Quat::Identity();
        }
        float invLen = 1.0f / std::sqrt(lenSq);
        return { q.w * invLen, q.x * invLen, q.y * invLen, q.z * invLen };
    }

    // Multiplies two unit quaternions: qA * qB
    [[nodiscard]] static Quat MultiplyQuaternions(const Quat& qA, const Quat& qB) noexcept {
        return NormalizeQuaternion({
            qA.w * qB.w - qA.x * qB.x - qA.y * qB.y - qA.z * qB.z,
            qA.w * qB.x + qA.x * qB.w + qA.y * qB.z - qA.z * qB.y,
            qA.w * qB.y - qA.x * qB.z + qA.y * qB.w + qA.z * qB.x,
            qA.w * qB.z + qA.x * qB.y - qA.y * qB.x + qA.z * qB.w
        });
    }

    // Applies coordinate convention basis transformation to quaternion: Q' = Q_basis * Q
    [[nodiscard]] static Quat TransformQuaternionBasis(const Quat& q, CoordinateConvention conv) noexcept {
        if (conv == CoordinateConvention::ColmapOpenCV) {
            // 180 degrees rotation around X: Q_basis = (w=0, x=1, y=0, z=0)
            Quat qBasis(0.0f, 1.0f, 0.0f, 0.0f);
            return MultiplyQuaternions(qBasis, q);
        }
        return NormalizeQuaternion(q);
    }

    // Transforms 3D position vector according to coordinate convention and scale
    [[nodiscard]] static Vec3 TransformPosition(const Vec3& p, CoordinateConvention conv, float sceneScale = 1.0f) noexcept {
        float s = (sceneScale > 0.0f && std::isfinite(sceneScale)) ? sceneScale : 1.0f;
        if (conv == CoordinateConvention::ColmapOpenCV) {
            // COLMAP/OpenCV (+X Right, +Y Down, +Z Forward) -> HELA (+X Right, +Y Up, +Z Out)
            return { p.x * s, -p.y * s, -p.z * s };
        }
        return { p.x * s, p.y * s, p.z * s };
    }

    // Constructs a 3D Covariance matrix Sigma = R * S * S^T * R^T from non-negative scale S and unit quaternion R
    [[nodiscard]] static Covariance3D ConstructCovariance3D(const Vec3& scale, const Quat& rotation) noexcept {
        Quat q = NormalizeQuaternion(rotation);

        // Clamp scales to non-negative and finite
        Vec3 s;
        s.x = std::isfinite(scale.x) ? std::max(scale.x, 1e-5f) : 1e-5f;
        s.y = std::isfinite(scale.y) ? std::max(scale.y, 1e-5f) : 1e-5f;
        s.z = std::isfinite(scale.z) ? std::max(scale.z, 1e-5f) : 1e-5f;

        // Convert normalized quaternion into 3x3 rotation matrix R
        float r00 = 1.0f - 2.0f * (q.y * q.y + q.z * q.z);
        float r01 = 2.0f * (q.x * q.y - q.w * q.z);
        float r02 = 2.0f * (q.x * q.z + q.w * q.y);

        float r10 = 2.0f * (q.x * q.y + q.w * q.z);
        float r11 = 1.0f - 2.0f * (q.x * q.x + q.z * q.z);
        float r12 = 2.0f * (q.y * q.z - q.w * q.x);

        float r20 = 2.0f * (q.x * q.z - q.w * q.y);
        float r21 = 2.0f * (q.y * q.z + q.w * q.x);
        float r22 = 1.0f - 2.0f * (q.x * q.x + q.y * q.y);

        // M = R * diag(s)
        float m00 = r00 * s.x, m01 = r01 * s.y, m02 = r02 * s.z;
        float m10 = r10 * s.x, m11 = r11 * s.y, m12 = r12 * s.z;
        float m20 = r20 * s.x, m21 = r21 * s.y, m22 = r22 * s.z;

        // Sigma = M * M^T (symmetric 3x3 covariance)
        Covariance3D cov;
        cov.c00 = m00 * m00 + m01 * m01 + m02 * m02;
        cov.c01 = m00 * m10 + m01 * m11 + m02 * m12;
        cov.c02 = m00 * m20 + m01 * m21 + m02 * m22;
        cov.c11 = m10 * m10 + m11 * m11 + m12 * m12;
        cov.c12 = m10 * m20 + m11 * m21 + m12 * m22;
        cov.c22 = m20 * m20 + m21 * m21 + m22 * m22;

        return cov;
    }

    // Transforms a 3D covariance from local to world space: Sigma_world = W * Sigma_local * W^T * scaleFactor^2
    [[nodiscard]] static Covariance3D TransformCovarianceToWorld(const Covariance3D& localCov, const Mat4& worldTransform, float uniformScale = 1.0f) noexcept {
        float s2 = uniformScale * uniformScale;

        // World transform upper 3x3 rotation/scale
        float w00 = worldTransform.m[0], w01 = worldTransform.m[4], w02 = worldTransform.m[8];
        float w10 = worldTransform.m[1], w11 = worldTransform.m[5], w12 = worldTransform.m[9];
        float w20 = worldTransform.m[2], w21 = worldTransform.m[6], w22 = worldTransform.m[10];

        // M = (W_rot * Sigma_local) * s2
        float m00 = (w00 * localCov.c00 + w01 * localCov.c01 + w02 * localCov.c02) * s2;
        float m01 = (w00 * localCov.c01 + w01 * localCov.c11 + w02 * localCov.c12) * s2;
        float m02 = (w00 * localCov.c02 + w01 * localCov.c12 + w02 * localCov.c22) * s2;

        float m10 = (w10 * localCov.c00 + w11 * localCov.c01 + w12 * localCov.c02) * s2;
        float m11 = (w10 * localCov.c01 + w11 * localCov.c11 + w12 * localCov.c12) * s2;
        float m12 = (w10 * localCov.c02 + w11 * localCov.c12 + w12 * localCov.c22) * s2;

        float m20 = (w20 * localCov.c00 + w21 * localCov.c01 + w22 * localCov.c02) * s2;
        float m21 = (w20 * localCov.c01 + w21 * localCov.c11 + w22 * localCov.c12) * s2;
        float m22 = (w20 * localCov.c02 + w21 * localCov.c12 + w22 * localCov.c22) * s2;

        Covariance3D worldCov;
        worldCov.c00 = m00 * w00 + m01 * w01 + m02 * w02;
        worldCov.c01 = m00 * w10 + m01 * w11 + m02 * w12;
        worldCov.c02 = m00 * w20 + m01 * w21 + m02 * w22;
        worldCov.c11 = m10 * w10 + m11 * w11 + m12 * w12;
        worldCov.c12 = m10 * w20 + m11 * w21 + m12 * w22;
        worldCov.c22 = m20 * w20 + m21 * w21 + m22 * w22;

        return worldCov;
    }

    // Transforms a world-space covariance into camera/view space: V = V_rot * Sigma_world * V_rot^T
    [[nodiscard]] static Covariance3D TransformCovarianceToView(const Covariance3D& worldCov, const Mat4& viewMatrix) noexcept {
        float v00 = viewMatrix.m[0], v01 = viewMatrix.m[4], v02 = viewMatrix.m[8];
        float v10 = viewMatrix.m[1], v11 = viewMatrix.m[5], v12 = viewMatrix.m[9];
        float v20 = viewMatrix.m[2], v21 = viewMatrix.m[6], v22 = viewMatrix.m[10];

        float t00 = v00 * worldCov.c00 + v01 * worldCov.c01 + v02 * worldCov.c02;
        float t01 = v00 * worldCov.c01 + v01 * worldCov.c11 + v02 * worldCov.c12;
        float t02 = v00 * worldCov.c02 + v01 * worldCov.c12 + v02 * worldCov.c22;

        float t10 = v10 * worldCov.c00 + v11 * worldCov.c01 + v12 * worldCov.c02;
        float t11 = v10 * worldCov.c01 + v11 * worldCov.c11 + v12 * worldCov.c12;
        float t12 = v10 * worldCov.c02 + v11 * worldCov.c12 + v12 * worldCov.c22;

        float t20 = v20 * worldCov.c00 + v21 * worldCov.c01 + v22 * worldCov.c02;
        float t21 = v20 * worldCov.c01 + v21 * worldCov.c11 + v22 * worldCov.c12;
        float t22 = v20 * worldCov.c02 + v21 * worldCov.c12 + v22 * worldCov.c22;

        Covariance3D viewCov;
        viewCov.c00 = t00 * v00 + t01 * v01 + t02 * v02;
        viewCov.c01 = t00 * v10 + t01 * v11 + t02 * v12;
        viewCov.c02 = t00 * v20 + t01 * v21 + t02 * v22;
        viewCov.c11 = t10 * v10 + t11 * v11 + t12 * v12;
        viewCov.c12 = t10 * v20 + t11 * v21 + t12 * v22;
        viewCov.c22 = t20 * v20 + t21 * v21 + t22 * v22;

        return viewCov;
    }

    // Validates that near plane is positive, finite, and within physically plausible bounds
    [[nodiscard]] static float SanitizeNearPlane(float nearPlane) noexcept {
        if (!std::isfinite(nearPlane) || nearPlane <= 1e-4f) {
            return 0.1f; // Safe default near plane (0.1 meter)
        }
        return nearPlane;
    }

    // Projects 3D View Covariance into 2D Screen Covariance via perspective Jacobian J
    // Evaluates Jacobian at safe effective depth and culls splats whose center is behind the near plane
    [[nodiscard]] static bool ProjectToScreenCovariance(
        const Covariance3D& viewCov, const Vec3& cameraPos,
        float fx, float fy,
        float& outS00, float& outS01, float& outS11,
        float nearPlane = 0.1f) noexcept
    {
        float safeNear = SanitizeNearPlane(nearPlane);
        float depthDist = -cameraPos.z;
        if (!std::isfinite(depthDist) || depthDist <= safeNear) {
            return false; // Behind camera or behind near plane
        }

        // Evaluate Jacobian at safe effective depth preventing 1/z^2 and 1/z^4 from diverging
        float effDepth = std::max(depthDist, safeNear);

        float invZ = 1.0f / effDepth;
        float invZ2 = invZ * invZ;

        // Jacobian of perspective projection:
        // u = fx * (x / z), v = fy * (y / z)
        // du/dx = fx / z, du/dz = -fx * x / z^2
        // dv/dy = fy / z, dv/dz = -fy * y / z^2
        float J00 = fx * invZ;
        float J02 = -fx * cameraPos.x * invZ2;
        float J11 = fy * invZ;
        float J12 = -fy * cameraPos.y * invZ2;

        // Sigma' = J * V * J^T + 0.3 * I (0.3 pixel anti-aliasing low-pass filter)
        outS00 = J00 * J00 * viewCov.c00 + 2.0f * J00 * J02 * viewCov.c02 + J02 * J02 * viewCov.c22 + 0.3f;
        outS01 = J00 * J11 * viewCov.c01 + J00 * J12 * viewCov.c02 + J02 * J11 * viewCov.c12 + J02 * J12 * viewCov.c22;
        outS11 = J11 * J11 * viewCov.c11 + 2.0f * J11 * J12 * viewCov.c12 + J12 * J12 * viewCov.c22 + 0.3f;

        return std::isfinite(outS00) && std::isfinite(outS01) && std::isfinite(outS11) && outS00 > 0.0f && outS11 > 0.0f;
    }

    // Computes smooth Hermite near-plane fade factor [0.0, 1.0] to prevent sudden popping as splats intersect the near plane
    // Bounded between min cushion (0.05m) and max cushion (0.30m) so large environmental Gaussians do not fade at normal gameplay distances
    [[nodiscard]] static float ComputeNearPlaneFade(float depthDist, float sigmaZ, float nearPlane = 0.1f) noexcept {
        float safeNear = SanitizeNearPlane(nearPlane);

        // Bounded fade cushion:
        // Adapts to Gaussian depth variance (3 * sigmaZ) for smooth slicing,
        // but clamped to prevent dissolving background or large terrain splats meters away
        float maxCushion = std::max(safeNear * 2.0f, 0.30f);
        float fadeCushion = std::clamp(3.0f * sigmaZ, 0.05f, maxCushion);

        float fadeStart = safeNear + fadeCushion;
        float fadeEnd = safeNear;

        if (depthDist <= fadeEnd) return 0.0f;
        if (depthDist >= fadeStart) return 1.0f;

        float t = (depthDist - fadeEnd) / (fadeStart - fadeEnd);
        return t * t * (3.0f - 2.0f * t); // Cubic Hermite smoothstep
    }

    // Inverts 2D screen covariance to obtain ellipse conic matrix [A B; B C] and safe bounding radius
    // Applies justified upper bound maxAllowedRadius (capped at 2048px) to prevent unbounded fillrate
    // Outputs clampFactor in (0.0, 1.0] so shaders can smoothly attenuate edge fragments of clamped splats
    [[nodiscard]] static bool ComputeConicAndRadius(
        float S00, float S01, float S11,
        Vec3& outConic, float& outRadius,
        float maxAllowedRadius = 2048.0f,
        float* outClampFactor = nullptr) noexcept
    {
        float det = S00 * S11 - S01 * S01;
        if (det <= 1e-6f || !std::isfinite(det)) {
            return false;
        }

        float invDet = 1.0f / det;
        outConic.x = S11 * invDet;  // A
        outConic.y = -S01 * invDet; // B
        outConic.z = S00 * invDet;  // C

        // Eigenvalues of 2x2 covariance matrix:
        // lambda = (trace/2) +/- sqrt((trace/2)^2 - det)
        float mid = 0.5f * (S00 + S11);
        float disc = std::max(1e-4f, mid * mid - det);
        float lambda1 = mid + std::sqrt(disc);

        // Exact 3-sigma bounding radius in screen pixels
        float rTrue = 3.0f * std::sqrt(std::max(0.1f, lambda1));
        if (!std::isfinite(rTrue)) return false;

        // Apply justified upper bound: capped by maxAllowedRadius (bounded between 16px and 2048px)
        float safeMax = (maxAllowedRadius > 0.0f && std::isfinite(maxAllowedRadius))
            ? std::min(maxAllowedRadius, 2048.0f)
            : 2048.0f;
        safeMax = std::max(safeMax, 16.0f);

        outRadius = std::min(rTrue, safeMax);

        if (outClampFactor) {
            *outClampFactor = (rTrue > safeMax) ? (safeMax / rTrue) : 1.0f;
        }

        return true;
    }

    // Physical spherical harmonics basis normalization constants
    static constexpr float SH_C0 = 0.28209479177387814f;
    static constexpr float SH_C1 = 0.4886025119029199f;
    static constexpr float SH_C2[5] = {
        1.0925484305920792f,
       -1.0925484305920792f,
        0.31539156525252005f,
       -1.0925484305920792f,
        0.5462742152960396f
    };
    static constexpr float SH_C3[7] = {
        -0.5900435899266435f,
         2.890611442640554f,
        -0.4570457994644658f,
         0.3731763325901154f,
        -0.4570457994644658f,
         1.445305721320277f,
        -0.5900435899266435f
    };

    // Evaluates View-Dependent Spherical Harmonics color using original INRIA polynomial convention
    // baseColor: unclamped base DC color (0.5 + SH_C0 * f_dc)
    // restCoeffs: pointer to contiguous Basis-Major Interleaved RGB buffer [R0,G0,B0, R1,G1,B1...]
    // degree: active SH degree (0..3)
    // dir: normalized unit view direction (Gaussian pos - Camera pos in evaluation space)
    [[nodiscard]] static Vec3 EvaluateSH(
        const Vec3& baseColor,
        const float* restCoeffs,
        uint8_t degree,
        const Vec3& dir) noexcept
    {
        // Degree 0 (or no rest coefficients)
        if (degree == 0 || !restCoeffs) {
            return {
                std::max(0.0f, baseColor.x),
                std::max(0.0f, baseColor.y),
                std::max(0.0f, baseColor.z)
            };
        }

        // Sanitize view direction
        float dirLenSq = dir.x * dir.x + dir.y * dir.y + dir.z * dir.z;
        float invLen = (dirLenSq > 1e-12f && std::isfinite(dirLenSq)) ? (1.0f / std::sqrt(dirLenSq)) : 1.0f;
        float x = dir.x * invLen;
        float y = dir.y * invLen;
        float z = dir.z * invLen;

        float Y[15];
        // Degree 1 (bases 0..2, canonical INRIA sh[1..3])
        Y[0] = -SH_C1 * y;
        Y[1] =  SH_C1 * z;
        Y[2] = -SH_C1 * x;

        // Degree 2 (bases 3..7, canonical INRIA sh[4..8])
        if (degree > 1) {
            float xx = x * x, yy = y * y, zz = z * z;
            float xy = x * y, yz = y * z, xz = x * z;
            float diff_xx_yy = xx - yy;

            Y[3] = SH_C2[0] * xy;
            Y[4] = SH_C2[1] * yz;
            Y[5] = SH_C2[2] * (2.0f * zz - xx - yy);
            Y[6] = SH_C2[3] * xz;
            Y[7] = SH_C2[4] * diff_xx_yy;

            // Degree 3 (bases 8..14, canonical INRIA sh[9..15])
            if (degree > 2) {
                float term4z = SH_C3[2] * (4.0f * zz - xx - yy);
                Y[8]  = SH_C3[0] * y * (3.0f * xx - yy);
                Y[9]  = SH_C3[1] * xy * z;
                Y[10] = term4z * y;
                Y[11] = SH_C3[3] * z * (2.0f * zz - 3.0f * xx - 3.0f * yy);
                Y[12] = term4z * x;
                Y[13] = (SH_C3[5] * z) * diff_xx_yy;
                Y[14] = SH_C3[6] * x * (xx - 3.0f * yy);
            }
        }

        float deltaR = 0.0f;
        float deltaG = 0.0f;
        float deltaB = 0.0f;

        if (degree == 1) {
            #pragma unroll
            for (size_t b = 0; b < 3; ++b) {
                float yVal = Y[b];
                deltaR += yVal * restCoeffs[b * 3 + 0];
                deltaG += yVal * restCoeffs[b * 3 + 1];
                deltaB += yVal * restCoeffs[b * 3 + 2];
            }
        } else if (degree == 2) {
            #pragma unroll
            for (size_t b = 0; b < 8; ++b) {
                float yVal = Y[b];
                deltaR += yVal * restCoeffs[b * 3 + 0];
                deltaG += yVal * restCoeffs[b * 3 + 1];
                deltaB += yVal * restCoeffs[b * 3 + 2];
            }
        } else {
            #pragma unroll
            for (size_t b = 0; b < 15; ++b) {
                float yVal = Y[b];
                deltaR += yVal * restCoeffs[b * 3 + 0];
                deltaG += yVal * restCoeffs[b * 3 + 1];
                deltaB += yVal * restCoeffs[b * 3 + 2];
            }
        }

        float r = baseColor.x + deltaR;
        float g = baseColor.y + deltaG;
        float b = baseColor.z + deltaB;

        return {
            std::isfinite(r) ? std::max(0.0f, r) : 0.0f,
            std::isfinite(g) ? std::max(0.0f, g) : 0.0f,
            std::isfinite(b) ? std::max(0.0f, b) : 0.0f
        };
    }

    // Evaluates SH directly from raw DC component vector (f_dc_0, f_dc_1, f_dc_2)
    [[nodiscard]] static Vec3 EvaluateSHFromRawDC(
        const Vec3& fDc,
        const float* restCoeffs,
        uint8_t degree,
        const Vec3& dir) noexcept
    {
        Vec3 baseColor = {
            0.5f + SH_C0 * fDc.x,
            0.5f + SH_C0 * fDc.y,
            0.5f + SH_C0 * fDc.z
        };
        return EvaluateSH(baseColor, restCoeffs, degree, dir);
    }
};

} // namespace Hela::NEXUS
