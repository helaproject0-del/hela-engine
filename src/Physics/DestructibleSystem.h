#pragma once

#include <vector>
#include <string>
#include <memory>
#include <cstdint>
#include "../Math/HelaMath.h"
#include "../Scene/Scene.h"

namespace Hela {

class PhysicsEngine;

struct DestructibleFragment {
    Vec3 CenterOffset{0.0f, 0.0f, 0.0f};
    Vec3 Size{1.0f, 1.0f, 1.0f};
    Vec3 InitialImpulse{0.0f, 0.0f, 0.0f};
    Vec3 InitialTorque{0.0f, 0.0f, 0.0f};
};

class DestructibleSystem {
public:
    static std::vector<DestructibleFragment> GenerateVoronoiFragments(
        const Vec3& boundsMin, const Vec3& boundsMax, int pieceCount,
        const Vec3& hitPoint, const Vec3& impactImpulse, float explosionImpulse = 8.0f
    );

    static std::vector<uint32_t> FractureEntity(
        Scene& scene, uint32_t entityID, const Vec3& hitPoint, const Vec3& impactImpulse,
        PhysicsEngine* physics = nullptr
    );

    static void UpdateDebris(Scene& scene, float deltaTime, PhysicsEngine* physics = nullptr);
};

} // namespace Hela
