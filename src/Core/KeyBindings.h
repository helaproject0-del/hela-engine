#pragma once
#include <string>
#include <cstdio>
#include <GLFW/glfw3.h>
#include "Input.h"

namespace Hela {

struct PlayerKeyBindings {
    int MoveForward   = GLFW_KEY_W;
    int MoveBackward  = GLFW_KEY_S;
    int MoveLeft      = GLFW_KEY_A;
    int MoveRight     = GLFW_KEY_D;
    int Jump          = GLFW_KEY_SPACE;
    int Sprint        = GLFW_KEY_LEFT_SHIFT;
    int Crouch        = GLFW_KEY_LEFT_CONTROL;
    int CombatRoll    = GLFW_KEY_C;
    int Vault         = GLFW_KEY_V;
    int Cover         = GLFW_KEY_Q;
    int Melee         = INPUT_MOUSE_CODE_OFFSET + GLFW_MOUSE_BUTTON_4; // Side Button 1 (Back)
    int Reload        = GLFW_KEY_R;
    int Throw         = GLFW_KEY_G;
    int Interact      = GLFW_KEY_E;
    int OpenDoor      = GLFW_KEY_F;
    int StrafeMode    = GLFW_KEY_Z;
    int HighLeap      = GLFW_KEY_J;
    int EmoteDance    = GLFW_KEY_G;
    int ToggleCamera  = GLFW_KEY_V;
    int SwapShoulder  = INPUT_MOUSE_CODE_OFFSET + GLFW_MOUSE_BUTTON_5; // Side Button 2 (Forward)
    int Fire          = INPUT_MOUSE_CODE_OFFSET + GLFW_MOUSE_BUTTON_LEFT;
    int Aim           = INPUT_MOUSE_CODE_OFFSET + GLFW_MOUSE_BUTTON_RIGHT;

    static bool IsCodePressed(GLFWwindow* win, int code) {
        if (code < 0) return false;
        if (!win) return Input::IsBindingPressed(code);
        if (code >= INPUT_MOUSE_CODE_OFFSET && code < INPUT_MOUSE_CODE_OFFSET + 8) {
            return glfwGetMouseButton(win, code - INPUT_MOUSE_CODE_OFFSET) == GLFW_PRESS;
        }
        return glfwGetKey(win, code) == GLFW_PRESS;
    }

    static const char* GetKeyName(int key) {
        if (key >= INPUT_MOUSE_CODE_OFFSET && key < INPUT_MOUSE_CODE_OFFSET + 8) {
            switch (key - INPUT_MOUSE_CODE_OFFSET) {
                case 0: return "LMB";
                case 1: return "RMB";
                case 2: return "MMB";
                case 3: return "Mouse 4 (Side Back)";
                case 4: return "Mouse 5 (Side Fwd)";
                case 5: return "Mouse 6";
                case 6: return "Mouse 7";
                case 7: return "Mouse 8";
                default: break;
            }
        }
        if (key == GLFW_KEY_SPACE) return "Space";
        if (key == GLFW_KEY_LEFT_SHIFT) return "Left Shift";
        if (key == GLFW_KEY_RIGHT_SHIFT) return "Right Shift";
        if (key == GLFW_KEY_LEFT_CONTROL) return "Left Ctrl";
        if (key == GLFW_KEY_RIGHT_CONTROL) return "Right Ctrl";
        if (key == GLFW_KEY_LEFT_ALT) return "Left Alt";
        if (key == GLFW_KEY_RIGHT_ALT) return "Right Alt";
        if (key == GLFW_KEY_TAB) return "Tab";
        if (key == GLFW_KEY_ENTER) return "Enter";
        if (key == GLFW_KEY_ESCAPE) return "Escape";
        if (key == GLFW_KEY_CAPS_LOCK) return "Caps Lock";
        if (key >= GLFW_KEY_F1 && key <= GLFW_KEY_F12) {
            static char s_FKey[5] = {0};
            snprintf(s_FKey, sizeof(s_FKey), "F%d", key - GLFW_KEY_F1 + 1);
            return s_FKey;
        }
        if (key >= GLFW_KEY_0 && key <= GLFW_KEY_9) {
            static char s_Num[2] = {0, 0};
            s_Num[0] = static_cast<char>('0' + (key - GLFW_KEY_0));
            return s_Num;
        }
        if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z) {
            static char s_Letter[2] = {0, 0};
            s_Letter[0] = static_cast<char>('A' + (key - GLFW_KEY_A));
            return s_Letter;
        }
        const char* name = glfwGetKeyName(key, 0);
        if (name && name[0] != '\0') return name;
        return "Unknown";
    }

    void ResetToDefaults() {
        *this = PlayerKeyBindings{};
    }
};

extern PlayerKeyBindings g_PlayerKeys;

} // namespace Hela
