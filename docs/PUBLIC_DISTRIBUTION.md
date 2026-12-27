# Distributing HELA Engine builds

This clean source tree does not include a separate launcher, web installer or over-the-air
update service. Distribution is done with the built engine and the game packager.

## 1. Build a release

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 8
ctest --test-dir build --output-on-failure
```

This produces `HelaEngine.exe`, `HelaMCP.exe`, `HelaTexCooker.exe`, `HelaPathTracer.exe`,
`HelaCrashReporter.exe` and the test binaries. Dependencies are linked statically on
MinGW-w64, so the main executable has no bundled C++ runtime DLLs to install.

## 2. Package a game

Use `tools/package_game.py` to produce a self-contained folder (or zip) with the exe, manifest
and only the assets your scene needs:

```bat
python tools\package_game.py --name "MyGame" --scene assets\scenes\third_person_starter.hela --out dist_package --zip
```

For an engine-grade bundle that contains every asset under `assets/` except secrets:

```bat
python tools\package_game.py --name "MyGame" --mode full --out dist_package --zip
```

See `docs/PACKAGING_A_GAME.md` for details and `docs/RUN_ON_ANOTHER_PC.md` for deployment and
troubleshooting.

## 3. Publishing

1. Attach packaged zips to a GitHub Release (or your own file host).
2. Keep the engine version in `hela_version.json` in sync with the release tag.
3. Ship `NOTICE.md` and the license files listed there with every binary release.
4. Never include `assets/config/gemini_api_key*` or other credentials.
5. Unsigned executables trigger SmartScreen; code-sign them for public distribution.

There is currently no automatic update client in this tree — users update by downloading the
new release package.
