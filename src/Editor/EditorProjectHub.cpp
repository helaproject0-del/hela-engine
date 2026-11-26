#include "EditorHelpers.h"
#include "../Core/PakArchive.h"
#include <regex>
#include <queue>
#if defined(_WIN32)
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#endif

namespace Hela {

namespace {

std::string SelectBestEngineExecutable() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const std::string buildExe = "build/HelaEngine.exe";
    const std::string rootExe = "HelaEngine.exe";
    const bool hasBuild = fs::exists(buildExe, ec);
    const bool hasRoot = fs::exists(rootExe, ec);
    if (hasBuild && hasRoot) {
        auto tBuild = fs::last_write_time(buildExe, ec);
        auto tRoot = fs::last_write_time(rootExe, ec);
        return (!ec && tBuild >= tRoot) ? buildExe : rootExe;
    }
    if (hasBuild) return buildExe;
    if (hasRoot) return rootExe;
    return "";
}

bool ShouldSkipPackagedAsset(const std::filesystem::path& relPath,
                             const std::unordered_set<std::string>& referencedGaussians) {
    std::string norm = relPath.generic_string();
    std::string lower = Detail::ToLowerAscii(norm);
    if (lower == "projects" || lower.rfind("projects/", 0) == 0) return true;
    if (lower == "screenshots" || lower.rfind("screenshots/", 0) == 0) return true;
    if (lower.ends_with("recent_projects.txt") || lower.ends_with("gemini_api_key.txt") ||
        lower.ends_with(".tmp") || lower.ends_with(".bak")) {
        return true;
    }
    if (lower.rfind("models/gaussian/", 0) == 0) {
        std::string fullCandidate = "assets/" + lower;
        if (referencedGaussians.find(fullCandidate) == referencedGaussians.end()) {
            return true;
        }
    }
    return false;
}

} // namespace

std::vector<std::string> EditorLayer::TraceLeanSceneAssets(const Scene& scene, const std::string& scenePath) {
    namespace fs = std::filesystem;
    std::unordered_set<std::string> wanted;
    std::queue<std::string> toScan;
    std::unordered_set<std::string> scanned;

    auto addPath = [&](const std::string& raw) {
        if (raw.empty()) return;
        std::string norm = fs::path(raw).generic_string();
        if (norm == "none" || norm == "None" || norm == "0") return;
        std::error_code ec;
        if (fs::is_regular_file(norm, ec)) {
            if (wanted.insert(norm).second) {
                toScan.push(norm);
            }
        } else if (fs::is_directory(norm, ec)) {
            for (const auto& entry : fs::recursive_directory_iterator(norm, ec)) {
                if (entry.is_regular_file(ec)) {
                    std::string rel = entry.path().generic_string();
                    if (wanted.insert(rel).second) {
                        toScan.push(rel);
                    }
                }
            }
        }
    };

    // Runtime-critical minimal assets
    const char* kRuntimeCritical[] = {
        "assets/fonts",
        "assets/branding",
        "assets/locales",
        "assets/shaders",
        "assets/config/third_person.cfg",
        "assets/materials",
        "assets/models/player/ue5_manny/manny.emm",
        "assets/models/player/ue5_manny/textures",
        "assets/motion/motorica.emp"
    };
    for (const char* rc : kRuntimeCritical) {
        addPath(rc);
    }

    // Scene itself + sidecars
    if (!scenePath.empty()) {
        addPath(scenePath);
        addPath(scenePath + ".foliage");
        addPath(scenePath + ".paint");
        addPath(scenePath + ".ui");
    }

    addPath(scene.GetSettings().CharacterProfilePath);
    addPath(scene.GetSettings().HDRIPath);

    for (const auto& ent : scene.GetEntities()) {
        if (ent.HasMesh) {
            addPath(ent.Mesh.ModelPath);
            addPath(ent.Mesh.MaterialAssetPath);
            addPath(ent.Mesh.AlbedoTexturePath);
            addPath(ent.Mesh.NormalTexturePath);
            addPath(ent.Mesh.RoughnessTexturePath);
        }
        if (ent.HasSkeletalMesh) {
            addPath(ent.SkeletalMesh.ModelPath);
            addPath(ent.SkeletalMesh.AlbedoTexturePath);
        }
        if (ent.HasScript) addPath(ent.Script.Path);
        if (ent.HasAudioSource) addPath(ent.AudioSource.ClipPath);
        if (ent.HasDecal) addPath(ent.Decal.TexturePath);
        if (ent.HasGaussianSplat) addPath(ent.GaussianSplat.SplatPath);
        if (ent.HasTerrainComponent) addPath(ent.TerrainData.HeightmapPath);
        if (ent.HasTriggerVolume) addPath(ent.TriggerVolume.TargetLevel);
        if (ent.HasUICanvas) {
            addPath(ent.UICanvasComp.CanvasAssetPath);
            for (const auto& elem : ent.UICanvasComp.Canvas.GetElements()) {
                addPath(elem.TexturePath);
            }
        }
        if (ent.HasVisualFlow) {
            for (const auto& rule : ent.VisualFlow.Rules) {
                for (const auto& act : rule.Actions) {
                    if (act.StringParam.find("assets/") != std::string::npos) {
                        addPath(act.StringParam);
                    }
                }
            }
        }
    }

    const TerrainSnapshot& terrainSnap = scene.GetTerrainSnapshot();
    for (int l = 0; l < 4; ++l) {
        addPath(terrainSnap.LayerAlbedo[l]);
        addPath(terrainSnap.LayerNormal[l]);
    }
    for (const auto& elem : scene.GetHUDCanvas().GetElements()) {
        addPath(elem.TexturePath);
    }

    // Transitively scan text/glTF files for referenced assets/... paths & companion textures
    static const std::regex kAssetRefRe(R"(assets/[A-Za-z0-9_./\-]+\.[A-Za-z0-9_]+)");
    while (!toScan.empty()) {
        std::string cur = std::move(toScan.front());
        toScan.pop();
        if (!scanned.insert(cur).second) continue;

        std::string low = Detail::ToLowerAscii(cur);
        std::error_code ec;
        if (low.ends_with(".gltf") || low.ends_with(".obj")) {
            fs::path parent = fs::path(cur).parent_path();
            if (fs::is_directory(parent, ec)) {
                for (const auto& entry : fs::directory_iterator(parent, ec)) {
                    if (entry.is_regular_file(ec)) {
                        std::string eext = Detail::ToLowerAscii(entry.path().extension().string());
                        if (eext == ".bin" || eext == ".mtl" || eext == ".png" || eext == ".jpg" || eext == ".jpeg" || eext == ".tga") {
                            addPath(entry.path().generic_string());
                        }
                    }
                }
                if (fs::is_directory(parent / "textures", ec)) {
                    addPath((parent / "textures").generic_string());
                }
            }
        }

        const bool isTextAsset = low.ends_with(".lua") || low.ends_with(".hela") ||
                                 low.ends_with(".hela_ui") || low.ends_with(".ui") ||
                                 low.ends_with(".hela_seq") || low.ends_with(".hela_dlg") ||
                                 low.ends_with(".hela_quest") || low.ends_with(".hela_mat") ||
                                 low.ends_with(".hela_char");
        if (isTextAsset) {
            std::ifstream in(cur);
            if (in.is_open()) {
                std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                for (std::sregex_iterator it(content.begin(), content.end(), kAssetRefRe), end; it != end; ++it) {
                    addPath(it->str());
                }
            }
        }
    }

    std::vector<std::string> out(wanted.begin(), wanted.end());
    std::sort(out.begin(), out.end());
    return out;
}

bool EditorLayer::ExecutePackageWindows(Scene* scene) {
    namespace fs = std::filesystem;
    m_PackageBuildStatus = "Packaging Windows standalone executable...";
    fs::path outRoot = fs::path(m_PackageOutputDir) / m_PackageGameName;
    const std::string outDir = outRoot.generic_string();
    try {
        fs::create_directories(outRoot);
        fs::create_directories(outRoot / "assets");

        const std::string srcExe = SelectBestEngineExecutable();
        if (srcExe.empty() || !fs::exists(srcExe)) {
            m_PackageBuildStatus = "Packaging Error: Source HelaEngine.exe not found (checked build/HelaEngine.exe & HelaEngine.exe)!";
            m_PackageBuildSuccess = false;
            return false;
        }
        fs::copy_file(srcExe, outRoot / (std::string(m_PackageGameName) + ".exe"), fs::copy_options::overwrite_existing);

        // Determine startup scene source path and load an editable scene copy so external assets get localized cleanly
        std::string startupScene = m_PackageStartupScene;
        if (scene && !scene->GetCurrentScenePath().empty()) {
            startupScene = scene->GetCurrentScenePath();
        }
        std::unordered_set<std::string> referencedGaussians;
        Scene packageScene;
        bool hasLoadedPackageScene = false;
        if (scene && scene->GetCurrentScenePath() == startupScene) {
            packageScene.CreateBlankPlaygroundTemplate();
            std::string tmpStage = (outRoot / ".stage_scene.hela").string();
            if (SceneSerializer::Save(tmpStage, *scene) && SceneSerializer::Load(tmpStage, packageScene)) {
                hasLoadedPackageScene = true;
            }
            std::error_code ec;
            fs::remove(tmpStage, ec);
        } else if (!startupScene.empty() && fs::exists(startupScene)) {
            hasLoadedPackageScene = SceneSerializer::Load(startupScene, packageScene);
        }

        // Localize any external asset referenced outside assets/ (e.g. inside assets/projects/<Name>/...) into assets/packaged/
        if (hasLoadedPackageScene) {
            int externalIdx = 0;
            fs::path projectRootDir = fs::path(startupScene).parent_path();
            if (Detail::ToLowerAscii(projectRootDir.filename().string()) == "scenes") {
                projectRootDir = projectRootDir.parent_path();
            }
            auto localizePath = [&](std::string& assetPath) {
                if (assetPath.empty()) return;
                std::string generic = fs::path(assetPath).generic_string();
                std::string lower = Detail::ToLowerAscii(generic);
                if (lower.rfind("assets/", 0) == 0 && lower.rfind("assets/projects/", 0) != 0) {
                    if (lower.rfind("assets/models/gaussian/", 0) == 0) referencedGaussians.insert(lower);
                    return;
                }
                fs::path src(assetPath);
                std::error_code ec;
                if (!fs::exists(src, ec) && !projectRootDir.empty()) {
                    fs::path relCandidate = projectRootDir / src;
                    if (fs::exists(relCandidate, ec)) src = relCandidate;
                }
                if (!fs::exists(src, ec) || !fs::is_regular_file(src, ec)) return;
                std::string uniqueName = std::to_string(externalIdx++) + "_" + src.filename().string();
                fs::path destRel = fs::path("assets") / "packaged" / uniqueName;
                fs::create_directories((outRoot / destRel).parent_path(), ec);
                fs::copy_file(src, outRoot / destRel, fs::copy_options::overwrite_existing, ec);
                assetPath = destRel.generic_string();
            };

            localizePath(packageScene.GetSettings().CharacterProfilePath);
            for (auto& ent : packageScene.GetEntities()) {
                if (ent.HasMesh) {
                    localizePath(ent.Mesh.ModelPath);
                    localizePath(ent.Mesh.MaterialAssetPath);
                    localizePath(ent.Mesh.AlbedoTexturePath);
                    localizePath(ent.Mesh.NormalTexturePath);
                    localizePath(ent.Mesh.RoughnessTexturePath);
                }
                if (ent.HasSkeletalMesh) {
                    localizePath(ent.SkeletalMesh.ModelPath);
                    localizePath(ent.SkeletalMesh.AlbedoTexturePath);
                }
                if (ent.HasScript) localizePath(ent.Script.Path);
                if (ent.HasAudioSource) localizePath(ent.AudioSource.ClipPath);
                if (ent.HasDecal) localizePath(ent.Decal.TexturePath);
                if (ent.HasGaussianSplat) localizePath(ent.GaussianSplat.SplatPath);
                if (ent.HasTerrainComponent) localizePath(ent.TerrainData.HeightmapPath);
                if (ent.HasUICanvas) {
                    localizePath(ent.UICanvasComp.CanvasAssetPath);
                    for (auto& elem : ent.UICanvasComp.Canvas.GetElements()) {
                        localizePath(elem.TexturePath);
                    }
                }
            }
            TerrainSnapshot terrainSnap = packageScene.GetTerrainSnapshot();
            for (int l = 0; l < 4; ++l) {
                localizePath(terrainSnap.LayerAlbedo[l]);
                localizePath(terrainSnap.LayerNormal[l]);
            }
            packageScene.SetTerrainSnapshot(std::move(terrainSnap));
            for (auto& elem : packageScene.GetHUDCanvas().GetElements()) {
                localizePath(elem.TexturePath);
            }
        }

        // Copy either Lean (Used Assets Only) or full filtered runtime assets folder
        size_t copiedAssetsCount = 0;
        if (m_PackageLeanExport && hasLoadedPackageScene) {
            std::vector<std::string> leanAssets = TraceLeanSceneAssets(packageScene, startupScene);
            for (const auto& assetRel : leanAssets) {
                std::error_code ec;
                fs::path srcP(assetRel);
                if (!fs::is_regular_file(srcP, ec)) continue;
                fs::path relToAssets = fs::relative(srcP, "assets", ec);
                if (ec || relToAssets.empty() || relToAssets.string().rfind("..", 0) == 0) continue;
                fs::path targetPath = outRoot / "assets" / relToAssets;
                fs::create_directories(targetPath.parent_path(), ec);
                if (fs::copy_file(srcP, targetPath, fs::copy_options::overwrite_existing, ec)) {
                    ++copiedAssetsCount;
                }
            }
        } else if (fs::exists("assets")) {
            for (const auto& entry : fs::recursive_directory_iterator("assets")) {
                const auto& path = entry.path();
                auto relativePath = fs::relative(path, "assets");
                if (ShouldSkipPackagedAsset(relativePath, referencedGaussians)) continue;
                auto targetPath = outRoot / "assets" / relativePath;
                if (entry.is_directory()) {
                    fs::create_directories(targetPath);
                } else if (entry.is_regular_file()) {
                    fs::copy_file(path, targetPath, fs::copy_options::overwrite_existing);
                    ++copiedAssetsCount;
                }
            }
        }

        // Write localized startup scene cleanly into outRoot/assets/scenes/
        std::string packagedStartupRel = "assets/scenes/Main.hela";
        if (!startupScene.empty()) {
            std::string fileName = fs::path(startupScene).filename().string();
            if (fileName.empty()) fileName = "Main.hela";
            packagedStartupRel = "assets/scenes/" + fileName;
        }
        if (hasLoadedPackageScene) {
            fs::create_directories((outRoot / packagedStartupRel).parent_path());
            SceneSerializer::Save((outRoot / packagedStartupRel).generic_string(), packageScene);
        }

        if (m_PackageAsPak) {
            size_t packedCount = 0;
            if (PakArchive::BuildFromDirectory((outRoot / "assets").string(), (outRoot / "game.hela_pak").string(), "assets/", &packedCount)) {
                AddLog("OK", "Packed " + std::to_string(packedCount) + " assets into game.hela_pak", ImVec4(0.3f, 0.95f, 0.4f, 1.0f));
            }
        }

        const char* backendName = (m_PackageGraphicsBackend == 0) ? "Vulkan" : "OpenGL";
        std::ofstream manifest(outRoot / "game.manifest");
        if (manifest.is_open()) {
            manifest << "GameTitle=" << m_PackageGameName << "\n";
            manifest << "Author=" << m_PackageAuthor << "\n";
            manifest << "StartupScene=" << packagedStartupRel << "\n";
            manifest << "Fullscreen=" << (m_PackageFullscreen ? "1" : "0") << "\n";
            manifest << "PlayIntro=" << (m_PackagePlayIntro ? "1" : "0") << "\n";
            manifest << "ShowMainMenu=" << (m_PackageShowMainMenu ? "1" : "0") << "\n";
            manifest << "GraphicsAPI=" << backendName << "\n";
            manifest.close();
        }

        std::ofstream cfg(outRoot / "game.cfg");
        if (cfg.is_open()) {
            cfg << "[Game]\n";
            cfg << "Title=" << m_PackageGameName << "\n";
            cfg << "Author=" << m_PackageAuthor << "\n";
            cfg << "StartupScene=" << packagedStartupRel << "\n";
            cfg << "Fullscreen=" << (m_PackageFullscreen ? "1" : "0") << "\n";
            cfg << "PlayIntro=" << (m_PackagePlayIntro ? "1" : "0") << "\n";
            cfg << "ShowMainMenu=" << (m_PackageShowMainMenu ? "1" : "0") << "\n";
            cfg << "GraphicsAPI=" << backendName << "\n";
            cfg.close();
        }

        std::ofstream settingsIni(outRoot / "hela_settings.ini");
        if (settingsIni.is_open()) {
            settingsIni << "GraphicsAPI=" << backendName << "\n";
            settingsIni.close();
        }

        m_PackageBuildStatus = "Standalone game packaged (" + std::to_string(copiedAssetsCount) +
                               (m_PackageLeanExport ? " lean assets" : " full assets") + ", " +
                               backendName + ") to: " + outDir;
        m_PackageBuildSuccess = true;
        AddLog("OK", "Successfully packaged standalone game to " + outDir + " (exe: " + srcExe + ")", ImVec4(0.3f, 0.95f, 0.4f, 1.0f));
        ShowStatusMessage("Packaged Standalone Game: " + outDir);
        return true;
    } catch (const std::exception& e) {
        m_PackageBuildStatus = std::string("Packaging error: ") + e.what();
        m_PackageBuildSuccess = false;
        AddLog("ERROR", m_PackageBuildStatus, ImVec4(1.0f, 0.3f, 0.3f, 1.0f));
        return false;
    }
}

bool EditorLayer::ExecutePackageAndroid(Scene* scene) {
    (void)scene;
    m_PackageBuildStatus = "Android Vulkan APK export: Experimental stub only (requires external Android NDK & Gradle setup).";
    m_PackageBuildSuccess = false;
    AddLog("WARN", m_PackageBuildStatus, ImVec4(1.0f, 0.7f, 0.2f, 1.0f));
    return false;
}

void EditorLayer::DrawPackageGameDialog(Scene* scene) {
    if (!m_ShowPackageGameDialog) return;

    ImGuiIO& io = ImGui::GetIO();
    float winW = 560.0f;
    float winH = 460.0f;
    ImGui::SetNextWindowPos(ImVec2((io.DisplaySize.x - winW) * 0.5f, (io.DisplaySize.y - winH) * 0.5f), ImGuiCond_Appearing);
    ImGui::SetNextWindowSize(ImVec2(winW, winH), ImGuiCond_Appearing);

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse;
    if (ImGui::Begin("Package Standalone Game Project", &m_ShowPackageGameDialog, flags)) {
        ImGui::TextColored(ImVec4(0.24f, 0.54f, 0.96f, 1.0f), "Export Standalone Commercial Game");
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::InputText("Game Title", m_PackageGameName, sizeof(m_PackageGameName));
        ImGui::InputText("Developer / Studio", m_PackageAuthor, sizeof(m_PackageAuthor));
        ImGui::InputText("Startup Scene (.hela)", m_PackageStartupScene, sizeof(m_PackageStartupScene));
        ImGui::InputText("Export Destination Directory", m_PackageOutputDir, sizeof(m_PackageOutputDir));

        ImGui::Spacing();
        ImGui::TextDisabled("Target Platform:");
        ImGui::RadioButton("Windows 64-bit (Vulkan 1.3 + OpenGL Fallback)", &m_PackagePlatform, 0);
        ImGui::RadioButton("Android (Vulkan RHI - Experimental Stub / Requires NDK & Gradle)", &m_PackagePlatform, 1);
        if (m_PackagePlatform == 1) {
            ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.2f, 1.0f),
                               "Note: Android APK packaging is currently a stub; select Windows 64-bit for standalone export.");
        }

        ImGui::Spacing();
        const char* backendItems[] = {
            "Vulkan 1.3 (Auto-Fallback OpenGL)",
            "OpenGL 3.3 Core"
        };
        ImGui::Combo("Default Graphics Backend", &m_PackageGraphicsBackend, backendItems, IM_ARRAYSIZE(backendItems));

        ImGui::Spacing();
        ImGui::Checkbox("Lean Export (Used Assets Only)", &m_PackageLeanExport);
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Traces only models, textures, scripts, HUD, cutscenes & dialogues used by this scene (skips multi-GB unused assets).");
        }
        ImGui::Checkbox("Show Title Screen / Main Menu", &m_PackageShowMainMenu);
        ImGui::Checkbox("Start in Fullscreen Mode", &m_PackageFullscreen);
        ImGui::Checkbox("Play Cinematic Studio Splash Intro", &m_PackagePlayIntro);
        ImGui::Checkbox("Bundle Assets into Binary .hela_pak Archive", &m_PackageAsPak);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        if (ImGui::Button("PACKAGE STANDALONE GAME NOW", ImVec2(-1, 38))) {
            if (m_PackagePlatform == 0) {
                ExecutePackageWindows(scene);
            } else {
                ExecutePackageAndroid(scene);
            }
        }

        if (!m_PackageBuildStatus.empty()) {
            ImGui::Spacing();
            ImGui::TextColored(m_PackageBuildSuccess ? ImVec4(0.3f, 0.95f, 0.45f, 1.0f) : ImVec4(1.0f, 0.35f, 0.35f, 1.0f),
                               "%s", m_PackageBuildStatus.c_str());
            if (m_PackageBuildSuccess) {
                if (ImGui::Button("Open Export Folder in File Explorer", ImVec2(-1, 28))) {
#ifdef _WIN32
                    std::filesystem::path out = std::filesystem::path(m_PackageOutputDir) / m_PackageGameName;
                    std::error_code ec;
                    if (std::filesystem::exists(out, ec)) {
                        ShellExecuteW(nullptr, L"explore", out.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    } else {
                        ShowStatusMessage("Export folder not found.");
                    }
#else
                    std::string cmd = "xdg-open "" + std::string(m_PackageOutputDir) + "/" + m_PackageGameName + """;
                    (void)std::system(cmd.c_str());
#endif
                }
            }
        }

        ImGui::Spacing();
        ImGui::Separator();
        if (ImGui::Button("Cancel", ImVec2(100, 28))) {
            m_ShowPackageGameDialog = false;
        }
    }
    ImGui::End();
}

void EditorLayer::DrawSplashScreen(float deltaTime, AudioEngine* audio) {
    if (!m_ShowSplashScreen) return;

    m_SplashElapsedTime += deltaTime;

    if (m_SplashProgressOverride < 0.0f) {
        m_SplashScreenTimer -= deltaTime;
        if (m_SplashScreenTimer <= 0.0f) {
            m_ShowSplashScreen = false;
            if (m_StartupSplashToProjectManager) {
                m_StartupSplashToProjectManager = false;
                OpenProjectManager(true);
            }
            return;
        }

        // Hotkey skip: Space, Enter, Escape
        if (ImGui::IsKeyPressed(ImGuiKey_Space) || ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            m_ShowSplashScreen = false;
            if (m_StartupSplashToProjectManager) {
                m_StartupSplashToProjectManager = false;
                OpenProjectManager(true);
            }
            return;
        }
    }

    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* fgDrawList = ImGui::GetForegroundDrawList();

    // Smooth progress interpolation
    float targetProgress = (m_SplashProgressOverride >= 0.0f)
        ? m_SplashProgressOverride
        : (1.0f - std::clamp(m_SplashScreenTimer / m_SplashScreenTotalTime, 0.0f, 1.0f));
    if (m_SplashSmoothProgress < 0.0f) m_SplashSmoothProgress = 0.0f;
    float lerpSpeed = (targetProgress > m_SplashSmoothProgress) ? 8.5f : 14.0f;
    m_SplashSmoothProgress += (targetProgress - m_SplashSmoothProgress) * std::clamp(deltaTime * lerpSpeed, 0.03f, 0.5f);
    if (targetProgress >= 0.999f && std::abs(targetProgress - m_SplashSmoothProgress) < 0.015f) {
        m_SplashSmoothProgress = 1.0f;
    }
    float progress = std::clamp(m_SplashSmoothProgress, 0.0f, 1.0f);

    // Smooth fade-in
    m_SplashFadeAlpha = std::min(1.0f, m_SplashFadeAlpha + deltaTime * 6.0f);
    float alpha = m_SplashFadeAlpha;
    int alphaI = static_cast<int>(alpha * 255.0f);

    // Calculate 16:9 cinematic card dimensions (responsive clamp with prominent studio presence)
    const bool isStandaloneSplashWindow = (io.DisplaySize.x <= 1040.0f && io.DisplaySize.y <= 620.0f);
    float cardX = 0.0f, cardY = 0.0f, cardW = io.DisplaySize.x, cardH = io.DisplaySize.y, s = 1.0f;
    if (isStandaloneSplashWindow) {
        cardX = 0.0f;
        cardY = 0.0f;
        cardW = io.DisplaySize.x;
        cardH = io.DisplaySize.y;
        s = cardW / 960.0f;
    } else {
        // Solid dark cinematic studio backdrop (completely covers window with zero bleed-through)
        fgDrawList->AddRectFilled(ImVec2(0.0f, 0.0f), io.DisplaySize, IM_COL32(8, 10, 15, 255));
        ImVec2 screenCenter(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);
        float spotRadius = std::max(io.DisplaySize.x, io.DisplaySize.y) * 0.55f;
        fgDrawList->AddCircleFilled(screenCenter, spotRadius * 0.75f, IM_COL32(14, 24, 42, 35));

        float maxW = std::clamp(io.DisplaySize.x * 0.78f, 780.0f, 1040.0f);
        if (maxW > io.DisplaySize.x - 32.0f) {
            maxW = std::max(io.DisplaySize.x - 32.0f, 320.0f);
        }
        cardW = maxW;
        cardH = std::round(cardW * (9.0f / 16.0f));
        if (cardH > io.DisplaySize.y - 32.0f) {
            cardH = io.DisplaySize.y - 32.0f;
            cardW = std::round(cardH * (16.0f / 9.0f));
        }
        cardX = std::round((io.DisplaySize.x - cardW) * 0.5f);
        cardY = std::round((io.DisplaySize.y - cardH) * 0.5f);
        s = cardW / 960.0f;
    }

    ImVec2 cardP0(cardX, cardY);
    ImVec2 cardP1(cardX + cardW, cardY + cardH);
    const float cardRounding = isStandaloneSplashWindow ? 0.0f : (12.0f * s);

    if (!isStandaloneSplashWindow) {
        // Architectural Ambient Drop Shadow with Deep Slate/Cyan undertone
        fgDrawList->AddRectFilled(ImVec2(cardX - 18.0f * s, cardY - 10.0f * s + 12.0f * s),
                                  ImVec2(cardX + cardW + 18.0f * s, cardY + cardH + 18.0f * s + 12.0f * s),
                                  IM_COL32(2, 4, 8, 80), cardRounding + 12.0f * s);
        fgDrawList->AddRectFilled(ImVec2(cardX - 8.0f * s, cardY - 5.0f * s + 6.0f * s),
                                  ImVec2(cardX + cardW + 8.0f * s, cardY + cardH + 8.0f * s + 6.0f * s),
                                  IM_COL32(3, 6, 12, 140), cardRounding + 6.0f * s);
    }
#if defined(_WIN32)
    if (isStandaloneSplashWindow && m_Window && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        if (io.MousePos.y <= 48.0f * s) {
            HWND hwnd = glfwGetWin32Window(m_Window);
            if (hwnd) {
                ReleaseCapture();
                SendMessage(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
            }
        }
    }
#endif

    // Select dynamic background artwork
    std::shared_ptr<Texture2D> activeCover = nullptr;
    if (m_PendingIsTemplate) {
        if (m_PendingTemplateIdx == 0) {
            activeCover = Texture2D::GetOrLoad("assets/branding/template_third_person.jpg");
        } else if (m_PendingTemplateIdx == 1) {
            activeCover = Texture2D::GetOrLoad("assets/branding/template_first_person.jpg");
        } else if (m_PendingTemplateIdx == 2) {
            activeCover = Texture2D::GetOrLoad("assets/branding/template_blank.jpg");
        }
    }
    if (!activeCover) {
        activeCover = Texture2D::GetOrLoad("assets/branding/hela_engine_v040_cover.jpg");
    }
    if (!activeCover && m_SplashCoverTexture) {
        activeCover = m_SplashCoverTexture;
    }

    // Render 16:9 Artwork with 100% full vibrant clarity
    uintptr_t coverHandle = activeCover ? activeCover->GetOrCreateImGuiTextureHandle() : 0;
    if (coverHandle) {
        fgDrawList->AddImageRounded((ImTextureID)coverHandle,
                                    cardP0, cardP1,
                                    ImVec2(0, 0), ImVec2(1, 1),
                                    IM_COL32(255, 255, 255, 255), cardRounding);
    } else {
        fgDrawList->AddRectFilled(cardP0, cardP1, IM_COL32(14, 18, 26, 255), cardRounding);
    }

    // High-End Vignette Gradients for AAA Cinematic Contrast
    // 1. Subtle top scrim for brand & telemetry legibility (only 52px high, fades completely to 0)
    fgDrawList->AddRectFilledMultiColor(
        cardP0, ImVec2(cardX + cardW, cardY + 52.0f * s),
        IM_COL32(6, 8, 14, 150), IM_COL32(6, 8, 14, 150),
        IM_COL32(6, 8, 14, 0), IM_COL32(6, 8, 14, 0));

    // 2. Subtle bottom scrim (starts at 65% card height, fades to dark at bottom edge)
    float scrimStartY = cardY + cardH * 0.65f;
    fgDrawList->AddRectFilledMultiColor(
        ImVec2(cardX, scrimStartY), cardP1,
        IM_COL32(6, 9, 16, 0), IM_COL32(6, 9, 16, 0),
        IM_COL32(7, 10, 18, 220), IM_COL32(7, 10, 18, 220));

    // Architectural Borders
    fgDrawList->AddRect(cardP0, cardP1, IM_COL32(40, 52, 72, 210), cardRounding, 0, 1.2f * s);
    fgDrawList->AddRect(ImVec2(cardX + 1.0f, cardY + 1.0f), ImVec2(cardX + cardW - 1.0f, cardY + cardH - 1.0f),
                        IM_COL32(56, 189, 248, 45), cardRounding - 1.0f, 0, 1.0f);

    // Time-based animations
    float t = static_cast<float>(ImGui::GetTime());
    float pulse = 0.5f + 0.5f * std::sin(t * 3.5f);

    // Anamorphic Optical Lens Flare Streak along the Top Border
    float flareCenterX = cardX + cardW * 0.5f;
    float flareY = cardY + 1.0f;
    float flareHalfW = cardW * 0.38f;
    fgDrawList->AddLine(ImVec2(flareCenterX - flareHalfW, flareY), ImVec2(flareCenterX, flareY),
                        IM_COL32(56, 189, 248, 200), 1.5f * s);
    fgDrawList->AddLine(ImVec2(flareCenterX, flareY), ImVec2(flareCenterX + flareHalfW, flareY),
                        IM_COL32(56, 189, 248, 200), 1.5f * s);
    fgDrawList->AddCircleFilled(ImVec2(flareCenterX, flareY), (6.0f + pulse * 2.5f) * s,
                                IM_COL32(56, 189, 248, static_cast<int>(75 + pulse * 45)));
    fgDrawList->AddCircleFilled(ImVec2(flareCenterX, flareY), 2.2f * s,
                                IM_COL32(255, 255, 255, 255));

    // Fonts
    ImFont* fontHeader = m_FontHeader ? m_FontHeader : ImGui::GetFont();
    ImFont* fontBold = m_FontBold ? m_FontBold : ImGui::GetFont();
    ImFont* fontRegular = m_FontRegular ? m_FontRegular : ImGui::GetFont();
    ImFont* fontMono = m_FontMono ? m_FontMono : fontRegular;

    // =========================================================================
    // TOP HEADER BAR (Logo with Reticle, Brand Typography, Studio Badge & Telemetry)
    // =========================================================================
    float headPadX = 26.0f * s;
    float headY = cardY + 16.0f * s;
    float headLogoSize = 30.0f * s;

    // Glowing Aperture Ring & Lion Emblem
    ImVec2 headLogoCenter(cardX + headPadX + headLogoSize * 0.5f, headY + headLogoSize * 0.5f);
    fgDrawList->AddCircle(headLogoCenter, 18.0f * s, IM_COL32(56, 189, 248, static_cast<int>(85 * alpha)), 24, 1.2f * s);
    fgDrawList->AddCircleFilled(headLogoCenter, 15.0f * s, IM_COL32(14, 107, 217, static_cast<int>((40 + pulse * 35) * alpha)));

    // 4 Precision Ticks on Reticle
    float tickLen = 3.5f * s;
    fgDrawList->AddLine(ImVec2(headLogoCenter.x - 18.0f * s - tickLen, headLogoCenter.y),
                        ImVec2(headLogoCenter.x - 18.0f * s + 1.0f, headLogoCenter.y),
                        IM_COL32(56, 189, 248, static_cast<int>(180 * alpha)), 1.0f);
    fgDrawList->AddLine(ImVec2(headLogoCenter.x + 18.0f * s - 1.0f, headLogoCenter.y),
                        ImVec2(headLogoCenter.x + 18.0f * s + tickLen, headLogoCenter.y),
                        IM_COL32(56, 189, 248, static_cast<int>(180 * alpha)), 1.0f);
    fgDrawList->AddLine(ImVec2(headLogoCenter.x, headLogoCenter.y - 18.0f * s - tickLen),
                        ImVec2(headLogoCenter.x, headLogoCenter.y - 18.0f * s + 1.0f),
                        IM_COL32(56, 189, 248, static_cast<int>(180 * alpha)), 1.0f);
    fgDrawList->AddLine(ImVec2(headLogoCenter.x, headLogoCenter.y + 18.0f * s - 1.0f),
                        ImVec2(headLogoCenter.x, headLogoCenter.y + 18.0f * s + tickLen),
                        IM_COL32(56, 189, 248, static_cast<int>(180 * alpha)), 1.0f);

    if (uintptr_t logoTex = m_LogoTexture ? m_LogoTexture->GetOrCreateImGuiTextureHandle() : 0) {
        fgDrawList->AddImage((ImTextureID)logoTex,
                             ImVec2(cardX + headPadX, headY),
                             ImVec2(cardX + headPadX + headLogoSize, headY + headLogoSize),
                             ImVec2(0, 0), ImVec2(1, 1),
                             IM_COL32(255, 255, 255, alphaI));
    }

    const char* brandName = "HELA ENGINE";
    float titleX = cardX + headPadX + headLogoSize + 14.0f * s;
    fgDrawList->AddText(fontBold, fontBold->FontSize * 1.20f * s,
                        ImVec2(titleX, headY - 1.0f * s),
                        IM_COL32(255, 255, 255, alphaI), brandName);

    // Studio Pro Edition Badge Pill
    const char* verStr = "v0.4.0 STUDIO PRO";
    ImVec2 verSz = fontBold->CalcTextSizeA(fontBold->FontSize * 0.80f * s, FLT_MAX, -1.0f, verStr);
    float brandW = fontBold->CalcTextSizeA(fontBold->FontSize * 1.20f * s, FLT_MAX, -1.0f, brandName).x;
    float verX = titleX + brandW + 10.0f * s;
    float verY = headY;
    fgDrawList->AddRectFilled(ImVec2(verX - 6.0f * s, verY - 2.0f * s),
                              ImVec2(verX + verSz.x + 6.0f * s, verY + verSz.y + 2.0f * s),
                              IM_COL32(18, 26, 44, static_cast<int>(230 * alpha)), 4.0f * s);
    fgDrawList->AddRect(ImVec2(verX - 6.0f * s, verY - 2.0f * s),
                        ImVec2(verX + verSz.x + 6.0f * s, verY + verSz.y + 2.0f * s),
                        IM_COL32(56, 189, 248, static_cast<int>(180 * alpha)), 4.0f * s, 0, 1.0f);
    fgDrawList->AddText(fontBold, fontBold->FontSize * 0.80f * s,
                        ImVec2(verX, verY),
                        IM_COL32(56, 189, 248, alphaI), verStr);

    // Sub-title under Brand Name
    const char* subBrand = "NEXT-GENERATION REAL-TIME SIMULATION & CREATIVE STUDIO";
    fgDrawList->AddText(fontRegular, fontRegular->FontSize * 0.66f * s,
                        ImVec2(titleX, headY + fontBold->FontSize * 1.20f * s - 1.0f * s),
                        IM_COL32(148, 163, 184, alphaI), subBrand);

    // Top-Right Telemetry Badges (RHI, Arena, SIMD, Time)
    char timeStr[32];
    snprintf(timeStr, sizeof(timeStr), "T+%.1fs", m_SplashElapsedTime);
    
    std::string gpuChip = "DIRECTX 12 / OPENGL 4.5";
    if (glGetString && glfwGetCurrentContext() != nullptr) {
        if (const char* glRen = reinterpret_cast<const char*>(glGetString(GL_RENDERER))) {
            std::string r(glRen);
            if (r.find("Radeon") != std::string::npos || r.find("AMD") != std::string::npos) gpuChip = "AMD RADEON / OGL 4.5";
            else if (r.find("NVIDIA") != std::string::npos || r.find("GeForce") != std::string::npos || r.find("RTX") != std::string::npos) gpuChip = "NVIDIA RTX / OGL 4.5";
            else if (r.find("Intel") != std::string::npos) gpuChip = "INTEL ARC / OGL 4.5";
            else gpuChip = r.substr(0, 20);
        }
    }
    const char* telemetryBadges[] = {
        gpuChip.c_str(),
        "ZERO-GC 16MB",
        "SIMD AVX2"
    };

    float curBadgeRight = cardX + cardW - headPadX;
    // Draw Timer Badge first
    ImVec2 timeSz = fontMono->CalcTextSizeA(fontMono->FontSize * 0.78f * s, FLT_MAX, -1.0f, timeStr);
    float tBadgeW = timeSz.x + 12.0f * s;
    float tBadgeX = curBadgeRight - tBadgeW;
    float tBadgeY = headY + 3.0f * s;
    fgDrawList->AddRectFilled(ImVec2(tBadgeX, tBadgeY), ImVec2(tBadgeX + tBadgeW, tBadgeY + timeSz.y + 4.0f * s),
                              IM_COL32(16, 24, 38, static_cast<int>(220 * alpha)), 4.0f * s);
    fgDrawList->AddRect(ImVec2(tBadgeX, tBadgeY), ImVec2(tBadgeX + tBadgeW, tBadgeY + timeSz.y + 4.0f * s),
                        IM_COL32(56, 189, 248, static_cast<int>(120 * alpha)), 4.0f * s, 0, 1.0f);
    fgDrawList->AddText(fontMono, fontMono->FontSize * 0.78f * s,
                        ImVec2(tBadgeX + 6.0f * s, tBadgeY + 2.0f * s),
                        IM_COL32(56, 189, 248, alphaI), timeStr);
    curBadgeRight = tBadgeX - 8.0f * s;

    // Draw Architecture Chips
    for (int b = 2; b >= 0; --b) {
        const char* bText = telemetryBadges[b];
        ImVec2 bSz = fontRegular->CalcTextSizeA(fontRegular->FontSize * 0.76f * s, FLT_MAX, -1.0f, bText);
        float bW = bSz.x + 12.0f * s;
        float bX = curBadgeRight - bW;
        float bY = headY + 3.0f * s;
        fgDrawList->AddRectFilled(ImVec2(bX, bY), ImVec2(bX + bW, bY + bSz.y + 4.0f * s),
                                  IM_COL32(16, 20, 30, static_cast<int>(210 * alpha)), 4.0f * s);
        fgDrawList->AddRect(ImVec2(bX, bY), ImVec2(bX + bW, bY + bSz.y + 4.0f * s),
                            IM_COL32(42, 52, 72, static_cast<int>(170 * alpha)), 4.0f * s, 0, 1.0f);
        fgDrawList->AddText(fontRegular, fontRegular->FontSize * 0.76f * s,
                            ImVec2(bX + 6.0f * s, bY + 2.0f * s),
                            IM_COL32(186, 198, 218, alphaI), bText);
        curBadgeRight = bX - 6.0f * s;
    }

    // =========================================================================
    // 4-STAGE VISUAL PIPELINE STEPPER (Unreal Engine 5 & Blender Style)
    // =========================================================================
    struct StageStepDef {
        const char* name;
        const char* sub;
        float startThresh;
        float endThresh;
    };
    const StageStepDef pipelineSteps[4] = {
        {"CORE RHI",      "Hardware & Arena",      0.00f, 0.25f},
        {"SCENE GRAPH",   "Entities & Geometry",     0.25f, 0.55f},
        {"PBR SHADERS",   "SSAO & Soft Shadows",     0.55f, 0.88f},
        {"STUDIO READY",  "Physics & Viewport",      0.88f, 1.00f}
    };

    float stepperY = cardY + cardH * 0.525f;
    float stepPadX = 54.0f * s;
    float stepLeftX = cardX + stepPadX;
    float stepRightX = cardX + cardW - stepPadX;
    float stepSpan = (stepRightX - stepLeftX) / 3.0f;

    // Frosted Glass Capsule behind stepper (floats cleanly on the artwork)
    float capsulePadY = 16.0f * s;
    fgDrawList->AddRectFilled(
        ImVec2(stepLeftX - 22.0f * s, stepperY - capsulePadY),
        ImVec2(stepRightX + 22.0f * s, stepperY + 30.0f * s),
        IM_COL32(10, 14, 22, 175), 8.0f * s);
    fgDrawList->AddRect(
        ImVec2(stepLeftX - 22.0f * s, stepperY - capsulePadY),
        ImVec2(stepRightX + 22.0f * s, stepperY + 30.0f * s),
        IM_COL32(38, 54, 78, 140), 8.0f * s, 0, 1.0f);

    // Track connecting line
    fgDrawList->AddLine(ImVec2(stepLeftX, stepperY), ImVec2(stepRightX, stepperY),
                        IM_COL32(32, 42, 60, 210), 2.0f * s);
    float activeTrackLen = (stepRightX - stepLeftX) * std::min(1.0f, progress / 0.96f);
    if (activeTrackLen > 2.0f) {
        fgDrawList->AddLine(ImVec2(stepLeftX, stepperY), ImVec2(stepLeftX + activeTrackLen, stepperY),
                            IM_COL32(56, 189, 248, 230), 2.5f * s);
    }

    for (int st = 0; st < 4; ++st) {
        float nodeX = stepLeftX + st * stepSpan;
        ImVec2 nodeCenter(nodeX, stepperY);
        bool isDone = (progress >= (pipelineSteps[st].endThresh - 0.02f));
        bool isActive = !isDone && (progress >= pipelineSteps[st].startThresh);

        if (isDone) {
            // Emerald Completed Node with Soft Halo & Checkmark
            fgDrawList->AddCircleFilled(nodeCenter, 12.0f * s, IM_COL32(16, 185, 129, static_cast<int>(50 * alpha)));
            fgDrawList->AddCircleFilled(nodeCenter, 8.5f * s, IM_COL32(16, 185, 129, alphaI));
            fgDrawList->AddCircle(nodeCenter, 8.5f * s, IM_COL32(52, 211, 153, alphaI), 20, 1.2f * s);
            // Crisp Checkmark
            fgDrawList->AddLine(ImVec2(nodeX - 3.5f * s, stepperY), ImVec2(nodeX - 1.0f * s, stepperY + 2.5f * s),
                                IM_COL32(255, 255, 255, alphaI), 1.5f * s);
            fgDrawList->AddLine(ImVec2(nodeX - 1.0f * s, stepperY + 2.5f * s), ImVec2(nodeX + 3.5f * s, stepperY - 2.5f * s),
                                IM_COL32(255, 255, 255, alphaI), 1.5f * s);

            // Step Label
            ImVec2 lblSz = fontBold->CalcTextSizeA(fontBold->FontSize * 0.72f * s, FLT_MAX, -1.0f, pipelineSteps[st].name);
            fgDrawList->AddText(fontBold, fontBold->FontSize * 0.72f * s,
                                ImVec2(nodeX - lblSz.x * 0.5f, stepperY + 12.0f * s),
                                IM_COL32(52, 211, 153, alphaI), pipelineSteps[st].name);
            ImVec2 subSz = fontRegular->CalcTextSizeA(fontRegular->FontSize * 0.60f * s, FLT_MAX, -1.0f, pipelineSteps[st].sub);
            fgDrawList->AddText(fontRegular, fontRegular->FontSize * 0.60f * s,
                                ImVec2(nodeX - subSz.x * 0.5f, stepperY + 12.0f * s + lblSz.y + 1.0f * s),
                                IM_COL32(120, 140, 160, alphaI), pipelineSteps[st].sub);
        } else if (isActive) {
            // Electric Cyan Pulsating Active Node
            float radarRadius = (10.0f + pulse * 5.0f) * s;
            fgDrawList->AddCircleFilled(nodeCenter, radarRadius,
                                        IM_COL32(56, 189, 248, static_cast<int>((40 + pulse * 45) * alpha)));
            fgDrawList->AddCircleFilled(nodeCenter, 8.5f * s, IM_COL32(14, 107, 217, alphaI));
            fgDrawList->AddCircle(nodeCenter, 8.5f * s, IM_COL32(56, 189, 248, alphaI), 20, 1.8f * s);
            fgDrawList->AddCircleFilled(nodeCenter, 3.5f * s, IM_COL32(255, 255, 255, alphaI));

            // Step Label
            ImVec2 lblSz = fontBold->CalcTextSizeA(fontBold->FontSize * 0.72f * s, FLT_MAX, -1.0f, pipelineSteps[st].name);
            fgDrawList->AddText(fontBold, fontBold->FontSize * 0.72f * s,
                                ImVec2(nodeX - lblSz.x * 0.5f, stepperY + 12.0f * s),
                                IM_COL32(56, 189, 248, alphaI), pipelineSteps[st].name);
            ImVec2 subSz = fontRegular->CalcTextSizeA(fontRegular->FontSize * 0.60f * s, FLT_MAX, -1.0f, pipelineSteps[st].sub);
            fgDrawList->AddText(fontRegular, fontRegular->FontSize * 0.60f * s,
                                ImVec2(nodeX - subSz.x * 0.5f, stepperY + 12.0f * s + lblSz.y + 1.0f * s),
                                IM_COL32(186, 230, 253, alphaI), pipelineSteps[st].sub);
        } else {
            // Muted Pending Node
            fgDrawList->AddCircleFilled(nodeCenter, 7.0f * s, IM_COL32(20, 26, 38, alphaI));
            fgDrawList->AddCircle(nodeCenter, 7.0f * s, IM_COL32(38, 48, 68, alphaI), 20, 1.0f * s);
            fgDrawList->AddCircleFilled(nodeCenter, 2.5f * s, IM_COL32(50, 60, 80, alphaI));

            // Step Label
            ImVec2 lblSz = fontBold->CalcTextSizeA(fontBold->FontSize * 0.72f * s, FLT_MAX, -1.0f, pipelineSteps[st].name);
            fgDrawList->AddText(fontBold, fontBold->FontSize * 0.72f * s,
                                ImVec2(nodeX - lblSz.x * 0.5f, stepperY + 12.0f * s),
                                IM_COL32(100, 112, 130, alphaI), pipelineSteps[st].name);
            ImVec2 subSz = fontRegular->CalcTextSizeA(fontRegular->FontSize * 0.60f * s, FLT_MAX, -1.0f, pipelineSteps[st].sub);
            fgDrawList->AddText(fontRegular, fontRegular->FontSize * 0.60f * s,
                                ImVec2(nodeX - subSz.x * 0.5f, stepperY + 12.0f * s + lblSz.y + 1.0f * s),
                                IM_COL32(70, 80, 95, alphaI), pipelineSteps[st].sub);
        }
    }

    // =========================================================================
    // LOWER SECTION: LIVE PROJECT DETAILS & REAL-TIME PROGRESS
    // =========================================================================
    float contentX = cardX + 32.0f * s;
    float bottomPad = 18.0f * s;
    float footerH = 14.0f * s;
    float progressBarH = 7.0f * s;
    float progressBarW = cardW - 64.0f * s;
    float progressBarY = cardY + cardH - bottomPad - footerH - 12.0f * s - progressBarH;

    // Status / Phase determination
    const char* phaseText = "Initializing Engine Systems...";
    if (!m_SplashStatusOverride.empty()) {
        phaseText = m_SplashStatusOverride.c_str();
    } else if (progress < 0.25f) {
        phaseText = "Mounting Memory Arena, Loading PAK Archives & Initializing RHI Pipelines...";
    } else if (progress < 0.55f) {
        phaseText = "Deserializing World Entities, Meshes, PBR Textures & Materials...";
    } else if (progress < 0.88f) {
        phaseText = "Precompiling PBR Shader Permutations, PCSS Soft Shadows & SSAO...";
    } else if (progress < 0.98f) {
        phaseText = "Initializing Jolt Physics Simulation, 3D Audio Streams & Viewport Camera...";
    } else {
        phaseText = "All Engine Systems Initialized - HELA Studio Editor Ready";
    }

    // Determine launch state label and active project title
    std::string projectTitle = m_SplashProjectTitle;
    if (projectTitle.empty()) {
        projectTitle = m_PendingIsTemplate ? "New Game Template" : "Hela Studio Sandbox";
    }

    std::string projectPath = m_SplashProjectPath;
    if (projectPath.empty() && m_PendingProjectPath.empty()) {
        projectPath = "assets/scenes/third_person_starter.hela";
    } else if (projectPath.empty()) {
        projectPath = m_PendingProjectPath;
    }

    // Project Launch Mode Pill
    const char* modeLabel = m_PendingIsTemplate ? "TEMPLATE INITIALIZATION"
                          : (!m_SplashProjectTitle.empty() ? "PROJECT LOADING" : "SYSTEM INITIALIZATION");
    ImU32 modeCol = m_PendingIsTemplate ? IM_COL32(13, 148, 136, 255)
                  : (!m_SplashProjectTitle.empty() ? IM_COL32(14, 107, 217, 255) : IM_COL32(124, 58, 237, 255));

    float detailsY = progressBarY - 80.0f * s;

    // Mode Pill
    ImVec2 modeSz = fontBold->CalcTextSizeA(fontBold->FontSize * 0.74f * s, FLT_MAX, -1.0f, modeLabel);
    float pillPadX = 8.0f * s, pillPadY = 2.0f * s;
    fgDrawList->AddRectFilled(ImVec2(contentX, detailsY),
                              ImVec2(contentX + modeSz.x + pillPadX * 2.0f, detailsY + modeSz.y + pillPadY * 2.0f),
                              IM_COL32(18, 24, 38, static_cast<int>(230 * alpha)), 4.0f * s);
    fgDrawList->AddRect(ImVec2(contentX, detailsY),
                        ImVec2(contentX + modeSz.x + pillPadX * 2.0f, detailsY + modeSz.y + pillPadY * 2.0f),
                        modeCol, 4.0f * s, 0, 1.0f);
    fgDrawList->AddText(fontBold, fontBold->FontSize * 0.74f * s,
                        ImVec2(contentX + pillPadX, detailsY + pillPadY),
                        modeCol, modeLabel);

    // Large Bold Project Title (Unreal / Flax style)
    float titleY = detailsY + modeSz.y + pillPadY * 2.0f + 3.0f * s;
    float bigTitleFontSize = fontHeader->FontSize * 1.25f * s;
    // Drop shadow under title
    fgDrawList->AddText(fontHeader, bigTitleFontSize,
                        ImVec2(contentX + 1.5f * s, titleY + 1.5f * s),
                        IM_COL32(0, 0, 0, static_cast<int>(210 * alpha)), projectTitle.c_str());
    fgDrawList->AddText(fontHeader, bigTitleFontSize,
                        ImVec2(contentX, titleY),
                        IM_COL32(255, 255, 255, alphaI), projectTitle.c_str());

    // Project / Scene File Path Row
    float pathY = titleY + bigTitleFontSize + 2.0f * s;
    std::string pathDisplay = std::string(ICON_FA_FOLDER_OPEN) + "  " + projectPath;
    fgDrawList->AddText(fontRegular, fontRegular->FontSize * 0.82f * s,
                        ImVec2(contentX, pathY),
                        IM_COL32(156, 163, 175, alphaI), pathDisplay.c_str());

    // Live Operational Phase Status with Rotating Sync Icon
    float phaseY = pathY + fontRegular->FontSize * 0.82f * s + 3.0f * s;
    std::string phaseDisplay = std::string(ICON_FA_SYNC) + "  " + phaseText;
    fgDrawList->AddText(fontBold, fontBold->FontSize * 0.86f * s,
                        ImVec2(contentX, phaseY),
                        IM_COL32(56, 189, 248, alphaI), phaseDisplay.c_str());

    // Right Column: Live Progress Percentage & Real-Time Engine Telemetry
    int pct = static_cast<int>(std::round(progress * 100.0f));
    std::string pctStr = std::to_string(pct) + "%";
    float bigPctFontSize = fontHeader->FontSize * 1.65f * s;
    ImVec2 pctSz = fontHeader->CalcTextSizeA(bigPctFontSize, FLT_MAX, -1.0f, pctStr.c_str());
    float pctX = cardX + cardW - 32.0f * s - pctSz.x;
    float pctY = detailsY + 2.0f * s;

    // Glowing percentage text
    fgDrawList->AddText(fontHeader, bigPctFontSize,
                        ImVec2(pctX + 1.5f * s, pctY + 1.5f * s),
                        IM_COL32(0, 0, 0, static_cast<int>(200 * alpha)), pctStr.c_str());
    fgDrawList->AddText(fontHeader, bigPctFontSize,
                        ImVec2(pctX, pctY),
                        IM_COL32(224, 242, 254, alphaI), pctStr.c_str());

    // Small status tag below percentage
    const char* pctTag = (pct >= 100) ? "100% ONLINE" : "ASSET STREAMING";
    ImVec2 pctTagSz = fontRegular->CalcTextSizeA(fontRegular->FontSize * 0.72f * s, FLT_MAX, -1.0f, pctTag);
    float pctTagX = cardX + cardW - 32.0f * s - pctTagSz.x;
    float pctTagY = pctY + bigPctFontSize - 2.0f * s;
    fgDrawList->AddText(fontRegular, fontRegular->FontSize * 0.72f * s,
                        ImVec2(pctTagX, pctTagY),
                        (pct >= 100) ? IM_COL32(52, 211, 153, alphaI) : IM_COL32(148, 163, 184, alphaI),
                        pctTag);

    // Monospace memory/arena readout with real live scene graph telemetry
    char arenaTag[64];
    size_t liveActorCount = 0;
    if (m_ActiveScene) {
        liveActorCount = m_ActiveScene->GetEntities().size();
    } else if (m_ActiveRenderer && m_ActiveRenderer->GetScene()) {
        liveActorCount = m_ActiveRenderer->GetScene()->GetEntities().size();
    }
    if (liveActorCount > 0) {
        snprintf(arenaTag, sizeof(arenaTag), "ARENA: 16MB | ACTORS: %zu | JOLT: OK", liveActorCount);
    } else {
        snprintf(arenaTag, sizeof(arenaTag), "ARENA: 16MB | SUBSYSTEMS: ONLINE");
    }
    ImVec2 arenaSz = fontMono->CalcTextSizeA(fontMono->FontSize * 0.68f * s, FLT_MAX, -1.0f, arenaTag);
    float arenaX = cardX + cardW - 32.0f * s - arenaSz.x;
    float arenaY = pctTagY + pctTagSz.y + 2.0f * s;
    fgDrawList->AddText(fontMono, fontMono->FontSize * 0.68f * s,
                        ImVec2(arenaX, arenaY),
                        IM_COL32(110, 125, 145, alphaI), arenaTag);

    // =========================================================================
    // PROGRESS BAR (Full width, gradient fill, ambient bloom, shimmer & particles)
    // =========================================================================
    float barX = contentX;
    float barY = progressBarY;
    float barW = progressBarW;
    float barH = progressBarH;

    // Background track groove
    fgDrawList->AddRectFilled(ImVec2(barX, barY), ImVec2(barX + barW, barY + barH),
                              IM_COL32(16, 20, 30, static_cast<int>(240 * alpha)), 3.5f * s);
    fgDrawList->AddRect(ImVec2(barX, barY), ImVec2(barX + barW, barY + barH),
                        IM_COL32(38, 48, 68, static_cast<int>(180 * alpha)), 3.5f * s, 0, 1.0f);

    if (progress > 0.005f) {
        float fillW = barW * progress;

        // Ambient Bloom Reflection directly underneath the bar (Optical Realism)
        fgDrawList->AddRectFilledMultiColor(
            ImVec2(barX, barY + barH), ImVec2(barX + fillW, barY + barH + 12.0f * s),
            IM_COL32(56, 189, 248, static_cast<int>(45 * alpha)), IM_COL32(56, 189, 248, static_cast<int>(45 * alpha)),
            IM_COL32(56, 189, 248, 0), IM_COL32(56, 189, 248, 0));

        // Sapphire to Cyan to Ice White Multi-stop Gradient Bar
        fgDrawList->AddRectFilledMultiColor(
            ImVec2(barX, barY), ImVec2(barX + fillW, barY + barH),
            IM_COL32(14, 107, 217, alphaI), IM_COL32(56, 189, 248, alphaI),
            IM_COL32(56, 189, 248, alphaI), IM_COL32(14, 107, 217, alphaI));

        // Animated Specular Shimmer Sweep
        float sweepPeriod = 2.0f;
        float sweepPhase = std::fmod(t, sweepPeriod) / sweepPeriod;
        float sweepX = barX + sweepPhase * (fillW + 80.0f * s) - 40.0f * s;
        if (sweepX >= barX && sweepX <= barX + fillW) {
            fgDrawList->AddCircleFilled(ImVec2(sweepX, barY + barH * 0.5f), 12.0f * s,
                                        IM_COL32(255, 255, 255, static_cast<int>(80 * alpha)));
        }

        // Glowing Leading Edge Dual Particle
        ImVec2 leaderPos(barX + fillW, barY + barH * 0.5f);
        fgDrawList->AddCircleFilled(leaderPos, 8.0f * s,
                                    IM_COL32(56, 189, 248, static_cast<int>((75 + pulse * 35) * alpha)));
        fgDrawList->AddCircleFilled(leaderPos, 3.5f * s, IM_COL32(224, 242, 254, alphaI));

        // Sonar ripple pulse when near completion
        if (progress >= 0.95f) {
            float ripple = std::fmod(t * 3.0f, 1.0f);
            fgDrawList->AddCircle(leaderPos, (8.0f + ripple * 14.0f) * s,
                                  IM_COL32(56, 189, 248, static_cast<int>((1.0f - ripple) * 120 * alpha)), 16, 1.0f);
        }
    }

    // =========================================================================
    // BOTTOM FOOTER BAR (Live Indicator, Credits & Engine Core Details)
    // =========================================================================
    float footerY = barY + barH + 9.0f * s;

    // Green Live Status Dot + Location
    fgDrawList->AddCircleFilled(ImVec2(contentX + 3.0f * s, footerY + 5.0f * s), 3.0f * s,
                                IM_COL32(16, 185, 129, alphaI));
    const char* footerLeft = "  HELA Studios // Ratnapura, Sri Lanka";
    fgDrawList->AddText(fontRegular, fontRegular->FontSize * 0.76f * s,
                        ImVec2(contentX + 8.0f * s, footerY),
                        IM_COL32(130, 140, 155, alphaI), footerLeft);

    const char* footerCenter = "Director & Lead Architect: Risindu Sanuthaka";
    ImVec2 fcSz = fontRegular->CalcTextSizeA(fontRegular->FontSize * 0.76f * s, FLT_MAX, -1.0f, footerCenter);
    fgDrawList->AddText(fontRegular, fontRegular->FontSize * 0.76f * s,
                        ImVec2(cardX + (cardW - fcSz.x) * 0.5f, footerY),
                        IM_COL32(150, 165, 185, alphaI), footerCenter);

    if (m_SplashProgressOverride < 0.0f) {
        const char* skipHint = "Press [ Space ] or [ Esc ] to Skip";
        ImVec2 frSz = fontRegular->CalcTextSizeA(fontRegular->FontSize * 0.76f * s, FLT_MAX, -1.0f, skipHint);
        fgDrawList->AddText(fontRegular, fontRegular->FontSize * 0.76f * s,
                            ImVec2(cardX + cardW - 32.0f * s - frSz.x, footerY),
                            IM_COL32(251, 191, 36, alphaI), skipHint);
    } else {
        const char* coreStamp = "C++20 SIMULATION CORE // ZERO-GC TASK GRAPH";
        ImVec2 frSz = fontRegular->CalcTextSizeA(fontRegular->FontSize * 0.76f * s, FLT_MAX, -1.0f, coreStamp);
        fgDrawList->AddText(fontRegular, fontRegular->FontSize * 0.76f * s,
                            ImVec2(cardX + cardW - 32.0f * s - frSz.x, footerY),
                            IM_COL32(120, 130, 145, alphaI), coreStamp);
    }
}

void EditorLayer::SetBorderlessSplash(bool /*active*/) noexcept {
    // Keep window stable and decorated across all platforms and GPU drivers.
    // Dynamic decoration stripping on active Vulkan/OpenGL swapchains can cause driver window recreation or close.
}

void EditorLayer::QueueProjectLaunch(const std::string& path, const std::string& title, int focusID) {
    m_PendingProjectLaunch = true;
    m_PendingIsTemplate = false;
    m_PendingProjectPath = path;
    m_PendingProjectTitle = title;
    m_PendingProjectFocusID = focusID;
    m_PendingLaunchStage = 1;
    m_PendingStageTimer = 0.0f;
    m_ShowProjectManager = false;
    m_ProjectManagerStartupMode = false;
    m_ShowSplashScreen = true;
    m_SplashProjectTitle = title;
    m_SplashProjectPath = path;
    m_SplashSmoothProgress = 0.0f;
    m_SplashFadeAlpha = 1.0f;
    m_SplashElapsedTime = 0.0f;
    m_SplashProgressOverride = 0.08f;
    SetBorderlessSplash(true);

    std::string gpuName = "OpenGL 4.5 Subsystem";
    if (glGetString && glfwGetCurrentContext() != nullptr) {
        if (const char* glRen = reinterpret_cast<const char*>(glGetString(GL_RENDERER))) {
            gpuName = glRen;
        }
    }
    m_SplashStatusOverride = "[RHI] Hardware Queues Online: " + gpuName + " | Arena: 16 MB Committed";
    if (m_Window) {
        glfwSetWindowTitle(m_Window, ("Hela Engine 0.4.0 - Studio Editor - " + title).c_str());
    }
}

void EditorLayer::QueueTemplateLaunch(int templateIdx, const std::string& projectName, const std::string& fullPath) {
    m_PendingProjectLaunch = true;
    m_PendingIsTemplate = true;
    m_PendingTemplateIdx = templateIdx;
    m_PendingProjectPath = fullPath;
    m_PendingProjectTitle = projectName;
    m_PendingProjectFocusID = -1;
    m_PendingLaunchStage = 1;
    m_PendingStageTimer = 0.0f;
    m_ShowProjectManager = false;
    m_ProjectManagerStartupMode = false;
    m_ShowSplashScreen = true;
    m_SplashProjectTitle = projectName;
    m_SplashProjectPath = fullPath.empty() ? ("assets/projects/" + projectName) : fullPath;
    m_SplashSmoothProgress = 0.0f;
    m_SplashFadeAlpha = 1.0f;
    m_SplashElapsedTime = 0.0f;
    m_SplashProgressOverride = 0.08f;
    m_SplashStatusOverride = "[Template Engine] Initializing " + projectName + " Subsystems...";
    SetBorderlessSplash(true);
    if (m_Window) {
        glfwSetWindowTitle(m_Window, ("Hela Engine 0.4.0 - Studio Editor - " + projectName).c_str());
    }
}

void EditorLayer::ProcessPendingProjectLaunch(Scene* scene, Renderer3D* renderer, Camera3D& camera, std::function<void()> initRuntimeCallback) {
    if (!m_PendingProjectLaunch || !scene) return;
    m_ActiveScene = scene;
    if (renderer) m_ActiveRenderer = renderer;

    m_PendingStageTimer += 0.016f;

    if (m_PendingLaunchStage == 1) {
        // Stage 1: Hardware RHI & Linear Memory Arena (0.08 -> 0.25)
        std::string gpuName = "OpenGL 4.5 Core Subsystem";
        if (glGetString && glfwGetCurrentContext() != nullptr) {
            if (const char* glRen = reinterpret_cast<const char*>(glGetString(GL_RENDERER))) {
                gpuName = glRen;
            }
        }
        float stageDuration = 0.26f;
        float stageT = std::clamp(m_PendingStageTimer / stageDuration, 0.0f, 1.0f);
        m_SplashProgressOverride = 0.08f + stageT * 0.17f;
        m_SplashStatusOverride = "[RHI] Hardware Queues Online: " + gpuName + " | Arena: 16 MB Committed";

        if (m_PendingStageTimer >= stageDuration && m_SplashSmoothProgress >= 0.20f) {
            m_PendingLaunchStage = 2;
            m_PendingStageTimer = 0.0f;
        }
    } else if (m_PendingLaunchStage == 2) {
        // Stage 2: Scene & Entity Deserialization / Template Assembly (0.25 -> 0.55)
        if (m_PendingStageTimer <= 0.02f) {
            if (m_PendingIsTemplate) {
                if (m_PendingTemplateIdx == 0) {
                    scene->CreateThirdPersonStarterTemplate();
                    camera.SetPosition({0.0f, 2.8f, 9.0f});
                    camera.SetRotation(-90.0f, -14.0f);
                } else if (m_PendingTemplateIdx == 1) {
                    scene->CreateFirstPersonStarterTemplate();
                    camera.SetPosition({0.0f, 1.75f, 4.0f});
                    camera.SetRotation(-90.0f, 0.0f);
                } else {
                    scene->CreateBlankPlaygroundTemplate();
                    camera.SetPosition({0.0f, 1.20f, 8.0f});
                    camera.SetRotation(-90.0f, -4.0f);
                }
                if (!m_PendingProjectPath.empty()) {
                    std::error_code ec;
                    const std::filesystem::path sceneFile(m_PendingProjectPath);
                    const std::filesystem::path projectDir = (sceneFile.parent_path().filename() == "Scenes")
                        ? sceneFile.parent_path().parent_path()
                        : sceneFile.parent_path();
                    if (!projectDir.empty()) {
                        std::filesystem::create_directories(projectDir / "Scenes", ec);
                        std::filesystem::create_directories(projectDir / "Scripts", ec);
                        std::filesystem::create_directories(projectDir / "Assets", ec);
                        const std::filesystem::path manifestPath = projectDir / "project.hela_proj";
                        std::ofstream projOut(manifestPath, std::ios::out | std::ios::trunc);
                        if (projOut.is_open()) {
                            std::string relScene = std::filesystem::relative(sceneFile, projectDir, ec).generic_string();
                            if (relScene.empty()) relScene = sceneFile.filename().generic_string();
                            projOut << "Name=" << (m_PendingProjectTitle.empty() ? projectDir.filename().string() : m_PendingProjectTitle) << "\n";
                            projOut << "StartupScene=" << relScene << "\n";
                            projOut << "TemplateIdx=" << m_PendingTemplateIdx << "\n";
                            projOut << "EngineVersion=0.4.0\n";
                        }
                    }
                    SceneSerializer::Save(m_PendingProjectPath, *scene);
                    scene->SetCurrentScenePath(m_PendingProjectPath);
                    RememberProjectPath(m_PendingProjectPath);
                }
                camera.SetFlyMode(true);
                camera.SetThirdPerson(false);
                scene->SetState(SceneState::Edit);
                ShowStatusMessage("Created Template: " + m_PendingProjectTitle);
                AddLog("OK", "Initialized Project: " + m_PendingProjectTitle, ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
            } else {
                if (SceneSerializer::Load(m_PendingProjectPath, *scene)) {
                    scene->SetCurrentScenePath(m_PendingProjectPath);
                    if (m_PendingProjectFocusID >= 0) m_SelectedEntityID = m_PendingProjectFocusID;
                    if (m_ActiveRenderer) {
                        m_ActiveRenderer->SetScene(std::shared_ptr<Scene>(scene, [](Scene*){}));
                        m_ActiveRenderer->SyncPhysicsEnvironment();
                    }
                    camera.SetFlyMode(true);
                    camera.SetThirdPerson(false);
                    scene->SetState(SceneState::Edit);
                    RememberProjectPath(m_PendingProjectPath);
                    ShowStatusMessage("Launched Project: " + m_PendingProjectTitle);
                    AddLog("OK", "Launched Project from Hub: " + m_PendingProjectPath, ImVec4(0.3f, 0.95f, 0.45f, 1.0f));
                } else {
                    AddLog("ERROR", "Failed to load project: " + m_PendingProjectPath, ImVec4(1.0f, 0.3f, 0.3f, 1.0f));
                }
            }
        }

        const auto& entities = scene->GetEntities();
        size_t totalActors = entities.size();
        float stageDuration = 0.40f;
        float stageT = std::clamp(m_PendingStageTimer / stageDuration, 0.0f, 1.0f);
        m_SplashProgressOverride = 0.25f + stageT * 0.30f;

        if (totalActors > 0) {
            size_t curIdx = std::min(totalActors, static_cast<size_t>(stageT * static_cast<float>(totalActors)) + 1);
            const std::string& actorName = entities[curIdx - 1].Tag.Tag;
            if (m_PendingIsTemplate) {
                m_SplashStatusOverride = "[Template Actor " + std::to_string(curIdx) + "/" + std::to_string(totalActors) + "] Spawned " + actorName;
            } else {
                m_SplashStatusOverride = "[Actor " + std::to_string(curIdx) + "/" + std::to_string(totalActors) + "] Loaded " + actorName;
            }
        } else {
            m_SplashStatusOverride = "[Scene Graph] World Entities Online (0 Actors)";
        }

        if (m_PendingStageTimer >= stageDuration && m_SplashSmoothProgress >= 0.50f) {
            m_PendingLaunchStage = 3;
            m_PendingStageTimer = 0.0f;
        }
    } else if (m_PendingLaunchStage == 3) {
        // Stage 3: PBR Shaders, PCSS & SSAO Pipelines (0.55 -> 0.88)
        if (m_PendingStageTimer <= 0.02f && initRuntimeCallback) {
            initRuntimeCallback();
            initRuntimeCallback = nullptr;
        }
        float stageDuration = 0.36f;
        float stageT = std::clamp(m_PendingStageTimer / stageDuration, 0.0f, 1.0f);
        m_SplashProgressOverride = 0.55f + stageT * 0.33f;
        if (stageT < 0.35f) {
            m_SplashStatusOverride = "[Shaders] Precompiling PBR ForwardPass, Cascaded Shadows & PCSS...";
        } else if (stageT < 0.70f) {
            m_SplashStatusOverride = "[PostFX] Initializing SSAO Framebuffers & ACES Film Tonemapper...";
        } else {
            m_SplashStatusOverride = "[Pipelines] Precompiled PBR Shaders & Dynamic Render Passes Online";
        }

        if (m_PendingStageTimer >= stageDuration && m_SplashSmoothProgress >= 0.82f) {
            m_PendingLaunchStage = 4;
            m_PendingStageTimer = 0.0f;
        }
    } else if (m_PendingLaunchStage == 4) {
        // Stage 4: Jolt Physics & Viewport Camera (0.88 -> 1.00)
        if (renderer) {
            renderer->SyncPhysicsEnvironment();
        }
        float stageDuration = 0.28f;
        float stageT = std::clamp(m_PendingStageTimer / stageDuration, 0.0f, 1.0f);
        m_SplashProgressOverride = 0.88f + stageT * 0.12f;
        if (stageT < 0.5f) {
            m_SplashStatusOverride = "[Physics] Jolt Character Virtual Controller & Rigid Bodies Online";
        } else {
            m_SplashStatusOverride = "[Audio & Viewport] 3D Spatial Audio Streams & Studio Viewport Ready";
        }

        if (m_PendingStageTimer >= stageDuration) {
            m_SplashProgressOverride = 1.0f;
            m_SplashStatusOverride = "All Engine Systems Initialized - HELA Studio Editor Ready";
            m_PendingLaunchStage = 5;
            m_PendingStageTimer = 0.0f;
        }
    } else if (m_PendingLaunchStage == 5) {
        // Stage 5: Final completion pause, smooth transition into Editor
        m_SplashProgressOverride = 1.0f;
        m_SplashStatusOverride = "All Engine Systems Initialized - HELA Studio Editor Ready";
        if (m_PendingStageTimer >= 0.30f && m_SplashSmoothProgress >= 0.98f) {
            if (m_Window) {
                glfwMaximizeWindow(m_Window);
                glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            }
            CloseSplashScreen();
            m_PendingProjectLaunch = false;
            m_PendingLaunchStage = 0;
            m_PendingStageTimer = 0.0f;
        }
    }
}

void EditorLayer::OpenProjectManager(bool startupMode) {
    SetBorderlessSplash(false);
    m_ShowProjectManager = true;
    m_ProjectManagerStartupMode = startupMode;
    m_Visible = true;
    if (m_Window) {
        glfwRestoreWindow(m_Window);
        GLFWmonitor* primaryMon = glfwGetPrimaryMonitor();
        if (primaryMon) {
            int workX = 0, workY = 0, workW = 0, workH = 0;
            glfwGetMonitorWorkarea(primaryMon, &workX, &workY, &workW, &workH);
            if (workW > 0 && workH > 0) {
                int targetW = std::min(1240, workW - 40);
                int targetH = std::min(740, workH - 40);
                glfwSetWindowSize(m_Window, targetW, targetH);
                glfwSetWindowPos(m_Window, workX + (workW - targetW) / 2, workY + (workH - targetH) / 2);
            }
        }
        glfwSetWindowTitle(m_Window, "HELA - Project Browser");
    }
}

void EditorLayer::CloseProjectManager() {
    m_ShowProjectManager = false;
    m_ProjectManagerStartupMode = false;
    ImGui::ClearActiveID();
    ImGui::SetWindowFocus(nullptr);
    if (m_Window) {
        glfwMaximizeWindow(m_Window);
        glfwSetWindowTitle(m_Window, "Hela Engine 0.4.0 - Studio Editor");
        glfwSetInputMode(m_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    }
}

void EditorLayer::DrawProjectManager(Scene* scene, Renderer3D* renderer, Camera3D& camera) {
    if (!m_ShowProjectManager) return;

    ImGuiIO& io = ImGui::GetIO();

    // Hotkey: Escape closes Hub and enters editor
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        CloseProjectManager();
        if (scene && scene->GetCurrentScenePath().empty()) scene->CreateEmptySandboxScene();
        return;
    }

    // Only two pages remain: 0 = Recent Projects, 1 = New Project
    if (m_ProjectManagerTab < 0 || m_ProjectManagerTab > 1) m_ProjectManagerTab = 0;

    // Lazy load template preview textures
    static std::shared_ptr<Texture2D> s_ThumbTP = nullptr;
    static std::shared_ptr<Texture2D> s_ThumbFP = nullptr;
    static std::shared_ptr<Texture2D> s_ThumbBlank = nullptr;
    static std::shared_ptr<Texture2D> s_ThumbCover = nullptr;
    static bool s_ThumbsLoaded = false;
    if (!s_ThumbsLoaded) {
        s_ThumbTP    = Texture2D::GetOrLoad("assets/branding/template_third_person.jpg");
        s_ThumbFP    = Texture2D::GetOrLoad("assets/branding/template_first_person.jpg");
        s_ThumbBlank = Texture2D::GetOrLoad("assets/branding/template_blank.jpg");
        s_ThumbCover = Texture2D::GetOrLoad("assets/branding/hela_engine_v040_cover.jpg");
        s_ThumbsLoaded = true;
    }

    // ---------------------------------------------------------------------
    // Design tokens (neutral graphite + single blue accent)
    // ---------------------------------------------------------------------
    const ImU32 cPanel     = IM_COL32(19, 21, 26, 255);
    const ImU32 cCard      = IM_COL32(25, 27, 34, 255);
    const ImU32 cCardHover = IM_COL32(31, 34, 43, 255);
    const ImU32 cBorder    = IM_COL32(39, 42, 53, 255);
    const ImU32 cAccent    = IM_COL32(0, 121, 242, 255);
    const ImU32 cText      = IM_COL32(236, 238, 244, 255);
    const ImU32 cTextDim   = IM_COL32(152, 157, 170, 255);
    const ImU32 cTextMute  = IM_COL32(106, 111, 124, 255);

    // Object-fit: cover image drawing
    auto drawCroppedImage = [&](ImDrawList* dList, std::shared_ptr<Texture2D> tex, const ImVec2& minPos, const ImVec2& maxPos, int fallbackIcon, float rounding, ImDrawFlags roundFlags) {
        float rectW = maxPos.x - minPos.x;
        float rectH = maxPos.y - minPos.y;
        uintptr_t handle = (tex ? tex->GetOrCreateImGuiTextureHandle() : 0);

        if (tex && handle != 0 && tex->GetWidth() > 0 && tex->GetHeight() > 0) {
            float srcAspect = static_cast<float>(tex->GetWidth()) / static_cast<float>(tex->GetHeight());
            float targetAspect = rectW / rectH;
            ImVec2 uv0(0.0f, 0.0f), uv1(1.0f, 1.0f);
            if (targetAspect > srcAspect) {
                float delta = (1.0f - srcAspect / targetAspect) * 0.5f;
                uv0 = ImVec2(0.0f, delta);
                uv1 = ImVec2(1.0f, 1.0f - delta);
            } else {
                float delta = (1.0f - targetAspect / srcAspect) * 0.5f;
                uv0 = ImVec2(delta, 0.0f);
                uv1 = ImVec2(1.0f - delta, 1.0f);
            }
            dList->AddImageRounded((ImTextureID)handle, minPos, maxPos, uv0, uv1, IM_COL32_WHITE, rounding, roundFlags);
        } else {
            dList->AddRectFilledMultiColor(minPos, maxPos, IM_COL32(30, 34, 46, 255), IM_COL32(30, 34, 46, 255), IM_COL32(16, 18, 24, 255), IM_COL32(16, 18, 24, 255));
            const char* pIcon = (fallbackIcon == 0) ? ICON_FA_USER :
                                (fallbackIcon == 1) ? ICON_FA_CROSSHAIRS :
                                (fallbackIcon == 2) ? ICON_FA_MAGIC :
                                (fallbackIcon == 3) ? ICON_FA_CUBE : ICON_FA_FILM;
            ImVec2 pSz = ImGui::CalcTextSize(pIcon);
            dList->AddText(ImVec2(minPos.x + (rectW - pSz.x) * 0.5f, minPos.y + (rectH - pSz.y) * 0.5f), IM_COL32(120, 130, 155, 255), pIcon);
        }
    };

    const float s = std::clamp(std::min(io.DisplaySize.x / 1240.0f, io.DisplaySize.y / 740.0f), 0.88f, 1.25f);

    auto uiButton = [&](const char* label, ImVec2 size, bool primary) {
        ImGui::PushStyleColor(ImGuiCol_Button,        primary ? ImVec4(0.000f, 0.475f, 0.949f, 1.0f) : ImVec4(0.115f, 0.125f, 0.155f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, primary ? ImVec4(0.140f, 0.560f, 1.000f, 1.0f) : ImVec4(0.170f, 0.185f, 0.225f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  primary ? ImVec4(0.000f, 0.390f, 0.800f, 1.0f) : ImVec4(0.090f, 0.100f, 0.125f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text,          primary ? ImVec4(1.0f, 1.0f, 1.0f, 1.0f) : ImVec4(0.88f, 0.90f, 0.95f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Border,        ImVec4(0.19f, 0.21f, 0.27f, 1.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 7.0f * s);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, primary ? 0.0f : 1.0f);
        if (primary && m_FontBold) ImGui::PushFont(m_FontBold);
        bool r = ImGui::Button(label, size);
        if (primary && m_FontBold) ImGui::PopFont();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(5);
        return r;
    };

    auto pushBold = [&]() { if (m_FontBold) ImGui::PushFont(m_FontBold); };
    auto popBold  = [&]() { if (m_FontBold) ImGui::PopFont(); };

    auto sectionTitle = [&](const char* title, const char* subtitle) {
        if (m_FontHeader) ImGui::PushFont(m_FontHeader);
        else pushBold();
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(cText));
        ImGui::SetWindowFontScale(1.25f);
        ImGui::TextUnformatted(title);
        ImGui::SetWindowFontScale(1.0f);
        ImGui::PopStyleColor();
        if (m_FontHeader) ImGui::PopFont();
        else popBold();
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(cTextDim));
        ImGui::TextUnformatted(subtitle);
        ImGui::PopStyleColor();
    };

    auto infoRow = [&](const char* label, const char* value, float wrapX) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(cTextMute));
        ImGui::TextUnformatted(label);
        ImGui::PopStyleColor();
        ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 8.0f * s, 108.0f * s));
        ImGui::PushTextWrapPos(wrapX);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(cText));
        ImGui::TextUnformatted(value);
        ImGui::PopStyleColor();
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
    };

    // Project card (16:9 thumbnail + title + subtitle)
    auto drawCard = [&](const char* id, std::shared_ptr<Texture2D> tex, int icon, const std::string& title, const std::string& sub, const std::string& tag,
                        ImVec2 pos, float cardW, bool selected, bool& dbl) -> bool {
        const float thumbH = std::round(cardW * 0.58f);
        const float textAreaH = std::round(72.0f * s);
        const float cardH = thumbH + textAreaH;
        ImGui::SetCursorScreenPos(pos);
        ImGui::PushID(id);
        bool clicked = ImGui::InvisibleButton("##card", ImVec2(cardW, cardH));
        bool hovered = ImGui::IsItemHovered();
        dbl = hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
        ImGui::PopID();

        ImDrawList* d = ImGui::GetWindowDrawList();
        ImVec2 mx(pos.x + cardW, pos.y + cardH);
        const float cardRound = 10.0f * s;
        d->AddRectFilled(ImVec2(pos.x, pos.y + 4.0f * s), ImVec2(mx.x, mx.y + 4.0f * s), IM_COL32(0, 0, 0, hovered ? 95 : 55), cardRound);
        d->AddRectFilled(pos, mx, hovered ? cCardHover : cCard, cardRound);
        drawCroppedImage(d, tex, ImVec2(pos.x + 1.0f, pos.y + 1.0f), ImVec2(mx.x - 1.0f, pos.y + thumbH), icon, 9.0f * s, ImDrawFlags_RoundCornersTop);
        if (hovered) {
            d->AddRectFilled(ImVec2(pos.x + 1.0f, pos.y + 1.0f), ImVec2(mx.x - 1.0f, pos.y + thumbH), IM_COL32(255, 255, 255, 16), 9.0f * s, ImDrawFlags_RoundCornersTop);
        }
        d->AddRectFilledMultiColor(ImVec2(pos.x + 1.0f, pos.y + thumbH - 34.0f * s), ImVec2(mx.x - 1.0f, pos.y + thumbH),
                                   IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), IM_COL32(8, 9, 12, 165), IM_COL32(8, 9, 12, 165));
        if (selected) d->AddRect(ImVec2(pos.x - 3.0f * s, pos.y - 3.0f * s), ImVec2(mx.x + 3.0f * s, mx.y + 3.0f * s), IM_COL32(0, 121, 242, 65), 12.0f * s, 0, 3.0f);
        d->AddRect(pos, mx, selected ? cAccent : (hovered ? IM_COL32(74, 80, 100, 255) : cBorder), cardRound, 0, selected ? 2.2f : 1.0f);

        if (!tag.empty()) {
            ImVec2 ts = ImGui::CalcTextSize(tag.c_str());
            ImVec2 p0(pos.x + 12.0f * s, pos.y + 12.0f * s);
            ImVec2 p1(p0.x + ts.x + 18.0f * s, p0.y + ts.y + 8.0f * s);
            d->AddRectFilled(p0, p1, IM_COL32(10, 11, 15, 225), 10.0f * s);
            d->AddText(ImVec2(p0.x + 9.0f * s, p0.y + 4.0f * s), selected ? IM_COL32(110, 185, 255, 255) : cText, tag.c_str());
        }

        const float titleFontSz = std::round(ImGui::GetFontSize() * 1.12f);
        const float subFontSz   = ImGui::GetFontSize();
        d->PushClipRect(ImVec2(pos.x + 12.0f * s, pos.y + thumbH + 4.0f * s), ImVec2(mx.x - 12.0f * s, mx.y - 4.0f * s), true);
        if (m_FontHeader) d->AddText(m_FontHeader, titleFontSz, ImVec2(pos.x + 16.0f * s, pos.y + thumbH + 12.0f * s), cText, title.c_str());
        else if (m_FontBold) d->AddText(m_FontBold, titleFontSz, ImVec2(pos.x + 16.0f * s, pos.y + thumbH + 12.0f * s), cText, title.c_str());
        else d->AddText(ImVec2(pos.x + 16.0f * s, pos.y + thumbH + 12.0f * s), cText, title.c_str());
        d->AddText(ImGui::GetFont(), subFontSz, ImVec2(pos.x + 16.0f * s, pos.y + thumbH + 38.0f * s), cTextDim, sub.c_str());
        d->PopClipRect();
        return clicked;
    };

    // ---------------------------------------------------------------------
    // Template definitions
    // ---------------------------------------------------------------------
    struct HubTemplate {
        const char* title;
        const char* badge;
        const char* shortDesc;
        const char* defaultName;
        const char* cameraMode;
        const char* physicsPreset;
        int placeholderIcon;
        std::shared_ptr<Texture2D> texture;
    } templates[3] = {
        { "Third Person", "ACTION", "Over-the-shoulder camera with animated character and locomotion.", "ThirdPersonGame",
          "Spring-arm third-person", "Jolt kinematic character controller", 0, s_ThumbTP },
        { "First Person", "SHOOTER", "Tactical shooting range with weapons, targets and obstacles.", "FirstPersonGame",
          "First-person lens, FOV 75", "Rigid body collision and Jolt kinematics", 1, s_ThumbFP },
        { "Blank", "EMPTY", "Minimal playground with ground grid and daylight. Ready for anything.", "BlankGame",
          "Free-fly spectator camera", "Infinite ground plane", 2, s_ThumbBlank }
    };

    auto executeOpenProject = [&](const std::string& path, const std::string& title, int focusID) {
        QueueProjectLaunch(path, title, focusID);
    };

    auto executeCreateProject = [&]() {
        int tmpl = std::clamp(m_SelectedTemplateIndex, 0, 2);
        std::string cleanName = m_NewProjectNameBuf;
        cleanName = std::filesystem::path(cleanName).filename().string();
        if (cleanName.empty() || cleanName == "." || cleanName == "..") {
            cleanName = (tmpl == 0) ? "ThirdPersonGame" : (tmpl == 1) ? "FirstPersonGame" : "BlankGame";
        }
        std::filesystem::path root(m_NewProjectPathBuf);
        if (root.empty() || (!IsWorkingDirectoryWritable() &&
            (root == "assets/projects" || root == "assets\\projects"))) {
            root = GetWritableDataPath("assets/projects");
        }
        std::string fullPath = (root / cleanName / "Scenes" / "Main.hela").string();
        QueueTemplateLaunch(tmpl, cleanName, fullPath);
    };

    // ---------------------------------------------------------------------
    // Window
    // ---------------------------------------------------------------------
    const float winW = io.DisplaySize.x;
    const float winH = io.DisplaySize.y;
    ImGui::SetNextWindowSize(ImVec2(winW, winH), ImGuiCond_Always);
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoTitleBar |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                             ImGuiWindowFlags_NoScrollWithMouse;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, 4.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.055f, 0.060f, 0.075f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.15f, 0.16f, 0.21f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, ImVec4(0.20f, 0.22f, 0.28f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, ImVec4(0.28f, 0.31f, 0.39f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, ImVec4(0.34f, 0.38f, 0.48f, 1.0f));

    if (ImGui::Begin("HelaProjectBrowser###HelaProjectHub", &m_ShowProjectManager, flags)) {
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        ImVec2 winPos = ImGui::GetWindowPos();

        // -----------------------------------------------------------------
        // HEADER
        // -----------------------------------------------------------------
        const float headerH = std::round(58.0f * s);
        drawList->AddRectFilled(winPos, ImVec2(winPos.x + winW, winPos.y + headerH), cPanel);
        drawList->AddLine(ImVec2(winPos.x, winPos.y + headerH), ImVec2(winPos.x + winW, winPos.y + headerH), cBorder, 1.0f);
        drawList->AddRectFilledMultiColor(winPos, ImVec2(winPos.x + winW, winPos.y + 2.0f),
                                          cAccent, IM_COL32(110, 90, 255, 255), IM_COL32(110, 90, 255, 255), cAccent);

        const float logoSz = std::round(32.0f * s);
        const float logoX = winPos.x + std::round(22.0f * s);
        const float logoY = winPos.y + std::round((headerH - logoSz) * 0.5f);
        uintptr_t logoHandle = m_LogoTexture ? m_LogoTexture->GetOrCreateImGuiTextureHandle() : 0;
        if (logoHandle != 0) {
            drawList->AddImageRounded((ImTextureID)logoHandle, ImVec2(logoX, logoY), ImVec2(logoX + logoSz, logoY + logoSz),
                                      ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, 7.0f * s);
        } else {
            drawList->AddRectFilled(ImVec2(logoX, logoY), ImVec2(logoX + logoSz, logoY + logoSz), cAccent, 7.0f * s);
            drawList->AddText(ImVec2(logoX + 11.0f * s, logoY + 8.0f * s), IM_COL32_WHITE, "H");
        }

        const float headerTextY = std::round((headerH - ImGui::GetFontSize()) * 0.5f);
        ImGui::SetCursorPos(ImVec2(std::round(66.0f * s), headerTextY));
        pushBold();
        ImGui::TextUnformatted("HELA");
        popBold();
        ImGui::SameLine(0.0f, 10.0f * s);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(cTextMute));
        ImGui::TextUnformatted("/");
        ImGui::PopStyleColor();
        ImGui::SameLine(0.0f, 10.0f * s);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(cTextDim));
        ImGui::TextUnformatted("Project Browser");
        ImGui::PopStyleColor();

        const float quitBtnW = std::round(92.0f * s);
        const float quitBtnH = std::round(32.0f * s);
        ImGui::SetCursorPos(ImVec2(std::max(ImGui::GetCursorPosX() + 12.0f * s, winW - quitBtnW - std::round(20.0f * s)), std::round((headerH - quitBtnH) * 0.5f)));
        if (uiButton(m_ProjectManagerStartupMode ? "Quit" : "Close", ImVec2(quitBtnW, quitBtnH), false)) {
            if (m_ProjectManagerStartupMode) {
                if (m_Window) glfwSetWindowShouldClose(m_Window, true);
                Engine::Get().Stop();
            } else {
                CloseProjectManager();
                if (scene && scene->GetCurrentScenePath().empty()) scene->CreateEmptySandboxScene();
            }
        }

        // -----------------------------------------------------------------
        // LAYOUT
        // -----------------------------------------------------------------
        const float sidebarW = std::round(236.0f * s);
        const float inspectorW = std::round(372.0f * s);
        const float centerW = std::max(240.0f * s, winW - sidebarW - inspectorW);
        const float bodyH = std::max(120.0f, winH - headerH);

        // Panel backgrounds
        drawList->AddRectFilled(ImVec2(winPos.x, winPos.y + headerH + 1.0f), ImVec2(winPos.x + sidebarW, winPos.y + winH), cPanel);
        drawList->AddLine(ImVec2(winPos.x + sidebarW, winPos.y + headerH), ImVec2(winPos.x + sidebarW, winPos.y + winH), cBorder, 1.0f);
        drawList->AddRectFilled(ImVec2(winPos.x + sidebarW + centerW, winPos.y + headerH + 1.0f), ImVec2(winPos.x + winW, winPos.y + winH), cPanel);
        drawList->AddLine(ImVec2(winPos.x + sidebarW + centerW, winPos.y + headerH), ImVec2(winPos.x + sidebarW + centerW, winPos.y + winH), cBorder, 1.0f);

        // -----------------------------------------------------------------
        // SIDEBAR
        // -----------------------------------------------------------------
        ImGui::SetCursorPos(ImVec2(0.0f, headerH + 1.0f));
        ImGui::BeginChild("HubSidebar", ImVec2(sidebarW, bodyH - 1.0f), false, ImGuiWindowFlags_NoScrollbar);
        {
            ImDrawList* sd = ImGui::GetWindowDrawList();

            auto navItem = [&](int idx, const char* icon, const char* label) {
                const float itemH = std::round(42.0f * s);
                ImVec2 p = ImGui::GetCursorScreenPos();
                p.x += std::round(12.0f * s);
                const float itemW = sidebarW - std::round(24.0f * s);
                ImGui::SetCursorScreenPos(p);
                ImGui::PushID(idx);
                bool clicked = ImGui::InvisibleButton("##nav", ImVec2(itemW, itemH));
                bool hov = ImGui::IsItemHovered();
                ImGui::PopID();
                bool sel = (m_ProjectManagerTab == idx);
                if (sel)      sd->AddRectFilled(p, ImVec2(p.x + itemW, p.y + itemH), IM_COL32(0, 121, 242, 38), 8.0f * s);
                else if (hov) sd->AddRectFilled(p, ImVec2(p.x + itemW, p.y + itemH), IM_COL32(255, 255, 255, 10), 8.0f * s);
                if (sel)      sd->AddRectFilled(ImVec2(p.x, p.y + 10.0f * s), ImVec2(p.x + 3.0f * s, p.y + itemH - 10.0f * s), cAccent, 2.0f * s);
                float ty = p.y + (itemH - ImGui::GetFontSize()) * 0.5f;
                sd->AddText(ImVec2(p.x + 16.0f * s, ty), sel ? cAccent : cTextDim, icon);
                sd->AddText(ImVec2(p.x + 44.0f * s, ty), sel ? IM_COL32(255, 255, 255, 255) : (hov ? cText : cTextDim), label);
                if (clicked) m_ProjectManagerTab = idx;
                ImGui::SetCursorScreenPos(ImVec2(p.x - std::round(12.0f * s), p.y + itemH + std::round(4.0f * s)));
            };

            ImGui::SetCursorPos(ImVec2(std::round(24.0f * s), std::round(20.0f * s)));
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(cTextMute));
            ImGui::TextUnformatted("LIBRARY");
            ImGui::PopStyleColor();
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 6.0f * s);
            navItem(0, ICON_FA_FOLDER, "Recent Projects");
            navItem(1, ICON_FA_CUBE, "New Project");

            // Footer
            const float footerH = std::round(150.0f * s);
            const float footerTopY = std::max(ImGui::GetCursorPosY() + 12.0f * s, bodyH - footerH);
            sd->AddLine(ImVec2(ImGui::GetWindowPos().x + 20.0f * s, ImGui::GetWindowPos().y + footerTopY),
                        ImVec2(ImGui::GetWindowPos().x + sidebarW - 20.0f * s, ImGui::GetWindowPos().y + footerTopY), cBorder, 1.0f);
            ImGui::SetCursorPos(ImVec2(std::round(24.0f * s), footerTopY + std::round(16.0f * s)));
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(cText));
            ImGui::TextUnformatted("HELA Engine 0.4.0");
            ImGui::PopStyleColor();
            ImGui::SetCursorPosX(std::round(24.0f * s));
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(cTextMute));
            ImGui::TextUnformatted("C++20  -  DirectX 12 / OpenGL");
            ImGui::PopStyleColor();

            const float sideBtnH = std::round(34.0f * s);
            ImGui::SetCursorPos(ImVec2(std::round(20.0f * s), footerTopY + std::round(56.0f * s)));
            if (uiButton("Open Projects Folder", ImVec2(sidebarW - std::round(40.0f * s), sideBtnH), false)) {
                const std::string projectsDir = IsWorkingDirectoryWritable()
                    ? "assets\\projects"
                    : GetWritableDataPath("assets/projects");
                std::error_code ec;
                std::filesystem::create_directories(projectsDir, ec);
#ifdef _WIN32
                std::wstring wDir = std::filesystem::path(projectsDir).wstring();
                ShellExecuteW(nullptr, L"explore", wDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
                std::string cmd = "xdg-open \"" + projectsDir + "\"";
                system(cmd.c_str());
#endif
            }
            ImGui::SetCursorPos(ImVec2(std::round(20.0f * s), footerTopY + std::round(98.0f * s)));
            if (uiButton("Exit Engine", ImVec2(sidebarW - std::round(40.0f * s), sideBtnH), false)) {
                if (m_Window) glfwSetWindowShouldClose(m_Window, true);
                Engine::Get().Stop();
            }
        }
        ImGui::EndChild();

        // -----------------------------------------------------------------
        // CENTER
        // -----------------------------------------------------------------
        ImGui::SetCursorPos(ImVec2(sidebarW + 1.0f, headerH + 1.0f));
        ImGui::BeginChild("HubCenter", ImVec2(centerW - 1.0f, bodyH - 1.0f), false, ImGuiWindowFlags_NoScrollbar);
        {
            const float padX = std::round(32.0f * s);
            ImGui::SetCursorPos(ImVec2(padX, std::round(26.0f * s)));
            ImGui::BeginGroup();

            static char s_ProjSearch[64] = "";
            if (m_ProjectManagerTab == 0) sectionTitle("Recent Projects", "Open a project or one of the built-in starter scenes.");
            else                          sectionTitle("New Project", "Pick a template, then name your project on the right.");
            ImGui::EndGroup();
            const float titleRightLocalX = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x;
            const float titleBottomLocalY = ImGui::GetItemRectMax().y - ImGui::GetWindowPos().y;

            if (m_ProjectManagerTab == 0) {
                const float searchW = std::round(240.0f * s);
                const float desiredSearchX = centerW - padX - searchW;
                if (desiredSearchX >= titleRightLocalX + 16.0f * s) {
                    ImGui::SetCursorPos(ImVec2(desiredSearchX, std::round(28.0f * s)));
                } else {
                    ImGui::SetCursorPos(ImVec2(padX, titleBottomLocalY + std::round(8.0f * s)));
                }
                ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.085f, 0.092f, 0.115f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.17f, 0.19f, 0.24f, 1.0f));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f * s);
                ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(12.0f * s, 8.0f * s));
                ImGui::SetNextItemWidth(searchW);
                ImGui::InputTextWithHint("##SearchProj", "Search projects...", s_ProjSearch, sizeof(s_ProjSearch));
                ImGui::PopStyleVar(3);
                ImGui::PopStyleColor(2);
            }

            // Build the entry list
            struct HubEntry { std::string title, path, sub, tag; int focus; std::shared_ptr<Texture2D> tex; int icon; };
            std::vector<HubEntry> entries;
            if (m_ProjectManagerTab == 0) {
                std::vector<std::string> seen = {
                    "assets/scenes/fourth_vigil_demo.hela",
                    "assets/scenes/third_person_starter.hela",
                    "assets/scenes/first_person_starter.hela",
                    "assets/scenes/empty_sandbox.hela"
                };
                for (const auto& recentPath : m_RecentProjectPaths) {
                    if (!std::filesystem::exists(recentPath)) continue;
                    if (std::find(seen.begin(), seen.end(), recentPath) != seen.end()) continue;
                    seen.push_back(recentPath);
                    const std::string projectName = std::filesystem::path(recentPath).parent_path().parent_path().filename().string();
                    const std::string title = projectName.empty() ? std::filesystem::path(recentPath).stem().string() : projectName;
                    entries.push_back({ title, recentPath, "Your project", "PROJECT", 0, s_ThumbTP, 0 });
                }
                if (std::filesystem::exists("assets/scenes/fourth_vigil_demo.hela")) {
                    entries.push_back({ "The Fourth Vigil (Horror Demo)", "assets/scenes/fourth_vigil_demo.hela", "Bilingual SI/EN Atmospheric Horror", "HORROR DEMO", 1, s_ThumbFP, 1 });
                }
                entries.push_back({ "Third Person Starter", "assets/scenes/third_person_starter.hela", "Starter template", "TEMPLATE", 4, s_ThumbTP, 0 });
                entries.push_back({ "First Person Starter", "assets/scenes/first_person_starter.hela", "Starter template", "TEMPLATE", 1, s_ThumbFP, 1 });
                entries.push_back({ "Empty Sandbox", "assets/scenes/empty_sandbox.hela", "Starter template", "TEMPLATE", 3, s_ThumbBlank, 2 });

                if (s_ProjSearch[0] != 0) {
                    auto toL = [](std::string s) { for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; };
                    const std::string q = toL(s_ProjSearch);
                    entries.erase(std::remove_if(entries.begin(), entries.end(), [&](const HubEntry& e) {
                        return toL(e.title).find(q) == std::string::npos && toL(e.path).find(q) == std::string::npos;
                    }), entries.end());
                }
                if (m_HubSelectedPath.empty() && !entries.empty()) {
                    m_HubSelectedPath = entries.front().path;
                    m_HubSelectedTitle = entries.front().title;
                    m_HubSelectedFocus = entries.front().focus;
                }
            } else {
                for (int i = 0; i < 3; ++i) {
                    entries.push_back({ templates[i].title, templates[i].defaultName, templates[i].shortDesc, templates[i].badge, i, templates[i].texture, templates[i].placeholderIcon });
                }
            }

            // Scrollable card grid
            const float gridTopY = std::max(ImGui::GetCursorPosY() + std::round(12.0f * s), std::round(96.0f * s));
            ImGui::SetCursorPos(ImVec2(padX, gridTopY));
            const float gridW = std::max(120.0f, centerW - padX - std::round(14.0f * s));
            ImGui::BeginChild("HubGrid", ImVec2(gridW, std::max(60.0f, bodyH - gridTopY - std::round(8.0f * s))), false);
            {
                const float gap = std::round(20.0f * s);
                const float availW = std::max(100.0f, gridW - std::round(16.0f * s));
                const float minCardW = std::round(240.0f * s);
                const int cols = std::max(1, static_cast<int>((availW + gap) / (minCardW + gap)));
                const float cardW = std::floor((availW - (cols - 1) * gap) / static_cast<float>(cols));
                const float cardH = std::round(cardW * 0.58f) + std::round(72.0f * s);
                ImVec2 start = ImGui::GetCursorScreenPos();
                start.x += std::round(4.0f * s);
                start.y += std::round(6.0f * s);

                for (int i = 0; i < static_cast<int>(entries.size()); ++i) {
                    const HubEntry& e = entries[i];
                    ImVec2 pos(start.x + (i % cols) * (cardW + gap), start.y + (i / cols) * (cardH + gap));
                    bool dbl = false;
                    bool selected = (m_ProjectManagerTab == 0) ? (m_HubSelectedPath == e.path) : (m_SelectedTemplateIndex == i);
                    std::string uid = std::to_string(m_ProjectManagerTab) + "_" + std::to_string(i) + e.path;
                    bool clicked = drawCard(uid.c_str(), e.tex, e.icon, e.title, e.sub, e.tag, pos, cardW, selected, dbl);
                    if (m_ProjectManagerTab == 0) {
                        if (clicked || dbl) { m_HubSelectedPath = e.path; m_HubSelectedTitle = e.title; m_HubSelectedFocus = e.focus; }
                        if (dbl) executeOpenProject(e.path, e.title, e.focus);
                    } else {
                        if (clicked || dbl) {
                            m_SelectedTemplateIndex = i;
                            strncpy(m_NewProjectNameBuf, templates[i].defaultName, sizeof(m_NewProjectNameBuf) - 1);
                        }
                        if (dbl) executeCreateProject();
                    }
                }

                int rows = (static_cast<int>(entries.size()) + cols - 1) / std::max(cols, 1);
                if (entries.empty()) {
                    ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + 20.0f * s));
                    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(cTextMute));
                    ImGui::TextUnformatted("No projects match your search.");
                    ImGui::PopStyleColor();
                } else {
                    ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + rows * (cardH + gap)));
                    ImGui::Dummy(ImVec2(1.0f, 4.0f * s));
                }
            }
            ImGui::EndChild();
        }
        ImGui::EndChild();

        // -----------------------------------------------------------------
        // INSPECTOR (right)
        // -----------------------------------------------------------------
        ImGui::SetCursorPos(ImVec2(sidebarW + centerW + 1.0f, headerH + 1.0f));
        ImGui::BeginChild("HubInspector", ImVec2(inspectorW - 1.0f, bodyH - 1.0f), false, ImGuiWindowFlags_NoScrollbar);
        {
            ImDrawList* idl = ImGui::GetWindowDrawList();
            const float padX = std::round(22.0f * s);
            const float contentW = std::max(100.0f, inspectorW - padX * 2.0f);
            const float wrapX = inspectorW - padX;
            const int curTmpl = std::clamp(m_SelectedTemplateIndex, 0, 2);

            // Banner
            std::shared_ptr<Texture2D> bannerTex = s_ThumbCover;
            int bannerIcon = 0;
            std::string heading;
            if (m_ProjectManagerTab == 0) {
                heading = m_HubSelectedTitle;
                if (m_HubSelectedPath.find("third_person") != std::string::npos) bannerTex = s_ThumbTP;
                else if (m_HubSelectedPath.find("first_person") != std::string::npos) bannerTex = s_ThumbFP;
                else if (m_HubSelectedPath.find("empty") != std::string::npos || m_HubSelectedPath.find("blank") != std::string::npos) bannerTex = s_ThumbBlank;
                else bannerTex = s_ThumbTP;
            } else {
                heading = templates[curTmpl].title;
                bannerTex = templates[curTmpl].texture;
                bannerIcon = templates[curTmpl].placeholderIcon;
            }

            const float bannerH = std::round(contentW * 0.50f);
            ImGui::SetCursorPos(ImVec2(padX, std::round(22.0f * s)));
            ImVec2 bp = ImGui::GetCursorScreenPos();
            ImVec2 bm(bp.x + contentW, bp.y + bannerH);
            drawCroppedImage(idl, bannerTex, bp, bm, bannerIcon, 10.0f * s, ImDrawFlags_RoundCornersAll);
            idl->AddRect(bp, bm, cBorder, 10.0f * s, 0, 1.0f);
            ImGui::Dummy(ImVec2(contentW, bannerH));

            ImGui::SetCursorPosX(padX);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + std::round(14.0f * s));
            pushBold();
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(cText));
            ImGui::SetWindowFontScale(1.2f);
            ImGui::TextUnformatted(heading.c_str());
            ImGui::SetWindowFontScale(1.0f);
            ImGui::PopStyleColor();
            popBold();

            ImGui::SetCursorPosX(padX);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + std::round(8.0f * s));

            const float btnH1 = std::round(44.0f * s);
            const float btnH2 = std::round(34.0f * s);
            const float btnBottom = std::round(20.0f * s);
            const float btnGap = std::round(8.0f * s);

            if (m_ProjectManagerTab == 0) {
                const bool isTemplate = m_HubSelectedPath.rfind("assets/scenes/", 0) == 0;
                std::string fileName = std::filesystem::path(m_HubSelectedPath).filename().string();

                ImGui::SetCursorPosX(padX);
                infoRow("Type", isTemplate ? "Engine starter template" : "User project", wrapX);
                ImGui::SetCursorPosX(padX);
                infoRow("Scene file", fileName.c_str(), wrapX);
                ImGui::SetCursorPosX(padX);
                infoRow("Location", m_HubSelectedPath.c_str(), wrapX);
                ImGui::SetCursorPosX(padX);
                infoRow("Renderer", "OpenGL 4.5 (Primary) / DX12 (Preview)", wrapX);
                ImGui::SetCursorPosX(padX);
                infoRow("Physics", "Jolt Physics", wrapX);

                const float btnY1 = std::max(ImGui::GetCursorPosY() + std::round(10.0f * s), bodyH - btnBottom - btnH2 - btnGap - btnH1 - 1.0f);
                ImGui::SetCursorPos(ImVec2(padX, btnY1));
                if (uiButton("Open Project", ImVec2(contentW, btnH1), true)) {
                    executeOpenProject(m_HubSelectedPath, m_HubSelectedTitle, m_HubSelectedFocus);
                }
                ImGui::SetCursorPos(ImVec2(padX, btnY1 + btnH1 + btnGap));
                if (uiButton("Show in Explorer", ImVec2(contentW, btnH2), false)) {
#ifdef _WIN32
                    std::filesystem::path folder = std::filesystem::path(m_HubSelectedPath).parent_path();
                    std::wstring wfolder = folder.empty() ? std::wstring(L"assets\\scenes") : folder.wstring();
                    ShellExecuteW(nullptr, L"explore", wfolder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
                    system("xdg-open assets/scenes");
#endif
                }
            } else {
                ImGui::SetCursorPosX(padX);
                ImGui::PushTextWrapPos(wrapX);
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(cTextDim));
                ImGui::TextUnformatted(templates[curTmpl].shortDesc);
                ImGui::PopStyleColor();
                ImGui::PopTextWrapPos();
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + std::round(8.0f * s));

                ImGui::SetCursorPosX(padX);
                infoRow("Camera", templates[curTmpl].cameraMode, wrapX);
                ImGui::SetCursorPosX(padX);
                infoRow("Physics", templates[curTmpl].physicsPreset, wrapX);

                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + std::round(6.0f * s));
                ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.085f, 0.092f, 0.115f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.17f, 0.19f, 0.24f, 1.0f));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 7.0f * s);
                ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(12.0f * s, 9.0f * s));

                ImGui::SetCursorPosX(padX);
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(cTextMute));
                ImGui::TextUnformatted("Project name");
                ImGui::PopStyleColor();
                ImGui::SetCursorPosX(padX);
                ImGui::SetNextItemWidth(contentW);
                ImGui::InputTextWithHint("##ProjName", "MyProject", m_NewProjectNameBuf, sizeof(m_NewProjectNameBuf));

                ImGui::SetCursorPosX(padX);
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + std::round(6.0f * s));
                ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(cTextMute));
                ImGui::TextUnformatted("Location");
                ImGui::PopStyleColor();
                ImGui::SetCursorPosX(padX);
                ImGui::SetNextItemWidth(contentW);
                ImGui::InputTextWithHint("##ProjLoc", "assets/projects", m_NewProjectPathBuf, sizeof(m_NewProjectPathBuf));

                ImGui::PopStyleVar(3);
                ImGui::PopStyleColor(2);

                const float btnY1 = std::max(ImGui::GetCursorPosY() + std::round(10.0f * s), bodyH - btnBottom - btnH2 - btnGap - btnH1 - 1.0f);
                ImGui::SetCursorPos(ImVec2(padX, btnY1));
                if (uiButton("Create Project", ImVec2(contentW, btnH1), true)) {
                    executeCreateProject();
                }
                ImGui::SetCursorPos(ImVec2(padX, btnY1 + btnH1 + btnGap));
                if (uiButton("Quick Play (not saved)", ImVec2(contentW, btnH2), false)) {
                    std::string tName = (curTmpl == 0) ? "ThirdPersonGame" : (curTmpl == 1) ? "FirstPersonGame" : "BlankGame";
                    QueueTemplateLaunch(curTmpl, tName, "");
                }
            }
        }
        ImGui::EndChild();
    }
    ImGui::End();
    ImGui::PopStyleColor(7);
    ImGui::PopStyleVar(5);
}

} // namespace Hela
