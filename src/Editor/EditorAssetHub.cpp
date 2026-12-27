#include "EditorLayer.h"
#include "../Scene/Scene.h"
#include "../Renderer/Renderer.h"
#include "../Audio/AudioEngine.h"
#include "../Asset/AssetHub.h"
#include <imgui.h>
#include <imgui_internal.h>
#include <iostream>
#include <filesystem>

namespace Hela {

void EditorLayer::DrawAssetHubWindow(Scene* scene, Camera3D& camera, AudioEngine* audio, float deltaTime) {
    if (!m_ShowAssetHubWindow) return;
    if (!m_AssetHub) return;

    m_AssetHub->Update(deltaTime);

    ImGui::SetNextWindowSize(ImVec2(1100.0f, 700.0f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(ICON_FA_STORE " HELA Multi-Provider Asset Hub & Marketplace (F2)###AssetHubWindow", &m_ShowAssetHubWindow, ImGuiWindowFlags_None)) {
        ImGui::End();
        return;
    }

    Vec3 spawnPos = camera.GetPosition() + camera.GetFront() * 3.5f;
    if (spawnPos.y < 0.2f) spawnPos.y = 0.5f;

    Entity selectedEnt = (scene && m_SelectedEntityID != 0) ? scene->GetEntity(m_SelectedEntityID) : Entity();
    bool hasSelected = selectedEnt.IsValid();

    // =========================================================================
    // 1. TOP HEADER & PROVIDER SELECTOR TABS
    // =========================================================================
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.11f, 0.12f, 0.15f, 0.95f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
    ImGui::BeginChild("AssetHubHeader", ImVec2(0, 48.0f), true, ImGuiWindowFlags_NoScrollbar);

    int activeProvider = static_cast<int>(m_AssetHub->GetActiveTab());
    auto providerBtn = [&](int idx, const char* label, const ImVec4& activeCol) {
        bool isAct = (activeProvider == idx);
        if (isAct) {
            ImGui::PushStyleColor(ImGuiCol_Button, activeCol);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(activeCol.x * 1.15f, activeCol.y * 1.15f, activeCol.z * 1.15f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.20f, 0.23f, 0.85f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.25f, 0.27f, 0.32f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.78f, 0.82f, 0.88f, 1.0f));
        }
        if (ImGui::Button(label, ImVec2(0, 30.0f))) {
            m_AssetHub->SetActiveTab(static_cast<AssetHub::ActiveTab>(idx));
            m_AssetHub->GetSelectedCategoryIndex() = 0;
        }
        ImGui::PopStyleColor(3);
        ImGui::SameLine();
    };

    providerBtn(0, " " ICON_FA_STORE " Poly Haven ", ImVec4(0.15f, 0.50f, 0.85f, 1.0f));
    providerBtn(1, " " ICON_FA_PALETTE " AmbientCG ", ImVec4(0.85f, 0.45f, 0.15f, 1.0f));
    providerBtn(2, " " ICON_FA_CUBES " Sketchfab ", ImVec4(0.10f, 0.65f, 0.85f, 1.0f));
    providerBtn(5, " " ICON_FA_CUBE " Epic Fab ", ImVec4(0.85f, 0.25f, 0.85f, 1.0f));
    providerBtn(6, " " ICON_FA_BOX " Objaverse 3D ", ImVec4(0.20f, 0.75f, 0.90f, 1.0f));
    providerBtn(7, " " ICON_FA_MAGIC " 3DGS Reality Hub ", ImVec4(0.95f, 0.80f, 0.20f, 1.0f));
    providerBtn(3, " " ICON_FA_MUSIC " Freesound ", ImVec4(0.60f, 0.25f, 0.75f, 1.0f));

    // Right side: Active Actor Pill
    float rightW = 260.0f * ImGui::GetIO().FontGlobalScale;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 8.0f, ImGui::GetWindowWidth() - rightW - 16.0f));
    if (hasSelected) {
        ImGui::TextColored(ImVec4(0.35f, 0.90f, 0.55f, 1.0f), "Actor: %s (#%u)", selectedEnt.GetTag().Tag.c_str(), selectedEnt.GetID());
    } else {
        ImGui::TextDisabled("No Actor Selected");
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    // Status Message Banner
    if (!m_AssetHub->GetStatusMessage().empty()) {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.40f, 0.95f, 0.60f, 1.0f), "  â— %s", m_AssetHub->GetStatusMessage().c_str());
    }

    ImGui::Spacing();

    // Search and Category Bar
    ImGui::SetNextItemWidth(260.0f);
    ImGui::InputTextWithHint("##HubSearchGlobal", "Search assets (name, tag, category)...", m_AssetHub->GetSearchFilter(), 64);
    ImGui::SameLine();
    if (ImGui::SmallButton(" Clear ")) {
        m_AssetHub->GetSearchFilter()[0] = '\0';
    }
    ImGui::SameLine();
    ImGui::TextDisabled("|");
    ImGui::SameLine();

    std::string filterLower = m_AssetHub->GetSearchFilter();
    std::transform(filterLower.begin(), filterLower.end(), filterLower.begin(), ::tolower);

    // =========================================================================
    // PROVIDER 0: POLY HAVEN (500+ CC0 3D Models)
    // =========================================================================
    if (activeProvider == 0) {
        if (m_PolyHaven) {
            const char* phCats[] = { "All", "Furniture", "Props", "Lighting", "Industrial", "Containers", "Nature" };
            int& cat = m_PolyHaven->GetSelectedCategory();
            for (int i = 0; i < 7; ++i) {
                bool active = (cat == i);
                if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.45f, 0.88f, 1.0f));
                else ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.071f, 0.102f, 0.157f, 0.85f));
                if (ImGui::SmallButton(phCats[i])) {
                    cat = i;
                }
                ImGui::PopStyleColor();
                ImGui::SameLine();
            }

            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.52f, 0.38f, 0.95f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.65f, 0.48f, 1.0f));
            if (ImGui::SmallButton(" Import Any 3D Model (.fbx, .obj, .gltf, .glb) ")) {
                m_ShowImportModelModal = true;
            }
            ImGui::PopStyleColor(2);

            ImGui::NewLine();
            ImGui::Separator();

            // Card grid
            ImGui::BeginChild("PHCardsScroll", ImVec2(0, 0), false);
            std::vector<PolyHavenAsset*> visiblePH;
            for (auto& asset : const_cast<std::vector<PolyHavenAsset>&>(m_PolyHaven->GetCatalog())) {
                if (cat != 0 && static_cast<int>(asset.Category) != cat) continue;
                if (!filterLower.empty()) {
                    std::string nameLower = asset.Name;
                    std::transform(nameLower.begin(), nameLower.end(), nameLower.begin(), ::tolower);
                    std::string idLower = asset.ID;
                    std::transform(idLower.begin(), idLower.end(), idLower.begin(), ::tolower);
                    if (nameLower.find(filterLower) == std::string::npos && idLower.find(filterLower) == std::string::npos) {
                        continue;
                    }
                }
                visiblePH.push_back(&asset);
            }

            float availW = ImGui::GetContentRegionAvail().x;
            float cardW = 185.0f;
            float cardH = 250.0f;
            float spacingX = ImGui::GetStyle().ItemSpacing.x;
            float spacingY = ImGui::GetStyle().ItemSpacing.y;
            int numCols = std::max(1, static_cast<int>((availW + spacingX) / (cardW + spacingX)));
            int totalItems = static_cast<int>(visiblePH.size());
            int totalRows = (totalItems + numCols - 1) / numCols;
            float rowHeight = cardH + spacingY;

            int imagesLoadedThisFrame = 0;
            ImGuiListClipper clipper;
            clipper.Begin(totalRows, rowHeight);
            while (clipper.Step()) {
                for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                    for (int col = 0; col < numCols; ++col) {
                        int idx = row * numCols + col;
                        if (idx >= totalItems) break;
                        if (col > 0) ImGui::SameLine();

                        PolyHavenAsset* asset = visiblePH[idx];
                        ImGui::PushID(asset->ID.c_str());
                        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.114f, 0.125f, 0.149f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.190f, 0.210f, 0.250f, 0.85f));
                        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
                        ImGui::BeginChild("phcard", ImVec2(cardW, cardH), true, ImGuiWindowFlags_NoScrollbar);

                        if (!asset->ThumbnailTexture) {
                            std::string thumbLocal = "assets/models/polyhaven/thumbs/" + asset->ID + ".png";
                            if (!asset->LocalThumbChecked) {
                                asset->LocalThumbExists = std::filesystem::exists(thumbLocal);
                                asset->LocalThumbChecked = true;
                            }
                            if (asset->LocalThumbExists) {
                                if (imagesLoadedThisFrame < 2) {
                                    asset->ThumbnailTexture = Texture2D::GetOrLoad(thumbLocal);
                                    if (asset->ThumbnailTexture) imagesLoadedThisFrame++;
                                }
                            } else if (!asset->IsThumbnailLoading) {
                                m_PolyHaven->LoadThumbnailAsync(*asset);
                            }
                        }

                        float boxW = cardW - 16.0f;
                        float boxH = 120.0f;
                        ImVec2 p0 = ImGui::GetCursorScreenPos();
                        ImVec2 p1 = ImVec2(p0.x + boxW, p0.y + boxH);
                        ImDrawList* drawList = ImGui::GetWindowDrawList();

                        if (asset->ThumbnailTexture && asset->ThumbnailTexture->GetOrCreateImGuiTextureHandle() != 0) {
                            int tw = asset->ThumbnailTexture->GetWidth();
                            int th = asset->ThumbnailTexture->GetHeight();
                            if (tw <= 0) tw = 1;
                            if (th <= 0) th = 1;
                            float scale = std::min(boxW / static_cast<float>(tw), boxH / static_cast<float>(th));
                            float dW = std::round(tw * scale);
                            float dH = std::round(th * scale);
                            float padX = (boxW - dW) * 0.5f;
                            float padY = (boxH - dH) * 0.5f;

                            drawList->AddRectFilled(p0, p1, IM_COL32(18, 20, 25, 255), 4.0f);
                            drawList->AddImage((ImTextureID)asset->ThumbnailTexture->GetOrCreateImGuiTextureHandle(),
                                               ImVec2(p0.x + padX, p0.y + padY),
                                               ImVec2(p0.x + padX + dW, p0.y + padY + dH));
                        } else {
                            drawList->AddRectFilled(p0, p1, IM_COL32(18, 20, 25, 255), 4.0f);
                            const char* msg = asset->IsThumbnailLoading ? "  Loading..." : "  Preview";
                            drawList->AddText(ImVec2(p0.x + boxW * 0.28f, p0.y + boxH * 0.42f), IM_COL32(140, 155, 180, 200), msg);
                        }
                        ImGui::InvisibleButton(("##ph_hub_card_" + asset->ID).c_str(), ImVec2(boxW, boxH));
                        if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID)) {
                            ImGui::SetDragDropPayload("POLYHAVEN_ASSET_ID", asset->ID.c_str(), asset->ID.size() + 1);
                            ImGui::Text("Spawn in Viewport: %s", asset->Name.c_str());
                            ImGui::EndDragDropSource();
                        }
                        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && scene && !asset->IsDownloading) {
                            if (asset->IsDownloaded) {
                                Entity spawned = m_PolyHaven->InstantiateInScene(*asset, *scene, spawnPos);
                                if (spawned.IsValid()) {
                                    SetSelectedEntityID(spawned.GetID());
                                    AddLog("OK", "Spawned Poly Haven PBR model: " + asset->Name, ImVec4(0.3f, 0.95f, 0.4f, 1.0f));
                                    ShowStatusMessage("Added from Poly Haven: " + asset->Name);
                                }
                            } else {
                                std::string assetName = asset->Name;
                                m_PolyHaven->DownloadAndInstantiateAsset(*asset, *scene, spawnPos, [this, assetName](bool success, Entity spawned) {
                                    if (spawned.IsValid()) SetSelectedEntityID(spawned.GetID());
                                    AddLog(success ? "OK" : "INFO", (success ? "Downloaded & Added Poly Haven PBR model: " : "Spawned Poly Haven Actor: ") + assetName,
                                           success ? ImVec4(0.3f, 0.95f, 0.4f, 1.0f) : ImVec4(0.95f, 0.85f, 0.35f, 1.0f));
                                    ShowStatusMessage("Added from Poly Haven: " + assetName);
                                });
                            }
                        }

                        ImGui::Spacing();
                        std::string shortName = asset->Name;
                        if (shortName.length() > 20) shortName = shortName.substr(0, 18) + "..";
                        ImGui::TextColored(ImVec4(0.92f, 0.95f, 1.0f, 1.0f), "%s %s", asset->Icon.c_str(), shortName.c_str());
                        ImGui::TextDisabled("%s | CC0", asset->CategoryStr.c_str());
                        ImGui::Spacing();

                        if (asset->IsDownloading) {
                            ImGui::Button("... Downloading...", ImVec2(-1, 24.0f));
                        } else {
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.043f, 0.290f, 0.400f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.071f, 0.431f, 0.561f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
                            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                            if (ImGui::Button(asset->IsDownloaded ? "Spawn in Scene" : "Download & Add", ImVec2(-1, 24.0f))) {
                                if (scene) {
                                    if (asset->IsDownloaded) {
                                        Entity spawned = m_PolyHaven->InstantiateInScene(*asset, *scene, spawnPos);
                                        if (spawned.IsValid()) {
                                            SetSelectedEntityID(spawned.GetID());
                                            AddLog("OK", "Spawned Poly Haven PBR model: " + asset->Name, ImVec4(0.3f, 0.95f, 0.4f, 1.0f));
                                            ShowStatusMessage("Added from Poly Haven: " + asset->Name);
                                        }
                                    } else {
                                        std::string assetName = asset->Name;
                                        m_PolyHaven->DownloadAndInstantiateAsset(*asset, *scene, spawnPos, [this, assetName](bool success, Entity spawned) {
                                            if (spawned.IsValid()) SetSelectedEntityID(spawned.GetID());
                                            if (success) {
                                                AddLog("OK", "Downloaded & Added Poly Haven PBR model: " + assetName, ImVec4(0.3f, 0.95f, 0.4f, 1.0f));
                                                ShowStatusMessage("Added from Poly Haven: " + assetName);
                                            } else {
                                                AddLog("INFO", "Spawned Poly Haven Actor: " + assetName, ImVec4(0.95f, 0.85f, 0.35f, 1.0f));
                                                ShowStatusMessage("Added from Poly Haven: " + assetName);
                                            }
                                        });
                                    }
                                }
                            }
                            ImGui::PopStyleVar();
                            ImGui::PopStyleColor(3);

                            std::string gltfFile = "assets/models/polyhaven/" + asset->ID + "/" + asset->ID + "_1k.gltf";
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.44f, 0.22f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.55f, 0.28f, 1.0f));
                            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                            if (ImGui::Button((std::string(ICON_FA_TREE " Paint Foliage##") + asset->ID).c_str(), ImVec2(-1, 22.0f))) {
                                m_FoliageCustomMeshPath = gltfFile;
                                m_FoliageCustomMeshName = asset->Name;
                                m_FoliageUseCustomMesh = true;
                                m_EditorMode = 2;
                                m_FoliagePaintMode = true;
                                ShowStatusMessage("Selected '" + asset->Name + "' for Foliage Painting! Drag on ground to paint.");
                            }
                            ImGui::PopStyleVar();
                            ImGui::PopStyleColor(2);
                        }

                        ImGui::EndChild();
                        ImGui::PopStyleVar();
                        ImGui::PopStyleColor(2);
                        ImGui::PopID();
                    }
                }
            }
            clipper.End();
            ImGui::EndChild();
        }
    }

    // =========================================================================
    // PROVIDER 1: AMBIENTCG (Photorealistic PBR Materials)
    // =========================================================================
    else if (activeProvider == 1) {
        const char* matCats[] = { "All", "Architecture", "Stone", "Ground", "Metal", "Wood" };
        int& mCat = m_AssetHub->GetSelectedCategoryIndex();
        for (int i = 0; i < 6; ++i) {
            bool active = (mCat == i);
            if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.45f, 0.15f, 1.0f));
            else ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.071f, 0.102f, 0.157f, 0.85f));
            if (ImGui::SmallButton(matCats[i])) {
                mCat = i;
            }
            ImGui::PopStyleColor();
            ImGui::SameLine();
        }
        ImGui::NewLine();
        ImGui::Separator();

        std::vector<AmbientCGMaterial*> visibleMats;
        for (auto& mat : m_AssetHub->GetAmbientCGMaterials()) {
            if (mCat != 0 && mat.Category != matCats[mCat]) continue;
            if (!filterLower.empty()) {
                std::string nLower = mat.Name;
                std::transform(nLower.begin(), nLower.end(), nLower.begin(), ::tolower);
                std::string idLower = mat.ID;
                std::transform(idLower.begin(), idLower.end(), idLower.begin(), ::tolower);
                if (nLower.find(filterLower) == std::string::npos && idLower.find(filterLower) == std::string::npos) {
                    continue;
                }
            }
            visibleMats.push_back(&mat);
        }

        ImGui::BeginChild("AmbientCGHubScroll", ImVec2(0, 0), false);
        float availW = ImGui::GetContentRegionAvail().x;
        float cardW = 215.0f;
        float cardH = 265.0f;
        float spacingX = ImGui::GetStyle().ItemSpacing.x;
        float spacingY = ImGui::GetStyle().ItemSpacing.y;
        int numCols = std::max(1, static_cast<int>((availW + spacingX) / (cardW + spacingX)));
        int totalItems = static_cast<int>(visibleMats.size());
        int totalRows = (totalItems + numCols - 1) / numCols;
        float rowHeight = cardH + spacingY;

        int imagesLoadedThisFrame = 0;
        ImGuiListClipper clipper;
        clipper.Begin(totalRows, rowHeight);
        while (clipper.Step()) {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                for (int col = 0; col < numCols; ++col) {
                    int idx = row * numCols + col;
                    if (idx >= totalItems) break;
                    if (col > 0) ImGui::SameLine();

                    AmbientCGMaterial* mat = visibleMats[idx];
                    ImGui::PushID(mat->ID.c_str());
                    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.12f, 0.13f, 0.16f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.24f, 0.26f, 0.32f, 0.85f));
                    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
                    ImGui::BeginChild("matcard_hub", ImVec2(cardW, cardH), true, ImGuiWindowFlags_NoScrollbar);

                    // 1. Texture Thumbnail Swatch (Aspect-Preserved Center-Crop, Zero Distortion)
                    if (!mat->ThumbnailTexture && !mat->LocalAlbedo.empty() && imagesLoadedThisFrame < 3) {
                        if (std::filesystem::exists(mat->LocalAlbedo)) {
                            mat->ThumbnailTexture = Texture2D::GetOrLoad(mat->LocalAlbedo);
                            if (mat->ThumbnailTexture) imagesLoadedThisFrame++;
                        }
                    }

                    float boxW = cardW - 16.0f;
                    float boxH = 115.0f;
                    ImVec2 p0 = ImGui::GetCursorScreenPos();
                    ImVec2 p1 = ImVec2(p0.x + boxW, p0.y + boxH);
                    ImDrawList* drawList = ImGui::GetWindowDrawList();

                    drawList->AddRectFilled(p0, p1, IM_COL32(16, 18, 23, 255), 6.0f);

                    if (mat->ThumbnailTexture && mat->ThumbnailTexture->GetOrCreateImGuiTextureHandle() != 0) {
                        int tw = mat->ThumbnailTexture->GetWidth();
                        int th = mat->ThumbnailTexture->GetHeight();
                        if (tw <= 0) tw = 1;
                        if (th <= 0) th = 1;

                        float boxAspect = boxW / boxH;
                        float texAspect = static_cast<float>(tw) / static_cast<float>(th);
                        ImVec2 uv0(0.0f, 0.0f);
                        ImVec2 uv1(1.0f, 1.0f);
                        if (texAspect > boxAspect) {
                            float crop = (1.0f - (boxAspect / texAspect)) * 0.5f;
                            uv0.x = crop;
                            uv1.x = 1.0f - crop;
                        } else {
                            float crop = (1.0f - (texAspect / boxAspect)) * 0.5f;
                            uv0.y = crop;
                            uv1.y = 1.0f - crop;
                        }

                        drawList->PushClipRect(p0, p1, true);
                        drawList->AddImage(
                            (ImTextureID)mat->ThumbnailTexture->GetOrCreateImGuiTextureHandle(),
                            p0, p1, uv0, uv1
                        );

                        // Unreal/Substance style PBR gloss overlay
                        drawList->AddRectFilledMultiColor(p0, p1,
                            IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 30),
                            IM_COL32(0, 0, 0, 95), IM_COL32(0, 0, 0, 50));

                        // Specular curvature highlight orb
                        ImVec2 orbCenter(p0.x + boxW * 0.72f, p0.y + boxH * 0.30f);
                        float orbRad = std::min(boxW, boxH) * 0.38f;
                        int sheenAlpha = static_cast<int>((1.0f - mat->DefaultRoughness) * 140.0f + mat->DefaultMetallic * 60.0f);
                        if (sheenAlpha > 200) sheenAlpha = 200;
                        if (sheenAlpha < 25) sheenAlpha = 25;
                        drawList->AddCircleFilled(orbCenter, orbRad * 0.5f, IM_COL32(255, 255, 255, sheenAlpha / 2));
                        drawList->AddCircleFilled(ImVec2(orbCenter.x - 2.0f, orbCenter.y - 2.0f), orbRad * 0.22f, IM_COL32(255, 255, 255, sheenAlpha));
                        drawList->PopClipRect();
                    } else {
                        float midX = p0.x + boxW * 0.5f;
                        float midY = p0.y + boxH * 0.5f;
                        drawList->AddCircleFilled(ImVec2(midX, midY), 28.0f, IM_COL32(40, 50, 70, 200));
                        drawList->AddText(ImVec2(midX - 16.0f, midY - 8.0f), IM_COL32(220, 230, 255, 230), "PBR 2K");
                    }

                    drawList->AddRect(p0, p1, IM_COL32(45, 52, 65, 220), 6.0f, 0, 1.2f);
                    ImVec2 tagP0(p0.x + 6.0f, p0.y + 6.0f);
                    ImVec2 tagP1(tagP0.x + 54.0f, tagP0.y + 16.0f);
                    drawList->AddRectFilled(tagP0, tagP1, IM_COL32(12, 14, 18, 220), 3.0f);
                    drawList->AddText(ImVec2(tagP0.x + 4.0f, tagP0.y + 1.0f), IM_COL32(255, 210, 130, 240), mat->Category.c_str());

                    ImGui::Dummy(ImVec2(boxW, boxH));

                    ImGui::Spacing();
                    std::string shortName = mat->Name;
                    if (shortName.length() > 22) shortName = shortName.substr(0, 20) + "..";
                    ImGui::TextColored(ImVec4(1.0f, 0.88f, 0.55f, 1.0f), "%s", shortName.c_str());
                    ImGui::TextDisabled("Rough: %.2f | Metal: %.2f", mat->DefaultRoughness, mat->DefaultMetallic);

                    ImGui::Spacing();
                    if (hasSelected) {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.35f, 0.10f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.88f, 0.45f, 0.15f, 1.0f));
                        if (ImGui::Button(" ðŸ–Œ Apply to Actor ", ImVec2(-1, 24.0f))) {
                            m_AssetHub->ApplyMaterialToEntity(*mat, selectedEnt);
                            ShowStatusMessage("Applied '" + mat->Name + "' to " + selectedEnt.GetTag().Tag);
                            AddLog("OK", "Applied AmbientCG material '" + mat->Name + "' to " + selectedEnt.GetTag().Tag, ImVec4(0.35f, 0.95f, 0.5f, 1.0f));
                        }
                        ImGui::PopStyleColor(2);
                    } else {
                        ImGui::BeginDisabled();
                        ImGui::Button(" Select Actor First ", ImVec2(-1, 24.0f));
                        ImGui::EndDisabled();
                    }

                    ImGui::TextDisabled("Terrain Splatmap:");
                    ImGui::SameLine();
                    for (int l = 0; l < 4; ++l) {
                        std::string lBtn = "L" + std::to_string(l) + "##hub_" + mat->ID;
                        if (ImGui::SmallButton(lBtn.c_str())) {
                            if (scene) {
                                m_AssetHub->ApplyMaterialToTerrain(*mat, *scene, l);
                                ShowStatusMessage("Applied '" + mat->Name + "' to Terrain Layer " + std::to_string(l));
                                AddLog("OK", "Applied AmbientCG material '" + mat->Name + "' to Terrain Layer " + std::to_string(l), ImVec4(0.35f, 0.95f, 0.5f, 1.0f));
                            }
                        }
                        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Apply to Terrain Splatmap Layer %d", l);
                        ImGui::SameLine();
                    }

                    ImGui::EndChild();
                    ImGui::PopStyleVar();
                    ImGui::PopStyleColor(2);
                    ImGui::PopID();
                }
            }
        }
        clipper.End();
        ImGui::EndChild();
    }

    // =========================================================================
    // PROVIDER 2: SKETCHFAB FREE 3D MODELS (Characters, Weapons, Monsters, Vehicles)
    // =========================================================================
    else if (activeProvider == 2) {
        if (m_Sketchfab) {
            // Category Buttons
            const char* sfCats[] = { "All", "Characters", "Weapons", "Monsters", "Vehicles", "Sci-Fi", "Architecture", "Props" };
            int& sfCat = m_Sketchfab->GetSelectedCategory();
            for (int i = 0; i < 8; ++i) {
                bool active = (sfCat == i);
                if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.10f, 0.65f, 0.85f, 1.0f));
                else ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.071f, 0.102f, 0.157f, 0.85f));
                if (ImGui::SmallButton(sfCats[i])) {
                    sfCat = i;
                }
                ImGui::PopStyleColor();
                ImGui::SameLine();
            }

            // Live Search Button & API Status
            ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 8.0f, ImGui::GetWindowWidth() - 320.0f * ImGui::GetIO().FontGlobalScale));
            if (ImGui::SmallButton(" Search Live Sketchfab ")) {
                m_Sketchfab->SearchLiveApi(filterLower);
            }
            ImGui::SameLine();
            if (m_Sketchfab->IsSearching()) {
                ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.25f, 1.0f), "Searching API...");
            } else if (m_Sketchfab->IsConnected()) {
                ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.50f, 1.0f), "API Connected");
            } else {
                ImGui::TextDisabled("Curated Library");
            }

            ImGui::NewLine();
            ImGui::Separator();

            ImGui::Spacing();
            if (m_Sketchfab->HasApiToken()) {
                ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.50f, 1.0f), " " ICON_FA_LOCK " Sketchfab API Token Active (Live Downloads Enabled)");
                ImGui::SameLine();
                if (ImGui::SmallButton(" Clear Token ")) {
                    m_Sketchfab->SetApiToken("");
                }
            } else {
                static char tokenInputBuf[128] = "";
                ImGui::TextColored(ImVec4(0.75f, 0.80f, 0.90f, 1.0f), " " ICON_FA_LOCK " Sketchfab Token: ");
                ImGui::SameLine();
                ImGui::SetNextItemWidth(260.0f);
                ImGui::InputTextWithHint("##SfHubToken", "Paste free token here...", tokenInputBuf, 128, ImGuiInputTextFlags_Password);
                ImGui::SameLine();
                if (ImGui::SmallButton(" Save Token ")) {
                    if (strlen(tokenInputBuf) > 0) {
                        m_Sketchfab->SetApiToken(tokenInputBuf);
                        tokenInputBuf[0] = '\0';
                    }
                }
                ImGui::SameLine();
                ImGui::TextDisabled("| Free Token: sketchfab.com/settings/password");
            }

            ImGui::Separator();

            // Filter models
            std::vector<SketchfabModel*> visibleModels;
            visibleModels.reserve(m_Sketchfab->GetCatalog().size());
            for (auto& model : m_Sketchfab->GetCatalog()) {
                if (sfCat != 0 && static_cast<int>(model.Category) != sfCat) continue;
                if (!filterLower.empty()) {
                    std::string nameLower = model.Name;
                    std::transform(nameLower.begin(), nameLower.end(), nameLower.begin(), ::tolower);
                    std::string authLower = model.Author;
                    std::transform(authLower.begin(), authLower.end(), authLower.begin(), ::tolower);
                    if (nameLower.find(filterLower) == std::string::npos &&
                        authLower.find(filterLower) == std::string::npos) {
                        continue;
                    }
                }
                visibleModels.push_back(&model);
            }

            ImGui::TextColored(ImVec4(0.7f, 0.75f, 0.85f, 1.0f), "Available Free Models: %d", (int)visibleModels.size());
            ImGui::SameLine();
            ImGui::TextDisabled("| License: %s (Free to Use in HELA)", "Creative Commons (CC-BY / CC0)");

            ImGui::BeginChild("SketchfabCardsScroll", ImVec2(0, 0), false);
            float cardWidth = 195.0f;
            float cardHeight = 252.0f;
            float windowWidth = ImGui::GetContentRegionAvail().x;
            int columns = std::max(1, static_cast<int>(windowWidth / (cardWidth + 12.0f)));

            ImGuiListClipper clipper;
            int totalCards = static_cast<int>(visibleModels.size());
            int totalRows = (totalCards + columns - 1) / columns;
            clipper.Begin(totalRows, cardHeight + 12.0f);

            while (clipper.Step()) {
                for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                    for (int col = 0; col < columns; ++col) {
                        int idx = row * columns + col;
                        if (idx >= totalCards) break;
                        if (col > 0) ImGui::SameLine();

                        SketchfabModel* model = visibleModels[idx];
                        ImGui::PushID(model->UID.c_str());

                        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.114f, 0.125f, 0.149f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_Border, model->IsDownloaded ? ImVec4(0.25f, 0.85f, 0.45f, 0.7f) : ImVec4(0.190f, 0.210f, 0.250f, 0.85f));
                        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);

                        ImGui::BeginChild("ModelCard", ImVec2(cardWidth, cardHeight), true, ImGuiWindowFlags_NoScrollbar);

                        // Thumbnail image
                        if (!model->ThumbnailTexture) {
                            if (!model->LocalThumbChecked) {
                                if (std::filesystem::exists(model->LocalThumbPath)) {
                                    model->ThumbnailTexture = Texture2D::GetOrLoad(model->LocalThumbPath);
                                    model->LocalThumbChecked = true;
                                }
                            }
                            if (!model->ThumbnailTexture && !model->IsThumbnailLoading) {
                                m_Sketchfab->LoadThumbnailAsync(*model);
                            }
                        }

                        float boxW = cardWidth - 16.0f;
                        float boxH = 120.0f;
                        ImVec2 p0 = ImGui::GetCursorScreenPos();
                        ImVec2 p1 = ImVec2(p0.x + boxW, p0.y + boxH);
                        ImDrawList* drawList = ImGui::GetWindowDrawList();

                        if (model->ThumbnailTexture && model->ThumbnailTexture->GetOrCreateImGuiTextureHandle() != 0) {
                            int tw = model->ThumbnailTexture->GetWidth();
                            int th = model->ThumbnailTexture->GetHeight();
                            if (tw <= 0) tw = 1;
                            if (th <= 0) th = 1;
                            float scale = std::min(boxW / static_cast<float>(tw), boxH / static_cast<float>(th));
                            float drawW = std::round(tw * scale);
                            float drawH = std::round(th * scale);
                            float padX = (boxW - drawW) * 0.5f;
                            float padY = (boxH - drawH) * 0.5f;

                            drawList->AddRectFilled(p0, p1, IM_COL32(18, 20, 25, 255), 4.0f);
                            drawList->AddImage((ImTextureID)model->ThumbnailTexture->GetOrCreateImGuiTextureHandle(),
                                               ImVec2(p0.x + padX, p0.y + padY),
                                               ImVec2(p0.x + padX + drawW, p0.y + padY + drawH));
                        } else {
                            drawList->AddRectFilled(p0, p1, IM_COL32(18, 20, 25, 255), 4.0f);
                            const char* msg = model->IsThumbnailLoading ? "  Loading..." : "  Preview";
                            drawList->AddText(ImVec2(p0.x + boxW * 0.28f, p0.y + boxH * 0.42f), IM_COL32(140, 155, 180, 200), msg);
                        }
                        ImGui::Dummy(ImVec2(boxW, boxH));

                        ImGui::Spacing();
                        std::string shortName = model->Name;
                        if (shortName.length() > 20) shortName = shortName.substr(0, 18) + "..";
                        ImGui::TextColored(ImVec4(0.92f, 0.95f, 1.0f, 1.0f), "%s %s", model->Icon.c_str(), shortName.c_str());
                        ImGui::TextDisabled("by %s | %s", model->Author.c_str(), model->License.c_str());
                        ImGui::Spacing();

                        if (model->IsDownloading) {
                            ImGui::Button("... Downloading...", ImVec2(-1, 24.0f));
                        } else {
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.043f, 0.290f, 0.400f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.071f, 0.431f, 0.561f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
                            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
                            if (ImGui::Button(model->IsDownloaded ? "Spawn in Scene" : "Download & Spawn", ImVec2(-1, 24.0f))) {
                                if (scene) {
                                    m_Sketchfab->DownloadAndInstantiateModel(*model, *scene, spawnPos, [this, model](bool success, Entity) {
                                        if (success) {
                                            AddLog("OK", "Spawned Sketchfab 3D model: " + model->Name, ImVec4(0.3f, 0.95f, 0.4f, 1.0f));
                                            ShowStatusMessage("Added from Sketchfab: " + model->Name);
                                        }
                                    });
                                }
                            }
                            ImGui::PopStyleVar();
                            ImGui::PopStyleColor(3);

                            ImGui::TextDisabled("Tris: %d  |  Likes: %d", model->FaceCount, model->LikeCount);
                        }

                        ImGui::EndChild();
                        ImGui::PopStyleVar();
                        ImGui::PopStyleColor(2);
                        ImGui::PopID();
                    }
                }
            }
            clipper.End();
            ImGui::EndChild();
        }
    }

    // =========================================================================
    // PROVIDER 3: FREESOUND GAME AUDIO FX
    // =========================================================================
    else if (activeProvider == 3) {
        const char* sfxCats[] = { "All", "Locomotion", "Combat", "Magic", "Environment", "UI" };
        int& sCat = m_AssetHub->GetSelectedCategoryIndex();
        for (int i = 0; i < 6; ++i) {
            bool active = (sCat == i);
            if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.60f, 0.25f, 0.75f, 1.0f));
            else ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.071f, 0.102f, 0.157f, 0.85f));
            if (ImGui::SmallButton(sfxCats[i])) {
                sCat = i;
            }
            ImGui::PopStyleColor();
            ImGui::SameLine();
        }
        ImGui::NewLine();
        ImGui::Separator();

        std::vector<FreesoundAsset*> visibleSfx;
        for (auto& sfx : m_AssetHub->GetFreesoundAssets()) {
            if (sCat != 0 && sfx.Category != sfxCats[sCat]) continue;
            if (!filterLower.empty()) {
                std::string nLower = sfx.Name;
                std::transform(nLower.begin(), nLower.end(), nLower.begin(), ::tolower);
                std::string idLower = sfx.ID;
                std::transform(idLower.begin(), idLower.end(), idLower.begin(), ::tolower);
                if (nLower.find(filterLower) == std::string::npos && idLower.find(filterLower) == std::string::npos) {
                    continue;
                }
            }
            visibleSfx.push_back(&sfx);
        }

        ImGui::BeginChild("FreesoundHubScroll", ImVec2(0, 0), false);
        for (auto* sfx : visibleSfx) {
            ImGui::PushID(sfx->ID.c_str());
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.12f, 0.13f, 0.16f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.24f, 0.26f, 0.32f, 0.85f));
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 4.0f);
            ImGui::BeginChild("sfxrow_hub", ImVec2(0, 52.0f), true, ImGuiWindowFlags_NoScrollbar);

            // Dynamic Audio Waveform Equalizer Visualizer
            ImVec2 w0 = ImGui::GetCursorScreenPos();
            float waveW = 150.0f;
            float waveH = 36.0f;
            ImVec2 w1 = ImVec2(w0.x + waveW, w0.y + waveH);
            ImDrawList* drawList = ImGui::GetWindowDrawList();

            drawList->AddRectFilled(w0, w1, IM_COL32(14, 16, 21, 255), 4.0f);
            drawList->AddRect(w0, w1, IM_COL32(35, 42, 54, 200), 4.0f);

            bool isPlayingThis = (m_AssetHub->GetCurrentlyPlayingAudioID() == sfx->ID);
            int numBars = 20;
            float barSpacing = 2.0f;
            float barW = (waveW - 12.0f - (numBars - 1) * barSpacing) / numBars;
            float timeVal = static_cast<float>(ImGui::GetTime());

            for (int b = 0; b < numBars; ++b) {
                float normB = static_cast<float>(b) / static_cast<float>(numBars);
                float baseH = std::sin(normB * 3.14159f) * 0.65f + 0.12f;
                if (isPlayingThis) {
                    float anim = std::sin(timeVal * 14.0f + b * 0.7f) * 0.30f + std::cos(timeVal * 9.0f - b * 1.1f) * 0.20f;
                    baseH = std::clamp(baseH + anim, 0.15f, 1.0f);
                }
                float barH = baseH * (waveH - 8.0f);
                float bx = w0.x + 6.0f + b * (barW + barSpacing);
                float by = w1.y - 4.0f - barH;

                ImU32 barCol = isPlayingThis 
                    ? IM_COL32(50 + b * 10, 220, 255, 255)
                    : IM_COL32(75, 95, 135, 170);

                drawList->AddRectFilled(ImVec2(bx, by), ImVec2(bx + barW, w1.y - 4.0f), barCol, 1.0f);
            }
            ImGui::Dummy(ImVec2(waveW, waveH));
            ImGui::SameLine();

            ImGui::BeginGroup();
            ImGui::TextColored(ImVec4(0.75f, 0.85f, 1.0f, 1.0f), "[%s]", sfx->Category.c_str());
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "%s", sfx->Name.c_str());
            ImGui::TextDisabled("%.2fs | Vol: %.0f%% %s", sfx->DurationSec, sfx->DefaultVolume * 100.0f, isPlayingThis ? "â–¶ PLAYING" : "");
            ImGui::EndGroup();

            ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 8.0f, ImGui::GetWindowWidth() - 360.0f * ImGui::GetIO().FontGlobalScale));
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.50f, 0.75f, 1.0f));
            if (ImGui::SmallButton(" â–¶ Audition ")) {
                m_AssetHub->AuditionAudio(*sfx, audio);
            }
            ImGui::PopStyleColor();

            ImGui::SameLine();
            if (ImGui::SmallButton(" â¹ Stop ")) {
                m_AssetHub->StopAudition(audio);
            }

            ImGui::SameLine();
            if (hasSelected) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.25f, 0.70f, 1.0f));
                if (ImGui::SmallButton(" ðŸ”Š Attach to Actor ")) {
                    AudioSourceComponent asc(sfx->LocalPath, sfx->DefaultVolume, 1.0f, sfx->Spatial3D, 1.0f, 30.0f, false, false);
                    selectedEnt.AddAudioSource(asc);
                    m_AssetHub->SetStatus("Attached '" + sfx->Name + "' to " + selectedEnt.GetTag().Tag);
                    ShowStatusMessage("Attached AudioSource to " + selectedEnt.GetTag().Tag);
                    AddLog("OK", "Attached Freesound audio '" + sfx->Name + "' to " + selectedEnt.GetTag().Tag, ImVec4(0.6f, 0.35f, 0.95f, 1.0f));
                }
                ImGui::PopStyleColor();
            } else {
                if (ImGui::SmallButton(" ðŸŽµ 3D Audio Emitter ")) {
                    if (scene) {
                        Entity em = scene->CreateEntity("AudioEmitter_" + sfx->ID);
                        em.GetTransform().Position = spawnPos;
                        AudioSourceComponent asc(sfx->LocalPath, sfx->DefaultVolume, 1.0f, true, 1.0f, 25.0f, true, true);
                        em.AddAudioSource(asc);
                        m_SelectedEntityID = em.GetID();
                        m_AssetHub->SetStatus("Spawned 3D Audio Emitter: " + sfx->Name);
                        ShowStatusMessage("Spawned 3D Audio Emitter: " + sfx->Name);
                        AddLog("OK", "Spawned 3D Audio Emitter actor: " + sfx->Name, ImVec4(0.6f, 0.35f, 0.95f, 1.0f));
                    }
                }
            }

            ImGui::EndChild();
            ImGui::PopStyleVar();
            ImGui::PopStyleColor(2);
            ImGui::PopID();
        }
        ImGui::EndChild();
    }
    // =========================================================================
    // PROVIDER 5: EPIC GAMES FAB (Megascans & Unreal Marketplace)
    // =========================================================================
    else if (activeProvider == 5) {
        if (m_Fab) {
            const char* fabCats[] = { "All", "Megascans Rocks", "Megascans Ruins", "Megascans Nature", "Characters", "Vehicles", "Weapons", "Props" };
            int& cat = m_Fab->GetSelectedCategory();
            for (int i = 0; i < 8; ++i) {
                bool active = (cat == i);
                if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.25f, 0.85f, 1.0f));
                else ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.071f, 0.102f, 0.157f, 0.85f));
                if (ImGui::SmallButton(fabCats[i])) {
                    cat = i;
                }
                ImGui::PopStyleColor();
                ImGui::SameLine();
            }

            ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 8.0f, ImGui::GetWindowWidth() - 320.0f * ImGui::GetIO().FontGlobalScale));
            if (ImGui::SmallButton(" Search Live Fab ")) {
                m_Fab->SearchLiveApi(filterLower);
            }
            ImGui::SameLine();
            if (m_Fab->IsSearching()) {
                ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.25f, 1.0f), "Searching Fab API...");
            } else {
                ImGui::TextColored(ImVec4(0.85f, 0.45f, 0.95f, 1.0f), "Fab & Megascans Active");
            }

            ImGui::NewLine();
            ImGui::Separator();

            ImGui::Spacing();
            if (m_Fab->HasApiToken()) {
                ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.50f, 1.0f), " " ICON_FA_LOCK " Epic Games Fab Token Active (Personal Library Connected)");
                ImGui::SameLine();
                if (ImGui::SmallButton(" Clear Token##Fab ")) {
                    m_Fab->SetApiToken("");
                }
            } else {
                static char fabTokenBuf[128] = "";
                ImGui::TextColored(ImVec4(0.85f, 0.70f, 0.95f, 1.0f), " " ICON_FA_LOCK " Fab / Epic Token: ");
                ImGui::SameLine();
                ImGui::SetNextItemWidth(260.0f);
                ImGui::InputTextWithHint("##FabHubToken", "Paste Fab personal token here...", fabTokenBuf, 128, ImGuiInputTextFlags_Password);
                ImGui::SameLine();
                if (ImGui::SmallButton(" Save Token##Fab ")) {
                    if (strlen(fabTokenBuf) > 0) {
                        m_Fab->SetApiToken(fabTokenBuf);
                        fabTokenBuf[0] = '\0';
                    }
                }
                ImGui::SameLine();
                ImGui::TextDisabled("| fab.com/settings/api");
            }

            ImGui::Separator();

            std::vector<FabAsset*> visibleFab;
            for (auto& asset : m_Fab->GetCatalog()) {
                if (cat != 0 && static_cast<int>(asset.Category) != cat) continue;
                if (!filterLower.empty()) {
                    std::string nameLower = asset.Name;
                    std::transform(nameLower.begin(), nameLower.end(), nameLower.begin(), ::tolower);
                    std::string pubLower = asset.Publisher;
                    std::transform(pubLower.begin(), pubLower.end(), pubLower.begin(), ::tolower);
                    if (nameLower.find(filterLower) == std::string::npos && pubLower.find(filterLower) == std::string::npos) {
                        continue;
                    }
                }
                visibleFab.push_back(&asset);
            }

            ImGui::TextColored(ImVec4(0.85f, 0.75f, 0.95f, 1.0f), "Available Fab & Megascans Assets: %d", static_cast<int>(visibleFab.size()));
            ImGui::SameLine();
            ImGui::TextDisabled("| License: Fab Standard / CC0 (Quixel Megascans 2K/4K)");

            ImGui::BeginChild("FabCardsScroll", ImVec2(0, 0), false);
            float cardWidth = 195.0f;
            float cardHeight = 252.0f;
            float windowWidth = ImGui::GetContentRegionAvail().x;
            int columns = std::max(1, static_cast<int>(windowWidth / (cardWidth + 12.0f)));

            ImGuiListClipper clipper;
            int totalCards = static_cast<int>(visibleFab.size());
            int totalRows = (totalCards + columns - 1) / columns;
            clipper.Begin(totalRows, cardHeight + 12.0f);

            while (clipper.Step()) {
                for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                    for (int col = 0; col < columns; ++col) {
                        int idx = row * columns + col;
                        if (idx >= totalCards) break;
                        if (col > 0) ImGui::SameLine();

                        FabAsset* asset = visibleFab[idx];
                        ImGui::PushID(asset->UID.c_str());

                        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.125f, 0.114f, 0.149f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_Border, asset->IsDownloaded ? ImVec4(0.85f, 0.35f, 0.85f, 0.8f) : ImVec4(0.23f, 0.19f, 0.25f, 0.85f));
                        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);

                        ImGui::BeginChild("FabCard", ImVec2(cardWidth, cardHeight), true, ImGuiWindowFlags_NoScrollbar);

                        if (!asset->ThumbnailTexture) {
                            if (!asset->LocalThumbChecked) {
                                m_Fab->LoadThumbnailAsync(*asset);
                            }
                        }

                        if (asset->ThumbnailTexture) {
                            ImGui::Image((ImTextureID)(intptr_t)asset->ThumbnailTexture->GetRendererID(), ImVec2(cardWidth - 16.0f, 110.0f));
                        } else {
                            ImGui::BeginChild("ThumbPlaceholder", ImVec2(cardWidth - 16.0f, 110.0f), true);
                            ImGui::SetCursorPos(ImVec2(cardWidth * 0.35f, 40.0f));
                            ImGui::Text("%s", asset->Icon.c_str());
                            ImGui::EndChild();
                        }

                        ImGui::Spacing();
                        ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "%s", asset->Name.c_str());
                        ImGui::TextDisabled("%s | %dK Tris", asset->Publisher.c_str(), asset->TriangleCount / 1000);

                        ImGui::Spacing();
                        std::string assetName = asset->Name;
                        if (asset->IsDownloaded) {
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.70f, 0.20f, 0.75f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.85f, 0.30f, 0.90f, 1.0f));
                            if (ImGui::Button((std::string(ICON_FA_PLUS " Spawn Into Scene##") + asset->UID).c_str(), ImVec2(-1, 24.0f))) {
                                if (scene) {
                                    Entity spawned = m_Fab->InstantiateInScene(*asset, *scene, spawnPos);
                                    m_SelectedEntityID = spawned.GetID();
                                    m_AssetHub->SetStatus("Spawned Fab: " + assetName);
                                    ShowStatusMessage("Spawned Fab asset: " + assetName);
                                    AddLog("OK", "Spawned Fab asset '" + assetName + "' in world.", ImVec4(0.85f, 0.35f, 0.85f, 1.0f));
                                }
                            }
                            ImGui::PopStyleColor(2);
                        } else {
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.35f, 0.20f, 0.45f, 1.0f));
                            if (ImGui::Button((std::string(ICON_FA_DOWNLOAD " Download & Spawn##") + asset->UID).c_str(), ImVec2(-1, 24.0f))) {
                                if (scene) {
                                    m_Fab->DownloadAndInstantiateAsset(*asset, *scene, spawnPos, [this, assetName](bool success, Entity spawned) {
                                        if (success && spawned.IsValid()) {
                                            m_SelectedEntityID = spawned.GetID();
                                            m_AssetHub->SetStatus("Downloaded & Spawned Fab: " + assetName);
                                            ShowStatusMessage("Spawned Fab asset: " + assetName);
                                            AddLog("OK", "Spawned Fab asset '" + assetName + "' in world.", ImVec4(0.85f, 0.35f, 0.85f, 1.0f));
                                        }
                                    });
                                }
                            }
                            ImGui::PopStyleColor();
                        }

                        ImGui::EndChild();
                        ImGui::PopStyleVar();
                        ImGui::PopStyleColor(2);
                        ImGui::PopID();
                    }
                }
            }
            ImGui::EndChild();
        }
    }
    // =========================================================================
    // PROVIDER 6: OBJAVERSE (800K+ Open 3D Dataset)
    // =========================================================================
    else if (activeProvider == 6) {
        if (m_Objaverse) {
            const char* objCats[] = { "All", "Vehicles", "Architecture", "Weapons", "Characters", "Props", "Creatures" };
            int& cat = m_Objaverse->GetSelectedCategory();
            for (int i = 0; i < 7; ++i) {
                bool active = (cat == i);
                if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.75f, 0.90f, 1.0f));
                else ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.071f, 0.102f, 0.157f, 0.85f));
                if (ImGui::SmallButton(objCats[i])) {
                    cat = i;
                }
                ImGui::PopStyleColor();
                ImGui::SameLine();
            }

            ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 8.0f, ImGui::GetWindowWidth() - 320.0f * ImGui::GetIO().FontGlobalScale));
            if (ImGui::SmallButton(" Search Objaverse 800K ")) {
                m_Objaverse->SearchLiveApi(filterLower);
            }
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "800,000+ Open 3D Models");

            ImGui::NewLine();
            ImGui::Separator();

            std::vector<ObjaverseAsset*> visibleObj;
            for (auto& asset : m_Objaverse->GetCatalog()) {
                if (cat != 0 && static_cast<int>(asset.Category) != cat) continue;
                if (!filterLower.empty()) {
                    std::string nameLower = asset.Name;
                    std::transform(nameLower.begin(), nameLower.end(), nameLower.begin(), ::tolower);
                    if (nameLower.find(filterLower) == std::string::npos) continue;
                }
                visibleObj.push_back(&asset);
            }

            ImGui::TextColored(ImVec4(0.70f, 0.85f, 1.0f, 1.0f), "Available Objaverse Assets: %d", static_cast<int>(visibleObj.size()));
            ImGui::SameLine();
            ImGui::TextDisabled("| License: CC-BY 4.0 / CC0 Open Dataset (Allen Institute for AI)");

            ImGui::BeginChild("ObjaverseCardsScroll", ImVec2(0, 0), false);
            float cardWidth = 195.0f;
            float cardHeight = 252.0f;
            float windowWidth = ImGui::GetContentRegionAvail().x;
            int columns = std::max(1, static_cast<int>(windowWidth / (cardWidth + 12.0f)));

            ImGuiListClipper clipper;
            int totalCards = static_cast<int>(visibleObj.size());
            int totalRows = (totalCards + columns - 1) / columns;
            clipper.Begin(totalRows, cardHeight + 12.0f);

            while (clipper.Step()) {
                for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                    for (int col = 0; col < columns; ++col) {
                        int idx = row * columns + col;
                        if (idx >= totalCards) break;
                        if (col > 0) ImGui::SameLine();

                        ObjaverseAsset* asset = visibleObj[idx];
                        ImGui::PushID(asset->UID.c_str());

                        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.114f, 0.135f, 0.155f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_Border, asset->IsDownloaded ? ImVec4(0.20f, 0.75f, 0.90f, 0.8f) : ImVec4(0.18f, 0.22f, 0.26f, 0.85f));
                        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);

                        ImGui::BeginChild("ObjCard", ImVec2(cardWidth, cardHeight), true, ImGuiWindowFlags_NoScrollbar);

                        if (!asset->ThumbnailTexture) {
                            if (!asset->LocalThumbChecked) {
                                m_Objaverse->LoadThumbnailAsync(*asset);
                            }
                        }

                        if (asset->ThumbnailTexture) {
                            ImGui::Image((ImTextureID)(intptr_t)asset->ThumbnailTexture->GetRendererID(), ImVec2(cardWidth - 16.0f, 110.0f));
                        } else {
                            ImGui::BeginChild("ThumbPlaceholderObj", ImVec2(cardWidth - 16.0f, 110.0f), true);
                            ImGui::SetCursorPos(ImVec2(cardWidth * 0.35f, 40.0f));
                            ImGui::Text("%s", asset->Icon.c_str());
                            ImGui::EndChild();
                        }

                        ImGui::Spacing();
                        ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "%s", asset->Name.c_str());
                        ImGui::TextDisabled("%s | %dK Tris", asset->License.c_str(), asset->FaceCount / 1000);

                        ImGui::Spacing();
                        std::string assetName = asset->Name;
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.15f, 0.55f, 0.75f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.25f, 0.70f, 0.90f, 1.0f));
                        if (ImGui::Button((std::string(ICON_FA_PLUS " Spawn Into Scene##") + asset->UID).c_str(), ImVec2(-1, 24.0f))) {
                            if (scene) {
                                Entity spawned = m_Objaverse->InstantiateInScene(*asset, *scene, spawnPos);
                                m_SelectedEntityID = spawned.GetID();
                                m_AssetHub->SetStatus("Spawned Objaverse: " + assetName);
                                ShowStatusMessage("Spawned Objaverse asset: " + assetName);
                                AddLog("OK", "Spawned Objaverse asset '" + assetName + "' in world.", ImVec4(0.20f, 0.75f, 0.90f, 1.0f));
                            }
                        }
                        ImGui::PopStyleColor(2);

                        ImGui::EndChild();
                        ImGui::PopStyleVar();
                        ImGui::PopStyleColor(2);
                        ImGui::PopID();
                    }
                }
            }
            ImGui::EndChild();
        }
    }
    // =========================================================================
    // PROVIDER 7: 3DGS REALITY HUB (Photoreal Scanned Environments)
    // =========================================================================
    else if (activeProvider == 7) {
        if (m_Splats) {
            const char* splatCats[] = { "All", "Outdoor Environments", "Indoor Scans", "Monuments & Props", "Sci-Fi & Cyberpunk" };
            int& cat = m_Splats->GetSelectedCategory();
            for (int i = 0; i < 5; ++i) {
                bool active = (cat == i);
                if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.95f, 0.80f, 0.20f, 1.0f));
                else ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.071f, 0.102f, 0.157f, 0.85f));
                if (ImGui::SmallButton(splatCats[i])) {
                    cat = i;
                }
                ImGui::PopStyleColor();
                ImGui::SameLine();
            }

            ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 8.0f, ImGui::GetWindowWidth() - 320.0f * ImGui::GetIO().FontGlobalScale));
            ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.35f, 1.0f), "✨ Razor-Sharp Floater Cleaner Active");

            ImGui::NewLine();
            ImGui::Separator();

            std::vector<SplatSceneAsset*> visibleSplats;
            for (auto& asset : m_Splats->GetCatalog()) {
                if (cat != 0 && static_cast<int>(asset.Category) != cat) continue;
                if (!filterLower.empty()) {
                    std::string nameLower = asset.Name;
                    std::transform(nameLower.begin(), nameLower.end(), nameLower.begin(), ::tolower);
                    if (nameLower.find(filterLower) == std::string::npos) continue;
                }
                visibleSplats.push_back(&asset);
            }

            ImGui::TextColored(ImVec4(1.0f, 0.90f, 0.40f, 1.0f), "Available 3DGS Radiance Fields: %d", static_cast<int>(visibleSplats.size()));
            ImGui::SameLine();
            ImGui::TextDisabled("| Auto HCOL Collision Sidecar Support Included");

            ImGui::BeginChild("SplatsCardsScroll", ImVec2(0, 0), false);
            float cardWidth = 220.0f;
            float cardHeight = 265.0f;
            float windowWidth = ImGui::GetContentRegionAvail().x;
            int columns = std::max(1, static_cast<int>(windowWidth / (cardWidth + 12.0f)));

            ImGuiListClipper clipper;
            int totalCards = static_cast<int>(visibleSplats.size());
            int totalRows = (totalCards + columns - 1) / columns;
            clipper.Begin(totalRows, cardHeight + 12.0f);

            while (clipper.Step()) {
                for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                    for (int col = 0; col < columns; ++col) {
                        int idx = row * columns + col;
                        if (idx >= totalCards) break;
                        if (col > 0) ImGui::SameLine();

                        SplatSceneAsset* asset = visibleSplats[idx];
                        ImGui::PushID(asset->ID.c_str());

                        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.145f, 0.135f, 0.110f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_Border, asset->IsDownloaded ? ImVec4(1.0f, 0.85f, 0.25f, 0.85f) : ImVec4(0.26f, 0.24f, 0.18f, 0.85f));
                        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);

                        ImGui::BeginChild("SplatCard", ImVec2(cardWidth, cardHeight), true, ImGuiWindowFlags_NoScrollbar);

                        if (!asset->ThumbnailTexture) {
                            if (!asset->LocalThumbChecked) {
                                m_Splats->LoadThumbnailAsync(*asset);
                            }
                        }

                        if (asset->ThumbnailTexture) {
                            ImGui::Image((ImTextureID)(intptr_t)asset->ThumbnailTexture->GetRendererID(), ImVec2(cardWidth - 16.0f, 110.0f));
                        } else {
                            ImGui::BeginChild("ThumbPlaceholderSplat", ImVec2(cardWidth - 16.0f, 110.0f), true);
                            ImGui::SetCursorPos(ImVec2(cardWidth * 0.35f, 40.0f));
                            ImGui::Text("%s", asset->Icon.c_str());
                            ImGui::EndChild();
                        }

                        ImGui::Spacing();
                        ImGui::TextColored(ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "%s", asset->Name.c_str());
                        ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.35f, 1.0f), "%zu Gaussians | %.1f MB", asset->GaussianCount, asset->FileSizeBytesMB);
                        ImGui::TextDisabled(asset->HasTightCollision ? "Collision: Tight HCOL Active" : "Collision: None");

                        ImGui::Spacing();
                        std::string assetName = asset->Name;
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.65f, 0.15f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.0f, 0.75f, 0.20f, 1.0f));
                        if (ImGui::Button((std::string(ICON_FA_MAGIC " Spawn 3DGS Scene##") + asset->ID).c_str(), ImVec2(-1, 24.0f))) {
                            if (scene) {
                                Entity spawned = m_Splats->InstantiateInScene(*asset, *scene, true);
                                m_SelectedEntityID = spawned.GetID();
                                m_AssetHub->SetStatus("Spawned 3DGS: " + assetName);
                                ShowStatusMessage("Spawned 3DGS Scene: " + assetName);
                                AddLog("OK", "Spawned 3DGS environment '" + assetName + "' in world.", ImVec4(1.0f, 0.85f, 0.25f, 1.0f));
                            }
                        }
                        ImGui::PopStyleColor(2);

                        ImGui::EndChild();
                        ImGui::PopStyleVar();
                        ImGui::PopStyleColor(2);
                        ImGui::PopID();
                    }
                }
            }
            ImGui::EndChild();
        }
    }

    ImGui::End();
}

} // namespace Hela
