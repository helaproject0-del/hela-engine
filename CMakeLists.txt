cmake_minimum_required(VERSION 3.20)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "" FORCE)
project(HelaEngine VERSION 0.4.0 LANGUAGES CXX C)

# Single-configuration generators otherwise produce an unoptimized editor when
# no build type is selected. Use Release by default; Debug remains selectable.
if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type (Release or Debug)" FORCE)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF CACHE BOOL "" FORCE)

include(FetchContent)

# 1. Fetch GLFW
FetchContent_Declare(
    glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 3.3.8
)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(glfw)

# 2. Fetch GLAD (OpenGL loader)
FetchContent_Declare(
    glad
    GIT_REPOSITORY https://github.com/Dav1dde/glad.git
    GIT_TAG v0.1.36
)
set(GLAD_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLAD_NO_LOADER OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(glad)

# 3. Jolt Physics (pinned to a stable upstream release)
set(OVERRIDE_CXX_FLAGS OFF CACHE BOOL "" FORCE)
set(ENABLE_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
set(JPH_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(JPH_USE_DX12 OFF CACHE BOOL "" FORCE)
set(JPH_USE_VK OFF CACHE BOOL "" FORCE)
set(JPH_USE_MTL OFF CACHE BOOL "" FORCE)
set(JPH_USE_CPU_COMPUTE OFF CACHE BOOL "" FORCE)
set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF CACHE BOOL "" FORCE)
# Jolt exports its SIMD flags as PUBLIC compile options, and HelaCore links Jolt
# PUBLIC, so whatever Jolt enables leaks into every engine translation unit.
# Leaving AVX2/FMA on would raise the engine's minimum CPU to AVX2 and also makes
# MinGW GCC 16 miscompile 32-byte stack spills (aligned vmovdqa on a 16-byte
# aligned stack -> access violation inside ufbx_quat_normalize). Keep Jolt on the
# SSE4.2 baseline so engine builds stay stable and run on non-AVX2 CPUs.
set(USE_AVX2 OFF CACHE BOOL "" FORCE)
set(USE_AVX OFF CACHE BOOL "" FORCE)
set(USE_FMADD OFF CACHE BOOL "" FORCE)
set(USE_F16C OFF CACHE BOOL "" FORCE)
set(USE_LZCNT OFF CACHE BOOL "" FORCE)
set(USE_TZCNT OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    JoltPhysics
    GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git
    GIT_TAG v5.6.0
    SOURCE_SUBDIR Build
)
FetchContent_MakeAvailable(JoltPhysics)

# 4. Lua 5.4 (gameplay scripting). The upstream repo has no CMake build, so compile the core ourselves.
FetchContent_Declare(
    lua
    GIT_REPOSITORY https://github.com/lua/lua.git
    GIT_TAG v5.4.7
)
FetchContent_MakeAvailable(lua)

# 5. GPUOpen Vulkan Memory Allocator (VMA v3.1.0 header-only MIT)
FetchContent_Declare(
    vma
    GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git
    GIT_TAG v3.1.0
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(vma)

# 6. Tracy Real-Time Telemetry Profiler (on-demand zero-overhead when disconnected)
option(HELA_ENABLE_TRACY "Enable Tracy CPU/Frame Profiler" ON)
if(HELA_ENABLE_TRACY)
    set(TRACY_ENABLE ON CACHE BOOL "" FORCE)
    set(TRACY_ON_DEMAND ON CACHE BOOL "" FORCE)
    set(TRACY_NO_SYSTEM_TRACING ON CACHE BOOL "" FORCE)
    set(TRACY_STATIC ON CACHE BOOL "" FORCE)
    FetchContent_Declare(
        tracy
        GIT_REPOSITORY https://github.com/wolfpld/tracy.git
        GIT_TAG v0.11.1
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(tracy)
endif()

# 7. Recast & Detour (3D Navigation Mesh & Crowd Avoidance)
set(RECASTNAVIGATION_DEMO OFF CACHE BOOL "" FORCE)
set(RECASTNAVIGATION_TESTS OFF CACHE BOOL "" FORCE)
set(RECASTNAVIGATION_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    recastnavigation
    GIT_REPOSITORY https://github.com/recastnavigation/recastnavigation.git
    GIT_TAG v1.6.0
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(recastnavigation)

# 8. ENet (Reliable/Unsequenced UDP Multiplayer Networking)
FetchContent_Declare(
    enet
    GIT_REPOSITORY https://github.com/lsalzman/enet.git
    GIT_TAG v1.3.18
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(enet)

# 9. meshoptimizer (MIT - Vertex cache/overdraw optimization, LOD simplification, Meshlets)
set(MESHOPT_BUILD_DEMO OFF CACHE BOOL "" FORCE)
set(MESHOPT_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    meshoptimizer
    GIT_REPOSITORY https://github.com/zeux/meshoptimizer.git
    GIT_TAG v0.25
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(meshoptimizer)

# 10. GPUOpen D3D12 Memory Allocator (v3.0.1 MIT - DX12 VRAM pooling & budget tracking)
FetchContent_Declare(
    d3d12ma
    GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/D3D12MemoryAllocator.git
    GIT_TAG v3.0.1
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR include
)
FetchContent_MakeAvailable(d3d12ma)
add_library(d3d12ma STATIC ${d3d12ma_SOURCE_DIR}/src/D3D12MemAlloc.cpp)
target_include_directories(d3d12ma PUBLIC ${d3d12ma_SOURCE_DIR}/include PRIVATE src/RHI/D3D12/d3d12ma_shim)
target_compile_definitions(d3d12ma PUBLIC D3D12MA_DXGI_1_4=1)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(d3d12ma PRIVATE -Wno-switch)
endif()
file(GLOB LUA_CORE_SOURCES ${lua_SOURCE_DIR}/*.c)
list(FILTER LUA_CORE_SOURCES EXCLUDE REGEX "/(lua|luac|onelua|ltests)\.c$")
add_library(lua_core STATIC ${LUA_CORE_SOURCES})
target_include_directories(lua_core PUBLIC ${lua_SOURCE_DIR})
set_target_properties(lua_core PROPERTIES LINKER_LANGUAGE C)

add_library(HelaCore STATIC
    src/Core/Json.cpp
    src/Core/PngWriter.cpp
    src/Core/Log.cpp
    src/Core/UUID.cpp
    src/Core/MemoryArena.cpp
    src/Core/JobSystem.cpp
    src/Core/Engine.cpp
    src/Core/PakArchive.cpp
    src/Core/Window.cpp
    src/Core/Input.cpp
    src/Core/KeyBindings.cpp
    src/Core/Localization.cpp
    src/Renderer/Renderer.cpp
    src/Renderer/Texture.cpp
    src/Renderer/Skybox.cpp
    src/Renderer/ParticleSystem.cpp
    src/Renderer/Foliage.cpp
    src/Renderer/Character.cpp
    src/Renderer/SpellSystem.cpp
    src/Renderer/Water.cpp
    src/Renderer/Model.cpp
    src/Renderer/MeshOptimizer.cpp
    src/Renderer/FSRSystem.cpp
    src/Renderer/PostProcessing.cpp
    src/Renderer/CinematicSequencer.cpp
    src/Renderer/Terrain.cpp
    src/Renderer/GaussianSplatting.cpp
    src/Renderer/SurfelSystem.cpp
    src/Renderer/RibbonTrailSystem.cpp
    src/RealityForge/VideoDecoder.cpp
    src/RealityForge/VisualOdometry.cpp
    src/RealityForge/DepthEstimator.cpp
    src/RealityForge/SurfelFusion.cpp
    src/RealityForge/RealityForge.cpp
    src/NEXUS/Serialization/PLYImporter.cpp
    src/NEXUS/Renderer/OpenGL/GLGaussianRasterizer.cpp
    src/Physics/PhysicsEngine.cpp
    src/Physics/DestructibleSystem.cpp
    src/Animation/AnimationSystem.cpp
    src/Animation/HumanoidIK.cpp
    src/Animation/MotionMatching.cpp
    src/Animation/TraversalController.cpp
    src/Audio/AudioEngine.cpp
    src/Combat/CombatSystem.cpp
    src/Combat/RogueGuardian.cpp
    src/Gameplay/CharacterProfile.cpp
    src/Gameplay/GameplayManager.cpp
    src/Gameplay/DialogueSystem.cpp
    src/Gameplay/QuestSystem.cpp
    src/Scene/Scene.cpp
    src/Scene/SceneTemplates.cpp
    src/Scene/SceneSerializer.cpp
    src/Scripting/ScriptEngine.cpp
    src/Scripting/VisualFlow.cpp
    src/Asset/PolyHavenBridge.cpp
    src/Asset/SketchfabBridge.cpp
    src/Asset/FabBridge.cpp
    src/Asset/ObjaverseBridge.cpp
    src/Asset/SplatsBridge.cpp
    src/Asset/MaterialAsset.cpp
    src/Asset/AssetRegistry.cpp
    src/Asset/AssetHub.cpp
    src/Asset/TextureCooker.cpp
    src/UI/Canvas.cpp
    src/AI/GeminiBlueprintSystem.cpp
    src/AI/EngineToolDispatcher.cpp
    src/AI/GeminiAgentSession.cpp
    src/AI/McpServer.cpp
    src/AI/BehaviorTree.cpp
    src/AI/Navigation.cpp
    src/RHI/RHIManager.cpp
    src/RHI/RenderDocCapture.cpp
    src/RHI/D3D12/D3D12Device.cpp
    src/RHI/D3D12/D3D12Pipelines.cpp
    src/RHI/D3D12/D3D12PostProcess.cpp
    src/RHI/D3D12/D3D12ScenePasses.cpp
    src/RHI/Vulkan/VulkanDevice.cpp
    src/RHI/Vulkan/VulkanPipelines.cpp
    src/RHI/Vulkan/VulkanScenePasses.cpp
    src/RHI/Vulkan/VulkanVma.cpp
    src/VR/VRSystem.cpp
    src/Editor/EditorLayer.cpp
    src/Editor/RenderHealth.cpp
    src/Editor/EditorMenusAndDialogs.cpp
    src/Editor/EditorPanels.cpp
    src/Editor/EditorInspector.cpp
    src/Editor/EditorViewport.cpp
    src/Editor/EditorContentBrowser.cpp
    src/Editor/EditorCoDirectorPanel.cpp
    src/Editor/EditorProjectHub.cpp
    src/Editor/EditorBlueprintCanvas.cpp
    src/Editor/EditorUICanvasDesigner.cpp
    src/Editor/EditorAnimationStudio.cpp
    src/Editor/EditorAssetHub.cpp
    src/Editor/EditorCutsceneTimeline.cpp
    src/Editor/EditorRealityForge.cpp
    src/Editor/EditorAI3DGenerator.cpp
    src/Editor/EditorHumanStudio.cpp
    src/Editor/EditorWorldGenerator.cpp
    src/Procedural/ProceduralBiomeGenerator.cpp
    src/Procedural/WaveFunctionCollapse.cpp
    src/Editor/Gizmo.cpp
    src/CrashReporter/CrashReporterGUI.cpp
    src/Vendor/imgui/imgui.cpp
    src/Vendor/imgui/imgui_draw.cpp
    src/Vendor/imgui/imgui_tables.cpp
    src/Vendor/imgui/imgui_widgets.cpp
    src/Vendor/imgui/backends/imgui_impl_glfw.cpp
    src/Vendor/imgui/backends/imgui_impl_opengl3.cpp
    src/Vendor/imgui/backends/imgui_impl_dx12.cpp
    src/Vendor/imgui/backends/imgui_impl_vulkan.cpp
    src/Vendor/TheForge/Graphics/ThirdParty/OpenSource/volk/volk.c
    src/Vendor/ufbx.c
    src/Vendor/basisu_transcoder/basisu_transcoder.cpp
    src/Vendor/zstd/zstd.c
)

# Basis Universal UASTC/Zstd Encoder static library
set(BASISU_ENCODER_SOURCES
    src/Vendor/basisu_encoder/basisu_backend.cpp
    src/Vendor/basisu_encoder/basisu_basis_file.cpp
    src/Vendor/basisu_encoder/basisu_bc7enc.cpp
    src/Vendor/basisu_encoder/basisu_comp.cpp
    src/Vendor/basisu_encoder/basisu_enc.cpp
    src/Vendor/basisu_encoder/basisu_etc.cpp
    src/Vendor/basisu_encoder/basisu_frontend.cpp
    src/Vendor/basisu_encoder/basisu_gpu_texture.cpp
    src/Vendor/basisu_encoder/basisu_kernels_sse.cpp
    src/Vendor/basisu_encoder/basisu_pvrtc1_4.cpp
    src/Vendor/basisu_encoder/basisu_resampler.cpp
    src/Vendor/basisu_encoder/basisu_resample_filters.cpp
    src/Vendor/basisu_encoder/basisu_ssim.cpp
    src/Vendor/basisu_encoder/basisu_uastc_enc.cpp
    src/Vendor/basisu_encoder/basisu_astc_hdr_6x6_enc.cpp
    src/Vendor/basisu_encoder/basisu_astc_hdr_common.cpp
    src/Vendor/basisu_encoder/basisu_astc_ldr_common.cpp
    src/Vendor/basisu_encoder/basisu_astc_ldr_encode.cpp
    src/Vendor/basisu_encoder/basisu_uastc_hdr_4x4_enc.cpp
    src/Vendor/basisu_encoder/jpgd.cpp
    src/Vendor/basisu_encoder/pvpngreader.cpp
    src/Vendor/basisu_encoder/3rdparty/android_astc_decomp.cpp
    src/Vendor/basisu_encoder/3rdparty/tinyexr.cpp
    src/Vendor/basisu_encoder/basisu_opencl.cpp
)
add_library(basisu_encoder STATIC ${BASISU_ENCODER_SOURCES})
target_include_directories(basisu_encoder PUBLIC
    src/Vendor/basisu_encoder
    src/Vendor/basisu_transcoder
    src/Vendor/zstd
)
target_compile_definitions(basisu_encoder PUBLIC
    BASISD_SUPPORT_KTX2=1
    BASISD_SUPPORT_KTX2_ZSTD=1
    BASISU_NO_OPENCL=1
)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(basisu_encoder PRIVATE -O3 -fno-strict-aliasing -Wno-deprecated-anon-enum-enum-conversion)
endif()

# ufbx / Basis Universal transcoder / Zstd library benefit strongly from optimization even in Debug builds.
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    set_source_files_properties(src/Vendor/ufbx.c src/Vendor/zstd/zstd.c PROPERTIES COMPILE_OPTIONS "-O3")
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    set_source_files_properties(src/Vendor/basisu_transcoder/basisu_transcoder.cpp PROPERTIES COMPILE_OPTIONS "-O3;-fno-strict-aliasing")
endif()

target_link_libraries(HelaCore PUBLIC glfw glad Jolt lua_core Recast Detour DetourCrowd enet meshoptimizer d3d12ma basisu_encoder wininet ws2_32 comdlg32 shell32 ole32 winmm d3d12 dxgi dxguid dbghelp mfplat mfreadwrite mfuuid propsys)
if(HELA_ENABLE_TRACY)
    target_link_libraries(HelaCore PUBLIC Tracy::TracyClient)
    target_compile_definitions(HelaCore PUBLIC HELA_ENABLE_TRACY)
endif()
target_include_directories(HelaCore PUBLIC
    src
    src/Vendor/imgui
    src/Vendor/imgui/backends
    src/Vendor/miniaudio
    src/Vendor/basisu_transcoder
    src/Vendor/basisu_encoder
    src/Vendor/zstd
    src/Vendor/TheForge/Graphics/Interfaces
    src/Vendor/TheForge/Graphics/ThirdParty/OpenSource/volk
    src/Vendor/TheForge/Graphics/ThirdParty/OpenSource/VulkanSDK/include
    ${vma_SOURCE_DIR}/include
    ${d3d12ma_SOURCE_DIR}/include
    src/Vendor/TheForge/Graphics/ThirdParty/OpenSource/VulkanMemoryAllocator
    ${glad_SOURCE_DIR}/include
    ${glad_BINARY_DIR}/include
    ${enet_SOURCE_DIR}/include
    ${meshoptimizer_SOURCE_DIR}/src
)

target_compile_definitions(HelaCore PUBLIC
    VK_USE_PLATFORM_WIN32_KHR
    IMGUI_IMPL_VULKAN_NO_PROTOTYPES
    VK_NO_PROTOTYPES
    BASISD_SUPPORT_KTX2=1
    BASISD_SUPPORT_KTX2_ZSTD=1
)

add_executable(HelaEngine WIN32 src/main.cpp)
target_link_libraries(HelaEngine PRIVATE HelaCore)

add_executable(HelaMCP
    src/AI/McpCliMain.cpp
)
target_link_libraries(HelaMCP PRIVATE HelaCore)
if(MINGW)
    target_link_options(HelaMCP PRIVATE -static-libgcc -static-libstdc++)
endif()

add_executable(HelaTexCooker
    tools/TexCookerMain.cpp
)
target_link_libraries(HelaTexCooker PRIVATE HelaCore)
if(MINGW)
    target_link_options(HelaTexCooker PRIVATE -static-libgcc -static-libstdc++)
endif()

add_executable(HelaPathTracer
    src/PathTracer/PathTracerMain.cpp
    src/Core/PngWriter.cpp
)
target_include_directories(HelaPathTracer PRIVATE src)
if(MINGW)
    target_link_options(HelaPathTracer PRIVATE -static-libgcc -static-libstdc++)
endif()

add_executable(HelaCrashReporter WIN32
    src/CrashReporter/CrashReporterMain.cpp
)
target_link_libraries(HelaCrashReporter PRIVATE HelaCore)
if(MINGW)
    target_link_options(HelaCrashReporter PRIVATE -static-libgcc -static-libstdc++)
endif()
if(WIN32)
    if(MINGW OR CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_link_options(HelaEngine PRIVATE "-mwindows" "-Wl,--subsystem,windows")
        target_link_options(HelaCrashReporter PRIVATE "-mwindows" "-Wl,--subsystem,windows")
    endif()
    add_custom_command(TARGET HelaEngine POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:HelaEngine> "${CMAKE_SOURCE_DIR}/HelaEngine.exe"
        COMMENT "Syncing HelaEngine.exe to repository root for launchers"
    )
    add_custom_command(TARGET HelaCrashReporter POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:HelaCrashReporter> "${CMAKE_SOURCE_DIR}/HelaCrashReporter.exe"
        COMMENT "Syncing HelaCrashReporter.exe to repository root"
    )
    add_custom_command(TARGET HelaMCP POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:HelaMCP> "${CMAKE_SOURCE_DIR}/HelaMCP.exe"
        COMMENT "Syncing HelaMCP.exe to repository root"
    )
    add_custom_command(TARGET HelaTexCooker POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:HelaTexCooker> "${CMAKE_SOURCE_DIR}/HelaTexCooker.exe"
        COMMENT "Syncing HelaTexCooker.exe to repository root"
    )
endif()

# ---- Automated tests (run with: ctest --test-dir build) ----
enable_testing()
add_executable(HelaMotionMatchingTests tests/TestMotionMatching.cpp)
target_include_directories(HelaMotionMatchingTests PRIVATE src)
add_test(NAME HelaMotionMatching COMMAND HelaMotionMatchingTests)
add_test(NAME HelaMotionMatchingDataset COMMAND HelaMotionMatchingTests --dataset)
set_tests_properties(HelaMotionMatching HelaMotionMatchingDataset PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
add_executable(HelaTraversalTests tests/TestTraversal.cpp)
target_link_libraries(HelaTraversalTests PRIVATE HelaCore)
add_test(NAME HelaTraversal COMMAND HelaTraversalTests)
set_tests_properties(HelaTraversal PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

add_executable(HelaMeedumgalaTests tests/TestMeedumgalaHalt.cpp)
target_link_libraries(HelaMeedumgalaTests PRIVATE HelaCore)
add_test(NAME HelaMeedumgalaHalt COMMAND HelaMeedumgalaTests)
set_tests_properties(HelaMeedumgalaHalt PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
add_executable(HelaTests tests/HelaTests.cpp tests/NEXUS/TestNexusPhase1.cpp tests/TestD3D12Pipeline.cpp tests/TestRealityForge.cpp tests/TestVulkanPipeline.cpp)
target_link_libraries(HelaTests PRIVATE HelaCore)
add_test(NAME HelaArena      COMMAND HelaTests arena)
add_test(NAME HelaVisualHealth COMMAND HelaTests visual_health)
add_test(NAME HelaEntity     COMMAND HelaTests entity)
add_test(NAME HelaSerializer COMMAND HelaTests serializer)
add_test(NAME HelaScripting  COMMAND HelaTests scripting)
add_test(NAME HelaPhysics    COMMAND HelaTests physics)
add_test(NAME HelaMath       COMMAND HelaTests math)
add_test(NAME HelaTemplate   COMMAND HelaTests template)
add_test(NAME HelaSaveData   COMMAND HelaTests savedata)
add_test(NAME HelaMultiTerrain   COMMAND HelaTests multiterrain)
add_test(NAME HelaLuaBudget  COMMAND HelaTests budget)
add_test(NAME HelaThirdPerson COMMAND HelaTests third_person)
add_test(NAME HelaSandbox     COMMAND HelaTests sandbox)
add_test(NAME HelaRegistry   COMMAND HelaTests registry)
add_test(NAME HelaCharacter  COMMAND HelaTests character)
add_test(NAME HelaDialogue   COMMAND HelaTests dialogue)
add_test(NAME HelaQuest      COMMAND HelaTests quest)
add_test(NAME HelaTimeline   COMMAND HelaTests cutscene_timeline)
add_test(NAME HelaLocalization COMMAND HelaTests localization)
add_test(NAME HelaShaders    COMMAND HelaTests shaders)
add_test(NAME HelaSinhalaFont COMMAND HelaTests sinhala_font)
add_test(NAME HelaPrefab     COMMAND HelaTests prefab)
add_test(NAME HelaMontage    COMMAND HelaTests montage)
add_test(NAME HelaAudioBus   COMMAND HelaTests audiobus)
add_test(NAME HelaGameplayMgr COMMAND HelaTests gameplaymgr)
add_test(NAME HelaSketchfab  COMMAND HelaTests sketchfab)
add_test(NAME HelaBlendSpace COMMAND HelaTests blendspace)
add_test(NAME HelaRuntimeUI  COMMAND HelaTests runtime_ui)
add_test(NAME HelaAIController COMMAND HelaTests ai_controller)
add_test(NAME HelaJoltPhysics COMMAND HelaTests jolt_physics)
add_test(NAME HelaMeshOptimizer COMMAND HelaTests mesh_optimizer)
add_test(NAME HelaFSR3        COMMAND HelaTests fsr3)
add_test(NAME Hela3DGS        COMMAND HelaTests 3dgs)
add_test(NAME HelaNexusPhase1 COMMAND HelaTests nexus_phase1)
add_test(NAME HelaUICanvas    COMMAND HelaTests ui_canvas)
add_test(NAME HelaScriptingGameAPI COMMAND HelaTests scripting_game_api)
add_test(NAME HelaAppPaths    COMMAND HelaTests app_paths)
add_test(NAME HelaGPUPipeline COMMAND HelaTests gpu_pipeline)
add_test(NAME HelaD3D12Pipeline COMMAND HelaTests d3d12_pipeline)
add_test(NAME HelaVulkanPipeline COMMAND HelaTests vulkan_pipeline)
add_test(NAME HelaCutsceneV2 COMMAND HelaTests cutscene_v2)
add_test(NAME HelaSurvivalStealthNav COMMAND HelaTests survival_stealth_nav)
add_test(NAME HelaCheckpointSaveV2 COMMAND HelaTests checkpoint_save_v2)
add_test(NAME HelaStoryInteractionsV2 COMMAND HelaTests story_interactions_v2)
add_test(NAME HelaRealityForge COMMAND HelaTests realityforge)
add_test(NAME HelaJson COMMAND HelaTests json)
add_test(NAME HelaPng COMMAND HelaTests png)
add_test(NAME HelaAgentTools COMMAND HelaTests agent_tools)
add_test(NAME HelaMcpServer COMMAND HelaTests mcp_server)
add_test(NAME HelaFourthVigil COMMAND HelaTests fourth_vigil)
add_test(NAME HelaPhase3 COMMAND HelaTests phase3)
add_test(NAME HelaPhase4 COMMAND HelaTests phase4)
add_test(NAME HelaPhase5 COMMAND HelaTests phase5)
add_test(NAME HelaPhase6 COMMAND HelaTests phase6)
add_test(NAME HelaSplashScreen16x9 COMMAND HelaTests splash_screen)
add_test(NAME HelaPointShadows COMMAND HelaTests point_shadows)
add_test(NAME HelaAnimationEmotionFX COMMAND HelaTests animation_emotionfx)
add_test(NAME HelaAtomMaterials COMMAND HelaTests atom_materials)
add_test(NAME HelaPhases9To12 COMMAND HelaTests phases_9_12)
add_test(NAME HelaProcedural COMMAND HelaTests procedural)
add_test(NAME HelaVrmMToon COMMAND HelaTests vrm_mtoon)
add_test(NAME HelaMaterialShadingModel COMMAND HelaTests material_shading_model)
add_test(NAME HelaSmoothNormals COMMAND HelaTests smooth_normals)
add_test(NAME HelaM3AnimeWorld COMMAND HelaTests m3_anime_world)
add_test(NAME HelaSceneAssetLifecycle COMMAND HelaTests scene_asset_lifecycle)

# Ensure tests run with CWD set to repository root so assets/... paths resolve accurately
set_tests_properties(
    HelaArena HelaEntity HelaSerializer HelaScripting HelaPhysics HelaMath
    HelaTemplate HelaSaveData HelaMultiTerrain HelaLuaBudget HelaThirdPerson HelaSandbox
    HelaRegistry HelaCharacter HelaDialogue HelaQuest HelaTimeline
    HelaLocalization HelaShaders HelaSinhalaFont HelaPrefab HelaMontage
    HelaAudioBus HelaGameplayMgr HelaSketchfab
    HelaBlendSpace HelaRuntimeUI HelaAIController HelaJoltPhysics Hela3DGS HelaNexusPhase1
    HelaUICanvas HelaScriptingGameAPI HelaAppPaths HelaGPUPipeline HelaD3D12Pipeline HelaVulkanPipeline
    HelaCutsceneV2 HelaSurvivalStealthNav HelaCheckpointSaveV2 HelaStoryInteractionsV2
    HelaRealityForge HelaJson HelaPng HelaAgentTools HelaMcpServer HelaFourthVigil HelaPhase3 HelaPhase4 HelaPhase5 HelaPhase6 HelaSplashScreen16x9 HelaPointShadows HelaAnimationEmotionFX HelaAtomMaterials HelaPhases9To12 HelaProcedural
    HelaVrmMToon HelaMaterialShadingModel HelaSmoothNormals HelaM3AnimeWorld HelaSceneAssetLifecycle
    PROPERTIES WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)
set_tests_properties(HelaLuaBudget PROPERTIES TIMEOUT 60)
