#pragma once

#include <cstdint>
#include <string>
#include <algorithm>
#include <cmath>
#include "../../Math/HelaMath.h"

namespace Hela::NEXUS {

// Coordinate System Conventions:
// Right-handed Cartesian: +X = Right, +Y = Up, +Z = Out of screen (towards viewer).
// Camera space: looks down -Z (OpenGL convention).
// Base units: 1.0 unit = 1.0 meter.

enum class RepresentationType : uint8_t {
    Gaussian = 0,
    Surfel = 1,
    SignedDistanceField = 2,
    Neural = 3,
    HybridMesh = 4
};

enum class CoordinateConvention : uint8_t {
    Identity = 0,         // HELA native Right-Handed (+X Right, +Y Up, +Z Out)
    ColmapOpenCV = 1      // COLMAP / OpenCV (+X Right, +Y Down, +Z Forward -> 180 deg around X: Y -> -Y, Z -> -Z)
};

[[nodiscard]] inline const char* CoordinateConventionToString(CoordinateConvention conv) noexcept {
    switch (conv) {
        case CoordinateConvention::Identity:     return "HELA Native (+Y Up, -Z Forward)";
        case CoordinateConvention::ColmapOpenCV: return "COLMAP/OpenCV (+Y Down, +Z Forward)";
        default:                                 return "Unknown";
    }
}

enum class RasterizerPrimitive : uint8_t {
    InstancedQuad = 0,   // Primary GL 3.3 path: 2-triangle camera-facing billboard proxy
    PointSprite = 1      // Pure point primitive path: GL_POINTS with gl_PointSize
};

enum class NexusResult : uint8_t {
    Success = 0,
    FileNotFound,
    InvalidHeader,
    UnsupportedFormat,
    MalformedPayload,
    BufferOverflow,
    DeviceError,
    UnknownError
};

[[nodiscard]] inline const char* NexusResultToString(NexusResult res) noexcept {
    switch (res) {
        case NexusResult::Success:           return "Success";
        case NexusResult::FileNotFound:      return "File Not Found";
        case NexusResult::InvalidHeader:     return "Invalid Header";
        case NexusResult::UnsupportedFormat: return "Unsupported Format";
        case NexusResult::MalformedPayload:  return "Malformed Payload";
        case NexusResult::BufferOverflow:    return "Buffer Overflow";
        case NexusResult::DeviceError:       return "Device Error";
        default:                             return "Unknown Error";
    }
}

// Axis-Aligned Bounding Box (AABB)
struct AxisAlignedBoundingBox {
    Vec3 Min = {  1e9f,  1e9f,  1e9f };
    Vec3 Max = { -1e9f, -1e9f, -1e9f };

    [[nodiscard]] constexpr bool IsValid() const noexcept {
        return Min.x <= Max.x && Min.y <= Max.y && Min.z <= Max.z;
    }

    [[nodiscard]] constexpr Vec3 Center() const noexcept {
        return (Min + Max) * 0.5f;
    }

    [[nodiscard]] constexpr Vec3 Extents() const noexcept {
        return (Max - Min) * 0.5f;
    }

    [[nodiscard]] constexpr Vec3 Size() const noexcept {
        return Max - Min;
    }

    void Encapsulate(const Vec3& p) noexcept {
        Min.x = std::min(Min.x, p.x);
        Min.y = std::min(Min.y, p.y);
        Min.z = std::min(Min.z, p.z);

        Max.x = std::max(Max.x, p.x);
        Max.y = std::max(Max.y, p.y);
        Max.z = std::max(Max.z, p.z);
    }

    void Encapsulate(const AxisAlignedBoundingBox& b) noexcept {
        if (!b.IsValid()) return;
        Encapsulate(b.Min);
        Encapsulate(b.Max);
    }

    [[nodiscard]] bool Contains(const Vec3& p) const noexcept {
        return p.x >= Min.x && p.x <= Max.x &&
               p.y >= Min.y && p.y <= Max.y &&
               p.z >= Min.z && p.z <= Max.z;
    }

    void Reset() noexcept {
        Min = {  1e9f,  1e9f,  1e9f };
        Max = { -1e9f, -1e9f, -1e9f };
    }
};

} // namespace Hela::NEXUS
