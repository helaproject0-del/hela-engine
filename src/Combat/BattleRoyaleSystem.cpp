#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <enet/enet.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <enet/enet.h>
#endif

#include "BattleRoyaleSystem.h"
#include "CombatSystem.h"
#include "../Renderer/Model.h"
#include "../Renderer/ParticleSystem.h"
#include "../Renderer/Terrain.h"
#include "../Audio/AudioEngine.h"
#include "../Vendor/imgui/imgui.h"
#include <glad/glad.h>
#include <cmath>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

namespace Hela {

namespace {

#pragma pack(push, 1)
struct BRNetPacket {
    uint32_t Magic = 0x48454C41; // "HELA"
    uint32_t PeerID = 0;
    uint8_t  PacketType = 0;     // 0 = StateSync, 1 = DamageEvent
    uint8_t  WeaponIdx = 0;
    uint8_t  FiredShot = 0;
    uint8_t  HeadshotFlag = 0;
    float    PosX = 0.0f;
    float    PosY = 0.0f;
    float    PosZ = 0.0f;
    float    Yaw = 0.0f;
    float    Pitch = 0.0f;
    float    Health = 100.0f;
    float    Shield = 75.0f;
    uint32_t TargetPeerID = 0;
    float    DamageAmount = 0.0f;
};
#pragma pack(pop)

static const char* s_OperatorNames[11] = {
    "Kusal_SL",
    "ViperX_LK",
    "ShadowRecon",
    "Ravindu_99",
    "GhostSniper",
    "Dhanushka_PRO",
    "ApexPredator",
    "CyberSamurai",
    "SniperWolf",
    "NightHawk_SL",
    "BlazeFury"
};

} // namespace

BattleRoyaleSystem::BattleRoyaleSystem() {
    static std::atomic<uint32_t> s_PeerCounter{1};
    const uint32_t seq = s_PeerCounter.fetch_add(1u, std::memory_order_relaxed);
    const uint64_t ticks = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    m_LocalPeerID = static_cast<uint32_t>((ticks ^ (static_cast<uint64_t>(seq) * 0x9E3779B97F4A7C15ull)) & 0xFFFFFFFFull);
    if (m_LocalPeerID == 0) m_LocalPeerID = seq | 0x13370000u;
}

BattleRoyaleSystem::~BattleRoyaleSystem() {
    ShutdownNetworking();
    if (m_StormRingVAO) glDeleteVertexArrays(1, &m_StormRingVAO);
    if (m_StormRingVBO) glDeleteBuffers(1, &m_StormRingVBO);
}

const char* BattleRoyaleSystem::GetWeaponShortName(int weaponIdx) const noexcept {
    switch (weaponIdx) {
        case 0: return "AR-7 Vanguard";
        case 1: return "SG-12 Breacher";
        case 2: return "M9 Tactical";
        case 3: return "7.62 Sniper";
        default: return "AR-7 Vanguard";
    }
}

void BattleRoyaleSystem::InitNetworking() {
    if (m_NetInitialized) return;
    if (enet_initialize() == 0) {
        m_EnetGlobalInit = true;
    }
#if defined(_WIN32)
    WSADATA wsaData{};
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        return;
    }

    SOCKET sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock != INVALID_SOCKET) {
        BOOL reuse = TRUE;
        setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
        BOOL bcast = TRUE;
        setsockopt(sock, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&bcast), sizeof(bcast));

        u_long nonBlocking = 1;
        ioctlsocket(sock, FIONBIO, &nonBlocking);

        sockaddr_in bindAddr{};
        bindAddr.sin_family = AF_INET;
        bindAddr.sin_port = htons(27015);
        bindAddr.sin_addr.s_addr = INADDR_ANY;
        bind(sock, reinterpret_cast<sockaddr*>(&bindAddr), sizeof(bindAddr));

        m_UdpSocket = static_cast<uintptr_t>(sock);
    }
    m_NetInitialized = true;
#endif
}

void BattleRoyaleSystem::ShutdownNetworking() {
    if (m_EnetPeer) {
        enet_peer_disconnect_now(static_cast<ENetPeer*>(m_EnetPeer), 0);
        m_EnetPeer = nullptr;
    }
    if (m_EnetHost) {
        enet_host_destroy(static_cast<ENetHost*>(m_EnetHost));
        m_EnetHost = nullptr;
    }
    m_IsNetHost = false;
    if (m_EnetGlobalInit) {
        enet_deinitialize();
        m_EnetGlobalInit = false;
    }
#if defined(_WIN32)
    if (m_UdpSocket != ~static_cast<uintptr_t>(0)) {
        closesocket(static_cast<SOCKET>(m_UdpSocket));
        m_UdpSocket = ~static_cast<uintptr_t>(0);
    }
    if (m_NetInitialized) {
        WSACleanup();
        m_NetInitialized = false;
    }
#endif
}

bool BattleRoyaleSystem::StartMultiplayerHost(uint16_t port) {
    if (!m_EnetGlobalInit) {
        if (enet_initialize() != 0) return false;
        m_EnetGlobalInit = true;
    }
    if (m_EnetPeer) {
        enet_peer_disconnect_now(static_cast<ENetPeer*>(m_EnetPeer), 0);
        m_EnetPeer = nullptr;
    }
    if (m_EnetHost) {
        enet_host_destroy(static_cast<ENetHost*>(m_EnetHost));
        m_EnetHost = nullptr;
    }

    ENetAddress addr{};
    addr.host = ENET_HOST_ANY;
    addr.port = port;
    ENetHost* host = enet_host_create(&addr, 16, 2, 0, 0);
    if (!host) return false;

    m_EnetHost = host;
    m_IsNetHost = true;
    m_NetInitialized = true;
    return true;
}

bool BattleRoyaleSystem::ConnectMultiplayerClient(const std::string& address, uint16_t port) {
    if (!m_EnetGlobalInit) {
        if (enet_initialize() != 0) return false;
        m_EnetGlobalInit = true;
    }
    if (m_EnetPeer) {
        enet_peer_disconnect_now(static_cast<ENetPeer*>(m_EnetPeer), 0);
        m_EnetPeer = nullptr;
    }
    if (m_EnetHost) {
        enet_host_destroy(static_cast<ENetHost*>(m_EnetHost));
        m_EnetHost = nullptr;
    }

    ENetHost* client = enet_host_create(nullptr, 1, 2, 0, 0);
    if (!client) return false;

    ENetAddress remote{};
    enet_address_set_host(&remote, address.empty() ? "127.0.0.1" : address.c_str());
    remote.port = port;

    ENetPeer* peer = enet_host_connect(client, &remote, 2, 0);
    if (!peer) {
        enet_host_destroy(client);
        return false;
    }

    m_EnetHost = client;
    m_EnetPeer = peer;
    m_IsNetHost = false;
    m_NetInitialized = true;
    return true;
}

void BattleRoyaleSystem::HandleIncomingPacket(const void* pktData, size_t pktSize) {
    if (!pktData || pktSize != sizeof(BRNetPacket)) return;
    BRNetPacket recvPkt{};
    std::memcpy(&recvPkt, pktData, sizeof(BRNetPacket));
    if (recvPkt.Magic != 0x48454C41 || recvPkt.PeerID == m_LocalPeerID) return;

    if (recvPkt.PacketType == 0) {
        int slot = -1;
        for (size_t i = 0; i < NUM_OPERATORS; ++i) {
            if (m_Operators[i].IsNetworkPeer && m_Operators[i].NetPeerID == recvPkt.PeerID) {
                slot = static_cast<int>(i);
                break;
            }
        }
        if (slot < 0) {
            for (size_t i = 0; i < NUM_OPERATORS; ++i) {
                if (!m_Operators[i].IsNetworkPeer) {
                    slot = static_cast<int>(i);
                    m_Operators[i].IsNetworkPeer = true;
                    m_Operators[i].NetPeerID = recvPkt.PeerID;
                    char netName[32];
                    std::snprintf(netName, sizeof(netName), "NET_Player_%02X", recvPkt.PeerID & 0xFFu);
                    m_Operators[i].Name = netName;
                    break;
                }
            }
        }
        if (slot >= 0) {
            BROperator& op = m_Operators[slot];
            op.LastNetPacketTime = 0.0f;
            op.Position = Vec3(recvPkt.PosX, recvPkt.PosY, recvPkt.PosZ);
            op.Yaw = recvPkt.Yaw;
            op.Pitch = recvPkt.Pitch;
            op.Health = recvPkt.Health;
            op.Shield = recvPkt.Shield;
            op.WeaponIndex = std::clamp(static_cast<int>(recvPkt.WeaponIdx), 0, 3);
            op.Alive = (recvPkt.Health > 0.0f);
            if (recvPkt.FiredShot) {
                op.RecoilTimer = 1.0f;
                op.RadarBlipTimer = 2.5f;
            }
        }
    } else if (recvPkt.PacketType == 1) {
        m_LastDamageSourcePeer = recvPkt.PeerID;
        m_LastReceivedDamageAmount = recvPkt.DamageAmount;
        m_LastReceivedHeadshot = (recvPkt.HeadshotFlag != 0);
        if (recvPkt.TargetPeerID == m_LocalPeerID || recvPkt.TargetPeerID == 0) {
            AbsorbPlayerDamage(recvPkt.DamageAmount);
        }
    }
}

void BattleRoyaleSystem::SendStateSnapshot(const Vec3& pos, float yaw, float pitch, float playerHealth, int equippedWeapon, bool justFired) {
    BRNetPacket pkt{};
    pkt.Magic = 0x48454C41;
    pkt.PeerID = m_LocalPeerID;
    pkt.PacketType = 0;
    pkt.WeaponIdx = static_cast<uint8_t>(std::clamp(equippedWeapon, 0, 3));
    pkt.FiredShot = justFired ? 1 : 0;
    pkt.PosX = pos.x;
    pkt.PosY = pos.y;
    pkt.PosZ = pos.z;
    pkt.Yaw = yaw;
    pkt.Pitch = pitch;
    pkt.Health = playerHealth;
    pkt.Shield = m_PlayerShield;

    if (m_EnetHost) {
        ENetPacket* ep = enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_UNSEQUENCED);
        if (ep) {
            enet_host_broadcast(static_cast<ENetHost*>(m_EnetHost), 0, ep);
            enet_host_flush(static_cast<ENetHost*>(m_EnetHost));
        }
    }
#if defined(_WIN32)
    if (m_UdpSocket != ~static_cast<uintptr_t>(0)) {
        sockaddr_in bcastAddr{};
        bcastAddr.sin_family = AF_INET;
        bcastAddr.sin_port = htons(27015);
        bcastAddr.sin_addr.s_addr = INADDR_BROADCAST;
        sendto(static_cast<SOCKET>(m_UdpSocket), reinterpret_cast<const char*>(&pkt), sizeof(pkt), 0,
               reinterpret_cast<const sockaddr*>(&bcastAddr), sizeof(bcastAddr));
    }
#endif
}

void BattleRoyaleSystem::SendReliableDamageEvent(uint32_t targetPeerID, float damage, bool headshot) {
    BroadcastDamageEvent(targetPeerID, damage, headshot);
}

void BattleRoyaleSystem::BroadcastDamageEvent(uint32_t targetPeerID, float damage, bool headshot) {
    BRNetPacket pkt{};
    pkt.Magic = 0x48454C41;
    pkt.PeerID = m_LocalPeerID;
    pkt.PacketType = 1; // DamageEvent (reliable ENet channel 1)
    pkt.TargetPeerID = targetPeerID;
    pkt.DamageAmount = damage;
    pkt.HeadshotFlag = headshot ? 1 : 0;

    if (m_EnetHost) {
        ENetPacket* ep = enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_RELIABLE);
        if (ep) {
            enet_host_broadcast(static_cast<ENetHost*>(m_EnetHost), 1, ep);
            enet_host_flush(static_cast<ENetHost*>(m_EnetHost));
        }
    }
#if defined(_WIN32)
    if (m_UdpSocket != ~static_cast<uintptr_t>(0) && targetPeerID != 0) {
        sockaddr_in dest{};
        dest.sin_family = AF_INET;
        dest.sin_port = htons(27015);
        dest.sin_addr.s_addr = INADDR_BROADCAST;
        sendto(static_cast<SOCKET>(m_UdpSocket), reinterpret_cast<const char*>(&pkt), sizeof(pkt), 0,
               reinterpret_cast<const sockaddr*>(&dest), sizeof(dest));
    }
#endif
}

void BattleRoyaleSystem::PumpMultiplayerEvents(float deltaTime) {
    if (m_EnetHost) {
        ENetHost* host = static_cast<ENetHost*>(m_EnetHost);
        ENetEvent event{};
        while (enet_host_service(host, &event, 0) > 0) {
            switch (event.type) {
                case ENET_EVENT_TYPE_RECEIVE:
                    if (event.packet) {
                        HandleIncomingPacket(event.packet->data, event.packet->dataLength);
                        enet_packet_destroy(event.packet);
                    }
                    break;
                case ENET_EVENT_TYPE_DISCONNECT:
                    if (event.peer == m_EnetPeer) m_EnetPeer = nullptr;
                    break;
                default:
                    break;
            }
        }
    }

#if defined(_WIN32)
    if (m_UdpSocket != ~static_cast<uintptr_t>(0)) {
        BRNetPacket recvPkt{};
        sockaddr_in fromAddr{};
        int fromLen = sizeof(fromAddr);
        for (int iter = 0; iter < 16; ++iter) {
            int bytes = recvfrom(static_cast<SOCKET>(m_UdpSocket), reinterpret_cast<char*>(&recvPkt), sizeof(recvPkt), 0,
                                 reinterpret_cast<sockaddr*>(&fromAddr), &fromLen);
            if (bytes != sizeof(BRNetPacket)) break;
            HandleIncomingPacket(&recvPkt, sizeof(recvPkt));
        }
    }
#endif

    int activePeers = 0;
    for (size_t i = 0; i < NUM_OPERATORS; ++i) {
        if (m_Operators[i].IsNetworkPeer) {
            m_Operators[i].LastNetPacketTime += deltaTime;
            if (m_Operators[i].LastNetPacketTime < 5.0f) {
                ++activePeers;
            } else {
                m_Operators[i].IsNetworkPeer = false;
            }
        }
    }
    m_ConnectedNetPeers = activePeers;
}

void BattleRoyaleSystem::UpdateNetworking(float deltaTime, const Camera3D& camera, float playerHealth, int equippedWeapon, bool justFired) {
    if (!m_NetInitialized && !m_EnetHost) return;

    m_NetBroadcastTimer += deltaTime;
    if (m_NetBroadcastTimer >= 0.05f || justFired) {
        m_NetBroadcastTimer = 0.0f;
        SendStateSnapshot(camera.GetPlayerPosition(), camera.GetYaw(), camera.GetPitch(),
                          playerHealth, equippedWeapon, justFired);
    }

    PumpMultiplayerEvents(deltaTime);
}

void BattleRoyaleSystem::BuildStormRingMesh() {
    if (m_StormRingVAO != 0) return;

    struct StormVert {
        Vec3 Pos;
        Vec3 Normal;
        Vec3 Color;
        Vec2 UV;
        Vec3 Tangent;
    };

    constexpr int segments = 64;
    std::vector<StormVert> verts;
    verts.reserve(segments * 6);

    for (int i = 0; i < segments; ++i) {
        float a0 = (static_cast<float>(i) / segments) * 2.0f * PI;
        float a1 = (static_cast<float>(i + 1) / segments) * 2.0f * PI;

        float x0 = std::sin(a0), z0 = std::cos(a0);
        float x1 = std::sin(a1), z1 = std::cos(a1);

        Vec3 n0(-x0, 0.0f, -z0);
        Vec3 n1(-x1, 0.0f, -z1);
        Vec3 t0(z0, 0.0f, -x0);
        Vec3 col(0.10f, 0.72f, 1.0f);

        float u0 = static_cast<float>(i) / segments;
        float u1 = static_cast<float>(i + 1) / segments;

        StormVert b0{{x0, -2.0f, z0}, n0, col, {u0, 0.0f}, t0};
        StormVert b1{{x1, -2.0f, z1}, n1, col, {u1, 0.0f}, t0};
        StormVert top0{{x0, 22.0f, z0}, n0, col, {u0, 1.0f}, t0};
        StormVert top1{{x1, 22.0f, z1}, n1, col, {u1, 1.0f}, t0};

        verts.push_back(b0);
        verts.push_back(b1);
        verts.push_back(top1);

        verts.push_back(b0);
        verts.push_back(top1);
        verts.push_back(top0);
    }

    m_StormRingVertexCount = static_cast<int>(verts.size());
    glGenVertexArrays(1, &m_StormRingVAO);
    glGenBuffers(1, &m_StormRingVBO);

    glBindVertexArray(m_StormRingVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_StormRingVBO);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(StormVert), verts.data(), GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(StormVert), (void*)offsetof(StormVert, Pos));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(StormVert), (void*)offsetof(StormVert, Normal));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(StormVert), (void*)offsetof(StormVert, Color));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(StormVert), (void*)offsetof(StormVert, UV));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(StormVert), (void*)offsetof(StormVert, Tangent));
    glBindVertexArray(0);
}

bool BattleRoyaleSystem::Initialize() {
    if (m_Initialized) return true;

    // Load UE4 Mannequin limbs for 3D Battle Royale Operators
    m_MeshHead      = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/head.obj");
    m_MeshChest     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/chest.obj");
    m_MeshSpine     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/spine.obj");
    m_MeshPelvis    = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/pelvis.obj");
    m_MeshUpperArmL = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/upperarm_l.obj");
    m_MeshLowerArmL = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/lowerarm_l.obj");
    m_MeshHandL     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/hand_l.obj");
    m_MeshUpperArmR = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/upperarm_r.obj");
    m_MeshLowerArmR = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/lowerarm_r.obj");
    m_MeshHandR     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/hand_r.obj");
    m_MeshThighL    = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/thigh_l.obj");
    m_MeshCalfL     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/calf_l.obj");
    m_MeshFootL     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/foot_l.obj");
    m_MeshThighR    = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/thigh_r.obj");
    m_MeshCalfR     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/calf_r.obj");
    m_MeshFootR     = ModelManager::GetOrLoadModel("assets/models/ue4_mannequin/foot_r.obj");

    // Load 4 Ballistic Weapons & Loot Crate Model
    m_WeaponAR7      = ModelManager::GetOrLoadModel("assets/models/weapons/ar7/SM_AR7_Vanguard.obj");
    m_WeaponSG12     = ModelManager::GetOrLoadModel("assets/models/weapons/sg12/SM_SG12_Breacher.obj");
    m_WeaponPistol   = ModelManager::GetOrLoadModel("assets/models/polyhaven/service_pistol/service_pistol_1k.gltf");
    m_WeaponSniper   = ModelManager::GetOrLoadModel("assets/models/polyhaven/bolt_action_rifle_7_62/bolt_action_rifle_7_62_1k.gltf");
    m_LootCrateModel = ModelManager::GetOrLoadModel("assets/models/polyhaven/ammo_box/ammo_box_1k.gltf");

    auto makeSolidTex = [](uint8_t r, uint8_t g, uint8_t b) {
        std::array<uint8_t, 16> px{};
        for (int i = 0; i < 4; ++i) {
            px[i * 4 + 0] = r;
            px[i * 4 + 1] = g;
            px[i * 4 + 2] = b;
            px[i * 4 + 3] = 255;
        }
        auto tex = std::make_unique<Texture2D>();
        tex->LoadFromMemory(2, 2, px.data());
        return tex;
    };

    m_TexArmorRed     = makeSolidTex(210, 42, 48);
    m_TexArmorBlue    = makeSolidTex(35, 135, 235);
    m_TexArmorGold    = makeSolidTex(235, 180, 42);
    m_TexArmorEmerald = makeSolidTex(40, 195, 110);
    m_TexDarkJoint    = makeSolidTex(38, 42, 48);
    m_TexStormEnergy  = makeSolidTex(25, 185, 255);
    m_TexFlatNormal   = makeSolidTex(128, 128, 255);

    BuildStormRingMesh();
    InitNetworking();
    ResetMatch();

    m_Initialized = true;
    return true;
}

void BattleRoyaleSystem::SpawnLootCrate(const Vec3& pos, BRLootType type, float startHeightOffset) {
    for (auto& crate : m_LootCrates) {
        if (!crate.Active) {
            crate.Position = pos;
            crate.CurrentY = pos.y + startHeightOffset;
            crate.Type = type;
            crate.BobPhase = static_cast<float>(std::rand() % 628) * 0.01f;
            crate.Active = true;
            return;
        }
    }
}

void BattleRoyaleSystem::AddKillFeed(const std::string& killer, const std::string& victim, int weaponIdx,
                                     bool killerLocal, bool victimLocal, bool headshot) {
    BRKillFeedEntry entry;
    entry.Killer = killer;
    entry.Victim = victim;
    entry.WeaponName = GetWeaponShortName(weaponIdx);
    entry.KillerIsLocal = killerLocal;
    entry.VictimIsLocal = victimLocal;
    entry.WasHeadshot = headshot;
    entry.Timer = 7.0f;
    m_KillFeed.insert(m_KillFeed.begin(), entry);
    if (m_KillFeed.size() > 6) {
        m_KillFeed.pop_back();
    }
}

void BattleRoyaleSystem::ResetMatch(Camera3D* camera, CombatSystem* combat) {
    m_PlayerShield = 75.0f;
    m_PlayerMaxShield = 100.0f;
    m_PlayerKills = 0;
    m_PlayerDamageDealt = 0.0f;
    m_DamageBoostTimer = 0.0f;
    m_AliveCount = 12;
    m_PlayerPlacement = 1;
    m_VictoryRoyale = false;
    m_MatchEnded = false;
    m_MatchTime = 0.0f;
    m_EliminationBannerTimer = 0.0f;
    m_PickupToastTimer = 0.0f;
    m_KillFeed.clear();

    m_ZoneCenter = {0.0f, 0.0f, 0.0f};
    m_CurrentZoneRadius = 68.0f;
    m_StartZoneRadius = 68.0f;
    m_TargetZoneRadius = 48.0f;
    m_StormPhase = 1;
    m_StormPhaseTimer = 28.0f;
    m_StormPhaseDuration = 28.0f;
    m_ZoneShrinking = false;
    m_PlayerInStorm = false;
    m_StormDamageTickTimer = 0.0f;
    m_AirdropSpawnTimer = 18.0f;

    if (combat) {
        combat->Reset();
    }
    if (camera) {
        float spawnY = Terrain::SampleAlpineElevationAt(0.0f, 10.5f) + 1.80f;
        camera->SetPosition({0.0f, spawnY, 10.5f});
    }

    // Spawn 11 Tactical Operators in a wide ring around the island POIs
    for (size_t i = 0; i < NUM_OPERATORS; ++i) {
        BROperator& op = m_Operators[i];
        op.Name = s_OperatorNames[i];
        float angle = (static_cast<float>(i) / static_cast<float>(NUM_OPERATORS)) * 2.0f * PI + 0.25f;
        float radius = 24.0f + static_cast<float>((i * 7) % 26);
        float sx = std::cos(angle) * radius;
        float sz = std::sin(angle) * radius;
        float sy = Terrain::SampleAlpineElevationAt(sx, sz);

        op.Position = {sx, sy, sz};
        op.Velocity = {0.0f, 0.0f, 0.0f};
        op.MoveTarget = {sx * 0.5f, sy, sz * 0.5f};
        op.Yaw = ToDegrees(std::atan2(-sx, -sz));
        op.Pitch = 0.0f;
        op.Health = 100.0f;
        op.MaxHealth = 100.0f;
        op.Shield = 50.0f;
        op.MaxShield = 100.0f;
        op.WeaponIndex = static_cast<int>(i % 4);
        op.StrideTimer = static_cast<float>(i) * 1.1f;
        op.FireCooldown = 1.5f + static_cast<float>(i % 3) * 0.6f;
        op.RecoilTimer = 0.0f;
        op.HitFlashTimer = 0.0f;
        op.AIThinkTimer = 0.5f + static_cast<float>(i) * 0.15f;
        op.StrafeDir = (i % 2 == 0) ? 1.0f : -1.0f;
        op.TargetOperatorIdx = -1;
        op.Alive = true;
        op.IsNetworkPeer = false;
        op.NetPeerID = 0;
        op.RadarBlipTimer = 0.0f;
    }

    // Populate Supply Crates & Loot Boxes across the Island POIs
    for (auto& crate : m_LootCrates) {
        crate.Active = false;
    }

    const Vec2 crateSpots[14] = {
        { 0.0f,   0.0f},  { 4.5f,  -4.0f}, {-4.5f,   4.0f},
        { 0.0f, -20.0f},  {-18.0f,  6.0f}, { 18.0f, -5.0f},
        { 5.0f,  21.0f},  {-14.0f, -15.0f},{ 15.0f,  14.0f},
        {-24.0f,  9.0f},  { 24.0f, -8.0f}, {-8.0f,  24.0f},
        { 11.0f, -25.0f}, {-22.0f, -6.0f}
    };
    for (int i = 0; i < 14; ++i) {
        float cx = crateSpots[i].x;
        float cz = crateSpots[i].y;
        float cy = Terrain::SampleAlpineElevationAt(cx, cz);
        BRLootType ltype = (i == 0 || i == 9) ? BRLootType::SupplyDrop :
                           ((i % 2 == 0) ? BRLootType::ArmorShield : BRLootType::Medkit);
        SpawnLootCrate({cx, cy, cz}, ltype, 0.0f);
    }

    m_PickupToastText = "DROPPED INTO ISLAND WARZONE // 12 PLAYERS ALIVE!";
    m_PickupToastTimer = 4.5f;
}

float BattleRoyaleSystem::AbsorbPlayerDamage(float incomingDamage) {
    if (!m_Enabled || incomingDamage <= 0.0f || m_PlayerShield <= 0.0f) {
        return incomingDamage;
    }
    float absorbed = std::min(m_PlayerShield, incomingDamage);
    m_PlayerShield -= absorbed;
    return incomingDamage - absorbed;
}

bool BattleRoyaleSystem::CheckBulletHit(const Vec3& rayOrigin, const Vec3& rayDir, float maxRange,
                                        float baseDamage, int weaponIndex,
                                        Vec3& outHitPoint, Vec3& outHitNormal,
                                        CombatSystem* combat, ParticleSystem* particles,
                                        AudioEngine* audio, Camera3D* camera) {
    if (!m_Enabled || m_MatchEnded) return false;

    int bestIdx = -1;
    float bestDist = maxRange;
    bool bestHeadshot = false;
    Vec3 bestPt{};

    for (size_t i = 0; i < NUM_OPERATORS; ++i) {
        const BROperator& op = m_Operators[i];
        if (!op.Alive) continue;

        // 1. Check Head Sphere Hitbox (center at y + 1.62m, radius 0.28m)
        Vec3 headCenter = op.Position + Vec3(0.0f, 1.62f, 0.0f);
        Vec3 toHead = headCenter - rayOrigin;
        float projHead = Vec3::Dot(toHead, rayDir);
        if (projHead > 0.4f && projHead < bestDist) {
            Vec3 closestHead = rayOrigin + rayDir * projHead;
            if ((closestHead - headCenter).Length() <= 0.30f) {
                bestDist = projHead;
                bestIdx = static_cast<int>(i);
                bestHeadshot = true;
                bestPt = closestHead;
                continue;
            }
        }

        // 2. Check Torso/Body Capsule Hitbox (center at y + 0.95m, radius 0.48m, height 1.75m)
        Vec3 bodyCenter = op.Position + Vec3(0.0f, 0.95f, 0.0f);
        Vec3 toBody = bodyCenter - rayOrigin;
        float projBody = Vec3::Dot(toBody, rayDir);
        if (projBody > 0.4f && projBody < bestDist) {
            Vec3 closestBody = rayOrigin + rayDir * projBody;
            float dx = closestBody.x - op.Position.x;
            float dz = closestBody.z - op.Position.z;
            float horizDist = std::sqrt(dx * dx + dz * dz);
            float relY = closestBody.y - op.Position.y;
            if (horizDist <= 0.48f && relY >= -0.10f && relY <= 1.82f) {
                bestDist = projBody;
                bestIdx = static_cast<int>(i);
                bestHeadshot = (relY >= 1.44f);
                bestPt = closestBody;
            }
        }
    }

    if (bestIdx < 0) return false;

    BROperator& target = m_Operators[bestIdx];
    outHitPoint = bestPt;
    outHitNormal = (bestPt - (target.Position + Vec3(0.0f, 1.0f, 0.0f))).Normalized();

    float dmgMult = GetDamageMultiplier() * (bestHeadshot ? 2.0f : 1.0f);
    float finalDmg = baseDamage * dmgMult;
    m_PlayerDamageDealt += finalDmg;

    // Deplete target shield first, then health
    if (target.Shield > 0.0f) {
        float sAbsorb = std::min(target.Shield, finalDmg);
        target.Shield -= sAbsorb;
        finalDmg -= sAbsorb;
    }
    target.Health = std::max(0.0f, target.Health - finalDmg);
    target.HitFlashTimer = 0.22f;
    target.TargetOperatorIdx = -1; // Aggro onto player when shot!

    if (target.IsNetworkPeer) {
        BroadcastDamageEvent(target.NetPeerID, baseDamage * dmgMult, bestHeadshot);
    }

    if (combat) {
        SpellElement elem = bestHeadshot ? SpellElement::VoidCrimson :
                            (target.Shield > 0.0f ? SpellElement::CyberArcane : SpellElement::SolarGold);
        combat->SpawnDamageNumber(bestPt + Vec3(0.0f, 0.25f, 0.0f),
                                  static_cast<int>( std::round(baseDamage * dmgMult) ),
                                  bestHeadshot, elem);
    }

    if (particles) {
        particles->SpawnImpactSparks(bestPt, outHitNormal,
                                     bestHeadshot ? Vec4(1.0f, 0.20f, 0.20f, 1.0f) : Vec4(0.20f, 0.85f, 1.0f, 1.0f),
                                     bestHeadshot ? 28 : 16);
    }

    if (target.Health <= 0.0f) {
        target.Alive = false;
        m_PlayerKills++;
        AddKillFeed("YOU", target.Name, weaponIndex, true, false, bestHeadshot);

        m_EliminationBannerText = "ELIMINATED  " + target.Name + (bestHeadshot ? "  [HEADSHOT!]" : "") +
                                  "   //   KILLS: " + std::to_string(m_PlayerKills);
        m_EliminationBannerTimer = 3.6f;

        // Drop a Loot Crate at the eliminated operator's position
        BRLootType dropType = (m_PlayerShield < 60.0f) ? BRLootType::ArmorShield : BRLootType::Medkit;
        SpawnLootCrate(target.Position, dropType, 0.0f);

        if (audio) {
            audio->PlayDummyHit(target.Position, true);
        }
        if (camera) {
            camera->AddTrauma(0.28f);
        }
    }

    return true;
}

void BattleRoyaleSystem::Update(float deltaTime, Camera3D& camera, CombatSystem* combat,
                                ParticleSystem* particles, AudioEngine* audio, const Terrain* terrain) {
    if (!m_Enabled) return;
    if (!m_Initialized) Initialize();

    m_MatchTime += deltaTime;
    if (m_EliminationBannerTimer > 0.0f) m_EliminationBannerTimer = std::max(0.0f, m_EliminationBannerTimer - deltaTime);
    if (m_PickupToastTimer > 0.0f) m_PickupToastTimer = std::max(0.0f, m_PickupToastTimer - deltaTime);
    if (m_DamageBoostTimer > 0.0f) m_DamageBoostTimer = std::max(0.0f, m_DamageBoostTimer - deltaTime);

    for (auto it = m_KillFeed.begin(); it != m_KillFeed.end();) {
        it->Timer -= deltaTime;
        if (it->Timer <= 0.0f) {
            it = m_KillFeed.erase(it);
        } else {
            ++it;
        }
    }

    float playerHp = combat ? combat->GetPlayerHealth() : 100.0f;
    UpdateNetworking(deltaTime, camera, playerHp, 0, false);

    // Count alive operators + player
    int aliveOps = 0;
    for (const auto& op : m_Operators) {
        if (op.Alive) ++aliveOps;
    }
    bool playerAlive = (!combat || !combat->IsPlayerDead());
    m_AliveCount = aliveOps + (playerAlive ? 1 : 0);

    if (!m_MatchEnded) {
        if (!playerAlive) {
            m_PlayerPlacement = aliveOps + 1;
            m_VictoryRoyale = false;
            m_MatchEnded = true;
        } else if (aliveOps == 0) {
            m_PlayerPlacement = 1;
            m_VictoryRoyale = true;
            m_MatchEnded = true;
            m_EliminationBannerText = "#1 VICTORY ROYALE! // ISLAND CHAMPION!";
            m_EliminationBannerTimer = 10.0f;
        }
    }

    // -------------------------------------------------------------------------
    // 1. Shrinking Blue Storm Zone Logic (4 Progressive Phases)
    // -------------------------------------------------------------------------
    if (!m_MatchEnded && m_StormPhase <= 4) {
        m_StormPhaseTimer -= deltaTime;
        if (!m_ZoneShrinking) {
            if (m_StormPhaseTimer <= 0.0f) {
                m_ZoneShrinking = true;
                m_StartZoneRadius = m_CurrentZoneRadius;
                m_StormPhaseDuration = 22.0f;
                m_StormPhaseTimer = m_StormPhaseDuration;
                m_PickupToastText = "WARNING: STORM ZONE IS SHRINKING! MOVE TO SAFE ZONE!";
                m_PickupToastTimer = 4.0f;
            }
        } else {
            float t = 1.0f - std::clamp(m_StormPhaseTimer / std::max(0.01f, m_StormPhaseDuration), 0.0f, 1.0f);
            m_CurrentZoneRadius = m_StartZoneRadius + (m_TargetZoneRadius - m_StartZoneRadius) * t;
            if (m_StormPhaseTimer <= 0.0f) {
                m_CurrentZoneRadius = m_TargetZoneRadius;
                m_ZoneShrinking = false;
                m_StormPhase++;
                if (m_StormPhase == 2)      m_TargetZoneRadius = 32.0f;
                else if (m_StormPhase == 3) m_TargetZoneRadius = 18.0f;
                else if (m_StormPhase == 4) m_TargetZoneRadius = 9.0f;
                m_StormPhaseDuration = 25.0f;
                m_StormPhaseTimer = m_StormPhaseDuration;
            }
        }
    }

    // Check if Local Player is outside the Safe Zone
    Vec3 playerPos = camera.GetPlayerPosition();
    float playerDistFromCenter = std::sqrt((playerPos.x - m_ZoneCenter.x) * (playerPos.x - m_ZoneCenter.x) +
                                           (playerPos.z - m_ZoneCenter.z) * (playerPos.z - m_ZoneCenter.z));
    m_PlayerInStorm = (playerDistFromCenter > m_CurrentZoneRadius);
    if (m_PlayerInStorm && playerAlive && !m_MatchEnded && combat) {
        m_StormDamageTickTimer += deltaTime;
        if (m_StormDamageTickTimer >= 1.0f) {
            m_StormDamageTickTimer = 0.0f;
            float stormDmg = 2.0f + static_cast<float>(m_StormPhase) * 1.5f;
            combat->DamagePlayer(stormDmg, Vec3(0.0f, 0.0f, 0.0f), camera);
        }
    } else {
        m_StormDamageTickTimer = 0.0f;
    }

    // -------------------------------------------------------------------------
    // 2. Periodic Golden Sky Airdrop Spawner & Crate Pickup Logic
    // -------------------------------------------------------------------------
    m_AirdropSpawnTimer -= deltaTime;
    if (m_AirdropSpawnTimer <= 0.0f && !m_MatchEnded) {
        m_AirdropSpawnTimer = 32.0f;
        float dropAngle = static_cast<float>(std::rand() % 628) * 0.01f;
        float dropRad = std::min(m_CurrentZoneRadius * 0.55f, 26.0f);
        float dx = std::cos(dropAngle) * dropRad;
        float dz = std::sin(dropAngle) * dropRad;
        float dy = terrain ? terrain->GetHeightAt(dx, dz) : Terrain::SampleAlpineElevationAt(dx, dz);
        SpawnLootCrate({dx, dy, dz}, BRLootType::SupplyDrop, 26.0f);
        m_PickupToastText = "SUPPLY AIRDROP INCOMING! LOOK FOR THE GOLDEN SKY BEACON!";
        m_PickupToastTimer = 4.5f;
    }

    for (auto& crate : m_LootCrates) {
        if (!crate.Active) continue;
        crate.BobPhase += deltaTime * 3.0f;
        if (crate.CurrentY > crate.Position.y) {
            crate.CurrentY = std::max(crate.Position.y, crate.CurrentY - deltaTime * 5.5f);
        }

        // Check player pickup distance (within 2.25m)
        float distSq = (playerPos.x - crate.Position.x) * (playerPos.x - crate.Position.x) +
                       (playerPos.z - crate.Position.z) * (playerPos.z - crate.Position.z);
        if (distSq <= 2.25f * 2.25f && std::abs(playerPos.y - crate.CurrentY) <= 2.8f && playerAlive) {
            if (crate.Type == BRLootType::ArmorShield) {
                if (m_PlayerShield < m_PlayerMaxShield) {
                    m_PlayerShield = std::min(m_PlayerMaxShield, m_PlayerShield + 50.0f);
                    crate.Active = false;
                    m_PickupToastText = "+50 ARMOR SHIELD PLATES EQUIPPED!";
                    m_PickupToastTimer = 3.0f;
                    if (audio) audio->PlayRelicCommune();
                }
            } else if (crate.Type == BRLootType::Medkit) {
                if (combat && combat->GetPlayerHealth() < combat->GetPlayerMaxHealth()) {
                    combat->HealPlayer(50.0f);
                    crate.Active = false;
                    m_PickupToastText = "+50 COMBAT MEDKIT APPLIED!";
                    m_PickupToastTimer = 3.0f;
                    if (audio) audio->PlayRelicCommune();
                } else if (m_PlayerShield < m_PlayerMaxShield) {
                    m_PlayerShield = std::min(m_PlayerMaxShield, m_PlayerShield + 35.0f);
                    crate.Active = false;
                    m_PickupToastText = "+35 TACTICAL SHIELD BOOSTER!";
                    m_PickupToastTimer = 3.0f;
                    if (audio) audio->PlayRelicCommune();
                }
            } else if (crate.Type == BRLootType::SupplyDrop) {
                m_PlayerShield = m_PlayerMaxShield;
                if (combat) combat->HealPlayer(100.0f);
                m_DamageBoostTimer = 25.0f;
                crate.Active = false;
                m_PickupToastText = "GOLDEN AIRDROP CLAIMED! [100 SHIELD + 100 HP + OVERCHARGED WEAPONS!]";
                m_PickupToastTimer = 4.2f;
                if (audio) audio->PlayRelicCommune();
            }
        }
    }

    // -------------------------------------------------------------------------
    // 3. Update 11 Tactical Operators (Movement, Safe-Zone Navigation & Gunfights)
    // -------------------------------------------------------------------------
    for (size_t i = 0; i < NUM_OPERATORS; ++i) {
        BROperator& op = m_Operators[i];
        if (!op.Alive) continue;

        if (op.HitFlashTimer > 0.0f) op.HitFlashTimer = std::max(0.0f, op.HitFlashTimer - deltaTime);
        if (op.RecoilTimer > 0.0f)   op.RecoilTimer   = std::max(0.0f, op.RecoilTimer - deltaTime * 5.0f);
        if (op.RadarBlipTimer > 0.0f)op.RadarBlipTimer= std::max(0.0f, op.RadarBlipTimer - deltaTime);
        if (op.FireCooldown > 0.0f)  op.FireCooldown  -= deltaTime;

        if (op.IsNetworkPeer) {
            op.StrideTimer += deltaTime * 6.0f;
            continue;
        }

        // AI Decision & Target Selection
        op.AIThinkTimer -= deltaTime;
        if (op.AIThinkTimer <= 0.0f) {
            op.AIThinkTimer = 1.1f + static_cast<float>(std::rand() % 100) * 0.01f;
            op.StrafeDir = (std::rand() % 2 == 0) ? 1.0f : -1.0f;

            // Find closest alive opponent (either Player or another AI Operator)
            float closestDist = (playerPos - op.Position).Length();
            int bestTarget = -1; // -1 = Local Player

            // Slightly weight bot-vs-bot engagements when bots are closer to each other than the player
            for (size_t j = 0; j < NUM_OPERATORS; ++j) {
                if (i == j || !m_Operators[j].Alive) continue;
                float d = (m_Operators[j].Position - op.Position).Length();
                if (d * 0.85f < closestDist) {
                    closestDist = d;
                    bestTarget = static_cast<int>(j);
                }
            }
            op.TargetOperatorIdx = bestTarget;

            // If outside Safe Zone, prioritize running into the Safe Zone!
            float distFromZone = std::sqrt(op.Position.x * op.Position.x + op.Position.z * op.Position.z);
            if (distFromZone > m_CurrentZoneRadius * 0.82f) {
                float inwardAngle = std::atan2(-op.Position.z, -op.Position.x) +
                                    ((static_cast<float>(std::rand() % 100) - 50.0f) * 0.008f);
                float runDist = m_CurrentZoneRadius * 0.55f;
                op.MoveTarget = {std::cos(inwardAngle) * runDist, 0.0f, std::sin(inwardAngle) * runDist};
            } else {
                Vec3 tgtPos = (op.TargetOperatorIdx < 0) ? playerPos : m_Operators[op.TargetOperatorIdx].Position;
                Vec3 toTgt = tgtPos - op.Position;
                float d = toTgt.Length();
                if (d > 16.0f) {
                    op.MoveTarget = op.Position + toTgt.Normalized() * 10.0f;
                } else {
                    // Tactical combat strafe around current position
                    Vec3 perp(-toTgt.z, 0.0f, toTgt.x);
                    if (perp.LengthSquared() > 0.001f) perp = perp.Normalized();
                    op.MoveTarget = op.Position + perp * (op.StrafeDir * 5.5f);
                }
            }
        }

        // Move toward MoveTarget while clamping to Terrain height
        Vec3 toMove = op.MoveTarget - op.Position;
        toMove.y = 0.0f;
        float moveDist = toMove.Length();
        float moveSpeed = 3.8f;
        if (moveDist > 0.6f && !m_MatchEnded) {
            Vec3 moveDir = toMove / moveDist;
            op.Position.x += moveDir.x * moveSpeed * deltaTime;
            op.Position.z += moveDir.z * moveSpeed * deltaTime;
            op.StrideTimer += deltaTime * 8.2f;
        } else {
            op.StrideTimer += deltaTime * 1.5f;
        }

        float groundY = terrain ? terrain->GetHeightAt(op.Position.x, op.Position.z)
                                : Terrain::SampleAlpineElevationAt(op.Position.x, op.Position.z);
        op.Position.y = groundY;

        // Storm damage to bots outside the safe zone
        float botZoneDist = std::sqrt(op.Position.x * op.Position.x + op.Position.z * op.Position.z);
        if (botZoneDist > m_CurrentZoneRadius && !m_MatchEnded) {
            op.Health -= deltaTime * 3.5f;
            if (op.Health <= 0.0f) {
                op.Alive = false;
                AddKillFeed("THE STORM", op.Name, 0, false, false, false);
                continue;
            }
        }

        // Aim toward active target
        Vec3 targetPos = (op.TargetOperatorIdx >= 0 && m_Operators[op.TargetOperatorIdx].Alive)
                         ? m_Operators[op.TargetOperatorIdx].Position
                         : playerPos;
        Vec3 toTarget = targetPos - op.Position;
        float distToTarget = toTarget.Length();
        if (distToTarget > 0.2f) {
            float desiredYaw = ToDegrees(std::atan2(toTarget.x, toTarget.z));
            float diff = desiredYaw - op.Yaw;
            while (diff > 180.0f)  diff -= 360.0f;
            while (diff < -180.0f) diff += 360.0f;
            op.Yaw += diff * std::min(1.0f, deltaTime * 9.0f);
            op.Pitch = std::clamp(ToDegrees(std::asin(std::clamp(toTarget.y / distToTarget, -0.7f, 0.7f))), -35.0f, 35.0f);
        }

        // Fire Weapon when in range!
        if (op.FireCooldown <= 0.0f && distToTarget < 46.0f && !m_MatchEnded) {
            op.FireCooldown = (op.WeaponIndex == 0) ? (0.45f + (std::rand() % 40) * 0.01f) :
                              (op.WeaponIndex == 1) ? 1.25f :
                              (op.WeaponIndex == 2) ? 0.65f : 1.75f;
            op.RecoilTimer = 1.0f;
            op.RadarBlipTimer = 2.6f;

            Vec3 muzzle = op.Position + Vec3(std::sin(ToRadians(op.Yaw)) * 0.45f, 1.28f, std::cos(ToRadians(op.Yaw)) * 0.45f);
            Vec3 aimSpot = targetPos + Vec3(0.0f, 1.15f, 0.0f);
            // Add realistic human dispersion
            float spread = 0.9f;
            aimSpot.x += ((static_cast<float>(std::rand() % 200) - 100.0f) * 0.01f) * spread;
            aimSpot.y += ((static_cast<float>(std::rand() % 200) - 100.0f) * 0.01f) * spread;
            aimSpot.z += ((static_cast<float>(std::rand() % 200) - 100.0f) * 0.01f) * spread;

            if (particles) {
                particles->SpawnMuzzleFlash(muzzle, (aimSpot - muzzle).Normalized(), 0.75f);
                particles->SpawnBulletTracer(muzzle, aimSpot, Vec4(1.0f, 0.72f, 0.25f, 1.0f));
            }
            if (audio && (playerPos - op.Position).Length() < 55.0f) {
                audio->PlayGunshot(op.WeaponIndex, muzzle);
            }

            // Accuracy roll based on distance
            float hitChance = std::clamp(0.45f - (distToTarget / 95.0f), 0.12f, 0.45f);
            float roll = static_cast<float>(std::rand() % 1000) * 0.001f;
            if (roll < hitChance) {
                float shotDmg = (op.WeaponIndex == 3) ? 22.0f : (op.WeaponIndex == 1 ? 14.0f : 8.0f);
                if (op.TargetOperatorIdx >= 0 && m_Operators[op.TargetOperatorIdx].Alive) {
                    BROperator& victim = m_Operators[op.TargetOperatorIdx];
                    if (victim.Shield > 0.0f) {
                        float sa = std::min(victim.Shield, shotDmg);
                        victim.Shield -= sa;
                        shotDmg -= sa;
                    }
                    victim.Health -= shotDmg;
                    victim.HitFlashTimer = 0.20f;
                    if (victim.Health <= 0.0f) {
                        victim.Alive = false;
                        AddKillFeed(op.Name, victim.Name, op.WeaponIndex, false, false, (std::rand() % 4 == 0));
                        SpawnLootCrate(victim.Position, BRLootType::ArmorShield, 0.0f);
                    }
                } else if (playerAlive && combat) {
                    float remainingHpDmg = AbsorbPlayerDamage(shotDmg);
                    if (remainingHpDmg > 0.0f) {
                        Vec3 kb = (playerPos - op.Position).Normalized() * 0.3f;
                        combat->DamagePlayer(remainingHpDmg, kb, camera);
                        if (combat->IsPlayerDead()) {
                            AddKillFeed(op.Name, "YOU", op.WeaponIndex, false, true, false);
                        }
                    } else {
                        camera.AddTrauma(0.10f);
                    }
                }
            }
        }
    }
}

void BattleRoyaleSystem::Render3D(unsigned int shaderProgram, int locModel, int locMetallic, int locRoughness,
                                  int locAO, int locEmissive, int locUseTriplanar,
                                  const Camera3D& camera, bool isShadowPass) {
    if (!m_Enabled || !m_Initialized) return;

    int locUseORM = isShadowPass ? -1 : glGetUniformLocation(shaderProgram, "uUseMetallicRoughnessMap");
    if (locUseTriplanar >= 0) glUniform1f(locUseTriplanar, 0.0f);
    if (locUseORM >= 0)       glUniform1f(locUseORM, 0.0f);
    if (m_TexFlatNormal) m_TexFlatNormal->Bind(1);

    auto drawPart = [&](const std::shared_ptr<Model>& mesh, const Mat4& mat,
                        Texture2D* tex, float metallic, float roughness, float emissive) {
        if (!mesh || !mesh->IsLoaded()) return;
        if (!isShadowPass) {
            if (locUseORM >= 0) glUniform1f(locUseORM, 0.0f);
            if (m_TexFlatNormal) m_TexFlatNormal->Bind(1);
            if (tex) tex->Bind(0);
            if (locMetallic >= 0)  glUniform1f(locMetallic, metallic);
            if (locRoughness >= 0) glUniform1f(locRoughness, roughness);
            if (locAO >= 0)        glUniform1f(locAO, 1.0f);
            if (locEmissive >= 0)  glUniform1f(locEmissive, emissive);
        }
        glUniformMatrix4fv(locModel, 1, GL_FALSE, mat.Data());
        mesh->Draw();
    };

    // -------------------------------------------------------------------------
    // 1. Render All Alive 3D Tactical Operators + Equipped 3D Weapons
    // -------------------------------------------------------------------------
    for (size_t i = 0; i < NUM_OPERATORS; ++i) {
        const BROperator& op = m_Operators[i];
        if (!op.Alive) continue;

        Texture2D* armorTex = m_TexArmorRed.get();
        if (i % 4 == 1)      armorTex = m_TexArmorBlue.get();
        else if (i % 4 == 2) armorTex = m_TexArmorGold.get();
        else if (i % 4 == 3) armorTex = m_TexArmorEmerald.get();

        float hitGlow = (op.HitFlashTimer > 0.0f) ? 3.5f : 0.0f;
        float phase = op.StrideTimer;
        float bob = std::abs(std::sin(phase)) * 0.035f;

        Mat4 root = Mat4::Translation({op.Position.x, op.Position.y + bob, op.Position.z}) *
                    Mat4::RotateY(ToRadians(op.Yaw));

        Mat4 pelvisMat = root * Mat4::Translation({0.0f, 0.9757f, 0.0019f});
        drawPart(m_MeshPelvis, pelvisMat, armorTex, 0.85f, 0.28f, hitGlow);

        Mat4 spineMat = pelvisMat * Mat4::Translation({0.0f, 0.1328f, -0.0081f});
        drawPart(m_MeshSpine, spineMat, m_TexDarkJoint.get(), 0.80f, 0.35f, hitGlow);

        Mat4 chestMat = spineMat * Mat4::Translation({0.0f, 0.1945f, -0.0178f});
        drawPart(m_MeshChest, chestMat, armorTex, 0.90f, 0.25f, hitGlow);

        Mat4 headMat = chestMat * Mat4::Translation({0.0f, 0.3016f, -0.0029f}) *
                       Mat4::RotateX(ToRadians(-op.Pitch * 0.5f));
        drawPart(m_MeshHead, headMat, armorTex, 0.92f, 0.22f, hitGlow + 0.25f);

        // Tactical Two-Handed Rifle / Pistol Arms
        float recoil = op.RecoilTimer * 0.35f;
        Mat4 shoulderR = chestMat * Mat4::Translation({0.2667f, 0.2157f, 0.0966f}) *
                         Quat::FromEuler(-0.72f + recoil, -0.14f, 0.08f).ToMat4();
        drawPart(m_MeshUpperArmR, shoulderR, armorTex, 0.85f, 0.28f, hitGlow);

        Mat4 elbowR = shoulderR * Mat4::Translation({0.1456f, -0.2200f, 0.0180f}) *
                      Quat::FromEuler(-0.92f - recoil * 0.45f, 0.0f, 0.0f).ToMat4();
        drawPart(m_MeshLowerArmR, elbowR, armorTex, 0.85f, 0.28f, hitGlow);

        Mat4 handR = elbowR * Mat4::Translation({0.2608f, -0.2342f, -0.1467f});
        drawPart(m_MeshHandR, handR, m_TexDarkJoint.get(), 0.80f, 0.35f, hitGlow);

        Mat4 shoulderL = chestMat * Mat4::Translation({-0.2667f, 0.2157f, 0.0966f}) *
                         Quat::FromEuler(-0.52f + recoil * 0.3f, 0.36f, -0.32f).ToMat4();
        drawPart(m_MeshUpperArmL, shoulderL, armorTex, 0.85f, 0.28f, hitGlow);

        Mat4 elbowL = shoulderL * Mat4::Translation({-0.1456f, -0.2200f, 0.0180f}) *
                      Quat::FromEuler(-1.22f, 0.0f, 0.0f).ToMat4();
        drawPart(m_MeshLowerArmL, elbowL, armorTex, 0.85f, 0.28f, hitGlow);

        Mat4 handL = elbowL * Mat4::Translation({-0.2608f, -0.2342f, -0.1467f});
        drawPart(m_MeshHandL, handL, m_TexDarkJoint.get(), 0.80f, 0.35f, hitGlow);

        // Articulated Striding Legs
        float legSwing = std::sin(phase) * 0.55f;
        float kneeL = std::max(0.0f, -std::cos(phase) * 0.65f);
        float kneeR = std::max(0.0f,  std::cos(phase) * 0.65f);

        Mat4 hipL = pelvisMat * Mat4::Translation({-0.1114f, -0.0400f, -0.0023f}) *
                    Mat4::RotateX(legSwing);
        drawPart(m_MeshThighL, hipL, armorTex, 0.85f, 0.28f, hitGlow);
        Mat4 calfL = hipL * Mat4::Translation({-0.0327f, -0.3515f, 0.0225f}) *
                     Mat4::RotateX(kneeL);
        drawPart(m_MeshCalfL, calfL, armorTex, 0.85f, 0.28f, hitGlow);
        Mat4 footL = calfL * Mat4::Translation({-0.0209f, -0.4027f, -0.0369f});
        drawPart(m_MeshFootL, footL, m_TexDarkJoint.get(), 0.80f, 0.35f, hitGlow);

        Mat4 hipR = pelvisMat * Mat4::Translation({0.1114f, -0.0400f, -0.0023f}) *
                    Mat4::RotateX(-legSwing);
        drawPart(m_MeshThighR, hipR, armorTex, 0.85f, 0.28f, hitGlow);
        Mat4 calfR = hipR * Mat4::Translation({0.0327f, -0.3515f, 0.0225f}) *
                     Mat4::RotateX(kneeR);
        drawPart(m_MeshCalfR, calfR, armorTex, 0.85f, 0.28f, hitGlow);
        Mat4 footR = calfR * Mat4::Translation({0.0209f, -0.4027f, -0.0369f});
        drawPart(m_MeshFootR, footR, m_TexDarkJoint.get(), 0.80f, 0.35f, hitGlow);

        // Equipped 3D Ballistic Weapon in Operator's Shoulder Pocket
        float yawRad = ToRadians(op.Yaw);
        Vec3 opFwd = {std::sin(yawRad), 0.0f, std::cos(yawRad)};
        Vec3 opRight = {std::cos(yawRad), 0.0f, -std::sin(yawRad)};
        Vec3 worldUp = {0.0f, 1.0f, 0.0f};
        Vec3 gripPos = op.Position + opRight * 0.18f + worldUp * (1.16f + bob) + opFwd * 0.26f;

        Mat4 weaponBasis;
        weaponBasis.m[0]  = opRight.x; weaponBasis.m[1]  = opRight.y; weaponBasis.m[2]  = opRight.z; weaponBasis.m[3]  = 0.0f;
        weaponBasis.m[4]  = worldUp.x; weaponBasis.m[5]  = worldUp.y; weaponBasis.m[6]  = worldUp.z; weaponBasis.m[7]  = 0.0f;
        weaponBasis.m[8]  = opFwd.x;   weaponBasis.m[9]  = opFwd.y;   weaponBasis.m[10] = opFwd.z;   weaponBasis.m[11] = 0.0f;
        weaponBasis.m[12] = gripPos.x; weaponBasis.m[13] = gripPos.y; weaponBasis.m[14] = gripPos.z; weaponBasis.m[15] = 1.0f;

        std::shared_ptr<Model> wpnModel = m_WeaponAR7;
        Mat4 wpnMat = weaponBasis * Mat4::RotateX(ToRadians(-90.0f));
        if (op.WeaponIndex == 1) {
            wpnModel = m_WeaponSG12;
            wpnMat = weaponBasis * Mat4::RotateX(ToRadians(-90.0f));
        } else if (op.WeaponIndex == 2) {
            wpnModel = m_WeaponPistol;
            wpnMat = weaponBasis * Mat4::RotateY(ToRadians(-90.0f)) * Mat4::Scale({1.15f, 1.15f, 1.15f});
        } else if (op.WeaponIndex == 3) {
            wpnModel = m_WeaponSniper;
            wpnMat = weaponBasis * Mat4::RotateY(ToRadians(-90.0f));
        }

        if (wpnModel && wpnModel->IsLoaded()) {
            glUniformMatrix4fv(locModel, 1, GL_FALSE, wpnMat.Data());
            if (!isShadowPass) {
                if (locMetallic >= 0)  glUniform1f(locMetallic, 0.85f);
                if (locRoughness >= 0) glUniform1f(locRoughness, 0.35f);
                if (locAO >= 0)        glUniform1f(locAO, 1.0f);
                if (locEmissive >= 0)  glUniform1f(locEmissive, 0.0f);
                wpnModel->BindCustomTextures();
            }
            wpnModel->Draw(shaderProgram);
        }
    }

    // -------------------------------------------------------------------------
    // 2. Render Glowing Supply Crates, Armor Cases & Sky Airdrops
    // -------------------------------------------------------------------------
    if (m_LootCrateModel && m_LootCrateModel->IsLoaded()) {
        for (const auto& crate : m_LootCrates) {
            if (!crate.Active) continue;
            float hover = std::sin(crate.BobPhase) * 0.06f;
            float scale = (crate.Type == BRLootType::SupplyDrop) ? 3.2f : 2.3f;
            Mat4 crateMat = Mat4::Translation({crate.Position.x, crate.CurrentY + 0.12f + hover, crate.Position.z}) *
                            Mat4::RotateY(crate.BobPhase * 0.6f) *
                            Mat4::Scale({scale, scale, scale});
            glUniformMatrix4fv(locModel, 1, GL_FALSE, crateMat.Data());
            if (!isShadowPass) {
                m_LootCrateModel->BindCustomTextures();
                if (m_LootCrateModel->GetRoughnessMap() && m_LootCrateModel->GetRoughnessMap()->GetRendererID() != 0) {
                    m_LootCrateModel->GetRoughnessMap()->Bind(5);
                    if (locUseORM >= 0) glUniform1f(locUseORM, 1.0f);
                } else {
                    if (locUseORM >= 0) glUniform1f(locUseORM, 0.0f);
                }
                float crateGlow = (crate.Type == BRLootType::SupplyDrop) ? 0.18f : 0.0f;
                if (locMetallic >= 0)  glUniform1f(locMetallic, 0.45f);
                if (locRoughness >= 0) glUniform1f(locRoughness, 0.45f);
                if (locEmissive >= 0)  glUniform1f(locEmissive, crateGlow);
            }
            m_LootCrateModel->Draw(shaderProgram);
        }
    }

    if (locUseORM >= 0) glUniform1f(locUseORM, 0.0f);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    (void)camera;
}

void BattleRoyaleSystem::RenderHUD(const Camera3D& camera, const Mat4& view, const Mat4& projection,
                                   CombatSystem* combat, float screenWidth, float screenHeight) {
    if (!m_Enabled || !m_Initialized) return;
    if (!ImGui::GetCurrentContext()) return;

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    Vec3 playerPos = camera.GetPlayerPosition();
    Mat4 viewProj = projection * view;

    // -------------------------------------------------------------------------
    // 0. 3D Terrain-Hugging Storm Zone Boundary Ring (Zero HDR/Normal Corruption)
    // -------------------------------------------------------------------------
    {
        constexpr int ringSegs = 72;
        for (int s = 0; s < ringSegs; ++s) {
            float a0 = (static_cast<float>(s) / ringSegs) * 2.0f * PI;
            float a1 = (static_cast<float>(s + 1) / ringSegs) * 2.0f * PI;
            float x0 = m_ZoneCenter.x + std::cos(a0) * m_CurrentZoneRadius;
            float z0 = m_ZoneCenter.z + std::sin(a0) * m_CurrentZoneRadius;
            float x1 = m_ZoneCenter.x + std::cos(a1) * m_CurrentZoneRadius;
            float z1 = m_ZoneCenter.z + std::sin(a1) * m_CurrentZoneRadius;

            float y0 = Terrain::SampleAlpineElevationAt(x0, z0) + 0.30f;
            float y1 = Terrain::SampleAlpineElevationAt(x1, z1) + 0.30f;

            Vec4 c0 = viewProj * Vec4(x0, y0, z0, 1.0f);
            Vec4 c1 = viewProj * Vec4(x1, y1, z1, 1.0f);
            if (c0.w <= 0.2f || c1.w <= 0.2f) continue;

            float nx0 = c0.x / c0.w, ny0 = c0.y / c0.w;
            float nx1 = c1.x / c1.w, ny1 = c1.y / c1.w;
            if ((nx0 < -1.3f && nx1 < -1.3f) || (nx0 > 1.3f && nx1 > 1.3f)) continue;

            ImVec2 p0((nx0 * 0.5f + 0.5f) * screenWidth, (1.0f - (ny0 * 0.5f + 0.5f)) * screenHeight);
            ImVec2 p1((nx1 * 0.5f + 0.5f) * screenWidth, (1.0f - (ny1 * 0.5f + 0.5f)) * screenHeight);
            dl->AddLine(p0, p1, IM_COL32(25, 195, 255, 190), 2.5f);
        }
    }

    // -------------------------------------------------------------------------
    // 1. 3D Projected Overhead Operator Nameplates & Shield/Health Bars
    // -------------------------------------------------------------------------
    for (size_t i = 0; i < NUM_OPERATORS; ++i) {
        const BROperator& op = m_Operators[i];
        if (!op.Alive) continue;

        float dist = (op.Position - playerPos).Length();
        if (dist > 52.0f) continue;

        Vec3 worldHead = op.Position + Vec3(0.0f, 2.08f, 0.0f);
        Vec4 clip = viewProj * Vec4(worldHead.x, worldHead.y, worldHead.z, 1.0f);
        if (clip.w <= 0.1f) continue;

        float ndcX = clip.x / clip.w;
        float ndcY = clip.y / clip.w;
        if (ndcX < -1.1f || ndcX > 1.1f || ndcY < -1.1f || ndcY > 1.1f) continue;

        float sx = (ndcX * 0.5f + 0.5f) * screenWidth;
        float sy = (1.0f - (ndcY * 0.5f + 0.5f)) * screenHeight;

        float barW = 78.0f;
        float barH = 6.0f;
        float bx = sx - barW * 0.5f;
        float by = sy;

        std::string label = op.Name + " [" + std::to_string(static_cast<int>(dist)) + "m]";
        ImVec2 tSize = ImGui::CalcTextSize(label.c_str());
        dl->AddText(ImVec2(sx - tSize.x * 0.5f + 1.0f, by - 16.0f), IM_COL32(0, 0, 0, 230), label.c_str());
        dl->AddText(ImVec2(sx - tSize.x * 0.5f, by - 17.0f),
                    op.IsNetworkPeer ? IM_COL32(80, 240, 255, 255) : IM_COL32(255, 235, 190, 255),
                    label.c_str());

        // Shield Bar (Blue)
        dl->AddRectFilled(ImVec2(bx - 1.0f, by - 1.0f), ImVec2(bx + barW + 1.0f, by + barH * 2.0f + 3.0f), IM_COL32(10, 14, 20, 210), 2.0f);
        float sFill = std::clamp(op.Shield / op.MaxShield, 0.0f, 1.0f);
        dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + barW * sFill, by + barH - 1.0f), IM_COL32(35, 185, 255, 255), 2.0f);

        // Health Bar (Red/Orange)
        float hFill = std::clamp(op.Health / op.MaxHealth, 0.0f, 1.0f);
        dl->AddRectFilled(ImVec2(bx, by + barH + 1.0f), ImVec2(bx + barW * hFill, by + barH * 2.0f + 1.0f), IM_COL32(235, 55, 55, 255), 2.0f);
    }

    // -------------------------------------------------------------------------
    // 2. Top-Center 360° Tactical Compass & Shrinking Storm Zone Bar
    // -------------------------------------------------------------------------
    float compW = 420.0f;
    float compH = 26.0f;
    float compX = (screenWidth - compW) * 0.5f;
    float compY = 12.0f;

    dl->AddRectFilled(ImVec2(compX, compY), ImVec2(compX + compW, compY + compH), IM_COL32(10, 14, 22, 220), 6.0f);
    dl->AddRect(ImVec2(compX, compY), ImVec2(compX + compW, compY + compH), IM_COL32(45, 175, 255, 180), 6.0f, 0, 1.2f);

    float yawDeg = std::fmod(camera.GetYaw() + 360.0f, 360.0f);
    char compStr[128];
    std::snprintf(compStr, sizeof(compStr), "NW        N        NE        |  %03d DEG  |        SE        S        SW",
                  static_cast<int>(yawDeg));
    ImVec2 csSize = ImGui::CalcTextSize(compStr);
    dl->AddText(ImVec2(compX + (compW - csSize.x) * 0.5f, compY + 5.0f), IM_COL32(215, 235, 255, 245), compStr);

    // Storm Status Pill directly below Compass
    float stY = compY + compH + 5.0f;
    float stH = 24.0f;
    dl->AddRectFilled(ImVec2(compX + 30.0f, stY), ImVec2(compX + compW - 30.0f, stY + stH), IM_COL32(12, 20, 32, 225), 5.0f);
    ImU32 stormBorder = m_ZoneShrinking ? IM_COL32(255, 85, 45, 230) : IM_COL32(30, 195, 255, 210);
    dl->AddRect(ImVec2(compX + 30.0f, stY), ImVec2(compX + compW - 30.0f, stY + stH), stormBorder, 5.0f, 0, 1.2f);

    char stormBuf[128];
    if (m_ZoneShrinking) {
        std::snprintf(stormBuf, sizeof(stormBuf), "STORM PHASE %d SHRINKING!  //  RADIUS: %dm  (%ds)",
                      m_StormPhase, static_cast<int>(m_CurrentZoneRadius), static_cast<int>(m_StormPhaseTimer));
    } else {
        std::snprintf(stormBuf, sizeof(stormBuf), "STORM PHASE %d  //  NEXT SHRINK IN %ds  (RADIUS: %dm)",
                      m_StormPhase, static_cast<int>(m_StormPhaseTimer), static_cast<int>(m_CurrentZoneRadius));
    }
    ImVec2 stTextSz = ImGui::CalcTextSize(stormBuf);
    dl->AddText(ImVec2(compX + (compW - stTextSz.x) * 0.5f, stY + 4.0f),
                m_ZoneShrinking ? IM_COL32(255, 190, 90, 255) : IM_COL32(130, 230, 255, 255), stormBuf);

    // Storm Screen-Edge Warning if Player is Outside Safe Zone
    if (m_PlayerInStorm && !m_MatchEnded) {
        dl->AddRect(ImVec2(4.0f, 4.0f), ImVec2(screenWidth - 4.0f, screenHeight - 4.0f), IM_COL32(20, 175, 255, 200), 0.0f, 0, 6.0f);
        const char* warnMsg = "WARNING: YOU ARE IN THE STORM! RUN TOWARD THE SAFE ZONE!";
        ImVec2 wSz = ImGui::CalcTextSize(warnMsg);
        dl->AddRectFilled(ImVec2((screenWidth - wSz.x) * 0.5f - 14.0f, stY + 30.0f),
                          ImVec2((screenWidth + wSz.x) * 0.5f + 14.0f, stY + 56.0f),
                          IM_COL32(180, 20, 35, 230), 6.0f);
        dl->AddText(ImVec2((screenWidth - wSz.x) * 0.5f, stY + 35.0f), IM_COL32(255, 255, 255, 255), warnMsg);
    }

    // -------------------------------------------------------------------------
    // 3. Top-Right Alive / Kills Badges + Circular Tactical Radar Minimap
    // -------------------------------------------------------------------------
    float rightX = screenWidth - 200.0f;
    float topY = 14.0f;

    // ALIVE & KILLS Counter Pill
    dl->AddRectFilled(ImVec2(rightX, topY), ImVec2(screenWidth - 16.0f, topY + 34.0f), IM_COL32(12, 16, 24, 235), 7.0f);
    dl->AddRect(ImVec2(rightX, topY), ImVec2(screenWidth - 16.0f, topY + 34.0f), IM_COL32(255, 195, 40, 220), 7.0f, 0, 1.4f);

    char scoreCounters[64];
    std::snprintf(scoreCounters, sizeof(scoreCounters), "ALIVE: %d / 12    KILLS: %d", m_AliveCount, m_PlayerKills);
    dl->AddText(ImVec2(rightX + 12.0f, topY + 9.0f), IM_COL32(255, 225, 95, 255), scoreCounters);

    // Circular Tactical Radar Minimap (Radius = 78px)
    float mapR = 78.0f;
    ImVec2 mapCenter(screenWidth - mapR - 18.0f, topY + 46.0f + mapR);
    float worldToRadar = mapR / 78.0f;

    dl->AddCircleFilled(mapCenter, mapR, IM_COL32(10, 22, 28, 225), 48);
    dl->AddCircle(mapCenter, mapR, IM_COL32(55, 165, 230, 210), 48, 2.0f);

    // Radar Grid Crosslines
    dl->AddLine(ImVec2(mapCenter.x - mapR, mapCenter.y), ImVec2(mapCenter.x + mapR, mapCenter.y), IM_COL32(45, 90, 120, 110), 1.0f);
    dl->AddLine(ImVec2(mapCenter.x, mapCenter.y - mapR), ImVec2(mapCenter.x, mapCenter.y + mapR), IM_COL32(45, 90, 120, 110), 1.0f);

    // Current Blue Storm Circle on Minimap
    float stormRadarR = std::min(mapR - 2.0f, m_CurrentZoneRadius * worldToRadar);
    dl->AddCircle(mapCenter, stormRadarR, IM_COL32(30, 200, 255, 240), 48, 2.0f);

    // Next Safe Zone White Circle on Minimap
    float nextRadarR = std::min(mapR - 2.0f, m_TargetZoneRadius * worldToRadar);
    dl->AddCircle(mapCenter, nextRadarR, IM_COL32(255, 255, 255, 160), 40, 1.2f);

    // Supply Drops on Minimap (Gold Dots)
    for (const auto& crate : m_LootCrates) {
        if (!crate.Active || crate.Type != BRLootType::SupplyDrop) continue;
        float rx = mapCenter.x + crate.Position.x * worldToRadar;
        float ry = mapCenter.y + crate.Position.z * worldToRadar;
        dl->AddCircleFilled(ImVec2(rx, ry), 4.0f, IM_COL32(255, 215, 40, 255));
    }

    // Operators on Minimap (Red Blips)
    for (const auto& op : m_Operators) {
        if (!op.Alive) continue;
        float rx = std::clamp(mapCenter.x + op.Position.x * worldToRadar, mapCenter.x - mapR + 4.0f, mapCenter.x + mapR - 4.0f);
        float ry = std::clamp(mapCenter.y + op.Position.z * worldToRadar, mapCenter.y - mapR + 4.0f, mapCenter.y + mapR - 4.0f);
        ImU32 blipCol = (op.RadarBlipTimer > 0.0f) ? IM_COL32(255, 50, 50, 255) : IM_COL32(220, 85, 70, 185);
        dl->AddCircleFilled(ImVec2(rx, ry), (op.RadarBlipTimer > 0.0f) ? 4.2f : 3.0f, blipCol);
    }

    // Local Player Green Dot + View Direction Line on Minimap
    float px = std::clamp(mapCenter.x + playerPos.x * worldToRadar, mapCenter.x - mapR + 4.0f, mapCenter.x + mapR - 4.0f);
    float py = std::clamp(mapCenter.y + playerPos.z * worldToRadar, mapCenter.y - mapR + 4.0f, mapCenter.y + mapR - 4.0f);
    Vec3 front = camera.GetFront();
    dl->AddLine(ImVec2(px, py), ImVec2(px + front.x * 14.0f, py + front.z * 14.0f), IM_COL32(80, 255, 150, 220), 2.0f);
    dl->AddCircleFilled(ImVec2(px, py), 4.5f, IM_COL32(50, 255, 130, 255));

    // -------------------------------------------------------------------------
    // 4. Scrolling Live Kill Feed (Below Minimap on Right Side)
    // -------------------------------------------------------------------------
    float kfY = mapCenter.y + mapR + 12.0f;
    for (const auto& kf : m_KillFeed) {
        float alpha = std::clamp(kf.Timer / 1.5f, 0.0f, 1.0f);
        std::string line = kf.Killer + " [" + kf.WeaponName + (kf.WasHeadshot ? " HS]" : "]") + " -> " + kf.Victim;
        ImVec2 lSz = ImGui::CalcTextSize(line.c_str());
        float kx = screenWidth - lSz.x - 28.0f;

        dl->AddRectFilled(ImVec2(kx - 8.0f, kfY), ImVec2(screenWidth - 16.0f, kfY + 22.0f),
                          IM_COL32(10, 14, 22, static_cast<int>(alpha * 210)), 4.0f);
        ImU32 txtCol = kf.KillerIsLocal ? IM_COL32(255, 220, 70, static_cast<int>(alpha * 255))
                                        : IM_COL32(220, 230, 245, static_cast<int>(alpha * 240));
        dl->AddText(ImVec2(kx, kfY + 3.0f), txtCol, line.c_str());
        kfY += 25.0f;
    }

    // -------------------------------------------------------------------------
    // 5. Bottom-Left Armor Shield Bar (Stacked Above Hero Health Bar)
    // -------------------------------------------------------------------------
    float sBoxX = 18.0f;
    float sBoxY = screenHeight - 122.0f;
    float sBoxW = 230.0f;
    float sBoxH = 48.0f;

    dl->AddRectFilled(ImVec2(sBoxX, sBoxY), ImVec2(sBoxX + sBoxW, sBoxY + sBoxH), IM_COL32(12, 18, 28, 228), 8.0f);
    dl->AddRect(ImVec2(sBoxX, sBoxY), ImVec2(sBoxX + sBoxW, sBoxY + sBoxH), IM_COL32(35, 185, 255, 210), 8.0f, 0, 1.3f);

    char shieldLabel[64];
    std::snprintf(shieldLabel, sizeof(shieldLabel), "ARMOR SHIELD: %d / %d",
                  static_cast<int>(m_PlayerShield), static_cast<int>(m_PlayerMaxShield));
    dl->AddText(ImVec2(sBoxX + 12.0f, sBoxY + 6.0f), IM_COL32(175, 235, 255, 255), shieldLabel);

    float sFill = std::clamp(m_PlayerShield / m_PlayerMaxShield, 0.0f, 1.0f);
    dl->AddRectFilled(ImVec2(sBoxX + 12.0f, sBoxY + 26.0f), ImVec2(sBoxX + sBoxW - 12.0f, sBoxY + 36.0f), IM_COL32(25, 32, 42, 255), 4.0f);
    dl->AddRectFilled(ImVec2(sBoxX + 12.0f, sBoxY + 26.0f), ImVec2(sBoxX + 12.0f + (sBoxW - 24.0f) * sFill, sBoxY + 36.0f),
                      IM_COL32(30, 190, 255, 255), 4.0f);

    if (m_DamageBoostTimer > 0.0f) {
        char boostStr[64];
        std::snprintf(boostStr, sizeof(boostStr), "AIRDROP OVERCHARGE +35%% DMG (%ds)", static_cast<int>(m_DamageBoostTimer));
        dl->AddText(ImVec2(sBoxX, sBoxY - 20.0f), IM_COL32(255, 215, 55, 255), boostStr);
    }

    // -------------------------------------------------------------------------
    // 6. Center Elimination Banner & Loot Pickup Toast
    // -------------------------------------------------------------------------
    if (m_EliminationBannerTimer > 0.0f && !m_MatchEnded) {
        ImVec2 ebSz = ImGui::CalcTextSize(m_EliminationBannerText.c_str());
        float ebX = (screenWidth - ebSz.x) * 0.5f;
        float ebY = screenHeight * 0.24f;
        dl->AddRectFilled(ImVec2(ebX - 18.0f, ebY - 8.0f), ImVec2(ebX + ebSz.x + 18.0f, ebY + 26.0f),
                          IM_COL32(16, 18, 24, 235), 8.0f);
        dl->AddRect(ImVec2(ebX - 18.0f, ebY - 8.0f), ImVec2(ebX + ebSz.x + 18.0f, ebY + 26.0f),
                    IM_COL32(255, 195, 45, 240), 8.0f, 0, 1.6f);
        dl->AddText(ImVec2(ebX, ebY), IM_COL32(255, 225, 80, 255), m_EliminationBannerText.c_str());
    }

    if (m_PickupToastTimer > 0.0f && !m_MatchEnded) {
        ImVec2 ptSz = ImGui::CalcTextSize(m_PickupToastText.c_str());
        float ptX = (screenWidth - ptSz.x) * 0.5f;
        float ptY = screenHeight - 155.0f;
        dl->AddRectFilled(ImVec2(ptX - 14.0f, ptY - 6.0f), ImVec2(ptX + ptSz.x + 14.0f, ptY + 22.0f),
                          IM_COL32(12, 22, 32, 225), 6.0f);
        dl->AddText(ImVec2(ptX, ptY), IM_COL32(120, 240, 255, 255), m_PickupToastText.c_str());
    }

    // -------------------------------------------------------------------------
    // 7. Victory Royale / Match End Summary Overlay ([R] to Play Again)
    // -------------------------------------------------------------------------
    if (m_MatchEnded) {
        float cardW = 540.0f;
        float cardH = 195.0f;
        float cardX = (screenWidth - cardW) * 0.5f;
        float cardY = (screenHeight - cardH) * 0.36f;

        dl->AddRectFilled(ImVec2(cardX, cardY), ImVec2(cardX + cardW, cardY + cardH), IM_COL32(10, 14, 22, 245), 12.0f);
        ImU32 frameCol = m_VictoryRoyale ? IM_COL32(255, 205, 45, 255) : IM_COL32(235, 65, 65, 240);
        dl->AddRect(ImVec2(cardX, cardY), ImVec2(cardX + cardW, cardY + cardH), frameCol, 12.0f, 0, 2.4f);

        const char* title = m_VictoryRoyale
            ? "#1  VICTORY ROYALE!  //  HELA ISLAND CHAMPION"
            : "BATTLE ROYALE  //  OPERATOR ELIMINATED";
        ImVec2 tSz = ImGui::CalcTextSize(title);
        dl->AddText(ImVec2(cardX + (cardW - tSz.x) * 0.5f, cardY + 22.0f), frameCol, title);

        char statsLine[128];
        std::snprintf(statsLine, sizeof(statsLine), "RANK: #%d / 12      |      ELIMINATIONS: %d      |      DAMAGE: %d",
                      m_PlayerPlacement, m_PlayerKills, static_cast<int>(m_PlayerDamageDealt));
        ImVec2 sSz = ImGui::CalcTextSize(statsLine);
        dl->AddText(ImVec2(cardX + (cardW - sSz.x) * 0.5f, cardY + 68.0f), IM_COL32(235, 242, 255, 255), statsLine);

        char timeLine[128];
        std::snprintf(timeLine, sizeof(timeLine), "SURVIVAL TIME: %d sec      |      MULTIPLAYER LAN UDP :27015 ACTIVE",
                      static_cast<int>(m_MatchTime));
        ImVec2 tmSz = ImGui::CalcTextSize(timeLine);
        dl->AddText(ImVec2(cardX + (cardW - tmSz.x) * 0.5f, cardY + 102.0f), IM_COL32(165, 195, 225, 230), timeLine);

        const char* restartPrompt = ">>>  PRESS  [ R ]  TO DROP INTO A NEW BATTLE ROYALE MATCH  <<<";
        ImVec2 rpSz = ImGui::CalcTextSize(restartPrompt);
        dl->AddText(ImVec2(cardX + (cardW - rpSz.x) * 0.5f, cardY + 148.0f), IM_COL32(80, 255, 155, 255), restartPrompt);
    }

    (void)combat;
}

} // namespace Hela
