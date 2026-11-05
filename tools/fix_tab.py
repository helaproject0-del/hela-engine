with open('src/Editor/EditorLayer.cpp', 'r', encoding='utf-8') as f:
    c = f.read()

target = """            // =================================================================
            // TAB 1: UNREAL ENGINE 5 CONTENT BROWSER
            // =================================================================
            ImGuiTabItemFlags tab0Flags = (selectedTab == 0) ? ImGuiTabItemFlags_SetSelected : 0;
                        ImGuiTabItemFlags tab0Flags = (selectedTab == 0) ? ImGuiTabItemFlags_SetSelected : 0;
            if (ImGui::BeginTabItem(ICON_FA_FOLDER " Content Browser", nullptr, tab0Flags)) {
                DrawContentBrowser(scene, camera);
                ImGui::EndTabItem();
            }
            }"""

replacement = """            // =================================================================
            // TAB 1: UNREAL ENGINE 5 CONTENT BROWSER
            // =================================================================
            ImGuiTabItemFlags tab0Flags = (selectedTab == 0) ? ImGuiTabItemFlags_SetSelected : 0;
            if (ImGui::BeginTabItem(ICON_FA_FOLDER " Content Browser", nullptr, tab0Flags)) {
                DrawContentBrowser(scene, camera);
                ImGui::EndTabItem();
            }"""

c_norm = c.replace('\r\n', '\n')
target_norm = target.replace('\r\n', '\n')
replacement_norm = replacement.replace('\r\n', '\n')

if target_norm in c_norm:
    c_fixed = c_norm.replace(target_norm, replacement_norm)
    with open('src/Editor/EditorLayer.cpp', 'w', encoding='utf-8') as f:
        f.write(c_fixed)
    print('Successfully replaced target in EditorLayer.cpp')
else:
    print('Target not found in c_norm!')
