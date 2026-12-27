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
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayer.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/ScaledShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>
#include <Jolt/Physics/Ragdoll/Ragdoll.h>
#include <Jolt/Skeleton/Skeleton.h>
#include <Jolt/Physics/Vehicle/VehicleConstraint.h>
#include <Jolt/Physics/Vehicle/VehicleCollisionTester.h>
#include <Jolt/Physics/Vehicle/WheeledVehicleController.h>
#include <Jolt/Physics/Vehicle/MotorcycleController.h>
#include <Jolt/Physics/SoftBody/SoftBodyCreationSettings.h>
#include <Jolt/Physics/SoftBody/SoftBodySharedSettings.h>
#include <Jolt/Physics/SoftBody/SoftBodyMotionProperties.h>
#include "../Renderer/Terrain.h"
#include "../Renderer/Model.h"
#include "../Scene/Scene.h"
#include "../Core/HelaProfile.h"
#include "PhysicsEngine.h"
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <iostream>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>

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

class HelaContactListener final : public JPH::ContactListener {
public:
    std::mutex m_Mutex;
    std::vector<CollisionContactEvent> m_PendingEvents;
    std::unordered_map<uint32_t, uint32_t> m_BodyToEntity;

    void OnContactAdded(const JPH::Body& inBody1, const JPH::Body& inBody2,
                        const JPH::ContactManifold& inManifold,
                        JPH::ContactSettings& /*ioSettings*/) override {
        uint32_t id1 = static_cast<uint32_t>(inBody1.GetUserData());
        uint32_t id2 = static_cast<uint32_t>(inBody2.GetUserData());
        if (id1 == 0 && id2 == 0) return;

        CollisionContactEvent evt;
        evt.EntityA = id1;
        evt.EntityB = id2;
        evt.Normal = FromJolt(inManifold.mWorldSpaceNormal);
        if (inManifold.mRelativeContactPointsOn1.size() > 0) {
            evt.Point = FromJolt(inManifold.GetWorldSpaceContactPointOn1(0));
        }
        evt.RelativeVelocity = (FromJolt(inBody1.GetLinearVelocity()) - FromJolt(inBody2.GetLinearVelocity())).Length();
        evt.IsAdded = true;

        std::lock_guard<std::mutex> lock(m_Mutex);
        m_BodyToEntity[inBody1.GetID().GetIndexAndSequenceNumber()] = id1;
        m_BodyToEntity[inBody2.GetID().GetIndexAndSequenceNumber()] = id2;
        m_PendingEvents.push_back(evt);
    }

    void OnContactRemoved(const JPH::SubShapeIDPair& inSubShapePair) override {
        std::lock_guard<std::mutex> lock(m_Mutex);
        auto it1 = m_BodyToEntity.find(inSubShapePair.GetBody1ID().GetIndexAndSequenceNumber());
        auto it2 = m_BodyToEntity.find(inSubShapePair.GetBody2ID().GetIndexAndSequenceNumber());
        uint32_t id1 = (it1 != m_BodyToEntity.end()) ? it1->second : 0;
        uint32_t id2 = (it2 != m_BodyToEntity.end()) ? it2->second : 0;
        if (id1 == 0 && id2 == 0) return;

        CollisionContactEvent evt;
        evt.EntityA = id1;
        evt.EntityB = id2;
        evt.IsAdded = false;
        m_PendingEvents.push_back(evt);
    }
};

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
    case ColliderShape::ConvexHull: {
        if (!body.MeshVertices.empty()) {
            JPH::Array<JPH::Vec3> pts;
            pts.reserve(body.MeshVertices.size());
            for (const auto& v : body.MeshVertices) pts.push_back(ToJolt(v));
            JPH::ConvexHullShapeSettings settings(pts, JPH::cDefaultConvexRadius);
            auto result = settings.Create();
            if (result.IsValid()) return result.Get();
        }
        return new JPH::BoxShape(ToJolt({std::max(body.BoxHalfExtents.x, 0.001f),
                                         std::max(body.BoxHalfExtents.y, 0.001f),
                                         std::max(body.BoxHalfExtents.z, 0.001f)}));
    }
    case ColliderShape::Mesh: {
        if (body.Type == BodyType::Static && body.MeshVertices.size() >= 3 && body.MeshIndices.size() >= 3) {
            JPH::VertexList verts;
            verts.reserve(body.MeshVertices.size());
            for (const auto& v : body.MeshVertices) verts.push_back(JPH::Float3(v.x, v.y, v.z));
            JPH::IndexedTriangleList tris;
            tris.reserve(body.MeshIndices.size() / 3);
            for (size_t i = 0; i + 2 < body.MeshIndices.size(); i += 3) {
                tris.push_back(JPH::IndexedTriangle(body.MeshIndices[i], body.MeshIndices[i + 1], body.MeshIndices[i + 2]));
            }
            JPH::MeshShapeSettings settings(verts, tris);
            auto result = settings.Create();
            if (result.IsValid()) return result.Get();
        } else if (!body.MeshVertices.empty()) {
            JPH::Array<JPH::Vec3> pts;
            pts.reserve(body.MeshVertices.size());
            for (const auto& v : body.MeshVertices) pts.push_back(ToJolt(v));
            JPH::ConvexHullShapeSettings settings(pts, JPH::cDefaultConvexRadius);
            auto result = settings.Create();
            if (result.IsValid()) return result.Get();
        }
        return new JPH::BoxShape(ToJolt({std::max(body.BoxHalfExtents.x, 0.001f),
                                         std::max(body.BoxHalfExtents.y, 0.001f),
                                         std::max(body.BoxHalfExtents.z, 0.001f)}));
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
    bool characterInTraversal = false;
    Vec3 characterImpulseVelocity{0.0f, 0.0f, 0.0f};
    CharacterJumpSettings characterJumpSettings{};
    float characterCoyoteTimer = 0.0f;
    bool characterJumpedSinceGrounded = false;
    bool characterJustJumped = false;
    float lastLandingImpactSpeed = 0.0f;
    std::vector<JPH::BodyID> sceneStaticColliderBodyIDs;
    std::vector<JPH::BodyID> orientedColliderBodyIDs;
    struct StaticMeshBodyEntry {
        JPH::BodyID bodyID;
        std::string modelPath;
        Vec3 pos = {0.0f, 0.0f, 0.0f};
        Quat rot = Quat::Identity();
        Vec3 scale = {1.0f, 1.0f, 1.0f};
        bool isTrigger = false;
    };
    std::unordered_map<std::string, JPH::RefConst<JPH::Shape>> meshShapeCache;
    std::unordered_map<uint32_t, StaticMeshBodyEntry> staticMeshBodies;
    std::unordered_map<uint32_t, JPH::Ref<JPH::Ragdoll>> ragdolls;
    std::unordered_map<uint32_t, std::vector<std::string>> ragdollLimbNames;
    struct VehicleEntry {
        JPH::BodyID bodyID;
        JPH::Ref<JPH::VehicleConstraint> constraint;
        bool isMotorcycle = false;
        uint8_t wheelCount = 0;
    };
    std::unordered_map<uint32_t, VehicleEntry> vehicles;
    struct SoftBodyEntry {
        JPH::BodyID bodyID;
        Vec3 windVelocity = {0.0f, 0.0f, 0.0f};
    };
    std::unordered_map<uint32_t, SoftBodyEntry> softBodies;
    HelaContactListener contactListener;

    Impl() {
        system.Init(65536, 0, 65536, 10240, layers, objectVsBroad, objectPairs);
        system.SetContactListener(&contactListener);
    }

    size_t ShapeKey(const RigidBody& b) const {
        // Shape properties are refreshed during editor synchronization; rebuild when collider dimensions change.
        size_t h = static_cast<size_t>(b.Shape) | (static_cast<size_t>(b.Type) << 8u) | (static_cast<size_t>(b.IsTrigger) << 16u);
        auto mix = [&h](float x) { h ^= std::hash<float>{}(x) + 0x9e3779b9u + (h << 6u) + (h >> 2u); };
        mix(b.BoxHalfExtents.x); mix(b.BoxHalfExtents.y); mix(b.BoxHalfExtents.z);
        mix(b.SphereRadius); mix(b.CapsuleRadius); mix(b.CapsuleHeight); mix(b.PlaneDistance);
        h ^= b.MeshVertices.size() * 0x9e3779b97f4a7c15ull;
        h ^= b.MeshIndices.size() * 0xbf58476d1ce4e5b9ull;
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
            settings.mIsSensor = b.IsTrigger;
            settings.mFriction = std::max(b.Friction, 0.0f);
            settings.mRestitution = std::clamp(b.Restitution, 0.0f, 1.0f);
            settings.mLinearDamping = std::max(b.LinearDamping, 0.0f);
            settings.mAngularDamping = std::max(b.AngularDamping, 0.0f);
            if (b.Type == BodyType::Dynamic) {
                settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
                settings.mMassPropertiesOverride.mMass = std::max(b.Mass, 0.001f);
                settings.mGravityFactor = b.GravityScale;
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
            bi.SetGravityFactor(bodyID, b.GravityScale);
            if (b.ImpulseAccum.LengthSquared() > 0.0f) bi.AddImpulse(bodyID, ToJolt(b.ImpulseAccum));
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
            system.OptimizeBroadPhase();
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

        for (auto bodyID : m_Impl->orientedColliderBodyIDs) {
            if (!bodyID.IsInvalid()) {
                bi.RemoveBody(bodyID);
                bi.DestroyBody(bodyID);
            }
        }
        m_Impl->orientedColliderBodyIDs.clear();

        for (auto& [eid, entry] : m_Impl->staticMeshBodies) {
            if (!entry.bodyID.IsInvalid()) {
                bi.RemoveBody(entry.bodyID);
                bi.DestroyBody(entry.bodyID);
            }
        }
        m_Impl->staticMeshBodies.clear();
        m_Impl->meshShapeCache.clear();

        for (auto& [eid, ragdoll] : m_Impl->ragdolls) {
            if (ragdoll) ragdoll->RemoveFromPhysicsSystem();
        }
        m_Impl->ragdolls.clear();

        for (auto& [eid, veh] : m_Impl->vehicles) {
            if (veh.constraint) {
                m_Impl->system.RemoveStepListener(veh.constraint);
                m_Impl->system.RemoveConstraint(veh.constraint);
            }
            if (!veh.bodyID.IsInvalid()) {
                bi.RemoveBody(veh.bodyID);
                bi.DestroyBody(veh.bodyID);
            }
        }
        m_Impl->vehicles.clear();

        for (auto& [eid, sb] : m_Impl->softBodies) {
            if (!sb.bodyID.IsInvalid()) {
                bi.RemoveBody(sb.bodyID);
                bi.DestroyBody(sb.bodyID);
            }
        }
        m_Impl->softBodies.clear();

        for (auto& [id, body] : m_Impl->bodyIDs) {
            bi.RemoveBody(body);
            bi.DestroyBody(body);
        }
        m_Impl->bodyIDs.clear();
        m_Impl->shapeKeys.clear();
    }
    m_LastColliderHash = 0;
    m_LastOrientedColliderHash = 0;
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
    HELA_PROFILE_ZONE("Physics::StepSimulation");
    if (!m_Impl) Initialize();
    m_Impl->system.SetGravity(ToJolt(m_Gravity));
    if (m_ActiveTerrain) m_Impl->SetTerrain(m_ActiveTerrain); // no-op unless the terrain revision changed
    const bool authoredState = !std::isfinite(deltaTime) || deltaTime <= 0.0f;
    for (auto& body : m_Bodies) m_Impl->Sync(*body, authoredState);
    if (!authoredState) {
        m_Accumulator += std::min(deltaTime, m_MaxFrameTime);
        int steps = 0;
        auto& bi = m_Impl->system.GetBodyInterface();
        while (m_Accumulator >= m_FixedTimeStep && steps < m_MaxSubSteps) {
            // Apply Jolt Buoyancy impulses for submerged dynamic rigid bodies
            if (m_WaterEnabled) {
                const float halfW = m_WaterSize.x * 0.5f;
                const float halfL = m_WaterSize.y * 0.5f;
                const JPH::Vec3 joltGrav = ToJolt(m_Gravity);
                for (auto& body : m_Bodies) {
                    if (!body->BuoyancyEnabled || body->Type != BodyType::Dynamic) continue;
                    auto itB = m_Impl->bodyIDs.find(body->EntityID);
                    if (itB == m_Impl->bodyIDs.end()) continue;
                    const JPH::RVec3 pos = bi.GetCenterOfMassPosition(itB->second);
                    const float px = static_cast<float>(pos.GetX());
                    const float py = static_cast<float>(pos.GetY());
                    const float pz = static_cast<float>(pos.GetZ());
                    const float radiusMargin = (body->Shape == ColliderShape::Sphere)
                        ? body->SphereRadius
                        : std::max({body->BoxHalfExtents.x, body->BoxHalfExtents.y, body->BoxHalfExtents.z});
                    if (std::abs(px - m_WaterCenter.x) <= halfW + radiusMargin &&
                        std::abs(pz - m_WaterCenter.z) <= halfL + radiusMargin &&
                        py - radiusMargin <= m_WaterCenter.y + 0.15f) {
                        bi.ApplyBuoyancyImpulse(
                            itB->second,
                            JPH::RVec3(px, m_WaterCenter.y, pz),
                            JPH::Vec3(0.0f, 1.0f, 0.0f),
                            std::max(body->Buoyancy, 0.01f),
                            std::max(body->LinearDragInWater, 0.0f),
                            std::max(body->AngularDragInWater, 0.0f),
                            JPH::Vec3::sZero(),
                            joltGrav,
                            m_FixedTimeStep
                        );
                    }
                }
            }

            // Apply aerodynamic wind velocity nudges to SoftBody dynamic vertices
            for (auto& [eid, sb] : m_Impl->softBodies) {
                if (sb.windVelocity.LengthSquared() <= 1e-6f || sb.bodyID.IsInvalid()) continue;
                JPH::BodyLockWrite lock(m_Impl->system.GetBodyLockInterface(), sb.bodyID);
                if (lock.Succeeded() && lock.GetBody().IsSoftBody()) {
                    auto* mp = static_cast<JPH::SoftBodyMotionProperties*>(lock.GetBody().GetMotionPropertiesUnchecked());
                    if (mp) {
                        const JPH::Vec3 windStep = ToJolt(sb.windVelocity) * (m_FixedTimeStep * 0.65f);
                        for (auto& v : mp->GetVertices()) {
                            if (v.mInvMass > 0.0f) {
                                v.mVelocity += (windStep - v.mVelocity * (0.25f * m_FixedTimeStep));
                            }
                        }
                    }
                }
            }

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
        body->ForceAccum = {}; body->ImpulseAccum = {}; body->TorqueAccum = {};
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

bool PhysicsEngine::ApplyBodyImpulse(uint32_t entityID, const Vec3& impulse) {
    RigidBody* b = GetBodyByEntityID(entityID);
    if (!b || b->Type != BodyType::Dynamic) return false;
    b->LinearVelocity = b->LinearVelocity + impulse * b->InvMass;
    b->IsAwake = true;
    if (m_Impl) {
        const auto found = m_Impl->bodyIDs.find(entityID);
        if (found != m_Impl->bodyIDs.end()) {
            m_Impl->system.GetBodyInterface().AddImpulse(found->second, ToJolt(impulse));
            return true;
        }
    }
    b->ImpulseAccum = b->ImpulseAccum + impulse;
    return true;
}

bool PhysicsEngine::ApplyBodyForce(uint32_t entityID, const Vec3& force) {
    RigidBody* b = GetBodyByEntityID(entityID);
    if (!b || b->Type != BodyType::Dynamic) return false;
    b->ApplyForce(force);
    return true;
}

bool PhysicsEngine::SetBodyGravityScale(uint32_t entityID, float scale) {
    RigidBody* b = GetBodyByEntityID(entityID);
    if (!b) return false;
    b->GravityScale = scale;
    if (m_Impl && b->Type == BodyType::Dynamic) {
        const auto found = m_Impl->bodyIDs.find(entityID);
        if (found != m_Impl->bodyIDs.end()) {
            m_Impl->system.GetBodyInterface().SetGravityFactor(found->second, scale);
        }
    }
    return true;
}

namespace {

// Filter ignoring Jolt sensor trigger volumes and optional lightweight dynamic props during traversal/steering probes.
class SolidObstacleBodyFilter final : public JPH::BodyFilter {
public:
    explicit SolidObstacleBodyFilter(bool staticOrHeavyOnly) : m_StaticOrHeavyOnly(staticOrHeavyOnly) {}

    bool ShouldCollideLocked(const JPH::Body& inBody) const override {
        if (inBody.IsSensor()) return false;
        if (m_StaticOrHeavyOnly && inBody.GetMotionType() == JPH::EMotionType::Dynamic) {
            const auto* mp = inBody.GetMotionProperties();
            const float mass = (mp && mp->GetInverseMass() > 1e-5f) ? (1.0f / mp->GetInverseMass()) : 1000.0f;
            if (mass < 35.0f) return false;
        }
        return true;
    }

private:
    bool m_StaticOrHeavyOnly = false;
};

} // namespace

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

bool PhysicsEngine::RaycastSolid(const Ray& ray, float maxDistance, PhysicsRaycastHit& outHit, bool staticOrHeavyOnly) {
    outHit = {};
    outHit.Distance = maxDistance;
    const float length = ray.Direction.Length();
    if (!m_Impl || !std::isfinite(length) || length < 1e-6f || maxDistance <= 0.0f) return false;
    const Vec3 dirNorm = ray.Direction / length;
    const JPH::RRayCast cast(JPH::RVec3(ray.Origin.x, ray.Origin.y, ray.Origin.z), ToJolt(dirNorm) * maxDistance);
    const SolidObstacleBodyFilter filter(staticOrHeavyOnly);
    JPH::RayCastResult result;
    if (!m_Impl->system.GetNarrowPhaseQuery().CastRay(cast, result, {}, {}, filter)) return false;
    JPH::BodyLockRead bodyLock(m_Impl->system.GetBodyLockInterface(), result.mBodyID);
    if (!bodyLock.Succeeded()) return false;
    const JPH::Body& joltBody = bodyLock.GetBody();
    outHit.Hit = true;
    outHit.Distance = result.mFraction * maxDistance;
    outHit.Point = ray.Origin + dirNorm * outHit.Distance;
    outHit.Normal = FromJolt(joltBody.GetWorldSpaceSurfaceNormal(result.mSubShapeID2, JPH::RVec3(outHit.Point.x, outHit.Point.y, outHit.Point.z)));
    outHit.EntityID = static_cast<uint32_t>(joltBody.GetUserData());
    outHit.Body = GetBodyByEntityID(outHit.EntityID);
    return true;
}

bool PhysicsEngine::SphereCastSolid(const Vec3& start, const Vec3& dir, float radius, float maxDistance,
                                    PhysicsRaycastHit& outHit, bool staticOrHeavyOnly) {
    outHit = {};
    outHit.Distance = maxDistance;
    const float length = dir.Length();
    if (!m_Impl || !std::isfinite(length) || length < 1e-6f || maxDistance <= 0.0f || radius <= 0.001f) return false;
    const Vec3 dirNorm = dir / length;
    const JPH::SphereShape sphere(std::max(radius, 0.01f));
    const JPH::RVec3 baseOffset(start.x, start.y, start.z);
    const JPH::RShapeCast shapeCast = JPH::RShapeCast::sFromWorldTransform(
        &sphere, JPH::Vec3::sReplicate(1.0f), JPH::RMat44::sTranslation(baseOffset), ToJolt(dirNorm) * maxDistance);
    JPH::ShapeCastSettings settings;
    settings.SetBackFaceMode(JPH::EBackFaceMode::IgnoreBackFaces);
    JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> collector;
    const SolidObstacleBodyFilter filter(staticOrHeavyOnly);
    m_Impl->system.GetNarrowPhaseQuery().CastShape(shapeCast, settings, baseOffset, collector, {}, {}, filter);
    if (!collector.HadHit()) return false;

    JPH::BodyLockRead bodyLock(m_Impl->system.GetBodyLockInterface(), collector.mHit.mBodyID2);
    if (!bodyLock.Succeeded()) return false;
    const JPH::Body& joltBody = bodyLock.GetBody();
    const Vec3 relPt = FromJolt(collector.mHit.mContactPointOn2);
    outHit.Hit = true;
    outHit.Distance = std::max(0.0f, collector.mHit.mFraction * maxDistance);
    outHit.Point = start + relPt;
    Vec3 geomNorm = FromJolt(joltBody.GetWorldSpaceSurfaceNormal(
        collector.mHit.mSubShapeID2, JPH::RVec3(outHit.Point.x, outHit.Point.y, outHit.Point.z)));
    if (geomNorm.LengthSquared() < 1e-5f) {
        geomNorm = -FromJolt(collector.mHit.mPenetrationAxis);
    }
    outHit.Normal = (geomNorm.LengthSquared() > 1e-6f) ? geomNorm.Normalized() : Vec3{0.0f, 1.0f, 0.0f};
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

void PhysicsEngine::SetCharacterJumpSettings(const CharacterJumpSettings& settings) noexcept {
    if (!m_Impl) return;
    m_Impl->characterJumpSettings = settings;
}

bool PhysicsEngine::DidCharacterJustJump() const noexcept {
    return m_Impl ? m_Impl->characterJustJumped : false;
}

float PhysicsEngine::GetLastLandingImpactSpeed() const noexcept {
    return m_Impl ? m_Impl->lastLandingImpactSpeed : 0.0f;
}

void PhysicsEngine::UpdateCharacterVirtual(const Vec3& horizontalVelocity, bool jump, float dt) {
    if (!m_Impl || !m_Impl->characterVirtual || m_Impl->characterInTraversal || !std::isfinite(dt) || dt <= 0.0f) return;

    m_Impl->characterJustJumped = false;

    JPH::DefaultBroadPhaseLayerFilter bpFilter(m_Impl->objectVsBroad, Moving);
    JPH::DefaultObjectLayerFilter objFilter(m_Impl->objectPairs, Moving);

    m_Impl->characterVirtual->UpdateGroundVelocity();
    const auto groundState = m_Impl->characterVirtual->GetGroundState();
    const bool onGround = (groundState == JPH::CharacterVirtual::EGroundState::OnGround);
    const JPH::Vec3 groundVel = m_Impl->characterVirtual->IsSupported()
        ? m_Impl->characterVirtual->GetGroundVelocity()
        : JPH::Vec3::sZero();

    JPH::Vec3 currentVel = m_Impl->characterVirtual->GetLinearVelocity();
    const auto& js = m_Impl->characterJumpSettings;

    // Coyote-time ledge grace window (prevents eaten jumps right after stepping off stairs/edges)
    if (onGround) {
        m_Impl->characterCoyoteTimer = std::max(0.0f, js.CoyoteTime);
        m_Impl->characterJumpedSinceGrounded = false;
    } else if (!m_Impl->characterJumpedSinceGrounded) {
        m_Impl->characterCoyoteTimer = std::max(0.0f, m_Impl->characterCoyoteTimer - dt);
    }

    // Vertical Gravity + UE5-style Apex Hang, Variable Short-Hop & Weighted Descent
    if (onGround) {
        currentVel.SetY(groundVel.GetY());
    } else {
        float gravY = (js.BaseGravityY < -1.0f) ? js.BaseGravityY : m_Impl->system.GetGravity().GetY();
        const float vy = currentVel.GetY();
        if (std::abs(vy) < 1.35f && js.JumpHeld) {
            // Subtle athletic apex hang right around vertical turning point (UE5 GASP readability)
            gravY *= std::clamp(js.ApexGravityScale, 0.55f, 1.0f);
        } else if (vy > 1.8f && !js.JumpHeld && m_Impl->characterJumpedSinceGrounded) {
            // Variable jump height: releasing jump early trims upward arc into a crisp short-hop
            gravY *= std::clamp(js.JumpCutGravityScale, 1.0f, 3.0f);
        } else if (vy < -0.25f) {
            // Grounded, weighty downward pull after apex (eliminates floaty moon descent)
            gravY *= std::clamp(js.FallingGravityScale, 1.0f, 2.2f);
        }
        currentVel.SetY(std::max(vy + gravY * dt, -24.0f));
    }

    // Vertical Jump Impulse (supports both grounded takeoff and Coyote-Time ledge launch)
    const bool canJumpNow = onGround || (m_Impl->characterCoyoteTimer > 0.0f && !m_Impl->characterJumpedSinceGrounded);
    if (jump && canJumpNow) {
        const float launchBaseY = onGround ? std::max(0.0f, groundVel.GetY()) : 0.0f;
        currentVel.SetY(launchBaseY + std::max(2.0f, js.JumpVelocity));
        m_Impl->characterJumpedSinceGrounded = true;
        m_Impl->characterCoyoteTimer = 0.0f;
        m_Impl->characterJustJumped = true;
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

    const float preStepVelY = currentVel.GetY();
    m_Impl->characterVirtual->SetLinearVelocity(currentVel);

    // Extended update with stair-walking (0.40m covers 0.32m grand stairs) and slope-sticking.
    // Suppress floor-sticking and stair-step-up while jumping/ascending so Jolt NEVER glues the
    // character back down onto stairs or ledges on the launch frame!
    const bool ascending = m_Impl->characterJustJumped || (currentVel.GetY() > (onGround ? groundVel.GetY() + 0.25f : 0.25f));
    JPH::CharacterVirtual::ExtendedUpdateSettings extSettings;
    extSettings.mWalkStairsStepUp          = ascending ? JPH::Vec3::sZero() : JPH::Vec3(0.0f, 0.40f, 0.0f);
    extSettings.mWalkStairsMinStepForward  = 0.02f;
    extSettings.mWalkStairsStepForwardTest = 0.14f;
    extSettings.mWalkStairsStepDownExtra   = ascending ? JPH::Vec3::sZero() : JPH::Vec3(0.0f, -0.05f, 0.0f);
    extSettings.mStickToFloorStepDown      = ascending ? JPH::Vec3::sZero() : JPH::Vec3(0.0f, -0.25f, 0.0f);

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

    const bool postOnGround = (m_Impl->characterVirtual->GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround);
    if (!onGround && postOnGround && preStepVelY < -0.1f) {
        m_Impl->lastLandingImpactSpeed = -preStepVelY;
    } else if (!postOnGround && preStepVelY < 0.0f) {
        // Track peak recent downward speed across multi-contact slope landings
        m_Impl->lastLandingImpactSpeed = -preStepVelY;
    }

    // Single-sided HeightField back-face tunneling guard: rescue character onto surface
    if (m_ActiveTerrain && m_ActiveTerrain->IsInitialized() && !m_Impl->characterVirtual->IsSupported()) {
        const JPH::RVec3 curPos = m_Impl->characterVirtual->GetPosition();
        const Vec3 tOrigin = m_ActiveTerrain->GetWorldPosition();
        const float halfW = m_ActiveTerrain->GetWorldWidth() * 0.5f;
        const float halfD = m_ActiveTerrain->GetWorldDepth() * 0.5f;
        const float px = static_cast<float>(curPos.GetX());
        const float py = static_cast<float>(curPos.GetY());
        const float pz = static_cast<float>(curPos.GetZ());
        if (px >= tOrigin.x - halfW && px <= tOrigin.x + halfW &&
            pz >= tOrigin.z - halfD && pz <= tOrigin.z + halfD) {
            const float terrainH = m_ActiveTerrain->GetHeightAt(px, pz);
            if (py < terrainH - 0.05f) {
                m_Impl->characterVirtual->SetPosition(JPH::RVec3(px, terrainH + 0.02f, pz));
                JPH::Vec3 vel = m_Impl->characterVirtual->GetLinearVelocity();
                if (vel.GetY() < 0.0f) {
                    vel.SetY(0.0f);
                    m_Impl->characterVirtual->SetLinearVelocity(vel);
                }
                if (m_Impl->characterImpulseVelocity.y < 0.0f) {
                    m_Impl->characterImpulseVelocity.y = 0.0f;
                }
            }
        }
    }

    // Void-fall safety respawn
    if (m_Impl->characterVirtual->GetPosition().GetY() < -18.0f) {
        float respawnX = 0.0f;
        float respawnZ = 5.5f;
        float respawnY = 2.0f;
        if (m_ActiveTerrain && m_ActiveTerrain->IsInitialized()) {
            const Vec3 tOrigin = m_ActiveTerrain->GetWorldPosition();
            const float halfW = m_ActiveTerrain->GetWorldWidth() * 0.5f;
            const float halfD = m_ActiveTerrain->GetWorldDepth() * 0.5f;
            if (std::abs(tOrigin.x) > halfW || std::abs(tOrigin.z) > halfD) {
                respawnX = tOrigin.x;
                respawnZ = tOrigin.z;
            }
            respawnY = std::max(respawnY, m_ActiveTerrain->GetHeightAt(respawnX, respawnZ) + 0.25f);
        }
        m_Impl->characterVirtual->SetPosition(JPH::RVec3(respawnX, respawnY, respawnZ));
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
    m_Impl->characterInTraversal = false;
    m_Impl->characterVirtual->SetPosition(JPH::RVec3(feetPos.x, feetPos.y, feetPos.z));
    m_Impl->characterVirtual->SetLinearVelocity(JPH::Vec3::sZero());
    m_Impl->characterImpulseVelocity = {0.0f, 0.0f, 0.0f};
}

void PhysicsEngine::BeginCharacterVirtualTraversal() {
    if (!m_Impl) return;
    m_Impl->characterInTraversal = true;
    m_Impl->characterImpulseVelocity = {0.0f, 0.0f, 0.0f};
    if (m_Impl->characterVirtual) {
        m_Impl->characterVirtual->SetLinearVelocity(JPH::Vec3::sZero());
    }
}

void PhysicsEngine::SetCharacterVirtualTraversalFeetPosition(const Vec3& feetPos, const Vec3& approxVel) {
    if (!m_Impl || !m_Impl->characterVirtual) return;
    m_Impl->characterInTraversal = true;
    m_Impl->characterVirtual->SetPosition(JPH::RVec3(feetPos.x, feetPos.y, feetPos.z));
    m_Impl->characterVirtual->SetLinearVelocity(ToJolt(approxVel));
}

void PhysicsEngine::EndCharacterVirtualTraversal(const Vec3& exitFeetPos, const Vec3& exitVel) {
    if (!m_Impl || !m_Impl->characterVirtual) return;
    m_Impl->characterInTraversal = false;
    m_Impl->characterImpulseVelocity = {0.0f, 0.0f, 0.0f};
    m_Impl->characterVirtual->SetPosition(JPH::RVec3(exitFeetPos.x, exitFeetPos.y, exitFeetPos.z));
    m_Impl->characterVirtual->SetLinearVelocity(ToJolt(exitVel));
    JPH::DefaultBroadPhaseLayerFilter bpFilter(m_Impl->objectVsBroad, Moving);
    JPH::DefaultObjectLayerFilter objFilter(m_Impl->objectPairs, Moving);
    m_Impl->characterVirtual->RefreshContacts(bpFilter, objFilter, {}, {}, m_Impl->tempAllocator);
}

bool PhysicsEngine::IsCharacterVirtualInTraversal() const noexcept {
    return m_Impl && m_Impl->characterInTraversal;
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
    m_Impl->system.OptimizeBroadPhase();
}

void PhysicsEngine::SyncOrientedSceneColliders(const std::vector<OrientedCollider>& colliders) {
    if (!m_Impl) Initialize();

    size_t hash = colliders.size();
    for (const auto& c : colliders) {
        hash ^= std::hash<float>{}(c.Center.x) + 0x9e3779b9u + (hash << 6u) + (hash >> 2u);
        hash ^= std::hash<float>{}(c.Center.y) + 0x9e3779b9u + (hash << 6u) + (hash >> 2u);
        hash ^= std::hash<float>{}(c.Center.z) + 0x9e3779b9u + (hash << 6u) + (hash >> 2u);
        hash ^= std::hash<float>{}(c.HalfExtents.x) + 0x9e3779b9u + (hash << 6u) + (hash >> 2u);
        hash ^= std::hash<float>{}(c.Rotation.y) + 0x9e3779b9u + (hash << 6u) + (hash >> 2u);
        hash ^= static_cast<size_t>(c.IsTrigger) << 24u;
    }
    if (hash == m_LastOrientedColliderHash && (!m_Impl->orientedColliderBodyIDs.empty() || colliders.empty())) {
        return;
    }
    m_LastOrientedColliderHash = hash;

    auto& bi = m_Impl->system.GetBodyInterface();
    for (auto bodyID : m_Impl->orientedColliderBodyIDs) {
        if (!bodyID.IsInvalid()) {
            bi.RemoveBody(bodyID);
            bi.DestroyBody(bodyID);
        }
    }
    m_Impl->orientedColliderBodyIDs.clear();

    for (const auto& c : colliders) {
        if (c.HalfExtents.x <= 0.001f || c.HalfExtents.y <= 0.001f || c.HalfExtents.z <= 0.001f) continue;
        JPH::BoxShapeSettings shapeSettings(ToJolt(c.HalfExtents));
        auto shapeResult = shapeSettings.Create();
        if (!shapeResult.IsValid()) continue;

        JPH::BodyCreationSettings settings(
            shapeResult.Get(),
            JPH::RVec3(c.Center.x, c.Center.y, c.Center.z),
            ToJolt(c.Rotation.Normalized()),
            JPH::EMotionType::Static,
            NonMoving
        );
        settings.mIsSensor = c.IsTrigger;
        settings.mUserData = c.EntityID;
        settings.mFriction = 0.90f;
        settings.mRestitution = 0.0f;
        if (JPH::Body* body = bi.CreateBody(settings)) {
            JPH::BodyID id = body->GetID();
            bi.AddBody(id, JPH::EActivation::DontActivate);
            m_Impl->orientedColliderBodyIDs.push_back(id);
        }
    }
    m_Impl->system.OptimizeBroadPhase();
}

void PhysicsEngine::SyncSceneCollidersFromScene(const Scene& scene) {
    if (!m_Impl) Initialize();

    SyncSceneColliders(scene.GetActiveColliders(false, true));

    std::vector<OrientedCollider> oriented;
    for (const auto& rec : scene.GetEntities()) {
        if (!rec.Tag.Active || IsPlayerEntity(rec)) continue;
        if (rec.HasInteractive && rec.Interactive.Type == InteractiveType::Door && rec.Interactive.IsOpen) continue;
        if (!rec.HasCollider || !rec.Collider.Enabled) continue;
        if (ShouldUseExactMeshCollider(rec)) continue;

        const bool hasRotation = (std::abs(rec.Transform.Rotation.x) > 1e-3f ||
                                  std::abs(rec.Transform.Rotation.y) > 1e-3f ||
                                  std::abs(rec.Transform.Rotation.z) > 1e-3f);
        if (!rec.Collider.IsTrigger && !(rec.Collider.Type == ColliderType::Box && hasRotation)) {
            continue;
        }

        Vec3 halfExtents;
        if (rec.Collider.Type == ColliderType::Sphere) {
            const float s = std::max({std::abs(rec.Transform.Scale.x), std::abs(rec.Transform.Scale.y), std::abs(rec.Transform.Scale.z)});
            const float r = std::max(std::abs(rec.Collider.SphereRadius * s), 0.01f);
            halfExtents = {r, r, r};
        } else {
            halfExtents = {
                std::max(std::abs(rec.Transform.Scale.x * rec.Collider.BoxSize.x * 0.5f), 0.01f),
                std::max(std::abs(rec.Transform.Scale.y * rec.Collider.BoxSize.y * 0.5f), 0.01f),
                std::max(std::abs(rec.Transform.Scale.z * rec.Collider.BoxSize.z * 0.5f), 0.01f)
            };
        }
        Vec3 localOffset = {
            rec.Collider.CenterOffset.x * rec.Transform.Scale.x,
            rec.Collider.CenterOffset.y * rec.Transform.Scale.y,
            rec.Collider.CenterOffset.z * rec.Transform.Scale.z
        };
        if (rec.Collider.AlignBottom) localOffset.y += halfExtents.y;

        Vec3 worldPos = (rec.ParentID != 0) ? scene.GetWorldPosition(rec.ID) : rec.Transform.Position;
        const Quat q = Quat::FromEuler(ToRadians(rec.Transform.Rotation.x),
                                       ToRadians(rec.Transform.Rotation.y),
                                       ToRadians(rec.Transform.Rotation.z)).Normalized();
        const Vec3 center = worldPos + PhysicsDetail::Rotate(q, localOffset);

        OrientedCollider oc;
        oc.Center = center;
        oc.HalfExtents = halfExtents;
        oc.Rotation = q;
        oc.IsTrigger = rec.Collider.IsTrigger;
        oc.EntityID = rec.ID;
        oriented.push_back(oc);
    }
    SyncOrientedSceneColliders(oriented);

    // =========================================================================
    // Exact 3D Model Triangle Mesh Colliders (Jolt MeshShape + ScaledShape BVH)
    // =========================================================================
    auto getOrBuildMeshShape = [&](const std::string& modelPath, const Model& mdl) -> JPH::RefConst<JPH::Shape> {
        auto it = m_Impl->meshShapeCache.find(modelPath);
        if (it != m_Impl->meshShapeCache.end()) {
            return it->second;
        }

        JPH::VertexList verts;
        JPH::IndexedTriangleList tris;
        for (const auto& sub : mdl.GetSubmeshes()) {
            // Skip alpha-cutout decorative leaves/vines from solid collision BVH so players don't snag on foliage
            if (sub.IsFoliage && (sub.HasAlphaCutout || sub.AlphaMode == MaterialAlphaMode::Mask)) continue;
            const bool useCollisionBuf = (!sub.CollisionPositions.empty() && sub.CollisionIndices.size() >= 3);
            const size_t vCount = useCollisionBuf ? sub.CollisionPositions.size() : sub.CPUBuffers_Vertices.size();
            const auto& idxBuf = useCollisionBuf ? sub.CollisionIndices : sub.CPUBuffers_Indices;
            if (vCount < 3 || idxBuf.size() < 3) continue;

            const uint32_t baseV = static_cast<uint32_t>(verts.size());
            verts.reserve(verts.size() + vCount);
            if (useCollisionBuf) {
                for (const Vec3& p : sub.CollisionPositions) {
                    if (std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z)) {
                        verts.push_back(JPH::Float3(p.x, p.y, p.z));
                    } else {
                        verts.push_back(JPH::Float3(0.0f, 0.0f, 0.0f));
                    }
                }
            } else {
                for (const auto& mv : sub.CPUBuffers_Vertices) {
                    const Vec3& p = mv.Position;
                    if (std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z)) {
                        verts.push_back(JPH::Float3(p.x, p.y, p.z));
                    } else {
                        verts.push_back(JPH::Float3(0.0f, 0.0f, 0.0f));
                    }
                }
            }

            tris.reserve(tris.size() + (idxBuf.size() / 3) * (sub.DoubleSided ? 2u : 1u));
            for (size_t i = 0; i + 2 < idxBuf.size(); i += 3) {
                const uint32_t i0 = idxBuf[i + 0];
                const uint32_t i1 = idxBuf[i + 1];
                const uint32_t i2 = idxBuf[i + 2];
                if (i0 >= vCount || i1 >= vCount || i2 >= vCount) continue;
                if (i0 == i1 || i1 == i2 || i2 == i0) continue;

                const JPH::Float3& f0 = verts[baseV + i0];
                const JPH::Float3& f1 = verts[baseV + i1];
                const JPH::Float3& f2 = verts[baseV + i2];
                const Vec3 p0(f0.x, f0.y, f0.z);
                const Vec3 p1(f1.x, f1.y, f1.z);
                const Vec3 p2(f2.x, f2.y, f2.z);
                if (Vec3::Cross(p1 - p0, p2 - p0).LengthSquared() <= 1e-10f) continue;

                tris.push_back(JPH::IndexedTriangle(baseV + i0, baseV + i1, baseV + i2));
                if (sub.DoubleSided) {
                    tris.push_back(JPH::IndexedTriangle(baseV + i0, baseV + i2, baseV + i1));
                }
            }
        }

        JPH::RefConst<JPH::Shape> builtShape;
        if (verts.size() >= 3 && !tris.empty()) {
            JPH::MeshShapeSettings settings(std::move(verts), std::move(tris));
            settings.mBuildQuality = JPH::MeshShapeSettings::EBuildQuality::FavorRuntimePerformance;
            auto result = settings.Create();
            if (result.IsValid()) {
                builtShape = result.Get();
            }
        }
        m_Impl->meshShapeCache[modelPath] = builtShape;
        return builtShape;
    };

    auto& bi = m_Impl->system.GetBodyInterface();
    std::unordered_set<uint32_t> activeMeshEntityIDs;
    bool broadPhaseDirty = false;

    for (const auto& rec : scene.GetEntities()) {
        if (!ShouldUseExactMeshCollider(rec)) continue;

        auto mdl = ModelManager::GetOrLoadModel(rec.Mesh.ModelPath);
        if (!mdl || !mdl->IsLoaded()) continue;

        const Vec3 worldPos = (rec.ParentID != 0) ? scene.GetWorldPosition(rec.ID) : rec.Transform.Position;
        const Quat q = Quat::FromEuler(ToRadians(rec.Transform.Rotation.x),
                                       ToRadians(rec.Transform.Rotation.y),
                                       ToRadians(rec.Transform.Rotation.z)).Normalized();
        auto clampAxisScale = [](float s) -> float {
            if (!std::isfinite(s) || std::abs(s) < 0.001f) return (s < 0.0f) ? -0.001f : 0.001f;
            return s;
        };
        const Vec3 safeScale = {
            clampAxisScale(rec.Transform.Scale.x),
            clampAxisScale(rec.Transform.Scale.y),
            clampAxisScale(rec.Transform.Scale.z)
        };
        const bool isTrigger = rec.HasCollider ? rec.Collider.IsTrigger : false;

        activeMeshEntityIDs.insert(rec.ID);

        auto existing = m_Impl->staticMeshBodies.find(rec.ID);
        if (existing != m_Impl->staticMeshBodies.end()) {
            auto& entry = existing->second;
            const bool sameShape = (entry.modelPath == rec.Mesh.ModelPath &&
                                    entry.isTrigger == isTrigger &&
                                    (entry.scale - safeScale).LengthSquared() < 1e-6f);
            if (sameShape) {
                const bool moved = (entry.pos - worldPos).LengthSquared() > 1e-6f ||
                                   std::abs(entry.rot.w - q.w) > 1e-5f ||
                                   std::abs(entry.rot.x - q.x) > 1e-5f ||
                                   std::abs(entry.rot.y - q.y) > 1e-5f ||
                                   std::abs(entry.rot.z - q.z) > 1e-5f;
                if (moved && !entry.bodyID.IsInvalid()) {
                    bi.SetPositionAndRotation(entry.bodyID,
                                              JPH::RVec3(worldPos.x, worldPos.y, worldPos.z),
                                              ToJolt(q),
                                              JPH::EActivation::DontActivate);
                    entry.pos = worldPos;
                    entry.rot = q;
                }
                continue;
            }
            if (!entry.bodyID.IsInvalid()) {
                bi.RemoveBody(entry.bodyID);
                bi.DestroyBody(entry.bodyID);
                broadPhaseDirty = true;
            }
            m_Impl->staticMeshBodies.erase(existing);
        }

        JPH::RefConst<JPH::Shape> baseShape = getOrBuildMeshShape(rec.Mesh.ModelPath, *mdl);
        if (!baseShape) continue;

        JPH::RefConst<JPH::Shape> finalShape = baseShape;
        if (std::abs(safeScale.x - 1.0f) > 1e-4f ||
            std::abs(safeScale.y - 1.0f) > 1e-4f ||
            std::abs(safeScale.z - 1.0f) > 1e-4f) {
            JPH::ScaledShapeSettings scaledSettings(baseShape.GetPtr(), ToJolt(safeScale));
            auto scaledRes = scaledSettings.Create();
            if (scaledRes.IsValid()) {
                finalShape = scaledRes.Get();
            }
        }

        JPH::BodyCreationSettings settings(
            finalShape,
            JPH::RVec3(worldPos.x, worldPos.y, worldPos.z),
            ToJolt(q),
            JPH::EMotionType::Static,
            NonMoving
        );
        settings.mIsSensor = isTrigger;
        settings.mUserData = rec.ID;
        settings.mFriction = 0.90f;
        settings.mRestitution = 0.0f;
        if (JPH::Body* body = bi.CreateBody(settings)) {
            const JPH::BodyID id = body->GetID();
            bi.AddBody(id, JPH::EActivation::DontActivate);
            Impl::StaticMeshBodyEntry entry;
            entry.bodyID = id;
            entry.modelPath = rec.Mesh.ModelPath;
            entry.pos = worldPos;
            entry.rot = q;
            entry.scale = safeScale;
            entry.isTrigger = isTrigger;
            m_Impl->staticMeshBodies.emplace(rec.ID, std::move(entry));
            broadPhaseDirty = true;
        }
    }

    for (auto it = m_Impl->staticMeshBodies.begin(); it != m_Impl->staticMeshBodies.end(); ) {
        if (activeMeshEntityIDs.find(it->first) == activeMeshEntityIDs.end()) {
            if (!it->second.bodyID.IsInvalid()) {
                bi.RemoveBody(it->second.bodyID);
                bi.DestroyBody(it->second.bodyID);
                broadPhaseDirty = true;
            }
            it = m_Impl->staticMeshBodies.erase(it);
        } else {
            ++it;
        }
    }

    if (broadPhaseDirty) {
        m_Impl->system.OptimizeBroadPhase();
    }

    // Drop cached mesh shapes that no live static mesh collider references anymore.
    std::unordered_set<std::string> activeMeshPaths;
    for (const auto& [entityId, entry] : m_Impl->staticMeshBodies) {
        (void)entityId;
        activeMeshPaths.insert(entry.modelPath);
    }
    for (auto it = m_Impl->meshShapeCache.begin(); it != m_Impl->meshShapeCache.end();) {
        if (activeMeshPaths.find(it->first) == activeMeshPaths.end()) {
            it = m_Impl->meshShapeCache.erase(it);
        } else {
            ++it;
        }
    }
}

size_t PhysicsEngine::GetStaticMeshColliderCount() const noexcept {
    return m_Impl ? m_Impl->staticMeshBodies.size() : 0u;
}

bool PhysicsEngine::CreateRagdoll(uint32_t entityID, const std::vector<RagdollLimbDef>& limbs, const Vec3& initialImpulse) {
    if (!m_Impl) Initialize();
    if (limbs.empty()) return false;
    DestroyRagdoll(entityID);

    JPH::Ref<JPH::Skeleton> skeleton = new JPH::Skeleton();
    for (const auto& limb : limbs) {
        const int parentIdx = (limb.ParentIndex >= 0 && static_cast<size_t>(limb.ParentIndex) < limbs.size())
            ? limb.ParentIndex : -1;
        skeleton->AddJoint(limb.BoneName.c_str(), parentIdx);
    }

    JPH::Ref<JPH::RagdollSettings> settings = new JPH::RagdollSettings();
    settings->mSkeleton = skeleton;
    settings->mParts.resize(limbs.size());

    for (size_t i = 0; i < limbs.size(); ++i) {
        const auto& limb = limbs[i];
        auto& part = settings->mParts[i];
        part.SetShape(new JPH::CapsuleShape(std::max(limb.CapsuleHalfHeight, 0.01f),
                                            std::max(limb.CapsuleRadius, 0.01f)));
        part.mPosition = JPH::RVec3(limb.Position.x, limb.Position.y, limb.Position.z);
        part.mRotation = ToJolt(limb.Rotation.Normalized());
        part.mMotionType = JPH::EMotionType::Dynamic;
        part.mObjectLayer = Moving;
        part.mUserData = entityID;
        part.mFriction = 0.75f;
        part.mRestitution = 0.05f;
        part.mLinearDamping = 0.1f;
        part.mAngularDamping = 0.3f;
        part.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        part.mMassPropertiesOverride.mMass = std::max(limb.Mass, 0.5f);

        if (limb.ParentIndex >= 0 && static_cast<size_t>(limb.ParentIndex) < limbs.size()) {
            auto* constraint = new JPH::SwingTwistConstraintSettings();
            constraint->mSpace = JPH::EConstraintSpace::WorldSpace;
            constraint->mPosition1 = part.mPosition;
            constraint->mPosition2 = part.mPosition;
            constraint->mTwistAxis1 = constraint->mTwistAxis2 = JPH::Vec3::sAxisY();
            constraint->mPlaneAxis1 = constraint->mPlaneAxis2 = JPH::Vec3::sAxisX();
            constraint->mNormalHalfConeAngle = 0.72f;
            constraint->mPlaneHalfConeAngle = 0.72f;
            constraint->mTwistMinAngle = -0.45f;
            constraint->mTwistMaxAngle = 0.45f;
            part.mToParent = constraint;
        }
    }

    settings->DisableParentChildCollisions();
    if (!settings->Stabilize()) {
        return false;
    }

    JPH::Ref<JPH::Ragdoll> ragdoll = settings->CreateRagdoll(static_cast<JPH::CollisionGroup::GroupID>(entityID + 10000u),
                                                             entityID, &m_Impl->system);
    if (!ragdoll) return false;

    ragdoll->AddToPhysicsSystem(JPH::EActivation::Activate);
    if (initialImpulse.LengthSquared() > 1e-6f) {
        ragdoll->AddImpulse(ToJolt(initialImpulse));
    }
    m_Impl->ragdolls[entityID] = ragdoll;
    std::vector<std::string> names;
    names.reserve(limbs.size());
    for (const auto& limb : limbs) {
        names.push_back(limb.BoneName);
    }
    m_Impl->ragdollLimbNames[entityID] = std::move(names);
    m_Impl->system.OptimizeBroadPhase();
    return true;
}

void PhysicsEngine::DestroyRagdoll(uint32_t entityID) {
    if (!m_Impl) return;
    auto it = m_Impl->ragdolls.find(entityID);
    if (it == m_Impl->ragdolls.end()) return;
    if (it->second) {
        it->second->RemoveFromPhysicsSystem();
    }
    m_Impl->ragdolls.erase(it);
    m_Impl->ragdollLimbNames.erase(entityID);
}

bool PhysicsEngine::HasRagdoll(uint32_t entityID) const {
    return m_Impl && m_Impl->ragdolls.find(entityID) != m_Impl->ragdolls.end();
}

bool PhysicsEngine::GetRagdollLimbTransforms(uint32_t entityID, std::vector<Mat4>& outWorldMatrices) const {
    outWorldMatrices.clear();
    if (!m_Impl) return false;
    auto it = m_Impl->ragdolls.find(entityID);
    if (it == m_Impl->ragdolls.end() || !it->second) return false;

    const JPH::Ragdoll* ragdoll = it->second.GetPtr();
    const size_t count = ragdoll->GetBodyCount();
    outWorldMatrices.resize(count, Mat4::Identity());
    auto& bi = m_Impl->system.GetBodyInterface();
    for (size_t i = 0; i < count; ++i) {
        const JPH::RMat44 m = bi.GetWorldTransform(ragdoll->GetBodyID(static_cast<int>(i)));
        Mat4 dst;
        for (int col = 0; col < 4; ++col) {
            const JPH::Vec4 c = m.GetColumn4(col);
            dst.m[col * 4 + 0] = c.GetX();
            dst.m[col * 4 + 1] = c.GetY();
            dst.m[col * 4 + 2] = c.GetZ();
            dst.m[col * 4 + 3] = c.GetW();
        }
        outWorldMatrices[i] = dst;
    }
    return true;
}

bool PhysicsEngine::ApplyRagdollImpulse(uint32_t entityID, int limbIndex, const Vec3& impulse) {
    if (!m_Impl) return false;
    auto it = m_Impl->ragdolls.find(entityID);
    if (it == m_Impl->ragdolls.end() || !it->second) return false;
    const JPH::Ragdoll* ragdoll = it->second.GetPtr();
    if (limbIndex < 0 || static_cast<size_t>(limbIndex) >= ragdoll->GetBodyCount()) return false;
    auto& bi = m_Impl->system.GetBodyInterface();
    bi.AddImpulse(ragdoll->GetBodyID(limbIndex), ToJolt(impulse));
    bi.ActivateBody(ragdoll->GetBodyID(limbIndex));
    return true;
}

bool PhysicsEngine::ApplyRagdollLimbImpulseByName(uint32_t entityID, const std::string& boneName, const Vec3& impulse) {
    if (!m_Impl) return false;
    auto nameIt = m_Impl->ragdollLimbNames.find(entityID);
    if (nameIt == m_Impl->ragdollLimbNames.end()) return false;
    for (size_t i = 0; i < nameIt->second.size(); ++i) {
        if (nameIt->second[i] == boneName) {
            return ApplyRagdollImpulse(entityID, static_cast<int>(i), impulse);
        }
    }
    return false;
}

bool PhysicsEngine::SetRagdollLimbTransforms(uint32_t entityID, const std::vector<Mat4>& worldMatrices) {
    if (!m_Impl) return false;
    auto it = m_Impl->ragdolls.find(entityID);
    if (it == m_Impl->ragdolls.end() || !it->second) return false;
    const JPH::Ragdoll* ragdoll = it->second.GetPtr();
    const size_t count = std::min(ragdoll->GetBodyCount(), worldMatrices.size());
    auto& bi = m_Impl->system.GetBodyInterface();
    for (size_t i = 0; i < count; ++i) {
        Vec3 pos = worldMatrices[i].GetTranslation();
        Quat rot = worldMatrices[i].GetRotation();
        bi.SetPositionAndRotation(ragdoll->GetBodyID(static_cast<int>(i)),
                                  ToJolt(pos), ToJolt(rot.Normalized()),
                                  JPH::EActivation::Activate);
    }
    return true;
}

bool PhysicsEngine::CreateVehicle(uint32_t entityID, const Vec3& position, const Quat& rotation, const VehicleDesc& desc) {
    if (!m_Impl) Initialize();
    DestroyVehicle(entityID);

    auto& bi = m_Impl->system.GetBodyInterface();
    const float hx = std::max(desc.ChassisHalfExtents.x, 0.25f);
    const float hy = std::max(desc.ChassisHalfExtents.y, 0.15f);
    const float hz = std::max(desc.ChassisHalfExtents.z, 0.45f);

    JPH::Ref<JPH::BoxShape> innerBox = new JPH::BoxShape(JPH::Vec3(hx, hy, hz));
    JPH::OffsetCenterOfMassShapeSettings comSettings(JPH::Vec3(0.0f, -hy * 0.45f, 0.0f), innerBox.GetPtr());
    auto shapeResult = comSettings.Create();
    if (!shapeResult.IsValid()) return false;

    JPH::BodyCreationSettings bodySettings(
        shapeResult.Get(),
        JPH::RVec3(position.x, position.y, position.z),
        ToJolt(rotation.Normalized()),
        JPH::EMotionType::Dynamic,
        Moving
    );
    bodySettings.mUserData = entityID;
    bodySettings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
    bodySettings.mMassPropertiesOverride.mMass = std::max(desc.Mass, desc.IsMotorcycle ? 140.0f : 400.0f);
    bodySettings.mFriction = 0.6f;

    JPH::Body* chassis = bi.CreateBody(bodySettings);
    if (!chassis) return false;
    bi.AddBody(chassis->GetID(), JPH::EActivation::Activate);

    JPH::VehicleConstraintSettings vcs;
    vcs.mUp = JPH::Vec3::sAxisY();
    vcs.mForward = JPH::Vec3::sAxisZ();
    vcs.mMaxPitchRollAngle = JPH::DegreesToRadians(desc.IsMotorcycle ? 65.0f : 70.0f);

    const float wheelRadius = std::max(desc.WheelRadius, 0.12f);
    const float wheelWidth = std::max(desc.WheelWidth, 0.08f);
    const float wheelBaseHalf = std::max(desc.WheelBaseHalf, 0.45f);
    const float trackHalf = std::max(desc.TrackHalfWidth, 0.30f);
    const float wheelAnchorY = -hy * 0.35f;
    const float maxSteerRad = JPH::DegreesToRadians(std::clamp(desc.MaxSteerAngleDeg, 5.0f, 55.0f));

    auto makeWheel = [&](const JPH::Vec3& localPos, float steerRad, float handbrakeTorque) -> JPH::Ref<JPH::WheelSettings> {
        auto* w = new JPH::WheelSettingsWV();
        w->mPosition = localPos;
        w->mSuspensionDirection = JPH::Vec3(0.0f, -1.0f, 0.0f);
        w->mSteeringAxis = JPH::Vec3(0.0f, 1.0f, 0.0f);
        w->mWheelUp = JPH::Vec3(0.0f, 1.0f, 0.0f);
        w->mWheelForward = JPH::Vec3(0.0f, 0.0f, 1.0f);
        w->mSuspensionMinLength = std::max(desc.SuspensionMinLength, 0.05f);
        w->mSuspensionMaxLength = std::max(desc.SuspensionMaxLength, w->mSuspensionMinLength + 0.05f);
        w->mSuspensionSpring.mFrequency = std::max(desc.SuspensionFrequency, 0.5f);
        w->mSuspensionSpring.mDamping = std::max(desc.SuspensionDamping, 0.1f);
        w->mRadius = wheelRadius;
        w->mWidth = wheelWidth;
        w->mMaxSteerAngle = steerRad;
        w->mMaxBrakeTorque = 1800.0f;
        w->mMaxHandBrakeTorque = handbrakeTorque;
        return w;
    };

    uint8_t wheelCount = 0;
    if (desc.IsMotorcycle) {
        vcs.mWheels.push_back(makeWheel(JPH::Vec3(0.0f, wheelAnchorY,  wheelBaseHalf), maxSteerRad, 0.0f));
        vcs.mWheels.push_back(makeWheel(JPH::Vec3(0.0f, wheelAnchorY, -wheelBaseHalf), 0.0f, 2500.0f));
        wheelCount = 2;

        auto* ctrl = new JPH::MotorcycleControllerSettings();
        ctrl->mEngine.mMaxTorque = std::max(desc.MaxEngineTorque, 120.0f);
        ctrl->mDifferentials.resize(1);
        ctrl->mDifferentials[0].mLeftWheel = -1;
        ctrl->mDifferentials[0].mRightWheel = 1;
        ctrl->mDifferentials[0].mEngineTorqueRatio = 1.0f;
        vcs.mController = ctrl;
    } else {
        vcs.mWheels.push_back(makeWheel(JPH::Vec3(-trackHalf, wheelAnchorY,  wheelBaseHalf), maxSteerRad, 0.0f));
        vcs.mWheels.push_back(makeWheel(JPH::Vec3( trackHalf, wheelAnchorY,  wheelBaseHalf), maxSteerRad, 0.0f));
        vcs.mWheels.push_back(makeWheel(JPH::Vec3(-trackHalf, wheelAnchorY, -wheelBaseHalf), 0.0f, 4000.0f));
        vcs.mWheels.push_back(makeWheel(JPH::Vec3( trackHalf, wheelAnchorY, -wheelBaseHalf), 0.0f, 4000.0f));
        wheelCount = 4;

        auto* ctrl = new JPH::WheeledVehicleControllerSettings();
        ctrl->mEngine.mMaxTorque = std::max(desc.MaxEngineTorque, 200.0f);
        if (desc.AllWheelDrive) {
            ctrl->mDifferentials.resize(2);
            ctrl->mDifferentials[0].mLeftWheel = 0;
            ctrl->mDifferentials[0].mRightWheel = 1;
            ctrl->mDifferentials[0].mEngineTorqueRatio = 0.5f;
            ctrl->mDifferentials[1].mLeftWheel = 2;
            ctrl->mDifferentials[1].mRightWheel = 3;
            ctrl->mDifferentials[1].mEngineTorqueRatio = 0.5f;
        } else {
            ctrl->mDifferentials.resize(1);
            ctrl->mDifferentials[0].mLeftWheel = 2;
            ctrl->mDifferentials[0].mRightWheel = 3;
            ctrl->mDifferentials[0].mEngineTorqueRatio = 1.0f;
        }
        vcs.mController = ctrl;
    }

    JPH::Ref<JPH::VehicleConstraint> constraint = new JPH::VehicleConstraint(*chassis, vcs);
    constraint->SetVehicleCollisionTester(new JPH::VehicleCollisionTesterRay(Moving));
    m_Impl->system.AddConstraint(constraint);
    m_Impl->system.AddStepListener(constraint);

    Impl::VehicleEntry entry;
    entry.bodyID = chassis->GetID();
    entry.constraint = constraint;
    entry.isMotorcycle = desc.IsMotorcycle;
    entry.wheelCount = wheelCount;
    m_Impl->vehicles[entityID] = std::move(entry);
    m_Impl->system.OptimizeBroadPhase();
    return true;
}

void PhysicsEngine::DestroyVehicle(uint32_t entityID) {
    if (!m_Impl) return;
    auto it = m_Impl->vehicles.find(entityID);
    if (it == m_Impl->vehicles.end()) return;
    if (it->second.constraint) {
        m_Impl->system.RemoveStepListener(it->second.constraint);
        m_Impl->system.RemoveConstraint(it->second.constraint);
    }
    if (!it->second.bodyID.IsInvalid()) {
        auto& bi = m_Impl->system.GetBodyInterface();
        bi.RemoveBody(it->second.bodyID);
        bi.DestroyBody(it->second.bodyID);
    }
    m_Impl->vehicles.erase(it);
}

bool PhysicsEngine::HasVehicle(uint32_t entityID) const {
    return m_Impl && m_Impl->vehicles.find(entityID) != m_Impl->vehicles.end();
}

void PhysicsEngine::UpdateVehicleInput(uint32_t entityID, float throttle, float steering, float brake, float handbrake) {
    if (!m_Impl) return;
    auto it = m_Impl->vehicles.find(entityID);
    if (it == m_Impl->vehicles.end() || !it->second.constraint) return;

    auto* ctrl = static_cast<JPH::WheeledVehicleController*>(it->second.constraint->GetController());
    if (!ctrl) return;
    ctrl->SetDriverInput(
        std::clamp(throttle, -1.0f, 1.0f),
        std::clamp(steering, -1.0f, 1.0f),
        std::clamp(brake, 0.0f, 1.0f),
        std::clamp(handbrake, 0.0f, 1.0f)
    );
    if (std::abs(throttle) > 0.01f || std::abs(brake) > 0.01f || std::abs(handbrake) > 0.01f) {
        m_Impl->system.GetBodyInterface().ActivateBody(it->second.bodyID);
    }
}

bool PhysicsEngine::GetVehicleState(uint32_t entityID, VehicleState& outState) const {
    if (!m_Impl) return false;
    auto it = m_Impl->vehicles.find(entityID);
    if (it == m_Impl->vehicles.end() || !it->second.constraint) return false;

    const auto& entry = it->second;
    const auto& bi = m_Impl->system.GetBodyInterface();
    JPH::RVec3 pos;
    JPH::Quat rot;
    bi.GetPositionAndRotation(entry.bodyID, pos, rot);
    outState.Position = {static_cast<float>(pos.GetX()), static_cast<float>(pos.GetY()), static_cast<float>(pos.GetZ())};
    outState.Rotation = FromJolt(rot);
    outState.LinearVelocity = FromJolt(bi.GetLinearVelocity(entry.bodyID));
    outState.SpeedKmh = outState.LinearVelocity.Length() * 3.6f;

    const auto* ctrl = static_cast<const JPH::WheeledVehicleController*>(entry.constraint->GetController());
    if (ctrl) {
        outState.EngineRPM = ctrl->GetEngine().GetCurrentRPM();
        outState.CurrentGear = ctrl->GetTransmission().GetCurrentGear();
    }
    outState.WheelCount = entry.wheelCount;
    for (uint8_t w = 0; w < entry.wheelCount && w < 4; ++w) {
        const JPH::Mat44 wm = entry.constraint->GetWheelLocalTransform(
            w, JPH::Vec3(0.0f, 1.0f, 0.0f), JPH::Vec3(1.0f, 0.0f, 0.0f));
        Mat4 dst;
        for (int col = 0; col < 4; ++col) {
            const JPH::Vec4 c = wm.GetColumn4(col);
            dst.m[col * 4 + 0] = c.GetX();
            dst.m[col * 4 + 1] = c.GetY();
            dst.m[col * 4 + 2] = c.GetZ();
            dst.m[col * 4 + 3] = c.GetW();
        }
        outState.WheelLocalTransforms[w] = dst;
    }
    return true;
}

bool PhysicsEngine::CreateSoftBodyCloth(uint32_t entityID, const Vec3& position, const Quat& rotation, const SoftBodyClothDesc& desc) {
    if (!m_Impl) Initialize();
    DestroySoftBody(entityID);

    const int cols = std::clamp(desc.GridWidth, 2, 32);
    const int rows = std::clamp(desc.GridHeight, 2, 32);
    const float sizeX = std::max(desc.Size.x, 0.1f);
    const float sizeY = std::max(desc.Size.y, 0.1f);

    JPH::Ref<JPH::SoftBodySharedSettings> shared = new JPH::SoftBodySharedSettings();
    const int stride = cols + 1;
    shared->mVertices.reserve(static_cast<size_t>(stride) * (rows + 1));

    for (int iy = 0; iy <= rows; ++iy) {
        const float v = static_cast<float>(iy) / static_cast<float>(rows);
        const float py = (0.5f - v) * sizeY;
        const float invMass = (desc.PinTopEdge && iy == 0) ? 0.0f : 1.0f;
        for (int ix = 0; ix <= cols; ++ix) {
            const float u = static_cast<float>(ix) / static_cast<float>(cols);
            const float px = (u - 0.5f) * sizeX;
            shared->mVertices.push_back(JPH::SoftBodySharedSettings::Vertex(
                JPH::Float3(px, py, 0.0f),
                JPH::Float3(0.0f, 0.0f, 0.0f),
                invMass
            ));
        }
    }

    for (int iy = 0; iy < rows; ++iy) {
        for (int ix = 0; ix < cols; ++ix) {
            const JPH::uint32 i00 = static_cast<JPH::uint32>(iy * stride + ix);
            const JPH::uint32 i10 = i00 + 1u;
            const JPH::uint32 i01 = i00 + static_cast<JPH::uint32>(stride);
            const JPH::uint32 i11 = i01 + 1u;
            shared->mFaces.push_back(JPH::SoftBodySharedSettings::Face(i00, i10, i01));
            shared->mFaces.push_back(JPH::SoftBodySharedSettings::Face(i10, i11, i01));
        }
    }

    JPH::SoftBodySharedSettings::VertexAttributes va(
        std::max(desc.VertexCompliance, 1e-6f),
        std::max(desc.VertexCompliance, 1e-6f),
        std::max(desc.BendCompliance, 1e-5f)
    );
    shared->CreateConstraints(&va, 1, JPH::SoftBodySharedSettings::EBendType::Distance);
    shared->Optimize();

    JPH::SoftBodyCreationSettings sbcs(
        shared,
        JPH::RVec3(position.x, position.y, position.z),
        ToJolt(rotation.Normalized()),
        Moving
    );
    sbcs.mUserData = entityID;
    sbcs.mFacesDoubleSided = true;
    sbcs.mUpdatePosition = !desc.PinTopEdge;
    sbcs.mGravityFactor = desc.GravityScale;
    sbcs.mNumIterations = 6;
    sbcs.mLinearDamping = 0.08f;

    auto& bi = m_Impl->system.GetBodyInterface();
    JPH::Body* body = bi.CreateSoftBody(sbcs);
    if (!body) return false;
    bi.AddBody(body->GetID(), JPH::EActivation::Activate);

    Impl::SoftBodyEntry entry;
    entry.bodyID = body->GetID();
    m_Impl->softBodies[entityID] = entry;
    m_Impl->system.OptimizeBroadPhase();
    return true;
}

void PhysicsEngine::DestroySoftBody(uint32_t entityID) {
    if (!m_Impl) return;
    auto it = m_Impl->softBodies.find(entityID);
    if (it == m_Impl->softBodies.end()) return;
    if (!it->second.bodyID.IsInvalid()) {
        auto& bi = m_Impl->system.GetBodyInterface();
        bi.RemoveBody(it->second.bodyID);
        bi.DestroyBody(it->second.bodyID);
    }
    m_Impl->softBodies.erase(it);
}

bool PhysicsEngine::HasSoftBody(uint32_t entityID) const {
    return m_Impl && m_Impl->softBodies.find(entityID) != m_Impl->softBodies.end();
}

void PhysicsEngine::SetSoftBodyWind(uint32_t entityID, const Vec3& windVelocity) {
    if (!m_Impl) return;
    auto it = m_Impl->softBodies.find(entityID);
    if (it != m_Impl->softBodies.end()) {
        it->second.windVelocity = windVelocity;
    }
}

bool PhysicsEngine::GetSoftBodyVertices(uint32_t entityID, std::vector<Vec3>& outWorldPositions) const {
    outWorldPositions.clear();
    if (!m_Impl) return false;
    auto it = m_Impl->softBodies.find(entityID);
    if (it == m_Impl->softBodies.end() || it->second.bodyID.IsInvalid()) return false;

    JPH::BodyLockRead lock(m_Impl->system.GetBodyLockInterface(), it->second.bodyID);
    if (!lock.Succeeded() || !lock.GetBody().IsSoftBody()) return false;

    const JPH::Body& body = lock.GetBody();
    const auto* mp = static_cast<const JPH::SoftBodyMotionProperties*>(body.GetMotionPropertiesUnchecked());
    if (!mp) return false;

    const JPH::RMat44 comTransform = body.GetCenterOfMassTransform();
    const auto& verts = mp->GetVertices();
    outWorldPositions.reserve(verts.size());
    for (const auto& v : verts) {
        const JPH::RVec3 wp = comTransform * v.mPosition;
        outWorldPositions.push_back({
            static_cast<float>(wp.GetX()),
            static_cast<float>(wp.GetY()),
            static_cast<float>(wp.GetZ())
        });
    }
    return true;
}

std::vector<CollisionContactEvent> PhysicsEngine::PopCollisionEvents() {
    std::vector<CollisionContactEvent> events;
    if (m_Impl) {
        std::lock_guard<std::mutex> lock(m_Impl->contactListener.m_Mutex);
        events.swap(m_Impl->contactListener.m_PendingEvents);
    }
    return events;
}

} // namespace Hela
