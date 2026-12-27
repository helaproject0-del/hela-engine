#include "Gizmo.h"
#include "../Renderer/Model.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace Hela {

bool Gizmo::WorldToScreen(const Vec3& worldPos, const Mat4& viewProj, float vpW, float vpH, ImVec2& outScreenPos, float vpX, float vpY) {
    Vec4 clip = viewProj * Vec4(worldPos.x, worldPos.y, worldPos.z, 1.0f);
    if (clip.w <= 0.05f) {
        return false; // Point is behind the camera
    }

    float ndcX = clip.x / clip.w;
    float ndcY = clip.y / clip.w;

    outScreenPos.x = vpX + (ndcX + 1.0f) * 0.5f * vpW;
    outScreenPos.y = vpY + (1.0f - ndcY) * 0.5f * vpH;
    return true;
}

Ray Gizmo::ScreenToWorldRay(float mouseX, float mouseY, const Mat4& invViewProj, const Vec3& camPos, float vpW, float vpH, float vpX, float vpY) {
    float ndcX = (2.0f * (mouseX - vpX)) / vpW - 1.0f;
    float ndcY = 1.0f - (2.0f * (mouseY - vpY)) / vpH;

    Vec4 nearPointClip(ndcX, ndcY, -1.0f, 1.0f);
    Vec4 farPointClip(ndcX, ndcY, 1.0f, 1.0f);

    Vec4 nearWorld = invViewProj * nearPointClip;
    Vec4 farWorld = invViewProj * farPointClip;

    if (std::abs(nearWorld.w) > 1e-6f) nearWorld = nearWorld / nearWorld.w;
    if (std::abs(farWorld.w) > 1e-6f) farWorld = farWorld / farWorld.w;

    Vec3 dir = (Vec3(farWorld.x - nearWorld.x, farWorld.y - nearWorld.y, farWorld.z - nearWorld.z)).Normalized();
    return Ray(camPos, dir);
}

float Gizmo::DistanceToLineSegment(const ImVec2& p, const ImVec2& a, const ImVec2& b) {
    float l2 = (b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y);
    if (l2 < 0.0001f) {
        return std::sqrt((p.x - a.x) * (p.x - a.x) + (p.y - a.y) * (p.y - a.y));
    }
    float t = std::clamp(((p.x - a.x) * (b.x - a.x) + (p.y - a.y) * (b.y - a.y)) / l2, 0.0f, 1.0f);
    ImVec2 proj = ImVec2(a.x + t * (b.x - a.x), a.y + t * (b.y - a.y));
    return std::sqrt((p.x - proj.x) * (p.x - proj.x) + (p.y - proj.y) * (p.y - proj.y));
}

float Gizmo::SnapValue(float val, float step) {
    if (step <= 0.0001f) return val;
    return std::round(val / step) * step;
}

uint32_t Gizmo::PickEntity(Scene* scene, const Camera3D& camera, float mouseX, float mouseY, float vpX, float vpY, float vpW, float vpH) {
    if (!scene || vpW <= 0.0f || vpH <= 0.0f) return 0;

    Mat4 view = camera.GetViewMatrix();
    float aspect = vpW / vpH;
    Mat4 proj = Mat4::Perspective(ToRadians(camera.GetRenderFovDeg()), aspect, 0.1f, 350.0f);
    Mat4 invVP = (proj * view).Inverse();

    Ray ray = ScreenToWorldRay(mouseX, mouseY, invVP, camera.GetPosition(), vpW, vpH, vpX, vpY);

    float closestPropDist = 1e9f;
    uint32_t closestPropID = 0;
    float closestFloorDist = 1e9f;
    uint32_t closestFloorID = 0;

    for (const auto& entity : scene->GetEntities()) {
        if (!entity.Tag.Active) continue;

        const Vec3& scl = entity.Transform.Scale;
        const bool isFloorSlab = (scl.x >= 18.0f && scl.z >= 18.0f && scl.y <= 2.5f);

        // High-precision Oriented Bounding Box (OBB) testing via Entity Local Coordinates
        Mat4 world = scene->GetWorldTransform(entity.ID);
        Mat4 invWorld = world.Inverse();

        Vec3 localOrigin = invWorld.TransformPoint(ray.Origin);
        Vec3 localDir = invWorld.TransformVector(ray.Direction);
        float localDirLen = localDir.Length();
        if (localDirLen < 1e-6f) continue;
        localDir = localDir / localDirLen;
        Ray localRay(localOrigin, localDir);

        // Compute local bounding box extents
        Vec3 bMin = isFloorSlab ? Vec3(-0.50f, -0.50f, -0.50f) : Vec3(-0.55f, -0.55f, -0.55f);
        Vec3 bMax = isFloorSlab ? Vec3( 0.50f,  0.50f,  0.50f) : Vec3( 0.55f,  0.55f,  0.55f);

        const bool isCharacterEntity = entity.IsPlayer || entity.HasSkeletalMesh ||
            (entity.HasMesh && (entity.Mesh.ModelPath.find("manny") != std::string::npos ||
                                entity.Mesh.ModelPath.find("mannequin") != std::string::npos));

        if (isCharacterEntity) {
            bMin = Vec3(-0.55f, -0.05f, -0.55f);
            bMax = Vec3( 0.55f,  1.95f,  0.55f);
        } else if (entity.HasMesh) {
            if (entity.Mesh.Shape == MeshShape::CustomModel) {
                bMin = Vec3(-0.85f, -0.15f, -0.85f);
                bMax = Vec3( 0.85f,  2.00f,  0.85f);
                if (!entity.Mesh.ModelPath.empty()) {
                    if (auto model = ModelManager::GetOrLoadModel(entity.Mesh.ModelPath)) {
                        if (model->IsLoaded()) {
                            const AABB& mb = model->GetBounds();
                            if (mb.max.x > mb.min.x && mb.max.y > mb.min.y && mb.max.z > mb.min.z) {
                                bMin = mb.min - Vec3(0.10f, 0.10f, 0.10f);
                                bMax = mb.max + Vec3(0.10f, 0.10f, 0.10f);
                            }
                        }
                    }
                }
            } else if (entity.Mesh.Shape == MeshShape::Cylinder) {
                bMin = Vec3(-0.65f, -1.05f, -0.65f);
                bMax = Vec3( 0.65f,  1.05f,  0.65f);
            } else if (entity.Mesh.Shape == MeshShape::Sphere) {
                bMin = Vec3(-0.60f, -0.60f, -0.60f);
                bMax = Vec3( 0.60f,  0.60f,  0.60f);
            }
        } else if (entity.HasPointLight) {
            bMin = Vec3(-0.65f, -0.65f, -0.65f);
            bMax = Vec3( 0.65f,  0.65f,  0.65f);
        } else if (entity.HasCamera || entity.Tag.Tag.find("Camera") != std::string::npos) {
            bMin = Vec3(-0.36f, -0.25f, -0.46f);
            bMax = Vec3( 0.36f,  0.42f,  0.36f);
        } else if (entity.HasTriggerVolume) {
            bMin = -entity.TriggerVolume.Extents;
            bMax =  entity.TriggerVolume.Extents;
        } else if (entity.Tag.Tag.find("PlayerStart") != std::string::npos || entity.Tag.Tag.find("Spawn") != std::string::npos) {
            bMin = Vec3(-0.50f, 0.0f, -0.95f);
            bMax = Vec3( 0.50f, 1.75f, 0.50f);
        }

        if (entity.HasCollider && entity.Collider.Enabled && !isCharacterEntity) {
            Vec3 halfBox = entity.Collider.BoxSize * 0.5f;
            Vec3 cCenter = entity.Collider.CenterOffset;
            if (entity.Collider.AlignBottom) {
                cCenter.y += halfBox.y;
            }
            Vec3 cMin = cCenter - halfBox - Vec3(0.08f, 0.08f, 0.08f);
            Vec3 cMax = cCenter + halfBox + Vec3(0.08f, 0.08f, 0.08f);
            bMin = Vec3(std::min(bMin.x, cMin.x), std::min(bMin.y, cMin.y), std::min(bMin.z, cMin.z));
            bMax = Vec3(std::max(bMax.x, cMax.x), std::max(bMax.y, cMax.y), std::max(bMax.z, cMax.z));
        }

        float localHitDist = 0.0f;
        if (RayIntersectsAABB(localRay, bMin, bMax, localHitDist)) {
            // Transform hit point back to world space to compute true eye-to-hit distance
            Vec3 localHitPos = localOrigin + localDir * localHitDist;
            Vec3 worldHitPos = world.TransformPoint(localHitPos);
            float worldHitDist = (worldHitPos - ray.Origin).Length();

            if (!isFloorSlab) {
                if (worldHitDist < closestPropDist) {
                    closestPropDist = worldHitDist;
                    closestPropID = entity.ID;
                }
            }
        }
    }

    return closestPropID;
}

void Gizmo::DrawEntityBoundingBox(const EntityRecord& entity, const Mat4& viewProj, float vpX, float vpY, float vpW, float vpH) {
    if (vpW <= 0.0f || vpH <= 0.0f) return;
    ImDrawList* drawList = ImGui::GetBackgroundDrawList();
    drawList->PushClipRect(ImVec2(vpX, vpY), ImVec2(vpX + vpW, vpY + vpH), true);

    Mat4 transform = entity.Transform.GetTransform();
    auto drawLine3D = [&](const Vec3& localA, const Vec3& localB, ImU32 color, float thickness = 1.3f) {
        ImVec2 sA, sB;
        if (WorldToScreen(transform.TransformPoint(localA), viewProj, vpW, vpH, sA, vpX, vpY) &&
            WorldToScreen(transform.TransformPoint(localB), viewProj, vpW, vpH, sB, vpX, vpY)) {
            drawList->AddLine(sA, sB, color, thickness);
        }
    };

    const bool isCharacterEntity = entity.IsPlayer || entity.HasSkeletalMesh ||
        (entity.HasMesh && (entity.Mesh.ModelPath.find("manny") != std::string::npos ||
                            entity.Mesh.ModelPath.find("mannequin") != std::string::npos));

    const bool isSphereCol = (entity.HasCollider && entity.Collider.Enabled && entity.Collider.Type == ColliderType::Sphere) ||
                             (!entity.HasCollider && entity.HasMesh && entity.Mesh.Shape == MeshShape::Sphere);
    const bool isCylinderCol = (!isSphereCol && entity.HasMesh && entity.Mesh.Shape == MeshShape::Cylinder);

    // 1. Custom 3D Model Exact Mesh Collider Visualization (MeshShape wireframe)
    bool drewFittedCollider = false;
    if (!isCharacterEntity && entity.HasMesh && entity.Mesh.Shape == MeshShape::CustomModel && !entity.Mesh.ModelPath.empty()) {
        const bool useExactMesh = (!entity.HasCollider || (entity.Collider.Enabled && (entity.Collider.Type == ColliderType::MeshAABB || entity.Collider.AutoFitted)));
        if (useExactMesh) {
            if (auto model = ModelManager::GetOrLoadModel(entity.Mesh.ModelPath)) {
                if (model->IsLoaded()) {
                    size_t totalTris = 0;
                    for (const auto& sub : model->GetSubmeshes()) {
                        totalTris += sub.CollisionIndices.size() / 3;
                    }
                    if (totalTris > 0) {
                        const size_t triStride = std::max<size_t>(1, totalTris / 260);
                        const ImU32 meshCol = IM_COL32(45, 235, 145, 115);
                        size_t triCounter = 0;
                        for (const auto& sub : model->GetSubmeshes()) {
                            const auto& pos = sub.CollisionPositions;
                            const auto& idx = sub.CollisionIndices;
                            for (size_t i = 0; i + 2 < idx.size(); i += 3, ++triCounter) {
                                if (triCounter % triStride != 0) continue;
                                uint32_t i0 = idx[i], i1 = idx[i + 1], i2 = idx[i + 2];
                                if (i0 >= pos.size() || i1 >= pos.size() || i2 >= pos.size()) continue;
                                ImVec2 s0, s1, s2;
                                bool v0 = WorldToScreen(transform.TransformPoint(pos[i0]), viewProj, vpW, vpH, s0, vpX, vpY);
                                bool v1 = WorldToScreen(transform.TransformPoint(pos[i1]), viewProj, vpW, vpH, s1, vpX, vpY);
                                bool v2 = WorldToScreen(transform.TransformPoint(pos[i2]), viewProj, vpW, vpH, s2, vpX, vpY);
                                if (v0 && v1) drawList->AddLine(s0, s1, meshCol, 1.15f);
                                if (v1 && v2) drawList->AddLine(s1, s2, meshCol, 1.15f);
                                if (v2 && v0) drawList->AddLine(s2, s0, meshCol, 1.15f);
                            }
                        }
                        drewFittedCollider = true;
                    }
                }
            }
        }
    }

    // 2. Sphere Collider 3-Axis Rings Visualization
    if (isSphereCol) {
        float rad = (entity.HasCollider && entity.Collider.Enabled) ? entity.Collider.SphereRadius : 0.5f;
        Vec3 cOff = (entity.HasCollider && entity.Collider.Enabled) ? entity.Collider.CenterOffset : Vec3{0.0f, 0.0f, 0.0f};
        if (entity.HasCollider && entity.Collider.AlignBottom) cOff.y += rad;
        const ImU32 sphCol = IM_COL32(45, 235, 145, 185);
        const int segs = 32;
        for (int s = 0; s < segs; ++s) {
            float a0 = (static_cast<float>(s) / segs) * 2.0f * PI;
            float a1 = (static_cast<float>(s + 1) / segs) * 2.0f * PI;
            drawLine3D(cOff + Vec3(std::cos(a0) * rad, 0.0f, std::sin(a0) * rad),
                       cOff + Vec3(std::cos(a1) * rad, 0.0f, std::sin(a1) * rad), sphCol, 1.4f);
            drawLine3D(cOff + Vec3(std::cos(a0) * rad, std::sin(a0) * rad, 0.0f),
                       cOff + Vec3(std::cos(a1) * rad, std::sin(a1) * rad, 0.0f), sphCol, 1.4f);
            drawLine3D(cOff + Vec3(0.0f, std::cos(a0) * rad, std::sin(a0) * rad),
                       cOff + Vec3(0.0f, std::cos(a1) * rad, std::sin(a1) * rad), sphCol, 1.4f);
        }
        drawList->PopClipRect();
        return;
    }

    // 3. Cylinder Collider Visualization
    if (isCylinderCol) {
        Vec3 halfBox = (entity.HasCollider && entity.Collider.Enabled) ? (entity.Collider.BoxSize * 0.5f) : Vec3{0.4f, 1.0f, 0.4f};
        Vec3 cOff = (entity.HasCollider && entity.Collider.Enabled) ? entity.Collider.CenterOffset : Vec3{0.0f, 0.0f, 0.0f};
        if (entity.HasCollider && entity.Collider.AlignBottom) cOff.y += halfBox.y;
        const ImU32 cylCol = IM_COL32(45, 235, 145, 185);
        const int segs = 24;
        for (int s = 0; s < segs; ++s) {
            float a0 = (static_cast<float>(s) / segs) * 2.0f * PI;
            float a1 = (static_cast<float>(s + 1) / segs) * 2.0f * PI;
            Vec3 p0Bot = cOff + Vec3(std::cos(a0) * halfBox.x, -halfBox.y, std::sin(a0) * halfBox.z);
            Vec3 p1Bot = cOff + Vec3(std::cos(a1) * halfBox.x, -halfBox.y, std::sin(a1) * halfBox.z);
            Vec3 p0Top = cOff + Vec3(std::cos(a0) * halfBox.x,  halfBox.y, std::sin(a0) * halfBox.z);
            Vec3 p1Top = cOff + Vec3(std::cos(a1) * halfBox.x,  halfBox.y, std::sin(a1) * halfBox.z);
            drawLine3D(p0Bot, p1Bot, cylCol, 1.4f);
            drawLine3D(p0Top, p1Top, cylCol, 1.4f);
            if (s % 3 == 0) drawLine3D(p0Bot, p0Top, cylCol, 1.2f);
        }
        drawList->PopClipRect();
        return;
    }

    // 4. Compute local bounds for Box Collider / Selection Corner Brackets
    Vec3 bMin = {-0.5f, -0.5f, -0.5f};
    Vec3 bMax = { 0.5f,  0.5f,  0.5f};

    if (isCharacterEntity) {
        bMin = Vec3(-0.45f, 0.0f, -0.45f);
        bMax = Vec3( 0.45f, 1.85f, 0.45f);
    } else if (entity.HasCamera || entity.Tag.Tag.find("Camera") != std::string::npos) {
        bMin = Vec3(-0.24f, -0.17f, -0.40f);
        bMax = Vec3( 0.24f,  0.38f,  0.30f);

        // Draw Unreal Engine-Style 3D Camera View Frustum Pyramid
        const float fovDeg = entity.HasCamera ? std::clamp(entity.Camera.FOV, 15.0f, 140.0f) : 60.0f;
        const float aspect = 16.0f / 9.0f;
        const float nearDist = 0.40f;
        const float farDist  = 4.80f;
        const float tanHalf  = std::tan(ToRadians(fovDeg * 0.5f));

        float nearH = nearDist * tanHalf;
        float nearW = nearH * aspect;
        float farH  = farDist * tanHalf;
        float farW  = farH * aspect;
        if (entity.HasCamera && entity.Camera.IsOrthographic) {
            nearH = farH = std::clamp(entity.Camera.OrthoSize * 0.25f, 0.3f, 4.0f);
            nearW = farW = nearH * aspect;
        }

        Vec3 nTL = {-nearW,  nearH, -nearDist};
        Vec3 nTR = { nearW,  nearH, -nearDist};
        Vec3 nBR = { nearW, -nearH, -nearDist};
        Vec3 nBL = {-nearW, -nearH, -nearDist};

        Vec3 fTL = {-farW,  farH, -farDist};
        Vec3 fTR = { farW,  farH, -farDist};
        Vec3 fBR = { farW, -farH, -farDist};
        Vec3 fBL = {-farW, -farH, -farDist};

        const ImU32 frustumEdgeCol = IM_COL32(60, 215, 255, 225);
        const ImU32 frustumRayCol  = IM_COL32(255, 195, 55, 195);
        const ImU32 frustumAxisCol = IM_COL32(60, 215, 255, 130);

        // Near frame
        drawLine3D(nTL, nTR, frustumEdgeCol, 1.8f);
        drawLine3D(nTR, nBR, frustumEdgeCol, 1.8f);
        drawLine3D(nBR, nBL, frustumEdgeCol, 1.8f);
        drawLine3D(nBL, nTL, frustumEdgeCol, 1.8f);

        // Far frame
        drawLine3D(fTL, fTR, frustumEdgeCol, 2.0f);
        drawLine3D(fTR, fBR, frustumEdgeCol, 2.0f);
        drawLine3D(fBR, fBL, frustumEdgeCol, 2.0f);
        drawLine3D(fBL, fTL, frustumEdgeCol, 2.0f);

        // 4 Pyramid corner rays from near lens aperture to far frame
        drawLine3D(nTL, fTL, frustumRayCol, 1.5f);
        drawLine3D(nTR, fTR, frustumRayCol, 1.5f);
        drawLine3D(nBR, fBR, frustumRayCol, 1.5f);
        drawLine3D(nBL, fBL, frustumRayCol, 1.5f);

        // Center optical line-of-sight axis
        drawLine3D({0.0f, 0.0f, -nearDist}, {0.0f, 0.0f, -farDist}, frustumAxisCol, 1.2f);

        // Classic Unreal "Up" Triangle Indicator above the far frame top edge
        Vec3 upBaseL = {-farW * 0.22f, farH + 0.06f, -farDist};
        Vec3 upBaseR = { farW * 0.22f, farH + 0.06f, -farDist};
        Vec3 upApex  = { 0.0f,         farH + farH * 0.28f + 0.06f, -farDist};
        drawLine3D(upBaseL, upBaseR, frustumEdgeCol, 1.8f);
        drawLine3D(upBaseR, upApex,  frustumEdgeCol, 1.8f);
        drawLine3D(upApex,  upBaseL, frustumEdgeCol, 1.8f);
    } else if (entity.HasPointLight) {
        bMin = Vec3(-0.28f, -0.28f, -0.34f);
        bMax = Vec3( 0.28f,  0.28f,  0.28f);
        const Vec3 lCol = entity.PointLight.Color;
        const ImU32 outerCol = IM_COL32(
            static_cast<int>(std::clamp(lCol.x * 255.0f, 90.0f, 255.0f)),
            static_cast<int>(std::clamp(lCol.y * 255.0f, 90.0f, 255.0f)),
            static_cast<int>(std::clamp(lCol.z * 255.0f, 60.0f, 255.0f)), 215);
        const ImU32 innerCol = IM_COL32(255, 240, 150, 235);

        if (entity.PointLight.IsSpotLight) {
            const float coneLen = std::clamp(entity.PointLight.Radius * 0.65f, 1.8f, 18.0f);
            const float outDeg = std::clamp(entity.PointLight.OuterConeAngle, 5.0f, 80.0f);
            const float inDeg  = std::clamp(entity.PointLight.InnerConeAngle, 1.0f, outDeg);
            const float rOuter = coneLen * std::tan(ToRadians(outDeg));
            const float rInner = coneLen * std::tan(ToRadians(inDeg));
            const int segs = 28;
            for (int s = 0; s < segs; ++s) {
                float a0 = (static_cast<float>(s) / segs) * 2.0f * PI;
                float a1 = (static_cast<float>(s + 1) / segs) * 2.0f * PI;
                Vec3 p0Out = {std::cos(a0) * rOuter, std::sin(a0) * rOuter, -coneLen};
                Vec3 p1Out = {std::cos(a1) * rOuter, std::sin(a1) * rOuter, -coneLen};
                Vec3 p0In  = {std::cos(a0) * rInner, std::sin(a0) * rInner, -coneLen};
                Vec3 p1In  = {std::cos(a1) * rInner, std::sin(a1) * rInner, -coneLen};
                drawLine3D(p0Out, p1Out, outerCol, 1.7f);
                drawLine3D(p0In,  p1In,  innerCol, 1.4f);
                if (s % 7 == 0) {
                    drawLine3D({0.0f, 0.0f, -0.22f}, p0Out, outerCol, 1.4f);
                    drawLine3D({0.0f, 0.0f, -0.22f}, p0In,  innerCol, 1.1f);
                }
            }
            drawLine3D({0.0f, 0.0f, -0.22f}, {0.0f, 0.0f, -coneLen}, innerCol, 1.3f);
        } else {
            // 3D PointLight Attenuation Radius Sphere (3 Orthogonal Rings)
            const float rad = std::clamp(entity.PointLight.Radius, 0.5f, 35.0f);
            const int segs = 36;
            for (int s = 0; s < segs; ++s) {
                float a0 = (static_cast<float>(s) / segs) * 2.0f * PI;
                float a1 = (static_cast<float>(s + 1) / segs) * 2.0f * PI;
                drawLine3D({std::cos(a0) * rad, 0.0f, std::sin(a0) * rad},
                           {std::cos(a1) * rad, 0.0f, std::sin(a1) * rad}, outerCol, 1.35f);
                drawLine3D({std::cos(a0) * rad, std::sin(a0) * rad, 0.0f},
                           {std::cos(a1) * rad, std::sin(a1) * rad, 0.0f}, outerCol, 1.35f);
                drawLine3D({0.0f, std::cos(a0) * rad, std::sin(a0) * rad},
                           {0.0f, std::cos(a1) * rad, std::sin(a1) * rad}, outerCol, 1.35f);
            }
        }
    } else if (entity.HasTriggerVolume) {
        bMin = -entity.TriggerVolume.Extents;
        bMax =  entity.TriggerVolume.Extents;
    } else if (entity.HasPostProcessVolume) {
        bMin = -entity.PostProcessVolume.Extents;
        bMax =  entity.PostProcessVolume.Extents;
        if (entity.PostProcessVolume.IsUnbound) {
            const ImU32 crossCol = IM_COL32(210, 130, 255, 235);
            const float s = 8.0f;
            drawLine3D({-s, 0.0f, 0.0f}, {s, 0.0f, 0.0f}, crossCol, 1.8f);
            drawLine3D({0.0f, -s, 0.0f}, {0.0f, s, 0.0f}, crossCol, 1.8f);
            drawLine3D({0.0f, 0.0f, -s}, {0.0f, 0.0f, s}, crossCol, 1.8f);
        }
    } else if (entity.HasAudioSource) {
        bMin = Vec3(-0.35f, -0.35f, -0.35f);
        bMax = Vec3( 0.35f,  0.35f,  0.35f);
        if (entity.AudioSource.Spatial3D) {
            // UE5 Concentric 3D Attenuation Wireframe Spheres
            const float minR = std::max(entity.AudioSource.MinDistance, 0.2f);
            const float maxR = std::max(entity.AudioSource.MaxDistance, minR + 0.5f);
            const ImU32 innerCol = IM_COL32(255, 235, 50, 220);  // Inner 100% volume sphere
            const ImU32 outerCol = IM_COL32(255, 145, 30, 170);  // Outer falloff sphere
            const int segs = 32;
            for (int s = 0; s < segs; ++s) {
                float a0 = (static_cast<float>(s) / segs) * 2.0f * PI;
                float a1 = (static_cast<float>(s + 1) / segs) * 2.0f * PI;
                // Inner sphere rings (XY, XZ, YZ)
                drawLine3D({std::cos(a0) * minR, 0.0f, std::sin(a0) * minR}, {std::cos(a1) * minR, 0.0f, std::sin(a1) * minR}, innerCol, 1.5f);
                drawLine3D({std::cos(a0) * minR, std::sin(a0) * minR, 0.0f}, {std::cos(a1) * minR, std::sin(a1) * minR, 0.0f}, innerCol, 1.5f);
                drawLine3D({0.0f, std::cos(a0) * minR, std::sin(a0) * minR}, {0.0f, std::cos(a1) * minR, std::sin(a1) * minR}, innerCol, 1.5f);

                // Outer sphere rings (XY, XZ, YZ)
                drawLine3D({std::cos(a0) * maxR, 0.0f, std::sin(a0) * maxR}, {std::cos(a1) * maxR, 0.0f, std::sin(a1) * maxR}, outerCol, 1.4f);
                drawLine3D({std::cos(a0) * maxR, std::sin(a0) * maxR, 0.0f}, {std::cos(a1) * maxR, std::sin(a1) * maxR, 0.0f}, outerCol, 1.4f);
                drawLine3D({0.0f, std::cos(a0) * maxR, std::sin(a0) * maxR}, {0.0f, std::cos(a1) * maxR, std::sin(a1) * maxR}, outerCol, 1.4f);
            }
        }
    } else if (entity.HasParticleEmitter) {
        const float rad = std::max(entity.ParticleEmitter.SpawnRadius, 0.25f);
        const float height = std::max(entity.ParticleEmitter.Speed * entity.ParticleEmitter.Lifetime, 0.6f);
        bMin = Vec3(-rad, 0.0f, -rad);
        bMax = Vec3( rad, height, rad);
        const ImU32 emitterCol = IM_COL32(255, 160, 40, 220);
        const ImU32 rayCol     = IM_COL32(255, 210, 80, 180);
        const int segs = 24;
        for (int s = 0; s < segs; ++s) {
            float a0 = (static_cast<float>(s) / segs) * 2.0f * PI;
            float a1 = (static_cast<float>(s + 1) / segs) * 2.0f * PI;
            drawLine3D({std::cos(a0) * rad, 0.02f, std::sin(a0) * rad},
                       {std::cos(a1) * rad, 0.02f, std::sin(a1) * rad}, emitterCol, 1.6f);
            if (s % 4 == 0) {
                drawLine3D({std::cos(a0) * rad, 0.02f, std::sin(a0) * rad},
                           {std::cos(a0) * rad * 0.4f, height, std::sin(a0) * rad * 0.4f}, rayCol, 1.3f);
            }
        }
        drawLine3D({0.0f, 0.02f, 0.0f}, {0.0f, height, 0.0f}, emitterCol, 1.6f);
    } else if (entity.HasDecal) {
        const Vec3 half = entity.Decal.Size * 0.5f;
        bMin = -half;
        bMax = half;
        const ImU32 arrowCol = IM_COL32(255, 215, 60, 240);
        if (entity.Decal.ProjectForward) {
            drawLine3D(Vec3(0.0f, 0.0f, half.z * 0.5f), Vec3(0.0f, 0.0f, -half.z), arrowCol, 2.0f);
            drawLine3D(Vec3(0.0f, 0.0f, -half.z), Vec3(half.x * 0.2f, 0.0f, -half.z * 0.6f), arrowCol, 1.8f);
            drawLine3D(Vec3(0.0f, 0.0f, -half.z), Vec3(-half.x * 0.2f, 0.0f, -half.z * 0.6f), arrowCol, 1.8f);
        } else {
            drawLine3D(Vec3(0.0f, half.y * 0.5f, 0.0f), Vec3(0.0f, -half.y, 0.0f), arrowCol, 2.0f);
            drawLine3D(Vec3(0.0f, -half.y, 0.0f), Vec3(half.x * 0.2f, -half.y * 0.6f, 0.0f), arrowCol, 1.8f);
            drawLine3D(Vec3(0.0f, -half.y, 0.0f), Vec3(-half.x * 0.2f, -half.y * 0.6f, 0.0f), arrowCol, 1.8f);
        }
    } else if (entity.Tag.Tag.find("PlayerStart") != std::string::npos || entity.Tag.Tag.find("Spawn") != std::string::npos) {
        bMin = Vec3(-0.42f, 0.0f, -0.42f);
        bMax = Vec3( 0.42f, 1.72f, 0.42f);
        const ImU32 arrowCol = IM_COL32(45, 245, 160, 235);
        drawLine3D({0.0f, 0.95f, 0.0f}, {0.0f, 0.95f, -1.15f}, arrowCol, 2.4f);
        drawLine3D({0.0f, 0.95f, -1.15f}, {-0.22f, 0.95f, -0.82f}, arrowCol, 2.2f);
        drawLine3D({0.0f, 0.95f, -1.15f}, { 0.22f, 0.95f, -0.82f}, arrowCol, 2.2f);
    } else if (entity.HasCollider && entity.Collider.Enabled && entity.Collider.Type == ColliderType::Box) {
        Vec3 halfBox = entity.Collider.BoxSize * 0.5f;
        Vec3 cOff = entity.Collider.CenterOffset;
        if (entity.Collider.AlignBottom) cOff.y += halfBox.y;
        bMin = cOff - halfBox;
        bMax = cOff + halfBox;
    } else if (entity.HasMesh && entity.Mesh.Shape == MeshShape::CustomModel) {
        bMin = Vec3(-0.65f, 0.0f, -0.65f);
        bMax = Vec3( 0.65f, 1.60f, 0.65f);
        if (!entity.Mesh.ModelPath.empty()) {
            if (auto model = ModelManager::GetOrLoadModel(entity.Mesh.ModelPath)) {
                if (model->IsLoaded()) {
                    const AABB& mb = model->GetBounds();
                    if (mb.max.x > mb.min.x && mb.max.y > mb.min.y && mb.max.z > mb.min.z) {
                        bMin = mb.min;
                        bMax = mb.max;
                    }
                }
            }
        }
    }

    // 8 local corners
    Vec3 localCorners[8] = {
        {bMin.x, bMin.y, bMin.z},
        {bMax.x, bMin.y, bMin.z},
        {bMax.x, bMin.y, bMax.z},
        {bMin.x, bMin.y, bMax.z},
        {bMin.x, bMax.y, bMin.z},
        {bMax.x, bMax.y, bMin.z},
        {bMax.x, bMax.y, bMax.z},
        {bMin.x, bMax.y, bMax.z}
    };

    const int edges[12][2] = {
        {0, 1}, {1, 2}, {2, 3}, {3, 0}, // Bottom face
        {4, 5}, {5, 6}, {6, 7}, {7, 4}, // Top face
        {0, 4}, {1, 5}, {2, 6}, {3, 7}  // Vertical pillars
    };

    if (drewFittedCollider) {
        // Draw sleek Unreal-style corner brackets around the outer bounds so the fitted 3D mesh collider stands out clearly
        const ImU32 bracketCol = IM_COL32(0, 220, 255, 190);
        for (int i = 0; i < 12; ++i) {
            const Vec3& c0 = localCorners[edges[i][0]];
            const Vec3& c1 = localCorners[edges[i][1]];
            Vec3 d = (c1 - c0) * 0.20f;
            drawLine3D(c0, c0 + d, bracketCol, 1.6f);
            drawLine3D(c1, c1 - d, bracketCol, 1.6f);
        }
    } else {
        ImVec2 screenCorners[8];
        bool visible[8];
        for (int i = 0; i < 8; ++i) {
            Vec3 worldCorner = transform.TransformPoint(localCorners[i]);
            visible[i] = WorldToScreen(worldCorner, viewProj, vpW, vpH, screenCorners[i], vpX, vpY);
        }
        ImU32 boxCol = IM_COL32(0, 220, 255, 165);
        if (entity.HasPostProcessVolume) {
            boxCol = IM_COL32(175, 95, 255, 220); // UE5 Violet PostProcess Volume
        } else if (entity.HasTriggerVolume) {
            if (entity.TriggerVolume.Action == TriggerAction::VictoryGate) {
                boxCol = IM_COL32(255, 215, 0, 220); // Gold
            } else if (entity.TriggerVolume.Action == TriggerAction::HealHero) {
                boxCol = IM_COL32(50, 255, 120, 220); // Emerald
            } else {
                boxCol = IM_COL32(255, 70, 70, 210); // Crimson Hazard / KillZ
            }
        } else if (entity.HasParticleEmitter) {
            boxCol = IM_COL32(255, 170, 45, 195);
        } else if (entity.HasDecal) {
            boxCol = IM_COL32(0, 225, 255, 210);
        } else if (entity.HasAudioSource) {
            boxCol = IM_COL32(255, 215, 60, 195);
        }
        for (int i = 0; i < 12; ++i) {
            int i0 = edges[i][0];
            int i1 = edges[i][1];
            if (visible[i0] && visible[i1]) {
                drawList->AddLine(screenCorners[i0], screenCorners[i1], boxCol, 1.4f);
            }
        }
    }
    drawList->PopClipRect();
}

void Gizmo::UpdateAndRender(Scene* scene, uint32_t& selectedEntityID, const Camera3D& camera, float vpX, float vpY, float vpW, float vpH) {
    if (!scene || selectedEntityID == 0 || vpW <= 0.0f || vpH <= 0.0f) {
        m_HoveredAxis = GizmoAxis::None;
        m_IsDragging = false;
        return;
    }

    EntityRecord* selected = nullptr;
    for (auto& rec : scene->GetEntities()) {
        if (rec.ID == selectedEntityID) {
            selected = &rec;
            break;
        }
    }

    if (!selected) {
        m_HoveredAxis = GizmoAxis::None;
        m_IsDragging = false;
        return;
    }

    Mat4 view = camera.GetViewMatrix();
    float aspect = vpW / vpH;
    Mat4 proj = Mat4::Perspective(ToRadians(camera.GetRenderFovDeg()), aspect, 0.1f, 350.0f);
    Mat4 viewProj = proj * view;

    // Draw the subtle electric cyan bounding box around the selected actor
    DrawEntityBoundingBox(*selected, viewProj, vpX, vpY, vpW, vpH);

    // Compute pivot and axis directions
    Vec3 pivot3D = selected->Transform.Position;
    const bool isFloorSlab = (selected->Transform.Scale.x >= 18.0f &&
                              selected->Transform.Scale.z >= 18.0f &&
                              selected->Transform.Scale.y <= 2.5f);
    if (isFloorSlab && pivot3D.y < 0.0f) {
        pivot3D.y += selected->Transform.Scale.y * 0.5f + 0.05f;
    }

    ImVec2 screenPivot;
    if (!WorldToScreen(pivot3D, viewProj, vpW, vpH, screenPivot, vpX, vpY)) {
        m_HoveredAxis = GizmoAxis::None;
        m_IsDragging = false;
        return;
    }

    Vec3 axisX(1.0f, 0.0f, 0.0f);
    Vec3 axisY(0.0f, 1.0f, 0.0f);
    Vec3 axisZ(0.0f, 0.0f, 1.0f);

    if (m_Space == GizmoSpace::Local) {
        Mat4 rotMat = Mat4::RotateY(ToRadians(selected->Transform.Rotation.y)) *
                      Mat4::RotateX(ToRadians(selected->Transform.Rotation.x)) *
                      Mat4::RotateZ(ToRadians(selected->Transform.Rotation.z));
        axisX = rotMat.TransformVector({1.0f, 0.0f, 0.0f}).Normalized();
        axisY = rotMat.TransformVector({0.0f, 1.0f, 0.0f}).Normalized();
        axisZ = rotMat.TransformVector({0.0f, 0.0f, 1.0f}).Normalized();
    }

    // World length sized dynamically to keep screen gizmo at constant ~80 pixel radius
    float camDist = (pivot3D - camera.GetPosition()).Length();
    float axisLenWorld = std::max(camDist * 0.14f, 0.5f);

    Vec3 endX3D = pivot3D + axisX * axisLenWorld;
    Vec3 endY3D = pivot3D + axisY * axisLenWorld;
    Vec3 endZ3D = pivot3D + axisZ * axisLenWorld;

    ImVec2 screenX, screenY, screenZ;
    bool visX = WorldToScreen(endX3D, viewProj, vpW, vpH, screenX, vpX, vpY);
    bool visY = WorldToScreen(endY3D, viewProj, vpW, vpH, screenY, vpX, vpY);
    bool visZ = WorldToScreen(endZ3D, viewProj, vpW, vpH, screenZ, vpX, vpY);

    // If an axis endpoint lies behind the camera near plane, fallback gracefully so the Gizmo never vanishes
    if (!visX) {
        Vec3 midX = pivot3D + axisX * (axisLenWorld * 0.35f);
        if (!WorldToScreen(midX, viewProj, vpW, vpH, screenX, vpX, vpY)) {
            screenX = ImVec2(screenPivot.x + 65.0f, screenPivot.y);
        }
    }
    if (!visY) {
        Vec3 midY = pivot3D + axisY * (axisLenWorld * 0.35f);
        if (!WorldToScreen(midY, viewProj, vpW, vpH, screenY, vpX, vpY)) {
            screenY = ImVec2(screenPivot.x, screenPivot.y - 65.0f);
        }
    }
    if (!visZ) {
        Vec3 midZ = pivot3D + axisZ * (axisLenWorld * 0.35f);
        if (!WorldToScreen(midZ, viewProj, vpW, vpH, screenZ, vpX, vpY)) {
            screenZ = ImVec2(screenPivot.x - 45.0f, screenPivot.y + 40.0f);
        }
    }

    ImGuiIO& io = ImGui::GetIO();
    ImVec2 mouse = io.MousePos;

    // Ignore gizmo hover when mouse is outside the 3D viewport or hovering over UI windows,
    // but ALWAYS continue to render the Gizmo visuals below!
    bool mouseInViewport = (mouse.x >= vpX && mouse.x <= vpX + vpW && mouse.y >= vpY && mouse.y <= vpY + vpH);
    bool allowGizmoInput = m_IsDragging || (mouseInViewport && !io.WantCaptureMouse);
    if (!allowGizmoInput) {
        m_HoveredAxis = GizmoAxis::None;
    }

    // Detect Hover when not currently dragging
    if (allowGizmoInput && !m_IsDragging) {
        m_HoveredAxis = GizmoAxis::None;

        float distCenter = std::sqrt((mouse.x - screenPivot.x) * (mouse.x - screenPivot.x) +
                                     (mouse.y - screenPivot.y) * (mouse.y - screenPivot.y));

        if (m_Operation == GizmoOperation::Scale && distCenter < 12.0f) {
            m_HoveredAxis = GizmoAxis::XYZ; // Uniform scale
        } else if (m_Operation == GizmoOperation::Rotate) {
            // Check distance to front-facing rotation arcs only (Unreal Engine standard)
            const int numSegs = 48;
            float ringRad = axisLenWorld * 0.85f;
            Vec3 toCam = (camera.GetPosition() - pivot3D).Normalized();

            auto distToArc = [&](const Vec3& uAxis, const Vec3& vAxis) -> float {
                float bestD = 1e9f;
                ImVec2 prevScr;
                bool prevVis = false;
                for (int i = 0; i <= numSegs; ++i) {
                    float theta = (static_cast<float>(i) / static_cast<float>(numSegs)) * 2.0f * PI;
                    Vec3 offset = (uAxis * std::cos(theta) + vAxis * std::sin(theta)) * ringRad;
                    if (Vec3::Dot(offset.Normalized(), toCam) < -0.05f) {
                        prevVis = false;
                        continue;
                    }
                    Vec3 pt3D = pivot3D + offset;
                    ImVec2 ptScr;
                    bool vis = WorldToScreen(pt3D, viewProj, vpW, vpH, ptScr, vpX, vpY);
                    if (prevVis && vis) {
                        float d = DistanceToLineSegment(mouse, prevScr, ptScr);
                        if (d < bestD) bestD = d;
                    }
                    prevScr = ptScr;
                    prevVis = vis;
                }
                return bestD;
            };
            float dRingX = distToArc(axisY, axisZ);
            float dRingY = distToArc(axisX, axisZ);
            float dRingZ = distToArc(axisX, axisY);
            float minDist = 13.0f; // Friendly click tolerance
            if (dRingX < minDist) { minDist = dRingX; m_HoveredAxis = GizmoAxis::X; }
            if (dRingY < minDist) { minDist = dRingY; m_HoveredAxis = GizmoAxis::Y; }
            if (dRingZ < minDist) { minDist = dRingZ; m_HoveredAxis = GizmoAxis::Z; }
        } else {
            float dX = DistanceToLineSegment(mouse, screenPivot, screenX);
            float dY = DistanceToLineSegment(mouse, screenPivot, screenY);
            float dZ = DistanceToLineSegment(mouse, screenPivot, screenZ);

            float threshold = 9.0f;
            float minDist = threshold;

            // Check Planar handles (XZ, XY, YZ)
            float planeFrac = 0.35f;
            Vec3 pPlaneXZ_3D = pivot3D + (axisX + axisZ) * (axisLenWorld * planeFrac);
            Vec3 pPlaneXY_3D = pivot3D + (axisX + axisY) * (axisLenWorld * planeFrac);
            Vec3 pPlaneYZ_3D = pivot3D + (axisY + axisZ) * (axisLenWorld * planeFrac);
            ImVec2 sPlaneXZ, sPlaneXY, sPlaneYZ;
            bool vPlaneXZ = WorldToScreen(pPlaneXZ_3D, viewProj, vpW, vpH, sPlaneXZ, vpX, vpY);
            bool vPlaneXY = WorldToScreen(pPlaneXY_3D, viewProj, vpW, vpH, sPlaneXY, vpX, vpY);
            bool vPlaneYZ = WorldToScreen(pPlaneYZ_3D, viewProj, vpW, vpH, sPlaneYZ, vpX, vpY);

            if (m_Operation == GizmoOperation::Translate) {
                if (vPlaneXZ && std::sqrt((mouse.x - sPlaneXZ.x)*(mouse.x - sPlaneXZ.x) + (mouse.y - sPlaneXZ.y)*(mouse.y - sPlaneXZ.y)) < 16.0f) {
                    m_HoveredAxis = GizmoAxis::XZ;
                } else if (vPlaneXY && std::sqrt((mouse.x - sPlaneXY.x)*(mouse.x - sPlaneXY.x) + (mouse.y - sPlaneXY.y)*(mouse.y - sPlaneXY.y)) < 16.0f) {
                    m_HoveredAxis = GizmoAxis::XY;
                } else if (vPlaneYZ && std::sqrt((mouse.x - sPlaneYZ.x)*(mouse.x - sPlaneYZ.x) + (mouse.y - sPlaneYZ.y)*(mouse.y - sPlaneYZ.y)) < 16.0f) {
                    m_HoveredAxis = GizmoAxis::YZ;
                }
            }

            if (m_HoveredAxis == GizmoAxis::None) {
                if (dX < minDist) { minDist = dX; m_HoveredAxis = GizmoAxis::X; }
                if (dY < minDist) { minDist = dY; m_HoveredAxis = GizmoAxis::Y; }
                if (dZ < minDist) { minDist = dZ; m_HoveredAxis = GizmoAxis::Z; }
            }
        }
    }

    // Drag interaction
    if (allowGizmoInput && io.MouseDown[0]) {
        if (!m_IsDragging) {
            if (m_HoveredAxis != GizmoAxis::None) {
                if (scene) scene->PushUndoState();
                // UNREAL ENGINE 5 SIGNATURE FEATURE: ALT + DRAG TO DUPLICATE ACTOR
                if (io.KeyAlt && scene && selected) {
                    m_IsAltDuplicating = true;
                    std::string newTag = selected->Tag.Tag + "_Copy";
                    Entity clone = scene->CreateEntity(newTag);
                    clone.GetTransform().Position = selected->Transform.Position;
                    clone.GetTransform().Rotation = selected->Transform.Rotation;
                    clone.GetTransform().Scale = selected->Transform.Scale;
                    if (selected->HasMesh) clone.AddMesh(selected->Mesh);
                    if (selected->HasSkeletalMesh) clone.AddSkeletalMesh(selected->SkeletalMesh);
                    if (selected->HasPointLight) clone.AddPointLight(selected->PointLight);
                    if (selected->HasInteractive) clone.AddInteractive(selected->Interactive);
                    if (selected->HasTriggerVolume) clone.AddTriggerVolume(selected->TriggerVolume);
                    if (selected->HasRigidBody) clone.AddRigidBody(selected->RigidBody);
                    if (selected->HasCollider) clone.AddCollider(selected->Collider);
                    if (selected->HasScript) clone.AddScript(selected->Script);
                    if (selected->HasAudioSource) clone.AddAudioSource(selected->AudioSource);
                    if (selected->HasCamera) clone.AddCamera(selected->Camera);
                    if (selected->HasUICanvas) clone.AddUICanvas(selected->UICanvasComp);

                    selectedEntityID = clone.GetID();
                    selected = nullptr;
                    for (auto& rec : scene->GetEntities()) {
                        if (rec.ID == selectedEntityID) {
                            selected = &rec;
                            break;
                        }
                    }
                } else {
                    m_IsAltDuplicating = false;
                }

                m_IsDragging = true;
                m_ActiveAxis = m_HoveredAxis;
                m_DragStartMouse = mouse;
                if (selected) {
                    m_InitialPosition = selected->Transform.Position;
                    m_InitialRotation = selected->Transform.Rotation;
                    m_InitialScale = selected->Transform.Scale;
                }
            }
        } else {
            // Currently dragging
            float dx = mouse.x - m_DragStartMouse.x;
            float dy = mouse.y - m_DragStartMouse.y;

            if (m_Operation == GizmoOperation::Translate) {
                auto applyTranslateAxis = [&](const ImVec2& scrTip, const Vec3& worldAxis, float initVal, float& targetVal) {
                    ImVec2 scrDir = ImVec2(scrTip.x - screenPivot.x, scrTip.y - screenPivot.y);
                    float dirLen = std::sqrt(scrDir.x * scrDir.x + scrDir.y * scrDir.y);
                    if (dirLen > 0.001f) {
                        float proj = (dx * scrDir.x + dy * scrDir.y) / (dirLen * dirLen);
                        float worldDelta = proj * axisLenWorld;
                        float newVal = initVal + worldDelta;
                        if (m_SnapEnabled) newVal = SnapValue(newVal, m_TranslateSnap);
                        targetVal = newVal;
                    }
                };

                if (m_ActiveAxis == GizmoAxis::X) applyTranslateAxis(screenX, axisX, m_InitialPosition.x, selected->Transform.Position.x);
                else if (m_ActiveAxis == GizmoAxis::Y) applyTranslateAxis(screenY, axisY, m_InitialPosition.y, selected->Transform.Position.y);
                else if (m_ActiveAxis == GizmoAxis::Z) applyTranslateAxis(screenZ, axisZ, m_InitialPosition.z, selected->Transform.Position.z);
                else if (m_ActiveAxis == GizmoAxis::XZ) {
                    // Ground Plane Slider: Translate simultaneously on X and Z
                    applyTranslateAxis(screenX, axisX, m_InitialPosition.x, selected->Transform.Position.x);
                    applyTranslateAxis(screenZ, axisZ, m_InitialPosition.z, selected->Transform.Position.z);
                } else if (m_ActiveAxis == GizmoAxis::XY) {
                    applyTranslateAxis(screenX, axisX, m_InitialPosition.x, selected->Transform.Position.x);
                    applyTranslateAxis(screenY, axisY, m_InitialPosition.y, selected->Transform.Position.y);
                } else if (m_ActiveAxis == GizmoAxis::YZ) {
                    applyTranslateAxis(screenY, axisY, m_InitialPosition.y, selected->Transform.Position.y);
                    applyTranslateAxis(screenZ, axisZ, m_InitialPosition.z, selected->Transform.Position.z);
                }
            }
            else if (m_Operation == GizmoOperation::Rotate) {
                // Unreal Engine-Style Effortless Drag Rotation:
                // Smooth linear mouse delta translates directly into predictable, natural degrees
                float deltaAngleDeg = 0.0f;
                float dMouseX = mouse.x - m_DragStartMouse.x;
                float dMouseY = m_DragStartMouse.y - mouse.y; // Up is positive

                if (m_ActiveAxis == GizmoAxis::Y) {
                    // Yaw (Heading): Dragging mouse right turns clockwise, left turns counter-clockwise
                    deltaAngleDeg = dMouseX * 0.70f;
                } else if (m_ActiveAxis == GizmoAxis::X) {
                    // Pitch: Dragging mouse up tilts forward/up, down tilts backward
                    deltaAngleDeg = dMouseY * 0.70f;
                } else if (m_ActiveAxis == GizmoAxis::Z) {
                    // Roll: Dragging mouse right rolls right, left rolls left
                    deltaAngleDeg = dMouseX * 0.70f;
                }

                if (m_SnapEnabled) {
                    deltaAngleDeg = std::round(deltaAngleDeg / m_RotateSnap) * m_RotateSnap;
                }

                if (m_ActiveAxis == GizmoAxis::X) {
                    selected->Transform.Rotation.x = m_InitialRotation.x + deltaAngleDeg;
                } else if (m_ActiveAxis == GizmoAxis::Y) {
                    selected->Transform.Rotation.y = m_InitialRotation.y + deltaAngleDeg;
                } else if (m_ActiveAxis == GizmoAxis::Z) {
                    selected->Transform.Rotation.z = m_InitialRotation.z + deltaAngleDeg;
                }
            }
            else if (m_Operation == GizmoOperation::Scale) {
                if (m_ActiveAxis == GizmoAxis::XYZ) {
                    float deltaScale = (dx - dy) * 0.015f;
                    float factor = std::max(0.02f, 1.0f + deltaScale);
                    Vec3 newScale = m_InitialScale * factor;
                    if (m_SnapEnabled) {
                        newScale.x = SnapValue(newScale.x, m_ScaleSnap);
                        newScale.y = SnapValue(newScale.y, m_ScaleSnap);
                        newScale.z = SnapValue(newScale.z, m_ScaleSnap);
                    }
                    selected->Transform.Scale = newScale;
                } else {
                    auto applyScaleAxis = [&](const ImVec2& scrTip, float initVal, float& targetVal) {
                        ImVec2 scrDir = ImVec2(scrTip.x - screenPivot.x, scrTip.y - screenPivot.y);
                        float dirLen = std::sqrt(scrDir.x * scrDir.x + scrDir.y * scrDir.y);
                        if (dirLen > 0.001f) {
                            float proj = (dx * scrDir.x + dy * scrDir.y) / dirLen;
                            float deltaScale = proj * 0.02f;
                            float newVal = std::max(0.01f, initVal + deltaScale);
                            if (m_SnapEnabled) newVal = SnapValue(newVal, m_ScaleSnap);
                            targetVal = newVal;
                        }
                    };

                    if (m_ActiveAxis == GizmoAxis::X) applyScaleAxis(screenX, m_InitialScale.x, selected->Transform.Scale.x);
                    else if (m_ActiveAxis == GizmoAxis::Y) applyScaleAxis(screenY, m_InitialScale.y, selected->Transform.Scale.y);
                    else if (m_ActiveAxis == GizmoAxis::Z) applyScaleAxis(screenZ, m_InitialScale.z, selected->Transform.Scale.z);
                }
            }
        }
    } else if (!io.MouseDown[0]) {
        m_IsDragging = false;
        m_IsAltDuplicating = false;
        m_ActiveAxis = GizmoAxis::None;
    }

    // -------------------------------------------------------------------------
    // Render Gizmo Visuals (Clipped to Viewport & Rendered behind UI windows)
    // -------------------------------------------------------------------------
    ImDrawList* drawList = ImGui::GetBackgroundDrawList();
    drawList->PushClipRect(ImVec2(vpX, vpY), ImVec2(vpX + vpW, vpY + vpH), true);

    // Standard & Highlight Colors
    ImU32 colX = (m_HoveredAxis == GizmoAxis::X || m_ActiveAxis == GizmoAxis::X) ? IM_COL32(255, 235, 40, 255) : IM_COL32(235, 55, 60, 240);
    ImU32 colY = (m_HoveredAxis == GizmoAxis::Y || m_ActiveAxis == GizmoAxis::Y) ? IM_COL32(255, 235, 40, 255) : IM_COL32(50, 220, 80, 240);
    ImU32 colZ = (m_HoveredAxis == GizmoAxis::Z || m_ActiveAxis == GizmoAxis::Z) ? IM_COL32(255, 235, 40, 255) : IM_COL32(50, 140, 245, 240);
    ImU32 colCenter = (m_HoveredAxis == GizmoAxis::XYZ || m_ActiveAxis == GizmoAxis::XYZ) ? IM_COL32(255, 235, 40, 255) : IM_COL32(240, 240, 240, 220);

    float thickX = (m_HoveredAxis == GizmoAxis::X || m_ActiveAxis == GizmoAxis::X) ? 4.0f : 2.5f;
    float thickY = (m_HoveredAxis == GizmoAxis::Y || m_ActiveAxis == GizmoAxis::Y) ? 4.0f : 2.5f;
    float thickZ = (m_HoveredAxis == GizmoAxis::Z || m_ActiveAxis == GizmoAxis::Z) ? 4.0f : 2.5f;

    // Helper to draw an arrowhead cone
    auto drawCone = [&](const ImVec2& from, const ImVec2& to, ImU32 col) {
        ImVec2 dir = ImVec2(to.x - from.x, to.y - from.y);
        float len = std::sqrt(dir.x * dir.x + dir.y * dir.y);
        if (len < 0.001f) return;
        dir.x /= len;
        dir.y /= len;
        ImVec2 perp = ImVec2(-dir.y, dir.x);

        float arrowSize = 12.0f;
        float arrowWidth = 5.5f;
        ImVec2 p0 = to;
        ImVec2 p1 = ImVec2(to.x - dir.x * arrowSize + perp.x * arrowWidth, to.y - dir.y * arrowSize + perp.y * arrowWidth);
        ImVec2 p2 = ImVec2(to.x - dir.x * arrowSize - perp.x * arrowWidth, to.y - dir.y * arrowSize - perp.y * arrowWidth);

        drawList->AddTriangleFilled(p0, p1, p2, col);
    };

    // Helper to draw a scale cube
    auto drawBox = [&](const ImVec2& to, ImU32 col) {
        float s = 5.0f;
        drawList->AddRectFilled(ImVec2(to.x - s, to.y - s), ImVec2(to.x + s, to.y + s), col, 1.5f);
        drawList->AddRect(ImVec2(to.x - s, to.y - s), ImVec2(to.x + s, to.y + s), IM_COL32(20, 20, 20, 220), 1.5f, 0, 1.0f);
    };

    if (m_Operation == GizmoOperation::Translate) {
        // Planar slider quads (Unreal Engine 5 style)
        float planeFrac = 0.32f;
        Vec3 cX = pivot3D + axisX * (axisLenWorld * planeFrac);
        Vec3 cY = pivot3D + axisY * (axisLenWorld * planeFrac);
        Vec3 cZ = pivot3D + axisZ * (axisLenWorld * planeFrac);
        Vec3 cXZ = pivot3D + (axisX + axisZ) * (axisLenWorld * planeFrac);
        Vec3 cXY = pivot3D + (axisX + axisY) * (axisLenWorld * planeFrac);
        Vec3 cYZ = pivot3D + (axisY + axisZ) * (axisLenWorld * planeFrac);

        ImVec2 sX, sY, sZ, sXZ, sXY, sYZ;
        bool v1 = WorldToScreen(cX, viewProj, vpW, vpH, sX, vpX, vpY);
        bool v2 = WorldToScreen(cY, viewProj, vpW, vpH, sY, vpX, vpY);
        bool v3 = WorldToScreen(cZ, viewProj, vpW, vpH, sZ, vpX, vpY);
        bool v4 = WorldToScreen(cXZ, viewProj, vpW, vpH, sXZ, vpX, vpY);
        bool v5 = WorldToScreen(cXY, viewProj, vpW, vpH, sXY, vpX, vpY);
        bool v6 = WorldToScreen(cYZ, viewProj, vpW, vpH, sYZ, vpX, vpY);

        if (v1 && v3 && v4) {
            ImU32 colXZ = (m_HoveredAxis == GizmoAxis::XZ || m_ActiveAxis == GizmoAxis::XZ) ? IM_COL32(255, 235, 40, 190) : IM_COL32(40, 180, 240, 85);
            ImU32 bordXZ = (m_HoveredAxis == GizmoAxis::XZ || m_ActiveAxis == GizmoAxis::XZ) ? IM_COL32(255, 235, 40, 255) : IM_COL32(40, 180, 240, 200);
            drawList->AddQuadFilled(screenPivot, sX, sXZ, sZ, colXZ);
            drawList->AddQuad(screenPivot, sX, sXZ, sZ, bordXZ, 1.2f);
        }
        if (v1 && v2 && v5) {
            ImU32 colXY = (m_HoveredAxis == GizmoAxis::XY || m_ActiveAxis == GizmoAxis::XY) ? IM_COL32(255, 235, 40, 190) : IM_COL32(230, 210, 45, 85);
            ImU32 bordXY = (m_HoveredAxis == GizmoAxis::XY || m_ActiveAxis == GizmoAxis::XY) ? IM_COL32(255, 235, 40, 255) : IM_COL32(230, 210, 45, 200);
            drawList->AddQuadFilled(screenPivot, sX, sXY, sY, colXY);
            drawList->AddQuad(screenPivot, sX, sXY, sY, bordXY, 1.2f);
        }
        if (v2 && v3 && v6) {
            ImU32 colYZ = (m_HoveredAxis == GizmoAxis::YZ || m_ActiveAxis == GizmoAxis::YZ) ? IM_COL32(255, 235, 40, 190) : IM_COL32(220, 50, 60, 85);
            ImU32 bordYZ = (m_HoveredAxis == GizmoAxis::YZ || m_ActiveAxis == GizmoAxis::YZ) ? IM_COL32(255, 235, 40, 255) : IM_COL32(220, 50, 60, 200);
            drawList->AddQuadFilled(screenPivot, sY, sYZ, sZ, colYZ);
            drawList->AddQuad(screenPivot, sY, sYZ, sZ, bordYZ, 1.2f);
        }

        // Axis Lines
        drawList->AddLine(screenPivot, screenX, colX, thickX);
        drawList->AddLine(screenPivot, screenY, colY, thickY);
        drawList->AddLine(screenPivot, screenZ, colZ, thickZ);

        // Arrow Cones
        drawCone(screenPivot, screenX, colX);
        drawCone(screenPivot, screenY, colY);
        drawCone(screenPivot, screenZ, colZ);

        // Center Pivot Ring
        drawList->AddCircleFilled(screenPivot, 4.0f, colCenter);
        drawList->AddCircle(screenPivot, 4.0f, IM_COL32(20, 20, 20, 200), 16, 1.2f);

        // Axis Labels
        drawList->AddText(ImVec2(screenX.x + 4.0f, screenX.y - 6.0f), colX, "X");
        drawList->AddText(ImVec2(screenY.x + 4.0f, screenY.y - 6.0f), colY, "Y");
        drawList->AddText(ImVec2(screenZ.x + 4.0f, screenZ.y - 6.0f), colZ, "Z");
    }
    else if (m_Operation == GizmoOperation::Scale) {
        // Axis Lines
        drawList->AddLine(screenPivot, screenX, colX, thickX);
        drawList->AddLine(screenPivot, screenY, colY, thickY);
        drawList->AddLine(screenPivot, screenZ, colZ, thickZ);

        // Solid Cubes at tips
        drawBox(screenX, colX);
        drawBox(screenY, colY);
        drawBox(screenZ, colZ);

        // Center Uniform Scale Cube
        float cs = 6.0f;
        drawList->AddRectFilled(ImVec2(screenPivot.x - cs, screenPivot.y - cs),
                                ImVec2(screenPivot.x + cs, screenPivot.y + cs), colCenter, 2.0f);
        drawList->AddRect(ImVec2(screenPivot.x - cs, screenPivot.y - cs),
                          ImVec2(screenPivot.x + cs, screenPivot.y + cs), IM_COL32(20, 20, 20, 220), 2.0f, 0, 1.0f);

        // Axis Labels
        drawList->AddText(ImVec2(screenX.x + 5.0f, screenX.y - 6.0f), colX, "X");
        drawList->AddText(ImVec2(screenY.x + 5.0f, screenY.y - 6.0f), colY, "Y");
        drawList->AddText(ImVec2(screenZ.x + 5.0f, screenZ.y - 6.0f), colZ, "Z");
    }
    else if (m_Operation == GizmoOperation::Rotate) {
        // Unreal Engine-Style Front-Facing Arcs (Clean, non-confusing semi-circular handles)
        const int numSegments = 48;
        float ringRadius = axisLenWorld * 0.85f;
        Vec3 toCam = (camera.GetPosition() - pivot3D).Normalized();

        auto drawArc = [&](const Vec3& uAxis, const Vec3& vAxis, ImU32 col, float thick, const char* label) {
            ImVec2 prevScreen;
            bool prevVis = false;
            ImVec2 apexScreen;
            bool hasApex = false;
            float maxDot = -1e9f;

            for (int i = 0; i <= numSegments; ++i) {
                float theta = (static_cast<float>(i) / static_cast<float>(numSegments)) * 2.0f * PI;
                Vec3 offset = (uAxis * std::cos(theta) + vAxis * std::sin(theta)) * ringRadius;
                float dotFacing = Vec3::Dot(offset.Normalized(), toCam);

                // Only draw the front-facing half of the ring facing the camera
                if (dotFacing < -0.05f) {
                    prevVis = false;
                    continue;
                }

                Vec3 pt3D = pivot3D + offset;
                ImVec2 ptScreen;
                bool vis = WorldToScreen(pt3D, viewProj, vpW, vpH, ptScreen, vpX, vpY);
                if (prevVis && vis) {
                    drawList->AddLine(prevScreen, ptScreen, col, thick);
                }

                if (dotFacing > maxDot && vis) {
                    maxDot = dotFacing;
                    apexScreen = ptScreen;
                    hasApex = true;
                }

                prevScreen = ptScreen;
                prevVis = vis;
            }

            if (hasApex && !m_IsDragging) {
                drawList->AddCircleFilled(apexScreen, 3.5f, col);
                drawList->AddText(ImVec2(apexScreen.x + 6.0f, apexScreen.y - 7.0f), col, label);
            }
        };

        if (m_IsDragging) {
            // During drag: hide inactive arcs, only render the active axis brightly
            ImU32 colActive = IM_COL32(255, 235, 60, 255);
            if (m_ActiveAxis == GizmoAxis::X) {
                drawArc(axisY, axisZ, colActive, 5.0f, "Pitch (X)");
            } else if (m_ActiveAxis == GizmoAxis::Y) {
                drawArc(axisX, axisZ, colActive, 5.0f, "Yaw (Y)");
            } else if (m_ActiveAxis == GizmoAxis::Z) {
                drawArc(axisX, axisY, colActive, 5.0f, "Roll (Z)");
            }
            // Dynamic drag line to cursor
            drawList->AddLine(screenPivot, mouse, IM_COL32(255, 235, 60, 160), 1.8f);
            drawList->AddCircleFilled(mouse, 4.5f, colActive);
        } else {
            // Idle / Hover: render front-facing arcs, dim inactive when one is hovered
            ImU32 cX = colX, cY = colY, cZ = colZ;
            float tX = thickX, tY = thickY, tZ = thickZ;
            if (m_HoveredAxis == GizmoAxis::X) {
                cY = (cY & 0x00FFFFFF) | 0x55000000;
                cZ = (cZ & 0x00FFFFFF) | 0x55000000;
            } else if (m_HoveredAxis == GizmoAxis::Y) {
                cX = (cX & 0x00FFFFFF) | 0x55000000;
                cZ = (cZ & 0x00FFFFFF) | 0x55000000;
            } else if (m_HoveredAxis == GizmoAxis::Z) {
                cX = (cX & 0x00FFFFFF) | 0x55000000;
                cY = (cY & 0x00FFFFFF) | 0x55000000;
            }

            // Pitch arc (Red: around X)
            drawArc(axisY, axisZ, cX, tX, "Pitch [X]");
            // Yaw arc (Green: around Y)
            drawArc(axisX, axisZ, cY, tY, "Yaw [Y]");
            // Roll arc (Blue: around Z)
            drawArc(axisX, axisY, cZ, tZ, "Roll [Z]");
        }

        drawList->AddCircleFilled(screenPivot, 3.5f, colCenter);
    }

    // Floating Tooltip Badge during active dragging
    if (m_IsDragging) {
        std::stringstream ss;
        if (m_IsAltDuplicating) {
            ss << "[ALT DUPLICATE] ";
        }
        if (m_Operation == GizmoOperation::Translate) {
            ss << "[Translate " << (m_ActiveAxis == GizmoAxis::X ? "X" : (m_ActiveAxis == GizmoAxis::Y ? "Y" : "Z")) << "] "
               << "Pos: (" << std::fixed << std::setprecision(2)
               << selected->Transform.Position.x << ", "
               << selected->Transform.Position.y << ", "
               << selected->Transform.Position.z << ")";
            if (m_SnapEnabled) ss << " [Grid: " << m_TranslateSnap << "m]";
        } else if (m_Operation == GizmoOperation::Rotate) {
            ss << "[Rotate " << (m_ActiveAxis == GizmoAxis::X ? "X (Pitch)" : (m_ActiveAxis == GizmoAxis::Y ? "Y (Yaw)" : "Z (Roll)")) << "] "
               << "Angle: " << std::fixed << std::setprecision(1)
               << (m_ActiveAxis == GizmoAxis::X ? selected->Transform.Rotation.x : (m_ActiveAxis == GizmoAxis::Y ? selected->Transform.Rotation.y : selected->Transform.Rotation.z)) << "°";
            if (m_SnapEnabled) ss << " [Snap: " << m_RotateSnap << "°]";
        } else if (m_Operation == GizmoOperation::Scale) {
            ss << "[Scale " << (m_ActiveAxis == GizmoAxis::XYZ ? "XYZ" : (m_ActiveAxis == GizmoAxis::X ? "X" : (m_ActiveAxis == GizmoAxis::Y ? "Y" : "Z"))) << "] "
               << "Scale: (" << std::fixed << std::setprecision(2)
               << selected->Transform.Scale.x << ", "
               << selected->Transform.Scale.y << ", "
               << selected->Transform.Scale.z << ")";
            if (m_SnapEnabled) ss << " [Snap: " << m_ScaleSnap << "]";
        }

        std::string tipStr = ss.str();
        ImVec2 tipPos = ImVec2(mouse.x + 16.0f, mouse.y + 16.0f);
        ImVec2 txtSize = ImGui::CalcTextSize(tipStr.c_str());

        ImU32 tipBorderCol = m_IsAltDuplicating ? IM_COL32(50, 225, 120, 240) : IM_COL32(255, 235, 40, 200);
        drawList->AddRectFilled(ImVec2(tipPos.x - 6.0f, tipPos.y - 4.0f),
                                ImVec2(tipPos.x + txtSize.x + 6.0f, tipPos.y + txtSize.y + 4.0f),
                                IM_COL32(14, 16, 20, 230), 4.0f);
        drawList->AddRect(ImVec2(tipPos.x - 6.0f, tipPos.y - 4.0f),
                          ImVec2(tipPos.x + txtSize.x + 6.0f, tipPos.y + txtSize.y + 4.0f),
                          tipBorderCol, 4.0f, 0, 1.2f);
        drawList->AddText(tipPos, IM_COL32(255, 255, 255, 255), tipStr.c_str());
    }
    drawList->PopClipRect();
}

void Gizmo::DrawToolbar(float viewportX, float viewportY, float viewportWidth) {
    ImDrawList* drawList = ImGui::GetForegroundDrawList();

    // Floating toolbar pill at top-center of viewport
    float barWidth = 600.0f;
    float barHeight = 32.0f;
    float barX = viewportX + (viewportWidth - barWidth) * 0.5f;
    float barY = viewportY + 10.0f;

    drawList->AddRectFilled(ImVec2(barX, barY), ImVec2(barX + barWidth, barY + barHeight),
                            IM_COL32(18, 20, 25, 225), 6.0f);
    drawList->AddRect(ImVec2(barX, barY), ImVec2(barX + barWidth, barY + barHeight),
                      IM_COL32(45, 50, 60, 200), 6.0f, 0, 1.0f);

    ImGui::SetNextWindowPos(ImVec2(barX + 6.0f, barY + 3.0f));
    ImGui::SetNextWindowSize(ImVec2(barWidth - 12.0f, barHeight));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollWithMouse;

    if (ImGui::Begin("##GizmoToolbar", nullptr, flags)) {
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 2.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 0.0f));

        auto pushActiveStyle = [](bool active) {
            if (active) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.52f, 0.92f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.22f, 0.26f, 0.9f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.80f, 0.82f, 0.88f, 1.0f));
            }
        };

        // [W] Translate
        pushActiveStyle(m_Operation == GizmoOperation::Translate);
        if (ImGui::Button(" ✥ W ")) m_Operation = GizmoOperation::Translate;
        ImGui::PopStyleColor(2);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Translate Mode (HotKey: W)");
        ImGui::SameLine();

        // [E] Rotate
        pushActiveStyle(m_Operation == GizmoOperation::Rotate);
        if (ImGui::Button(" ↻ E ")) m_Operation = GizmoOperation::Rotate;
        ImGui::PopStyleColor(2);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Rotate Mode (HotKey: E)");
        ImGui::SameLine();

        // [R] Scale
        pushActiveStyle(m_Operation == GizmoOperation::Scale);
        if (ImGui::Button(" ⤢ R ")) m_Operation = GizmoOperation::Scale;
        ImGui::PopStyleColor(2);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Scale Mode (HotKey: R)");
        ImGui::SameLine();

        ImGui::TextDisabled("|");
        ImGui::SameLine();

        // Space: World vs Local
        const char* spaceLabel = (m_Space == GizmoSpace::World) ? " 🌐 World " : " 📦 Local ";
        if (ImGui::Button(spaceLabel)) {
            m_Space = (m_Space == GizmoSpace::World) ? GizmoSpace::Local : GizmoSpace::World;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Coordinate Space: World / Local");
        ImGui::SameLine();

        ImGui::TextDisabled("|");
        ImGui::SameLine();

        // Grid Snap Pill (0.1m, 0.5m, 1.0m, 5.0m, 10.0m, Off)
        char transSnapStr[32];
        if (m_SnapEnabled && m_TranslateSnap > 0.0f) {
            std::snprintf(transSnapStr, sizeof(transSnapStr), " 🧲 %.1fm ", m_TranslateSnap);
        } else {
            std::snprintf(transSnapStr, sizeof(transSnapStr), " 🧲 Off ");
        }
        pushActiveStyle(m_SnapEnabled && m_TranslateSnap > 0.0f);
        if (ImGui::Button(transSnapStr)) {
            static const float steps[] = { 0.1f, 0.5f, 1.0f, 5.0f, 10.0f, 0.0f };
            int curIdx = -1;
            for (int i = 0; i < 6; ++i) {
                if (std::abs(m_TranslateSnap - steps[i]) < 0.01f) { curIdx = i; break; }
            }
            int nextIdx = (curIdx + 1) % 6;
            float nextVal = steps[nextIdx];
            if (nextVal > 0.0f) {
                m_TranslateSnap = nextVal;
                m_SnapEnabled = true;
            } else {
                m_SnapEnabled = false;
            }
        }
        ImGui::PopStyleColor(2);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Translation Grid Snap (Click to cycle: 0.1m, 0.5m, 1.0m, 5.0m, 10.0m, Off)");
        ImGui::SameLine();

        // Rotation Snap Pill (5°, 15°, 45°, 90°, Off)
        char rotSnapStr[32];
        if (m_SnapEnabled && m_RotateSnap > 0.0f) {
            std::snprintf(rotSnapStr, sizeof(rotSnapStr), " ↻ %.0f° ", m_RotateSnap);
        } else {
            std::snprintf(rotSnapStr, sizeof(rotSnapStr), " ↻ Off ");
        }
        pushActiveStyle(m_SnapEnabled && m_RotateSnap > 0.0f);
        if (ImGui::Button(rotSnapStr)) {
            static const float rotSteps[] = { 5.0f, 15.0f, 45.0f, 90.0f, 0.0f };
            int curIdx = -1;
            for (int i = 0; i < 5; ++i) {
                if (std::abs(m_RotateSnap - rotSteps[i]) < 0.01f) { curIdx = i; break; }
            }
            int nextIdx = (curIdx + 1) % 5;
            float nextVal = rotSteps[nextIdx];
            if (nextVal > 0.0f) {
                m_RotateSnap = nextVal;
                m_SnapEnabled = true;
            } else {
                m_SnapEnabled = false;
            }
        }
        ImGui::PopStyleColor(2);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Rotation Angle Snap (Click to cycle: 5°, 15°, 45°, 90°, Off)");
        ImGui::SameLine();

        // Scale Snap Pill (0.1x, 0.25x, 0.5x, 1.0x, Off)
        char scaleSnapStr[32];
        if (m_SnapEnabled && m_ScaleSnap > 0.0f) {
            std::snprintf(scaleSnapStr, sizeof(scaleSnapStr), " ⤢ %.2fx ", m_ScaleSnap);
        } else {
            std::snprintf(scaleSnapStr, sizeof(scaleSnapStr), " ⤢ Off ");
        }
        pushActiveStyle(m_SnapEnabled && m_ScaleSnap > 0.0f);
        if (ImGui::Button(scaleSnapStr)) {
            static const float scSteps[] = { 0.10f, 0.25f, 0.50f, 1.00f, 0.0f };
            int curIdx = -1;
            for (int i = 0; i < 5; ++i) {
                if (std::abs(m_ScaleSnap - scSteps[i]) < 0.01f) { curIdx = i; break; }
            }
            int nextIdx = (curIdx + 1) % 5;
            float nextVal = scSteps[nextIdx];
            if (nextVal > 0.0f) {
                m_ScaleSnap = nextVal;
                m_SnapEnabled = true;
            } else {
                m_SnapEnabled = false;
            }
        }
        ImGui::PopStyleColor(2);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Scale Increment Snap (Click to cycle: 0.1x, 0.25x, 0.5x, 1.0x, Off)");

        ImGui::PopStyleVar(2);
    }
    ImGui::End();
}

} // namespace Hela
