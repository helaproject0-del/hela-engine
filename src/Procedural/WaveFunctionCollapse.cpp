#include "WaveFunctionCollapse.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <limits>
#include <queue>
#include <random>
#include "../Scene/Scene.h"
#include "../Renderer/Renderer.h"
#include "../Renderer/Terrain.h"
#include "../Renderer/Foliage.h"

namespace Hela {

namespace {

// Socket vocabulary (symmetric socket IDs match themselves; explicit pairs handled in SocketsCompatible)
constexpr int SOCK_AIR          = 0; // Empty open air above yards/roads/roofs
constexpr int SOCK_OPEN         = 1; // Outdoor yard / courtyard horizontal boundary
constexpr int SOCK_ROAD         = 2; // Outdoor road / cobblestone lane connection
constexpr int SOCK_BLDG_BODY    = 3; // Vertical building stack connection (ground -> upper/roof)
constexpr int SOCK_TOWER_BODY   = 4; // Vertical watchtower stack connection
constexpr int SOCK_CORR_OPEN    = 5; // Indoor corridor / room open doorway passage
constexpr int SOCK_CORR_WALL    = 6; // Indoor solid bulkhead wall
constexpr int SOCK_GROUND_BASE  = 7; // Bottom of ground-floor tiles

inline WfcSockets RotateSocketsY90(const WfcSockets& s) noexcept {
    // Matches TransformComponent Rotation.y = -90 deg * rot90:
    // local +X -> world +Z, local +Z -> world -X, local -X -> world -Z, local -Z -> world +X
    WfcSockets out = s;
    out.PosX = s.NegZ;
    out.NegX = s.PosZ;
    out.PosZ = s.PosX;
    out.NegZ = s.NegX;
    return out;
}

inline Vec3 RotateLocalOffset90(const Vec3& local, int rot90) noexcept {
    const int r = ((rot90 % 4) + 4) % 4;
    switch (r) {
        case 1: return Vec3(-local.z, local.y,  local.x);
        case 2: return Vec3(-local.x, local.y, -local.z);
        case 3: return Vec3( local.z, local.y, -local.x);
        default: return local;
    }
}

inline bool SameSockets(const WfcSockets& a, const WfcSockets& b) noexcept {
    return a.PosX == b.PosX && a.NegX == b.NegX &&
           a.PosZ == b.PosZ && a.NegZ == b.NegZ &&
           a.PosY == b.PosY && a.NegY == b.NegY;
}

inline int PopCount64(uint64_t x) noexcept {
    int c = 0;
    while (x != 0u) {
        x &= (x - 1u);
        ++c;
    }
    return c;
}

inline int FirstBitIndex64(uint64_t x) noexcept {
    for (int i = 0; i < 64; ++i) {
        if ((x & (1ull << i)) != 0u) return i;
    }
    return -1;
}

inline std::string ToLowerStr(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

struct KitMaterials {
    std::string RoadMat;
    std::string PlazaMat;
    std::string WallMat;
    std::string TrimMat;
    std::string RoofMat;
    std::string FloorMat;
    Vec3 LightColor;
    float LightIntensity = 5.5f;
    float LightRadius = 11.5f;
};

KitMaterials GetKitMaterials(WfcKitType kit) {
    KitMaterials m{};
    auto pickExisting = [](const char* primary, const char* fallback) -> std::string {
        if (std::filesystem::exists(primary)) return primary;
        if (std::filesystem::exists(fallback)) return fallback;
        return "assets/materials/cobblestone.hela_mat";
    };

    switch (kit) {
        case WfcKitType::AbandonedOutpost:
            m.RoadMat  = pickExisting("assets/materials/horror_wet_cobble.hela_mat", "assets/materials/cobblestone.hela_mat");
            m.PlazaMat = pickExisting("assets/materials/ue5_slate_deck.hela_mat", "assets/materials/cobblestone.hela_mat");
            m.WallMat  = pickExisting("assets/materials/horror_mossy_brick.hela_mat", "assets/materials/bw_cellar_brick.hela_mat");
            m.TrimMat  = pickExisting("assets/materials/horror_mossy_stone.hela_mat", "assets/materials/ue5_arch_concrete.hela_mat");
            m.RoofMat  = pickExisting("assets/materials/bw_cellar_concrete.hela_mat", "assets/materials/ue5_arch_concrete.hela_mat");
            m.FloorMat = pickExisting("assets/materials/bw_damaged_floor.hela_mat", "assets/materials/cobblestone.hela_mat");
            m.LightColor = {1.0f, 0.72f, 0.36f};
            m.LightIntensity = 6.2f;
            m.LightRadius = 13.0f;
            break;
        case WfcKitType::UpcountryHamlet:
            m.RoadMat  = pickExisting("assets/materials/meedumgala_wet_gravel.hela_mat", "assets/materials/cobblestone.hela_mat");
            m.PlazaMat = pickExisting("assets/materials/cobblestone.hela_mat", "assets/materials/horror_wet_cobble.hela_mat");
            m.WallMat  = pickExisting("assets/materials/bw_aged_plaster.hela_mat", "assets/materials/horror_wet_plaster.hela_mat");
            m.TrimMat  = pickExisting("assets/materials/horror_mossy_stone.hela_mat", "assets/materials/cobblestone.hela_mat");
            m.RoofMat  = pickExisting("assets/materials/bw_dark_wood.hela_mat", "assets/materials/teak_wood.hela_mat");
            m.FloorMat = pickExisting("assets/materials/bw_wood_floor.hela_mat", "assets/materials/teak_wood.hela_mat");
            m.LightColor = {1.0f, 0.78f, 0.42f};
            m.LightIntensity = 5.4f;
            m.LightRadius = 12.0f;
            break;
        case WfcKitType::ColonialFort:
            m.RoadMat  = pickExisting("assets/materials/cobblestone.hela_mat", "assets/materials/horror_wet_cobble.hela_mat");
            m.PlazaMat = pickExisting("assets/materials/horror_wet_cobble.hela_mat", "assets/materials/cobblestone.hela_mat");
            m.WallMat  = pickExisting("assets/materials/horror_mossy_stone.hela_mat", "assets/materials/bw_cellar_brick.hela_mat");
            m.TrimMat  = pickExisting("assets/materials/horror_dark_rock.hela_mat", "assets/materials/cobblestone.hela_mat");
            m.RoofMat  = pickExisting("assets/materials/bw_ceiling_planks.hela_mat", "assets/materials/teak_wood.hela_mat");
            m.FloorMat = pickExisting("assets/materials/cobblestone.hela_mat", "assets/materials/bw_wood_floor.hela_mat");
            m.LightColor = {1.0f, 0.62f, 0.24f};
            m.LightIntensity = 6.8f;
            m.LightRadius = 13.5f;
            break;
        case WfcKitType::HorrorCorridorDungeon:
        default:
            m.RoadMat  = pickExisting("assets/materials/xl_deck_grate.hela_mat", "assets/materials/ue5_slate_deck.hela_mat");
            m.PlazaMat = pickExisting("assets/materials/xl_wet_coolant_floor.hela_mat", "assets/materials/ue5_slate_deck.hela_mat");
            m.WallMat  = pickExisting("assets/materials/xl_lab_wall.hela_mat", "assets/materials/ue5_arch_concrete.hela_mat");
            m.TrimMat  = pickExisting("assets/materials/xl_bulkhead_rib.hela_mat", "assets/materials/ue5_brushed_steel.hela_mat");
            m.RoofMat  = pickExisting("assets/materials/xl_bulkhead_steel.hela_mat", "assets/materials/ue5_brushed_steel.hela_mat");
            m.FloorMat = pickExisting("assets/materials/xl_deck_grate.hela_mat", "assets/materials/ue5_slate_deck.hela_mat");
            m.LightColor = {1.0f, 0.34f, 0.16f}; // Moody industrial horror amber-red
            m.LightIntensity = 6.5f;
            m.LightRadius = 11.0f;
            break;
    }
    return m;
}

void SpawnBoxPart(Scene& scene, const std::string& name, const Vec3& center, const Vec3& scale,
                  float yawDeg, const std::string& matPath, bool triplanar, float triScale,
                  bool withCollider, const Vec3& baseColor = {1.0f, 1.0f, 1.0f}, float emissive = 0.0f) {
    Entity e = scene.CreateEntity("[WFC] " + name);
    e.GetTransform().Position = center;
    e.GetTransform().Rotation = Vec3(0.0f, yawDeg, 0.0f);
    e.GetTransform().Scale = scale;
    MeshComponent mc(MeshShape::Cube, matPath, triplanar, triScale);
    mc.BaseColor = baseColor;
    mc.Emissive = emissive;
    mc.CastsShadow = true;
    e.AddMesh(mc);
    if (withCollider) {
        e.AddCollider(ColliderComponent(ColliderType::Box, scale, Vec3(0.0f, 0.0f, 0.0f), false));
    }
}

void SpawnPropModel(Scene& scene, const std::string& name, const std::string& gltfPath,
                    const Vec3& pos, float yawDeg, float scale, bool withCollider = false,
                    const Vec3& colSize = {0.8f, 1.0f, 0.8f}) {
    if (!std::filesystem::exists(gltfPath)) return;
    Entity e = scene.CreateEntity("[WFC] " + name);
    e.GetTransform().Position = pos;
    e.GetTransform().Rotation = Vec3(0.0f, yawDeg, 0.0f);
    e.GetTransform().Scale = Vec3(scale, scale, scale);
    MeshComponent mc(gltfPath, PBRMaterialType::FloorCobblestone);
    mc.CastsShadow = true;
    e.AddMesh(mc);
    if (withCollider) {
        e.AddCollider(ColliderComponent(ColliderType::Box, colSize, Vec3(0.0f, colSize.y * 0.5f, 0.0f), false));
    }
}

} // namespace

bool WaveFunctionCollapse::SocketsCompatible(int sockA, int sockB) noexcept {
    return sockA == sockB;
}

std::vector<WfcTileDef> WaveFunctionCollapse::BuildKitVariants(WfcKitType kit) {
    std::vector<WfcTileDef> baseTiles;
    int nextBaseId = 0;

    auto addBase = [&](const char* name, WfcTileKind kind, WfcSockets socks, float weight,
                       bool walkable, bool ground, bool upper, bool perim = true) {
        WfcTileDef t{};
        t.Name = name;
        t.Kind = kind;
        t.BaseTileId = nextBaseId++;
        t.Rotation90 = 0;
        t.Sockets = socks;
        t.Weight = weight;
        t.Walkable = walkable;
        t.AllowGroundFloor = ground;
        t.AllowUpperFloor = upper;
        t.AllowPerimeter = perim;
        baseTiles.push_back(t);
    };

    if (kit == WfcKitType::HorrorCorridorDungeon) {
        // Sealed playable interior facility (all horizontal connections strictly match OPEN<->OPEN and WALL<->WALL)
        addBase("WallSolid",        WfcTileKind::WallSolid,         {SOCK_CORR_WALL, SOCK_CORR_WALL, SOCK_CORR_WALL, SOCK_CORR_WALL, SOCK_AIR, SOCK_GROUND_BASE}, 1.3f, false, true,  false, true);
        addBase("CorridorStraight", WfcTileKind::CorridorStraight,  {SOCK_CORR_WALL, SOCK_CORR_WALL, SOCK_CORR_OPEN, SOCK_CORR_OPEN, SOCK_AIR, SOCK_GROUND_BASE}, 3.2f, true,  true,  false, false);
        addBase("CorridorCorner",   WfcTileKind::CorridorCorner,    {SOCK_CORR_OPEN, SOCK_CORR_WALL, SOCK_CORR_OPEN, SOCK_CORR_WALL, SOCK_AIR, SOCK_GROUND_BASE}, 2.2f, true,  true,  false, false);
        addBase("CorridorTJunc",    WfcTileKind::CorridorTJunction, {SOCK_CORR_OPEN, SOCK_CORR_OPEN, SOCK_CORR_OPEN, SOCK_CORR_WALL, SOCK_AIR, SOCK_GROUND_BASE}, 1.8f, true,  true,  false, false);
        addBase("CorridorCross",    WfcTileKind::CorridorCross,     {SOCK_CORR_OPEN, SOCK_CORR_OPEN, SOCK_CORR_OPEN, SOCK_CORR_OPEN, SOCK_AIR, SOCK_GROUND_BASE}, 1.2f, true,  true,  false, false);
        addBase("RoomHub",          WfcTileKind::RoomHub,           {SOCK_CORR_OPEN, SOCK_CORR_OPEN, SOCK_CORR_OPEN, SOCK_CORR_OPEN, SOCK_AIR, SOCK_GROUND_BASE}, 1.1f, true,  true,  false, false);
        addBase("UpperAir",         WfcTileKind::Air,               {SOCK_AIR,       SOCK_AIR,       SOCK_AIR,       SOCK_AIR,       SOCK_AIR, SOCK_AIR},         1.0f, false, false, true,  true);
    } else {
        // Outdoor multi-story settlement / fort / hamlet kits with balanced streets, plazas, yards & buildings
        const float bldgWeight  = (kit == WfcKitType::ColonialFort) ? 2.1f : 1.55f;
        const float towerWeight = (kit == WfcKitType::ColonialFort) ? 0.95f : 0.45f;
        const float yardWeight  = (kit == WfcKitType::UpcountryHamlet) ? 2.8f : 2.1f;

        // Ground floor tiles
        addBase("OpenYard",       WfcTileKind::OpenYard,       {SOCK_OPEN, SOCK_OPEN, SOCK_OPEN, SOCK_OPEN, SOCK_AIR,        SOCK_GROUND_BASE}, yardWeight,  true,  true,  false, true);
        addBase("Plaza",          WfcTileKind::Plaza,          {SOCK_OPEN, SOCK_OPEN, SOCK_OPEN, SOCK_OPEN, SOCK_AIR,        SOCK_GROUND_BASE}, 1.55f,       true,  true,  false, true);
        addBase("RoadStraight",   WfcTileKind::RoadStraight,   {SOCK_OPEN, SOCK_OPEN, SOCK_ROAD, SOCK_ROAD, SOCK_AIR,        SOCK_GROUND_BASE}, 2.8f,        true,  true,  false, true);
        addBase("RoadCorner",     WfcTileKind::RoadCorner,     {SOCK_ROAD, SOCK_OPEN, SOCK_ROAD, SOCK_OPEN, SOCK_AIR,        SOCK_GROUND_BASE}, 2.1f,        true,  true,  false, true);
        addBase("RoadTJunc",      WfcTileKind::RoadTJunction,  {SOCK_ROAD, SOCK_ROAD, SOCK_ROAD, SOCK_OPEN, SOCK_AIR,        SOCK_GROUND_BASE}, 1.8f,        true,  true,  false, true);
        addBase("RoadCross",      WfcTileKind::RoadCross,      {SOCK_ROAD, SOCK_ROAD, SOCK_ROAD, SOCK_ROAD, SOCK_AIR,        SOCK_GROUND_BASE}, 1.2f,        true,  true,  false, false);
        addBase("BuildingGround", WfcTileKind::BuildingFloor,  {SOCK_OPEN, SOCK_OPEN, SOCK_OPEN, SOCK_OPEN, SOCK_BLDG_BODY,  SOCK_GROUND_BASE}, bldgWeight,  false, true,  false, true);
        addBase("BuildingRoad",   WfcTileKind::BuildingFloor,  {SOCK_OPEN, SOCK_OPEN, SOCK_ROAD, SOCK_OPEN, SOCK_BLDG_BODY,  SOCK_GROUND_BASE}, bldgWeight * 0.55f, false, true, false, false);
        addBase("WatchtowerBase", WfcTileKind::WatchtowerBase, {SOCK_OPEN, SOCK_OPEN, SOCK_OPEN, SOCK_OPEN, SOCK_TOWER_BODY, SOCK_GROUND_BASE}, towerWeight, false, true,  false, true);

        // Upper floor tiles (y >= 1)
        addBase("UpperAir",       WfcTileKind::Air,            {SOCK_AIR,  SOCK_AIR,  SOCK_AIR,  SOCK_AIR,  SOCK_AIR,        SOCK_AIR},         2.5f,        false, false, true,  true);
        addBase("BuildingUpper",  WfcTileKind::BuildingUpper,  {SOCK_AIR,  SOCK_AIR,  SOCK_AIR,  SOCK_AIR,  SOCK_BLDG_BODY,  SOCK_BLDG_BODY},   0.95f,       false, false, true,  true);
        addBase("RoofCap",        WfcTileKind::RoofCap,        {SOCK_AIR,  SOCK_AIR,  SOCK_AIR,  SOCK_AIR,  SOCK_AIR,        SOCK_BLDG_BODY},   2.6f,        false, false, true,  true);
        addBase("WatchtowerTop",  WfcTileKind::WatchtowerTop,  {SOCK_AIR,  SOCK_AIR,  SOCK_AIR,  SOCK_AIR,  SOCK_AIR,        SOCK_TOWER_BODY},  2.0f,        false, false, true,  true);
    }

    // Expand unique 90-degree Y-rotations (normalizing weight across rotations so symmetric & asymmetric families stay balanced!)
    std::vector<WfcTileDef> variants;
    for (const auto& base : baseTiles) {
        WfcSockets curSocks = base.Sockets;
        std::vector<WfcTileDef> family;
        for (int r = 0; r < 4; ++r) {
            bool duplicate = false;
            for (const auto& prev : family) {
                if (SameSockets(prev.Sockets, curSocks)) {
                    duplicate = true;
                    break;
                }
            }
            if (!duplicate) {
                WfcTileDef v = base;
                v.Rotation90 = r;
                v.Sockets = curSocks;
                family.push_back(v);
            }
            curSocks = RotateSocketsY90(curSocks);
        }
        const float normW = base.Weight / static_cast<float>(std::max<size_t>(family.size(), 1));
        for (auto& v : family) {
            if (variants.size() < 64) {
                v.Weight = normW;
                variants.push_back(v);
            }
        }
    }

    return variants;
}

WfcSolveResult WaveFunctionCollapse::Solve(const WfcConfig& cfgIn) {
    WfcSolveResult out{};
    WfcConfig cfg = cfgIn;
    const int minDim = (cfg.Kit == WfcKitType::HorrorCorridorDungeon) ? 5 : 3;
    cfg.Width  = std::clamp(cfg.Width, minDim, 20);
    cfg.Depth  = std::clamp(cfg.Depth, minDim, 20);
    cfg.Floors = (cfg.Kit == WfcKitType::HorrorCorridorDungeon) ? 1 : std::clamp(cfg.Floors, 1, 3);
    cfg.MaxAttempts = std::clamp(cfg.MaxAttempts, 1, 64);

    out.Width = cfg.Width;
    out.Depth = cfg.Depth;
    out.Floors = cfg.Floors;
    out.Variants = BuildKitVariants(cfg.Kit);

    const int numVars = static_cast<int>(out.Variants.size());
    if (numVars == 0 || numVars > 64) {
        out.Summary = "WFC kit variant table empty or exceeded 64-bit mask limit.";
        return out;
    }

    // Precompute compatibility bitmasks for all 6 directions: 0=+X, 1=-X, 2=+Z, 3=-Z, 4=+Y, 5=-Y
    std::vector<std::array<uint64_t, 6>> compat(static_cast<size_t>(numVars));
    for (int a = 0; a < numVars; ++a) {
        const auto& sa = out.Variants[a].Sockets;
        for (int d = 0; d < 6; ++d) compat[a][d] = 0ull;
        for (int b = 0; b < numVars; ++b) {
            const auto& sb = out.Variants[b].Sockets;
            if (SocketsCompatible(sa.PosX, sb.NegX)) compat[a][0] |= (1ull << b);
            if (SocketsCompatible(sa.NegX, sb.PosX)) compat[a][1] |= (1ull << b);
            if (SocketsCompatible(sa.PosZ, sb.NegZ)) compat[a][2] |= (1ull << b);
            if (SocketsCompatible(sa.NegZ, sb.PosZ)) compat[a][3] |= (1ull << b);
            if (SocketsCompatible(sa.PosY, sb.NegY)) compat[a][4] |= (1ull << b);
            if (SocketsCompatible(sa.NegY, sb.PosY)) compat[a][5] |= (1ull << b);
        }
    }

    const int totalCells = cfg.Width * cfg.Depth * cfg.Floors;
    auto cellIdx = [&](int x, int y, int z) -> int {
        return (y * cfg.Depth + z) * cfg.Width + x;
    };

    // Direction offsets
    constexpr int kDX[6] = { 1, -1,  0,  0,  0,  0 };
    constexpr int kDY[6] = { 0,  0,  0,  0,  1, -1 };
    constexpr int kDZ[6] = { 0,  0,  1, -1,  0,  0 };

    for (int attempt = 0; attempt < cfg.MaxAttempts; ++attempt) {
        out.AttemptsUsed = attempt + 1;
        std::mt19937 rng(static_cast<uint32_t>(cfg.Seed + attempt * 7919));
        std::uniform_real_distribution<float> dist01(0.0f, 1.0f);

        std::vector<uint64_t> domain(static_cast<size_t>(totalCells), 0ull);
        std::queue<int> propQueue;
        std::vector<uint8_t> inQueue(static_cast<size_t>(totalCells), 0u);

        auto enqueue = [&](int idx) {
            if (!inQueue[idx]) {
                inQueue[idx] = 1u;
                propQueue.push(idx);
            }
        };

        // Initialize per-cell legal variant masks using floor & perimeter boundary rules
        bool initContradiction = false;
        for (int y = 0; y < cfg.Floors; ++y) {
            for (int z = 0; z < cfg.Depth; ++z) {
                for (int x = 0; x < cfg.Width; ++x) {
                    const bool isPerim = (x == 0 || x == cfg.Width - 1 || z == 0 || z == cfg.Depth - 1);
                    const bool isTop = (y == cfg.Floors - 1);
                    uint64_t mask = 0ull;
                    for (int v = 0; v < numVars; ++v) {
                        const auto& td = out.Variants[v];
                        if (y == 0 && !td.AllowGroundFloor) continue;
                        if (y > 0 && !td.AllowUpperFloor) continue;
                        if (isPerim && !td.AllowPerimeter) continue;
                        if (isTop && td.Sockets.PosY != SOCK_AIR) {
                            // Single-floor outdoor buildings are allowed without upper roof tiles
                            if (!(cfg.Floors == 1 && (td.Sockets.PosY == SOCK_BLDG_BODY || td.Sockets.PosY == SOCK_TOWER_BODY))) {
                                continue;
                            }
                        }
                        if (cfg.Kit == WfcKitType::HorrorCorridorDungeon) {
                            // Seal dungeon perimeter cleanly with solid walls
                            if (x == 0 && td.Sockets.NegX != SOCK_CORR_WALL) continue;
                            if (x == cfg.Width - 1 && td.Sockets.PosX != SOCK_CORR_WALL) continue;
                            if (z == 0 && td.Sockets.NegZ != SOCK_CORR_WALL) continue;
                            if (z == cfg.Depth - 1 && td.Sockets.PosZ != SOCK_CORR_WALL) continue;
                        }
                        mask |= (1ull << v);
                    }
                    const int idx = cellIdx(x, y, z);
                    domain[idx] = mask;
                    if (mask == 0ull) initContradiction = true;
                    enqueue(idx);
                }
            }
        }
        if (initContradiction) continue;

        // Seed center ground tile to a guaranteed walkable hub so every map is immediately playable
        const int cx = cfg.Width / 2;
        const int cz = cfg.Depth / 2;
        const int centerIdx = cellIdx(cx, 0, cz);
        uint64_t centerMask = 0ull;
        for (int v = 0; v < numVars; ++v) {
            if ((domain[centerIdx] & (1ull << v)) == 0ull) continue;
            const auto k = out.Variants[v].Kind;
            if (cfg.Kit == WfcKitType::HorrorCorridorDungeon) {
                if (k == WfcTileKind::CorridorCross || k == WfcTileKind::RoomHub || k == WfcTileKind::CorridorTJunction) {
                    centerMask |= (1ull << v);
                }
            } else {
                if (k == WfcTileKind::RoadCross || k == WfcTileKind::RoadTJunction || k == WfcTileKind::Plaza) {
                    centerMask |= (1ull << v);
                }
            }
        }
        if (centerMask != 0ull) {
            domain[centerIdx] = centerMask;
            enqueue(centerIdx);
        }

        // Iterative AC-3 constraint propagation
        auto propagate = [&]() -> bool {
            while (!propQueue.empty()) {
                const int cur = propQueue.front();
                propQueue.pop();
                inQueue[cur] = 0u;

                const uint64_t curMask = domain[cur];
                if (curMask == 0ull) return false;

                const int rem = cur % (cfg.Width * cfg.Depth);
                const int y = cur / (cfg.Width * cfg.Depth);
                const int z = rem / cfg.Width;
                const int x = rem % cfg.Width;

                for (int d = 0; d < 6; ++d) {
                    const int nx = x + kDX[d];
                    const int ny = y + kDY[d];
                    const int nz = z + kDZ[d];
                    if (nx < 0 || nx >= cfg.Width || ny < 0 || ny >= cfg.Floors || nz < 0 || nz >= cfg.Depth) continue;

                    uint64_t allowedNeighbor = 0ull;
                    uint64_t bits = curMask;
                    while (bits != 0ull) {
                        const int v = FirstBitIndex64(bits);
                        bits &= (bits - 1ull);
                        allowedNeighbor |= compat[v][d];
                    }

                    const int nIdx = cellIdx(nx, ny, nz);
                    const uint64_t nextMask = domain[nIdx] & allowedNeighbor;
                    if (nextMask == 0ull) return false;
                    if (nextMask != domain[nIdx]) {
                        domain[nIdx] = nextMask;
                        enqueue(nIdx);
                    }
                }
            }
            return true;
        };

        if (!propagate()) continue;

        bool failed = false;
        while (true) {
            // Find uncollapsed cell with lowest Shannon entropy
            int bestCell = -1;
            float bestEntropy = std::numeric_limits<float>::max();

            for (int i = 0; i < totalCells; ++i) {
                const uint64_t m = domain[i];
                const int count = PopCount64(m);
                if (count <= 1) continue;

                float sumW = 0.0f;
                float sumWLogW = 0.0f;
                uint64_t bits = m;
                while (bits != 0ull) {
                    const int v = FirstBitIndex64(bits);
                    bits &= (bits - 1ull);
                    const float w = std::max(out.Variants[v].Weight, 0.001f);
                    sumW += w;
                    sumWLogW += w * std::log(w);
                }
                const float entropy = std::log(std::max(sumW, 0.001f)) - (sumWLogW / std::max(sumW, 0.001f))
                                      + dist01(rng) * 1e-4f;
                if (entropy < bestEntropy) {
                    bestEntropy = entropy;
                    bestCell = i;
                }
            }

            if (bestCell < 0) {
                // Every cell collapsed cleanly!
                break;
            }

            // Weighted random collapse of bestCell
            float totalW = 0.0f;
            uint64_t bits = domain[bestCell];
            while (bits != 0ull) {
                const int v = FirstBitIndex64(bits);
                bits &= (bits - 1ull);
                totalW += std::max(out.Variants[v].Weight, 0.001f);
            }
            float pick = dist01(rng) * totalW;
            int chosen = FirstBitIndex64(domain[bestCell]);
            bits = domain[bestCell];
            while (bits != 0ull) {
                const int v = FirstBitIndex64(bits);
                bits &= (bits - 1ull);
                pick -= std::max(out.Variants[v].Weight, 0.001f);
                if (pick <= 0.0f) {
                    chosen = v;
                    break;
                }
            }

            domain[bestCell] = (1ull << chosen);
            enqueue(bestCell);
            if (!propagate()) {
                failed = true;
                break;
            }
        }

        if (failed) continue;

        out.GridVariantIds.assign(static_cast<size_t>(totalCells), -1);
        for (int i = 0; i < totalCells; ++i) {
            out.GridVariantIds[i] = FirstBitIndex64(domain[i]);
        }

        if (VerifySolution(out)) {
            out.Success = true;
            // Pick closest walkable ground tile to center for Player Spawn
            float bestDistSq = std::numeric_limits<float>::max();
            const float halfGridW = static_cast<float>(cfg.Width) * cfg.TileSize * 0.5f;
            const float halfGridD = static_cast<float>(cfg.Depth) * cfg.TileSize * 0.5f;
            for (int z = 0; z < cfg.Depth; ++z) {
                for (int x = 0; x < cfg.Width; ++x) {
                    const int v = out.At(x, 0, z);
                    if (v >= 0 && v < numVars && out.Variants[v].Walkable) {
                        const float dx = static_cast<float>(x - cx);
                        const float dz = static_cast<float>(z - cz);
                        const float d2 = dx * dx + dz * dz;
                        if (d2 < bestDistSq) {
                            bestDistSq = d2;
                            const float wx = cfg.Origin.x - halfGridW + (static_cast<float>(x) + 0.5f) * cfg.TileSize;
                            const float wz = cfg.Origin.z - halfGridD + (static_cast<float>(z) + 0.5f) * cfg.TileSize;
                            out.RecommendedPlayerSpawn = Vec3(wx, cfg.Origin.y + 0.35f, wz);
                            out.HasWalkableSpawn = true;
                        }
                    }
                }
            }
            out.Summary = std::string("WFC solved ") + GetKitName(cfg.Kit) + " (" +
                          std::to_string(cfg.Width) + "x" + std::to_string(cfg.Depth) + "x" +
                          std::to_string(cfg.Floors) + ") in " + std::to_string(out.AttemptsUsed) + " attempt(s).";
            return out;
        }
    }

    out.Summary = "WFC could not converge within MaxAttempts; try a different seed or grid size.";
    return out;
}

bool WaveFunctionCollapse::VerifySolution(const WfcSolveResult& res) noexcept {
    if (res.Width <= 0 || res.Depth <= 0 || res.Floors <= 0) return false;
    const size_t expected = static_cast<size_t>(res.Width) * res.Depth * res.Floors;
    if (res.GridVariantIds.size() != expected) return false;
    const int numVars = static_cast<int>(res.Variants.size());

    for (int y = 0; y < res.Floors; ++y) {
        for (int z = 0; z < res.Depth; ++z) {
            for (int x = 0; x < res.Width; ++x) {
                const int v = res.At(x, y, z);
                if (v < 0 || v >= numVars) return false;
                const auto& s = res.Variants[v].Sockets;

                if (x + 1 < res.Width) {
                    const int nb = res.At(x + 1, y, z);
                    if (nb < 0 || nb >= numVars || !SocketsCompatible(s.PosX, res.Variants[nb].Sockets.NegX)) return false;
                }
                if (z + 1 < res.Depth) {
                    const int nb = res.At(x, y, z + 1);
                    if (nb < 0 || nb >= numVars || !SocketsCompatible(s.PosZ, res.Variants[nb].Sockets.NegZ)) return false;
                }
                if (y + 1 < res.Floors) {
                    const int nb = res.At(x, y + 1, z);
                    if (nb < 0 || nb >= numVars || !SocketsCompatible(s.PosY, res.Variants[nb].Sockets.NegY)) return false;
                }
            }
        }
    }
    return true;
}

int WaveFunctionCollapse::ClearWfcEntities(Scene& scene) {
    std::vector<uint32_t> toDelete;
    for (const auto& ent : scene.GetEntities()) {
        if (ent.Tag.Tag.rfind("[WFC]", 0) == 0) {
            toDelete.push_back(ent.ID);
        }
    }
    for (uint32_t id : toDelete) {
        scene.DestroyEntity(scene.GetEntity(id));
    }
    return static_cast<int>(toDelete.size());
}

WfcSolveResult WaveFunctionCollapse::GenerateAndSpawn(const WfcConfig& cfgIn, Scene& scene, Renderer3D* renderer) {
    WfcConfig cfg = cfgIn;
    cfg.Width       = std::clamp(cfg.Width, 3, 20);
    cfg.Depth       = std::clamp(cfg.Depth, 3, 20);
    cfg.Floors      = (cfg.Kit == WfcKitType::HorrorCorridorDungeon) ? 1 : std::clamp(cfg.Floors, 1, 3);
    cfg.TileSize    = std::clamp(cfg.TileSize, 3.0f, 8.0f);
    cfg.FloorHeight = std::clamp(cfg.FloorHeight, 2.6f, 5.0f);

    Terrain* liveTerrain = (renderer && renderer->GetTerrain() && renderer->GetTerrain()->IsInitialized())
        ? renderer->GetTerrain()
        : ((scene.GetTerrain() && scene.GetTerrain()->IsInitialized()) ? scene.GetTerrain() : nullptr);

    // Always clear any overlapping foliage inside the WFC structure footprint (critical for enclosed indoor dungeons!)
    FoliageSystem* foliage = (renderer && renderer->GetFoliageSystem()) ? renderer->GetFoliageSystem() : scene.GetFoliage();
    const float footprintRadius = std::max(cfg.Width, cfg.Depth) * cfg.TileSize * 0.65f + 3.0f;
    if (foliage) {
        if (cfg.Kit == WfcKitType::HorrorCorridorDungeon) {
            foliage->ClearAllFoliage();
        } else {
            foliage->RemoveFoliageInRadius(cfg.Origin, footprintRadius);
        }
    }

    // Optional terrain snapping & smooth building pad flattening
    if (cfg.SnapToTerrain && liveTerrain) {
        const float padY = liveTerrain->GetHeightAt(cfg.Origin.x, cfg.Origin.z);
        cfg.Origin.y = padY;
        if (cfg.FlattenTerrainPad) {
            const float padRadius = std::max(cfg.Width, cfg.Depth) * cfg.TileSize * 0.56f + 3.0f;
            for (int step = 0; step < 10; ++step) {
                liveTerrain->SculptHeightAt(cfg.Origin.x, cfg.Origin.z, 2 /*Flatten*/, padRadius, 4.5f, 0.045f, padY, false);
            }
            TerrainSnapshot snap = scene.GetTerrainSnapshot();
            if (snap.HasData) {
                snap.Heights = liveTerrain->GetHeightSamples();
                if (foliage) snap.InitialFoliage = foliage->GetInstances();
                scene.SetTerrainSnapshot(snap);
            }
        }
    }

    WfcSolveResult res = Solve(cfg);
    if (!res.Success) return res;

    ClearWfcEntities(scene);

    const KitMaterials mats = GetKitMaterials(cfg.Kit);
    const float S = cfg.TileSize;
    const float H = cfg.FloorHeight;
    const float wallT = 0.34f;
    const float halfGridW = static_cast<float>(cfg.Width) * S * 0.5f;
    const float halfGridD = static_cast<float>(cfg.Depth) * S * 0.5f;

    const size_t beforeCount = scene.GetEntities().size();
    int lightsSpawned = 0;
    const int maxLights = (cfg.Kit == WfcKitType::HorrorCorridorDungeon) ? 8 : 6;
    std::mt19937 propRng(static_cast<uint32_t>(cfg.Seed) ^ 0x51F15E3u);
    std::uniform_real_distribution<float> dist01(0.0f, 1.0f);

    const std::string lampGltf      = "assets/models/polyhaven/street_lamp_01/street_lamp_01_1k.gltf";
    const std::string cagedLampGltf = "assets/models/polyhaven/caged_hanging_light/caged_hanging_light_1k.gltf";
    const std::string oilLampGltf   = "assets/models/polyhaven/vintage_oil_lamp/vintage_oil_lamp_1k.gltf";
    const std::string barrelGltf    = "assets/models/polyhaven/Barrel_01/Barrel_01_1k.gltf";
    const std::string crateGltf     = "assets/models/polyhaven/wooden_crate_01/wooden_crate_01_1k.gltf";
    const std::string barrierGltf   = "assets/models/polyhaven/concrete_road_barrier/concrete_road_barrier_1k.gltf";
    const std::string benchGltf     = "assets/models/polyhaven/painted_wooden_bench/painted_wooden_bench_1k.gltf";
    const std::string genGltf       = "assets/models/polyhaven/portable_generator/portable_generator_1k.gltf";

    auto spawnTileWall = [&](const std::string& tag, const Vec3& tileBase, int rot90, const Vec3& localPos,
                             const Vec3& localScale, const std::string& matPath, bool collider = true,
                             const Vec3& tint = {1.0f, 1.0f, 1.0f}, float emissive = 0.0f) {
        const Vec3 worldPos = tileBase + RotateLocalOffset90(localPos, rot90);
        const float yaw = -90.0f * static_cast<float>(rot90);
        SpawnBoxPart(scene, tag, worldPos, localScale, yaw, matPath, true, 0.45f, collider, tint, emissive);
    };

    auto maybeSpawnLight = [&](const std::string& tag, const Vec3& pos, const Vec3& col, float intensity, float radius) {
        if (!cfg.SpawnPropsAndLights || lightsSpawned >= maxLights) return;
        Entity e = scene.CreateEntity("[WFC] Light_" + tag);
        e.GetTransform().Position = pos;
        PointLightComponent pl(col, intensity, radius, cfg.Kit == WfcKitType::ColonialFort, 6.0f);
        pl.CastShadows = true; // Leverages HELA's Vulkan 4x6 Point-Light PCSS Shadow Atlas!
        e.AddPointLight(pl);
        ++lightsSpawned;
    };

    for (int y = 0; y < cfg.Floors; ++y) {
        for (int z = 0; z < cfg.Depth; ++z) {
            for (int x = 0; x < cfg.Width; ++x) {
                const int v = res.At(x, y, z);
                if (v < 0) continue;
                const WfcTileDef& td = res.Variants[v];
                if (td.Kind == WfcTileKind::Air) continue;

                const float wx = cfg.Origin.x - halfGridW + (static_cast<float>(x) + 0.5f) * S;
                const float wz = cfg.Origin.z - halfGridD + (static_cast<float>(z) + 0.5f) * S;
                const float wy = cfg.Origin.y + static_cast<float>(y) * H;
                const Vec3 base(wx, wy, wz);
                const std::string coordTag = std::to_string(x) + "_" + std::to_string(y) + "_" + std::to_string(z);
                const int rot = td.Rotation90;

                switch (td.Kind) {
                    case WfcTileKind::OpenYard: {
                        // Subtle paved stepping stones / grass verge
                        if (dist01(propRng) < 0.35f) {
                            SpawnBoxPart(scene, "YardPad_" + coordTag, base + Vec3(0.0f, 0.04f, 0.0f),
                                         Vec3(S * 0.55f, 0.08f, S * 0.55f), 0.0f, mats.PlazaMat, true, 0.5f, false);
                        }
                        if (cfg.SpawnPropsAndLights && dist01(propRng) < 0.25f) {
                            const float yaw = dist01(propRng) * 360.0f;
                            if (cfg.Kit == WfcKitType::UpcountryHamlet) {
                                SpawnPropModel(scene, "Bench_" + coordTag, benchGltf, base + Vec3(0.4f, 0.02f, -0.4f), yaw, 1.0f, true, {1.4f, 0.8f, 0.6f});
                            } else {
                                SpawnPropModel(scene, "Crate_" + coordTag, crateGltf, base + Vec3(0.5f, 0.02f, 0.4f), yaw, 0.9f, true, {0.9f, 0.9f, 0.9f});
                            }
                        }
                        break;
                    }
                    case WfcTileKind::Plaza: {
                        SpawnBoxPart(scene, "PlazaFloor_" + coordTag, base + Vec3(0.0f, 0.08f, 0.0f),
                                     Vec3(S, 0.16f, S), 0.0f, mats.PlazaMat, true, 0.4f, true);
                        if (cfg.SpawnPropsAndLights && ((x + z) % 3 == 0)) {
                            SpawnPropModel(scene, "PlazaLamp_" + coordTag, lampGltf,
                                           base + Vec3(S * 0.34f, 0.15f, S * 0.34f), 0.0f, 1.0f, false);
                            maybeSpawnLight("Plaza_" + coordTag, base + Vec3(S * 0.34f, 3.3f, S * 0.34f),
                                            mats.LightColor, mats.LightIntensity, mats.LightRadius);
                        }
                        break;
                    }
                    case WfcTileKind::RoadStraight:
                    case WfcTileKind::RoadCorner:
                    case WfcTileKind::RoadTJunction:
                    case WfcTileKind::RoadCross: {
                        // Road slab + decorative curbs on non-road sides
                        SpawnBoxPart(scene, "Road_" + coordTag, base + Vec3(0.0f, 0.07f, 0.0f),
                                     Vec3(S, 0.14f, S), 0.0f, mats.RoadMat, true, 0.45f, true);
                        const float curbH = 0.22f;
                        const float curbT = 0.24f;
                        if (td.Sockets.PosX != SOCK_ROAD)
                            SpawnBoxPart(scene, "CurbPX_" + coordTag, base + Vec3( S * 0.5f - curbT * 0.5f, curbH * 0.5f, 0.0f), Vec3(curbT, curbH, S), 0.0f, mats.TrimMat, true, 0.6f, false);
                        if (td.Sockets.NegX != SOCK_ROAD)
                            SpawnBoxPart(scene, "CurbNX_" + coordTag, base + Vec3(-S * 0.5f + curbT * 0.5f, curbH * 0.5f, 0.0f), Vec3(curbT, curbH, S), 0.0f, mats.TrimMat, true, 0.6f, false);
                        if (td.Sockets.PosZ != SOCK_ROAD)
                            SpawnBoxPart(scene, "CurbPZ_" + coordTag, base + Vec3(0.0f, curbH * 0.5f,  S * 0.5f - curbT * 0.5f), Vec3(S, curbH, curbT), 0.0f, mats.TrimMat, true, 0.6f, false);
                        if (td.Sockets.NegZ != SOCK_ROAD)
                            SpawnBoxPart(scene, "CurbNZ_" + coordTag, base + Vec3(0.0f, curbH * 0.5f, -S * 0.5f + curbT * 0.5f), Vec3(S, curbH, curbT), 0.0f, mats.TrimMat, true, 0.6f, false);

                        if (cfg.SpawnPropsAndLights) {
                            if (td.Kind == WfcTileKind::RoadCross || (td.Kind == WfcTileKind::RoadTJunction && dist01(propRng) < 0.55f)) {
                                SpawnPropModel(scene, "StreetLamp_" + coordTag, lampGltf,
                                               base + Vec3(S * 0.36f, 0.14f, -S * 0.36f), 0.0f, 1.0f, false);
                                maybeSpawnLight("Road_" + coordTag, base + Vec3(S * 0.36f, 3.4f, -S * 0.36f),
                                                mats.LightColor, mats.LightIntensity, mats.LightRadius);
                            } else if (cfg.Kit == WfcKitType::AbandonedOutpost && dist01(propRng) < 0.18f) {
                                SpawnPropModel(scene, "Barrier_" + coordTag, barrierGltf,
                                               base + Vec3(S * 0.28f, 0.14f, 0.0f), -90.0f * static_cast<float>(rot), 0.9f, true, {1.4f, 0.9f, 0.5f});
                            }
                        }
                        break;
                    }
                    case WfcTileKind::BuildingFloor:
                    case WfcTileKind::BuildingUpper: {
                        const float bS = S * 0.88f;
                        // Stone plinth foundation on ground floor
                        if (td.Kind == WfcTileKind::BuildingFloor) {
                            SpawnBoxPart(scene, "Plinth_" + coordTag, base + Vec3(0.0f, 0.28f, 0.0f),
                                         Vec3(bS + 0.18f, 0.56f, bS + 0.18f), 0.0f, mats.TrimMat, true, 0.5f, true);
                        }
                        // Main structural body with corner pilasters for architectural depth (no flat plain box!)
                        SpawnBoxPart(scene, "BldgBody_" + coordTag, base + Vec3(0.0f, H * 0.5f, 0.0f),
                                     Vec3(bS, H, bS), 0.0f, mats.WallMat, true, 0.42f, true);

                        // 4 corner stone/concrete pilasters + cornice band
                        const float pOff = bS * 0.5f;
                        const float pW = 0.42f;
                        for (int sx : {-1, 1}) {
                            for (int sz : {-1, 1}) {
                                SpawnBoxPart(scene, "Pilaster_" + coordTag,
                                             base + Vec3(sx * pOff, H * 0.5f, sz * pOff),
                                             Vec3(pW, H + 0.06f, pW), 0.0f, mats.TrimMat, true, 0.55f, false);
                            }
                        }
                        SpawnBoxPart(scene, "Cornice_" + coordTag, base + Vec3(0.0f, H - 0.14f, 0.0f),
                                     Vec3(bS + 0.34f, 0.28f, bS + 0.34f), 0.0f, mats.TrimMat, true, 0.55f, false);

                        // Warm recessed window glow on ground & upper walls
                        spawnTileWall("WindowFrame_" + coordTag, base, rot,
                                      Vec3(0.0f, H * 0.55f, bS * 0.5f + 0.03f), Vec3(1.15f, 1.05f, 0.08f),
                                      mats.RoofMat, false, {1.0f, 0.84f, 0.52f}, 0.85f);

                        // If single-floor build, add parapet roof cap right away
                        if (cfg.Floors == 1) {
                            SpawnBoxPart(scene, "FlatRoof_" + coordTag, base + Vec3(0.0f, H + 0.16f, 0.0f),
                                         Vec3(bS + 0.40f, 0.32f, bS + 0.40f), 0.0f, mats.RoofMat, true, 0.45f, true);
                        }
                        if (cfg.SpawnPropsAndLights && td.Kind == WfcTileKind::BuildingFloor && dist01(propRng) < 0.28f) {
                            const Vec3 barrelPos = base + RotateLocalOffset90(Vec3(bS * 0.55f + 0.4f, 0.04f, 0.6f), rot);
                            SpawnPropModel(scene, "Barrel_" + coordTag, barrelGltf, barrelPos, dist01(propRng) * 360.0f, 0.95f, true, {0.75f, 1.05f, 0.75f});
                        }
                        break;
                    }
                    case WfcTileKind::RoofCap: {
                        const float bS = S * 0.90f;
                        // Stepped architectural roof / parapet cap
                        SpawnBoxPart(scene, "RoofDeck_" + coordTag, base + Vec3(0.0f, 0.20f, 0.0f),
                                     Vec3(bS + 0.35f, 0.40f, bS + 0.35f), 0.0f, mats.RoofMat, true, 0.45f, true);
                        SpawnBoxPart(scene, "RoofRidge_" + coordTag, base + Vec3(0.0f, 0.62f, 0.0f),
                                     Vec3(bS * 0.70f, 0.48f, bS * 0.70f), 0.0f, mats.RoofMat, true, 0.45f, false);
                        break;
                    }
                    case WfcTileKind::WatchtowerBase: {
                        const float tS = S * 0.72f;
                        SpawnBoxPart(scene, "TowerBase_" + coordTag, base + Vec3(0.0f, H * 0.5f, 0.0f),
                                     Vec3(tS, H, tS), 0.0f, mats.TrimMat, true, 0.42f, true);
                        if (cfg.Floors == 1) {
                            SpawnBoxPart(scene, "TowerCrown_" + coordTag, base + Vec3(0.0f, H + 0.35f, 0.0f),
                                         Vec3(tS + 0.55f, 0.70f, tS + 0.55f), 0.0f, mats.WallMat, true, 0.45f, false);
                        }
                        break;
                    }
                    case WfcTileKind::WatchtowerTop: {
                        const float tS = S * 0.74f;
                        SpawnBoxPart(scene, "TowerUpper_" + coordTag, base + Vec3(0.0f, H * 0.45f, 0.0f),
                                     Vec3(tS, H * 0.90f, tS), 0.0f, mats.WallMat, true, 0.42f, true);
                        SpawnBoxPart(scene, "TowerOverhang_" + coordTag, base + Vec3(0.0f, H * 0.96f, 0.0f),
                                     Vec3(tS + 0.68f, 0.35f, tS + 0.68f), 0.0f, mats.RoofMat, true, 0.45f, false);
                        maybeSpawnLight("Tower_" + coordTag, base + Vec3(0.0f, H + 0.85f, 0.0f),
                                        mats.LightColor, mats.LightIntensity * 1.25f, mats.LightRadius * 1.25f);
                        break;
                    }
                    case WfcTileKind::WallSolid: {
                        // Solid dungeon bulkhead pillar/wall block
                        SpawnBoxPart(scene, "DungeonWallBlock_" + coordTag, base + Vec3(0.0f, H * 0.5f, 0.0f),
                                     Vec3(S, H, S), 0.0f, mats.WallMat, true, 0.45f, true);
                        break;
                    }
                    case WfcTileKind::CorridorStraight:
                    case WfcTileKind::CorridorCorner:
                    case WfcTileKind::CorridorTJunction:
                    case WfcTileKind::CorridorCross:
                    case WfcTileKind::RoomHub: {
                        // Playable enclosed indoor floor + ceiling + ribbed beams + walls ONLY on SOCK_CORR_WALL sides!
                        const std::string& fMat = (td.Kind == WfcTileKind::RoomHub) ? mats.PlazaMat : mats.FloorMat;
                        SpawnBoxPart(scene, "Floor_" + coordTag, base + Vec3(0.0f, 0.08f, 0.0f),
                                     Vec3(S, 0.16f, S), 0.0f, fMat, true, 0.5f, true);
                        SpawnBoxPart(scene, "Ceiling_" + coordTag, base + Vec3(0.0f, H - 0.10f, 0.0f),
                                     Vec3(S, 0.20f, S), 0.0f, mats.RoofMat, true, 0.5f, true);
                        // Overhead structural bulkhead beam
                        SpawnBoxPart(scene, "CeilBeam_" + coordTag, base + Vec3(0.0f, H - 0.30f, 0.0f),
                                     Vec3(S * 0.94f, 0.26f, 0.36f), -90.0f * static_cast<float>(rot), mats.TrimMat, true, 0.6f, false);

                        if (td.Sockets.PosX == SOCK_CORR_WALL)
                            SpawnBoxPart(scene, "WallPX_" + coordTag, base + Vec3( S * 0.5f - wallT * 0.5f, H * 0.5f, 0.0f), Vec3(wallT, H, S), 0.0f, mats.WallMat, true, 0.45f, true);
                        if (td.Sockets.NegX == SOCK_CORR_WALL)
                            SpawnBoxPart(scene, "WallNX_" + coordTag, base + Vec3(-S * 0.5f + wallT * 0.5f, H * 0.5f, 0.0f), Vec3(wallT, H, S), 0.0f, mats.WallMat, true, 0.45f, true);
                        if (td.Sockets.PosZ == SOCK_CORR_WALL)
                            SpawnBoxPart(scene, "WallPZ_" + coordTag, base + Vec3(0.0f, H * 0.5f,  S * 0.5f - wallT * 0.5f), Vec3(S, H, wallT), 0.0f, mats.WallMat, true, 0.45f, true);
                        if (td.Sockets.NegZ == SOCK_CORR_WALL)
                            SpawnBoxPart(scene, "WallNZ_" + coordTag, base + Vec3(0.0f, H * 0.5f, -S * 0.5f + wallT * 0.5f), Vec3(S, H, wallT), 0.0f, mats.WallMat, true, 0.45f, true);

                        // Corner structural pillars inside open hubs/intersections
                        if (td.Kind == WfcTileKind::RoomHub || td.Kind == WfcTileKind::CorridorCross) {
                            const float off = S * 0.42f;
                            for (int sx : {-1, 1}) {
                                for (int sz : {-1, 1}) {
                                    SpawnBoxPart(scene, "RibPillar_" + coordTag, base + Vec3(sx * off, H * 0.5f, sz * off),
                                                 Vec3(0.38f, H, 0.38f), 0.0f, mats.TrimMat, true, 0.6f, true);
                                }
                            }
                        }

                        // Emergency ceiling light fixture + shadow-casting point light + industrial props
                        if (cfg.SpawnPropsAndLights) {
                            const bool wantLight = (td.Kind == WfcTileKind::RoomHub || td.Kind == WfcTileKind::CorridorCross ||
                                                    ((x + z) % 2 == 0 && td.Kind == WfcTileKind::CorridorTJunction));
                            if (wantLight) {
                                SpawnPropModel(scene, "CagedLight_" + coordTag, cagedLampGltf,
                                               base + Vec3(0.0f, H - 0.52f, 0.0f), 0.0f, 1.0f, false);
                                SpawnBoxPart(scene, "EmissiveStrip_" + coordTag, base + Vec3(0.0f, H - 0.24f, 0.0f),
                                             Vec3(0.95f, 0.08f, 0.18f), 0.0f, mats.TrimMat, false, 1.0f, false,
                                             mats.LightColor, 2.4f);
                                maybeSpawnLight("Corridor_" + coordTag, base + Vec3(0.0f, H - 0.75f, 0.0f),
                                                mats.LightColor, mats.LightIntensity, mats.LightRadius);
                            }
                            if (td.Kind == WfcTileKind::RoomHub && dist01(propRng) < 0.65f) {
                                SpawnPropModel(scene, "Generator_" + coordTag, genGltf,
                                               base + Vec3(S * 0.26f, 0.16f, -S * 0.24f), 45.0f, 0.9f, true, {1.0f, 0.9f, 0.7f});
                            } else if (td.Kind == WfcTileKind::CorridorCorner && dist01(propRng) < 0.35f) {
                                SpawnPropModel(scene, "Crate_" + coordTag, crateGltf,
                                               base + Vec3(-S * 0.28f, 0.16f, -S * 0.28f), 20.0f, 0.75f, true, {0.75f, 0.75f, 0.75f});
                            }
                        }
                        break;
                    }
                    default:
                        break;
                }
            }
        }
    }

    // Place player actor (or PlayerStart) cleanly on the guaranteed walkable spawn tile
    if (cfg.PlacePlayerOnWalkable && res.HasWalkableSpawn) {
        bool movedPlayer = false;
        for (auto& ent : scene.GetEntities()) {
            if (IsPlayerEntity(ent)) {
                ent.Transform.Position = res.RecommendedPlayerSpawn;
                movedPlayer = true;
                break;
            }
        }
        if (!movedPlayer) {
            Entity start = scene.CreateEntity("[WFC] PlayerStart");
            start.GetTransform().Position = res.RecommendedPlayerSpawn;
        }
    }

    if (renderer) {
        renderer->SyncPhysicsEnvironment();
    }

    res.EntitiesSpawned = static_cast<int>(scene.GetEntities().size() - beforeCount);
    res.LightsSpawned = lightsSpawned;
    res.Summary = std::string("WFC built ") + GetKitName(cfg.Kit) + " (" +
                  std::to_string(cfg.Width) + "x" + std::to_string(cfg.Depth) + "x" +
                  std::to_string(cfg.Floors) + "): " +
                  std::to_string(res.EntitiesSpawned) + " entities, " +
                  std::to_string(res.LightsSpawned) + " shadow-casting lights.";
    return res;
}

const char* WaveFunctionCollapse::GetKitName(WfcKitType kit) noexcept {
    switch (kit) {
        case WfcKitType::AbandonedOutpost:      return "Abandoned Outpost (Streets & Ruins)";
        case WfcKitType::UpcountryHamlet:       return "Sri Lankan Upcountry Hamlet";
        case WfcKitType::ColonialFort:          return "Colonial Stone Fort & Towers";
        case WfcKitType::HorrorCorridorDungeon: return "Horror Corridor Dungeon (Indoor Maze)";
        default:                                return "Abandoned Outpost";
    }
}

WfcKitType WaveFunctionCollapse::ParseKitName(const std::string& name) noexcept {
    const std::string s = ToLowerStr(name);
    if (s.find("hamlet") != std::string::npos || s.find("upcountry") != std::string::npos || s.find("village") != std::string::npos || s.find("sri") != std::string::npos) {
        return WfcKitType::UpcountryHamlet;
    }
    if (s.find("fort") != std::string::npos || s.find("castle") != std::string::npos || s.find("colonial") != std::string::npos) {
        return WfcKitType::ColonialFort;
    }
    if (s.find("dungeon") != std::string::npos || s.find("horror") != std::string::npos || s.find("corridor") != std::string::npos || s.find("maze") != std::string::npos || s.find("indoor") != std::string::npos) {
        return WfcKitType::HorrorCorridorDungeon;
    }
    return WfcKitType::AbandonedOutpost;
}

Vec3 WaveFunctionCollapse::GetTilePreviewColor(WfcTileKind kind) noexcept {
    switch (kind) {
        case WfcTileKind::OpenYard:          return {0.24f, 0.56f, 0.28f};
        case WfcTileKind::Plaza:             return {0.58f, 0.58f, 0.62f};
        case WfcTileKind::RoadStraight:
        case WfcTileKind::RoadCorner:
        case WfcTileKind::RoadTJunction:
        case WfcTileKind::RoadCross:         return {0.36f, 0.37f, 0.42f};
        case WfcTileKind::BuildingFloor:
        case WfcTileKind::BuildingUpper:
        case WfcTileKind::RoofCap:           return {0.76f, 0.54f, 0.34f};
        case WfcTileKind::WatchtowerBase:
        case WfcTileKind::WatchtowerTop:     return {0.88f, 0.36f, 0.26f};
        case WfcTileKind::WallSolid:         return {0.14f, 0.15f, 0.18f};
        case WfcTileKind::CorridorStraight:
        case WfcTileKind::CorridorCorner:
        case WfcTileKind::CorridorTJunction:
        case WfcTileKind::CorridorCross:     return {0.32f, 0.66f, 0.82f};
        case WfcTileKind::RoomHub:           return {0.92f, 0.68f, 0.22f};
        default:                             return {0.10f, 0.10f, 0.12f};
    }
}

} // namespace Hela
