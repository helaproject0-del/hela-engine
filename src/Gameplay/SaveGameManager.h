#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <fstream>
#include <filesystem>
#include "../Math/HelaMath.h"
#include "../Scene/Scene.h"
#include "../Combat/CombatSystem.h"

namespace Hela {

struct SaveGameBinaryData {
    char Magic[8] = {'H', 'S', 'A', 'V', 'E', '0', '1', '\0'};
    uint64_t ChecksumFNV1a = 0;
    float PlayerPos[3] = {0.0f, 1.0f, 0.0f};
    float PlayerYaw = 0.0f;
    float PlayerPitch = 0.0f;
    float PlayerHealth = 100.0f;
    float PlayerMaxHealth = 100.0f;
    float TimeOfDay = 12.0f;
    int SlotCounts[5] = {0, 0, 0, 0, 0};
    char ScenePath[128] = {0};
    char Objective[128] = {0};
};

// =============================================================================
// HELA Checksum-Verified Binary Save / Load Checkpoint Manager (.hela_save)
// =============================================================================
class SaveGameManager {
public:
    static uint64_t ComputeChecksum(const SaveGameBinaryData& d) noexcept {
        uint64_t h = 14695981039346656037ULL;
        const uint8_t* ptr = reinterpret_cast<const uint8_t*>(&d.PlayerPos[0]);
        const size_t len = sizeof(SaveGameBinaryData) - offsetof(SaveGameBinaryData, PlayerPos);
        for (size_t i = 0; i < len; ++i) {
            h ^= static_cast<uint64_t>(ptr[i]);
            h *= 1099511628211ULL;
        }
        return h ^ 0x9E3779B97F4A7C15ULL;
    }

    static bool SaveSlot(const std::string& slotName,
                         Scene* scene,
                         const Vec3& playerPos,
                         float yaw, float pitch,
                         float timeOfDay,
                         CombatSystem* combat)
    {
        namespace fs = std::filesystem;
        std::error_code ec;
        fs::create_directories("saves", ec);

        SaveGameBinaryData data{};
        data.PlayerPos[0] = playerPos.x;
        data.PlayerPos[1] = playerPos.y;
        data.PlayerPos[2] = playerPos.z;
        data.PlayerYaw = yaw;
        data.PlayerPitch = pitch;
        data.TimeOfDay = timeOfDay;

        if (combat) {
            data.PlayerHealth = combat->GetPlayerHealth();
            data.PlayerMaxHealth = combat->GetPlayerMaxHealth();
        }

        if (scene) {
            std::strncpy(data.ScenePath, scene->GetCurrentScenePath().c_str(), sizeof(data.ScenePath) - 1);
            std::strncpy(data.Objective, scene->GetObjective().c_str(), sizeof(data.Objective) - 1);
            for (const auto& ent : scene->GetEntities()) {
                if (ent.IsPlayer) {
                    for (int i = 0; i < 5; ++i) {
                        data.SlotCounts[i] = ent.Inventory.Slots[i].Count;
                    }
                    break;
                }
            }
        }

        data.ChecksumFNV1a = ComputeChecksum(data);

        const std::string path = "saves/" + slotName + ".hela_save";
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) return false;
        out.write(reinterpret_cast<const char*>(&data), sizeof(SaveGameBinaryData));
        out.close();
        return true;
    }

    static bool LoadSlot(const std::string& slotName,
                         Scene* scene,
                         Vec3& outPlayerPos,
                         float& outYaw, float& outPitch,
                         float& outTimeOfDay,
                         CombatSystem* combat)
    {
        const std::string path = "saves/" + slotName + ".hela_save";
        std::ifstream in(path, std::ios::binary);
        if (!in.is_open()) return false;

        SaveGameBinaryData data{};
        if (!in.read(reinterpret_cast<char*>(&data), sizeof(SaveGameBinaryData))) return false;
        if (std::memcmp(data.Magic, "HSAVE01", 7) != 0) return false;
        if (data.ChecksumFNV1a != ComputeChecksum(data)) return false;

        outPlayerPos = {data.PlayerPos[0], data.PlayerPos[1], data.PlayerPos[2]};
        outYaw = data.PlayerYaw;
        outPitch = data.PlayerPitch;
        outTimeOfDay = data.TimeOfDay;

        if (combat && data.PlayerMaxHealth > 0.0f) {
            const float cur = combat->GetPlayerHealth();
            if (data.PlayerHealth > cur) {
                combat->HealPlayer(data.PlayerHealth - cur);
            }
        }

        if (scene) {
            if (data.Objective[0] != '\0') {
                scene->SetObjective(data.Objective);
            }
            for (auto& ent : scene->GetEntities()) {
                if (ent.IsPlayer) {
                    ent.Transform.Position = outPlayerPos;
                    for (int i = 0; i < 5; ++i) {
                        ent.Inventory.Slots[i].Count = data.SlotCounts[i];
                    }
                    break;
                }
            }
        }
        return true;
    }
};

} // namespace Hela
