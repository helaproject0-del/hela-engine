#pragma once

#include <imgui.h>
#include <cmath>
#include <string>
#include <algorithm>

namespace Hela::SurvivalHUD {

inline void DrawShadowText(ImDrawList* dl, ImVec2 pos, ImU32 col, const char* text, ImU32 shadowCol = IM_COL32(0, 0, 0, 215)) {
    dl->AddText(ImVec2(pos.x + 1.2f, pos.y + 1.2f), shadowCol, text);
    dl->AddText(pos, col, text);
}

// -----------------------------------------------------------------------------
// 1. Vector Icon: Medical Cross (+) inside subtle tactical corners
// -----------------------------------------------------------------------------
inline void DrawIconMedkitCross(ImDrawList* dl, ImVec2 c, float size, ImU32 col) {
    const float arm = size * 0.46f;
    const float thick = std::max(1.8f, size * 0.18f);
    const ImU32 sh = IM_COL32(0, 0, 0, 170);
    dl->AddRectFilled(ImVec2(c.x - thick + 1.0f, c.y - arm + 1.0f), ImVec2(c.x + thick + 1.0f, c.y + arm + 1.0f), sh, 1.0f);
    dl->AddRectFilled(ImVec2(c.x - arm + 1.0f, c.y - thick + 1.0f), ImVec2(c.x + arm + 1.0f, c.y + thick + 1.0f), sh, 1.0f);
    dl->AddRectFilled(ImVec2(c.x - thick, c.y - arm), ImVec2(c.x + thick, c.y + arm), col, 1.0f);
    dl->AddRectFilled(ImVec2(c.x - arm, c.y - thick), ImVec2(c.x + arm, c.y + thick), col, 1.0f);
}

// -----------------------------------------------------------------------------
// 2. Vector Icon: Handgun / Revolver Silhouette (Side Profile)
// -----------------------------------------------------------------------------
inline void DrawIconRevolver(ImDrawList* dl, ImVec2 c, float size, ImU32 col) {
    const float s = size * 0.5f;
    const ImU32 sh = IM_COL32(0, 0, 0, 180);

    auto drawGun = [&](ImVec2 o, ImU32 color) {
        dl->AddRectFilled(ImVec2(o.x - s * 0.85f, o.y - s * 0.42f),
                          ImVec2(o.x + s * 0.90f, o.y - s * 0.12f), color, 1.0f);
        dl->AddRectFilled(ImVec2(o.x + s * 0.72f, o.y - s * 0.56f),
                          ImVec2(o.x + s * 0.86f, o.y - s * 0.42f), color);
        dl->AddRectFilled(ImVec2(o.x - s * 0.48f, o.y - s * 0.48f),
                          ImVec2(o.x + s * 0.18f, o.y + s * 0.08f), color, 1.2f);
        ImVec2 g0(o.x - s * 0.52f, o.y - s * 0.05f);
        ImVec2 g1(o.x - s * 0.16f, o.y - s * 0.05f);
        ImVec2 g2(o.x - s * 0.44f, o.y + s * 0.72f);
        ImVec2 g3(o.x - s * 0.82f, o.y + s * 0.65f);
        dl->AddQuadFilled(g0, g1, g2, g3, color);
        dl->AddRect(ImVec2(o.x - s * 0.20f, o.y + s * 0.04f),
                    ImVec2(o.x + s * 0.14f, o.y + s * 0.34f), color, 2.0f, 0, 1.2f);
    };

    drawGun(ImVec2(c.x + 1.0f, c.y + 1.0f), sh);
    drawGun(c, col);
}

// -----------------------------------------------------------------------------
// 3. Vector Icon: Bullet Cartridge (Vertical Brass Round)
// -----------------------------------------------------------------------------
inline void DrawIconBulletCartridge(ImDrawList* dl, ImVec2 c, float size, ImU32 col) {
    const float w = size * 0.22f;
    const float h = size * 0.52f;
    dl->AddRectFilled(ImVec2(c.x - w, c.y - h * 0.2f), ImVec2(c.x + w, c.y + h * 0.85f), col, 1.0f);
    dl->AddLine(ImVec2(c.x - w * 1.25f, c.y + h * 0.92f), ImVec2(c.x + w * 1.25f, c.y + h * 0.92f), col, 1.5f);
    dl->AddTriangleFilled(ImVec2(c.x - w, c.y - h * 0.22f),
                          ImVec2(c.x + w, c.y - h * 0.22f),
                          ImVec2(c.x, c.y - h * 0.95f), col);
}

// -----------------------------------------------------------------------------
// 4. Vector Icon: Survivor Shiv / Knife Blade (Angled 45 deg)
// -----------------------------------------------------------------------------
inline void DrawIconShivBlade(ImDrawList* dl, ImVec2 c, float size, ImU32 col) {
    const float s = size * 0.5f;
    ImVec2 tip(c.x + s * 0.85f, c.y - s * 0.85f);
    ImVec2 spine(c.x + s * 0.05f, c.y - s * 0.35f);
    ImVec2 edge(c.x + s * 0.35f, c.y - s * 0.05f);
    ImVec2 hiltA(c.x - s * 0.22f, c.y - s * 0.02f);
    ImVec2 hiltB(c.x + s * 0.02f, c.y + s * 0.22f);
    dl->AddTriangleFilled(tip, spine, edge, col);
    dl->AddQuadFilled(spine, edge, hiltB, hiltA, col);
    dl->AddLine(ImVec2(c.x - s * 0.35f, c.y - s * 0.15f), ImVec2(c.x + s * 0.15f, c.y + s * 0.35f), col, 1.8f);
    ImVec2 p0(c.x - s * 0.18f, c.y + s * 0.04f);
    ImVec2 p1(c.x - s * 0.04f, c.y + s * 0.18f);
    ImVec2 p2(c.x - s * 0.62f, c.y + s * 0.78f);
    ImVec2 p3(c.x - s * 0.78f, c.y + s * 0.62f);
    dl->AddQuadFilled(p0, p1, p2, p3, col);
}

// -----------------------------------------------------------------------------
// 5. Vector Icon: Melee Bat / Plank (with optional spikes)
// -----------------------------------------------------------------------------
inline void DrawIconMeleeWeapon(ImDrawList* dl, ImVec2 c, float size, ImU32 col, bool spiked = false) {
    const float s = size * 0.5f;
    dl->AddLine(ImVec2(c.x - s * 0.75f, c.y + s * 0.75f),
                ImVec2(c.x - s * 0.15f, c.y + s * 0.15f), col, 2.2f);
    dl->AddLine(ImVec2(c.x - s * 0.20f, c.y + s * 0.20f),
                ImVec2(c.x + s * 0.75f, c.y - s * 0.75f), col, 4.2f);
    if (spiked) {
        dl->AddLine(ImVec2(c.x + s * 0.25f, c.y - s * 0.55f), ImVec2(c.x + s * 0.55f, c.y - s * 0.25f), col, 1.4f);
        dl->AddLine(ImVec2(c.x + s * 0.45f, c.y - s * 0.75f), ImVec2(c.x + s * 0.75f, c.y - s * 0.45f), col, 1.4f);
    }
}

// -----------------------------------------------------------------------------
// 6. Vector Icon: Waypoint / Objective Diamond
// -----------------------------------------------------------------------------
inline void DrawIconObjectiveDiamond(ImDrawList* dl, ImVec2 c, float size, ImU32 col) {
    const float r = size * 0.5f;
    ImVec2 pts[4] = {
        ImVec2(c.x, c.y - r),
        ImVec2(c.x + r, c.y),
        ImVec2(c.x, c.y + r),
        ImVec2(c.x - r, c.y)
    };
    dl->AddPolyline(pts, 4, col, ImDrawFlags_Closed, 1.6f);
    dl->AddCircleFilled(c, r * 0.28f, col, 12);
}

// -----------------------------------------------------------------------------
// 7. Vector Icon: Acoustic Listen Mode Sonar Waves
// -----------------------------------------------------------------------------
inline void DrawIconListenSonar(ImDrawList* dl, ImVec2 c, float size, ImU32 col, float timeSec) {
    dl->AddCircleFilled(c, 2.4f, col, 12);
    for (int i = 1; i <= 3; ++i) {
        float r = (size * 0.25f) * i + std::fmod(timeSec * 8.0f, size * 0.25f);
        dl->PathArcTo(c, r, -0.85f, 0.85f, 16);
        dl->PathStroke(col, 0, 1.4f);
        dl->PathArcTo(c, r, 3.14159f - 0.85f, 3.14159f + 0.85f, 16);
        dl->PathStroke(col, 0, 1.4f);
    }
}

// -----------------------------------------------------------------------------
// 8. HELA Minimal Segmented Radial Health Ring + Weapon/Med Silhouette
// -----------------------------------------------------------------------------
inline void DrawSegmentedHealthRing(ImDrawList* dl, ImVec2 center, float radius, float healthFrac, bool armedWithGun = true) {
    healthFrac = std::clamp(healthFrac, 0.0f, 1.0f);

    dl->AddCircleFilled(center, radius + 5.0f, IM_COL32(8, 10, 12, 135), 36);
    dl->AddCircle(center, radius - 5.5f, IM_COL32(255, 255, 255, 28), 32, 1.0f);

    ImU32 activeCol = IM_COL32(236, 236, 228, 235);
    if (healthFrac < 0.28f) {
        float pulse = 0.7f + 0.3f * std::sin(static_cast<float>(ImGui::GetTime()) * 7.0f);
        activeCol = IM_COL32(230, 42, 42, static_cast<int>(245 * pulse));
    } else if (healthFrac < 0.58f) {
        activeCol = IM_COL32(242, 184, 68, 235);
    }
    const ImU32 emptyCol = IM_COL32(255, 255, 255, 38);

    const int numSegments = 4;
    const float gapRad = 0.14f;
    const float segSpan = (2.0f * 3.14159265f) / numSegments;
    const float startOffset = -3.14159265f * 0.5f;

    for (int i = 0; i < numSegments; ++i) {
        const float segStartFrac = static_cast<float>(i) / numSegments;
        const float segEndFrac = static_cast<float>(i + 1) / numSegments;
        const float a0 = startOffset + i * segSpan + gapRad * 0.5f;
        const float a1 = startOffset + (i + 1) * segSpan - gapRad * 0.5f;

        dl->PathArcTo(center, radius, a0, a1, 14);
        dl->PathStroke(emptyCol, 0, 3.6f);

        if (healthFrac > segStartFrac) {
            float localFill = std::clamp((healthFrac - segStartFrac) / (segEndFrac - segStartFrac), 0.0f, 1.0f);
            float aFill = a0 + (a1 - a0) * localFill;
            dl->PathArcTo(center, radius, a0, aFill, 14);
            dl->PathStroke(activeCol, 0, 3.8f);
        }
    }

    if (armedWithGun) {
        DrawIconRevolver(dl, center, radius * 1.05f, IM_COL32(240, 240, 234, 230));
    } else {
        DrawIconMedkitCross(dl, center, radius * 0.72f, activeCol);
    }
}

// -----------------------------------------------------------------------------
// 9. Complete Bottom-Right HELA Tactical Survival Cluster
//    Combines Segmented Health Ring + Weapon/Ammo Counter + Melee Pips + Icons
// -----------------------------------------------------------------------------
inline void DrawSurvivalBottomRightCluster(
    ImDrawList* dl,
    float hudX, float hudY, float hudW, float hudH,
    float healthFrac,
    const char* weaponLabel,
    int loadedAmmo,
    int reserveOrMaxAmmo,
    bool showAmmoNumbers,
    const char* meleeLabel,
    int meleeDurability,
    int meleeMaxDurability,
    bool meleeSpiked,
    int medkitCount,
    int shivCount)
{
    const float ringRadius = 25.0f;
    const ImVec2 ringCenter(hudX + hudW - 48.0f, hudY + hudH - 46.0f);

    const float clusterLeft = ringCenter.x - 220.0f;
    const float clusterTop = ringCenter.y - 34.0f;
    const float clusterRight = ringCenter.x + ringRadius + 10.0f;
    const float clusterBottom = ringCenter.y + 34.0f;
    dl->AddRectFilledMultiColor(
        ImVec2(clusterLeft, clusterTop),
        ImVec2(clusterRight, clusterBottom),
        IM_COL32(8, 10, 12, 0),
        IM_COL32(8, 10, 12, 130),
        IM_COL32(8, 10, 12, 150),
        IM_COL32(8, 10, 12, 0)
    );

    DrawSegmentedHealthRing(dl, ringCenter, ringRadius, healthFrac, showAmmoNumbers);

    const float rightAnchor = ringCenter.x - ringRadius - 16.0f;

    if (showAmmoNumbers) {
        char ammoStr[64];
        if (reserveOrMaxAmmo > 0) {
            std::snprintf(ammoStr, sizeof(ammoStr), "%d  |  %d", loadedAmmo, reserveOrMaxAmmo);
        } else {
            std::snprintf(ammoStr, sizeof(ammoStr), "%d", loadedAmmo);
        }
        ImVec2 ammoSz = ImGui::CalcTextSize(ammoStr);
        ImVec2 ammoPos(rightAnchor - ammoSz.x, ringCenter.y - 24.0f);
        DrawShadowText(dl, ammoPos, IM_COL32(245, 245, 238, 248), ammoStr);
        DrawIconBulletCartridge(dl, ImVec2(ammoPos.x - 11.0f, ammoPos.y + ammoSz.y * 0.5f), 13.0f, IM_COL32(235, 205, 130, 230));
    } else if (weaponLabel && weaponLabel[0] != '\0') {
        ImVec2 wSz = ImGui::CalcTextSize(weaponLabel);
        DrawShadowText(dl, ImVec2(rightAnchor - wSz.x, ringCenter.y - 24.0f), IM_COL32(240, 240, 232, 235), weaponLabel);
    }

    dl->AddLine(ImVec2(rightAnchor - 155.0f, ringCenter.y - 4.0f),
                ImVec2(rightAnchor, ringCenter.y - 4.0f),
                IM_COL32(255, 255, 255, 45), 1.0f);

    if (meleeMaxDurability > 0) {
        const float pipW = 11.0f;
        const float pipH = 3.5f;
        const float pipGap = 3.0f;
        const float totalPipsW = meleeMaxDurability * pipW + (meleeMaxDurability - 1) * pipGap;
        const float startX = rightAnchor - totalPipsW;
        const float pipY = ringCenter.y + 3.0f;

        DrawIconMeleeWeapon(dl, ImVec2(startX - 12.0f, pipY + 2.0f), 13.0f,
                            (meleeDurability > 0) ? IM_COL32(238, 235, 225, 230) : IM_COL32(150, 150, 150, 100),
                            meleeSpiked);

        for (int i = 0; i < meleeMaxDurability; ++i) {
            float px = startX + i * (pipW + pipGap);
            ImU32 pCol = (i < meleeDurability) ? IM_COL32(242, 236, 215, 235) : IM_COL32(255, 255, 255, 38);
            dl->AddRectFilled(ImVec2(px, pipY), ImVec2(px + pipW, pipY + pipH), pCol, 1.0f);
        }
    } else if (meleeLabel && meleeLabel[0] != '\0') {
        ImVec2 mSz = ImGui::CalcTextSize(meleeLabel);
        DrawShadowText(dl, ImVec2(rightAnchor - mSz.x, ringCenter.y + 1.0f), IM_COL32(200, 200, 192, 205), meleeLabel);
    }

    const float rowY = ringCenter.y + 16.0f;
    char shivStr[16], medStr[16];
    std::snprintf(shivStr, sizeof(shivStr), "%d", shivCount);
    std::snprintf(medStr, sizeof(medStr), "%d", medkitCount);

    ImVec2 shivSz = ImGui::CalcTextSize(shivStr);
    float sx = rightAnchor - shivSz.x;
    DrawShadowText(dl, ImVec2(sx, rowY), (shivCount > 0) ? IM_COL32(238, 238, 232, 235) : IM_COL32(150, 150, 150, 120), shivStr);
    DrawIconShivBlade(dl, ImVec2(sx - 11.0f, rowY + shivSz.y * 0.5f), 13.0f,
                      (shivCount > 0) ? IM_COL32(225, 230, 235, 235) : IM_COL32(150, 150, 150, 100));

    ImVec2 medSz = ImGui::CalcTextSize(medStr);
    float mx = sx - 34.0f - medSz.x;
    DrawShadowText(dl, ImVec2(mx, rowY), (medkitCount > 0) ? IM_COL32(238, 238, 232, 235) : IM_COL32(150, 150, 150, 120), medStr);
    DrawIconMedkitCross(dl, ImVec2(mx - 11.0f, rowY + medSz.y * 0.5f), 12.0f,
                        (medkitCount > 0) ? IM_COL32(235, 95, 90, 240) : IM_COL32(150, 150, 150, 100));
}

} // namespace Hela::SurvivalHUD
