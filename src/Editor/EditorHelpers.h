#pragma once

#include "EditorLayer.h"
#include "../Core/AppPaths.h"
#include "../Core/Engine.h"
#include "../Combat/CombatSystem.h"
#include "../Combat/RogueGuardian.h"
#include "../Audio/AudioEngine.h"
#include "../Core/Localization.h"
#include "../Gameplay/DialogueSystem.h"
#include "../Gameplay/QuestSystem.h"
#include "../Scripting/VisualFlow.h"
#include "../Scripting/ScriptEngine.h"
#include "../Scene/Scene.h"
#include "../Scene/SceneSerializer.h"
#include "../Renderer/Model.h"
#include "../RHI/RHIManager.h"
#include "../RHI/D3D12/D3D12Device.h"
#include <imgui.h>
#include <imgui_internal.h>
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_opengl3.h>
#include <backends/imgui_impl_dx12.h>
#include <backends/imgui_impl_vulkan.h>
#include <GLFW/glfw3.h>
#include <algorithm>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <ctime>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")
#endif

namespace Hela {

/// Renders a 3-axis (X/Y/Z) draggable vector inspector control with reset buttons.
inline void DrawVec3Control(const std::string& label, Vec3& values, float resetValue = 0.0f, float columnWidth = 72.0f, float speed = 0.05f) {
    ImGui::PushID(label.c_str());

    ImGui::Columns(2, nullptr, false);
    ImGui::SetColumnWidth(0, columnWidth);
    ImGui::Text("%s", label.c_str());
    ImGui::NextColumn();

    float totalWidth = ImGui::GetContentRegionAvail().x;
    float lineHeight = ImGui::GetFontSize() + ImGui::GetStyle().FramePadding.y * 2.0f;
    ImVec2 buttonSize = {lineHeight + 1.0f, lineHeight};

    float spacing = 2.0f;
    float itemWidth = std::max((totalWidth - (buttonSize.x * 3.0f) - (spacing * 5.0f)) / 3.0f, 38.0f);

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(spacing, 0.0f));

    // --- X Axis (Crimson) ---
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.52f, 0.16f, 0.19f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.66f, 0.21f, 0.25f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.42f, 0.12f, 0.15f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
    if (ImGui::Button("X", buttonSize)) values.x = resetValue;
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);

    ImGui::SameLine();
    ImGui::SetNextItemWidth(itemWidth);
    ImGui::DragFloat("##X", &values.x, speed, 0.0f, 0.0f, "%.2f");
    ImGui::SameLine();

    // --- Y Axis (Emerald) ---
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.44f, 0.24f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.19f, 0.58f, 0.32f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.10f, 0.36f, 0.19f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
    if (ImGui::Button("Y", buttonSize)) values.y = resetValue;
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);

    ImGui::SameLine();
    ImGui::SetNextItemWidth(itemWidth);
    ImGui::DragFloat("##Y", &values.y, speed, 0.0f, 0.0f, "%.2f");
    ImGui::SameLine();

    // --- Z Axis (Azure) ---
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.13f, 0.33f, 0.62f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.43f, 0.78f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.10f, 0.26f, 0.50f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
    if (ImGui::Button("Z", buttonSize)) values.z = resetValue;
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);

    ImGui::SameLine();
    ImGui::SetNextItemWidth(itemWidth);
    ImGui::DragFloat("##Z", &values.z, speed, 0.0f, 0.0f, "%.2f");

    ImGui::PopStyleVar();
    ImGui::Columns(1);
    ImGui::PopID();
}

} // namespace Hela
