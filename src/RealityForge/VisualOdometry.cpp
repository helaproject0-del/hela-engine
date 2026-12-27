#include "VisualOdometry.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <random>
#include <array>

namespace Hela::RealityForge {

namespace {

// Bilinear grayscale lookup
inline float SampleGrayBilinear(const float* img, int w, int h, float x, float y) noexcept {
    x = std::clamp(x, 0.0f, static_cast<float>(w - 1));
    y = std::clamp(y, 0.0f, static_cast<float>(h - 1));
    int x0 = static_cast<int>(std::floor(x));
    int y0 = static_cast<int>(std::floor(y));
    int x1 = std::min(x0 + 1, w - 1);
    int y1 = std::min(y0 + 1, h - 1);
    float fx = x - static_cast<float>(x0);
    float fy = y - static_cast<float>(y0);
    float v00 = img[y0 * w + x0];
    float v10 = img[y0 * w + x1];
    float v01 = img[y1 * w + x0];
    float v11 = img[y1 * w + x1];
    return (v00 * (1.0f - fx) + v10 * fx) * (1.0f - fy) +
           (v01 * (1.0f - fx) + v11 * fx) * fy;
}

struct GrayPyramid {
    static constexpr int LEVELS = 3;
    std::array<std::vector<float>, LEVELS> Images;
    std::array<int, LEVELS> Widths{};
    std::array<int, LEVELS> Heights{};

    void Build(const std::vector<float>& base, int w, int h) {
        Images[0] = base;
        Widths[0] = w;
        Heights[0] = h;
        for (int lvl = 1; lvl < LEVELS; ++lvl) {
            int pw = Widths[lvl - 1];
            int ph = Heights[lvl - 1];
            int nw = std::max(8, pw / 2);
            int nh = std::max(8, ph / 2);
            Widths[lvl] = nw;
            Heights[lvl] = nh;
            Images[lvl].resize(static_cast<size_t>(nw) * nh);
            const float* src = Images[lvl - 1].data();
            for (int y = 0; y < nh; ++y) {
                int sy = std::min(y * 2, ph - 2);
                for (int x = 0; x < nw; ++x) {
                    int sx = std::min(x * 2, pw - 2);
                    Images[lvl][y * nw + x] = 0.25f * (
                        src[sy * pw + sx] + src[sy * pw + sx + 1] +
                        src[(sy + 1) * pw + sx] + src[(sy + 1) * pw + sx + 1]);
                }
            }
        }
    }
};

bool TrackPointLK(const GrayPyramid& pyrA, const GrayPyramid& pyrB, Vec2 ptA, Vec2& inOutPtB, int halfWin = 3) {
    Vec2 guess = inOutPtB;
    for (int lvl = GrayPyramid::LEVELS - 1; lvl >= 0; --lvl) {
        const float scale = 1.0f / static_cast<float>(1 << lvl);
        const int w = pyrA.Widths[lvl];
        const int h = pyrA.Heights[lvl];
        const float* imgA = pyrA.Images[lvl].data();
        const float* imgB = pyrB.Images[lvl].data();

        const float ax = ptA.x * scale;
        const float ay = ptA.y * scale;
        if (ax < halfWin + 1 || ax >= w - halfWin - 2 || ay < halfWin + 1 || ay >= h - halfWin - 2) {
            if (lvl == 0) return false;
            continue;
        }

        // Precompute template spatial gradients and Hessian in A
        float Gxx = 0.0f, Gxy = 0.0f, Gyy = 0.0f;
        const int winSize = (2 * halfWin + 1) * (2 * halfWin + 1);
        std::vector<float> patchA(winSize), patchIx(winSize), patchIy(winSize);
        int idx = 0;
        for (int dy = -halfWin; dy <= halfWin; ++dy) {
            for (int dx = -halfWin; dx <= halfWin; ++dx) {
                float sx = ax + dx;
                float sy = ay + dy;
                float val = SampleGrayBilinear(imgA, w, h, sx, sy);
                float ix = 0.5f * (SampleGrayBilinear(imgA, w, h, sx + 1.0f, sy) -
                                   SampleGrayBilinear(imgA, w, h, sx - 1.0f, sy));
                float iy = 0.5f * (SampleGrayBilinear(imgA, w, h, sx, sy + 1.0f) -
                                   SampleGrayBilinear(imgA, w, h, sx, sy - 1.0f));
                patchA[idx] = val;
                patchIx[idx] = ix;
                patchIy[idx] = iy;
                Gxx += ix * ix;
                Gxy += ix * iy;
                Gyy += iy * iy;
                ++idx;
            }
        }

        float det = Gxx * Gyy - Gxy * Gxy;
        if (det < 1e-3f) {
            if (lvl == 0) return false;
            continue;
        }
        float invDet = 1.0f / det;

        Vec2 flow = {guess.x * scale - ax, guess.y * scale - ay};
        for (int iter = 0; iter < 6; ++iter) {
            float bx = ax + flow.x;
            float by = ay + flow.y;
            if (bx < halfWin + 1 || bx >= w - halfWin - 1 || by < halfWin + 1 || by >= h - halfWin - 1) {
                break;
            }

            float rhsX = 0.0f, rhsY = 0.0f;
            idx = 0;
            for (int dy = -halfWin; dy <= halfWin; ++dy) {
                for (int dx = -halfWin; dx <= halfWin; ++dx) {
                    float valB = SampleGrayBilinear(imgB, w, h, bx + dx, by + dy);
                    float diff = patchA[idx] - valB;
                    rhsX += diff * patchIx[idx];
                    rhsY += diff * patchIy[idx];
                    ++idx;
                }
            }

            float deltaX = (Gyy * rhsX - Gxy * rhsY) * invDet;
            float deltaY = (-Gxy * rhsX + Gxx * rhsY) * invDet;
            flow.x += deltaX;
            flow.y += deltaY;
            if (deltaX * deltaX + deltaY * deltaY < 1e-4f) break;
        }

        guess.x = (ax + flow.x) / scale;
        guess.y = (ay + flow.y) / scale;
    }

    if (!std::isfinite(guess.x) || !std::isfinite(guess.y)) return false;
    if (guess.x < 2.0f || guess.x >= pyrA.Widths[0] - 2.0f ||
        guess.y < 2.0f || guess.y >= pyrA.Heights[0] - 2.0f) {
        return false;
    }
    inOutPtB = guess;
    return true;
}

std::vector<Vec2> DetectGridShiTomasi(const std::vector<float>& gray, int w, int h, int maxCorners = 360) {
    if (w < 24 || h < 24) return {};
    std::vector<float> ix(static_cast<size_t>(w) * h, 0.0f);
    std::vector<float> iy(static_cast<size_t>(w) * h, 0.0f);

    for (int y = 1; y < h - 1; ++y) {
        for (int x = 1; x < w - 1; ++x) {
            ix[y * w + x] = 0.5f * (gray[y * w + x + 1] - gray[y * w + x - 1]);
            iy[y * w + x] = 0.5f * (gray[(y + 1) * w + x] - gray[(y - 1) * w + x]);
        }
    }

    std::vector<float> score(static_cast<size_t>(w) * h, 0.0f);
    for (int y = 4; y < h - 4; ++y) {
        for (int x = 4; x < w - 4; ++x) {
            float a = 0.0f, b = 0.0f, c = 0.0f;
            for (int wy = -1; wy <= 1; ++wy) {
                for (int wx = -1; wx <= 1; ++wx) {
                    float gx = ix[(y + wy) * w + (x + wx)];
                    float gy = iy[(y + wy) * w + (x + wx)];
                    a += gx * gx;
                    b += gx * gy;
                    c += gy * gy;
                }
            }
            float trace = a + c;
            float disc = std::sqrt(std::max(0.0f, (a - c) * (a - c) + 4.0f * b * b));
            float lambdaMin = 0.5f * (trace - disc);
            score[y * w + x] = lambdaMin;
        }
    }

    constexpr int gridX = 8;
    constexpr int gridY = 6;
    const int perCell = std::max(2, maxCorners / (gridX * gridY));
    const int cellW = w / gridX;
    const int cellH = h / gridY;

    std::vector<Vec2> corners;
    corners.reserve(static_cast<size_t>(maxCorners));

    for (int gy = 0; gy < gridY; ++gy) {
        int yStart = std::max(6, gy * cellH);
        int yEnd = std::min(h - 6, (gy + 1) * cellH);
        for (int gx = 0; gx < gridX; ++gx) {
            int xStart = std::max(6, gx * cellW);
            int xEnd = std::min(w - 6, (gx + 1) * cellW);

            struct Cand { float s; int x, y; };
            std::vector<Cand> cands;
            for (int y = yStart; y < yEnd; ++y) {
                for (int x = xStart; x < xEnd; ++x) {
                    float s = score[y * w + x];
                    if (s < 40.0f) continue;
                    // 3x3 non-max suppression
                    bool isMax = true;
                    for (int dy = -1; dy <= 1 && isMax; ++dy) {
                        for (int dx = -1; dx <= 1; ++dx) {
                            if (dx == 0 && dy == 0) continue;
                            if (score[(y + dy) * w + (x + dx)] > s) isMax = false;
                        }
                    }
                    if (isMax) cands.push_back({s, x, y});
                }
            }

            std::sort(cands.begin(), cands.end(), [](const Cand& u, const Cand& v) { return u.s > v.s; });
            int added = 0;
            for (const auto& c : cands) {
                bool tooClose = false;
                for (const auto& existing : corners) {
                    float ddx = existing.x - static_cast<float>(c.x);
                    float ddy = existing.y - static_cast<float>(c.y);
                    if (ddx * ddx + ddy * ddy < 64.0f) { // min 8px separation
                        tooClose = true;
                        break;
                    }
                }
                if (!tooClose) {
                    corners.emplace_back(static_cast<float>(c.x), static_cast<float>(c.y));
                    if (++added >= perCell) break;
                }
            }
        }
    }
    return corners;
}

// Symmetric Jacobi Eigensolver for small N x N symmetric matrices (sorted ascending eigenvalues)
template <int N>
void SymmetricJacobiEigen(double A[N][N], double eigenvalues[N], double eigenvectors[N][N]) {
    for (int i = 0; i < N; ++i) {
        for (int j = 0; j < N; ++j) {
            eigenvectors[i][j] = (i == j) ? 1.0 : 0.0;
        }
    }

    for (int iter = 0; iter < 50; ++iter) {
        int p = 0, q = 1;
        double maxOff = 0.0;
        for (int i = 0; i < N; ++i) {
            for (int j = i + 1; j < N; ++j) {
                double val = std::abs(A[i][j]);
                if (val > maxOff) {
                    maxOff = val;
                    p = i;
                    q = j;
                }
            }
        }
        if (maxOff < 1e-12) break;

        double app = A[p][p], aqq = A[q][q], apq = A[p][q];
        double tau = (aqq - app) / (2.0 * apq);
        double t = (tau >= 0.0) ? (1.0 / (tau + std::sqrt(1.0 + tau * tau)))
                                : (-1.0 / (-tau + std::sqrt(1.0 + tau * tau)));
        double c = 1.0 / std::sqrt(1.0 + t * t);
        double s = t * c;

        A[p][p] = app - t * apq;
        A[q][q] = aqq + t * apq;
        A[p][q] = A[q][p] = 0.0;

        for (int k = 0; k < N; ++k) {
            if (k == p || k == q) continue;
            double akp = A[k][p], akq = A[k][q];
            A[k][p] = A[p][k] = c * akp - s * akq;
            A[k][q] = A[q][k] = s * akp + c * akq;
        }
        for (int k = 0; k < N; ++k) {
            double vkp = eigenvectors[k][p], vkq = eigenvectors[k][q];
            eigenvectors[k][p] = c * vkp - s * vkq;
            eigenvectors[k][q] = s * vkp + c * vkq;
        }
    }

    std::array<int, N> order;
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [&](int i, int j) { return A[i][i] < A[j][j]; });

    double origV[N][N];
    for (int i = 0; i < N; ++i)
        for (int j = 0; j < N; ++j)
            origV[i][j] = eigenvectors[i][j];

    for (int c = 0; c < N; ++c) {
        eigenvalues[c] = A[order[c]][order[c]];
        for (int r = 0; r < N; ++r) {
            eigenvectors[r][c] = origV[r][order[c]];
        }
    }
}

struct Mat3d {
    double m[3][3]{};

    Vec3 operator*(const Vec3& v) const noexcept {
        return {
            static_cast<float>(m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z),
            static_cast<float>(m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z),
            static_cast<float>(m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z)
        };
    }

    Mat3d operator*(const Mat3d& o) const noexcept {
        Mat3d r{};
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                for (int k = 0; k < 3; ++k)
                    r.m[i][j] += m[i][k] * o.m[k][j];
        return r;
    }

    Mat3d Transpose() const noexcept {
        Mat3d r{};
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                r.m[i][j] = m[j][i];
        return r;
    }

    double Determinant() const noexcept {
        return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) -
               m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
               m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    }
};

// Convert orthonormal 3x3 rotation matrix to Quat(w, x, y, z)
Quat Mat3dToQuat(const Mat3d& R) noexcept {
    double trace = R.m[0][0] + R.m[1][1] + R.m[2][2];
    double qw, qx, qy, qz;
    if (trace > 0.0) {
        double s = std::sqrt(trace + 1.0) * 2.0;
        qw = 0.25 * s;
        qx = (R.m[2][1] - R.m[1][2]) / s;
        qy = (R.m[0][2] - R.m[2][0]) / s;
        qz = (R.m[1][0] - R.m[0][1]) / s;
    } else if (R.m[0][0] > R.m[1][1] && R.m[0][0] > R.m[2][2]) {
        double s = std::sqrt(1.0 + R.m[0][0] - R.m[1][1] - R.m[2][2]) * 2.0;
        qw = (R.m[2][1] - R.m[1][2]) / s;
        qx = 0.25 * s;
        qy = (R.m[0][1] + R.m[1][0]) / s;
        qz = (R.m[0][2] + R.m[2][0]) / s;
    } else if (R.m[1][1] > R.m[2][2]) {
        double s = std::sqrt(1.0 + R.m[1][1] - R.m[0][0] - R.m[2][2]) * 2.0;
        qw = (R.m[0][2] - R.m[2][0]) / s;
        qx = (R.m[0][1] + R.m[1][0]) / s;
        qy = 0.25 * s;
        qz = (R.m[1][2] + R.m[2][1]) / s;
    } else {
        double s = std::sqrt(1.0 + R.m[2][2] - R.m[0][0] - R.m[1][1]) * 2.0;
        qw = (R.m[1][0] - R.m[0][1]) / s;
        qx = (R.m[0][2] + R.m[2][0]) / s;
        qy = (R.m[1][2] + R.m[2][1]) / s;
        qz = 0.25 * s;
    }
    return Quat(static_cast<float>(qw), static_cast<float>(qx),
                static_cast<float>(qy), static_cast<float>(qz)).Normalized();
}

Mat3d QuatToMat3d(const Quat& qIn) noexcept {
    Quat q = qIn.Normalized();
    double xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
    double xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
    double wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
    Mat3d r;
    r.m[0][0] = 1.0 - 2.0 * (yy + zz); r.m[0][1] = 2.0 * (xy - wz);       r.m[0][2] = 2.0 * (xz + wy);
    r.m[1][0] = 2.0 * (xy + wz);       r.m[1][1] = 1.0 - 2.0 * (xx + zz); r.m[1][2] = 2.0 * (yz - wx);
    r.m[2][0] = 2.0 * (xz - wy);       r.m[2][1] = 2.0 * (yz + wx);       r.m[2][2] = 1.0 - 2.0 * (xx + yy);
    return r;
}

// Compute 3x3 SVD E = U * diag(s) * V^T using symmetric eigendecomposition
void SVD3x3(const Mat3d& E, Mat3d& U, double singular[3], Mat3d& Vt) {
    Mat3d EtE = E.Transpose() * E;
    double A[3][3], eval[3], V[3][3];
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            A[i][j] = EtE.m[i][j];
    SymmetricJacobiEigen<3>(A, eval, V);

    // Reverse order so singular values descend: s0 >= s1 >= s2
    Mat3d Vdesc;
    for (int c = 0; c < 3; ++c) {
        int src = 2 - c;
        singular[c] = std::sqrt(std::max(0.0, eval[src]));
        for (int r = 0; r < 3; ++r) Vdesc.m[r][c] = V[r][src];
    }
    if (Vdesc.Determinant() < 0.0) {
        for (int r = 0; r < 3; ++r) Vdesc.m[r][2] = -Vdesc.m[r][2];
    }
    Vt = Vdesc.Transpose();

    // U columns u_k = E * v_k / sigma_k
    for (int c = 0; c < 2; ++c) {
        double invS = (singular[c] > 1e-8) ? (1.0 / singular[c]) : 0.0;
        for (int r = 0; r < 3; ++r) {
            U.m[r][c] = (E.m[r][0] * Vdesc.m[0][c] + E.m[r][1] * Vdesc.m[1][c] + E.m[r][2] * Vdesc.m[2][c]) * invS;
        }
    }
    // Third column = cross product u0 x u1 to enforce exact SO(3)
    U.m[0][2] = U.m[1][0] * U.m[2][1] - U.m[2][0] * U.m[1][1];
    U.m[1][2] = U.m[2][0] * U.m[0][1] - U.m[0][0] * U.m[2][1];
    U.m[2][2] = U.m[0][0] * U.m[1][1] - U.m[1][0] * U.m[0][1];
    // Orthonormalize column 1 slightly against column 0
    double dot01 = U.m[0][0] * U.m[0][1] + U.m[1][0] * U.m[1][1] + U.m[2][0] * U.m[2][1];
    for (int r = 0; r < 3; ++r) U.m[r][1] -= dot01 * U.m[r][0];
    double len1 = std::sqrt(U.m[0][1]*U.m[0][1] + U.m[1][1]*U.m[1][1] + U.m[2][1]*U.m[2][1]);
    if (len1 > 1e-9) for (int r = 0; r < 3; ++r) U.m[r][1] /= len1;
    U.m[0][2] = U.m[1][0] * U.m[2][1] - U.m[2][0] * U.m[1][1];
    U.m[1][2] = U.m[2][0] * U.m[0][1] - U.m[0][0] * U.m[2][1];
    U.m[2][2] = U.m[0][0] * U.m[1][1] - U.m[1][0] * U.m[0][1];
}

// Midpoint Linear Triangulation between two poses (Cam-to-World) and normalized camera rays
bool TriangulatePoint(const CameraPose& poseA, const CameraPose& poseB,
                      const Vec3& rayCamA, const Vec3& rayCamB, Vec3& outWorldPos, float minParallaxCos = 0.9997f) {
    Vec3 dA = poseA.CamToWorldDir(rayCamA).Normalized();
    Vec3 dB = poseB.CamToWorldDir(rayCamB).Normalized();

    float dot = Vec3::Dot(dA, dB);
    if (dot > minParallaxCos) return false; // Too little parallax angle

    Vec3 w0 = poseA.Position - poseB.Position;
    float a = Vec3::Dot(dA, dA);
    float b = Vec3::Dot(dA, dB);
    float c = Vec3::Dot(dB, dB);
    float d = Vec3::Dot(dA, w0);
    float e = Vec3::Dot(dB, w0);

    float denom = a * c - b * b;
    if (std::abs(denom) < 1e-6f) return false;

    float s = (b * e - c * d) / denom;
    float t = (a * e - b * d) / denom;

    if (s <= 0.1f || t <= 0.1f || s > 80.0f || t > 80.0f) return false;

    Vec3 pA = poseA.Position + dA * s;
    Vec3 pB = poseB.Position + dB * t;
    Vec3 mid = (pA + pB) * 0.5f;

    // Check ray closeness
    if ((pA - pB).LengthSquared() > 0.35f) return false;

    // Verify positive Z in both camera spaces
    Vec3 cA = poseA.WorldToCamPoint(mid);
    Vec3 cB = poseB.WorldToCamPoint(mid);
    if (cA.z <= 0.1f || cB.z <= 0.1f) return false;

    outWorldPos = mid;
    return std::isfinite(mid.x) && std::isfinite(mid.y) && std::isfinite(mid.z);
}

bool EstimateEssentialTwoView(const std::vector<Vec2>& ptsA, const std::vector<Vec2>& ptsB,
                              const CameraIntrinsics& K,
                              CameraPose& outPoseB,
                              std::vector<int>& outInlierIndices) {
    const size_t n = ptsA.size();
    if (n < 12) return false;

    std::vector<Vec3> normA(n), normB(n);
    for (size_t i = 0; i < n; ++i) {
        normA[i] = {(ptsA[i].x - K.cx) / K.fx, (ptsA[i].y - K.cy) / K.fy, 1.0f};
        normB[i] = {(ptsB[i].x - K.cx) / K.fx, (ptsB[i].y - K.cy) / K.fy, 1.0f};
    }

    std::mt19937 rng(42);
    std::vector<int> indices(n);
    std::iota(indices.begin(), indices.end(), 0);

    Mat3d bestE{};
    std::vector<int> bestInliers;
    const double sampsonThresh = (3.0 / K.fx) * (3.0 / K.fx);

    for (int iter = 0; iter < 180; ++iter) {
        std::shuffle(indices.begin(), indices.end(), rng);

        // Build 9x9 moment matrix A^T A from 8 correspondences
        double AtA[9][9]{};
        for (int s = 0; s < 8; ++s) {
            const Vec3& a = normA[indices[s]];
            const Vec3& b = normB[indices[s]];
            double row[9] = {
                b.x * a.x, b.x * a.y, b.x,
                b.y * a.x, b.y * a.y, b.y,
                a.x,       a.y,       1.0
            };
            for (int r = 0; r < 9; ++r)
                for (int c = r; c < 9; ++c)
                    AtA[r][c] += row[r] * row[c];
        }
        for (int r = 0; r < 9; ++r)
            for (int c = 0; c < r; ++c)
                AtA[r][c] = AtA[c][r];

        double eval[9], V[9][9];
        SymmetricJacobiEigen<9>(AtA, eval, V);

        Mat3d E;
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                E.m[i][j] = V[i * 3 + j][0]; // smallest eigenvalue vector

        std::vector<int> inliers;
        inliers.reserve(n);
        for (size_t i = 0; i < n; ++i) {
            Vec3 Ex1 = E * normA[i];
            Vec3 Etx2 = E.Transpose() * normB[i];
            double x2tEx1 = normB[i].x * Ex1.x + normB[i].y * Ex1.y + normB[i].z * Ex1.z;
            double denom = Ex1.x * Ex1.x + Ex1.y * Ex1.y + Etx2.x * Etx2.x + Etx2.y * Etx2.y;
            double err = (denom > 1e-12) ? (x2tEx1 * x2tEx1 / denom) : 1e9;
            if (err < sampsonThresh) {
                inliers.push_back(static_cast<int>(i));
            }
        }

        if (inliers.size() > bestInliers.size()) {
            bestInliers = std::move(inliers);
            bestE = E;
        }
    }

    if (bestInliers.size() < 10) return false;

    // Refine E on all inliers and project to Essential manifold (sigma, sigma, 0)
    double AtA[9][9]{};
    for (int idx : bestInliers) {
        const Vec3& a = normA[idx];
        const Vec3& b = normB[idx];
        double row[9] = {b.x*a.x, b.x*a.y, b.x, b.y*a.x, b.y*a.y, b.y, a.x, a.y, 1.0};
        for (int r = 0; r < 9; ++r)
            for (int c = r; c < 9; ++c)
                AtA[r][c] += row[r] * row[c];
    }
    for (int r = 0; r < 9; ++r)
        for (int c = 0; c < r; ++c)
            AtA[r][c] = AtA[c][r];
    double eval[9], V[9][9];
    SymmetricJacobiEigen<9>(AtA, eval, V);
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            bestE.m[i][j] = V[i * 3 + j][0];

    Mat3d U, Vt;
    double sig[3];
    SVD3x3(bestE, U, sig, Vt);

    // W matrix for Essential decomposition
    Mat3d W{};
    W.m[0][1] = -1.0; W.m[1][0] = 1.0; W.m[2][2] = 1.0;
    Mat3d Wt = W.Transpose();

    Mat3d R_cand[2] = { U * W * Vt, U * Wt * Vt };
    for (int k = 0; k < 2; ++k) {
        if (R_cand[k].Determinant() < 0.0) {
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 3; ++c)
                    R_cand[k].m[r][c] = -R_cand[k].m[r][c];
        }
    }

    Vec3 t_dir = {static_cast<float>(U.m[0][2]), static_cast<float>(U.m[1][2]), static_cast<float>(U.m[2][2])};
    CameraPose identityPose;

    int bestCheirality = -1;
    CameraPose chosenPose;

    for (int rIdx = 0; rIdx < 2; ++rIdx) {
        Quat q_w2c = Mat3dToQuat(R_cand[rIdx]);
        Quat q_c2w = q_w2c.Conjugate();
        for (int sign = -1; sign <= 1; sign += 2) {
            Vec3 t_w2c = t_dir * static_cast<float>(sign);
            // P_camB = R_w2c * P_world + t_w2c => Center_world = -R_w2c^T * t_w2c
            CameraPose candPose;
            candPose.Rotation = q_c2w;
            candPose.Position = -(q_c2w.Rotate(t_w2c)) * 0.45f; // Initial canonical scale ~0.45m step

            int good = 0;
            for (int idx : bestInliers) {
                Vec3 wp;
                if (TriangulatePoint(identityPose, candPose, normA[idx], normB[idx], wp, 0.9999f)) {
                    ++good;
                }
            }
            if (good > bestCheirality) {
                bestCheirality = good;
                chosenPose = candPose;
            }
        }
    }

    if (bestCheirality < 6) return false;
    outPoseB = chosenPose;
    outInlierIndices = std::move(bestInliers);
    return true;
}

// Solve linear system J^T J * delta = J^T r (6x6 Cholesky/Gaussian Elimination with pivoting)
bool Solve6x6(double H[6][6], double b[6], double outX[6]) {
    double M[6][7];
    for (int i = 0; i < 6; ++i) {
        for (int j = 0; j < 6; ++j) M[i][j] = H[i][j];
        M[i][6] = b[i];
    }
    for (int col = 0; col < 6; ++col) {
        int piv = col;
        double maxV = std::abs(M[col][col]);
        for (int r = col + 1; r < 6; ++r) {
            if (std::abs(M[r][col]) > maxV) {
                maxV = std::abs(M[r][col]);
                piv = r;
            }
        }
        if (maxV < 1e-12) return false;
        if (piv != col) {
            for (int c = col; c < 7; ++c) std::swap(M[col][c], M[piv][c]);
        }
        double invDiag = 1.0 / M[col][col];
        for (int r = col + 1; r < 6; ++r) {
            double f = M[r][col] * invDiag;
            for (int c = col; c < 7; ++c) M[r][c] -= f * M[col][c];
        }
    }
    for (int r = 5; r >= 0; --r) {
        double sum = M[r][6];
        for (int c = r + 1; c < 6; ++c) sum -= M[r][c] * outX[c];
        outX[r] = sum / M[r][r];
    }
    return true;
}

// Refine CameraPose (Cam-to-World) against 3D-2D correspondences via Huber Levenberg-Marquardt
float RefinePosePnP(const std::vector<Vec3>& worldPts,
                    const std::vector<Vec2>& obsPixels,
                    const CameraIntrinsics& K,
                    CameraPose& inOutPose,
                    std::vector<uint8_t>& outInliers,
                    int iterations = 12) {
    const size_t n = worldPts.size();
    outInliers.assign(n, 0);
    if (n < 4) return 1e6f;

    // Optimize World-to-Cam: R_wc, t_wc where p_cam = R_wc * p_world + t_wc
    Quat q_wc = inOutPose.Rotation.Conjugate();
    Vec3 t_wc = -(q_wc.Rotate(inOutPose.Position));

    for (int iter = 0; iter < iterations; ++iter) {
        double H[6][6]{};
        double b[6]{};
        for (int i = 0; i < 6; ++i) H[i][i] = 1e-3; // LM damping

        double totalErr = 0.0;
        int valid = 0;

        for (size_t i = 0; i < n; ++i) {
            Vec3 pCam = q_wc.Rotate(worldPts[i]) + t_wc;
            if (pCam.z < 0.05f) continue;

            float invZ = 1.0f / pCam.z;
            float invZ2 = invZ * invZ;
            Vec2 proj = {K.fx * pCam.x * invZ + K.cx, K.fy * pCam.y * invZ + K.cy};
            float ex = obsPixels[i].x - proj.x;
            float ey = obsPixels[i].y - proj.y;
            float errNorm = std::sqrt(ex * ex + ey * ey);

            // Huber weight (delta = 4.0 px) reduces outlier pull
            const float delta = 4.0f;
            float w = (errNorm <= delta) ? 1.0f : (delta / errNorm);

            totalErr += errNorm * w;
            ++valid;

            // Analytical Jacobian of [u, v] wrt left-perturbed [delta_theta(3), delta_t(3)]:
            // delta pCam = -[pCam]_x * delta_theta + delta_t
            // du/dtheta:
            float X = pCam.x, Y = pCam.y, Z = pCam.z;
            double J[2][6];
            J[0][0] = -K.fx * X * Y * invZ2;
            J[0][1] =  K.fx * (1.0f + X * X * invZ2);
            J[0][2] = -K.fx * Y * invZ;
            J[0][3] =  K.fx * invZ;
            J[0][4] =  0.0;
            J[0][5] = -K.fx * X * invZ2;

            J[1][0] = -K.fy * (1.0f + Y * Y * invZ2);
            J[1][1] =  K.fy * X * Y * invZ2;
            J[1][2] =  K.fy * X * invZ;
            J[1][3] =  0.0;
            J[1][4] =  K.fy * invZ;
            J[1][5] = -K.fy * Y * invZ2;

            double r[2] = {ex, ey};
            for (int k = 0; k < 2; ++k) {
                for (int rIdx = 0; rIdx < 6; ++rIdx) {
                    b[rIdx] += w * J[k][rIdx] * r[k];
                    for (int cIdx = rIdx; cIdx < 6; ++cIdx) {
                        H[rIdx][cIdx] += w * J[k][rIdx] * J[k][cIdx];
                    }
                }
            }
        }
        for (int rIdx = 0; rIdx < 6; ++rIdx)
            for (int cIdx = 0; cIdx < rIdx; ++cIdx)
                H[rIdx][cIdx] = H[cIdx][rIdx];

        if (valid < 4) break;

        double dx[6]{};
        if (!Solve6x6(H, b, dx)) break;

        Vec3 dRot(static_cast<float>(dx[0]), static_cast<float>(dx[1]), static_cast<float>(dx[2]));
        Vec3 dTrans(static_cast<float>(dx[3]), static_cast<float>(dx[4]), static_cast<float>(dx[5]));
        if (dRot.Length() > 0.35f) dRot = dRot.Normalized() * 0.35f;
        if (dTrans.Length() > 2.0f) dTrans = dTrans.Normalized() * 2.0f;

        Quat dq = QuatFromRotVec(dRot);
        q_wc = (dq * q_wc).Normalized();
        t_wc = dq.Rotate(t_wc) + dTrans;

        if (dRot.LengthSquared() + dTrans.LengthSquared() < 1e-8f) break;
    }

    inOutPose.Rotation = q_wc.Conjugate();
    inOutPose.Position = -(inOutPose.Rotation.Rotate(t_wc));

    double meanErr = 0.0;
    int inlierCount = 0;
    for (size_t i = 0; i < n; ++i) {
        Vec3 pCam = inOutPose.WorldToCamPoint(worldPts[i]);
        if (pCam.z <= 0.05f) continue;
        Vec2 proj = K.Project(pCam);
        float dx = obsPixels[i].x - proj.x;
        float dy = obsPixels[i].y - proj.y;
        float err = std::sqrt(dx * dx + dy * dy);
        if (err <= 4.5f) {
            outInliers[i] = 1;
            meanErr += err;
            ++inlierCount;
        }
    }
    return (inlierCount > 0) ? static_cast<float>(meanErr / inlierCount) : 1e6f;
}

} // namespace

void VisualOdometry::TrackSparseOpticalFlow(const std::vector<float>& grayA, const std::vector<float>& grayB,
                                            int w, int h,
                                            const std::vector<Vec2>& ptsA,
                                            std::vector<Vec2>& outPtsB,
                                            std::vector<uint8_t>& outValid,
                                            float maxFBErrorPx) {
    outPtsB.resize(ptsA.size());
    outValid.assign(ptsA.size(), 0);
    if (ptsA.empty() || w < 16 || h < 16) return;

    GrayPyramid pyrA, pyrB;
    pyrA.Build(grayA, w, h);
    pyrB.Build(grayB, w, h);

    const float maxFBSq = maxFBErrorPx * maxFBErrorPx;

    for (size_t i = 0; i < ptsA.size(); ++i) {
        Vec2 ptB = ptsA[i];
        if (!TrackPointLK(pyrA, pyrB, ptsA[i], ptB)) continue;

        // Forward-Backward consistency check eliminates outliers / occlusions
        Vec2 ptBack = ptB;
        if (!TrackPointLK(pyrB, pyrA, ptB, ptBack)) continue;

        float fbDx = ptsA[i].x - ptBack.x;
        float fbDy = ptsA[i].y - ptBack.y;
        if (fbDx * fbDx + fbDy * fbDy > maxFBSq) continue;

        outPtsB[i] = ptB;
        outValid[i] = 1;
    }
}

bool VisualOdometry::ComputeOpticalFlowGrid(const std::vector<float>& grayA, const std::vector<float>& grayB,
                                            int w, int h,
                                            std::vector<Vec2>& outFlow,
                                            std::vector<float>& outConfidence) {
    if (w < 16 || h < 16 || grayA.size() < static_cast<size_t>(w) * h || grayB.size() < static_cast<size_t>(w) * h) {
        return false;
    }

    GrayPyramid pyrA, pyrB;
    pyrA.Build(grayA, w, h);
    pyrB.Build(grayB, w, h);

    outFlow.assign(static_cast<size_t>(w) * h, {0.0f, 0.0f});
    outConfidence.assign(static_cast<size_t>(w) * h, 0.0f);

    // Track on a 4px sparse grid and bilinearly interpolate to dense pixels for high speed
    constexpr int step = 4;
    const int gw = (w + step - 1) / step;
    const int gh = (h + step - 1) / step;
    std::vector<Vec2> gridFlow(static_cast<size_t>(gw) * gh, {0.0f, 0.0f});
    std::vector<float> gridConf(static_cast<size_t>(gw) * gh, 0.0f);

    for (int gy = 0; gy < gh; ++gy) {
        int y = std::min(gy * step + step / 2, h - 1);
        for (int gx = 0; gx < gw; ++gx) {
            int x = std::min(gx * step + step / 2, w - 1);
            Vec2 ptA{static_cast<float>(x), static_cast<float>(y)};
            Vec2 ptB = ptA;
            if (TrackPointLK(pyrA, pyrB, ptA, ptB, 2)) {
                Vec2 ptBack = ptB;
                if (TrackPointLK(pyrB, pyrA, ptB, ptBack, 2)) {
                    float fb = (ptA.x - ptBack.x) * (ptA.x - ptBack.x) + (ptA.y - ptBack.y) * (ptA.y - ptBack.y);
                    if (fb < 2.25f) {
                        gridFlow[gy * gw + gx] = ptB - ptA;
                        gridConf[gy * gw + gx] = std::clamp(1.0f - fb * 0.35f, 0.1f, 1.0f);
                    }
                }
            }
        }
    }

    for (int y = 0; y < h; ++y) {
        int gy0 = std::min(y / step, gh - 1);
        int gy1 = std::min(gy0 + 1, gh - 1);
        float fy = static_cast<float>(y - gy0 * step) / static_cast<float>(step);
        for (int x = 0; x < w; ++x) {
            int gx0 = std::min(x / step, gw - 1);
            int gx1 = std::min(gx0 + 1, gw - 1);
            float fx = static_cast<float>(x - gx0 * step) / static_cast<float>(step);

            auto sample = [&](int rx, int ry) -> std::pair<Vec2, float> {
                size_t idx = static_cast<size_t>(ry) * gw + rx;
                return {gridFlow[idx], gridConf[idx]};
            };
            auto [f00, c00] = sample(gx0, gy0);
            auto [f10, c10] = sample(gx1, gy0);
            auto [f01, c01] = sample(gx0, gy1);
            auto [f11, c11] = sample(gx1, gy1);

            float wSum = c00 * (1 - fx) * (1 - fy) + c10 * fx * (1 - fy) + c01 * (1 - fx) * fy + c11 * fx * fy;
            if (wSum > 1e-4f) {
                Vec2 num = {
                    f00.x * c00 * (1 - fx) * (1 - fy) + f10.x * c10 * fx * (1 - fy) +
                    f01.x * c01 * (1 - fx) * fy       + f11.x * c11 * fx * fy,
                    f00.y * c00 * (1 - fx) * (1 - fy) + f10.y * c10 * fx * (1 - fy) +
                    f01.y * c01 * (1 - fx) * fy       + f11.y * c11 * fx * fy
                };
                outFlow[y * w + x] = {num.x / wSum, num.y / wSum};
                outConfidence[y * w + x] = std::clamp(wSum, 0.0f, 1.0f);
            }
        }
    }
    return true;
}

bool VisualOdometry::EstimateTrajectory(std::vector<RealityKeyframe>& keyframes,
                                        VisualOdometryOutput& outVO,
                                        const std::atomic<bool>* cancelFlag,
                                        const std::function<void(float, int)>& onProgress) {
    outVO = VisualOdometryOutput{};
    const size_t nFrames = keyframes.size();
    if (nFrames < 2) return false;

    outVO.FrameObservations.resize(nFrames);

    // Frame 0 is canonical World origin in OpenCV camera coordinates (+X Right, +Y Down, +Z Forward)
    keyframes[0].Pose = CameraPose{};
    keyframes[0].HasValidPose = true;
    outVO.ValidPoseCount = 1;

    const int w = keyframes[0].WorkRGB.Width;
    const int h = keyframes[0].WorkRGB.Height;
    const CameraIntrinsics& K = keyframes[0].Intrinsics;

    // 1. Pick optimal initial baseline partner frame among frames [1 .. min(5, n-1)]
    std::vector<Vec2> corners0 = DetectGridShiTomasi(keyframes[0].WorkGray, w, h, 380);
    int partnerIdx = 1;
    std::vector<Vec2> partnerPts;
    std::vector<uint8_t> partnerValid;
    float bestScore = -1.0f;

    const size_t maxPartner = std::min<size_t>(nFrames - 1, 5);
    for (size_t k = 1; k <= maxPartner; ++k) {
        std::vector<Vec2> tracked;
        std::vector<uint8_t> valid;
        TrackSparseOpticalFlow(keyframes[0].WorkGray, keyframes[k].WorkGray, w, h, corners0, tracked, valid);

        int count = 0;
        float dispSum = 0.0f;
        for (size_t i = 0; i < valid.size(); ++i) {
            if (!valid[i]) continue;
            float dx = tracked[i].x - corners0[i].x;
            float dy = tracked[i].y - corners0[i].y;
            dispSum += std::sqrt(dx * dx + dy * dy);
            ++count;
        }
        float meanDisp = count > 0 ? (dispSum / static_cast<float>(count)) : 0.0f;
        // Ideal baseline has many tracks AND meaningful parallax (8..60 px)
        float score = static_cast<float>(count) * std::min(meanDisp, 28.0f);
        if (count >= 18 && score > bestScore) {
            bestScore = score;
            partnerIdx = static_cast<int>(k);
            partnerPts = std::move(tracked);
            partnerValid = std::move(valid);
        }
    }

    if (bestScore < 0.0f) {
        TrackSparseOpticalFlow(keyframes[0].WorkGray, keyframes[1].WorkGray, w, h, corners0, partnerPts, partnerValid);
        partnerIdx = 1;
    }

    // Collect matched pair
    std::vector<Vec2> mA, mB;
    for (size_t i = 0; i < partnerValid.size(); ++i) {
        if (partnerValid[i]) {
            mA.push_back(corners0[i]);
            mB.push_back(partnerPts[i]);
        }
    }

    // Solve Two-View Essential Matrix -> Initial Pose & Sparse 3D Landmarks
    CameraPose partnerPose;
    std::vector<int> essentialInliers;
    bool gotTwoView = EstimateEssentialTwoView(mA, mB, K, partnerPose, essentialInliers);

    if (gotTwoView) {
        keyframes[partnerIdx].Pose = partnerPose;
        keyframes[partnerIdx].HasValidPose = true;

        for (int idx : essentialInliers) {
            Vec3 rA = {(mA[idx].x - K.cx) / K.fx, (mA[idx].y - K.cy) / K.fy, 1.0f};
            Vec3 rB = {(mB[idx].x - K.cx) / K.fx, (mB[idx].y - K.cy) / K.fy, 1.0f};
            Vec3 wp;
            if (TriangulatePoint(keyframes[0].Pose, partnerPose, rA, rB, wp)) {
                int lmIdx = static_cast<int>(outVO.Landmarks.size());
                outVO.Landmarks.push_back({wp, 0, partnerIdx, mB[idx], 2, true});
                outVO.FrameObservations[0].push_back({lmIdx, mA[idx]});
                outVO.FrameObservations[partnerIdx].push_back({lmIdx, mB[idx]});
            }
        }
    }

    // Smooth forward fallback pose initialization if video has almost pure rotation or minimal features
    if (outVO.Landmarks.size() < 12) {
        for (int f = 1; f < static_cast<int>(nFrames); ++f) {
            keyframes[f].Pose = CameraPose{Quat::Identity(), Vec3(0.08f * f, 0.0f, 0.0f)};
            keyframes[f].HasValidPose = true;
        }
        outVO.ValidPoseCount = static_cast<int>(nFrames);
        return true;
    }

    // Interpolate frames between 0 and partnerIdx smoothly, then solve PnP on all frames
    for (int f = 1; f < partnerIdx; ++f) {
        float t = static_cast<float>(f) / static_cast<float>(partnerIdx);
        keyframes[f].Pose.Rotation = Quat::Slerp(keyframes[0].Pose.Rotation, partnerPose.Rotation, t);
        keyframes[f].Pose.Position = Vec3::Lerp(keyframes[0].Pose.Position, partnerPose.Position, t);
        keyframes[f].HasValidPose = true;
    }

    // 2. Sequential Tracking + PnP Refinement + Dynamic Landmark Replenishment
    double errAccum = 0.0;
    int errFrames = 0;

    for (size_t f = 1; f < nFrames; ++f) {
        if (cancelFlag && cancelFlag->load()) return false;

        // Gather active landmarks seen in f - 1
        std::vector<int> prevLmIds;
        std::vector<Vec2> prevPts;
        for (const auto& obs : outVO.FrameObservations[f - 1]) {
            if (obs.LandmarkIndex >= 0 && outVO.Landmarks[obs.LandmarkIndex].Valid) {
                prevLmIds.push_back(obs.LandmarkIndex);
                prevPts.push_back(obs.Pixel);
            }
        }

        std::vector<Vec2> curPts;
        std::vector<uint8_t> curValid;
        if (!prevPts.empty()) {
            TrackSparseOpticalFlow(keyframes[f - 1].WorkGray, keyframes[f].WorkGray, w, h, prevPts, curPts, curValid);
        }

        std::vector<int> pnpLmIds;
        std::vector<Vec3> pnpWorld;
        std::vector<Vec2> pnpPixels;
        for (size_t i = 0; i < curValid.size(); ++i) {
            if (curValid[i]) {
                pnpLmIds.push_back(prevLmIds[i]);
                pnpWorld.push_back(outVO.Landmarks[prevLmIds[i]].WorldPosition);
                pnpPixels.push_back(curPts[i]);
            }
        }

        if (!keyframes[f].HasValidPose) {
            // Extrapolate velocity motion prior from previous frame
            if (f >= 2 && keyframes[f - 1].HasValidPose && keyframes[f - 2].HasValidPose) {
                Vec3 dp = keyframes[f - 1].Pose.Position - keyframes[f - 2].Pose.Position;
                Quat dq = keyframes[f - 1].Pose.Rotation * keyframes[f - 2].Pose.Rotation.Conjugate();
                keyframes[f].Pose.Position = keyframes[f - 1].Pose.Position + dp;
                keyframes[f].Pose.Rotation = (dq * keyframes[f - 1].Pose.Rotation).Normalized();
            } else {
                keyframes[f].Pose = keyframes[f - 1].Pose;
            }
        }

        if (pnpWorld.size() >= 6) {
            std::vector<uint8_t> inliers;
            float meanPxErr = RefinePosePnP(pnpWorld, pnpPixels, K, keyframes[f].Pose, inliers, 14);
            keyframes[f].HasValidPose = true;

            int keptCount = 0;
            for (size_t i = 0; i < inliers.size(); ++i) {
                if (inliers[i]) {
                    int lmId = pnpLmIds[i];
                    outVO.Landmarks[lmId].LastFrame = static_cast<int>(f);
                    outVO.Landmarks[lmId].LastPixel = pnpPixels[i];
                    outVO.Landmarks[lmId].ObservationCount++;
                    outVO.FrameObservations[f].push_back({lmId, pnpPixels[i]});
                    ++keptCount;
                }
            }
            if (meanPxErr < 100.0f) {
                errAccum += meanPxErr;
                ++errFrames;
            }
            ++outVO.ValidPoseCount;

            // Replenish sparse 3D map whenever tracked landmarks thin out
            if (keptCount < 140) {
                std::vector<Vec2> newCorners = DetectGridShiTomasi(keyframes[f - 1].WorkGray, w, h, 260);
                // Filter out corners already close to active observations
                std::vector<Vec2> filtered;
                for (const auto& c : newCorners) {
                    bool dup = false;
                    for (const auto& obs : outVO.FrameObservations[f - 1]) {
                        float dx = c.x - obs.Pixel.x;
                        float dy = c.y - obs.Pixel.y;
                        if (dx * dx + dy * dy < 64.0f) { dup = true; break; }
                    }
                    if (!dup) filtered.push_back(c);
                }

                std::vector<Vec2> trackedNew;
                std::vector<uint8_t> validNew;
                TrackSparseOpticalFlow(keyframes[f - 1].WorkGray, keyframes[f].WorkGray, w, h, filtered, trackedNew, validNew);

                for (size_t i = 0; i < validNew.size(); ++i) {
                    if (!validNew[i]) continue;
                    Vec3 rA = {(filtered[i].x - K.cx) / K.fx, (filtered[i].y - K.cy) / K.fy, 1.0f};
                    Vec3 rB = {(trackedNew[i].x - K.cx) / K.fx, (trackedNew[i].y - K.cy) / K.fy, 1.0f};
                    Vec3 wp;
                    if (TriangulatePoint(keyframes[f - 1].Pose, keyframes[f].Pose, rA, rB, wp, 0.99985f)) {
                        int lmIdx = static_cast<int>(outVO.Landmarks.size());
                        outVO.Landmarks.push_back({wp, static_cast<int>(f - 1), static_cast<int>(f), trackedNew[i], 2, true});
                        outVO.FrameObservations[f - 1].push_back({lmIdx, filtered[i]});
                        outVO.FrameObservations[f].push_back({lmIdx, trackedNew[i]});
                    }
                }
            }
        } else {
            keyframes[f].HasValidPose = true;
            ++outVO.ValidPoseCount;
        }

        if (onProgress) {
            onProgress(static_cast<float>(f + 1) / static_cast<float>(nFrames),
                       static_cast<int>(outVO.Landmarks.size()));
        }
    }

    outVO.AverageReprojectionErrorPx = errFrames > 0 ? static_cast<float>(errAccum / errFrames) : 0.0f;
    return true;
}

} // namespace Hela::RealityForge
