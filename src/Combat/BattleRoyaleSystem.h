#pragma once

#include <vector>
#include <array>
#include <string>
#include <memory>
#include <cstdint>
#include "../Math/HelaMath.h"
#include "../Renderer/Camera.h"
#include "../Renderer/Texture.h"

namespace Hela {

class Model;
class ParticleSystem;
class AudioEngine;
class CombatSystem;
class Terrain;

enum class BRLootType : uint8_t {
    ArmorShield = 0, // +50 Blue Armor Shield
    Medkit      = 1, // +50 Green Health
    SupplyDrop  = 2  // Golden Airdrop: +100 Shield, +100 Health, +20s Overcharged Damage
};

struct BRLootCrate {
    Vec3 Position{0.0f, 0.0f, 0.0f};
    BRLootType Type = BRLootType::ArmorShield;
    float CurrentY = 0.0f; // Used for sky airdrop descent
    float BobPhase = 0.0f;
    bool Active = true;
};

struct BRKillFeedEntry {
    std::string Killer;
    std::string Victim;
    std::string WeaponName;
    bool KillerIsLocal = false;
    bool VictimIsLocal = false;
    bool WasHeadshot = false;
    float Timer = 6.5f;
};

struct BROperator {
    std::string Name;
    Vec3 Position{0.0f, 0.0f, 0.0f};
    Vec3 Velocity{0.0f, 0.0f, 0.0f};
    Vec3 MoveTarget{0.0f, 0.0f, 0.0f};
    Vec3 ArmorColor{0.85f, 0.25f, 0.25f};
    float Yaw = 0.0f;
    float Pitch = 0.0f;
    float Health = 100.0f;
    float MaxHealth = 100.0f;
    float Shield = 50.0f;
    float MaxShield = 100.0f;
    int WeaponIndex = 0; // 0: AR-7, 1: SG-12, 2: M9, 3: 7.62 Sniper
    float StrideTimer = 0.0f;
    float FireCooldown = 0.0f;
    float RecoilTimer = 0.0f;
    float HitFlashTimer = 0.0f;
    float AIThinkTimer = 0.0f;
    float StrafeDir = 1.0f;
    int TargetOperatorIdx = -1; // -1 = Player, >=0 = Another Operator
    bool Alive = true;
    bool IsNetworkPeer = false;
    uint32_t NetPeerID = 0;
    float LastNetPacketTime = 0.0f;
    float RadarBlipTimer = 0.0f; // Shows on minimap briefly after firing
};

class BattleRoyaleSystem {
private:
    static constexpr size_t NUM_OPERATORS = 11; // 11 Operators + 1 Local Player = 12 Players
    static constexpr size_t MAX_LOOT_CRATES = 24;

    std::array<BROperator, NUM_OPERATORS> m_Operators;
    std::array<BRLootCrate, MAX_LOOT_CRATES> m_LootCrates;
    std::vector<BRKillFeedEntry> m_KillFeed;

    bool m_Enabled = false;
    bool m_Initialized = false;

    // Local Player Battle Royale Stats
    float m_PlayerShield = 75.0f;
    float m_PlayerMaxShield = 100.0f;
    int m_PlayerKills = 0;
    float m_PlayerDamageDealt = 0.0f;
    float m_DamageBoostTimer = 0.0f;
    int m_AliveCount = 12;
    int m_PlayerPlacement = 1;
    bool m_VictoryRoyale = false;
    bool m_MatchEnded = false;
    float m_MatchTime = 0.0f;

    // Elimination & Pickup Notification Banner
    std::string m_EliminationBannerText;
    float m_EliminationBannerTimer = 0.0f;
    std::string m_PickupToastText;
    float m_PickupToastTimer = 0.0f;

    // Shrinking Blue Storm Zone State
    Vec3 m_ZoneCenter{0.0f, 0.0f, 0.0f};
    float m_CurrentZoneRadius = 68.0f;
    float m_StartZoneRadius = 68.0f;
    float m_TargetZoneRadius = 48.0f;
    int m_StormPhase = 1;
    float m_StormPhaseTimer = 30.0f;
    float m_StormPhaseDuration = 30.0f;
    bool m_ZoneShrinking = false;
    bool m_PlayerInStorm = false;
    float m_StormDamageTickTimer = 0.0f;
    float m_AirdropSpawnTimer = 22.0f;

    // Shared 3D Meshes for Operators & Weapons & Crates
    std::shared_ptr<Model> m_MeshHead;
    std::shared_ptr<Model> m_MeshChest;
    std::shared_ptr<Model> m_MeshSpine;
    std::shared_ptr<Model> m_MeshPelvis;
    std::shared_ptr<Model> m_MeshUpperArmL;
    std::shared_ptr<Model> m_MeshLowerArmL;
    std::shared_ptr<Model> m_MeshHandL;
    std::shared_ptr<Model> m_MeshUpperArmR;
    std::shared_ptr<Model> m_MeshLowerArmR;
    std::shared_ptr<Model> m_MeshHandR;
    std::shared_ptr<Model> m_MeshThighL;
    std::shared_ptr<Model> m_MeshCalfL;
    std::shared_ptr<Model> m_MeshFootL;
    std::shared_ptr<Model> m_MeshThighR;
    std::shared_ptr<Model> m_MeshCalfR;
    std::shared_ptr<Model> m_MeshFootR;

    std::shared_ptr<Model> m_WeaponAR7;
    std::shared_ptr<Model> m_WeaponSG12;
    std::shared_ptr<Model> m_WeaponPistol;
    std::shared_ptr<Model> m_WeaponSniper;
    std::shared_ptr<Model> m_LootCrateModel;

    std::unique_ptr<Texture2D> m_TexArmorRed;
    std::unique_ptr<Texture2D> m_TexArmorBlue;
    std::unique_ptr<Texture2D> m_TexArmorGold;
    std::unique_ptr<Texture2D> m_TexArmorEmerald;
    std::unique_ptr<Texture2D> m_TexDarkJoint;
    std::unique_ptr<Texture2D> m_TexStormEnergy;
    std::unique_ptr<Texture2D> m_TexFlatNormal;

    // Storm Ring Cylinder Geometry
    unsigned int m_StormRingVAO = 0;
    unsigned int m_StormRingVBO = 0;
    int m_StormRingVertexCount = 0;

    // ENet + UDP LAN / Loopback Multiplayer Networking
    uintptr_t m_UdpSocket = ~static_cast<uintptr_t>(0);
    void* m_EnetHost = nullptr;
    void* m_EnetPeer = nullptr;
    bool m_IsNetHost = false;
    bool m_EnetGlobalInit = false;
    uint32_t m_LocalPeerID = 0;
    float m_NetBroadcastTimer = 0.0f;
    int m_ConnectedNetPeers = 0;
    bool m_NetInitialized = false;
    uint32_t m_LastDamageSourcePeer = 0;
    float m_LastReceivedDamageAmount = 0.0f;
    bool m_LastReceivedHeadshot = false;

    void InitNetworking();
    void ShutdownNetworking();
    void UpdateNetworking(float deltaTime, const Camera3D& camera, float playerHealth, int equippedWeapon, bool justFired);
    void BroadcastDamageEvent(uint32_t targetPeerID, float damage, bool headshot);
    void HandleIncomingPacket(const void* pktData, size_t pktSize);
    void BuildStormRingMesh();
    void SpawnLootCrate(const Vec3& pos, BRLootType type, float startHeightOffset = 0.0f);
    void AddKillFeed(const std::string& killer, const std::string& victim, int weaponIdx, bool killerLocal, bool victimLocal, bool headshot);
    [[nodiscard]] const char* GetWeaponShortName(int weaponIdx) const noexcept;

public:
    BattleRoyaleSystem();
    ~BattleRoyaleSystem();

    bool Initialize();
    void ResetMatch(Camera3D* camera = nullptr, CombatSystem* combat = nullptr);

    void SetEnabled(bool enabled) noexcept { m_Enabled = enabled; }
    [[nodiscard]] bool IsEnabled() const noexcept { return m_Enabled; }

    void Update(float deltaTime, Camera3D& camera, CombatSystem* combat,
                ParticleSystem* particles, AudioEngine* audio, const Terrain* terrain);

    // Raycast bullet against all alive Battle Royale operators (Body + Headshot detection)
    bool CheckBulletHit(const Vec3& rayOrigin, const Vec3& rayDir, float maxRange,
                        float baseDamage, int weaponIndex,
                        Vec3& outHitPoint, Vec3& outHitNormal,
                        CombatSystem* combat, ParticleSystem* particles,
                        AudioEngine* audio, Camera3D* camera);

    // Absorbs incoming damage with Player Armor Shield first; returns remaining damage for HP
    float AbsorbPlayerDamage(float incomingDamage);

    void Render3D(unsigned int shaderProgram, int locModel, int locMetallic, int locRoughness,
                  int locAO, int locEmissive, int locUseTriplanar, const Camera3D& camera, bool isShadowPass);

    void RenderHUD(const Camera3D& camera, const Mat4& view, const Mat4& projection,
                   CombatSystem* combat, float screenWidth, float screenHeight);

    [[nodiscard]] float GetPlayerShield() const noexcept { return m_PlayerShield; }
    [[nodiscard]] float GetPlayerMaxShield() const noexcept { return m_PlayerMaxShield; }
    [[nodiscard]] int GetAliveCount() const noexcept { return m_AliveCount; }
    [[nodiscard]] int GetPlayerKills() const noexcept { return m_PlayerKills; }
    [[nodiscard]] bool IsVictoryRoyale() const noexcept { return m_VictoryRoyale; }
    [[nodiscard]] bool IsMatchEnded() const noexcept { return m_MatchEnded; }
    [[nodiscard]] float GetDamageMultiplier() const noexcept { return m_DamageBoostTimer > 0.0f ? 1.35f : 1.0f; }
    [[nodiscard]] int GetConnectedNetPeers() const noexcept { return m_ConnectedNetPeers; }

    // ENet Reliable + Unsequenced Multiplayer Session API
    bool StartMultiplayerHost(uint16_t port = 27016);
    bool ConnectMultiplayerClient(const std::string& address = "127.0.0.1", uint16_t port = 27016);
    void SendStateSnapshot(const Vec3& pos, float yaw, float pitch, float playerHealth, int equippedWeapon, bool justFired);
    void SendReliableDamageEvent(uint32_t targetPeerID, float damage, bool headshot);
    void PumpMultiplayerEvents(float deltaTime);
    [[nodiscard]] uint32_t GetLocalPeerID() const noexcept { return m_LocalPeerID; }
    [[nodiscard]] uint32_t GetLastDamageSourcePeer() const noexcept { return m_LastDamageSourcePeer; }
    [[nodiscard]] float GetLastReceivedDamageAmount() const noexcept { return m_LastReceivedDamageAmount; }
    [[nodiscard]] bool GetLastReceivedHeadshot() const noexcept { return m_LastReceivedHeadshot; }
    [[nodiscard]] bool IsEnetActive() const noexcept { return m_EnetHost != nullptr; }
};

} // namespace Hela
