# HELA Path Tracer

Status: **Milestone 0 — standalone CPU path tracer (working); Milestone 1 partial (scene exporter tool only)**

This is the first step toward an RT / path-traced rendering pipeline for HELA Engine.
The existing Vulkan/OpenGL raster pipeline is untouched and remains the default.
The path tracer is a separate executable (`HelaPathTracer.exe`) built from `src/PathTracer/`.

> **Hardware note:** the development GPU is a Radeon RX 580 (no hardware ray-tracing
> cores, no `VK_KHR_ray_tracing_pipeline`). "RT" on this machine means compute-based
> BVH traversal (or a CPU tracer), not RT cores. A real-time hybrid RT pipeline would
> need an RT-capable GPU; the offline path is still valid on any GPU.

## What works today

- `HelaPathTracer.exe` — offline CPU path tracer
- BVH (median split) + ray-triangle intersection
- Path tracing with next-event estimation for a directional sun
- Principled material: Lambert diffuse + GGX specular, metallic, roughness, emission
- Sky environment, ACES filmic tonemap, sRGB output (Hela PNG writer)
- Multi-threaded row rendering
- Scene loader for primitives + OBJ:
  - `sphere`, `box`, `quad`, `obj`
  - `camera`, `sun`, `sky`, `material`, `exposure`, `samples`, `bounces`, `width`, `height`
- `tools/hela_to_ptscene.py` — exports a `.hela` scene to `.ptscene`: primitives
  and `CustomModel` meshes (OBJ, glTF 2.0, GLB), world-space transforms baked,
  glTF textures reduced to an average colour (optional Pillow); skips unsupported
  formats such as `.emm` character meshes

No pre-converted `.ptscene` demo is shipped; generate one from any scene with the exporter.

## Build & run

```powershell
cmake --build build --target HelaPathTracer
python tools\hela_to_ptscene.py assets\scenes\third_person_starter.hela --out build\demo.ptscene
.\build\HelaPathTracer.exe build\demo.ptscene --out build\demo.png --width 800 --height 700 --samples 128
```

A standalone build without CMake also works:

```powershell
g++ -std=c++20 -O2 -pthread src\PathTracer\PathTracerMain.cpp src\Core\PngWriter.cpp -o build_pathtracer\HelaPathTracer.exe
```

## Roadmap

### Milestone 1 — engine scene export
- **Done (tool only):** `tools/hela_to_ptscene.py` exports the active `.hela`
  scene (primitives + OBJ/glTF/GLB meshes, transforms, materials as average
  colours, camera/sun/sky) into `.ptscene`
- Still open: material texture support (albedo, normal, roughness/metal, emissive)
  in the tracer itself
- Still open: area lights / emissive mesh light sampling (NEE with MIS)
- Still open: validate against larger multi-material scenes

### Milestone 2 — quality
- Blue-noise / stratified sampling, multiple importance sampling
- Denoiser (SVGF or A-Trous / OIDN)
- Volumetric fog and god rays
- Rough transmission, clearcoat, subsurface scattering
- Better tonemap (AgX) and camera (shutter / motion blur, bokeh DOF)

### Milestone 3 — performance
- Port the inner loop to Vulkan compute (BVH build on CPU, traversal on GPU)
- Tile-based work distribution, persistent accumulation
- Optional hardware RT paths when `VK_KHR_ray_tracing_pipeline` is available
- GPU denoise (À-Trous) + temporal accumulation for interactive preview

### Milestone 4 — engine integration
- `Photo Mode` in the editor (`--pathtrace` / menu button): render current camera
- Frame-sequence export for cutscenes (PNG sequence → MP4 via FFmpeg)
- Keep raster pipeline as the real-time default; path tracer is an additional mode
- CI smoke test + image regression tests

## Honest limitations

- This is **not** AAA yet. It is a clean, correct foundation and a validation oracle.
- No denoiser, no textures, no volumes, no skinning/animation yet.
- CPU rendering is offline: expect seconds to minutes per still, not real-time.
