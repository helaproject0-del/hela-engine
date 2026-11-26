#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include "../Math/HelaMath.h"

namespace Hela {

class Scene;
class Renderer3D;

// =============================================================================
// 3D Wave Function Collapse (WFC) Modular Architecture & Dungeon Solver
// =============================================================================
enum class WfcKitType : uint8_t {
    AbandonedOutpost = 0,     // Paved streets, mossy concrete ruins, watchtowers, glowing street lamps
    UpcountryHamlet = 1,      // Sri Lankan colonial plaster/stone cottages, cobblestone lanes, warm lanterns
    ColonialFort = 2,         // Cobblestone courtyard, mossy stone battlements, corner bastion towers
    HorrorCorridorDungeon = 3 // Sealed playable indoor facility corridors, rooms, pillars & emergency lights
};

enum class WfcTileKind : uint8_t {
    Air = 0,
    OpenYard = 1,
    RoadStraight = 2,
    RoadCorner = 3,
    RoadTJunction = 4,
    RoadCross = 5,
    Plaza = 6,
    BuildingFloor = 7,
    BuildingUpper = 8,
    RoofCap = 9,
    WatchtowerBase = 10,
    WatchtowerTop = 11,
    WallSolid = 12,
    CorridorStraight = 13,
    CorridorCorner = 14,
    CorridorTJunction = 15,
    CorridorCross = 16,
    RoomHub = 17
};

// Directional socket IDs along +X, -X, +Z, -Z, +Y, -Y
struct WfcSockets {
    int PosX = 0;
    int NegX = 0;
    int PosZ = 0;
    int NegZ = 0;
    int PosY = 0;
    int NegY = 0;
};

struct WfcTileDef {
    std::string Name;
    WfcTileKind Kind = WfcTileKind::OpenYard;
    int BaseTileId = 0;
    int Rotation90 = 0; // 0, 1, 2, 3 (world yaw = -90 * Rotation90 degrees)
    WfcSockets Sockets;
    float Weight = 1.0f;
    bool Walkable = false;
    bool AllowGroundFloor = true;
    bool AllowUpperFloor = false;
    bool AllowPerimeter = true;
};

struct WfcConfig {
    int Seed = 2026;
    WfcKitType Kit = WfcKitType::AbandonedOutpost;
    int Width = 8;             // 3..20 tiles along X
    int Depth = 8;             // 3..20 tiles along Z
    int Floors = 2;            // 1..3 vertical levels along Y
    float TileSize = 4.6f;     // 3.0..8.0 meters per tile
    float FloorHeight = 3.4f;  // 2.6..5.0 meters per floor
    Vec3 Origin = {0.0f, 0.0f, 0.0f};
    bool SnapToTerrain = true;
    bool FlattenTerrainPad = true;
    bool PlacePlayerOnWalkable = true;
    bool SpawnPropsAndLights = true;
    int MaxAttempts = 32;
};

struct WfcSolveResult {
    bool Success = false;
    int AttemptsUsed = 0;
    int Width = 0;
    int Depth = 0;
    int Floors = 0;
    std::vector<int> GridVariantIds; // size = Width * Depth * Floors, idx = (y * Depth + z) * Width + x
    std::vector<WfcTileDef> Variants;
    Vec3 RecommendedPlayerSpawn = {0.0f, 1.0f, 0.0f};
    bool HasWalkableSpawn = false;
    int EntitiesSpawned = 0;
    int LightsSpawned = 0;
    std::string Summary;

    [[nodiscard]] int At(int x, int y, int z) const noexcept {
        if (x < 0 || x >= Width || y < 0 || y >= Floors || z < 0 || z >= Depth) return -1;
        return GridVariantIds[static_cast<size_t>((y * Depth + z) * Width + x)];
    }
};

class WaveFunctionCollapse {
public:
    // Build all rotated tile variants for the selected architectural kit
    [[nodiscard]] static std::vector<WfcTileDef> BuildKitVariants(WfcKitType kit);

    // Socket compatibility test (used by propagation and verification)
    [[nodiscard]] static bool SocketsCompatible(int sockA, int sockB) noexcept;

    // Pure constraint-propagation 3D WFC solver (Shannon entropy + AC-3 queue + seed retries)
    [[nodiscard]] static WfcSolveResult Solve(const WfcConfig& cfg);

    // Exhaustively verifies every adjacent X/Z/Y neighbor pair in a solved grid obeys socket rules
    [[nodiscard]] static bool VerifySolution(const WfcSolveResult& res) noexcept;

    // Solves WFC, optionally flattens terrain pad, spawns modular PBR architecture + colliders + lights + props
    static WfcSolveResult GenerateAndSpawn(const WfcConfig& cfg, Scene& scene, Renderer3D* renderer = nullptr);

    // Deletes all "[WFC]" tagged entities cleanly without disturbing user actors
    static int ClearWfcEntities(Scene& scene);

    // Helpers for UI, MCP tools, and Lua scripting
    [[nodiscard]] static const char* GetKitName(WfcKitType kit) noexcept;
    [[nodiscard]] static WfcKitType ParseKitName(const std::string& name) noexcept;
    [[nodiscard]] static Vec3 GetTilePreviewColor(WfcTileKind kind) noexcept;
};

} // namespace Hela
