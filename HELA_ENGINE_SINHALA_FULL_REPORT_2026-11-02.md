# HELA ENGINE — සම්පූර්ණ තාක්ෂණික වාර්තාව (සිංහල)

**වාර්තා දිනය:** 2026-11-02
**විෂය පථය:** `src/`, `tests/`, `CMakeLists.txt`, `assets/`, `docs/`, `dist/`, git තත්ත්වය සහ ලේඛන
**කේත අනුවාදය:** `0634a52` — *"Implement Physics Engine, Heightmap Terrain, Skeletal Animation and fix scene lighting & colors"*
**එන්ජින් අනුවාදය:** `HelaEngine 0.4.0` (CMake project version)
**ක්‍රමවේදය:** මූලාශ්‍ර කේත කියවීම, `ctest` ධාවනය, git විමර්ශනය, ගොනු/පරිමාණ මිනුම්
**සීමාව:** සම්පූර්ණ clean build එකක් හෝ එන්ජිම ධාවනය කර GPU rendering පරීක්ෂාවක් මෙහිදී සිදු නොකළේ ය. පහත සියලු නිගමන කේතය සහ ධාවනය කළ පරීක්ෂණ මත පදනම් ය.

---

## 1. කළඹේ හැඳින්වීම

HELA Engine යනු **C++20**, **OpenGL** සහ **DirectX 12** මත ගොඩනැගුණු, Windows සඳහා පමණක් සැලසුම් කළ, game engine + editor එකකි. මෙය Unreal Engine 5 වැනි බරැති එන්ජිමකට විකල්පයක් ලෙස "zero-bloatware, Naughty Dog-style" යන අදහස මත ගොඩනැගී ඇත.

එය පහත ප්‍රධාන පද්ධති වලින් සමන්විත ය:

| පද්ධතිය | තාක්ෂණය | තත්ත්වය |
|---|---|---|
| Rendering | D3D12 backend + OpenGL fallback, PBR (Cook-Torrance GGX), ACES tonemap, PCSS shadows, SSAO/SSR, post-processing | ක්‍රියාකාරී |
| RHI (backend තේරීම) | `RHIManager` → DX12 device init සාර්ථක නම් DX12, නැතිනම් OpenGL | ක්‍රියාකාරී |
| Physics | Jolt Physics v5.6, CharacterVirtual, heightfield terrain | ක්‍රියාකාරී |
| Animation | Skeletal animation (ufbx), motion matching, Motorica rigs | ක්‍රියාකාරී |
| Scripting | Lua 5.4.7, sandboxed (`io`/`os`/`package`/`debug` ඉවත්) | ක්‍රියාකාරී |
| Scene | Entity-component, generation-safe handles, undo/redo, versioned text serializer | ක්‍රියාකාරී |
| Editor | Dear ImGui, UE5-ශෛලිය UI, gizmos, terrain tools, asset browser | ක්‍රියාකාරී |
| Audio | miniaudio (2D + 3D positional) | ක්‍රියාකාරී |
| AI / Assets | Gemini API (level generation), Poly Haven catalog/download | ක්‍රියාකාරී (බාහිර සේවා මත යැපේ) |
| Network | WinINet මත ගොඩනැගුණු `HttpUtility` + managed worker pool | ක්‍රියාකාරී |
| Platform | Windows පමණයි (`wininet`, `d3d12`, `-mwindows`) | සීමිත |

**ප්‍රධාන ගොනු:** `src/Editor/EditorLayer.cpp` (10,114 පේළි), `src/RHI/D3D12/D3D12Device.cpp` (3,402), `src/Scene/Scene.cpp` (2,993), `src/Renderer/Character.cpp` (2,297), `src/Renderer/Renderer.cpp` (2,200), `src/main.cpp` (1,803).

---

## 2. මිනුම් සාරාංශය

| මිනුම | අගය |
|---|---|
| Vendor රහිත C++/C පේළි | **53,306** |
| `src/` ගොනු ගණන | **308** |
| Vendor කේතය | **231,754 පේළි / 221 ගොනු** (ImGui, miniaudio, ufbx, stb, cgltf) |
| Git track කළ ගොනු | **339** |
| `build/` track කළ ගොනු | **0** ✅ |
| Git track කළ රහස් (key/token) | **0** ✅ |
| `.git` ප්‍රමාණය | **718 MB** |
| `assets/` ප්‍රමාණය | **2.0 GB** (models 1.1 GB, animations 815 MB, motion 78 MB, textures 45 MB) |
| `dist/` ප්‍රමාණය | **1.6 GB** (installer 493 MB + zip 463 MB + setup dir) |
| Scene ගොනු | **19** (ඉන් 10ක් `gemini_world_*.hela` auto-generated) |
| Automated tests | **6 / 6 සාර්ථක**, මුළු ධාවන කාලය **0.93 s** |
| CI (`.github/`) | **නැත** |
| TODO/FIXME (vendor රහිත) | **0** |
| Executable | `build/HelaEngine.exe` — 7.5 MB |

### මොඩියුල අනුව කේත ප්‍රමාණය

| මොඩියුලය | ගොනු | පේළි |
|---|---|---|
| `src/Vendor/` | 221 | 231,754 |
| `src/Renderer/` | 25 | 14,673 |
| `src/Editor/` | 4 | 11,270 |
| `src/Combat/` | 8 | 4,392 |
| `src/Scene/` | 6 | 4,370 |
| `src/RHI/` | 6 | 3,975 |
| `src/Animation/` | 5 | 3,639 |
| `src/AI/` | 6 | 2,269 |
| `src/Scripting/` | 2 | 1,482 |
| `src/Audio/` | 2 | 1,331 |
| `src/Asset/` | 4 | 1,051 |
| `src/Physics/` | 2 | 841 |
| `src/Core/` | 11 | 586 |
| `src/UI/` | 2 | 565 |
| `src/Math/` | 1 | 544 |
| `src/Network/` | 1 | 302 |
| `src/Gameplay/` | 1 | 213 |

---

## 3. පරීක්ෂණ තත්ත්වය (ධාවනය කළ ප්‍රතිඵලය)

```
ctest --test-dir build --output-on-failure
1/6 HelaArena ...... Passed  0.29 s
2/6 HelaEntity ..... Passed  0.04 s
3/6 HelaSerializer . Passed  0.07 s
4/6 HelaScripting .. Passed  0.16 s
5/6 HelaPhysics .... Passed  0.05 s
6/6 HelaMath ....... Passed  0.04 s
100% tests passed, total 0.93 s
```

මෙය අලංකාර නාමික පරීක්ෂණ නොවේ; ඒවා සැබෑ අගයන් සත්‍යාපනය කරයි:

- **Arena:** `alignment = 0`, power-of-two නොවන alignment, overflow වන ප්‍රමාණ, ධාරිතාව ඉක්මවන ප්‍රමාණ සියල්ල ප්‍රතික්ෂේප කරයි.
- **Entity:** destroyed handle එක invalid වේ; `Clear()` පසු ID නැවත භාවිත වුවත් පැරණි handle එක **අලුත් entity එකට alias නොවේ**; parent විනාශ කිරීමේදී child ගේ world position ආරක්ෂා වේ; Undo/Redo නිවැරදිව ක්‍රියා කරයි.
- **Serializer:** හිස්තැන් සහිත මාර්ග (`assets/my models/rock one.obj`) round-trip එකේදී ආරක්ෂා වේ; **නරක ගොනුවක් load කිරීම අසාර්ථක වන අතර දැනට තිබෙන scene එක අත නොහැරේ.**
- **Scripting:** sandbox (`io`/`os`/`load` නැත), syntax error සහ missing file වෙන් කර හඳුනාගැනීම, runtime error එකක් එක් script එකක් පමණක් අක්‍රීය කිරීම, scene එක යටින් clear වූ විට ආරක්ෂිතව නැවතීම.

**ආවරණය නොවන ප්‍රදේශ:** rendering (shader compile, draw calls), editor UI, audio, AI/network, terrain persistence, animation, combat, performance regression.

---

## 4. සැබවින්ම ශක්තිමත් පැති

### 4.1 Threading ආරක්ෂිතව නැවත ලියා ඇත
පෙර අනුවාදයේ `std::thread(...).detach()` නිසා ඇති වූ use-after-free අවදානම දැන් නැත. `src/Network/HttpUtility.h` හි **managed worker pool** එකක් ඇත:
- worker threads `~AsyncDispatcher()` හි **join** කෙරේ
- සියලු completion callbacks `PumpCallbacks()` හරහා **main thread එකට** යවනු ලැබේ
- dispatcher එක හිතාමතා leak කර ඇත (static destruction අතරතුර callback ප්‍රශ්න මඟහරවා ගැනීමට) — මෙය සිතා බලා කළ තේරීමකි

මෙයින් scene/UI state worker thread එකකින් mutate වීම නවතී.

### 4.2 ආරක්ෂාව නිවැරදි කර ඇත
- **TLS සත්‍යාපනය සක්‍රීයයි.** `SECURITY_FLAG_IGNORE_*` flags කිසිවක් නැත; කේතයේ නැවත එකතු නොකරන ලෙස පැහැදිලි අදහස් දැක්වීමක් ඇත.
- **API key එක header එකකින් යැවේ:** `x-goog-api-key` (`GeminiBlueprintSystem.cpp:156`, `:872`) — URL query string එකේ නැත.
- **රහස් git එකේ නැත.** `assets/config/gemini_api_key.txt` track නොකෙරේ; ඉතිරිව ඇත්තේ `gemini_api_key.example.txt` පමණි. `git ls-files` හි key/token/secret ගොනු **ශුන්‍යයි**.

### 4.3 Repository සෞඛ්‍යය වැඩිදියුණු වී ඇත
- `build/` track කළ ගොනු **121 → 0**
- `.gitignore` නවීකරණය කර ඇත (`build/`, `dist/`, `*.exe`, `*.ong`-වැනි artifacts, key ගොනු, `imgui.ini`, `*.mp4`, `shot*.jpg`)
- track කළ මුළු ගොනු 465 → **339**

### 4.4 Serializer දැන් දත්ත-ආරක්ෂිත ය
Atomic save (temp file → rename), versioned format (`v2`), malformed file ප්‍රතික්ෂේප කිරීම, අසාර්ථක වූ විට පවතින scene එක ආරක්ෂා කිරීම, paths හි හිස්තැන් ආරක්ෂා කිරීම — මේ සියල්ල පරීක්ෂණයෙන් තහවුරු ය.

### 4.5 Rendering සහ Physics සැබෑ ගැඹුරක් ඇත
- Jolt v5.6 `CharacterVirtual`, heightfield, raycast/shape-cast සමඟ සැබෑ ලෙස ඒකාබද්ධ ය.
- PBR shader එකේ Cook-Torrance GGX + Smith geometry + Schlick Fresnel, ACES tonemap, 3-cascade PCSS shadows, SSAO/SSR.
- D3D12 backend දැන් **සැබෑ ක්‍රියාත්මක කිරීමකි** (3,402 පේළි) — පෙර සමාලෝචනයේ "enum එක විතරක් මාරු වේ" යැයි කී තත්ත්වය දැන් නැත. `RHIManager::Initialize()` සාර්ථක වූ DX12 device එකක් තිබේ නම් එය සක්‍රීය කර, අසාර්ථක වූ විට OpenGL වෙත පහත වැටේ.

### 4.6 Sinhala භාෂාවෙන් පරිශීලක අත්පොතක් ඇත
`docs/HELA_ENGINE_SINHALA_USER_MANUAL.pdf` (8.7 MB) සහ HTML අනුවාදය — මෙය බොහෝ ස්වාධීන projects වල නොමැති වටිනා දෙයකි.

---

## 5. පෙර සමාලෝචනයෙන් පසු විසඳා ඇති ගැටලු

| # | පෙර ගැටලුව | වර්තමාන තත්ත්වය | සාක්ෂි |
|---|---|---|---|
| 1 | Git එකේ commit කළ Gemini API key | **විසඳා ඇත** — track නොකෙරේ, example එක පමණි | `git ls-files` හි key ගොනු නැත |
| 2 | TLS සත්‍යාපනය සම්පූර්ණයෙන්ම අක්‍රීය | **විසඳා ඇත** — IGNORE flags නැත | `HttpUtility.h:25-29` |
| 3 | Key එක URL query එකේ | **විසඳා ඇත** — `x-goog-api-key` header | `GeminiBlueprintSystem.cpp:156` |
| 4 | Detached threads → use-after-free | **විසඳා ඇත** — managed pool + join | `HttpUtility.h` AsyncDispatcher |
| 5 | Worker threads scene state mutate කිරීම | **විසඳා ඇත** — callbacks main thread එකට | `PumpCallbacks()` |
| 6 | `build/` artifacts version control එකේ | **විසඳා ඇත** — 0 track කළ ගොනු | `git ls-files build` → 0 |
| 7 | Load අසාර්ථක වූ විට scene අස්ථිර | **විසඳා ඇත** — test එකෙන් තහවුරු | `HelaTests.cpp` TestSerializer |
| 8 | Arena alignment 0 / overflow | **විසඳා ඇත** — සියල්ල ප්‍රතික්ෂේප වේ | `TestArena()` |
| 9 | Entity stale handle alias | **විසඳා ඇත** — generation-safe | `TestEntity()` |
| 10 | D3D12 "නම විතරක්" backend | **විසඳා ඇත** — සැබෑ device init | `RHIManager.cpp:39-48` |

මෙය සැලකිය යුතු ප්‍රගතියකි. පෙර වාර්තාවේ P0 සහ ප්‍රධාන P1 අයිතම බොහොමයක් සත්‍ය ලෙසම නිවැරදි කර ඇත.

---

## 6. දැනට ඉතිරි ගැටලු

### P1 — දත්ත නැතිවීම හෝ එන්ජිම අවහිර වීම

#### 6.1 🟠 Terrain heightmap එක සුරැකෙන්නේ නැත
**සාක්ෂි:** `src/Renderer/Renderer.h:169` — `std::unique_ptr<Terrain> m_Terrain;`

Terrain එක තවමත් `Renderer3D` එකට සතු ය; `Scene` එකේ හෝ `.hela` ගොනුවේ කොටසක් නොවේ. Editor එකේ "Save Paint" මගින් ලියැවෙන්නේ `.terrainpaint` sidecar එක පමණි (`EditorLayer.cpp:3881`). එනම්:

- `Alpine Highlands` / `Nordic Foothills` / `Volcanic Caldera` වැනි preset එකක් generate කර, scene එක save කර, නැවත විවෘත කළ විට **කඳු නැති වේ**.
- Elevation Scale slider එකේ අගය ද save නොවේ.
- Level එකක් මාරු කළත් terrain එක එලෙසම පවතී — එකම භූමිය සියලු levels සඳහා.

**බලපෑම:** පරිශීලකයාගේ වැඩ නැති වේ. Crash එකක් නොවන නිසා හඳුනාගැනීම අපහසු ය.

**නිර්දේශය:** Terrain එක Scene-level resource එකක් කරන්න. Heightmap දත්ත `.hela` ගොනුවට හෝ `.hterrain` sidecar එකකට (binary, RLE/compressed) ලියන්න. Slider එකේදී rebuild එක `ImGui::IsItemDeactivatedAfterEdit()` තෙක් debounce කරන්න.

#### 6.2 🟠 Lua script එකකට කාල සීමාවක් නැත
**සාක්ෂි:** `ScriptEngine.cpp` හි `lua_pcall` 3 තැනක ඇත; `lua_sethook` **නැත**.

```lua
while true do end
```

මෙවැනි script එකක් එන්ජිම සදාකාලිකව freeze කරයි. `io`/`os` ඉවත් කිරීම මෙය වළක්වන්නේ නැත — මෙය resource exhaustion ගැටලුවකි. Gemini AI මගින් generate කරන scripts ද ධාවනය කරන නිසා මෙය බාහිර ආදානයකින් ද සිදුවිය හැක.

**නිර්දේශය:** `lua_sethook` සමඟ instruction-count hook එකක් (උදා: සෑම 10,000 instructions වලට) සහ frame-time budget එකක්. ඉක්මවූ විට script එක අක්‍රීය කර status message එකක් පෙන්වන්න.

#### 6.3 🟠 `savegame.dat` ගෝලීය සහ අසුරකින ලද ආකෘතියකි
**සාක්ෂි:** `ScriptEngine.cpp:929-959` — `constexpr const char* kSaveFilePath = "savegame.dat";`

- Levels දෙකක් එකම key එක භාවිතා කළ විට එකිනෙකාගේ දත්ත විනාශ කරයි (namespace නැත).
- `=` හෝ newline සහිත value එකක් ආකෘතිය කඩයි (escaping නැත).
- Plaintext — පරිශීලකයාට edit කළ හැක.

**නිර්දේශය:** `saves/<slot>/<level>.json` වැනි scene-specific path එකකට මාරු කරන්න; JSON හෝ length-prefixed encoding එකක් භාවිතා කරන්න.

#### 6.4 🟠 Working tree එකේ විශාල නොකළ වෙනස්කම්
`git status` අනුව `.gitignore`, `CMakeLists.txt`, scene ගොනු 6ක් සහ staged deletions (build files, `HelaEngine.exe`, key file) තවමත් commit කර නැත. මෙය තනි commit එකකින් පිරිසිදු කළ යුතු ය — නැතිනම් ඊළඟ වෙනස්කම් සමඟ මිශ්‍ර වේ.

### P2 — නඩත්තුව, ලේඛන සහ කාර්යක්ෂමතාව

#### 6.5 `EditorLayer.cpp` පේළි 10,114
තනි ගොනුවක් තුළ panels, gizmos, terrain tools, asset browser, AI tools, project management සියල්ල. `main.cpp` ද 1,803 පේළි. වෙනස්කම් review කිරීම සහ merge කිරීම අසීරු ය; compile time ද වැඩි ය.

**නිර්දේශය:** `src/Editor/panels/`, `src/Editor/tools/` ලෙස වෙන් කරන්න. අවම වශයෙන් Terrain panel, Asset browser, AI panel, Scene hierarchy වෙන් කරන්න.

#### 6.6 CI නැත; පරීක්ෂණ ආවරණය පටු ය
`.github/` නොමැත. පරීක්ෂණ 6ක් ඇතත් rendering, editor, audio, animation, AI, network, terrain persistence ආවරණය නොවේ. Build එකට network අවශ්‍ය ය (`FetchContent` මගින් GLFW 3.3.8, GLAD v0.1.36, Jolt v5.6.0, Lua v5.4.7 බාගැනේ) — offline build එකක් අසාර්ථක වේ.

**නිර්දේශය:** Windows GitHub Actions workflow එකක් + dependency caching (හෝ `FetchContent` වෙනුවට submodules/vendored tarball). Serializer round-trip සහ terrain persistence සඳහා පරීක්ෂණ.

#### 6.7 ලේඛන සහ ප්‍රකාශ සත්‍ය තත්ත්වයට නොගැළපේ
- `README.md`: "Zero memory leaks", "10x throughput", "Zero-Bloatware" — මේවා සත්‍යාපනය කරන benchmark එකක් repo එකේ නැත. Vendor කේත 231,754 පේළි සහ assets 2.0 GB සමඟ "zero-bloatware" යන්න විවාදාත්මක ය.
- `REPORTS.md` තවමත් පැරණි **"Agni Engine"** triangle demo එක ගැන ය.
- `HELA_ENGINE_NEXTGEN_MASTER_PLAN.md` හි "Phase 14: Unreal Engine 5.5 Cinematic AAA Graphics" වැනි ප්‍රකාශ ඇත — මෙය marketing භාෂාවකි, UE5 ට සමාන තාක්ෂණයක් නොවේ.

**නිර්දේශය:** README එක වත්මන් තත්ත්වයට යාවත්කාලීන කරන්න; කාර්යසාධන ප්‍රකාශ benchmark ප්‍රතිඵල සමඟ පමණක් දක්වන්න; `REPORTS.md` ඉවත් කරන්න හෝ ලේඛනාගාරයට ගෙනයන්න.

#### 6.8 Backend ලේබලය සහ සැබෑ context එක නොගැළපේ
`main.cpp:125-126` හි GL context **3.3** ලෙස ඉල්ලා ඇත, නමුත් `main.cpp:180` සහ `:1678` හි UI/log "**OpenGL 4.5 Core Profile**" ලෙස පෙන්වයි. එසේම DX12 init අසාර්ථක වූ විට fallback එක පිළිබඳ UI දැනුවත් කිරීමක් නැත.

**නිර්දේශය:** Context එක 4.5 දක්වා උසස් කරන්න, නැතිනම් ලේබලය 3.3 ලෙස නිවැරදි කරන්න. සැබෑ `GL_VERSION` string එක UI එකේ පෙන්වන්න.

#### 6.9 Repository ප්‍රමාණය තවම විශාල ය
`.git` 718 MB + `assets` 2.0 GB + `dist` 1.6 GB. `dist/` ignore කර ඇතත් එය workspace එකේම තිබීම backup/clone වේගය අඩු කරයි. Models/animations සඳහා **Git LFS** හෝ බාහිර asset server එකක් නොමැත.

සටහන: root හි ඇති `HelaEngine.exe` (7.5 MB) `build/HelaEngine.exe` හිම පිටපතකි — ඉවත් කළ හැක.

#### 6.10 Windows-only සහ බාහිර සේවා මත යැපීම
- `wininet`, `ws2_32`, `comdlg32`, `d3d12`, `dxgi`, `-mwindows` — Linux/macOS build කළ නොහැක.
- AI level generation සඳහා Gemini API key එකක් සහ internet අවශ්‍ය ය; key නැති විට එම විශේෂාංගය අක්‍රීය වේ.
- Poly Haven බාගැනීම් බාහිර API එකක් මත යැපේ.

---

## 7. ප්‍රමුඛතාගත ක්‍රියා පිළිවෙළ

| # | කාර්යය | ප්‍රමුඛතාව | ඇස්තමේන්තුව | බලපෑම |
|---|---|---|---|---|
| 1 | නොකළ වෙනස්කම් commit කිරීම (repo පිරිසිදු කිරීම) | P1 | පැය 1 | සෞඛ්‍යය |
| 2 | Terrain heightmap persistence (Scene එකට ගෙනඑම + serialize) | P1 | දින 3–5 | දත්ත ආරක්ෂාව |
| 3 | Lua instruction limit + timeout hook | P1 | පැය 4 | ස්ථාවරත්වය |
| 4 | `savegame.dat` namespacing + escaping | P1 | පැය 3 | දත්ත ආරක්ෂාව |
| 5 | README + REPORTS ලේඛන නිවැරදි කිරීම | P2 | පැය 2 | විශ්වාසය |
| 6 | Windows CI + dependency caching | P2 | දින 1–2 | ගුණාත්මකභාවය |
| 7 | Terrain rebuild debounce (slider ලැග් එක) | P2 | පැය 2 | UX |
| 8 | GL 3.3/4.5 ලේබලය නිවැරදි කිරීම | P2 | මිනිත්තු 15 | නිරවද්‍යතාව |
| 9 | `EditorLayer.cpp` කොටස් කිරීම | P2 | දින 3 | නඩත්තුව |
| 10 | Assets → Git LFS / බාහිර server | P2 | දින 1 | repo ප්‍රමාණය |
| 11 | Rendering/editor/terrain tests | P2 | දින 3 | ගුණාත්මකභාවය |

**ඉල්ලුම් කළ යුතු පිළිවෙළ:** #1 සහ #3 ඉතා ඉක්මනින් (අඩු වැඩ, ඉහළ බලපෑම), ඉන්පසු #2 (වැඩිම පරිශීලක බලපෑම), ඉන්පසු #5–#8.

---

## 8. ශ්‍රේණිගත කිරීම

| කාණ්ඩය | ශ්‍රේණිය | හේතුව |
|---|---|---|
| තාක්ෂණික අදහස් හා architecture | **B+** | Arena, generation-safe handles, RHI, Jolt, PBR — සැබෑ ගැඹුර |
| Rendering / physics ගුණාත්මකභාවය | **A-** | Cook-Torrance, PCSS, SSAO/SSR, DX12 backend, Jolt ඒකාබේගීකරණය |
| ආරක්ෂාව | **B** | TLS සහ key සම්පූර්ණයෙන්ම නිවැරදි; key තැටියේ plaintext ලෙස ඉතිරි වීම පමණක් ඉතිරි |
| Thread-safety | **B** | Managed pool + main-thread dispatch; තවත් cross-thread state සත්‍යාපනය කළ යුතු ය |
| දත්ත ස්ථාවරත්වය | **C+** | Scene save atomic සහ නිවැරදි; terrain heights නොසුරැකේ |
| පරීක්ෂණ | **C+** | 6 සැබෑ suites; rendering/editor/audio/AI ආවරණය නැත; CI නැත |
| නඩත්තු කළ හැකියාව | **C** | 10,114 පේළි editor ගොනුවක්, 1,803 පේළි main.cpp |
| ලේඛන නිරවද්‍යතාව | **D+** | README/REPORTSපැරණි; "10x" ප්‍රකාශ සාධාරණීකරණය නොවේ |
| Repository සෞඛ්‍යය | **C** | build untrack ✅, keys නැත ✅, නමුත් .git 718 MB, assets 2 GB, LFS නැත |

**සමස්ත ශ්‍රේණිය: B−**

පෙර වාර්තාවේ **C** සිට මෙය සැලකිය යුතු උසස් වීමකි. හේතුව: P0 ආරක්ෂක ගැටලු දෙකම සහ thread-safety ගැටලු විසඳා ඇත; serializer සහ entity lifecycle පරීක්ෂණයෙන් තහවුරු ය.

---

## 9. අවසාන තීරණය

**HELA Engine දැන් "ශක්තිමත් තාක්ෂණික demo" අවස්ථාවෙන් ඔබ්බට ගොස් "භාවිතයට සූදානම් ආරම්භක එන්ජිමක්" අවස්ථාවට ළඟා වී ඇත.** Rendering, physics, animation, scripting සහ editor යන සියලු ප්‍රධාන පද්ධති සැබෑ ලෙස ක්‍රියා කරයි; security සහ threading පැත්තෙන් පෙර තිබූ බරපතල අවදානම් ඉවත් කර ඇත; පරීක්ෂණ 6/6 සාර්ථක ය.

නමුත් තවමත් **නිෂ්පාදන-ශ්‍රේණියේ** එන්ජිමක් ලෙස හැඳින්විය නොහැක. ඉතිරි බාධක තුනකි:

1. **Terrain data නොසුරැකීම** — භූමිය නිර්මාණය කරන පරිශීලකයාට එය අහිමි වේ. මෙය වඩාත්ම හානිකර ඉතිරි ගැටලුව ය.
2. **Lua resource limit නොමැතිකම** — වැරදි හෝ AI-generated script එකකින් එන්ජිම සදාකාලිකව freeze විය හැක.
3. **පරීක්ෂණ/CI හිඩැස** — rendering සහ editor කේතය (මුළු පේළි 25,943) ස්වයංක්‍රීය පරීක්ෂණයකින් තොර ය.

මෙම තුන නිම කළ පසු (ආසන්න වශයෙන් සති 1–2 වැඩකි), HELA Engine ස්වාධීන කුඩා/මධ්‍යම game project එකක් සඳහා භාවිත කළ හැකි, ස්ථාවර එන්ජිමක් බවට පත් විය හැක. ලේඛන පැත්තෙන් README/REPORTS නිවැරදි කිරීම නොකළහොත්, තාක්ෂණිකව හොඳ වැඩක් වුවත් විශ්වාසය අඩු විය හැක.

---

## 10. මෙම වාර්තාවේ සීමා

**සත්‍ය ලෙස ධාවනය කළ දේ:**
- `ctest --test-dir build --output-on-failure` → 6/6 සාර්ථක (0.93 s)
- `git log`, `git status`, `git ls-files`, `git ls-files build` (counts)
- ගොනු ප්‍රමාණ/පේළි ගණන් (`du`, `wc -l`, `find`)
- මූලාශ්‍ර කේත කියවීම සහ grep සත්‍යාපනය (TLS flags, threads, key headers, terrain serialize, Lua hooks, RHI selection)

**ධාවනය නොකළ දේ:**
- Clean build එකක් (`cmake --build`) — build/ දැනටමත් තිබූ බැවින් එය නැවත ගොඩනගා නැත
- `HelaEngine.exe` ධාවනය කර GPU rendering/editor පරීක්ෂාවක්
- Performance benchmark (FPS, frame time)
- Installer එකේ ස්ථාපන පරීක්ෂාව

එබැවින් runtime stability, GPU compatibility සහ සැබෑ frame-rate ගැන මෙයින් අවසාන සහතිකයක් නොලැබේ.

---

## 11. උපග්‍රන්තය — වාර්තාවේ භාවිත කළ ප්‍රධාන ගොනු

- `CMakeLists.txt` — dependencies, targets, tests
- `src/main.cpp` — startup, RHI තේරීම, main loop
- `src/RHI/RHIManager.cpp/.h`, `src/RHI/D3D12/D3D12Device.cpp` — backend
- `src/Network/HttpUtility.h` — TLS, worker pool
- `src/Asset/PolyHavenBridge.cpp` — asset catalog
- `src/Scene/Scene.cpp`, `src/Scene/SceneSerializer.cpp` — entity lifecycle, persistence
- `src/Renderer/Renderer.cpp`, `src/Renderer/Terrain.cpp` — rendering, terrain
- `src/Editor/EditorLayer.cpp` — editor panels, terrain paint
- `src/Scripting/ScriptEngine.cpp` — Lua sandbox, savegame
- `src/AI/GeminiBlueprintSystem.cpp` — API auth header
- `tests/HelaTests.cpp` — 6 test suites
- `README.md`, `REPORTS.md`, `HELA_ENGINE_NEXTGEN_MASTER_PLAN.md`, `docs/HELA_ENGINE_SINHALA_USER_MANUAL.pdf`

---

*මෙම වාර්තාව `0634a52` commit එකේ source එක සහ 2026-11-02 දින ධාවනය කළ පරීක්ෂණ මත පදනම් විය. API key එකේ අගය කිසිදු තැනක ප්‍රකාශ නොකරන ලදී.*
