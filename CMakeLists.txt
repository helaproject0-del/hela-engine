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

add_executable(HelaEngine
    src/main.cpp
    src/Core/MemoryArena.cpp
    src/Renderer/Renderer.cpp
    src/Renderer/Texture.cpp
    src/Renderer/Skybox.cpp
    src/Renderer/ParticleSystem.cpp
    src/Renderer/Foliage.cpp
    src/Renderer/Character.cpp
)

target_link_libraries(HelaEngine PRIVATE glfw glad)
target_include_directories(HelaEngine PRIVATE src ${glad_SOURCE_DIR}/include)
