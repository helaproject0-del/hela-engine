# HELA ENGINE — සම්පූර්ණ තාක්ෂණික වාර්තාව (සිංහල) — 2026-11-05

**වාර්තා දිනය:** 2026-11-05
**විෂය පථය:** `src/`, `tests/`, `CMakeLists.txt`, `assets/`, `.git`, `dist/`, `Builds/`, `docs/`, CI, git තත්ත්වය
**කේත අනුවාදය (HEAD):** `0634a52` — *"Implement Physics Engine, Heightmap Terrain, Skeletal Animation and fix scene lighting & colors"* (2026-10-27) — **තවමත් වෙනස් වී නැත**
**එන්ජින් අනුවාදය:** `HelaEngine` 0.4.0 (CMake project)
**ක්‍රමවේදය:** `ctest` සැබෑ ධාවනය, `cmake` configure/build තත්ත්වය, `git status`/`git diff` මිනුම්, ගොනු/පේළි ගණන්, log ගොනු විශ්ලේෂණය
**සීමාව:** මෙම වාර්තාව GUI එක ධාවනය කර (engine window එක විවෘත කර) GPU rendering හෝ editor interactivity පරීක්ෂා කර **නැත**. Clean rebuild එකක් from scratch කිරීම සිදු කර නැත (පවතින `build/` එක 2026-11-05 දින පස්වරුවේ rebuild වී ඇත). පහත නිගමන කේතය සහ ධාවනය කළ පරීක්ෂණ මත පදනම් වේ.

---

## 1. කළමනාකරණ සාරාංශය (Executive Summary)

### එක කොටකින්
> **කේතය හොඳ අතට ගෙන ගොස් ඇත, නමුත් repository එක අක්‍රමවත් වී ඇත.** Terrain persistence (පෙර වාර්තාවේ P1) ක්‍රියාත්මක කර ඇත, editor ගොනුව 9,212 → **5,916** පේළි දක්වා අඩු වී ඇත, පරීක්ෂණ 10/10 සාර්ථකව ධාවනය වේ. නමුත් **Gemini API key එක HEAD එකේ සහ git history එකේ තවමත් පවතී**, `.git` ප්‍රමාණය **2.37 GB** (එයින් **1.61 GB** `.git/lost-found/` එකේ), **3.46 GB assets track කර නැත**, `tests/` සහ `.github/workflows/ci.yml` **තවමත් track කර නැත**, සහ **274 uncommitted changes** පවතී.

### හොඳ අතට ගිය දේ (2026-11-04 සිට)
| # | දියුණුව | සාක්ෂි |
|---|---|---|
| 1 | **Terrain heightmap persistence ක්‍රියාවට නැංවී ඇත** — `.hela` file එකට `HAS_TERRAIN`/`TERRAIN_HEIGHTS`/`TERRAIN_HEIGHTSCALE` ලෙස write/read වේ; load වන විට `SetHeightSamples()` හැඳවේ | `src/Scene/SceneSerializer.cpp` (+602 පේළි) |
| 2 | **EditorLayer.cpp** 9,212 → **5,916** පේළි | ගොනු මිනුම |
| 3 | **`.gitignore` හි `Builds/` සහ `dist/` එකතු කර ඇත** (පෙර P1 නිර්දේශය) | `git diff .gitignore` |
| 4 | **HelaCore static-lib refactor** — `Core/Engine`, `Input`, `KeyBindings`, `MotionMatching`, `MaterialAsset`, `UI/Canvas`, `BehaviorTree`, `Navigation` වියෙන් වෙන් කර `CMakeLists.txt` එකට ඇතුළත් කර ඇත | `CMakeLists.txt` (+64) |
| 5 | **Gemini key handling කේතයේ නිවැරදි කර ඇත** — env var `GEMINI_API_KEY` → per-user credential store (`%LOCALAPPDATA%/HelaEngine/gemini_api_key.txt`) → legacy in-repo file (read-only + rotate අනතුරු ඇඟවීම) | `src/AI/GeminiBlueprintSystem.cpp:14-110` |
| 6 | **README වඩාත් අවංක වී ඇත** — "Honest performance notes", "Current limitations" | `README.md` |
| 7 | **CI workflow ගොනුව සාදා ඇත** (`.github/workflows/ci.yml`, Windows runner + build + ctest) | නව ගොනුව (track කර නැත ⚠️) |
| 8 | **Release default** single-config generators සඳහා `CMAKE_BUILD_TYPE=Release`; ufbx `-O3` | `CMakeLists.txt` |
| 9 | **පරීක්ෂණ නැවතත් 10/10 සාර්ථක** (0.47 s) | `ctest` ප්‍රතිදානය |

### අයහපත් අතට ගිය / තවමත් ඉතිරි දේ
| # | ගැටලුව | බරපතලකම |
|---|---|---|
| 1 | **Gemini API key තවමත් HEAD tree එකේ සහ git history එකේ (99 commits)** — staged deletion කර ඇති නමුත් commit කර නැත; අවදානම පවතී | 🔴 P0 |
| 2 | **`.git` = 2.37 GB** (පෙර ~714 MB) — වැඩි වීමෙන් **1.61 GB** `.git/lost-found/other/` එකේ dangling objects (435 ගොනු) | 🔴 P1 |
| 3 | **3.46 GB assets untracked** — මුළු `assets/` (3.45 GB) හි track වන්නේ **ගොනු 45 ක් පමණක්**; default startup එකට අවශ්‍ය `third_person_starter.hela`, `manny.emm`, animations, audio — **සියල්ලම untracked** → fresh clone එකකට engine එක ධාවනය කිරීම **නොහැකිය** | 🔴 P1 |
| 4 | **`tests/` (HelaTests.cpp, 676 පේළි) සහ CI යන දෙකම track කර නැත** — README තවමත් "No CI pipeline is checked in" යයි පවසයි (වෙළඳානක්/නොපැහැදිලිකමක්) | 🔴 P1 |
| 5 | **274 uncommitted changes** (59 modified + 126 staged deletions + 89 untracked) — terrain persistence, HelaCore refactor, නව game modes (BattleRoyale, Survival) සියල්ලම commit නොවී ඇත | 🔴 P1 |
| 6 | Terrain roundtrip test එකක් නැත — `tests/HelaTests.cpp` හි `TERRAIN_HEIGHTS` grep ප්‍රතිදානය **0** | 🟠 P2 |

---

## 2. මිනුම් සාරාංශය

| මිනුම | 2026-11-04 | 2026-11-05 (අද) | වෙනස |
|---|---|---|---|
| `src/` + `tests/` මුළු පේළි (vendor ඇතුළුව) | ~223,040 | **249,036** | +26k |
| Vendor පේළි | ~172,368 | **201,167** | +29k |
| Vendor රහිත පේළි | ~50,700 | **47,869** (ගොනු 90) | −2.8k (refactor) |
| **Git track කළ assets** | — | **ගොනු 45 ක් පමණක්** | නව මිනුම |
| **Untracked asset payload** | — | **~3.46 GB** | නව මිනුම |
| `assets/` සමස්ත | ~1.99 GB | **3.45 GB** (models 2.50 + animations 0.79) | +1.46 GB |
| `.git` ප්‍රමාණය | ~714 MB | **2.37 GB** (lost-found 1.61 GB) | **+1.66 GB 🔴** |
| `dist/` | ~3.57 GB | **3.57 GB** (එයින් `~HelaEngine_Setup_v0.4.0.DDF` Inno Setup රොක් වූ/ඉතුරු තාවකාලික ගොනුවකි) | — |
| `Builds/Windows` | 648.9 MB (gitignore නොවී) | 648.9 MB — **gitignore හි ඇත** ✅ (commit නොවී) | ✅ අර්ධ වශයෙන් |
| `build/` | track නොවේ ✅ | 422.5 MB, track නොවේ ✅ | — |
| Git status | 258 changes | **274** (59 M / 126 staged D / 89 ??) | නරක |
| Automated tests | 10/10 (1.09 s) | **10/10 (0.47 s)** ✅ | ✅ |
| CI committed | නැත | **තවම නැත** (`.github/workflows/ci.yml` untracked) | ❌ |
| `EditorLayer.cpp` | 9,212 | **5,916** | ✅ −3,296 |
| `Scene.cpp` | ~2,993 | **4,138** | ↑ වැඩි වී ඇත |
| `main.cpp` | 1,922 | **1,938** | ~ |
| `D3D12Device.cpp` | 2,960 | **2,960** | ~ |
| `SceneSerializer.cpp` | — | **779** | +602 |

### මොඩියුල (vendor රහිත, අද)
`src/` vendor රහිත ගොනු **90**, පේළි ~**47,869**. විශාලතම ගොනු: `Scene.cpp` 4,138 · `D3D12Device.cpp` 2,960 · `Character.cpp` 2,206 · `Renderer.cpp` 2,024 · `main.cpp` 1,938 · `GeminiBlueprintSystem.cpp` 1,233 · `ScriptEngine.cpp` 1,403.

---

## 3. අද දිනයේ සැබෑ ලෙස ධාවනය/මිනුම් කළ දේ

```
ctest --test-dir build --output-on-failure
 1/10 HelaArena ......... Passed      6/10 HelaMath ......... Passed
 2/10 HelaEntity ........ Passed      7/10 HelaTemplate ..... Passed
 3/10 HelaSerializer .... Passed      8/10 HelaSaveData ..... Passed
 4/10 HelaScripting ..... Passed      9/10 HelaMultiTerrain . Passed
 5/10 HelaPhysics ....... Passed     10/10 HelaLuaBudget .... Passed
100% tests passed out of 10 — Total Test time = 0.47 sec
```

- `build/HelaEngine.exe` සහ `build/HelaTests.exe` **2026-11-05 12:41** දී rebuild වී ඇත; `libHelaCore.a` සහ `liblua_core.a` ද පවතී — එනම් නව `CMakeLists.txt` (HelaCore refactor) සමඟ ගොඩනැගීම **සාර්ථක බවට සාක්ෂි** ය.
- **නමුත්** `build/CMakeCache.txt` timestamp එක 2026-10-30 (Ninja re-configure අසම්පූර්ණ ලෙස පෙනේ) — **clean rebuild එකක් (`cmake -B build2` හෝ `build/` මකා නැවත) සිදු කර නැත**. පළමු configure එකට network අවශ්‍යයි (GLFW/GLAD/Jolt/Lua `FetchContent`).
- `HelaEngine.exe` (GUI) ධාවනය කර scene load, terrain save/load, editor panels පරීක්ෂා කර **නැත**.

---

## 4. 🔴 P0/P1 — අති-වැදගත් ගැටලු

### 4.1 🔴 Gemini API key තවමත් repository එකේ පවතී — **rotate කිරීම අනිවාර්යයි**
**සාක්ෂි:**
- `.gitignore` හි `assets/config/gemini_api_key.txt` ඇතුළත් කර ඇත ✅
- `git status`: `D  assets/config/gemini_api_key.txt` (**staged deletion, commit නොවී**)
- `git ls-tree -r HEAD` → `assets/config/gemini_api_key.txt` **HEAD tree එකේ තවමත් පවතී**
- `git rev-list --objects HEAD` → blob `d735baf5…  assets/config/gemini_api_key.txt` — **ප්‍රධාන branch එකේ reachable**; history එක 99 commits දිගුයි
- Key අගය මෙම වාර්තාවේ හෝ log කිසිවක ප්‍රකාශ කර නැත

**අර්ථය:** වැරදි developing machine එකකින්/අහම්බෙන් push වුවහොත්, හෝ repo එක කවරදා හෝ share කළහොත්, key එක **exposed** ය. Code-side fix (env var / user credential store) සම්පූර්ණ — නමුත් **key එක හුදෙක් revoke/rotate නොකර "safe" යයි විශ්වාස නොකරන්න**.

**නිවැරදි කිරීමේ පිළිවෙළ (පිළිවෙළ අනුව):**
1. **අදම Gemini console එකෙන් key එක rotate/revoke කරන්න** (නව key එක env var `GEMINI_API_KEY` ලෙස හෝ `%LOCALAPPDATA%\HelaEngine\gemini_api_key.txt` හි පමණක් තබන්න).
2. `git add -A && git commit` — staged deletion commit කරන්න (key file එක tree එකෙන් ඉවත් වේ).
3. History clean කිරීම: `git filter-repo --path assets/config/gemini_api_key.txt --invert-paths` (හෝ BFG Repo-Cleaner) → force-push. **උපකාරක team එක සමඟ සම්බන්ධ කරන්න** — එය history එක rewrite කරයි.
4. `.git/lost-found/` හි dangling blob එකේ ද key එක ඇතුළත් විය හැක (පහත 4.2) — එය මකා දැමීම history clean කිරීමේදී ස්වයංක්‍රීයව සිදු වේ නැති නම් අතින් මකන්න.
5. GitHub (හෝ remote) හි cached views/releases හි key අඩංගු විය හැකි තැන් සොයන්න.

### 4.2 🔴 `.git` 2.37 GB — `.git/lost-found/other/` හි 1.61 GB dangling objects
- `.git/lost-found/other/` — **ගොනු 435 ක්, මුළු 1.61 GB**. මෙය `git fsck --lost-found` (හෝ වැරදි reset/rebase එකකින් පසු recover කිරීමට උත්සාහයක්) නිපදවූ අපද්‍රව්‍ය වේ.
- සාමාන්‍ය `.git/objects` යනු **0.70 GB** (1,399 ගොනු) පමණි.
- **අනතුර:** මේ blobs තුළ **API key එක ඇතුළුව ඉවත් කරන ලද assets/binaries** අඩංගු විය හැක. Repo එක share කළ විට මේවා ද පැතිර යයි.
**නිවැරදි කිරීම:**
1. `git fsck --full` ධාවනය කර dangling commits/blobs ලැයිස්තුගත කරන්න; ඒවායේ අගය (history හි ඇතුළත්ද) තහවුරු කරන්න.
2. History purge (4.1, පියවර 3) කිරීමෙන් පසු `git reflog expire --expire=now --all && git gc --prune=now --aggressive`.
3. `lost-found/` ෆෝල්ඩරය backup එකක් ගෙන මකන්න (`git clean` නොවේ — එය working tree එකටයි).
4. Repo එක clone නොකර යළිත් ඇති කරන්න: worst-case scenario එකේ fresh `git init` + තනි squashed commit + assets LFS — යන්නත් විකල්පයකි (අවසන් උපක්‍රමය ලෙස පමණි).

### 4.3 🔴 Assets crisis — 3.46 GB track නොවී, fresh clone එකට engine එක **ක්‍රියා නොකරයි**
**සාක්ෂි:**
- `git ls-files assets` → **45 ගොනු පමණක්** (obj + scenes 10 ක් පමණ)
- Untracked asset payload ≈ **3.46 GB** (`assets/animations` 0.79 GB, `assets/models/{player,polyhaven,weapons}`, `assets/motion`, `assets/audio`, `assets/scripts` …)
- Default startup scene එක `assets/scenes/third_person_starter.hela` — **untracked**
- Log සාක්ෂිය: engine එක startup එකේදී `manny.emm`, Motorica dataset (252 clips), footstep WAVs, weapon OBJs load කරයි — **මේ කිසිවක් repository එකේ නැත**

**අර්ථය:** GitHub/remote එකෙන් clone කළ කවරෙකුට (හෝ Risinduගේ game එකක් වෙනත් PC එකක build කිරීමට) engine එක **startup එකේදීම manny/scene missing errors දක්වයි**.

**තේරීම (තීරණයක් ගත යුතුයි):**
| විකල්පය | වාසිය | අවාසිය |
|---|---|---|
| **Git LFS** (`git lfs track "*.emm" "*.wav" "*.fbx" "*.mp4"`) | සරල, විධිමත්, clone සාමාන්‍ය ලෙස වැඩ | LFS storage/bandwidth quotas; ගොනු >100 MB ට අමතර සැලසුම් |
| **බාහිර asset server/Netlify/වෙබ් drive** | LFS quotas නැත | Versioning අහිමි, sync අපහසු |
| **Release attachments** | සරල | Engine source + assets වෙන් වේ |

**නිර්දේශය:** Git LFS + `.gitattributes` (`*.emm`, `*.wav`, `*.fbx`, `*.mp3`, `*.ogg`, `*.png` ගොනු විශාල ඒවා) මෙන්ම `assets/README.md` (asset download instructions) එකතු කරන්න. `dist/` (3.57 GB) සහ `Builds/` (649 MB) **කෙසේ වෙතත් repo එකට ඇතුළත් නොකරන්න** ✅ (දැන් gitignore හි ඇත, commit කරන්න).

### 4.4 🔴 Tests සහ CI track කර නැත — "CI නැත" යන මතය තවම සත්‍යයි
- `tests/HelaTests.cpp` (676 පේළි) — **untracked**; git history එකේ කොහෙත්ම නැත
- `.github/workflows/ci.yml` — **untracked**
- `README.md` තවමත් "No CI pipeline is checked in." යයි ප්‍රකාශ කරයි — **non-negotiable contradiction**: ගොනුව workspace එකේ ඇත, නමුත් repo එකේ නැත → CI එකක් "පවතින ප්‍රමාණයට" කිසිසේත්ම නැත
- CI එකේ ගැටලු: (a) FetchContent dependencies හැම run එකකම network නොමැතිව බාගන්නා — **caching නැත** (`actions/cache` සමඟ `~/.cache` හෝ `build/_deps` cache කරන්න); (b) `--config Release` single-config Ninja generator එකට අනවශ්‍ය; (c) branch filters `master, main` පමණයි
**නිවැරදි කිරීම:** `tests/`, `.github/`, `.gitignore` වෙනස්කම්, `CMakeLists.txt` — **එක් "build/test/CI foundation" commit එකකින් commit කරන්න**. README හි CI වාක්‍යය යාවත්කාලීන කරන්න.

### 4.5 🔴 274 uncommitted changes — අද විනාශ වුවහොත් **මාස ගණනක වැඩ නැති වේ**
| වර්ගය | ගණන | ප්‍රධාන අන්තර්ගතය |
|---|---|---|
| Modified | 59 | HelaCore refactor, terrain serializer (+602), Gemini env-key, scene files |
| Staged deletions | 126 | `build/` artifacts (121) + `HelaEngine.exe` + key file + `.o/.pdb` — **හොඳ පිරිසිදු කිරීම, නමුත් commit නොවී** |
| Untracked | 89 | `tests/`, `.github/`, `tools/` (19), නව src මොඩියුල (Engine/Input/KeyBindings/MotionMatching/BehaviorTree/Navigation/Canvas/BattleRoyale/Survival…), **assets/animations + audio + branding + motion + scenes ×13** |

**අවදානම් තත්ත්වය:** `git status` එක බලා backup එකක් නැතිව `git clean -fd` හෝ වැරදි `checkout` එකක් කළහොත් සියල්ල නැති වේ. **Backup/Commit අත්‍යවශ්‍ය**.

---

## 5. 🟠 P2 — වැදගත් නමුත් අත්‍යවශ්‍ය නොවන ගැටලු

### 5.1 Terrain persistence — ක්‍රියාවට නැංවී ඇත, නමුත් **කර්තව්‍යය සම්පූර්ණ නොවේ**
**හොඳ දේ:** `.hela` writer එක `HAS_TERRAIN` + `TERRAIN_RES` + `TERRAIN_SIZE` + `TERRAIN_HEIGHTSCALE` + `TERRAIN_HEIGHTS` (space-separated floats, `setprecision(2)`) ලියයි; entities තුළ per-entity terrain component (`HAS_TERRAIN_COMP`/`TC_HEIGHTS`) ද සුරැකේ; reader එක `SetHeightSamples()` හැඳවීමෙන් terrain එක යළි ගොඩනඟයි. `HelaMultiTerrain` test එක pass වේ.
**ඉතිරි දේ:**
1. **Roundtrip test එකක් නැත** — `grep TERRAIN_HEIGHTS tests/HelaTests.cpp` → **0 matches**. මෙම feature එක regression එකකට ගොදුරු විය හැක; `serializer` test එකේ terrain save→load→compare චෙක් එකක් එක් කරන්න.
2. **Precision** — `setprecision(2)` heights (meters, 2 decimal) බොහෝ terrains සඳහා ප්‍රමාණවත්, නමුත් 160×160 m terrain එකක 2 cm resolution ය — සාමාන්‍යයෙන් හරි; කෙසේ වෙතත් **binary serialization** එක (zlib/RLE) වඩා හොඳ (file size ~40–60% අඩු, පූර්ණ precision).
3. **Duplication** — entity terrain components ද heights embed කරයි; විශාල scenes හි `.hela` file විශාල වේ (16,384 floats ≈ 115–130 KB/terrain). Multi-terrain scenes හොදින් scale වෙයිද යන්න මැනිය යුතුය.
4. **Uncommitted** — මෙය commit නොකරේ නම් සියල්ල නැති වේ (4.5).

### 5.2 Code සෞඛ්‍යය — දියුණුවක් ඇත, නමුත් තවම අපහසු මට්ටමේ
| ගොනුව | පේළි | අදහස |
|---|---|---|
| `src/Editor/EditorLayer.cpp` | **5,916** | 9,212 සිට −3,296; panels/gizmos/terrain/AI වෙන් කිරීම තවම අවශ්‍යයි |
| `src/Scene/Scene.cpp` | **4,138** | නව Entity component APIs, undo/redo, play snapshots — තැනින් තැනින් බෙදන්න |
| `src/RHI/D3D12/D3D12Device.cpp` | **2,960** | DX12 opt-in; skeletal character pipeline තවම draw නොකරයි (OpenGL default) |
| `src/main.cpp` | **1,938** | startup wiring + editor/gameplay glue |

සාමාන්‍ය දර්ශක: vendor රහිත **90 ගොනු / ~47,869 පේළි**; `TODO/FIXME/HACK` **0** (හොඳයි); `catch (...)` **22** තැන් — error swallow හෝ silent failure අවදානම; raw `new` 26 vs `delete` 31 (manual memory management ඉතිරිව ඇති බවට සාක්ෂි; arena/RAII දැඩි කිරීම අවශ්‍ය).

### 5.3 Runtime logs වලින් පෙනෙන සැබෑ ගැටලු
`stderr3.txt` / `stdout3.txt` (2026-11 ධාවන):
- `[HELA ANIM ERROR] Player model 'manny.emm' exposes no animation clips; it will be drawn as a static mesh.` — EMM එකේ embedded clips නැත; Motorica MM dataset (252 clips, retarget 89 bones) වෙනම load වුව ද මෙම අනතුරු ඇඟවීම යාවත්කාලීන ලේඛනවල සඳහන් කළ යුතුය.
- `[D3D12 WARNING] Model had no valid geometry: manny.emm, fallback to cube.` — **DX12 backend එක Manny draw කරන්නේ නැත** (README ද පිළිගනී). DX12 opt-in `HELA_FORCE_DX12=1`; skeletal pipeline OpenGL පමණි.
- `[LUA] Started 0 script(s), 0 failed` — default startup එකේ Lua scripts **ක්‍රියාත්මක වන්නේ නැත** (scripts folder එක untracked ද).
- Editor එක `Tab/F10` මඟින් play mode එකෙන් editor එකට මාරු වේ — GPU rendering path එක console එකෙන් තහවුරු කර නැත.

### 5.4 ප්‍රලේඛන/කලා-අවුල්
- `REPORTS.md` තවමත් **"Agni Engine Phase 3"** (2025/අරමුණු) ගැන ය — README දැන් හොඳ වුව ද මෙය ඉවත්/archive කළ යුතුයි.
- Root එකේ **HELA_*.md වාර්තා 8 ක්** (`FULL_REVIEW_SI`, `NEXTGEN_MASTER_PLAN`, `PRODUCTION_GRADE_MASTER_PLAN_SINHALA`, `REVIEW_SI`, `SINHALA_FULL_REPORT_2026-11-02/04`, `USER_MANUAL.pdf` ×2) — `docs/reports/` එකකට ගෙන යා යුතුයි; root එක පිරිසිදු කරන්න.
- `test_hela.cpp`, `test_hela.exe`, `test_hela.pdb`, `test_anim.pdb`, `test_speed.pdb`, `parse_emp.ps1`, `ranlib.bat`, `ar.bat`, `.blocks`, `stdout*.txt`, `stderr*.txt`, `shot*.jpg` — root clutter; `tools/` හෝ `docs/reports/` වෙත ගෙනයන්න.
- `.gitignore` හි **`*.pdb`, `*.log`, `stdout*.txt`, `stderr*.txt`, `.blocks`, `saves/`, `tools/__pycache__/`** තවම නැත — එකතු කරන්න.
- `docs/HELA_ENGINE_SINHALA_USER_MANUAL.pdf` (8.3 MB) — වටිනා ලේඛනයකි; LFS/Release හරහා තබා ගන්න.

### 5.5 `.gitignore` දැන් අඩු සම්පූර්ණය — କିමුත් commit නොවී
`Builds/` + `dist/` + key patterns එකතු වී ඇත ✅ — නමුත් මේ සියල්ල **තවම commit කර නැත**; `.gitignore` නොමැතිව `git add -A` කළහොත් 649 MB (`Builds/`) + 3.57 GB (`dist/`) repo එකට එක් විය හැකිය.

---

## 6. 🟡 P3 — මධ්‍යම/කුඩා ගැටලු

1. **CI ගුණත්වය** — caching නැත; `--config Release` අනවශ්‍ය; `master, main` පමණ triggers; secrets (`GEMINI_API_KEY`) නොමැති නම් AI steps skip විය යුතුයි; artifact upload (HelaTests.exe) සලකා බලන්න.
2. **Windows-only** — `wininet`, `ws2_32`, `d3d12`, `-mwindows`; Linux/macOS නැත (README පිළිගනී).
3. **Geofencing/බාහිර සේවා යැපීම** — Gemini API (key නැති නම් AI disabled), Poly Haven API (runtime fetch) — offline mode සඳහා local fallback හොඳයි යැයි පෙනේ, නමුත් docs වල සඳහන් කරන්න.
4. **Nanite / Hardware Ray Tracing** — README පැහැදිලි කරන පරිදි මේවා හුදෙක් GI/SSR සැකසුම් nudge කරන "quality flags" ය; virtualized geometry හෝ HW-RT pipeline නොවේ. Editor UI එකේ මේឈ្មោះ භාවිතා කිරීම පරිශීලකයාට වැරදි අපේක්ෂා ඇති කරයි — UI labels "GI Quality / SSR Quality" ලෙස වෙනස් කරන්න.
5. **`REPORTS.md` සහ පැරණි `.md` files** — remove/archive (5.4).
6. **`dist/~HelaEngine_Setup_v0.4.0.DDF`** — Inno Setup තාවකාලික ගොනුවක් ඇත (setup අසාර්ථක/අවලංගු) — මකන්න; `dist/` track නොකරන්න.
7. **සංසද/ගොනු නම් කිරීම** — `Hela_PolyHaven_TechDemo.mp4` (Git LFS/ Release), `HELA_ENGINE_*.md` duplicates.
8. **Scene serialization** — plain-text format (පෙනෙන ආකාරයට `# HELA Engine Scene File v2.0`); versioned ✅ + atomic ✅; නමුත් compression/binary option වෙළඳාමක් ලෙස සලකා බලන්න. `empty_sandbox.hela` +94 lines වැනි noise diffs අවම කිරීමට serializer "canonical output" තහවුරු කරන්න (stable ordering, EOL normalization) — CRLF/LF noise (`git diff` අනතුරු ඇඟවීම්) පවා මෙයට සම්බන්ධයි.
9. **`git diff` CRLF අනතුරු** — සියලුම source ගොනු "LF will be replaced by CRLF" warnings දක්වයි; `.gitattributes` (`* text=auto eol=lf` හෝ `eol=crlf` one policy) එකතු කර line-ending churn නවත්තන්න.
10. **`assets/scenes/gemini_world_*.hela` (7 ක්)** — AI-generated; commit කරන්න ද, ඉවත් කරන්න ද යන්න තීරණය කරන්න; demo quality එකෙන් සත්‍යාපනය කරන්න.

---

## 7. නිර්දේශිත ක්‍රියා පිළිවෙළ (priority order)

| # | කාර්යය | ප්‍රමුඛතාව | ඇස්තමේන්තුව | බලපෑම |
|---|---|---|---|---|
| 1 | **Gemini key rotate/revoke + `git filter-repo`/BFG purge + force-push** | **P0 (අදම)** | පැයක් | ආරක්ෂාව |
| 2 | **`git add -A && commit`** — HelaCore refactor + terrain + gitignore + tests + CI + scenes + new modules (එක් commit හෝ logically split 3–4 commits) | **P1 (අදම)** | 1–2 පැය | වැඩ අහිමි වීම නැවතීම |
| 3 | **`.git/lost-found/` backup → delete; `git gc --prune=now`** | P1 | මිනිත්තු 30 | `.git` ~1.6 GB පමණ අඩු වේ |
| 4 | **Asset උපාය තීරණය** — Git LFS හෝ බාහිර asset server; `.gitattributes`; `assets/README.md` | **P1** | දින 1–2 | clone/setup සාර්ථකත්වය |
| 5 | **`*.pdb`, `stdout*.txt`, `stderr*.txt`, `.blocks`, `saves/` gitignore හි එක් කරන්න; `.gitattributes`** | P1 | මිනිත්තු 15 | noise/size |
| 6 | **Terrain roundtrip unit test** (serializer test එකේ heights save→load→compare) | P2 | පැය 2–3 | ගුණත්වය |
| 7 | **CI commit + cache deps** (`actions/cache` for `build/_deps` හෝ prebuilt deps tarball); README "CI" වාක්‍යය යාවත්කාලීන කරන්න | P2 | දින 1 | ගුණත්වය |
| 8 | **README updates** — CI ඇති බව, terrain persistence ඇති බව, DX12 skeletal නැත යන facts; "Current limitations" යාවත්කාලීන කරන්න | P2 | පැය 1 | විශ්වාසය |
| 9 | **Root පිරිසිදු කිරීම** — reports → `docs/reports/`; `REPORTS.md` remove; `test_hela.*`, PDBs, logs මැකීම/Move කිරීම | P2 | පැය 1 | නඩත්තුව |
| 10 | **EditorLayer.cpp → `src/Editor/panels/`, `src/Editor/tools/`** | P3 | දින 3–5 | නඩත්තුව |
| 11 | **`dist/` සහ `Builds/` පිටතට ගෙන** release process එක විධිමත් කරන්න | P3 | පැය 2 | repo සෞඛ්‍යය |
| 12 | **ප්‍රතිඵල පරීක්ෂා** — Risinduගේ PC එකෙන් වෙනත් PC එකකට clone→build→run smoke test; installer (`installer/HelaEngineSetup.iss`) නැවත build කරන්න | P2 | දින 1 | භාවිතය |

---

## 8. ශ්‍රේණිගත කිරීම (අද)

| කාණ්ඩය | ශ්‍රේණිය | හේතුව |
|---|---|---|
| තාක්ෂණික අදහස් හා architecture | **B+** | Arena, RHI abstraction, Jolt, PBR, generation-safe handles, versioned atomic serializer |
| Rendering / physics ගුණාත්මකභාවය | **A−** | Cook-Torrance, PCSS, ACES, SSAO/SSR, Jolt CharacterVirtual; DX12 skeletal හිඩැස හැර |
| Build system | **B+** | HelaCore refactor ✅, Release default ✅, Lua FetchContent ✅; clean-build network යැපීම අඩු විය යුතු |
| ආරක්ෂාව | **D+** | Code-side key handling ✅ නමුත් **key තවමත් HEAD/history එකේ** — critical open issue |
| Thread-safety | **B** | Managed AsyncDispatcher + main-thread dispatch; තවමත් සම්පූර්ණ audit නැත |
| දත්ත ස්ථාවරත්වය | **B** | Atomic scene save ✅; Lua budget ✅; namespaced saves ✅; **terrain persistence ✅ (commit නොවී)**; roundtrip test නැත |
| පරීක්ෂණ | **B−** | 10/10 සාර්ථක ✅ නමුත් **tests untracked/කොමිට් නොවී**; rendering/editor/terrain persistence ආවරණය නැත |
| නඩත්තු කළ හැකියාව | **C+** | EditorLayer තවම 5,916; Scene.cpp 4,138; vendor රහිත ~48k පේළි |
| ලේඛන නිරවද්‍යතාව | **B** | README අවංක ✅; CI claim stale ❌; REPORTS.md පැරණි ❌ |
| **Repository සෞඛ්‍යය** | **D** | `.git` 2.37 GB (lost-found 1.61 GB); 3.46 GB assets untracked; 274 uncommitted; LFS නැත |
| **සමස්ත** | **B−** | 2026-11-04 හි "B" සිට — කේතය ඉහළට, repo බරපතල ලෙස කඩාවැටී ඇත |

> **අර්ථ නිරූපණය:** Risinduගේ code එකේ ප්‍රගතිය සැබෑ ය. නමුත් **git/repository මෙහෙයුම් අසාර්ථක වුනහොත්** (lost-found 1.6 GB, assets untracked, tests uncommitted) — යම් දිනෙක disk failure එකකින් හෝ වැරදි command එකකින් **සියලුම වැඩ අහිමි විය හැක**. මෙය දැන් වඩාත්ම අවදානම් කාරණයයි; එන්ජින් එකේ technical quality එක අද repository එකේ ආරක්ෂාවට වඩා **ඉහළ** ය.

---

## 9. මෙම වාර්තාවේ සීමා

**සත්‍ය ලෙස ධාවනය/මිනුම් කළ දේ:**
- `ctest --test-dir build` → **10/10 (0.47 s)** (2026-11-05)
- Build freshness: `libHelaCore.a` / `HelaEngine.exe` / `HelaTests.exe` → 2026-11-05 12:41
- `git status --porcelain` (274), `git diff --stat` (+15,874/−2,230), `git ls-files` (assets 45, tests 0, .github 0)
- `.git`, `assets/`, `dist/`, `Builds/`, `build/` ප්‍රමාණ මිනුම්; `lost-found` විශ්ලේෂණය (435 ගොනු / 1.61 GB)
- grep සත්‍යාපනය: `TERRAIN_HEIGHTS` (serializer ✅ / tests ❌), `catch(...)` (22), `TODO` (0)

**ධාවනය නොකළ දේ:**
- Clean rebuild from scratch (`cmake -B build-fresh`)
- `HelaEngine.exe` GUI ධාවනය — terrain save/load, editor UI, Poly Haven downloads
- installer (`installer/HelaEngineSetup.iss`) rebuild
- Performance benchmark (FPS/frame time); GPU compatibility
- History purge පරීක්ෂාව (`git filter-repo` dry-run)

එබැවින් runtime stability, GPU compatibility, installer integrity ගැන මෙය අවසාන සහතිකයක් නොවේ.

---

## 10. උපග්‍රන්තය — සත්‍යාපිත කරුණු

**Staged deletion (key සමඟ):** `git status --porcelain` → `D  HelaEngine.exe`, `D  assets/config/gemini_api_key.txt`, `D  src/Core/MemoryArena.o`, `D  test_hela.exe`, `D  test_hela.pdb` + `build/` ×121 — **සියල්ල හොඳ පිරිසිදු කිරීමකි, නමුත් commit කර නැත.**

**HEAD හි key blob:** `git rev-list --objects HEAD` → `d735baf5f7b1ed9bd56fd944ea5d6c9901929109 assets/config/gemini_api_key.txt`

**නව (තවමත් untracked) මොඩියුල:** `src/Core/{Engine,Input,KeyBindings}.*`, `src/Animation/MotionMatching.*`, `src/AI/{BehaviorTree,Navigation}.*`, `src/Asset/MaterialAsset.*`, `src/UI/Canvas.*`, `src/Combat/{BattleRoyaleSystem,SurvivalSystem}.*`, `src/Editor/IconsFontAwesome5.h`, `src/Gameplay/`, `src/Scripting/` (module parts)

**Root .md ගොනු (P2 පිරිසිදු කිරීමට):** REPORTS.md (Agni Phase 3 — පැරණි), HELA_ENGINE_FULL_REVIEW_SI.md, HELA_ENGINE_NEXTGEN_MASTER_PLAN.md, HELA_ENGINE_PRODUCTION_GRADE_MASTER_PLAN_SINHALA.md, HELA_ENGINE_REVIEW_SI.md, HELA_ENGINE_SINHALA_FULL_REPORT_2026-11-02.md, HELA_ENGINE_SINHALA_FULL_REPORT_2026-11-04.md, මෙම ගොනුව (2026-11-05)

**`dist/` හි `~HelaEngine_Setup_v0.4.0.DDF`** — Inno Setup temporary remnant; setup build එක අතරමඟ අවලංගු වී ඇත යන්නට සාක්ෂි; `dist/` track නොකරන්න.

**පෙර වාර්තා:** `HELA_ENGINE_SINHALA_FULL_REPORT_2026-11-02.md`, `HELA_ENGINE_SINHALA_FULL_REPORT_2026-11-04.md`

---

*මෙම වාර්තාව `0634a52` HEAD එකේ source එක, 2026-11-05 දින ධාවනය කළ පරීක්ෂණ (10/10) සහ filesystem මිනුම් මත පදනම් විය. කිසිදු API key අගයක් මෙම ගොනුවේ අඩංගු නොවේ. Working tree එකේ uncommitted වෙනස්කම් මත පදනම් බැවින්, අද ඇති වෙනස්කම් පිළිබඳ සඳහන් සියල්ල "commit නොවී ඇත" යන තත්ත්වය සමඟ කියවිය යුතුය.*
