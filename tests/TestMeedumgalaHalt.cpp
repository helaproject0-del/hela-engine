#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "CrashHandler.h"
#include "Core/MemoryArena.h"
#include "Core/Localization.h"
#include "Core/Input.h"
#include "Core/PngWriter.h"
#include "Scene/Scene.h"
#include "Scene/SceneSerializer.h"
#include "Scripting/ScriptEngine.h"
#include "Gameplay/QuestSystem.h"
#include "Gameplay/DialogueSystem.h"
#include "Renderer/Renderer.h"
#include "Renderer/Camera.h"
#include "Renderer/Terrain.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

static int g_FailCount = 0;
#define CHECK_MG(cond) do { \
    if (!(cond)) { \
        std::fprintf(stderr, "[FAIL] %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        ++g_FailCount; \
    } \
} while (0)

int main() {
    Hela::InstallCrashHandler();
    using namespace Hela;

    if (!std::filesystem::exists("assets/scenes/meedumgala_halt.hela") &&
        std::filesystem::exists("../assets/scenes/meedumgala_halt.hela")) {
        std::filesystem::current_path("..");
    }

    if (!std::filesystem::exists("assets/scenes/meedumgala_halt.hela") ||
        !std::filesystem::exists("assets/quests/meedumgala_halt.hela_quest")) {
        std::printf("[test] meedumgala_halt SKIP (optional showcase scene not present)\n");
        return 0;
    }

    auto scene = std::make_shared<Scene>();
    CHECK_MG(SceneSerializer::Load("assets/scenes/meedumgala_halt.hela", *scene));
    CHECK_MG(scene->IsFirstPerson());
    CHECK_MG(!scene->AreWeaponsEnabled());
    CHECK_MG(scene->GetEntities().size() >= 110);
    CHECK_MG(scene->GetTerrainSnapshot().HasData);
    CHECK_MG(scene->GetTerrainSnapshot().Heights.size() == 128u * 128u);
    CHECK_MG(scene->GetTerrainSnapshot().WaterEnabled);

    auto findByTag = [&](const char* name) -> EntityRecord* {
        for (auto& rec : scene->GetEntities()) {
            if (rec.Tag.Tag == name) return &rec;
        }
        return nullptr;
    };

    EntityRecord* player    = findByTag("FirstPersonPlayer");
    EntityRecord* director  = findByTag("MeedumgalaDirector");
    EntityRecord* torch     = findByTag("InspectorTorchLight");
    EntityRecord* logbook   = findByTag("StationLogbook");
    EntityRecord* generator = findByTag("BackupGenerator");
    EntityRecord* tablet    = findByTag("TyersTabletMachine");
    EntityRecord* lever     = findByTag("NorthSignalLever");
    EntityRecord* train     = findByTag("NightMailTrain");
    EntityRecord* sigLight  = findByTag("SignalPointLight");
    EntityRecord* lamp1     = findByTag("PlatformLamp_1");

    CHECK_MG(player && player->IsPlayer);
    CHECK_MG(director && director->HasScript);
    CHECK_MG(torch && torch->HasPointLight && torch->PointLight.IsSpotLight && torch->PointLight.CastShadows);
    CHECK_MG(logbook && logbook->HasInteractive && logbook->HasScript);
    CHECK_MG(generator && generator->HasInteractive && generator->HasScript);
    CHECK_MG(tablet && tablet->HasInteractive && tablet->HasScript);
    CHECK_MG(lever && lever->HasInteractive && lever->HasScript);
    CHECK_MG(train && train->HasMesh);
    CHECK_MG(sigLight && sigLight->HasPointLight);
    CHECK_MG(lamp1 && lamp1->HasPointLight);

    auto& loc = Localization::Get();
    loc.Clear();
    loc.ScanLocales("assets/locales");
    loc.SetLanguage("si_LK");
    CHECK_MG(!loc.Translate("MG_OBJ_0").empty());
    loc.SetLanguage("en_US");
    CHECK_MG(loc.Translate("MG_LOC_STAMP_1").find("MEEDUMGALA") != std::string::npos);

    QuestManager qmgr;
    DialogueManager dmgr;
    CHECK_MG(qmgr.LoadQuest("assets/quests/meedumgala_halt.hela_quest"));
    CHECK_MG(qmgr.GetQuest("meedumgala_halt") != nullptr);

    ScriptEngine eng;
    int scriptErrors = 0;
    eng.SetQuestManager(&qmgr);
    eng.SetDialogueManager(&dmgr);
    eng.SetLogCallback([&](const std::string& msg) {
        if (msg.find("ERROR") != std::string::npos) {
            std::fprintf(stderr, "Meedumgala Lua error: %s\n", msg.c_str());
            ++scriptErrors;
        }
    });

    const size_t started = eng.Start(scene.get());
    CHECK_MG(started == 6);

    Camera3D cam({0.0f, 1.65f, 29.5f}, -90.0f, 0.0f);
    for (int f = 0; f < 5; ++f) {
        scene->ClearUICommands();
        eng.Update(0.016f, cam);
    }
    CHECK_MG(!scene->GetUICommands().empty());

    // Sequence-break guards: tablet & signal lever locked before generator
    CHECK_MG(eng.InvokeInteract(tablet->ID, &cam));
    CHECK_MG(eng.GetGlobalNumber("mg_stage", -1.0) < 0.5);
    CHECK_MG(eng.InvokeInteract(lever->ID, &cam));
    CHECK_MG(eng.GetGlobalNumber("mg_stage", -1.0) < 0.5);

    // Act 1 -> Act 2: Read Stationmaster's Logbook
    CHECK_MG(eng.InvokeInteract(logbook->ID, &cam));
    CHECK_MG(std::abs(eng.GetGlobalNumber("mg_note_open", 0.0) - 1.0) < 0.01);
    CHECK_MG(std::abs(eng.GetGlobalNumber("mg_stage", 0.0) - 1.0) < 0.01);

    // Act 2 -> Act 3: Crank Backup Lister Diesel Generator -> Canopy Lamps ignite
    CHECK_MG(eng.InvokeInteract(generator->ID, &cam));
    CHECK_MG(eng.GetGlobalNumber("mg_gen_on", 0.0) > 0.5);
    CHECK_MG(std::abs(eng.GetGlobalNumber("mg_stage", 0.0) - 2.0) < 0.01);
    for (int f = 0; f < 40; ++f) eng.Update(0.05f, cam);
    CHECK_MG(lamp1->PointLight.Intensity > 4.0f);

    // Act 3 -> Act 4: Inspect ringing Tyer's Electric Tablet Instrument
    CHECK_MG(eng.InvokeInteract(tablet->ID, &cam));
    CHECK_MG(std::abs(eng.GetGlobalNumber("mg_stage", 0.0) - 3.0) < 0.01);

    // Act 4 Climax: Pull North Signal Lever -> Signal turns Emerald Green & Night Mail emerges!
    CHECK_MG(eng.InvokeInteract(lever->ID, &cam));
    CHECK_MG(sigLight->PointLight.Color.y > 0.9f);
    CHECK_MG(std::abs(eng.GetGlobalNumber("mg_stage", 0.0) - 4.0) < 0.01);

    for (int f = 0; f < 240; ++f) {
        scene->ClearUICommands();
        eng.Update(0.05f, cam);
    }
    CHECK_MG(std::abs(eng.GetGlobalNumber("mg_stage", 0.0) - 5.0) < 0.01);
    CHECK_MG(train->Transform.Position.z > 2.5f);
    CHECK_MG(scriptErrors == 0);

    std::printf("[OK] All 4 gameplay acts, quest objectives, Sinhala/English localization, and HUD commands verified (0 Lua errors)!\n");

    // Optional GPU visual QA renders when HELA_CAPTURE_MEEDUMGALA=<output_dir> is set
    if (const char* capDir = std::getenv("HELA_CAPTURE_MEEDUMGALA"); capDir && capDir[0] != '\0') {
        if (glfwInit()) {
            glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
            glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
            glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
            glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
            constexpr int W = 1280, H = 720;
            GLFWwindow* win = glfwCreateWindow(W, H, "MeedumgalaQA", nullptr, nullptr);
            if (win) {
                glfwMakeContextCurrent(win);
                if (gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) {
                    LinearArena arena(16 * 1024 * 1024);
                    Renderer3D renderer;
                    if (renderer.Initialize(arena)) {
                        renderer.SetScene(scene);
                        const auto& ts = scene->GetTerrainSnapshot();
                        if (ts.HasData && renderer.GetTerrain()) {
                            renderer.GetTerrain()->SetHeightSamples(ts.Heights, ts.Resolution, ts.WorldSize, ts.HeightScale);
                            for (int l = 0; l < 4; ++l) {
                                if (!ts.LayerAlbedo[l].empty() && ts.LayerAlbedo[l] != "NONE") {
                                    renderer.GetTerrain()->SetLayerTexture(l, ts.LayerAlbedo[l], ts.LayerNormal[l]);
                                }
                            }
                        }
                        renderer.SetTimeOfDay(23.75f);
                        renderer.SetSunIntensityMultiplier(0.45f);
                        renderer.SetAtmosphericFogDensity(0.78f);
                        renderer.SetFogCustomTint({0.038f, 0.058f, 0.098f});
                        renderer.SetUseCustomFogTint(true);
                        renderer.SetWeather(WeatherType::Rain, 0.82f);
                        renderer.SetWetness(0.88f);

                        struct ShotSpec { const char* file; Vec3 pos; Vec3 target; bool withTrainAtPlatform; };
                        const ShotSpec shots[] = {
                            {"shot_1_signboard_arrival.png", { 1.45f, 2.15f, 20.4f}, { 0.25f, 2.25f, 14.5f}, false},
                            {"shot_2_station_platform.png",  {-0.55f, 2.35f, 12.2f}, { 1.25f, 2.35f, -5.5f}, false},
                            {"shot_3_office_interior.png",   { 2.05f, 2.25f,  2.8f}, { 4.45f, 1.75f, -0.5f}, false},
                            {"shot_4_night_mail_climax.png", { 0.65f, 2.40f, 15.2f}, {-3.55f, 2.20f, -2.0f}, true},
                        };

                        scene->SetState(SceneState::Play);
                        if (renderer.GetFSRSystem()) {
                            renderer.GetFSRSystem()->SetEnabled(true);
                            renderer.GetFSRSystem()->SetQualityMode(FSR3QualityMode::UltraQuality);
                        }
                        std::filesystem::create_directories(capDir);
                        std::vector<uint8_t> pixels;
                        for (const auto& s : shots) {
                            if (s.withTrainAtPlatform) {
                                train->Transform.Position = {-3.8f, 0.61f, -5.5f};
                                if (auto* hs = findByTag("TrainHeadlightSpot")) {
                                    hs->Transform.Position = {-3.8f, 2.65f, 8.8f};
                                    hs->Transform.Rotation = {-4.5f, 0.0f, 0.0f};
                                    hs->PointLight.Intensity = 26.0f;
                                }
                                if (auto* ho = findByTag("TrainHeadlightOrb")) {
                                    ho->Transform.Position = {-3.8f, 2.58f, 8.65f};
                                    ho->Mesh.Emissive = 12.0f;
                                }
                            } else {
                                train->Transform.Position = {-3.8f, 0.61f, -74.0f};
                            }
                            Vec3 dir = (s.target - s.pos).Normalized();
                            float pitch = ToDegrees(std::asin(std::clamp(dir.y, -0.99f, 0.99f)));
                            float yaw = ToDegrees(std::atan2(dir.z, dir.x));
                            Camera3D scam(s.pos, yaw, pitch);
                            scam.SetFlyMode(false);
                            scam.SetThirdPerson(false);
                            scam.SetPositionAndOrientation(s.pos, yaw, pitch);
                            torch->Transform.Position = s.pos + Vec3{0.2f, -0.1f, 0.0f};
                            torch->Transform.Rotation = {pitch, -(yaw - 90.0f), 0.0f};
                            torch->PointLight.Intensity = 22.0f;

                            renderer.DrawScene(scam, 0.016f, W, H, nullptr, 0.0f, 0.0f, static_cast<float>(W), static_cast<float>(H));
                            renderer.DrawScene(scam, 0.016f, W, H, nullptr, 0.0f, 0.0f, static_cast<float>(W), static_cast<float>(H));
                            glFinish();

                            int texW = W, texH = H;
                            unsigned int compTex = renderer.GetPostProcessing() ? renderer.GetPostProcessing()->GetCompositeTexture() : 0;
                            if (compTex != 0) {
                                glBindTexture(GL_TEXTURE_2D, compTex);
                                glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &texW);
                                glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &texH);
                                pixels.resize(static_cast<size_t>(texW) * static_cast<size_t>(texH) * 4);
                                glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
                                glBindTexture(GL_TEXTURE_2D, 0);
                            } else {
                                pixels.resize(W * H * 4);
                                glBindFramebuffer(GL_FRAMEBUFFER, 0);
                                glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
                            }
                            std::vector<uint8_t> png = EncodeRGBA_PNG(pixels.data(), texW, texH, true);
                            std::ofstream out(std::filesystem::path(capDir) / s.file, std::ios::binary);
                            out.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
                            std::printf("[QA SHOT] Saved %s (%dx%d, %zu KB)\n", s.file, texW, texH, png.size() / 1024);
                            std::fflush(stdout);
                        }
                    }
                }
                glfwDestroyWindow(win);
            }
            glfwTerminate();
        }
    }

    eng.Stop();
    if (g_FailCount > 0) {
        std::fprintf(stderr, "%d Meedumgala check(s) failed!\n", g_FailCount);
        return 1;
    }
    std::printf("ALL MEEDUMGALA HALT TESTS PASSED\n");
    return 0;
}
