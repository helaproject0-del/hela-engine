#include "Navigation.h"
#include "../Scene/Scene.h"
#include "../Renderer/Terrain.h"
#include "../Renderer/Model.h"

#include <Recast.h>
#include <DetourNavMesh.h>
#include <DetourNavMeshBuilder.h>
#include <DetourNavMeshQuery.h>
#include <DetourCrowd.h>

#include <iostream>
#include <queue>
#include <limits>
#include <cstring>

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

// =============================================================================
// NavGraph3D Implementation (3D Multi-Floor Euclidean A* Pathfinding)
// =============================================================================
uint32_t NavGraph3D::AddNode(const Vec3& pos, const std::string& tag) {
    uint32_t id = m_NextNodeID++;
    NavNode3D node;
    node.ID = id;
    node.Position = pos;
    node.Tag = tag;
    m_Nodes.push_back(std::move(node));
    return id;
}

void NavGraph3D::ConnectNodes(uint32_t nodeA, uint32_t nodeB, bool bidirectional, bool isStairs, bool isJump) {
    NavNode3D* a = nullptr;
    NavNode3D* b = nullptr;
    for (auto& n : m_Nodes) {
        if (n.ID == nodeA) a = &n;
        if (n.ID == nodeB) b = &n;
    }
    if (!a || !b) return;

    float dist = (a->Position - b->Position).Length();
    NavLink3D linkAB;
    linkAB.TargetNodeID = nodeB;
    linkAB.Cost = dist;
    linkAB.IsStairsOrRamp = isStairs;
    linkAB.IsJumpLink = isJump;
    a->Links.push_back(linkAB);

    if (bidirectional) {
        NavLink3D linkBA;
        linkBA.TargetNodeID = nodeA;
        linkBA.Cost = dist;
        linkBA.IsStairsOrRamp = isStairs;
        linkBA.IsJumpLink = isJump;
        b->Links.push_back(linkBA);
    }
}

void NavGraph3D::RemoveNode(uint32_t nodeID) {
    m_Nodes.erase(std::remove_if(m_Nodes.begin(), m_Nodes.end(), [nodeID](const NavNode3D& n) {
        return n.ID == nodeID;
    }), m_Nodes.end());
    for (auto& n : m_Nodes) {
        n.Links.erase(std::remove_if(n.Links.begin(), n.Links.end(), [nodeID](const NavLink3D& l) {
            return l.TargetNodeID == nodeID;
        }), n.Links.end());
    }
}

void NavGraph3D::Clear() {
    m_Nodes.clear();
    m_NextNodeID = 1;
}

const NavNode3D* NavGraph3D::FindNode(uint32_t id) const {
    for (const auto& n : m_Nodes) {
        if (n.ID == id) return &n;
    }
    return nullptr;
}

uint32_t NavGraph3D::FindNearestNode(const Vec3& pos, float maxDist) const {
    uint32_t bestID = 0;
    float bestDistSq = maxDist * maxDist;
    for (const auto& n : m_Nodes) {
        float dSq = (n.Position - pos).LengthSquared();
        if (dSq < bestDistSq) {
            bestDistSq = dSq;
            bestID = n.ID;
        }
    }
    return bestID;
}

std::vector<Vec3> NavGraph3D::FindPath3D(const Vec3& from, const Vec3& to) const {
    if (m_Nodes.empty()) return {from, to};

    uint32_t startID = FindNearestNode(from);
    uint32_t goalID = FindNearestNode(to);
    if (startID == 0 || goalID == 0) return {from, to};
    if (startID == goalID) return {from, to};

    struct AStarNode {
        uint32_t NodeID;
        float G;
        float F;
        bool operator>(const AStarNode& other) const { return F > other.F; }
    };

    std::priority_queue<AStarNode, std::vector<AStarNode>, std::greater<AStarNode>> openSet;
    std::unordered_map<uint32_t, float> gScore;
    std::unordered_map<uint32_t, uint32_t> cameFrom;

    const NavNode3D* goalNode = FindNode(goalID);
    if (!goalNode) return {from, to};

    auto heuristic = [&](const Vec3& p) {
        return (goalNode->Position - p).Length();
    };

    const NavNode3D* startNode = FindNode(startID);
    if (!startNode) return {from, to};

    gScore[startID] = 0.0f;
    openSet.push({startID, 0.0f, heuristic(startNode->Position)});

    bool found = false;
    while (!openSet.empty()) {
        auto current = openSet.top();
        openSet.pop();

        if (current.NodeID == goalID) {
            found = true;
            break;
        }

        if (current.G > gScore[current.NodeID]) continue;

        const NavNode3D* currNode = FindNode(current.NodeID);
        if (!currNode) continue;

        for (const auto& link : currNode->Links) {
            const NavNode3D* neighbor = FindNode(link.TargetNodeID);
            if (!neighbor) continue;

            float tentativeG = current.G + link.Cost;
            auto it = gScore.find(link.TargetNodeID);
            if (it == gScore.end() || tentativeG < it->second) {
                gScore[link.TargetNodeID] = tentativeG;
                cameFrom[link.TargetNodeID] = current.NodeID;
                float f = tentativeG + heuristic(neighbor->Position);
                openSet.push({link.TargetNodeID, tentativeG, f});
            }
        }
    }

    if (!found) return {from, to};

    std::vector<Vec3> path;
    path.push_back(to);
    uint32_t curr = goalID;
    while (curr != startID) {
        const NavNode3D* n = FindNode(curr);
        if (n) path.push_back(n->Position);
        auto it = cameFrom.find(curr);
        if (it == cameFrom.end()) break;
        curr = it->second;
    }
    const NavNode3D* s = FindNode(startID);
    if (s) path.push_back(s->Position);
    path.push_back(from);
    std::reverse(path.begin(), path.end());
    return path;
}

// =============================================================================
// NavMesh3D Implementation (Recast & Detour 3D NavMesh + DetourCrowd)
// =============================================================================
struct NavMesh3D::Impl {
    dtNavMesh* NavMesh = nullptr;
    dtNavMeshQuery* NavQuery = nullptr;
    dtCrowd* Crowd = nullptr;
    dtQueryFilter DefaultFilter{};

    Impl() = default;
    ~Impl() { Release(); }

    void Release() {
        if (Crowd) { dtFreeCrowd(Crowd); Crowd = nullptr; }
        if (NavQuery) { dtFreeNavMeshQuery(NavQuery); NavQuery = nullptr; }
        if (NavMesh) { dtFreeNavMesh(NavMesh); NavMesh = nullptr; }
    }
};

NavMesh3D::NavMesh3D() : m_Impl(std::make_unique<Impl>()) {}
NavMesh3D::~NavMesh3D() = default;

void NavMesh3D::Clear() {
    if (m_Impl) m_Impl->Release();
}

bool NavMesh3D::IsBuilt() const noexcept {
    return m_Impl && m_Impl->NavMesh != nullptr && m_Impl->NavQuery != nullptr;
}

bool NavMesh3D::BuildFromMesh(const std::vector<Vec3>& vertices,
                              const std::vector<uint32_t>& indices,
                              const NavMeshBakeSettings& settings) {
    Clear();
    if (vertices.size() < 3 || indices.size() < 3) return false;

    const int nverts = static_cast<int>(vertices.size());
    const int ntris = static_cast<int>(indices.size() / 3);
    std::vector<float> flatVerts(vertices.size() * 3);
    for (size_t i = 0; i < vertices.size(); ++i) {
        flatVerts[i * 3 + 0] = vertices[i].x;
        flatVerts[i * 3 + 1] = vertices[i].y;
        flatVerts[i * 3 + 2] = vertices[i].z;
    }
    std::vector<int> intTris;
    intTris.reserve(static_cast<size_t>(ntris) * 3);
    for (int t = 0; t < ntris; ++t) {
        const uint32_t i0 = indices[t * 3 + 0];
        const uint32_t i1 = indices[t * 3 + 1];
        const uint32_t i2 = indices[t * 3 + 2];
        if (i0 < vertices.size() && i1 < vertices.size() && i2 < vertices.size()) {
            intTris.push_back(static_cast<int>(i0));
            intTris.push_back(static_cast<int>(i1));
            intTris.push_back(static_cast<int>(i2));
        }
    }
    const int validTris = static_cast<int>(intTris.size() / 3);
    if (validTris <= 0) return false;

    rcContext ctx(false);
    rcConfig cfg{};
    cfg.cs = std::max(settings.CellSize, 0.08f);
    cfg.ch = std::max(settings.CellHeight, 0.05f);
    rcCalcBounds(flatVerts.data(), nverts, cfg.bmin, cfg.bmax);
    // Small padding guarantees edge spans don't clip along tile boundaries
    cfg.bmin[0] -= cfg.cs; cfg.bmin[1] -= cfg.ch; cfg.bmin[2] -= cfg.cs;
    cfg.bmax[0] += cfg.cs; cfg.bmax[1] += settings.AgentHeight + cfg.ch; cfg.bmax[2] += cfg.cs;

    rcCalcGridSize(cfg.bmin, cfg.bmax, cfg.cs, &cfg.width, &cfg.height);
    if (cfg.width <= 0 || cfg.height <= 0) return false;

    cfg.walkableSlopeAngle = std::clamp(settings.AgentMaxSlopeDeg, 1.0f, 89.0f);
    cfg.walkableHeight = std::max(3, static_cast<int>(std::ceil(settings.AgentHeight / cfg.ch)));
    cfg.walkableClimb = std::max(0, static_cast<int>(std::floor(settings.AgentMaxClimb / cfg.ch)));
    cfg.walkableRadius = std::max(0, static_cast<int>(std::ceil(settings.AgentRadius / cfg.cs)));
    cfg.maxEdgeLen = static_cast<int>(12.0f / cfg.cs);
    cfg.maxSimplificationError = 1.3f;
    cfg.minRegionArea = 4;
    cfg.mergeRegionArea = 16;
    cfg.maxVertsPerPoly = 6;
    cfg.detailSampleDist = 6.0f * cfg.cs;
    cfg.detailSampleMaxError = cfg.ch;

    rcHeightfield* solid = rcAllocHeightfield();
    rcCompactHeightfield* chf = nullptr;
    rcContourSet* cset = nullptr;
    rcPolyMesh* pmesh = nullptr;
    rcPolyMeshDetail* dmesh = nullptr;

    auto cleanupRecast = [&]() {
        if (dmesh) { rcFreePolyMeshDetail(dmesh); dmesh = nullptr; }
        if (pmesh) { rcFreePolyMesh(pmesh); pmesh = nullptr; }
        if (cset)  { rcFreeContourSet(cset); cset = nullptr; }
        if (chf)   { rcFreeCompactHeightfield(chf); chf = nullptr; }
        if (solid) { rcFreeHeightField(solid); solid = nullptr; }
    };

    if (!solid || !rcCreateHeightfield(&ctx, *solid, cfg.width, cfg.height, cfg.bmin, cfg.bmax, cfg.cs, cfg.ch)) {
        cleanupRecast();
        return false;
    }

    std::vector<unsigned char> triAreas(validTris, 0);
    rcMarkWalkableTriangles(&ctx, cfg.walkableSlopeAngle, flatVerts.data(), nverts, intTris.data(), validTris, triAreas.data());
    if (!rcRasterizeTriangles(&ctx, flatVerts.data(), nverts, intTris.data(), triAreas.data(), validTris, *solid, cfg.walkableClimb)) {
        cleanupRecast();
        return false;
    }

    rcFilterLowHangingWalkableObstacles(&ctx, cfg.walkableClimb, *solid);
    rcFilterLedgeSpans(&ctx, cfg.walkableHeight, cfg.walkableClimb, *solid);
    rcFilterWalkableLowHeightSpans(&ctx, cfg.walkableHeight, *solid);

    chf = rcAllocCompactHeightfield();
    if (!chf || !rcBuildCompactHeightfield(&ctx, cfg.walkableHeight, cfg.walkableClimb, *solid, *chf)) {
        cleanupRecast();
        return false;
    }
    rcFreeHeightField(solid);
    solid = nullptr;

    if (!rcErodeWalkableArea(&ctx, cfg.walkableRadius, *chf) ||
        !rcBuildDistanceField(&ctx, *chf) ||
        !rcBuildRegions(&ctx, *chf, 0, cfg.minRegionArea, cfg.mergeRegionArea)) {
        cleanupRecast();
        return false;
    }

    cset = rcAllocContourSet();
    if (!cset || !rcBuildContours(&ctx, *chf, cfg.maxSimplificationError, cfg.maxEdgeLen, *cset)) {
        cleanupRecast();
        return false;
    }

    pmesh = rcAllocPolyMesh();
    if (!pmesh || !rcBuildPolyMesh(&ctx, *cset, cfg.maxVertsPerPoly, *pmesh)) {
        cleanupRecast();
        return false;
    }

    dmesh = rcAllocPolyMeshDetail();
    if (!dmesh || !rcBuildPolyMeshDetail(&ctx, *pmesh, *chf, cfg.detailSampleDist, cfg.detailSampleMaxError, *dmesh)) {
        cleanupRecast();
        return false;
    }
    rcFreeCompactHeightfield(chf); chf = nullptr;
    rcFreeContourSet(cset); cset = nullptr;

    if (pmesh->npolys <= 0) {
        cleanupRecast();
        return false;
    }

    for (int i = 0; i < pmesh->npolys; ++i) {
        if (pmesh->areas[i] == RC_WALKABLE_AREA) {
            pmesh->flags[i] = 1;
        }
    }

    dtNavMeshCreateParams params{};
    params.verts = pmesh->verts;
    params.vertCount = pmesh->nverts;
    params.polys = pmesh->polys;
    params.polyAreas = pmesh->areas;
    params.polyFlags = pmesh->flags;
    params.polyCount = pmesh->npolys;
    params.nvp = pmesh->nvp;
    params.detailMeshes = dmesh->meshes;
    params.detailVerts = dmesh->verts;
    params.detailVertsCount = dmesh->nverts;
    params.detailTris = dmesh->tris;
    params.detailTriCount = dmesh->ntris;
    params.walkableHeight = settings.AgentHeight;
    params.walkableRadius = settings.AgentRadius;
    params.walkableClimb = settings.AgentMaxClimb;
    rcVcopy(params.bmin, pmesh->bmin);
    rcVcopy(params.bmax, pmesh->bmax);
    params.cs = cfg.cs;
    params.ch = cfg.ch;
    params.buildBvTree = true;

    unsigned char* navData = nullptr;
    int navDataSize = 0;
    if (!dtCreateNavMeshData(&params, &navData, &navDataSize)) {
        cleanupRecast();
        return false;
    }
    cleanupRecast();

    m_Impl->NavMesh = dtAllocNavMesh();
    if (!m_Impl->NavMesh || dtStatusFailed(m_Impl->NavMesh->init(navData, navDataSize, DT_TILE_FREE_DATA))) {
        dtFree(navData);
        Clear();
        return false;
    }

    m_Impl->NavQuery = dtAllocNavMeshQuery();
    if (!m_Impl->NavQuery || dtStatusFailed(m_Impl->NavQuery->init(m_Impl->NavMesh, 2048))) {
        Clear();
        return false;
    }

    m_Impl->Crowd = dtAllocCrowd();
    if (m_Impl->Crowd) {
        if (!m_Impl->Crowd->init(64, std::max(settings.AgentRadius, 0.45f), m_Impl->NavMesh)) {
            dtFreeCrowd(m_Impl->Crowd);
            m_Impl->Crowd = nullptr;
        } else {
            dtObstacleAvoidanceParams ap{};
            ap.velBias = 0.4f;
            ap.weightDesVel = 2.0f;
            ap.weightCurVel = 0.75f;
            ap.weightSide = 0.75f;
            ap.weightToi = 2.5f;
            ap.horizTime = 2.5f;
            ap.gridSize = 33;
            ap.adaptiveDivs = 7;
            ap.adaptiveRings = 2;
            ap.adaptiveDepth = 5;
            m_Impl->Crowd->setObstacleAvoidanceParams(0, &ap);
        }
    }
    return true;
}

bool NavMesh3D::BuildFromScene(const Scene& scene, const Terrain* terrain, const NavMeshBakeSettings& settings) {
    std::vector<Vec3> verts;
    std::vector<uint32_t> indices;

    auto appendBox = [&](const Mat4& worldXform, const Vec3& halfExtents) {
        const uint32_t base = static_cast<uint32_t>(verts.size());
        const Vec3 corners[8] = {
            {-halfExtents.x, -halfExtents.y, -halfExtents.z},
            { halfExtents.x, -halfExtents.y, -halfExtents.z},
            { halfExtents.x,  halfExtents.y, -halfExtents.z},
            {-halfExtents.x,  halfExtents.y, -halfExtents.z},
            {-halfExtents.x, -halfExtents.y,  halfExtents.z},
            { halfExtents.x, -halfExtents.y,  halfExtents.z},
            { halfExtents.x,  halfExtents.y,  halfExtents.z},
            {-halfExtents.x,  halfExtents.y,  halfExtents.z}
        };
        for (const auto& c : corners) {
            verts.push_back(worldXform.TransformPoint(c));
        }
        static const uint32_t boxIdx[36] = {
            0,2,1, 0,3,2,  4,5,6, 4,6,7,
            0,1,5, 0,5,4,  2,3,7, 2,7,6,
            0,4,7, 0,7,3,  1,2,6, 1,6,5
        };
        for (uint32_t idx : boxIdx) indices.push_back(base + idx);
    };

    if (terrain && terrain->IsInitialized()) {
        const float w = terrain->GetWorldWidth();
        const float d = terrain->GetWorldDepth();
        const Vec3 origin = terrain->GetWorldPosition();
        const int steps = 48;
        const uint32_t base = static_cast<uint32_t>(verts.size());
        for (int z = 0; z <= steps; ++z) {
            const float fz = static_cast<float>(z) / static_cast<float>(steps);
            const float wz = origin.z + (fz - 0.5f) * d;
            for (int x = 0; x <= steps; ++x) {
                const float fx = static_cast<float>(x) / static_cast<float>(steps);
                const float wx = origin.x + (fx - 0.5f) * w;
                verts.push_back({ wx, terrain->GetHeightAt(wx, wz), wz });
            }
        }
        for (int z = 0; z < steps; ++z) {
            for (int x = 0; x < steps; ++x) {
                const uint32_t i0 = base + static_cast<uint32_t>(z * (steps + 1) + x);
                const uint32_t i1 = i0 + 1;
                const uint32_t i2 = i0 + static_cast<uint32_t>(steps + 1);
                const uint32_t i3 = i2 + 1;
                indices.push_back(i0); indices.push_back(i2); indices.push_back(i1);
                indices.push_back(i1); indices.push_back(i2); indices.push_back(i3);
            }
        }
    }

    for (const auto& ent : scene.GetEntities()) {
        if (!ent.Tag.Active) continue;
        const Mat4 world = scene.GetWorldTransform(ent.ID);
        if (ent.HasMesh) {
            if (!ent.Mesh.ModelPath.empty()) {
                auto mdl = ModelManager::GetOrLoadModel(ent.Mesh.ModelPath);
                if (mdl && !mdl->GetSubmeshes().empty()) {
                    for (const auto& sub : mdl->GetSubmeshes()) {
                        if (sub.CollisionPositions.empty() || sub.CollisionIndices.empty()) continue;
                        const uint32_t base = static_cast<uint32_t>(verts.size());
                        verts.reserve(verts.size() + sub.CollisionPositions.size());
                        for (const auto& lp : sub.CollisionPositions) {
                            verts.push_back(world.TransformPoint(lp));
                        }
                        for (uint32_t idx : sub.CollisionIndices) {
                            indices.push_back(base + idx);
                        }
                    }
                    continue;
                }
            }
            appendBox(world, {0.5f, 0.5f, 0.5f});
        } else if (ent.HasRigidBody && !ent.RigidBody.IsDynamic && !ent.RigidBody.IsTrigger) {
            appendBox(world, ent.RigidBody.BoxExtents);
        }
    }

    return BuildFromMesh(verts, indices, settings);
}

bool NavMesh3D::FindNearestPoint(const Vec3& pos, const Vec3& extents, Vec3& outNearest) const {
    if (!IsBuilt()) return false;
    const float p[3] = { pos.x, pos.y, pos.z };
    const float ext[3] = { extents.x, extents.y, extents.z };
    dtPolyRef ref = 0;
    float nearest[3]{};
    if (dtStatusFailed(m_Impl->NavQuery->findNearestPoly(p, ext, &m_Impl->DefaultFilter, &ref, nearest)) || ref == 0) {
        return false;
    }
    outNearest = { nearest[0], nearest[1], nearest[2] };
    return true;
}

std::vector<Vec3> NavMesh3D::FindPath3D(const Vec3& from, const Vec3& to) const {
    std::vector<Vec3> outPath;
    if (!IsBuilt()) return outPath;

    const float ext[3] = { 2.5f, 6.0f, 2.5f };
    const float sPos[3] = { from.x, from.y, from.z };
    const float ePos[3] = { to.x, to.y, to.z };
    dtPolyRef startRef = 0, endRef = 0;
    float nearestStart[3]{}, nearestEnd[3]{};

    if (dtStatusFailed(m_Impl->NavQuery->findNearestPoly(sPos, ext, &m_Impl->DefaultFilter, &startRef, nearestStart)) || startRef == 0) {
        return outPath;
    }
    if (dtStatusFailed(m_Impl->NavQuery->findNearestPoly(ePos, ext, &m_Impl->DefaultFilter, &endRef, nearestEnd)) || endRef == 0) {
        return outPath;
    }

    static constexpr int MAX_POLYS = 256;
    dtPolyRef polys[MAX_POLYS]{};
    int npolys = 0;
    if (dtStatusFailed(m_Impl->NavQuery->findPath(startRef, endRef, nearestStart, nearestEnd, &m_Impl->DefaultFilter, polys, &npolys, MAX_POLYS)) || npolys <= 0) {
        return outPath;
    }

    float actualEnd[3] = { nearestEnd[0], nearestEnd[1], nearestEnd[2] };
    if (polys[npolys - 1] != endRef) {
        m_Impl->NavQuery->closestPointOnPoly(polys[npolys - 1], nearestEnd, actualEnd, nullptr);
    }

    float straight[MAX_POLYS * 3]{};
    unsigned char straightFlags[MAX_POLYS]{};
    dtPolyRef straightPolys[MAX_POLYS]{};
    int nstraight = 0;
    if (dtStatusSucceed(m_Impl->NavQuery->findStraightPath(
            nearestStart, actualEnd, polys, npolys,
            straight, straightFlags, straightPolys, &nstraight, MAX_POLYS))) {
        outPath.reserve(static_cast<size_t>(nstraight));
        for (int i = 0; i < nstraight; ++i) {
            outPath.emplace_back(straight[i * 3 + 0], straight[i * 3 + 1], straight[i * 3 + 2]);
        }
    }
    return outPath;
}

int NavMesh3D::AddCrowdAgent(const Vec3& pos, float maxSpeed, float radius, float height) {
    if (!m_Impl || !m_Impl->Crowd) return -1;
    dtCrowdAgentParams ap{};
    ap.radius = std::max(radius, 0.2f);
    ap.height = std::max(height, 0.5f);
    ap.maxAcceleration = std::max(maxSpeed * 3.0f, 8.0f);
    ap.maxSpeed = std::max(maxSpeed, 0.5f);
    ap.collisionQueryRange = ap.radius * 8.0f;
    ap.pathOptimizationRange = ap.radius * 30.0f;
    ap.updateFlags = DT_CROWD_ANTICIPATE_TURNS | DT_CROWD_OPTIMIZE_VIS |
                     DT_CROWD_OPTIMIZE_TOPO | DT_CROWD_OBSTACLE_AVOIDANCE | DT_CROWD_SEPARATION;
    ap.obstacleAvoidanceType = 0;
    ap.separationWeight = 2.0f;
    const float p[3] = { pos.x, pos.y, pos.z };
    return m_Impl->Crowd->addAgent(p, &ap);
}

void NavMesh3D::RemoveCrowdAgent(int agentIdx) {
    if (m_Impl && m_Impl->Crowd && agentIdx >= 0) {
        m_Impl->Crowd->removeAgent(agentIdx);
    }
}

bool NavMesh3D::SetCrowdAgentTarget(int agentIdx, const Vec3& target) {
    if (!IsBuilt() || !m_Impl->Crowd || agentIdx < 0) return false;
    const float ext[3] = { 2.5f, 6.0f, 2.5f };
    const float tPos[3] = { target.x, target.y, target.z };
    dtPolyRef ref = 0;
    float nearest[3]{};
    if (dtStatusFailed(m_Impl->NavQuery->findNearestPoly(tPos, ext, &m_Impl->DefaultFilter, &ref, nearest)) || ref == 0) {
        return false;
    }
    return m_Impl->Crowd->requestMoveTarget(agentIdx, ref, nearest);
}

void NavMesh3D::UpdateCrowd(float dt) {
    if (m_Impl && m_Impl->Crowd && dt > 0.0f) {
        m_Impl->Crowd->update(dt, nullptr);
    }
}

bool NavMesh3D::GetCrowdAgentPosition(int agentIdx, Vec3& outPos) const {
    if (!m_Impl || !m_Impl->Crowd || agentIdx < 0 || agentIdx >= m_Impl->Crowd->getAgentCount()) return false;
    const dtCrowdAgent* ag = m_Impl->Crowd->getAgent(agentIdx);
    if (!ag || !ag->active) return false;
    outPos = { ag->npos[0], ag->npos[1], ag->npos[2] };
    return true;
}

int NavMesh3D::GetActiveCrowdAgentCount() const noexcept {
    if (!m_Impl || !m_Impl->Crowd) return 0;
    std::vector<dtCrowdAgent*> active(static_cast<size_t>(m_Impl->Crowd->getAgentCount()), nullptr);
    return m_Impl->Crowd->getActiveAgents(active.data(), static_cast<int>(active.size()));
}

} // namespace Hela
