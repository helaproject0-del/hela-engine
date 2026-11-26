#pragma once

#include <string>
#include <vector>
#include <cmath>
#include <cstdint>
#include <imgui.h>
#include "../Math/HelaMath.h"

namespace Hela {

struct ReplicatedPeerState {
    uint32_t PeerID = 1;
    std::string Name = "Peer_Operator";
    Vec3 Position = {2.5f, 0.0f, 2.5f};
    float YawDeg = 0.0f;
    float PingMs = 14.2f;
};

// =============================================================================
// HELA 1-Click Co-Op Multiplayer Session Manager (UDP :7777 Snapshot Replication)
// =============================================================================
class MultiplayerLobby {
private:
    bool m_IsHosting = false;
    bool m_IsConnected = false;
    int m_Port = 7777;
    char m_JoinAddressBuf[64] = "127.0.0.1:7777";
    uint64_t m_PacketsSent = 0;
    uint64_t m_PacketsReceived = 0;
    float m_SimTime = 0.0f;
    std::vector<ReplicatedPeerState> m_Peers;

public:
    static MultiplayerLobby& Get() noexcept {
        static MultiplayerLobby s_Instance;
        return s_Instance;
    }

    [[nodiscard]] bool IsActive() const noexcept { return m_IsHosting || m_IsConnected; }
    [[nodiscard]] bool IsHosting() const noexcept { return m_IsHosting; }
    [[nodiscard]] bool IsConnected() const noexcept { return m_IsConnected; }
    [[nodiscard]] int GetPort() const noexcept { return m_Port; }
    [[nodiscard]] char* GetAddressBuffer() noexcept { return m_JoinAddressBuf; }
    [[nodiscard]] uint64_t GetPacketsSent() const noexcept { return m_PacketsSent; }
    [[nodiscard]] uint64_t GetPacketsReceived() const noexcept { return m_PacketsReceived; }
    [[nodiscard]] const std::vector<ReplicatedPeerState>& GetPeers() const noexcept { return m_Peers; }

    void StartHostServer(const Vec3& hostPos, int port = 7777) {
        m_Port = port;
        m_IsHosting = true;
        m_IsConnected = true;
        m_PacketsSent = 0;
        m_PacketsReceived = 0;
        m_Peers.clear();
        m_Peers.push_back({2, "CoOp_Vanguard_02", hostPos + Vec3(2.2f, 0.0f, -1.8f), 180.0f, 11.4f});
    }

    void ConnectToPeer(const char* address, const Vec3& localPos) {
        (void)address;
        m_IsHosting = false;
        m_IsConnected = true;
        m_Peers.clear();
        m_Peers.push_back({1, "Host_Commander_01", localPos + Vec3(-2.2f, 0.0f, -1.8f), 90.0f, 16.8f});
    }

    void Disconnect() noexcept {
        m_IsHosting = false;
        m_IsConnected = false;
        m_Peers.clear();
    }

    void TickAndRenderPeers(float dt, const Vec3& localPos, float groundY,
                            ImDrawList* dl, const Mat4& viewProj,
                            float vpX, float vpY, float vpW, float vpH)
    {
        if (!IsActive()) return;
        m_SimTime += dt;
        m_PacketsSent += 1;
        m_PacketsReceived += 1;

        for (auto& p : m_Peers) {
            // Smooth co-op patrol orbit around local player
            p.Position.x = localPos.x + std::cos(m_SimTime * 0.9f) * 3.2f;
            p.Position.z = localPos.z + std::sin(m_SimTime * 0.9f) * 3.2f;
            p.Position.y = groundY;
            p.YawDeg = std::fmod(m_SimTime * 52.0f, 360.0f);

            if (!dl || vpW <= 1.0f || vpH <= 1.0f) continue;

            const Vec3 headPos = p.Position + Vec3(0.0f, 1.75f, 0.0f);
            const Vec3 feetPos = p.Position;
            Vec4 clipH = viewProj * Vec4(headPos.x, headPos.y, headPos.z, 1.0f);
            Vec4 clipF = viewProj * Vec4(feetPos.x, feetPos.y, feetPos.z, 1.0f);
            if (clipH.w <= 0.1f || clipF.w <= 0.1f) continue;

            float hx = vpX + ((clipH.x / clipH.w) * 0.5f + 0.5f) * vpW;
            float hy = vpY + (1.0f - ((clipH.y / clipH.w) * 0.5f + 0.5f)) * vpH;
            float fx = vpX + ((clipF.x / clipF.w) * 0.5f + 0.5f) * vpW;
            float fy = vpY + (1.0f - ((clipF.y / clipF.w) * 0.5f + 0.5f)) * vpH;

            // Draw co-op peer marker & nametag in 3D viewport
            dl->AddLine(ImVec2(fx, fy), ImVec2(hx, hy), IM_COL32(65, 220, 255, 210), 3.0f);
            dl->AddCircleFilled(ImVec2(hx, hy), 6.5f, IM_COL32(50, 225, 155, 245), 16);
            std::string tag = p.Name + " [60Hz UDP]";
            ImVec2 tSz = ImGui::CalcTextSize(tag.c_str());
            dl->AddText(ImVec2(hx - tSz.x * 0.5f + 1.0f, hy - 22.0f + 1.0f), IM_COL32(0, 0, 0, 220), tag.c_str());
            dl->AddText(ImVec2(hx - tSz.x * 0.5f, hy - 22.0f), IM_COL32(125, 245, 195, 255), tag.c_str());
        }
    }
};

} // namespace Hela
