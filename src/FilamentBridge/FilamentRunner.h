#pragma once
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include <windows.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace Hela {

struct FilamentAPI {
    HMODULE dll = nullptr;
    int  (*hf_init)(void*, uint32_t, uint32_t, int) = nullptr;
    int  (*hf_set_hdri_sky)(const char*, float) = nullptr;
    int  (*hf_add_terrain)(int, float, float, const float*, const char*) = nullptr;
    int  (*hf_add_water)(float, float, float, float, float) = nullptr;
    int  (*hf_add_box)(float, float, float, float, float, float, float, float, float, float, float, float, float, float, const char*) = nullptr;
    void (*hf_add_point_light)(float, float, float, float, float, float, float, float) = nullptr;
    int  (*hf_add_gltf)(const char*, float, float, float, float, float, float, float, float, float) = nullptr;
    void (*hf_set_camera)(float, float, float, float, float, float, float) = nullptr;
    void (*hf_set_sun)(float, float, float, float, float, float, float) = nullptr;
    void (*hf_resize)(uint32_t, uint32_t) = nullptr;
    int  (*hf_render)(void) = nullptr;
    void (*hf_shutdown)(void) = nullptr;

    bool load() {
        dll = LoadLibraryA("hela_filament.dll");
        if (!dll) {
            std::cerr << "[HelaFilament] Failed to load hela_filament.dll (error=" << GetLastError() << ")\n";
            return false;
        }
        hf_init            = reinterpret_cast<decltype(hf_init)>(GetProcAddress(dll, "hf_init"));
        hf_set_hdri_sky    = reinterpret_cast<decltype(hf_set_hdri_sky)>(GetProcAddress(dll, "hf_set_hdri_sky"));
        hf_add_terrain     = reinterpret_cast<decltype(hf_add_terrain)>(GetProcAddress(dll, "hf_add_terrain"));
        hf_add_water       = reinterpret_cast<decltype(hf_add_water)>(GetProcAddress(dll, "hf_add_water"));
        hf_add_box         = reinterpret_cast<decltype(hf_add_box)>(GetProcAddress(dll, "hf_add_box"));
        hf_add_point_light = reinterpret_cast<decltype(hf_add_point_light)>(GetProcAddress(dll, "hf_add_point_light"));
        hf_add_gltf        = reinterpret_cast<decltype(hf_add_gltf)>(GetProcAddress(dll, "hf_add_gltf"));
        hf_set_camera      = reinterpret_cast<decltype(hf_set_camera)>(GetProcAddress(dll, "hf_set_camera"));
        hf_set_sun         = reinterpret_cast<decltype(hf_set_sun)>(GetProcAddress(dll, "hf_set_sun"));
        hf_resize          = reinterpret_cast<decltype(hf_resize)>(GetProcAddress(dll, "hf_resize"));
        hf_render          = reinterpret_cast<decltype(hf_render)>(GetProcAddress(dll, "hf_render"));
        hf_shutdown        = reinterpret_cast<decltype(hf_shutdown)>(GetProcAddress(dll, "hf_shutdown"));
        return hf_init && hf_set_hdri_sky && hf_add_terrain && hf_add_water && hf_add_box
            && hf_add_point_light && hf_add_gltf && hf_set_camera && hf_set_sun && hf_resize && hf_render && hf_shutdown;
    }
};

inline int RunFilamentMode(const std::string& scenePath) {
    FilamentAPI api;
    if (!api.load()) return 1;

    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    const uint32_t W = 1600, H = 900;
    GLFWwindow* win = glfwCreateWindow(W, H, "HELA Engine // Google Filament v1.81.0 AAA (Vulkan PBR + HDRI IBL)", nullptr, nullptr);
    if (!win) { glfwTerminate(); return 1; }

    HWND hwnd = glfwGetWin32Window(win);
    if (!api.hf_init(hwnd, W, H, 1)) {
        glfwDestroyWindow(win);
        glfwTerminate();
        return 1;
    }

    // Load 2K Misty Golden Hour HDRI Skybox + Prefiltered Specular/Diffuse IBL
    const char* hdrCandidates[] = {
        "assets/textures/hdri/kloofendal_28d_misty_puresky_2k.hdr",
        "assets/textures/hdri/belfast_sunset_puresky_2k.hdr",
        "assets/textures/last_relay/kiara_1_dawn_2k.hdr",
    };
    for (const char* hdr : hdrCandidates) {
        if (std::filesystem::exists(hdr)) {
            if (api.hf_set_hdri_sky(hdr, 34000.0f)) break;
        }
    }

    int gltfCount = 0, boxCount = 0, lightCount = 0;
    if (!scenePath.empty() && std::filesystem::exists(scenePath)) {
        std::ifstream f(scenePath);
        std::string line, modelPath, matAsset;
        int terrainRes = 128;
        float terrainSize = 160.0f, terrainHScale = 18.0f;
        std::string terrainTex = "assets/textures/polyhaven/forest_ground_04/forest_ground_04_diff.jpg";

        float px = 0, py = 0, pz = 0, rx = 0, ry = 0, rz = 0, sx = 1, sy = 1, sz = 1;
        float cr = 0.75f, cg = 0.72f, cb = 0.66f, rough = 0.85f, uvScale = 2.0f;
        float lr = 1.0f, lg = 0.6f, lb = 0.25f, lInt = 2.5f, lRad = 10.0f;
        int meshShape = -1, hasMesh = 0, hasLight = 0;
        bool inEntity = false;

        auto flushEntity = [&]() {
            if (!inEntity) return;
            if (hasMesh && !modelPath.empty()) {
                auto ext = std::filesystem::path(modelPath).extension().string();
                if ((ext == ".gltf" || ext == ".glb") && std::filesystem::exists(modelPath)) {
                    if (api.hf_add_gltf(modelPath.c_str(), px, py, pz, rx, ry, rz, sx, sy, sz)) ++gltfCount;
                }
            } else if (hasMesh && meshShape == 1) {
                const char* stoneTex = "assets/textures/polyhaven/mossy_stone_wall/mossy_stone_wall_diff.jpg";
                if (matAsset.find("brick") != std::string::npos) {
                    stoneTex = "assets/textures/polyhaven/brick_moss_001/brick_moss_001_diff.jpg";
                }
                if (api.hf_add_box(px, py, pz, rx, ry, rz, sx, sy, sz, cr, cg, cb, rough, uvScale, stoneTex)) ++boxCount;
            }
            if (hasLight) {
                api.hf_add_point_light(px, py + 0.6f, pz, lr, lg, lb, lInt, lRad);
                ++lightCount;
            }
            modelPath.clear(); matAsset.clear();
            px = py = pz = rx = ry = rz = 0.0f;
            sx = sy = sz = 1.0f;
            cr = 0.75f; cg = 0.72f; cb = 0.66f; rough = 0.85f; uvScale = 2.0f;
            meshShape = -1; hasMesh = 0; hasLight = 0;
        };

        while (std::getline(f, line)) {
            if (line.rfind("TERRAIN_RES ", 0) == 0) terrainRes = std::atoi(line.substr(12).c_str());
            else if (line.rfind("TERRAIN_SIZE ", 0) == 0) terrainSize = float(std::atof(line.substr(13).c_str()));
            else if (line.rfind("TERRAIN_HEIGHTSCALE ", 0) == 0) terrainHScale = float(std::atof(line.substr(20).c_str()));
            else if (line.rfind("TERRAIN_WATER ", 0) == 0) {
                std::istringstream ss(line.substr(14));
                int enabled = 0; float wx = 0, wy = 0, wz = 0, wsx = 120, wsz = 120;
                ss >> enabled >> wx >> wy >> wz >> wsx >> wsz;
                if (enabled) api.hf_add_water(wx, wy, wz, wsx, wsz);
            } else if (line.rfind("TERRAIN_HEIGHTS ", 0) == 0) {
                std::istringstream ss(line.substr(16));
                int cnt = 0; ss >> cnt;
                std::vector<float> hs;
                hs.reserve(size_t(cnt));
                float v = 0;
                while (ss >> v) hs.push_back(v);
                if (int(hs.size()) >= terrainRes * terrainRes) {
                    api.hf_add_terrain(terrainRes, terrainSize, terrainHScale, hs.data(), terrainTex.c_str());
                }
            } else if (line == "ENTITY_START") {
                flushEntity();
                inEntity = true;
            } else if (line.rfind("  TRANSFORM_POS ", 0) == 0) {
                std::istringstream ss(line.substr(16)); ss >> px >> py >> pz;
            } else if (line.rfind("  TRANSFORM_ROT ", 0) == 0) {
                std::istringstream ss(line.substr(16)); ss >> rx >> ry >> rz;
            } else if (line.rfind("  TRANSFORM_SCALE ", 0) == 0) {
                std::istringstream ss(line.substr(18)); ss >> sx >> sy >> sz;
            } else if (line.rfind("  HAS_MESH ", 0) == 0) {
                hasMesh = std::atoi(line.substr(11).c_str());
            } else if (line.rfind("  MESH_SHAPE ", 0) == 0) {
                meshShape = std::atoi(line.substr(13).c_str());
            } else if (line.rfind("  MESH_ROUGHNESS ", 0) == 0) {
                rough = float(std::atof(line.substr(17).c_str()));
            } else if (line.rfind("  MESH_TRIPLANAR_SCALE ", 0) == 0) {
                uvScale = float(std::atof(line.substr(23).c_str()));
            } else if (line.rfind("  MESH_BASE_COLOR ", 0) == 0) {
                std::istringstream ss(line.substr(18)); ss >> cr >> cg >> cb;
            } else if (line.rfind("  MESH_MODEL_PATH ", 0) == 0) {
                modelPath = line.substr(18);
                while (!modelPath.empty() && (modelPath.back() == '\r' || modelPath.back() == ' ')) modelPath.pop_back();
                if (modelPath == "none") modelPath.clear();
            } else if (line.rfind("  MESH_MAT_ASSET ", 0) == 0) {
                matAsset = line.substr(17);
            } else if (line.rfind("  HAS_LIGHT ", 0) == 0) {
                hasLight = std::atoi(line.substr(12).c_str());
            } else if (line.rfind("  LIGHT_COLOR ", 0) == 0) {
                std::istringstream ss(line.substr(14)); ss >> lr >> lg >> lb;
            } else if (line.rfind("  LIGHT_INTENSITY ", 0) == 0) {
                lInt = float(std::atof(line.substr(18).c_str()));
            } else if (line.rfind("  LIGHT_RADIUS ", 0) == 0) {
                lRad = float(std::atof(line.substr(15).c_str()));
            }
        }
        flushEntity();
    }

    std::printf("[HelaFilament] Scene Ready: %d glTF assets, %d stone blocks, %d point lights + Terrain + Water + HDRI IBL\n",
        gltfCount, boxCount, lightCount);

    float camX = 0.44f, camY = 2.6f, camZ = 19.3f;
    float yaw = -90.0f, pitch = -6.0f;
    double lastMouseX = 0.0, lastMouseY = 0.0;
    bool dragging = false;

    double maxRunSeconds = -1.0;
    if (const char* envSec = std::getenv("HELA_FILAMENT_SECONDS")) {
        maxRunSeconds = std::atof(envSec);
    }

    auto tStart = std::chrono::steady_clock::now();
    auto tPrev = tStart;
    int frames = 0;

    while (!glfwWindowShouldClose(win)) {
        glfwPollEvents();
        if (glfwGetKey(win, GLFW_KEY_ESCAPE) == GLFW_PRESS) break;

        auto tNow = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(tNow - tPrev).count();
        tPrev = tNow;
        double elapsed = std::chrono::duration<double>(tNow - tStart).count();
        if (maxRunSeconds > 0.0 && elapsed >= maxRunSeconds) break;

        int curW = 0, curH = 0;
        glfwGetFramebufferSize(win, &curW, &curH);
        if (curW > 0 && curH > 0) api.hf_resize(uint32_t(curW), uint32_t(curH));

        if (glfwGetMouseButton(win, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS) {
            double mx, my;
            glfwGetCursorPos(win, &mx, &my);
            if (dragging) {
                yaw += float(mx - lastMouseX) * 0.22f;
                pitch -= float(my - lastMouseY) * 0.22f;
                if (pitch > 85.0f) pitch = 85.0f;
                if (pitch < -85.0f) pitch = -85.0f;
            }
            lastMouseX = mx;
            lastMouseY = my;
            dragging = true;
        } else {
            dragging = false;
        }

        float yr = yaw * 3.14159265f / 180.0f;
        float pr = pitch * 3.14159265f / 180.0f;
        float fx = std::cos(pr) * std::cos(yr);
        float fy = std::sin(pr);
        float fz = std::cos(pr) * std::sin(yr);
        float rx = -std::sin(yr);
        float rz = std::cos(yr);

        float spd = (glfwGetKey(win, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ? 14.0f : 6.0f) * dt;
        if (glfwGetKey(win, GLFW_KEY_W) == GLFW_PRESS) { camX += fx * spd; camY += fy * spd; camZ += fz * spd; }
        if (glfwGetKey(win, GLFW_KEY_S) == GLFW_PRESS) { camX -= fx * spd; camY -= fy * spd; camZ -= fz * spd; }
        if (glfwGetKey(win, GLFW_KEY_D) == GLFW_PRESS) { camX += rx * spd; camZ += rz * spd; }
        if (glfwGetKey(win, GLFW_KEY_A) == GLFW_PRESS) { camX -= rx * spd; camZ -= rz * spd; }
        if (glfwGetKey(win, GLFW_KEY_E) == GLFW_PRESS) { camY += spd; }
        if (glfwGetKey(win, GLFW_KEY_Q) == GLFW_PRESS) { camY -= spd; }

        api.hf_set_camera(camX, camY, camZ, camX + fx, camY + fy, camZ + fz, 50.0f);
        if (api.hf_render()) {
            ++frames;
        } else {
            Sleep(1);
        }
    }

    double totalSec = std::chrono::duration<double>(std::chrono::steady_clock::now() - tStart).count();
    if (totalSec > 0.0 && frames > 0) {
        std::printf("[HelaFilament] Rendered %d frames in %.2fs (avg %.1f FPS / %.2f ms)\n",
            frames, totalSec, frames / totalSec, (totalSec * 1000.0) / frames);
    }

    api.hf_shutdown();
    glfwDestroyWindow(win);
    glfwTerminate();
    return 0;
}

} // namespace Hela
