# NOTICE — third-party components & attributions

Hela Engine ("HELA-X") is open-source software licensed under the **MIT License** (see [LICENSE](LICENSE)), created and directed by **Risindu Sanuthaka**.
This file lists the third-party software and assets bundled with, or fetched by, the engine, and
the terms under which they may be used. It is provided for attribution; **it is not legal advice**.

## Build-time dependencies (CMake FetchContent)

| Component | License | Source |
|---|---|---|
| GLFW 3.3.8 | zlib/libpng | https://github.com/glfw/glfw |
| GLAD v0.1.36 | MIT / CC0-1.0 | https://github.com/Dav1dde/glad |
| Jolt Physics v5.6.0 | MIT | https://github.com/jrouwe/JoltPhysics |
| Lua v5.4.7 | MIT | https://github.com/lua/lua |
| Vulkan Memory Allocator (VMA) | MIT | https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator |
| D3D12 Memory Allocator (D3D12MA) | MIT | https://github.com/GPUOpen-LibrariesAndSDKs/D3D12MemoryAllocator |
| Recast & Detour | zlib | https://github.com/recastnavigation/recastnavigation |
| ENet v1.3.18 | MIT | https://github.com/lsalzman/enet |
| meshoptimizer | MIT | https://github.com/zeux/meshoptimizer |
| Tracy Profiler v0.11.1 | BSD-3-Clause | https://github.com/wolfpld/tracy |
| Zstd | BSD-3-Clause / GPLv2 (dual) | https://github.com/facebook/zstd |
| Basis Universal | Apache-2.0 | https://github.com/BinomialLLC/basis_universal |

## Vendored source (in-tree, compiled into the engine)

| Component | License | Location |
|---|---|---|
| Dear ImGui (2014-2024, Omar Cornut) | MIT | `src/Vendor/imgui/` (see `src/Vendor/imgui/LICENSE.txt`) |
| miniaudio | public domain / MIT-0 | `src/Vendor/miniaudio/` (license embedded in the header) |
| ufbx (FBX loader) | MIT-style | fetched or vendored per build setup |

MIT/zlib terms require preservation of copyright and permission notices. Both are preserved
as-is in this repository; do not strip them.

## Bundled assets

| Component | License | Location |
|---|---|---|
| Poly Haven models & textures (e.g. `Barrel_01`) | CC0 1.0 | `assets/models/polyhaven/`, `assets/textures/polyhaven/` |
| Poly Haven models (`service_pistol`, `bolt_action_rifle_7_62`) | CC0 1.0 | `assets/models/polyhaven/` |
| AmbientCG PBR textures (e.g. `Concrete034_Color.jpg`, `PavingStones141`, `Rock051`) | CC0 1.0 | `assets/textures/ambientcg/`, `assets/textures/anime_pbr/` |
| Quaternius "Universal Animation Library" packs (UAL1/UAL2 Standard) | CC0 1.0 (attribution appreciated) | `assets/animations/quaternius/` (see its `LICENSE.txt`) |
| Font Awesome Free 5 solid (`fa-solid-900.ttf`) | CC BY 4.0 & SIL OFL 1.1 | `assets/fonts/` (see `FONT-AWESOME-LICENSE.txt`) |
| Google Noto Sans Sinhala & Roboto (`NotoSansSinhala-*.ttf`, `Roboto-*.ttf`) | SIL OFL 1.1 | `assets/fonts/` (see `assets/fonts/OFL.txt`) |
| Project-authored engine assets: example models, materials, shaders, scripts, locales, starter scenes, narrative samples (`*.hela_seq`, `*.hela_dlg`, `*.hela_quest`) and procedural/sky textures | MIT License (`LICENSE`) | `assets/` |

Font Awesome Free and SIL OFL fonts require preserving their copyright/license files (`assets/fonts/FONT-AWESOME-LICENSE.txt` and `assets/fonts/OFL.txt`) in distributed builds.

## Bundled asset provenance notes

- `assets/motion/motorica.emp` — compact motion-matching database bundled as a test/starter fixture.
  **No in-repo license or provenance document is currently recorded** for this derived motion data;
  record and ship the correct license (or replace it) before redistributing.
- `assets/models/player/ue5_manny/manny.emm` and `assets/models/ue4_mannequin/` — Unreal Engine
  sample skeletal meshes; Epic Games sample content terms apply.
- Poly Haven models and textures, AmbientCG textures and Quaternius animation packs are CC0 1.0.
- `assets/animations/quaternius/` — Quaternius Universal Animation Library (CC0 1.0; see its `LICENSE.txt`).

> The provenance items above mark assets whose redistribution rights are **not established by this
> repository**. They must be resolved (license grant, written attribution, replacement, or removal) before any
> commercial distribution of the engine or games built with it.

## Fonts and branding

- Font Awesome Free 5 and Google Noto Sans Sinhala / Roboto (`assets/fonts/`).
- Engine logo/cover art and starter template thumbnails (`assets/branding/`) — © Risindu Sanuthaka / HELA Project, proprietary.

## Save-game and user data

Player save files are written to `saves/*.dat` and checkpoint files to `saves/*_checkpoint.dat` next to the executable, and crash/credential data to `%LOCALAPPDATA%/HelaEngine/` at runtime. They are runtime data, not assets.

## Warranty

All bundled third-party software is provided "as-is" under its respective license. No warranties,
express or implied, are given for any bundled component.
