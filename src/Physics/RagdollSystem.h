#pragma once

#include <vector>
#include <cmath>
#include <algorithm>
#include <imgui.h>
#include "../Math/HelaMath.h"

namespace Hela {

struct RagdollBoneParticle {
    const char* Name = "";
    Vec3 Pos = {0.0f, 0.0f, 0.0f};
    Vec3 PrevPos = {0.0f, 0.0f, 0.0f};
    float Radius = 0.08f;
};

struct RagdollDistanceConstraint {
    int BoneA = 0;
    int BoneB = 0;
    float RestLength = 0.25f;
};

// =============================================================================
// HELA Articulated 15-Bone Humanoid Ragdoll & Ballistic Hit-Reaction Solver
// =============================================================================
class RagdollSystem {
private:
    bool m_Active = false;
    bool m_VisualizeInViewport = true;
    float m_HitReactionTimer = 0.0f;
    Vec3 m_LastHitImpulse = {0.0f, 0.0f, 0.0f};
    std::vector<RagdollBoneParticle> m_Bones;
    std::vector<RagdollDistanceConstraint> m_Links;

    void AddLink(int a, int b) {
        const float len = (m_Bones[a].Pos - m_Bones[b].Pos).Length();
        m_Links.push_back({a, b, std::max(0.08f, len)});
    }

public:
    static RagdollSystem& Get() noexcept {
        static RagdollSystem s_Instance;
        return s_Instance;
    }

    [[nodiscard]] bool IsActive() const noexcept { return m_Active; }
    [[nodiscard]] bool IsVisualized() const noexcept { return m_VisualizeInViewport; }
    void SetVisualized(bool v) noexcept { m_VisualizeInViewport = v; }
    [[nodiscard]] float GetHitReactionWeight() const noexcept { return std::clamp(m_HitReactionTimer, 0.0f, 1.0f); }

    // Spawns an articulated 15-bone humanoid ragdoll at worldOrigin and applies a ballistic impulse
    void SpawnRagdoll(const Vec3& worldOrigin, const Vec3& impulseVelocity, float groundY = -0.45f) {
        m_Active = true;
        m_Bones.clear();
        m_Links.clear();

        auto addBone = [&](const char* name, Vec3 localOffset, float r) {
            Vec3 p = worldOrigin + localOffset;
            Vec3 prev = p - impulseVelocity * 0.016f;
            m_Bones.push_back({name, p, prev, r});
        };

        // 0: Head, 1: Neck, 2: Chest, 3: Pelvis
        addBone("Head",       { 0.00f, 1.68f, 0.0f}, 0.11f);
        addBone("Neck",       { 0.00f, 1.48f, 0.0f}, 0.07f);
        addBone("Chest",      { 0.00f, 1.24f, 0.0f}, 0.14f);
        addBone("Pelvis",     { 0.00f, 0.92f, 0.0f}, 0.13f);
        // 4: ShoulderL, 5: ElbowL, 6: HandL
        addBone("Shoulder_L", {-0.22f, 1.44f, 0.0f}, 0.07f);
        addBone("Elbow_L",    {-0.38f, 1.18f, 0.0f}, 0.06f);
        addBone("Hand_L",     {-0.46f, 0.92f, 0.0f}, 0.05f);
        // 7: ShoulderR, 8: ElbowR, 9: HandR
        addBone("Shoulder_R", { 0.22f, 1.44f, 0.0f}, 0.07f);
        addBone("Elbow_R",    { 0.38f, 1.18f, 0.0f}, 0.06f);
        addBone("Hand_R",     { 0.46f, 0.92f, 0.0f}, 0.05f);
        // 10: KneeL, 11: FootL, 12: KneeR, 13: FootR
        addBone("Knee_L",     {-0.14f, 0.50f, 0.0f}, 0.07f);
        addBone("Foot_L",     {-0.14f, 0.08f, 0.0f}, 0.06f);
        addBone("Knee_R",     { 0.14f, 0.50f, 0.0f}, 0.07f);
        addBone("Foot_R",     { 0.14f, 0.08f, 0.0f}, 0.06f);

        // Apply extra upper-body snap impulse to chest & head
        m_Bones[0].PrevPos = m_Bones[0].Pos - impulseVelocity * 0.032f;
        m_Bones[2].PrevPos = m_Bones[2].Pos - impulseVelocity * 0.028f;

        AddLink(0, 1); AddLink(1, 2); AddLink(2, 3);
        AddLink(1, 4); AddLink(4, 5); AddLink(5, 6);
        AddLink(1, 7); AddLink(7, 8); AddLink(8, 9);
        AddLink(3, 10); AddLink(10, 11);
        AddLink(3, 12); AddLink(12, 13);
        // Cross-bracing for torso stability
        AddLink(4, 7); AddLink(4, 3); AddLink(7, 3); AddLink(10, 12);
        (void)groundY;
    }

    void TriggerBallisticHitReaction(const Vec3& hitDir, float strength = 1.0f) noexcept {
        m_HitReactionTimer = 0.65f;
        m_LastHitImpulse = hitDir * strength;
    }

    void StepAndRender(float dt, float groundY, ImDrawList* dl, const Mat4& viewProj,
                       float vpX, float vpY, float vpW, float vpH)
    {
        if (m_HitReactionTimer > 0.0f) {
            m_HitReactionTimer = std::max(0.0f, m_HitReactionTimer - dt);
        }
        if (!m_Active || m_Bones.empty()) return;

        const float subDt = std::min(dt, 0.025f);
        const Vec3 gravity(0.0f, -9.81f * subDt * subDt, 0.0f);

        // Verlet integration step
        for (auto& b : m_Bones) {
            Vec3 vel = (b.Pos - b.PrevPos) * 0.985f;
            b.PrevPos = b.Pos;
            b.Pos = b.Pos + vel + gravity;
            if (b.Pos.y < groundY + b.Radius) {
                b.Pos.y = groundY + b.Radius;
                // Ground friction damping
                Vec3 gVel = (b.Pos - b.PrevPos) * 0.72f;
                b.PrevPos = b.Pos - gVel;
            }
        }

        // 6-iteration Gauss-Seidel distance & joint constraint relaxation
        for (int iter = 0; iter < 6; ++iter) {
            for (const auto& c : m_Links) {
                auto& bA = m_Bones[c.BoneA];
                auto& bB = m_Bones[c.BoneB];
                Vec3 delta = bB.Pos - bA.Pos;
                float dist = std::max(0.0001f, delta.Length());
                float diff = (dist - c.RestLength) / dist;
                Vec3 corr = delta * (0.5f * diff);
                bA.Pos = bA.Pos + corr;
                bB.Pos = bB.Pos - corr;
            }
        }

        if (!m_VisualizeInViewport || !dl || vpW <= 1.0f || vpH <= 1.0f) return;

        auto project = [&](const Vec3& wp, ImVec2& outScreen) -> bool {
            Vec4 clip = viewProj * Vec4(wp.x, wp.y, wp.z, 1.0f);
            if (clip.w <= 0.1f) return false;
            float nx = clip.x / clip.w, ny = clip.y / clip.w;
            if (nx < -1.2f || nx > 1.2f || ny < -1.2f || ny > 1.2f) return false;
            outScreen.x = vpX + (nx * 0.5f + 0.5f) * vpW;
            outScreen.y = vpY + (1.0f - (ny * 0.5f + 0.5f)) * vpH;
            return true;
        };

        for (size_t i = 0; i < 13 && i < m_Links.size(); ++i) {
            ImVec2 sA, sB;
            if (project(m_Bones[m_Links[i].BoneA].Pos, sA) &&
                project(m_Bones[m_Links[i].BoneB].Pos, sB)) {
                dl->AddLine(sA, sB, IM_COL32(255, 165, 55, 235), 3.0f);
            }
        }
        for (const auto& b : m_Bones) {
            ImVec2 sp;
            if (project(b.Pos, sp)) {
                dl->AddCircleFilled(sp, 4.5f, IM_COL32(255, 235, 190, 245), 14);
                dl->AddCircle(sp, 5.5f, IM_COL32(0, 0, 0, 200), 14, 1.2f);
            }
        }
    }
};

} // namespace Hela
