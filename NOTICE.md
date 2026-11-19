# NOTICE — third-party components & attributions

Hela Engine ("HELA-X") is source-available software created and directed by **Risindu Sanuthaka**.
This file lists the third-party software and assets bundled with, or fetched by, the engine, and
the terms under which they may be used. It is provided for attribution; **it is not legal advice**.

## Build-time dependencies (CMake FetchContent)

| Component | License | Source |
|---|---|---|
| GLFW 3.3.8 | zlib/libpng | https://github.com/glfw/glfw |
| GLAD v0.1.36 | MIT / CC0-1.0 | https://github.com/Dav1dde/glad |
| Jolt Physics v5.6.0 | MIT | https://github.com/jrouwe/JoltPhysics |
| Lua v5.4.7 | MIT | https://github.com/lua/lua |

## Vendored source (in-tree, compiled into the engine)

| Component | License | Location |
|---|---|---|
| Dear ImGui (2014-2024, Omar Cornut) | MIT | `src/Vendor/imgui/` (see `src/Vendor/imgui/LICENSE.txt`) |
| miniaudio | public domain / MIT-0 | `src/Vendor/miniaudio/` (license embedded in the header) |
| ufbx (FBX loader) | MIT-style | fetched or vendored per build setup |

MIT/zlib terms require preservation of copyright and permission notices. Both are preserved
as-is in this repository; do not strip them.

## Game assets

| Component | License | Location |
|---|---|---|
| Poly Haven models, textures, HDRIs | CC0 1.0 | `assets/models/polyhaven/`, `assets/textures/polyhaven/` |
| Quaternius "Universal Animation Library" packs (UAL1/UAL2 Standard) | CC0 1.0 (attribution appreciated) | `assets/animations/quaternius/` (see its `LICENSE.txt`) |
| Font Awesome Free 5 solid (`fa-solid-900.ttf`) | CC BY 4.0 & SIL OFL 1.1 | `assets/fonts/` (see `FONT-AWESOME-LICENSE.txt`) |
| Google Noto Sans Sinhala & Roboto (`NotoSansSinhala-*.ttf`, `Roboto-*.ttf`) | SIL OFL 1.1 | `assets/fonts/` (see `assets/fonts/OFL.txt`) |
| Example narrative assets (`*.hela_seq`, `*.hela_dlg`, `*.hela_quest`) | MIT License (`LICENSE`) | `assets/sequences/`, `assets/dialogue/`, `assets/quests/` |

Font Awesome Free and SIL OFL fonts require preserving their copyright/license files (`assets/fonts/FONT-AWESOME-LICENSE.txt` and `assets/fonts/OFL.txt`) in distributed builds.

## Project-specific assets (provenance, see `assets/` folders)

- `assets/audio/freesound/` — sound effects bundled for demo templates. **No per-file license/attribution manifest is currently recorded in-repo**; before commercial release, verify each clip's Freesound license (CC0 vs CC BY) and ship required author attributions or replace with CC0/licensed audio.
- `assets/animations/mocap_ue5/` — third-party MoCap clips used for the Manny character's
  action library. **No in-repo license or provenance document is currently recorded** for these
  files. Before redistributing the engine or any game built on it, the rights holder must record
  and ship the correct license for each clip (or replace them).
- `assets/animations/motorica/` (empty in tree) and `assets/motion/motorica.emp` — derived motion
  database repackaged from the animation library above; same provenance caveat applies.
- `assets/models/player/ue5_manny/` — UE5 Manny skeletal mesh; Epic Games sample content.

> The provenance items above mark assets whose redistribution rights are **not established by this
> repository**. They must be resolved (license grant, written attribution, replacement, or removal) before any
> commercial distribution of the engine or games built with it.

## Fonts and branding

- Font Awesome Free 5 and Google Noto Sans Sinhala / Roboto (`assets/fonts/`).
- Engine logo/cover art (`assets/branding/`) — © Risindu Sanuthaka / HELA Project, proprietary.

## Save-game and user data

Player save files are written to `saves/*.dat` and checkpoint files to `saves/*_checkpoint.dat` next to the executable, and crash/credential data to `%LOCALAPPDATA%/HelaEngine/` at runtime. They are runtime data, not assets.

## Warranty

All bundled third-party software is provided "as-is" under its respective license. No warranties,
express or implied, are given for any bundled component.
