#pragma once

#include <algorithm>
#include <cmath>
#include <iostream>

namespace Hela {

constexpr float PI = 3.14159265358979323846f;

inline float ToRadians(float degrees) noexcept {
    return degrees * (PI / 180.0f);
}

inline float ToDegrees(float radians) noexcept {
    return radians * (180.0f / PI);
}

// =============================================================================
// Vector 2D (Texture UV Coordinates)
// =============================================================================
struct Vec2 {
    union {
        struct { float u, v; };
        struct { float x, y; };
    };

    constexpr Vec2() : u(0.0f), v(0.0f) {}
    constexpr Vec2(float u_, float v_) : u(u_), v(v_) {}

    constexpr Vec2 operator+(const Vec2& o) const noexcept { return {x + o.x, y + o.y}; }
    constexpr Vec2 operator-(const Vec2& o) const noexcept { return {x - o.x, y - o.y}; }
};

// =============================================================================
// Vector 3D
// =============================================================================
struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    constexpr Vec3() = default;
    constexpr Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}

    constexpr Vec3 operator+(const Vec3& o) const noexcept { return {x + o.x, y + o.y, z + o.z}; }
    constexpr Vec3 operator-(const Vec3& o) const noexcept { return {x - o.x, y - o.y, z - o.z}; }
    constexpr Vec3 operator-() const noexcept { return {-x, -y, -z}; }
    constexpr Vec3 operator*(float s) const noexcept { return {x * s, y * s, z * s}; }
    constexpr Vec3 operator/(float s) const noexcept { return {x / s, y / s, z / s}; }

    constexpr Vec3& operator+=(const Vec3& o) noexcept { x += o.x; y += o.y; z += o.z; return *this; }
    constexpr Vec3& operator-=(const Vec3& o) noexcept { x -= o.x; y -= o.y; z -= o.z; return *this; }
    constexpr Vec3& operator*=(float s) noexcept { x *= s; y *= s; z *= s; return *this; }

    [[nodiscard]] constexpr float LengthSquared() const noexcept {
        return x * x + y * y + z * z;
    }

    [[nodiscard]] float Length() const noexcept {
        return std::sqrt(x * x + y * y + z * z);
    }

    [[nodiscard]] Vec3 Normalized() const noexcept {
        float l = Length();
        if (l > 0.00001f) {
            return *this / l;
        }
        return {0.0f, 0.0f, 0.0f};
    }

    [[nodiscard]] static constexpr float Dot(const Vec3& a, const Vec3& b) noexcept {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    }

    [[nodiscard]] static constexpr Vec3 Cross(const Vec3& a, const Vec3& b) noexcept {
        return {
            a.y * b.z - a.z * b.y,
            a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x
        };
    }

    [[nodiscard]] static constexpr Vec3 Lerp(const Vec3& a, const Vec3& b, float t) noexcept {
        return {
            a.x + (b.x - a.x) * t,
            a.y + (b.y - a.y) * t,
            a.z + (b.z - a.z) * t
        };
    }
};

// =============================================================================
// Vector 4D
// =============================================================================
struct Vec4 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;

    constexpr Vec4() = default;
    constexpr Vec4(float x_, float y_, float z_, float w_) : x(x_), y(y_), z(z_), w(w_) {}
    constexpr Vec4(const Vec3& v, float w_ = 1.0f) : x(v.x), y(v.y), z(v.z), w(w_) {}

    Vec4 operator*(float s) const noexcept { return {x * s, y * s, z * s, w * s}; }
    Vec4 operator/(float s) const noexcept { return {x / s, y / s, z / s, w / s}; }
    constexpr Vec4 operator+(const Vec4& o) const noexcept { return {x + o.x, y + o.y, z + o.z, w + o.w}; }
    constexpr Vec4 operator-(const Vec4& o) const noexcept { return {x - o.x, y - o.y, z - o.z, w - o.w}; }
};

// =============================================================================
// Matrix 4x4 (Column-Major for OpenGL/Vulkan)
// =============================================================================
struct Mat4 {
    float m[16] = {0.0f};

    Mat4() {
        m[0] = 1.0f; m[5] = 1.0f; m[10] = 1.0f; m[15] = 1.0f; // Identity
    }

    static Mat4 Identity() noexcept {
        return Mat4();
    }

    static Mat4 Translation(const Vec3& t) noexcept {
        Mat4 r = Identity();
        r.m[12] = t.x;
        r.m[13] = t.y;
        r.m[14] = t.z;
        return r;
    }

    static Mat4 Scale(const Vec3& s) noexcept {
        Mat4 r = Identity();
        r.m[0] = s.x;
        r.m[5] = s.y;
        r.m[10] = s.z;
        return r;
    }

    static Mat4 RotateX(float radians) noexcept {
        Mat4 r = Identity();
        float c = std::cos(radians);
        float s = std::sin(radians);
        r.m[5] = c;
        r.m[6] = s;
        r.m[9] = -s;
        r.m[10] = c;
        return r;
    }

    static Mat4 RotateY(float radians) noexcept {
        Mat4 r = Identity();
        float c = std::cos(radians);
        float s = std::sin(radians);
        r.m[0] = c;
        r.m[2] = -s;
        r.m[8] = s;
        r.m[10] = c;
        return r;
    }

    static Mat4 RotateZ(float radians) noexcept {
        Mat4 r = Identity();
        float c = std::cos(radians);
        float s = std::sin(radians);
        r.m[0] = c;
        r.m[1] = s;
        r.m[4] = -s;
        r.m[5] = c;
        return r;
    }

    static Mat4 Ortho(float left, float right, float bottom, float top, float zNear, float zFar) noexcept {
        Mat4 r = Identity();
        r.m[0] = 2.0f / (right - left);
        r.m[5] = 2.0f / (top - bottom);
        r.m[10] = -2.0f / (zFar - zNear);
        r.m[12] = -(right + left) / (right - left);
        r.m[13] = -(top + bottom) / (top - bottom);
        r.m[14] = -(zFar + zNear) / (zFar - zNear);
        r.m[15] = 1.0f;
        return r;
    }

    static Mat4 Perspective(float fovRadians, float aspect, float zNear, float zFar) noexcept {
        Mat4 r;
        float tanHalfFov = std::tan(fovRadians / 2.0f);
        r.m[0] = 1.0f / (aspect * tanHalfFov);
        r.m[5] = 1.0f / tanHalfFov;
        r.m[10] = -(zFar + zNear) / (zFar - zNear);
        r.m[11] = -1.0f;
        r.m[14] = -(2.0f * zFar * zNear) / (zFar - zNear);
        r.m[15] = 0.0f;
        return r;
    }

    static Mat4 LookAt(const Vec3& eye, const Vec3& target, const Vec3& up) noexcept {
        Vec3 f = (target - eye).Normalized();
        Vec3 s = Vec3::Cross(f, up).Normalized();
        Vec3 u = Vec3::Cross(s, f);

        Mat4 r = Identity();
        r.m[0] = s.x;
        r.m[4] = s.y;
        r.m[8] = s.z;

        r.m[1] = u.x;
        r.m[5] = u.y;
        r.m[9] = u.z;

        r.m[2] = -f.x;
        r.m[6] = -f.y;
        r.m[10] = -f.z;

        r.m[12] = -Vec3::Dot(s, eye);
        r.m[13] = -Vec3::Dot(u, eye);
        r.m[14] = Vec3::Dot(f, eye);
        return r;
    }

    Mat4 operator*(const Mat4& o) const noexcept {
        Mat4 r;
        for (int row = 0; row < 4; ++row) {
            for (int col = 0; col < 4; ++col) {
                r.m[col * 4 + row] =
                    m[0 * 4 + row] * o.m[col * 4 + 0] +
                    m[1 * 4 + row] * o.m[col * 4 + 1] +
                    m[2 * 4 + row] * o.m[col * 4 + 2] +
                    m[3 * 4 + row] * o.m[col * 4 + 3];
            }
        }
        return r;
    }

    Vec4 operator*(const Vec4& v) const noexcept {
        return {
            m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12] * v.w,
            m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13] * v.w,
            m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14] * v.w,
            m[3] * v.x + m[7] * v.y + m[11] * v.z + m[15] * v.w
        };
    }

    [[nodiscard]] Vec3 TransformPoint(const Vec3& p) const noexcept {
        Vec4 r = (*this) * Vec4(p.x, p.y, p.z, 1.0f);
        if (std::abs(r.w) > 1e-6f) {
            return {r.x / r.w, r.y / r.w, r.z / r.w};
        }
        return {r.x, r.y, r.z};
    }

    [[nodiscard]] Vec3 TransformVector(const Vec3& v) const noexcept {
        return {
            m[0] * v.x + m[4] * v.y + m[8] * v.z,
            m[1] * v.x + m[5] * v.y + m[9] * v.z,
            m[2] * v.x + m[6] * v.y + m[10] * v.z
        };
    }

    [[nodiscard]] Mat4 Transposed() const noexcept {
        Mat4 res;
        for (int i = 0; i < 4; ++i) {
            for (int j = 0; j < 4; ++j) {
                res.m[i * 4 + j] = m[j * 4 + i];
            }
        }
        return res;
    }

    [[nodiscard]] Mat4 Inverse() const noexcept {
        Mat4 inv;
        const float* src = m;
        float* dst = inv.m;

        float a0 = src[0]*src[5] - src[1]*src[4];
        float a1 = src[0]*src[6] - src[2]*src[4];
        float a2 = src[0]*src[7] - src[3]*src[4];
        float a3 = src[1]*src[6] - src[2]*src[5];
        float a4 = src[1]*src[7] - src[3]*src[5];
        float a5 = src[2]*src[7] - src[3]*src[6];
        float b0 = src[8]*src[13] - src[9]*src[12];
        float b1 = src[8]*src[14] - src[10]*src[12];
        float b2 = src[8]*src[15] - src[11]*src[12];
        float b3 = src[9]*src[14] - src[10]*src[13];
        float b4 = src[9]*src[15] - src[11]*src[13];
        float b5 = src[10]*src[15] - src[11]*src[14];

        float det = a0*b5 - a1*b4 + a2*b3 + a3*b2 - a4*b1 + a5*b0;
        if (std::abs(det) < 1e-8f) {
            return Mat4::Identity();
        }
        float invDet = 1.0f / det;

        dst[0]  = ( src[5]*b5 - src[6]*b4 + src[7]*b3) * invDet;
        dst[1]  = (-src[1]*b5 + src[2]*b4 - src[3]*b3) * invDet;
        dst[2]  = ( src[13]*a5 - src[14]*a4 + src[15]*a3) * invDet;
        dst[3]  = (-src[9]*a5 + src[10]*a4 - src[11]*a3) * invDet;

        dst[4]  = (-src[4]*b5 + src[6]*b2 - src[7]*b1) * invDet;
        dst[5]  = ( src[0]*b5 - src[2]*b2 + src[3]*b1) * invDet;
        dst[6]  = (-src[12]*a5 + src[14]*a2 - src[15]*a1) * invDet;
        dst[7]  = ( src[8]*a5 - src[10]*a2 + src[11]*a1) * invDet;

        dst[8]  = ( src[4]*b4 - src[5]*b2 + src[7]*b0) * invDet;
        dst[9]  = (-src[0]*b4 + src[1]*b2 - src[3]*b0) * invDet;
        dst[10] = ( src[12]*a4 - src[13]*a2 + src[15]*a0) * invDet;
        dst[11] = (-src[8]*a4 + src[9]*a2 - src[11]*a0) * invDet;

        dst[12] = (-src[4]*b3 + src[5]*b1 - src[6]*b0) * invDet;
        dst[13] = ( src[0]*b3 - src[1]*b1 + src[2]*b0) * invDet;
        dst[14] = (-src[12]*a3 + src[13]*a1 - src[14]*a0) * invDet;
        dst[15] = ( src[8]*a3 - src[9]*a1 + src[10]*a0) * invDet;

        return inv;
    }

    [[nodiscard]] Mat4 StripTranslation() const noexcept {
        Mat4 r = *this;
        r.m[12] = 0.0f;
        r.m[13] = 0.0f;
        r.m[14] = 0.0f;
        return r;
    }

    [[nodiscard]] Vec3 GetTranslation() const noexcept {
        return { m[12], m[13], m[14] };
    }

    [[nodiscard]] struct Quat GetRotation() const noexcept;

    const float* Data() const noexcept { return m; }
};

// =============================================================================
// Quaternion (Skeletal MoCap & Spatial Rotations)
// =============================================================================
struct Quat {
    float w = 1.0f;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    constexpr Quat() = default;
    constexpr Quat(float w_, float x_, float y_, float z_) : w(w_), x(x_), y(y_), z(z_) {}

    static Quat Identity() noexcept { return {1.0f, 0.0f, 0.0f, 0.0f}; }

    static Quat FromAxisAngle(const Vec3& axis, float radians) noexcept {
        float half = radians * 0.5f;
        float s = std::sin(half);
        Vec3 norm = axis.Normalized();
        return {std::cos(half), norm.x * s, norm.y * s, norm.z * s};
    }

    static Quat FromEuler(float pitch, float yaw, float roll) noexcept {
        // Pitch (X), Yaw (Y), Roll (Z)
        float cp = std::cos(pitch * 0.5f);
        float sp = std::sin(pitch * 0.5f);
        float cy = std::cos(yaw * 0.5f);
        float sy = std::sin(yaw * 0.5f);
        float cr = std::cos(roll * 0.5f);
        float sr = std::sin(roll * 0.5f);

        return {
            cr * cp * cy + sr * sp * sy,
            cr * sp * cy - sr * cp * sy,
            cr * cp * sy + sr * sp * cy,
            sr * cp * cy - cr * sp * sy
        };
    }

    static Quat FromEulerDegrees(const Vec3& deg) noexcept {
        constexpr float kDegToRad = 0.017453292519943295f;
        return FromEuler(deg.x * kDegToRad, deg.y * kDegToRad, deg.z * kDegToRad);
    }

    // Inverse of FromEuler(pitch, yaw, roll), returning Euler angles in degrees
    [[nodiscard]] Vec3 ToEulerDegrees() const noexcept {
        constexpr float kRadToDeg = 57.29577951308232f;
        const Quat q = Normalized();
        const float sinp = 2.0f * (q.w * q.x + q.y * q.z);
        const float cosp = 1.0f - 2.0f * (q.x * q.x + q.y * q.y);
        const float pitch = std::atan2(sinp, cosp);

        const float siny = std::clamp(2.0f * (q.w * q.y - q.x * q.z), -1.0f, 1.0f);
        const float yaw = std::asin(siny);

        const float sinr = 2.0f * (q.x * q.y + q.w * q.z);
        const float cosr = 1.0f - 2.0f * (q.y * q.y + q.z * q.z);
        const float roll = std::atan2(sinr, cosr);

        return { pitch * kRadToDeg, yaw * kRadToDeg, roll * kRadToDeg };
    }

    Quat operator*(const Quat& q) const noexcept {
        return {
            w * q.w - x * q.x - y * q.y - z * q.z,
            w * q.x + x * q.w + y * q.z - z * q.y,
            w * q.y - x * q.z + y * q.w + z * q.x,
            w * q.z + x * q.y - y * q.x + z * q.w
        };
    }

    [[nodiscard]] float Length() const noexcept {
        return std::sqrt(w * w + x * x + y * y + z * z);
    }

    [[nodiscard]] Quat Normalized() const noexcept {
        float len = Length();
        if (len > 1e-6f) {
            float inv = 1.0f / len;
            return {w * inv, x * inv, y * inv, z * inv};
        }
        return Identity();
    }

    [[nodiscard]] static float Dot(const Quat& a, const Quat& b) noexcept {
        return a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z;
    }

    // Spherical Linear Interpolation (Slerp) - High fidelity MoCap interpolation
    [[nodiscard]] static Quat Slerp(const Quat& a, Quat b, float t) noexcept {
        float cosTheta = Dot(a, b);

        // If negative dot, invert to take shortest path on 4D hypersphere
        if (cosTheta < 0.0f) {
            b = {-b.w, -b.x, -b.y, -b.z};
            cosTheta = -cosTheta;
        }

        // Fall back to normalized linear interpolation if angles are extremely close
        if (cosTheta > 0.9995f) {
            return Quat(
                a.w + t * (b.w - a.w),
                a.x + t * (b.x - a.x),
                a.y + t * (b.y - a.y),
                a.z + t * (b.z - a.z)
            ).Normalized();
        }

        float theta = std::acos(std::clamp(cosTheta, -1.0f, 1.0f));
        float sinTheta = std::sin(theta);
        float wa = std::sin((1.0f - t) * theta) / sinTheta;
        float wb = std::sin(t * theta) / sinTheta;

        return {
            wa * a.w + wb * b.w,
            wa * a.x + wb * b.x,
            wa * a.y + wb * b.y,
            wa * a.z + wb * b.z
        };
    }

    [[nodiscard]] Mat4 ToMat4() const noexcept {
        Mat4 r = Mat4::Identity();
        float xx = x * x, yy = y * y, zz = z * z;
        float xy = x * y, xz = x * z, yz = y * z;
        float wx = w * x, wy = w * y, wz = w * z;

        r.m[0] = 1.0f - 2.0f * (yy + zz);
        r.m[1] = 2.0f * (xy + wz);
        r.m[2] = 2.0f * (xz - wy);

        r.m[4] = 2.0f * (xy - wz);
        r.m[5] = 1.0f - 2.0f * (xx + zz);
        r.m[6] = 2.0f * (yz + wx);

        r.m[8] = 2.0f * (xz + wy);
        r.m[9] = 2.0f * (yz - wx);
        r.m[10] = 1.0f - 2.0f * (xx + yy);

        return r;
    }

    [[nodiscard]] Quat Conjugate() const noexcept {
        return {w, -x, -y, -z};
    }

    [[nodiscard]] Quat Inverse() const noexcept {
        const float d = w * w + x * x + y * y + z * z;
        if (d > 1e-6f) {
            const float invD = 1.0f / d;
            return {w * invD, -x * invD, -y * invD, -z * invD};
        }
        return Identity();
    }

    static Quat FromMat4(const Mat4& m) noexcept {
        const float tr = m.m[0] + m.m[5] + m.m[10];
        if (tr > 0.0f) {
            float s = std::sqrt(tr + 1.0f) * 2.0f; // s = 4 * w
            return Quat(0.25f * s, (m.m[6] - m.m[9]) / s, (m.m[8] - m.m[2]) / s, (m.m[1] - m.m[4]) / s).Normalized();
        } else if ((m.m[0] > m.m[5]) && (m.m[0] > m.m[10])) {
            float s = std::sqrt(1.0f + m.m[0] - m.m[5] - m.m[10]) * 2.0f; // s = 4 * x
            return Quat((m.m[6] - m.m[9]) / s, 0.25f * s, (m.m[4] + m.m[1]) / s, (m.m[8] + m.m[2]) / s).Normalized();
        } else if (m.m[5] > m.m[10]) {
            float s = std::sqrt(1.0f + m.m[5] - m.m[0] - m.m[10]) * 2.0f; // s = 4 * y
            return Quat((m.m[8] - m.m[2]) / s, (m.m[4] + m.m[1]) / s, 0.25f * s, (m.m[9] + m.m[6]) / s).Normalized();
        } else {
            float s = std::sqrt(1.0f + m.m[10] - m.m[0] - m.m[5]) * 2.0f; // s = 4 * z
            return Quat((m.m[1] - m.m[4]) / s, (m.m[8] + m.m[2]) / s, (m.m[9] + m.m[6]) / s, 0.25f * s).Normalized();
        }
    }

    [[nodiscard]] Vec3 Rotate(const Vec3& v) const noexcept {
        Vec3 qv(x, y, z);
        Vec3 uv = Vec3::Cross(qv, v);
        Vec3 uuv = Vec3::Cross(qv, uv);
        return v + ((uv * w) + uuv) * 2.0f;
    }
};

inline Quat Mat4::GetRotation() const noexcept {
    return Quat::FromMat4(*this);
}

// =============================================================================
// Spatial & Kinematic Angle Helpers (Used in Motion Matching & Trajectory)
// =============================================================================
inline float WrapAngle(float a) noexcept {
    while (a > PI) a -= 2.0f * PI;
    while (a < -PI) a += 2.0f * PI;
    return a;
}

inline Vec3 YawForward(float yaw) noexcept {
    return {-std::sin(yaw), 0.0f, -std::cos(yaw)};
}

inline Vec3 RotateY(const Vec3& v, float a) noexcept {
    float c = std::cos(a), s = std::sin(a);
    return {c * v.x + s * v.z, v.y, -s * v.x + c * v.z};
}

inline float QuatYaw(const Quat& q) noexcept {
    Vec3 f = q.Rotate({0.0f, 0.0f, -1.0f});
    return std::atan2(-f.x, -f.z);
}

inline Vec3 QuatToRotVec(Quat q) noexcept {
    if (q.w < 0.0f) q = {-q.w, -q.x, -q.y, -q.z};
    float s = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z);
    if (s < 1e-6f) return {q.x * 2.0f, q.y * 2.0f, q.z * 2.0f};
    float ang = 2.0f * std::atan2(s, q.w);
    return Vec3{q.x, q.y, q.z} * (ang / s);
}

inline Quat QuatFromRotVec(const Vec3& v) noexcept {
    float ang = v.Length();
    if (ang < 1e-6f) return Quat{1.0f, v.x * 0.5f, v.y * 0.5f, v.z * 0.5f}.Normalized();
    return Quat::FromAxisAngle(v / ang, ang);
}

// =============================================================================
// Ray & Intersection Utilities
// =============================================================================
struct Ray {
    Vec3 Origin;
    Vec3 Direction;

    constexpr Ray() = default;
    constexpr Ray(const Vec3& origin, const Vec3& dir) : Origin(origin), Direction(dir) {}
};

// 3D Axis-Aligned Bounding Box for Real-time Collision Detection
struct AABB {
    Vec3 min;
    Vec3 max;

    [[nodiscard]] constexpr bool Intersects(const AABB& o) const noexcept {
        return (min.x <= o.max.x && max.x >= o.min.x) &&
               (min.y <= o.max.y && max.y >= o.min.y) &&
               (min.z <= o.max.z && max.z >= o.min.z);
    }
};

inline bool RayIntersectsAABB(const Ray& ray, const Vec3& boxMin, const Vec3& boxMax, float& outDist) noexcept {
    float tmin = 0.0f;
    float tmax = 1e9f;

    for (int i = 0; i < 3; ++i) {
        float o = (i == 0) ? ray.Origin.x : ((i == 1) ? ray.Origin.y : ray.Origin.z);
        float d = (i == 0) ? ray.Direction.x : ((i == 1) ? ray.Direction.y : ray.Direction.z);
        float mn = (i == 0) ? boxMin.x : ((i == 1) ? boxMin.y : boxMin.z);
        float mx = (i == 0) ? boxMax.x : ((i == 1) ? boxMax.y : boxMax.z);

        if (std::abs(d) < 1e-6f) {
            if (o < mn || o > mx) return false;
        } else {
            float invD = 1.0f / d;
            float t1 = (mn - o) * invD;
            float t2 = (mx - o) * invD;
            if (t1 > t2) std::swap(t1, t2);
            tmin = std::max(tmin, t1);
            tmax = std::min(tmax, t2);
            if (tmin > tmax) return false;
        }
    }
    if (tmax < 0.0f) return false;
    outDist = (tmin >= 0.0f) ? tmin : tmax;
    return true;
}

} // namespace Hela
