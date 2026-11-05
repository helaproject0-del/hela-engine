#include "Canvas.h"
#include <imgui.h>
#include <fstream>
#include <sstream>
#include <iostream>
#include <cmath>

namespace Hela {

UIElement& UICanvas::AddElement(const std::string& name, UIElementType type, UIAnchor anchor) {
    for (auto& elem : m_Elements) {
        if (elem.Name == name) return elem;
    }
    UIElement elem;
    elem.Name = name;
    elem.Type = type;
    elem.Anchor = anchor;
    m_Elements.push_back(elem);
    return m_Elements.back();
}

void UICanvas::RemoveElement(const std::string& name) {
    std::erase_if(m_Elements, [&](const UIElement& e) { return e.Name == name; });
}

UIElement* UICanvas::FindElement(const std::string& name) {
    for (auto& elem : m_Elements) {
        if (elem.Name == name) return &elem;
    }
    return nullptr;
}

const UIElement* UICanvas::FindElement(const std::string& name) const {
    for (const auto& elem : m_Elements) {
        if (elem.Name == name) return &elem;
    }
    return nullptr;
}

void UICanvas::SetElementVisible(const std::string& name, bool visible) {
    if (auto* e = FindElement(name)) e->Visible = visible;
}

void UICanvas::SetElementText(const std::string& name, const std::string& text) {
    if (auto* e = FindElement(name)) e->Text = text;
}

void UICanvas::SetElementValue(const std::string& name, float value) {
    if (auto* e = FindElement(name)) e->Value = std::clamp(value, 0.0f, 1.0f);
}

void UICanvas::SetElementColor(const std::string& name, const Vec4& color) {
    if (auto* e = FindElement(name)) e->Color = color;
}

void UICanvas::ShowNotification(const std::string& name, const std::string& text, float duration) {
    if (auto* e = FindElement(name)) {
        e->Text = text;
        e->Visible = true;
        e->FadeTimer = duration;
        e->MaxFadeDuration = duration;
    }
}

void UICanvas::Update(float deltaTime) {
    for (auto& elem : m_Elements) {
        // Smoothly interpolate progress bar values
        if (elem.Type == UIElementType::ProgressBar) {
            elem.DisplayValue += (elem.Value - elem.DisplayValue) * std::clamp(deltaTime * 12.0f, 0.0f, 1.0f);
        }

        // Notification fade timer
        if (elem.MaxFadeDuration > 0.0f && elem.FadeTimer > 0.0f) {
            elem.FadeTimer -= deltaTime;
            if (elem.FadeTimer <= 0.0f) {
                elem.FadeTimer = 0.0f;
                elem.Visible = false;
            }
        }
    }
}

Vec2 UICanvas::CalculateScreenPosition(const UIElement& element, float vpX, float vpY, float vpW, float vpH) const {
    Vec2 anchorPoint = { vpX, vpY };

    switch (element.Anchor) {
        case UIAnchor::TopLeft:      anchorPoint = { vpX, vpY }; break;
        case UIAnchor::TopCenter:    anchorPoint = { vpX + vpW * 0.5f, vpY }; break;
        case UIAnchor::TopRight:     anchorPoint = { vpX + vpW, vpY }; break;
        case UIAnchor::CenterLeft:   anchorPoint = { vpX, vpY + vpH * 0.5f }; break;
        case UIAnchor::Center:       anchorPoint = { vpX + vpW * 0.5f, vpY + vpH * 0.5f }; break;
        case UIAnchor::CenterRight:  anchorPoint = { vpX + vpW, vpY + vpH * 0.5f }; break;
        case UIAnchor::BottomLeft:   anchorPoint = { vpX, vpY + vpH }; break;
        case UIAnchor::BottomCenter: anchorPoint = { vpX + vpW * 0.5f, vpY + vpH }; break;
        case UIAnchor::BottomRight:  anchorPoint = { vpX + vpW, vpY + vpH }; break;
    }

    // Top-left screen position = Anchor + LocalOffset - Size * Pivot
    float screenX = anchorPoint.x + element.Position.x - (element.Size.x * element.Pivot.x);
    float screenY = anchorPoint.y + element.Position.y - (element.Size.y * element.Pivot.y);
    return { screenX, screenY };
}

bool UICanvas::ProcessMouseInput(float mouseX, float mouseY, bool isClick) {
    bool consumed = false;
    for (auto& elem : m_Elements) {
        if (!elem.Visible || elem.Type != UIElementType::Button) continue;

        // Note: For hit-testing, position depends on last viewport dimensions,
        // so button hover state is also updated during Render pass.
        if (elem.IsHovered && isClick) {
            elem.IsPressed = true;
            if (elem.OnClickCallback) elem.OnClickCallback();
            consumed = true;
        }
    }
    return consumed;
}

void UICanvas::Render(float vpX, float vpY, float vpW, float vpH, ImDrawList* drawList) {
    if (!Enabled || !drawList || vpW <= 0.0f || vpH <= 0.0f) return;

    const ImVec2 mousePos = ImGui::GetIO().MousePos;
    const bool isLMBClicked = ImGui::IsMouseClicked(ImGuiMouseButton_Left);

    for (auto& elem : m_Elements) {
        if (!elem.Visible) continue;

        float alphaMultiplier = 1.0f;
        if (elem.MaxFadeDuration > 0.0f && elem.FadeTimer > 0.0f) {
            float fadeProgress = elem.FadeTimer / elem.MaxFadeDuration;
            alphaMultiplier = std::clamp(fadeProgress * 2.0f, 0.0f, 1.0f);
        }

        Vec2 pos = CalculateScreenPosition(elem, vpX, vpY, vpW, vpH);
        ImVec2 pMin = ImVec2(pos.x, pos.y);
        ImVec2 pMax = ImVec2(pos.x + elem.Size.x, pos.y + elem.Size.y);

        ImU32 primaryCol = ImGui::ColorConvertFloat4ToU32(ImVec4(
            elem.Color.x, elem.Color.y, elem.Color.z, elem.Color.w * alphaMultiplier
        ));
        ImU32 secondaryCol = ImGui::ColorConvertFloat4ToU32(ImVec4(
            elem.SecondaryColor.x, elem.SecondaryColor.y, elem.SecondaryColor.z, elem.SecondaryColor.w * alphaMultiplier
        ));

        switch (elem.Type) {
            case UIElementType::Panel: {
                // Background Box
                drawList->AddRectFilled(pMin, pMax, secondaryCol, elem.Rounding);
                // Highlight Outline Border
                if (elem.BorderWidth > 0.0f) {
                    drawList->AddRect(pMin, pMax, primaryCol, elem.Rounding, 0, elem.BorderWidth);
                }
                break;
            }

            case UIElementType::Text: {
                if (elem.Text.empty()) break;
                if (elem.TextShadow) {
                    drawList->AddText(ImVec2(pMin.x + 1.5f, pMin.y + 1.5f), IM_COL32(0, 0, 0, static_cast<int>(200 * alphaMultiplier)), elem.Text.c_str());
                }
                drawList->AddText(pMin, primaryCol, elem.Text.c_str());
                break;
            }

            case UIElementType::ProgressBar: {
                // 1. Background Frame
                drawList->AddRectFilled(pMin, pMax, secondaryCol, elem.Rounding);

                // 2. Filled Progress Value
                float fillW = std::clamp(elem.DisplayValue, 0.0f, 1.0f) * elem.Size.x;
                if (fillW > 1.0f) {
                    ImVec2 fillMax = ImVec2(pMin.x + fillW, pMax.y);
                    drawList->AddRectFilled(pMin, fillMax, primaryCol, elem.Rounding);
                }

                // 3. Border Stroke
                if (elem.BorderWidth > 0.0f) {
                    drawList->AddRect(pMin, pMax, IM_COL32(255, 255, 255, static_cast<int>(80 * alphaMultiplier)), elem.Rounding, 0, elem.BorderWidth);
                }

                // 4. Optional Text Label
                if (!elem.Text.empty() || elem.ShowPercentage) {
                    std::string label = elem.Text;
                    if (elem.ShowPercentage) {
                        int pct = static_cast<int>(elem.DisplayValue * 100.0f);
                        label += (label.empty() ? "" : " ") + std::to_string(pct) + "%";
                    }
                    ImVec2 textSz = ImGui::CalcTextSize(label.c_str());
                    ImVec2 textPos = ImVec2(pMin.x + (elem.Size.x - textSz.x) * 0.5f, pMin.y + (elem.Size.y - textSz.y) * 0.5f);
                    drawList->AddText(ImVec2(textPos.x + 1.0f, textPos.y + 1.0f), IM_COL32(0, 0, 0, 220), label.c_str());
                    drawList->AddText(textPos, IM_COL32(255, 255, 255, static_cast<int>(255 * alphaMultiplier)), label.c_str());
                }
                break;
            }

            case UIElementType::Crosshair: {
                float cx = pMin.x + elem.Size.x * 0.5f;
                float cy = pMin.y + elem.Size.y * 0.5f;

                if (elem.CrossStyle == CrosshairStyle::Dot) {
                    drawList->AddCircleFilled(ImVec2(cx, cy), elem.CrosshairThickness * 1.5f, primaryCol);
                } else if (elem.CrossStyle == CrosshairStyle::ClassicCross) {
                    float gap = elem.CrosshairGap;
                    float len = elem.CrosshairLength;
                    float th = elem.CrosshairThickness;
                    // North, South, West, East tick marks
                    drawList->AddLine(ImVec2(cx, cy - gap), ImVec2(cx, cy - gap - len), primaryCol, th);
                    drawList->AddLine(ImVec2(cx, cy + gap), ImVec2(cx, cy + gap + len), primaryCol, th);
                    drawList->AddLine(ImVec2(cx - gap, cy), ImVec2(cx - gap - len, cy), primaryCol, th);
                    drawList->AddLine(ImVec2(cx + gap, cy), ImVec2(cx + gap + len, cy), primaryCol, th);
                    // Center Dot
                    drawList->AddCircleFilled(ImVec2(cx, cy), 1.2f, primaryCol);
                } else if (elem.CrossStyle == CrosshairStyle::TacticalCircle) {
                    drawList->AddCircle(ImVec2(cx, cy), elem.CrosshairLength, primaryCol, 24, elem.CrosshairThickness);
                    drawList->AddCircleFilled(ImVec2(cx, cy), 1.5f, primaryCol);
                }
                break;
            }

            case UIElementType::Button: {
                elem.IsHovered = (mousePos.x >= pMin.x && mousePos.x <= pMax.x && mousePos.y >= pMin.y && mousePos.y <= pMax.y);
                if (elem.IsHovered && isLMBClicked) {
                    elem.IsPressed = true;
                    if (elem.OnClickCallback) elem.OnClickCallback();
                }

                ImU32 btnBg = elem.IsHovered ? primaryCol : secondaryCol;
                drawList->AddRectFilled(pMin, pMax, btnBg, elem.Rounding);
                drawList->AddRect(pMin, pMax, primaryCol, elem.Rounding, 0, elem.BorderWidth);

                if (!elem.Text.empty()) {
                    ImVec2 textSz = ImGui::CalcTextSize(elem.Text.c_str());
                    ImVec2 textPos = ImVec2(pMin.x + (elem.Size.x - textSz.x) * 0.5f, pMin.y + (elem.Size.y - textSz.y) * 0.5f);
                    ImU32 textCol = elem.IsHovered ? IM_COL32(15, 18, 24, 255) : IM_COL32(245, 245, 245, 255);
                    drawList->AddText(textPos, textCol, elem.Text.c_str());
                }
                break;
            }
        }
    }
}

bool UICanvas::Save(const std::string& path) {
    std::ofstream out(path);
    if (!out.is_open()) return false;

    out << "# HELA Engine UI Canvas v1.0\n";
    out << "CANVAS_NAME " << Name << "\n";
    out << "ENABLED " << (Enabled ? 1 : 0) << "\n";
    out << "NUM_ELEMENTS " << m_Elements.size() << "\n\n";

    for (const auto& e : m_Elements) {
        out << "ELEMENT_START\n";
        out << "  NAME " << e.Name << "\n";
        out << "  TYPE " << static_cast<int>(e.Type) << "\n";
        out << "  ANCHOR " << static_cast<int>(e.Anchor) << "\n";
        out << "  POS " << e.Position.x << " " << e.Position.y << "\n";
        out << "  SIZE " << e.Size.x << " " << e.Size.y << "\n";
        out << "  PIVOT " << e.Pivot.x << " " << e.Pivot.y << "\n";
        out << "  VISIBLE " << (e.Visible ? 1 : 0) << "\n";
        out << "  COLOR " << e.Color.x << " " << e.Color.y << " " << e.Color.z << " " << e.Color.w << "\n";
        out << "  SEC_COLOR " << e.SecondaryColor.x << " " << e.SecondaryColor.y << " " << e.SecondaryColor.z << " " << e.SecondaryColor.w << "\n";
        out << "  ROUNDING " << e.Rounding << "\n";
        out << "  BORDER " << e.BorderWidth << "\n";
        out << "  TEXT " << e.Text << "\n";
        out << "  VALUE " << e.Value << "\n";
        out << "  CROSS_STYLE " << static_cast<int>(e.CrossStyle) << "\n";
        out << "  ON_CLICK " << e.OnClickEvent << "\n";
        out << "ELEMENT_END\n\n";
    }

    FilePath = path;
    return true;
}

bool UICanvas::Load(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) return false;

    Clear();
    FilePath = path;

    std::string line;
    UIElement currentElem;
    bool inElem = false;

    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;

        std::stringstream ss(line);
        std::string token;
        ss >> token;

        if (token == "CANVAS_NAME") {
            ss >> Name;
        } else if (token == "ENABLED") {
            int v = 1; ss >> v; Enabled = (v != 0);
        } else if (token == "ELEMENT_START") {
            currentElem = UIElement();
            inElem = true;
        } else if (token == "ELEMENT_END") {
            if (inElem) {
                m_Elements.push_back(currentElem);
                inElem = false;
            }
        } else if (inElem) {
            if (token == "NAME") ss >> currentElem.Name;
            else if (token == "TYPE") { int t; ss >> t; currentElem.Type = static_cast<UIElementType>(t); }
            else if (token == "ANCHOR") { int a; ss >> a; currentElem.Anchor = static_cast<UIAnchor>(a); }
            else if (token == "POS") ss >> currentElem.Position.x >> currentElem.Position.y;
            else if (token == "SIZE") ss >> currentElem.Size.x >> currentElem.Size.y;
            else if (token == "PIVOT") ss >> currentElem.Pivot.x >> currentElem.Pivot.y;
            else if (token == "VISIBLE") { int v; ss >> v; currentElem.Visible = (v != 0); }
            else if (token == "COLOR") ss >> currentElem.Color.x >> currentElem.Color.y >> currentElem.Color.z >> currentElem.Color.w;
            else if (token == "SEC_COLOR") ss >> currentElem.SecondaryColor.x >> currentElem.SecondaryColor.y >> currentElem.SecondaryColor.z >> currentElem.SecondaryColor.w;
            else if (token == "ROUNDING") ss >> currentElem.Rounding;
            else if (token == "BORDER") ss >> currentElem.BorderWidth;
            else if (token == "TEXT") {
                std::string rest;
                std::getline(ss, rest);
                if (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
                currentElem.Text = rest;
            }
            else if (token == "VALUE") ss >> currentElem.Value;
            else if (token == "CROSS_STYLE") { int s; ss >> s; currentElem.CrossStyle = static_cast<CrosshairStyle>(s); }
            else if (token == "ON_CLICK") ss >> currentElem.OnClickEvent;
        }
    }

    return true;
}

UICanvas UICanvas::CreateStandardActionRPGHUD() {
    UICanvas canvas("ActionRPGHUD");

    // 1. Health Bar (Top Left)
    {
        auto& hpBg = canvas.AddElement("HealthBarBg", UIElementType::Panel, UIAnchor::TopLeft);
        hpBg.Position = { 24.0f, 24.0f };
        hpBg.Pivot = { 0.0f, 0.0f };
        hpBg.Size = { 220.0f, 24.0f };
        hpBg.SecondaryColor = { 0.08f, 0.10f, 0.14f, 0.90f };
        hpBg.BorderWidth = 1.5f;
        hpBg.Color = { 0.25f, 0.75f, 0.95f, 0.6f };
        hpBg.Rounding = 4.0f;

        auto& hpBar = canvas.AddElement("PlayerHealth", UIElementType::ProgressBar, UIAnchor::TopLeft);
        hpBar.Position = { 24.0f, 24.0f };
        hpBar.Pivot = { 0.0f, 0.0f };
        hpBar.Size = { 220.0f, 24.0f };
        hpBar.Color = { 0.18f, 0.85f, 0.38f, 0.95f }; // Rich Emerald Green
        hpBar.SecondaryColor = { 0.08f, 0.10f, 0.14f, 0.85f };
        hpBar.Value = 1.0f;
        hpBar.Text = "HP";
        hpBar.ShowPercentage = true;
        hpBar.Rounding = 4.0f;
        hpBar.BorderWidth = 1.0f;
    }

    // 2. Stamina Gauge (Right Below Health)
    {
        auto& stBar = canvas.AddElement("PlayerStamina", UIElementType::ProgressBar, UIAnchor::TopLeft);
        stBar.Position = { 24.0f, 52.0f };
        stBar.Pivot = { 0.0f, 0.0f };
        stBar.Size = { 160.0f, 10.0f };
        stBar.Color = { 0.22f, 0.72f, 0.95f, 0.95f }; // Electric Cyan
        stBar.SecondaryColor = { 0.08f, 0.10f, 0.14f, 0.80f };
        stBar.Value = 1.0f;
        stBar.Rounding = 3.0f;
        stBar.BorderWidth = 0.5f;
    }

    // 3. Dynamic Reticle Crosshair (Center)
    {
        auto& cross = canvas.AddElement("ReticleCrosshair", UIElementType::Crosshair, UIAnchor::Center);
        cross.Position = { 0.0f, 0.0f };
        cross.Pivot = { 0.5f, 0.5f };
        cross.Size = { 32.0f, 32.0f };
        cross.Color = { 0.95f, 0.95f, 0.95f, 0.85f };
        cross.CrossStyle = CrosshairStyle::ClassicCross;
        cross.CrosshairGap = 4.0f;
        cross.CrosshairLength = 7.0f;
        cross.CrosshairThickness = 1.5f;
    }

    // 4. Quest & Action Notification Banner (Top Center)
    {
        auto& banner = canvas.AddElement("NotificationBanner", UIElementType::Text, UIAnchor::TopCenter);
        banner.Position = { 0.0f, 36.0f };
        banner.Pivot = { 0.5f, 0.0f };
        banner.Size = { 300.0f, 28.0f };
        banner.Text = "HELA ENGINE // READY FOR PLAY";
        banner.Color = { 0.98f, 0.82f, 0.25f, 1.0f }; // Warm Gold
        banner.FontSize = 18.0f;
        banner.TextShadow = true;
    }

    // 5. Interaction Hint Bar (Bottom Center)
    {
        auto& hint = canvas.AddElement("InteractionHint", UIElementType::Text, UIAnchor::BottomCenter);
        hint.Position = { 0.0f, -48.0f };
        hint.Pivot = { 0.5f, 1.0f };
        hint.Size = { 260.0f, 24.0f };
        hint.Text = "";
        hint.Color = { 0.35f, 0.88f, 1.0f, 1.0f };
        hint.FontSize = 16.0f;
        hint.Visible = false;
    }

    return canvas;
}

UICanvas UICanvas::CreateMinimalTacticalHUD() {
    UICanvas canvas("TacticalHUD");

    auto& cross = canvas.AddElement("CenterDot", UIElementType::Crosshair, UIAnchor::Center);
    cross.Position = { 0.0f, 0.0f };
    cross.Size = { 16.0f, 16.0f };
    cross.Color = { 0.25f, 0.95f, 0.65f, 0.9f };
    cross.CrossStyle = CrosshairStyle::Dot;
    cross.CrosshairThickness = 2.0f;

    return canvas;
}

} // namespace Hela
