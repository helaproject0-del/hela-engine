#pragma once

#include <string>
#include <vector>
#include <memory>
#include <functional>
#include <algorithm>
#include <cmath>
#include "../Math/HelaMath.h"

struct ImDrawList;

namespace Hela {
// =============================================================================
// UI Anchor System (Resolution-Independent Positioning)
// =============================================================================
enum class UIAnchor {
    TopLeft,
    TopCenter,
    TopRight,
    CenterLeft,
    Center,
    CenterRight,
    BottomLeft,
    BottomCenter,
    BottomRight
};

enum class UIElementType {
    Panel,
    Text,
    ProgressBar,
    Crosshair,
    Button,
    Toggle,
    Slider,
    ComboBox,
    InputField,
    ColorPicker,
    Separator,
    MenuBar,
    MenuItem,
    DockSpace,
    Image
};

// =============================================================================
// Crosshair Styles
// =============================================================================
enum class CrosshairStyle {
    Dot,
    ClassicCross,
    TacticalCircle
};

// =============================================================================
// UI Theme - Professional Dark Theme (Compatible with Engine Branding)
// =============================================================================
struct UITheme {
    // Color palette (engine accent: Emerald / Cyber Gold / Dark Slate)
    // NOTE: inline so the header can be included from multiple translation units.
    inline static constexpr Vec4 BackgroundPrimary   = {0.06f, 0.07f, 0.10f, 1.0f};
    inline static constexpr Vec4 BackgroundSecondary = {0.0f, 0.0f, 0.0f, 0.85f};
    inline static constexpr Vec4 BackgroundTertiary  = {0.10f, 0.12f, 0.18f, 0.95f};
    inline static constexpr Vec4 AccentPrimary       = {0.25f, 0.75f, 0.95f, 1.0f};
    inline static constexpr Vec4 AccentSecondary     = {0.98f, 0.82f, 0.25f, 1.0f};
    inline static constexpr Vec4 TextPrimary         = {0.95f, 0.95f, 0.95f, 1.0f};
    inline static constexpr Vec4 TextSecondary       = {0.70f, 0.75f, 0.85f, 1.0f};
    inline static constexpr Vec4 TextMuted           = {0.50f, 0.55f, 0.65f, 1.0f};
    inline static constexpr Vec4 BorderDefault       = {0.30f, 0.35f, 0.45f, 1.0f};
    inline static constexpr Vec4 BorderActive        = {0.50f, 0.65f, 0.85f, 1.0f};
    inline static constexpr Vec4 SuccessGreen        = {0.18f, 0.85f, 0.38f, 1.0f};
    inline static constexpr Vec4 WarningAmber        = {0.95f, 0.75f, 0.15f, 1.0f};
    inline static constexpr Vec4 ErrorRed            = {0.85f, 0.25f, 0.30f, 1.0f};

    // Spacing & Dimensions
    static constexpr float DefaultSpacing = 8.0f;
    static constexpr float DefaultPadding = 12.0f;
    static constexpr float DefaultRounding = 6.0f;
    static constexpr float DefaultBorderWidth = 1.0f;

    // Font sizes
    static constexpr float FontSizeSmall = 12.0f;
    static constexpr float FontSizeNormal = 14.0f;
    static constexpr float FontSizeLarge = 18.0f;
    static constexpr float FontSizeXLarge = 24.0f;
};

// =============================================================================
// UIElement Definition
// =============================================================================
struct UIElement {
    std::string Name = "NewElement";
    UIElementType Type = UIElementType::Panel;
    UIAnchor Anchor = UIAnchor::Center;

    // Positioning & Dimensions
    Vec2 Position = {0.0f, 0.0f};  // Offset relative to Anchor point (in pixels)
    Vec2 Size = {120.0f, 32.0f};   // Width and Height in pixels
    Vec2 Pivot = {0.5f, 0.5f};     // Pivot normalized (0.0 to 1.0)
    bool Visible = true;

    // Styling & Appearance - themed by default but overridable
    Vec4 Color = {1.0f, 1.0f, 1.0f, 1.0f};          // Primary tint / text color / fill color
    Vec4 SecondaryColor = {0.12f, 0.14f, 0.18f, 0.85f}; // Background / border color
    float Rounding = UITheme::DefaultRounding;
    float BorderWidth = UITheme::DefaultBorderWidth;

    // Image properties
    std::string TexturePath = "";

    // Text Properties
    std::string Text = "";
    float FontSize = UITheme::FontSizeNormal;
    bool TextShadow = true;

    // Progress Bar Properties
    float Value = 1.0f;       // Current progress (0.0 to 1.0)
    float DisplayValue = 1.0f;// Smoothly interpolated value for animations
    bool ShowPercentage = false;

    // Crosshair Properties
    CrosshairStyle CrossStyle = CrosshairStyle::ClassicCross;
    float CrosshairGap = 4.0f;
    float CrosshairLength = 8.0f;
    float CrosshairThickness = 1.5f;

    // Button & Interactivity
    bool IsHovered = false;
    bool IsPressed = false;
    std::string OnClickEvent = "";
    std::function<void()> OnClickCallback = nullptr;

    // Toggle properties
    bool ToggleState = false;
    bool ToggleMode = false;

    // Slider properties
    float MinValue = 0.0f;
    float MaxValue = 1.0f;
    float DragSpeed = 0.01f;

    // ComboBox properties
    std::vector<std::string> Items;
    int SelectedIndex = 0;

    // InputField properties
    std::string TextInput = "";
    bool PasswordMode = false;
    bool ReadOnly = false;

    // ColorPicker properties
    Vec4 SelectedColor = {1.0f, 1.0f, 1.0f, 1.0f};

    // Notification / Timed Fade
    float FadeTimer = 0.0f;
    float MaxFadeDuration = 0.0f;

    // Optional UMG-style Property Binding ("", "PlayerHealth", "PlayerStamina", "PlayerSpeed", "FPS")
    std::string BindingSource = "";

    // Dock/Layout properties
    bool IsPinned = false;
    bool IsCollapsed = false;
};

// =============================================================================
// UICanvas
// Root container and orchestrator for in-game HUD widgets / Editor UI
// =============================================================================
class UICanvas {
public:
    std::string Name = "GameHUD";
    std::string FilePath = "";
    bool Enabled = true;

    UICanvas() = default;
    explicit UICanvas(const std::string& name) : Name(name) {}

    // Element Management
    UIElement& AddElement(const std::string& name, UIElementType type, UIAnchor anchor = UIAnchor::Center);
    void RemoveElement(const std::string& name);
    UIElement* FindElement(const std::string& name);
    [[nodiscard]] const UIElement* FindElement(const std::string& name) const;
    [[nodiscard]] std::vector<UIElement>& GetElements() noexcept { return m_Elements; }
    [[nodiscard]] const std::vector<UIElement>& GetElements() const noexcept { return m_Elements; }
    void Clear() { m_Elements.clear(); }

    // Dynamic Scripting / Runtime Controls
    void SetElementVisible(const std::string& name, bool visible);
    void SetElementText(const std::string& name, const std::string& text);
    void SetElementInputText(const std::string& name, const std::string& text);
    void SetElementValue(const std::string& name, float value);
    void SetElementColor(const std::string& name, const Vec4& color);
    void SetElementTexture(const std::string& name, const std::string& texturePath);
    void ShowNotification(const std::string& name, const std::string& text, float duration);
    [[nodiscard]] float GetElementValue(const std::string& name, float fallback = 0.0f) const;
    [[nodiscard]] bool GetElementToggle(const std::string& name, bool fallback = false) const;
    [[nodiscard]] std::string GetElementText(const std::string& name, const std::string& fallback = "") const;
    [[nodiscard]] bool HasFocusedInput() const noexcept { return !m_FocusedInputName.empty(); }

    // Update & Rendering Pass
    void Update(float deltaTime);
    void SetViewportBounds(float vpX, float vpY, float vpW, float vpH) noexcept {
        m_LastVpX = vpX; m_LastVpY = vpY; m_LastVpW = vpW; m_LastVpH = vpH;
    }
    void Render(float vpX, float vpY, float vpW, float vpH, ImDrawList* drawList,
                const std::function<void(const UIElement&)>& onClickEvent = {},
                float uiScale = 1.0f, bool interactive = true);
    bool ProcessMouseInput(float mouseX, float mouseY, bool isClick,
                           const std::function<void(const UIElement&)>& onClickEvent = {});

    [[nodiscard]] static Vec2 CalculateAnchorPoint(UIAnchor anchor, float vpX, float vpY, float vpW, float vpH) noexcept;
    [[nodiscard]] Vec2 CalculateScreenPosition(const UIElement& element, float vpX, float vpY, float vpW, float vpH, float uiScale = 1.0f) const;

    // Serialization (.hela_ui)
    bool Save(const std::string& path);
    bool Load(const std::string& path);

    // === Preset HUD Templates ===
    static UICanvas CreateStandardActionRPGHUD();
    static UICanvas CreateMinimalTacticalHUD();

private:
    std::vector<UIElement> m_Elements;
    std::string m_FocusedInputName;
    float m_LastVpX = 0.0f;
    float m_LastVpY = 0.0f;
    float m_LastVpW = 1280.0f;
    float m_LastVpH = 720.0f;
};

} // namespace Hela