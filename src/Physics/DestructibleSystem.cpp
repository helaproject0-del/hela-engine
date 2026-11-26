#include "DestructibleSystem.h"
#include "PhysicsEngine.h"
#include "../Scene/Components.h"
#include <random>
#include <algorithm>
#include <cmath>

namespace Hela {

std::vector<DestructibleFragment> DestructibleSystem::GenerateVoronoiFragments(
    const Vec3& boundsMin, const Vec3& boundsMax, int pieceCount,
    const Vec3& hitPoint, const Vec3& impactImpulse, float explosionImpulse
) {
    std::vector<DestructibleFragment> fragments;
    pieceCount = std::clamp(pieceCount, 4, 32);
    fragments.reserve(pieceCount);

    Vec3 size = boundsMax - boundsMin;
    Vec3 center = (boundsMin + boundsMax) * 0.5f;

    // Grid decomposition along axes based on aspect ratio
    int countX = 2;
    int countY = 2;
    int countZ = 2;
    if (pieceCount >= 12) {
        if (size.y > size.x && size.y > size.z) countY = 3;
        else if (size.x > size.z) countX = 3;
        else countZ = 3;
    }
    if (pieceCount >= 16) {
        countX = 2; countY = 4; countZ = 2;
    }

    Vec3 step = { size.x / static_cast<float>(countX),
                  size.y / static_cast<float>(countY),
                  size.z / static_cast<float>(countZ) };

    std::mt19937 rng(42);
    std::uniform_real_distribution<float> jitterDist(-0.25f, 0.25f);
    std::uniform_real_distribution<float> scaleJitter(0.85f, 1.15f);

    for (int x = 0; x < countX; ++x) {
        for (int y = 0; y < countY; ++y) {
            for (int z = 0; z < countZ; ++z) {
                if (static_cast<int>(fragments.size()) >= pieceCount) break;

                Vec3 cellLocalMin = boundsMin + Vec3(static_cast<float>(x) * step.x,
                                                     static_cast<float>(y) * step.y,
                                                     static_cast<float>(z) * step.z);
                Vec3 cellCenter = cellLocalMin + step * 0.5f;

                // Voronoi centroid jitter
                cellCenter.x += step.x * jitterDist(rng);
                cellCenter.y += step.y * jitterDist(rng);
                cellCenter.z += step.z * jitterDist(rng);

                Vec3 cellSize = { step.x * scaleJitter(rng),
                                  step.y * scaleJitter(rng),
                                  step.z * scaleJitter(rng) };

                // Radial explosion calculation
                Vec3 radialDir = cellCenter - (hitPoint - center);
                if (radialDir.LengthSquared() < 0.001f) {
                    radialDir = {0.0f, 1.0f, 0.0f};
                }
                radialDir = (radialDir.Normalized() + Vec3(0.0f, 0.35f, 0.0f)).Normalized();

                float speed = explosionImpulse * (0.8f + jitterDist(rng) * 0.4f);
                Vec3 impulse = radialDir * speed + impactImpulse * 0.45f;
                Vec3 torque = Vec3::Cross(radialDir, Vec3(0.0f, 1.0f, 0.0f)) * (speed * 0.5f);

                DestructibleFragment frag;
                frag.CenterOffset = cellCenter;
                frag.Size = cellSize;
                frag.InitialImpulse = impulse;
                frag.InitialTorque = torque;
                fragments.push_back(frag);
            }
        }
    }

    return fragments;
}

std::vector<uint32_t> DestructibleSystem::FractureEntity(
    Scene& scene, uint32_t entityID, const Vec3& hitPoint, const Vec3& impactImpulse,
    PhysicsEngine* physics
) {
    std::vector<uint32_t> spawnedFragments;
    Entity target = scene.GetEntity(entityID);
    if (!target.IsValid()) return spawnedFragments;

    const Vec3 worldPos = target.GetTransform().Position;
    const Quat worldRot = Quat::FromEulerDegrees(target.GetTransform().Rotation);
    const Vec3 worldScale = target.GetTransform().Scale;

    DestructibleComponent destructComp;
    if (target.HasDestructible()) {
        target.GetDestructible().IsFractured = true;
        destructComp = target.GetDestructible();
    }

    MeshComponent origMesh;
    if (target.HasMesh()) {
        origMesh = target.GetMesh();
        target.GetMesh().Visible = false;
    }

    // Deactivate original entity and remove its physics body
    target.GetTag().Active = false;
    if (physics) {
        physics->RemoveBody(entityID);
    }

    Vec3 halfExtents = worldScale * 0.5f;
    Vec3 boundsMin = -halfExtents;
    Vec3 boundsMax =  halfExtents;

    std::vector<DestructibleFragment> fragments = GenerateVoronoiFragments(
        boundsMin, boundsMax, destructComp.FracturePieces,
        hitPoint - worldPos, impactImpulse, destructComp.ExplosionImpulse
    );

    spawnedFragments.reserve(fragments.size());

    for (size_t i = 0; i < fragments.size(); ++i) {
        const auto& frag = fragments[i];
        std::string fragName = target.GetTag().Tag + "_Frag" + std::to_string(i);
        Entity fragEntity = scene.CreateEntity(fragName);

        Vec3 fragWorldPos = worldPos + worldRot.Rotate(frag.CenterOffset);
        fragEntity.GetTransform().Position = fragWorldPos;
        fragEntity.GetTransform().Rotation = target.GetTransform().Rotation;
        fragEntity.GetTransform().Scale = frag.Size;

        // Mesh Component for Fragment
        MeshComponent mc;
        mc.Shape = origMesh.Shape == MeshShape::Cylinder ? MeshShape::Cylinder : MeshShape::Cube;
        mc.MaterialType = origMesh.MaterialType;
        mc.BaseColor = origMesh.BaseColor;
        mc.Metallic = origMesh.Metallic;
        mc.Roughness = origMesh.Roughness;
        mc.AO = origMesh.AO;
        mc.CastsShadow = true;
        mc.MaterialAssetPath = origMesh.MaterialAssetPath;
        fragEntity.AddMesh(mc);

        // RigidBody Component
        RigidBodyComponent rbc;
        rbc.IsDynamic = true;
        rbc.Collider = PhysicsColliderType::Box;
        rbc.BoxExtents = frag.Size * 0.5f;
        rbc.Mass = 3.5f;
        rbc.Restitution = 0.35f;
        rbc.Friction = 0.65f;
        fragEntity.AddRigidBody(rbc);

        // Debris Lifecycle Component
        DebrisComponent debComp(destructComp.DebrisLifetime, true);
        debComp.InitialScale = frag.Size;
        fragEntity.AddDebris(debComp);

        if (physics) {
            physics->CreateBody(fragEntity.GetID(), BodyType::Dynamic, ColliderShape::Box, 3.5f);
            physics->ApplyBodyImpulse(fragEntity.GetID(), frag.InitialImpulse);
        }

        spawnedFragments.push_back(fragEntity.GetID());
    }

    return spawnedFragments;
}

void DestructibleSystem::UpdateDebris(Scene& scene, float deltaTime, PhysicsEngine* physics) {
    for (auto& entRec : scene.GetEntities()) {
        if (!entRec.Tag.Active || !entRec.HasDebris) continue;
        auto& debris = entRec.Debris;
        debris.Elapsed += deltaTime;

        if (debris.Elapsed >= debris.Lifetime) {
            entRec.Tag.Active = false;
            if (physics) {
                physics->RemoveBody(entRec.ID);
            }
        } else if (debris.ShrinkOnFade) {
            // Smoothly shrink debris during the last 30% of its lifetime
            float fadeStart = debris.Lifetime * 0.70f;
            if (debris.Elapsed > fadeStart) {
                float remainRatio = 1.0f - (debris.Elapsed - fadeStart) / (debris.Lifetime - fadeStart);
                entRec.Transform.Scale = debris.InitialScale * std::max(remainRatio, 0.05f);
            }
        }
    }
}

} // namespace Hela
