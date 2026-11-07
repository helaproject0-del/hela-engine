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

    Vec3 bMin = {-0.5f, -0.5f, -0.5f};
    Vec3 bMax = { 0.5f,  0.5f,  0.5f};

    const bool isCharacterEntity = entity.IsPlayer || entity.HasSkeletalMesh ||
        (entity.HasMesh && (entity.Mesh.ModelPath.find("manny") != std::string::npos ||
                            entity.Mesh.ModelPath.find("mannequin") != std::string::npos));

    if (isCharacterEntity) {
        bMin = Vec3(-0.45f, 0.0f, -0.45f);
        bMax = Vec3( 0.45f, 1.85f, 0.45f);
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
    } else if (entity.HasMesh && entity.Mesh.Shape == MeshShape::Cylinder) {
        bMin = Vec3(-0.55f, -1.0f, -0.55f);
        bMax = Vec3( 0.55f,  1.0f,  0.55f);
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

    Mat4 transform = entity.Transform.GetTransform();
    ImVec2 screenCorners[8];
    bool visible[8];

    for (int i = 0; i < 8; ++i) {
        Vec3 worldCorner = transform.TransformPoint(localCorners[i]);
        visible[i] = WorldToScreen(worldCorner, viewProj, vpW, vpH, screenCorners[i], vpX, vpY);
    }

    // 12 edges
    const int edges[12][2] = {
        {0, 1}, {1, 2}, {2, 3}, {3, 0}, // Bottom face
        {4, 5}, {5, 6}, {6, 7}, {7, 4}, // Top face
        {0, 4}, {1, 5}, {2, 6}, {3, 7}  // Vertical pillars
    };

    ImU32 boxCol = IM_COL32(0, 220, 255, 165);
    for (int i = 0; i < 12; ++i) {
        int i0 = edges[i][0];
        int i1 = edges[i][1];
        if (visible[i0] && visible[i1]) {
            drawList->AddLine(screenCorners[i0], screenCorners[i1], boxCol, 1.4f);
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
    float barWidth = 360.0f;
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

        // Snap toggle
        pushActiveStyle(m_SnapEnabled);
        if (ImGui::Button(" 🧲 Snap ")) m_SnapEnabled = !m_SnapEnabled;
        ImGui::PopStyleColor(2);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Toggle Grid / Angle Snapping");

        ImGui::PopStyleVar(2);
    }
    ImGui::End();
}

} // namespace Hela
