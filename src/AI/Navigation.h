#pragma once

#include <vector>
#include <queue>
#include <cstdint>
#include <algorithm>
#include <cmath>
#include "../Math/HelaMath.h"

namespace Hela {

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

} // namespace Hela
