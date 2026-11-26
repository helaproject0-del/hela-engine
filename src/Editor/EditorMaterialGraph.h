#pragma once

#include <imgui.h>
#include <vector>
#include <string>
#include <fstream>
#include <filesystem>
#include <cmath>
#include <algorithm>
#include "../Math/HelaMath.h"
#include "../Scene/Scene.h"

namespace Hela {

struct MaterialGraphNode {
    int ID = 0;
    std::string Title;
    ImVec2 Pos = {0.0f, 0.0f};
    ImVec2 Size = {165.0f, 88.0f};
    ImU32 HeaderColor = IM_COL32(45, 95, 165, 255);
    float ParamA = 1.0f;
    float ParamB = 0.25f;
    Vec3 ColorVal = {0.92f, 0.55f, 0.18f};
};

struct MaterialGraphLink {
    int FromNode = 0;
    int ToNode = 0;
    ImU32 Color = IM_COL32(245, 165, 45, 230);
};

class EditorMaterialGraph {
private:
    bool m_Open = false;
    bool m_Initialized = false;
    int m_SelectedNode = -1;
    int m_DraggingNode = -1;
    char m_MatNameBuf[128] = "cyber_ember_pbr";
    float m_Metallic = 0.25f;
    float m_Roughness = 0.32f;
    float m_EmissiveStrength = 1.45f;
    float m_FresnelPower = 3.2f;
    float m_UVPanSpeed = 0.35f;
    Vec3 m_BaseAlbedo = {0.94f, 0.52f, 0.16f};
    std::string m_StatusText = "Ready to compile .hela_mat";
    std::vector<MaterialGraphNode> m_Nodes;
    std::vector<MaterialGraphLink> m_Links;

    void InitDefaultGraph() {
        m_Initialized = true;
        m_Nodes.clear();
        m_Links.clear();

        m_Nodes.push_back({0, "UV Panner & Tiling", {30.0f, 35.0f}, {158.0f, 82.0f}, IM_COL32(42, 125, 145, 255), 2.0f, 0.35f, {1,1,1}});
        m_Nodes.push_back({1, "Albedo & Tint RGB", {30.0f, 145.0f}, {158.0f, 92.0f}, IM_COL32(175, 85, 32, 255), 1.0f, 0.0f, m_BaseAlbedo});
        m_Nodes.push_back({2, "Fresnel Rim Glow", {225.0f, 45.0f}, {162.0f, 84.0f}, IM_COL32(130, 55, 175, 255), m_FresnelPower, m_EmissiveStrength, {1.0f, 0.65f, 0.2f}});
        m_Nodes.push_back({3, "Wetness / Puddle Blend", {225.0f, 152.0f}, {162.0f, 84.0f}, IM_COL32(38, 105, 175, 255), m_Roughness, m_Metallic, {0.2f, 0.5f, 0.9f}});
        m_Nodes.push_back({4, "PBR Master Output", {435.0f, 88.0f}, {172.0f, 118.0f}, IM_COL32(215, 115, 25, 255), 1.0f, 1.0f, m_BaseAlbedo});

        m_Links.push_back({0, 1, IM_COL32(85, 210, 240, 225)});
        m_Links.push_back({1, 4, IM_COL32(245, 165, 55, 235)});
        m_Links.push_back({2, 4, IM_COL32(195, 115, 255, 235)});
        m_Links.push_back({3, 4, IM_COL32(85, 175, 255, 235)});
    }

public:
    static EditorMaterialGraph& Get() noexcept {
        static EditorMaterialGraph s_Instance;
        return s_Instance;
    }

    [[nodiscard]] bool IsOpen() const noexcept { return m_Open; }
    void SetOpen(bool open) noexcept { m_Open = open; }
    void Toggle() noexcept { m_Open = !m_Open; }

    bool CompileAndSaveMaterial(Scene* scene, uint32_t selectedEntityID) {
        if (!m_Initialized) InitDefaultGraph();
        namespace fs = std::filesystem;
        std::error_code ec;
        fs::create_directories("assets/materials", ec);

        std::string outPath = std::string("assets/materials/") + m_MatNameBuf + ".hela_mat";
        std::ofstream out(outPath, std::ios::trunc);
        if (!out.is_open()) return false;

        m_BaseAlbedo = m_Nodes[1].ColorVal;
        m_FresnelPower = m_Nodes[2].ParamA;
        m_EmissiveStrength = m_Nodes[2].ParamB;
        m_Roughness = m_Nodes[3].ParamA;
        m_Metallic = m_Nodes[3].ParamB;

        out << "{\n"
            << "  \"name\": \"" << m_MatNameBuf << "\",\n"
            << "  \"shader_graph_version\": \"1.0\",\n"
            << "  \"albedo\": [" << m_BaseAlbedo.x << ", " << m_BaseAlbedo.y << ", " << m_BaseAlbedo.z << "],\n"
            << "  \"metallic\": " << m_Metallic << ",\n"
            << "  \"roughness\": " << m_Roughness << ",\n"
            << "  \"emissive_strength\": " << m_EmissiveStrength << ",\n"
            << "  \"fresnel_power\": " << m_FresnelPower << ",\n"
            << "  \"uv_pan_speed\": " << m_UVPanSpeed << "\n"
            << "}\n";
        out.close();

        if (scene && selectedEntityID != 0) {
            if (auto* rec = scene->FindRecord(selectedEntityID)) {
                if (rec->HasMesh) {
                    rec->Mesh.BaseColor = m_BaseAlbedo;
                    rec->Mesh.Metallic = m_Metallic;
                    rec->Mesh.Roughness = m_Roughness;
                    rec->Mesh.Emissive = m_EmissiveStrength;
                    rec->Mesh.MaterialAssetPath = outPath;
                }
            }
        }
        m_StatusText = "Compiled & Saved: " + outPath;
        return true;
    }

    void DrawWindow(Scene* scene, uint32_t selectedEntityID) {
        if (!m_Open) return;
        if (!m_Initialized) InitDefaultGraph();

        ImGui::SetNextWindowSize(ImVec2(760.0f, 470.0f), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("HELA Visual Material & Shader Node Graph Editor###HelaMaterialGraph", &m_Open)) {
            ImGui::InputText("Material Asset Name (.hela_mat)", m_MatNameBuf, sizeof(m_MatNameBuf));
            ImGui::SameLine();
            if (ImGui::Button(" Compile & Apply to Selected Actor ")) {
                CompileAndSaveMaterial(scene, selectedEntityID);
            }
            ImGui::TextColored(ImVec4(0.45f, 0.92f, 0.62f, 1.0f), "%s", m_StatusText.c_str());
            ImGui::Separator();

            // Interactive Node Canvas
            ImVec2 canvasPos = ImGui::GetCursorScreenPos();
            ImVec2 canvasSize = ImVec2(ImGui::GetContentRegionAvail().x, 265.0f);
            ImGui::InvisibleButton("MatGraphCanvas", canvasSize);
            ImDrawList* dl = ImGui::GetWindowDrawList();

            dl->AddRectFilled(canvasPos, ImVec2(canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y), IM_COL32(14, 15, 20, 255), 6.0f);
            dl->PushClipRect(canvasPos, ImVec2(canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y), true);

            // Grid lines
            for (float gx = 0.0f; gx < canvasSize.x; gx += 28.0f)
                dl->AddLine(ImVec2(canvasPos.x + gx, canvasPos.y), ImVec2(canvasPos.x + gx, canvasPos.y + canvasSize.y), IM_COL32(255, 255, 255, 12));
            for (float gy = 0.0f; gy < canvasSize.y; gy += 28.0f)
                dl->AddLine(ImVec2(canvasPos.x, canvasPos.y + gy), ImVec2(canvasPos.x + canvasSize.x, canvasPos.y + gy), IM_COL32(255, 255, 255, 12));

            // Cubic Bezier wires between nodes
            for (const auto& link : m_Links) {
                const auto& nA = m_Nodes[link.FromNode];
                const auto& nB = m_Nodes[link.ToNode];
                ImVec2 p1(canvasPos.x + nA.Pos.x + nA.Size.x, canvasPos.y + nA.Pos.y + nA.Size.y * 0.5f);
                ImVec2 p2(canvasPos.x + nB.Pos.x, canvasPos.y + nB.Pos.y + nB.Size.y * 0.5f);
                dl->AddBezierCubic(p1, ImVec2(p1.x + 50.0f, p1.y), ImVec2(p2.x - 50.0f, p2.y), p2, link.Color, 2.6f);
            }

            // Drag & Draw Nodes
            ImVec2 mousePos = ImGui::GetIO().MousePos;
            for (size_t i = 0; i < m_Nodes.size(); ++i) {
                auto& nd = m_Nodes[i];
                ImVec2 nMin(canvasPos.x + nd.Pos.x, canvasPos.y + nd.Pos.y);
                ImVec2 nMax(nMin.x + nd.Size.x, nMin.y + nd.Size.y);

                const bool hovered = (mousePos.x >= nMin.x && mousePos.x <= nMax.x && mousePos.y >= nMin.y && mousePos.y <= nMax.y);
                if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                    m_DraggingNode = static_cast<int>(i);
                    m_SelectedNode = static_cast<int>(i);
                }
                if (m_DraggingNode == static_cast<int>(i)) {
                    if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                        nd.Pos.x += ImGui::GetIO().MouseDelta.x;
                        nd.Pos.y += ImGui::GetIO().MouseDelta.y;
                    } else {
                        m_DraggingNode = -1;
                    }
                }

                dl->AddRectFilled(nMin, nMax, IM_COL32(24, 26, 34, 242), 6.0f);
                dl->AddRectFilled(nMin, ImVec2(nMax.x, nMin.y + 24.0f), nd.HeaderColor, 6.0f);
                dl->AddRect(nMin, nMax, (m_SelectedNode == static_cast<int>(i)) ? IM_COL32(255, 195, 65, 255) : IM_COL32(75, 82, 98, 200), 6.0f, 0, 1.5f);
                dl->AddText(ImVec2(nMin.x + 8.0f, nMin.y + 4.0f), IM_COL32(255, 255, 255, 255), nd.Title.c_str());

                // Input / Output pins
                if (i > 0) dl->AddCircleFilled(ImVec2(nMin.x, nMin.y + nd.Size.y * 0.5f), 4.5f, IM_COL32(240, 200, 85, 255));
                if (i < 4) dl->AddCircleFilled(ImVec2(nMax.x, nMin.y + nd.Size.y * 0.5f), 4.5f, IM_COL32(85, 220, 255, 255));

                // Live Preview Sphere inside PBR Master Output node
                if (i == 4) {
                    ImVec2 sc(nMin.x + nd.Size.x * 0.5f, nMin.y + 68.0f);
                    int r = std::clamp(static_cast<int>(m_Nodes[1].ColorVal.x * 255), 20, 255);
                    int g = std::clamp(static_cast<int>(m_Nodes[1].ColorVal.y * 255), 20, 255);
                    int b = std::clamp(static_cast<int>(m_Nodes[1].ColorVal.z * 255), 20, 255);
                    dl->AddCircleFilled(sc, 26.0f, IM_COL32(r, g, b, 255), 28);
                    dl->AddCircleFilled(ImVec2(sc.x - 8.0f, sc.y - 8.0f), 9.0f, IM_COL32(255, 255, 255, static_cast<int>((1.0f - m_Nodes[3].ParamA) * 190)), 18);
                } else {
                    char buf[64];
                    std::snprintf(buf, sizeof(buf), "In A: %.2f  |  In B: %.2f", nd.ParamA, nd.ParamB);
                    dl->AddText(ImVec2(nMin.x + 10.0f, nMin.y + 38.0f), IM_COL32(205, 212, 225, 230), buf);
                    dl->AddText(ImVec2(nMin.x + 10.0f, nMin.y + 58.0f), IM_COL32(150, 160, 175, 190), "(Drag node to arrange)");
                }
            }

            dl->PopClipRect();

            // Parameter sliders below canvas
            ImGui::Separator();
            ImGui::ColorEdit3("Base Albedo RGB", &m_Nodes[1].ColorVal.x);
            ImGui::SliderFloat("Surface Roughness", &m_Nodes[3].ParamA, 0.04f, 1.0f, "%.2f");
            ImGui::SliderFloat("Metallic Response", &m_Nodes[3].ParamB, 0.0f, 1.0f, "%.2f");
            ImGui::SliderFloat("Fresnel Rim Glow", &m_Nodes[2].ParamB, 0.0f, 4.0f, "%.2f");
        }
        ImGui::End();
    }
};

} // namespace Hela
