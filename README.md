# HELA ENGINE (HELA-X)
> A Next-Generation, Zero-Bloatware C++ Game Engine.  
> **Designed & Directed by Risindu.**

---

## ⚡ What Makes HELA Engine Different from Unreal Engine?
1. **Zero Garbage Collection:** Uses Naughty Dog-style `Hela::LinearArena` and Frame Arenas. Zero memory leaks, zero GC lag spikes.
2. **Data-Oriented Design (DOD):** Cache-friendly memory layouts matching CPU L1/L2 lines for 10x throughput.
3. **Pure C++20 Clean Slate:** No 25-year-old legacy code or 100GB bloatware. Lightweight, fast compilation.
4. **Physically Based Rendering (PBR):** Realistic lighting using true physical light physics (Cook-Torrance BRDF).

---

## 🛠️ Architecture
- `src/Core/`: Linear Memory Arenas, Logging, Engine Lifecycle.
- `src/Math/`: Pure C++20 SIMD-friendly Vectors (Vec3, Vec4) and Matrix4x4 (Perspective, LookAt, Transformations).
- `src/Renderer/`: 3D PBR Shaders, Depth Buffering, Lit Geometry.
