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
file(GLOB LUA_CORE_SOURCES ${lua_SOURCE_DIR}/*.c)
list(FILTER LUA_CORE_SOURCES EXCLUDE REGEX "/(lua|luac|onelua|ltests)\.c$")
add_library(lua_core STATIC ${LUA_CORE_SOURCES})
target_include_directories(lua_core PUBLIC ${lua_SOURCE_DIR})
set_target_properties(lua_core PROPERTIES LINKER_LANGUAGE C)

add_library(HelaCore STATIC
    src/Core/Log.cpp
    src/Core/UUID.cpp
    src/Core/MemoryArena.cpp
    src/Core/Engine.cpp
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
    src/Physics/PhysicsEngine.cpp
    src/Animation/AnimationSystem.cpp
    src/Animation/MotionMatching.cpp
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
    src/Asset/MaterialAsset.cpp
    src/Asset/AssetRegistry.cpp
    src/Asset/AssetHub.cpp
    src/UI/Canvas.cpp
    src/AI/GeminiBlueprintSystem.cpp
    src/AI/BehaviorTree.cpp
    src/AI/Navigation.cpp
    src/RHI/RHIManager.cpp
    src/RHI/D3D12/D3D12Device.cpp
    src/VR/VRSystem.cpp
    src/Editor/EditorLayer.cpp
    src/Editor/EditorBlueprintCanvas.cpp
    src/Editor/EditorAnimationStudio.cpp
    src/Editor/EditorAssetHub.cpp
    src/Editor/EditorCutsceneTimeline.cpp
    src/Editor/Gizmo.cpp
    src/Vendor/imgui/imgui.cpp
    src/Vendor/imgui/imgui_draw.cpp
    src/Vendor/imgui/imgui_tables.cpp
    src/Vendor/imgui/imgui_widgets.cpp
    src/Vendor/imgui/backends/imgui_impl_glfw.cpp
    src/Vendor/imgui/backends/imgui_impl_opengl3.cpp
    src/Vendor/imgui/backends/imgui_impl_dx12.cpp
    src/Vendor/ufbx.c
)

# ufbx evaluates FBX animation and bone transforms every frame. Keep this
# self-contained vendored C library optimized even in Debug editor builds.
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    set_source_files_properties(src/Vendor/ufbx.c PROPERTIES COMPILE_OPTIONS "-O3")
endif()

target_link_libraries(HelaCore PUBLIC glfw glad Jolt lua_core wininet ws2_32 comdlg32 shell32 ole32 winmm d3d12 dxgi dxguid dbghelp)
target_include_directories(HelaCore PUBLIC
    src
    src/Vendor/imgui
    src/Vendor/imgui/backends
    src/Vendor/miniaudio
    ${glad_SOURCE_DIR}/include
    ${glad_BINARY_DIR}/include
)

add_executable(HelaEngine WIN32 src/main.cpp)
target_link_libraries(HelaEngine PRIVATE HelaCore)
if(WIN32)
    if(MINGW OR CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_link_options(HelaEngine PRIVATE "-mwindows" "-Wl,--subsystem,windows")
    endif()
endif()

# ---- Automated tests (run with: ctest --test-dir build) ----
enable_testing()
add_executable(HelaTests tests/HelaTests.cpp)
target_link_libraries(HelaTests PRIVATE HelaCore)
add_test(NAME HelaArena      COMMAND HelaTests arena)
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

# Ensure tests run with CWD set to repository root so assets/... paths resolve accurately
set_tests_properties(
    HelaArena HelaEntity HelaSerializer HelaScripting HelaPhysics HelaMath
    HelaTemplate HelaSaveData HelaMultiTerrain HelaLuaBudget HelaThirdPerson HelaSandbox
    HelaRegistry HelaCharacter HelaDialogue HelaQuest HelaTimeline
    HelaLocalization HelaShaders HelaSinhalaFont HelaPrefab HelaMontage
    HelaAudioBus HelaGameplayMgr HelaSketchfab
    HelaBlendSpace HelaRuntimeUI HelaAIController HelaJoltPhysics
    PROPERTIES WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)
set_tests_properties(HelaLuaBudget PROPERTIES TIMEOUT 60)
