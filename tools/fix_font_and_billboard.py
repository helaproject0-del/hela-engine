import sys

with open('src/Editor/EditorLayer.cpp', 'r', encoding='utf-8') as f:
    c = f.read()

# 1. Fix FontAwesome merge target
old_font_code = """    const char* regularPath = "assets/fonts/segoeui.ttf";
    if (!std::filesystem::exists(regularPath)) {
        regularPath = "C:\\\\Windows\\\\Fonts\\\\segoeui.ttf";
    }
    if (std::filesystem::exists(regularPath)) {
        m_FontRegular = io.Fonts->AddFontFromFileTTF(regularPath, 15.0f, &fontConfig, io.Fonts->GetGlyphRangesDefault());
    }

    const char* boldPath = "assets/fonts/segoeuib.ttf";
    if (!std::filesystem::exists(boldPath)) {
        boldPath = "C:\\\\Windows\\\\Fonts\\\\segoeuib.ttf";
    }
    if (std::filesystem::exists(boldPath)) {
        m_FontBold = io.Fonts->AddFontFromFileTTF(boldPath, 15.0f, &fontConfig, io.Fonts->GetGlyphRangesDefault());
        m_FontHeader = io.Fonts->AddFontFromFileTTF(boldPath, 17.5f, &fontConfig, io.Fonts->GetGlyphRangesDefault());
    }

    if (std::filesystem::exists("C:\\\\Windows\\\\Fonts\\\\consola.ttf")) {
        m_FontMono = io.Fonts->AddFontFromFileTTF("C:\\\\Windows\\\\Fonts\\\\consola.ttf", 13.5f, &fontConfig, io.Fonts->GetGlyphRangesDefault());
    }

    if (!m_FontRegular) {
        m_FontRegular = io.Fonts->AddFontDefault();
    }
    if (!m_FontBold) m_FontBold = m_FontRegular;
    if (!m_FontHeader) m_FontHeader = m_FontBold;
    if (!m_FontMono) m_FontMono = m_FontRegular;

    // Merge FontAwesome 5 Solid Icons directly into ImGui font atlas
    const char* faPath = "assets/fonts/fa-solid-900.ttf";
    if (std::filesystem::exists(faPath)) {
        static const ImWchar fa_ranges[] = { 0xf000, 0xf900, 0 };
        ImFontConfig faConfig;
        faConfig.MergeMode = true;
        faConfig.PixelSnapH = true;
        faConfig.OversampleH = 2;
        faConfig.OversampleV = 2;
        faConfig.GlyphMinAdvanceX = 14.0f;
        io.Fonts->AddFontFromFileTTF(faPath, 13.5f, &faConfig, fa_ranges);
        std::cout << "[EditorLayer] FontAwesome 5 Solid icons merged into ImGui font atlas!" << std::endl;
    }

    io.FontDefault = m_FontRegular;"""

new_font_code = """    // FontAwesome 5 Solid Icon Config
    const char* faPath = "assets/fonts/fa-solid-900.ttf";
    static const ImWchar fa_ranges[] = { 0xf000, 0xf900, 0 };
    ImFontConfig faConfig;
    faConfig.MergeMode = true;
    faConfig.PixelSnapH = true;
    faConfig.OversampleH = 2;
    faConfig.OversampleV = 2;
    faConfig.GlyphMinAdvanceX = 14.0f;

    const char* regularPath = "assets/fonts/segoeui.ttf";
    if (!std::filesystem::exists(regularPath)) {
        regularPath = "C:\\\\Windows\\\\Fonts\\\\segoeui.ttf";
    }
    if (std::filesystem::exists(regularPath)) {
        m_FontRegular = io.Fonts->AddFontFromFileTTF(regularPath, 15.0f, &fontConfig, io.Fonts->GetGlyphRangesDefault());
    } else {
        m_FontRegular = io.Fonts->AddFontDefault();
    }
    // Merge FontAwesome icons directly into m_FontRegular so the entire editor UI has icons!
    if (std::filesystem::exists(faPath)) {
        io.Fonts->AddFontFromFileTTF(faPath, 13.5f, &faConfig, fa_ranges);
    }

    const char* boldPath = "assets/fonts/segoeuib.ttf";
    if (!std::filesystem::exists(boldPath)) {
        boldPath = "C:\\\\Windows\\\\Fonts\\\\segoeuib.ttf";
    }
    if (std::filesystem::exists(boldPath)) {
        m_FontBold = io.Fonts->AddFontFromFileTTF(boldPath, 15.0f, &fontConfig, io.Fonts->GetGlyphRangesDefault());
        if (std::filesystem::exists(faPath)) {
            io.Fonts->AddFontFromFileTTF(faPath, 13.5f, &faConfig, fa_ranges);
        }
        m_FontHeader = io.Fonts->AddFontFromFileTTF(boldPath, 17.5f, &fontConfig, io.Fonts->GetGlyphRangesDefault());
        if (std::filesystem::exists(faPath)) {
            io.Fonts->AddFontFromFileTTF(faPath, 15.5f, &faConfig, fa_ranges);
        }
    } else {
        m_FontBold = m_FontRegular;
        m_FontHeader = m_FontRegular;
    }

    if (std::filesystem::exists("C:\\\\Windows\\\\Fonts\\\\consola.ttf")) {
        m_FontMono = io.Fonts->AddFontFromFileTTF("C:\\\\Windows\\\\Fonts\\\\consola.ttf", 13.5f, &fontConfig, io.Fonts->GetGlyphRangesDefault());
        if (std::filesystem::exists(faPath)) {
            io.Fonts->AddFontFromFileTTF(faPath, 13.5f, &faConfig, fa_ranges);
        }
    } else {
        m_FontMono = m_FontRegular;
    }

    io.FontDefault = m_FontRegular;"""

# 2. Upgrade DrawViewportActorBillboards with crisp vector rendering so no '?' mark can EVER appear
old_billboard_draw = """        // 4. Centered FontAwesome Icon Glyph
        ImVec2 icoSize = ImGui::CalcTextSize(iconStr);
        ImVec2 icoPos(screenPos.x - icoSize.x * 0.5f, screenPos.y - icoSize.y * 0.5f);
        drawList->AddText(icoPos, iconCol, iconStr);"""

new_billboard_draw = """        // 4. Centered Unreal Engine 5 Crisp Vector Glyph & Font Icon
        if (isPointLight) {
            // Crisp vector lightbulb: bulb sphere + filament core + base + rays
            drawList->AddCircleFilled(ImVec2(screenPos.x, screenPos.y - 1.8f), 4.6f, iconCol);
            drawList->AddCircleFilled(ImVec2(screenPos.x, screenPos.y - 1.8f), 2.2f, IM_COL32(255, 255, 255, 255));
            drawList->AddRectFilled(ImVec2(screenPos.x - 2.2f, screenPos.y + 2.8f), ImVec2(screenPos.x + 2.2f, screenPos.y + 5.5f), iconCol, 1.0f);
            drawList->AddRectFilled(ImVec2(screenPos.x - 1.2f, screenPos.y + 5.5f), ImVec2(screenPos.x + 1.2f, screenPos.y + 7.0f), IM_COL32(180, 190, 205, 255), 0.5f);
            for (int a = 0; a < 6; ++a) {
                float angle = a * (3.14159265f / 3.0f);
                float cosA = std::cos(angle);
                float sinA = std::sin(angle);
                ImVec2 r0(screenPos.x + cosA * 7.5f, screenPos.y - 1.8f + sinA * 7.5f);
                ImVec2 r1(screenPos.x + cosA * 10.5f, screenPos.y - 1.8f + sinA * 10.5f);
                drawList->AddLine(r0, r1, iconCol, 1.5f);
            }
        } else if (isCamera) {
            // Cinema Camera vector icon
            drawList->AddRectFilled(ImVec2(screenPos.x - 6.0f, screenPos.y - 3.5f), ImVec2(screenPos.x + 2.0f, screenPos.y + 4.0f), iconCol, 1.5f);
            drawList->AddTriangleFilled(ImVec2(screenPos.x + 2.0f, screenPos.y - 1.0f), ImVec2(screenPos.x + 6.5f, screenPos.y - 4.5f), ImVec2(screenPos.x + 6.5f, screenPos.y + 3.5f), iconCol);
            drawList->AddCircleFilled(ImVec2(screenPos.x - 4.0f, screenPos.y - 5.5f), 2.2f, iconCol);
            drawList->AddCircleFilled(ImVec2(screenPos.x + 0.0f, screenPos.y - 5.5f), 2.2f, iconCol);
        } else if (isAudio) {
            // Speaker vector icon
            drawList->AddRectFilled(ImVec2(screenPos.x - 5.5f, screenPos.y - 3.0f), ImVec2(screenPos.x - 2.0f, screenPos.y + 3.0f), iconCol, 1.0f);
            drawList->AddTriangleFilled(ImVec2(screenPos.x - 2.0f, screenPos.y - 3.0f), ImVec2(screenPos.x + 2.5f, screenPos.y - 6.0f), ImVec2(screenPos.x + 2.5f, screenPos.y + 6.0f), iconCol);
            drawList->AddCircle(ImVec2(screenPos.x - 1.5f, screenPos.y), 5.5f, iconCol, 12, 1.3f);
        } else if (isSpawn) {
            // Crosshair vector icon
            drawList->AddCircle(screenPos, 4.5f, iconCol, 20, 1.4f);
            drawList->AddLine(ImVec2(screenPos.x - 7.5f, screenPos.y), ImVec2(screenPos.x + 7.5f, screenPos.y), iconCol, 1.4f);
            drawList->AddLine(ImVec2(screenPos.x, screenPos.y - 7.5f), ImVec2(screenPos.x, screenPos.y + 7.5f), iconCol, 1.4f);
        } else {
            // 3D Cube vector icon
            drawList->AddRect(ImVec2(screenPos.x - 4.5f, screenPos.y - 4.5f), ImVec2(screenPos.x + 4.5f, screenPos.y + 4.5f), iconCol, 1.0f, 0, 1.3f);
            drawList->AddLine(ImVec2(screenPos.x - 4.5f, screenPos.y - 4.5f), ImVec2(screenPos.x + 4.5f, screenPos.y + 4.5f), iconCol, 1.0f);
        }"""

c_norm = c.replace('\r\n', '\n')
old_font_norm = old_font_code.replace('\r\n', '\n')
new_font_norm = new_font_code.replace('\r\n', '\n')
old_billboard_norm = old_billboard_draw.replace('\r\n', '\n')
new_billboard_norm = new_billboard_draw.replace('\r\n', '\n')

if old_font_norm in c_norm:
    c_norm = c_norm.replace(old_font_norm, new_font_norm)
    print("Font merge updated for m_FontRegular, m_FontBold, m_FontHeader!")
else:
    print("WARN: old_font_norm not found!")

if old_billboard_norm in c_norm:
    c_norm = c_norm.replace(old_billboard_norm, new_billboard_norm)
    print("DrawViewportActorBillboards updated with vector icons!")
else:
    print("WARN: old_billboard_norm not found!")

with open('src/Editor/EditorLayer.cpp', 'w', encoding='utf-8') as f:
    f.write(c_norm)

print("Saved updated src/Editor/EditorLayer.cpp")
