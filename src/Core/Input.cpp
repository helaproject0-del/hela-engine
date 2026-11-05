#include "Input.h"
#include <GLFW/glfw3.h>
#include <algorithm>

namespace Hela {

void Input::Initialize(GLFWwindow* window) {
    s_Window = window;
    std::fill(std::begin(s_CurrentKeys), std::end(s_CurrentKeys), false);
    std::fill(std::begin(s_PreviousKeys), std::end(s_PreviousKeys), false);
    std::fill(std::begin(s_CurrentMouse), std::end(s_CurrentMouse), false);
    std::fill(std::begin(s_PreviousMouse), std::end(s_PreviousMouse), false);

    // Default Action Mappings (Unreal Engine Standard)
    BindAction("Jump", KeyCode::Space);
    BindAction("Sprint", KeyCode::LeftShift);
    BindAction("Crouch", KeyCode::C);
    BindAction("Interact", KeyCode::E);
    BindAction("Fire", MouseCode::Left);
    BindAction("AltFire", MouseCode::Right);
    BindAction("Reload", KeyCode::R);
    BindAction("Pause", KeyCode::Escape);

    // Default Axis Mappings
    BindAxis("MoveForward", KeyCode::W, KeyCode::S);
    BindAxis("MoveRight", KeyCode::D, KeyCode::A);
    BindAxis("MoveUp", KeyCode::E, KeyCode::Q);

    if (s_Window) {
        double mx = 0.0, my = 0.0;
        glfwGetCursorPos(s_Window, &mx, &my);
        s_MousePosition = { static_cast<float>(mx), static_cast<float>(my) };
        s_LastMousePosition = s_MousePosition;
    }
}

void Input::Update() {
    if (!s_Window) return;

    // Shift current state to previous
    std::copy(std::begin(s_CurrentKeys), std::end(s_CurrentKeys), std::begin(s_PreviousKeys));
    std::copy(std::begin(s_CurrentMouse), std::end(s_CurrentMouse), std::begin(s_PreviousMouse));

    // Poll keys
    for (int k = 32; k < 349; ++k) {
        s_CurrentKeys[k] = (glfwGetKey(s_Window, k) == GLFW_PRESS);
    }

    // Poll mouse buttons
    for (int m = 0; m < 5; ++m) {
        s_CurrentMouse[m] = (glfwGetMouseButton(s_Window, m) == GLFW_PRESS);
    }

    // Poll cursor position
    double mx = 0.0, my = 0.0;
    glfwGetCursorPos(s_Window, &mx, &my);
    Vec2 currentPos = { static_cast<float>(mx), static_cast<float>(my) };
    s_MouseDelta = currentPos - s_LastMousePosition;
    s_LastMousePosition = currentPos;
    s_MousePosition = currentPos;

    // Reset frame-dependent scroll delta
    s_MouseScrollY = s_LastScrollY;
    s_LastScrollY = 0.0f;
}

void Input::OnScrollCallback(double xoffset, double yoffset) {
    (void)xoffset;
    s_LastScrollY += static_cast<float>(yoffset);
}

bool Input::IsKeyPressed(KeyCode key) {
    int k = static_cast<int>(key);
    if (k < 0 || k >= 512) return false;
    return s_CurrentKeys[k];
}

bool Input::IsKeyJustPressed(KeyCode key) {
    int k = static_cast<int>(key);
    if (k < 0 || k >= 512) return false;
    return s_CurrentKeys[k] && !s_PreviousKeys[k];
}

bool Input::IsKeyJustReleased(KeyCode key) {
    int k = static_cast<int>(key);
    if (k < 0 || k >= 512) return false;
    return !s_CurrentKeys[k] && s_PreviousKeys[k];
}

bool Input::IsMouseButtonPressed(MouseCode button) {
    int b = static_cast<int>(button);
    if (b < 0 || b >= 8) return false;
    return s_CurrentMouse[b];
}

bool Input::IsMouseButtonJustPressed(MouseCode button) {
    int b = static_cast<int>(button);
    if (b < 0 || b >= 8) return false;
    return s_CurrentMouse[b] && !s_PreviousMouse[b];
}

bool Input::IsMouseButtonJustReleased(MouseCode button) {
    int b = static_cast<int>(button);
    if (b < 0 || b >= 8) return false;
    return !s_CurrentMouse[b] && s_PreviousMouse[b];
}

Vec2 Input::GetMousePosition() {
    return s_MousePosition;
}

Vec2 Input::GetMouseDelta() {
    return s_MouseDelta;
}

float Input::GetMouseScroll() {
    return s_MouseScrollY;
}

void Input::BindAction(const std::string& actionName, KeyCode key) {
    s_ActionBindings[actionName].Keys.push_back(key);
}

void Input::BindAction(const std::string& actionName, MouseCode button) {
    s_ActionBindings[actionName].MouseButtons.push_back(button);
}

bool Input::IsActionPressed(const std::string& actionName) {
    auto it = s_ActionBindings.find(actionName);
    if (it == s_ActionBindings.end()) return false;
    for (auto k : it->second.Keys) {
        if (IsKeyPressed(k)) return true;
    }
    for (auto b : it->second.MouseButtons) {
        if (IsMouseButtonPressed(b)) return true;
    }
    return false;
}

bool Input::IsActionJustPressed(const std::string& actionName) {
    auto it = s_ActionBindings.find(actionName);
    if (it == s_ActionBindings.end()) return false;
    for (auto k : it->second.Keys) {
        if (IsKeyJustPressed(k)) return true;
    }
    for (auto b : it->second.MouseButtons) {
        if (IsMouseButtonJustPressed(b)) return true;
    }
    return false;
}

bool Input::IsActionJustReleased(const std::string& actionName) {
    auto it = s_ActionBindings.find(actionName);
    if (it == s_ActionBindings.end()) return false;
    for (auto k : it->second.Keys) {
        if (IsKeyJustReleased(k)) return true;
    }
    for (auto b : it->second.MouseButtons) {
        if (IsMouseButtonJustReleased(b)) return true;
    }
    return false;
}

void Input::BindAxis(const std::string& axisName, KeyCode posKey, KeyCode negKey, float scale) {
    s_AxisBindings[axisName].push_back({posKey, negKey, scale});
}

float Input::GetAxis(const std::string& axisName) {
    auto it = s_AxisBindings.find(axisName);
    if (it == s_AxisBindings.end()) return 0.0f;
    float total = 0.0f;
    for (const auto& binding : it->second) {
        float val = 0.0f;
        if (IsKeyPressed(binding.PositiveKey)) val += 1.0f;
        if (IsKeyPressed(binding.NegativeKey)) val -= 1.0f;
        total += val * binding.Scale;
    }
    return std::clamp(total, -1.0f, 1.0f);
}

} // namespace Hela
