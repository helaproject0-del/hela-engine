#pragma once

#include <array>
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
class Scene;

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
    Terrain,
    ConvexHull,
    Mesh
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

    // Accumulated Forces, Impulses & Torques (cleared after the next simulation tick)
    Vec3 ForceAccum = {0.0f, 0.0f, 0.0f};
    Vec3 ImpulseAccum = {0.0f, 0.0f, 0.0f};
    Vec3 TorqueAccum = {0.0f, 0.0f, 0.0f};
    float GravityScale = 1.0f;

    // Shape Parameters
    Vec3 BoxHalfExtents = {0.5f, 0.5f, 0.5f}; // For Box
    float SphereRadius = 0.5f;                // For Sphere
    float CapsuleRadius = 0.4f;               // For Capsule
    float CapsuleHeight = 1.8f;               // For Capsule
    Vec3 PlaneNormal = {0.0f, 1.0f, 0.0f};     // For Plane
    float PlaneDistance = 0.0f;               // For Plane
    std::vector<Vec3> MeshVertices;           // For ConvexHull / Mesh
    std::vector<uint32_t> MeshIndices;        // For Mesh
    bool IsTrigger = false;                   // Sensor-only body (no physical impulse)

    // Buoyancy Parameters (Jolt ApplyBuoyancyImpulse against active water surface)
    bool BuoyancyEnabled = false;
    float Buoyancy = 1.45f;
    float LinearDragInWater = 1.25f;
    float AngularDragInWater = 1.0f;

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
        ImpulseAccum = ImpulseAccum + impulse;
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
// Real-Time Collision Contact Event (Dispatched to Gameplay & Scripting)
// =============================================================================
struct CollisionContactEvent {
    uint32_t EntityA = 0;
    uint32_t EntityB = 0;
    Vec3 Point = {0.0f, 0.0f, 0.0f};
    Vec3 Normal = {0.0f, 1.0f, 0.0f};
    float RelativeVelocity = 0.0f;
    bool IsAdded = true; // true = OnCollisionEnter, false = OnCollisionExit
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
    bool ApplyBodyImpulse(uint32_t entityID, const Vec3& impulse);
    bool ApplyBodyForce(uint32_t entityID, const Vec3& force);
    bool SetBodyGravityScale(uint32_t entityID, float scale);
    bool Raycast(const Ray& ray, float maxDistance, PhysicsRaycastHit& outHit);
    bool RaycastSolid(const Ray& ray, float maxDistance, PhysicsRaycastHit& outHit, bool staticOrHeavyOnly = false);
    bool SphereCastSolid(const Vec3& start, const Vec3& dir, float radius, float maxDistance, PhysicsRaycastHit& outHit, bool staticOrHeavyOnly = false);

    // Collision Event Queue (Dispatched to ScriptEngine & Gameplay)
    [[nodiscard]] std::vector<CollisionContactEvent> PopCollisionEvents();

    // Character Kinetic Push Interaction (Character walking into physics props)
    void ResolveCharacterKinematics(const Vec3& charPos, float charRadius, const Vec3& charVelocity, float dt);
    void SetFixedTimeStep(float seconds) noexcept { if (std::isfinite(seconds) && seconds > 0.0f) m_FixedTimeStep = seconds; }
    [[nodiscard]] float GetInterpolationAlpha() const noexcept { return std::clamp(m_Accumulator / m_FixedTimeStep, 0.0f, 1.0f); }

    // Jolt Physics Character Virtual Controller (AAA Kinematic Character Physics)
    struct CharacterJumpSettings {
        float JumpVelocity        = 6.95f;
        float BaseGravityY        = -21.0f;
        float FallingGravityScale = 1.32f;
        float JumpCutGravityScale = 1.80f;
        float ApexGravityScale    = 0.82f;
        float CoyoteTime          = 0.11f;
        bool  JumpHeld            = true;
    };
    void InitCharacterVirtual(const Vec3& startFeetPos);
    void SetCharacterJumpSettings(const CharacterJumpSettings& settings) noexcept;
    void UpdateCharacterVirtual(const Vec3& horizontalVelocity, bool jump, float dt);
    [[nodiscard]] bool DidCharacterJustJump() const noexcept;
    [[nodiscard]] float GetLastLandingImpactSpeed() const noexcept;
    void BeginCharacterVirtualTraversal();
    void SetCharacterVirtualTraversalFeetPosition(const Vec3& feetPos, const Vec3& approxVel);
    void EndCharacterVirtualTraversal(const Vec3& exitFeetPos, const Vec3& exitVel);
    [[nodiscard]] bool IsCharacterVirtualInTraversal() const noexcept;
    [[nodiscard]] Vec3 GetCharacterVirtualFeetPosition() const;
    [[nodiscard]] Vec3 GetCharacterVirtualLinearVelocity() const;
    [[nodiscard]] bool IsCharacterVirtualOnGround() const;
    void SetCharacterVirtualFeetPosition(const Vec3& feetPos);
    void StopCharacterVirtualHorizontalVelocity();
    void ApplyCharacterVirtualImpulse(const Vec3& velocityImpulse);
    [[nodiscard]] bool HasCharacterVirtual() const;

    // Static Scene Colliders Synchronization with Jolt Physics System
    struct OrientedCollider {
        Vec3 Center = {0.0f, 0.0f, 0.0f};
        Vec3 HalfExtents = {0.5f, 0.5f, 0.5f};
        Quat Rotation = Quat::Identity();
        bool IsTrigger = false;
        uint32_t EntityID = 0;
    };
    void SyncSceneColliders(const std::vector<AABB>& colliders);
    void SyncOrientedSceneColliders(const std::vector<OrientedCollider>& colliders);
    void SyncSceneCollidersFromScene(const Scene& scene);
    [[nodiscard]] size_t GetStaticMeshColliderCount() const noexcept;

    // Humanoid Ragdoll Physics (Jolt Ragdoll + SwingTwist Joints)
    struct RagdollLimbDef {
        std::string BoneName;
        int ParentIndex = -1;
        Vec3 Position = {0.0f, 0.0f, 0.0f};
        Quat Rotation = Quat::Identity();
        float CapsuleRadius = 0.08f;
        float CapsuleHalfHeight = 0.16f;
        float Mass = 6.0f;
    };
    bool CreateRagdoll(uint32_t entityID, const std::vector<RagdollLimbDef>& limbs, const Vec3& initialImpulse = {0.0f, 0.0f, 0.0f});
    void DestroyRagdoll(uint32_t entityID);
    [[nodiscard]] bool HasRagdoll(uint32_t entityID) const;
    bool GetRagdollLimbTransforms(uint32_t entityID, std::vector<Mat4>& outWorldMatrices) const;
    bool ApplyRagdollImpulse(uint32_t entityID, int limbIndex, const Vec3& impulse);
    bool ApplyRagdollLimbImpulseByName(uint32_t entityID, const std::string& boneName, const Vec3& impulse);
    bool SetRagdollLimbTransforms(uint32_t entityID, const std::vector<Mat4>& worldMatrices);

    // Water Surface & Jolt Buoyancy Impulse Integration
    void SetWaterSurface(const Vec3& center, const Vec2& size, bool enabled) noexcept {
        m_WaterCenter = center;
        m_WaterSize = size;
        m_WaterEnabled = enabled && size.x > 0.01f && size.y > 0.01f;
    }
    [[nodiscard]] bool IsWaterSurfaceEnabled() const noexcept { return m_WaterEnabled; }
    [[nodiscard]] const Vec3& GetWaterSurfaceCenter() const noexcept { return m_WaterCenter; }
    [[nodiscard]] const Vec2& GetWaterSurfaceSize() const noexcept { return m_WaterSize; }

    // Jolt WheeledVehicle / Motorcycle Simulation
    struct VehicleDesc {
        bool IsMotorcycle = false;
        Vec3 ChassisHalfExtents = {0.95f, 0.38f, 2.05f};
        float Mass = 1400.0f;
        float WheelRadius = 0.36f;
        float WheelWidth = 0.24f;
        float WheelBaseHalf = 1.38f;
        float TrackHalfWidth = 0.85f;
        float SuspensionMinLength = 0.22f;
        float SuspensionMaxLength = 0.50f;
        float SuspensionFrequency = 1.8f;
        float SuspensionDamping = 0.65f;
        float MaxEngineTorque = 650.0f;
        float MaxSteerAngleDeg = 32.0f;
        bool AllWheelDrive = true;
    };
    struct VehicleState {
        Vec3 Position = {0.0f, 0.0f, 0.0f};
        Quat Rotation = Quat::Identity();
        Vec3 LinearVelocity = {0.0f, 0.0f, 0.0f};
        float SpeedKmh = 0.0f;
        float EngineRPM = 850.0f;
        int CurrentGear = 1;
        uint8_t WheelCount = 0;
        std::array<Mat4, 4> WheelLocalTransforms = {
            Mat4::Identity(), Mat4::Identity(), Mat4::Identity(), Mat4::Identity()
        };
    };
    bool CreateVehicle(uint32_t entityID, const Vec3& position, const Quat& rotation, const VehicleDesc& desc);
    void DestroyVehicle(uint32_t entityID);
    [[nodiscard]] bool HasVehicle(uint32_t entityID) const;
    void UpdateVehicleInput(uint32_t entityID, float throttle, float steering, float brake, float handbrake = 0.0f);
    bool GetVehicleState(uint32_t entityID, VehicleState& outState) const;

    // Jolt XPBD SoftBody Cloth Simulation
    struct SoftBodyClothDesc {
        int GridWidth = 8;
        int GridHeight = 8;
        Vec2 Size = {2.0f, 1.5f};
        float VertexCompliance = 0.0002f;
        float BendCompliance = 0.0025f;
        bool PinTopEdge = true;
        float GravityScale = 1.0f;
    };
    bool CreateSoftBodyCloth(uint32_t entityID, const Vec3& position, const Quat& rotation, const SoftBodyClothDesc& desc);
    void DestroySoftBody(uint32_t entityID);
    [[nodiscard]] bool HasSoftBody(uint32_t entityID) const;
    void SetSoftBodyWind(uint32_t entityID, const Vec3& windVelocity);
    bool GetSoftBodyVertices(uint32_t entityID, std::vector<Vec3>& outWorldPositions) const;

private:
    size_t m_LastColliderHash = 0;
    size_t m_LastOrientedColliderHash = 0;
    bool m_WaterEnabled = false;
    Vec3 m_WaterCenter = {0.0f, 0.0f, 0.0f};
    Vec2 m_WaterSize = {0.0f, 0.0f};
};

} // namespace Hela
