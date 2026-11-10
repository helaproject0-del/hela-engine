#pragma once

#include <vector>
#include <memory>
#include <functional>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include "../Math/HelaMath.h"

namespace Hela {

class Terrain;

namespace PhysicsDetail {
inline Vec3 Rotate(const Quat& input, const Vec3& v) noexcept {
    const Quat q = input.Normalized();
    const Vec3 u(q.x, q.y, q.z);
    return v + Vec3::Cross(u, v) * (2.0f * q.w) + Vec3::Cross(u, Vec3::Cross(u, v)) * 2.0f;
}
inline Vec3 InverseRotate(const Quat& q, const Vec3& v) noexcept {
    const Quat n = q.Normalized();
    return Rotate(Quat(n.w, -n.x, -n.y, -n.z), v);
}
}

// =============================================================================
// Collision Primitives & Collider Shapes
// =============================================================================
enum class ColliderShape {
    Sphere,
    Box,
    Capsule,
    Plane,
    Terrain
};

enum class BodyType {
    Static,    // Immovable, infinite mass (ground, walls, terrain)
    Dynamic,   // Fully simulated with gravity, forces, impulses, and inertia
    Kinematic  // Programmatically moved; infinite mass to dynamic objects
};

// =============================================================================
// Rigid Body Definition
// =============================================================================
class RigidBody {
public:
    uint32_t EntityID = 0;
    BodyType Type = BodyType::Dynamic;
    ColliderShape Shape = ColliderShape::Box;

    // Mass & Inertia Properties
    float Mass = 1.0f;
    float InvMass = 1.0f; // 0.0 for static bodies
    Vec3 InertiaTensor = {1.0f, 1.0f, 1.0f};
    Vec3 InvInertiaTensor = {1.0f, 1.0f, 1.0f};

    // Material Physics Coefficients
    float Restitution = 0.35f; // Bounciness (0.0 = lead/clay, 0.8 = superball)
    float Friction = 0.55f;    // Coulomb surface friction coefficient
    float LinearDamping = 0.08f;
    float AngularDamping = 0.12f;

    // Spatial State
    Vec3 Position = {0.0f, 0.0f, 0.0f};
    Quat Rotation = Quat::Identity();
    Vec3 LinearVelocity = {0.0f, 0.0f, 0.0f};
    Vec3 AngularVelocity = {0.0f, 0.0f, 0.0f}; // radians/sec in world space

    // Accumulated Forces & Torques (cleared after the next simulation tick)
    Vec3 ForceAccum = {0.0f, 0.0f, 0.0f};
    Vec3 TorqueAccum = {0.0f, 0.0f, 0.0f};

    // Shape Parameters
    Vec3 BoxHalfExtents = {0.5f, 0.5f, 0.5f}; // For Box
    float SphereRadius = 0.5f;                // For Sphere
    float CapsuleRadius = 0.4f;               // For Capsule
    float CapsuleHeight = 1.8f;               // For Capsule
    Vec3 PlaneNormal = {0.0f, 1.0f, 0.0f};     // For Plane
    float PlaneDistance = 0.0f;               // For Plane

    bool IsAwake = true;
    float SleepTimer = 0.0f;

    RigidBody() = default;
    RigidBody(uint32_t entityID, BodyType type, ColliderShape shape, float mass = 1.0f)
        : EntityID(entityID), Type(type), Shape(shape), Mass(mass) {
        SetMass(mass);
    }

    void SetMass(float mass) noexcept {
        if (Type != BodyType::Dynamic || !std::isfinite(mass) || mass <= 0.0001f) {
            Mass = 0.0f;
            InvMass = 0.0f;
            InertiaTensor = {0.0f, 0.0f, 0.0f};
            InvInertiaTensor = {0.0f, 0.0f, 0.0f};
        } else {
            Mass = mass;
            InvMass = 1.0f / mass;
            ComputeInertia();
        }
    }

    void ComputeInertia() noexcept {
        if (InvMass == 0.0f) return;
        if (Shape == ColliderShape::Sphere) {
            float I = (2.0f / 5.0f) * Mass * SphereRadius * SphereRadius;
            InertiaTensor = {I, I, I};
        } else if (Shape == ColliderShape::Box) {
            const float w2 = 4.0f * BoxHalfExtents.x * BoxHalfExtents.x;
            const float h2 = 4.0f * BoxHalfExtents.y * BoxHalfExtents.y;
            const float d2 = 4.0f * BoxHalfExtents.z * BoxHalfExtents.z;
            InertiaTensor.x = (1.0f / 12.0f) * Mass * (h2 + d2);
            InertiaTensor.y = (1.0f / 12.0f) * Mass * (w2 + d2);
            InertiaTensor.z = (1.0f / 12.0f) * Mass * (w2 + h2);
        } else {
            InertiaTensor = {1.0f, 1.0f, 1.0f};
        }
        InvInertiaTensor.x = InertiaTensor.x > 1e-5f ? 1.0f / InertiaTensor.x : 0.0f;
        InvInertiaTensor.y = InertiaTensor.y > 1e-5f ? 1.0f / InertiaTensor.y : 0.0f;
        InvInertiaTensor.z = InertiaTensor.z > 1e-5f ? 1.0f / InertiaTensor.z : 0.0f;
    }

    void ApplyForce(const Vec3& force) noexcept {
        if (Type != BodyType::Dynamic) return;
        ForceAccum = ForceAccum + force;
        IsAwake = true;
    }

    void ApplyForceAtPoint(const Vec3& force, const Vec3& worldPoint) noexcept {
        if (Type != BodyType::Dynamic) return;
        ForceAccum = ForceAccum + force;
        Vec3 r = worldPoint - Position;
        TorqueAccum = TorqueAccum + Vec3::Cross(r, force);
        IsAwake = true;
    }

    void ApplyImpulse(const Vec3& impulse) noexcept {
        if (Type != BodyType::Dynamic) return;
        LinearVelocity = LinearVelocity + impulse * InvMass;
        IsAwake = true;
    }

    void ApplyImpulseAtPoint(const Vec3& impulse, const Vec3& worldPoint) noexcept {
        if (Type != BodyType::Dynamic) return;
        LinearVelocity = LinearVelocity + impulse * InvMass;
        Vec3 r = worldPoint - Position;
        Vec3 dTorque = Vec3::Cross(r, impulse);
        Vec3 localTorque = PhysicsDetail::InverseRotate(Rotation, dTorque);
        localTorque = {localTorque.x * InvInertiaTensor.x,
                       localTorque.y * InvInertiaTensor.y,
                       localTorque.z * InvInertiaTensor.z};
        AngularVelocity = AngularVelocity + PhysicsDetail::Rotate(Rotation, localTorque);
        IsAwake = true;
    }

    [[nodiscard]] Vec3 ApplyInverseInertiaWorld(const Vec3& torque) const noexcept {
        const Vec3 local = PhysicsDetail::InverseRotate(Rotation, torque);
        return PhysicsDetail::Rotate(Rotation, Vec3(local.x * InvInertiaTensor.x,
                                                    local.y * InvInertiaTensor.y,
                                                    local.z * InvInertiaTensor.z));
    }

    [[nodiscard]] Vec3 GetVelocityAtPoint(const Vec3& worldPoint) const noexcept {
        Vec3 r = worldPoint - Position;
        return LinearVelocity + Vec3::Cross(AngularVelocity, r);
    }

    [[nodiscard]] Mat4 GetTransformMatrix() const noexcept {
        return Mat4::Translation(Position) * Rotation.ToMat4();
    }
};

// =============================================================================
// Contact & Collision Manifold
// =============================================================================
struct ContactPoint {
    Vec3 Position;        // Contact point in world space
    Vec3 Normal;          // Contact normal (pointing from BodyA towards BodyB)
    float Penetration = 0.0f; // Overlap depth
    float NormalImpulse = 0.0f;
    float TangentImpulse = 0.0f;
    float RestitutionBias = 0.0f;
    Vec3 TangentImpulseVector = {0.0f, 0.0f, 0.0f};
};

struct CollisionManifold {
    RigidBody* BodyA = nullptr;
    RigidBody* BodyB = nullptr;
    std::vector<ContactPoint> Contacts;
};

// =============================================================================
// Raycast Hit Information
// =============================================================================
struct PhysicsRaycastHit {
    bool Hit = false;
    Vec3 Point = {0.0f, 0.0f, 0.0f};
    Vec3 Normal = {0.0f, 1.0f, 0.0f};
    float Distance = 1e9f;
    RigidBody* Body = nullptr;
    uint32_t EntityID = 0;
};

// =============================================================================
// Physics World & Simulation Engine
// =============================================================================
class PhysicsEngine {
private:
    Vec3 m_Gravity = {0.0f, -20.0f, 0.0f}; // Responsive AAA game gravity (prevents floaty/moon-like physics)
    std::vector<std::unique_ptr<RigidBody>> m_Bodies;
    Terrain* m_ActiveTerrain = nullptr;
    float m_Accumulator = 0.0f;
    float m_FixedTimeStep = 1.0f / 60.0f;
    float m_MaxFrameTime = 0.25f;
    int m_MaxSubSteps = 16;
    struct Impl;
    std::unique_ptr<Impl> m_Impl;

public:
    PhysicsEngine();
    ~PhysicsEngine();
    PhysicsEngine(const PhysicsEngine&) = delete;
    PhysicsEngine& operator=(const PhysicsEngine&) = delete;

    void Initialize();
    void Reset();
    void StepSimulation(float deltaTime);

    // Rigid Body Management
    RigidBody* CreateBody(uint32_t entityID, BodyType type, ColliderShape shape, float mass = 1.0f);
    void RemoveBody(uint32_t entityID);
    RigidBody* GetBodyByEntityID(uint32_t entityID);
    [[nodiscard]] const std::vector<std::unique_ptr<RigidBody>>& GetBodies() const noexcept { return m_Bodies; }

    // Terrain Integration
    void SetActiveTerrain(Terrain* terrain) noexcept;
    [[nodiscard]] Terrain* GetActiveTerrain() const noexcept { return m_ActiveTerrain; }

    // World Forces & Environmental Queries
    void SetGravity(const Vec3& g) noexcept { m_Gravity = g; }
    [[nodiscard]] Vec3 GetGravity() const noexcept { return m_Gravity; }

    void ApplyExplosionImpulse(const Vec3& center, float radius, float peakImpulse);
    bool Raycast(const Ray& ray, float maxDistance, PhysicsRaycastHit& outHit);

    // Character Kinetic Push Interaction (Character walking into physics props)
    void ResolveCharacterKinematics(const Vec3& charPos, float charRadius, const Vec3& charVelocity, float dt);
    void SetFixedTimeStep(float seconds) noexcept { if (std::isfinite(seconds) && seconds > 0.0f) m_FixedTimeStep = seconds; }
    [[nodiscard]] float GetInterpolationAlpha() const noexcept { return std::clamp(m_Accumulator / m_FixedTimeStep, 0.0f, 1.0f); }

    // Jolt Physics Character Virtual Controller (AAA Kinematic Character Physics)
    void InitCharacterVirtual(const Vec3& startFeetPos);
    void UpdateCharacterVirtual(const Vec3& horizontalVelocity, bool jump, float dt);
    [[nodiscard]] Vec3 GetCharacterVirtualFeetPosition() const;
    [[nodiscard]] Vec3 GetCharacterVirtualLinearVelocity() const;
    [[nodiscard]] bool IsCharacterVirtualOnGround() const;
    void SetCharacterVirtualFeetPosition(const Vec3& feetPos);
    void StopCharacterVirtualHorizontalVelocity();
    void ApplyCharacterVirtualImpulse(const Vec3& velocityImpulse);
    [[nodiscard]] bool HasCharacterVirtual() const;

    // Static Scene Colliders Synchronization with Jolt Physics System
    void SyncSceneColliders(const std::vector<AABB>& colliders);

private:
    size_t m_LastColliderHash = 0;
};

} // namespace Hela
