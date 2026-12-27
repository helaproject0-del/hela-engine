#pragma once

#include <vector>
#include <queue>
#include <cstdint>
#include <algorithm>
#include <cmath>
#include <memory>
#include "../Math/HelaMath.h"

namespace Hela {

class Scene;
class Terrain;

// =============================================================================
// NavGrid: Grid-Based Navigation Mesh Lite with 8-Way A* & Path Smoothing
// =============================================================================
class NavGrid {
private:
    int m_Width = 80;
    int m_Height = 80;
    float m_CellSize = 1.0f;
    Vec3 m_Origin = {-40.0f, 0.0f, -40.0f};
    std::vector<uint8_t> m_Blocked;

public:
    NavGrid(int width = 80, int height = 80, float cellSize = 1.0f, const Vec3& origin = {-40.0f, 0.0f, -40.0f});
    ~NavGrid() = default;

    void SetBlocked(int x, int y, bool blocked);
    [[nodiscard]] bool IsBlocked(int x, int y) const;
    void Clear();

    // Geometric Obstacle Rasterization
    void BlockAABB(const AABB& box);
    void BlockAABB(const Vec3& boxMin, const Vec3& boxMax);
    void BlockCircle(const Vec3& center, float radius);

    // Coordinate Conversions
    [[nodiscard]] Vec3 CellCenter(int x, int y) const;
    void WorldToCell(const Vec3& worldPos, int& outX, int& outY) const;
    [[nodiscard]] bool InBounds(int x, int y) const noexcept;

    // A* Pathfinding with Octile Distance Heuristic & Corner-Cutting Prevention
    [[nodiscard]] std::vector<Vec3> FindPath(const Vec3& from, const Vec3& to) const;

    // Raycast Line of Sight Grid Traversal
    [[nodiscard]] bool LineClear(const Vec3& a, const Vec3& b) const;

    // String-Pulling Optimization (turns jagged steps into clean straight-line waypoints)
    [[nodiscard]] std::vector<Vec3> SmoothPath(const std::vector<Vec3>& rawPath) const;

    // Accessors
    [[nodiscard]] int GetWidth() const noexcept { return m_Width; }
    [[nodiscard]] int GetHeight() const noexcept { return m_Height; }
    [[nodiscard]] float GetCellSize() const noexcept { return m_CellSize; }
    [[nodiscard]] const Vec3& GetOrigin() const noexcept { return m_Origin; }
    [[nodiscard]] size_t GetBlockedCount() const noexcept;
    [[nodiscard]] const std::vector<uint8_t>& GetBlockedBuffer() const noexcept { return m_Blocked; }
};

// =============================================================================
// Path Follower & Steering Controller
// =============================================================================
struct PathFollower {
    std::vector<Vec3> Path;
    size_t CurrentIndex = 0;
    float ArrivalRadius = 0.45f;

    void SetPath(std::vector<Vec3> path) {
        Path = std::move(path);
        CurrentIndex = 0;
    }

    void Clear() noexcept {
        Path.clear();
        CurrentIndex = 0;
    }

    [[nodiscard]] bool IsFinished() const noexcept {
        return CurrentIndex >= Path.size();
    }

    // Calculates next position, speed-limited steering step, and heading yaw
    Vec3 Steer(const Vec3& currentPos, float speed, float dt, bool& outFinished, float& outDesiredYaw);

    [[nodiscard]] const std::vector<Vec3>& GetPath() const noexcept { return Path; }
    [[nodiscard]] size_t GetCurrentIndex() const noexcept { return CurrentIndex; }
};

// =============================================================================
// NavNode3D & NavGraph3D: Multi-Floor 3D Navigation Mesh / Waypoint System
// Supports 2nd floors, stairs, ramps, bridges, and vertical elevations
// =============================================================================
struct NavLink3D {
    uint32_t TargetNodeID = 0;
    float Cost = 1.0f;
    bool IsStairsOrRamp = false;
    bool IsJumpLink = false;
};

struct NavNode3D {
    uint32_t ID = 0;
    Vec3 Position = {0.0f, 0.0f, 0.0f};
    std::string Tag = "";
    std::vector<NavLink3D> Links;
};

class NavGraph3D {
private:
    std::vector<NavNode3D> m_Nodes;
    uint32_t m_NextNodeID = 1;

public:
    NavGraph3D() = default;

    uint32_t AddNode(const Vec3& pos, const std::string& tag = "");
    void ConnectNodes(uint32_t nodeA, uint32_t nodeB, bool bidirectional = true, bool isStairs = false, bool isJump = false);
    void RemoveNode(uint32_t nodeID);
    void Clear();

    [[nodiscard]] const std::vector<NavNode3D>& GetNodes() const noexcept { return m_Nodes; }
    [[nodiscard]] const NavNode3D* FindNode(uint32_t id) const;
    [[nodiscard]] uint32_t FindNearestNode(const Vec3& pos, float maxDist = 100.0f) const;

    // 3D Euclidean A* Pathfinding across multiple floors & vertical links
    [[nodiscard]] std::vector<Vec3> FindPath3D(const Vec3& from, const Vec3& to) const;
};

// =============================================================================
// NavMesh3D: Recast & Detour 3D NavMesh + DetourCrowd Obstacle Avoidance
// =============================================================================
struct NavMeshBakeSettings {
    float CellSize = 0.25f;
    float CellHeight = 0.20f;
    float AgentHeight = 1.85f;
    float AgentRadius = 0.40f;
    float AgentMaxClimb = 0.45f;
    float AgentMaxSlopeDeg = 46.0f;
};

class NavMesh3D {
public:
    NavMesh3D();
    ~NavMesh3D();
    NavMesh3D(const NavMesh3D&) = delete;
    NavMesh3D& operator=(const NavMesh3D&) = delete;

    void Clear();
    bool BuildFromMesh(const std::vector<Vec3>& vertices,
                       const std::vector<uint32_t>& indices,
                       const NavMeshBakeSettings& settings = {});
    bool BuildFromScene(const Scene& scene, const Terrain* terrain = nullptr,
                        const NavMeshBakeSettings& settings = {});

    [[nodiscard]] bool IsBuilt() const noexcept;
    [[nodiscard]] std::vector<Vec3> FindPath3D(const Vec3& from, const Vec3& to) const;
    [[nodiscard]] bool FindNearestPoint(const Vec3& pos, const Vec3& extents, Vec3& outNearest) const;

    // DetourCrowd Multi-Agent Local Steering & Separation
    int AddCrowdAgent(const Vec3& pos, float maxSpeed = 4.2f, float radius = 0.4f, float height = 1.85f);
    void RemoveCrowdAgent(int agentIdx);
    bool SetCrowdAgentTarget(int agentIdx, const Vec3& target);
    void UpdateCrowd(float dt);
    [[nodiscard]] bool GetCrowdAgentPosition(int agentIdx, Vec3& outPos) const;
    [[nodiscard]] int GetActiveCrowdAgentCount() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> m_Impl;
};

} // namespace Hela
