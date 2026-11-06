# Packaging a game with Hela Engine

This document covers everything needed to turn the development build into a distributable game.

## 1. The `game.manifest` route (how players launch into your game)

When `HelaEngine.exe` starts it checks for a file called `game.manifest` next to the executable
(working directory). Presence of the file puts the engine into **standalone game mode**:

- The editor is hidden; the game window is the player-facing surface.
- `StartupScene` is loaded directly; `.hela` argument on the command line also works.

`game.manifest` format:

```ini
GameTitle=Yaksha Hollow
StartupScene=assets/scenes/yaksha_hollow.hela
PlayIntro=false
Fullscreen=true
```

| Key | Meaning |
|---|---|
| `GameTitle` | Window title / log banner |
| `StartupScene` | Path (relative to the executable) of the `.hela` to load |
| `PlayIntro` | `true` to show the splash screen on launch (editor hook) |
| `Fullscreen` | `true` to start borderless/fullscreen on the primary monitor |

## 2. Using the packager

`tools/package_game.py` traces every asset your scene references and emits a self-contained
folder — exe + `game.manifest` + only the assets you actually need:

```bat
python tools/package_game.py --name "Yaksha Hollow" --scene assets/scenes/yaksha_hollow.hela --out dist_package --zip
```

What it copies:

1. `MESH_MODEL_PATH` / `MESH_SKEL_PATH` / `MESH_*_TEX` / `SCRIPT_PATH` references from the scene,
2. external buffers / images referenced inside those `.gltf` files,
3. the runtime-critical assets the engine always loads:
   `assets/motion/motorica.emp`, `assets/models/player/ue5_manny/`,
   `assets/animations/` (UE5 Manny action library), `assets/audio/`, `assets/fonts/`, `assets/branding/`,
4. `game.manifest` + a player README.

Useful modes:

```bat
python tools/package_game.py --list-deps assets/scenes/yaksha_hollow.hela   # what will be traced
python tools/package_game.py --dry-run ...                                  # size breakdown, no copying
python tools/package_game.py --mode full ...                                # everything (except assets/config)
```

Example size for YAKSHA HOLLOW: **~2.4 GB** (1.8 GB models + 0.5 GB mocap + 81 MB motion DB + misc).

## 3. Distribution checklist

1. **LICENSE files in the package** — ship `NOTICE.md` (third-party attribution) and your own
   game's license/EULA. Include the Font Awesome attribution if you use its icons.
2. **No secrets in the package** — the packager excludes `assets/config/` (`gemini_api_key*`) by
   design; never bundle API keys. Use environment variables or `%LOCALAPPDATA%/HelaEngine/`.
3. **Branding** — the packaged game carries the "Hela Engine" name; if you distribute commercially,
   agree branding terms with the engine owner.
4. **Asset provenance** — before shipping, resolve the rights for `assets/animations/mocap_ue5/`
   and the `motorica.emp` dataset (see `NOTICE.md`). For a commercial release, drop or replace them
   or obtain written licenses.
5. **Code signing** — sign the exe (e.g. via your own certificate or AppVeyor/Trusted Signing) or
   fresh installs may trigger SmartScreen.
6. **Crash dumps** — crashes write minidumps to `%LOCALAPPDATA%/HelaEngine/crashes/`; ship your
   support URL with the game's README.
7. **Save data** — saves go to `saves/<scene-stem>.dat` next to the exe. The save system is
   crash-safe (temp-file + atomic rename + `.bak` fallback).

## 4. Testing your package

```bat
python tools/package_game.py --name "Yaksha Hollow" --scene assets/scenes/yaksha_hollow.hela --out dist_package
cd dist_package/Yaksha Hollow
".\YakshaHollow.exe"
```

The exe resolves `assets/` relative to its own location, so double-clicking the packaged exe works
from any folder. If the game misbehaves, check `%LOCALAPPDATA%/HelaEngine/crashes/` for a minidump.
