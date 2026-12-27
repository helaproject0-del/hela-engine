#include "RHI/D3D12/D3D12Device.h"
#include "RHI/RenderDocCapture.h"
#include "Scene/Scene.h"
#include "Scene/Components.h"
#include "Renderer/Camera.h"
#include "Renderer/PostProcessing.h"
#include <imgui.h>
#include <backends/imgui_impl_dx12.h>
#include <cmath>
#include <cstdio>
#include <vector>

#define D3D12_CHECK(cond)                                                          \
    do {                                                                           \
        if (!(cond)) {                                                             \
            std::fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);   \
            ++failures;                                                            \
        }                                                                          \
    } while (0)

int RunD3D12PipelineTest() {
    int failures = 0;
#ifdef _WIN32
    using namespace Hela;
    const char* className = "HelaD3D12SmokeClass";
    WNDCLASSA wc = {};
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleA(nullptr);
    wc.lpszClassName = className;
    RegisterClassA(&wc);

    HWND hwnd = CreateWindowExA(0, className, "HelaD3D12Smoke", WS_OVERLAPPEDWINDOW,
                                CW_USEDEFAULT, CW_USEDEFAULT, 640, 360,
                                nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd) {
        UnregisterClassA(className, wc.hInstance);
        std::printf("[test] d3d12_pipeline SKIP (CreateWindowExA unavailable)\n");
        return 0;
    }

    Hela::RHI::D3D12::D3D12Device d3d12;
    if (!d3d12.Initialize(hwnd, 640, 360)) {
        DestroyWindow(hwnd);
        UnregisterClassA(className, wc.hInstance);
        std::printf("[test] d3d12_pipeline SKIP (DirectX 12 hardware adapter unavailable)\n");
        return 0;
    }

    D3D12_CHECK(d3d12.IsInitialized());
    D3D12_CHECK(d3d12.GetAPI() == Hela::RHI::GraphicsAPI::DirectX12);
    D3D12_CHECK(!d3d12.GetCaps().DeviceName.empty());
    D3D12_CHECK(d3d12.GetD3D12Device() != nullptr && d3d12.GetCommandQueue() != nullptr);
    D3D12_CHECK(d3d12.GetSwapChain() != nullptr && d3d12.GetSrvHeap() != nullptr);
    D3D12_CHECK(d3d12.HasD3D12MemoryAllocator());
    uint64_t usedBytes = 0, budgetBytes = 0;
    D3D12_CHECK(d3d12.GetD3D12MemoryBudget(usedBytes, budgetBytes));
    D3D12_CHECK(budgetBytes > 0 && usedBytes > 0);
    // RenderDoc API initializes safely whether launched under RenderDoc or standalone
    (void)Hela::RHI::RenderDocCapture::Get().Initialize();
    D3D12_CHECK(Hela::RHI::RenderDocCapture::Get().TriggerCapture() ==
                Hela::RHI::RenderDocCapture::Get().IsAvailable());

    ImGuiContext* prevCtx = ImGui::GetCurrentContext();
    ImGuiContext* testCtx = ImGui::CreateContext();
    ImGui::SetCurrentContext(testCtx);
    unsigned char* fontPixels = nullptr;
    int fontW = 0, fontH = 0;
    ImGui::GetIO().Fonts->GetTexDataAsRGBA32(&fontPixels, &fontW, &fontH);
    D3D12_CHECK(d3d12.InitImGuiBackend());
    D3D12_CHECK(d3d12.IsImGuiBackendInitialized());

    std::vector<uint8_t> uiTex(16 * 16 * 4, 255);
    const uintptr_t uiHandle = d3d12.CreateUITexture(16, 16, uiTex.data(), true);
    D3D12_CHECK(uiHandle != 0);

    d3d12.SetFogColor({0.25f, 0.35f, 0.55f});
    D3D12_CHECK(std::abs(d3d12.GetFogColor().z - 0.55f) < 1e-4f);

    Scene scene;
    Entity parent = scene.CreateEntity("DX12Parent");
    parent.GetTransform().Position = {1.0f, 1.5f, 0.0f};
    MeshComponent parentMesh(MeshShape::Cube, PBRMaterialType::FloorCobblestone);
    parentMesh.Metallic = 0.2f;
    parentMesh.Roughness = 0.45f;
    parent.AddMesh(parentMesh);

    Entity child = scene.CreateEntity("DX12Child");
    child.GetTransform().Position = {2.0f, 0.5f, 0.0f};
    child.AddMesh(MeshComponent(MeshShape::Sphere, PBRMaterialType::RelicCyberGold));
    if (auto* recChild = scene.FindRecord(child.GetID())) {
        recChild->ParentID = parent.GetID();
    }
    const Vec3 childWorldPos = scene.GetWorldPosition(child.GetID());
    D3D12_CHECK(std::abs(childWorldPos.x - 3.0f) < 1e-3f);

    Entity spot = scene.CreateEntity("DX12SpotLight");
    spot.GetTransform().Position = {0.0f, 4.0f, 2.0f};
    spot.GetTransform().Rotation = {-45.0f, 0.0f, 0.0f};
    PointLightComponent spotComp({1.0f, 0.8f, 0.5f}, 4.5f, 14.0f);
    spotComp.IsSpotLight = true;
    spotComp.InnerConeAngle = 18.0f;
    spotComp.OuterConeAngle = 36.0f;
    spot.AddPointLight(spotComp);

    Entity decal = scene.CreateEntity("DX12Decal");
    decal.GetTransform().Position = {0.0f, 0.2f, 0.0f};
    DecalComponent decalComp;
    decalComp.Opacity = 0.85f;
    decalComp.Emissive = 0.35f;
    decalComp.Size = {2.0f, 2.0f, 2.0f};
    if (auto* recDec = scene.FindRecord(decal.GetID())) {
        recDec->HasDecal = true;
        recDec->Decal = decalComp;
    }

    Camera3D cam({0.0f, 3.0f, 8.0f}, -90.0f, -15.0f);
    for (int f = 0; f < 2; ++f) {
        d3d12.SetViewport(0.0f, 0.0f, 640.0f, 360.0f);
        d3d12.BeginFrame();
        d3d12.SpawnHitSparks({0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {1.0f, 0.8f, 0.3f, 1.0f}, 8);
        d3d12.RenderScene(&scene, &cam, 0.016f);

        ImGui::GetIO().DisplaySize = ImVec2(640.0f, 360.0f);
        ImGui::GetIO().DeltaTime = 0.016f;
        ImGui_ImplDX12_NewFrame();
        ImGui::NewFrame();
        ImGui::Render();
        d3d12.RenderUI();

        d3d12.EndFrame();
    }

    // 0x0 minimize guard + swapchain resize recoverability
    d3d12.Resize(0, 0);
    d3d12.Resize(800, 450);
    d3d12.SetViewport(0.0f, 0.0f, 800.0f, 450.0f);
    d3d12.BeginFrame();
    d3d12.RenderScene(&scene, &cam, 0.016f);
    d3d12.EndFrame();

    d3d12.Shutdown();
    D3D12_CHECK(!d3d12.IsInitialized());
    D3D12_CHECK(!d3d12.IsImGuiBackendInitialized());

    ImGui::DestroyContext(testCtx);
    ImGui::SetCurrentContext(prevCtx);
    DestroyWindow(hwnd);
    UnregisterClassA(className, wc.hInstance);
#else
    std::printf("[test] d3d12_pipeline SKIP (non-Windows)\n");
#endif
    return failures;
}
