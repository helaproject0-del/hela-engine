#include "EditorLayer.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <string>
#include <vector>
#include <imgui.h>
#include "../Scene/Scene.h"
#include "../Renderer/Renderer.h"
#include "../Renderer/Camera.h"
#include "../Procedural/ProceduralBiomeGenerator.h"
#include "../Procedural/WaveFunctionCollapse.h"

namespace Hela {

namespace {

struct WorldGenPanelState {
    BiomeGenConfig BiomeCfg;
    WfcConfig WfcCfg;
    bool MoveCameraOnGenerate = true;

    // Cached live previews so ImGui renders at full 60+ FPS while dragging sliders
    int CachedBiomeSeed = -999999;
    int CachedBiomePreset = -1;
    float CachedBiomeWorldSize = -1.0f;
    float CachedBiomeHeight = -1.0f;
    float CachedBiomeWater = -999.0f;
    bool CachedBiomeWaterOn = true;
    std::vector<BiomeType> BiomePreview;
    std::vector<BiomeBuildSite> PreviewSites;

    int CachedWfcSeed = -999999;
    int CachedWfcKit = -1;
    int CachedWfcW = -1;
    int CachedWfcD = -1;
    int CachedWfcF = -1;
    WfcSolveResult WfcPreview;

    std::string LastStatus = "Ready — choose a preset or seed and click Generate.";
};

static WorldGenPanelState s_WorldGen;

int NextRandomSeed() {
    static std::mt19937 rng(20261126u);
    std::uniform_int_distribution<int> dist(100, 99999);
    return dist(rng);
}

void FrameCameraLookAt(Camera3D& camera, const Vec3& pos, const Vec3& target) {
    const Vec3 dir = (target - pos).Normalized();
    const float pitch = ToDegrees(std::asin(std::clamp(dir.y, -0.999f, 0.999f)));
    const float yaw = ToDegrees(std::atan2(dir.z, dir.x));
    camera.SetFlyMode(true);
    camera.SetPositionAndOrientation(pos, yaw, pitch);
}

void RefreshBiomePreviewIfNeeded() {
    const auto& b = s_WorldGen.BiomeCfg;
    if (s_WorldGen.CachedBiomeSeed == b.Seed &&
        s_WorldGen.CachedBiomePreset == static_cast<int>(b.Preset) &&
        std::abs(s_WorldGen.CachedBiomeWorldSize - b.WorldSize) < 0.01f &&
        std::abs(s_WorldGen.CachedBiomeHeight - b.HeightScale) < 0.01f &&
        std::abs(s_WorldGen.CachedBiomeWater - b.WaterLevel) < 0.01f &&
        s_WorldGen.CachedBiomeWaterOn == b.EnableWater &&
        !s_WorldGen.BiomePreview.empty()) {
        return;
    }
    s_WorldGen.CachedBiomeSeed = b.Seed;
    s_WorldGen.CachedBiomePreset = static_cast<int>(b.Preset);
    s_WorldGen.CachedBiomeWorldSize = b.WorldSize;
    s_WorldGen.CachedBiomeHeight = b.HeightScale;
    s_WorldGen.CachedBiomeWater = b.WaterLevel;
    s_WorldGen.CachedBiomeWaterOn = b.EnableWater;
    s_WorldGen.BiomePreview = ProceduralBiomeGenerator::BuildPreviewGrid(b, 56);
    s_WorldGen.PreviewSites = ProceduralBiomeGenerator::FindFlatBuildSites(b, 18.0f, 3);
}

void RefreshWfcPreviewIfNeeded() {
    const auto& w = s_WorldGen.WfcCfg;
    if (s_WorldGen.CachedWfcSeed == w.Seed &&
        s_WorldGen.CachedWfcKit == static_cast<int>(w.Kit) &&
        s_WorldGen.CachedWfcW == w.Width &&
        s_WorldGen.CachedWfcD == w.Depth &&
        s_WorldGen.CachedWfcF == w.Floors &&
        s_WorldGen.WfcPreview.Success) {
        return;
    }
    s_WorldGen.CachedWfcSeed = w.Seed;
    s_WorldGen.CachedWfcKit = static_cast<int>(w.Kit);
    s_WorldGen.CachedWfcW = w.Width;
    s_WorldGen.CachedWfcD = w.Depth;
    s_WorldGen.CachedWfcF = w.Floors;
    s_WorldGen.WfcPreview = WaveFunctionCollapse::Solve(w);
}

void DrawBiomeMiniMap(float mapSizePx, bool showBestSite) {
    RefreshBiomePreviewIfNeeded();
    const int res = 56;
    if (static_cast<int>(s_WorldGen.BiomePreview.size()) != res * res) return;

    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float cell = mapSizePx / static_cast<float>(res);

    for (int z = 0; z < res; ++z) {
        for (int x = 0; x < res; ++x) {
            const Vec3 c = ProceduralBiomeGenerator::GetBiomePreviewColor(
                s_WorldGen.BiomePreview[static_cast<size_t>(z) * res + x]);
            const ImU32 col = IM_COL32(
                static_cast<int>(c.x * 255.0f),
                static_cast<int>(c.y * 255.0f),
                static_cast<int>(c.z * 255.0f),
                255);
            const ImVec2 a(p0.x + x * cell, p0.y + z * cell);
            const ImVec2 b(a.x + cell + 0.5f, a.y + cell + 0.5f);
            dl->AddRectFilled(a, b, col);
        }
    }

    if (showBestSite && !s_WorldGen.PreviewSites.empty()) {
        const auto& site = s_WorldGen.PreviewSites[0];
        const float halfW = std::max(s_WorldGen.BiomeCfg.WorldSize * 0.5f, 1.0f);
        const float ux = std::clamp((site.Center.x + halfW) / (2.0f * halfW), 0.0f, 1.0f);
        const float uz = std::clamp((site.Center.z + halfW) / (2.0f * halfW), 0.0f, 1.0f);
        const float rPx = std::clamp((site.Radius / (2.0f * halfW)) * mapSizePx, 8.0f, mapSizePx * 0.35f);
        const ImVec2 sc(p0.x + ux * mapSizePx, p0.y + uz * mapSizePx);
        dl->AddCircle(sc, rPx, IM_COL32(255, 224, 64, 245), 24, 2.0f);
        dl->AddCircleFilled(sc, 3.5f, IM_COL32(255, 100, 60, 255));
    }

    dl->AddRect(p0, ImVec2(p0.x + mapSizePx, p0.y + mapSizePx), IM_COL32(180, 200, 220, 160), 2.0f, 0, 1.5f);
    ImGui::Dummy(ImVec2(mapSizePx, mapSizePx));
}

void DrawWfcMiniMap(float mapSizePx) {
    RefreshWfcPreviewIfNeeded();
    const auto& res = s_WorldGen.WfcPreview;
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0, ImVec2(p0.x + mapSizePx, p0.y + mapSizePx), IM_COL32(22, 24, 30, 255));

    if (res.Success && res.Width > 0 && res.Depth > 0) {
        const float cellX = mapSizePx / static_cast<float>(res.Width);
        const float cellZ = mapSizePx / static_cast<float>(res.Depth);
        for (int z = 0; z < res.Depth; ++z) {
            for (int x = 0; x < res.Width; ++x) {
                const int v = res.At(x, 0, z);
                if (v < 0 || v >= static_cast<int>(res.Variants.size())) continue;
                const auto& td = res.Variants[v];
                const Vec3 c = WaveFunctionCollapse::GetTilePreviewColor(td.Kind);
                const ImU32 col = IM_COL32(
                    static_cast<int>(c.x * 255.0f),
                    static_cast<int>(c.y * 255.0f),
                    static_cast<int>(c.z * 255.0f),
                    255);
                const ImVec2 a(p0.x + x * cellX + 1.0f, p0.y + z * cellZ + 1.0f);
                const ImVec2 b(p0.x + (x + 1) * cellX - 1.0f, p0.y + (z + 1) * cellZ - 1.0f);
                dl->AddRectFilled(a, b, col, 2.0f);

                // Highlight multi-story towers / upper floors with bright roof outline
                if (res.Floors > 1) {
                    const int vUp = res.At(x, 1, z);
                    if (vUp >= 0 && vUp < static_cast<int>(res.Variants.size()) &&
                        res.Variants[vUp].Kind != WfcTileKind::Air) {
                        dl->AddRect(a, b, IM_COL32(255, 238, 170, 210), 2.0f, 0, 1.5f);
                    }
                }
            }
        }
    }

    dl->AddRect(p0, ImVec2(p0.x + mapSizePx, p0.y + mapSizePx), IM_COL32(180, 200, 220, 160), 2.0f, 0, 1.5f);
    ImGui::Dummy(ImVec2(mapSizePx, mapSizePx));
}

} // namespace

void EditorLayer::DrawWorldGeneratorWindow(Scene* scene, Camera3D& camera, Renderer3D* renderer) {
    if (!m_ShowWorldGeneratorWindow) return;

    ImGui::SetNextWindowSize(ImVec2(640.0f, 590.0f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(ICON_FA_MAP "  Procedural Biome & WFC World Generator", &m_ShowWorldGeneratorWindow)) {
        ImGui::End();
        return;
    }

    ImGui::TextColored(ImVec4(0.45f, 0.90f, 1.0f, 1.0f),
                       "1-Click Procedural Biomes + 3D Wave Function Collapse (WFC) Builder");
    ImGui::TextDisabled("Generate full natural worlds (Sri Lankan Upcountry, Islands, Alpine) & snap-fitted WFC settlements/dungeons.");
    ImGui::Separator();

    const char* biomePresets[] = {
        "Sri Lankan Upcountry (Misty Hills)",
        "Tropical Island (Lagoon & Jungle)",
        "Alpine Valley (Peaks & River)",
        "Dry Savanna (Plains & Mesas)",
        "Quarantine Valley (Overcast Basin)"
    };
    const char* wfcKits[] = {
        "Abandoned Outpost (Streets & Ruins)",
        "Sri Lankan Upcountry Hamlet",
        "Colonial Stone Fort & Towers",
        "Horror Corridor Dungeon (Indoor Maze)"
    };

    if (ImGui::BeginTabBar("HelaWorldGenTabs")) {
        // =====================================================================
        // TAB 1: 1-CLICK COMPLETE PLAYABLE WORLD (BIOME + WFC COMBO)
        // =====================================================================
        if (ImGui::BeginTabItem(ICON_FA_MAGIC "  1-Click Complete World")) {
            ImGui::Spacing();
            ImGui::Columns(2, "ComboWorldCols", false);
            ImGui::SetColumnWidth(0, 360.0f);

            ImGui::InputInt("World Seed", &s_WorldGen.BiomeCfg.Seed);
            ImGui::SameLine();
            if (ImGui::Button("Random##ComboSeed")) {
                const int s = NextRandomSeed();
                s_WorldGen.BiomeCfg.Seed = s;
                s_WorldGen.WfcCfg.Seed = s + 77;
            }

            int presetIdx = static_cast<int>(s_WorldGen.BiomeCfg.Preset);
            if (ImGui::Combo("Biome World", &presetIdx, biomePresets, 5)) {
                s_WorldGen.BiomeCfg.Preset = static_cast<BiomeWorldPreset>(presetIdx);
            }

            int kitIdx = static_cast<int>(s_WorldGen.WfcCfg.Kit);
            if (ImGui::Combo("WFC Structure", &kitIdx, wfcKits, 4)) {
                s_WorldGen.WfcCfg.Kit = static_cast<WfcKitType>(kitIdx);
            }

            ImGui::SliderFloat("World Size (m)", &s_WorldGen.BiomeCfg.WorldSize, 80.0f, 240.0f, "%.0f m");
            ImGui::SliderFloat("Peak Height (m)", &s_WorldGen.BiomeCfg.HeightScale, 8.0f, 36.0f, "%.1f m");
            ImGui::SliderInt("WFC Grid Width", &s_WorldGen.WfcCfg.Width, 5, 14);
            ImGui::SliderInt("WFC Grid Depth", &s_WorldGen.WfcCfg.Depth, 5, 14);
            if (s_WorldGen.WfcCfg.Kit != WfcKitType::HorrorCorridorDungeon) {
                ImGui::SliderInt("Building Floors", &s_WorldGen.WfcCfg.Floors, 1, 3);
            }
            ImGui::Checkbox("Auto-Frame Camera After Build", &s_WorldGen.MoveCameraOnGenerate);

            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.56f, 0.34f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.68f, 0.42f, 1.0f));
            if (ImGui::Button(ICON_FA_PLAY "  Generate Complete Playable World", ImVec2(-1.0f, 36.0f))) {
                if (scene) {
                    scene->PushUndoState();
                    const float padR = std::max(s_WorldGen.WfcCfg.Width, s_WorldGen.WfcCfg.Depth) *
                                       s_WorldGen.WfcCfg.TileSize * 0.58f + 3.0f;
                    auto sites = ProceduralBiomeGenerator::FindFlatBuildSites(s_WorldGen.BiomeCfg, padR, 2);
                    Vec3 siteCenter = sites.empty() ? Vec3(0.0f, 0.5f, 0.0f) : sites[0].Center;

                    BiomeGenConfig bCfg = s_WorldGen.BiomeCfg;
                    bCfg.FlattenPad = true;
                    bCfg.FlattenCenter = Vec2(siteCenter.x, siteCenter.z);
                    bCfg.FlattenRadius = padR;
                    bCfg.FlattenTargetHeight = std::max(siteCenter.y, bCfg.WaterLevel + 1.5f);
                    BiomeGenResult bRes = ProceduralBiomeGenerator::Generate(bCfg, *scene, renderer);

                    WfcConfig wCfg = s_WorldGen.WfcCfg;
                    wCfg.Origin = Vec3(siteCenter.x, bCfg.FlattenTargetHeight, siteCenter.z);
                    wCfg.SnapToTerrain = true;
                    wCfg.FlattenTerrainPad = false; // Already smoothly terraced during biome build!
                    WfcSolveResult wRes = WaveFunctionCollapse::GenerateAndSpawn(wCfg, *scene, renderer);

                    if (s_WorldGen.MoveCameraOnGenerate && wRes.Success) {
                        const float span = std::max(wCfg.Width, wCfg.Depth) * wCfg.TileSize * 0.62f;
                        FrameCameraLookAt(camera, wCfg.Origin + Vec3(-span, 11.5f, span), wCfg.Origin + Vec3(0.0f, 2.5f, 0.0f));
                    }

                    s_WorldGen.LastStatus = bRes.Summary + " | " + wRes.Summary;
                    ShowStatusMessage("Generated Complete Biome + WFC World!");
                    AddLog("OK", s_WorldGen.LastStatus, ImVec4(0.35f, 0.95f, 0.55f, 1.0f));
                }
            }
            ImGui::PopStyleColor(2);

            if (ImGui::Button("Clear All Generated ([Biome] + [WFC])", ImVec2(-1.0f, 0.0f))) {
                if (scene) {
                    const int c1 = ProceduralBiomeGenerator::ClearBiomeEntities(*scene);
                    const int c2 = WaveFunctionCollapse::ClearWfcEntities(*scene);
                    if (renderer) renderer->SyncPhysicsEnvironment();
                    s_WorldGen.LastStatus = "Cleared " + std::to_string(c1) + " biome props and " + std::to_string(c2) + " WFC entities.";
                    ShowStatusMessage(s_WorldGen.LastStatus);
                }
            }

            ImGui::NextColumn();
            ImGui::TextDisabled("Live Biome Map (Gold Ring = WFC Site)");
            DrawBiomeMiniMap(210.0f, true);
            ImGui::Spacing();
            ImGui::TextDisabled("WFC Ground Layout Preview");
            DrawWfcMiniMap(145.0f);
            ImGui::Columns(1);
            ImGui::EndTabItem();
        }

        // =====================================================================
        // TAB 2: PROCEDURAL BIOME GENERATOR
        // =====================================================================
        if (ImGui::BeginTabItem(ICON_FA_MOUNTAIN "  Procedural Biome")) {
            ImGui::Spacing();
            ImGui::Columns(2, "BiomeCols", false);
            ImGui::SetColumnWidth(0, 355.0f);

            ImGui::InputInt("Seed##Biome", &s_WorldGen.BiomeCfg.Seed);
            ImGui::SameLine();
            if (ImGui::Button("Random##BiomeSeed")) {
                s_WorldGen.BiomeCfg.Seed = NextRandomSeed();
            }

            int presetIdx = static_cast<int>(s_WorldGen.BiomeCfg.Preset);
            if (ImGui::Combo("Preset##Biome", &presetIdx, biomePresets, 5)) {
                s_WorldGen.BiomeCfg.Preset = static_cast<BiomeWorldPreset>(presetIdx);
            }

            ImGui::SliderInt("Resolution", &s_WorldGen.BiomeCfg.Resolution, 64, 192);
            ImGui::SliderFloat("World Size", &s_WorldGen.BiomeCfg.WorldSize, 60.0f, 260.0f, "%.0f m");
            ImGui::SliderFloat("Peak Height", &s_WorldGen.BiomeCfg.HeightScale, 4.0f, 40.0f, "%.1f m");
            ImGui::Checkbox("Enable Water Plane", &s_WorldGen.BiomeCfg.EnableWater);
            if (s_WorldGen.BiomeCfg.EnableWater) {
                ImGui::SliderFloat("Water Level (Y)", &s_WorldGen.BiomeCfg.WaterLevel, -4.0f, 6.0f, "%.2f m");
            }
            ImGui::SliderFloat("Foliage Density", &s_WorldGen.BiomeCfg.FoliageDensity, 0.0f, 2.0f, "%.2fx");
            ImGui::Checkbox("Spawn Scanned Boulders & Shrubs", &s_WorldGen.BiomeCfg.SpawnRockProps);
            ImGui::Checkbox("Apply Matching Atmosphere Mood", &s_WorldGen.BiomeCfg.ApplyAtmosphereMood);

            ImGui::Spacing();
            if (ImGui::Button(ICON_FA_MOUNTAIN "  Generate Biome World", ImVec2(-1.0f, 32.0f))) {
                if (scene) {
                    scene->PushUndoState();
                    BiomeGenConfig cfg = s_WorldGen.BiomeCfg;
                    cfg.FlattenPad = false;
                    BiomeGenResult r = ProceduralBiomeGenerator::Generate(cfg, *scene, renderer);
                    s_WorldGen.LastStatus = r.Summary;
                    ShowStatusMessage("Generated Procedural Biome World!");
                    AddLog("OK", r.Summary, ImVec4(0.35f, 0.95f, 0.55f, 1.0f));
                }
            }
            if (ImGui::Button("Clear [Biome] Props", ImVec2(-1.0f, 0.0f))) {
                if (scene) {
                    const int cleared = ProceduralBiomeGenerator::ClearBiomeEntities(*scene);
                    if (renderer) renderer->SyncPhysicsEnvironment();
                    s_WorldGen.LastStatus = "Removed " + std::to_string(cleared) + " [Biome] entities.";
                }
            }

            ImGui::NextColumn();
            ImGui::TextDisabled("Live 2D Biome Classification Map");
            DrawBiomeMiniMap(230.0f, true);
            ImGui::Spacing();
            // Compact Biome Legend
            const BiomeType legendTypes[] = {
                BiomeType::DeepWater, BiomeType::CoastalBeach, BiomeType::TropicalRainforest,
                BiomeType::MistyUpcountry, BiomeType::DrySavanna, BiomeType::AlpinePeaks, BiomeType::SteepCliff
            };
            for (BiomeType bt : legendTypes) {
                const Vec3 c = ProceduralBiomeGenerator::GetBiomePreviewColor(bt);
                ImGui::ColorButton(ProceduralBiomeGenerator::GetBiomeName(bt), ImVec4(c.x, c.y, c.z, 1.0f),
                                   ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoPicker, ImVec2(12, 12));
                ImGui::SameLine();
                ImGui::TextUnformatted(ProceduralBiomeGenerator::GetBiomeName(bt));
            }
            ImGui::Columns(1);
            ImGui::EndTabItem();
        }

        // =====================================================================
        // TAB 3: WAVE FUNCTION COLLAPSE (WFC) BUILDER
        // =====================================================================
        if (ImGui::BeginTabItem(ICON_FA_CUBES "  Wave Function Collapse (WFC)")) {
            ImGui::Spacing();
            ImGui::Columns(2, "WfcCols", false);
            ImGui::SetColumnWidth(0, 355.0f);

            ImGui::InputInt("Seed##WFC", &s_WorldGen.WfcCfg.Seed);
            ImGui::SameLine();
            if (ImGui::Button("Random##WFCSeed")) {
                s_WorldGen.WfcCfg.Seed = NextRandomSeed();
            }

            int kitIdx = static_cast<int>(s_WorldGen.WfcCfg.Kit);
            if (ImGui::Combo("Architectural Kit", &kitIdx, wfcKits, 4)) {
                s_WorldGen.WfcCfg.Kit = static_cast<WfcKitType>(kitIdx);
            }

            const int minDim = (s_WorldGen.WfcCfg.Kit == WfcKitType::HorrorCorridorDungeon) ? 5 : 4;
            ImGui::SliderInt("Grid Width (X)", &s_WorldGen.WfcCfg.Width, minDim, 16);
            ImGui::SliderInt("Grid Depth (Z)", &s_WorldGen.WfcCfg.Depth, minDim, 16);
            if (s_WorldGen.WfcCfg.Kit != WfcKitType::HorrorCorridorDungeon) {
                ImGui::SliderInt("Vertical Floors (Y)", &s_WorldGen.WfcCfg.Floors, 1, 3);
            }
            ImGui::SliderFloat("Tile Size (m)", &s_WorldGen.WfcCfg.TileSize, 3.4f, 6.4f, "%.1f m");
            ImGui::SliderFloat("Floor Height (m)", &s_WorldGen.WfcCfg.FloorHeight, 2.8f, 4.6f, "%.1f m");
            ImGui::DragFloat3("Origin (X,Y,Z)", &s_WorldGen.WfcCfg.Origin.x, 0.5f);
            ImGui::Checkbox("Snap to Terrain & Flatten Pad", &s_WorldGen.WfcCfg.SnapToTerrain);
            s_WorldGen.WfcCfg.FlattenTerrainPad = s_WorldGen.WfcCfg.SnapToTerrain;
            ImGui::Checkbox("Place Player on Walkable Tile", &s_WorldGen.WfcCfg.PlacePlayerOnWalkable);
            ImGui::Checkbox("Spawn Props & PCSS Shadow Lights", &s_WorldGen.WfcCfg.SpawnPropsAndLights);

            ImGui::Spacing();
            if (ImGui::Button(ICON_FA_CUBES "  Generate & Spawn WFC", ImVec2(-1.0f, 32.0f))) {
                if (scene) {
                    scene->PushUndoState();
                    WfcSolveResult r = WaveFunctionCollapse::GenerateAndSpawn(s_WorldGen.WfcCfg, *scene, renderer);
                    s_WorldGen.WfcPreview = r;
                    s_WorldGen.LastStatus = r.Summary;
                    if (r.Success && s_WorldGen.MoveCameraOnGenerate) {
                        if (s_WorldGen.WfcCfg.Kit == WfcKitType::HorrorCorridorDungeon && r.HasWalkableSpawn) {
                            FrameCameraLookAt(camera, r.RecommendedPlayerSpawn + Vec3(0.0f, 1.4f, 0.0f),
                                              r.RecommendedPlayerSpawn + Vec3(0.0f, 1.4f, 3.0f));
                        } else {
                            const float span = std::max(s_WorldGen.WfcCfg.Width, s_WorldGen.WfcCfg.Depth) *
                                               s_WorldGen.WfcCfg.TileSize * 0.62f;
                            FrameCameraLookAt(camera, s_WorldGen.WfcCfg.Origin + Vec3(-span, 10.5f, span),
                                              s_WorldGen.WfcCfg.Origin + Vec3(0.0f, 2.0f, 0.0f));
                        }
                    }
                    ShowStatusMessage(r.Success ? "WFC Structure Generated!" : "WFC Solve Failed!");
                    AddLog(r.Success ? "OK" : "WARN", r.Summary,
                           r.Success ? ImVec4(0.35f, 0.95f, 0.55f, 1.0f) : ImVec4(1.0f, 0.7f, 0.25f, 1.0f));
                }
            }
            if (ImGui::Button("Clear [WFC] Entities", ImVec2(-1.0f, 0.0f))) {
                if (scene) {
                    const int cleared = WaveFunctionCollapse::ClearWfcEntities(*scene);
                    if (renderer) renderer->SyncPhysicsEnvironment();
                    s_WorldGen.LastStatus = "Cleared " + std::to_string(cleared) + " [WFC] entities.";
                }
            }

            ImGui::NextColumn();
            ImGui::TextDisabled("Live WFC Constraint-Solved Grid");
            DrawWfcMiniMap(225.0f);
            ImGui::Spacing();
            ImGui::TextWrapped("Gold border = multi-story stack.\nSolved in %d attempt(s).",
                               s_WorldGen.WfcPreview.AttemptsUsed);
            ImGui::Columns(1);
            ImGui::EndTabItem();
        }

        ImGui::EndTabBar();
    }

    ImGui::Separator();
    ImGui::TextColored(ImVec4(0.85f, 0.92f, 1.0f, 1.0f), "%s", s_WorldGen.LastStatus.c_str());
    ImGui::End();
}

} // namespace Hela
