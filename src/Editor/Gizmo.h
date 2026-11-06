#pragma once

#include "../Math/HelaMath.h"
#include "../Scene/Scene.h"
#include "../Renderer/Camera.h"
#include <imgui.h>
#include <vector>
#include <string>

namespace Hela {

enum class GizmoOperation {
    Translate,
    Rotate,
    Scale
};

enum class GizmoSpace {
    World,
    Local
};

enum class GizmoAxis {
    None = 0,
    X,
    Y,
    Z,
    XY,
    XZ,
    YZ,
    XYZ
};

class Gizmo {
private:
    GizmoOperation m_Operation = GizmoOperation::Translate;
    GizmoSpace m_Space = GizmoSpace::World;
    GizmoAxis m_HoveredAxis = GizmoAxis::None;
    GizmoAxis m_ActiveAxis = GizmoAxis::None;

    bool m_IsDragging = false;
    bool m_IsAltDuplicating = false;
    ImVec2 m_DragStartMouse = {0.0f, 0.0f};

    Vec3 m_InitialPosition = {0.0f, 0.0f, 0.0f};
    Vec3 m_InitialRotation = {0.0f, 0.0f, 0.0f};
    Vec3 m_InitialScale = {1.0f, 1.0f, 1.0f};

    // Snapping settings
    bool m_SnapEnabled = false;
    float m_TranslateSnap = 0.5f; // meters
    float m_RotateSnap = 45.0f;   // degrees
    float m_ScaleSnap = 0.25f;

public:
    // Helper math functions for projection & geometric tests
    static bool WorldToScreen(const Vec3& worldPos, const Mat4& viewProj, float vpW, float vpH, ImVec2& outScreenPos, float vpX = 0.0f, float vpY = 0.0f);
    static Ray ScreenToWorldRay(float mouseX, float mouseY, const Mat4& invViewProj, const Vec3& camPos, float vpW, float vpH, float vpX = 0.0f, float vpY = 0.0f);
    static float DistanceToLineSegment(const ImVec2& p, const ImVec2& a, const ImVec2& b);
    static float SnapValue(float val, float step);

    Gizmo() = default;
    ~Gizmo() = default;

    void SetOperation(GizmoOperation op) noexcept { m_Operation = op; }
    [[nodiscard]] GizmoOperation GetOperation() const noexcept { return m_Operation; }

    void SetSpace(GizmoSpace space) noexcept { m_Space = space; }
    [[nodiscard]] GizmoSpace GetSpace() const noexcept { return m_Space; }

    void SetSnapEnabled(bool enabled) noexcept { m_SnapEnabled = enabled; }
    [[nodiscard]] bool IsSnapEnabled() const noexcept { return m_SnapEnabled; }

    void SetTranslateSnap(float snap) noexcept { m_TranslateSnap = snap; }
    [[nodiscard]] float GetTranslateSnap() const noexcept { return m_TranslateSnap; }

    void SetRotateSnap(float snap) noexcept { m_RotateSnap = snap; }
    [[nodiscard]] float GetRotateSnap() const noexcept { return m_RotateSnap; }

    void SetScaleSnap(float snap) noexcept { m_ScaleSnap = snap; }
    [[nodiscard]] float GetScaleSnap() const noexcept { return m_ScaleSnap; }

    [[nodiscard]] bool IsInteracting() const noexcept { return m_IsDragging || (m_HoveredAxis != GizmoAxis::None); }
    [[nodiscard]] bool IsDragging() const noexcept { return m_IsDragging; }
    [[nodiscard]] bool IsHovered() const noexcept { return m_HoveredAxis != GizmoAxis::None; }

    // Renders the interactive 3D Gizmo and processes drag manipulation on the selected entity (supports Alt+Drag duplication)
    void UpdateAndRender(Scene* scene, uint32_t& selectedEntityID, const Camera3D& camera, float vpX, float vpY, float vpW, float vpH);

    // Raycast viewport picking: returns the entity ID under the mouse, or 0 if none
    uint32_t PickEntity(Scene* scene, const Camera3D& camera, float mouseX, float mouseY, float vpX, float vpY, float vpW, float vpH);

    // Draws a 3D bounding box wireframe around the selected entity
    void DrawEntityBoundingBox(const EntityRecord& entity, const Mat4& viewProj, float vpX, float vpY, float vpW, float vpH);

    // Draws the compact UE5-style Viewport Gizmo Toolbar (Translate, Rotate, Scale, Snap)
    void DrawToolbar(float viewportX, float viewportY, float viewportWidth);
};

} // namespace Hela
