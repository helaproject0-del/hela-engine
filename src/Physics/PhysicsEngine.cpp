#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/PlaneShape.h>
#include <Jolt/Physics/Collision/Shape/HeightFieldShape.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayer.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include "../Renderer/Terrain.h"
#include "PhysicsEngine.h"
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <iostream>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace Hela {
namespace {
using ObjectLayer = JPH::ObjectLayer;
constexpr ObjectLayer NonMoving = 0;
constexpr ObjectLayer Moving = 1;
constexpr JPH::BroadPhaseLayer BroadNonMoving(0);
constexpr JPH::BroadPhaseLayer BroadMoving(1);

class Layers final : public JPH::BroadPhaseLayerInterface {
public:
    JPH::uint GetNumBroadPhaseLayers() const override { return 2; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(ObjectLayer layer) const override {
        return layer == NonMoving ? BroadNonMoving : BroadMoving;
    }
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override {
        return layer == BroadNonMoving ? "NonMoving" : "Moving";
    }
};
class ObjectVsBroad final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(ObjectLayer object, JPH::BroadPhaseLayer broad) const override {
        return object == Moving || broad == BroadMoving;
    }
};
class ObjectPairs final : public JPH::ObjectLayerPairFilter {
public:
    bool ShouldCollide(ObjectLayer a, ObjectLayer b) const override { return a == Moving || b == Moving; }
};

JPH::Vec3 ToJolt(const Vec3& v) { return {v.x, v.y, v.z}; }
Vec3 FromJolt(JPH::Vec3 v) { return {v.GetX(), v.GetY(), v.GetZ()}; }
JPH::Quat ToJolt(const Quat& q) { return {q.x, q.y, q.z, q.w}; }
Quat FromJolt(JPH::Quat q) { return {q.GetW(), q.GetX(), q.GetY(), q.GetZ()}; }

void Trace(const char* format, ...) {
    char message[1024]{};
    va_list args;
    va_start(args, format);
    std::vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    std::cerr << "[Jolt] " << message << '\n';
}
void InitJolt() {
    static std::once_flag once;
    std::call_once(once, [] {
        JPH::RegisterDefaultAllocator();
        JPH::Trace = Trace;
        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();
    });
}

JPH::ShapeRefC MakeShape(const RigidBody& body) {
    switch (body.Shape) {
    case ColliderShape::Sphere:
        return new JPH::SphereShape(std::max(body.SphereRadius, 0.001f));
    case ColliderShape::Capsule:
        return new JPH::CapsuleShape(std::max(body.CapsuleHeight * 0.5f - body.CapsuleRadius, 0.001f),
                                     std::max(body.CapsuleRadius, 0.001f));
    case ColliderShape::Plane: {
        const JPH::Plane plane(JPH::Vec3::sAxisY(), -body.PlaneDistance);
        JPH::PlaneShapeSettings settings(plane, nullptr, 10000.0f);
        auto result = settings.Create();
        return result.IsValid() ? result.Get() : nullptr;
    }
    case ColliderShape::Terrain:
    case ColliderShape::Box:
    default:
        return new JPH::BoxShape(ToJolt({std::max(body.BoxHalfExtents.x, 0.001f),
                                         std::max(body.BoxHalfExtents.y, 0.001f),
                                         std::max(body.BoxHalfExtents.z, 0.001f)}));
    }
}
}

struct PhysicsEngine::Impl {
    Layers layers;
    ObjectVsBroad objectVsBroad;
    ObjectPairs objectPairs;
    JPH::TempAllocatorImpl tempAllocator{16 * 1024 * 1024};
    JPH::JobSystemThreadPool jobs{JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers,
        static_cast<int>(std::max(1u, std::thread::hardware_concurrency() > 1 ? std::thread::hardware_concurrency() - 1 : 1u))};
    JPH::PhysicsSystem system;
    JPH::BodyID terrainID;
    const Terrain* terrainSource = nullptr;
    uint64_t terrainRevision = 0; // Terrain::GetMeshRevision() at the time the heightfield was built
    std::unordered_map<uint32_t, JPH::BodyID> bodyIDs;
    std::unordered_map<uint32_t, size_t> shapeKeys;
    JPH::Ref<JPH::CharacterVirtual> characterVirtual;
    Vec3 characterImpulseVelocity{0.0f, 0.0f, 0.0f};
    std::vector<JPH::BodyID> sceneStaticColliderBodyIDs;

    Impl() { system.Init(65536, 0, 65536, 10240, layers, objectVsBroad, objectPairs); }

    size_t ShapeKey(const RigidBody& b) const {
        // Shape properties are refreshed during editor synchronization; rebuild when collider dimensions change.
        size_t h = static_cast<size_t>(b.Shape) | (static_cast<size_t>(b.Type) << 8u);
        auto mix = [&h](float x) { h ^= std::hash<float>{}(x) + 0x9e3779b9u + (h << 6u) + (h >> 2u); };
        mix(b.BoxHalfExtents.x); mix(b.BoxHalfExtents.y); mix(b.BoxHalfExtents.z);
        mix(b.SphereRadius); mix(b.CapsuleRadius); mix(b.CapsuleHeight); mix(b.PlaneDistance);
        return h;
    }

    void DestroyBody(uint32_t id) {
        auto it = bodyIDs.find(id);
        if (it == bodyIDs.end()) return;
        auto& bi = system.GetBodyInterface();
        bi.RemoveBody(it->second);
        bi.DestroyBody(it->second);
        bodyIDs.erase(it);
        shapeKeys.erase(id);
    }

    void Sync(RigidBody& b, bool authoredState) {
        auto& bi = system.GetBodyInterface();
        const size_t key = ShapeKey(b);
        auto found = bodyIDs.find(b.EntityID);
        if (found != bodyIDs.end() && shapeKeys[b.EntityID] != key) {
            DestroyBody(b.EntityID);
            found = bodyIDs.end();
        }
        if (found == bodyIDs.end()) {
            auto shape = MakeShape(b);
            if (!shape) return;
            const auto motion = b.Type == BodyType::Static ? JPH::EMotionType::Static :
                b.Type == BodyType::Kinematic ? JPH::EMotionType::Kinematic : JPH::EMotionType::Dynamic;
            JPH::BodyCreationSettings settings(shape, JPH::RVec3(b.Position.x, b.Position.y, b.Position.z),
                ToJolt(b.Rotation), motion, b.Type == BodyType::Static ? NonMoving : Moving);
            settings.mUserData = b.EntityID;
            settings.mFriction = std::max(b.Friction, 0.0f);
            settings.mRestitution = std::clamp(b.Restitution, 0.0f, 1.0f);
            settings.mLinearDamping = std::max(b.LinearDamping, 0.0f);
            settings.mAngularDamping = std::max(b.AngularDamping, 0.0f);
            if (b.Type == BodyType::Dynamic) {
                settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
                settings.mMassPropertiesOverride.mMass = std::max(b.Mass, 0.001f);
            }
            JPH::Body* created = bi.CreateBody(settings);
            if (!created) return;
            const JPH::BodyID bodyID = created->GetID();
            bi.AddBody(bodyID, b.IsAwake ? JPH::EActivation::Activate : JPH::EActivation::DontActivate);
            bodyIDs[b.EntityID] = bodyID;
            shapeKeys[b.EntityID] = key;
            found = bodyIDs.find(b.EntityID);
        }
        const auto bodyID = found->second;
        bi.SetFriction(bodyID, std::max(b.Friction, 0.0f));
        bi.SetRestitution(bodyID, std::clamp(b.Restitution, 0.0f, 1.0f));
        if (authoredState) {
            bi.SetPositionAndRotation(bodyID, JPH::RVec3(b.Position.x, b.Position.y, b.Position.z),
                                      ToJolt(b.Rotation), JPH::EActivation::Activate);
            if (b.Type == BodyType::Dynamic) {
                bi.SetLinearVelocity(bodyID, ToJolt(b.LinearVelocity));
                bi.SetAngularVelocity(bodyID, ToJolt(b.AngularVelocity));
            }
        }
        if (b.Type == BodyType::Dynamic) {
            if (b.ForceAccum.LengthSquared() > 0.0f) bi.AddForce(bodyID, ToJolt(b.ForceAccum));
            if (b.TorqueAccum.LengthSquared() > 0.0f) bi.AddTorque(bodyID, ToJolt(b.TorqueAccum));
        }
    }

    void ReadBack(RigidBody& b) {
        auto it = bodyIDs.find(b.EntityID);
        if (it == bodyIDs.end()) return;
        auto& bi = system.GetBodyInterface();
        JPH::RVec3 position;
        JPH::Quat rotation;
        bi.GetPositionAndRotation(it->second, position, rotation);
        b.Position = {static_cast<float>(position.GetX()), static_cast<float>(position.GetY()), static_cast<float>(position.GetZ())};
        b.Rotation = FromJolt(rotation);
        b.LinearVelocity = FromJolt(bi.GetLinearVelocity(it->second));
        b.AngularVelocity = FromJolt(bi.GetAngularVelocity(it->second));
    }

    void SetTerrain(const Terrain* terrain) {
        // Same pointer is not enough: the terrain object is regenerated/edited in place,
        // so rebuild the heightfield whenever its revision counter changes.
        if (terrainSource == terrain && (!terrain || terrainRevision == terrain->GetMeshRevision())) return;
        auto& bi = system.GetBodyInterface();
        if (!terrainID.IsInvalid()) {
            bi.RemoveBody(terrainID);
            bi.DestroyBody(terrainID);
            terrainID = JPH::BodyID();
        }
        terrainSource = terrain;
        terrainRevision = terrain ? terrain->GetMeshRevision() : 0;
        if (!terrain || !terrain->IsInitialized() || terrain->GetResolution() < 2) return;
        const auto& heights = terrain->GetHeightSamples();
        const auto count = static_cast<uint32_t>(terrain->GetResolution());
        if (heights.size() != static_cast<size_t>(count) * count) return;
        const Vec3 terrainOrigin = terrain->GetWorldPosition();
        const JPH::Vec3 offset(-terrain->GetWorldWidth() * 0.5f + terrainOrigin.x, terrainOrigin.y,
                               -terrain->GetWorldDepth() * 0.5f + terrainOrigin.z);
        const JPH::Vec3 scale(terrain->GetWorldWidth() / static_cast<float>(count - 1), 1.0f,
                              terrain->GetWorldDepth() / static_cast<float>(count - 1));
        JPH::HeightFieldShapeSettings settings(heights.data(), offset, scale, count);
        auto shapeResult = settings.Create();
        if (!shapeResult.IsValid()) return;
        JPH::BodyCreationSettings bodySettings(shapeResult.Get(), JPH::RVec3(0, 0, 0), JPH::Quat::sIdentity(),
                                               JPH::EMotionType::Static, NonMoving);
        bodySettings.mFriction = 0.9f;
        if (auto* body = bi.CreateBody(bodySettings)) {
            terrainID = body->GetID();
            bi.AddBody(terrainID, JPH::EActivation::DontActivate);
        }
    }
};

PhysicsEngine::PhysicsEngine() = default;
PhysicsEngine::~PhysicsEngine() = default;

void PhysicsEngine::Initialize() {
    InitJolt();
    Reset();
    if (!m_Impl) m_Impl = std::make_unique<Impl>();
    m_Impl->system.SetGravity(ToJolt(m_Gravity));
    std::cout << "[HELA PHYSICS] Jolt Physics initialized" << std::endl;
}

void PhysicsEngine::Reset() {
    if (m_Impl) {
        m_Impl->characterVirtual = nullptr;
        auto& bi = m_Impl->system.GetBodyInterface();
        for (auto bodyID : m_Impl->sceneStaticColliderBodyIDs) {
            if (!bodyID.IsInvalid()) {
                bi.RemoveBody(bodyID);
                bi.DestroyBody(bodyID);
            }
        }
        m_Impl->sceneStaticColliderBodyIDs.clear();

        for (auto& [id, body] : m_Impl->bodyIDs) {
            bi.RemoveBody(body);
            bi.DestroyBody(body);
        }
        m_Impl->bodyIDs.clear();
        m_Impl->shapeKeys.clear();
    }
    m_Bodies.clear();
    m_Accumulator = 0.0f;
}

RigidBody* PhysicsEngine::CreateBody(uint32_t entityID, BodyType type, ColliderShape shape, float mass) {
    for (auto& body : m_Bodies) if (body->EntityID == entityID) {
        body->Type = type; body->Shape = shape; body->SetMass(mass); return body.get();
    }
    auto body = std::make_unique<RigidBody>(entityID, type, shape, mass);
    RigidBody* result = body.get();
    m_Bodies.push_back(std::move(body));
    return result;
}

void PhysicsEngine::RemoveBody(uint32_t entityID) {
    if (m_Impl) m_Impl->DestroyBody(entityID);
    std::erase_if(m_Bodies, [entityID](const auto& b) { return b->EntityID == entityID; });
}
RigidBody* PhysicsEngine::GetBodyByEntityID(uint32_t entityID) {
    for (auto& body : m_Bodies) if (body->EntityID == entityID) return body.get();
    return nullptr;
}
void PhysicsEngine::SetActiveTerrain(Terrain* terrain) noexcept {
    m_ActiveTerrain = terrain;
    if (!m_Impl && terrain) {
        InitJolt();
        m_Impl = std::make_unique<Impl>();
        m_Impl->system.SetGravity(ToJolt(m_Gravity));
    }
    if (m_Impl) m_Impl->SetTerrain(terrain);
}

void PhysicsEngine::StepSimulation(float deltaTime) {
    if (!m_Impl) Initialize();
    m_Impl->system.SetGravity(ToJolt(m_Gravity));
    if (m_ActiveTerrain) m_Impl->SetTerrain(m_ActiveTerrain); // no-op unless the terrain revision changed
    const bool authoredState = !std::isfinite(deltaTime) || deltaTime <= 0.0f;
    for (auto& body : m_Bodies) m_Impl->Sync(*body, authoredState);
    if (!authoredState) {
        m_Accumulator += std::min(deltaTime, m_MaxFrameTime);
        int steps = 0;
        while (m_Accumulator >= m_FixedTimeStep && steps < m_MaxSubSteps) {
            const JPH::EPhysicsUpdateError updateErr = m_Impl->system.Update(m_FixedTimeStep, 1, &m_Impl->tempAllocator, &m_Impl->jobs);
            if (updateErr != JPH::EPhysicsUpdateError::None)
                std::cerr << "[HELA PHYSICS] Jolt update reported error flags: " << static_cast<uint32_t>(updateErr) << std::endl;
            m_Accumulator -= m_FixedTimeStep;
            ++steps;
        }
        if (steps == m_MaxSubSteps && m_Accumulator >= m_FixedTimeStep)
            m_Accumulator = std::fmod(m_Accumulator, m_FixedTimeStep);
    }
    for (auto& body : m_Bodies) {
        m_Impl->ReadBack(*body);
        body->ForceAccum = {}; body->TorqueAccum = {};
    }
}

void PhysicsEngine::ApplyExplosionImpulse(const Vec3& center, float radius, float peakImpulse) {
    if (!m_Impl || !std::isfinite(radius) || radius <= 0.0f || !std::isfinite(peakImpulse)) return;
    auto& bi = m_Impl->system.GetBodyInterface();
    for (auto& body : m_Bodies) {
        if (body->Type != BodyType::Dynamic) continue;
        const Vec3 delta = body->Position - center;
        const float distance = delta.Length();
        if (distance < 1e-4f || distance >= radius) continue;
        const Vec3 direction = (delta / distance + Vec3(0.0f, 0.45f, 0.0f)).Normalized();
        const auto found = m_Impl->bodyIDs.find(body->EntityID);
        if (found != m_Impl->bodyIDs.end())
            bi.AddImpulse(found->second, ToJolt(direction * (peakImpulse * (1.0f - distance / radius))));
        else body->ApplyImpulse(direction * (peakImpulse * (1.0f - distance / radius)));
    }
}

bool PhysicsEngine::Raycast(const Ray& ray, float maxDistance, PhysicsRaycastHit& outHit) {
    outHit = {};
    outHit.Distance = maxDistance;
    const float length = ray.Direction.Length();
    if (!m_Impl || !std::isfinite(length) || length < 1e-6f || maxDistance <= 0.0f) return false;
    const JPH::RRayCast cast(JPH::RVec3(ray.Origin.x, ray.Origin.y, ray.Origin.z),
                             JPH::Vec3(ray.Direction.x / length, ray.Direction.y / length, ray.Direction.z / length) * maxDistance);
    JPH::RayCastResult result;
    if (!m_Impl->system.GetNarrowPhaseQuery().CastRay(cast, result)) return false;
    JPH::BodyLockRead bodyLock(m_Impl->system.GetBodyLockInterface(), result.mBodyID);
    if (!bodyLock.Succeeded()) return false;
    const JPH::Body& joltBody = bodyLock.GetBody();
    outHit.Hit = true;
    outHit.Distance = result.mFraction * maxDistance;
    outHit.Point = ray.Origin + ray.Direction.Normalized() * outHit.Distance;
    outHit.Normal = FromJolt(joltBody.GetWorldSpaceSurfaceNormal(result.mSubShapeID2, JPH::RVec3(outHit.Point.x, outHit.Point.y, outHit.Point.z)));
    outHit.EntityID = static_cast<uint32_t>(joltBody.GetUserData());
    outHit.Body = GetBodyByEntityID(outHit.EntityID);
    return true;
}

void PhysicsEngine::ResolveCharacterKinematics(const Vec3& charPos, float charRadius, const Vec3& charVelocity, float dt) {
    (void)dt;
    if (!m_Impl) return;
    charRadius = std::max(std::abs(charRadius), 0.0f);
    auto& bi = m_Impl->system.GetBodyInterface();
    for (auto& body : m_Bodies) {
        if (body->Type != BodyType::Dynamic) continue;
        Vec3 away = body->Position - charPos;
        away.y = 0.0f;
        const float distance = away.Length();
        const Vec3 normal = distance > 1e-5f ? away / distance : Vec3(1.0f, 0.0f, 0.0f);
        const float bodyRadius = body->Shape == ColliderShape::Sphere
            ? body->SphereRadius : std::max({body->BoxHalfExtents.x, body->BoxHalfExtents.z, 0.0f});
        const float overlap = charRadius + bodyRadius - distance;
        if (overlap <= 0.0f) continue;
        body->Position = body->Position + normal * overlap;
        const auto id = m_Impl->bodyIDs.find(body->EntityID);
        if (id == m_Impl->bodyIDs.end()) continue;
        bi.SetPosition(id->second, JPH::RVec3(body->Position.x, body->Position.y, body->Position.z), JPH::EActivation::Activate);
        const float closingSpeed = Vec3::Dot(body->LinearVelocity - charVelocity, normal);
        if (closingSpeed < 0.0f) bi.AddImpulse(id->second, ToJolt(normal * (-closingSpeed * std::max(body->Mass, 0.001f))));
    }
}

void PhysicsEngine::InitCharacterVirtual(const Vec3& startFeetPos) {
    if (!m_Impl) Initialize();

    const float radius = 0.35f;
    const float halfHeight = 0.50f;
    JPH::RefConst<JPH::Shape> innerCapsule = new JPH::CapsuleShape(halfHeight, radius);
    JPH::RefConst<JPH::Shape> standingShape = new JPH::RotatedTranslatedShape(
        JPH::Vec3(0.0f, halfHeight + radius, 0.0f),
        JPH::Quat::sIdentity(),
        innerCapsule
    );

    JPH::CharacterVirtualSettings settings;
    settings.mShape = standingShape;
    settings.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -radius);
    settings.mMaxSlopeAngle = JPH::DegreesToRadians(45.0f);
    settings.mMaxStrength = 160.0f;
    settings.mMass = 75.0f;
    settings.mPredictiveContactDistance = 0.04f;
    settings.mCharacterPadding = 0.015f;
    settings.mPenetrationRecoverySpeed = 1.0f;

    m_Impl->characterVirtual = new JPH::CharacterVirtual(
        &settings,
        JPH::RVec3(startFeetPos.x, startFeetPos.y, startFeetPos.z),
        JPH::Quat::sIdentity(),
        0,
        &m_Impl->system
    );
}

void PhysicsEngine::StopCharacterVirtualHorizontalVelocity() {
    if (!m_Impl || !m_Impl->characterVirtual) return;
    JPH::Vec3 velocity = m_Impl->characterVirtual->GetLinearVelocity();
    velocity.SetX(0.0f);
    velocity.SetZ(0.0f);
    m_Impl->characterVirtual->SetLinearVelocity(velocity);
    m_Impl->characterImpulseVelocity.x = 0.0f;
    m_Impl->characterImpulseVelocity.z = 0.0f;
}

void PhysicsEngine::UpdateCharacterVirtual(const Vec3& horizontalVelocity, bool jump, float dt) {
    if (!m_Impl || !m_Impl->characterVirtual || !std::isfinite(dt) || dt <= 0.0f) return;

    JPH::DefaultBroadPhaseLayerFilter bpFilter(m_Impl->objectVsBroad, Moving);
    JPH::DefaultObjectLayerFilter objFilter(m_Impl->objectPairs, Moving);

    m_Impl->characterVirtual->UpdateGroundVelocity();
    const auto groundState = m_Impl->characterVirtual->GetGroundState();
    const bool onGround = (groundState == JPH::CharacterVirtual::EGroundState::OnGround);
    const JPH::Vec3 groundVel = m_Impl->characterVirtual->IsSupported()
        ? m_Impl->characterVirtual->GetGroundVelocity()
        : JPH::Vec3::sZero();

    JPH::Vec3 currentVel = m_Impl->characterVirtual->GetLinearVelocity();

    // Vertical Gravity + Moving Platform Vertical Carry
    if (onGround) {
        currentVel.SetY(groundVel.GetY());
    } else {
        float gravY = m_Impl->system.GetGravity().GetY();
        if (currentVel.GetY() < 0.0f) {
            gravY *= 1.25f; // Extra downward pull when falling for snappy, grounded game feel
        }
        currentVel.SetY(currentVel.GetY() + gravY * dt);
    }

    // Vertical Jump Impulse
    if (jump && onGround) {
        currentVel.SetY(groundVel.GetY() + 8.4f);
    }

    // Decay external impulse (dodge-roll, knockback, Lua push)
    Vec3& imp = m_Impl->characterImpulseVelocity;
    currentVel.SetY(currentVel.GetY() + imp.y);
    imp.y = 0.0f;
    const float damp = std::exp(-8.0f * dt);
    imp.x *= damp;
    imp.z *= damp;
    if (imp.x * imp.x + imp.z * imp.z < 1e-4f) { imp.x = 0.0f; imp.z = 0.0f; }

    // Horizontal Input Velocity + Ground Velocity + External Impulse
    currentVel.SetX(horizontalVelocity.x + groundVel.GetX() + imp.x);
    currentVel.SetZ(horizontalVelocity.z + groundVel.GetZ() + imp.z);

    m_Impl->characterVirtual->SetLinearVelocity(currentVel);

    // Extended update with stair-walking (0.40m covers 0.32m grand stairs) and slope-sticking
    JPH::CharacterVirtual::ExtendedUpdateSettings extSettings;
    extSettings.mWalkStairsStepUp = JPH::Vec3(0.0f, 0.40f, 0.0f);
    extSettings.mWalkStairsMinStepForward = 0.02f;
    extSettings.mWalkStairsStepForwardTest = 0.14f;
    extSettings.mWalkStairsStepDownExtra = JPH::Vec3(0.0f, -0.05f, 0.0f);
    extSettings.mStickToFloorStepDown = JPH::Vec3(0.0f, -0.25f, 0.0f);

    m_Impl->characterVirtual->ExtendedUpdate(
        dt,
        m_Impl->system.GetGravity(),
        extSettings,
        bpFilter,
        objFilter,
        {},
        {},
        m_Impl->tempAllocator
    );

    // Void-fall safety respawn
    if (m_Impl->characterVirtual->GetPosition().GetY() < -18.0f) {
        m_Impl->characterVirtual->SetPosition(JPH::RVec3(0.0f, 2.0f, 5.5f));
        m_Impl->characterVirtual->SetLinearVelocity(JPH::Vec3::sZero());
        m_Impl->characterImpulseVelocity = {0.0f, 0.0f, 0.0f};
    }
}

Vec3 PhysicsEngine::GetCharacterVirtualFeetPosition() const {
    if (!m_Impl || !m_Impl->characterVirtual) return {0.0f, 0.0f, 0.0f};
    return FromJolt(m_Impl->characterVirtual->GetPosition());
}

Vec3 PhysicsEngine::GetCharacterVirtualLinearVelocity() const {
    if (!m_Impl || !m_Impl->characterVirtual) return {0.0f, 0.0f, 0.0f};
    return FromJolt(m_Impl->characterVirtual->GetLinearVelocity());
}

bool PhysicsEngine::IsCharacterVirtualOnGround() const {
    if (!m_Impl || !m_Impl->characterVirtual) return false;
    return m_Impl->characterVirtual->GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround;
}

void PhysicsEngine::SetCharacterVirtualFeetPosition(const Vec3& feetPos) {
    if (!m_Impl || !m_Impl->characterVirtual) return;
    m_Impl->characterVirtual->SetPosition(JPH::RVec3(feetPos.x, feetPos.y, feetPos.z));
    m_Impl->characterVirtual->SetLinearVelocity(JPH::Vec3::sZero());
    m_Impl->characterImpulseVelocity = {0.0f, 0.0f, 0.0f};
}

void PhysicsEngine::ApplyCharacterVirtualImpulse(const Vec3& velocityImpulse) {
    if (!m_Impl) return;
    m_Impl->characterImpulseVelocity = m_Impl->characterImpulseVelocity + velocityImpulse;
}

bool PhysicsEngine::HasCharacterVirtual() const {
    return (m_Impl && m_Impl->characterVirtual != nullptr);
}

void PhysicsEngine::SyncSceneColliders(const std::vector<AABB>& colliders) {
    if (!m_Impl) Initialize();

    // Fast change detection hash
    size_t hash = colliders.size();
    for (const auto& aabb : colliders) {
        hash ^= std::hash<float>{}(aabb.min.x) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<float>{}(aabb.max.y) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<float>{}(aabb.max.z) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
    }

    if (hash == m_LastColliderHash && !m_Impl->sceneStaticColliderBodyIDs.empty()) {
        return; // Colliders are unchanged! Preserve all Jolt contact manifolds and stability!
    }
    m_LastColliderHash = hash;

    auto& bi = m_Impl->system.GetBodyInterface();

    for (auto bodyID : m_Impl->sceneStaticColliderBodyIDs) {
        if (!bodyID.IsInvalid()) {
            bi.RemoveBody(bodyID);
            bi.DestroyBody(bodyID);
        }
    }
    m_Impl->sceneStaticColliderBodyIDs.clear();

    for (const auto& aabb : colliders) {
        Vec3 extents = (aabb.max - aabb.min) * 0.5f;
        Vec3 center = (aabb.min + aabb.max) * 0.5f;
        if (extents.x <= 0.001f || extents.y <= 0.001f || extents.z <= 0.001f) continue;

        JPH::BoxShapeSettings shapeSettings(ToJolt(extents));
        auto shapeResult = shapeSettings.Create();
        if (!shapeResult.IsValid()) continue;

        JPH::BodyCreationSettings bodySettings(
            shapeResult.Get(),
            JPH::RVec3(center.x, center.y, center.z),
            JPH::Quat::sIdentity(),
            JPH::EMotionType::Static,
            NonMoving
        );
        bodySettings.mFriction = 0.90f;
        bodySettings.mRestitution = 0.0f;

        JPH::Body* body = bi.CreateBody(bodySettings);
        if (body) {
            JPH::BodyID id = body->GetID();
            bi.AddBody(id, JPH::EActivation::DontActivate);
            m_Impl->sceneStaticColliderBodyIDs.push_back(id);
        }
    }
}
} // namespace Hela
