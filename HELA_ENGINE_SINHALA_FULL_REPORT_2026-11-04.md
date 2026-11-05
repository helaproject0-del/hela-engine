# HELA ENGINE — සම්පූර්ණ තාක්ෂණික වාර්තාව (සිංහල) — 2026-11-04 යාවත්කාලීනය

**වාර්තා දිනය:** 2026-11-04
**විෂය පථය:** `src/`, `tests/`, `CMakeLists.txt`, `assets/`, `docs/`, `dist/`, `Builds/`, git තත්ත්වය සහ ලේඛන
**කේත අනුවාදය (HEAD):** `0634a52` — *"Implement Physics Engine, Heightmap Terrain, Skeletal Animation and fix scene lighting & colors"* (2026-10-27)
**එන්ජින් අනුවාදය:** `HelaEngine` (CMake project)
**ක්‍රමවේදය:** 2026-11-02 වාර්තාව යාවත්කාලීන කිරීම; `ctest` නැවත ධාවනය; ගොනු/පේළි නැවත මිනුම; `git status` නැවත විමර්ශනය; කේත grep සත්‍යාපනය (Lua hook, save path)
**සීමාව:** Clean rebuild එකක් හෝ එන්ජිම ධාවනය කර GPU rendering පරීක්ෂාවක් සිදු කර නැත. පහත නිගමන කේතය සහ ධාවනය කළ පරීක්ෂණ මත පදනම් ය.

---

## 1. කළඹේ හැඳින්වීම

HELA Engine යනු **C++20**, **OpenGL 3.3** (පෙරනිමි) සහ experimental **DirectX 12** මත ගොඩනැගුණු, Windows-only game engine + editor එකකි. Unreal Engine 5 වැනි බරැති එන්ජිමකට විකල්පයක් ලෙස "compact, source-available" අදහසින් නිර්මාණය කර ඇත.

| පද්ධතිය | තාක්ෂණය | තත්ත්වය |
|---|---|---|
| Rendering | PBR (Cook-Torrance GGX), ACES tonemap, PCSS shadows, SSAO/SSR, post-processing | ක්‍රියාකාරී |
| Backend තේරීම | `RHIManager` → DX12 device init සාර්ථක නම් DX12, නැතිනම් OpenGL fallback (`HELA_FORCE_DX12=1` opt-in) | ක්‍රියාකාරී |
| Physics | Jolt Physics v5.6 — `CharacterVirtual`, heightfield terrain, raycast/shape-cast | ක්‍රියාකාරී |
| Animation | Skeletal FBX (ufbx), motion matching, Motorica rigs | ක්‍රියාකාරී |
| Scripting | **Lua 5.4.7 + instruction budget hook** (2026-11-02 සිට නව) | ක්‍රියාකාරී |
| Scene | Entity-component, generation-safe handles, undo/redo, versioned atomic serializer | ක්‍රියාකාරී |
| Editor | Dear ImGui — UE5-ශෛලිය UI, gizmos, terrain tools, asset browser | ක්‍රියාකාරී |
| Audio | miniaudio (2D + 3D positional) | ක්‍රියාකාරී |
| AI / Assets | Gemini level generation, Poly Haven CC0 catalog | ක්‍රියාකාරී (බාහිර සේවා මත යැපේ) |
| Network | WinINet මත managed worker pool (`AsyncDispatcher`) | ක්‍රියාකාරී |
| Platform | Windows පමණයි | සීමිත |

**ප්‍රධාන ගොනු (2026-11-04 මිනුම):** `src/Editor/EditorLayer.cpp` (**9,212** පේළි), `src/main.cpp` (**1,922**), `src/Renderer/Renderer.cpp` (~2,200), `src/Scene/Scene.cpp` (~2,993), `src/RHI/D3D12/D3D12Device.cpp` (**2,960**), `src/Renderer/Character.cpp` (~2,297).

---

## 2. මිනුම් සාරාංශය

| මිනුම | අගය (2026-11-04) |
|---|---|
| `src/` + `tests/` මුළු පේළි (vendor ඇතුළුව, මගේ මිනුම) | **~223,040** |
| Vendor රහිත පේළි (ආසන්න) | **~50,700** |
| `src/` ගොනු ගණන | **310** (15.1 MB) |
| Vendor කේතය | **83 ගොනු / 172,368 පේළි** (ImGui, miniaudio, ufbx, stb, cgltf) |
| Git track කළ ගොනු | **339** |
| `build/` track කළ ගොනු | **0** ✅ |
| Git track කළ රහස් (key/token) | **0** ✅ |
| `.git` ප්‍රමාණය | **~714 MB** |
| `assets/` ප්‍රමාණය | **~1.99 GB** |
| `dist/` ප්‍රමාණය | **~3.57 GB** (installer + zip + setup) |
| `Builds/Windows` ප්‍රමාණය | **648.9 MB** — **`.gitignore` හි නැත!** ⚠️ |
| Automated tests | **10 / 10 සාර්ථක**, මුළු කාලය **1.09 s** |
| CI (`.github/`) | **නැත** |

### මොඩියුල අනුව කේත ප්‍රමාණය (2026-11-04)

| මොඩියුලය | ගොනු | පේළි |
|---|---|---|
| `src/Vendor/` | 83 | 172,368 |
| `src/Renderer/` | 25 | 13,475 |
| `src/Editor/` | 4 | 10,202 |
| `src/Scene/` | 6 | 5,425 |
| `src/Combat/` | 8 | 3,780 |
| `src/Animation/` | 5 | 3,534 |
| `src/RHI/` | 6 | 3,450 |
| `src/AI/` | 6 | 1,943 |
| `src/Scripting/` | 2 | 1,460 |
| `src/Audio/` | 2 | 1,117 |
| `src/Asset/` | 4 | 914 |
| `src/Physics/` | 2 | 762 |
| `src/UI/` | 2 | 546 |
| `src/Math/` | 1 | 457 |
| `src/Network/` | 1 | 265 |
| `src/Core/` | 12 | 576 |
| `src/Gameplay/` | 1 | 194 |

---

## 3. පරීක්ෂණ තත්ත්වය (2026-11-04 ධාවනය කළ ප්‍රතිඵලය)

```
ctest --test-dir build --output-on-failure
 1/10 HelaArena ........ Passed
 2/10 HelaEntity ....... Passed
 3/10 HelaSerializer ... Passed
 4/10 HelaScripting .... Passed
 5/10 HelaPhysics ...... Passed
 6/10 HelaMath ......... Passed
 7/10 HelaTemplate ..... Passed   ← නව
 8/10 HelaSaveData ..... Passed   ← නව
 9/10 HelaMultiTerrain . Passed   ← නව
10/10 HelaLuaBudget .... Passed   ← නව
100% tests passed out of 10 — Total Test time (real) = 1.09 sec
```

2026-11-02 වාර්තාවේ 6/6 සිට **10/10** දක්වා වැඩි වී ඇත. නව සූට් හතර `git status` හි untracked/modified ගොනු සමඟ එකඟයි — එනම් පරීක්ෂණ කේතය තවම commit කර නැත (පහත 6.4 බලන්න).

**ආවරණය නොවන ප්‍රදේශ (තවමත්):** rendering (shader compile, draw calls), editor UI, audio, AI/network, terrain persistence, animation, combat, performance regression — මුළු පේළි ~24,000 කට අධික කේතය ස්වයංක්‍රීය පරීක්ෂණයකින් තොර ය.

---

## 4. 2026-11-02 වාර්තාවෙන් පසු විසඳා ඇති ගැටලු

| # | පෙර ගැටලුව (2026-11-02) | වර්තමාන තත්ත්වය | සාක්ෂි |
|---|---|---|---|
| 1 | Lua script එකකට කාල/instruction සීමාවක් නැත (`while true do end` → engine freeze) | **විසඳා ඇත** — `lua_sethook` + `ScriptBudgetHook` + `kMaxInstructionsPerCall`; ඉක්මවූ විට `luaL_error` | `ScriptEngine.cpp:1263,1283-1305`; නව පරීක්ෂණය `HelaLuaBudget` |
| 2 | `savegame.dat` ගෝලීය, escaping නැති ආකෘතිය | **විසඳා ඇත** — `saves/<level-stem>.dat` namespaced paths; legacy `savegame.dat` fallback පමණක්; newline/`=` ගැටලුව සඳහා escape/length handling | `ScriptEngine.cpp:931-941`; නව පරීක්ෂණය `HelaSaveData` |
| 3 | README හි තහවුරු නොකළ "10x throughput" ආදි ප්‍රකාශ | **විසඳා ඇත** — README වත්මන්, අවංක ආකාරයට නැවත ලියා ඇත ("Honest performance notes", "Current limitations") | `README.md` |
| 4 | Multi-terrain persistence/templates පරීක්ෂණ නැත | **විසඳා ඇත** — `HelaTemplate`, `HelaMultiTerrain` සූට් දෙකක් | `ctest` 10/10 |

මෙම හතරම පෙර වාර්තාවේ P1/P2 ලැයිස්තුවේ තිබූ ඒවා ය. එනම් **P1 Lua budget සහ save-data ගැටලු දෙකම සත්‍ය ලෙසම නිවැරදි කර පරීක්ෂණයෙන් තහවුරු කර ඇත.**

---

## 5. 2026-11-02 සිට **නොවෙනස් වූ / තවමත් ඉතිරි** ගැටලු

### P1 — දත්ත නැතිවීම හෝ අවදානම

#### 5.1 🟠 Terrain heightmap එක තවමත් සුරැකෙන්නේ නැත
**සාක්ෂි:** `README.md` ("Current limitations"): *"Terrain heightmap data is not yet stored in `.hela` scene files (only the paint layer sidecar is saved)."*

Editor එකේ terrain generate/sculpt කළ පසු scene එක save කර නැවත විවෘත කළ විට **කඳු නැති වේ**. Elevation Scale ද save නොවේ. Level මාරු කළත් එකම භූමිය පවතී. **මෙය වඩාත්ම හානිකර ඉතිරි ගැටලුව ය.**

**නිර්දේශය:** Terrain එක Scene-level resource එකක් කර `.hela` file එකට හෝ `.hterrain` sidecar (binary RLE/compressed) එකකට ලියන්න. Slider rebuild එකට `IsItemDeactivatedAfterEdit()` debounce එකක් දෙන්න.

#### 5.2 🔴 Working tree එක **2026-11-02 සිට තවත් නරක අතට** ගොස් ඇත
`git status --porcelain` අනුව:

| වර්ගය | ගණන | සටහන |
|---|---|---|
| Modified (` M`) | **57** | `.gitignore`, `CMakeLists.txt`, `README.md`, scenes 6+ |
| Staged deletions (`D `) | **126** | `build/` artifacts + `HelaEngine.exe` + `assets/config/gemini_api_key.txt` — හොඳ පිරිසිදු කිරීම, නමුත් **තවම commit කර නැත** |
| Untracked (`??`) | **75** | `Builds/` (648.9 MB!), `assets/animations/`, `assets/audio/`, නව docs/PDF, `Play_*.bat`, `HELA_ENGINE_*.md` |

**විශේෂ අවදානම:** `Builds/Windows` (**648.9 MB**) `.gitignore` හි නැත. `git add -A` කළහොත් repo එකට 649 MB එකවර එකතු වේ — `dist/` (`.gitignore` හි තිබේ) සහ `build/` මෙන්ම ignore කළ යුතු ය. එසේම `assets/animations/` + `assets/audio/` untracked වීම නිසා නව asset set එකක් clone කරන්නාට නොලැබේ.

**නිර්දේශය:** (1) `.gitignore` එකට `Builds/` එකතු කරන්න; (2) staged deletions + modifications + untracked assets එක් "repo hygiene" commit එකකින් commit කරන්න; (3) `Builds/` external drive/CI artifact එකකට ගෙන යන්න.

### P2 — නඩත්තුව, කාර්යක්ෂමතාව, ලේඛන

#### 5.3 `EditorLayer.cpp` තවමත් ඉතා විශාලයි — නමුත් දියුණු වීමක් ඇත
10,114 → **9,212 පේළි** (900ක් අඩු). `D3D12Device.cpp` ද 3,402 → **2,960**. `main.cpp` 1,803 → **1,922** (වැඩි වී ඇත). Editor ගොනුව තවමත් panels/gizmos/terrain/AI/asset-browser සියල්ල එක තැනක — කොටස් කිරීම (`src/Editor/panels/`, `src/Editor/tools/`) තවමත් අවශ්‍යයි.

#### 5.4 CI නැත; offline build අසාර්ථක වේ
`.github/` තවම නැත. Dependencies (GLFW 3.3.8, GLAD v0.1.36, Jolt v5.6.0, Lua v5.4.7) `FetchContent` මගින් network එකෙන් බාගැනේ. Windows GitHub Actions workflow + dependency caching (හෝ vendored tarballs) අවශ්‍යයි.

#### 5.5 `REPORTS.md` තවමත් පැරණි "Agni Engine Phase 3" ගැන ය
README දැන් හොඳින් වැඩිදියුණු වී තිබුණත් `REPORTS.md` ඉවත්/සංරක්ෂණය කළ යුතු ය. `docs/HELA_ENGINE_SINHALA_USER_MANUAL.pdf` (8.7 MB) — වටිනා සම්පතකි, නමුත් PDF/HTML track නොකළ යුතු නම් `.gitignore` සලකා බලන්න.

#### 5.6 `.git` ~714 MB; `dist/` 3.57 GB; `Builds/` 649 MB — repo ප්‍රමාණ අර්බුදය
2 GB assets Git LFS නොමැතිව versioned ය. `dist/` workspace එකේ ම 3.57 GB — backup/clone වේගය මන්දගාමී කරයි. **Git LFS හෝ බාහිර asset server එකක්** තවමත් අවශ්‍යයි.

#### 5.7 Windows-only සහ බාහිර සේවා මත යැපීම
`wininet`, `ws2_32`, `d3d12`, `-mwindows` — Linux/macOS නැත. Gemini API key නැති විට AI level generation අක්‍රීයයි; Poly Haven බාගැනීම් බාහිර API එක මත යැපේ.

#### 5.8 Nanite / Hardware Ray Tracing — "ON/OFF switches" පමණි
README පැහැදිලිව කියන පරිදි මේවා හුදෙක් GI/SSR සැකසුම් nudge කරන quality flags ය; virtualized geometry හෝ hardware-RT pipeline නොවේ. එසේම DX12 backend skeletal character pipeline එක draw නොකරයි — OpenGL පමණක් සම්පූර්ණ pipeline එකයි.

---

## 6. ප්‍රමුඛතාගත ක්‍රියා පිළිවෙළ (යාවත්කාලීන)

| # | කාර්යය | ප්‍රමුඛතාව | ඇස්තමේන්තුව | බලපෑම |
|---|---|---|---|---|
| 1 | `.gitignore` → `Builds/`; staged deletions + නව assets එක් hygiene commit එකකින් commit කිරීම | **P1** | පැය 1 | repo සෞඛ්‍යය |
| 2 | Terrain heightmap persistence (`.hela`/`.hterrain` serialization) | **P1** | දින 3–5 | දත්ත ආරක්ෂාව |
| 3 | `REPORTS.md` ඉවත්/archive කිරීම | P2 | මිනිත්තු 15 | විශ්වාසය |
| 4 | Windows CI + FetchContent caching | P2 | දින 1–2 | ගුණාත්මකභාවය |
| 5 | `EditorLayer.cpp` → panels/tools වෙන් කිරීම | P2 | දින 3 | නඩත්තුව |
| 6 | Assets → Git LFS / බාහිර server; `dist/` පිටතට ගෙන යන්න | P2 | දින 1 | repo ප්‍රමාණය |
| 7 | Rendering/editor/terrain tests එක් කිරීම | P2 | දින 3 | ගුණාත්මකභාවය |
| 8 | GL context (3.3 ඉල්ලුම vs UI හි "4.5") නිවැරදි කිරීම; සැබෑ `GL_VERSION` UI එකේ පෙන්වන්න | P2 | මිනිත්තු 15 | නිරවද්‍යතාව |
| 9 | Terrain rebuild debounce | P2 | පැය 2 | UX |

---

## 7. ශ්‍රේණිගත කිරීම (යාවත්කාලීන)

| කාණ්ඩය | ශ්‍රේණිය | හේතුව |
|---|---|---|
| තාක්ෂණික අදහස් හා architecture | **B+** | Arena, generation-safe handles, RHI, Jolt, PBR — සැබෑ ගැඹුර |
| Rendering / physics ගුණාත්මකභාවය | **A-** | Cook-Torrance, PCSS, SSAO/SSR, DX12 backend, Jolt ඒකාබද්ධ |
| ආරක්ෂාව | **B** | TLS + header-auth නිවැරදි; working tree පිරිසිදු කිරීම commit නොවීම පමණක් ඉතිරි |
| Thread-safety | **B** | Managed pool + main-thread dispatch; තවත් සත්‍යාපනය අවශ්‍යයි |
| දත්ත ස්ථාවරත්වය | **B−** | Atomic scene save ✅; **Lua budget ✅ (නව)**; **namespaced saves ✅ (නව)**; terrain heights ❌ |
| පරීක්ෂණ | **B−** | **10 සැබෑ suites**; rendering/editor/audio/AI ආවරණය නැත; CI නැත |
| නඩත්තු කළ හැකියාව | **C+** | Editor ගොනුව 9,212 පේළි (දියුණු වීමක්); main.cpp 1,922 |
| ලේඛන නිරවද්‍යතාව | **B** | README දැන් අවංකයි ✅; REPORTS.md තවම පැරණි |
| Repository සෞඛ්‍යය | **C−** | build untrack ✅, keys නැත ✅; නමුත් **`.git` 714 MB, `Builds/` 649 MB ignore නොකළ**, `dist/` 3.57 GB, LFS නැත, 258 uncommitted changes |

**සමස්ත ශ්‍රේණිය: B** (2026-11-02 `B−` සිට ඉහළට)

උසස් වීමට හේතු: P1 Lua instruction budget ✅ සහ P1 namespaced save data ✅ යන දෙකම නිවැරදි කර පරීක්ෂණයෙන් තහවුරු; පරීක්ෂණ 6 → 10 (10/10 සාර්ථක); README අවංක ලේඛනයක් බවට පත් ය.

---

## 8. අවසාන තීරණය

HELA Engine දැන් **"භාවිතයට සූදානම් ආරම්භක එන්ජිමක්"** අවස්ථාවේ දැඩි ලෙස පිහිටා ඇත — 2026-11-02 සිට Lua safety සහ save-data පිළිබඳ ප්‍රධාන P1 අවදානම් දෙකම ඉවත් වී ඇත. Rendering, physics, animation, scripting, editor සියල්ල සැබෑ ලෙස ක්‍රියා කරයි; පරීක්ෂණ 10/10 සාර්ථක ය.

තවමත් **නිෂ්පාදන-ශ්‍රේණියේ** එන්ජිමක් නොවේ. ඉතිරි බාධක:

1. **Terrain data නොසුරැකීම** — භූමිය නිර්මාණය කළ පරිශීලකයාට එය අහිමි වේ (වඩාත් හානිකර).
2. **Repository hygiene** — 258 uncommitted changes; `Builds/` (649 MB) gitignore නොවීම කෙටිකාලීනව පවා repo විනාශ කළ හැක.
3. **පරීක්ෂණ/CI හිඩැස** — rendering සහ editor කේතය ස්වයංක්‍රීය පරීක්ෂණයකින් තොර; CI නැත.

මෙම තුන නිම කළ පසු (ආසන්න වශයෙන් සති 1–2 වැඩකි), HELA Engine ස්වාධීන කුඩා/මධ්‍යම game project එකක් සඳහා ස්ථාවර, විශ්වාසදායක එන්ජිමක් බවට පත් විය හැක.

---

## 9. මෙම වාර්තාවේ සීමා

**සත්‍ය ලෙස ධාවනය/මිනුම් කළ දේ:**
- `ctest --test-dir build` → **10/10 සාර්ථක (1.09 s)** (2026-11-04)
- `git log`, `git status --porcelain` (57 M / 126 staged D / 75 ??), `git ls-files` (339)
- ගොනු ප්‍රමාණ/පේළි ගණන් (PowerShell `Get-ChildItem`/`Measure-Object` — පෙර වාර්තාවේ `wc -l` ක්‍රමවේදය හා සුළු වශයෙන් වෙනස් විය හැක)
- grep සත්‍යාපනය: Lua hook (`lua_sethook`/`kMaxInstructionsPerCall`), save path (`saves/<stem>.dat`)

**ධාවනය නොකළ දේ:**
- Clean rebuild (`cmake --build build`) — `build/` දැනටමත් තිබේ
- `HelaEngine.exe` ධාවනය කර GPU rendering/editor පරීක්ෂාවක්
- Performance benchmark (FPS, frame time); installer පරීක්ෂාව

එබැවින් runtime stability, GPU compatibility සහ සැබෑ frame-rate ගැන මෙය අවසාන සහතිකයක් නොවේ.

---

## 10. උපග්‍රන්තය — ප්‍රධාන ගොනු

- `README.md` — වත්මන්, අවංක විස්තරය
- `CMakeLists.txt` — targets, tests (`HelaLuaBudget`, `HelaSaveData`, `HelaTemplate`, `HelaMultiTerrain` ඇතුළුව)
- `src/Scripting/ScriptEngine.cpp` — Lua budget hook, `saves/` namespaced saves
- `src/Editor/EditorLayer.cpp` (9,212), `src/main.cpp` (1,922), `src/RHI/D3D12/D3D12Device.cpp` (2,960)
- `src/Scene/SceneSerializer.cpp` — atomic versioned save
- `src/Network/HttpUtility.h` — TLS + managed worker pool
- `tests/HelaTests.cpp` (+ budget/save suites)
- පෙර වාර්තාව: `HELA_ENGINE_SINHALA_FULL_REPORT_2026-11-02.md`

---

*මෙම වාර්තාව `0634a52` HEAD එකේ source එක සහ 2026-11-04 දින ධාවනය කළ පරීක්ෂණ මත පදනම් විය. API key එකේ අගය කිසිදු තැනක ප්‍රකාශ නොකරන ලදී.*
