#pragma once

#include <cmath>
#include <iostream>

namespace Hela {

constexpr float PI = 3.14159265358979323846f;

inline float ToRadians(float degrees) noexcept {
    return degrees * (PI / 180.0f);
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

    Vec3 operator+(const Vec3& o) const noexcept { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const noexcept { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const noexcept { return {x * s, y * s, z * s}; }
    Vec3 operator/(float s) const noexcept { return {x / s, y / s, z / s}; }

    Vec3& operator+=(const Vec3& o) noexcept { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) noexcept { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& operator*=(float s) noexcept { x *= s; y *= s; z *= s; return *this; }

    [[nodiscard]] float LengthSquared() const noexcept {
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

    [[nodiscard]] static float Dot(const Vec3& a, const Vec3& b) noexcept {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    }

    [[nodiscard]] static Vec3 Cross(const Vec3& a, const Vec3& b) noexcept {
        return {
            a.y * b.z - a.z * b.y,
            a.z * b.x - a.x * b.z,
            a.x * b.y - a.y * b.x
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

    [[nodiscard]] Mat4 StripTranslation() const noexcept {
        Mat4 r = *this;
        r.m[12] = 0.0f;
        r.m[13] = 0.0f;
        r.m[14] = 0.0f;
        return r;
    }

    const float* Data() const noexcept { return m; }
};

} // namespace Hela
