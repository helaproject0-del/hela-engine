#pragma once

#include "../Math/HelaMath.h"

namespace Hela {

enum class CameraMovement {
    Forward,
    Backward,
    Left,
    Right,
    Up,
    Down
};

class Camera3D {
private:
    Vec3 m_Position;
    Vec3 m_Front;
    Vec3 m_Up;
    Vec3 m_Right;
    Vec3 m_WorldUp;

    float m_Yaw = -90.0f;
    float m_Pitch = 0.0f;

    float m_MovementSpeed = 4.5f;
    float m_MouseSensitivity = 0.12f;

    void UpdateCameraVectors() {
        Vec3 front;
        float radYaw = ToRadians(m_Yaw);
        float radPitch = ToRadians(m_Pitch);

        front.x = std::cos(radYaw) * std::cos(radPitch);
        front.y = std::sin(radPitch);
        front.z = std::sin(radYaw) * std::cos(radPitch);

        m_Front = front.Normalized();
        m_Right = Vec3::Cross(m_Front, m_WorldUp).Normalized();
        m_Up = Vec3::Cross(m_Right, m_Front).Normalized();
    }

public:
    Camera3D(Vec3 position = {0.0f, 1.2f, 5.0f}, Vec3 up = {0.0f, 1.0f, 0.0f})
        : m_Position(position), m_WorldUp(up), m_Front({0.0f, 0.0f, -1.0f}) {
        UpdateCameraVectors();
    }

    [[nodiscard]] Mat4 GetViewMatrix() const noexcept {
        return Mat4::LookAt(m_Position, m_Position + m_Front, m_Up);
    }

    [[nodiscard]] const Vec3& GetPosition() const noexcept { return m_Position; }
    [[nodiscard]] const Vec3& GetFront() const noexcept { return m_Front; }

    void ProcessKeyboard(CameraMovement direction, float deltaTime) {
        float velocity = m_MovementSpeed * deltaTime;
        if (direction == CameraMovement::Forward)
            m_Position = m_Position + m_Front * velocity;
        if (direction == CameraMovement::Backward)
            m_Position = m_Position - m_Front * velocity;
        if (direction == CameraMovement::Left)
            m_Position = m_Position - m_Right * velocity;
        if (direction == CameraMovement::Right)
            m_Position = m_Position + m_Right * velocity;
        if (direction == CameraMovement::Up)
            m_Position.y += velocity;
        if (direction == CameraMovement::Down)
            m_Position.y -= velocity;
    }

    void ProcessMouseMovement(float xoffset, float yoffset, bool constrainPitch = true) {
        xoffset *= m_MouseSensitivity;
        yoffset *= m_MouseSensitivity;

        m_Yaw += xoffset;
        m_Pitch += yoffset;

        if (constrainPitch) {
            if (m_Pitch > 89.0f) m_Pitch = 89.0f;
            if (m_Pitch < -89.0f) m_Pitch = -89.0f;
        }

        UpdateCameraVectors();
    }
};

} // namespace Hela
