# HELA ENGINE 

A compact, source-available C++20 game engine and editor for Windows, built as a clean-slate alternative to heavyweight engines.
**Designed & directed by Risindu Sanuthaka.**

---

## What it actually is

| Area | Implementation |
|---|---|
| Language / build | C++20, CMake 3.20+, MinGW-w64 (Ninja or Makefiles) |
| Platform | **Windows only** (WinINet, D3D12, `-mwindows`) |
| Renderer | OpenGL 3.3 core context by default (full skeletal character pipeline); experimental DirectX 12 backend via `HELA_FORCE_DX12=1` (terrain/primitives only — does not draw the UE5 Manny character yet) |
| Shading | Cook-Torrance GGX PBR, ACES tonemapping, PCSS shadows, SSAO, SSR, post-processing |
| Physics | Jolt Physics v5.6 — `CharacterVirtual`, heightfield terrain, raycast/shape-cast |
| Animation | Skeletal FBX animation (ufbx), motion matching, procedural MoCap rig fallback |
| Scripting | Lua 5.4.7 with a per-script sandbox and an instruction budget |
| Editor | Dear ImGui — outliner, details inspector, gizmos, terrain tools, content drawer |
| Audio | miniaudio (2D + 3D positional) |
| AI / assets | Gemini level generation, Poly Haven CC0 model catalogue |

---

## Build

The game assets (~3.4 GB: models, animations, motion data, textures) are stored in **Git LFS**.
Install it once before cloning or pulling:

```bash
git lfs install
git clone <repo-url> hela && cd hela   # or: git lfs pull  in an existing clone
```

Then build:

```bash
cmake -B build
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

The first configure needs network access: GLFW, GLAD, Jolt and Lua are fetched with `FetchContent`.

The editor binary is `build/HelaEngine.exe`; the test runner is `build/HelaTests.exe`.

---

## Default startup template

On launch the engine loads `assets/scenes/third_person_starter.hela` in Play mode with the
UE5 Manny character and the Motorica motion-matching database already driving it.

| Input | Action |
|---|---|
| `WASD` | Walk / jog / run (speed-scaled motion matching) |
| `Shift` / `Ctrl` | Sprint / crouch-walk |
| `Space` | Jump |
| `C` | Combat roll |
| `X` | Boxing punch |
| `Q` | Cover toggle |
| `E` / `F` | Grab ammo / open door |
| `T` / `R` | Throw / reload |
| `J` | High leap |
| `Z` | Strafe locomotion mode |
| `G` | Emote dance |
| `Esc` | In-game pause menu |
| `Tab` / `F10` | Toggle the HELA Studio editor |

## Quality showcase

Double-click [`Launch_HELA_Quality_Showcase.bat`](Launch_HELA_Quality_Showcase.bat) to run the Aetherfall Citadel cinematic and playable level. See [`docs/HELA_QUALITY_SHOWCASE.md`](docs/HELA_QUALITY_SHOWCASE.md) for the demo flow and controls. You can also start it with `build/HelaEngine.exe --story`.

Nanite and hardware ray tracing are intentionally exposed as ON/OFF switches under
**World Settings & Atmosphere** in the editor inspector.

---

## Project layout

- `src/Core/` — linear/frame arenas, input, key bindings
- `src/Math/` — vectors, matrices, quaternions
- `src/Renderer/` — PBR renderer, terrain, sky, particles, character
- `src/RHI/` — backend selection and the DirectX 12 device
- `src/Scene/` — entity/component storage, serializer, level templates
- `src/Animation/` — animation clips, motion matching, Motorica runtime
- `src/Scripting/` — Lua host, bindings, save data
- `src/Editor/` — editor panels, gizmos, asset browser
- `tests/` — CTest suites (arena, entity, serializer, scripting, physics, math, templates, save data, script budget, TLOU & YAKSHA HOLLOW scene smoke tests)

---

## Honest performance notes

- The linear arena removes per-frame allocator churn, but `new`/`delete` and `std::vector` are still used across the engine. This is not a leak-free or allocation-free codebase.
- No benchmark in this repository demonstrates a throughput multiplier against another engine. Treat any such number as unmeasured until you run one.
- Data-oriented storage exists for the scene (`EntityRecord` arrays), but it is not a full ECS with per-component streams.

---

## Current limitations

- Windows-only; no Linux or macOS build.
- The DirectX 12 backend renders terrain and primitives only; the OpenGL backend is the full
  skeletal-character pipeline and is therefore the default. DX12 is opt-in via `HELA_FORCE_DX12=1`.
- Nanite and hardware ray tracing are quality flags that nudge the existing GI/SSR settings;
  they are not virtualized-geometry or hardware-RT pipelines.
- `assets/` is roughly 3.4 GB and is versioned with Git LFS (except the API key/secret files, which
  are excluded via `.gitignore`); `git lfs install && git lfs pull` after cloning.
- CI runs a Windows build + `ctest` on push/PR (`.github/workflows/ci.yml`).
- The editor is one large translation unit (`src/Editor/EditorLayer.cpp`), which slows iteration.

---

## Licensing & packaging

- The engine is open-source under the **MIT License**; see [`LICENSE`](LICENSE) for terms of use, and [`NOTICE.md`](NOTICE.md) for third-party components bundled with it and their respective licenses. The provenance of any third-party motion-capture assets (`assets/animations/mocap_ue5/` and `assets/motion/motorica.emp`) must be resolved before redistribution.
- Package a game into a self-contained folder with `tools/package_game.py` — see
  `docs/PACKAGING_A_GAME.md`. For moving a build to another PC, the exact files to copy and the
  GPU/OpenGL requirements are in `docs/RUN_ON_ANOTHER_PC.md`.
- Player save data is written to `saves/*.dat` (atomic writes with `.bak` fallback) and
  `%LOCALAPPDATA%/HelaEngine/` (crashes and credentials).

---

## Credits

- [GLFW](https://www.glfw.org/), [GLAD](https://github.com/Dav1dde/glad), [Jolt Physics](https://github.com/jrouwe/JoltPhysics), [Lua](https://www.lua.org/), [Dear ImGui](https://github.com/ocornut/imgui), [miniaudio](https://github.com/mackron/miniaudio), [ufbx](https://github.com/ufbx/ufbx)
- [Poly Haven](https://polyhaven.com/) for CC0 photogrammetry assets
- [Quaternius](https://quaternius.itch.io/) Universal Animation Library packs (CC0)
- [Font Awesome](https://fontawesome.com/) Free (CC BY 4.0 / SIL OFL 1.1)
