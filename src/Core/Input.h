#pragma once

#include <string>
#include <unordered_map>
#include <vector>
#include "../Math/HelaMath.h"

struct GLFWwindow;

namespace Hela {

enum class KeyCode : int {
    Unknown = -1,
    Space = 32,
    Apostrophe = 39,
    Comma = 44,
    Minus = 45,
    Period = 46,
    Slash = 47,
    Num0 = 48, Num1 = 49, Num2 = 50, Num3 = 51, Num4 = 52,
    Num5 = 53, Num6 = 54, Num7 = 55, Num8 = 56, Num9 = 57,
    Semicolon = 59,
    Equal = 61,
    A = 65, B = 66, C = 67, D = 68, E = 69, F = 70, G = 71,
    H = 72, I = 73, J = 74, K = 75, L = 76, M = 77, N = 78,
    O = 79, P = 80, Q = 81, R = 82, S = 83, T = 84, U = 85,
    V = 86, W = 87, X = 88, Y = 89, Z = 90,
    LeftBracket = 91,
    Backslash = 92,
    RightBracket = 93,
    GraveAccent = 96,
    Escape = 256,
    Enter = 257,
    Tab = 258,
    Backspace = 259,
    Insert = 260,
    Delete = 261,
    Right = 262,
    Left = 263,
    Down = 264,
    Up = 265,
    PageUp = 266,
    PageDown = 267,
    Home = 268,
    End = 269,
    CapsLock = 280,
    ScrollLock = 281,
    NumLock = 282,
    PrintScreen = 283,
    Pause = 284,
    F1 = 290, F2 = 291, F3 = 292, F4 = 293, F5 = 294, F6 = 295,
    F7 = 296, F8 = 297, F9 = 298, F10 = 299, F11 = 300, F12 = 301,
    LeftShift = 340,
    LeftControl = 341,
    LeftAlt = 342,
    LeftSuper = 343,
    RightShift = 344,
    RightControl = 345,
    RightAlt = 346,
    RightSuper = 347,
    Menu = 348
};

enum class MouseCode : int {
    Left = 0,
    Right = 1,
    Middle = 2,
    Button4 = 3,  // Side Button 1 (Back / XButton1)
    Button5 = 4,  // Side Button 2 (Forward / XButton2)
    Button6 = 5,
    Button7 = 6,
    Button8 = 7
};

constexpr int INPUT_MOUSE_CODE_OFFSET = 1000;

struct AxisBinding {
    KeyCode PositiveKey = KeyCode::Unknown;
    KeyCode NegativeKey = KeyCode::Unknown;
    float Scale = 1.0f;
};

// =============================================================================
// Studio-Grade Generic Input Manager
// =============================================================================
class Input {
public:
    static void Initialize(GLFWwindow* window);
    static void Update();

    // Raw Key State
    static bool IsKeyPressed(KeyCode key);
    static bool IsKeyJustPressed(KeyCode key);
    static bool IsKeyJustReleased(KeyCode key);

    // Raw Mouse State
    static bool IsMouseButtonPressed(MouseCode button);
    static bool IsMouseButtonJustPressed(MouseCode button);
    static bool IsMouseButtonJustReleased(MouseCode button);

    // Mouse Coordinates & Movement
    static Vec2 GetMousePosition();
    static Vec2 GetMouseDelta();
    static float GetMouseScroll();

    // Action Mapping (e.g. "Jump", "Fire", "Interact")
    static void ClearAction(const std::string& actionName);
    static void BindAction(const std::string& actionName, KeyCode key);
    static void BindAction(const std::string& actionName, MouseCode button);
    static bool BindActionByName(const std::string& actionName, const std::string& inputName, bool replaceExisting = false);
    static bool IsActionPressed(const std::string& actionName);
    static bool IsActionJustPressed(const std::string& actionName);
    static bool IsActionJustReleased(const std::string& actionName);

    // Unified Keyboard + Mouse (including Side Buttons Mouse4..Mouse8) Binding Utilities
    static int CodeFromName(const std::string& name);
    static std::string NameFromCode(int code);
    static std::string DisplayNameFromCode(int code);
    static bool IsBindingPressed(int code);
    static bool IsBindingJustPressed(int code);
    static bool PollAnyJustPressed(std::string& outCodeName, std::string& outDisplayName);
    static void InjectMouseButtonStateForTest(MouseCode button, bool pressed);
    static void InjectKeyStateForTest(KeyCode key, bool pressed);
    static void AdvanceFrameForTest();

    // Axis Mapping (e.g. "MoveForward" -> W (+1), S (-1))
    static void BindAxis(const std::string& axisName, KeyCode posKey, KeyCode negKey, float scale = 1.0f);
    static float GetAxis(const std::string& axisName);

    // Internal Callback Hooks
    static void OnScrollCallback(double xoffset, double yoffset);

private:
    static inline GLFWwindow* s_Window = nullptr;
    static inline bool s_CurrentKeys[512] = {false};
    static inline bool s_PreviousKeys[512] = {false};
    static inline bool s_CurrentMouse[8] = {false};
    static inline bool s_PreviousMouse[8] = {false};

    static inline Vec2 s_MousePosition{0.0f, 0.0f};
    static inline Vec2 s_LastMousePosition{0.0f, 0.0f};
    static inline Vec2 s_MouseDelta{0.0f, 0.0f};
    static inline float s_MouseScrollY = 0.0f;
    static inline float s_LastScrollY = 0.0f;

    struct ActionBinding {
        std::vector<KeyCode> Keys;
        std::vector<MouseCode> MouseButtons;
    };

    static inline std::unordered_map<std::string, ActionBinding> s_ActionBindings;
    static inline std::unordered_map<std::string, std::vector<AxisBinding>> s_AxisBindings;
};

} // namespace Hela
