#include "RibbonTrailSystem.h"
#include <algorithm>

namespace Hela {

void RibbonTrailSystem::GenerateTrailMesh(
    const RibbonTrailComponent& trail,
    std::vector<RibbonVertex>& outVertices,
    std::vector<uint32_t>& outIndices,
    int subSteps
) {
    outVertices.clear();
    outIndices.clear();

    const auto& pts = trail.Points;
    if (pts.size() < 2) return;

    subSteps = std::clamp(subSteps, 1, 8);
    const size_t totalPoints = pts.size();

    // Helper to clamp access for Catmull-Rom endpoints
    auto getPoint = [&](int idx) -> const RibbonTrailPoint& {
        int clamped = std::clamp(idx, 0, static_cast<int>(totalPoints) - 1);
        return pts[static_cast<size_t>(clamped)];
    };

    uint32_t vertOffset = 0;

    for (size_t i = 0; i < totalPoints - 1; ++i) {
        int i0 = static_cast<int>(i) - 1;
        int i1 = static_cast<int>(i);
        int i2 = static_cast<int>(i) + 1;
        int i3 = static_cast<int>(i) + 2;

        const auto& p0 = getPoint(i0);
        const auto& p1 = getPoint(i1);
        const auto& p2 = getPoint(i2);
        const auto& p3 = getPoint(i3);

        int maxStep = (i == totalPoints - 2) ? subSteps : (subSteps - 1);
        for (int step = 0; step <= maxStep; ++step) {
            float t = static_cast<float>(step) / static_cast<float>(subSteps);
            Vec3 base = CatmullRom(p0.PositionBase, p1.PositionBase, p2.PositionBase, p3.PositionBase, t);
            Vec3 tip  = CatmullRom(p0.PositionTip, p1.PositionTip, p2.PositionTip, p3.PositionTip, t);

            float alpha1 = p1.Alpha;
            float alpha2 = p2.Alpha;
            float alpha = alpha1 * (1.0f - t) + alpha2 * t;

            float widthRatio = 1.0f - (static_cast<float>(i * subSteps + step) / static_cast<float>((totalPoints - 1) * subSteps));
            float width = trail.StartWidth * widthRatio + trail.EndWidth * (1.0f - widthRatio);

            Vec3 ribbonDir = (tip - base);
            Vec3 ribbonMid = (base + tip) * 0.5f;
            base = ribbonMid - ribbonDir * (0.5f * width);
            tip  = ribbonMid + ribbonDir * (0.5f * width);

            Vec3 norm = Vec3::Cross(ribbonDir.Normalized(), Vec3(0.0f, 1.0f, 0.0f));
            if (norm.LengthSquared() < 0.001f) norm = {0.0f, 0.0f, 1.0f};

            Vec4 col = trail.ColorStart * (alpha) + trail.ColorEnd * (1.0f - alpha);
            col.w = alpha * trail.ColorStart.w;

            float u = static_cast<float>(i * subSteps + step) / static_cast<float>((totalPoints - 1) * subSteps);

            RibbonVertex vBase;
            vBase.Position = base;
            vBase.Normal = norm;
            vBase.Color = col;
            vBase.UV = {u, 0.0f};

            RibbonVertex vTip;
            vTip.Position = tip;
            vTip.Normal = norm;
            vTip.Color = col;
            vTip.UV = {u, 1.0f};

            outVertices.push_back(vBase);
            outVertices.push_back(vTip);

            if (vertOffset >= 2) {
                // Two triangles connecting previous pair to current pair
                uint32_t pBase = vertOffset - 2;
                uint32_t pTip  = vertOffset - 1;
                uint32_t cBase = vertOffset;
                uint32_t cTip  = vertOffset + 1;

                outIndices.push_back(pBase);
                outIndices.push_back(pTip);
                outIndices.push_back(cBase);

                outIndices.push_back(cBase);
                outIndices.push_back(pTip);
                outIndices.push_back(cTip);
            }

            vertOffset += 2;
        }
    }
}

} // namespace Hela
