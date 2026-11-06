# Running HELA / YAKSHA HOLLOW on another PC

This is the practical answer to "will it run on my friend's laptop?". The engine binary is
portable on Windows x64, but it is **not** a single `.exe`: the scene's assets must sit next to it.

## 1. Minimum requirements

| Item | Requirement | Why |
|---|---|---|
| OS | Windows 10 or 11, 64-bit | The exe imports `d3d12.dll` at load time (DX12 backend is built in), so Windows 7/8.1 cannot start it. |
| CPU | x86-64 | Build is `pei-x86-64`; no 32-bit or ARM-native build. |
| GPU | OpenGL **3.3 core** driver | The engine asks GLFW for a 3.3 core context and compiles `#version 330 core` shaders. |
| GPU driver | Vendor driver (NVIDIA / AMD / Intel) | A fresh Windows install using *Microsoft Basic Display Adapter* only exposes OpenGL 1.1 → the window cannot be created. This is the #1 reason it works on one PC and not another. |
| RAM | 8 GB+ recommended | Scene + textures + motion data are loaded into memory. |
| Disk | ~3.5 GB (full assets) / ~2.5 GB (minimal package) | `assets/` is 3.46 GB. |
| Runtime DLLs | **None to install** | The exe statically links libstdc++/libgcc/libwinpthread and uses the OS UCRT; only system DLLs are imported. |

YAKSHA HOLLOW does not need internet access. The Gemini features are optional and only activate
with a key in `assets/config/` or `%LOCALAPPDATA%/HelaEngine/`.

## 2. Three ways to put it on another PC

### Method A — copy the whole project (easiest, ~4 GB)

Copy the entire `hela` folder (including `assets/` and `build/`) and run:

```bat
Play_YakshaHollow.bat
```

The launcher expects `build\HelaEngine.exe`, so the `build\` folder must be copied too.

### Method B — portable folder (~3.5 GB, no dev tree needed)

Create a folder and copy exactly this:

```
YakshaHollow/
    HelaEngine.exe                      <- from the repo root (or build\HelaEngine.exe)
    Play_YakshaHollow_Portable.bat      <- from the repo root
    assets\                             <- the whole folder, ~3.46 GB
```

Double-click `Play_YakshaHollow_Portable.bat`. The engine resolves `assets/` relative to the exe,
so the folder can live on a USB drive or any writable location. Do **not** put it somewhere
read-only: saves are written to `saves/` next to the exe.

`game.manifest` is optional for this method; the launcher passes the scene explicitly.

### Method C — minimal dependency-traced package (~2.5 GB)

On a machine with Python 3:

```bat
python tools\package_game.py --name "Yaksha Hollow" --scene assets\scenes\yaksha_hollow.hela --out dist_package --zip
```

It copies the exe, a `game.manifest`, a player README, and only the assets the scene references
plus the runtime-critical set (Manny `.emm`, motion database, UE4 mannequin body parts, weapons,
mocap/quaternius animation folders, audio, fonts, branding). The size is dominated by PolyHaven
models (~1.8 GB) and mocap (~0.45 GB).

> Disk space on the build machine must be free for the output. The packed folder is a full copy,
> not a link.

## 3. The existing installer is stale — do not hand it to a friend yet

`dist/HelaEngine_Setup_v0.4.0.exe` (720 MB) was built from an older asset set and **will not run
YAKSHA HOLLOW correctly**:

1. `installer/HelaEngineSetup.iss` excludes `models\polyhaven\*`, but the scene references
   **118 PolyHaven models** (trees, rocks, crates, lanterns, furniture). Those entities will be
   missing/invisible.
2. It does not ship a `game.manifest`, and its `[Run]` section launches `HelaEngine.exe` with no
   arguments — a friend would see the **editor**, not the game.
3. 720 MB vs 3.46 GB of assets confirms most of the PolyHaven content is absent.

To make the installer usable, edit `installer/HelaEngineSetup.iss`:

- remove `\models\polyhaven\*` from the `[Files]` `Excludes:` list;
- add a packaged `game.manifest` (or set `[Run]` to
  `Filename: "{app}\HelaEngine.exe"; Parameters: "--game ""assets\scenes\yaksha_hollow.hela""`)`;
- rebuild with Inno Setup 6 (`ISCC.exe HelaEngineSetup.iss`).

Inno Setup is not installed on this machine, so the installer cannot be rebuilt here.

## 4. Troubleshooting on the target PC

**Run with a console to see the real error** (the exe is a windowless WIN32 app):

```bat
cd /d <folder>
HelaEngine.exe --console --game "assets\scenes\yaksha_hollow.hela"
```

| Symptom | Cause / fix |
|---|---|
| `Failed to create GLFW Window!` | GPU driver does not expose OpenGL 3.3. Install the vendor driver (not just Windows Update). On VMs/RDP, enable GPU acceleration or use a physical PC. |
| Window opens then closes | Check the console output. Try `HELA_QUALITY=low` (or `--quality low`). |
| Black screen / missing world | Incomplete `assets/` copy. Compare folder counts/size with the source; the scene needs `assets/scenes/yaksha_hollow.hela`, `assets/models/polyhaven/...`, `assets/textures/...`. |
| Crash | A minidump is written to `%LOCALAPPDATA%\HelaEngine\crashes\hela_crash_*.dmp`. Send that file. |
| Saves fail | The folder is read-only (e.g. Program Files). Move the game to a writable folder or run as a user with write access. |
| SmartScreen warning | The exe is unsigned. "More info → Run anyway", or code-sign it for distribution. |
| No OpenGL at all | Remote Desktop / headless VM. Run locally. |

## 5. Quick pre-flight checklist

- [ ] Windows 10/11 x64 on the target PC
- [ ] Vendor GPU driver installed; `HelaEngine.exe --console` prints an OpenGL 3.3+ version
- [ ] `assets/` copied completely (check `assets/models/player/ue5_manny/manny.emm`,
      `assets/motion/motorica.emp`, `assets/scenes/yaksha_hollow.hela`)
- [ ] Game folder is writable (for `saves/`)
- [ ] `HelaEngine.exe` and `assets/` are siblings (or `game.manifest` points at the scene)
