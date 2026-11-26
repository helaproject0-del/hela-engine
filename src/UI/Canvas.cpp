#include "Canvas.h"
#include "../Renderer/Texture.h"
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

void UICanvas::SetElementInputText(const std::string& name, const std::string& text) {
    if (auto* e = FindElement(name)) e->TextInput = text;
}

void UICanvas::SetElementValue(const std::string& name, float value) {
    if (auto* e = FindElement(name)) e->Value = std::clamp(value, 0.0f, 1.0f);
}

void UICanvas::SetElementColor(const std::string& name, const Vec4& color) {
    if (auto* e = FindElement(name)) e->Color = color;
}

void UICanvas::SetElementTexture(const std::string& name, const std::string& texturePath) {
    if (auto* e = FindElement(name)) e->TexturePath = texturePath;
}

void UICanvas::ShowNotification(const std::string& name, const std::string& text, float duration) {
    if (auto* e = FindElement(name)) {
        e->Text = text;
        e->Visible = true;
        e->FadeTimer = duration;
        e->MaxFadeDuration = duration;
    }
}

float UICanvas::GetElementValue(const std::string& name, float fallback) const {
    if (const auto* e = FindElement(name)) {
        if (e->Type == UIElementType::Toggle) return e->ToggleState ? 1.0f : 0.0f;
        if (e->Type == UIElementType::ComboBox) return static_cast<float>(e->SelectedIndex);
        return e->Value;
    }
    return fallback;
}

bool UICanvas::GetElementToggle(const std::string& name, bool fallback) const {
    if (const auto* e = FindElement(name)) return e->ToggleState;
    return fallback;
}

std::string UICanvas::GetElementText(const std::string& name, const std::string& fallback) const {
    if (const auto* e = FindElement(name)) {
        if (e->Type == UIElementType::InputField) return e->TextInput;
        if (e->Type == UIElementType::ComboBox && !e->Items.empty()) {
            const int idx = std::clamp(e->SelectedIndex, 0, static_cast<int>(e->Items.size()) - 1);
            return e->Items[idx];
        }
        return e->Text;
    }
    return fallback;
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

Vec2 UICanvas::CalculateAnchorPoint(UIAnchor anchor, float vpX, float vpY, float vpW, float vpH) noexcept {
    switch (anchor) {
        case UIAnchor::TopLeft:      return { vpX, vpY };
        case UIAnchor::TopCenter:    return { vpX + vpW * 0.5f, vpY };
        case UIAnchor::TopRight:     return { vpX + vpW, vpY };
        case UIAnchor::CenterLeft:   return { vpX, vpY + vpH * 0.5f };
        case UIAnchor::Center:       return { vpX + vpW * 0.5f, vpY + vpH * 0.5f };
        case UIAnchor::CenterRight:  return { vpX + vpW, vpY + vpH * 0.5f };
        case UIAnchor::BottomLeft:   return { vpX, vpY + vpH };
        case UIAnchor::BottomCenter: return { vpX + vpW * 0.5f, vpY + vpH };
        case UIAnchor::BottomRight:  return { vpX + vpW, vpY + vpH };
    }
    return { vpX, vpY };
}

Vec2 UICanvas::CalculateScreenPosition(const UIElement& element, float vpX, float vpY, float vpW, float vpH, float uiScale) const {
    const Vec2 anchorPoint = CalculateAnchorPoint(element.Anchor, vpX, vpY, vpW, vpH);
    const float s = std::max(0.05f, uiScale);
    const float w = element.Size.x * s;
    const float h = element.Size.y * s;
    const float screenX = anchorPoint.x + element.Position.x * s - (w * element.Pivot.x);
    const float screenY = anchorPoint.y + element.Position.y * s - (h * element.Pivot.y);
    return { screenX, screenY };
}

bool UICanvas::ProcessMouseInput(float mouseX, float mouseY, bool isClick,
                                 const std::function<void(const UIElement&)>& onClickEvent) {
    if (!Enabled) return false;
    bool consumed = false;
    for (auto& elem : m_Elements) {
        if (!elem.Visible || elem.Type != UIElementType::Button) continue;

        const Vec2 pos = CalculateScreenPosition(elem, m_LastVpX, m_LastVpY, m_LastVpW, m_LastVpH);
        elem.IsHovered = (mouseX >= pos.x && mouseX <= pos.x + elem.Size.x &&
                          mouseY >= pos.y && mouseY <= pos.y + elem.Size.y);
        if (elem.IsHovered && isClick) {
            elem.IsPressed = true;
            if (elem.OnClickCallback) elem.OnClickCallback();
            if (onClickEvent) onClickEvent(elem);
            consumed = true;
        }
    }
    return consumed;
}

void UICanvas::Render(float vpX, float vpY, float vpW, float vpH, ImDrawList* drawList,
                      const std::function<void(const UIElement&)>& onClickEvent,
                      float uiScale, bool interactive) {
    if (!Enabled || !drawList || vpW <= 0.0f || vpH <= 0.0f) return;

    const float s = std::max(0.05f, uiScale);
    m_LastVpX = vpX;
    m_LastVpY = vpY;
    m_LastVpW = vpW;
    m_LastVpH = vpH;

    const ImVec2 mousePos = ImGui::GetIO().MousePos;
    const bool isLMBClicked = interactive && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    const bool isLMBDown = interactive && ImGui::IsMouseDown(ImGuiMouseButton_Left);
    ImFont* uiFont = ImGui::GetFont();

    for (auto& elem : m_Elements) {
        if (!elem.Visible) continue;

        float alphaMultiplier = 1.0f;
        if (elem.MaxFadeDuration > 0.0f && elem.FadeTimer > 0.0f) {
            float fadeProgress = elem.FadeTimer / elem.MaxFadeDuration;
            alphaMultiplier = std::clamp(fadeProgress * 2.0f, 0.0f, 1.0f);
        }

        const Vec2 pos = CalculateScreenPosition(elem, vpX, vpY, vpW, vpH, s);
        const float elemW = elem.Size.x * s;
        const float elemH = elem.Size.y * s;
        const ImVec2 pMin = ImVec2(pos.x, pos.y);
        const ImVec2 pMax = ImVec2(pos.x + elemW, pos.y + elemH);
        const float rounding = elem.Rounding * s;
        const float borderW = elem.BorderWidth * s;

        ImU32 primaryCol = ImGui::ColorConvertFloat4ToU32(ImVec4(
            elem.Color.x, elem.Color.y, elem.Color.z, elem.Color.w * alphaMultiplier
        ));
        ImU32 secondaryCol = ImGui::ColorConvertFloat4ToU32(ImVec4(
            elem.SecondaryColor.x, elem.SecondaryColor.y, elem.SecondaryColor.z, elem.SecondaryColor.w * alphaMultiplier
        ));

        switch (elem.Type) {
            case UIElementType::Panel: {
                drawList->AddRectFilled(pMin, pMax, secondaryCol, rounding);
                if (borderW > 0.0f) {
                    drawList->AddRect(pMin, pMax, primaryCol, rounding, 0, borderW);
                }
                break;
            }

            case UIElementType::Text: {
                if (elem.Text.empty()) break;
                const float fontSz = std::max(7.0f, elem.FontSize * s);
                if (uiFont) {
                    if (elem.TextShadow) {
                        drawList->AddText(uiFont, fontSz, ImVec2(pMin.x + 1.5f * s, pMin.y + 1.5f * s),
                                          IM_COL32(0, 0, 0, static_cast<int>(200 * alphaMultiplier)), elem.Text.c_str());
                    }
                    drawList->AddText(uiFont, fontSz, pMin, primaryCol, elem.Text.c_str());
                } else {
                    if (elem.TextShadow) {
                        drawList->AddText(ImVec2(pMin.x + 1.5f, pMin.y + 1.5f),
                                          IM_COL32(0, 0, 0, static_cast<int>(200 * alphaMultiplier)), elem.Text.c_str());
                    }
                    drawList->AddText(pMin, primaryCol, elem.Text.c_str());
                }
                break;
            }

            case UIElementType::ProgressBar: {
                drawList->AddRectFilled(pMin, pMax, secondaryCol, rounding);

                const float curVal = interactive ? elem.DisplayValue : elem.Value;
                const float fillW = std::clamp(curVal, 0.0f, 1.0f) * elemW;
                if (fillW > 1.0f) {
                    ImVec2 fillMax = ImVec2(pMin.x + fillW, pMax.y);
                    drawList->AddRectFilled(pMin, fillMax, primaryCol, rounding);
                }

                if (borderW > 0.0f) {
                    drawList->AddRect(pMin, pMax, IM_COL32(255, 255, 255, static_cast<int>(90 * alphaMultiplier)), rounding, 0, borderW);
                }

                if (!elem.Text.empty() || elem.ShowPercentage) {
                    std::string label = elem.Text;
                    if (elem.ShowPercentage) {
                        int pct = static_cast<int>(std::round(std::clamp(curVal, 0.0f, 1.0f) * 100.0f));
                        label += (label.empty() ? "" : " ") + std::to_string(pct) + "%";
                    }
                    const float fontSz = std::max(7.0f, std::min(elem.FontSize, elem.Size.y * 0.72f) * s);
                    ImVec2 textSz = uiFont ? uiFont->CalcTextSizeA(fontSz, FLT_MAX, 0.0f, label.c_str())
                                           : ImGui::CalcTextSize(label.c_str());
                    ImVec2 textPos = ImVec2(pMin.x + (elemW - textSz.x) * 0.5f, pMin.y + (elemH - textSz.y) * 0.5f);
                    if (uiFont) {
                        drawList->AddText(uiFont, fontSz, ImVec2(textPos.x + 1.0f * s, textPos.y + 1.0f * s), IM_COL32(0, 0, 0, 220), label.c_str());
                        drawList->AddText(uiFont, fontSz, textPos, IM_COL32(255, 255, 255, static_cast<int>(255 * alphaMultiplier)), label.c_str());
                    } else {
                        drawList->AddText(ImVec2(textPos.x + 1.0f, textPos.y + 1.0f), IM_COL32(0, 0, 0, 220), label.c_str());
                        drawList->AddText(textPos, IM_COL32(255, 255, 255, static_cast<int>(255 * alphaMultiplier)), label.c_str());
                    }
                }
                break;
            }

            case UIElementType::Crosshair: {
                const float cx = pMin.x + elemW * 0.5f;
                const float cy = pMin.y + elemH * 0.5f;

                if (elem.CrossStyle == CrosshairStyle::Dot) {
                    drawList->AddCircleFilled(ImVec2(cx, cy), std::max(1.0f, elem.CrosshairThickness * 1.5f * s), primaryCol);
                } else if (elem.CrossStyle == CrosshairStyle::ClassicCross) {
                    const float gap = elem.CrosshairGap * s;
                    const float len = elem.CrosshairLength * s;
                    const float th = std::max(1.0f, elem.CrosshairThickness * s);
                    drawList->AddLine(ImVec2(cx, cy - gap), ImVec2(cx, cy - gap - len), primaryCol, th);
                    drawList->AddLine(ImVec2(cx, cy + gap), ImVec2(cx, cy + gap + len), primaryCol, th);
                    drawList->AddLine(ImVec2(cx - gap, cy), ImVec2(cx - gap - len, cy), primaryCol, th);
                    drawList->AddLine(ImVec2(cx + gap, cy), ImVec2(cx + gap + len, cy), primaryCol, th);
                    drawList->AddCircleFilled(ImVec2(cx, cy), std::max(1.0f, 1.2f * s), primaryCol);
                } else if (elem.CrossStyle == CrosshairStyle::TacticalCircle) {
                    drawList->AddCircle(ImVec2(cx, cy), elem.CrosshairLength * s, primaryCol, 24, std::max(1.0f, elem.CrosshairThickness * s));
                    drawList->AddCircleFilled(ImVec2(cx, cy), std::max(1.0f, 1.5f * s), primaryCol);
                }
                break;
            }

            case UIElementType::Button: {
                elem.IsHovered = interactive && (mousePos.x >= pMin.x && mousePos.x <= pMax.x && mousePos.y >= pMin.y && mousePos.y <= pMax.y);
                if (elem.IsHovered && isLMBClicked) {
                    elem.IsPressed = true;
                    if (elem.OnClickCallback) elem.OnClickCallback();
                    if (onClickEvent) onClickEvent(elem);
                }

                ImU32 btnBg = elem.IsHovered ? primaryCol : secondaryCol;
                drawList->AddRectFilled(pMin, pMax, btnBg, rounding);
                if (borderW > 0.0f) {
                    drawList->AddRect(pMin, pMax, primaryCol, rounding, 0, borderW);
                }

                if (!elem.Text.empty()) {
                    const float fontSz = std::max(7.0f, elem.FontSize * s);
                    ImVec2 textSz = uiFont ? uiFont->CalcTextSizeA(fontSz, FLT_MAX, 0.0f, elem.Text.c_str())
                                           : ImGui::CalcTextSize(elem.Text.c_str());
                    ImVec2 textPos = ImVec2(pMin.x + (elemW - textSz.x) * 0.5f, pMin.y + (elemH - textSz.y) * 0.5f);
                    ImU32 textCol = elem.IsHovered ? IM_COL32(15, 18, 24, 255) : IM_COL32(245, 245, 245, 255);
                    if (uiFont) drawList->AddText(uiFont, fontSz, textPos, textCol, elem.Text.c_str());
                    else drawList->AddText(textPos, textCol, elem.Text.c_str());
                }
                break;
            }

            case UIElementType::Toggle: {
                const bool hovered = interactive && (mousePos.x >= pMin.x && mousePos.x <= pMax.x && mousePos.y >= pMin.y && mousePos.y <= pMax.y);
                if (hovered && isLMBClicked) {
                    elem.ToggleState = !elem.ToggleState;
                    if (onClickEvent) onClickEvent(elem);
                }
                const float boxSz = std::min(elemH, 22.0f * s);
                const ImVec2 bMin(pMin.x, pMin.y + (elemH - boxSz) * 0.5f);
                const ImVec2 bMax(bMin.x + boxSz, bMin.y + boxSz);
                drawList->AddRectFilled(bMin, bMax, elem.ToggleState ? primaryCol : secondaryCol, std::max(2.0f, rounding * 0.6f));
                drawList->AddRect(bMin, bMax, primaryCol, std::max(2.0f, rounding * 0.6f), 0, std::max(1.0f, borderW));
                if (elem.ToggleState) {
                    const float pad = boxSz * 0.24f;
                    drawList->AddRectFilled(ImVec2(bMin.x + pad, bMin.y + pad), ImVec2(bMax.x - pad, bMax.y - pad), IM_COL32(14, 18, 24, 255), 2.0f);
                }
                if (!elem.Text.empty()) {
                    const float fontSz = std::max(7.0f, elem.FontSize * s);
                    ImVec2 tSz = uiFont ? uiFont->CalcTextSizeA(fontSz, FLT_MAX, 0.0f, elem.Text.c_str()) : ImGui::CalcTextSize(elem.Text.c_str());
                    ImVec2 tPos(bMax.x + 8.0f * s, pMin.y + (elemH - tSz.y) * 0.5f);
                    if (uiFont) drawList->AddText(uiFont, fontSz, tPos, IM_COL32(242, 245, 250, 255), elem.Text.c_str());
                    else drawList->AddText(tPos, IM_COL32(242, 245, 250, 255), elem.Text.c_str());
                }
                break;
            }

            case UIElementType::Slider: {
                const bool hovered = interactive && (mousePos.x >= pMin.x && mousePos.x <= pMax.x && mousePos.y >= pMin.y && mousePos.y <= pMax.y);
                if (hovered && isLMBDown && elemW > 2.0f) {
                    elem.Value = std::clamp((mousePos.x - pMin.x) / elemW, 0.0f, 1.0f);
                    elem.DisplayValue = elem.Value;
                }
                const float trackH = std::max(4.0f * s, elemH * 0.28f);
                const float ty = pMin.y + (elemH - trackH) * 0.5f;
                drawList->AddRectFilled(ImVec2(pMin.x, ty), ImVec2(pMax.x, ty + trackH), secondaryCol, trackH * 0.5f);
                const float fillX = pMin.x + std::clamp(elem.Value, 0.0f, 1.0f) * elemW;
                drawList->AddRectFilled(ImVec2(pMin.x, ty), ImVec2(fillX, ty + trackH), primaryCol, trackH * 0.5f);
                drawList->AddCircleFilled(ImVec2(fillX, ty + trackH * 0.5f), std::max(5.0f * s, trackH * 1.15f), IM_COL32(248, 250, 255, 255));
                break;
            }

            case UIElementType::Separator: {
                const float midY = pMin.y + elemH * 0.5f;
                drawList->AddLine(ImVec2(pMin.x, midY), ImVec2(pMax.x, midY), primaryCol, std::max(1.0f, borderW));
                break;
            }

            case UIElementType::ComboBox: {
                const bool hovered = interactive && (mousePos.x >= pMin.x && mousePos.x <= pMax.x && mousePos.y >= pMin.y && mousePos.y <= pMax.y);
                const bool isRMBClicked = interactive && ImGui::IsMouseClicked(ImGuiMouseButton_Right);
                if (hovered && !elem.Items.empty()) {
                    const int count = static_cast<int>(elem.Items.size());
                    if (isLMBClicked) {
                        elem.SelectedIndex = (elem.SelectedIndex + 1) % count;
                        if (elem.OnClickCallback) elem.OnClickCallback();
                        if (onClickEvent) onClickEvent(elem);
                    } else if (isRMBClicked) {
                        elem.SelectedIndex = (elem.SelectedIndex - 1 + count) % count;
                        if (elem.OnClickCallback) elem.OnClickCallback();
                        if (onClickEvent) onClickEvent(elem);
                    }
                }
                drawList->AddRectFilled(pMin, pMax, secondaryCol, rounding);
                drawList->AddRect(pMin, pMax, hovered ? IM_COL32(255, 255, 255, 210) : primaryCol, rounding, 0, std::max(1.0f, borderW));

                std::string label = elem.Text;
                if (!elem.Items.empty()) {
                    const int idx = std::clamp(elem.SelectedIndex, 0, static_cast<int>(elem.Items.size()) - 1);
                    elem.SelectedIndex = idx;
                    label = elem.Items[idx];
                }
                if (label.empty()) label = "Select...";
                const float fontSz = std::max(7.0f, elem.FontSize * s);
                const float padX = 10.0f * s;
                ImVec2 tSz = uiFont ? uiFont->CalcTextSizeA(fontSz, FLT_MAX, 0.0f, label.c_str())
                                    : ImGui::CalcTextSize(label.c_str());
                ImVec2 tPos(pMin.x + padX, pMin.y + (elemH - tSz.y) * 0.5f);
                drawList->PushClipRect(pMin, ImVec2(pMax.x - 22.0f * s, pMax.y), true);
                if (uiFont) drawList->AddText(uiFont, fontSz, tPos, IM_COL32(242, 245, 250, static_cast<int>(255 * alphaMultiplier)), label.c_str());
                else drawList->AddText(tPos, IM_COL32(242, 245, 250, static_cast<int>(255 * alphaMultiplier)), label.c_str());
                drawList->PopClipRect();

                // Dropdown chevron on right
                const float cx = pMax.x - 13.0f * s;
                const float cy = pMin.y + elemH * 0.5f;
                const float r = 4.2f * s;
                drawList->AddTriangleFilled(ImVec2(cx - r, cy - r * 0.45f), ImVec2(cx + r, cy - r * 0.45f), ImVec2(cx, cy + r * 0.65f), primaryCol);
                break;
            }

            case UIElementType::InputField: {
                const bool hovered = interactive && (mousePos.x >= pMin.x && mousePos.x <= pMax.x && mousePos.y >= pMin.y && mousePos.y <= pMax.y);
                if (isLMBClicked) {
                    if (hovered) {
                        m_FocusedInputName = elem.Name;
                    } else if (m_FocusedInputName == elem.Name) {
                        m_FocusedInputName.clear();
                    }
                }
                const bool focused = interactive && (m_FocusedInputName == elem.Name);
                if (focused && !elem.ReadOnly) {
                    ImGuiIO& io = ImGui::GetIO();
                    for (int ci = 0; ci < io.InputQueueCharacters.Size; ++ci) {
                        const unsigned int cp = static_cast<unsigned int>(io.InputQueueCharacters[ci]);
                        if (cp < 32u || cp == 127u) continue;
                        if (cp < 0x80u) {
                            elem.TextInput.push_back(static_cast<char>(cp));
                        } else if (cp < 0x800u) {
                            elem.TextInput.push_back(static_cast<char>(0xC0u | (cp >> 6)));
                            elem.TextInput.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
                        } else if (cp < 0x10000u) {
                            elem.TextInput.push_back(static_cast<char>(0xE0u | (cp >> 12)));
                            elem.TextInput.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
                            elem.TextInput.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
                        }
                    }
                    if (ImGui::IsKeyPressed(ImGuiKey_Backspace, true) && !elem.TextInput.empty()) {
                        while (!elem.TextInput.empty() && (static_cast<unsigned char>(elem.TextInput.back()) & 0xC0u) == 0x80u) {
                            elem.TextInput.pop_back();
                        }
                        if (!elem.TextInput.empty()) elem.TextInput.pop_back();
                    }
                    if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)) {
                        if (elem.OnClickCallback) elem.OnClickCallback();
                        if (onClickEvent) onClickEvent(elem);
                    }
                    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
                        m_FocusedInputName.clear();
                    }
                }

                drawList->AddRectFilled(pMin, pMax, secondaryCol, rounding);
                const ImU32 borderCol = focused ? IM_COL32(85, 200, 255, 255) : primaryCol;
                drawList->AddRect(pMin, pMax, borderCol, rounding, 0, std::max(1.0f, focused ? borderW + 0.8f * s : borderW));

                const bool isPlaceholder = elem.TextInput.empty();
                std::string shown;
                if (isPlaceholder) {
                    shown = elem.Text.empty() ? "Enter text..." : elem.Text;
                } else if (elem.PasswordMode) {
                    shown.assign(elem.TextInput.size(), '*');
                } else {
                    shown = elem.TextInput;
                }

                const float fontSz = std::max(7.0f, elem.FontSize * s);
                const float padX = 10.0f * s;
                ImVec2 tSz = uiFont ? uiFont->CalcTextSizeA(fontSz, FLT_MAX, 0.0f, shown.c_str())
                                    : ImGui::CalcTextSize(shown.c_str());
                ImVec2 tPos(pMin.x + padX, pMin.y + (elemH - tSz.y) * 0.5f);
                ImU32 txtCol = isPlaceholder
                    ? IM_COL32(150, 160, 178, static_cast<int>(190 * alphaMultiplier))
                    : IM_COL32(244, 247, 252, static_cast<int>(255 * alphaMultiplier));
                drawList->PushClipRect(ImVec2(pMin.x + 4.0f * s, pMin.y), ImVec2(pMax.x - 4.0f * s, pMax.y), true);
                if (uiFont) drawList->AddText(uiFont, fontSz, tPos, txtCol, shown.c_str());
                else drawList->AddText(tPos, txtCol, shown.c_str());

                if (focused && !elem.ReadOnly && std::fmod(static_cast<float>(ImGui::GetTime()), 1.0f) < 0.55f) {
                    const float caretX = isPlaceholder ? tPos.x : (tPos.x + tSz.x + 2.0f * s);
                    drawList->AddLine(ImVec2(caretX, pMin.y + 6.0f * s), ImVec2(caretX, pMax.y - 6.0f * s), IM_COL32(110, 215, 255, 240), std::max(1.2f, 1.5f * s));
                }
                drawList->PopClipRect();
                break;
            }

            case UIElementType::Image: {
                std::shared_ptr<Texture2D> tex = elem.TexturePath.empty() ? nullptr : Texture2D::GetOrLoad(elem.TexturePath, true);
                if (tex && tex->GetImGuiTextureHandle() != 0) {
                    drawList->AddImage(reinterpret_cast<ImTextureID>(tex->GetImGuiTextureHandle()),
                                       pMin, pMax, ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), primaryCol);
                } else {
                    drawList->AddRectFilled(pMin, pMax, secondaryCol, rounding);
                    if (borderW > 0.0f) {
                        drawList->AddRect(pMin, pMax, primaryCol, rounding, 0, borderW);
                    }
                    if (!interactive) {
                        drawList->AddLine(pMin, pMax, IM_COL32(255, 255, 255, 45), 1.0f);
                        drawList->AddLine(ImVec2(pMax.x, pMin.y), ImVec2(pMin.x, pMax.y), IM_COL32(255, 255, 255, 45), 1.0f);
                    }
                }
                break;
            }
            default:
                break;
        }
    }
}

bool UICanvas::Save(const std::string& path) {
    std::ofstream out(path);
    if (!out.is_open()) return false;

    out << "# HELA Engine UI Canvas v1.1\n";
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
        out << "  FONT_SIZE " << e.FontSize << "\n";
        out << "  TEXT_SHADOW " << (e.TextShadow ? 1 : 0) << "\n";
        out << "  SHOW_PCT " << (e.ShowPercentage ? 1 : 0) << "\n";
        out << "  TEXT " << e.Text << "\n";
        out << "  VALUE " << e.Value << "\n";
        out << "  TOGGLE_STATE " << (e.ToggleState ? 1 : 0) << "\n";
        out << "  CROSS_STYLE " << static_cast<int>(e.CrossStyle) << "\n";
        out << "  CROSS_PARAMS " << e.CrosshairGap << " " << e.CrosshairLength << " " << e.CrosshairThickness << "\n";
        if (!e.OnClickEvent.empty()) out << "  ON_CLICK " << e.OnClickEvent << "\n";
        if (!e.BindingSource.empty()) out << "  BINDING " << e.BindingSource << "\n";
        if (!e.TexturePath.empty()) out << "  TEXTURE_PATH " << e.TexturePath << "\n";
        if (!e.TextInput.empty()) out << "  TEXT_INPUT " << e.TextInput << "\n";
        if (e.PasswordMode) out << "  PASSWORD_MODE 1\n";
        if (e.ReadOnly) out << "  READ_ONLY 1\n";
        if (!e.Items.empty()) {
            out << "  SELECTED_INDEX " << e.SelectedIndex << "\n";
            for (const auto& item : e.Items) {
                out << "  ITEM " << item << "\n";
            }
        }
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
            std::string rest;
            std::getline(ss, rest);
            if (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
            if (!rest.empty() && rest.back() == '\r') rest.pop_back();
            if (!rest.empty()) Name = rest;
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
            if (token == "NAME") {
                std::string rest;
                std::getline(ss, rest);
                if (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
                if (!rest.empty() && rest.back() == '\r') rest.pop_back();
                currentElem.Name = rest;
            }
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
            else if (token == "FONT_SIZE") ss >> currentElem.FontSize;
            else if (token == "TEXT_SHADOW") { int v = 1; ss >> v; currentElem.TextShadow = (v != 0); }
            else if (token == "SHOW_PCT") { int v = 0; ss >> v; currentElem.ShowPercentage = (v != 0); }
            else if (token == "TEXT") {
                std::string rest;
                std::getline(ss, rest);
                if (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
                if (!rest.empty() && rest.back() == '\r') rest.pop_back();
                currentElem.Text = rest;
            }
            else if (token == "VALUE") { ss >> currentElem.Value; currentElem.DisplayValue = currentElem.Value; }
            else if (token == "TOGGLE_STATE") { int v = 0; ss >> v; currentElem.ToggleState = (v != 0); }
            else if (token == "CROSS_STYLE") { int s; ss >> s; currentElem.CrossStyle = static_cast<CrosshairStyle>(s); }
            else if (token == "CROSS_PARAMS") ss >> currentElem.CrosshairGap >> currentElem.CrosshairLength >> currentElem.CrosshairThickness;
            else if (token == "ON_CLICK") ss >> currentElem.OnClickEvent;
            else if (token == "BINDING") ss >> currentElem.BindingSource;
            else if (token == "TEXTURE_PATH") {
                std::string rest;
                std::getline(ss, rest);
                if (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
                if (!rest.empty() && rest.back() == '\r') rest.pop_back();
                currentElem.TexturePath = rest;
            }
            else if (token == "TEXT_INPUT") {
                std::string rest;
                std::getline(ss, rest);
                if (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
                if (!rest.empty() && rest.back() == '\r') rest.pop_back();
                currentElem.TextInput = rest;
            }
            else if (token == "PASSWORD_MODE") { int v = 0; ss >> v; currentElem.PasswordMode = (v != 0); }
            else if (token == "READ_ONLY") { int v = 0; ss >> v; currentElem.ReadOnly = (v != 0); }
            else if (token == "SELECTED_INDEX") { ss >> currentElem.SelectedIndex; }
            else if (token == "ITEM") {
                std::string rest;
                std::getline(ss, rest);
                if (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
                if (!rest.empty() && rest.back() == '\r') rest.pop_back();
                currentElem.Items.push_back(rest);
            }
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
