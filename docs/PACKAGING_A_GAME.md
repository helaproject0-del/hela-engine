# Packaging a game with Hela Engine

This document covers everything needed to turn the development build into a distributable game.

## 1. The `game.manifest` route (how players launch into your game)

When `HelaEngine.exe` starts it checks for a file called `game.manifest` next to the executable
(working directory). Presence of the file puts the engine into **standalone game mode**:

- The editor is hidden; the game window is the player-facing surface.
- `StartupScene` is loaded directly; a `.hela` path argument on the command line also works.

`game.manifest` format:

```ini
GameTitle=MyGame
StartupScene=assets/scenes/third_person_starter.hela
PlayIntro=false
Fullscreen=true
```

| Key | Meaning |
|---|---|
| `GameTitle` | Window title / log banner |
| `StartupScene` | Path (relative to the executable/working directory) of the `.hela` to load |
| `PlayIntro` | `true` to show the splash screen on launch |
| `Fullscreen` | `true` to start borderless/fullscreen on the primary monitor |
| `ShowMainMenu` | `true` to show the standalone title screen on launch |
| `GraphicsAPI` | Preferred backend written by the packager (`Vulkan` or `OpenGL`) |

## 2. Using the packager

`tools/package_game.py` traces every asset your scene references and emits a self-contained
folder — exe + `game.manifest` + only the assets the scene actually needs (plus the
runtime-critical startup set):

```bat
python tools/package_game.py --name "MyGame" --scene assets/scenes/third_person_starter.hela --out dist_package --zip
```

What it copies:

1. direct scene references (`MESH_MODEL_PATH`, `MESH_SKEL_PATH`, `MESH_*_TEX`, `SCRIPT_PATH`,
   `MESH_MAT_ASSET`, `CHARACTER_PROFILE`, `AUDIO_PATH`, `SKYBOX_PATH`, UI/HUD canvases etc.),
2. textures referenced by those `.hela_mat` files (`ALBEDO_MAP`, `NORMAL_MAP`, `ORM_MAP`, …),
3. external buffers / images referenced inside `.gltf` files,
4. transitive `assets/...` references inside scripts, cutscenes, dialogues, quests, UI files
   and the scene text itself, plus the quests/dialogues/sequences/UI folders,
5. the runtime-critical assets the engine loads at startup:
   `assets/motion/motorica.emp`, `assets/models/player/ue5_manny/manny.emm`,
   `assets/models/ue4_mannequin/`, `assets/animations/quaternius/`, `assets/fonts/`,
   `assets/branding/`, `assets/locales/`, `assets/materials/`, `assets/shaders/` and
   `assets/config/third_person.cfg`,
6. a renamed `<Name>.exe`, `game.manifest` (+ `game.cfg` fallback), `hela_settings.ini`,
   `README-PLAY.txt` and `Launch_<Name>.bat`.

Useful modes:

```bat
python tools/package_game.py --list-deps assets/scenes/third_person_starter.hela   # what will be traced
python tools/package_game.py --dry-run --name "MyGame" --scene assets/scenes/third_person_starter.hela --out dist_package
python tools/package_game.py --name "MyGame" --scene assets/scenes/third_person_starter.hela --out dist_package --mode full
```

Example size for the third-person starter: **89 files, ~0.19 GB** (87.5 MB animation packs,
81 MB motion database, ~18 MB meshes, plus fonts/branding/shaders/resources). Pass `--exe` if
your binary is not at `build/HelaEngine.exe`.

## 3. Distribution checklist

1. **LICENSE files in the package** — ship `NOTICE.md` (third-party attribution) and your own
   game's license/EULA. Include the Font Awesome / OFL / Quaternius license files if you use
   those assets (the packager copies the `assets/fonts` and `assets/animations/quaternius`
   folders, including their license texts).
2. **No secrets in the package** — the packager excludes `assets/config/` except
   `third_person.cfg`; never bundle API keys (`gemini_api_key*`). Use environment variables
   or `%LOCALAPPDATA%/HelaEngine/`.
3. **Branding** — the packaged game carries the "Hela Engine" runtime; if you distribute
   commercially, agree branding terms with the engine owner.
4. **Asset provenance** — before shipping, resolve the rights for `assets/motion/motorica.emp`
   and the Unreal sample meshes (`assets/models/player/ue5_manny/manny.emm`,
   `assets/models/ue4_mannequin/`) — see `NOTICE.md`. Poly Haven/AmbientCG textures and the
   Quaternius animation packs are CC0 1.0. For a commercial release, drop or replace any
   unlicensed fixture.
5. **Code signing** — sign the exe (e.g. via your own certificate or a signing service) or
   fresh installs may trigger SmartScreen.
6. **Crash dumps** — crashes write minidumps to `%LOCALAPPDATA%/HelaEngine/crashes/`; ship your
   support URL with the game's README.
7. **Save data** — saves go to `saves/<scene-stem>.dat` next to the exe. The save system is
   crash-safe (temp-file + atomic rename + `.bak` fallback).

## 4. Testing your package

```bat
python tools/package_game.py --name "MyGame" --scene assets/scenes/third_person_starter.hela --out dist_package
cd dist_package\MyGame
.\MyGame.exe
```

The exe resolves `assets/` relative to its working directory, so double-clicking the packaged
exe (or `Launch_MyGame.bat`) works from any folder. If the game misbehaves, check
`%LOCALAPPDATA%/HelaEngine/crashes/` for a minidump.
