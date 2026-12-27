# HELA Engine

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![Platform: Windows x64](https://img.shields.io/badge/Platform-Windows%2010%2F11%20x64-0078D6.svg)](#system-requirements)
[![Standard: C++20](https://img.shields.io/badge/C%2B%2B-20-00599C.svg)](#build-from-source)

Hela Engine is a C++20 3D game engine, editor and runtime for Windows. It combines a
PBR renderer with Vulkan, OpenGL and experimental DirectX 12 backends, Jolt Physics,
Lua scripting, skeletal animation and motion matching, an in-editor project browser,
and an optional MCP server for AI/editor tooling.

Created and maintained by **Risindu Sanuthaka** under the [MIT License](LICENSE).
Third-party attributions and asset notes are listed in [NOTICE.md](NOTICE.md).

> This repository contains the engine source, editor, starter templates and the small
> fixtures needed by the automated tests. Large demo worlds and showcase asset packs are
> intentionally not part of this tree.

---

## Features

- **Rendering**: Vulkan 1.3 path (clustered lighting, shadows, PBR, terrain, water,
  post-processing, GPU culling), OpenGL 3.3 Core path, and an experimental DirectX 12
  backend. Quality presets: `--quality low|medium|high`.
- **Editor**: project browser with starter templates, scene viewport and gizmos,
  content browser, outliner, inspector, material/HUD/cutscene tools, and live hot reload.
- **Runtime**: scene serialization (`.hela`), ECS-style components, prefabs, save/load,
  quests, dialogue, localization (English/Sinhala), and standalone game packaging.
- **Simulation**: Jolt Physics (rigid bodies, character virtual, raycasts, heightfield
  terrain), skeletal animation with ufbx, motion matching, traversal, IK and blend spaces.
- **Scripting**: Lua 5.4 runtime plus the rule-based VisualFlow system.
- **AI / tooling**: built-in HTTP MCP server (`--mcp`), `HelaMCP` stdio bridge, optional
  Web MCP bridge and AI scene tools. Offline workflows need no API key.
- **Pipeline**: asset registry, texture cooker (`HelaTexCooker`), offline CPU path tracer
  (`HelaPathTracer`), crash reporter (`HelaCrashReporter`), and game packager
  (`tools/package_game.py`).

### Graphics backends

| Backend | Flag | Status |
|---|---|---|
| Vulkan 1.3 | `--vulkan` (default when available) | Primary path |
| OpenGL 3.3 Core | `--opengl` | Compatibility path |
| DirectX 12 | `--dx12` | Experimental; not feature-complete |

VR/OpenXR is an experimental desktop stereo preview only; multiplayer systems are
prototype/experimental. See [Honest limitations](#honest-limitations).

---

## Repository layout

```text
src/
  Core/         Engine loop, arenas, JSON, PNG, localization, packaging, input
  Math/         Vectors, matrices, quaternions
  RHI/          Graphics API abstraction + Vulkan / D3D12 backends
  Renderer/     OpenGL PBR renderer, terrain, sky, water, foliage, particles, post FX
  PathTracer/   Standalone offline CPU path tracer
  NEXUS/        3D Gaussian splatting import and rendering
  RealityForge/ Depth/scan reconstruction tooling
  Physics/      Jolt Physics integration
  Animation/    Skeletal FBX loading, motion matching, IK, traversal
  Gameplay/     Quests, dialogue, character profiles, save games
  Combat/       Combat, survival and AI gameplay systems
  Scripting/    Lua runtime and VisualFlow
  UI/           Resolution-independent UI canvas widgets and HUD
  AI/           Behaviour trees, navigation, MCP server, editor AI tools
  Asset/        Asset registry, import bridges, texture cooking
  Audio/        miniaudio 2D/3D audio and bus mixing
  Scene/        Scene/entity storage and serialization
  Editor/       Editor panels, viewport, project browser, content browser, inspectors
  Network/      Networking prototype
  VR/           Experimental stereo/OpenXR detection
  CrashReporter/ Standalone crash dialog
assets/         Starter scenes, materials, shaders, fonts, locales, test fixtures
tests/          CTest unit/subsystem/pipeline tests (69 tests)
tools/          Shader/packaging/MCP helper scripts and C++ tools
docs/           Engine, packaging, path tracer and motion-matching notes
```

---

## System requirements

- **OS**: Windows 10/11 x64
- **Compiler**: C++20 toolchain (MinGW-w64 / Clang / Zig C++ — tested with MinGW-w64)
- **Build tools**: CMake 3.20+, Ninja
- **GPU**: Vulkan 1.3 capable GPU (recommended) or OpenGL 3.3+ with vendor drivers
- **RAM**: 8 GB minimum; 16 GB recommended for large scenes

---

## Build from source

The first configure downloads dependencies through CMake FetchContent (GLFW, GLAD,
Jolt, Lua, VMA, D3D12MA, Tracy, Recast & Detour, ENet, meshoptimizer, etc.).

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 8
ctest --test-dir build --output-on-failure
```

On Zig C++ across drives, point `ZIG_LOCAL_CACHE_DIR` and `ZIG_GLOBAL_CACHE_DIR` at
folders on the same drive as the build directory.

### Run

```powershell
# Opens the project browser / editor
.\build\HelaEngine.exe

# Force a backend
.\build\HelaEngine.exe --vulkan
.\build\HelaEngine.exe --opengl
.\build\HelaEngine.exe --dx12

# Open a starter scene directly
.\build\HelaEngine.exe "assets/scenes/third_person_starter.hela"

# Console output for diagnostics
.\build\HelaEngine.exe --console "assets/scenes/first_person_starter.hela"
```

### Targets produced

- `HelaEngine.exe` — editor, project browser and game runtime
- `HelaMCP.exe` — MCP CLI/stdio bridge
- `HelaTexCooker.exe` — offline texture cooker
- `HelaPathTracer.exe` — offline CPU path tracer
- `HelaCrashReporter.exe` — crash report dialog
- `HelaTests.exe`, `HelaMotionMatchingTests.exe`, `HelaTraversalTests.exe`, `HelaMeedumgalaTests.exe` — test binaries

---

## Starter templates

The project browser ships three self-contained templates under `assets/scenes/`:

- `third_person_starter.hela` — third-person character controller setup
- `first_person_starter.hela` — first-person setup
- `empty_sandbox.hela` — empty scene to start from scratch

---

## Default controls (play mode)

| Input | Action |
|---|---|
| `WASD` + mouse | Move and look (`Shift` sprint, `Ctrl`/`C` crouch, `Space` jump) |
| `E` | Interact |
| `F` / `L` | Quick action / flashlight |
| `F8` | Cutscene sequencer |
| `Tab` / `F10` | Toggle editor |
| `Esc` | Pause / skip cutscene |

---

## Packaging and tools

```powershell
python tools/package_game.py --name "MyGame" --scene assets/scenes/third_person_starter.hela --main-menu --zip
```

See [docs/PACKAGING_A_GAME.md](docs/PACKAGING_A_GAME.md) and
[docs/RUN_ON_ANOTHER_PC.md](docs/RUN_ON_ANOTHER_PC.md).

Additional documentation:
- [Motion matching](docs/MOTION_MATCHING.md)
- [Path tracer](docs/PATHTRACER.md)
- [Public distribution](docs/PUBLIC_DISTRIBUTION.md)
- [Release readiness & licenses](docs/RELEASE_READINESS_AND_LICENSES.md)
- [MCP setup](docs/ANTIGRAVITY_MCP_SETUP.md)
- [Roadmap](docs/HELA_GENESIS_RELEASE_ROADMAP.md)

---

## Testing

The CTest suite covers core math/containers, scene serialization and streaming, render
pipelines (OpenGL/Vulkan/D3D12 where supported), physics, animation/motion matching,
traversal, scripting/VisualFlow, MCP tooling, localization and asset lifecycle:

```powershell
ctest --test-dir build --output-on-failure
# single test
.\build\HelaTests.exe scene_asset_lifecycle
```

Tests that require hardware or optional showcase content skip gracefully when it is
not available.

---

## Honest limitations

- Windows-first codebase; Linux/macOS are not supported.
- DirectX 12 is experimental; use Vulkan or OpenGL for everyday work.
- The path tracer is standalone/offline (CPU only, no GPU path, textures or denoiser).
- VR (OpenXR) is detection/stereo preview only, not a full runtime integration.
- Networking and the multi-peer lobby are prototypes; the ENet transport is real, but
  not production-ready.
- Hardware ray tracing and Nanite-style virtual geometry are not implemented.
- Some bundled asset packs have separate license/provenance notes in
  [NOTICE.md](NOTICE.md); review them before commercial redistribution.

---

## License

Engine source code is licensed under the [MIT License](LICENSE) —
Copyright (c) 2026 Risindu Sanuthaka.
