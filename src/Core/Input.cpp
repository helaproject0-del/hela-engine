#include "Input.h"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace Hela {

void Input::Initialize(GLFWwindow* window) {
    s_Window = window;
    std::fill(std::begin(s_CurrentKeys), std::end(s_CurrentKeys), false);
    std::fill(std::begin(s_PreviousKeys), std::end(s_PreviousKeys), false);
    std::fill(std::begin(s_CurrentMouse), std::end(s_CurrentMouse), false);
    std::fill(std::begin(s_PreviousMouse), std::end(s_PreviousMouse), false);

    // Default Action Mappings (Industry Standard)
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

    // Poll all 8 GLFW mouse buttons (LMB, RMB, MMB, Side Button 4/Back, Side Button 5/Forward, Mouse 6..8)
    for (int m = 0; m < 8; ++m) {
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

void Input::ClearAction(const std::string& actionName) {
    s_ActionBindings.erase(actionName);
}

void Input::BindAction(const std::string& actionName, KeyCode key) {
    auto& keys = s_ActionBindings[actionName].Keys;
    if (std::find(keys.begin(), keys.end(), key) == keys.end()) {
        keys.push_back(key);
    }
}

void Input::BindAction(const std::string& actionName, MouseCode button) {
    auto& btns = s_ActionBindings[actionName].MouseButtons;
    if (std::find(btns.begin(), btns.end(), button) == btns.end()) {
        btns.push_back(button);
    }
}

bool Input::BindActionByName(const std::string& actionName, const std::string& inputName, bool replaceExisting) {
    const int code = CodeFromName(inputName);
    if (code < 0) return false;
    if (replaceExisting) ClearAction(actionName);
    if (code >= INPUT_MOUSE_CODE_OFFSET && code < INPUT_MOUSE_CODE_OFFSET + 8) {
        BindAction(actionName, static_cast<MouseCode>(code - INPUT_MOUSE_CODE_OFFSET));
    } else {
        BindAction(actionName, static_cast<KeyCode>(code));
    }
    return true;
}

int Input::CodeFromName(const std::string& name) {
    std::string n = name;
    std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (n.empty()) return -1;

    // Mouse buttons including gaming side buttons (Mouse4 / X1 / Back, Mouse5 / X2 / Forward, Mouse6..8)
    if (n == "mouse_left" || n == "lmb" || n == "mouse_1" || n == "mouse1" || n == "mouse_0" || n == "mouse0")
        return INPUT_MOUSE_CODE_OFFSET + static_cast<int>(MouseCode::Left);
    if (n == "mouse_right" || n == "rmb" || n == "mouse_2" || n == "mouse2")
        return INPUT_MOUSE_CODE_OFFSET + static_cast<int>(MouseCode::Right);
    if (n == "mouse_middle" || n == "mmb" || n == "mouse_3" || n == "mouse3")
        return INPUT_MOUSE_CODE_OFFSET + static_cast<int>(MouseCode::Middle);
    if (n == "mouse_4" || n == "mouse4" || n == "mouse_side1" || n == "side_1" || n == "side1" || n == "side_back" || n == "mouse_back" || n == "xbutton1" || n == "x1" || n == "mb4")
        return INPUT_MOUSE_CODE_OFFSET + static_cast<int>(MouseCode::Button4);
    if (n == "mouse_5" || n == "mouse5" || n == "mouse_side2" || n == "side_2" || n == "side2" || n == "side_forward" || n == "mouse_forward" || n == "xbutton2" || n == "x2" || n == "mb5")
        return INPUT_MOUSE_CODE_OFFSET + static_cast<int>(MouseCode::Button5);
    if (n == "mouse_6" || n == "mouse6" || n == "mb6")
        return INPUT_MOUSE_CODE_OFFSET + static_cast<int>(MouseCode::Button6);
    if (n == "mouse_7" || n == "mouse7" || n == "mb7")
        return INPUT_MOUSE_CODE_OFFSET + static_cast<int>(MouseCode::Button7);
    if (n == "mouse_8" || n == "mouse8" || n == "mb8")
        return INPUT_MOUSE_CODE_OFFSET + static_cast<int>(MouseCode::Button8);

    if (n.size() == 1) {
        char c = n[0];
        if (c >= 'a' && c <= 'z') return GLFW_KEY_A + (c - 'a');
        if (c >= '0' && c <= '9') return GLFW_KEY_0 + (c - '0');
        if (c == '-') return GLFW_KEY_MINUS;
        if (c == '=') return GLFW_KEY_EQUAL;
        if (c == '[') return GLFW_KEY_LEFT_BRACKET;
        if (c == ']') return GLFW_KEY_RIGHT_BRACKET;
        if (c == ',') return GLFW_KEY_COMMA;
        if (c == '.') return GLFW_KEY_PERIOD;
        if (c == '/') return GLFW_KEY_SLASH;
        if (c == ';') return GLFW_KEY_SEMICOLON;
        if (c == '`') return GLFW_KEY_GRAVE_ACCENT;
        if (c == '\\') return GLFW_KEY_BACKSLASH;
    }

    if (n == "space") return GLFW_KEY_SPACE;
    if (n == "shift" || n == "left_shift" || n == "lshift") return GLFW_KEY_LEFT_SHIFT;
    if (n == "right_shift" || n == "rshift") return GLFW_KEY_RIGHT_SHIFT;
    if (n == "ctrl" || n == "control" || n == "left_ctrl" || n == "left_control" || n == "lctrl") return GLFW_KEY_LEFT_CONTROL;
    if (n == "right_ctrl" || n == "right_control" || n == "rctrl") return GLFW_KEY_RIGHT_CONTROL;
    if (n == "alt" || n == "left_alt" || n == "lalt") return GLFW_KEY_LEFT_ALT;
    if (n == "right_alt" || n == "ralt") return GLFW_KEY_RIGHT_ALT;
    if (n == "enter" || n == "return") return GLFW_KEY_ENTER;
    if (n == "tab") return GLFW_KEY_TAB;
    if (n == "escape" || n == "esc") return GLFW_KEY_ESCAPE;
    if (n == "backspace") return GLFW_KEY_BACKSPACE;
    if (n == "insert") return GLFW_KEY_INSERT;
    if (n == "delete" || n == "del") return GLFW_KEY_DELETE;
    if (n == "home") return GLFW_KEY_HOME;
    if (n == "end") return GLFW_KEY_END;
    if (n == "page_up" || n == "pgup") return GLFW_KEY_PAGE_UP;
    if (n == "page_down" || n == "pgdn") return GLFW_KEY_PAGE_DOWN;
    if (n == "caps_lock" || n == "capslock" || n == "caps") return GLFW_KEY_CAPS_LOCK;
    if (n == "up") return GLFW_KEY_UP;
    if (n == "down") return GLFW_KEY_DOWN;
    if (n == "left") return GLFW_KEY_LEFT;
    if (n == "right") return GLFW_KEY_RIGHT;
    if (n == "minus") return GLFW_KEY_MINUS;
    if (n == "equal") return GLFW_KEY_EQUAL;
    if (n == "left_bracket") return GLFW_KEY_LEFT_BRACKET;
    if (n == "right_bracket") return GLFW_KEY_RIGHT_BRACKET;
    if (n == "comma") return GLFW_KEY_COMMA;
    if (n == "period") return GLFW_KEY_PERIOD;
    if (n == "slash") return GLFW_KEY_SLASH;
    if (n == "semicolon") return GLFW_KEY_SEMICOLON;
    if (n == "grave" || n == "tilde") return GLFW_KEY_GRAVE_ACCENT;
    if (n == "backslash") return GLFW_KEY_BACKSLASH;
    if (n.size() >= 2 && n.size() <= 3 && n[0] == 'f' && std::isdigit(static_cast<unsigned char>(n[1]))) {
        int fn = std::atoi(n.c_str() + 1);
        if (fn >= 1 && fn <= 12) return GLFW_KEY_F1 + (fn - 1);
    }
    return -1;
}

std::string Input::NameFromCode(int code) {
    if (code >= INPUT_MOUSE_CODE_OFFSET && code < INPUT_MOUSE_CODE_OFFSET + 8) {
        const int mb = code - INPUT_MOUSE_CODE_OFFSET;
        switch (mb) {
            case 0: return "mouse_left";
            case 1: return "mouse_right";
            case 2: return "mouse_middle";
            case 3: return "mouse_4";
            case 4: return "mouse_5";
            case 5: return "mouse_6";
            case 6: return "mouse_7";
            case 7: return "mouse_8";
            default: break;
        }
    }
    if (code >= GLFW_KEY_A && code <= GLFW_KEY_Z) {
        return std::string(1, static_cast<char>('a' + (code - GLFW_KEY_A)));
    }
    if (code >= GLFW_KEY_0 && code <= GLFW_KEY_9) {
        return std::string(1, static_cast<char>('0' + (code - GLFW_KEY_0)));
    }
    if (code >= GLFW_KEY_F1 && code <= GLFW_KEY_F12) {
        return "f" + std::to_string(1 + (code - GLFW_KEY_F1));
    }
    switch (code) {
        case GLFW_KEY_SPACE: return "space";
        case GLFW_KEY_LEFT_SHIFT: return "left_shift";
        case GLFW_KEY_RIGHT_SHIFT: return "right_shift";
        case GLFW_KEY_LEFT_CONTROL: return "left_ctrl";
        case GLFW_KEY_RIGHT_CONTROL: return "right_ctrl";
        case GLFW_KEY_LEFT_ALT: return "left_alt";
        case GLFW_KEY_RIGHT_ALT: return "right_alt";
        case GLFW_KEY_TAB: return "tab";
        case GLFW_KEY_ENTER: return "enter";
        case GLFW_KEY_ESCAPE: return "escape";
        case GLFW_KEY_BACKSPACE: return "backspace";
        case GLFW_KEY_INSERT: return "insert";
        case GLFW_KEY_DELETE: return "delete";
        case GLFW_KEY_HOME: return "home";
        case GLFW_KEY_END: return "end";
        case GLFW_KEY_PAGE_UP: return "page_up";
        case GLFW_KEY_PAGE_DOWN: return "page_down";
        case GLFW_KEY_CAPS_LOCK: return "caps_lock";
        case GLFW_KEY_UP: return "up";
        case GLFW_KEY_DOWN: return "down";
        case GLFW_KEY_LEFT: return "left";
        case GLFW_KEY_RIGHT: return "right";
        case GLFW_KEY_MINUS: return "minus";
        case GLFW_KEY_EQUAL: return "equal";
        case GLFW_KEY_LEFT_BRACKET: return "left_bracket";
        case GLFW_KEY_RIGHT_BRACKET: return "right_bracket";
        case GLFW_KEY_COMMA: return "comma";
        case GLFW_KEY_PERIOD: return "period";
        case GLFW_KEY_SLASH: return "slash";
        case GLFW_KEY_SEMICOLON: return "semicolon";
        case GLFW_KEY_GRAVE_ACCENT: return "grave";
        case GLFW_KEY_BACKSLASH: return "backslash";
        default: return "";
    }
}

std::string Input::DisplayNameFromCode(int code) {
    if (code >= INPUT_MOUSE_CODE_OFFSET && code < INPUT_MOUSE_CODE_OFFSET + 8) {
        const int mb = code - INPUT_MOUSE_CODE_OFFSET;
        switch (mb) {
            case 0: return "LMB";
            case 1: return "RMB";
            case 2: return "MMB";
            case 3: return "MOUSE 4 (SIDE BACK)";
            case 4: return "MOUSE 5 (SIDE FWD)";
            case 5: return "MOUSE 6";
            case 6: return "MOUSE 7";
            case 7: return "MOUSE 8";
            default: break;
        }
    }
    if (code >= GLFW_KEY_A && code <= GLFW_KEY_Z) {
        return std::string(1, static_cast<char>('A' + (code - GLFW_KEY_A)));
    }
    if (code >= GLFW_KEY_0 && code <= GLFW_KEY_9) {
        return std::string(1, static_cast<char>('0' + (code - GLFW_KEY_0)));
    }
    if (code >= GLFW_KEY_F1 && code <= GLFW_KEY_F12) {
        return "F" + std::to_string(1 + (code - GLFW_KEY_F1));
    }
    switch (code) {
        case GLFW_KEY_SPACE: return "SPACE";
        case GLFW_KEY_LEFT_SHIFT: return "L-SHIFT";
        case GLFW_KEY_RIGHT_SHIFT: return "R-SHIFT";
        case GLFW_KEY_LEFT_CONTROL: return "L-CTRL";
        case GLFW_KEY_RIGHT_CONTROL: return "R-CTRL";
        case GLFW_KEY_LEFT_ALT: return "L-ALT";
        case GLFW_KEY_RIGHT_ALT: return "R-ALT";
        case GLFW_KEY_TAB: return "TAB";
        case GLFW_KEY_ENTER: return "ENTER";
        case GLFW_KEY_ESCAPE: return "ESC";
        case GLFW_KEY_BACKSPACE: return "BACKSPACE";
        case GLFW_KEY_INSERT: return "INS";
        case GLFW_KEY_DELETE: return "DEL";
        case GLFW_KEY_HOME: return "HOME";
        case GLFW_KEY_END: return "END";
        case GLFW_KEY_PAGE_UP: return "PGUP";
        case GLFW_KEY_PAGE_DOWN: return "PGDN";
        case GLFW_KEY_CAPS_LOCK: return "CAPS";
        case GLFW_KEY_UP: return "UP";
        case GLFW_KEY_DOWN: return "DOWN";
        case GLFW_KEY_LEFT: return "LEFT";
        case GLFW_KEY_RIGHT: return "RIGHT";
        case GLFW_KEY_MINUS: return "-";
        case GLFW_KEY_EQUAL: return "=";
        case GLFW_KEY_LEFT_BRACKET: return "[";
        case GLFW_KEY_RIGHT_BRACKET: return "]";
        case GLFW_KEY_COMMA: return ",";
        case GLFW_KEY_PERIOD: return ".";
        case GLFW_KEY_SLASH: return "/";
        case GLFW_KEY_SEMICOLON: return ";";
        case GLFW_KEY_GRAVE_ACCENT: return "~";
        case GLFW_KEY_BACKSLASH: return "\\";
        default: return "UNBOUND";
    }
}

bool Input::IsBindingPressed(int code) {
    if (code < 0) return false;
    if (code >= INPUT_MOUSE_CODE_OFFSET && code < INPUT_MOUSE_CODE_OFFSET + 8) {
        return IsMouseButtonPressed(static_cast<MouseCode>(code - INPUT_MOUSE_CODE_OFFSET));
    }
    return IsKeyPressed(static_cast<KeyCode>(code));
}

bool Input::IsBindingJustPressed(int code) {
    if (code < 0) return false;
    if (code >= INPUT_MOUSE_CODE_OFFSET && code < INPUT_MOUSE_CODE_OFFSET + 8) {
        return IsMouseButtonJustPressed(static_cast<MouseCode>(code - INPUT_MOUSE_CODE_OFFSET));
    }
    return IsKeyJustPressed(static_cast<KeyCode>(code));
}

bool Input::PollAnyJustPressed(std::string& outCodeName, std::string& outDisplayName) {
    // Prioritize side & extra mouse buttons (3..7), then middle/right/left
    static constexpr int kMouseOrder[8] = { 3, 4, 5, 6, 7, 2, 1, 0 };
    for (int mb : kMouseOrder) {
        if (s_CurrentMouse[mb] && !s_PreviousMouse[mb]) {
            const int code = INPUT_MOUSE_CODE_OFFSET + mb;
            outCodeName = NameFromCode(code);
            outDisplayName = DisplayNameFromCode(code);
            return true;
        }
    }
    // Scan keyboard keys (skip Escape so ESC cancels rebind cleanly)
    for (int k = 32; k < 349; ++k) {
        if (k == GLFW_KEY_ESCAPE) continue;
        if (s_CurrentKeys[k] && !s_PreviousKeys[k]) {
            std::string nm = NameFromCode(k);
            if (!nm.empty()) {
                outCodeName = nm;
                outDisplayName = DisplayNameFromCode(k);
                return true;
            }
        }
    }
    return false;
}

void Input::InjectMouseButtonStateForTest(MouseCode button, bool pressed) {
    int b = static_cast<int>(button);
    if (b >= 0 && b < 8) s_CurrentMouse[b] = pressed;
}

void Input::InjectKeyStateForTest(KeyCode key, bool pressed) {
    int k = static_cast<int>(key);
    if (k >= 0 && k < 512) s_CurrentKeys[k] = pressed;
}

void Input::AdvanceFrameForTest() {
    std::copy(std::begin(s_CurrentKeys), std::end(s_CurrentKeys), std::begin(s_PreviousKeys));
    std::copy(std::begin(s_CurrentMouse), std::end(s_CurrentMouse), std::begin(s_PreviousMouse));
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
