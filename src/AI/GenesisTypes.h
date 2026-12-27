#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Hela::Genesis {

enum class AssetSource : uint8_t {
    Procedural = 0,
    PolyHavenCC0 = 1,
    LocalAI = 2,
    Project = 3
};

enum class OperationType : uint8_t {
    SpawnEntity = 0,
    BatchSpawnEntities,
    SetupTerrain,
    SetWorldSettings,
    CreateMaterial,
    CreateScript,
    CreateQuest,
    CreateDialogue,
    ConfigureHUD,
    SetCamera,
    SearchFreeAssets,
    ImportAsset
};

struct AssetSpec {
    std::string Name;
    std::string Category;
    std::string Style;
    std::string Material;
    AssetSource Source = AssetSource::Procedural;
    uint32_t VariationCount = 1;
    uint32_t Seed = 0;
    bool GenerateCollision = true;
    bool GenerateLODs = true;
    std::string License = "HELA-generated";
    std::string Provenance;
};

struct WorldIntent {
    std::string Title;
    std::string Genre;
    std::string Biome;
    std::string Weather;
    std::string TimeOfDay;
    std::vector<std::string> GameplayGoals;
    std::vector<std::string> RequiredAssets;
    std::vector<std::string> Quests;
    std::vector<std::string> Dialogues;
};

struct GenesisOperation {
    OperationType Type = OperationType::SpawnEntity;
    std::string ToolName;
    std::string Label;
    std::string ArgumentsJson;
    std::vector<AssetSpec> Assets;
    bool Required = true;
};

struct GenesisPlan {
    std::string PlanID;
    std::string OriginalPrompt;
    WorldIntent Intent;
    std::vector<GenesisOperation> Operations;
    std::vector<std::string> Warnings;
    uint32_t EstimatedEntityCount = 0;
    uint32_t EstimatedAssetCount = 0;
    bool Validated = false;
    bool Applied = false;

    [[nodiscard]] bool HasRequiredOperations() const noexcept {
        for (const auto& operation : Operations) {
            if (operation.Required) return true;
        }
        return false;
    }
};

} // namespace Hela::Genesis
