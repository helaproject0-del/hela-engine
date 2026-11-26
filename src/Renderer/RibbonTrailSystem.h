#pragma once

#include <vector>
#include <memory>
#include "../Math/HelaMath.h"
#include "../Scene/Components.h"

namespace Hela {

struct RibbonVertex {
    Vec3 Position;
    Vec3 Normal;
    Vec4 Color;
    Vec2 UV;
};

class RibbonTrailSystem {
public:
    static Vec3 CatmullRom(const Vec3& p0, const Vec3& p1, const Vec3& p2, const Vec3& p3, float t) noexcept {
        float t2 = t * t;
        float t3 = t2 * t;
        return (p1 * 2.0f +
               (-p0 + p2) * t +
               (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2 +
               (-p0 + p1 * 3.0f - p2 * 3.0f + p3) * t3) * 0.5f;
    }

    static void GenerateTrailMesh(
        const RibbonTrailComponent& trail,
        std::vector<RibbonVertex>& outVertices,
        std::vector<uint32_t>& outIndices,
        int subSteps = 3
    );
};

} // namespace Hela
