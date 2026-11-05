#include "Navigation.h"
#include <iostream>
#include <queue>
#include <limits>

namespace Hela {

NavGrid::NavGrid(int width, int height, float cellSize, const Vec3& origin)
    : m_Width(std::max(width, 10)), m_Height(std::max(height, 10)),
      m_CellSize(std::max(cellSize, 0.1f)), m_Origin(origin),
      m_Blocked(m_Width * m_Height, 0) {
}

void NavGrid::SetBlocked(int x, int y, bool blocked) {
    if (InBounds(x, y)) {
        m_Blocked[y * m_Width + x] = blocked ? 1 : 0;
    }
}

bool NavGrid::IsBlocked(int x, int y) const {
    if (!InBounds(x, y)) return true;
    return m_Blocked[y * m_Width + x] != 0;
}

void NavGrid::Clear() {
    std::fill(m_Blocked.begin(), m_Blocked.end(), 0);
}

void NavGrid::BlockAABB(const AABB& box) {
    BlockAABB(box.min, box.max);
}

void NavGrid::BlockAABB(const Vec3& boxMin, const Vec3& boxMax) {
    int x0, y0, x1, y1;
    WorldToCell(boxMin, x0, y0);
    WorldToCell(boxMax, x1, y1);

    if (x0 > x1) std::swap(x0, x1);
    if (y0 > y1) std::swap(y0, y1);

    int startX = std::clamp(x0, 0, m_Width - 1);
    int endX   = std::clamp(x1, 0, m_Width - 1);
    int startY = std::clamp(y0, 0, m_Height - 1);
    int endY   = std::clamp(y1, 0, m_Height - 1);

    for (int y = startY; y <= endY; ++y) {
        for (int x = startX; x <= endX; ++x) {
            m_Blocked[y * m_Width + x] = 1;
        }
    }
}

void NavGrid::BlockCircle(const Vec3& center, float radius) {
    Vec3 minP = center - Vec3(radius, 0.0f, radius);
    Vec3 maxP = center + Vec3(radius, 0.0f, radius);

    int x0, y0, x1, y1;
    WorldToCell(minP, x0, y0);
    WorldToCell(maxP, x1, y1);

    int startX = std::clamp(x0, 0, m_Width - 1);
    int endX   = std::clamp(x1, 0, m_Width - 1);
    int startY = std::clamp(y0, 0, m_Height - 1);
    int endY   = std::clamp(y1, 0, m_Height - 1);

    float rSq = radius * radius;
    for (int y = startY; y <= endY; ++y) {
        for (int x = startX; x <= endX; ++x) {
            Vec3 c = CellCenter(x, y);
            float dx = c.x - center.x;
            float dz = c.z - center.z;
            if (dx * dx + dz * dz <= rSq) {
                m_Blocked[y * m_Width + x] = 1;
            }
        }
    }
}

Vec3 NavGrid::CellCenter(int x, int y) const {
    return m_Origin + Vec3((static_cast<float>(x) + 0.5f) * m_CellSize,
                           0.0f,
                           (static_cast<float>(y) + 0.5f) * m_CellSize);
}

void NavGrid::WorldToCell(const Vec3& worldPos, int& outX, int& outY) const {
    outX = static_cast<int>(std::floor((worldPos.x - m_Origin.x) / m_CellSize));
    outY = static_cast<int>(std::floor((worldPos.z - m_Origin.z) / m_CellSize));
}

bool NavGrid::InBounds(int x, int y) const noexcept {
    return x >= 0 && x < m_Width && y >= 0 && y < m_Height;
}

size_t NavGrid::GetBlockedCount() const noexcept {
    size_t count = 0;
    for (uint8_t b : m_Blocked) {
        if (b != 0) count++;
    }
    return count;
}

std::vector<Vec3> NavGrid::FindPath(const Vec3& from, const Vec3& to) const {
    int sx, sy, gx, gy;
    WorldToCell(from, sx, sy);
    WorldToCell(to, gx, gy);

    // If source is out-of-bounds or blocked, find nearest valid neighbor
    if (IsBlocked(sx, sy)) {
        bool foundStart = false;
        for (int r = 1; r <= 3 && !foundStart; ++r) {
            for (int dy = -r; dy <= r && !foundStart; ++dy) {
                for (int dx = -r; dx <= r && !foundStart; ++dx) {
                    if (!IsBlocked(sx + dx, sy + dy)) {
                        sx += dx; sy += dy;
                        foundStart = true;
                    }
                }
            }
        }
        if (!foundStart) return {};
    }

    // If goal is blocked, find nearest valid accessible cell
    if (IsBlocked(gx, gy)) {
        bool foundGoal = false;
        for (int r = 1; r <= 4 && !foundGoal; ++r) {
            for (int dy = -r; dy <= r && !foundGoal; ++dy) {
                for (int dx = -r; dx <= r && !foundGoal; ++dx) {
                    if (!IsBlocked(gx + dx, gy + dy)) {
                        gx += dx; gy += dy;
                        foundGoal = true;
                    }
                }
            }
        }
        if (!foundGoal) return {};
    }

    if (sx == gx && sy == gy) {
        return { to };
    }

    struct NodeCost {
        float F;
        int Index;
        bool operator<(const NodeCost& o) const noexcept { return F > o.F; }
    };

    size_t totalCells = static_cast<size_t>(m_Width * m_Height);
    std::vector<float> gScore(totalCells, 1e30f);
    std::vector<int> parent(totalCells, -1);
    std::priority_queue<NodeCost> openSet;

    // Octile Distance Heuristic ($L_1 + (\sqrt{2} - 2) \cdot \min$)
    auto H = [gx, gy](int x, int y) -> float {
        float dx = static_cast<float>(std::abs(x - gx));
        float dy = static_cast<float>(std::abs(y - gy));
        return (dx + dy) + (1.41421356f - 2.0f) * std::min(dx, dy);
    };

    int startIndex = sy * m_Width + sx;
    int goalIndex = gy * m_Width + gx;

    gScore[startIndex] = 0.0f;
    openSet.push({H(sx, sy), startIndex});

    static const int dx[] = { 1, -1,  0,  0,  1,  1, -1, -1 };
    static const int dy[] = { 0,  0,  1, -1,  1, -1,  1, -1 };
    static const float stepCost[] = { 1.0f, 1.0f, 1.0f, 1.0f, 1.41421356f, 1.41421356f, 1.41421356f, 1.41421356f };

    while (!openSet.empty()) {
        int cur = openSet.top().Index;
        openSet.pop();

        if (cur == goalIndex) break;

        int cx = cur % m_Width;
        int cy = cur / m_Width;

        for (int i = 0; i < 8; ++i) {
            int nx = cx + dx[i];
            int ny = cy + dy[i];

            if (IsBlocked(nx, ny)) continue;

            // Anti Corner-Cutting Rule:
            // Disallow diagonal cuts when either adjacent orthogonal neighbor is blocked
            if (i >= 4) {
                if (IsBlocked(cx + dx[i], cy) || IsBlocked(cx, cy + dy[i])) {
                    continue;
                }
            }

            float tentativeG = gScore[cur] + stepCost[i];
            int nextIndex = ny * m_Width + nx;

            if (tentativeG < gScore[nextIndex]) {
                gScore[nextIndex] = tentativeG;
                parent[nextIndex] = cur;
                float f = tentativeG + H(nx, ny);
                openSet.push({f, nextIndex});
            }
        }
    }

    if (parent[goalIndex] < 0 && goalIndex != startIndex) {
        return {}; // No valid path to target
    }

    // Reconstruct raw path from parents
    std::vector<Vec3> rawPath;
    for (int c = goalIndex; c != -1; c = parent[c]) {
        rawPath.push_back(CellCenter(c % m_Width, c / m_Width));
    }
    std::reverse(rawPath.begin(), rawPath.end());

    // Replace endpoints with exact world positions
    if (!rawPath.empty()) {
        rawPath.front() = from;
        rawPath.back() = to;
    }

    return SmoothPath(rawPath);
}

bool NavGrid::LineClear(const Vec3& a, const Vec3& b) const {
    Vec3 diff = b - a;
    float len = diff.Length();
    if (len < 1e-4f) return true;

    int steps = std::max(2, static_cast<int>(std::ceil(len / (m_CellSize * 0.45f))));
    for (int i = 0; i <= steps; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(steps);
        Vec3 p = Vec3::Lerp(a, b, t);
        int cx, cy;
        WorldToCell(p, cx, cy);
        if (IsBlocked(cx, cy)) {
            return false;
        }
    }
    return true;
}

std::vector<Vec3> NavGrid::SmoothPath(const std::vector<Vec3>& rawPath) const {
    if (rawPath.size() < 3) return rawPath;

    std::vector<Vec3> out;
    out.push_back(rawPath[0]);

    size_t i = 0;
    while (i < rawPath.size() - 1) {
        size_t j = rawPath.size() - 1;
        while (j > i + 1 && !LineClear(rawPath[i], rawPath[j])) {
            j--;
        }
        out.push_back(rawPath[j]);
        i = j;
    }
    return out;
}

// =============================================================================
// PathFollower Implementation
// =============================================================================
Vec3 PathFollower::Steer(const Vec3& currentPos, float speed, float dt, bool& outFinished, float& outDesiredYaw) {
    outFinished = IsFinished();
    if (outFinished) return currentPos;

    Vec3 target = Path[CurrentIndex];
    target.y = currentPos.y; // 2D planar navigation

    Vec3 toTarget = target - currentPos;
    float dist = toTarget.Length();

    if (dist < ArrivalRadius) {
        CurrentIndex++;
        outFinished = IsFinished();
        if (outFinished) return currentPos;

        target = Path[CurrentIndex];
        target.y = currentPos.y;
        toTarget = target - currentPos;
        dist = toTarget.Length();
    }

    if (dist < 1e-4f) return currentPos;

    Vec3 dir = toTarget.Normalized();
    outDesiredYaw = ToDegrees(std::atan2(dir.x, dir.z));

    float step = std::min(dist, speed * dt);
    return currentPos + dir * step;
}

} // namespace Hela
