#include "RHI/RHIManager.h"
#include "RHI/Vulkan/VulkanDevice.h"
#include "Scene/Scene.h"
#include "Scene/Components.h"
#include "Renderer/Camera.h"
#include "Renderer/Model.h"
#include "Renderer/Texture.h"
#include "Renderer/Renderer.h"
#include "Renderer/Terrain.h"
#include "Renderer/Foliage.h"
#include "Renderer/Water.h"
#include "Renderer/LightProbeVolume.h"
#include "Core/JobSystem.h"
#include "Gameplay/GameplayManager.h"
#include "Asset/PolyHavenBridge.h"
#include "Asset/MaterialAsset.h"
#include <imgui.h>
#include <backends/imgui_impl_vulkan.h>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#define VK_CHECK(cond)                                                             \
    do {                                                                           \
        if (!(cond)) {                                                             \
            std::fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);   \
            ++failures;                                                            \
        }                                                                          \
    } while (0)

int RunVulkanPipelineTest() {
    int failures = 0;
#ifdef _WIN32
    using namespace Hela;
    const char* className = "HelaVulkanSmokeClass";
    WNDCLASSA wc = {};
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleA(nullptr);
    wc.lpszClassName = className;
    RegisterClassA(&wc);

    HWND hwnd = CreateWindowExA(0, className, "HelaVulkanSmoke", WS_OVERLAPPEDWINDOW,
                                CW_USEDEFAULT, CW_USEDEFAULT, 640, 360,
                                nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd) {
        UnregisterClassA(className, wc.hInstance);
        std::printf("[test] vulkan_pipeline SKIP (CreateWindowExA unavailable)\n");
        return 0;
    }

    auto& rhi = Hela::RHI::RHIManager::Get();
    const auto prevApi = rhi.GetActiveAPI();
    if (!rhi.Initialize(Hela::RHI::GraphicsAPI::Vulkan, hwnd, 640, 360)) {
        rhi.SetActiveAPI(prevApi);
        DestroyWindow(hwnd);
        UnregisterClassA(className, wc.hInstance);
        std::printf("[test] vulkan_pipeline SKIP (Vulkan 1.2+ driver or GPU adapter unavailable)\n");
        return 0;
    }

    auto* vulkan = dynamic_cast<Hela::RHI::Vulkan::VulkanDevice*>(rhi.GetDevice());
    VK_CHECK(vulkan != nullptr);
    VK_CHECK(rhi.GetActiveAPI() == Hela::RHI::GraphicsAPI::Vulkan);
    if (vulkan) {
        VK_CHECK(vulkan->GetVkInstance() != VK_NULL_HANDLE);
        VK_CHECK(vulkan->GetVkDevice() != VK_NULL_HANDLE);
        VK_CHECK(vulkan->GetVkPhysicalDevice() != VK_NULL_HANDLE);
        VK_CHECK(vulkan->GetMaxPushConstantsSize() >= 128u);
        VK_CHECK(vulkan->GetMaxSamplerAnisotropy() >= 1.0f && vulkan->GetMaxSamplerAnisotropy() <= 16.0f);
        VK_CHECK(vulkan->HasAnimePipelines());
        VK_CHECK(!vulkan->GetCaps().DeviceName.empty());
        std::printf("[vulkan_pipeline] Selected GPU: %s (maxPush=%uB, maxAniso=%.1f)\n",
                    vulkan->GetCaps().DeviceName.c_str(),
                    vulkan->GetMaxPushConstantsSize(),
                    vulkan->GetMaxSamplerAnisotropy());
    }

    ImGuiContext* prevCtx = ImGui::GetCurrentContext();
    ImGuiContext* testCtx = ImGui::CreateContext();
    ImGui::SetCurrentContext(testCtx);

    // Pre-ImGui linear RGBA packing & displacement regression check (inspects exact m_DeferredRGBA bytes before GPU upload)
    Texture2D preInitLinearNormal;
    {
        std::vector<uint8_t> synth(16u * 4u, 0u);
        for (size_t p = 0; p < 16u; ++p) {
            synth[p * 4 + 0] = (p < 8u) ? 42u : 210u;
            synth[p * 4 + 1] = 128u;
            synth[p * 4 + 2] = 255u;
            synth[p * 4 + 3] = (p < 8u) ? 10u : 240u; // Low + high alpha must NOT trigger cutout dilation when sRGB=false
        }
        VK_CHECK(preInitLinearNormal.LoadFromMemory(4, 4, synth.data(), false));
        VK_CHECK(!preInitLinearNormal.HasAlphaCutout());
        const auto& defBytes = preInitLinearNormal.GetDeferredRGBA();
        VK_CHECK(defBytes.size() == synth.size());
        if (defBytes.size() == synth.size()) {
            // Normal RGB at low-alpha texels must be preserved byte-for-byte (no color dilation corruption)
            VK_CHECK(defBytes[0] == 42u && defBytes[1] == 128u && defBytes[2] == 255u && defBytes[3] == 10u);
        }
    }

    VK_CHECK(rhi.InitImGuiBackend());
    VK_CHECK(rhi.IsImGuiBackendInitialized());

    // Deferred linear in-memory texture must now upload cleanly to Vulkan
    VK_CHECK(preInitLinearNormal.GetOrCreateVulkanHandle() != 0);

    // Companion displacement packing into normal.a + ROUGHNESS_MAP packed ORM regression tests
    const std::string rockNorPath = "assets/textures/polyhaven/aerial_rocks_02/aerial_rocks_02_nor.jpg";
    if (std::filesystem::exists(rockNorPath)) {
        Texture2D rockNor;
        VK_CHECK(rockNor.LoadFromFile(rockNorPath, false));
        VK_CHECK(rockNor.HasCompanionDisplacement());
        VK_CHECK(!rockNor.HasAlphaCutout());
        VK_CHECK(rockNor.GetOrCreateVulkanHandle() != 0);
    }

    const std::string plasterMatPath = "assets/materials/bw_aged_plaster.hela_mat";
    if (std::filesystem::exists(plasterMatPath)) {
        MaterialAsset plaster;
        VK_CHECK(plaster.Load(plasterMatPath));
        VK_CHECK(!plaster.MetallicRoughnessMapPath.empty());
        plaster.LoadTextures();
        VK_CHECK(plaster.MetallicRoughnessTexture != nullptr);
        if (plaster.MetallicRoughnessTexture) {
            VK_CHECK(plaster.MetallicRoughnessTexture->GetOrCreateVulkanHandle() != 0);
        }
    }

    const std::string hullMatPath = "assets/materials/xl_corrugated_hull.hela_mat";
    if (std::filesystem::exists(hullMatPath)) {
        MaterialAsset hull;
        VK_CHECK(hull.Load(hullMatPath));
        // "ORM_MAP none" in .hela_mat must not be treated as a real file path
        VK_CHECK(hull.MetallicRoughnessMapPath.empty());
    }

    rhi.SetFogColor({0.25f, 0.35f, 0.55f});
    VK_CHECK(std::abs(rhi.GetFogColor().z - 0.55f) < 1e-4f);

    Renderer3D renderer;
    renderer.SetWeather(WeatherType::Rain, 0.75f);
    rhi.SetRenderer(&renderer);

    Scene scene;
    Camera3D cam({0.0f, 3.0f, 8.0f}, -90.0f, -15.0f);

    // Populate scene with PBR primitive, point light, ThirdPersonPlayer tag, skinned characters & PolyHaven model
    Entity ground = scene.CreateEntity("GroundPlane");
    ground.GetTransform().Scale = {10.0f, 0.2f, 10.0f};
    ground.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 1.0f));

    Entity lamp = scene.CreateEntity("PointLamp");
    lamp.GetTransform().Position = {1.5f, 2.5f, 1.5f};
    lamp.AddPointLight(PointLightComponent({1.0f, 0.75f, 0.35f}, 2.5f, 10.0f));

    Entity spot = scene.CreateEntity("SpotLamp");
    spot.GetTransform().Position = {-2.5f, 3.8f, 2.5f};
    spot.GetTransform().Rotation = {-35.0f, 45.0f, 0.0f};
    PointLightComponent spotComp({0.85f, 0.92f, 1.0f}, 4.5f, 18.0f);
    spotComp.IsSpotLight = true;
    spotComp.CastShadows = true;
    spotComp.InnerConeAngle = 20.0f;
    spotComp.OuterConeAngle = 36.0f;
    spot.AddPointLight(spotComp);

    // Clustered Forward+: populate >12 dynamic lights across the scene + off-camera frustum test object
    for (int li = 0; li < 14; ++li) {
        Entity cl = scene.CreateEntity("ClusterTestLight_" + std::to_string(li));
        cl.GetTransform().Position = { -12.0f + static_cast<float>(li) * 2.0f, 1.8f, -2.0f + static_cast<float>(li % 3) * 1.5f };
        cl.AddPointLight(PointLightComponent({ 0.4f + 0.04f * li, 0.7f, 1.0f - 0.04f * li }, 1.6f, 8.0f));
    }

    Entity offFrustumCube = scene.CreateEntity("BehindCameraCulledCube");
    offFrustumCube.GetTransform().Position = { 0.0f, 3.0f, 35.0f };
    offFrustumCube.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 1.0f));

    Terrain terrain;
    VK_CHECK(terrain.Initialize(32, 64.0f, 8.0f));
    terrain.SetUseDevGrid(false);
    rhi.SetTerrain(&terrain);
    Entity terrainEnt = scene.CreateEntity("Vulkan Test Terrain");
    if (auto* rec = scene.FindRecord(terrainEnt.GetID())) {
        rec->HasTerrainComponent = true;
        rec->TerrainData.Enabled = true;
        rec->TerrainData.Resolution = 32;
        rec->TerrainData.WorldSize = 64.0f;
        rec->TerrainData.HeightScale = 8.0f;
        rec->TerrainData.Heights = terrain.GetHeightSamples();
        rec->TerrainData.PendingRestore = false;
    }
    VK_CHECK(scene.HasAnyTerrain());

    Entity playerEnt = scene.CreateEntity("ThirdPersonPlayer");
    if (auto* rec = scene.FindRecord(playerEnt.GetID())) {
        VK_CHECK(IsPlayerEntity(*rec));
    }

    // Active world-space projected Decal + VMA/deferred terrain update check
    Entity decalEnt = scene.CreateEntity("VulkanTestDecal");
    decalEnt.GetTransform().Position = {0.0f, 0.25f, 0.0f};
    decalEnt.AddDecal(DecalComponent("assets/textures/rune.png", {3.0f, 2.0f, 3.0f}));

    // Native Vulkan 3DGS EWA Conic Splatting entity (verifies dynamic GPU buffer growth > 7,281 & SH/EWA math)
    const std::string gsTestPath = std::filesystem::exists("assets/models/gaussian/reality_demo.ply")
        ? "assets/models/gaussian/reality_demo.ply"
        : "demo";
    Entity gsEnt = scene.CreateEntity("VulkanTestGaussianSplats");
    gsEnt.GetTransform().Position = {0.0f, 0.0f, 0.0f};
    gsEnt.AddGaussianSplat(GaussianSplatComponent(gsTestPath, 0.85f, false));

    const std::string soldierPath = "assets/models/player/scifi_soldier/sci-fi-soldier-rigged.fbx";
    if (std::filesystem::exists(soldierPath)) {
        auto soldierMdl = ModelManager::GetOrLoadModel(soldierPath);
        VK_CHECK(soldierMdl != nullptr && !soldierMdl->GetSubmeshes().empty());
        if (soldierMdl) {
            for (const auto& sub : soldierMdl->GetSubmeshes()) {
                if (sub.NormalMap) VK_CHECK(sub.NormalMap->GetOrCreateVulkanHandle() != 0);
                if (sub.ORMMap)    VK_CHECK(sub.ORMMap->GetOrCreateVulkanHandle() != 0);
            }
            AnimPose pose;
            if (soldierMdl->GetAnimationCount() > 0 && soldierMdl->SampleAnimationPose(0, 0.15, true, pose)) {
                soldierMdl->ApplyAnimationPose(pose);
            }
            Entity soldier = scene.CreateEntity("SciFiSoldierSkinned");
            soldier.GetTransform().Position = {-1.8f, 0.1f, 0.0f};
            soldier.AddSkeletalMesh(SkeletalMeshComponent(soldierPath));
        }
    }

    const std::string mannyPath = "assets/models/player/ue5_manny/manny.emm";
    if (std::filesystem::exists(mannyPath)) {
        auto mannyMdl = ModelManager::GetOrLoadModel(mannyPath);
        VK_CHECK(mannyMdl != nullptr && mannyMdl->GetSubmeshes().size() >= 1);
        if (mannyMdl) {
            for (const auto& sub : mannyMdl->GetSubmeshes()) {
                if (sub.NormalMap) VK_CHECK(sub.NormalMap->GetOrCreateVulkanHandle() != 0);
                if (sub.ORMMap)    VK_CHECK(sub.ORMMap->GetOrCreateVulkanHandle() != 0);
            }
            Entity manny = scene.CreateEntity("MannySkinned");
            manny.GetTransform().Position = {1.8f, 0.1f, 0.0f};
            manny.AddSkeletalMesh(SkeletalMeshComponent(mannyPath));
        }
    }

    const std::string dewaniPath = "assets/characters/dewani_ekkena.vrm";
    if (std::filesystem::exists(dewaniPath)) {
        auto dewaniMdl = ModelManager::GetOrLoadModel(dewaniPath);
        VK_CHECK(dewaniMdl != nullptr && dewaniMdl->IsVRMModel() && dewaniMdl->GetSubmeshes().size() == 23);
        if (dewaniMdl) {
            int dewaniBlendCount = 0;
            for (const auto& sub : dewaniMdl->GetSubmeshes()) {
                VK_CHECK(sub.SkinClusterCount == 249);
                VK_CHECK(sub.IsMToon);
                VK_CHECK(!sub.IsFoliage);
                VK_CHECK(std::abs(sub.MetallicFactor) < 1e-5f);
                if (sub.AlphaMode == MaterialAlphaMode::Blend) ++dewaniBlendCount;
                VK_CHECK(sub.AlbedoMap != nullptr && sub.AlbedoMap->GetOrCreateVulkanHandle() != 0);
                VK_CHECK(sub.NormalMap != nullptr && sub.NormalMap->GetOrCreateVulkanHandle() != 0);
            }
            VK_CHECK(dewaniBlendCount == 5);
            Entity dewani = scene.CreateEntity("DewaniVrmSkinned");
            dewani.GetTransform().Position = {0.0f, 0.1f, 2.2f};
            dewani.AddSkeletalMesh(SkeletalMeshComponent(dewaniPath));
        }
    }

    const std::string barrelPath = "assets/models/polyhaven/Barrel_01/Barrel_01_1k.gltf";
    if (std::filesystem::exists(barrelPath)) {
        PolyHavenBridge bridge;
        PolyHavenAsset* barrel = bridge.FindAssetMutable("Barrel_01");
        VK_CHECK(barrel != nullptr);
        if (barrel) {
            Entity barrelEnt = bridge.InstantiateInScene(*barrel, scene, {0.0f, 0.5f, 0.0f});
            VK_CHECK(barrelEnt.IsValid());
            // Also spawn a foreground barrel in front of HiZOccluderWall (z=3.5) so MeshletCull_CS has visible clusters
            Entity fgBarrel = bridge.InstantiateInScene(*barrel, scene, {1.4f, 0.5f, 5.4f});
            VK_CHECK(fgBarrel.IsValid());
            auto* rec = scene.FindRecord(barrelEnt.GetID());
            VK_CHECK(rec != nullptr && rec->HasMesh);
            if (rec) {
                VK_CHECK(rec->Mesh.ModelPath.find("Barrel_01") != std::string::npos);
            }
        }
        auto mdl = ModelManager::GetOrLoadModel(barrelPath);
        VK_CHECK(mdl != nullptr && !mdl->GetSubmeshes().empty());
        if (mdl && !mdl->GetSubmeshes().empty()) {
            const auto& sub0 = mdl->GetSubmeshes()[0];
            if (sub0.CPUBuffers_Indices.size() > 120) {
                VK_CHECK(sub0.LODs.size() >= 2 && !sub0.LODs[1].Indices.empty());
            }
            if (sub0.AlbedoMap) {
                const uintptr_t h1 = sub0.AlbedoMap->GetOrCreateVulkanHandle();
                const uintptr_t h2 = sub0.AlbedoMap->GetOrCreateVulkanHandle();
                VK_CHECK(h1 != 0 && h1 == h2);
            }
        }
    }

    VK_CHECK(renderer.GetFSRSystem() != nullptr);
    if (vulkan) {
        VK_CHECK(vulkan->HasHiZPipeline());

        // Verify KTX2 UASTC -> BC7 hardware compressed upload on active Vulkan device
        std::vector<uint8_t> ktxBuf(164, 0);
        const uint8_t magic[12] = { 0xAB, 0x4B, 0x54, 0x58, 0x20, 0x32, 0x30, 0xBB, 0x0D, 0x0A, 0x1A, 0x0A };
        std::memcpy(ktxBuf.data(), magic, 12);
        auto put32 = [&](size_t off, uint32_t v) { std::memcpy(ktxBuf.data() + off, &v, 4); };
        auto put64 = [&](size_t off, uint64_t v) { std::memcpy(ktxBuf.data() + off, &v, 8); };
        put32(12, 0u); put32(16, 1u); put32(20, 4u); put32(24, 4u);
        put32(36, 1u); put32(40, 1u); put32(48, 104u); put32(52, 44u);
        put64(80, 148u); put64(88, 16u); put64(96, 16u);
        put32(104, 44u); put32(112, 2u | (40u << 16));
        put32(116, 166u | (1u << 8) | (2u << 16));
        put32(120, 3u | (3u << 8));
        put32(132, (3u << 24));
        ktxBuf[148] = 8u; ktxBuf[149] = 200u;

        Texture2D bc7Tex;
        VK_CHECK(bc7Tex.LoadFromKTX2Memory(ktxBuf.data(), ktxBuf.size(), true));
        VK_CHECK(bc7Tex.IsCompressed());
        VK_CHECK(bc7Tex.GetOrCreateVulkanHandle() != 0);
    }

    // Add a large foreground wall occluder + hidden crate behind it so HiZCull_CS rejects the occluded object
    {
        Entity wall = scene.CreateEntity("HiZOccluderWall");
        wall.GetTransform().Position = {0.0f, 2.0f, 3.5f};
        wall.GetTransform().Scale = {9.0f, 5.0f, 0.8f};
        wall.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 1.0f));

        Entity hidden = scene.CreateEntity("HiZOccludedCrate");
        hidden.GetTransform().Position = {0.0f, 1.5f, -3.5f};
        hidden.GetTransform().Scale = {0.6f, 0.6f, 0.6f};
        hidden.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::TeakWood, true, 1.0f));
    }

    for (int f = 0; f < 4; ++f) {
        if (renderer.GetFSRSystem()) {
            renderer.GetFSRSystem()->SetQualityMode(f < 2 ? FSR3QualityMode::Quality : FSR3QualityMode::Off);
        }
        rhi.SetViewport(0.0f, 0.0f, 640.0f, 360.0f);
        rhi.BeginFrame();
        rhi.RenderScene(&scene, &cam, 0.016f);
        if (renderer.GetFSRSystem()) {
            const auto& stats = renderer.GetFSRSystem()->GetStats();
            if (f < 2) {
                VK_CHECK(stats.RenderWidth > 0 && stats.RenderWidth < stats.DisplayWidth);
            } else {
                VK_CHECK(stats.RenderWidth == stats.DisplayWidth);
            }
        }

        ImGui::GetIO().DisplaySize = ImVec2(640.0f, 360.0f);
        ImGui::GetIO().DeltaTime = 0.016f;
        ImGui_ImplVulkan_NewFrame();
        ImGui::NewFrame();
        ImGui::Render();
        rhi.RenderUI();

        rhi.EndFrame();
    }

    // 0x0 minimize guard + real Win32 client resize + swapchain + AAA offscreen target resize recoverability
    rhi.Resize(0, 0);
    {
        RECT rc = {0, 0, 800, 450};
        AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
        SetWindowPos(hwnd, nullptr, 0, 0, rc.right - rc.left, rc.bottom - rc.top,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    rhi.Resize(800, 450);
    rhi.SetViewport(0.0f, 0.0f, 800.0f, 450.0f);
    rhi.BeginFrame();
    rhi.RenderScene(&scene, &cam, 0.016f);
    rhi.EndFrame();

    // Pump 2 steady-state frames at 800x450 so Hi-Z depth pyramid & indirect occlusion stats populate cleanly
    for (int f = 0; f < 3; ++f) {
        rhi.SetViewport(0.0f, 0.0f, 800.0f, 450.0f);
        if (f == 2) {
            rhi.RequestNextFrameCapture();
        }
        rhi.BeginFrame();
        rhi.RenderScene(&scene, &cam, 0.016f);
        ImGui::GetIO().DisplaySize = ImVec2(800.0f, 450.0f);
        ImGui::GetIO().DeltaTime = 0.016f;
        ImGui_ImplVulkan_NewFrame();
        ImGui::NewFrame();
        ImGui::Render();
        rhi.RenderUI();
        rhi.EndFrame();
    }
    if (vulkan) {
        const auto hiz = vulkan->GetLastHiZStats();
        VK_CHECK(hiz.Active);
        VK_CHECK(hiz.MipCount >= 4u);
        VK_CHECK(hiz.TotalStaticItems >= 3u);
        VK_CHECK(hiz.OccludedOrCulledItems >= 1u);

        // Phase 6 Pack C + Boost Phase 1: Verify Vulkan Compute pipelines & live wiring
        VK_CHECK(vulkan->HasGpuParticles());
        VK_CHECK(vulkan->HasVolumetricFog());
        VK_CHECK(vulkan->HasGTAO());
        VK_CHECK(vulkan->HasMeshletCulling());
        VK_CHECK(vulkan->DidLastFrameUseComputeGTAO());
        VK_CHECK(vulkan->DidLastFrameRunVolumetricFog());

        // Boost Phase 3: Verify 3D LightProbe Volume, Half-Res SSGI, GPU Histogram Auto-Exposure & Meshlet Culling
        VK_CHECK(vulkan->HasLightProbeVolume());
        const uint32_t initialProbeBake = vulkan->GetUploadedLightProbeBakeCount();
        VK_CHECK(initialProbeBake >= 1u);
        VK_CHECK(vulkan->HasSSGI());
        VK_CHECK(vulkan->DidLastFrameRunSSGI());
        VK_CHECK(vulkan->HasAutoExposure());
        VK_CHECK(vulkan->DidLastFrameRunAutoExposure());

        const auto autoExp = vulkan->GetLastAutoExposure();
        const PostProcessSettings defaultPP{};
        const PostProcessSettings& ppSettings = renderer.GetPostProcessing() ? renderer.GetPostProcessing()->GetSettings() : defaultPP;
        const float minAllowedExp = std::exp2(ppSettings.AutoExposureMinEV) - 1e-3f;
        const float maxAllowedExp = std::exp2(ppSettings.AutoExposureMaxEV) + 1e-3f;
        VK_CHECK(autoExp.Active > 0.5f);
        VK_CHECK(std::isfinite(autoExp.AdaptedLuminance) && autoExp.AdaptedLuminance > 0.0f);
        VK_CHECK(std::isfinite(autoExp.AdaptedExposure) &&
                 autoExp.AdaptedExposure >= minAllowedExp &&
                 autoExp.AdaptedExposure <= maxAllowedExp);

        if (std::filesystem::exists(barrelPath)) {
            const auto mStats = vulkan->GetLastMeshletStats();
            VK_CHECK(mStats.visibleCount > 0u);
        }

        // Boost Phase 1: Verify Vulkan Viewport Screenshot Readback (full + sub-rect crop)
        std::vector<uint8_t> fullRgba;
        VK_CHECK(rhi.CaptureViewportRGBA(0, 0, 800, 450, fullRgba, false));
        VK_CHECK(fullRgba.size() == 800u * 450u * 4u);
        uint64_t rgbSum = 0;
        bool allOpaque = !fullRgba.empty();
        for (size_t i = 0; i + 3 < fullRgba.size(); i += 4) {
            rgbSum += fullRgba[i + 0] + fullRgba[i + 1] + fullRgba[i + 2];
            if (fullRgba[i + 3] != 255u) allOpaque = false;
        }
        VK_CHECK(rgbSum > 0u);
        VK_CHECK(allOpaque);

        std::vector<uint8_t> subRgba;
        VK_CHECK(rhi.CaptureViewportRGBA(100, 50, 200, 120, subRgba, false));
        VK_CHECK(subRgba.size() == 200u * 120u * 4u);
        if (fullRgba.size() == 800u * 450u * 4u && subRgba.size() == 200u * 120u * 4u) {
            const size_t fullIdx = (50u * 800u + 100u) * 4u;
            VK_CHECK(subRgba[0] == fullRgba[fullIdx + 0] &&
                     subRgba[1] == fullRgba[fullIdx + 1] &&
                     subRgba[2] == fullRgba[fullIdx + 2]);
        }

        // Boost Phase 3: Dynamic LightProbe re-bake -> verify GPU 3D volume sync picks up the new bake count
        VK_CHECK(LightProbeVolume::Get().GetResX() == 20 &&
                 LightProbeVolume::Get().GetResY() == 7 &&
                 LightProbeVolume::Get().GetResZ() == 20);
        LightProbeVolume::Get().BakeScene(&scene, 18.0f, 0.7f);
        rhi.BeginFrame();
        rhi.RenderScene(&scene, &cam, 0.016f);
        rhi.EndFrame();
        VK_CHECK(vulkan->GetUploadedLightProbeBakeCount() > initialProbeBake);

        // Flax-Level Visual Upgrade: Verify Point-Light Shadow Atlas (4 lights x 6 faces PCSS),
        // Box-Projected Local Reflection Probe (128x128x6 + dynamic recapture), & AgX/ACES tonemapping
        VK_CHECK(vulkan->HasPointShadowAtlas());
        VK_CHECK(vulkan->GetLastPointShadowLightCount() == 4u);
        VK_CHECK(vulkan->HasLocalReflectionProbe());
        const uint32_t initialLocalProbeCaptures = vulkan->GetLocalReflectionProbeCaptureCount();
        VK_CHECK(initialLocalProbeCaptures >= 1u);

        // Move camera > 3.5m to trigger live dynamic Local Reflection Probe re-capture & test ACES toggle
        const Vec3 savedCamPos = cam.GetPosition();
        cam.SetPosition(savedCamPos + Vec3(6.0f, 0.0f, 0.0f));
        PostProcessSettings acesPP{};
        acesPP.Tonemapper = TonemapperType::ACESFilm;
        if (renderer.GetPostProcessing()) {
            VK_CHECK(renderer.GetPostProcessing()->GetSettings().Tonemapper == TonemapperType::AgX);
            renderer.GetPostProcessing()->GetSettings().Tonemapper = TonemapperType::ACESFilm;
        } else {
            vulkan->SetPostProcessOverride(&acesPP);
        }
        rhi.RequestNextFrameCapture();
        rhi.BeginFrame();
        rhi.RenderScene(&scene, &cam, 0.016f);
        rhi.EndFrame();
        VK_CHECK(vulkan->GetLocalReflectionProbeCaptureCount() > initialLocalProbeCaptures);

        std::vector<uint8_t> acesRgba;
        VK_CHECK(rhi.CaptureViewportRGBA(0, 0, 800, 450, acesRgba, false));
        uint64_t acesSum = 0;
        for (size_t i = 0; i + 3 < acesRgba.size(); i += 4) {
            acesSum += acesRgba[i + 0] + acesRgba[i + 1] + acesRgba[i + 2];
        }
        VK_CHECK(acesSum > 0u);
        cam.SetPosition(savedCamPos);
        if (renderer.GetPostProcessing()) {
            renderer.GetPostProcessing()->GetSettings().Tonemapper = TonemapperType::AgX;
        } else {
            vulkan->SetPostProcessOverride(nullptr);
        }

        // Native Vulkan 3DGS EWA Conic Pipeline verification
        VK_CHECK(vulkan->HasGaussianSplatPipeline());
        const size_t renderedSplats = vulkan->GetLastGaussianSplatCount();
        VK_CHECK(renderedSplats > 0);
        if (gsTestPath != "demo") {
            // Proves old 7,281 billboard cap is gone and dynamic GPU buffer expansion succeeded
            VK_CHECK(renderedSplats > 10000);
        }
        if (auto* nexus = renderer.GetNexusRasterizer()) {
            const auto& insts = nexus->GetSortedInstances();
            VK_CHECK(insts.size() == renderedSplats);
            if (!insts.empty()) {
                const auto& sample = insts[insts.size() / 2];
                // Vulkan NDC depth strictly in [0..1] and positive-definite 2D EWA conic
                VK_CHECK(sample.ScreenPosRadius.z >= 0.0f && sample.ScreenPosRadius.z <= 1.0f);
                VK_CHECK(sample.ScreenPosRadius.w >= 0.5f);
                const float detConic = sample.Conic.x * sample.Conic.z - sample.Conic.y * sample.Conic.y;
                VK_CHECK(sample.Conic.x > 0.0f && sample.Conic.z > 0.0f && detConic > 0.0f);
            }
        }

        // Verify scene switch automatically re-bakes LightProbeVolume and re-captures LocalReflectionProbe,
        // and that rotated/parented roof occluders darken indoor sky visibility in LightProbeVolume.
        {
            Scene roomScene;
            Entity parentRoom = roomScene.CreateEntity("RotatedRoomParent");
            parentRoom.GetTransform().Position = { 0.0f, 0.0f, 0.0f };
            parentRoom.GetTransform().Rotation = { 0.0f, 90.0f, 0.0f };
            Entity roof = roomScene.CreateEntity("RoofSlab");
            roof.GetTransform().Position = { 0.0f, 3.0f, 0.0f };
            roof.GetTransform().Scale = { 12.0f, 0.4f, 4.0f };
            roof.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 1.0f));
            if (auto* roofRec = roomScene.FindRecord(roof.GetID())) {
                roofRec->ParentID = parentRoom.GetID();
            }

            Entity floorSlab = roomScene.CreateEntity("FloorSlab");
            floorSlab.GetTransform().Position = { 0.0f, 0.0f, 0.0f };
            floorSlab.GetTransform().Scale = { 12.0f, 0.2f, 12.0f };
            floorSlab.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 1.0f));

            const uint32_t probeBakeBeforeSwitch = vulkan->GetUploadedLightProbeBakeCount();
            const uint32_t localCapBeforeSwitch  = vulkan->GetLocalReflectionProbeCaptureCount();
            rhi.BeginFrame();
            rhi.RenderScene(&roomScene, &cam, 0.016f);
            rhi.EndFrame();
            VK_CHECK(vulkan->GetUploadedLightProbeBakeCount() > probeBakeBeforeSwitch);
            VK_CHECK(vulkan->GetLocalReflectionProbeCaptureCount() > localCapBeforeSwitch);

            // Because parentRoom rotated the 12x4 roof 90 deg around Y, the roof now spans Z in [-6,6], X in [-2,2].
            // A point at (0, 1.5, 4.0) is directly under the rotated roof and must have low sky visibility!
            const auto& lp = LightProbeVolume::Get();
            std::vector<float> volRGBA;
            lp.BuildGPUVolumeRGBA(volRGBA);
            float skyUnderRotatedRoof = 1.0f;
            float bestDist2 = 1e9f;
            for (int z = 0; z < lp.GetResZ(); ++z) {
                for (int y = 0; y < lp.GetResY(); ++y) {
                    for (int x = 0; x < lp.GetResX(); ++x) {
                        const Vec3 pPos = lp.GetProbeWorldPos(x, y, z);
                        const float d2 = (pPos - Vec3(0.0f, 1.5f, 4.0f)).LengthSquared();
                        if (d2 < bestDist2) {
                            bestDist2 = d2;
                            const size_t idx = (static_cast<size_t>(z) * lp.GetResY() * lp.GetResX() +
                                                static_cast<size_t>(y) * lp.GetResX() +
                                                static_cast<size_t>(x)) * 4u;
                            skyUnderRotatedRoof = volRGBA[idx + 3u];
                        }
                    }
                }
            }
            VK_CHECK(skyUnderRotatedRoof < 0.65f);
        }

        // Regression Check (Bug 2): All built-in primitives (Cube, Sphere, Cylinder, Plane) must use
        // CCW outward triangle winding with outward SmoothNormal, and Cube/Sphere/Cylinder with
        // ShadingModel=6 & OutlineWidth=0.05 must render red outline pixels on all 4 edges AND dark
        // non-inverted interior center pixels (no gl_FrontFacing normal flip).
        {
            struct PrimCheckSpec {
                Hela::RHI::Vulkan::VulkanDevice::BuiltInPrimitive prim;
                const char* name;
                float minAvgSmoothDot;
            };
            const PrimCheckSpec primSpecs[] = {
                { Hela::RHI::Vulkan::VulkanDevice::BuiltInPrimitive::Cube,     "Cube",     0.55f },
                { Hela::RHI::Vulkan::VulkanDevice::BuiltInPrimitive::Sphere,   "Sphere",   0.98f },
                { Hela::RHI::Vulkan::VulkanDevice::BuiltInPrimitive::Cylinder, "Cylinder", 0.68f },
                { Hela::RHI::Vulkan::VulkanDevice::BuiltInPrimitive::Plane,    "Plane",    0.99f },
            };
            for (const auto& ps : primSpecs) {
                std::vector<Hela::RHI::Vulkan::VulkanVertex> verts;
                std::vector<uint32_t> indices;
                Hela::RHI::Vulkan::VulkanDevice::BuildBuiltInPrimitive(ps.prim, verts, indices);
                VK_CHECK(!verts.empty() && !indices.empty() && (indices.size() % 3u == 0u));

                size_t nonDegenTris = 0;
                size_t ccwOutwardTris = 0;
                for (size_t i = 0; i + 2 < indices.size(); i += 3) {
                    const auto& v0 = verts[indices[i]];
                    const auto& v1 = verts[indices[i + 1]];
                    const auto& v2 = verts[indices[i + 2]];
                    const Vec3 triN = Vec3::Cross(v1.Position - v0.Position, v2.Position - v0.Position);
                    if (triN.LengthSquared() <= 1e-16f) continue;
                    ++nonDegenTris;
                    const Vec3 avgAuthoredN = v0.Normal + v1.Normal + v2.Normal;
                    if (Vec3::Dot(triN, avgAuthoredN) > 0.0f) {
                        ++ccwOutwardTris;
                    }
                }
                VK_CHECK(nonDegenTris > 0 && ccwOutwardTris == nonDegenTris);

                double dotSum = 0.0;
                float minDot = 1.0f;
                for (const auto& v : verts) {
                    const float d = Vec3::Dot(v.SmoothNormal.Normalized(), v.Normal.Normalized());
                    dotSum += static_cast<double>(d);
                    minDot = (std::min)(minDot, d);
                }
                const float avgDot = verts.empty() ? 0.0f : static_cast<float>(dotSum / static_cast<double>(verts.size()));
                std::printf("[vulkan_pipeline] %s winding: tris=%zu/%zu avgSmoothDot=%.4f minSmoothDot=%.4f\n",
                            ps.name, ccwOutwardTris, nonDegenTris, avgDot, minDot);
                VK_CHECK(minDot > 0.50f && avgDot >= ps.minAvgSmoothDot);
            }

            rhi.SetTerrain(nullptr);
            rhi.SetViewport(0.0f, 0.0f, 800.0f, 450.0f);
            const auto savedOutlinePP = renderer.GetPostProcessing() ? renderer.GetPostProcessing()->GetSettings() : PostProcessSettings{};
            PostProcessSettings outlinePP = savedOutlinePP;
            outlinePP.EnableTAA = false;
            outlinePP.EnableBloom = false;
            if (renderer.GetPostProcessing()) {
                renderer.GetPostProcessing()->GetSettings() = outlinePP;
            } else {
                vulkan->SetPostProcessOverride(&outlinePP);
            }

            struct ShapeRenderSpec {
                MeshShape shape;
                const char* name;
            };
            const ShapeRenderSpec shapeSpecs[] = {
                { MeshShape::Cube,     "Cube" },
                { MeshShape::Sphere,   "Sphere" },
                { MeshShape::Cylinder, "Cylinder" },
            };
            for (const auto& ss : shapeSpecs) {
                Scene outlineScene;
                Camera3D oCam({0.0f, 0.0f, 3.2f}, -90.0f, 0.0f);
                Entity ent = outlineScene.CreateEntity(std::string("Outline") + ss.name + "Check");
                ent.GetTransform().Position = {0.0f, 0.0f, 0.0f};
                MeshComponent mc(ss.shape, PBRMaterialType::PillarMarble, false, 1.0f);
                mc.ShadingModel = 6u;
                mc.BaseColor = {0.1f, 0.1f, 0.1f};
                mc.ShadeColor = {0.08f, 0.08f, 0.1f};
                mc.OutlineWidth = 0.05f;
                mc.OutlineColor = {1.0f, 0.0f, 0.0f};
                ent.AddMesh(mc);

                rhi.BeginFrame();
                rhi.RenderScene(&outlineScene, &oCam, 0.016f);
                rhi.EndFrame();

                rhi.RequestNextFrameCapture();
                rhi.BeginFrame();
                rhi.RenderScene(&outlineScene, &oCam, 0.016f);
                rhi.EndFrame();

                std::vector<uint8_t> outRgba;
                VK_CHECK(rhi.CaptureViewportRGBA(0, 0, 800, 450, outRgba, false));
                int topRed = 0, bottomRed = 0, leftRed = 0, rightRed = 0;
                uint8_t centerR = 255, centerG = 255, centerB = 255;
                if (outRgba.size() == 800u * 450u * 4u) {
                    auto isRed = [&](int x, int y) {
                        const size_t idx = (static_cast<size_t>(y) * 800u + static_cast<size_t>(x)) * 4u;
                        return outRgba[idx + 0] > 90 &&
                               static_cast<int>(outRgba[idx + 0]) > static_cast<int>(outRgba[idx + 1]) + 45 &&
                               static_cast<int>(outRgba[idx + 0]) > static_cast<int>(outRgba[idx + 2]) + 45;
                    };
                    for (int y = 20; y < 225; ++y) {
                        if (isRed(400, y)) ++topRed;
                    }
                    for (int y = 225; y < 430; ++y) {
                        if (isRed(400, y)) ++bottomRed;
                    }
                    for (int x = 150; x < 400; ++x) {
                        if (isRed(x, 225)) ++leftRed;
                    }
                    for (int x = 400; x < 650; ++x) {
                        if (isRed(x, 225)) ++rightRed;
                    }
                    const size_t cIdx = (225u * 800u + 400u) * 4u;
                    centerR = outRgba[cIdx + 0];
                    centerG = outRgba[cIdx + 1];
                    centerB = outRgba[cIdx + 2];
                }
                std::printf("[vulkan_pipeline] %s outline red px: top=%d bottom=%d left=%d right=%d center=(%u,%u,%u)\n",
                            ss.name, topRed, bottomRed, leftRed, rightRed, centerR, centerG, centerB);
                VK_CHECK(topRed > 0 && bottomRed > 0 && leftRed > 0 && rightRed > 0);
                // Dark BaseColor={0.1,0.1,0.1} with outward front-facing normal must stay dark at center
                // (gl_FrontFacing inversion would trigger full Fresnel rim ~75+ instead of <45).
                VK_CHECK(centerR < 45 && centerG < 45 && centerB < 45);
            }
            if (renderer.GetPostProcessing()) {
                renderer.GetPostProcessing()->GetSettings() = savedOutlinePP;
            } else {
                vulkan->SetPostProcessOverride(nullptr);
            }
        }

        // Regression Check (Bug 1): Untextured MToon glTF quads with baseColorFactor 1.0, 0.5, 0.1119
        // under TonemapperType::Linear must NOT suffer x^4.4 crushing.
        {
            auto b64Encode = [](const uint8_t* data, size_t len) -> std::string {
                static const char kTbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
                std::string out;
                out.reserve(((len + 2) / 3) * 4);
                for (size_t i = 0; i < len; i += 3) {
                    uint32_t v = static_cast<uint32_t>(data[i]) << 16;
                    if (i + 1 < len) v |= static_cast<uint32_t>(data[i + 1]) << 8;
                    if (i + 2 < len) v |= static_cast<uint32_t>(data[i + 2]);
                    out.push_back(kTbl[(v >> 18) & 63]);
                    out.push_back(kTbl[(v >> 12) & 63]);
                    out.push_back((i + 1 < len) ? kTbl[(v >> 6) & 63] : '=');
                    out.push_back((i + 2 < len) ? kTbl[v & 63] : '=');
                }
                return out;
            };
            // Quad [-0.4, 0.4] in XY facing +Z (2 triangles = 6 verts -> 6*3 pos + 6*3 norm = 36 floats = 144 bytes)
            const float quadData[36] = {
                -0.4f,-0.4f,0.0f,  0.4f,-0.4f,0.0f,  0.4f, 0.4f,0.0f,
                -0.4f,-0.4f,0.0f,  0.4f, 0.4f,0.0f, -0.4f, 0.4f,0.0f,
                 0.0f, 0.0f,1.0f,  0.0f, 0.0f,1.0f,  0.0f, 0.0f,1.0f,
                 0.0f, 0.0f,1.0f,  0.0f, 0.0f,1.0f,  0.0f, 0.0f,1.0f
            };
            const std::string b64 = b64Encode(reinterpret_cast<const uint8_t*>(quadData), sizeof(quadData));
            auto writeQuadGltf = [&](const std::string& path, float r, float g, float b) {
                std::ofstream f(path, std::ios::binary);
                f << R"({
  "asset": { "version": "2.0" },
  "extensionsUsed": ["VRMC_vrm", "VRMC_materials_mtoon"],
  "extensions": { "VRMC_vrm": { "specVersion": "1.0" } },
  "buffers": [{ "uri": "data:application/octet-stream;base64,)" << b64 << R"(", "byteLength": 144 }],
  "bufferViews": [
    { "buffer": 0, "byteOffset": 0,  "byteLength": 72 },
    { "buffer": 0, "byteOffset": 72, "byteLength": 72 }
  ],
  "accessors": [
    { "bufferView": 0, "componentType": 5126, "count": 6, "type": "VEC3", "min": [-0.4,-0.4,0.0], "max": [0.4,0.4,0.0] },
    { "bufferView": 1, "componentType": 5126, "count": 6, "type": "VEC3" }
  ],
  "materials": [{
    "name": "QuadMToon",
    "pbrMetallicRoughness": { "baseColorFactor": [)" << r << "," << g << "," << b << R"(, 1.0], "metallicFactor": 0.0, "roughnessFactor": 0.8 },
    "extensions": {
      "VRMC_materials_mtoon": {
        "specVersion": "1.0",
        "shadeColorFactor": [1.0, 1.0, 1.0],
        "shadingShiftFactor": 0.0,
        "shadingToonyFactor": 0.9
      }
    }
  }],
  "meshes": [{ "primitives": [{ "attributes": { "POSITION": 0, "NORMAL": 1 }, "material": 0 }] }],
  "nodes": [{ "mesh": 0 }],
  "scenes": [{ "nodes": [0] }],
  "scene": 0
})";
            };
            const std::string qFullPath = "hela_t_vk_qfull.gltf";
            const std::string qHalfPath = "hela_t_vk_qhalf.gltf";
            const std::string qBrowPath = "hela_t_vk_qbrow.gltf";
            writeQuadGltf(qFullPath, 1.0f, 1.0f, 1.0f);
            writeQuadGltf(qHalfPath, 0.5f, 0.5f, 0.5f);
            writeQuadGltf(qBrowPath, 0.1119f, 0.0612f, 0.0595f);

            Scene quadScene;
            Camera3D qCam({0.0f, 0.0f, 3.0f}, -90.0f, 0.0f);
            auto addQuad = [&](const char* name, const std::string& path, float x) {
                Entity e = quadScene.CreateEntity(name);
                e.GetTransform().Position = {x, 0.0f, 0.0f};
                MeshComponent m;
                m.ModelPath = path;
                m.CastsShadow = false;
                e.AddMesh(m);
            };
            addQuad("QFull", qFullPath, -1.0f);
            addQuad("QHalf", qHalfPath,  0.0f);
            addQuad("QBrow", qBrowPath,  1.0f);

            const auto savedPP = renderer.GetPostProcessing() ? renderer.GetPostProcessing()->GetSettings() : PostProcessSettings{};
            PostProcessSettings linearPP{};
            linearPP.Tonemapper = TonemapperType::Linear;
            linearPP.EnableAutoExposure = false;
            linearPP.Exposure = 0.5f;
            linearPP.EnableColorGrade = false;
            linearPP.EnableVignette = false;
            linearPP.EnableBloom = false;
            linearPP.EnableSSAO = false;
            linearPP.EnableSSGI = false;
            linearPP.EnableSSR = false;
            linearPP.EnableTAA = false;
            linearPP.EnableLensFlare = false;
            linearPP.EnableVolumetricFog = false;
            if (renderer.GetPostProcessing()) {
                renderer.GetPostProcessing()->GetSettings() = linearPP;
            } else {
                vulkan->SetPostProcessOverride(&linearPP);
            }
            rhi.SetViewport(0.0f, 0.0f, 800.0f, 450.0f);
            rhi.BeginFrame();
            rhi.RenderScene(&quadScene, &qCam, 0.016f);
            rhi.EndFrame();

            rhi.RequestNextFrameCapture();
            rhi.BeginFrame();
            rhi.RenderScene(&quadScene, &qCam, 0.016f);
            rhi.EndFrame();

            std::vector<uint8_t> qRgba;
            VK_CHECK(rhi.CaptureViewportRGBA(0, 0, 800, 450, qRgba, false));
            auto projectX = [&](float wx) -> int {
                const Mat4 vp = qCam.GetProjectionMatrix(800.0f / 450.0f) * qCam.GetViewMatrix();
                const float cx = vp.m[0] * wx + vp.m[12];
                const float cw = vp.m[3] * wx + vp.m[15];
                const float ndcX = cx / ((std::abs(cw) > 1e-5f) ? cw : 1.0f);
                return std::clamp(static_cast<int>(std::lround((ndcX * 0.5f + 0.5f) * 800.0f)), 0, 799);
            };
            auto sampleLinearR = [&](int x, int y, uint8_t& outByte) -> float {
                const size_t idx = (static_cast<size_t>(y) * 800u + static_cast<size_t>(x)) * 4u;
                outByte = qRgba[idx + 0];
                return std::pow(static_cast<float>(outByte) / 255.0f, 2.2f);
            };
            uint8_t rFull = 0, rHalf = 0, rBrow = 0;
            float lFull = 0.0f, lHalf = 0.0f, lBrow = 0.0f;
            if (qRgba.size() == 800u * 450u * 4u) {
                lFull = sampleLinearR(projectX(-1.0f), 225, rFull);
                lHalf = sampleLinearR(projectX( 0.0f), 225, rHalf);
                lBrow = sampleLinearR(projectX( 1.0f), 225, rBrow);
            }
            const float halfRatio = (lFull > 1e-4f) ? (lHalf / lFull) : 0.0f;
            const float browRatio = (lFull > 1e-4f) ? (lBrow / lFull) : 0.0f;
            std::printf("[vulkan_pipeline] MToon bcf linear check: full=%u(%.3f) half=%u(%.3f, ratio=%.3f) brow=%u(%.3f, ratio=%.3f)\n",
                        rFull, lFull, rHalf, lHalf, halfRatio, rBrow, lBrow, browRatio);
            VK_CHECK(rFull > 100);
            VK_CHECK(halfRatio > 0.35f && halfRatio < 0.65f);
            VK_CHECK(rBrow > 25 && browRatio > 0.06f && browRatio < 0.20f);

            if (renderer.GetPostProcessing()) {
                renderer.GetPostProcessing()->GetSettings() = savedPP;
            } else {
                vulkan->SetPostProcessOverride(nullptr);
            }
            std::error_code ec;
            std::filesystem::remove(qFullPath, ec);
            std::filesystem::remove(qHalfPath, ec);
            std::filesystem::remove(qBrowPath, ec);
            std::filesystem::remove(ModelManager::GetCookedHMeshPath(qFullPath), ec);
            std::filesystem::remove(ModelManager::GetCookedHMeshPath(qHalfPath), ec);
            std::filesystem::remove(ModelManager::GetCookedHMeshPath(qBrowPath), ec);
        }

        // Regression Check (Bug 4): Mixed VRM (Seed-san.vrm) renders cleanly with 13 MToon + 8 non-MToon submeshes
        const std::string seedVrmPath = "assets/characters/Seed-san.vrm";
        if (std::filesystem::exists(seedVrmPath)) {
            auto seedMdl = ModelManager::GetOrLoadModel(seedVrmPath);
            VK_CHECK(seedMdl != nullptr && seedMdl->IsVRMModel());
            if (seedMdl) {
                int mtoonCount = 0, pbrCount = 0;
                for (const auto& s : seedMdl->GetSubmeshes()) {
                    if (s.IsMToon) ++mtoonCount;
                    else ++pbrCount;
                }
                VK_CHECK(mtoonCount == 13 && pbrCount == 8);
                Scene seedScene;
                Camera3D sCam({0.0f, 1.2f, 3.0f}, -90.0f, -5.0f);
                Entity seedEnt = seedScene.CreateEntity("SeedSanVrm");
                seedEnt.AddSkeletalMesh(SkeletalMeshComponent(seedVrmPath));
                rhi.BeginFrame();
                rhi.RenderScene(&seedScene, &sCam, 0.016f);
                rhi.EndFrame();
            }
        }

        // M3 Feature 8 Check: Static prop cel/foliage routing (anime_sakura_tree.obj + arcane_blade.obj + alpha-mask primitive)
        if (std::filesystem::exists("assets/models/anime_sakura_tree.obj") &&
            std::filesystem::exists("assets/materials/anime_sakura_tree.hela_mat") &&
            std::filesystem::exists("assets/models/arcane_blade.obj") &&
            std::filesystem::exists("assets/materials/anime_arcane_blade.hela_mat")) {
            rhi.SetTerrain(nullptr);
            rhi.SetViewport(0.0f, 0.0f, 800.0f, 450.0f);
            const auto savedM3PP = renderer.GetPostProcessing() ? renderer.GetPostProcessing()->GetSettings() : PostProcessSettings{};
            PostProcessSettings m3PP = PostProcessSettings::CreateAnimePreset(true);
            m3PP.EnableTAA = false;
            m3PP.EnableBloom = false;
            if (renderer.GetPostProcessing()) {
                renderer.GetPostProcessing()->GetSettings() = m3PP;
            } else {
                vulkan->SetPostProcessOverride(&m3PP);
            }

            // Sakura Tree with anime_sakura_tree.hela_mat -> pink blossom pixels
            {
                Scene treeScene;
                Camera3D tCam({0.0f, 2.2f, 5.8f}, -90.0f, -8.0f);
                Entity treeEnt = treeScene.CreateEntity("SakuraTreeProp");
                treeEnt.GetTransform().Position = {0.0f, 0.0f, 0.0f};
                treeEnt.AddMesh(MeshComponent("assets/models/anime_sakura_tree.obj", "assets/materials/anime_sakura_tree.hela_mat"));

                rhi.BeginFrame();
                rhi.RenderScene(&treeScene, &tCam, 0.016f);
                rhi.EndFrame();

                rhi.RequestNextFrameCapture();
                rhi.BeginFrame();
                rhi.RenderScene(&treeScene, &tCam, 0.016f);
                rhi.EndFrame();

                std::vector<uint8_t> treeRgba;
                VK_CHECK(rhi.CaptureViewportRGBA(0, 0, 800, 450, treeRgba, false));
                int pinkPixels = 0;
                if (treeRgba.size() == 800u * 450u * 4u) {
                    for (size_t i = 0; i < treeRgba.size(); i += 4) {
                        const int r = treeRgba[i + 0], g = treeRgba[i + 1], b = treeRgba[i + 2];
                        if (r > 95 && r > g + 15 && b > g + 5) ++pinkPixels;
                    }
                }
                std::printf("[vulkan_pipeline] M3 SakuraTree pink blossom pixels=%d\n", pinkPixels);
                VK_CHECK(pinkPixels > 80);
            }

            // Arcane Blade with anime_arcane_blade.hela_mat + entity red outline override
            {
                Scene bladeScene;
                Camera3D bCam({0.0f, 0.6f, 2.6f}, -90.0f, -5.0f);
                Entity bladeEnt = bladeScene.CreateEntity("ArcaneBladeProp");
                bladeEnt.GetTransform().Position = {0.0f, 0.0f, 0.0f};
                MeshComponent bmc("assets/models/arcane_blade.obj", "assets/materials/anime_arcane_blade.hela_mat");
                bmc.OutlineWidth = 0.04f;
                bmc.OutlineColor = {1.0f, 0.0f, 0.0f};
                bladeEnt.AddMesh(bmc);

                Entity folLeafEnt = bladeScene.CreateEntity("FoliageLeafMaskCube");
                folLeafEnt.GetTransform().Position = {1.5f, 0.0f, 0.0f};
                folLeafEnt.AddMesh(MeshComponent(MeshShape::Cube, "assets/materials/anime_foliage_leaf.hela_mat", false, 1.0f));

                rhi.BeginFrame();
                rhi.RenderScene(&bladeScene, &bCam, 0.016f);
                rhi.EndFrame();

                rhi.RequestNextFrameCapture();
                rhi.BeginFrame();
                rhi.RenderScene(&bladeScene, &bCam, 0.016f);
                rhi.EndFrame();

                std::vector<uint8_t> bladeRgba;
                VK_CHECK(rhi.CaptureViewportRGBA(0, 0, 800, 450, bladeRgba, false));
                int redOutlinePx = 0;
                if (bladeRgba.size() == 800u * 450u * 4u) {
                    for (size_t i = 0; i < bladeRgba.size(); i += 4) {
                        const int r = bladeRgba[i + 0], g = bladeRgba[i + 1], b = bladeRgba[i + 2];
                        if (r > 90 && r > g + 45 && r > b + 45) ++redOutlinePx;
                    }
                }
                std::printf("[vulkan_pipeline] M3 ArcaneBlade red outline override pixels=%d\n", redOutlinePx);
                VK_CHECK(redOutlinePx > 5);
            }

            if (renderer.GetPostProcessing()) {
                renderer.GetPostProcessing()->GetSettings() = savedM3PP;
            } else {
                vulkan->SetPostProcessOverride(nullptr);
            }
        }

        // M3 Feature 9 Check: Stylized Terrain Tint Linearization + Untextured/Textured Foliage + Read-Only Depth Water
        {
            Terrain m3Terrain;
            VK_CHECK(m3Terrain.Initialize(32, 40.0f, 6.0f));
            m3Terrain.SetUseDevGrid(false);
            m3Terrain.SetLayerTexture(0, "assets/textures/anime/anime_meadow_grass.png", "");
            m3Terrain.GetLayer(0).TintColor = {0.55f, 0.92f, 0.50f};
            // Slope terrain heights from -1.5m to +1.5m along X so water shoreline depth varies smoothly
            std::vector<float> slopeH(32u * 32u, 0.0f);
            for (int z = 0; z < 32; ++z) {
                for (int x = 0; x < 32; ++x) {
                    const float t = static_cast<float>(x) / 31.0f;
                    slopeH[static_cast<size_t>(z) * 32u + static_cast<size_t>(x)] = (t - 0.5f) * 3.0f;
                }
            }
            m3Terrain.SetHeightSamples(slopeH, 32, 40.0f, 6.0f);
            rhi.SetTerrain(&m3Terrain);

            FoliageSystem m3Foliage;
            WaterSystem m3Water;
            VK_CHECK(m3Water.Initialize());

            std::vector<FoliageInstance> fInst;
            for (int i = 0; i < 40; ++i) {
                FoliageInstance fi;
                fi.Position = {4.0f + static_cast<float>(i % 8) * 0.45f, m3Terrain.GetHeightAt(4.0f, 0.0f), static_cast<float>(i / 8 - 2) * 0.45f};
                fi.Scale = 1.4f;
                fi.Type = 0;
                fi.Color = {0.35f, 0.85f, 0.25f};
                fInst.push_back(fi);
            }
            m3Foliage.SetInstances(std::move(fInst));

            m3Water.SetEnabled(true);
            m3Water.SetPosition({-2.0f, 0.15f, 0.0f});
            m3Water.SetSize({14.0f, 14.0f});
            m3Water.SetTint({0.20f, 0.80f, 0.86f}, {0.03f, 0.22f, 0.48f});

            vulkan->SetFoliage(&m3Foliage);
            vulkan->SetWater(&m3Water);

            Scene worldScene;
            Entity tEnt = worldScene.CreateEntity("M3TerrainEntity");
            if (auto* rec = worldScene.FindRecord(tEnt.GetID())) {
                rec->HasTerrainComponent = true;
                rec->TerrainData.Enabled = true;
                rec->TerrainData.Resolution = 32;
                rec->TerrainData.WorldSize = 40.0f;
                rec->TerrainData.HeightScale = 6.0f;
                rec->TerrainData.Heights = m3Terrain.GetHeightSamples();
                rec->TerrainData.PendingRestore = false;
            }
            Camera3D wCam({0.0f, 4.5f, 9.5f}, -90.0f, -24.0f);
            rhi.SetViewport(0.0f, 0.0f, 800.0f, 450.0f);

            // Frame 1 & 2: Untextured Foliage + Water + Terrain
            m3Foliage.SetAlbedoTexture("");
            rhi.BeginFrame();
            rhi.RenderScene(&worldScene, &wCam, 0.016f);
            rhi.EndFrame();

            rhi.RequestNextFrameCapture();
            rhi.BeginFrame();
            rhi.RenderScene(&worldScene, &wCam, 0.016f);
            rhi.EndFrame();

            std::vector<uint8_t> worldRgba;
            VK_CHECK(rhi.CaptureViewportRGBA(0, 0, 800, 450, worldRgba, false));
            int waterOrGrassPx = 0;
            if (worldRgba.size() == 800u * 450u * 4u) {
                for (size_t i = 0; i < worldRgba.size(); i += 4) {
                    const int g = worldRgba[i + 1], b = worldRgba[i + 2];
                    if (g > 60 || b > 70) ++waterOrGrassPx;
                }
            }
            std::printf("[vulkan_pipeline] M3 Terrain+Water+UntexturedFoliage active pixels=%d\n", waterOrGrassPx);
            VK_CHECK(waterOrGrassPx > 10000);

            // Frame 3: Textured Foliage (anime_meadow_grass.png)
            m3Foliage.SetAlbedoTexture("assets/textures/anime/anime_meadow_grass.png");
            rhi.RequestNextFrameCapture();
            rhi.BeginFrame();
            rhi.RenderScene(&worldScene, &wCam, 0.016f);
            rhi.EndFrame();
            std::vector<uint8_t> texFolRgba;
            VK_CHECK(rhi.CaptureViewportRGBA(0, 0, 800, 450, texFolRgba, false));
            VK_CHECK(texFolRgba.size() == 800u * 450u * 4u);
            int texFolActivePx = 0;
            for (size_t i = 0; i < texFolRgba.size(); i += 4) {
                const int g = texFolRgba[i + 1], b = texFolRgba[i + 2];
                if (g > 60 || b > 70) ++texFolActivePx;
            }
            VK_CHECK(texFolActivePx > 10000);
            VK_CHECK(texFolActivePx <= static_cast<int>(static_cast<float>(waterOrGrassPx) * 1.15f));

            // Frame 4-6: Isolated Foliage Silhouette (Opaque-RGB vs RGBA Cutout) & Bark Protection Check
            {
                rhi.SetTerrain(nullptr);
                vulkan->SetWater(nullptr);

                FoliageSystem folProbe;
                std::vector<FoliageInstance> probeInst;
                for (int i = 0; i < 16; ++i) {
                    FoliageInstance fi;
                    fi.Position = {-1.5f + static_cast<float>(i % 4) * 0.25f, 0.0f, static_cast<float>(i / 4 - 2) * 0.25f};
                    fi.Scale = 1.6f;
                    fi.Type = 0;
                    fi.Color = {0.35f, 0.90f, 0.25f};
                    probeInst.push_back(fi);
                }
                {
                    FoliageInstance oak;
                    oak.Position = {1.3f, 0.0f, 0.0f};
                    oak.Scale = 1.2f;
                    oak.Type = 6; // Emits rigid fType==4.0 bark trunk below canopy
                    oak.Color = {0.25f, 0.72f, 0.22f};
                    probeInst.push_back(oak);
                }
                folProbe.SetInstances(std::move(probeInst));
                vulkan->SetFoliage(&folProbe);

                Scene emptyFolScene;
                Camera3D folCam({0.0f, 1.1f, 5.2f}, -90.0f, -4.0f);
                auto renderFolAndMeasure = [&](int& outGrassPx, int& outBarkPx) {
                    rhi.BeginFrame();
                    rhi.RenderScene(&emptyFolScene, &folCam, 0.0f);
                    rhi.EndFrame();
                    rhi.RequestNextFrameCapture();
                    rhi.BeginFrame();
                    rhi.RenderScene(&emptyFolScene, &folCam, 0.0f);
                    rhi.EndFrame();
                    std::vector<uint8_t> rgba;
                    VK_CHECK(rhi.CaptureViewportRGBA(0, 0, 800, 450, rgba, false));
                    outGrassPx = 0;
                    outBarkPx = 0;
                    if (rgba.size() == 800u * 450u * 4u) {
                        for (int y = 160; y < 450; ++y) {
                            for (int x = 0; x < 800; ++x) {
                                const size_t idx = (static_cast<size_t>(y) * 800u + static_cast<size_t>(x)) * 4u;
                                const int r = rgba[idx + 0], g = rgba[idx + 1], b = rgba[idx + 2];
                                if (x < 400 && g > r + 15 && g > b + 20) {
                                    ++outGrassPx;
                                } else if (x >= 400 && y >= 210 && r > b + 5 && r >= g && g < 110) {
                                    ++outBarkPx;
                                }
                            }
                        }
                    }
                };

                folProbe.SetAlbedoTexture("");
                int untexGrassPx = 0, untexBarkPx = 0;
                renderFolAndMeasure(untexGrassPx, untexBarkPx);

                // Opaque-RGB texture must keep procedural blade silhouette (not solid quads) and keep bark intact
                folProbe.SetAlbedoTexture("assets/textures/anime/anime_meadow_grass.png");
                int rgbGrassPx = 0, rgbBarkPx = 0;
                renderFolAndMeasure(rgbGrassPx, rgbBarkPx);

                // Genuine RGBA cutout texture must discard alpha margins while protecting fType==4.0 bark
                std::vector<uint8_t> cutoutPx(64u * 64u * 4u, 0u);
                for (int py = 0; py < 64; ++py) {
                    for (int px = 0; px < 64; ++px) {
                        const size_t i = (static_cast<size_t>(py) * 64u + static_cast<size_t>(px)) * 4u;
                        const bool inside = (px >= 16 && px < 48);
                        cutoutPx[i + 0] = inside ? 90 : 0;
                        cutoutPx[i + 1] = inside ? 235 : 0;
                        cutoutPx[i + 2] = inside ? 75 : 0;
                        cutoutPx[i + 3] = inside ? 255 : 0;
                    }
                }
                auto cutoutTex = std::make_shared<Texture2D>();
                VK_CHECK(cutoutTex->LoadFromMemory(64, 64, cutoutPx.data(), true));
                VK_CHECK(cutoutTex->HasAlphaCutout());
                folProbe.SetAlbedoTexture(cutoutTex);
                int rgbaGrassPx = 0, rgbaBarkPx = 0;
                renderFolAndMeasure(rgbaGrassPx, rgbaBarkPx);

                std::printf("[vulkan_pipeline] M3 Foliage silhouette untex=(g=%d,b=%d) opaqueRGB=(g=%d,b=%d) cutoutRGBA=(g=%d,b=%d)\n",
                            untexGrassPx, untexBarkPx, rgbGrassPx, rgbBarkPx, rgbaGrassPx, rgbaBarkPx);
                VK_CHECK(untexGrassPx > 500 && untexBarkPx > 200);
                VK_CHECK(rgbGrassPx > 200 && rgbGrassPx <= static_cast<int>(static_cast<float>(untexGrassPx) * 1.15f));
                VK_CHECK(rgbBarkPx >= static_cast<int>(static_cast<float>(untexBarkPx) * 0.85f));
                VK_CHECK(rgbaGrassPx > 200 && rgbaGrassPx < static_cast<int>(static_cast<float>(untexGrassPx) * 1.50f));
                VK_CHECK(rgbaBarkPx >= static_cast<int>(static_cast<float>(untexBarkPx) * 0.85f));

                vulkan->SetFoliage(nullptr);
            }

            // Frame 7-8: WaterSystem::SetSize({14,14} -> {18,18}) GPU Mesh Sync Regression Check
            {
                Terrain dryTerrain;
                VK_CHECK(dryTerrain.Initialize(32, 40.0f, 6.0f));
                dryTerrain.SetUseDevGrid(false);
                dryTerrain.GetLayer(0).TintColor = {0.82f, 0.72f, 0.08f};
                dryTerrain.Flatten(-0.8f);
                rhi.SetTerrain(&dryTerrain);

                WaterSystem resizeWater;
                VK_CHECK(resizeWater.Initialize());
                resizeWater.SetEnabled(true);
                resizeWater.SetPosition({0.0f, 0.0f, 0.0f});
                resizeWater.SetSize({14.0f, 14.0f});
                resizeWater.SetTint({0.10f, 0.72f, 0.96f}, {0.02f, 0.24f, 0.68f});
                vulkan->SetWater(&resizeWater);

                Scene waterResizeScene;
                Entity wtEnt = waterResizeScene.CreateEntity("WaterResizeTerrain");
                if (auto* rec = waterResizeScene.FindRecord(wtEnt.GetID())) {
                    rec->HasTerrainComponent = true;
                    rec->TerrainData.Enabled = true;
                    rec->TerrainData.Resolution = 32;
                    rec->TerrainData.WorldSize = 40.0f;
                    rec->TerrainData.HeightScale = 6.0f;
                    rec->TerrainData.Heights = dryTerrain.GetHeightSamples();
                    rec->TerrainData.PendingRestore = false;
                }
                Camera3D wrCam({-8.2f, 3.2f, 4.2f}, -90.0f, -38.0f);
                auto sampleCenterPatch = [&](int& avgR, int& avgG, int& avgB) {
                    rhi.BeginFrame();
                    rhi.RenderScene(&waterResizeScene, &wrCam, 0.016f);
                    rhi.EndFrame();
                    rhi.RequestNextFrameCapture();
                    rhi.BeginFrame();
                    rhi.RenderScene(&waterResizeScene, &wrCam, 0.016f);
                    rhi.EndFrame();
                    std::vector<uint8_t> rgba;
                    VK_CHECK(rhi.CaptureViewportRGBA(0, 0, 800, 450, rgba, false));
                    int sr = 0, sg = 0, sb = 0, cnt = 0;
                    if (rgba.size() == 800u * 450u * 4u) {
                        for (int y = 217; y < 233; ++y) {
                            for (int x = 392; x < 408; ++x) {
                                const size_t idx = (static_cast<size_t>(y) * 800u + static_cast<size_t>(x)) * 4u;
                                sr += rgba[idx + 0];
                                sg += rgba[idx + 1];
                                sb += rgba[idx + 2];
                                ++cnt;
                            }
                        }
                    }
                    avgR = cnt > 0 ? sr / cnt : 0;
                    avgG = cnt > 0 ? sg / cnt : 0;
                    avgB = cnt > 0 ? sb / cnt : 0;
                };

                int r14 = 0, g14 = 0, b14 = 0;
                sampleCenterPatch(r14, g14, b14);

                resizeWater.SetSize({18.0f, 18.0f});
                int r18 = 0, g18 = 0, b18 = 0;
                sampleCenterPatch(r18, g18, b18);

                std::printf("[vulkan_pipeline] M3 Water SetSize x=-8.2: 14x14=(%d,%d,%d) 18x18=(%d,%d,%d)\n",
                            r14, g14, b14, r18, g18, b18);
                VK_CHECK(r14 > b14 + 15);
                VK_CHECK(b18 > r18 + 15);
            }

            vulkan->SetFoliage(nullptr);
            vulkan->SetWater(nullptr);
            rhi.SetTerrain(nullptr);
        }

        // M3 Feature 10 Check: Midtone-Crush Fix + CreateAnimePreset + RX580Headroom & PostProcessVolume
        {
            const auto savedPP = renderer.GetPostProcessing() ? renderer.GetPostProcessing()->GetSettings() : PostProcessSettings{};
            rhi.SetTerrain(nullptr);
            rhi.SetViewport(0.0f, 0.0f, 800.0f, 450.0f);

            // 1. Midtone crush regression check: luma ~ 0.5 with high ShadowTealTint & HighlightWarmTint must NOT crush midtones
            {
                Scene midScene;
                Camera3D mCam({0.0f, 0.0f, 2.2f}, -90.0f, 0.0f);
                Entity mEnt = midScene.CreateEntity("MidtoneQuad");
                MeshComponent mc(MeshShape::Cube, PBRMaterialType::PillarMarble, false, 1.0f);
                mc.ShadingModel = 6u;
                mc.BaseColor = {0.75f, 0.75f, 0.75f};
                mc.ShadeColor = {0.75f, 0.75f, 0.75f};
                mEnt.AddMesh(mc);

                PostProcessSettings midPP{};
                midPP.Tonemapper = TonemapperType::Linear;
                midPP.EnableAutoExposure = false;
                midPP.Exposure = 1.0f;
                midPP.EnableColorGrade = false;
                midPP.Saturation = 1.0f;
                midPP.Contrast = 1.0f;
                midPP.EnableVignette = false;
                midPP.EnableBloom = false;
                midPP.EnableSSAO = false;
                midPP.EnableSSGI = false;
                midPP.EnableSSR = false;
                midPP.EnableTAA = false;
                midPP.EnableLensFlare = false;
                midPP.EnableVolumetricFog = false;

                auto renderAndSampleCenter = [&](const PostProcessSettings& cfg, uint8_t& outR, uint8_t& outG, uint8_t& outB) {
                    if (renderer.GetPostProcessing()) {
                        renderer.GetPostProcessing()->GetSettings() = cfg;
                    } else {
                        vulkan->SetPostProcessOverride(&cfg);
                    }
                    rhi.BeginFrame();
                    rhi.RenderScene(&midScene, &mCam, 0.016f);
                    rhi.EndFrame();
                    rhi.RequestNextFrameCapture();
                    rhi.BeginFrame();
                    rhi.RenderScene(&midScene, &mCam, 0.016f);
                    rhi.EndFrame();
                    std::vector<uint8_t> rgba;
                    VK_CHECK(rhi.CaptureViewportRGBA(0, 0, 800, 450, rgba, false));
                    if (rgba.size() == 800u * 450u * 4u) {
                        const size_t cIdx = (225u * 800u + 400u) * 4u;
                        outR = rgba[cIdx + 0];
                        outG = rgba[cIdx + 1];
                        outB = rgba[cIdx + 2];
                    }
                };

                uint8_t bR = 0, bG = 0, bB = 0;
                renderAndSampleCenter(midPP, bR, bG, bB);

                midPP.EnableColorGrade = true;
                midPP.AnimeGrading = true;
                midPP.ShadowTealTint = 0.85f;
                midPP.HighlightWarmTint = 0.85f;
                uint8_t gR = 0, gG = 0, gB = 0;
                renderAndSampleCenter(midPP, gR, gG, gB);

                std::printf("[vulkan_pipeline] M3 midtone non-crush: ungraded=(%u,%u,%u) graded=(%u,%u,%u)\n",
                            bR, bG, bB, gR, gG, gB);
                VK_CHECK(bG >= 90);
                VK_CHECK(static_cast<float>(gG) >= static_cast<float>(bG) * 0.85f);
            }

            // 2. RX 580 headroom toggle on CreateAnimePreset + PostProcessVolumeComponent
            {
                Scene emptyScene;
                Camera3D eCam({0.0f, 1.5f, 4.0f}, -90.0f, 0.0f);

                PostProcessSettings animeFull = PostProcessSettings::CreateAnimePreset(false);
                if (renderer.GetPostProcessing()) {
                    renderer.GetPostProcessing()->GetSettings() = animeFull;
                } else {
                    vulkan->SetPostProcessOverride(&animeFull);
                }
                rhi.BeginFrame();
                rhi.RenderScene(&emptyScene, &eCam, 0.016f);
                rhi.EndFrame();
                VK_CHECK(vulkan->DidLastFrameRunSSGI());
                VK_CHECK(vulkan->DidLastFrameRunVolumetricFog());

                PostProcessSettings animeRx = PostProcessSettings::CreateAnimePreset(true);
                if (renderer.GetPostProcessing()) {
                    renderer.GetPostProcessing()->GetSettings() = animeRx;
                } else {
                    vulkan->SetPostProcessOverride(&animeRx);
                }
                rhi.BeginFrame();
                rhi.RenderScene(&emptyScene, &eCam, 0.016f);
                rhi.EndFrame();
                VK_CHECK(!vulkan->DidLastFrameRunSSGI());
                VK_CHECK(!vulkan->DidLastFrameRunVolumetricFog());

                // Also verify PostProcessVolumeComponent drives RX580Headroom automatically when no override is set
                if (renderer.GetPostProcessing()) {
                    renderer.GetPostProcessing()->GetSettings() = animeFull;
                } else {
                    vulkan->SetPostProcessOverride(nullptr);
                }
                Entity ppEnt = emptyScene.CreateEntity("M3AnimeHeadroomVol");
                PostProcessVolumeComponent ppv;
                ppv.IsUnbound = true;
                ppv.AnimeGrading = true;
                ppv.RX580Headroom = true;
                ppEnt.AddPostProcessVolume(ppv);

                rhi.BeginFrame();
                rhi.RenderScene(&emptyScene, &eCam, 0.016f);
                rhi.EndFrame();
                VK_CHECK(!vulkan->DidLastFrameRunSSGI());
                VK_CHECK(!vulkan->DidLastFrameRunVolumetricFog());
            }

            if (renderer.GetPostProcessing()) {
                renderer.GetPostProcessing()->GetSettings() = savedPP;
            } else {
                vulkan->SetPostProcessOverride(nullptr);
            }
        }

        // =====================================================================
        // Lumix-Grade Boost Phases 1-3 Verification Suite (GPU + Visual Pixels)
        // =====================================================================
        {
            const auto savedBoostPP = renderer.GetPostProcessing() ? renderer.GetPostProcessing()->GetSettings() : PostProcessSettings{};
            rhi.SetTerrain(nullptr);
            rhi.SetViewport(0.0f, 0.0f, 800.0f, 450.0f);

            // Phase 1.3, 2.3, 3.1, 3.2 capability checks
            VK_CHECK(vulkan->HasDepthPrePass());
            VK_CHECK(vulkan->HasImpostorSystem());
            VK_CHECK(vulkan->GetIblResolution() == 128u);
            VK_CHECK(vulkan->GetIblMipCount() == 6u);
            VK_CHECK(vulkan->GetVolumetricFroxelDepth() == 64u);
            if (vulkan->SupportsBindlessTextures()) {
                VK_CHECK(vulkan->GetBindlessCapacity() >= 256u);
                VK_CHECK(vulkan->GetBindlessTextureCount() >= 4u);
            }

            // Phase 1.1 (Zero-Realloc Scratch) + Phase 1.2 (Auto-Instancing Main+Shadow) +
            // Phase 1.3 (Depth Pre-Pass) + Phase 1.4 (Far-Cascade Shadow Throttling) +
            // Phase 3.3 (Parallel Frustum Culling & Sorting on 600 Entities)
            {
                Scene swarmScene;
                Camera3D sCam({0.0f, 6.0f, 22.0f}, -90.0f, -15.0f);
                for (int i = 0; i < 300; ++i) {
                    Entity e = swarmScene.CreateEntity("SwarmVisCube_" + std::to_string(i));
                    const float x = static_cast<float>((i % 20) - 10) * 1.4f;
                    const float z = static_cast<float>((i / 20) - 7) * 1.4f;
                    e.GetTransform().Position = { x, 0.5f, z };
                    e.GetTransform().Scale = { 0.8f, 0.8f, 0.8f };
                    MeshComponent mc(MeshShape::Cube, PBRMaterialType::PillarMarble, true, 1.0f);
                    mc.BaseColor = { 0.85f, 0.35f + 0.002f * static_cast<float>(i), 0.25f };
                    e.AddMesh(mc);
                }
                for (int i = 0; i < 300; ++i) {
                    Entity e = swarmScene.CreateEntity("SwarmBehindCube_" + std::to_string(i));
                    e.GetTransform().Position = { static_cast<float>(i % 20), 0.5f, 60.0f + static_cast<float>(i / 20) * 2.0f };
                    e.AddMesh(MeshComponent(MeshShape::Cube, PBRMaterialType::FloorCobblestone, true, 1.0f));
                }

                PostProcessSettings boostPP = savedBoostPP;
                boostPP.EnableVolumetricFog = true;
                boostPP.EnableSSAO = false;
                boostPP.EnableTAA = true;
                boostPP.ContactShadowStrength = 0.85f;
                if (renderer.GetPostProcessing()) renderer.GetPostProcessing()->GetSettings() = boostPP;
                else vulkan->SetPostProcessOverride(&boostPP);

                vulkan->SetFarCascadeThrottleInterval(4u);
                const uint32_t skipsBefore = vulkan->GetFarCascadeSkipCount();
                const uint64_t jobsBefore = JobSystem::Get().GetDispatchedBatchCount();

                // Frame 0: warm up & render all 3 cascades (mask bit 2 set)
                rhi.BeginFrame();
                rhi.RenderScene(&swarmScene, &sCam, 0.016f);
                rhi.EndFrame();
                const uint32_t maskF0 = vulkan->GetLastFrameRenderedCascadeMask();
                const uint32_t reallocsAfterWarmup = vulkan->GetFrameScratchReallocCount();
                VK_CHECK((maskF0 & 4u) != 0u);
                VK_CHECK(vulkan->GetLastParallelCulledCount() >= 600u);
                VK_CHECK(JobSystem::Get().GetDispatchedBatchCount() > jobsBefore);
                VK_CHECK(vulkan->GetLastDepthPrePassDrawCount() >= 1u);
                // 300 identical cubes must collapse into <= 2 auto-instanced batches!
                VK_CHECK(vulkan->GetLastAutoInstancedBatchCount() >= 1u && vulkan->GetLastAutoInstancedBatchCount() <= 2u);
                VK_CHECK(vulkan->GetLastMainDrawCallCount() >= 1u && vulkan->GetLastMainDrawCallCount() <= 2u);
                VK_CHECK(vulkan->GetLastShadowDrawCallCount() < 24u);

                // Frames 1..3: Far cascade (CSM2) must be cached & skipped, scratch must have 0 reallocs!
                for (int f = 1; f <= 3; ++f) {
                    rhi.BeginFrame();
                    rhi.RenderScene(&swarmScene, &sCam, 0.016f);
                    rhi.EndFrame();
                    VK_CHECK((vulkan->GetLastFrameRenderedCascadeMask() & 4u) == 0u);
                }
                VK_CHECK(vulkan->GetFarCascadeSkipCount() >= skipsBefore + 3u);
                VK_CHECK(vulkan->GetFrameScratchReallocCount() == reallocsAfterWarmup);
                VK_CHECK(vulkan->GetFrameScratchCapacity() >= 600u);

                // Frame 4: throttle interval reached -> CSM2 must refresh!
                rhi.RequestNextFrameCapture();
                rhi.BeginFrame();
                rhi.RenderScene(&swarmScene, &sCam, 0.016f);
                rhi.EndFrame();
                VK_CHECK((vulkan->GetLastFrameRenderedCascadeMask() & 4u) != 0u);

                // Verify the instanced swarm visibly rendered warm-colored pixels
                std::vector<uint8_t> swarmRgba;
                VK_CHECK(rhi.CaptureViewportRGBA(0, 0, 800, 450, swarmRgba, false));
                int warmCubePx = 0;
                if (swarmRgba.size() == 800u * 450u * 4u) {
                    for (size_t i = 0; i < swarmRgba.size(); i += 4) {
                        if (swarmRgba[i + 0] > swarmRgba[i + 2] + 25 && swarmRgba[i + 0] > 70) ++warmCubePx;
                    }
                }
                std::printf("[vulkan_pipeline] Boost P1/P3 swarm: items=%u batches=%u mainDraws=%u shadowDraws=%u preDraws=%u warmPx=%d farSkips=%u\n",
                            vulkan->GetLastParallelCulledCount(),
                            vulkan->GetLastAutoInstancedBatchCount(),
                            vulkan->GetLastMainDrawCallCount(),
                            vulkan->GetLastShadowDrawCallCount(),
                            vulkan->GetLastDepthPrePassDrawCount(),
                            warmCubePx,
                            vulkan->GetFarCascadeSkipCount() - skipsBefore);
                VK_CHECK(warmCubePx > 15000);

                // Moving camera > 5m must force immediate CSM2 refresh even before throttle interval
                sCam.SetPosition({12.0f, 6.0f, 22.0f});
                rhi.BeginFrame();
                rhi.RenderScene(&swarmScene, &sCam, 0.016f);
                rhi.EndFrame();
                VK_CHECK((vulkan->GetLastFrameRenderedCascadeMask() & 4u) != 0u);

                // Toggling CastsShadow on an entity (same entity count!) must immediately invalidate CSM2 cache
                if (!swarmScene.GetEntities().empty()) {
                    rhi.BeginFrame();
                    rhi.RenderScene(&swarmScene, &sCam, 0.016f);
                    rhi.EndFrame();
                    VK_CHECK((vulkan->GetLastFrameRenderedCascadeMask() & 4u) == 0u);

                    swarmScene.GetEntities()[0].Mesh.CastsShadow = false;
                    rhi.BeginFrame();
                    rhi.RenderScene(&swarmScene, &sCam, 0.016f);
                    rhi.EndFrame();
                    VK_CHECK((vulkan->GetLastFrameRenderedCascadeMask() & 4u) != 0u);
                }

                // Clear stack-local post-process override before boostPP leaves scope!
                if (!renderer.GetPostProcessing()) {
                    vulkan->SetPostProcessOverride(nullptr);
                }
            }

            // Phase 3.1: Bindless Multi-Texture Single-Batch Collapse + Pixel Verification +
            // Non-Bindless & drawIndirectFirstInstance=false Fallback Verification!
            if (vulkan->SupportsBindlessTextures()) {
                PostProcessSettings bPP{};
                bPP.Tonemapper = TonemapperType::AgX;
                bPP.EnableAutoExposure = false;
                bPP.Exposure = 1.0f;
                bPP.EnableTAA = false;
                bPP.EnableBloom = false;
                bPP.EnableSSAO = false;
                bPP.EnableSSGI = false;
                bPP.EnableSSR = false;
                bPP.EnableVolumetricFog = false;
                if (renderer.GetPostProcessing()) renderer.GetPostProcessing()->GetSettings() = bPP;
                else vulkan->SetPostProcessOverride(&bPP);

                Scene bindlessScene;
                Camera3D bCam({0.0f, 0.6f, 5.2f}, -90.0f, -2.0f);
                const std::string grassTex = "assets/textures/anime/anime_meadow_grass.png";
                const std::string brickTex = "assets/textures/polyhaven/brick_wall_005/brick_wall_005_diff.jpg";
                const std::string cobbleTex = "assets/textures/polyhaven/cobblestone_floor_04/cobblestone_floor_04_diff.jpg";
                if (std::filesystem::exists(grassTex) && std::filesystem::exists(brickTex) && std::filesystem::exists(cobbleTex)) {
                    // Left cube = green meadow grass, Center cube = warm red brick, Right cube = cobblestone, plus 13 background cubes
                    const std::string texChoices[3] = { grassTex, brickTex, cobbleTex };
                    for (int i = 0; i < 3; ++i) {
                        Entity e = bindlessScene.CreateEntity("BindlessHeroCube_" + std::to_string(i));
                        e.GetTransform().Position = { (static_cast<float>(i) - 1.0f) * 2.1f, 0.5f, 0.0f };
                        e.GetTransform().Scale = { 1.35f, 1.35f, 1.35f };
                        MeshComponent mc(MeshShape::Cube, PBRMaterialType::PillarMarble, false, 1.0f);
                        mc.AlbedoTexturePath = texChoices[i];
                        e.AddMesh(mc);
                    }
                    for (int i = 0; i < 13; ++i) {
                        Entity e = bindlessScene.CreateEntity("BindlessBgCube_" + std::to_string(i));
                        e.GetTransform().Position = { static_cast<float>((i % 5) - 2) * 1.6f, -1.8f, -4.0f - static_cast<float>(i / 5) * 2.0f };
                        MeshComponent mc(MeshShape::Cube, PBRMaterialType::PillarMarble, false, 1.0f);
                        mc.AlbedoTexturePath = texChoices[i % 3];
                        e.AddMesh(mc);
                    }

                    // 1) Bindless ON + drawIndirectFirstInstance ON: all 16 multi-textured cubes collapse into 1 single batch!
                    rhi.BeginFrame();
                    rhi.RenderScene(&bindlessScene, &bCam, 0.016f);
                    rhi.EndFrame();
                    rhi.RequestNextFrameCapture();
                    rhi.BeginFrame();
                    rhi.RenderScene(&bindlessScene, &bCam, 0.016f);
                    rhi.EndFrame();
                    std::printf("[vulkan_pipeline] Boost P3.1 bindless 16 multi-tex cubes -> batches=%u (textures=%u/%u)\n",
                                vulkan->GetLastAutoInstancedBatchCount(),
                                vulkan->GetBindlessTextureCount(),
                                vulkan->GetBindlessCapacity());
                    VK_CHECK(vulkan->GetLastAutoInstancedBatchCount() == 1u);

                    std::vector<uint8_t> bindlessRgba;
                    VK_CHECK(rhi.CaptureViewportRGBA(0, 0, 800, 450, bindlessRgba, false));
                    auto samplePatchRGB = [](const std::vector<uint8_t>& rgba, int cx, int cy) -> Vec3 {
                        double r = 0.0, g = 0.0, b = 0.0;
                        int cnt = 0;
                        for (int y = cy - 10; y <= cy + 10; ++y) {
                            for (int x = cx - 10; x <= cx + 10; ++x) {
                                const size_t idx = (static_cast<size_t>(y) * 800u + static_cast<size_t>(x)) * 4u;
                                r += rgba[idx + 0]; g += rgba[idx + 1]; b += rgba[idx + 2];
                                ++cnt;
                            }
                        }
                        return cnt > 0 ? Vec3(static_cast<float>(r / cnt), static_cast<float>(g / cnt), static_cast<float>(b / cnt)) : Vec3();
                    };
                    const Vec3 bLeftGrass = samplePatchRGB(bindlessRgba, 225, 225);
                    const Vec3 bMidBrick  = samplePatchRGB(bindlessRgba, 400, 225);
                    std::printf("[vulkan_pipeline] Boost P3.1 bindless RGB: grass=(%.1f,%.1f,%.1f) brick=(%.1f,%.1f,%.1f)\n",
                                bLeftGrass.x, bLeftGrass.y, bLeftGrass.z, bMidBrick.x, bMidBrick.y, bMidBrick.z);
                    // Prove distinct textures were actually sampled inside the single bindless batch!
                    VK_CHECK(bLeftGrass.y > bLeftGrass.x + 8.0f);  // green grass cube
                    VK_CHECK(bMidBrick.x > bMidBrick.y + 8.0f);    // warm red/brown brick cube

                    // 2) Fallback Path Verification: force Non-Bindless + drawIndirectFirstInstance=false on live RX 580!
                    vulkan->SetForceDisableBindless(true);
                    vulkan->SetForceDisableDrawIndirectFirstInstance(true);
                    VK_CHECK(!vulkan->SupportsBindlessTextures());
                    VK_CHECK(!vulkan->SupportsDrawIndirectFirstInstance());

                    rhi.BeginFrame();
                    rhi.RenderScene(&bindlessScene, &bCam, 0.016f);
                    rhi.EndFrame();
                    rhi.RequestNextFrameCapture();
                    rhi.BeginFrame();
                    rhi.RenderScene(&bindlessScene, &bCam, 0.016f);
                    rhi.EndFrame();
                    const uint32_t fallbackBatches = vulkan->GetLastAutoInstancedBatchCount();
                    std::vector<uint8_t> fallbackRgba;
                    VK_CHECK(rhi.CaptureViewportRGBA(0, 0, 800, 450, fallbackRgba, false));
                    const Vec3 fLeftGrass = samplePatchRGB(fallbackRgba, 225, 225);
                    const Vec3 fMidBrick  = samplePatchRGB(fallbackRgba, 400, 225);
                    std::printf("[vulkan_pipeline] Boost P3.1 fallback (noBindless+noFirstInst) batches=%u grass=(%.1f,%.1f,%.1f) brick=(%.1f,%.1f,%.1f)\n",
                                fallbackBatches, fLeftGrass.x, fLeftGrass.y, fLeftGrass.z, fMidBrick.x, fMidBrick.y, fMidBrick.z);
                    VK_CHECK(fallbackBatches >= 3u); // Must split cleanly into 3 material batches without bindless
                    VK_CHECK(fLeftGrass.y > fLeftGrass.x + 8.0f);
                    VK_CHECK(fMidBrick.x > fMidBrick.y + 8.0f);
                    VK_CHECK(std::fabs(fLeftGrass.y - bLeftGrass.y) < 18.0f);
                    VK_CHECK(std::fabs(fMidBrick.x - bMidBrick.x) < 18.0f);

                    vulkan->SetForceDisableBindless(false);
                    vulkan->SetForceDisableDrawIndirectFirstInstance(false);
                    VK_CHECK(vulkan->SupportsBindlessTextures());
                }
                if (!renderer.GetPostProcessing()) {
                    vulkan->SetPostProcessOverride(nullptr);
                }
            }

            // Phase 2.1: Screen-Space Contact Shadow visual verification (ContactShadowStrength 0 vs 1, SSAO off)
            {
                const float savedTod = renderer.GetTimeOfDay();
                renderer.SetTimeOfDay(15.5f); // Angled afternoon sun (-X/+Y/+Z) casts a visible lateral shadow on the floor
                Scene csScene;
                Camera3D csCam({0.0f, 1.4f, 3.8f}, -90.0f, -22.0f);
                Entity floorE = csScene.CreateEntity("ContactFloor");
                floorE.GetTransform().Position = {0.0f, 0.0f, 0.0f};
                floorE.GetTransform().Scale = {10.0f, 0.2f, 10.0f};
                MeshComponent fmc(MeshShape::Cube, PBRMaterialType::PillarMarble, false, 1.0f);
                fmc.BaseColor = {0.85f, 0.85f, 0.85f};
                fmc.Roughness = 0.8f;
                floorE.AddMesh(fmc);

                Entity postE = csScene.CreateEntity("ContactPost");
                postE.GetTransform().Position = {0.0f, 0.65f, 0.0f};
                postE.GetTransform().Scale = {0.45f, 1.1f, 0.45f};
                MeshComponent pmc(MeshShape::Cube, PBRMaterialType::PillarMarble, false, 1.0f);
                pmc.CastsShadow = false; // Isolate pure Screen-Space Contact Shadow from CSM!
                postE.AddMesh(pmc);

                PostProcessSettings csPP{};
                csPP.Tonemapper = TonemapperType::AgX;
                csPP.EnableAutoExposure = false;
                csPP.Exposure = 1.0f;
                csPP.EnableSSAO = false;
                csPP.EnableSSGI = false;
                csPP.EnableSSR = false;
                csPP.EnableTAA = false;
                csPP.EnableBloom = false;
                csPP.EnableVolumetricFog = false;

                auto measureFloorLuma = [&](float csStr) -> double {
                    csPP.ContactShadowStrength = csStr;
                    if (renderer.GetPostProcessing()) renderer.GetPostProcessing()->GetSettings() = csPP;
                    else vulkan->SetPostProcessOverride(&csPP);
                    rhi.BeginFrame();
                    rhi.RenderScene(&csScene, &csCam, 0.016f);
                    rhi.EndFrame();
                    rhi.RequestNextFrameCapture();
                    rhi.BeginFrame();
                    rhi.RenderScene(&csScene, &csCam, 0.016f);
                    rhi.EndFrame();
                    std::vector<uint8_t> rgba;
                    VK_CHECK(rhi.CaptureViewportRGBA(0, 0, 800, 450, rgba, false));
                    double sum = 0.0;
                    int cnt = 0;
                    if (rgba.size() == 800u * 450u * 4u) {
                        // Tight ROI on the sunlit shadow side (+X/-Z) right next to the post base (post base is ~x=400, y=182)
                        for (int y = 155; y < 205; ++y) {
                            for (int x = 420; x < 490; ++x) {
                                const size_t idx = (static_cast<size_t>(y) * 800u + static_cast<size_t>(x)) * 4u;
                                sum += rgba[idx + 0] + rgba[idx + 1] + rgba[idx + 2];
                                ++cnt;
                            }
                        }
                    }
                    return cnt > 0 ? (sum / static_cast<double>(cnt)) : 0.0;
                };

                const double lumaOff = measureFloorLuma(0.0f);
                const double lumaOn  = measureFloorLuma(1.0f);
                renderer.SetTimeOfDay(savedTod);
                if (!renderer.GetPostProcessing()) {
                    vulkan->SetPostProcessOverride(nullptr);
                }
                std::printf("[vulkan_pipeline] Boost P2.1 contact shadow patch luma: off=%.2f on=%.2f (delta=%.2f)\n",
                            lumaOff, lumaOn, lumaOff - lumaOn);
                VK_CHECK(lumaOff > 120.0);
                VK_CHECK(lumaOn < lumaOff - 3.0);
            }

            // Phase 2.2 (IGN-Dithered LOD Crossfade) + Phase 3.2 (Hemi-Octahedral Impostor Baking & Rendering)
            const std::string propModelPath = std::filesystem::exists(barrelPath)
                ? barrelPath
                : (std::filesystem::exists("assets/models/anime_sakura_tree.obj") ? "assets/models/anime_sakura_tree.obj" : "");
            if (!propModelPath.empty()) {
                auto propMdl = ModelManager::GetOrLoadModel(propModelPath);
                VK_CHECK(propMdl != nullptr && !propMdl->GetSubmeshes().empty());
                if (propMdl) {
                    // Explicit impostor bake check
                    VK_CHECK(vulkan->BakeModelImpostor(propMdl.get()));
                    VK_CHECK(vulkan->HasImpostorForModel(propMdl.get()));
                    VK_CHECK(vulkan->GetBakedImpostorCount() >= 1u);

                    // Phase 2.2: Place model at exact LOD 0->1 transition band (dist = 10.0 * effectiveRadius)
                    if (!propMdl->GetSubmeshes().empty() && propMdl->GetSubmeshes()[0].LODs.size() >= 2) {
                        const auto& sub0 = propMdl->GetSubmeshes()[0];
                        Vec3 bMin = sub0.CPUBuffers_Vertices[0].Position, bMax = bMin;
                        for (const auto& v : sub0.CPUBuffers_Vertices) {
                            bMin.x = (std::min)(bMin.x, v.Position.x); bMin.y = (std::min)(bMin.y, v.Position.y); bMin.z = (std::min)(bMin.z, v.Position.z);
                            bMax.x = (std::max)(bMax.x, v.Position.x); bMax.y = (std::max)(bMax.y, v.Position.y); bMax.z = (std::max)(bMax.z, v.Position.z);
                        }
                        const float effRad = std::max(0.40f, std::max(((bMax - bMin) * 0.5f).Length(), 0.25f));
                        const float crossDist = effRad * 10.0f;

                        Scene lodScene;
                        Camera3D lodCam({0.0f, 0.8f, crossDist}, -90.0f, -3.0f);
                        Entity lodEnt = lodScene.CreateEntity("LodCrossfadeProp");
                        lodEnt.GetTransform().Position = {0.0f, 0.0f, 0.0f};
                        MeshComponent lmc;
                        lmc.ModelPath = propModelPath;
                        lodEnt.AddMesh(lmc);

                        rhi.BeginFrame();
                        rhi.RenderScene(&lodScene, &lodCam, 0.016f);
                        rhi.EndFrame();
                        std::printf("[vulkan_pipeline] Boost P2.2 LOD crossfade active count=%u (dist=%.2f)\n",
                                    vulkan->GetLastLodCrossfadeCount(), crossDist);
                        VK_CHECK(vulkan->GetLastLodCrossfadeCount() >= 1u);
                    }

                    // Phase 3.2: Promote 36 distant models to Hemi-Octahedral Impostors & verify rendered pixels
                    const float savedImpRatio = vulkan->GetImpostorDistanceRatio();
                    vulkan->SetImpostorDistanceRatio(12.0f);
                    Scene impScene;
                    Camera3D impCam({0.0f, 2.5f, 24.0f}, -90.0f, -4.0f);
                    for (int i = 0; i < 36; ++i) {
                        Entity e = impScene.CreateEntity("DistantImpostor_" + std::to_string(i));
                        e.GetTransform().Position = {
                            static_cast<float>((i % 9) - 4) * 2.2f,
                            0.0f,
                            -static_cast<float>(i / 9) * 3.0f
                        };
                        MeshComponent imc;
                        imc.ModelPath = propModelPath;
                        e.AddMesh(imc);
                    }
                    rhi.BeginFrame();
                    rhi.RenderScene(&impScene, &impCam, 0.016f);
                    rhi.EndFrame();

                    rhi.RequestNextFrameCapture();
                    rhi.BeginFrame();
                    rhi.RenderScene(&impScene, &impCam, 0.016f);
                    rhi.EndFrame();
                    std::printf("[vulkan_pipeline] Boost P3.2 octahedral impostors drawn=%u (baked=%zu)\n",
                                vulkan->GetLastImpostorDrawCount(), vulkan->GetBakedImpostorCount());
                    VK_CHECK(vulkan->GetLastImpostorDrawCount() >= 20u);

                    std::vector<uint8_t> impRgba;
                    VK_CHECK(rhi.CaptureViewportRGBA(0, 0, 800, 450, impRgba, false));
                    int nonSkyDarkPx = 0;
                    if (impRgba.size() == 800u * 450u * 4u) {
                        for (int y = 180; y < 330; ++y) {
                            for (int x = 100; x < 700; ++x) {
                                const size_t idx = (static_cast<size_t>(y) * 800u + static_cast<size_t>(x)) * 4u;
                                // Solid impostors stand out darker/warmer than bright blue-cyan horizon sky
                                if (impRgba[idx + 2] < 140 || impRgba[idx + 0] > impRgba[idx + 2] + 8) {
                                    ++nonSkyDarkPx;
                                }
                            }
                        }
                    }
                    std::printf("[vulkan_pipeline] Boost P3.2 impostor rendered pixels=%d\n", nonSkyDarkPx);
                    VK_CHECK(nonSkyDarkPx > 200);

                    // Non-bindless Impostor Fallback Path Verification (dedicated clamp-to-edge FallbackMaterialSet)
                    vulkan->SetForceDisableBindless(true);
                    rhi.BeginFrame();
                    rhi.RenderScene(&impScene, &impCam, 0.016f);
                    rhi.EndFrame();
                    rhi.RequestNextFrameCapture();
                    rhi.BeginFrame();
                    rhi.RenderScene(&impScene, &impCam, 0.016f);
                    rhi.EndFrame();
                    std::vector<uint8_t> impFbRgba;
                    VK_CHECK(rhi.CaptureViewportRGBA(0, 0, 800, 450, impFbRgba, false));
                    int fbNonSkyDarkPx = 0;
                    if (impFbRgba.size() == 800u * 450u * 4u) {
                        for (int y = 180; y < 330; ++y) {
                            for (int x = 100; x < 700; ++x) {
                                const size_t idx = (static_cast<size_t>(y) * 800u + static_cast<size_t>(x)) * 4u;
                                if (impFbRgba[idx + 2] < 140 || impFbRgba[idx + 0] > impFbRgba[idx + 2] + 8) {
                                    ++fbNonSkyDarkPx;
                                }
                            }
                        }
                    }
                    std::printf("[vulkan_pipeline] Boost P3.2 non-bindless impostor rendered pixels=%d\n", fbNonSkyDarkPx);
                    VK_CHECK(vulkan->GetLastImpostorDrawCount() >= 20u);
                    VK_CHECK(fbNonSkyDarkPx > 200);
                    vulkan->SetForceDisableBindless(false);

                    // Multi-submesh Impostor Coherence Check (all submeshes transition together: zero split-brain!)
                    const std::string multiPath = std::filesystem::exists("assets/models/tlou_showcase/fir_sapling/fir_sapling_1k.gltf")
                        ? "assets/models/tlou_showcase/fir_sapling/fir_sapling_1k.gltf"
                        : "assets/models/anime_sakura_tree.obj";
                    if (std::filesystem::exists(multiPath)) {
                        auto multiMdl = ModelManager::GetOrLoadModel(multiPath);
                        if (multiMdl && multiMdl->GetSubmeshes().size() >= 2) {
                            Scene cohScene;
                            Camera3D cohCam({0.0f, 3.0f, 80.0f}, -90.0f, -2.0f);
                            Entity treeEnt = cohScene.CreateEntity("MultiSubmeshTree");
                            treeEnt.GetTransform().Position = {0.0f, 0.0f, 0.0f};
                            MeshComponent tmc;
                            tmc.ModelPath = multiPath;
                            treeEnt.AddMesh(tmc);
                            vulkan->SetImpostorDistanceRatio(10.0f);
                            rhi.BeginFrame();
                            rhi.RenderScene(&cohScene, &cohCam, 0.016f);
                            rhi.EndFrame();
                            // All submeshes of a single model must be promoted together (1 impostor, 0 leftover 3D batches!)
                            VK_CHECK(vulkan->GetLastImpostorDrawCount() == 1u);
                            VK_CHECK(vulkan->GetLastAutoInstancedBatchCount() == 0u);
                            std::printf("[vulkan_pipeline] Boost P3.2 multi-submesh (%zu subs) coherence: impostors=%u 3dBatches=%u\n",
                                        multiMdl->GetSubmeshes().size(),
                                        vulkan->GetLastImpostorDrawCount(),
                                        vulkan->GetLastAutoInstancedBatchCount());
                        }
                    }

                    vulkan->SetImpostorDistanceRatio(savedImpRatio);
                }
            }

            // Swapchain Resize Smoke Test (DepthPrePass FB + Volumetric Ping-Pong + Impostor survival)
            {
                Scene rsScene;
                Camera3D rsCam({0.0f, 1.5f, 5.0f}, -90.0f, -8.0f);
                Entity e = rsScene.CreateEntity("ResizeCube");
                e.GetTransform().Position = {0.0f, 0.5f, 0.0f};
                MeshComponent mc(MeshShape::Cube, PBRMaterialType::PillarMarble, false, 1.0f);
                mc.BaseColor = {0.9f, 0.35f, 0.2f};
                e.AddMesh(mc);

                rhi.Resize(640, 360);
                rhi.SetViewport(0.0f, 0.0f, 640.0f, 360.0f);
                for (int f = 0; f < 2; ++f) {
                    rhi.BeginFrame();
                    rhi.RenderScene(&rsScene, &rsCam, 0.016f);
                    rhi.EndFrame();
                }
                rhi.Resize(800, 450);
                rhi.SetViewport(0.0f, 0.0f, 800.0f, 450.0f);
                rhi.RequestNextFrameCapture();
                rhi.BeginFrame();
                rhi.RenderScene(&rsScene, &rsCam, 0.016f);
                rhi.EndFrame();
                std::vector<uint8_t> rsRgba;
                VK_CHECK(rhi.CaptureViewportRGBA(0, 0, 800, 450, rsRgba, false));
                int rsWarmPx = 0;
                if (rsRgba.size() == 800u * 450u * 4u) {
                    for (size_t i = 0; i < rsRgba.size(); i += 4) {
                        if (rsRgba[i + 0] > rsRgba[i + 2] + 25 && rsRgba[i + 0] > 70) ++rsWarmPx;
                    }
                }
                std::printf("[vulkan_pipeline] Boost Resize survival: warmPx=%d\n", rsWarmPx);
                VK_CHECK(rsWarmPx > 1000);
            }

            if (renderer.GetPostProcessing()) {
                renderer.GetPostProcessing()->GetSettings() = savedBoostPP;
            } else {
                vulkan->SetPostProcessOverride(nullptr);
            }
        }
    }

    rhi.SetTerrain(nullptr);
    rhi.SetRenderer(nullptr);
    rhi.Shutdown();
    rhi.SetActiveAPI(prevApi);
    VK_CHECK(!rhi.IsImGuiBackendInitialized());

    ImGui::DestroyContext(testCtx);
    ImGui::SetCurrentContext(prevCtx);
    DestroyWindow(hwnd);
    UnregisterClassA(className, wc.hInstance);
#else
    std::printf("[test] vulkan_pipeline SKIP (non-Windows)\n");
#endif
    return failures;
}
