# Running HELA Engine on another PC

This is the practical answer to "will it run on my friend's laptop?". The engine binary is
portable on Windows x64, but it is **not** a single `.exe`: the assets must sit next to it.

## 1. Minimum requirements

| Item | Requirement | Why |
|---|---|---|
| OS | Windows 10 or 11, 64-bit | The exe imports `d3d12.dll` at load time (DX12 backend is built in), so Windows 7/8.1 cannot start it. |
| CPU | x86-64 | Build is `pei-x86-64`; no 32-bit or ARM-native build. |
| GPU | Vulkan **1.3** driver (recommended) or OpenGL **3.3 core** driver | Vulkan is the primary path; OpenGL is the compatibility fallback and asks GLFW for a 3.3 core context. |
| GPU driver | Vendor driver (NVIDIA / AMD / Intel) | A fresh Windows install using *Microsoft Basic Display Adapter* only exposes OpenGL 1.1 → the window cannot be created. This is the #1 reason it works on one PC and not another. |
| RAM | 8 GB+ recommended | Scene + textures + motion data are loaded into memory. |
| Disk | ~300 MB for the repository assets + build output | `assets/` is ~233 MB (excluding build/cache folders). A packaged starter game is ~190 MB. |
| Runtime DLLs | **None to install** | The exe statically links libstdc++/libgcc/libwinpthread and uses the OS UCRT; only system DLLs are imported. |

The engine does not need internet access at runtime. Optional AI features (Gemini / local
OpenAI-compatible endpoints) only activate with a key in `assets/config/` or
`%LOCALAPPDATA%/HelaEngine/`.

## 2. Three ways to put it on another PC

### Method A — copy the whole project (dev tree)

Build the project as described in the top-level `README.md`, or copy the `hela` folder
including `assets/` and the build output, then run from the project root:

```bat
build\HelaEngine.exe --console "assets\scenes\third_person_starter.hela"
```

Without a scene argument the editor / project browser opens:

```bat
build\HelaEngine.exe
```

### Method B — portable folder (no dev tree needed)

Create a folder and copy exactly this:

```
HelaPortable/
    HelaEngine.exe                      <- from build\HelaEngine.exe (or the repo root)
    assets\                             <- the whole folder, ~233 MB
```

Then run from inside the folder:

```bat
cd /d HelaPortable
HelaEngine.exe --console "assets\scenes\third_person_starter.hela"
```

The engine resolves `assets/` relative to the working directory, so the folder can live on a
USB drive or any writable location. Do **not** put it somewhere read-only: saves are written
to `saves/` next to the exe. A `game.manifest` next to the exe is optional and switches the
engine into standalone game mode (see `docs/PACKAGING_A_GAME.md`).

### Method C — minimal dependency-traced package

On a machine with Python 3 and a built `build\HelaEngine.exe`:

```bat
python tools\package_game.py --name "MyGame" --scene assets\scenes\third_person_starter.hela --out dist_package --zip
```

It copies the exe (renamed `MyGame.exe`), a `game.manifest`, a player README, a launcher
`.bat`, and only the assets the scene references plus the runtime-critical set (Manny `.emm`,
motion database, Quaternius animation packs, body-part models, fonts, materials, shaders,
locales, branding and `assets/config/third_person.cfg`). For the third-person starter this is
currently about **89 files / 0.19 GB**:

```bat
python tools\package_game.py --dry-run --name "MyGame" --scene assets\scenes\third_person_starter.hela --out dist_package
```

> Disk space on the build machine must be free for the output. The packed folder is a full copy,
> not a link.

## 3. Troubleshooting on the target PC

**Run with a console to see the real error** (the exe is a windowless WIN32 app):

```bat
cd /d <folder>
HelaEngine.exe --console "assets\scenes\third_person_starter.hela"
```

| Symptom | Cause / fix |
|---|---|
| `Failed to create GLFW Window!` | GPU driver does not expose Vulkan 1.3 or OpenGL 3.3. Install the vendor driver (not just Windows Update). On VMs/RDP, enable GPU acceleration or use a physical PC. Try `--opengl` or `--vulkan` explicitly to see which backend fails. |
| Window opens then closes | Check the console output. Try `--quality low`. |
| Black screen / missing world | Incomplete `assets/` copy. Compare folder counts/size with the source; starter scenes need `assets/scenes/`, `assets/models/`, `assets/materials/`, `assets/textures/`, `assets/shaders/` and `assets/fonts/`. |
| Crash | A minidump is written to `%LOCALAPPDATA%\HelaEngine\crashes\hela_crash_*.dmp`. Send that file. |
| Saves fail | The folder is read-only (e.g. Program Files). Move the game to a writable folder or run as a user with write access. |
| SmartScreen warning | The exe is unsigned. "More info → Run anyway", or code-sign it for distribution. |
| No OpenGL at all | Remote Desktop / headless VM. Run locally. |

## 4. Quick pre-flight checklist

- [ ] Windows 10/11 x64 on the target PC
- [ ] Vendor GPU driver installed; `HelaEngine.exe --console` prints the active Vulkan/OpenGL version
- [ ] `assets/` copied completely (check `assets/models/player/ue5_manny/manny.emm`,
      `assets/motion/motorica.emp`, `assets/scenes/third_person_starter.hela`)
- [ ] Game folder is writable (for `saves/`)
- [ ] `HelaEngine.exe` is a sibling of `assets/` (or `game.manifest` points at the scene)
