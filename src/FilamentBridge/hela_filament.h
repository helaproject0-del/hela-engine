#pragma once
#include <stdint.h>

#ifdef _WIN32
  #ifdef HELA_FILAMENT_EXPORTS
    #define HF_API __declspec(dllexport)
  #else
    #define HF_API __declspec(dllimport)
  #endif
#else
  #define HF_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

HF_API int  hf_init(void* hwnd, uint32_t width, uint32_t height, int use_vulkan);
HF_API int  hf_set_hdri_sky(const char* hdr_path, float ibl_intensity);
HF_API int  hf_add_terrain(int res, float size_m, float height_scale, const float* heights, const char* albedo_jpg);
HF_API int  hf_add_water(float cx, float cy, float cz, float sx, float sz);
HF_API int  hf_add_box(float px, float py, float pz,
                       float rx_deg, float ry_deg, float rz_deg,
                       float sx, float sy, float sz,
                       float r, float g, float b, float roughness, float uv_scale,
                       const char* albedo_jpg);
HF_API void hf_add_point_light(float px, float py, float pz,
                               float r, float g, float b,
                               float intensity, float radius);
HF_API int  hf_add_gltf(const char* path,
                        float px, float py, float pz,
                        float rx_deg, float ry_deg, float rz_deg,
                        float sx, float sy, float sz);
HF_API void hf_set_camera(float ex, float ey, float ez,
                          float cx, float cy, float cz,
                          float fov_deg);
HF_API void hf_set_sun(float dx, float dy, float dz,
                       float r, float g, float b, float intensity);
HF_API void hf_resize(uint32_t width, uint32_t height);
HF_API int  hf_render(void);
HF_API void hf_shutdown(void);

#ifdef __cplusplus
}
#endif
