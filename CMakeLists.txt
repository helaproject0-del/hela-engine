cmake_minimum_required(VERSION 3.20)
project(HelaEngine VERSION 0.4.0 LANGUAGES CXX C)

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

add_executable(HelaEngine
    src/main.cpp
    src/Core/MemoryArena.cpp
    src/Renderer/Renderer.cpp
    src/Renderer/Texture.cpp
    src/Renderer/Skybox.cpp
    src/Renderer/ParticleSystem.cpp
    src/Renderer/Foliage.cpp
    src/Renderer/Character.cpp
    src/Renderer/SpellSystem.cpp
    src/Renderer/Water.cpp
    src/Renderer/Model.cpp
    src/Renderer/PostProcessing.cpp
    src/Renderer/CinematicSequencer.cpp
    src/Renderer/Terrain.cpp
    src/Physics/PhysicsEngine.cpp
    src/Animation/AnimationSystem.cpp
    src/Audio/AudioEngine.cpp
    src/Combat/CombatSystem.cpp
    src/Combat/RogueGuardian.cpp
    src/Scene/Scene.cpp
    src/Scene/SceneSerializer.cpp
    src/Asset/PolyHavenBridge.cpp
    src/AI/GeminiBlueprintSystem.cpp
    src/RHI/RHIManager.cpp
    src/RHI/D3D12/D3D12Device.cpp
    src/Editor/EditorLayer.cpp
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

target_link_libraries(HelaEngine PRIVATE glfw glad Jolt wininet d3d12 dxgi dxguid)
target_include_directories(HelaEngine PRIVATE
    src
    src/Vendor/imgui
    src/Vendor/imgui/backends
    src/Vendor/miniaudio
    ${glad_SOURCE_DIR}/include
)
